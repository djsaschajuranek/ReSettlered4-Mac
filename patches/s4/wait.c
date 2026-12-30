/* Over a direct connection the game waits half an hour for the other player, not 20 seconds:
 * a phone that takes a call stands still, and a removed player cannot come back. */
#include "addr.h"
#include "mod.h"
#include "peer.h"
#include "rt.h"

MOD_REPLACE(FN_NET_WAIT)
{
    static uint32_t own;
    if (!own)
        own = RD(NET_KICK_DELAY);
    WD(NET_KICK_DELAY, peer_link ? 30u * 60 * 1000 : own);
    MOD_ORIGINAL(FN_NET_WAIT);
}

/* Whoever quits while the game waits for a player who is gone leaves at once: the game would look
 * at the confirmed question only in its next tick, which never comes. */
MOD_REPLACE(FN_NET_READY)
{
    static bool leaving;
    uint32_t from = RD(ESP), s = RD(GAME_STATE_PTR);
    if (from == NET_READY_TAKEN && leaving) {
        leaving = false;
        MOD_RETURN(4, 1);
        return;
    }
    MOD_ORIGINAL(FN_NET_READY);
    leaving = from == NET_READY_ASKED && !(EAX & 0xff) && s && RB(s + GAME_LEAVE);
    if (leaving) {
        rt_log("wait: left the game while it waited");
        EAX = 1;
    }
}

/* After Start the host waits until the other computers have logged in, and counts them only when
 * a login comes. With computer players alone none does, and the lobby stood still for the 45
 * seconds of the timeout. It must not run out in another menu either, where no game is set up. So
 * it runs in the lobby only, and not at all for one person. */
static bool alone(uint32_t s)
{
    int persons = 0;
    for (uint32_t i = 0; i < RD(s + GS_SEATS) && i < 8; i++)
        persons += RD(s + GS_SEAT_KIND + 4 * i) == GS_PERSON;
    return persons <= 1;
}

/* the network's turn in each frame of a menu */
MOD_REPLACE(FN_NETWORK_FRAME)
{
    static uint32_t timeout;
    uint32_t s = RD(GAME_SETTINGS_PTR);
    if (!timeout)
        timeout = RD(HOST_LOGIN_TIMEOUT);
    bool lobby = s && RD(ESP) == LOBBY_NETWORK_RETURN;
    WD(HOST_LOGIN_TIMEOUT, !lobby ? 0x7fffffff : alone(s) ? 0 : timeout);
    MOD_ORIGINAL(FN_NETWORK_FRAME);
}

MOD("wait", 0);
