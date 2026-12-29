/* The Multiplayer screen's Internet button led to Blue Byte's web lobby, which is gone. On a Mac
 * it opens the code exchange for a direct connection (launcher.c, page_meet) and then the game's
 * own LAN screens, whose only other computer is the one at the other end (peer.h). */
#if defined(S4R_MEET)
#include "addr.h"
#include "meet.h"
#include "mod.h"
#include "peer.h"
#include "rt.h"

static bool from_page;

bool internet_connected(void)
{
    MeetInfo i;
    return from_page && peer_link && meet_state(&i) && i.state == MEET_CONNECTED;
}

/* true once the other player is connected; invite: to a saved game that is open here */
bool internet_page(bool invite)
{
    from_page = internet_connected() || video_meet_page(invite);
    return from_page;
}

MOD_REPLACE(FN_MULTIPLAYER_EVENT)
{
    uint32_t number = ARG(0) + 4;
    if (RD(number) == MULTIPLAYER_INTERNET) {
        CPU saved = cpu;
        bool connected = internet_page(false);
        cpu = saved;
        if (!connected)
            MOD_RETURN(4, 1);
        else {
            WD(number, MULTIPLAYER_LAN);
            MOD_ORIGINAL(FN_MULTIPLAYER_EVENT);
        }
        return;
    }
    /* the LAN button means the real one again */
    if (RD(number) == MULTIPLAYER_LAN && from_page) {
        meet_end();
        from_page = false;
    }
    MOD_ORIGINAL(FN_MULTIPLAYER_EVENT);
}

MOD("internet", NULL);
#endif
