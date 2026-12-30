/* Step mode's VBlanks (step.h): each waits for its time on the host's clock, gets both players' inputs and goes to the game.
 *
 * Tests (PWR_STEP_FAST=1: not held to the host's clock; a save state loaded at PWR_QUICK_LOAD_AT with PWR_STEP=1 starts step mode):
 *   PWR_STEP_SCRIPT=<seed>   both players' inputs from the VBlank's number and the seed: A twice first (into the course a map
 *                            state stands on), then directions, jumps and runs
 *   PWR_STEP_HASH=<n>        every n VBlanks a hash of the game's memory in the log ("[step] vblank 600: ..."): two copies
 *                            compared
 *   PWR_STEP_DUMP=<n>+<n>...:<file> at those VBlanks the hash of each 4 KB page of it in <file>.<start>.<n>, for finding what differs
 *   PWR_STEP_RAW=<lo>-<hi>+...  with PWR_STEP_DUMP: those address spans (hex) as they are, in <file>.raw.<start>.<n> (address,
 *                            length, bytes), for seeing the values that differ, and each thread's sp in <file>.sp.<start>.<n> */
#include "step.h"
#include "cpu.h"
#include "nl/coop_net.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static pthread_mutex_t M = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t C = PTHREAD_COND_INITIALIZER;
static uint32_t allowed, done;   /* VBlanks the host's clock let come, and given */
static unsigned starts;           /* step mode's starts in this run */
static PadFrame mine, second;    /* this computer's input now; the second player's of the VBlank under way */
int (*step_exchange)(uint32_t n, const PadFrame *mine, PadFrame both[2]);

void step_started(void) {
    pthread_mutex_lock(&M);
    allowed = done = 0; starts++;
    memset(&second, 0, sizeof second);
    pthread_mutex_unlock(&M);
    input_restart();
    fprintf(stderr, "[step] step mode on\n");
}
void step_input(void) {
    PadFrame f;
    input_sample(&f);
    pthread_mutex_lock(&M); mine = f; pthread_mutex_unlock(&M);
}
void step_tick(void) {   /* (a game behind does not catch up in a burst: at most two waiting) */
    pthread_mutex_lock(&M);
    if (allowed < done + 2) allowed++;
    pthread_cond_broadcast(&C);
    pthread_mutex_unlock(&M);
}
int step_second(PadFrame *out) {
    if (!k_step()) return 0;
    *out = second;   /* (set between the game's frames: step_frame runs while none of its threads does) */
    return 1;
}

/* ---- tests ---- */
static uint32_t rnd(uint32_t *s) { *s ^= *s << 13; *s ^= *s >> 17; *s ^= *s << 5; return *s; }
static void script_inputs(uint32_t seed, uint32_t n, PadFrame both[2]) {
    static uint32_t state[2], until[2], started;
    static PadFrame now[2];
    memset(both, 0, 2 * sizeof *both);
    if (!started || n == 0) {
        started = 1;
        state[0] = seed * 2654435761u | 1; state[1] = (seed * 40503u + 0x9e3779b9u) | 1;
        until[0] = until[1] = 0; memset(now, 0, sizeof now);
    }
    if (n < 300) { if ((n >= 60 && n < 72) || (n >= 180 && n < 192)) both[0].buttons = 1; return; }   /* A */
    for (int p = 0; p < 2; p++) {
        if (n >= until[p]) {
            static const int16_t way[8][2] = { { 156, 0 }, { 110, 110 }, { 0, 156 }, { -110, 110 }, { -156, 0 }, { -110, -110 }, { 0, -156 }, { 110, -110 } };
            const uint32_t r = rnd(&state[p]), w = (r & 3) ? 1 + (r >> 4) % 3 : (r >> 4) & 7;
            now[p].x = way[w][0]; now[p].y = way[w][1];
            now[p].buttons = ((r >> 8) & 1 ? 2u : 0) | ((r >> 9) & 1 ? 0x800u : 0);   /* B (jump), Y (run) */
            until[p] = n + 24 + ((r >> 16) & 63);
        }
        both[p] = now[p];
    }
}
static uint64_t hash_of(const uint8_t *p, size_t n) {
    uint64_t h = 0x9e3779b97f4a7c15ull ^ n;
    for (; n >= 8; p += 8, n -= 8) { uint64_t v; memcpy(&v, p, 8); h = (h ^ v) * 0xff51afd7ed558ccdull; h ^= h >> 32; }
    return h;
}
static void tests(uint32_t n) {
    static int every = -1; static uint32_t dump_at[16]; static int dumps; static char dump_to[512];
    if (every < 0) {
        const char *e = getenv("PWR_STEP_HASH"), *d = getenv("PWR_STEP_DUMP");
        every = e ? atoi(e) : 0;
        for (char *end; d && dumps < 16; d = end + 1) {
            dump_at[dumps++] = (uint32_t)strtoul(d, &end, 10);
            if (*end == ':') snprintf(dump_to, sizeof dump_to, "%s", end + 1);
            if (*end != '+') break;
        }
    }
    int dump = 0;
    const int hash = every > 0 && n % (uint32_t)every == 0;
    for (int i = 0; i < dumps; i++) if (dump_to[0] && dump_at[i] == n) dump = 1;
    if (!hash && !dump) return;
    static uint32_t addr[8192], size[8192];
    const int k = state_ranges(addr, size, 8192);
    char name[540]; snprintf(name, sizeof name, "%s.%u.%u", dump_to, starts, n);
    FILE *f = dump ? fopen(name, "w") : NULL;
    uint64_t all = 0; size_t bytes = 0;
    for (int i = 0; i < k; i++)
        /* (not the pictures: video memory and frame interpolation's beside it, which each computer draws its own way) */
        for (uint32_t o = addr[i] >= 0x1f000000u && addr[i] < 0x1ff00000u ? size[i] : 0; o < size[i]; o += 4096) {
            const uint32_t a = addr[i] + o;
            const size_t len = size[i] - o < 4096 ? size[i] - o : 4096;
            const uint64_t h = hash_of(g_mem + a, len);
            if (f) fprintf(f, "%08x %016llx\n", a, (unsigned long long)h);
            all = (all ^ h ^ a) * 0xff51afd7ed558ccdull; all ^= all >> 29; bytes += len;
        }
    if (f) { fclose(f); fprintf(stderr, "[step] vblank %u: its pages' hashes written\n", n); }
    const char *raw = dump ? getenv("PWR_STEP_RAW") : NULL;
    if (raw && *raw) {
        snprintf(name, sizeof name, "%s.raw.%u.%u", dump_to, starts, n);
        FILE *r = fopen(name, "wb");
        for (char *end; r; raw = end + 1) {
            const uint32_t lo = (uint32_t)strtoul(raw, &end, 16);
            const uint32_t hi = *end == '-' ? (uint32_t)strtoul(end + 1, &end, 16) : lo;
            for (int i = 0; i < k; i++) {   /* (what of it is there) */
                const uint32_t from = lo > addr[i] ? lo : addr[i], to = hi < addr[i] + size[i] ? hi : addr[i] + size[i], len = to - from;
                if (from < to) { fwrite(&from, 4, 1, r); fwrite(&len, 4, 1, r); fwrite(g_mem + from, 1, len, r); }
            }
            if (*end != '+') break;
        }
        if (r) fclose(r);
        snprintf(name, sizeof name, "%s.sp.%u.%u", dump_to, starts, n);
        uint32_t sp[64]; const int count = k_threads_sp(sp, 64);
        if ((r = fopen(name, "w"))) { for (int i = 0; i < count; i++) fprintf(r, "%08x\n", sp[i]); fclose(r); }
    }
    if (hash) fprintf(stderr, "[step] vblank %u: %016llx (%.1f MB)\n", n, (unsigned long long)all, bytes / 1048576.0);
}

int step_frame(uint32_t n) {
    pthread_mutex_lock(&M);
    static int fast = -1; if (fast < 0) fast = getenv("PWR_STEP_FAST") != NULL;
    static long stop = -1; if (stop < 0) { const char *e = getenv("PWR_STEP_STOP"); stop = e ? atol(e) : 0; }
    if (stop && n == (uint32_t)stop) fprintf(stderr, "[step] stopped at VBlank %u\n", n);
    while ((stop && n >= (uint32_t)stop) || (!fast && allowed <= n)) pthread_cond_wait(&C, &M);   /* (PWR_STEP_STOP=<n>: the game stays there, for pictures of the same moment) */
    const PadFrame local = mine;
    pthread_mutex_unlock(&M);
    PadFrame both[2] = { local };
    static int script = -1; static uint32_t seed;
    if (script < 0) { const char *e = getenv("PWR_STEP_SCRIPT"); script = e != NULL; if (e) seed = (uint32_t)strtoul(e, NULL, 0); }
    if (script) script_inputs(seed, n, both);
    if (step_exchange) {
        const PadFrame own = script ? both[coop_net_player()] : local;
        if (!step_exchange(n, &own, both)) return 0;
    } else if (script) {}
    else input_second_sample(&both[1]);   /* (no one else: the second controller here) */
    tests(n);
    second = both[1];
    /* the menus are the first player's; the second one can pause, and use the stocked item (a touch) */
    PadFrame first = both[0];
    first.buttons |= both[1].buttons & 8u;   /* Start */
    if (!first.touch && both[1].touch) { first.touch = 1; first.tx = both[1].tx; first.ty = both[1].ty; first.buttons |= 1u << 20; }
    input_commit(&first);
    gsp_step_vblank();
    pthread_mutex_lock(&M); done = n + 1; pthread_mutex_unlock(&M);
    return 1;
}
