/* The Dark Tribe in the game's own side panel. The game has no pages for it and shows the Romans': in the GUI set just
 * loaded their houses, settlers and specialists give their places to the Dark Tribe's, with its pictures and names, and
 * the tables the game writes its numbers from are filled for it. Pages, buttons, arrows and tooltips stay the game's. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "addr.h"
#include "gui_set.h"
#include "host.h"
#include "patchlist.h"
#include "peace.h"

#define AT_(fn) 0x##fn##u
#define AT(fn) AT_(fn)                  /* the address of a FN_ macro */

enum { GARDENER, SHAMAN, SWORDSMAN, BOWMAN, FARMER, SLAVE, ALL_PEOPLE, FARM = ALL_PEOPLE, TEMPLE, FORTRESS, HALL, MANA, ALL_ENTRIES };
#define TRAINED SLAVE           /* those before are made in the temple */

typedef struct {
    uint16_t kind, job;         /* settler type, its picture */
    uint8_t slot;               /* in the temple */
    const char *de, *en, *info_de, *info_en;
} Entry;

static const Entry entries[ALL_ENTRIES] = {
    {52, 315, 2, "Gärtner", "Gardener", "Der dunkle Gärtner macht Land dunkel. Nur auf dunklem Land stehen Pilzfarmen. Wählen Sie ihn aus und klicken Sie mit rechts auf das Ziel.",
     "The dark gardener darkens the land. Mushroom farms stand on dark land only. Select him and right-click the place."},
    {54, 323, 3, "Schamane", "Shaman", "Der Schamane verzaubert fremde Siedler. Sie arbeiten dann für Sie.", "The shaman enchants foreign settlers. They then work for you."},
    {29, 227, 4, "Schwertkämpfer", "Swordsman", "Der Schwertkämpfer des Dunklen Volkes kämpft von nah.", "The Dark Tribe's swordsman fights at close range."},
    {32, 236, 5, "Bogenschütze", "Bowman", "Der Bogenschütze des Dunklen Volkes kämpft von weit.", "The Dark Tribe's bowman fights from afar."},
    {53, 313, 1, "Pilzfarmer", "Mushroom farmer", "Der Pilzfarmer arbeitet in der Pilzfarm. Jede neue Farm bringt einen mit.", "He works on a mushroom farm. Each new farm brings one."},
    {55, 325, 0, "Versklavter Siedler", "Enslaved settler", "Diese Siedler haben Ihre Schamanen verzaubert.", "Your shamans have enchanted these settlers."},
    {49, 0, 0, "Pilzfarm", "Mushroom farm", "Dies ist die Pilzfarm. Sie bringt Mana. Sie steht nur auf dunklem Land und kostet kein Baumaterial.",
     "This is the mushroom farm. It brings mana. It stands on dark land only and costs no material."},
    {50, 0, 0, "Dunkler Tempel", "Dark temple", "Der Tempel macht aus Mana neue Leute. Ein neuer steht nur auf dunklem Land und kostet Mana.",
     "The temple turns mana into people. A new one stands on dark land only and costs mana."},
    {51, 0, 0, "Dunkle Festung", "Dark fortress", "Die Festung macht wie der Tempel aus Mana neue Leute. Sie steht nur auf dunklem Land und kostet Mana.",
     "Like the temple, the fortress turns mana into people. It stands on dark land only and costs mana."},
    {80, 0, 0, "Manakopter-Halle", "Manacopter hall", "Die Halle baut Manakopter. Sie steht nur auf dunklem Land und kostet Mana.",
     "The hall builds manacopters. It stands on dark land only and costs mana."},
    {0, 0, 0, "Mana", "Mana", "Ihr Mana. Der Tempel macht daraus neue Leute. Mehr Pilzfarmen bringen mehr Mana.", "Your mana. The temple turns it into people. More mushroom farms bring more mana."},
};

/* numbers past the game's own, for its pictures and its texts */
#define OWN 0xe000u
enum { PLAIN, FRAMED, LISTED, LARGE, VARIANTS };      /* LARGE: a house in its own window */
#define MOST (83 * 74)
#define PIC_OF(who, variant) (OWN + (uint32_t)(who) * VARIANTS + (variant))
#define NAME_OF(who) (OWN + (uint32_t)(who) * 2)

static uint32_t me(void) { return RD(LOCAL_PLAYER); }
static bool dark_mine(void) { return me() && me() <= RD(PLAYER_COUNT) && RD(PLAYER_PEOPLE + me() * PLAYER_SIZE) == PEOPLE_DARK_TRIBE; }

/* ---- pictures, from the player's own copy ---- */

#define ROOM (MOST * 2 + 64)
static uint32_t own_pic[ALL_ENTRIES * VARIANTS];        /* guest memory: the head and pixels, then the colors */

typedef struct {
    int w, h;
    uint32_t pix[MOST];      /* 0xaarrggbb, as game_picture's; alpha 1 is shadow */
} Canvas;
#define SHADOW 0x01000000u

static uint16_t rgb565(uint32_t c) { return (uint16_t)((c >> 8 & 0xf800) | (c >> 5 & 0x7e0) | (c >> 3 & 0x1f)); }

/* the figure in the middle, no larger than it is; each pixel the mean of what it covers */
static void fit(Canvas *to, const uint32_t *all, int w, int h)
{
    int x0 = w, y0 = h, x1 = -1, y1 = -1;
    for (int i = 0; i < w * h; i++)
        if (all[i] >> 24 == 255)
            x0 = SDL_min(x0, i % w), x1 = SDL_max(x1, i % w), y0 = SDL_min(y0, i / w), y1 = SDL_max(y1, i / w);
    if (x1 < x0)
        return;
    int sw = x1 - x0 + 1, sh = y1 - y0 + 1;
    float k = SDL_min(1.0f, SDL_min((float)(to->w - 5) / (float)sw, (float)(to->h - 5) / (float)sh));
    int tw = (int)((float)sw * k), th = (int)((float)sh * k), ox = (to->w - tw) / 2, oy = (to->h - th) / 2;
    for (int y = 0; y < th; y++)
        for (int x = 0; x < tw; x++) {
            int u0 = (int)((float)x / k), u1 = SDL_min(sw, SDL_max(u0 + 1, (int)((float)(x + 1) / k)));
            int v0 = (int)((float)y / k), v1 = SDL_min(sh, SDL_max(v0 + 1, (int)((float)(y + 1) / k)));
            uint32_t r = 0, g = 0, b = 0, n = 0, of = 0;
            for (int v = v0; v < v1; v++)
                for (int u = u0; u < u1; u++, of++) {
                    uint32_t c = all[(v + y0) * w + u + x0];
                    if (c >> 24 == 255)
                        r += c >> 16 & 255, g += c >> 8 & 255, b += c & 255, n++;
                }
            if (n * 2 >= of && n)
                to->pix[(y + oy) * to->w + x + ox] = 255u << 24 | r / n << 16 | g / n << 8 | b / n;
        }
}

static bool solid(const Canvas *c, int x, int y) { return x >= 0 && y >= 0 && x < c->w && y < c->h && c->pix[y * c->w + x] >> 24 == 255; }

/* as the game's own are: a shadow to the lower right, gold corners round the one chosen, a dark and a light edge in lists */
static void dress(Canvas *c, int variant)
{
    Canvas was = *c;
    for (int y = 0; y < c->h; y++)
        for (int x = 0; x < c->w; x++) {
            uint32_t *at = &c->pix[y * c->w + x];
            if (solid(&was, x, y))
                continue;
            if (variant != LISTED)
                *at = solid(&was, x - 1, y - 1) || solid(&was, x - 2, y - 2) || solid(&was, x - 2, y - 1) ? SHADOW : 0;
            else if (solid(&was, x + 1, y) || solid(&was, x, y + 1) || solid(&was, x + 1, y + 1))
                *at = 0xff181008;
            else if (solid(&was, x - 1, y) || solid(&was, x, y - 1) || solid(&was, x - 1, y - 1))
                *at = 0xffe6dcb4;
        }
    static const uint32_t gold[3] = {0xffd5ae4a, 0xfffff060, 0xff3c2804};
    int len = c->w > 40 ? 14 : 10;
    for (int y = 0; variant == FRAMED && y < c->h; y++)
        for (int x = 0; x < c->w; x++) {
            int dx = SDL_min(x, c->w - 1 - x), dy = SDL_min(y, c->h - 1 - y), edge = SDL_min(dx, dy);
            if (edge < 3 && dx < len && dy < len)
                c->pix[y * c->w + x] = gold[edge];
        }
}

/* The game's packed format: 0 n leaves n pixels out, 1 n darkens them, 1 0 ends, others are colors; a run stays in its
 * line, long ones over several shift the rest. Head as another
 * picture's, whose own size stands in front. */
static uint32_t pack(const Canvas *c, uint32_t head)
{
    uint16_t colors[256] = {0};
    uint32_t at = guest_alloc(12 + ROOM + 512), out = at + 12, n = 2, k = 0, all = (uint32_t)(c->w * c->h);
    uint16_t keep = 0xffff;
    static uint8_t index[MOST];
again:
    n = 2;
    for (uint32_t i = 0; i < all; i++) {
        uint16_t v = rgb565(c->pix[i]) & keep;
        uint32_t f = 2;
        if (c->pix[i] >> 24 != 255)
            continue;
        while (f < n && colors[f] != v)
            f++;
        if (f == n && n == 256) {
            keep &= (uint16_t)(keep == 0xffff ? 0xf7de : keep == 0xf7de ? 0xe79c : 0xc718);
            goto again;
        }
        if (f == n)
            colors[n++] = v;
        index[i] = (uint8_t)f;
    }
    memcpy(MEM_PTR(at), MEM_PTR(head), 12);
    WW(at, (uint32_t)c->w), WW(at + 2, (uint32_t)c->h);
    WB(at + 8, RB(at + 8) & ~0x20u);
    while (k < all) {
        uint32_t what = c->pix[k] >> 24, run = 0;
        if (what == 255) {
            WB(out++, index[k++]);
            continue;
        }
        do
            run++, k++;
        while (k % (uint32_t)c->w && c->pix[k] >> 24 == what);
        WB(out++, what ? 1 : 0), WB(out++, run);
    }
    WB(out++, 1), WB(out++, 0);
    memcpy(MEM_PTR(at + 12 + ROOM), colors, sizeof colors);
    return at;
}

static uint32_t picture_of(uint32_t i, uint32_t head)
{
    int who = (int)(i / VARIANTS), w = 0, h = 0;
    if (own_pic[i])
        return own_pic[i];
    bool house = who >= FARM;
    uint32_t *all = house ? game_picture(opt.game_dir, BUILDING_FILES + PEOPLE_DARK_TRIBE, entries[who].kind, 0, &w, &h)
                                : game_picture(opt.game_dir, SETTLER_FILES + PEOPLE_DARK_TRIBE, entries[who].job, 1, &w, &h);
    static Canvas c;
    memset(&c, 0, sizeof c);
    c.w = house ? i % VARIANTS == LARGE ? 83 : 64 : 30, c.h = house ? i % VARIANTS == LARGE ? 74 : 50 : 47;
    if (all)
        fit(&c, all, w, h);
    else
        rt_log("dark_view: no picture of %s", entries[who].en);
    free(all);
    dress(&c, (int)(i % VARIANTS));
    return own_pic[i] = pack(&c, head);
}

MOD_REPLACE(FN_GUI_PICTURE)
{
    uint32_t out = ARG(0), number = ARG(1) & 0xffff;
    bool own = number >= OWN && number < OWN + MANA * VARIANTS;
    if (own)
        WD(ESP + 8, PIC_ANY_PACKED);
    MOD_ORIGINAL(FN_GUI_PICTURE);
    if (!own || !RD(out))
        return;
    uint32_t pic = picture_of(number - OWN, RD(out));
    WD(out, pic);
    WD(out + 4, pic + 12 + ROOM);
}

/* ---- names ---- */

/* in the game's code page; other languages get English */
static uint32_t own_text(uint32_t i)
{
    static uint32_t own[ALL_ENTRIES * 2];
    if (!own[i]) {
        const Entry *e = &entries[i / 2];
        bool german = RD(GAME_LANGUAGE) == 1;
        const char *s = i & 1 ? german ? e->info_de : e->info_en : german ? e->de : e->en;
        uint32_t to = own[i] = guest_alloc((uint32_t)strlen(s) + 1);
        for (; *s; s++)
            WB(to++, (uint8_t)*s == 0xc3 ? (uint8_t)*++s + 0x40u : (uint8_t)*s);
        WB(to, 0);
    }
    return own[i];
}

MOD_REPLACE(FN_GAME_TEXT)
{
    uint32_t i = (ARG(0) & 0xffff) - OWN;
    if (ARG(0) == 0xffffffffu || i >= ALL_ENTRIES * 2) {
        MOD_ORIGINAL(FN_GAME_TEXT);
        return;
    }
    MOD_RETURN(4, own_text(i));
}

/* ---- the GUI set ---- */

static uint32_t box_of(uint32_t set, uint32_t i) { return i < RD(set + SET_DIALOGS) ? set + RD(set + SET_OFFSETS + 4 * i) : 0; }

/* leaves only these controls of a dialog, the first in front */
static void keep_only(uint32_t box, const uint16_t *ids, size_t n)
{
    uint32_t kept = 0, all = box ? RW(box + DIALOG_CONTROLS) : 0;
    for (uint32_t k = 0; k < all; k++) {
        uint32_t c = box + DIALOG_HEAD + k * CONTROL;
        bool wanted = false;
        for (size_t i = 0; i < n && !wanted; i++)
            wanted = ids[i] == RW(c + C_ID);
        if (wanted && kept++ < k)
            memcpy(MEM_PTR(box + DIALOG_HEAD + (kept - 1) * CONTROL), MEM_PTR(c), CONTROL);
    }
    if (box)
        WW(box + DIALOG_CONTROLS, kept);
}

static void place(uint32_t box, uint32_t id, int x, int y)
{
    uint32_t c = box ? control_of(box, id) : 0;
    if (c)
        WW(c + C_X, (uint32_t)x), WW(c + C_Y, (uint32_t)y);
}

static void become(uint32_t box, uint32_t id, int who, int variant)
{
    uint32_t c = box ? control_of(box, id) : 0;
    if (!c)
        return;
    if (who != MANA) {
        WW(c + C_PIC, PIC_OF(who, variant));
        if (variant == PLAIN)
            WW(c + C_PIC_PRESSED, PIC_OF(who, FRAMED));
    } else {
        WW(c + C_PIC, PIC_MANA);
        WW(c + C_W, 32), WW(c + C_H, 32);
    }
    WW(c + C_TIP, NAME_OF(who));
    WW(c + C_TIP_EXT, NAME_OF(who) + 1);
}

/* who stands where: the button, the numbers beside it, the tool under it, which shows the mana here */
static const struct {
    uint16_t type, button, here, more, tool, cost;      /* the Romans' settler type there */
} made[TRAINED] = {
    {0x32, 0x4e3, 0x4e8, 0x4fb, 0x4f0, 0x4fe}, {0x31, 0x4e4, 0x4e9, 0x4fa, 0x4ef, 0x4ff}, {0x30, 0x4e7, 0x4ea, 0x4fc, 0x4f3, 0x501},
    {0x2f, 0x4e6, 0x4eb, 0x4f9, 0x4f1, 0x500}, {0x2e, 0x4e5, 0x4ec, 0x4fd, 0x4f2, 0x502},
};
static const struct {
    uint16_t picture, number;
} listed[ALL_PEOPLE] = {{0x504, 0x503}, {0x505, 0x524}, {0x506, 0x525}, {0x514, 0x526}, {0x509, 0x527}, {0x50e, 0x528}};

/* The houses, in the order of the game's rows: the Romans' type there and its button. The row has the price, which the
 * game shows at the bottom of the page for the house under the mouse. */
static const struct {
    uint8_t type, who;
    uint16_t button;
} built[] = {{3, FORTRESS, 0x175}, {2, HALL, 0x177}, {4, TEMPLE, 0x179}, {FARM_STAND_IN, FARM, FARM_BUTTON}};
#define BUILT (sizeof built / sizeof *built)

#define KEEP(box, ...) do { static const uint16_t ids_[] = {__VA_ARGS__}; keep_only(box, ids_, sizeof ids_ / sizeof *ids_); } while (0)

void dark_set(uint32_t set)
{
    uint32_t houses = box_of(set, BOX_HOUSES);
    if (!dark_mine() || !houses || !control_of(houses, FARM_BUTTON))
        return;
    KEEP(box_of(set, TABS_HOUSES), 0x218);
    KEEP(box_of(set, TABS_SETTLERS), 0x2e9, 0x2eb, 0x2ec);
    KEEP(houses, 0x175, 0x176, 0x177, 0x178, 0x179, 0x17a, FARM_BUTTON, 0x17c, 0x183, 0x184, 0x185, 0x186, HOUSES_COST, HOUSES_COST_TEXT);
    for (size_t i = 0; i < BUILT; i++)
        become(houses, built[i].button, built[i].who, PLAIN);
    become(houses, HOUSES_COST, MANA, PLAIN);

    uint32_t box = box_of(set, BOX_TRAINING);
    for (int i = 0; i < TRAINED; i++) {
        become(box, made[i].button, i, PLAIN);
        become(box, made[i].tool, MANA, PLAIN);
    }
    become(box, TRAINING_CARRIERS, MANA, PLAIN);
    place(box, TRAINING_CARRIERS, 86, 22);
    place(box, made[SWORDSMAN].tool, 17, 134), place(box, made[SWORDSMAN].cost, 22, 163);

    box = box_of(set, BOX_LIST);
    KEEP(box, 0x504, 0x503, 0x505, 0x524, 0x506, 0x525, 0x514, 0x526, 0x509, 0x527, 0x50e, 0x528, LIST_BEDS, LIST_BEDS_TEXT);
    for (int i = 0; i < ALL_PEOPLE; i++) {
        uint32_t number = box ? control_of(box, listed[i].number) : 0;
        place(box, listed[i].picture, 22 + 50 * i, 11);
        place(box, listed[i].number, 17 + 50 * i, 58);
        if (number)
            WW(number + C_W, 40);
        become(box, listed[i].picture, i, LISTED);
    }
    become(box, LIST_BEDS, MANA, PLAIN);
    place(box, LIST_BEDS, 22, 92);
    place(box, LIST_BEDS_TEXT, 60, 98);

    box = box_of(set, BOX_FIND);
    KEEP(box, 0x4d2, 0x4d3, 0x4d4, 0x4d5, 0x4d8, 0x4d9, 0x4dd, 0x4de, 0x4df);
    become(box, 0x4d4, SWORDSMAN, PLAIN);
    become(box, 0x4d5, BOWMAN, PLAIN);
    become(box, 0x4d8, GARDENER, PLAIN);
    become(box, 0x4d9, SHAMAN, PLAIN);

    box = box_of(set, BOX_SPECIALISTS);
    KEEP(box, 0x5aa, 0x5ab, 0x5ac, 0x5af, 0x5b0, 0x5b3, 0x5b4, 0x5b5, 0x5b6, 0x5b9, 0x5ba);
    become(box, 0x5ab, GARDENER, LISTED);
    become(box, 0x5ac, SHAMAN, LISTED);

    /* swordsmen and bowmen of the first level, where the squad leader is the gardener, where the priest the shaman */
    box = box_of(set, BOX_SOLDIERS);
    KEEP(box, 0x579, 0x57a, 0x57d, 0x583, 0x584, 0x587, 0x58d, 0x58e, 0x58f, 0x592, 0x593, 0x596, 0x59c, 0x59d, 0x59e, 0x59f, 0x5a0, 0x5a1,
         0x5a2, 0x5a3, 0x5a5, 0x5a6, 0x5a7, 0x5a8, 0x5a9);
    become(box, 0x57a, SWORDSMAN, LISTED);
    become(box, 0x57d, BOWMAN, LISTED);
    become(box, 0x583, GARDENER, LISTED);
    become(box, 0x5a1, SHAMAN, LISTED);
    place(box, 0x57d, 79, 54), place(box, 0x587, 79, 99), place(box, 0x596, 120, 53);
    place(box, 0x583, 19, 124), place(box, 0x58d, 19, 169), place(box, 0x59c, 60, 124);
    place(box, 0x5a1, 79, 124), place(box, 0x5a2, 79, 169), place(box, 0x5a3, 120, 124);
}

/* ---- the numbers ---- */

static struct {
    int houses[BUILT], sites[BUILT], people[ALL_PEOPLE], waiting[TRAINED], temples;
} tally;
static uint16_t temple[16];
static uint64_t tallied;

static uint32_t mana(void) { return RD(PLAYER_MANA + me() * PLAYER_MANA_SIZE) ^ PLAYER_MANA_KEY; }

static uint32_t cost_of(int i)
{
    uint32_t cost = RD(TEMPLE_COSTS + 4 * entries[i].slot);
    return cost ? RD(cost + TEMPLE_COST_MANA) : 0;
}

static uint32_t queue_at(uint32_t id, int i)
{
    uint32_t o = RD(MAP_OBJECTS + id * 4), role = o && RD(o) == VT_BUILDING ? RD(o + OBJ_ROLE) : 0;
    return role && RD(role) == VT_TEMPLE_ROLE ? role + TEMPLE_QUEUE + 4 * entries[i].slot : 0;
}

static void take_stock(void)
{
    memset(&tally, 0, sizeof tally);
    for (uint32_t id = 1; id < 0x10000; id++) {
        uint32_t o = RD(MAP_OBJECTS + id * 4);
        if (!o || RB(o + OBJ_PLAYER) >> 4 != me())
            continue;
        uint32_t kind = RW(o + OBJECT_KIND);
        bool ready = RD(o + OBJ_STATE) & OBJ_FINISHED;
        if (RD(o) == VT_SETTLER)
            for (int i = 0; i < ALL_PEOPLE; i++)
                tally.people[i] += entries[i].kind == kind;
        if (RD(o) != VT_BUILDING)
            continue;
        for (size_t i = 0; i < BUILT; i++)
            if (kind == entries[built[i].who].kind)
                ready ? tally.houses[i]++ : tally.sites[i]++;
        if (ready && queue_at(id, 0) && tally.temples < (int)(sizeof temple / sizeof *temple)) {
            temple[tally.temples++] = (uint16_t)id;
            for (int i = 0; i < TRAINED; i++)
                tally.waiting[i] += (int)RD(queue_at(id, i));
        }
    }
}

static void gui_call(uint32_t import, uint32_t a, uint32_t b, uint32_t c, uint32_t d, bool four)
{
    CPU saved = cpu;
    if (four)
        PUSH32(d);
    PUSH32(c);
    PUSH32(b);
    PUSH32(a);
    PUSH32(RD(GUI_ENGINE));
    guest_call(RD(import));
    cpu = saved;
}

static void say_number(uint32_t box, uint32_t id, int n)
{
    static uint32_t text;
    if (!text)
        text = guest_alloc(16);
    snprintf((char *)MEM_PTR(text), 16, "%d", n);
    gui_call(IMP_GUI_SET_TEXT, box, id, text, 0, false);
}

static bool price_shown;
/* beside the mana's sign: the price of the house under the mouse, else what he has */
static void show_mana(void)
{
    if (price_shown || !dark_mine() || !RD(GUI_ENGINE))
        return;
    CPU saved = cpu;
    say_number(BOX_HOUSES, HOUSES_COST_TEXT, (int)mana());
    cpu = saved;
}

MOD_REPLACE(FN_HOUSES_COST)
{
    price_shown = !(ARG(1) & 0xff);
    MOD_ORIGINAL(FN_HOUSES_COST);
    show_mana();
}

MOD_REPLACE(FN_HOUSES_NUMBERS)
{
    if (dark_mine()) {
        take_stock();
        for (uint32_t i = 0; i < HOUSES_ROWS; i++) {
            uint32_t row = HOUSES_TABLE + 16 * i;
            WD(row, i < BUILT ? built[i].type : 0);
            WD(row + 4, i < BUILT ? (uint32_t)tally.houses[i] : 0);
            WD(row + 8, i < BUILT ? (uint32_t)tally.sites[i] : 0);
            WD(row + 12, i < BUILT ? dark_tribe_price(entries[built[i].who].kind) : 0);
        }
    }
    MOD_ORIGINAL(FN_HOUSES_NUMBERS);
    show_mana();
}

MOD_REPLACE(FN_TRAINING_NUMBERS)
{
    bool dark = dark_mine() && RD(GUI_ENGINE);
    if (dark) {
        take_stock();
        for (uint32_t i = 0; i < TRAINING_ROWS; i++) {
            uint32_t row = TRAINING_TABLE + 24 * i;
            WD(row, i < TRAINED ? made[i].type : 0);
            WD(row + 4, i < TRAINED ? (uint32_t)tally.people[i] : 0);
            WD(row + 8, i < TRAINED ? (uint32_t)tally.waiting[i] : 0);
            WB(row + 12, 1);
            WD(row + 16, i < TRAINED ? cost_of((int)i) : 0);
        }
        WD(TRAINING_FREE, mana());
        WB(TRAINING_CAN, tally.temples > 0);
    }
    MOD_ORIGINAL(FN_TRAINING_NUMBERS);
    CPU saved = cpu;
    for (int i = 0; dark && i < TRAINED; i++) {
        gui_call(IMP_GUI_VISIBILITY, BOX_TRAINING, made[i].tool, 1, 0, false);
        gui_call(IMP_GUI_PICTURE, BOX_TRAINING, made[i].tool, PIC_MANA, 0, true);
        gui_call(IMP_GUI_VISIBILITY, BOX_TRAINING, made[i].cost, 1, 0, false);
        say_number(BOX_TRAINING, made[i].cost, (int)cost_of(i));
    }
    cpu = saved;
}

MOD_REPLACE(FN_LIST_NUMBERS)
{
    MOD_ORIGINAL(FN_LIST_NUMBERS);
    if (!dark_mine() || !RD(GUI_ENGINE))
        return;
    CPU saved = cpu;
    take_stock();
    for (int i = 0; i < ALL_PEOPLE; i++)
        say_number(BOX_LIST, listed[i].number, tally.people[i]);
    say_number(BOX_LIST, LIST_BEDS_TEXT, (int)mana());
    cpu = saved;
}

/* of those selected: health, what is missing of it, how many */
static void count_chosen(uint32_t to, int who)
{
    uint32_t from = RD(SELECTION_BEGIN), end = RD(SELECTION_END), sum[3] = {0};
    for (; from && from < end; from += 2) {
        uint32_t o = RD(MAP_OBJECTS + RW(from) * 4), kind = entries[who].kind;
        if (!o || RD(o) != VT_SETTLER || RW(o + OBJECT_KIND) != kind)
            continue;
        uint32_t most = RB(SETTLER_HEALTH + 44 * (kind + SETTLER_KINDS * (RB(o + OBJ_PLAYER) & 15))), now = RB(o + OBJ_HEALTH);
        sum[0] += SDL_min(now, most), sum[1] += most - SDL_min(now, most), sum[2]++;
    }
    for (uint32_t i = 0; i < 3; i++)
        WD(to + 4 * i, sum[i]);
}

MOD_REPLACE(FN_SPECIALISTS_NUMBERS)
{
    if (dark_mine()) {
        count_chosen(SPECIALISTS_TABLE, GARDENER);
        count_chosen(SPECIALISTS_TABLE + 12, SHAMAN);
    }
    MOD_ORIGINAL(FN_SPECIALISTS_NUMBERS);
}

MOD_REPLACE(FN_SOLDIERS_NUMBERS)
{
    if (dark_mine()) {
        count_chosen(SOLDIERS_LEADER, GARDENER);
        count_chosen(SOLDIERS_PRIEST, SHAMAN);
    }
    MOD_ORIGINAL(FN_SOLDIERS_NUMBERS);
}

/* the game only tells its pages what its own people do: twice a second the open one is written again */
void dark_tick(void)
{
    uint32_t page = RD(GUI_OPEN_DIALOGS + 4 * MENU_TYPE), fn = 0;
    if (!dark_mine() || !RD(MAP_HANDLER) || !page || host_time_us() - tallied < 500000u)
        return;
    tallied = host_time_us();
    if (page - 1 == BOX_HOUSES)
        fn = AT(FN_HOUSES_NUMBERS);
    else if (page - 1 == BOX_TRAINING)
        fn = AT(FN_TRAINING_NUMBERS);
    else if (page - 1 == BOX_LIST)
        fn = AT(FN_LIST_NUMBERS);
    if (!fn)
        return;
    CPU saved = cpu;
    guest_call(fn);
    cpu = saved;
}

/* ---- a click on a house ---- */

/* The game's temple and farm do nothing at a click: they open the window of the houses without work. Only who owns them
 * sees it, as with the others. */
static int house_of(uint32_t people, uint32_t type)
{
    for (size_t i = 0; people == PEOPLE_DARK_TRIBE && i < BUILT; i++)
        if (entries[built[i].who].kind == type)
            return built[i].who;
    return -1;
}

#define GAME_(fn) f_##fn
#define GAME(fn) GAME_(fn)
void GAME(FN_EYE_CATCHER_CLICKED)(void);
MOD_REPLACE(FN_TEMPLE_CLICKED) { GAME(FN_EYE_CATCHER_CLICKED)(); }
MOD_REPLACE(FN_MUSHROOM_FARM_CLICKED) { GAME(FN_EYE_CATCHER_CLICKED)(); }

MOD_REPLACE(FN_HOUSE_PICTURE)
{
    int who = house_of(ARG(0), ARG(1));
    if (who >= 0) {
        MOD_RETURN(0, PIC_OF(who, LARGE));
        return;
    }
    MOD_ORIGINAL(FN_HOUSE_PICTURE);
}

/* the last temple or fortress cannot be torn down by mistake: nobody gets another without mana */
MOD_REPLACE(FN_HOUSE_NAME)
{
    int who = house_of(ARG(0), ARG(1));
    if (RD(GUI_ENGINE) && dark_mine()) {
        take_stock();
        gui_call(IMP_GUI_VISIBILITY, BOX_HOUSE, HOUSE_TEAR_DOWN, (who != TEMPLE && who != FORTRESS) || tally.temples > 1, 0, false);
    }
    if (who >= 0) {
        MOD_RETURN(0, own_text(NAME_OF(who) - OWN));
        return;
    }
    MOD_ORIGINAL(FN_HOUSE_NAME);
}

/* ---- what the buttons send ---- */

/* To the temple with the least to do, or from the one with the most of these; 0 clears them all. */
static void train(int i, int more)
{
    uint32_t best = 0, load = 0;
    take_stock();
    for (int t = 0; t < tally.temples; t++) {
        uint32_t sum = RD(queue_at(temple[t], i));
        if (!more && sum)
            order_send(ORDER_TRAIN, (uint32_t)temple[t] << 16 | entries[i].kind, (uint32_t)-100);
        for (int k = 0; more > 0 && k < TRAINED; k++)
            sum += k == i ? 0 : RD(queue_at(temple[t], k));
        if (!best || (more > 0 ? sum < load : sum > load))
            best = temple[t], load = sum;
    }
    if (best && more && (more > 0 || load))
        order_send(ORDER_TRAIN, best << 16 | entries[i].kind, (uint32_t)more);
    tallied = 0;
}

/* The buttons and the keys name the Romans' houses and settlers in those places */
MOD_REPLACE(FN_EVENT_SEND)
{
    uint32_t event = ARG(1), number = RD(event + 4), what = RD(event + 8);
    bool house = number == EVENT_HOUSE_CHOSEN || number == EVENT_PLACE_BUILDING;
    if ((house || number == EVENT_TRAIN || number == EVENT_FIND) && dark_mine()) {
        if (house && RD(event + 12)) {
            uint32_t type = RD(event + 12), kind = 0;
            for (size_t i = 0; i < BUILT; i++)
                if (type == built[i].type || type == entries[built[i].who].kind)
                    kind = entries[built[i].who].kind;
            if (!kind) {
                MOD_RETURN(8, 1);
                return;
            }
            WD(event + 12, kind);
        } else if (house) {
            /* none any more */
        } else if (number == EVENT_TRAIN) {
            for (int i = 0; i < TRAINED; i++)
                if (made[i].type == what) {
                    CPU saved = cpu;
                    train(i, (int)RD(event + 12));
                    cpu = saved;
                }
            MOD_RETURN(8, 1);
            return;
        } else if (what == made[GARDENER].type || what == made[SHAMAN].type) {
            WD(event + 8, entries[what == made[SHAMAN].type ? SHAMAN : GARDENER].kind);
        }
    }
    MOD_ORIGINAL(FN_EVENT_SEND);
}

MOD("dark_view", 0);
