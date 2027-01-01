/* The Dark Tribe as a player's people, a computer's or a person's, on maps with start resources, whose script
 * (Script\Internal\StartResources.txt) only knows the other four: the script gets a part for it. */
#include <string.h>
#include "addr.h"
#include "patchlist.h"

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

/* It has no carriers and builders: the computer's own part for it runs the mushroom farms, the gardeners and shamans
 * and makes the soldiers, as in its missions. The soldiers it never takes in: they are the player's. */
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
    if (orders_n < 256)
        memcpy(orders[orders_n++], MEM_PTR(event), ORDER_SIZE);
    else
        rt_log("dark_tribe: too many orders in one tick");
    MOD_RETURN(4, 1);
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

/* after every tick, alike on all computers; a saved game brings the helper along */
void dark_tribe_tick(void)
{
    helping = 0;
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
        (which < BUILDING_DARK_FIRST || which > BUILDING_DARK_LAST)) {
        MOD_RETURN(0x14, 0);
        return;
    }
    MOD_ORIGINAL(FN_CAN_BUILD);
}

MOD_REPLACE(FN_AI_TAKE_IN)
{
    uint32_t o = RD(MAP_OBJECTS + ARG(0) * 4);
    if (o && RD(o) == VT_SETTLER && led_by_human(RB(o + OBJ_PLAYER) >> 4)) {
        uint32_t kind = RW(o + OBJECT_KIND);
        if (kind >= 29 && kind <= 34) {         /* swordsmen and bowmen */
            MOD_RETURN(8, 0);
            return;
        }
    }
    MOD_ORIGINAL(FN_AI_TAKE_IN);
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
