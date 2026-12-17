/* Online co-op (nl/coop_net.c): two copies play one game, the host's, in step (step.h). */
#ifndef NL_COOP_NET_H
#define NL_COOP_NET_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

enum { NET_OFF, NET_OPENING, NET_WAITING, NET_LOOKING, NET_CONNECTING, NET_SENDING, NET_STARTING, NET_PLAYING };
typedef struct {
    int available;       /* built with the relay's library */
    int phase, host;     /* NET_*; this copy hosts */
    char code[8];        /* the room's code (the host's, once it is open) */
    char text[200];      /* what goes on, or why the last session ended ("" nothing to say) */
    float progress;      /* NET_SENDING: how much of the game is across, 0 to 1 */
    int ping_ms, delay;  /* the round trip; how many VBlanks an input takes to act */
    int relayed;         /* through the relay (else straight) */
    float stalled;       /* playing: the seconds the game has waited for the other player by now */
} CoopNetStatus;
void coop_net_status(CoopNetStatus *out);

void coop_net_host(void);                 /* opens a room: a friend joins with its code */
void coop_net_join(const char *code);
void coop_net_leave(void);                /* ends the session, or the attempt */
void coop_net_set_direct(int on);         /* 1: straight when a path works, else through the relay; 0: the relay alone */
int  coop_net_busy(void);                 /* a session or an attempt is on: no save states of the player's */

void coop_net_frame(void);                /* the main loop, every pass: what must be done on its thread */
void coop_net_shutdown(void);             /* the program ends */
int  coop_net_player(void);               /* this copy's player: 0 the host's, 1 the guest's (step.c's test inputs) */

#ifdef __cplusplus
}
#endif
#endif
