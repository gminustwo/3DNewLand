/* Step mode: the game run so that what it does depends on its state and its inputs alone, never on how fast the computer is
 * or which host thread woke first. Two copies that start from one save state and are given the same inputs, VBlank by
 * VBlank, then stay the same through courses, maps, menus and loading: online play (nl/coop_net.c) is built on it.
 *
 * kernel.c: the game's clock stands still while its code runs; when none of its threads can go on, it moves to the next
 * thing due (a sleep's or a wait's end, a timer, the DSP's frame, the VBlank), which wakes threads; the next thread is the
 * ready one of the highest priority, the one ready first among equals. gsp.c: a GX command is run and done within the
 * call that asks for it. step.c: each VBlank waits for its time on the host's clock and for both players' inputs.
 * Off (the normal play), none of it is in the way. It starts with a save state's loading (k_step_want). */
#ifndef NL_STEP_H
#define NL_STEP_H
#include <stdint.h>
#include "input.h"
#ifdef __cplusplus
extern "C" {
#endif

/* kernel.c */
int  k_step(void);                 /* step mode is on */
void k_step_want(int on);          /* the next save state loaded starts in it */
void k_step_end(void);             /* back to the normal clock and scheduling, from any thread; the game goes on */

/* step.c, called by the runtime */
void step_started(void);           /* a state was loaded in step mode: its first VBlank is number 0 */
int  step_frame(uint32_t n);       /* VBlank n is due (no game thread runs, no lock is held): waits, gives the inputs; 0: ends */
void step_input(void);             /* the main loop: this computer's input now */
void step_tick(void);              /* the main loop: one more VBlank may come */
int  step_second(PadFrame *out);   /* the second player's input of this VBlank (1), 0 when step mode is off */

/* gsp.c, dsp.c */
void gsp_step_vblank(void);
void dsp_step(void);

/* state.c: what the game has of its memory (test hashes): [addr, addr + size) each */
int  state_ranges(uint32_t *addr, uint32_t *size, int max);

/* online play (nl/coop_net.c) gives and takes the inputs: 1 with both players' of VBlank n, 0 to end step mode */
extern int (*step_exchange)(uint32_t n, const PadFrame *mine, PadFrame both[2]);

#ifdef __cplusplus
}
#endif
#endif
