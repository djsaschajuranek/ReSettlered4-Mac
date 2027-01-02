/* The Dark Tribe as a player's people, a computer's or a person's, on maps with start resources, whose script
 * (Script\Internal\StartResources.txt) only knows the other four: the script gets a part for it. */
#include <string.h>
#include <SDL3/SDL.h>

#include "addr.h"
#include "patchlist.h"
#include "peace.h"

#define AT_(fn) 0x##fn##u
#define AT(fn) AT_(fn)                  /* the address of a FN_ macro */

static const char START[] =
    "\n"
    "DarkFew, DarkMedium, DarkMany = CreateStartResourcesFew, CreateStartResourcesMedium, CreateStartResourcesMany\n"
    /* one square with each call; mushroom farms stand on dark land only */
    "function DarkLand(x, y, r)\n"
    "  local j = -r\n"
    "  while j <= r do\n"
    "    local i = -r\n"
    "    while i <= r do\n"
    "      if i * i + j * j - i * j <= r * r then Debug.MakeDark(x + i, y + j) end\n"
    "      i = i + 1\n"
    "    end\n"
    "    j = j + 1\n"
    "  end\n"
    "end\n"
    /* The temple's fire burns all enemies on dark land up to 24 squares away while a farm stands, and only a
     * gardener can destroy a farm: the farms stand in a ring outside the fire, where the land allows it. */
    "DarkX = { 34, -17, -17, 17, -34, 17, 34, 0, -34, 34, -34, 0 }\n"
    "DarkY = { 0, 17, -34, 34, -17, -17, 34, -34, 0, 17, -34, 34 }\n"
    "function DarkStart(x, y, p, n)\n"
    "  local farms = 1 + 2 * n\n"
    "  DarkLand(x, y, 18 + 2 * n)\n"
    "  Buildings.AddBuildingEx(x, y, p, Buildings.DARKTEMPLE)\n"
    "  local i = 1\n"
    "  while i <= 12 and Buildings.Amount(p, Buildings.MUSHROOMFARM, Buildings.READY) < farms do\n"
    "    DarkLand(x + DarkX[i], y + DarkY[i], 9)\n"
    "    Buildings.AddBuildingEx(x + DarkX[i], y + DarkY[i], p, Buildings.MUSHROOMFARM)\n"
    "    i = i + 1\n"
    "  end\n"
    "  Settlers.AddSettlers(x, y, p, Settlers.DARKGARDENER, 2 + 2 * n)\n"
    "  Settlers.AddSettlers(x, y, p, Settlers.SHAMAN, 1 + n)\n"
    "  Settlers.AddSettlers(x, y, p, Settlers.SWORDSMAN_01, 6 + 6 * n)\n"
    "  Settlers.AddSettlers(x, y, p, Settlers.BOWMAN_01, 4 * n)\n"
    "end\n"
    "function CreateStartResourcesFew(x, y, p, a)\n"
    "  if Game.PlayerRace(p) == 3 then DarkStart(x, y, p, 1) else DarkFew(x, y, p, a) end\n"
    "end\n"
    "function CreateStartResourcesMedium(x, y, p, a)\n"
    "  if Game.PlayerRace(p) == 3 then DarkStart(x, y, p, 2) else DarkMedium(x, y, p, a) end\n"
    "end\n"
    "function CreateStartResourcesMany(x, y, p, a)\n"
    "  if Game.PlayerRace(p) == 3 then DarkStart(x, y, p, 3) else DarkMany(x, y, p, a) end\n"
    "end\n";

/* The host's click on a computer player's sign goes round weak, strong, and now the Dark Tribe. */
MOD_REPLACE(FN_LOBBY_MESSAGE)
{
    uint32_t message = ARG(0), settings = RD(GAME_SETTINGS_PTR), seat = RD(message + 8);
    if (RD(message + 4) != LOBBY_SEAT_KIND || seat >= RD(settings + GS_SEATS) || RD(settings + GS_START_GOODS) != 1 ||
        RB(settings + GS_SAVED) ||
        RD(settings + GS_SEAT_KIND + 4 * seat) != 3 || !RB(settings + GS_SEAT_CHOICE + seat)) {
        MOD_ORIGINAL(FN_LOBBY_MESSAGE);
        return;
    }
    uint32_t people = settings + GS_SEAT_PEOPLE + 4 * seat;
    bool dark = RD(people) == PEOPLE_DARK_TRIBE;
    WD(people, dark ? PEOPLE_ANY : PEOPLE_DARK_TRIBE);
    if (dark) {
        MOD_ORIGINAL(FN_LOBBY_MESSAGE);
        return;
    }
    guest_call(FN_LOBBY_TELL);
    MOD_RETURN(4, 1);
}

/* The arrows for the people skip the Dark Tribe; where the start script makes one they no longer do. */
MOD_REPLACE(FN_LOBBY_ARROW)
{
    uint32_t arrow = ARG(0), settings = RD(GAME_SETTINGS_PTR), seat = RD(arrow);
    if (RD(arrow + 4) != LOBBY_ARROW_PEOPLE || seat >= RD(settings + GS_SEATS) || RD(settings + GS_START_GOODS) != 1 ||
        RB(settings + GS_SAVED) || !RB(settings + GS_SEAT_CHOICE + seat)) {
        MOD_ORIGINAL(FN_LOBBY_ARROW);
        return;
    }
    uint32_t people = RD(settings + GS_SEAT_PEOPLE + 4 * seat), step = RD(arrow + 8) == LOBBY_ARROW_BACK ? PEOPLE_ANY : 1;
    do
        people = (people + step) % (PEOPLE_ANY + 1);
    while (people == PEOPLE_TROJANS && !(RB(ADDON_FLAGS) & 1));
    WD(settings + GS_SEAT_PEOPLE + 4 * seat, people);
    guest_call(FN_LOBBY_TELL);
    MOD_RETURN(4, 1);
}

/* A script file read into memory, thiscall (path), ret 4: its text at +4, the length at +8 */
MOD_REPLACE(004878d0)
{
    uint32_t script = ECX, path = ARG(0);
    bool start = path == 0x5d6468;
    MOD_ORIGINAL(004878d0);
    if (!start || !RD(script + 4))
        return;
    CPU saved = cpu;
    uint32_t n = RD(script + 8), more = sizeof START - 1;
    PUSH32(n + more + 1);
    guest_call(FN_NEW);
    ESP += 4;
    uint32_t text = EAX;
    memcpy(MEM_PTR(text), MEM_PTR(RD(script + 4)), n);
    memcpy(MEM_PTR(text + n), START, sizeof START);
    PUSH32(RD(script + 4));
    guest_call(FN_DELETE);
    WD(script + 4, text);
    WD(script + 8, n + more);
    cpu = saved;
}

/* Left to itself the Dark Tribe only ever attacks player 1, who is the human in its missions. In a network game with
 * start resources it looks at any of its enemies, whom both computers work out alike. Without those it is a map's own
 * Dark Tribe, whose script may name a target (AI.AttackNow writes the same field). */
MOD_REPLACE(FN_DARK_ATTACK_TURN)
{
    uint32_t agent = ECX, p = RD(RD(RD(agent + ATTACK_AI) + 4) + 0xc) & 15, foes = RD(ENEMIES + p * 4) & 0xff, n = 0;
    uint32_t settings = RD(GAME_SETTINGS_PTR);
    if (RD(agent + ATTACK_STATE) == 1 && foes && RD(settings + GS_KIND) == GS_KIND_NETWORK && RD(settings + GS_START_GOODS) == 1) {
        for (uint32_t q = 0; q < 8; q++)
            n += foes >> q & 1;
        uint32_t which = (RD(AI_TICK) * 0x9e3779b1u >> 16) % n, q = 0;
        while (!(foes >> q & 1) || which--)
            q++;
        WD(agent + DARK_ATTACK_FOES, 1u << q);
    }
    MOD_ORIGINAL(FN_DARK_ATTACK_TURN);
}

/* ---- a human who plays it ---- */

/* It has no carriers and builders. The computer's own part for it leads the gardeners and shamans until the player
 * sends one of them somewhere: from then on that one is his, as the soldiers are, whom it never takes in. Houses and
 * people are the player's to order (dark_view.c). */
static bool led_by_human(uint32_t p)
{
    return p && p <= RD(PLAYER_COUNT) && RD(PLAYER_PEOPLE + p * PLAYER_SIZE) == PEOPLE_DARK_TRIBE && RD(PLAYER_KIND + p * PLAYER_SIZE) == GS_PERSON;
}

static uint32_t helping;        /* the computer players are at work */

MOD_REPLACE(FN_AI_TURN)
{
    helping++;
    MOD_ORIGINAL(FN_AI_TURN);
    helping--;
}

MOD_REPLACE(FN_AI_EVENT)
{
    helping++;
    MOD_ORIGINAL(FN_AI_EVENT);
    helping--;
}

/* What the helper orders all computers have worked out. Sent like the person's own it would come twice, and among those
 * that are counted the game would wait forever: it is kept here and carried out after the tick. */
static uint8_t orders[256][ORDER_SIZE];
static uint32_t orders_n;

MOD_REPLACE(FN_ORDER_OUT)
{
    uint32_t event = ARG(0), number = RD(event + ORDER_NUMBER);
    if (!helping || !led_by_human(RB(event + ORDER_SENDER)) || number < ORDER_TAKER_FIRST || number > ORDER_TAKER_LAST) {
        MOD_ORIGINAL(FN_ORDER_OUT);
        return;
    }
    if (number == ORDER_BUILD || number == ORDER_TRAIN) {
        MOD_RETURN(4, 1);
        return;
    }
    if (orders_n < 256)
        memcpy(orders[orders_n++], MEM_PTR(event), ORDER_SIZE);
    else
        rt_log("dark_tribe: too many orders in one tick");
    MOD_RETURN(4, 1);
}

/* Gardeners and shamans the player leads himself. Alike on all computers, as orders and ticks are; not in the save: after
 * loading the helper has them until the next order. */
static uint16_t led[256];
static uint32_t led_n;

static bool tribes_worker(uint32_t id)
{
    uint32_t o = RD(MAP_OBJECTS + id * 4), kind = o ? RW(o + OBJECT_KIND) : 0;
    return o && RD(o) == VT_SETTLER && (kind == SETTLER_GARDENER || kind == SETTLER_SHAMAN) && led_by_human(RB(o + OBJ_PLAYER) >> 4);
}

static bool is_led(uint32_t id)
{
    for (uint32_t i = 0; i < led_n; i++)
        if (led[i] == id)
            return true;
    return false;
}

/* ---- the Manacopter ----
 * The game lets only a computer fly it. The player chooses it like any unit and sends it somewhere; who is sent to it
 * gets in, and where it lands all get out. */
MOD_REPLACE(FN_COPTER_NEW)
{
    uint32_t player = ARG(3);
    MOD_ORIGINAL(FN_COPTER_NEW);
    if (led_by_human(player & 255))
        WD(EAX + OBJ_STATE, RD(EAX + OBJ_STATE) | OBJ_CHOSEN_BY_CLICK);
}

MOD_REPLACE(FN_COPTER_STEP)
{
    uint32_t copter = ECX, flew = RB(copter + COPTER_STATE) & 1;
    MOD_ORIGINAL(FN_COPTER_STEP);
    if (!flew || RB(copter + COPTER_STATE) & 1 || RD(copter + COPTER_LIST) == RD(copter + COPTER_LIST + 4) ||
        !led_by_human(RB(copter + OBJ_PLAYER) >> 4))
        return;
    CPU saved = cpu;
    PUSH32(RW(copter + OBJ_NUMBER));
    guest_call(FN_COPTER_OUT);
    cpu = saved;
}

#define COPTER_NEAR 5                   /* cells */
/* A soldier on the way to it gets in wherever it is by then, and so across the whole map: he stops when it is gone. */
MOD_REPLACE(FN_ROLE_STEP)
{
    uint32_t role = ECX, here = RD(ARG(0) + OBJ_PLACE);
    MOD_ORIGINAL(FN_ROLE_STEP);
    uint32_t copter = RB(role + 4) == ROLE_GETS_IN ? RD(MAP_OBJECTS + RW(role + ROLE_VEHICLE) * 4) : 0;
    if (copter && RD(copter) == VT_COPTER && led_by_human(RB(copter + OBJ_PLAYER) >> 4)) {
        uint32_t there = RD(copter + OBJ_PLACE);
        int x = (int)(here & 0xffff) - (int)(there & 0xffff), y = (int)(here >> 16) - (int)(there >> 16);
        if (RB(copter + COPTER_STATE) & 1 || SDL_abs(x) > COPTER_NEAR || SDL_abs(y) > COPTER_NEAR)
            WB(role + 4, ROLE_STOPS);
    }
}

/* the cell nearest to x, y where it may land: all seven free to walk on, or no water, tree and house below it */
static bool landing(int *x, int *y)
{
    int size = (int)RD(MAP_SIZE);
    for (uint32_t i = 0; i < 1000; i++) {
        int cx = *x + (int8_t)RB(RING_CELLS + 4 * i), cy = *y + (int8_t)RB(RING_CELLS + 4 * i + 1);
        bool free = cx > 1 && cy > 1 && cx < size - 2 && cy < size - 2;
        for (uint32_t j = 0; free && j < 7; j++)
            free = !(RB(RD(LAND_FLAGS) + (uint32_t)((cy + (int8_t)RB(RING_CELLS + 4 * j + 1)) * size + cx + (int8_t)RB(RING_CELLS + 4 * j))) & LAND_BLOCKED);
        if (free) {
            *x = cx, *y = cy;
            return true;
        }
    }
    return false;
}

#define COPTER_MOST 20u                 /* who gets in with one order; the game knows no end */

static uint32_t copter_of(uint32_t id, uint32_t player)
{
    uint32_t o = RD(MAP_OBJECTS + id * 4);
    return o && RD(o) == VT_COPTER && RB(o + OBJ_PLAYER) >> 4 == player ? o : 0;
}

/* The player's copter at the cell he points to. Its picture is five cells wide and ten rows high, most of it above its
 * own cell; each row lies half a cell to the left of the one above it. */
static uint32_t copter_at(uint32_t to, uint32_t player)
{
    for (uint32_t id = 1; id < 0x10000; id++) {
        uint32_t o = copter_of(id, player), at = o ? RD(o + OBJ_PLACE) : 0;
        int down = (int)(to >> 16) - (int)(at >> 16), halves = 2 * ((int)(to & 0xffff) - (int)(at & 0xffff)) - down;
        if (o && down >= -7 && down <= 3 && halves >= -7 && halves <= 4)
            return id;
    }
    return 0;
}

/* the game looks for settlers and ships only */
MOD_REPLACE(FN_UNDER_MOUSE)
{
    uint32_t me = RD(LOCAL_PLAYER), copter = led_by_human(me) ? copter_at(ARG(1) << 16 | (ARG(0) & 0xffff), me) : 0;
    if (copter) {
        MOD_RETURN(8, copter);
        return;
    }
    MOD_ORIGINAL(FN_UNDER_MOUSE);
}

/* There is no page for it: the one from before comes back, as if nothing was chosen. Then it is chosen again. */
MOD_REPLACE(FN_SELECTED)
{
    uint32_t ids = RD(SELECTION_BEGIN), engine = RD(EVENT_ENGINE);
    uint32_t id = ids && RD(SELECTION_END) != ids ? RW(ids) : 0, copter = id ? copter_of(id, RD(LOCAL_PLAYER)) : 0;
    MOD_ORIGINAL(FN_SELECTED);
    if (!copter || !engine)
        return;
    CPU saved = cpu;
    ESP -= 24;
    uint32_t event = ESP, clock = RD(engine + 0x18);
    WD(event, RD(IMP_EVENT_VTABLE)), WD(event + 4, EVENT_NOTHING_SELECTED), WD(event + 8, 0), WD(event + 12, 0);
    WD(event + 16, clock ? RD(clock) : 0), WD(event + 20, 0);
    PUSH32(event);
    PUSH32(engine);
    guest_call(RD(IMP_EVENT_SEND));
    if (RD(SELECTION_BEGIN) == RD(SELECTION_END)) {
        WD(event, id);
        PUSH32(event);
        PUSH32(1);
        PUSH32(RD(SELECTION_END));
        ECX = SELECTION;
        guest_call(FN_SELECTION_INSERT);
        WD(copter + OBJ_STATE, RD(copter + OBJ_STATE) | OBJ_CHOSEN);
    }
    cpu = saved;
}

/* an order as it is carried out, before it is (peace.c) */
void dark_tribe_order(uint32_t event)
{
    uint32_t player = RB(event + ORDER_SENDER), to = RD(event + ORDER_FIRST);
    if (RD(event + ORDER_NUMBER) != ORDER_MOVE || !led_by_human(player))
        return;
    uint32_t ids = RD(event + ORDER_LIST), n = RW(event + ORDER_LIST_BYTES) / 2;
    uint32_t into = ids && (int32_t)to > 0 ? copter_at(to, player) : 0;
    if (into && RB(RD(MAP_OBJECTS + into * 4) + COPTER_STATE) & 1)
        into = 0;
    uint32_t room = into ? RD(MAP_OBJECTS + into * 4) : 0;
    room = room ? COPTER_MOST - SDL_min(COPTER_MOST, (RD(room + COPTER_LIST + 4) - RD(room + COPTER_LIST)) / 12) : 0;
    for (uint32_t i = 0; ids && i < n; i++) {
        uint32_t id = RW(ids + 2 * i), copter = copter_of(id, player);
        int x = (int)(to & 0xffff), y = (int)(to >> 16);
        CPU saved = cpu;
        if (copter) {
            WW(ids + 2 * i, 0);                     /* nothing for the game's own way */
            if ((int32_t)to > 0 && !into && landing(&x, &y)) {
                PUSH32(y);
                PUSH32(x);
                ECX = copter;
                guest_call(FN_COPTER_FLY);
                cpu = saved;
            }
            continue;
        }
        uint32_t o = RD(MAP_OBJECTS + id * 4);
        if (!o || RD(o) != VT_SETTLER || RB(o + OBJ_PLAYER) >> 4 != player || RD(o + OBJ_STATE) & OBJ_ABOARD)
            continue;
        if (led_n < 256 && tribes_worker(id) && !is_led(id)) {
            led[led_n++] = (uint16_t)id;
            PUSH32(id);
            guest_call(FN_AI_LOSES);
            cpu = saved;
        }
        if (room && RW(o + OBJECT_KIND) != SETTLER_GARDENER) {  /* a gardener cannot get in */
            room--;
            WW(ids + 2 * i, 0);
            PUSH32(into);
            PUSH32(id);
            guest_call(FN_GET_IN);
            cpu = saved;
        }
    }
}

static void carry_out(void)
{
    static uint32_t event;
    if (!orders_n)
        return;
    if (!event)
        event = guest_alloc(ORDER_SIZE);
    CPU saved = cpu;
    /* an order may bring new ones; none is left for another game */
    for (uint32_t i = 0; i < orders_n; i++) {
        memcpy(MEM_PTR(event), orders[i], ORDER_SIZE);
        WD(event, RD(ORDER_VTABLE_PTR));
        PUSH32(event);
        ECX = RD(ORDER_TAKER);
        guest_call(RD(RD(ECX)));
        cpu = saved;
    }
    orders_n = 0;
}

static void ai_call(uint32_t fn, uint32_t p)
{
    CPU saved = cpu;
    PUSH32(p);
    ECX = AI_MAIN;
    helping++;
    guest_call(fn);
    helping--;
    cpu = saved;
}

/* Who leaves a network game is played on by the computer: a new one, as the helper never took in the soldiers. */
MOD_REPLACE(FN_AI_ADD_ANY)
{
    uint32_t p = ARG(0);
    if (RB(AI_MAIN + AI_MAIN_ON) && p && p <= 8 && RD(AI_MAIN + AI_MAIN_PLAYERS + 4 * p) &&
        RD(PLAYER_PEOPLE + p * PLAYER_SIZE) == PEOPLE_DARK_TRIBE && !led_by_human(p)) {
        ai_call(FN_AI_REMOVE, p);
        rt_log("dark_tribe: the computer takes over player %u", p);
    }
    MOD_ORIGINAL(FN_AI_ADD_ANY);
}

/* a game begins or was loaded (peace.c) */
void dark_tribe_new_game(void) { led_n = orders_n = 0; }

/* after every tick, alike on all computers; a saved game brings the helper along */
void dark_tribe_tick(void)
{
    helping = 0;
    for (uint32_t i = led_n; i-- > 0;)
        if (!tribes_worker(led[i]))
            led[i] = led[--led_n];
    if (!RB(AI_MAIN + AI_MAIN_ON))
        return;
    for (uint32_t p = 1; p <= RD(PLAYER_COUNT) && p <= 8; p++) {
        bool plays = !((RD(PLAYER_LOST + p * PLAYER_LOST_SIZE) - PLAYER_LOST_KEY) & 1), helped = RD(AI_MAIN + AI_MAIN_PLAYERS + 4 * p);
        if (!led_by_human(p) || plays == helped)
            continue;
        ai_call(plays ? AT(FN_AI_ADD_ANY) : FN_AI_REMOVE, p);
        rt_log("dark_tribe: player %u %s his helper", p, plays ? "has" : "is beaten and loses");
    }
    carry_out();
}

/* He stays a person: a game of computers alone would end at once, and the strength of a computer changes its people's work. */
MOD_REPLACE(FN_AI_IS_COMPUTER)
{
    if (led_by_human(ARG(0))) {
        MOD_RETURN(4, 0);
        return;
    }
    MOD_ORIGINAL(FN_AI_IS_COMPUTER);
}

/* His menus show the Romans' houses. The game knows no way to build them for the Dark Tribe and looks for one forever. */
MOD_REPLACE(FN_CAN_BUILD)
{
    uint32_t p = ARG(2), which = ARG(3);
    if (p && p <= RD(PLAYER_COUNT) && RD(PLAYER_PEOPLE + p * PLAYER_SIZE) == PEOPLE_DARK_TRIBE &&
        (which < BUILDING_DARK_FIRST || which > BUILDING_DARK_LAST) && which != BUILDING_MANAKOPTER) {
        MOD_RETURN(0x14, 0);
        return;
    }
    MOD_ORIGINAL(FN_CAN_BUILD);
}

/* Its temple wants builders, goods and land of its own, which it has not: a site of it would stand forever. It grows on
 * mana instead, and begins and ends as the farm and the hall do, which the game sets up without any of that. What is
 * paid stands in the site's own fields and so in the save. */
#define MANA_STEPS 7u                   /* of the picture, for each mana: no multiple of a good's 200, which tells such a site */

/* A computer's are the game's own affair, but for what it takes over from a person who left. */
static uint32_t mana_price(uint32_t building, uint32_t role)
{
    uint32_t price = dark_tribe_price(RW(building + OBJECT_KIND));
    return led_by_human(RB(building + OBJ_PLAYER) >> 4) || (role && RD(role + SITE_ALL) == price * MANA_STEPS) ? price : 0;
}

uint32_t dark_tribe_price(uint32_t kind) { return kind == BUILDING_TEMPLE ? 60 : kind == BUILDING_FORTRESS ? 100 : kind == BUILDING_MANAKOPTER ? 100 : 0; }

/* These houses are six times the farm's size, and the game wants no tree even beside their ground: the land of the
 * Dark Tribe, full of dead ones, has no such place. Theirs take trees and small things on their ground away,
 * and stand on a slope as it is: the game levels only land that somebody owns. */
static bool tree_at(uint32_t cell)
{
    uint32_t size = RD(MAP_SIZE), objects = RD(GROUND_OBJECTS);
    static const int8_t near[9][2] = {{0, 0}, {-1, 0}, {1, 0}, {0, -1}, {0, 1}, {-1, -1}, {1, 1}, {1, -1}, {-1, 1}};
    for (int i = 0; i < 9; i++) {
        uint32_t id = RW(objects + 2 * (cell + (uint32_t)near[i][0] + (uint32_t)near[i][1] * size)), o = id ? RD(MAP_OBJECTS + 4 * id) : 0;
        if (o && (RD(o) == VT_TREE || RD(o) == VT_DECO))
            return true;
    }
    return false;
}

/* Every tree marks the land around it, and the game takes whatever stands on a mark for one: those that reach the
 * ground of a new house go, and the marks with them. */
static void clear_ground(uint32_t cell)
{
    uint32_t size = RD(MAP_SIZE);
    for (uint32_t i = 0; i < RW(RINGS + 4 * 3); i++) {
        uint32_t at = cell + (uint32_t)(int8_t)RB(RING_CELLS + 4 * i) + (uint32_t)(int8_t)RB(RING_CELLS + 4 * i + 1) * size;
        uint32_t id = RW(RD(GROUND_OBJECTS) + 2 * at), o = id ? RD(MAP_OBJECTS + 4 * id) : 0;
        if (!o || (RD(o) != VT_TREE && RD(o) != VT_DECO))
            continue;
        uint32_t reach = TREES + TREE_REACH + 8 * RW(o + OBJECT_KIND);
        if (i && i >= RW(RINGS + 4 * SDL_min(3u, SDL_max(RB(reach), RB(reach + 1)))))
            continue;
        CPU saved = cpu;
        PUSH32(0);
        PUSH32(at / size);
        PUSH32(at % size);
        ECX = TREES;
        guest_call(FN_TAKE_AWAY);
        cpu = saved;
    }
    WB(RD(LAND_FLAGS) + cell, RB(RD(LAND_FLAGS) + cell) & ~LAND_BESIDE);
}

/* The game looks for the nearest tree beside land that turned dark, and crashes at a mark with something else on it:
 * goods that were put down beside a tree. */
MOD_REPLACE(FN_NEAREST_TREE)
{
    uint32_t size = RD(MAP_SIZE), n = RW(RINGS + 4 * ARG(2) + 2), found = 0;
    for (uint32_t i = 1; i < n && !found; i++) {
        uint32_t x = ARG(0) + (uint32_t)(int8_t)RB(RING_CELLS + 4 * i), y = ARG(1) + (uint32_t)(int8_t)RB(RING_CELLS + 4 * i + 1), at = y * size + x;
        if (!(RB(RD(LAND_FLAGS) + at) & LAND_BESIDE))
            continue;
        uint32_t id = RW(RD(GROUND_OBJECTS) + 2 * at), o = id ? RD(MAP_OBJECTS + 4 * id) : 0;
        if (!o || RB(o + OBJ_CLASS) != CLASS_TREE || RW(o + OBJECT_KIND) == 0xd8)
            continue;
        found = id;
        WD(ARG(3), x), WD(ARG(4), y);
    }
    MOD_RETURN(20, found);
}

static bool good_ground(uint32_t ground) { return ground == 0x30 || (ground != 0x15 && (ground >> 4 == 1 || ground >> 4 == 4 || ground >> 4 == 9)); }

MOD_REPLACE(FN_DARK_CAN_BUILD)
{
    uint32_t type = ARG(3), house = DARK_HOUSES + type * HOUSE_SIZE, size = RD(MAP_SIZE), land = RD(LAND_FLAGS), grounds = RD(GROUNDS);
    int left = (int)ARG(0) - (int8_t)RB(house), top = (int)ARG(1) - (int8_t)RB(house + 1);
    uint32_t rows = RD(house + HOUSE_GROUND), n = (RD(house + HOUSE_GROUND + 4) - rows) / 4, cells = 0;
    static uint32_t ground[32 * 64];
    if (!dark_tribe_price(type) || n > 64 || !led_by_human(ARG(2))) {
        MOD_ORIGINAL(FN_DARK_CAN_BUILD);
        return;
    }
    bool fits = left > 2 && top > 2 && (uint32_t)left + 34 < size && (uint32_t)top + n + 2 < size;
    for (uint32_t y = 0; fits && y < n; y++)
        for (uint32_t bits = RD(rows + 4 * y), x = 0; fits && bits; bits <<= 1, x++) {
            uint32_t cell = ((uint32_t)top + y) * size + (uint32_t)left + x, is = RB(land + cell);
            if (!(bits >> 31))
                continue;
            fits = (is & LAND_TAKEN & ~(LAND_BESIDE | LAND_BLOCKED)) == LAND_DARK && good_ground(RB(grounds + 4 * cell + 1));
            if (fits && is & LAND_BLOCKED)
                fits = tree_at(cell);
            ground[cells++] = cell;
        }
    if (fits && ARG(4) == 1) {
        for (uint32_t i = 0; i < cells; i++)
            clear_ground(ground[i]);
        CPU saved = cpu;
        uint32_t sent[4] = {ARG(0), ARG(1), ARG(2), type};
        PUSH32(1);
        for (int i = 3; i >= 0; i--)
            PUSH32(sent[i]);
        guest_call(FN_NEW_BUILDING);
        fits = EAX != 0;
        cpu = saved;
    }
    MOD_RETURN(20, fits);
}

/* A mushroom farmer can be hit in his farm, and it alone of all houses does not hear of his death: it went on with him
 * and the game crashed. Now it waits for another. */
MOD_REPLACE(FN_WORKER_LOST)
{
    uint32_t role = ECX, building = ARG(0);
    if (RD(role) == VT_FARM_ROLE && RW(role + FARM_WORKER) == ARG(1)) {
        CPU saved = cpu;
        PUSH32(building);
        guest_call(FN_FARM_WAITS);
        cpu = saved;
    }
    MOD_RETURN(8, 0);
}

static uint32_t main_temple(uint32_t p)
{
    static const uint8_t types[] = {BUILDING_TEMPLE, BUILDING_FORTRESS};
    uint32_t first = 0;
    for (int i = 0; i < 2; i++) {
        CPU saved = cpu;
        PUSH32(types[i]);
        PUSH32(p);
        ECX = BUILDINGS;
        guest_call(FN_FIRST_BUILDING);
        uint32_t id = EAX, o;
        cpu = saved;
        for (; id && (o = RD(MAP_OBJECTS + 4 * id)); id = RW(o + OBJ_NEXT)) {
            first = first ? first : id;
            if (RD(o + OBJ_STATE) & OBJ_FINISHED)
                return id;
        }
    }
    return first;
}

MOD_REPLACE(FN_MAIN_TEMPLE)
{
    if (led_by_human(ARG(0)))
        MOD_RETURN(4, main_temple(ARG(0)));
    else
        MOD_ORIGINAL(FN_MAIN_TEMPLE);
}

/* A person's second temple goes on for the first one. */
MOD_REPLACE(FN_DARK_AI_TURN)
{
    uint32_t base = ARG(0), p = RD(base + DARK_AI_PLAYER), id = RD(base + DARK_AI_TEMPLE), o = id ? RD(MAP_OBJECTS + 4 * id) : 0;
    if (id && led_by_human(p) && (!o || RD(o) != VT_BUILDING || RB(o + OBJ_PLAYER) >> 4 != p) && (id = main_temple(p))) {
        WD(base + DARK_AI_TEMPLE, id);
        WD(base + DARK_AI_TEMPLE + 4, RW(RD(MAP_OBJECTS + 4 * id) + OBJECT_KIND));
    }
    MOD_ORIGINAL(FN_DARK_AI_TURN);
}

static uint32_t posing, posing_kind;    /* a site the game takes for a hall for now */

static void pose(uint32_t building) { posing = building, posing_kind = RW(building + OBJECT_KIND), WW(building + OBJECT_KIND, BUILDING_MANAKOPTER); }

static void pose_ends(void)
{
    if (posing)
        WW(posing + OBJECT_KIND, posing_kind);
    posing = 0;
}

MOD_REPLACE(FN_SITE_BEGINS)
{
    uint32_t role = ECX, building = ARG(0), price = mana_price(building, 0);
    if (price)
        pose(building);
    MOD_ORIGINAL(FN_SITE_BEGINS);
    pose_ends();
    if (!price)
        return;
    WD(role + SITE_ALL, price * MANA_STEPS);
    WD(role + SITE_PART, 0x1fffe / (price * MANA_STEPS));
}

MOD_REPLACE(FN_SITE_TURN)
{
    uint32_t role = ECX, building = ARG(0), price = mana_price(building, role), state = RB(role + SITE_STATE);
    if (!price || state < 6) {
        MOD_ORIGINAL(FN_SITE_TURN);
        return;
    }
    bool waits = state == 8 && RD(role + SITE_DONE) < RD(role + SITE_ALL);
    if (waits && RD(building + OBJ_STATE) & OBJ_WORKING) {
        CPU saved = cpu;
        PUSH32(1);
        PUSH32(RB(building + OBJ_PLAYER) >> 4);
        guest_call(FN_PAY_MANA);
        bool paid = EAX & 255;
        cpu = saved;
        if (paid)
            WD(role + SITE_DONE, RD(role + SITE_DONE) + MANA_STEPS);
    }
    if (waits)
        WB(role + SITE_STATE, 0);       /* only comes again */
    else
        pose(building);                 /* not while it waits: its window would show a hall */
    MOD_ORIGINAL(FN_SITE_TURN);
    pose_ends();
    if (waits)
        WB(role + SITE_STATE, 8);
}

/* The game sends the builders of the land away, and dark land has none: it crashed. */
MOD_REPLACE(FN_SITE_STOPS)
{
    uint32_t building = RD(MAP_OBJECTS + RW(ECX + ROLE_BUILDING) * 4);
    if (led_by_human(RB(building + OBJ_PLAYER) >> 4)) {
        WD(building + OBJ_STATE, RD(building + OBJ_STATE) ^ OBJ_WORKING);
        MOD_RETURN(0, 0);
    } else
        MOD_ORIGINAL(FN_SITE_STOPS);
}

MOD_REPLACE(FN_SITE_ENDS)
{
    if (ECX == posing)
        pose_ends();
    MOD_ORIGINAL(FN_SITE_ENDS);
}

MOD_REPLACE(FN_AI_TAKE_IN)
{
    uint32_t o = RD(MAP_OBJECTS + ARG(0) * 4);
    if (o && (RD(o) == VT_SETTLER || RD(o) == VT_COPTER) && led_by_human(RB(o + OBJ_PLAYER) >> 4)) {
        uint32_t kind = RW(o + OBJECT_KIND);
        if (RD(o) == VT_COPTER || (kind >= 29 && kind <= 34) || is_led(ARG(0))) {       /* swordsmen and bowmen */
            MOD_RETURN(8, 0);
            return;
        }
    }
    MOD_ORIGINAL(FN_AI_TAKE_IN);
}

/* Now and then the game lets animals out on free grass, of one block of cells after the other until it finds some. With
 * all of them dark it would look forever: after a million cells any will do. */
static uint32_t cells_tried;

MOD_REPLACE(FN_ANIMALS_OUT)
{
    cells_tried = 0;
    MOD_ORIGINAL(FN_ANIMALS_OUT);
}

MOD_REPLACE(FN_FREE_GRASS)
{
    MOD_ORIGINAL(FN_FREE_GRASS);
    if (!(EAX & 255) && ++cells_tried > 1u << 20)
        EAX |= 1;
}

/* Beyond the map's edge it would write into other memory. */
MOD_REPLACE(FN_MAKE_DARK)
{
    uint32_t size = RD(MAP_SIZE);
    if (ARG(0) - 1 >= size - 2 || ARG(1) - 1 >= size - 2) {
        MOD_RETURN(12, 0);
        return;
    }
    MOD_ORIGINAL(FN_MAKE_DARK);
}

/* GfxEngine takes the map (cdecl: cells, width). It loses what a script made dark before that, and the land
 * would look green: told again here (cdecl: x, y, dark, two rows that come back). */
MOD_REPLACE(FN_GFX_MAP)
{
    MOD_ORIGINAL(FN_GFX_MAP);
    uint32_t cells = RD(GFX_CELLS), width = RD(GFX_CELLS_WIDTH), land = RD(LAND_FLAGS);
    if (!cells || !land || width != RD(MAP_SIZE))
        return;
    CPU saved = cpu;
    for (uint32_t i = 0; i < width * width; i++) {
        if (!(RB(land + i) & LAND_DARK) || RB(cells + i * 4 + 2) & 0x40)
            continue;
        ESP -= 8;
        uint32_t rows = ESP;
        PUSH32(rows);
        PUSH32(rows + 4);
        PUSH32(1);
        PUSH32(i / width);
        PUSH32(i % width);
        guest_call(FN_GFX_DARK);
        cpu = saved;
    }
}
