/* A direct connection between two phones, without a server that passes the packets on.
 * Each side makes a code with its addresses, the players swap the codes in a chat, then
 * both knock at the same time (UDP hole punching). It carries the game's datagrams
 * (meet_play.c), each once and in order, as a cable between two computers would. */
#ifndef S4R_MEET_H
#define S4R_MEET_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct Meet Meet;

typedef enum { MEET_PREPARING, MEET_READY, MEET_SEARCHING, MEET_CONNECTED } MeetState;
typedef enum { MEET_JOINED, MEET_NO_CODE, MEET_OWN_CODE } MeetJoin;

typedef struct {
    MeetState state;
    int searching_s;            /* how long it has been looking for the other side */
    bool code_changed;          /* the addresses differ from those in the last code given out */
    bool one_code;              /* the other side came through before its code was entered */
    bool has_v4, has_v6;        /* an address the internet sees */
    bool v4_symmetric;          /* the network gives every destination another port */
    bool cellular;
    int family;                 /* 4 or 6 once connected */
    bool local;                 /* connected inside one network */
    int rtt_ms, rtt_max_ms;     /* the median and the slowest of the last 30 seconds */
    int sent, lost;             /* over the same time */
    int large_sent, large_lost; /* those of 1200 bytes among them */
} MeetInfo;

Meet *meet_open(void);
void meet_close(Meet *m);
/* The program came back to the front: iOS may have taken the sockets away */
void meet_resume(Meet *m);
/* To be called about 100 times a second: the answer times are only as fine as that */
void meet_tick(Meet *m);
#define MEET_CODE_MAX 420
bool meet_ready(const Meet *m);
bool meet_code(Meet *m, char *out, size_t n);
/* text may be the whole chat message with the code somewhere in it */
MeetJoin meet_join(Meet *m, const char *text);
MeetInfo meet_info(const Meet *m);

/* 1 or 2, the other side has the other number; known once a code was entered */
int meet_number(const Meet *m);
/* What arrives before this is thrown away: the game was not there to hear it */
void meet_start(Meet *m);
/* false: too much is still on its way, the message is lost */
bool meet_send(Meet *m, const void *data, int len);
bool meet_half_full(const Meet *m);
int meet_recv(Meet *m, void *data, int size);   /* -1: nothing there */
/* A piece of speech, sent once: one that gets lost is never asked for again. An older version
 * throws it away. meet_heard runs inside meet_tick. */
void meet_voice(Meet *m, uint32_t seq, const void *data, int len);
extern void (*meet_heard)(uint32_t seq, const void *data, int len);

/* meet_play.c: hands the connection to the game's Winsock (peer.h) and keeps it alive on a
 * thread of its own. The caller must not touch it afterwards. */
void meet_play(Meet *m);
/* The same in the game's own menu (launcher.c, page_meet), where the thread keeps the
 * connection from the start: the player leaves the window to send the code. */
bool meet_begin(void);
void meet_end(void);            /* also after meet_go, once the game left its LAN screens */
bool meet_own_code(char *out, size_t n);
MeetJoin meet_other_code(const char *text);
bool meet_state(MeetInfo *i);   /* false: none is open */
void meet_go(void);
void meet_say(uint32_t seq, const void *data, int len);   /* meet_voice from any thread */
/* For tests on a computer: writes the own code to a file, waits for the other's and plays */
void meet_by_files(const char *own, const char *other);

#endif
