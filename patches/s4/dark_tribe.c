/* The Dark Tribe as a computer's people on maps with start resources, whose script
 * (Script\Internal\StartResources.txt) only knows the other four: the script gets a part for it. */
#include <string.h>
#include "addr.h"
#include "patchlist.h"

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
