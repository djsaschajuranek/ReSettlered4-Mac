/* The computer players attack only towers they have seen, and judge an enemy by the soldiers they
 * have seen. Before an attack one squad marches towards the enemy's settlement, whose rough place
 * the AI knows, and looks around there; then the AI decides. Both players of a network game compute this, so it depends on the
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
#define LEGS 10                 /* places the scouts look at before they go home */
#define LEG_TICKS (8 * 840)     /* an army that does not arrive looks elsewhere */
#define NEAR 24                 /* map fields to a place that count as there */
#define WAY_WEIGHT 1            /* what a step on the way to a tower weighs against its guard */
#define ROUGH 128               /* map fields around the middle of a settlement to look in */
#define JUDGE_TICKS 840         /* the AI's lists take a while to hold a tower just seen */
#define FORGET_TICKS (10 * 840) /* land not seen for this long is worth another look, and so is an enemy */
#define TRIP_TICKS (10 * 840)   /* the scouts look around for this long */
#define FAILED 5                /* after so many trips that showed too little the AI judges by what it has */
#define WAY_TICKS (30 * 840)    /* and are away for no longer than this */

/* the game's own, for the functions here that run them inside a replacement */
void f_005038e0_orig(void);
void f_00504020_orig(void);

static uint32_t seen[PLAYERS][GRID][GRID];      /* tick + 1 of the last look, 0 never */
static struct { uint32_t uid, first; } building[0x10000];   /* first time the AI asked for it */
static uint16_t known[0x10000];                 /* a bit per player */
static struct { uint32_t uid, by[PLAYERS]; } soldier[0x10000];     /* tick + 1 of the last look at him, 0 never */
static uint32_t looked[PLAYERS][PLAYERS];       /* tick + 1 of the last trip's end that showed something of an enemy */
static uint32_t tried[PLAYERS][PLAYERS];        /* tick + 1 of the last trip's end */
static uint32_t trip[PLAYERS][PLAYERS];         /* tick + 1 from which on looks count: the start of the first trip since `looked` */
static uint8_t failed[PLAYERS][PLAYERS];        /* trips since `looked` that showed too little */
static uint32_t left[PLAYERS];                  /* tick at which the scouts set out */
static uint32_t arrived[PLAYERS];               /* tick at which the scouts came to the first of their places, 0 not yet */
static uint8_t scouted[PLAYERS];                /* the enemy the scouts look at */
static uint32_t decide[PLAYERS];                /* tick at which the AI judges what the scouts saw, 0 none */
static uint8_t searching[PLAYERS];              /* legs begun, 0 no search */
static uint32_t leg_start[PLAYERS];
static int leg_way[PLAYERS];                    /* map fields still to go at the last order */
static uint8_t blocked[PLAYERS];                /* places given up because no way leads there */
static bool fresh[PLAYERS];                     /* its lists still are those of the save */
static bool guard_only;                         /* a target is asked for its guard, not for its place in the list */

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
    for (uint32_t id = 1; id < 0x10000; id++) {
        uint32_t o = RD(MAP_OBJECTS + id * 4), kind = o ? RD(o + 0x14) & 0xf : 0;
        if (kind < 2 || kind > 5 || RD(o) != VT_SETTLER)
            continue;
        if (soldier[id].uid != RD(o + 4)) {
            memset(&soldier[id], 0, sizeof soldier[id]);
            soldier[id].uid = RD(o + 4);
        }
        uint32_t at = RD(o + 0x18), x = (at & 0xffff) / CELL, y = (at >> 16) / CELL;
        for (int p = 1; p < PLAYERS && x < GRID && y < GRID; p++)
            if (seen[p][y][x] == tick + 1)
                soldier[id].by[p] = tick + 1;
    }
}

static bool lately(uint32_t look) { return look && now_tick() - look < FORGET_TICKS; }

/* Has the AI seen enough of an enemy's buildings since its scouts set out? A look from the edge tells nothing of his army: it
 * takes a third, after every trip that failed half as much; after the last of them the AI makes do with nothing.
 * `army` becomes what he may have in all: who has seen a third of the place counts the soldiers there three times, and a
 * place has at least one point of strength for each building, whether soldiers were in sight or not. */
static bool settlement_seen(uint32_t p, uint32_t enemy, uint32_t *army)
{
    uint32_t all = 0, known_ones = 0;
    for (uint32_t id = 1; id < 0x10000; id++) {
        uint32_t o = RD(MAP_OBJECTS + id * 4);
        if (!o || RD(o) != VT_BUILDING || RB(o + OBJ_PLAYER) >> 4 != enemy)
            continue;
        uint32_t at = RD(o + 0x18), x = (at & 0xffff) / CELL, y = (at >> 16) / CELL;
        all++;
        known_ones += x < GRID && y < GRID && seen[p][y][x] >= trip[p][enemy];
    }
    if (army && known_ones)
        *army = all < known_ones * 3 ? *army * all / known_ones : *army * 3;
    if (army && *army < all)
        *army = all;
    return failed[p][enemy] >= FAILED || (known_ones && (known_ones * 3 << failed[p][enemy]) >= all);
}

/* the strength of an enemy's army, judged by the soldiers the AI has seen since its scouts set out */
static uint32_t army_seen(uint32_t p, uint32_t enemy)
{
    uint32_t sum = 0;
    for (uint32_t id = 1; id < 0x10000; id++) {
        uint32_t o = RD(MAP_OBJECTS + id * 4);
        if (o && RD(o) == VT_SETTLER && RD(o + 4) == soldier[id].uid && RB(o + OBJ_PLAYER) >> 4 == enemy && soldier[id].by[p] >= trip[p][enemy])
            sum += RD(STRENGTH_SETTLER + RW(o + OBJ_TYPE) * 4);
    }
    settlement_seen(p, enemy, &sum);
    return sum;
}

MOD_REPLACE(FN_AI_START)
{
    MOD_ORIGINAL(FN_AI_START);
    memset(seen, 0, sizeof seen);
    memset(building, 0, sizeof building);
    memset(known, 0, sizeof known);
    memset(searching, 0, sizeof searching);
    memset(soldier, 0, sizeof soldier);
    memset(looked, 0, sizeof looked);
    memset(tried, 0, sizeof tried);
    memset(trip, 0, sizeof trip);
    memset(failed, 0, sizeof failed);
    memset(decide, 0, sizeof decide);
    memset(fresh, on(), sizeof fresh);
    rt_log("fair_ai: %s", on() ? "new game" : "off");
}

/* Is this building a target? (id, out: two values), 1 in al */
MOD_REPLACE(FN_AI_TARGET)
{
    uint32_t id = RD(ESP + 4) & 0xffff, out = RD(ESP + 8), ai = ECX, p = ai_player(ai);
    uint32_t b = RD(MAP_OBJECTS + id * 4);
    forget_saved(ai, p);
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
    /* the attack takes the least guarded: a long way now counts like a stronger guard */
    if ((EAX & 0xff) && on() && !guard_only) {
        int dx = (int)RW(b + 0x18) - (int)RD(ai + AI_HOME_X), dy = (int)RW(b + 0x1a) - (int)RD(ai + AI_HOME_Y);
        WD(out + 4, RD(out + 4) - (uint32_t)((abs(dx) > abs(dy) ? abs(dx) : abs(dy)) * WAY_WEIGHT));
    }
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

/* a tower of an enemy (0: of any) among those the attack chooses from, 0 none */
static uint32_t known_tower(uint32_t ai, uint32_t enemy)
{
    int32_t n = (int32_t)RD(ai + AI_TARGETS);
    for (int32_t i = 0; i < n && i < 32; i++) {
        uint32_t entry = ai + AI_TARGETS_FIRST + (uint32_t)i * 12, b = RD(MAP_OBJECTS + (RD(entry) & 0xffff) * 4);
        if (b && RD(b + 4) == RD(entry + 4) && (!enemy || RB(b + 0x20) >> 4 == enemy))
            return b;
    }
    return 0;
}

/* the middle of an enemy's settlement or, when he has none, a known tower: y << 16 | x, 0 neither */
static uint32_t settlement(uint32_t ai, uint32_t enemy)
{
    uint32_t count = 0, sx = 0, sy = 0;
    for (uint32_t id = 1; id < 0x10000; id++) {
        uint32_t o = RD(MAP_OBJECTS + id * 4);
        if (!o || (RD(o + 0x14) & 0xf) || RB(o + 0x20) >> 4 != enemy)     /* 0: neither soldier nor tower */
            continue;
        uint32_t at = RD(o + 0x18);
        count++, sx += at & 0xffff, sy += at >> 16;
    }
    uint32_t b = count ? 0 : known_tower(ai, enemy);
    return count ? sy / count << 16 | sx / count : b ? RD(b + 0x18) : 0;
}

static bool beaten(uint32_t q) { return (RD(PLAYER_LOST + q * PLAYER_LOST_SIZE) - PLAYER_LOST_KEY) & 1; }

/* the nearest enemy nobody has looked at lately, one with a known tower before all others, 0 none */
static uint32_t enemy_to_scout(uint32_t ai, uint32_t p)
{
    uint32_t enemy = 0;
    int best_way = 0;
    for (uint32_t q = 1; q <= RD(PLAYER_COUNT) && q < PLAYERS; q++) {
        uint32_t at = at_war(p, q) && !beaten(q) && !lately(looked[p][q]) && !lately(tried[p][q]) ? settlement(ai, q) : 0;
        int way = abs((int)(at & 0xffff) - (int)RD(ai + AI_HOME_X)) + abs((int)(at >> 16) - (int)RD(ai + AI_HOME_Y));
        if (!known_tower(ai, q))
            way += 4 * GRID * CELL;
        if (at && (!enemy || way < best_way))
            enemy = q, best_way = way;
    }
    return enemy;
}

/* Where the scouts look next: around their enemy's settlement */
static uint32_t place_to_search(uint32_t ai, uint32_t p, uint32_t from)
{
    uint32_t at = settlement(ai, scouted[p]);
    int x = (int)(at & 0xffff), y = (int)(at >> 16);
    return at ? unexplored(ai, p, from, x - ROUGH, y - ROUGH, x + ROUGH, y + ROUGH) : 0;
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
    rt_log("fair_ai: tick %u player %u scouts player %u at %u,%u", now_tick(), p, scouted[p], to & 0xffff, to >> 16);
    return true;
}

/* The order to march ends where an army gathers, outside the enemy's land and mostly 45 fields or more from the place.
 * Scouts go on to the place itself. */
static void all_the_way(uint32_t squad, uint32_t to)
{
    call(RD(RD(squad) + SQUAD_VT_GOAL), squad, 1, to, 0, 0);
    WB(squad + SQUAD_STEP, SQUAD_STEP_WALK);
    WB(squad + SQUAD_STEP_NEXT, SQUAD_STEP_THERE);
    WB(squad + SQUAD_IS, SQUAD_IS_WALKING);
}

/* sends the scouts to the place of the attack */
static void march(uint32_t agent, uint32_t ai)
{
    uint32_t to = RD(agent + ATTACK_Y) << 16 | RD(agent + ATTACK_X);
    for (uint32_t s = RD(ai + AI_FIGHTING_SQUADS), next; s; s = next) {
        next = RD(s + 0x24);
        if ((int32_t)RD(s + 0xc) > 0 && (RD(s + 0x38) >> 4 & 0xff) == SQUAD_MARCH) {
            call(RD(RD(s) + 0x20), s, 3, SQUAD_MARCH, to, 0);
            all_the_way(s, to);
        }
    }
}

/* The strength of the squads that attack, as the game counts units in the field: 16 for every point */
static int32_t army(uint32_t ai)
{
    int32_t sum = 0;
    for (uint32_t s = RD(ai + AI_FIGHTING_SQUADS); s; s = RD(s + 0x24)) {
        uint32_t order = RD(s + 0x38) >> 4 & 0xff;
        if (order != SQUAD_MARCH && order != SQUAD_FIGHT)
            continue;
        for (uint32_t m = RD(s + SQUAD_MEMBERS); m; m = RD(m + 0x10)) {
            uint32_t o = RD(MAP_OBJECTS + RW(m) * 4);
            if (o && RD(o) == VT_SETTLER)
                sum += (int32_t)RD(STRENGTH_SETTLER + RW(o + OBJ_TYPE) * 4) * 16;
        }
    }
    return sum;
}

/* how strong the enemy is around a tower, -1 when it is no target */
static int32_t guard(uint32_t ai, uint32_t id)
{
    CPU saved = cpu;
    ESP -= 16;
    uint32_t out = ESP;
    PUSH32(out);
    PUSH32(id);
    ECX = ai;
    guard_only = true;
    guest_call(0x5108a0);
    guard_only = false;
    int32_t g = EAX & 0xff ? -(int32_t)RD(out + 4) : -1;
    cpu = saved;
    return g;
}

/* An army whose tower has fallen went for the next one however few were left. Now it takes only one it can still beat, else it goes home: the others are kept out of the list meanwhile. */
static void next_tower(uint32_t ai)
{
    uint32_t uid[32], n = RD(ai + AI_TARGETS), first = ai + AI_TARGETS_FIRST;
    int32_t mine = army(ai);
    n = (int32_t)n < 0 ? 0 : n > 32 ? 32 : n;
    for (uint32_t i = 0; i < n; i++) {
        uint32_t id = RD(first + i * 12), b = RD(MAP_OBJECTS + (id & 0xffff) * 4);
        uid[i] = RD(first + i * 12 + 4);
        int32_t theirs = b && RD(b + 4) == uid[i] ? guard(ai, id) : -1;
        if (theirs < 0 || theirs > mine)
            WD(first + i * 12 + 4, 0xffffffffu);        /* nobody's: a building that is gone counts as 0 */
    }
    MOD_ORIGINAL(FN_ATTACK_FIND);
    for (uint32_t i = 0; i < n; i++)
        WD(first + i * 12 + 4, uid[i]);
    if (n && !(EAX & 0xff))
        rt_log("fair_ai: tick %u player %u goes home with %d", now_tick(), ai_player(ai), mine);
}

/* A squad that fights takes the nearest tower first, whatever stands there. One too strong for the army, or not seen yet, is left alone
 * unless it is the one the army came for. */
MOD_REPLACE(FN_ATTACK_NEAR)
{
    uint32_t agent = ECX, out = RD(ESP + 12), ai = RD(agent + ATTACK_AI);
    MOD_ORIGINAL(FN_ATTACK_NEAR);
    if (!(EAX & 0xff) || !on() || RD(out) == RD(agent + ATTACK_TARGET))
        return;
    int32_t theirs = guard(ai, RD(out));
    if (theirs >= 0 && theirs <= army(ai))
        return;
    WD(out, 0);
    EAX = 0;
}

/* The original compares its army with all soldiers of an enemy, seen or not. Here he counts with those seen lately, and is
 * out of the question until the scouts have been there. */
static void find_by_sight(uint32_t p)
{
    uint32_t real[PLAYERS], n = RD(PLAYER_COUNT) < PLAYERS ? RD(PLAYER_COUNT) : PLAYERS - 1;
    for (uint32_t q = 1; q <= n; q++) {
        real[q] = RD(ARMY_STRENGTH + q * ARMY_SIZE);
        if (at_war(p, q) && !beaten(q))
            WD(ARMY_STRENGTH + q * ARMY_SIZE, lately(looked[p][q]) ? army_seen(p, q) : 0x7fffffffu);
    }
    MOD_ORIGINAL(FN_ATTACK_FIND);
    for (uint32_t q = 1; q <= n; q++)
        WD(ARMY_STRENGTH + q * ARMY_SIZE, real[q]);
}

/* The trip is over, the scouts turn back or are dead. What they saw counts if it was enough, and the AI makes up its mind;
 * otherwise the enemy stays out of the question. */
static void scouts_judge(uint32_t p)
{
    uint32_t enemy = scouted[p];
    tried[p][enemy] = now_tick() + 1;
    if (settlement_seen(p, enemy, NULL)) {
        looked[p][enemy] = now_tick() + 1;
        decide[p] = now_tick() + JUDGE_TICKS;
        failed[p][enemy] = 0;
    } else if (failed[p][enemy] < FAILED)
        failed[p][enemy]++;
}

/* Is the army strong enough, and for whom? (player, mode), 1 in al: it goes to ATTACK_X, Y */
MOD_REPLACE(FN_ATTACK_FIND)
{
    uint32_t agent = ECX, mode = RD(ESP + 8), ai = RD(agent + ATTACK_AI), p = ai_player(ai);
    if (on() && !mode && RD(agent + ATTACK_STATE)) {
        next_tower(ai);
        return;
    }
    if (!RD(agent + ATTACK_STATE))
        searching[p] = 0;
    if (!on() || !mode)
        MOD_ORIGINAL(FN_ATTACK_FIND);
    else
        find_by_sight(p);
    if ((EAX & 0xff) || !on() || RD(agent + ATTACK_STATE) || (int32_t)RD(agent + ATTACK_FIGHTERS) < 15
        || (!mode && (int32_t)RD(ai + AI_TARGETS) > 0))
        return;
    blocked[p] = 0;
    arrived[p] = 0;
    scouted[p] = (uint8_t)enemy_to_scout(ai, p);
    if (!scouted[p])
        return;
    left[p] = now_tick();
    if (!trip[p][scouted[p]] || looked[p][scouted[p]] >= trip[p][scouted[p]])      /* else the trips before were too short */
        trip[p][scouted[p]] = now_tick() + 1;
    if (next_leg(agent, ai, p, RD(ai + AI_HOME_Y) << 16 | RD(ai + AI_HOME_X)))
        EAX = 1;
    else {      /* nothing left to look at, or no way: what the last minutes showed has to do */
        uint32_t enemy = scouted[p], now = now_tick() + 1;
        if (trip[p][enemy] == now)
            trip[p][enemy] = now > FORGET_TICKS ? now - FORGET_TICKS : 1;
        scouts_judge(p);
    }
}

/* the scouts are one squad */
MOD_REPLACE(FN_ATTACK_SEND)
{
    uint32_t agent = ECX, ai = RD(agent + ATTACK_AI);
    bool scouts = searching[ai_player(ai)];
    if (scouts)
        WD(ESP + 4, 1);
    MOD_ORIGINAL(FN_ATTACK_SEND);
    for (uint32_t s = scouts ? RD(ai + AI_FIGHTING_SQUADS) : 0; s; s = RD(s + 0x24))
        if ((int32_t)RD(s + 0xc) > 0 && (RD(s + 0x38) >> 4 & 0xff) == SQUAD_MARCH)
            all_the_way(s, RD(agent + ATTACK_Y) << 16 | RD(agent + ATTACK_X));
}

static void scouts_end(uint32_t agent, uint32_t p)
{
    uint32_t enemy = scouted[p];
    searching[p] = 0;
    call(FN_ATTACK_RELEASE, agent, 1, SQUAD_MARCH, 0, 0);
    call(FN_ATTACK_RESET, agent, 0, 0, 0, 0);
    rt_log("fair_ai: tick %u player %u %s %u of player %u", now_tick(), p, looked[p][enemy] == now_tick() + 1 ? "knows" : "saw nothing,", army_seen(p, enemy), enemy);
}

/* An enemy attacked. The original strikes back only while no attack is on its way: scouts are not one. */
MOD_REPLACE(FN_ATTACK_BACK)
{
    uint32_t agent = ECX, ai = RD(agent + ATTACK_AI), p = ai_player(ai);
    if (searching[p] && RD(agent + ATTACK_STATE) == 1 && known_tower(ai, RD(ESP + 4)))
        scouts_end(agent, p);       /* called off: they saw too little and may go again */
    MOD_ORIGINAL(FN_ATTACK_BACK);
}

/* The computers differ in when and how they attack, never in what they get: one waits longer and wants to be stronger,
 * one is content with less, one sends more small raids. None attacks before the game's own first minute. With two or three
 * computers no two are alike. */
static const struct { uint32_t wait, raids, need; } character[] = {{10, 10, 120}, {0, 20, 90}, {0, 50, 100}};

static uint32_t character_of(uint32_t p)
{
    uint32_t sum = RD(MAP_SIZE) / 64;
    for (uint32_t q = 1; q <= RD(PLAYER_COUNT) && q < PLAYERS; q++)
        sum += RD(PLAYER_PEOPLE + q * PLAYER_SIZE) * q + (q < p && RD(PLAYER_KIND + q * PLAYER_SIZE) != GS_PERSON);
    return sum % 3;
}

/* the game's own turn with the character's settings in place of the usual ones, which all computers may share */
static void turn_in_character(uint32_t p)
{
    uint32_t set = RD(AI_SETTINGS + p * AI_SETTINGS_SIZE + AI_SETTINGS_ATTACK), was[5], c = character_of(p);
    if (!set) {
        MOD_ORIGINAL(FN_ATTACK_TURN);
        return;
    }
    for (uint32_t i = 0; i < 5; i++)
        was[i] = RD(set + i * 4);
    WD(set + 4, was[1] + character[c].wait);
    WD(set + 8, character[c].raids);
    WD(set + 12, was[3] * character[c].need / 100);
    WD(set + 16, was[4] * character[c].need / 100);
    MOD_ORIGINAL(FN_ATTACK_TURN);
    for (uint32_t i = 1; i < 5; i++)
        WD(set + i * 4, was[i]);
}

/* the attack's turn: 0 waits, 1 the army marches, 3 it is there, 2 it fights */
MOD_REPLACE(FN_ATTACK_TURN)
{
    uint32_t agent = ECX, ai = RD(agent + ATTACK_AI), p = ai_player(ai);
    forget_saved(ai, p);
    if (RD(agent + ATTACK_STATE) != 1)
        searching[p] = 0;
    if (RD(agent + ATTACK_STATE))
        decide[p] = 0;
    if (searching[p] && !at_war(p, scouted[p])) {
        scouts_judge(p);
        scouts_end(agent, p);
        MOD_RETURN(8, 0);
        return;
    }
    if (!searching[p]) {
        if (on() && !RD(agent + ATTACK_STATE)) {
            uint32_t next = RD(agent + ATTACK_NEXT), chance = RD(agent + ATTACK_CHANCE);
            bool now = decide[p] != 0;
            if (now && now_tick() < decide[p]) {
                MOD_RETURN(8, 0);
                return;
            }
            decide[p] = 0;
            if (now) {
                WD(agent + ATTACK_NEXT, 0);
                WD(agent + ATTACK_CHANCE, 0x10000);
            }
            turn_in_character(p);
            if (now && !RD(agent + ATTACK_STATE)) {
                WD(agent + ATTACK_NEXT, next);
                WD(agent + ATTACK_CHANCE, chance);
            }
        } else if (on() && RD(agent + ATTACK_STATE) == 2 && !(call(FN_ATTACK_CHECK_ANY, agent, 1, 1, 0, 0) & 0xff)) {
            /* its squads would go on to any tower nearby, however strong */
            call(FN_ATTACK_RELEASE, agent, 1, SQUAD_FIGHT, 0, 0);
            call(FN_ATTACK_RESET, agent, 0, 0, 0, 0);
            MOD_RETURN(8, 0);
        } else
            MOD_ORIGINAL(FN_ATTACK_TURN);
        return;
    }
    int32_t there = (int32_t)call(FN_ATTACK_ARRIVED, agent, 0, 0, 0, 0);
    if (!there || (known_tower(ai, scouted[p]) && settlement_seen(p, scouted[p], NULL)) || now_tick() - left[p] > WAY_TICKS || (arrived[p] && now_tick() - arrived[p] > TRIP_TICKS)) {
        scouts_judge(p);
        scouts_end(agent, p);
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
        if (way <= NEAR && !arrived[p])
            arrived[p] = now_tick();
        /* a place out of reach does not count as looked at */
        if (there > 0 && way > NEAR && blocked[p] < LEGS)
            blocked[p]++, searching[p]--;
        if (next_leg(agent, ai, p, at))
            march(agent, ai);
        else {
            scouts_judge(p);
            scouts_end(agent, p);
        }
    }
    MOD_RETURN(8, 0);
}

MOD("fair_ai", 0);
