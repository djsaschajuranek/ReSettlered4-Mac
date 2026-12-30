/* Who gets a good first. Always on: it decides in the lock-step, so both computers of a game need
 * the same rules. */
#include "addr.h"
#include "mod.h"

static uint32_t stock(uint32_t pile) { return 2u * RB(pile + PILE_AMOUNT) + RB(pile + PILE_COMING); }

/* A mine digs with any of the three foods: one full of fish is not hungry for bread. */
static uint32_t larder(uint32_t building)
{
    static const uint32_t food[] = {GOOD_BREAD, GOOD_FISH, GOOD_MEAT};
    uint32_t role = RD(building + BUILDING_ROLE), sum = 0;
    CPU saved = cpu;
    for (int i = 0; i < 3; i++) {
        PUSH32(food[i]);
        ECX = role;
        guest_call(RD(RD(role) + ROLE_PILE_FOR));
        uint32_t pile = EAX ? RD(MAP_OBJECTS + EAX * 4) : 0;
        sum += pile ? stock(pile) : 0;
        cpu = saved;
    }
    return sum;
}

/* The game divides this, times 65536, by the way to the good; the highest gets it. Its own 4000 for
 * each missing unit overflowed for nearly empty piles, of which then the farthest won. At most 32767
 * fits. An empty one outweighs any usual way, the others follow by what they miss and how near. */
MOD_REPLACE(FN_PILE_NEED)
{
    uint32_t pile = ECX, good = RB(pile + PILE_GOOD), have = stock(pile);
    uint32_t building = RD(MAP_OBJECTS + RW(pile + PILE_BUILDING) * 4);
    if (RB(pile + PILE_AMOUNT) + RB(pile + PILE_COMING) >= PILE_FULL) {
        MOD_RETURN(0, 0);
        return;
    }
    if ((good == GOOD_BREAD || good == GOOD_FISH || good == GOOD_MEAT) && building && RD(building) == VT_BUILDING &&
        RW(building + OBJ_TYPE) >= MINE_FIRST && RW(building + OBJ_TYPE) <= MINE_LAST)
        have = larder(building);
    MOD_RETURN(0, !have ? 32000 : have < 16 ? (17 - have) * 60 : 60);
}

/* A producer's pile sent its goods to the nearest storage without asking who waits for them. While
 * a building does, they stay for it, until the pile is full and would stop the producer. */
MOD_REPLACE(FN_TO_STORAGE)
{
    uint32_t pile = ARG(0), queues = RD(ECX + SECTOR_WAITING);
    bool waits = pile && queues && RB(pile + PILE_AMOUNT) < PILE_FULL &&
                 RD(queues + WAITING_SIZE * RB(pile + PILE_GOOD) + WAITING_COUNT);
    if (waits) {
        MOD_RETURN(4, 0);
        return;
    }
    MOD_ORIGINAL(FN_TO_STORAGE);
}

/* On a free cell the game lays any number down as one pile, but a pile has room for eight carriers: the
 * ninth is written over the list's own length, and then the game works on whatever lies behind it. */
MOD_REPLACE(FN_LAY_GOODS)
{
    uint32_t to = ECX, x = ARG(0), y = ARG(1), good = ARG(2), left = ARG(3);
    CPU saved = cpu;
    for (; left > PILE_FULL && left < 1000; left -= PILE_FULL) {
        PUSH32(PILE_FULL);
        PUSH32(good);
        PUSH32(y);
        PUSH32(x);
        ECX = to;
        guest_call(FN_PILE_LAY);
        cpu = saved;
    }
    WD(ESP + 16, left);
    MOD_ORIGINAL(FN_LAY_GOODS);
}

/* Saves from before that rule hold such lists: read aside, where there is room, and dropped. */
static bool spoilt;
typedef struct { uint32_t place, good, n; } Over;
static Over over[512];
static uint32_t nover;

MOD_REPLACE(FN_PILE_USERS_READ)
{
    static uint32_t aside;
    uint32_t list = ECX;
    if (!aside)
        aside = guest_alloc(2048);
    ECX = aside;
    MOD_ORIGINAL(FN_PILE_USERS_READ);
    spoilt = RB(aside + PILE_USERS) > PILE_FULL;
    for (uint32_t i = 0; i <= PILE_USERS; i += 4)
        WD(list + i, spoilt ? 0 : RD(aside + i));
    EAX = list;
}

MOD_REPLACE(FN_PILE_FROM_SAVE)
{
    uint32_t pile = ECX;
    MOD_ORIGINAL(FN_PILE_FROM_SAVE);
    if (spoilt)
        WB(pile + PILE_TAKEN, 0), WB(pile + PILE_COMING, 0);
    if (RB(pile + PILE_AMOUNT) > PILE_FULL) {
        if (nover < sizeof over / sizeof *over)
            over[nover++] = (Over){RD(pile + OBJ_PLACE), RB(pile + PILE_GOOD), RB(pile + PILE_AMOUNT) - PILE_FULL};
        WB(pile + PILE_AMOUNT, PILE_FULL);
    }
}

/* a game or a save begins (peace.c), its piles are not read yet: nothing of one that was given up */
void carriers_new_game(void) { nover = 0; }

/* after a tick of the simulation (sync.c): what lay on them too much, beside them */
void carriers_tick(void)
{
    CPU saved = cpu;
    for (uint32_t i = 0; i < nover; i++)
        for (uint32_t left = over[i].n, n; left; left -= n) {
            n = left < PILE_FULL ? left : PILE_FULL;
            PUSH32(n);
            PUSH32(over[i].good);
            PUSH32(over[i].place >> 16);
            PUSH32(over[i].place & 0xffff);
            ECX = PILES;
            guest_call(FN_PILE_LAY);
            cpu = saved;
        }
    nover = 0;
}

MOD("carriers", 0);
