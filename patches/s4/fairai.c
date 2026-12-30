/* The computer players attack only towers they have seen. An army that knows of none marches
 * towards an enemy's settlement, whose rough place it knows, and looks around there until a
 * tower comes into sight. Both players of a network game compute this, so it depends on the
 * simulation alone and starts empty with every game or save. */
#include <stdlib.h>
#include <string.h>

#include "addr.h"
#include "mod.h"
#include "peace.h"

#define PLAYERS 16
#define CELL 8                  /* map fields along the side of a cell */
#define GRID 128                /* cells along the side of the largest map */
#define SIGHT 3                 /* cells seen around an own unit or building */
#define SCAN_TICKS 14           /* one second */
#define LEGS 10                 /* places an army looks at before it goes home */
#define LEG_TICKS (8 * 840)     /* an army that does not arrive looks elsewhere */
#define NEAR 24                 /* map fields to a place that count as there */
#define ROUGH 128               /* map fields around the middle of a settlement to look in */
#define FORGET_TICKS (10 * 840) /* land not seen for this long is worth another look */

static uint32_t seen[PLAYERS][GRID][GRID];      /* tick + 1 of the last look, 0 never */
static struct { uint32_t uid, first; } building[0x10000];   /* first time the AI asked for it */
static uint16_t known[0x10000];                 /* a bit per player */
static uint8_t searching[PLAYERS];              /* legs begun, 0 no search */
static uint32_t leg_start[PLAYERS];
static int leg_way[PLAYERS];                    /* map fields still to go at the last order */
static uint8_t blocked[PLAYERS];                /* places given up because no way leads there */
static bool fresh[PLAYERS];                     /* its lists still are those of the save */

/* one player's own setting would drive the two simulations of a network game apart */
static bool on(void) { return RD(RD(GAME_SETTINGS_PTR) + GS_KIND) == GS_KIND_NETWORK || settings_get("fair_ai", 1); }
static uint32_t now_tick(void) { return RD(RD(GAME_STATE_PTR) + GAME_TICK); }
static uint32_t ai_player(uint32_t ai) { return RD(RD(ai + 4) + 0xc) & (PLAYERS - 1); }

/* after a peace the lists hold a friend's towers (peace.c) */
void fairai_forget(uint32_t p) { fresh[p] = true; }

/* A save holds the AI's three lists of targets, towers it never saw among them */
static void forget_saved(uint32_t ai, uint32_t p)
{
    if (!fresh[p])
        return;
    fresh[p] = false;
    for (int i = 0; i < 3; i++)
        WD(ai + AI_TARGET_LISTS + i * AI_TARGET_LIST_SIZE + 4, 0);
}

/* after every tick of the simulation (sync.c) */
void fairai_tick(uint32_t tick)
{
    static uint8_t here[PLAYERS][GRID][GRID];
    if (tick % SCAN_TICKS || !on())
        return;
    memset(here, 0, sizeof here);
    for (uint32_t id = 1; id < 0x10000; id++) {
        uint32_t o = RD(MAP_OBJECTS + id * 4);
        if (!o)
            continue;
        uint32_t kind = RD(o + 0x14) & 0xf;
        if (!(kind >= 2 && kind <= 5) && kind != OBJECT_BUILDING)
            continue;
        uint32_t at = RD(o + 0x18), x = (at & 0xffff) / CELL, y = (at >> 16) / CELL;
        if (x < GRID && y < GRID)
            here[RB(o + 0x20) >> 4][y][x] = 1;
    }
    for (int p = 1; p < PLAYERS; p++)
        for (int y = 0; y < GRID; y++)
            for (int x = 0; x < GRID; x++) {
                if (!here[p][y][x])
                    continue;
                for (int v = y - SIGHT; v <= y + SIGHT; v++)
                    for (int u = x - SIGHT; u <= x + SIGHT; u++)
                        if (u >= 0 && v >= 0 && u < GRID && v < GRID)
                            seen[p][v][u] = tick + 1;
            }
}

MOD_REPLACE(FN_AI_START)
{
    MOD_ORIGINAL(FN_AI_START);
    memset(seen, 0, sizeof seen);
    memset(building, 0, sizeof building);
    memset(known, 0, sizeof known);
    memset(searching, 0, sizeof searching);
    memset(fresh, on(), sizeof fresh);
    rt_log("fair_ai: %s", on() ? "new game" : "off");
}

/* Is this building a target? (id, out: two values), 1 in al */
MOD_REPLACE(FN_AI_TARGET)
{
    uint32_t id = RD(ESP + 4) & 0xffff, out = RD(ESP + 8), p = ai_player(ECX);
    uint32_t b = RD(MAP_OBJECTS + id * 4);
    forget_saved(ECX, p);
    if (b && !at_war(p, RB(b + 0x20) >> 4)) {
        WD(out, 0xffffffffu);
        WD(out + 4, 0xffffffffu);
        MOD_RETURN(8, 0);
        return;
    }
    if (on() && b) {
        uint32_t at = RD(b + 0x18), x = (at & 0xffff) / CELL, y = (at >> 16) / CELL;
        if (building[id].uid != RD(b + 4)) {
            building[id].uid = RD(b + 4);
            building[id].first = now_tick();
            known[id] = 0;
        }
        /* a look at the empty place from before it was built does not count */
        if (x < GRID && y < GRID && seen[p][y][x] && seen[p][y][x] + SCAN_TICKS > building[id].first
            && !(known[id] >> p & 1)) {
            known[id] |= (uint16_t)(1u << p);
            rt_log("fair_ai: tick %u player %u saw building %u at %u,%u", now_tick(), p, id, at & 0xffff, at >> 16);
        }
        if (!(known[id] >> p & 1)) {
            WD(out, 0xffffffffu);
            WD(out + 4, 0xffffffffu);
            MOD_RETURN(8, 0);
            return;
        }
    }
    MOD_ORIGINAL(FN_AI_TARGET);
}

static uint32_t land_at(uint32_t x, uint32_t y)
{
    uint32_t area = RW(RD(MAP_AREAS) + (y * RD(MAP_SIZE) + x) * 2);
    return RD(AREA_LAND + area * 20) & 0xffff;
}

/* An unexplored place on the AI's land within x0..x1, y0..y1, the nearest to from out of a few; 0 none.
 * After places no way led to, any: those near the army are likely out of reach as well. */
static uint32_t unexplored(uint32_t ai, uint32_t p, uint32_t from, int x0, int y0, int x1, int y1)
{
    uint32_t now = now_tick(), best = 0, r = now * 31 + p;
    int size = (int)RD(MAP_SIZE), found = 0, best_way = 0;
    x0 = x0 < 0 ? 0 : x0, y0 = y0 < 0 ? 0 : y0, x1 = x1 > size ? size : x1, y1 = y1 > size ? size : y1;
    if (x0 >= x1 || y0 >= y1)
        return 0;
    for (int i = 0; i < 400 && found < (blocked[p] ? 1 : 4); i++) {
        r = r * 0x6c078965u + 1;
        uint32_t x = (uint32_t)x0 + (r >> 16) % (uint32_t)(x1 - x0);
        r = r * 0x6c078965u + 1;
        uint32_t y = (uint32_t)y0 + (r >> 16) % (uint32_t)(y1 - y0);
        if (x / CELL >= GRID || y / CELL >= GRID || land_at(x, y) != RD(ai + AI_LAND))
            continue;
        uint32_t s = seen[p][y / CELL][x / CELL];
        if (s && now - s < FORGET_TICKS)
            continue;
        int way = abs((int)x - (int)(from & 0xffff)) + abs((int)y - (int)(from >> 16));
        if (!found++ || way < best_way) {
            best_way = way;
            best = y << 16 | x;
        }
    }
    return best;
}

/* Where to look next: around the nearest enemy's settlement, then the other enemies', then anywhere */
static uint32_t place_to_search(uint32_t ai, uint32_t p, uint32_t from)
{
    uint32_t count[PLAYERS] = {0}, sx[PLAYERS] = {0}, sy[PLAYERS] = {0};
    for (uint32_t id = 1; id < 0x10000; id++) {
        uint32_t o = RD(MAP_OBJECTS + id * 4);
        if (!o || (RD(o + 0x14) & 0xf))     /* 0: neither soldier nor tower */
            continue;
        uint32_t q = RB(o + 0x20) >> 4, at = RD(o + 0x18);
        count[q]++, sx[q] += at & 0xffff, sy[q] += at >> 16;
    }
    for (;;) {
        int enemy = 0, best_way = 0, x = 0, y = 0;
        for (int q = 1; q < PLAYERS; q++) {
            if (!count[q] || !at_war(p, (uint32_t)q))
                continue;
            int cx = (int)(sx[q] / count[q]), cy = (int)(sy[q] / count[q]);
            int way = abs(cx - (int)RD(ai + AI_HOME_X)) + abs(cy - (int)RD(ai + AI_HOME_Y));
            if (!enemy || way < best_way)
                enemy = q, best_way = way, x = cx, y = cy;
        }
        if (!enemy)
            return unexplored(ai, p, from, 0, 0, (int)RD(MAP_SIZE), (int)RD(MAP_SIZE));
        uint32_t to = unexplored(ai, p, from, x - ROUGH, y - ROUGH, x + ROUGH, y + ROUGH);
        if (to)
            return to;
        count[enemy] = 0;
    }
}

static uint32_t call(uint32_t fn, uint32_t self, int n, uint32_t a, uint32_t b, uint32_t c)
{
    CPU saved = cpu;
    uint32_t arg[3] = {a, b, c};
    while (n--)
        PUSH32(arg[n]);
    ECX = self;
    guest_call(fn);
    uint32_t r = EAX;
    cpu = saved;
    return r;
}

/* map fields from the nearest squad of the attack to its place; where: that squad's position */
static int way_left(uint32_t agent, uint32_t ai, uint32_t *where)
{
    int best = 0x7fffffff;
    for (uint32_t s = RD(ai + AI_FIGHTING_SQUADS); s; s = RD(s + 0x24)) {
        uint32_t first = RD(s + SQUAD_MEMBERS), o = first ? RD(MAP_OBJECTS + RW(first) * 4) : 0;
        if (!o || (RD(s + 0x38) >> 4 & 0xff) != SQUAD_MARCH)
            continue;
        uint32_t at = RD(o + 0x18);
        int dx = abs((int)(at & 0xffff) - (int)RD(agent + ATTACK_X)), dy = abs((int)(at >> 16) - (int)RD(agent + ATTACK_Y));
        int way = dx > dy ? dx : dy;
        if (way < best)
            best = way, *where = at;
    }
    return best;
}

/* from: where the army is */
static bool next_leg(uint32_t agent, uint32_t ai, uint32_t p, uint32_t from)
{
    uint32_t to = searching[p] < LEGS ? place_to_search(ai, p, from) : 0;
    if (!to)
        return false;
    WD(agent + ATTACK_X, to & 0xffff);
    WD(agent + ATTACK_Y, to >> 16);
    searching[p]++;
    leg_start[p] = now_tick();
    leg_way[p] = way_left(agent, ai, &from);
    rt_log("fair_ai: tick %u player %u searches at %u,%u", now_tick(), p, to & 0xffff, to >> 16);
    return true;
}

/* sends the squads of the attack to its place */
static void march(uint32_t agent, uint32_t ai)
{
    uint32_t to = RD(agent + ATTACK_Y) << 16 | RD(agent + ATTACK_X);
    for (uint32_t s = RD(ai + AI_FIGHTING_SQUADS), next; s; s = next) {
        next = RD(s + 0x24);
        if ((int32_t)RD(s + 0xc) > 0 && (RD(s + 0x38) >> 4 & 0xff) == SQUAD_MARCH)
            call(RD(RD(s) + 0x20), s, 3, SQUAD_MARCH, to, 0);
    }
}

/* Is the army strong enough, and for whom? (player, mode), 1 in al: it goes to ATTACK_X, Y */
MOD_REPLACE(FN_ATTACK_FIND)
{
    uint32_t agent = ECX, mode = RD(ESP + 8), ai = RD(agent + ATTACK_AI), p = ai_player(ai);
    MOD_ORIGINAL(FN_ATTACK_FIND);
    /* ponytail: no search while a tower is known that is too strong */
    if ((EAX & 0xff) || !on() || !RD(ENEMIES + p * 4) || RD(agent + ATTACK_STATE) || (int32_t)RD(ai + AI_TARGETS) > 0
        || (mode && (int32_t)RD(agent + ATTACK_FIGHTERS) < 15))
        return;
    searching[p] = blocked[p] = 0;
    if (next_leg(agent, ai, p, RD(ai + AI_HOME_Y) << 16 | RD(ai + AI_HOME_X)))
        EAX = 1;
}

/* the attack's turn: 0 waits, 1 the army marches, 3 it is there, 2 it fights */
MOD_REPLACE(FN_ATTACK_TURN)
{
    uint32_t agent = ECX, ai = RD(agent + ATTACK_AI), p = ai_player(ai);
    forget_saved(ai, p);
    if (RD(agent + ATTACK_STATE) != 1)
        searching[p] = 0;
    if (searching[p] && !RD(ENEMIES + p * 4)) {        /* peace with everybody: the army goes home */
        searching[p] = 0;
        call(FN_ATTACK_RELEASE, agent, 1, SQUAD_MARCH, 0, 0);
        call(FN_ATTACK_RESET, agent, 0, 0, 0, 0);
        rt_log("fair_ai: tick %u player %u has no enemy left", now_tick(), p);
        MOD_RETURN(8, 0);
        return;
    }
    if (!searching[p]) {
        MOD_ORIGINAL(FN_ATTACK_TURN);
        return;
    }
    int32_t there = (int32_t)call(FN_ATTACK_ARRIVED, agent, 0, 0, 0, 0);
    if (!there) {
        searching[p] = 0;
        call(FN_ATTACK_RESET, agent, 0, 0, 0, 0);
    } else if ((int32_t)RD(ai + AI_TARGETS) > 0 && (call(FN_ATTACK_FIND_ANY, agent, 2, 0, 0, 0) & 0xff)) {
        searching[p] = 0;
        march(agent, ai);
        rt_log("fair_ai: tick %u player %u attacks at %u,%u", now_tick(), p, RD(agent + ATTACK_X), RD(agent + ATTACK_Y));
    } else if (there > 0 || now_tick() - leg_start[p] > LEG_TICKS) {
        /* squads halt on a long way: the same order again while it brings them closer */
        uint32_t at = RD(ai + AI_HOME_Y) << 16 | RD(ai + AI_HOME_X);
        int way = way_left(agent, ai, &at);
        if (there > 0 && way > NEAR && way < leg_way[p] - CELL) {
            leg_way[p] = way;
            march(agent, ai);
            MOD_RETURN(8, 0);
            return;
        }
        /* a place out of reach does not count as looked at */
        if (there > 0 && way > NEAR && blocked[p] < 4 * LEGS)
            blocked[p]++, searching[p]--;
        if (next_leg(agent, ai, p, at))
            march(agent, ai);
        else {
            searching[p] = 0;
            call(FN_ATTACK_RELEASE, agent, 1, SQUAD_MARCH, 0, 0);
            call(FN_ATTACK_RESET, agent, 0, 0, 0, 0);
        }
    }
    MOD_RETURN(8, 0);
}

MOD("fair_ai", 0);
