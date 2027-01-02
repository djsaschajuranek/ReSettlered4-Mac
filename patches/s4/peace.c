/* A free game starts in peace: players declare war, offer peace, which then lasts, and the computer
 * players do so too. War is the game's own mask of enemies, which soldiers, ships, towers and
 * spells read live; what goes by the team sees players at peace as one team for the call. Both
 * computers of a network game compute this, so it depends on the simulation and on orders alone. */
#include <SDL3/SDL.h>
#include <string.h>

#include "addr.h"
#include "mod.h"
#include "peace.h"

#define NOTICE TICKS_MINUTE                 /* from a declaration to the war */
#define OFFER_TICKS (2 * TICKS_MINUTE)      /* an offer stands */
#define ANSWER_TICKS 70                     /* a computer player thinks five seconds */
#define AI_QUIET (40 * TICKS_MINUTE)        /* no computer player declares war before */
#define AI_THINKS (5 * TICKS_MINUTE)
#define AI_WAR_LEAST (5 * TICKS_MINUTE)     /* it fights this long before it accepts peace */
#define AI_WAR_LONG (25 * TICKS_MINUTE)     /* and offers peace itself after this */
#define LEAVE_TICKS (2 * TICKS_MINUTE)      /* to call soldiers back from a computer player's land */
#define SEEN 5                              /* seconds they are there before it says so, or gone */
#define SAVED_MARK 0x43414550u              /* "PEAC" */
#define SEASON_MARK 0x53414553u             /* "SEAS", after the terms; missing in older saves */

#define SEASON_TURN 4000u                   /* a year; the save adds it for a game that went on after a victory */

/* what a computer player asks for, the dearest first */
static const uint8_t wanted[] = {GOOD_GOLD_BAR, GOOD_IRON_BAR, GOOD_COAL, GOOD_STONE, GOOD_BOARD};

typedef struct {
    uint32_t until, tribute;
} Demand;

typedef struct {
    uint32_t until, since, offer[2];        /* offers stand until a tick, [0] the lower player's */
} Terms;

static Terms terms[PEACE_PLAYERS][PEACE_PLAYERS];   /* [lower][higher] */
static Demand demands[PEACE_PLAYERS][PEACE_PLAYERS];  /* [who asks][who pays]; a save leaves them out */
static uint32_t leave[PEACE_PLAYERS][PEACE_PLAYERS];  /* [whose soldiers][whose land], a tick; as the demands */
static uint8_t seen[PEACE_PLAYERS][PEACE_PLAYERS];
static uint32_t foes[PEACE_PLAYERS];                /* the masks without any peace */
static uint32_t team[PEACE_PLAYERS];                /* as the game was set up */
static uint32_t mates[PEACE_PLAYERS];               /* people in one team, who may declare war too */
static bool from_save, started, running, dividing;
static bool beaten[PEACE_PLAYERS];
static bool resumed;                        /* a war after the victory: the script no longer looks for the end */
static uint32_t season;

void fairai_forget(uint32_t p);             /* fairai.c */

static uint32_t now_tick(void) { return RD(RD(GAME_STATE_PTR) + GAME_TICK); }
static uint32_t people(uint32_t p) { return RD(PLAYER_PEOPLE + p * PLAYER_SIZE); }
static bool by_computer(uint32_t p) { return RD(PLAYER_KIND + p * PLAYER_SIZE) != GS_PERSON; }
static Terms *of(uint32_t p, uint32_t q) { return p < q ? &terms[p][q] : &terms[q][p]; }
static uint32_t *offer_of(uint32_t from, uint32_t to) { return &of(from, to)->offer[from > to]; }

bool at_war(uint32_t p, uint32_t q) { return q && (RD(ENEMIES + p * 4) >> (q - 1) & 1); }
bool peace_running(void) { return running; }
uint32_t season_start(void) { return season; }
uint32_t peace_until(uint32_t p, uint32_t q) { return of(p, q)->until; }
bool peace_offered(uint32_t from, uint32_t to) { return *offer_of(from, to) > now_tick(); }
uint32_t peace_demand(uint32_t from, uint32_t to) { return demands[from][to].until > now_tick() ? demands[from][to].tribute : 0; }

static bool have_terms(uint32_t p, uint32_t q)
{
    return running && peace_player(p) && peace_player(q) && p != q && ((foes[p] | mates[p]) >> (q - 1) & 1)
        && people(p) != PEOPLE_DARK_TRIBE && people(q) != PEOPLE_DARK_TRIBE;
}

uint32_t peace_leave(uint32_t from, uint32_t to) { return leave[from][to]; }
bool peace_beaten(uint32_t p) { return beaten[p]; }
bool peace_between(uint32_t p, uint32_t q) { return have_terms(p, q) && !beaten[p] && !beaten[q]; }
bool peace_mates(uint32_t p, uint32_t q) { return have_terms(p, q) && (mates[p] >> (q - 1) & 1); }
static bool mates_at_war(uint32_t p, uint32_t q) { return peace_mates(p, q) && !of(p, q)->until; }

/* Takes everybody's strength out of the map's table by team, or puts it in: a count left under the
 * old team would hide him from the towers and soldiers of his new enemies */
static void count_strength(bool in)
{
    CPU saved = cpu;
    for (uint32_t id = 1; id < 0x10000; id++) {
        uint32_t o = RD(MAP_OBJECTS + id * 4), place = RD(STRENGTH_PLACE + id * 4);
        if (!o || (int32_t)place < 0 || !(RB(o + OBJ_STATE) & 0xf))
            continue;
        uint32_t kind = RB(o + OBJ_CLASS), type = RW(o + OBJ_TYPE);
        uint32_t weight = kind & 1 ? RD(STRENGTH_SETTLER + type * 4) : kind & 6 ? RD(STRENGTH_BUILDING + type * 4) : kind & 0x40 ? 1 : 0;
        if (!weight)
            continue;
        PUSH32(in ? weight : 0 - weight);
        PUSH32(RB(o + OBJ_PLAYER) >> 4);
        PUSH32(place >> 20);
        PUSH32(place >> 4 & 0xfff);
        guest_call(FN_STRENGTH_ADD);
        cpu = saved;
    }
}

/* A war inside a team divides it, and peace joins it again: sight, victory and all else that goes
 * by the team follow. Built by the game's own functions, so its tables of members fit. */
static void divide_teams(void)
{
    uint32_t part[PEACE_PLAYERS] = {0}, used = 0;
    bool same = true;
    for (uint32_t p = 1; p < PEACE_PLAYERS; p++)
        used |= 1u << team[p];
    for (uint32_t p = 1; p < PEACE_PLAYERS; p++) {
        if (!team[p])
            continue;
        uint32_t tried = 0, t = team[p];
        /* the first part of its team in which nobody fights it */
        for (uint32_t q = 1; q < p; q++)
            if (team[q] == team[p] && mates_at_war(p, q))
                tried |= 1u << part[q];
        for (uint32_t q = 1; q < p && (tried >> t & 1); q++)
            if (team[q] == team[p] && !(tried >> part[q] & 1))
                t = part[q];
        for (uint32_t n = 1; n < PEACE_PLAYERS && (tried >> t & 1); n++)
            if (!(used >> n & 1))
                t = n;
        part[p] = t;
        used |= 1u << t;
        same = same && t == RD(TEAMS + p * 4);
    }
    if (same)
        return;
    CPU saved = cpu;
    dividing = true;
    count_strength(false);
    guest_call(FN_TEAMS_FORGET);
    for (uint32_t p = 1; p < PEACE_PLAYERS; p++)
        if (part[p]) {
            PUSH32(part[p]);
            PUSH32(p);
            guest_call(FN_TEAM_SET);
            cpu = saved;
        }
    guest_call(FN_TEAMS_BUILD);
    cpu = saved;
    count_strength(true);
    /* the fog keeps the land it once saw through a friend, until that land changes hands */
    if (RD(FOG))
        WB(RD(FOG) + FOG_ANEW, 1);
    dividing = false;
    cpu = saved;
    rt_log("peace: teams %u %u %u %u %u %u %u %u", part[1], part[2], part[3], part[4], part[5], part[6], part[7], part[8]);
}

static void apply(void)
{
    divide_teams();
    for (uint32_t p = 1; p < PEACE_PLAYERS; p++) {
        uint32_t mask = foes[p] | (running ? mates[p] : 0);
        for (uint32_t q = 1; q < PEACE_PLAYERS; q++)
            if (have_terms(p, q) && of(p, q)->until)
                mask &= ~(1u << (q - 1));
        WD(ENEMIES + p * 4, mask);
    }
}

void carriers_new_game(void);            /* carriers.c */
void dark_tribe_new_game(void);          /* dark_tribe.c */

MOD_REPLACE(FN_TEAMS_BUILT)
{
    MOD_ORIGINAL(FN_TEAMS_BUILT);
    if (!dividing)
        carriers_new_game(), dark_tribe_new_game();
    if (!(EAX & 0xff) || dividing)
        return;
    memset(terms, 0, sizeof terms);
    memset(demands, 0, sizeof demands);
    memset(leave, 0, sizeof leave);
    memset(seen, 0, sizeof seen);
    memset(mates, 0, sizeof mates);
    memset(beaten, 0, sizeof beaten);
    from_save = started = running = resumed = false;
    season = 0;
    for (uint32_t p = 0; p < PEACE_PLAYERS; p++)
        foes[p] = p ? RD(ENEMIES + p * 4) : 0, team[p] = p ? RD(TEAMS + p * 4) : 0;
}

static bool won(void) { return RB(RD(GAME_STATE_PTR) + GAME_WON) != 0; }

/* A loaded game has forgotten who was beaten, and after the victory nobody looks again */
static void find_beaten(void)
{
    CPU saved = cpu;
    for (uint32_t p = 1; p <= RD(PLAYER_COUNT) && p < PEACE_PLAYERS; p++) {
        beaten[p] = (RD(PLAYER_LOST + p * PLAYER_LOST_SIZE) - PLAYER_LOST_KEY) & 1;
        if (beaten[p] || !won() || !team[p])
            continue;
        PUSH32(p);
        guest_call(FN_WITHOUT_TOWER);
        beaten[p] = (EAX & 0xff) != 0;
        cpu = saved;
    }
}

/* The victory over the others does not end the game for allies who then turn on each other: it is
 * taken back on every computer, and the last team is looked for again */
static void take_victory_back(void)
{
    uint32_t s = RD(GAME_STATE_PTR), view = RD(GAME_VIEW_PTR);
    WB(s + GAME_WON, 0);
    WD(s + GAME_WINNER, 0);
    WB(STATISTICS_CLOSED, 0);
    for (uint32_t p = 1; p <= RD(PLAYER_COUNT) && p < PEACE_PLAYERS; p++) {
        uint32_t lost = PLAYER_LOST + p * PLAYER_LOST_SIZE;
        if (beaten[p])
            WD(lost, ((RD(lost) - PLAYER_LOST_KEY) | 1) + PLAYER_LOST_KEY);
        WB(PLAYER_ACTIVE + p * PLAYER_SIZE, !beaten[p]);
    }
    resumed = true;
    CPU saved = cpu;
    if (RD(FOG)) {
        PUSH32(0);
        ECX = RD(FOG);
        guest_call(RD(RD(RD(FOG)) + FOG_REVEAL_METHOD));
        cpu = saved;
    }
    if (view && RD(view + VIEW_WON_DIALOG) != 0xffffffffu) {
        PUSH32(RD(view + VIEW_WON_DIALOG));
        PUSH32(RD(GUI_OBJECT));
        guest_call(RD(IMP_GUI_CLOSE_DIALOG));
        cpu = saved;
        WD(view + VIEW_WON_DIALOG, 0xffffffffu);
    }
    rt_log("peace: war after the victory, the game goes on");
}

static void look_for_the_end(void)
{
    CPU saved = cpu;
    guest_call(FN_PLAYERS_LOST_CHECK);
    cpu = saved;
    PUSH32(0);
    PUSH32(0);
    guest_call(FN_GAME_END_CHECK);
    cpu = saved;
}

static void set_until(uint32_t p, uint32_t q, uint32_t until, uint32_t now)
{
    Terms *t = of(p, q);
    if (!t->until != !until)
        t->since = now;
    t->until = until;
    t->offer[0] = t->offer[1] = 0;
    demands[p][q].until = demands[q][p].until = 0;
    fairai_forget(p);
    fairai_forget(q);
    apply();
    if (!until && won() && peace_between(p, q))
        take_victory_back();
}

static void declare_war(uint32_t p, uint32_t q, uint32_t now)
{
    uint32_t until = of(p, q)->until;
    if (!until || until <= now + NOTICE)
        return;
    set_until(p, q, now + NOTICE, now);
    peace_news(NEWS_DECLARED, p, q, 0);
}

static void offer_peace(uint32_t p, uint32_t q, uint32_t now)
{
    if (of(p, q)->until == PEACE_OPEN || *offer_of(p, q) > now || peace_demand(p, q) || peace_demand(q, p))
        return;
    if (*offer_of(q, p) > now) {
        set_until(p, q, PEACE_OPEN, now);
        peace_news(NEWS_PEACE, p, q, 0);
        return;
    }
    *offer_of(p, q) = now + OFFER_TICKS;
    peace_news(NEWS_OFFER, p, q, 0);
}

/* to an offer or a demand: it is off the table */
static void refuse(uint32_t p, uint32_t q)
{
    if (!peace_offered(q, p) && !peace_demand(q, p))
        return;
    *offer_of(q, p) = 0;
    demands[q][p].until = 0;
    peace_news(NEWS_REFUSED, p, q, 0);
}

/* the answer to an offer: peace, but for a tribute */
static void demand(uint32_t p, uint32_t q, uint32_t tribute, uint32_t now)
{
    uint32_t number = TRIBUTE_NUMBER(tribute);
    if (!peace_offered(q, p) || !memchr(wanted, (int)TRIBUTE_GOOD(tribute), sizeof wanted) || !number || number > TRIBUTE_MOST)
        return;
    *offer_of(q, p) = 0;
    demands[p][q] = (Demand){now + OFFER_TICKS, tribute};
    peace_news(NEWS_DEMAND, p, q, tribute);
}

static uint32_t land_owner(uint32_t place)
{
    uint32_t cell = (place >> 16) * RD(MAP_WIDTH) + (place & 0xffff);
    return RD(LANDS + RW(RD(LAND_OF_CELL_PTR) + cell * 2) * LAND_SIZE) & 15;
}

/* a pile of this good on the player's land from which something may go: not what a workshop or a
 * building site waits for, nor what a carrier is on his way to fetch */
static uint32_t to_spare(uint32_t o, uint32_t p, uint32_t good)
{
    if (!o || RB(o + OBJ_CLASS) != OBJ_IS_PILE || RB(o + PILE_GOOD) != good)
        return 0;
    uint32_t kind = RB(o + PILE_KIND), n = RB(o + PILE_AMOUNT), taken = RB(o + PILE_TAKEN);
    if ((kind != PILE_KIND_OUT && kind != PILE_KIND_GROUND && kind != PILE_KIND_STORAGE) || n <= taken || land_owner(RD(o + OBJ_PLACE)) != p)
        return 0;
    return n - taken;
}

uint32_t peace_stock(uint32_t p, uint32_t good)
{
    uint32_t n = 0;
    for (uint32_t id = 1; id < 0x10000; id++)
        n += to_spare(RD(MAP_OBJECTS + id * 4), p, good);
    return n;
}

/* where a player gets goods: at a storage, else at any building */
static uint32_t goods_place(uint32_t p)
{
    uint32_t any = 0;
    for (uint32_t id = 1; id < 0x10000; id++) {
        uint32_t o = RD(MAP_OBJECTS + id * 4);
        if (!o || RD(o) != VT_BUILDING || RB(o + OBJ_PLAYER) >> 4 != p || !(RD(o + OBJ_STATE) & OBJ_FINISHED))
            continue;
        if (RW(o + OBJ_TYPE) == STORAGE)
            return RD(o + OBJ_PLACE);
        if (!any)
            any = RD(o + OBJ_PLACE);
    }
    return any;
}

/* All of it or nothing: out of the storages first, then onto the ground at the other's, where
 * carriers fetch it */
static bool pay(uint32_t p, uint32_t q, uint32_t tribute)
{
    uint32_t good = TRIBUTE_GOOD(tribute), left = TRIBUTE_NUMBER(tribute), place = goods_place(q);
    if (!place || peace_stock(p, good) < left)
        return false;
    CPU saved = cpu;
    for (int storages = 1; storages >= 0; storages--)
        for (uint32_t id = 1; id < 0x10000 && left; id++) {
            uint32_t o = RD(MAP_OBJECTS + id * 4), n = to_spare(o, p, good);
            if (!n || (RB(o + PILE_KIND) == PILE_KIND_STORAGE) != storages)
                continue;
            n = n < left ? n : left;
            PUSH32(n);
            ECX = o;
            guest_call(FN_PILE_TAKE);
            cpu = saved;
            left -= n;
        }
    PUSH32(TRIBUTE_NUMBER(tribute));
    PUSH32(good);
    PUSH32(place >> 16);
    PUSH32(place & 0xffff);
    ECX = PILES;
    guest_call(FN_PILE_LAY);
    cpu = saved;
    return true;
}

static void accept_demand(uint32_t p, uint32_t q, uint32_t now)
{
    uint32_t tribute = peace_demand(q, p);
    if (!tribute)
        return;
    if (!pay(p, q, tribute)) {
        peace_news(NEWS_UNPAID, p, q, tribute);
        return;
    }
    set_until(p, q, PEACE_OPEN, now);
    peace_news(NEWS_PAID, p, q, tribute);
}

/* An order of the player at a computer, over the network when there is one */
void order_send(uint32_t number, uint32_t first, uint32_t second)
{
    static uint32_t event;
    uint32_t manager = RD(NETWORK_MANAGER_PTR);
    if (!manager)
        return;
    if (!event)
        event = guest_alloc(ORDER_SIZE);
    for (uint32_t i = 0; i < ORDER_SIZE; i += 4)
        WD(event + i, 0);
    WD(event, RD(ORDER_VTABLE_PTR));
    WD(event + ORDER_NUMBER, number);
    WD(event + ORDER_FIRST, first);
    WD(event + ORDER_SECOND, second);
    WB(event + ORDER_SENDER, (uint8_t)RD(LOCAL_PLAYER));
    CPU saved = cpu;
    PUSH32(event);
    ECX = manager;
    guest_call(FN_SEND_ORDER);
    cpu = saved;
}

void peace_send(PeaceOrder order, uint32_t to) { order_send(ORDER_DIPLOMACY, (uint32_t)order | to << 8, 0); }

void dark_tribe_order(uint32_t event);  /* dark_tribe.c */

MOD_REPLACE(FN_ORDER)
{
    uint32_t event = ARG(0), what = RD(event + ORDER_FIRST), from = RB(event + ORDER_SENDER), to = what >> 8;
    bool ours = RD(event + ORDER_NUMBER) == ORDER_DIPLOMACY;
    dark_tribe_order(event);
    MOD_ORIGINAL(FN_ORDER);
    if (!ours)
        return;
    uint32_t now = now_tick();
    rt_log("peace: tick %u player %u order %u to %u", now, from, what & 0xff, to);
    if ((what & 0xff) == PEACE_OFF) {
        running = false;
        memset(terms, 0, sizeof terms);
        memset(demands, 0, sizeof demands);
        apply();
    } else if ((what & 0xff) == PEACE_SEASON) {
        season = to % SEASON_TURN;
    } else if (peace_between(from, to & 15)) {
        uint32_t tribute = to >> 4;
        to &= 15;
        if ((what & 0xff) == PEACE_WAR)
            declare_war(from, to, now);
        else if ((what & 0xff) == PEACE_OFFER)
            offer_peace(from, to, now);
        else if ((what & 0xff) == PEACE_ACCEPT && peace_offered(to, from))     /* too late, it is no offer of one's own */
            offer_peace(from, to, now);
        else if ((what & 0xff) == PEACE_REFUSE)
            refuse(from, to);
        else if ((what & 0xff) == PEACE_DEMAND)
            demand(from, to, tribute, now);
        else if ((what & 0xff) == PEACE_PAY)
            accept_demand(from, to, now);
    }
}

/* The computer players: soldiers and buildings of everybody decide */
typedef struct {
    int soldiers[PEACE_PLAYERS], buildings[PEACE_PLAYERS], x[PEACE_PLAYERS], y[PEACE_PLAYERS];
} Census;

static void count_all(Census *c)
{
    memset(c, 0, sizeof *c);
    for (uint32_t id = 1; id < 0x10000; id++) {
        uint32_t o = RD(MAP_OBJECTS + id * 4);
        if (!o)
            continue;
        uint32_t kind = RD(o + 0x14) & 0xf, p = RB(o + 0x20) >> 4, at = RD(o + 0x18);
        if (!peace_player(p))
            continue;
        if (kind >= 2 && kind <= 5)
            c->soldiers[p]++;
        else if (RD(o + 0x14) & 0x2000000)
            c->buildings[p]++, c->x[p] += (int)(at & 0xffff), c->y[p] += (int)(at >> 16);
    }
    for (uint32_t p = 1; p < PEACE_PLAYERS; p++)
        if (c->buildings[p])
            c->x[p] /= c->buildings[p], c->y[p] /= c->buildings[p];
}

/* at war with a computer player, or soon */
static bool attacked(uint32_t q)
{
    for (uint32_t a = 1; a <= RD(PLAYER_COUNT); a++)
        if (peace_between(a, q) && by_computer(a) && of(a, q)->until != PEACE_OPEN && of(a, q)->until <= now_tick() + NOTICE)
            return true;
    return false;
}

/* One war at a time, against somebody no other computer player fights, not much stronger; the
 * nearest. The longer the game, the more likely. */
static void ai_declares(uint32_t a, const Census *c, uint32_t now)
{
    uint32_t best = 0, dice = ((now + a) * 0x6c078965u ^ RD(RD(GAME_STATE_PTR) + GAME_SEED)) >> 16;
    int best_way = 0;
    if (now < AI_QUIET || c->soldiers[a] < 20 || dice % 100 >= (now < 2 * AI_QUIET ? 20 : 35))
        return;
    for (uint32_t q = 1; q <= RD(PLAYER_COUNT); q++) {
        if (!peace_between(a, q) || !c->buildings[q])
            continue;
        if (of(a, q)->until <= now + NOTICE)
            return;
        int dx = c->x[a] - c->x[q], dy = c->y[a] - c->y[q], way = dx * dx + dy * dy;
        if (of(a, q)->until != PEACE_OPEN || attacked(q) || c->soldiers[a] * 5 < c->soldiers[q] * 4 || (best && way >= best_way))
            continue;
        best = q, best_way = way;
    }
    if (best)
        declare_war(a, best, now);
}

/* what a computer player asks for: the dearest the other can pay, more when it is far stronger */
static uint32_t ai_wants(uint32_t a, uint32_t q, const Census *c)
{
    uint32_t number = c->soldiers[a] >= 3 * c->soldiers[q] ? 20 : 10;
    for (size_t i = 0; i < sizeof wanted; i++)
        if (peace_stock(q, wanted[i]) >= number)
            return TRIBUTE(wanted[i], number);
    return 0;
}

/* To an offer or a demand that has stood for a while. The stronger one wants a tribute, and makes
 * peace without one only after a long war with somebody who has nothing; the weaker one pays. */
static void ai_answers(uint32_t a, uint32_t q, uint32_t now)
{
    uint32_t stood = now + OFFER_TICKS - ANSWER_TICKS;
    bool asked = demands[q][a].until == stood;
    if (!asked && *offer_of(q, a) != stood)
        return;
    Census c;
    count_all(&c);
    bool truce = of(a, q)->until != 0;
    uint32_t war = truce ? AI_WAR_LEAST : now - of(a, q)->since;
    if (asked) {
        uint32_t tribute = peace_demand(q, a);
        if ((war >= AI_WAR_LONG || c.soldiers[a] < c.soldiers[q]) && peace_stock(a, TRIBUTE_GOOD(tribute)) >= TRIBUTE_NUMBER(tribute))
            accept_demand(a, q, now);
        else
            refuse(a, q);
        return;
    }
    uint32_t tribute = war >= AI_WAR_LEAST && c.soldiers[a] * 2 >= c.soldiers[q] * 3 ? ai_wants(a, q, &c) : 0;
    if (tribute)
        demand(a, q, tribute, now);
    else if (war >= AI_WAR_LONG || (war >= AI_WAR_LEAST && c.soldiers[a] * 2 < c.soldiers[q] * 3))
        offer_peace(a, q, now);
    else
        refuse(a, q);
}

/* A computer player at peace bears nobody's soldiers on its land: it warns, and declares war when they stay */
static void watch_borders(uint32_t now)
{
    bool there[PEACE_PLAYERS][PEACE_PLAYERS] = {{false}};
    for (uint32_t id = 1; id < 0x10000; id++) {
        uint32_t o = RD(MAP_OBJECTS + id * 4);
        if (!o)
            continue;
        uint32_t kind = RD(o + OBJ_STATE) & 0xf, p = RB(o + OBJ_PLAYER) >> 4, place = RD(o + OBJ_PLACE);
        if (kind < 2 || kind > 5 || !peace_player(p) || (place & 0xffff) >= RD(MAP_WIDTH) || place >> 16 >= RD(MAP_WIDTH))
            continue;
        uint32_t q = land_owner(place);
        if (peace_player(q))
            there[p][q] = true;
    }
    for (uint32_t p = 1; p < PEACE_PLAYERS; p++)
        for (uint32_t q = 1; q < PEACE_PLAYERS; q++) {
            if (!peace_between(p, q) || by_computer(p) || !by_computer(q) || of(p, q)->until != PEACE_OPEN) {
                leave[p][q] = seen[p][q] = 0;
                continue;
            }
            if (there[p][q])
                seen[p][q] += seen[p][q] < SEEN;
            else
                seen[p][q] -= seen[p][q] > 0;
            if (!leave[p][q] && seen[p][q] == SEEN) {
                leave[p][q] = now + LEAVE_TICKS;
                peace_news(NEWS_TRESPASS, q, p, 0);
            } else if (leave[p][q] && !seen[p][q]) {
                leave[p][q] = 0;
                peace_news(NEWS_WITHDRAWN, q, p, 0);
            } else if (leave[p][q] && there[p][q] && now >= leave[p][q]) {
                leave[p][q] = seen[p][q] = 0;
                declare_war(q, p, now);
            }
        }
}

static void start(void)
{
    started = true;
    uint32_t kind = RD(RD(GAME_SETTINGS_PTR) + GS_KIND);
    /* a mission's script counts on its war */
    running = kind == GS_KIND_NETWORK || (kind == GS_KIND_FREE && settings_get("diplomacy", 1));
    if (!running)               /* war all the time: no old peace may come back with the switch */
        memset(terms, 0, sizeof terms);
    rt_log("peace: kind %u, %s, %s", kind, from_save ? "saved" : "new", running ? "on" : "off");
    for (uint32_t p = 1; p < PEACE_PLAYERS; p++)
        for (uint32_t q = 1; q < PEACE_PLAYERS; q++) {
            bool mate = p != q && team[p] && team[p] == team[q] && !by_computer(p) && !by_computer(q);
            if (mate)
                mates[p] |= 1u << (q - 1);
            /* older saves know no terms between mates: a war of theirs has a beginning */
            if (p < q && running && (!from_save || (mate && !terms[p][q].until && !terms[p][q].since)))
                terms[p][q].until = PEACE_OPEN;
        }
    apply();
    find_beaten();
    if (from_save || (kind != GS_KIND_FREE && kind != GS_KIND_NETWORK))
        return;
    /* in the midst of any season; from the clock: the game's own generator starts
     * from the same number every time. The last digits also choose what the land bears (world_places.h). */
    uint32_t roll = (uint32_t)(SDL_GetPerformanceCounter() / 1000), begin = roll % 4 * 1000 + 200 + roll / 4 % 200;
    if (kind == GS_KIND_FREE)
    {
        season = begin;
    }
    else if (RB(RD(GAME_SETTINGS_PTR) + GS_HOST))
        peace_send(PEACE_SEASON, begin);
}

/* after every tick of the simulation (sync.c) */
void peace_tick(uint32_t now)
{
    if (!started) {
        start();
        /* the host's setting counts for both */
        if (running && !settings_get("diplomacy", 1) && RB(RD(GAME_SETTINGS_PTR) + GS_HOST))
            peace_send(PEACE_OFF, 0);
    }
    if (!running)
        return;
    if (now % 14 == 0) {
        find_beaten();
        watch_borders(now);
    }
    if (resumed && !won() && now % 70 == 0)
        look_for_the_end();
    uint32_t n = RD(PLAYER_COUNT);
    for (uint32_t p = 1; p <= n && p < PEACE_PLAYERS; p++)
        for (uint32_t q = 1; q <= n && q < PEACE_PLAYERS; q++) {
            if (!peace_between(p, q))
                continue;
            uint32_t until = of(p, q)->until;
            if (p < q && until && until != PEACE_OPEN) {
                if (now >= until) {
                    set_until(p, q, 0, now);
                    peace_news(NEWS_WAR, p, q, 0);
                } else if (until - now > NOTICE) {
                    /* from a save of a version whose peace ran out */
                    set_until(p, q, PEACE_OPEN, now);
                }
            }
            if (by_computer(p))
                ai_answers(p, q, now);
        }
    if (now % AI_THINKS == 0 && now) {
        Census c;
        count_all(&c);
        for (uint32_t a = 1; a <= n && a < PEACE_PLAYERS; a++) {
            if (!by_computer(a) || !c.buildings[a] || beaten[a])
                continue;
            for (uint32_t q = 1; q <= n && q < PEACE_PLAYERS; q++)
                if (peace_between(a, q) && !of(a, q)->until && now % (2 * AI_THINKS) == 0 && now - of(a, q)->since >= AI_WAR_LONG
                    && c.soldiers[a] < c.soldiers[q])
                    offer_peace(a, q, now);
            ai_declares(a, &c, now);
        }
    }
}

/* What goes by the team: whoever this one is not at war with is in its team for the call */
static void as_one_team(uint32_t p, void (*original)(void))
{
    uint32_t kept[PEACE_PLAYERS];
    for (uint32_t q = 0; q < PEACE_PLAYERS; q++) {
        kept[q] = RD(TEAMS + q * 4);
        if (kept[q] && !at_war(p, q))
            WD(TEAMS + q * 4, RD(TEAMS + p * 4));
    }
    original();
    for (uint32_t q = 0; q < PEACE_PLAYERS; q++)
        WD(TEAMS + q * 4, kept[q]);
}

MOD_REPLACE(FN_TOWER_BESIDE) { as_one_team(ARG(0), f_0045f230_orig); }
MOD_REPLACE(FN_TOWER_NEAR) { as_one_team(ARG(0), f_0045f320_orig); }
MOD_REPLACE(FN_ATTACK_CHECK) { as_one_team(RD(RD(RD(ECX + ATTACK_AI) + 4) + 0xc) & 15, f_00503a90_orig); }

/* The terms are at the end of the save's PLAYERS chunk, where the game itself reads no further;
 * a save without them goes on at war */
static uint32_t stream_call(uint32_t stream, uint32_t method, int n, uint32_t value)
{
    CPU saved = cpu;
    if (n)
        PUSH32(value);
    PUSH32(stream);
    guest_call(RD(RD(stream) + method));
    uint32_t r = EAX;
    cpu = saved;
    return r;
}

MOD_REPLACE(FN_SAVE_PLAYERS)
{
    uint32_t stream = ARG(1);
    MOD_ORIGINAL(FN_SAVE_PLAYERS);
    if (!running && !season)
        return;
    stream_call(stream, STREAM_WRITE_DWORD, 1, SAVED_MARK);
    for (uint32_t p = 1; p < PEACE_PLAYERS; p++)
        for (uint32_t q = p + 1; q < PEACE_PLAYERS; q++) {
            const uint32_t *t = &terms[p][q].until;
            for (int i = 0; i < 4; i++)
                stream_call(stream, STREAM_WRITE_DWORD, 1, t[i]);
        }
    stream_call(stream, STREAM_WRITE_DWORD, 1, SEASON_MARK);
    stream_call(stream, STREAM_WRITE_DWORD, 1, season + (resumed ? SEASON_TURN : 0));
}

/* after the chunk's reader (invite.c) */
void peace_load(uint32_t stream)
{
    uint32_t pairs = (PEACE_PLAYERS - 1) * (PEACE_PLAYERS - 2) / 2;
    from_save = true;
    uint32_t left = RD(stream + STREAM_SIZE) - (RD(stream + STREAM_AT) - RD(stream + STREAM_START));
    if ((left != 4 + pairs * 16 && left != 12 + pairs * 16) || stream_call(stream, STREAM_READ_DWORD, 0, 0) != SAVED_MARK)
        return;
    for (uint32_t p = 1; p < PEACE_PLAYERS; p++)
        for (uint32_t q = p + 1; q < PEACE_PLAYERS; q++) {
            uint32_t *t = &terms[p][q].until;
            for (int i = 0; i < 4; i++)
                t[i] = stream_call(stream, STREAM_READ_DWORD, 0, 0);
        }
    if (left == 12 + pairs * 16 && stream_call(stream, STREAM_READ_DWORD, 0, 0) == SEASON_MARK)
    {
        season = stream_call(stream, STREAM_READ_DWORD, 0, 0);
        resumed = season >= SEASON_TURN;
        season %= SEASON_TURN;
    }
}

/* A soldier keeps the number of his target and looks at it again when he wakes. The game never asks whether it still
 * exists and reads address 0x20 when it does not; a war that begins in the midst of many soldiers can bring that about. */
MOD_REPLACE(FN_TARGET_FITS)
{
    uint32_t target = ARG(1);
    if (target && !RD(MAP_OBJECTS + target * 4)) {
        MOD_RETURN(8, 0);
    }
    MOD_ORIGINAL(FN_TARGET_FITS);
}

MOD("peace", 0);
