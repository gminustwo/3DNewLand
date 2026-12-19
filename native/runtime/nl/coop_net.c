/* Online co-op: a friend's copy joins this one's game as the second player.
 *
 * Finding each other: the gminustwo ports' room service (a Cloudflare Worker, wss://relay.gminustwo.workers.dev; its code
 * is in 3DWorldRecomp's service/relay) gives the host a room code and passes the few messages two copies need to connect.
 * They connect over WebRTC (netrelay.cpp, libdatachannel), encrypted end to end: through Cloudflare's relay alone by
 * default, so neither player's address reaches the other, or straight when a path works (coop_net_set_direct).
 *
 * Playing: the host's game is held still, its state and saves sent, and both copies load that state in step mode
 * (step.h). From then on only inputs cross: each VBlank needs both players', and each copy's count a few VBlanks later
 * (S.delay, from the ping) so they are there in time. Both games then do the same things. A hash of a part of the
 * memory goes with them; should the two ever differ, the host's game is sent again.
 *
 * The guest's own game is kept aside and put back as the session ends; what the host's game saves on the guest's
 * computer goes into a folder of its own (fs.c fs_online_saves). What a host sends is not trusted: the file paths in its
 * state can only name that folder (fs.c), its memory ranges are checked (state.c).
 *
 * The log names no address and shows two characters of a room code.
 * Tests: PWR_NET_HOST=<s> / PWR_NET_JOIN=<s> host or join at that run time (nl_test_clock), PWR_NET_CODE_FILE=<path> the
 * host writes its code there and the guest reads it, PWR_NET_DIRECT=1, PWR_NET_SERVICE=<wss url>, PWR_NET_LEAVE=<s>,
 * PWR_NET_LAG=<ms>[:<loss %>] each input packet later, some lost, PWR_NET_DESYNC=<vblank> the guest's memory changed there, PWR_NET_PUBLIC=<name> the host's room in the public list
 * under that name, PWR_NET_JOIN_LIST=<name> the guest joins the listed room of that name (with PWR_NET_JOIN's time), PWR_NET_JOIN_ANY=1 the
 * guest joins any public room (Join any public room, at PWR_NET_JOIN's time). */
#ifdef _WIN32
#include <winsock2.h>
#else
#include <sys/select.h>
#endif
#include "coop_net.h"
#include "nl.h"
#include "../cpu.h"
#include "../kernel.h"
#include "../netrelay.h"
#include "../state.h"
#include "../step.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define SERVICE_DEFAULT "wss://relay.gminustwo.workers.dev"
#define GAME_ID "0004000000054000"   /* Super Mario 3D Land (USA) */
#define NET_PROTO 2u                 /* this file's messages (2: M_PAGES) */
#define RING 512u                    /* VBlanks of inputs kept */
#define CHUNK 16000u
#define IN_FLIGHT (1u << 20)         /* of the game, not yet acknowledged */

/* messages: "ctrl" (reliable, in order) and "play" (none of both) */
enum { M_INPUT = 1, M_HELLO = 10, M_REFUSE, M_PING, M_PONG, M_OFFER, M_CHUNK, M_GOT, M_READY, M_GO, M_BYE, M_DRIFT, M_PAGES };
enum { OP_NONE, OP_TAKE, OP_KEEP, OP_PUT, OP_BACK, OP_FREE };   /* for the main thread (coop_net_frame) */

extern uint64_t g_code_hash;
extern double nl_test_clock(double t0);
const char *nl_version(void);   /* log.c */

static pthread_mutex_t N = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t NC = PTHREAD_COND_INITIALIZER;
static pthread_t net_thread; static int net_running;
static int direct;
static char room_name[33] = "Player"; static int room_listed;   /* the rooms hosted here (coop_net_set_room) */
/* the public list (directory.js), while the menu shows it: its socket, and the rooms a copy like this one can join */
static int lobby, lobby_open; static double lobby_asked, lobby_made = -100, lobby_wanted = -100;
static CoopNetRoom rooms[20]; static int nrooms; static double lobby_list_at = -100;   /* (when the list last came) */
static int seeking; static double seek_at;   /* Join any public room: since when it looks */
static void join_code(const char *code);
typedef struct { uint32_t n, hash; int have; } Part;
static struct {
    int phase, host, op;
    char code[8], token[80], text[200];
    int ws, ws_open, created; double ws_at, lost_at, retry_at;
    NrIce ice[8]; int nice, relay;
    int pc, ch[2], up, seat; double pc_at; int closing; double closing_at;
    double heard;                          /* the last word from the other copy */
    int pings; double ping_at; double rtt[16]; int nrtt;
    uint8_t epoch; uint32_t delay;
    uint8_t *raw; size_t raw_n;            /* the host's state, as both load it */
    uint8_t *own; size_t own_n;            /* the guest's own, kept */
    int frozen, loaded, ready;             /* the game is held; the guest has the host's in place; the guest has it all */
    uint8_t *msg; size_t msg_n, sent, got; uint64_t msg_hash; uint32_t rules;
    int tries;
    PadFrame l[RING], r[RING]; uint32_t l_have, r_have, l_acked;   /* inputs: mine and the other's; how many the other has of mine */
    Part mine[RING], theirs[RING]; uint32_t last_part;
    int drifts; double drift_at; int drifted;
    double stalled;
} S;

static double now_s(void) { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return (double)ts.tv_sec + ts.tv_nsec * 1e-9; }
static const char *code2(void) { static char b[8]; snprintf(b, sizeof b, "%.2s....", S.code[0] ? S.code : "--"); return b; }
static void say(const char *t) {   /* under N */
    if (strcmp(S.text, t)) { snprintf(S.text, sizeof S.text, "%s", t); if (t[0]) fprintf(stderr, "[net] %s\n", t); }
}

/* ---- JSON (the service's messages: flat, ours) and base64 ---- */
static const char *json_str(const char *j, const char *key, char *out, size_t n) {
    char pat[40]; snprintf(pat, sizeof pat, "\"%s\":\"", key);
    const char *p = strstr(j, pat);
    if (!p) return NULL;
    p += strlen(pat);
    size_t k = 0;
    for (; *p && *p != '"'; p++) {
        char c = *p;
        if (c == '\\' && p[1]) {
            p++;
            c = *p == 'n' ? '\n' : *p == 'r' ? '\r' : *p == 't' ? '\t' : *p;
            if (*p == 'u' && p[1] && p[2] && p[3] && p[4]) { char h[5] = { p[1], p[2], p[3], p[4], 0 }; c = (char)strtol(h, NULL, 16); p += 4; }
        }
        if (k + 1 < n) out[k++] = c;
    }
    if (n) out[k] = 0;
    return p;
}
static long json_int(const char *j, const char *key, long def) {
    char pat[40]; snprintf(pat, sizeof pat, "\"%s\":", key);
    const char *p = strstr(j, pat);
    return p ? strtol(p + strlen(pat), NULL, 10) : def;
}
static int json_true(const char *j, const char *key) {
    char pat[40]; snprintf(pat, sizeof pat, "\"%s\":true", key);
    return strstr(j, pat) != NULL;
}
static void json_esc(char *out, size_t cap, const char *s) {
    size_t k = 0;
    for (; *s && k + 7 < cap; s++) {
        const unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') out[k++] = '\\', out[k++] = (char)c;
        else if (c == '\n') out[k++] = '\\', out[k++] = 'n';
        else if (c == '\r') out[k++] = '\\', out[k++] = 'r';
        else if (c < 0x20) k += (size_t)snprintf(out + k, cap - k, "\\u%04x", c);
        else out[k++] = (char)c;
    }
    out[k] = 0;
}
static void json_ice(const char *j) {   /* ice: [{urls: [...], username, credential}, ...] */
    S.nice = 0;
    const char *p = strstr(j, "\"ice\":[");
    if (!p) return;
    p += 7;
    while (*p && *p != ']' && S.nice < (int)(sizeof S.ice / sizeof *S.ice)) {
        const char *o = strchr(p, '{'), *end = o ? strchr(o, '}') : NULL;
        if (!o || !end) break;
        char obj[2048];
        const size_t n = (size_t)(end - o + 1) < sizeof obj - 1 ? (size_t)(end - o + 1) : sizeof obj - 1;
        memcpy(obj, o, n); obj[n] = 0;
        char user[256] = "", pass[256] = "";
        json_str(obj, "username", user, sizeof user); json_str(obj, "credential", pass, sizeof pass);
        const char *u = strstr(obj, "\"urls\":");
        if (u) u = strchr(u, '[');
        const char *close = u ? strchr(u, ']') : NULL;
        for (const char *q = u; q && close && q < close && S.nice < (int)(sizeof S.ice / sizeof *S.ice);) {
            const char *a = strchr(q, '"');
            if (!a || a > close) break;
            const char *b = strchr(a + 1, '"');
            if (!b) break;
            NrIce *ice = &S.ice[S.nice];
            const size_t un = (size_t)(b - a - 1) < sizeof ice->url - 1 ? (size_t)(b - a - 1) : sizeof ice->url - 1;
            memcpy(ice->url, a + 1, un); ice->url[un] = 0;
            snprintf(ice->user, sizeof ice->user, "%s", user); snprintf(ice->pass, sizeof ice->pass, "%s", pass);
            if (!strncmp(ice->url, "stun:", 5) || !strncmp(ice->url, "turn:", 5)) S.nice++;
            q = b + 1;
        }
        p = end + 1;
    }
}
static const char B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
static void b64_enc(const uint8_t *d, size_t n, char *out) {
    size_t k = 0;
    for (size_t i = 0; i < n; i += 3) {
        const uint32_t v = (uint32_t)d[i] << 16 | (i + 1 < n ? (uint32_t)d[i + 1] << 8 : 0) | (i + 2 < n ? d[i + 2] : 0);
        out[k++] = B64[v >> 18]; out[k++] = B64[(v >> 12) & 63];
        out[k++] = i + 1 < n ? B64[(v >> 6) & 63] : '='; out[k++] = i + 2 < n ? B64[v & 63] : '=';
    }
    out[k] = 0;
}

/* ---- the end of a session, or of an attempt (under N) ---- */
static void send_ctrl(const void *d, size_t n) { if (S.pc) nr_pc_send(S.pc, 0, d, (int)n); }
static void drop_game(void) {   /* what was to be loaded, or sent */
    free(S.msg); S.msg = NULL; S.msg_n = S.sent = S.got = 0;
    free(S.raw); S.raw = NULL; S.raw_n = 0;
    S.ready = 0;
}
static void finish(const char *why, int tell) {
    if (S.phase == NET_OFF) return;
    if (tell && S.up) {
        uint8_t m[160]; m[0] = M_BYE;
        const int n = snprintf((char *)m + 1, sizeof m - 1, "%s", why);
        send_ctrl(m, (size_t)(n > 0 ? n + 2 : 2));
    }
    const int was = S.phase;
    if (S.ws) { if (S.host && S.created && S.ws_open) nr_ws_send(S.ws, "{\"t\":\"close\"}"); nr_ws_close(S.ws); S.ws = 0; }
    if (S.pc) { S.closing = S.pc; S.closing_at = now_s() + 0.5; S.pc = 0; }   /* (the goodbye goes out first) */
    S.up = 0;
    S.phase = NET_OFF;
    S.stalled = 0;
    say(why);
    S.op = S.loaded ? OP_BACK : S.frozen ? OP_FREE : OP_NONE;
    if (S.op == OP_NONE) { drop_game(); free(S.own); S.own = NULL; }
    S.code[0] = 0;
    if (was == NET_PLAYING) fprintf(stderr, "[net] the session is over\n");
    pthread_cond_broadcast(&NC);
}

/* ---- the room service (under N) ---- */
static void svc_open(const char *path) {
    if (S.ws) nr_ws_close(S.ws);
    const char *e = getenv("PWR_NET_SERVICE");
    char url[512]; snprintf(url, sizeof url, "%s%s", e && *e ? e : SERVICE_DEFAULT, path);
    S.ws_open = 0; S.ws_at = now_s();
    S.ws = nr_ws_open(url);
    if (!S.ws) finish("The room service can't be reached. Is the internet connection up?", 0);
}
static const char *svc_why(const char *why) {
    if (!strcmp(why, "no-room")) return "There's no open room with that code.";
    if (!strcmp(why, "full")) return "That room already has two players.";
    if (!strcmp(why, "closed")) return "The room is closed.";
    if (!strcmp(why, "update")) return "This version is too old for the room service: update the game.";
    if (!strcmp(why, "busy") || !strcmp(why, "limit") || !strcmp(why, "capacity")) return "The room service is busy: try again in a minute.";
    return "The room service can't open a room now: try again later.";
}
static void room_info(char *b64) {   /* what a guest can check before it joins */
    uint8_t d[36] = { 0 };
    const uint32_t proto = NET_PROTO;
    memcpy(d, &proto, 4); memcpy(d + 4, &g_code_hash, 8); snprintf((char *)d + 12, 24, "%s", nl_version());
    b64_enc(d, sizeof d, b64);
}
static void signal_out(int desc, const char *text) {   /* this connection's own description or candidate, to the other side */
    const char *nl = strchr(text, '\n');
    if (!nl || !S.ws) return;
    const size_t n = strlen(text) * 2 + 64;
    char *a = malloc(n), *b = malloc(n), *msg = malloc(2 * n + 160), *head = malloc((size_t)(nl - text) + 1);
    if (a && b && msg && head) {
        memcpy(head, text, (size_t)(nl - text)); head[nl - text] = 0;
        json_esc(a, n, head); json_esc(b, n, nl + 1);
        char to[24] = "";
        if (S.host) snprintf(to, sizeof to, "\"to\":%d,", S.seat);
        if (desc) snprintf(msg, 2 * n + 160, "{\"t\":\"signal\",%s\"data\":{\"type\":\"%s\",\"sdp\":\"%s\"}}", to, a, b);
        else snprintf(msg, 2 * n + 160, "{\"t\":\"signal\",%s\"data\":{\"mid\":\"%s\",\"cand\":\"%s\"}}", to, a, b);
        nr_ws_send(S.ws, msg);
    }
    free(a); free(b); free(msg); free(head);
}
static int connect_pc(int offerer) {
    if (!direct && !S.relay) { finish("The private relay isn't available right now. Direct connection (below) may still work.", 1); return 0; }
    S.ch[0] = S.ch[1] = S.up = 0;
    S.pc_at = now_s();
    S.pc = nr_pc_new(S.ice, S.nice, !direct, offerer);
    if (!S.pc) { finish("The connection couldn't be set up.", 0); return 0; }
    S.phase = NET_CONNECTING;
    say("Connecting...");
    return 1;
}
static void svc_message(const char *j) {
    char t[24];
    if (!json_str(j, "t", t, sizeof t)) return;
    if (!strcmp(t, "hello") && S.host) {
        char info[64], msg[256]; room_info(info);
        json_str(j, "code", S.code, sizeof S.code);
        snprintf(msg, sizeof msg, "{\"t\":\"create\",\"scene\":0,\"max\":2,\"name\":\"%s\",\"public\":%s,\"info\":\"%s\"}", room_name,
                 room_listed ? "true" : "false", info);
        if (room_listed) fprintf(stderr, "[net] the room is in the public list\n");
        nr_ws_send(S.ws, msg);
    } else if (!strcmp(t, "created")) {
        json_str(j, "code", S.code, sizeof S.code); json_str(j, "token", S.token, sizeof S.token);
        json_ice(j); S.relay = json_true(j, "relay"); S.created = 1;
        if (S.phase == NET_OPENING) S.phase = NET_WAITING;
        fprintf(stderr, "[net] room %s open (%.0f ms); relay %s\n", code2(), 1000 * (now_s() - S.ws_at), S.relay ? "ready" : "unavailable");
        say("Waiting for your friend to join.");
        const char *f = getenv("PWR_NET_CODE_FILE"); FILE *cf = f ? fopen(f, "w") : NULL;
        if (cf) { fprintf(cf, "%s\n", S.code); fclose(cf); }
    } else if (!strcmp(t, "resumed")) {
        fprintf(stderr, "[net] back on the room service\n"); S.lost_at = 0;
    } else if (!strcmp(t, "member")) {
        if (S.host && !S.pc) S.seat = (int)json_int(j, "id", 0);
    } else if (!strcmp(t, "left")) {
        if (S.host && !S.up && S.pc && json_int(j, "id", 0) == S.seat) {   /* the guest gave up: the room goes on */
            nr_pc_close(S.pc); S.pc = 0; S.seat = 0; S.phase = NET_WAITING; say("Waiting for your friend to join.");
        }
    } else if (!strcmp(t, "signal")) {
        const size_t n = strlen(j) + 1; char *v = malloc(n), type[16] = "", mid[32] = "";
        if (!v) return;
        if (json_str(j, "cand", v, n)) { json_str(j, "mid", mid, sizeof mid); if (S.pc) nr_pc_candidate(S.pc, mid, v); }
        else if (json_str(j, "type", type, sizeof type) && json_str(j, "sdp", v, n)) {
            if (S.host && !strcmp(type, "offer") && !S.pc && json_int(j, "from", 0) == S.seat) { if (connect_pc(0)) nr_pc_remote(S.pc, "offer", v); }
            else if (!S.host && !strcmp(type, "answer") && S.pc) nr_pc_remote(S.pc, "answer", v);
        }
        free(v);
    } else if (!strcmp(t, "room") && !S.host && S.phase == NET_LOOKING) {
        char info[128] = "", want[64]; room_info(want);
        if (!json_str(j, "info", info, sizeof info) || strcmp(info, want)) { finish("Your friend's 3DNewLand is another version, or their game is another release (USA, Europe...) or has other game mods: both need the same.", 0); return; }
        if (strstr(j, "\"open\":false")) { finish(svc_why("full"), 0); return; }
        nr_ws_send(S.ws, "{\"t\":\"join\"}");
    } else if (!strcmp(t, "joined") && !S.host) {
        json_ice(j); S.relay = json_true(j, "relay");
        connect_pc(1);
    } else if (!strcmp(t, "error") || !strcmp(t, "closed")) {
        char why[48] = ""; json_str(j, "why", why, sizeof why);
        if (!S.up) finish(svc_why(why), 0);
    }
}
static void svc_lost(void) {
    S.ws = 0; S.ws_open = 0;
    if (S.up || S.phase == NET_OFF) return;
    if (S.host && S.created) {   /* (the room waits a minute for its host) */
        if (!S.lost_at) { S.lost_at = now_s(); fprintf(stderr, "[net] the room service's connection dropped: reconnecting\n"); }
        S.retry_at = now_s() + 3;
        return;
    }
    finish("The room service can't be reached. Is the internet connection up?", 0);
}

/* ---- the game across ---- */
static uint64_t hash_bytes(const uint8_t *p, size_t n) {
    uint64_t h = 0x9e3779b97f4a7c15ull ^ n;
    for (; n >= 8; p += 8, n -= 8) { uint64_t v; memcpy(&v, p, 8); h = (h ^ v) * 0xff51afd7ed558ccdull; h ^= h >> 32; }
    for (; n; p++, n--) h = (h ^ *p) * 0x100000001b3ull;
    return h;
}
static void rings_reset(void) {
    memset(S.l, 0, sizeof S.l); memset(S.r, 0, sizeof S.r); memset(S.mine, 0, sizeof S.mine); memset(S.theirs, 0, sizeof S.theirs);
    S.l_have = S.r_have = S.l_acked = S.delay;   /* (the first few VBlanks: nothing held) */
    S.last_part = 0; S.drifted = 0; S.stalled = 0;
}
static void pack_game(void) {   /* the host, the game held: its saves and its state, as one message in pieces */
    SBuf saves = { 0 }; fs_saves_pack(&saves);
    size_t pn = 0; uint8_t *packed = nl_state_pack(S.raw, S.raw_n, &pn);
    const uint32_t sn = (uint32_t)saves.n; const uint64_t rn = S.raw_n;
    S.msg_n = 4 + saves.n + 8 + pn;
    S.msg = packed ? malloc(S.msg_n) : NULL;
    if (S.msg) {
        uint8_t *p = S.msg;
        memcpy(p, &sn, 4); p += 4; if (sn) memcpy(p, saves.p, sn);
        p += sn; memcpy(p, &rn, 8); memcpy(p + 8, packed, pn);
        S.msg_hash = hash_bytes(S.msg, S.msg_n);
    }
    free(saves.p); free(packed);
    if (!S.msg) { finish("There isn't enough memory to send the game.", 1); return; }
    S.sent = S.got = 0;
    double best = 0.2;   /* the ping's middle value, and a VBlank or two to spare for the uneven ones */
    if (S.nrtt) { for (int i = 1; i < S.nrtt; i++) for (int k = i; k && S.rtt[k] < S.rtt[k - 1]; k--) { const double v = S.rtt[k]; S.rtt[k] = S.rtt[k - 1]; S.rtt[k - 1] = v; } best = S.rtt[S.nrtt / 2]; }
    const int d = (int)(best / 2 * 60 + 1.999) + 1;
    S.delay = (uint32_t)(d < 2 ? 2 : d > 12 ? 12 : d);
    S.epoch++;
    rings_reset();
    uint8_t m[32]; m[0] = M_OFFER; m[1] = S.epoch; m[2] = (uint8_t)S.delay;
    const uint32_t total = (uint32_t)S.msg_n; S.rules = nl_coop_rules();
    memcpy(m + 4, &total, 4); memcpy(m + 8, &S.msg_hash, 8); memcpy(m + 16, &S.rules, 4);
    send_ctrl(m, 20);
    fprintf(stderr, "[net] sending the game: %.1f MB (%.1f in memory); ping %.0f ms, inputs act %u VBlanks later\n", S.msg_n / 1048576.0, S.raw_n / 1048576.0, best * 1000, S.delay);
}
static int unpack_game(void) {   /* the guest, all of it here */
    if (S.msg_n < 12 || hash_bytes(S.msg, S.msg_n) != S.msg_hash) return -1;
    uint32_t sn; uint64_t rn; memcpy(&sn, S.msg, 4);
    if ((uint64_t)sn + 12 > S.msg_n) return -1;
    memcpy(&rn, S.msg + 4 + sn, 8);
    if (rn > (512u << 20)) return -1;
    S.raw = nl_state_unpack(S.msg + 12 + sn, S.msg_n - 12 - sn, (size_t)rn); S.raw_n = (size_t)rn;
    if (!S.raw) return -1;
    fs_online_saves(1);
    return fs_saves_unpack(S.msg + 4, sn);
}

/* ---- inputs ---- */
#define PACKED 13
static void put_frame(uint8_t *p, const PadFrame *f) { memcpy(p, &f->buttons, 4); memcpy(p + 4, &f->x, 2); memcpy(p + 6, &f->y, 2); memcpy(p + 8, &f->tx, 2); memcpy(p + 10, &f->ty, 2); p[12] = f->touch != 0; }
static void get_frame(const uint8_t *p, PadFrame *f) {
    memcpy(&f->buttons, p, 4); memcpy(&f->x, p + 4, 2); memcpy(&f->y, p + 6, 2); memcpy(&f->tx, p + 8, 2); memcpy(&f->ty, p + 10, 2); f->touch = p[12] != 0;
    if (f->x > 156) f->x = 156; if (f->x < -156) f->x = -156;   /* (as a circle pad gives them) */
    if (f->y > 156) f->y = 156; if (f->y < -156) f->y = -156;
    if (f->tx > 319) f->tx = 319; if (f->ty > 239) f->ty = 239;
}
typedef struct Late { struct Late *next; double at; int n; uint8_t d[]; } Late;   /* (a test: PWR_NET_LAG) */
static Late *late_first; static double lag_s = -1; static int lag_loss;
static void send_play(const uint8_t *d, int n) {
    if (lag_s < 0) { const char *e = getenv("PWR_NET_LAG"); lag_s = e ? atof(e) / 1000 : 0; const char *c = e ? strchr(e, ':') : NULL; lag_loss = c ? atoi(c + 1) : 0; }
    if (lag_s <= 0) { nr_pc_send(S.pc, 1, d, n); return; }
    if (rand() % 100 < lag_loss) return;
    Late *l = malloc(sizeof *l + (size_t)n);
    if (!l) return;
    l->next = NULL; l->at = now_s() + lag_s; l->n = n; memcpy(l->d, d, (size_t)n);
    Late **p = &late_first; while (*p) p = &(*p)->next;
    *p = l;
}
static void send_inputs(void) {   /* every one the other copy has not said it has, so a lost packet costs nothing */
    uint8_t m[24 + 40 * PACKED];
    const uint32_t first = S.l_acked; uint32_t count = S.l_have - first;
    if (count > 40) count = 40;
    const Part *p = &S.mine[S.last_part % RING];
    m[0] = M_INPUT; m[1] = S.epoch; m[2] = (uint8_t)count; m[3] = (uint8_t)p->have;
    memcpy(m + 4, &S.r_have, 4); memcpy(m + 8, &first, 4); memcpy(m + 12, &p->n, 4); memcpy(m + 16, &p->hash, 4);
    for (uint32_t i = 0; i < count; i++) put_frame(m + 20 + i * PACKED, &S.l[(first + i) % RING]);
    send_play(m, (int)(20 + count * PACKED));
}
/* Each VBlank's part, page by page (memory_part): when the games differ, the guest sends its pages of that VBlank and the
   host's log says which differ (2026-12-17: a PC and a Mac drifted apart on the title and a world map, which the part's
   number alone could not tell). */
#define PRING 128u                   /* VBlanks of pages kept */
#define PMAX 1900u                   /* pages of a part kept (a message's worth) */
typedef struct { uint32_t n, count, addr[PMAX], hash[PMAX]; } Pages;
static Pages *pages;                 /* PRING of them (the game's thread writes them; read after a difference) */
static const char *region_name(uint32_t a) {
    extern uint32_t g_text_lo, g_text_hi;
    return a >= g_text_hi && a < 0x00500000u ? "the game's data" : a >= 0x08000000u && a < 0x10000000u ? "the heap" :
           a >= 0x10000000u && a < 0x14000000u ? "a shared block" : a >= 0x14000000u && a < 0x1c000000u ? "the linear heap" :
           a >= 0x1ff00000u && a < 0x1ff80000u ? "the sound's (DSP)" : a >= 0x1ff80000u && a < 0x1ff90000u ? "the system's pages" : "other";
}
static void send_pages(uint32_t n) {   /* the guest: its pages of VBlank n */
    const Pages *p = pages ? &pages[n % PRING] : NULL;
    if (!p || p->n != n) return;
    static uint8_t m[10 + 8 * PMAX];
    m[0] = M_PAGES; m[1] = S.epoch; memcpy(m + 2, &n, 4); memcpy(m + 6, &p->count, 4);
    for (uint32_t i = 0; i < p->count; i++) { memcpy(m + 10 + 8 * i, &p->addr[i], 4); memcpy(m + 14 + 8 * i, &p->hash[i], 4); }
    send_ctrl(m, 10 + 8 * (size_t)p->count);
}
static void got_pages(const uint8_t *d, int len) {   /* the host: which of them differ from its own */
    uint32_t n, count;
    if (len < 10) return;
    memcpy(&n, d + 2, 4); memcpy(&count, d + 6, 4);
    const Pages *p = pages ? &pages[n % PRING] : NULL;
    if (count > PMAX || len < (int)(10 + 8 * count) || !p || p->n != n) return;
    char list[700]; size_t at = 0; uint32_t differ = 0, only = 0;
    list[0] = 0;
    for (uint32_t i = 0; i < count; i++) {
        uint32_t a, h, j = 0;
        memcpy(&a, d + 10 + 8 * i, 4); memcpy(&h, d + 14 + 8 * i, 4);
        while (j < p->count && p->addr[j] != a) j++;
        if (j == p->count) { only++; continue; }
        if (p->hash[j] == h) continue;
        if (differ++ < 12 && at + 60 < sizeof list) at += (size_t)snprintf(list + at, sizeof list - at, "%s%08x (%s)", at ? ", " : "", a, region_name(a));
    }
    fprintf(stderr, "[net] where they differ (VBlank %u): %u of %u pages%s%s%s; %u only in one of them\n", n, differ, count,
            differ ? ": " : "", list, differ > 12 ? ", ..." : "", only + (p->count > count ? p->count - count : 0));
}
static void compare(uint32_t n) {
    const Part *a = &S.mine[n % RING], *b = &S.theirs[n % RING];
    if (!a->have || !b->have || a->n != n || b->n != n || a->hash == b->hash || S.drifted) return;
    S.drifted = 1;
    fprintf(stderr, "[net] the two games differ (VBlank %u, part %u of 64)\n", n, n % 64);
    if (!S.host) { const uint8_t m = M_DRIFT; send_ctrl(&m, 1); send_pages(n); }
}
static void got_inputs(const uint8_t *d, int n) {
    if (n < 20 || d[1] != S.epoch || (S.phase != NET_PLAYING && S.phase != NET_STARTING && S.phase != NET_SENDING)) return;
    uint32_t have, first, pn, ph; const uint32_t count = d[2];
    memcpy(&have, d + 4, 4); memcpy(&first, d + 8, 4); memcpy(&pn, d + 12, 4); memcpy(&ph, d + 16, 4);
    if (n < (int)(20 + count * PACKED)) return;
    if (have > S.l_acked && have <= S.l_have) S.l_acked = have;
    if (first <= S.r_have && first + count > S.r_have && first + count - S.r_have < RING / 2) {
        for (uint32_t i = S.r_have - first; i < count; i++) get_frame(d + 20 + i * PACKED, &S.r[(first + i) % RING]);
        S.r_have = first + count;
        pthread_cond_broadcast(&NC);
    }
    if (d[3]) { S.theirs[pn % RING] = (Part){ pn, ph, 1 }; compare(pn); }
}
/* The pages the GPU writes its pictures into, outside video memory (a target in the game's memory, a copy of one): each
   computer's GPU draws its own way (a PC's and a Mac's differed in one such page as a world map came, 2026-12-17), and
   the game draws them, it does not play by them. Noted as the game's GPU commands run (in step mode, in its frame: the
   same pages on both, in the same VBlank), from each load of the host's game. */
static uint8_t gpu_pages[0x20000000u >> 15];
void coop_net_gpu_pages(uint32_t addr, uint32_t len) {
    if (!len || addr >= 0x1f000000u || addr >= 0x20000000u - len) return;   /* (video memory is left out anyway) */
    for (uint32_t p = addr >> 12; p <= (addr + len - 1) >> 12; p++) __atomic_fetch_or(&gpu_pages[p >> 3], (uint8_t)(1u << (p & 7)), __ATOMIC_RELAXED);
}
static int gpu_page(uint32_t a) { return (__atomic_load_n(&gpu_pages[a >> 15], __ATOMIC_RELAXED) >> ((a >> 12) & 7)) & 1; }

/* a 64th of the game's memory each VBlank: every page of it each second (not its code, nor the pictures: step.c, and the
   GPU's above) */
static uint32_t memory_part(uint32_t n) {
    extern uint32_t g_text_lo, g_text_hi;
    uint32_t base[256], size[256], st[256], page = 0;
    const int k = k_region_list(base, size, st, 256);
    uint64_t h = n;
    if (!pages) pages = calloc(PRING, sizeof *pages);
    Pages *p = pages ? &pages[n % PRING] : NULL;
    if (p) { p->n = n; p->count = 0; }
    for (int i = 0; i < k; i++)
        for (uint32_t o = 0; o < size[i]; o += 4096, page++) {
            const uint32_t a = base[i] + o;
            if (page % 64 != n % 64 || (a >= g_text_lo && a < g_text_hi) || (a >= 0x1f000000u && a < 0x1ff00000u) || gpu_page(a)) continue;
            const uint64_t ph = hash_bytes(g_mem + a, 4096);
            h = (h ^ ph) * 0xff51afd7ed558ccdull; h ^= h >> 29;
            if (p && p->count < PMAX) { p->addr[p->count] = a; p->hash[p->count++] = (uint32_t)(ph ^ ph >> 32); }
        }
    return (uint32_t)(h ^ h >> 32);
}
static int exchange(uint32_t n, const PadFrame *mine, PadFrame both[2]) {   /* step.c, at each VBlank */
    {   static long spoil = -2; if (spoil == -2) { const char *e = getenv("PWR_NET_DESYNC"); spoil = e && *e ? atol(e) : -1; }
        if (spoil >= 0 && (long)n == spoil && !S.host) { uint32_t base[256], size[256], st[256]; const int k = k_region_list(base, size, st, 256);
            for (int i = 0; i < k; i++) if (base[i] >= 0x14000000u && size[i] > 0x100000u) { wr32(base[i] + size[i] - 4096, rd32(base[i] + size[i] - 4096) ^ 1u); fprintf(stderr, "[net] (a test) a word changed here\n"); break; } spoil = -1; } }
    const uint32_t part = memory_part(n);
    pthread_mutex_lock(&N);
    if (S.phase == NET_PLAYING) {
        S.l[(n + S.delay) % RING] = *mine; S.l_have = n + S.delay + 1;
        S.mine[n % RING] = (Part){ n, part, 1 }; S.last_part = n; compare(n);
        send_inputs();
        const double t0 = now_s(); double sent = t0;
        while (S.phase == NET_PLAYING && S.r_have <= n) {
            struct timespec ts; clock_gettime(CLOCK_REALTIME, &ts); ts.tv_nsec += 5000000; if (ts.tv_nsec >= 1000000000L) { ts.tv_sec++; ts.tv_nsec -= 1000000000L; }
            pthread_cond_timedwait(&NC, &N, &ts);
            const double t = now_s();
            S.stalled = t - t0;
            if (t - sent > 0.02) { send_inputs(); sent = t; }
        }
        S.stalled = 0;
    }
    const int on = S.phase == NET_PLAYING;
    if (on) { both[S.host ? 0 : 1] = S.l[n % RING]; both[S.host ? 1 : 0] = S.r[n % RING]; }
    pthread_mutex_unlock(&N);
    return on;
}

/* ---- the other copy's messages (under N) ---- */
static void start_sending(void) {   /* the host: the game is held, then sent */
    drop_game();
    S.phase = NET_SENDING; S.op = OP_TAKE; S.tries = 0;
    say("Your friend is here: sending them the game...");
}
static void got_ctrl(const uint8_t *d, int n) {
    switch (d[0]) {
    case M_HELLO: {
        if (!S.host || S.phase != NET_CONNECTING) break;
        char info[64]; room_info(info);
        if (n < 2 || d[n - 1] || strcmp((const char *)d + 1, info)) { finish("Your friend's 3DNewLand is another version, or their game is another release (USA, Europe...) or has other game mods: both need the same.", 1); break; }
        S.pings = S.nrtt = 0; S.ping_at = 0;
        S.phase = NET_SENDING;   /* (the ping first: net_tick) */
        S.op = OP_NONE; drop_game();
        say("Your friend is here: sending them the game...");
        break; }
    case M_PING: if (n == 9) { uint8_t m[9]; memcpy(m, d, 9); m[0] = M_PONG; send_ctrl(m, 9); } break;
    case M_PONG: if (n == 9) { double t; memcpy(&t, d + 1, 8); const double r = now_s() - t; if (r >= 0 && r < 10) { S.rtt[S.nrtt < 16 ? S.nrtt++ : 15] = r; } } break;
    case M_OFFER: {
        if (S.host || n < 20) break;
        uint32_t total; memcpy(&total, d + 4, 4);
        if (total < 12 || total > (256u << 20) || d[2] < 1 || d[2] > 60) { finish("Your friend's game couldn't be read.", 1); break; }
        drop_game();
        S.epoch = d[1]; S.delay = d[2]; memcpy(&S.msg_hash, d + 8, 8); memcpy(&S.rules, d + 16, 4);
        rings_reset();
        S.msg = malloc(total); S.msg_n = total; S.got = 0;
        if (!S.msg) { finish("There isn't enough memory for your friend's game.", 1); break; }
        S.phase = NET_SENDING;
        if (!S.own) { S.op = OP_KEEP; S.tries = 0; }
        say("Receiving your friend's game...");
        pthread_cond_broadcast(&NC);
        break; }
    case M_CHUNK: {
        if (S.host || !S.msg || n < 6) break;
        uint32_t off; memcpy(&off, d + 1, 4);
        const size_t len = (size_t)n - 5;
        if (off != S.got || len > S.msg_n - S.got) break;
        memcpy(S.msg + off, d + 5, len); S.got += len;
        uint8_t m[5]; m[0] = M_GOT; const uint32_t g = (uint32_t)S.got; memcpy(m + 1, &g, 4); send_ctrl(m, 5);
        break; }
    case M_GOT: if (S.host && n == 5) { uint32_t g; memcpy(&g, d + 1, 4); if (g >= S.got && g <= S.msg_n) S.got = g; } break;
    case M_READY: if (S.host && S.phase == NET_SENDING && n == 2 && d[1] == S.epoch) { const uint8_t m[2] = { M_GO, S.epoch }; send_ctrl(m, 2); S.phase = NET_STARTING; S.op = OP_PUT; } break;
    case M_GO: if (!S.host && S.ready && n == 2 && d[1] == S.epoch) { S.phase = NET_STARTING; S.op = OP_PUT; } break;
    case M_DRIFT: if (S.host) S.drifted = 1; break;
    case M_PAGES: if (S.host) got_pages(d, n); break;
    case M_BYE: finish(S.phase == NET_PLAYING ? "Your friend left the game." : n > 2 && !d[n - 1] ? (const char *)d + 1 : "Your friend left.", 0); break;
    }
}

/* ---- the public list ---- */
static void lobby_rooms(const char *j) {   /* {t: "rooms", rooms: [{code, name, players, max, info}]}: those a copy like this joins */
    const char *p = strstr(j, "\"rooms\":[");
    if (!p) return;
    char want[64]; room_info(want);
    nrooms = 0;
    for (p += 9; *p && *p != ']' && nrooms < (int)(sizeof rooms / sizeof *rooms);) {
        const char *o = strchr(p, '{');
        if (!o) break;
        const char *x = o; int quoted = 0;   /* (the object's end, past what its strings hold) */
        for (; *x; x++) {
            if (quoted) { if (*x == '\\' && x[1]) x++; else if (*x == '"') quoted = 0; }
            else if (*x == '"') quoted = 1;
            else if (*x == '}') break;
        }
        if (!*x) break;
        char obj[512], info[128] = "";
        const size_t n = (size_t)(x - o + 1) < sizeof obj ? (size_t)(x - o + 1) : sizeof obj - 1;
        memcpy(obj, o, n); obj[n] = 0;
        CoopNetRoom r; memset(&r, 0, sizeof r);
        if (json_str(obj, "code", r.code, sizeof r.code) && strlen(r.code) == 6 && json_str(obj, "info", info, sizeof info) && !strcmp(info, want)) {
            if (!json_str(obj, "name", r.name, sizeof r.name) || !r.name[0]) snprintf(r.name, sizeof r.name, "Player");
            for (char *c = r.name; *c; c++) if ((unsigned char)*c < 0x20) *c = ' ';
            r.players = (int)json_int(obj, "players", 1); r.max = (int)json_int(obj, "max", 2);
            rooms[nrooms++] = r;
        }
        p = x + 1;
    }
    lobby_list_at = now_s();
}
static void lobby_close(void) { if (lobby) nr_ws_close(lobby); lobby = 0; lobby_open = 0; nrooms = 0; }
static void lobby_tick(double t) {   /* under N: open while asked for (the menu's page, every frame), with no session */
    if (seeking && S.phase != NET_OFF) seeking = 0;
    if (seeking) {   /* Join any public room: from a list that came after it was chosen */
        int best = -1;
        for (int i = 0; lobby_list_at > seek_at && i < nrooms; i++)
            if (rooms[i].players < rooms[i].max && (best < 0 || rooms[i].players > rooms[best].players)) best = i;
        if (best >= 0) {
            char code[8]; snprintf(code, sizeof code, "%s", rooms[best].code);
            fprintf(stderr, "[net] a public room (%d of %d players), of %d listed\n", rooms[best].players, rooms[best].max, nrooms);
            seeking = 0; lobby_close();
            join_code(code);
            return;
        }
        if (t - seek_at > 8.0) { seeking = 0; say("No public rooms right now: host one, or try again."); }
        else lobby_wanted = t;
    }
    if (S.phase != NET_OFF || t - lobby_wanted > 2.0) { if (lobby) lobby_close(); return; }
    if (!lobby && t - lobby_made > 5.0) {
        const char *e = getenv("PWR_NET_SERVICE");
        char url[512]; snprintf(url, sizeof url, "%s/v1/lobby?game=" GAME_ID "&proto=1", e && *e ? e : SERVICE_DEFAULT);
        lobby_made = t; lobby_asked = 0; lobby = nr_ws_open(url);
    }
    if (lobby && lobby_open && t - lobby_asked > 4.0) { nr_ws_send(lobby, "{\"t\":\"list\"}"); lobby_asked = t; }
}

/* ---- the network's thread ---- */
static void net_event(const NrEvent *e) {   /* under N */
    if (lobby && e->id == lobby) {
        if (e->kind == NR_WS_OPEN) { lobby_open = 1; lobby_asked = 0; }
        else if (e->kind == NR_WS_TEXT && e->text) lobby_rooms(e->text);
        else if (e->kind == NR_WS_CLOSED) { lobby = 0; lobby_open = 0; }
        return;
    }
    switch (e->kind) {
    case NR_WS_OPEN: if (e->id == S.ws) S.ws_open = 1; break;
    case NR_WS_TEXT: if (e->id == S.ws && e->text) svc_message(e->text); break;
    case NR_WS_CLOSED: if (S.ws && e->id == S.ws) svc_lost(); break;
    case NR_PC_DESC: case NR_PC_CAND: if (S.pc && e->id == S.pc && e->text) signal_out(e->kind == NR_PC_DESC, e->text); break;
    case NR_PC_STATE:
        if (!S.pc || e->id != S.pc) break;
        if (e->value == 4) finish(S.up ? "The connection to your friend was lost." : "The two computers couldn't connect.", 0);
        else if (e->value == 5 && S.up) finish("The connection to your friend was lost.", 0);
        break;
    case NR_CH_OPEN:
        if (!S.pc || e->id != S.pc) break;
        S.ch[e->value & 1] = 1;
        if (S.ch[0] && S.ch[1] && !S.up) {
            S.up = 1; S.heard = now_s();
            char route[16]; int rtt; nr_pc_route(S.pc, route, sizeof route, &rtt);
            fprintf(stderr, "[net] connected in %.0f ms (%s)\n", 1000 * (S.heard - S.pc_at), route[0] ? route : "?");
            if (S.ws) { if (S.host && S.ws_open) nr_ws_send(S.ws, "{\"t\":\"close\"}"); nr_ws_close(S.ws); S.ws = 0; }   /* (the service's part is done) */
            if (!S.host) { uint8_t m[72]; m[0] = M_HELLO; room_info((char *)m + 1); send_ctrl(m, 2 + strlen((char *)m + 1)); }
        }
        break;
    case NR_CH_CLOSED: if (S.pc && e->id == S.pc && e->value == 0 && S.up) finish("The connection to your friend was lost.", 0); break;
    case NR_CH_MSG:
        if (!S.pc || e->id != S.pc || !e->data || e->len < 1) break;
        S.heard = now_s();
        if (e->value == 1 || e->data[0] == M_INPUT) got_inputs(e->data, e->len); else got_ctrl(e->data, e->len);
        break;
    }
}
static void net_tick(void) {   /* under N, every few ms */
    const double t = now_s();
    while (late_first && late_first->at <= t) { Late *l = late_first; late_first = l->next; if (S.pc) nr_pc_send(S.pc, 1, l->d, l->n); free(l); }
    if (S.closing && t >= S.closing_at) { nr_pc_close(S.closing); S.closing = 0; }
    lobby_tick(t);
    if (S.phase == NET_OFF) return;
    if (S.lost_at && !S.ws && t >= S.retry_at) {
        if (t - S.lost_at > 55) { finish("The connection to the room service was lost.", 0); return; }
        char path[200]; snprintf(path, sizeof path, "/v1/host/%s?token=%s&proto=1", S.code, S.token);
        S.retry_at = t + 5; svc_open(path);
    }
    if ((S.phase == NET_OPENING || S.phase == NET_LOOKING) && t - S.ws_at > 15) { finish("The room service didn't answer.", 0); return; }
    if (S.phase == NET_CONNECTING && !S.up && t - S.pc_at > 30) { finish("The two computers couldn't connect.", 0); return; }
    if (S.up && t - S.heard > 12) { finish("The connection to your friend was lost.", 0); return; }
    if (S.up && t - S.ping_at > (S.host && S.phase == NET_SENDING && !S.raw && S.pings < 10 ? 0.05 : 1.0)) {
        uint8_t m[9]; m[0] = M_PING; memcpy(m + 1, &t, 8); send_ctrl(m, 9); S.ping_at = t; S.pings++;
        if (S.phase == NET_PLAYING && S.nrtt == 16) { memmove(S.rtt, S.rtt + 1, 15 * sizeof *S.rtt); S.nrtt = 15; }
        if (S.host && S.phase == NET_SENDING && !S.raw && !S.frozen && S.op == OP_NONE && S.pings >= 10) { S.op = OP_TAKE; S.tries = 0; }
    }
    if (S.host && S.phase == NET_SENDING && S.raw && !S.msg) pack_game();
    if (S.host && S.phase == NET_SENDING && S.msg)
        for (int k = 0; k < 16 && S.sent < S.msg_n && S.sent - S.got < IN_FLIGHT; k++) {
            static uint8_t m[5 + CHUNK];
            const size_t len = S.msg_n - S.sent < CHUNK ? S.msg_n - S.sent : CHUNK; const uint32_t off = (uint32_t)S.sent;
            m[0] = M_CHUNK; memcpy(m + 1, &off, 4); memcpy(m + 5, S.msg + S.sent, len);
            if (!nr_pc_send(S.pc, 0, m, (int)(5 + len))) break;
            S.sent += len;
        }
    {   /* how the sending goes, in the log */
        static double told; static size_t was;
        if (S.phase == NET_SENDING && S.msg && S.got < S.msg_n && t - told >= 2) {
            if (S.got > was) fprintf(stderr, "[net] %.1f of %.1f MB across (%.1f MB/s)\n", S.got / 1048576.0, S.msg_n / 1048576.0, told > 0 && t - told < 4 ? (S.got - was) / 1048576.0 / (t - told) : 0.0);
            told = t; was = S.got;
        }
        if (S.phase != NET_SENDING) was = 0;
    }
    if (!S.host && S.phase == NET_SENDING && S.msg && S.got == S.msg_n && !S.ready && S.own && S.op == OP_NONE) {
        if (unpack_game()) { finish("Your friend's game couldn't be read.", 1); return; }
        S.ready = 1;
        const uint8_t m[2] = { M_READY, S.epoch }; send_ctrl(m, 2);
    }
    if (S.host && S.phase == NET_PLAYING && S.drifted) {   /* the two games differ: the host's is sent again */
        if (t - S.drift_at > 120) S.drifts = 0;
        S.drift_at = t;
        if (++S.drifts > 3) { finish("The two games kept drifting apart, so the session ended.", 1); return; }
        fprintf(stderr, "[net] sending the game again (%d)\n", S.drifts);
        S.loaded = 0;
        start_sending();
        pthread_cond_broadcast(&NC);
    }
}
static void *net_main(void *arg) {
    (void)arg;
    for (;;) {
        const intptr_t w = nr_wake_socket();
        if (w >= 0) {
            fd_set f; FD_ZERO(&f);
#ifdef _WIN32
            FD_SET((SOCKET)w, &f);
#else
            FD_SET((int)w, &f);
#endif
            struct timeval tv = { 0, 4000 };
            select((int)w + 1, &f, NULL, NULL, &tv);
            nr_wake_drain();
        } else { struct timespec d = { 0, 4000000 }; nanosleep(&d, NULL); }
        NrEvent e;
        while (nr_next(&e)) {
            pthread_mutex_lock(&N); net_event(&e); pthread_mutex_unlock(&N);
            free(e.text); free(e.data);
        }
        pthread_mutex_lock(&N); net_tick(); const int on = net_running; pthread_mutex_unlock(&N);
        if (!on) return NULL;
    }
}
static int begin(int host) {   /* under N */
    if (!nr_available() || S.phase != NET_OFF || S.op != OP_NONE) return 0;
    const uint8_t epoch = S.epoch; const int closing = S.closing; const double closing_at = S.closing_at;
    memset(&S, 0, sizeof S);
    S.epoch = epoch; S.closing = closing; S.closing_at = closing_at; S.host = host;
    { const char *e = getenv("PWR_NET_DIRECT"); if (e) direct = atoi(e); }
    if (!net_running) { net_running = 1; if (pthread_create(&net_thread, NULL, net_main, NULL)) { net_running = 0; return 0; } }
    return 1;
}

/* ---- the menu ---- */
void coop_net_host(void) {
    pthread_mutex_lock(&N);
    if (begin(1)) { S.phase = NET_OPENING; say("Opening a room..."); svc_open("/v1/host?game=" GAME_ID "&proto=1"); }
    pthread_mutex_unlock(&N);
}
static void join_code(const char *code) {   /* under N */
    char c[8]; int k = 0;
    for (; *code && k < 6; code++) {
        if ((*code >= '0' && *code <= '9') || (*code >= 'A' && *code <= 'Z')) c[k++] = *code;
        else if (*code >= 'a' && *code <= 'z') c[k++] = (char)(*code - 32);
    }
    c[k] = 0;
    if (k != 6) { if (S.phase == NET_OFF) say("A room code has six letters and digits."); }
    else if (begin(0)) {
        char path[64]; snprintf(path, sizeof path, "/v1/join/%s?proto=1", c);
        snprintf(S.code, sizeof S.code, "%s", c); S.phase = NET_LOOKING; say("Looking for the room..."); svc_open(path);
    }
}
void coop_net_join(const char *code) {
    pthread_mutex_lock(&N);
    seeking = 0;
    join_code(code);
    pthread_mutex_unlock(&N);
}
void coop_net_join_any(void) {
    pthread_mutex_lock(&N);
    if (S.phase == NET_OFF && !seeking && nr_available()) {
        seeking = 1; seek_at = now_s(); lobby_wanted = seek_at; lobby_asked = 0;
        if (!lobby) lobby_made = -100;   /* (the list asked for now: open at once, or asked again at once) */
        say("");
        fprintf(stderr, "[net] looking for a public room\n");
        if (!net_running) { net_running = 1; if (pthread_create(&net_thread, NULL, net_main, NULL)) { net_running = 0; seeking = 0; } }
    }
    pthread_mutex_unlock(&N);
}
void coop_net_leave(void) {
    pthread_mutex_lock(&N);
    if (seeking) { seeking = 0; fprintf(stderr, "[net] no longer looking for a public room\n"); }
    if (S.phase != NET_OFF) { finish("Your friend left the game.", 1); say(""); }
    pthread_mutex_unlock(&N);
}
void coop_net_set_direct(int on) { direct = on != 0; }
void coop_net_set_room(const char *name, int listed) {
    /* the name as the room has it: 32 bytes at most, not cut inside a character; no quotes, backslashes or control
       characters (it goes into the service's messages as it is) */
    char n[33]; size_t k = 0;
    for (const unsigned char *p = (const unsigned char *)(name ? name : ""); *p && k < 32; p++) {
        if (*p >= 0x80 && (*p & 0xC0) != 0x80) {   /* a character of several bytes: whole, or not at all */
            size_t len = (*p & 0xE0) == 0xC0 ? 2 : (*p & 0xF0) == 0xE0 ? 3 : 4, i = 1;
            while (i < len && (p[i] & 0xC0) == 0x80) i++;
            if (i < len || k + len > 32) break;
            memcpy(n + k, p, len); k += len; p += len - 1; continue;
        }
        if (*p >= 0x80) continue;   /* (a stray continuation byte) */
        n[k++] = *p < 0x20 || *p == '"' || *p == '\\' || *p == 0x7f ? ' ' : (char)*p;
    }
    while (k && n[k - 1] == ' ') k--;
    n[k] = 0;
    pthread_mutex_lock(&N);
    snprintf(room_name, sizeof room_name, "%s", n[0] ? n : "Player");
    room_listed = listed != 0;
    pthread_mutex_unlock(&N);
}
int coop_net_rooms(CoopNetRoom *out, int most) {
    pthread_mutex_lock(&N);
    int n = 0;
    if (S.phase == NET_OFF && nr_available()) {
        lobby_wanted = now_s();
        if (!net_running) { net_running = 1; if (pthread_create(&net_thread, NULL, net_main, NULL)) net_running = 0; }
        for (; n < nrooms && n < most; n++) out[n] = rooms[n];
    }
    pthread_mutex_unlock(&N);
    return n;
}
int coop_net_busy(void) { return S.phase != NET_OFF || S.op != OP_NONE; }
int coop_net_player(void) { return S.phase != NET_OFF && !S.host; }
void coop_net_status(CoopNetStatus *o) {
    memset(o, 0, sizeof *o);
    o->available = nr_available();
    pthread_mutex_lock(&N);
    o->phase = S.phase; o->host = S.host; o->delay = (int)S.delay; o->stalled = (float)S.stalled;
    snprintf(o->code, sizeof o->code, "%s", S.created || !S.host ? S.code : "");
    snprintf(o->text, sizeof o->text, "%s", S.text);
    o->seeking = seeking;
    if (S.msg_n) o->progress = (float)S.got / (float)S.msg_n;
    if (S.nrtt) { double r = 0; for (int i = S.nrtt > 5 ? S.nrtt - 5 : 0, k = 0; i < S.nrtt; i++) r += (S.rtt[i] - r) / ++k; o->ping_ms = (int)(r * 1000 + 0.5); }
    if (S.pc && S.up) { char route[16]; int rtt; nr_pc_route(S.pc, route, sizeof route, &rtt); o->relayed = !strcmp(route, "relay"); }
    pthread_mutex_unlock(&N);
}

/* ---- the main thread: holding, keeping and loading the game ---- */
static void tests(void) {
    static double host_at = -2, join_at = -2, leave_at = -2; static int done;
    if (host_at == -2) {
        const char *h = getenv("PWR_NET_HOST"), *j = getenv("PWR_NET_JOIN"), *l = getenv("PWR_NET_LEAVE");
        host_at = h && *h ? atof(h) : -1; join_at = j && *j ? atof(j) : -1; leave_at = l && *l ? atof(l) : -1;
    }
    if (host_at < 0 && join_at < 0) return;
    const double t = nl_test_clock(0);
    if (host_at >= 0 && t >= host_at && !(done & 1)) {
        done |= 1;
        const char *pub = getenv("PWR_NET_PUBLIC");
        if (pub && *pub) coop_net_set_room(pub, 1);
        coop_net_host();
    }
    const char *any = getenv("PWR_NET_JOIN_ANY");
    if (join_at >= 0 && t >= join_at && !(done & 2) && any && *any == '1') { done |= 2; coop_net_join_any(); }
    const char *by_name = getenv("PWR_NET_JOIN_LIST");
    if (join_at >= 0 && t >= join_at && !(done & 2) && by_name && *by_name) {   /* from the public list, as the menu does */
        CoopNetRoom r[20]; const int n = coop_net_rooms(r, 20);
        for (int i = 0; i < n; i++) if (!strcmp(r[i].name, by_name)) {
            done |= 2; fprintf(stderr, "[net] (a test) the room \"%s\" found in the public list (%d there)\n", by_name, n);
            coop_net_join(r[i].code); break;
        }
    }
    if (join_at >= 0 && t >= join_at && !(done & 2) && !(by_name && *by_name)) {
        const char *p = getenv("PWR_NET_CODE_FILE"); char c[16] = ""; FILE *f = p ? fopen(p, "r") : NULL;
        if (f) { if (!fgets(c, sizeof c, f)) c[0] = 0; fclose(f); }
        if (strlen(c) >= 6) { done |= 2; coop_net_join(c); }
    }
    if (leave_at >= 0 && t >= leave_at && !(done & 4)) { done |= 4; coop_net_leave(); }
}
void coop_net_frame(void) {
    tests();
    pthread_mutex_lock(&N);
    const int op = S.op, playing = S.phase == NET_PLAYING;
    pthread_mutex_unlock(&N);
    if (playing) nl_coop_rules_hold(S.rules);
    if (op == OP_NONE || k_step()) return;   /* (step mode ends at its next VBlank first) */
    uint8_t *d = NULL; size_t n = 0;
    switch (op) {
    case OP_TAKE: case OP_KEEP:   /* the game held from here on */
        if (nl_state_take(&d, &n)) {
            pthread_mutex_lock(&N);
            if (S.op == op && ++S.tries > 300) finish("The game was too busy to be sent: try again.", 1);
            pthread_mutex_unlock(&N);
            return;
        }
        pthread_mutex_lock(&N);
        S.frozen = 1;
        if (S.op == op) { if (op == OP_TAKE) { S.raw = d; S.raw_n = n; } else { S.own = d; S.own_n = n; } S.op = OP_NONE; d = NULL; }
        pthread_mutex_unlock(&N);
        free(d);
        break;
    case OP_PUT: {
        pthread_mutex_lock(&N);
        if (S.op != op || !S.raw) { pthread_mutex_unlock(&N); return; }
        d = S.raw; n = S.raw_n; S.raw = NULL; S.raw_n = 0; free(S.msg); S.msg = NULL;
        S.frozen = 0; S.loaded = !S.host; S.op = OP_NONE; S.phase = NET_PLAYING; S.heard = now_s();
        step_exchange = exchange;
        say("");
        fprintf(stderr, "[net] playing as %s\n", S.host ? "player 1 (the host)" : "player 2");
        const int host = S.host; const uint32_t rules = S.rules;
        pthread_mutex_unlock(&N);
        nl_coop_session(1);
        /* the host's rules before the game runs a frame: each copy ran its first frames by its player's own settings
           until the next frame here held them (a camera zoom of 0.70 against 1: the games differed at VBlank 2,
           2026-12-17) */
        nl_coop_rules_hold(rules);
        memset(gpu_pages, 0, sizeof gpu_pages);   /* (both load the host's game: each notes the GPU's pages from here) */
        const int bad = nl_state_put(d, n, 1, !host);
        free(d);
        if (bad) { pthread_mutex_lock(&N); finish("Your friend's game couldn't be loaded.", 1); pthread_mutex_unlock(&N); }
        break; }
    case OP_BACK:   /* the guest's own game again */
        pthread_mutex_lock(&N);
        d = S.own; n = S.own_n; S.own = NULL; S.loaded = S.frozen = 0; S.op = OP_NONE; drop_game();
        pthread_mutex_unlock(&N);
        nl_coop_session(0);
        fs_online_saves(0);
        if (d) nl_state_put(d, n, 0, 0);
        free(d);
        break;
    case OP_FREE:
        pthread_mutex_lock(&N);
        S.frozen = 0; S.op = OP_NONE; drop_game(); free(S.own); S.own = NULL;
        pthread_mutex_unlock(&N);
        fs_online_saves(0);
        nl_state_let_go();
        break;
    }
    if (!coop_net_busy()) nl_coop_session(0);
}
void coop_net_shutdown(void) {
    pthread_mutex_lock(&N);
    if (S.phase != NET_OFF) finish("Your friend left the game.", 1);
    const int on = net_running; net_running = 0;
    pthread_mutex_unlock(&N);
    if (on) { struct timespec d = { 0, 100000000 }; nanosleep(&d, NULL); pthread_join(net_thread, NULL); }   /* (the goodbye goes out) */
    nr_shutdown();
}
