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
    int seeking;         /* Join any public room: looking through the public list (no session yet) */
} CoopNetStatus;
void coop_net_status(CoopNetStatus *out);

void coop_net_host(void);                 /* opens a room: a friend joins with its code */
void coop_net_join(const char *code);
void coop_net_join_any(void);             /* the public room with the most players that has room (ties: the first listed),
                                             joined as its code would be; none within 8 s: says so (coop_net_leave stops it) */
void coop_net_leave(void);                /* ends the session, or the attempt */
void coop_net_set_direct(int on);         /* 1: straight when a path works, else through the relay; 0: the relay alone */
void coop_net_set_room(const char *name, int listed);   /* the rooms hosted here: the host's name, in the public list */
typedef struct { char code[8]; char name[36]; int players, max; } CoopNetRoom;
int  coop_net_rooms(CoopNetRoom *out, int most);   /* the public list's rooms a copy like this one can join (asked for
                                                      while this is called, every few seconds); with no session only */
int  coop_net_busy(void);                 /* a session or an attempt is on: no save states of the player's */

void coop_net_frame(void);                /* the main loop, every pass: what must be done on its thread */
void coop_net_shutdown(void);             /* the program ends */
int  coop_net_player(void);               /* this copy's player: 0 the host's, 1 the guest's (step.c's test inputs) */
void coop_net_gpu_pages(uint32_t addr, uint32_t len);   /* pica_vk.c: the GPU writes its pictures there (a target, a copy
                                                           of one): left out of the games' comparison */

#ifdef __cplusplus
}
#endif
#endif
