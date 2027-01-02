/* The living map: day and night, seasons, weather, grass, water and life around the houses, drawn
 * over the game's own picture (runtime/world.metal). Only drawn: nothing here writes what the
 * simulation reads or asks its random generator, so two players may see different weather and stay in step. */
#ifdef __APPLE__
#include <dispatch/dispatch.h>
#endif
#include <SDL3/SDL.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "addr.h"
#include "patchlist.h"
#include "peace.h"
#include "sharp.h"
#include "children.h"

#define TICKS_PER_MINUTE 840u           /* 14 a second at normal speed */
#define SPRITES 0x4e0                   /* GfxEngine's queue */
#define MASK_SCALE 2                    /* the masks are this much coarser than the picture */

typedef struct {
    float x, y, z, rhw;
    uint32_t color, specular;           /* BGRA */
    float u, v;
} Vert;

typedef struct {
    Vert *v;
    uint32_t n, cap;
} Mesh;

static GpuTex *noise_tex, *atlas, *glow, *mask[3], *lights, *copy, *ground;
static int view_w, view_h;
static GpuWorld world;
static Mesh light_mesh, house_lights;   /* the second is the drawer's */
static float night, dusk, rain, hour;     /* hour: 0 to 1, the day */
static uint32_t today;

/* ---- the object a sprite belongs to ---- */

typedef struct {
    GpuSprite s;
    int row;                    /* of the map */
    uint32_t place;             /* y << 16 | x */
    int mill;                   /* its place in sweeps, or -1 */
    bool ship;
    int player;
    float x, y;                 /* a settler's: where its feet are on the screen */
} Tag;
#define KEPT_HOUSES 256
#define THINGS 1024
static Tag tags[SPRITES], now;
static int flushing = -1;               /* the entry of the queue being drawn */
static bool main_view;
#define NO_FIGURE 255

static float hash1(uint32_t a, uint32_t b)
{
    uint32_t h = a * 0x9e3779b1u ^ b * 0x85ebca77u;
    h = (h ^ h >> 15) * 0x2c1b3c6du;
    h = (h ^ h >> 12) * 0x297a2d39u;
    return (float)((h ^ h >> 15) & 0xffffff) / 16777216.0f;
}

static inline uint32_t cell_at(int x, int y)
{
    uint32_t n = RD(MAP_WIDTH);
    x = x < 0 ? 0 : x >= (int)n ? (int)n - 1 : x, y = y < 0 ? 0 : y >= (int)n ? (int)n - 1 : y;
    return (uint32_t)y * n + (uint32_t)x;
}

static bool is_sea(uint32_t type) { return type <= 7; }
static bool is_river(uint32_t type) { return type >= 96 && type <= 99; }

/* whether the water at a cell or beside it is a river's: its bank must not get the sea's surf */
static bool at_river(uint32_t map, int x, int y)
{
    for (int j = -1; j <= 1; j++)
        for (int i = -1; i <= 1; i++)
            if (is_river(RB(map + cell_at(x + i, y + j) * 4 + 1)))
                return !is_sea(RB(map + cell_at(x, y) * 4 + 1));
    return false;
}

static int kind_of(uint32_t vtable)
{
    switch (vtable) {
    case VT_TREE: return SPRITE_TREE;
    case VT_DECO: return SPRITE_DECO;
    case VT_PILE: return SPRITE_PILE;
    case VT_SETTLER: return SPRITE_SETTLER;
    case VT_LAND_ANIMAL: return SPRITE_ANIMAL;
    case VT_BUILDING: return SPRITE_BUILDING;
    case VT_PLANT: return SPRITE_PLANT;
    case VT_STONE: return SPRITE_STONE;
    default: return SPRITE_PLAIN;
    }
}

/* Where a mill's sails turn: an ellipse around all pictures of them in Gfx, for each people, known by the width of
 * the house's picture: its middle, seen from the object's cell, and its shape. */
#define WINDMILL 9
static const struct { int width; float x, y, xx, xy, yy; } sweeps[4] = {
    {327, 36.6f, -87.1f, 0.000303f, 0.000139f, 0.000198f},
    {268, 43.3f, -20.3f, 0.000186f, 0.000052f, 0.000124f},
    {284, 59.2f, -104.0f, 0.000317f, 0.000074f, 0.000129f},
    {317, 26.7f, -73.4f, 0.000197f, 0.000073f, 0.000140f},
};

/* GfxEngine asks for an object's picture just before it queues it */
static bool asked, flying;

void unpack(uint16_t *row, uint32_t pitch, int w, const uint8_t *in, const uint16_t *palette);

/* The answer names the house's own picture, without what moves on it, and its palette: snow lies behind the sails, too. */
typedef struct { uint16_t *px; int w, h; float x, y, shape; } Mill;

static void mill_job(void *args)
{
    const Mill *m = args;
    sharp_mill(m->px, m->w, m->h, m->x, m->y, m->shape);
    free(m->px);
}

static void mill_picture(int mill, uint32_t info)
{
    uint32_t pic = RD(info);
    int w = RW(pic), h = RW(pic + 2);
    uint16_t *px = calloc((size_t)w * (h + 2), 2);
    if (px) {
        unpack(px, (uint32_t)w * 2, w, MEM_PTR(pic + 12), (const uint16_t *)MEM_PTR(RD(info + 4)));
        draw_later(mill_job, &(Mill){px, w, h, (float)(int16_t)RW(pic + 4) + sweeps[mill].x, (float)(int16_t)RW(pic + 6) + sweeps[mill].y, sweeps[mill].xx}, sizeof(Mill));
    }
}

/* world_places.h */
static void spots_until(int row);
static void home_tree(uint32_t o, uint32_t info);
static void look_for_places(uint32_t map, uint32_t n);

MOD_REPLACE(FN_OBJECT_INFO)
{
    if (main_view)
        spots_until((int)RD(EBP - PASS_ROW));
    uint32_t id = ECX & 0xffff, o = id ? RD(MAP_OBJECTS + id * 4) : 0;
    MOD_ORIGINAL(FN_OBJECT_INFO);
    if (!main_view)
        return;
    memset(&now, 0, sizeof now);
    asked = true;
    now.mill = -1;
    now.row = (int)RD(EBP - PASS_ROW);
    if (!o || !EAX)
        return;
    now.s.kind = kind_of(RD(o));
    flying = false;
    now.s.species = (int)(RD(o + OBJ_TYPE) & 0xffff);
    now.s.id = RD(o + 4);
    /* a building site is drawn anew at every step: without snow and all that until it is a house */
    if (now.s.kind == SPRITE_BUILDING && !(RD(o + OBJ_STATE) & OBJ_FINISHED))
        now.s.kind = SPRITE_PILE, now.s.site = patch_on(P_VILLAGE) && RD(EAX) ? RW(RD(EAX) + 2) - 2 : 0;
    now.place = RD(o + OBJ_PLACE);
    if (now.s.kind == SPRITE_SETTLER && RD(EAX)) {
        now.x = RB(RD(EAX) + 2), now.y = RB(RD(EAX) + 3);
        /* pictures are numbered through, every people from its own million on: unrolling the cloth, and walking with it */
        static const struct { uint32_t from, to; } protest[] = {{1003426, 1003611}, {1103552, 1103755}, {1203492, 1203671}, {1403864, 1404067}};
        uint32_t number = RD(RD(EAX) + 4);
        for (uint32_t i = 0; i < SDL_arraysize(protest); i++)
            if (number >= protest[i].from && number <= protest[i].to)
                now.s.species = PROTEST;
    }
    now.player = RB(o + OBJ_PLAYER) >> 4;
    static const uint32_t ships[] = VT_SHIPS;
    for (uint32_t i = 0; i < SDL_arraysize(ships); i++)
        now.ship |= RD(o) == ships[i];
    for (int i = 0; now.s.kind == SPRITE_BUILDING && now.s.species == WINDMILL && i < 4; i++)
        if ((int)RW(RD(EAX)) == sweeps[i].width)
            now.mill = i;
    static bool told[SDL_arraysize(sweeps)];
    if (now.mill >= 0 && !told[now.mill])
        told[now.mill] = true, mill_picture(now.mill, EAX);
    /* the river is drawn wider than the game's own, over the roots of what grows at its bank */
    if ((now.s.kind == SPRITE_DECO || now.s.kind == SPRITE_PLANT) && patch_on(P_NATURE))
        now.s.hidden = at_river(RD(MAP_CELLS), (int)(now.place & 0xffff), (int)(now.place >> 16)) ||
                       at_river(RD(MAP_CELLS), (int)(now.place & 0xffff), (int)(now.place >> 16) + 1);
    if (now.s.kind == SPRITE_TREE)
        now.s.sway = patch_on(P_NATURE) ? 2.4f : 0;
    if (now.s.kind == SPRITE_TREE && patch_on(P_NATURE))
        home_tree(o, EAX);
    if (now.s.kind == SPRITE_PLANT && patch_on(P_NATURE)) {
        /* a gust goes from field to field */
        now.s.sway = 2.4f, now.s.wave = 100 + (float)(now.place & 0xffff) * 0.35f - (float)(now.place >> 16) * 0.17f;
    }
}

static float float_at(uint32_t at)
{
    union { uint32_t i; float f; } u = {RD(at)};
    return u.f;
}

MOD_REPLACE(FN_QUEUE_SPRITE)
{
    uint32_t at = RD(SPRITE_QUEUE_N);
    if (main_view && at < SPRITES) {
        tags[at] = now;
        tags[at].x = now.x * world.v[0][1] + float_at(ESP + 8), tags[at].y = now.y * world.v[0][1] + float_at(ESP + 12);
        /* A post or ball: what no object's drawing queues, or what nobody asked for. The question alone does not tell:
         * an object just outside the view is asked for and never queued, and a post would carry its torch. */
        uint32_t from = RD(ESP), by = RD(EBP + 4);
        bool own = by - OBJECT_DRAWS < OBJECT_DRAWS_SIZE;
        if ((from == MARK_QUEUED && !(own && asked)) || (from == MARK_QUEUED_DIM && !own))
            memset(&tags[at].s, 0, sizeof tags[at].s), tags[at].s.kind = SPRITE_PILE, tags[at].s.mark = true;
    }
    /* An effect is no object: it came with the kind of whatever was asked for before it, often a tree just outside
     * the view and another one in every frame, and so with that one's shadow, wind and picture. */
    if (main_view && (flying || !asked || now.s.kind != SPRITE_ANIMAL) && RD(ESP) == EFFECT_QUEUED && RD(EBP + 4) == EFFECT_BY && at < SPRITES) {
        memset(&tags[at].s, 0, sizeof tags[at].s);
        tags[at].s.kind = SPRITE_PILE, tags[at].s.species = EFFECT;
        tags[at].mill = -1, tags[at].ship = false, tags[at].place = 0;
    }
    if (main_view)
        asked = flying = false;
    /* what comes without being asked for (birds, what a settler carries) holds no torch */
    if (now.s.kind == SPRITE_SETTLER)
        now.s.species = NO_FIGURE;
    MOD_ORIGINAL(FN_QUEUE_SPRITE);
}

/* What flies on its own (birds, gulls, butterflies) has its place told by whole ticks, 14 a second: here by the time
 * in between, too, and round where the game's way has a corner. */
MOD_REPLACE(FN_FLYING_EFFECT)
{
    static struct { float x, y; uint64_t at; } was[4096];
    static uint32_t tick;
    static uint64_t since;
    uint32_t e = ECX, to = EDX, ticks = RD(ESP + 4), now_tick = RD(RD(GAME_STATE_PTR) + GAME_TICK);
    uint64_t ns = SDL_GetTicksNS();
    MOD_ORIGINAL(FN_FLYING_EFFECT);
    flying = true;
    if (now_tick != tick)
        tick = now_tick, since = ns;
    if (!patch_on(P_NATURE))
        return;
    float whole = (float)RB(e + 3), t = SDL_min((float)ticks + SDL_min((float)(ns - since) * 14e-9f, 1), whole), p[2];
    if (whole <= 0)
        t = 0, whole = 1;
    for (int i = 0; i < 2; i++) {
        float from = (float)(int32_t)RD(e + 0x20 + (uint32_t)i * 4), end = (float)(int32_t)RD(e + 0x28 + (uint32_t)i * 4);
        p[i] = from + (end - from) * t / whole;
    }
    uint32_t k = e / 60 % 4096;
    float dx = p[0] - was[k].x, dy = p[1] - was[k].y, passed = (float)(ns - was[k].at) * 1e-9f;
    if (passed < 0.3f && dx * dx + dy * dy < 80 * 80) {
        float near = 1 - expf(-passed / 0.13f);
        p[0] = was[k].x + dx * near, p[1] = was[k].y + dy * near;
    }
    was[k].x = p[0], was[k].y = p[1], was[k].at = ns;
    union { float f; uint32_t i; } x = {p[0]}, y = {p[1]};
    WD(to + EFFECT_X, x.i), WD(to + EFFECT_Y, y.i);
}

/* the game's waves lie over the water as a second pattern: ours has its own */
MOD_REPLACE(FN_DRAW_WAVE)
{
    if (main_view && patch_on(P_NATURE))
        MOD_RETURN(0, 0);
    else
        MOD_ORIGINAL(FN_DRAW_WAVE);
}

/* ---- lights ---- */

static Vert *more(Mesh *m, uint32_t n)
{
    if (m->n + n > m->cap) {
        m->cap = (m->n + n) * 2;
        if (!(m->v = realloc(m->v, m->cap * sizeof *m->v)))
            fatal("out of memory for the living map");
    }
    m->n += n;
    return m->v + m->n - n;
}

static uint32_t bgra(float r, float g, float b, float a)
{
#define BYTE(x) (uint32_t)((x) < 0 ? 0 : (x) > 1 ? 255 : (x) * 255 + 0.5f)
    return BYTE(b) | BYTE(g) << 8 | BYTE(r) << 16 | BYTE(a) << 24;
}

/* two triangles over x0..x1, y0..y1, in target pixels */
static void rect(Vert *v, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, uint32_t c)
{
    x0 -= 0.5f, y0 -= 0.5f, x1 -= 0.5f, y1 -= 0.5f;
    const Vert q[6] = {
        {x0, y0, 0, 1, c, 0, u0, v0}, {x1, y0, 0, 1, c, 0, u1, v0}, {x0, y1, 0, 1, c, 0, u0, v1},
        {x1, y0, 0, 1, c, 0, u1, v0}, {x1, y1, 0, 1, c, 0, u1, v1}, {x0, y1, 0, 1, c, 0, u0, v1},
    };
    memcpy(v, q, sizeof q);
}

static void light_on(Mesh *lights_to, float x, float y, float radius, float r, float g, float b, float k)
{
    x /= MASK_SCALE, y /= MASK_SCALE, radius *= world.v[0][1] / MASK_SCALE * 2.1f;
    if (k <= 0.004f)
        return;
    rect(more(lights_to, 6), x - radius, y - radius * 0.72f, x + radius, y + radius * 0.72f, 0, 0, 1, 1,
         bgra(r * k * 0.42f, g * k * 0.42f, b * k * 0.42f, 0));
}

static void light(float x, float y, float radius, float r, float g, float b, float k) { light_on(&light_mesh, x, y, radius, r, g, b, k); }

/* ---- our own little pictures ---- */

#include "world_art.h"
static void find_wrecks(uint32_t map, uint32_t n);

static void picture(GpuTex *target, int art, float x, float y, bool flip, float shade, float alpha)
{
    const Art *a = &arts[art];
    /* the torch and the lamp are drawn in the game's own pixels, the rest in half ones */
    float z = world.v[0][1] / 2, size = art < ART_HEN ? 2 * z : z, w = (float)a->w * size, h = (float)a->h * size;
    /* on the map's own grid of pixels, so that nothing shimmers */
    x = floorf((x - world.v[1][0]) / z) * z + world.v[1][0], y = floorf((y - world.v[1][1]) / z) * z + world.v[1][1];
    Vert v[6];
    float u0 = (float)a->x / ATLAS, u1 = (float)(a->x + a->w) / ATLAS;
    rect(v, x, y, x + w, y + h, flip ? u1 : u0, (float)a->y / ATLAS_HIGH, flip ? u0 : u1, (float)(a->y + a->h) / ATLAS_HIGH,
         bgra(shade, shade, shade, alpha));
    GpuState st = {.blend = true, .scissor = {0, 0, view_w, view_h}};
    gpu_world_sprite(&(GpuSprite){.kind = SPRITE_ATLAS});
    gpu_draw_tl(target, atlas, v, 6, &st);
}

static GpuTex *target_now;

/* ---- the map ---- */

static uint8_t *shore, *wear, *burnt;   /* per cell: distance to the shore, trodden, burnt */
static uint8_t *water;                  /* per cell: the kind of the water in it, on land of the nearest */
enum { WATER_RIVER = 1, WATER_LAKE, WATER_SEA };
static uint8_t *peak;                   /* per cell: the summit's snow, on the rock below it less with every step */
static uint32_t shore_map, shore_n;
static uint64_t shore_at;



/* A lake has the sea's ground types. What tells it apart: no way over water leads to the edge of the map. */
static void find_lakes(uint32_t map, uint32_t n)
{
    uint32_t *todo = malloc((size_t)n * n * sizeof *todo), many = 0;
    if (!todo)
        fatal("out of memory for the living map");
    for (uint32_t i = 0; i < n * n; i++) {
        uint32_t type = RB(map + i * 4 + 1), x = i % n, y = i / n;
        water[i] = is_river(type) ? WATER_RIVER : is_sea(type) ? WATER_LAKE : 0;
        if (water[i] == WATER_LAKE && (!x || !y || x == n - 1 || y == n - 1))
            water[i] = WATER_SEA, todo[many++] = i;
    }
    /* what floods in from the edge has all four neighbours, but for the edge itself */
    while (many) {
        uint32_t i = todo[--many], x = i % n, y = i / n;
        const uint32_t to[4] = {x ? i - 1 : i, x < n - 1 ? i + 1 : i, y ? i - n : i, y < n - 1 ? i + n : i};
        for (int k = 0; k < 4; k++)
            if (water[to[k]] == WATER_LAKE)
                water[to[k]] = WATER_SEA, todo[many++] = to[k];
    }
    free(todo);
}

/* The game takes a lake for the sea and lets gulls loose there. Blocks without a cell for them have to go: it tries
 * them until one fits. */
MOD_REPLACE(FN_LOOSE_GULLS)
{
    uint32_t hive = ECX, from = RD(ECX + GULL_BLOCKS), to = RD(ECX + GULL_BLOCKS + 4), n = RD(MAP_WIDTH), kept = from;
    if (patch_on(P_NATURE) && from && water && n && n == shore_n) {
        CPU saved = cpu;
        for (uint32_t b = from; b < to; b += 4) {
            uint32_t bx = (RD(b) & 0xffff) * 16, by = (RD(b) >> 16) * 16;
            bool fits = false;
            for (uint32_t i = 0; i < 256 && !fits; i++) {
                uint32_t x = bx + (i & 15), y = by + (i >> 4);
                if (x >= n || y >= n || water[y * n + x] != WATER_SEA)
                    continue;
                PUSH32(y), PUSH32(x);
                ECX = hive;
                guest_call(FN_GULL_CELL);
                fits = AL;
                cpu = saved;
            }
            if (fits)
                WD(kept, RD(b)), kept += 4;
        }
        WD(ECX + GULL_BLOCKS + 4, kept);
    }
    MOD_ORIGINAL(FN_LOOSE_GULLS);
}

/* Full on the summit, half where the game's snow begins; from there it runs out over PEAK_STEPS cells of rock. */
#define PEAK_STEPS 8
static void find_peaks(uint32_t map, uint32_t n)
{
    for (uint32_t i = 0; i < n * n; i++) {
        uint32_t type = RB(map + i * 4 + 1);
        peak[i] = type >= 128 ? 255 : type == 35 ? 128 : 0;
    }
    for (int step = 1; step <= PEAK_STEPS; step++) {
        uint8_t from = (uint8_t)(128 - 128 * (step - 1) / PEAK_STEPS), to = (uint8_t)(128 - 128 * step / PEAK_STEPS);
        for (uint32_t y = 1; to && y + 1 < n; y++)
            for (uint32_t x = 1; x + 1 < n; x++) {
                uint32_t i = y * n + x, type = RB(map + i * 4 + 1);
                /* a cell's six neighbours, as the game has them */
                if (!peak[i] && type >= 32 && type < 35 &&
                    (peak[i - 1] >= from || peak[i + 1] >= from || peak[i - n] >= from || peak[i + n] >= from || peak[i - n - 1] >= from || peak[i + n + 1] >= from))
                    peak[i] = to;
            }
    }
}

/* tells whether the water or the mountains changed, which they seldom do */
static uint32_t shore_sum;
static uint32_t ground_sum(uint32_t map, uint32_t n)
{
    const uint8_t *cell = MEM_PTR(map);
    uint32_t sum = 1;
    for (uint32_t i = 0; i < n * n; i++) {
        uint32_t type = cell[i * 4 + 1];
        sum += (is_sea(type) ? 1 : is_river(type) ? 2 : type >= 32 ? type : 0) * (i * 0x9e3779b1u | 1);
    }
    return sum;
}

/* distances to the nearest cell of the other kind, in the game's pixels, two for a step: 128 the shore */
static void find_shore(uint32_t map, uint32_t n)
{
    if (n != shore_n) {
        free(shore), free(wear), free(burnt), free(water), free(peak);
        shore = malloc((size_t)n * n), water = malloc((size_t)n * n), peak = malloc((size_t)n * n), wear = calloc(n, n), burnt = calloc(n, n);
        if (!shore || !wear || !burnt || !water || !peak)
            fatal("out of memory for the living map");
        shore_n = n;
    } else if (map != shore_map) {
        memset(wear, 0, (size_t)n * n);
        memset(burnt, 0, (size_t)n * n);
    }
    shore_map = map, shore_sum = ground_sum(map, n);
    uint16_t *d = malloc((size_t)n * n * 2);
    bool *wet = malloc((size_t)n * n);
    if (!d || !wet)
        fatal("out of memory for the living map");
    for (uint32_t i = 0; i < n * n; i++) {
        uint32_t type = RB(map + i * 4 + 1);
        wet[i] = is_sea(type) || is_river(type);
        d[i] = 999;
    }
    find_lakes(map, n);
    find_peaks(map, n);
    for (int pass = 0; pass < 2; pass++)
        for (uint32_t k = 0; k < n * n; k++) {
            uint32_t i = pass ? n * n - 1 - k : k, x = i % n, y = i / n;
            int s = pass ? 1 : -1;
            /* a step to the side is 24 pixels, one to the next row 17 */
            const struct { int dx, dy; uint16_t cost; } to[3] = {{s, 0, 24}, {0, s, 17}, {s, s, 17}};
            for (int j = 0; j < 3; j++) {
                int xx = (int)x + to[j].dx, yy = (int)y + to[j].dy;
                if (xx < 0 || yy < 0 || xx >= (int)n || yy >= (int)n)
                    continue;
                uint32_t o = (uint32_t)yy * n + (uint32_t)xx;
                uint16_t v = wet[o] != wet[i] ? to[j].cost / 2 : (uint16_t)(d[o] + to[j].cost);
                if (v < d[i]) {
                    d[i] = v;
                    if (!wet[i])
                        water[i] = water[o];
                }
            }
        }
    for (uint32_t i = 0; i < n * n; i++) {
        int v = d[i] / 2 > 126 ? 126 : d[i] / 2;
        shore[i] = (uint8_t)(wet[i] ? 128 + v : 128 - v);
    }
    free(d), free(wet);
}

static float grass_on(uint32_t type)
{
    if (type >= 16 && type <= 25)
        return type == 24 || type == 25 ? 0.75f : 1;
    return type == 32 ? 0.35f : 0;
}

/* The mountains, half at their foot. Mines need them: snow must not hide where they are. */
static float rock_on(uint32_t type) { return type >= 32 && type <= 35 ? 1 : type == 17 ? 0.5f : 0; }

static float snow_on(uint32_t type) { return is_sea(type) || is_river(type) ? 0 : 1; }

/* the view: where a cell lies on the screen, as f_18c06760 of GfxEngine */
static struct { float sx, sy, x0, y0, lift; } cam;

static void read_camera(void)
{
    float sx = (float)(int32_t)RD(CELL_W) / 65536, sy = (float)(int32_t)RD(CELL_H) / 65536;
    float height;
    memcpy(&height, MEM_PTR(HEIGHT_FACTOR), 4);
    cam.sx = sx, cam.sy = sy;
    cam.x0 = (float)(int32_t)RD(VIEW_LEFT) - (float)(int32_t)RD(VIEW_OFF_X) - ((float)(int32_t)RD(VIEW_X) + 1.5f) * sx;
    cam.y0 = -(float)(int32_t)RD(VIEW_OFF_Y) - ((float)(int32_t)RD(VIEW_Y) + 1) * sy;
    cam.lift = height * 1.65f * -0.03125f / 65536;
}

static void cell_place(int x, int y, uint32_t cell, float *px, float *py)
{
    *px = cam.x0 + ((float)x - (float)y / 2) * cam.sx;
    *py = cam.y0 + (float)y * cam.sy + (float)RB(cell) * cam.lift;
}

/* How bright the fog leaves each cell on the screen, 0 to 1. The game works it out every 40 ticks and the dark
 * jumps back by several cells: here it glides there, and its jagged edge is rounded. */
static float *lit;
static uint32_t *lit_at, lit_n;
static uint32_t lit_map;

static float game_light(uint32_t cell) { return 1 - (float)(RB(cell + 3) & 63) / 63; }

/* Nearly dark ground goes black: too little of its picture is left to brighten evenly. */
static float fog_light(uint32_t cell)
{
    float is = game_light(cell), t = SDL_clamp((is - 0.05f) / 0.30f, 0, 1);
    return is * t * t * (3 - 2 * t);
}

#define FOG_REACH 4

static float light_glides(uint32_t map, int x, int y, uint32_t at, uint32_t ms)
{
    float is = fog_light(map + at * 4), to = is;
    bool even = true;
    for (int j = -FOG_REACH; j <= FOG_REACH && even; j += FOG_REACH / 2)
        for (int i = -FOG_REACH; i <= FOG_REACH && even; i += FOG_REACH / 2)
            even = RB(map + cell_at(x + i + j / 2, y + j) * 4 + 3) << 2 == (RB(map + at * 4 + 3) << 2);
    if (!even) {
        float sum = 0, all = 0;
        for (int j = -FOG_REACH; j <= FOG_REACH; j++)
            for (int i = -FOG_REACH; i <= FOG_REACH; i++) {
                float w = (float)((FOG_REACH + 1 - abs(i)) * (FOG_REACH + 1 - abs(j)));
                sum += w * fog_light(map + cell_at(x + i + j / 2, y + j) * 4), all += w;
            }
        to = sum / all;
    }
    /* what was not on the screen has nothing to glide from */
    lit[at] = ms - lit_at[at] > 400 ? to : lit[at] + (to - lit[at]) * (1 - expf(-(float)(ms - lit_at[at]) / 700));
    lit_at[at] = ms;
    return lit[at];
}

/* for a sprite on a cell: the share of light it must lose to match the ground */
static float light_missing(uint32_t place)
{
    uint32_t at = cell_at((int)(place & 0xffff), (int)(place >> 16));
    float is = game_light(RD(MAP_CELLS) + at * 4);
    if (!lit || at >= lit_n * lit_n || is < 0.015f || SDL_GetTicks() - lit_at[at] > 400)
        return 0;
    return 1 - powf(SDL_min(lit[at] / is, 2.5f), 1.6f);
}

/* what lies on the visible ground, four values for each cell in each mask */
typedef struct { GpuCorner *out; uint32_t map, n, ms; int y0, cols; } MaskRows;

/* One row of cells. Several cores do them at once: it writes to its own row and its own cells of lit alone. */
static void mask_row(void *rows, size_t k)
{
    const MaskRows *m = rows;
    const uint32_t map = m->map, n = m->n;
    const int y = m->y0 + (int)k;
    const float s = 1.0f / MASK_SCALE;
    GpuCorner *out = m->out + k * (size_t)m->cols;
    /* the first column of an even row; the next one down starts half a cell to the left */
    int x0 = (int)floorf(-cam.x0 / cam.sx + (float)(y & ~1) / 2) - 1;
    for (int i = 0; i < m->cols; i++) {
        int x = x0 + i;
        uint32_t at = cell_at(x, y), c = map + at * 4, type = RB(c + 1);
        bool inside = x >= 0 && y >= 0 && x < (int)n && y < (int)n;
        float px, py, is = inside ? game_light(c) : 0, seen = inside ? light_glides(map, x, y, at, m->ms) : 0;
        cell_place(x, y, c, &px, &py);
        float path = type == 28 ? 0.8f : (float)wear[at] / 255;
        *out++ = (GpuCorner){px * s, py * s,
                             {bgra((float)shore[at] / 255, grass_on(type), seen, path),
                              bgra(snow_on(type), (float)burnt[at] / 255, is, at_river(map, x, y)),
                              /* stone on a way, else the summit's snow */
                              bgra(rock_on(type), type == 28 || type == 29, type == 29 ? 1 : (float)peak[at] / 255, water[at] == WATER_LAKE)},
                             {0}};
    }
}

static void draw_masks(void)
{
    uint32_t map = RD(MAP_CELLS), n = RD(MAP_WIDTH), ms = (uint32_t)SDL_GetTicks();
    if (map != lit_map || n != lit_n) {
        free(lit), free(lit_at);
        lit = calloc((size_t)n * n, sizeof *lit), lit_at = calloc((size_t)n * n, sizeof *lit_at);
        if (!lit || !lit_at)
            fatal("out of memory for the living map");
        lit_map = map, lit_n = n;
    }
    if (map != shore_map || n != shore_n || SDL_GetTicks() > shore_at + 30000) {
        if (map != shore_map || n != shore_n || ground_sum(map, n) != shore_sum)
            find_shore(map, n);
        find_wrecks(map, n);
        shore_at = SDL_GetTicks();
    }
    look_for_places(map, n);
    /* an even row first, and a width that stays while the zoom changes a little: gpu_world_grid's net */
    int y0 = ((int)(-cam.y0 / cam.sy) - 2) & ~1, y1 = (int)(((float)view_h - cam.y0 - 150 * cam.lift) / cam.sy) + 2;
    int cols = ((int)((float)view_w / cam.sx) + 6 + 31) & ~31;    /* a row loses up to two at its right end */
    for (int i = 0; i < 3; i++)
        gpu_tex_clear(mask[i]);
    GpuCorner *corners = malloc((size_t)cols * (size_t)(y1 - y0 + 1) * sizeof *corners);
    if (!corners)
        fatal("out of memory for the living map");
    MaskRows m = {corners, map, n, ms, y0, cols};
#ifdef __APPLE__
    dispatch_apply_f((size_t)(y1 - y0 + 1), dispatch_get_global_queue(QOS_CLASS_USER_INTERACTIVE, 0), &m, mask_row);
#else
    for (int y = y0; y <= y1; y++)
        mask_row(&m, (size_t)(y - y0));
#endif
    gpu_world_grid(mask, corners, cols, y1 - y0 + 1);
}

/* ---- time ---- */

static float ramp(float x, float a, float b)
{
    float t = SDL_clamp((x - a) / (b - a), 0, 1);
    return t * t * (3 - 2 * t);
}

/* How much of the land is white. Between a quarter and a half the snow lies in patches, with slush and grass
 * among them: the first snow and the last one stay there for a while, some five minutes of a season's thirty. */
static float snow_cover(float s)
{
    static const float at[][2] = {{2.85f, 0}, {2.95f, 0.25f}, {3.13f, 0.46f}, {3.30f, 1}, {3.66f, 1}, {3.78f, 0.47f}, {3.95f, 0.24f}, {4.0f, 0}};
    for (size_t i = 1; i < SDL_arraysize(at); i++)
        if (s >= at[i - 1][0] && s < at[i][0])
            return at[i - 1][1] + (at[i][1] - at[i - 1][1]) * (s - at[i - 1][0]) / (at[i][0] - at[i - 1][0]);
    return 0;
}

static void set_time(void)
{
    uint32_t tick = RD(RD(GAME_STATE_PTR) + GAME_TICK);
    float minutes = (float)SDL_clamp(settings_get("day_minutes", 20), 2, 240);
    double days = (double)tick / (TICKS_PER_MINUTE * minutes) + 0.08;
    float d = (float)(days - floor(days)), s = (float)fmod(days / 1.5 + season_start() / 1000.0, 4.0);
    int fixed = settings_get("world_day", -1);
    if (fixed >= 0)
        d = (float)fixed / 1000;
    if ((fixed = settings_get("world_season", -1)) >= 0)
        s = (float)fixed / 1000;
    if (!patch_on(P_DAY_NIGHT))
        d = 0.3f;
    if (!patch_on(P_SEASONS))
        s = 1.5f;
    hour = d, today = (uint32_t)days;
    sharp_snow(s > 2.55f);
    /* a quarter of the day is dark: evening from 0.66, night to 0.96 */
    night = ramp(d, 0.69f, 0.78f) * (1 - ramp(d, 0.94f, 1.0f));
    dusk = ramp(d, 0.62f, 0.70f) * (1 - ramp(d, 0.73f, 0.78f)) + ramp(d, 0.94f, 0.98f) + (1 - ramp(d, 0.0f, 0.06f));
    dusk = SDL_min(dusk, 1);
    float spring = (1 - ramp(s, 0.75f, 1.05f)) * ramp(s, 0.0f, 0.15f), autumn = ramp(s, 1.85f, 2.3f) * (s < 3.6f);
    float winter = snow_cover(s), summer = ramp(s, 1.0f, 1.35f) * (1 - ramp(s, 1.9f, 2.3f));

    /* the weather changes every seven minutes, mostly between fair and cloudy */
    double w = (double)tick / (TICKS_PER_MINUTE * 7.0);
    uint32_t slot = (uint32_t)w;
    float part = (float)(w - floor(w)), in = ramp(part, 0, 0.10f), kind[2];
    for (int i = 0; i < 2; i++)
        kind[i] = slot + (uint32_t)i ? hash1(slot + (uint32_t)i, 4711) : 0.3f;
    int forced = settings_get("world_weather", -1);
    if (forced >= 0)
        kind[0] = kind[1] = (float)forced / 100;
#define SHARE(from) (SDL_clamp((kind[0] >= (from)), 0, 1) * (1 - in) + SDL_clamp((kind[1] >= (from)), 0, 1) * in)
    float wet = SHARE(0.74f), storm = SHARE(0.92f), clouds = 0.20f + 0.08f * SHARE(0.45f);
    float mist = forced >= 0 ? (float)(forced == 40) : (hash1((uint32_t)days, 99) < 0.45f) * (ramp(d, 0.93f, 1) + 1 - ramp(d, 0.03f, 0.12f)) * (1 - wet);
#undef SHARE
    if (!patch_on(P_WEATHER))
        wet = storm = clouds = mist = 0;
    rain = wet * (1 - ramp(winter, 0.3f, 0.7f));
    float snowing = wet * ramp(winter, 0.3f, 0.7f) + (patch_on(P_WEATHER) ? 0.25f * ramp(winter, 0.6f, 1) : 0);

    float t = (float)((double)(SDL_GetTicks() % 14400000) / 1000);
    float bolt = 0, beat = fmodf(t, 11), when = 2 + 7 * hash1((uint32_t)(t / 11), 3);
    if (storm > 0.5f)
        bolt = SDL_max(0, 1 - fabsf(beat - when) * 9) + SDL_max(0, 0.75f - fabsf(beat - when - 0.25f) * 7);

    float sun[3] = {1.10f, 1.05f, 0.96f};
    const float cold[3] = {0.96f, 0.985f, 1.02f}, low[3] = {1.12f, 0.84f, 0.66f}, dark[3] = {0.40f, 0.49f, 0.72f},
                grey[3] = {0.80f, 0.88f, 1.00f};
    for (int i = 0; i < 3; i++) {
        float c = sun[i] + (cold[i] - sun[i]) * winter;
        c += (grey[i] - c) * SDL_max(rain, 0.35f * snowing);
        c += (low[i] - c) * dusk * (1 - 0.5f * rain);
        c += (dark[i] - c) * night;
        world.v[5][i] = c;
    }
    world.v[0][0] = t, world.v[0][1] = cam.sx / 24, world.v[0][2] = night, world.v[0][3] = dusk;
    world.v[1][0] = cam.x0, world.v[1][1] = cam.y0, world.v[1][2] = (float)view_w, world.v[1][3] = (float)view_h;
    world.v[2][0] = spring, world.v[2][1] = autumn, world.v[2][2] = winter, world.v[2][3] = summer;
    world.v[3][0] = rain, world.v[3][1] = SDL_min(snowing, 1), world.v[3][2] = mist * 0.8f, world.v[3][3] = clouds * (1 - 0.5f * winter);
    /* every fair morning mist stands on the water and its banks, thicker on some days */
    world.v[9][0] = !patch_on(P_WEATHER) ? 0 : forced == 41 ? 1 : (ramp(d, 0.93f, 1) + 1 - ramp(d, 0.05f, 0.16f)) * (1 - wet) * (1 - 0.7f * winter) * (0.55f + 0.45f * hash1((uint32_t)days, 98));
    /* in some summer nights the breakers glow */
    world.v[9][1] = !patch_on(P_NATURE) || hash1(today, 187) > 0.34f ? 0 : summer * ramp(night, 0.5f, 0.9f) * (1 - wet);
    world.v[4][0] = 1 + 0.6f * wet + 0.8f * storm, world.v[4][1] = storm, world.v[4][2] = bolt;
    /* puddles outlast the rain by three minutes; sometimes a rainbow stands over them */
    float after = kind[0] >= 0.74f && kind[1] < 0.74f ? 1 : 0;
    world.v[4][3] = !patch_on(P_WEATHER) ? 0 : SDL_max(rain, after * (1 - ramp(part, 0.12f, 0.55f)) * (1 - ramp(winter, 0.3f, 0.7f)));
    world.v[7][0] = !patch_on(P_WEATHER) || hash1(slot, 8) > 0.7f ? 0 : after * ramp(part, 0.05f, 0.11f) * (1 - ramp(part, 0.24f, 0.36f)) * (1 - ramp(night, 0, 0.2f)) * (1 - winter);
    /* the first snow does not stay dry, and the last one melts: slush without any rain. It freezes over by
     * full winter, comes back before the snow goes and dries up in early spring. */
    float thaw = s > 2 ? ramp(s, 2.87f, 2.98f) * (1 - ramp(s, 3.14f, 3.32f)) + ramp(s, 3.62f, 3.78f) : 1 - ramp(s, 0.03f, 0.22f);
    world.v[4][3] = SDL_max(world.v[4][3], 0.9f * thaw);
    world.v[7][1] = patch_on(P_NATURE) ? 1 : 0;
    /* shadows: from the left of things in the morning to their right in the evening, long when the sun is low;
     * at night a short pale one of the moon */
    float way = d > 0.9f ? 0 : SDL_min(d / 0.72f, 1) * 3.14159f, moon = ramp(night, 0.6f, 1);
    world.v[8][0] = moon > 0 ? 0.55f : 0.35f - 1.25f * cosf(way);
    world.v[8][1] = moon > 0 ? 0.30f : 0.22f + 0.20f * sinf(way);
    world.v[7][3] = !patch_on(P_DAY_NIGHT) || !patch_on(P_SHARP_PIXELS) ? 0
                    : SDL_max(0.01f, 0.35f * moon + 0.68f * (1 - ramp(night, 0, 0.5f)) * (1 - 0.35f * dusk) * (1 - 0.6f * rain) * (1 - 0.3f * winter));
    world.v[5][3] = patch_on(P_SHARP_PIXELS) ? 1 : 0;
    world.v[6][0] = world.v[6][1] = patch_on(P_NATURE);
    world.v[6][2] = patch_on(P_VILLAGE);
    world.v[6][3] = patch_on(P_NATURE) ? (1 - winter) * (1 - autumn) : 0;
}

#include "world_life.h"
#include "world_surprise.h"
#include "world_places.h"
#include "world_sound.h"

/* ---- each sprite as it is drawn ---- */

/* What belongs to a figure's picture and place, which only the drawer knows. It may read world and what set_time made of it,
 * as those change only while it rests, but nothing of the game's. */
static void after_sprite(void *args)
{
    const Tag *t = args;
    float r[4];
    const SharpPic *p = gpu_world_last(r);
    if (r[0] >= r[2])
        return;
    if (t->s.kind == SPRITE_BUILDING && p && p->bottom && nhouses < KEPT_HOUSES)
        houses[nhouses++] = (House){.id = t->s.id, .type = t->s.species, .player = t->player, .kept = gpu_world_keep(), .r = {r[0], r[1], r[2], r[3]},
                                    .step = (r[2] - r[0]) / (float)p->w, .bottom = p->bottom, .w = p->w};
    if (t->s.kind == SPRITE_SETTLER)
        below_the_arch(t, p);
    if (t->s.kind == SPRITE_SETTLER && t->s.species != NO_FIGURE)
        stands_at(t, p, r);
    if (t->s.kind == SPRITE_TREE && patch_on(P_NATURE))
        falling_leaf(t, r);
    float z = world.v[0][1], time = world.v[0][0], id = (float)(t->s.id % 4096);
    if (p && t->s.kind == SPRITE_BUILDING && patch_on(P_DAY_NIGHT)) {
        float s = (r[2] - r[0]) / (float)p->w;
        for (int i = 0; i < p->nlights; i++) {
            const SharpLight *l = &p->lights[i];
            float x = r[0] + ((float)l->x + (float)l->w / 2) * s, y = r[1] + ((float)l->y + (float)l->h / 2) * s;
            if (l->what == LIGHT_LAMP) {
                float k = SDL_clamp((night - 0.15f - 0.2f * hash1(t->s.id, 78)) * 8, 0, 1) * (1 + 0.05f * sinf(time * 9 + id));
                gpu_world_sprite(NULL);
                picture(target_now, ART_LAMP, x - 4 * z, y - 25 * z, false, 1, 1);
                light_on(&house_lights, x, y - 21 * z, 18, 1, 0.66f, 0.28f, 1.0f * k);
                light_on(&house_lights, x, y - 8 * z, 64, 1, 0.55f, 0.20f, 0.62f * k);
            } else if (l->what == LIGHT_FIRE) {
                float k = (0.35f + 0.65f * night) * (1 + 0.12f * sinf(time * 11 + id));
                light_on(&house_lights, x, y, 40, 1, 0.45f, 0.12f, k * (0.3f + 0.7f * night));
            } else {
                float h = hash1(t->s.id % 4096, 77 + (uint32_t)l->x), on = SDL_clamp((night - 0.22f - 0.3f * h) * 12, 0, 1);
                on *= l->what == LIGHT_ROOF ? 1 - world.v[2][2] : 1;
                light_on(&house_lights, x - 3 * z, y + 7 * z, 20, 0.95f, 0.62f, 0.22f, on * 0.95f);
                light_on(&house_lights, x - 3 * z, y + 7 * z, 52, 0.9f, 0.5f, 0.18f, on * 0.40f);
            }
        }
    }
}

/* A torch, stuck behind the shoulder: the hands are busy, and their picture changes with every stroke of
 * work. So it is drawn before its bearer and keeps its place above the feet. */
static void torch(const Tag *t)
{
    if (t->s.kind != SPRITE_SETTLER || night <= 0.12f || !patch_on(P_DAY_NIGHT) || t->s.species >= DONKEY || !t->x ||
        hash1(t->s.id, 5) >= (SOLDIER(t->s.species) ? 0.8f : 0.55f))
        return;
    float z = world.v[0][1], time = world.v[0][0], id = (float)(t->s.id % 4096), x = t->x + 8 * z, y = t->y - 41 * z;
    float on = SDL_clamp((night - 0.12f) * 3, 0, 1), flick = 1 + 0.13f * sinf(time * 13 + id * 2.3f) + 0.07f * sinf(time * 23 + id);
    gpu_world_sprite(NULL);
    picture(target_now, ART_TORCH + (int)(((uint32_t)(time * 7.5f) + t->s.id % 3) % 3), x - 4 * z, y - 7 * z, false, 1, 1);
    light(x, y - 2 * z, 17, 1, 0.64f, 0.26f, 1.2f * on * flick);
    light(x, y, 48, 1, 0.52f, 0.18f, 0.75f * on * flick);
}

/* the texture cache may be filled anew before a second flush of the frame */
static void keep_none(void *args)
{
    (void)args;
    for (int i = 0; i < nhouses; i++)
        houses[i].kept = -1;
}

MOD_REPLACE(FN_FLUSH_SPRITES)
{
    /* the pass ends: what stands below its last object */
    if (main_view && RD(ESP) - OBJECT_PASS < OBJECT_PASS_SIZE)
        spots_until(1 << 20);
    flushing = main_view ? 0 : -1;
    draw_later(keep_none, &(int){0}, sizeof(int));
    MOD_ORIGINAL(FN_FLUSH_SPRITES);
    flushing = -1;
    if (main_view)
        gpu_world_sprite(NULL);
}

MOD_REPLACE(FN_DRAW_SPRITE)
{
    int k = flushing;
    if (k < 0 || k >= SPRITES) {
        MOD_ORIGINAL(FN_DRAW_SPRITE);
        return;
    }
    things_until(tags[k].row - 1);
    if (tags[k].mill >= 0) {
        int x = tags[k].place & 0xffff, y = tags[k].place >> 16;
        float *e = tags[k].s.sails, zoom = world.v[0][1];
        cell_place(x, y, RD(MAP_CELLS) + cell_at(x, y) * 4, &e[0], &e[1]);
        e[0] += sweeps[tags[k].mill].x * zoom, e[1] += sweeps[tags[k].mill].y * zoom;
        memcpy(e + 2, &sweeps[tags[k].mill].xx, 3 * sizeof *e);
    }
    if (tags[k].place)
        tags[k].s.dim = light_missing(tags[k].place);
    torch(&tags[k]);
    gpu_world_sprite(&tags[k].s);
    MOD_ORIGINAL(FN_DRAW_SPRITE);
    uint32_t result = EAX;
    draw_later(after_sprite, &tags[k], sizeof tags[k]);
    if (tags[k].ship)
        ship_moves(&tags[k]);
    EAX = result;
    flushing = k + 1;
}

/* ---- the frame ---- */

static GpuTex *held;                    /* the finished view of a moment ago */
static bool holds;

static void make_textures(int w, int h)
{
    if (!noise_tex) {
        noise_tex = make_noise();
        atlas = make_atlas();
    }
    if (w == view_w && h == view_h)
        return;
    gpu_tex_free(glow), gpu_tex_free(copy), gpu_tex_free(ground), gpu_tex_free(lights), gpu_tex_free(mask[0]), gpu_tex_free(mask[1]), gpu_tex_free(mask[2]);
    view_w = w, view_h = h;
    glow = gpu_tex_new(w, h);
    copy = gpu_tex_new(w, h);
    gpu_tex_free(held), held = gpu_tex_new(w, h), holds = false;
    ground = gpu_tex_new(w, h);
    lights = gpu_tex_new(w / MASK_SCALE, h / MASK_SCALE);
    for (int i = 0; i < 3; i++)
        mask[i] = gpu_tex_new_mask(w / MASK_SCALE, h / MASK_SCALE);
}

/* the cell in the middle of the view */
bool world_middle(int *x, int *y)
{
    float z = world.v[0][1];
    return z > 0 && RD(MAP_HANDLER) && RD(MAP_CELLS) && cell_below((world.v[1][2] / 2 - world.v[1][0]) / z, (world.v[1][3] / 2 - world.v[1][1]) / z, x, y);
}

static bool any_on(void)
{
    return patch_on(P_SHARP_PIXELS) || patch_on(P_DAY_NIGHT) || patch_on(P_SEASONS) || patch_on(P_WEATHER) ||
           patch_on(P_NATURE) || patch_on(P_VILLAGE);
}

/* After a jump to another place its pictures are the game's own until the network has done them, and what belongs to
 * the houses comes a frame late. The old view stays for that moment and fades into the finished new one. */
#define HOLD_MS 350
#define FADE_MS 130

/* the drawer's: it knows what is lacking */
static void hold_back(void *args)
{
    GpuTex *back = *(GpuTex **)args;
    const int all[4] = {0, 0, view_w, view_h};
    static float x, y;
    static uint64_t since, fading, tired;
    static int frames;
    if (!holds)
        since = fading = 0;             /* another game: its first view shows at once */
    uint64_t now = SDL_GetTicks();
    float z = world.v[0][1], mx = (world.v[1][2] / 2 - world.v[1][0]) / z, my = (world.v[1][3] / 2 - world.v[1][1]) / z;
    bool jump = fabsf(mx - x) > 0.4f * world.v[1][2] / z || fabsf(my - y) > 0.4f * world.v[1][3] / z;
    x = mx, y = my;
    if (jump && holds && !since && now > tired)
        since = now, fading = 0, frames = 0;
    int lacking = sharp_lacking(since != 0);
    if (since) {
        bool late = now - since > HOLD_MS;
        if (++frames < 3 || (lacking && !late)) {
            gpu_world_pass(WORLD_COPY, back, (GpuTex *[5]){held}, &world, all);
            return;
        }
        /* dragged over the small map through unknown land: not again and again */
        tired = late ? now + 1500 : 0;
        since = 0, fading = now;
    }
    if (fading && now - fading < FADE_MS) {
        Mesh m = {0};
        rect(more(&m, 6), 0, 0, (float)view_w, (float)view_h, 0, 0, 1, 1, bgra(1, 1, 1, 1 - (float)(now - fading) / FADE_MS));
        GpuState st = {.blend = true, .scissor = {0, 0, view_w, view_h}};
        gpu_draw_tl(back, held, m.v, m.n, &st);
        free(m.v);
        return;
    }
    fading = 0;
    gpu_world_pass(WORLD_COPY, held, (GpuTex *[5]){back}, &world, all);
    holds = true;
}

/* The small view stays as the game draws it, except for the season and the night: its ground turns
 * white before the objects come (WORLD_SNOWED), the rest follows over the whole (WORLD_SMALL) */
static void small_view(uint32_t engine, int pass, const int at[4])
{
    if (!engine || !copy || (pass == WORLD_SNOWED && world.v[2][2] <= 0) || (pass == WORLD_SMALL && night <= 0 && dusk <= 0 && world.v[2][1] <= 0 && world.v[2][2] <= 0 && world.v[2][3] <= 0) || !gpu_world() || !any_on() || at[2] <= 0)
        return;
    GpuTex *back = ddraw_gpu_target(RD(RD(engine + GFX_ENGINE_BACK) + GFX_WRAPPED_SURFACE));
    gpu_world_pass(WORLD_COPY, copy, (GpuTex *[5]){back}, &world, at);
    gpu_world_pass(pass, back, (GpuTex *[5]){copy}, &world, at);
}

static void frame_job(void *args)
{
    (void)args;
    sharp_frame();
}

static void lamps_job(void *args)
{
    gpu_world_mesh(*(GpuTex **)args, house_lights.v, house_lights.n);
    house_lights.n = 0;
}

/* the objects of the map: arg 0 the main view, 1 the small one */
MOD_REPLACE(FN_DRAW_OBJECTS)
{
    uint32_t engine = RD(GFX_ENGINE);
    if (ARG(0)) {
        int at[4];
        panel_view_rect(at);
        small_view(engine, WORLD_SNOWED, at);
        MOD_ORIGINAL(FN_DRAW_OBJECTS);
        uint32_t drawn = EAX;
        small_view(engine, WORLD_SMALL, at);
        EAX = drawn;
        return;
    }
    /* long since, when the last frame was shown: from here on world changes */
    static uint32_t frame_done;
    draw_wait(frame_done);
    if (!engine || !RD(MAP_CELLS) || !RD(MAP_HANDLER) || !gpu_world() || !any_on()) {
        if (RD(MAP_CELLS) && RD(MAP_HANDLER)) {        /* world_middle asks where the view is all the same */
            read_camera();
            world.v[0][1] = cam.sx / 24, world.v[1][0] = cam.x0, world.v[1][1] = cam.y0;
            world.v[1][2] = (float)RD(VIEW_W), world.v[1][3] = (float)RD(VIEW_H);
        }
        MOD_ORIGINAL(FN_DRAW_OBJECTS);
        return;
    }
    draw_later(frame_job, &(int){0}, sizeof(int));
    if (sharp_ground_changed())
        WB(LANDSCAPE_ANEW, 1);          /* the ground kept from the last frame still has the coarse texture */
    int w = (int)RD(VIEW_W), h = (int)RD(VIEW_H);
    GpuTex *back = ddraw_gpu_target(RD(RD(engine + GFX_ENGINE_BACK) + GFX_WRAPPED_SURFACE)), *scene = ddraw_gpu_target(RD(RD(engine + GFX_ENGINE_SCENE) + GFX_WRAPPED_SURFACE));
    make_textures(w, h);
    static uint32_t last_tick, last_cells, last_width;
    uint32_t tick = RD(RD(GAME_STATE_PTR) + GAME_TICK);
    if (tick < last_tick || tick > last_tick + 1000 || RD(MAP_CELLS) != last_cells || RD(MAP_WIDTH) != last_width)
        new_game(), no_wonder(), thunder = 0, holds = false;
    last_cells = RD(MAP_CELLS), last_width = RD(MAP_WIDTH);
    uint32_t passed = tick > last_tick && tick <= last_tick + 1000 ? tick - last_tick : 0;
    last_tick = tick;
    read_camera();
    set_time();
    homes_in_view();
    const int all[4] = {0, 0, w, h};
    /* The ground is dear and moves slowly: while the view stands still that of a moment ago will do. */
    static float ground_view[5];
    static uint64_t ground_at;
    float view[5] = {world.v[0][1], world.v[1][0], world.v[1][1], world.v[1][2], world.v[1][3]};
    if (memcmp(view, ground_view, sizeof view) || SDL_GetTicks() >= ground_at + 40) {
        /* far out these are a quarter of a frame's work */
        static uint64_t masks_at;
        if (memcmp(view, ground_view, sizeof view) || SDL_GetTicks() >= masks_at + 120)
            draw_masks(), masks_at = SDL_GetTicks();
        gpu_world_pass(WORLD_GROUND, ground, (GpuTex *[5]){scene, mask[0], mask[1], noise_tex, mask[2]}, &world, all);
        memcpy(ground_view, view, sizeof view);
        ground_at = SDL_GetTicks();
    }
    gpu_world_pass(WORLD_COPY, back, (GpuTex *[5]){ground}, &world, all);
    light_mesh.n = 0;
    target_now = back;
    main_view = true;
    houses_before();
    footprints();
    nthings = next_thing = 0;
    if (patch_on(P_VILLAGE)) {
        remember(tick);
        village();
        burning(tick);
        fighting();
    }
    if (patch_on(P_NATURE))
        ghosts(), wonders_among(), sites_among();
    qsort(things, (size_t)nthings, sizeof *things, by_row);
    nature_sounds(world.v[4][2]);
    world.v[7][2] = ships_seen ? 1 : 0;
    ships_seen = false;
    life_clock += passed;
    spots_begin();
    gpu_world_begin(back, glow, &world);
    draw_prints(passed);
    if (patch_on(P_NATURE))
        on_the_water();
    MOD_ORIGINAL(FN_DRAW_OBJECTS);
    uint32_t result = EAX;
    things_until(1 << 20);
    if (patch_on(P_NATURE)) {
        butterflies();
        fireflies();
        birds();
        swallows();
        blown_leaves();
        high_birds();
        wonders_above();
    }
    chosen_copter();
    gpu_world_end();
    main_view = false;
    gpu_tex_clear(lights);
    gpu_world_shades(lights, MASK_SCALE);
    gpu_world_mesh(lights, light_mesh.v, light_mesh.n);
    draw_later(lamps_job, &lights, sizeof lights);
    gpu_world_pass(WORLD_COPY, copy, (GpuTex *[5]){back}, &world, all);
    gpu_world_pass(WORLD_LIGHT, back, (GpuTex *[5]){copy, glow, lights, mask[0], noise_tex}, &world, all);
    draw_later(hold_back, &back, sizeof back);
    frame_done = draw_mark();
    EAX = result;
}

MOD("world", 0);
