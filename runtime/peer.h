/* One other computer at the end of a direct connection. The Winsock (win32/ws2_32.c) shows it
 * to the game as the only other one of a LAN; NULL without such a connection. */
#ifndef S4R_PEER_H
#define S4R_PEER_H

#include <stdbool.h>

typedef struct {
    int number;                 /* 1 or 2, the other side has the other one */
    unsigned session;           /* another one for every connection */
    void (*send)(const void *data, int len);
    /* as send, but false when the line is half full: for a file, which leaves room for the game */
    bool (*offer)(const void *data, int len);
    int (*recv)(void *data, int size);      /* -1: nothing there */
} PeerLink;

extern const PeerLink *peer_link;

/* Messages between the two programs themselves, on the game's thread: those whose first
 * PEER_PORTS bytes, the ports, are 0. An older version ignores them. */
#define PEER_PORTS 4
extern void (*peer_control)(const void *data, int len);

#endif
