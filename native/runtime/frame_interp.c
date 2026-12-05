/* Frame interpolation: 90, 120 and 144 FPS from Super Mario 3D Land's 60.
 *
 * The game advances by a fixed step a frame at 60 frames a second (a frame a VBlank in play; its cutscenes and some
 * scenes take two), so it keeps its own rate, and the pictures between are made here: each frame's GPU work for the top screen's left eye is kept
 * (its GX commands from the touch screen's transfer before it to the left eye's transfer, with each command list's bytes,
 * and the PICA state they started from), with the vertex shader's float uniforms at each of its draws. A picture at time t
 * between frame N-1 (t = 0) and frame N (t = 1) is frame N's work run again (gsp.c gsp_fi_replay) with each draw's
 * uniforms (the camera, each model's matrices, the skeletons' bones, the HUD's places) moved from N's toward those of
 * the same draw in N-1: draws are matched by their shader, vertex and index buffers, count, texture and target, in order.
 * The run again draws into shadow copies of the game's render targets (VRAM addresses moved by FI_SHADOW past the 6 MB
 * the 3DS has), so the game's own targets and its next frame's work are left alone, and its left eye's transfer goes to a
 * picture of its own (FI_OUT_VA), which video.c shows in place of the game's framebuffer. The picture shown is one game
 * frame late (17 ms in play): N-1 to N while N+1 is under way. What the CPU moves itself (some particles) moves at the
 * game's rate.
 * A draw whose uniforms jump (a camera cut, a teleport) is drawn as in N. */
#include "frame_interp.h"
#include "pica_int.h"
#include "gpu.h"
#include "state.h"
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

extern V4 pica_vs_cf[96];

typedef struct { uint32_t key[6]; V4 cf[96]; } FiDraw;
typedef struct {
    FiCmd *cmds; int ncmd, capc;
    uint8_t *arena; size_t narena, capa;
    FiDraw *draws; int ndraw, capd;
    int *match; int capm;
    SBuf start;
    double done;
    int ok;
    uint32_t made[64][2]; int nmade;   /* VRAM the frame writes (its targets, its fills', copies' and transfers' outputs) */
} FiFrame;

static FiFrame frames[3];
static int rec_i = 0, cur_i = -1, prev_i = -1;   /* being recorded, the last whole (N), the one before (N-1) */
static int phase;                                /* 0 waiting for a frame's first command, 1 recording, 2 its right eye and touch screen */
static int on;                                   /* interpolation wanted (fi_set_enabled) */
int g_fi_replaying;                              /* gsp.c is running frame N again */
static double fi_t;
static int replay_draw;                          /* the draw of the run again (index into N's) */
static V4 saved_cf[96]; static int overridden;
static unsigned st_pictures, st_draws, st_blended, st_jumps; static double st_ms, st_t, st_begin;   /* fi_stats */
static pthread_mutex_t L = PTHREAD_MUTEX_INITIALIZER;
volatile unsigned g_fi_pictures;                 /* pictures made (video.c presents each) */
static double last_picture_t = -1;
static double period = 1.0 / 60;   /* the time between the game's frames (fi_note_transfer) */

static double now_s(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + t.tv_nsec * 1e-9; }

void fi_set_enabled(int enabled) {
    pthread_mutex_lock(&L);
    if (on != (enabled != 0)) { on = enabled != 0; phase = 0; cur_i = prev_i = -1; rec_i = 0; }
    pthread_mutex_unlock(&L);
    fprintf(stderr, "[settings] frame interpolation %s\n", enabled ? "on" : "off");
}
int fi_enabled(void) { return on; }

static void frame_reset(FiFrame *f) {
    f->ncmd = 0; f->narena = 0; f->ndraw = 0; f->start.n = 0; f->ok = 0; f->nmade = 0;
}
/* VRAM [lo, hi) written by the frame: run again, it goes to the shadow copy; what the frame does not write (the textures
   the game put in VRAM when the course loaded) is read where it is */
static void made_add(FiFrame *f, uint32_t lo, uint32_t hi) {
    if (hi > 0x1F600000u) hi = 0x1F600000u;
    if (lo < 0x1F000000u) lo = 0x1F000000u;
    if (lo >= hi) return;
    for (int i = 0; i < f->nmade; i++) if (f->made[i][0] <= lo && hi <= f->made[i][1]) return;
    if (f->nmade < 64) { f->made[f->nmade][0] = lo; f->made[f->nmade][1] = hi; f->nmade++; }
}
static int made_has(const FiFrame *f, uint32_t va) {
    for (int i = 0; i < f->nmade; i++) if (va >= f->made[i][0] && va < f->made[i][1]) return 1;
    return 0;
}

/* gsp.c, before each GX command the game sent runs (not the runs again): kept while a frame's left eye is recorded */
void fi_note_cmd(const uint32_t w[8], const uint8_t *list) {
    if (!on || g_fi_replaying) return;
    FiFrame *f = &frames[rec_i];
    if (phase == 0) {   /* the frame's first command: the PICA state it starts from */
        frame_reset(f);
        pica_state_save(&f->start);
        phase = 1;
    }
    if (phase != 1) return;
    if (f->ncmd == f->capc) {
        int cap = f->capc ? f->capc * 2 : 256;
        FiCmd *p = realloc(f->cmds, (size_t)cap * sizeof *p); if (!p) { phase = 2; return; }
        f->cmds = p; f->capc = cap;
    }
    FiCmd *c = &f->cmds[f->ncmd++];
    memcpy(c->w, w, sizeof c->w);
    switch (w[0] & 0xff) {   /* what it writes */
    case 0x00: made_add(f, w[2], w[2] + w[3]); break;   /* RequestDma */
    case 0x02: if (w[1]) made_add(f, w[1], w[3]); if (w[4]) made_add(f, w[4], w[6]); break;   /* MemoryFill */
    case 0x03: made_add(f, w[2], w[2] + (w[4] & 0xffff) * (w[4] >> 16) * 4); break;   /* DisplayTransfer */
    case 0x04: made_add(f, w[2], w[2] + w[3] * 2); break;   /* TextureCopy (its gaps: at most twice the bytes) */
    }
    c->off = c->size = 0;
    if ((w[0] & 0xff) == 0x01 && list && w[2] && w[2] <= (8u << 20)) {
        if (f->narena + w[2] > f->capa) {
            size_t cap = f->capa ? f->capa * 2 : (1u << 20);
            while (cap < f->narena + w[2]) cap *= 2;
            uint8_t *p = realloc(f->arena, cap); if (!p) { phase = 2; return; }
            f->arena = p; f->capa = cap;
        }
        memcpy(f->arena + f->narena, list, w[2]);
        c->off = (uint32_t)f->narena; c->size = w[2];
        f->narena += w[2];
    }
}

/* the draws of frame N matched with those of N-1: the same key, in order, the nearest ahead (within 64) */
static void match_frames(FiFrame *n, const FiFrame *p) {
    if (n->capm < n->ndraw) { int *m = realloc(n->match, (size_t)n->ndraw * sizeof *m); if (!m) { n->ndraw = 0; return; } n->match = m; n->capm = n->ndraw; }
    int j = 0;
    for (int i = 0; i < n->ndraw; i++) {
        n->match[i] = -1;
        if (!p) continue;
        for (int k = j; k < p->ndraw && k < j + 64; k++)
            if (!memcmp(n->draws[i].key, p->draws[k].key, sizeof n->draws[i].key)) { n->match[i] = k; j = k + 1; break; }
    }
}

/* gsp.c, after a display transfer the game sent ran: out_dim's height 400 a top screen (the first after the touch
   screen's: the left eye, the end of the frame's recording), 320 the touch screen (the frame's end) */
void fi_note_transfer(uint32_t out_dim) {
    if (!on || g_fi_replaying) return;
    const uint32_t h = out_dim >> 16;
    if (h == 400 && phase == 1) {
        pthread_mutex_lock(&L);
        FiFrame *f = &frames[rec_i];
        f->ok = f->ncmd > 0;
        f->done = now_s();
        if (cur_i >= 0 && frames[cur_i].ok) {   /* the time between the game's frames, smoothed (1/60 s in play) */
            const double gap = f->done - frames[cur_i].done;
            if (gap > 1.0 / 400 && gap < 0.1) period = period * 0.9 + gap * 0.1;
        }
        match_frames(f, cur_i >= 0 && frames[cur_i].ok ? &frames[cur_i] : NULL);
        const int old_prev = prev_i;
        prev_i = cur_i; cur_i = rec_i;
        rec_i = old_prev >= 0 ? old_prev : (cur_i + 1) % 3;
        if (rec_i == cur_i || rec_i == prev_i) for (int k = 0; k < 3; k++) if (k != cur_i && k != prev_i) { rec_i = k; break; }
        pthread_mutex_unlock(&L);
        phase = 2;
    } else if (h == 320) {
        phase = 0;
    }
}

/* pica.c, before each draw: kept while recording; while running N again, its uniforms moved toward N-1's */
static int draw_key(uint32_t key[6]) {
    extern uint32_t pica_regs[];
    key[0] = pica_regs[0x2BA] & 0xffff; key[1] = pica_regs[0x203]; key[2] = pica_regs[0x227];
    key[3] = pica_regs[0x228]; key[4] = pica_regs[0x085]; key[5] = pica_regs[0x11D];
    return 1;
}
void fi_draw_pre(void) {
    overridden = 0;
    if (!on) return;
    if (!g_fi_replaying) {
        if (phase != 1) return;
        FiFrame *f = &frames[rec_i];
        if (f->ndraw == f->capd) {
            int cap = f->capd ? f->capd * 2 : 512;
            FiDraw *p = realloc(f->draws, (size_t)cap * sizeof *p); if (!p) return;
            f->draws = p; f->capd = cap;
        }
        FiDraw *d = &f->draws[f->ndraw++];
        draw_key(d->key);
        {   /* its color and depth buffers */
            extern uint32_t pica_regs[];
            const uint32_t dims = pica_regs[0x11E], w = dims & 0x7ff, h = ((dims >> 12) & 0x3ff) + 1;
            const uint32_t cb = pa_to_va((pica_regs[0x11D] & 0x0fffffffu) << 3), db = pa_to_va((pica_regs[0x11C] & 0x0fffffffu) << 3);
            if (cb) made_add(f, cb, cb + w * h * 4);
            if (db) made_add(f, db, db + w * h * 4);
        }
        memcpy(d->cf, pica_vs_cf, sizeof d->cf);
        return;
    }
    const int i = replay_draw++;
    if (cur_i < 0 || prev_i < 0) return;
    const FiFrame *n = &frames[cur_i], *p = &frames[prev_i];
    if (i >= n->ndraw || n->match[i] < 0 || n->match[i] >= p->ndraw) return;
    const V4 *a = p->draws[n->match[i]].cf, *b = pica_vs_cf;   /* (b: N's own, as the run again set them) */
    /* each vector of four blended on its own, unless it jumps (a camera cut, a teleport, a texture's scroll wrapping, a
       counter): a change of more than 40% of its size (plus 1) between the two frames keeps N's */
    const float k = (float)(1.0 - fi_t);
    int blended = 0, jumped = 0;
    memcpy(saved_cf, pica_vs_cf, sizeof saved_cf);
    for (int r = 0; r < 96; r++) {
        const float *x = &a[r].x, *y = &b[r].x;
        float d = 0.f, m = 0.f;
        for (int c = 0; c < 4; c++) { d = fmaxf(d, fabsf(x[c] - y[c])); m = fmaxf(m, fmaxf(fabsf(x[c]), fabsf(y[c]))); }
        if (d == 0.f) continue;
        if (!isfinite(d) || d > 0.4f * (m + 1.f)) {
            jumped++;
            static int hist = -1; static unsigned counts[96], seen; if (hist < 0) hist = getenv("PWR_FI_JUMPS") != NULL;
            if (hist) { counts[r]++; if (++seen % 20000 == 0) { fprintf(stderr, "fi jumps by register:"); for (int q = 0; q < 96; q++) if (counts[q]) fprintf(stderr, " c%d=%u", q, counts[q]); fprintf(stderr, "\n"); } }
            continue;
        }
        float *o = &pica_vs_cf[r].x;
        for (int c = 0; c < 4; c++) o[c] = y[c] + (x[c] - y[c]) * k;
        blended++;
    }
    st_draws++;
    if (jumped) st_jumps++;
    if (blended) st_blended++;
    overridden = 1;
}
void fi_draw_post(void) {
    if (overridden) { memcpy(pica_vs_cf, saved_cf, sizeof saved_cf); overridden = 0; }
}

/* pica.c, while running N again: a buffer address register (color, depth, a texture's) moved into the shadow VRAM */
uint32_t fi_remap_reg(uint32_t id, uint32_t value) {
    if (!g_fi_replaying) return value;
    switch (id) {
    case 0x11C: case 0x11D: case 0x085: case 0x086: case 0x087: case 0x088: case 0x089: case 0x08A: case 0x095: case 0x09D: {
        const uint32_t pa = (value & 0x0fffffffu) << 3;
        if (pa < 0x18000000u || pa >= 0x18600000u) return value;
        if (id != 0x11C && id != 0x11D && (cur_i < 0 || !made_has(&frames[cur_i], pa - 0x18000000u + 0x1F000000u))) return value;   /* a texture the frame did not make */
        return (value & 0xf0000000u) | (((pa + FI_SHADOW) >> 3) & 0x0fffffffu);
    }
    default: return value;
    }
}
uint32_t fi_remap_va(uint32_t va) {   /* an output of a GX command */
    return g_fi_replaying && va >= 0x1F000000u && va < 0x1F600000u ? va + FI_SHADOW : va;
}
uint32_t fi_remap_src(uint32_t va) {   /* an input: moved only when the frame makes it */
    return g_fi_replaying && va >= 0x1F000000u && va < 0x1F600000u && cur_i >= 0 && made_has(&frames[cur_i], va) ? va + FI_SHADOW : va;
}

/* gsp.c gsp_fi_replay asks for the frame to run again and its moment */
int fi_replay_begin(double t, const uint8_t **arena, const FiCmd **cmds, int *ncmd, const SBuf **start) {
    pthread_mutex_lock(&L);
    if (!on || cur_i < 0 || !frames[cur_i].ok) { pthread_mutex_unlock(&L); return 0; }
    const FiFrame *n = &frames[cur_i];
    *arena = n->arena; *cmds = n->cmds; *ncmd = n->ncmd; *start = &n->start;
    fi_t = t < 0 ? 0 : t > 1 ? 1 : t;
    if (prev_i < 0) fi_t = 1;
    replay_draw = 0;
    g_fi_replaying = 1;
    st_begin = now_s(); st_t += fi_t;
    return 1;   /* (L held until fi_replay_end: the frames stay put) */
}
void fi_replay_end(void) {
    st_ms += (now_s() - st_begin) * 1e3; st_pictures++;
    g_fi_replaying = 0;
    g_fi_pictures++;
    last_picture_t = now_s();
    pthread_mutex_unlock(&L);
}

/* main.c, at each tick: where the picture is between N-1 and N now (by the time between the game's frames): 0..1, -1 none */
double fi_moment(void) {
    pthread_mutex_lock(&L);
    const double done = cur_i >= 0 && frames[cur_i].ok ? frames[cur_i].done : -1;
    pthread_mutex_unlock(&L);
    if (done < 0) return -1;
    const double t = (now_s() - done) / period;
    return t < 0 ? 0 : t > 1 ? 1 : t;
}
int fi_has_picture(void) { return on && g_fi_pictures > 0 && last_picture_t > 0 && now_s() - last_picture_t < 0.25; }

/* main.c's stats: the pictures made since the last call, their draws blended, their time on the GX worker */
void fi_stats(unsigned requests, unsigned missed) {
    if (!on) return;
    pthread_mutex_lock(&L);
    if (st_pictures)
        fprintf(stderr, "[perf] frame interpolation: %u pictures (%u asked, %u not in time), %.1f%% of their matched draws blended (%u jumps), "
                        "%.2f ms each on the GX thread, moments %.2f on average\n", st_pictures, requests, missed,
                st_draws ? 100.0 * st_blended / st_draws : 0.0, st_jumps, st_ms / st_pictures, st_t / st_pictures);
    else fprintf(stderr, "[perf] frame interpolation: no pictures (%u asked)\n", requests);
    st_pictures = st_draws = st_blended = st_jumps = 0; st_ms = st_t = 0;
    pthread_mutex_unlock(&L);
}
