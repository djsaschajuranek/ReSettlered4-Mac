/* world.c: noise, and the little pictures of our own, drawn here as letters */
#define ATLAS 1024
#define ATLAS_HIGH 2200
typedef struct { int x, y, w, h; } Art;
#define PET_ART 5                       /* a cat's or dog's pictures: four of its walk, one sitting */
#define GHOSTS 6                        /* a ghost's hem in the wind, without a jump */
#define FLAMES 24                       /* a fire's, one after the other without a jump */
enum {
    ART_TORCH, ART_LAMP = ART_TORCH + 3, ART_HEN, ART_CAT = ART_HEN + 4, ART_DOG = ART_CAT + 2 * PET_ART, ART_BIRD = ART_DOG + PET_ART,
    ART_FLY = ART_BIRD + 40, ART_LEAF = ART_FLY + 12, ART_WASHING = ART_LEAF + 15, ART_FLAME = ART_WASHING + 8,
    ART_BLAZE = ART_FLAME + FLAMES, ART_CINDERS = ART_BLAZE + FLAMES, ART_EMBER = ART_CINDERS + 2, ART_PUFF = ART_EMBER + 3, ART_PRINT = ART_PUFF + 4,
    ART_FISH = ART_PRINT + 4, ART_LEAP = ART_FISH + 2, ART_FOAM = ART_LEAP + 2, ART_RING = ART_FOAM + 4,
    ART_DUST = ART_RING + 3, ART_POWDER = ART_DUST + 4, ART_SPARK = ART_POWDER + 4, ART_SPOT = ART_SPARK + 3,
    ART_GUST = ART_SPOT + 1, ART_TOY = ART_GUST + 20, ART_RUSH = ART_TOY + 2, ART_IRIS = ART_RUSH + 18,
    ART_SEDGE = ART_IRIS + 18, ART_DUNE = ART_SEDGE + 18, ART_FERN = ART_DUNE + 18, ART_BUSH = ART_FERN + 9, ART_LILY = ART_BUSH + 18, ART_SHELL = ART_LILY + 3, ART_PEBBLE = ART_SHELL + 3,
    ART_DRIFT = ART_PEBBLE + 2, ART_SWAN = ART_DRIFT + 2, ART_DUCK = ART_SWAN + 2, ART_CYGNET = ART_DUCK + 4,
    ART_STONES = ART_CYGNET + 2, ART_LOG = ART_STONES + 9, ART_GHOST = ART_LOG + 3, ART_CRAB = ART_GHOST + GHOSTS, ART_PIPER = ART_CRAB + 3, ART_WEED = ART_PIPER + 3,
    ART_TURTLE = ART_WEED + 3, ART_BOAT = ART_TURTLE + 2, ART_WRECK = ART_BOAT + 2, ART_CARGO = ART_WRECK + 4,
    ART_WHALE = ART_CARGO + 5, ART_SPOUT = ART_WHALE + 5, ART_DOLPHIN = ART_SPOUT + 5, ART_FOX = ART_DOLPHIN + 5, ART_CUB = ART_FOX + 5, ART_OASIS = ART_CUB + 6,
    ART_SAND = ART_OASIS + 1, ART_CROW = ART_SAND + 3, ART_SNOWMAN = ART_CROW + 2, ART_LANTERNS = ART_SNOWMAN + 2, ART_WISP = ART_LANTERNS + 2, ART_COUNT = ART_WISP + 4
};
static Art arts[ART_COUNT];

typedef struct { char c; uint8_t r, g, b, a; } Ink;

static const char *const torches[3][30] = {
    {"....o....", "....y....", "...oy....", "...yyo...", "..oyyo...", "..yywyo..", ".oywwyo..",
     ".oywwwyo.", ".oywwwyo.", "..oywyo..", "..royor..", "...bBd...", "....bd...", "....Bd...",
     "....bd...", "....bd...", "....Bd...", "....bd...", "....bd...", "....Bd...", "....bd...",
     "....bd...", "....Bd...", "....bd...", "....bd...", "....Bd...", "....bd...", "....bd...", 0},
    {"...o.....", "....o....", "....yo...", "...oyy...", "...yyyo..", "..oywyo..", "..oywwyo.",
     ".oywwwyo.", ".oywwwyo.", "..oywyo..", "..royor..", "...bBd...", "....bd...", "....Bd...",
     "....bd...", "....bd...", "....Bd...", "....bd...", "....bd...", "....Bd...", "....bd...",
     "....bd...", "....Bd...", "....bd...", "....bd...", "....Bd...", "....bd...", "....bd...", 0},
    {".....o...", "....o....", "...oyo...", "..oyyo...", "..yywy...", ".oywwyo..", ".oywwyo..",
     ".oywwwyo.", "..oywwyo.", "..oywyo..", "..royor..", "...bBd...", "....bd...", "....Bd...",
     "....bd...", "....bd...", "....Bd...", "....bd...", "....bd...", "....Bd...", "....bd...",
     "....bd...", "....Bd...", "....bd...", "....bd...", "....Bd...", "....bd...", "....bd...", 0},
};
static const Ink torch_inks[] = {
    {'w', 255, 247, 191, 253}, {'y', 255, 204, 64, 253}, {'o', 255, 128, 26, 253}, {'r', 204, 56, 13, 253},
    {'b', 107, 64, 26, 255}, {'B', 77, 43, 18, 255}, {'d', 61, 33, 13, 255}, {0},
};

static const char *const hen[2][16] = {
    {"........rr.",
     "........wwy",
     "s......www.",
     "ws....swww.",
     "wwsssswwww.",
     ".wwwwwwwws.",
     ".swwwwwwws.",
     "..sswwwss..",
     "....y.y....",
     "....y.yy...", 0},
    {"...........",
     "ws.........",
     "wws........",
     "wwwsssss...",
     ".wwwwwwwws.",
     ".swwwwwwwww",
     "..swwwwswww",
     "...ssss..wr",
     "....y.y..y.",
     "....yy.yy..", 0},
};
static const Ink hen_white[] = {{'w', 247, 242, 230, 255}, {'s', 178, 168, 153, 255}, {'r', 224, 36, 26, 255}, {'y', 250, 168, 31, 255}, {0}};
static const Ink hen_brown[] = {{'w', 168, 84, 33, 255}, {'s', 107, 48, 18, 255}, {'r', 224, 36, 26, 255}, {'y', 250, 168, 31, 255}, {0}};
static const char *const toy[] = {".rrw.", "rrrww", "RrrrW", "RRrrW", ".RRr.", 0};
static const Ink toy_red[] = {{'r', 214, 52, 40, 255}, {'R', 150, 30, 26, 255}, {'w', 250, 236, 214, 255}, {'W', 208, 188, 160, 255}, {0}};
static const Ink toy_snow[] = {{'r', 240, 246, 252, 255}, {'R', 184, 204, 224, 255}, {'w', 255, 255, 255, 255}, {'W', 214, 228, 242, 255}, {0}};
static uint32_t atlas_px[ATLAS * ATLAS_HIGH];
static int atlas_x, atlas_y, atlas_row;


static uint32_t *new_art(int id, int w, int h)
{
    if (atlas_x + w > ATLAS)
        atlas_x = 0, atlas_y += atlas_row + 2, atlas_row = 0;
    if (atlas_y + h > ATLAS_HIGH)
        fatal("the little pictures need a larger sheet");
    arts[id] = (Art){atlas_x, atlas_y, w, h};
    uint32_t *at = atlas_px + atlas_y * ATLAS + atlas_x;
    atlas_x += w + 2;
    atlas_row = SDL_max(atlas_row, h);
    return at;
}

static uint32_t rgba(float r, float g, float b, int a)
{
    uint32_t c = bgra(r, g, b, 0);
    return (c >> 16 & 255) | (c & 0xff00) | (c & 255) << 16 | (uint32_t)a << 24;
}

/* a picture written as letters; twice as large with a dark outline and a shadow when it is an animal */
static void draw_art(int id, const char *const *rows, const Ink *inks, bool animal)
{
    int w = 0, h = 0, k = animal ? 2 : 1, m = animal ? 1 : 0;
    for (; rows[h]; h++)
        w = SDL_max(w, (int)strlen(rows[h]));
    int W = w * k + 2 * m, H = h * k + 3 * m;
    uint32_t *px = new_art(id, W, H);
#define SET(x, y) ((x) >= 0 && (y) >= 0 && (y) < h && (x) < (int)strlen(rows[y]) && rows[y][x] != '.')
    if (animal)
        for (int x = 3; x < W - 3; x++)
            for (int y = H - 4; y < H; y++)
                px[y * ATLAS + x] = 97u << 24;
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            int cx = (x - m + k) / k - 1, cy = (y - m + k) / k - 1;
            if (SET(cx, cy)) {
                for (const Ink *q = inks; q->c; q++)
                    if (q->c == rows[cy][cx]) {
                        float f = !animal ? 1 : (float)cy < (float)h * 0.45f ? 1.06f : 0.88f;
                        px[y * ATLAS + x] = rgba((float)q->r / 255 * f, (float)q->g / 255 * f, (float)q->b / 255 * f, q->a);
                    }
            } else if (animal && (SET((x - m + k + 1) / k - 1, cy) || SET((x - m + k - 1) / k - 1, cy) ||
                                  SET(cx, (y - m + k + 1) / k - 1) || SET(cx, (y - m + k - 1) / k - 1)))
                px[y * ATLAS + x] = rgba(0.10f, 0.07f, 0.05f, 200);
        }
#undef SET
}

static void box(uint32_t *px, int w, int h, int x, int y, int bw, int bh, uint32_t c)
{
    for (int j = y < 0 ? 0 : y; j < y + bh && j < h; j++)
        for (int i = x < 0 ? 0 : x; i < x + bw && i < w; i++)
            px[j * ATLAS + i] = c;
}

#define WASH_W 178
#define WASH_H 80
/* two poles, a line and five things on it, in four moments of the wind */
static void draw_washing(int id, int which, int frame)
{
    static const float cloth[6][3] = {{0.95f, 0.95f, 0.92f}, {0.75f, 0.20f, 0.18f}, {0.25f, 0.40f, 0.80f}, {0.95f, 0.80f, 0.35f}, {0.92f, 0.92f, 0.95f}, {0.35f, 0.60f, 0.35f}};
    static const int long_[5] = {30, 22, 34, 19, 28};
    uint32_t *px = new_art(id, WASH_W, WASH_H);
    int left = 8, right = WASH_W - 12, slope = which ? -10 : 10, y0 = which ? 74 : 64;
#define LINE(u) ((float)y0 - 54 + (float)slope * (u) + 26 * (u) * (1 - (u)))
    for (int e = 0; e < 2; e++) {
        int x = e ? right : left, y = y0 + e * slope;
        box(px, WASH_W, WASH_H, x + 3, y - 1, 9, 3, 77u << 24);
        box(px, WASH_W, WASH_H, x, y - 58, 2, 59, rgba(0.42f, 0.26f, 0.12f, 255));
        box(px, WASH_W, WASH_H, x + 2, y - 58, 2, 59, rgba(0.24f, 0.14f, 0.06f, 255));
        box(px, WASH_W, WASH_H, x - 5, y - 56, 14, 3, rgba(0.42f, 0.26f, 0.12f, 255));
    }
    float t = (float)frame * 1.5708f;
    for (int x = left; x < right; x++)
        box(px, WASH_W, WASH_H, x, (int)LINE((float)(x - left) / (float)(right - left)), 1, 1, rgba(0.88f, 0.84f, 0.72f, 255));
    for (int c = 0; c < 5; c++) {
        const float *q = cloth[(c + which * 2) % 6];
        int wide = 21, x0 = left + 12 + c * 29;
        for (int i = 0; i < wide; i++) {
            float u = (float)(x0 + i - left) / (float)(right - left);
            for (int v = 0; v < long_[(c + which) % 5]; v++) {
                float e = (float)v / 30, swing = 2.4f * sinf(t - (float)c + e * 2.4f);
                float f = 1 - (sinf((float)i * 0.7f + t + e * 3) > 0.4f ? 0.18f : 0) - (i < 2 ? 0.12f : 0);
                box(px, WASH_W, WASH_H, x0 + i + (int)lroundf(swing * e * e * 1.6f), (int)LINE(u) + 1 + v, 1, 1, rgba(q[0] * f, q[1] * f, q[2] * f, 255));
            }
        }
    }
#undef LINE
}

/* Birds that fly to the right, seen from above and the south: eight pictures of one beat each, the first
 * for gliding. Colours as 0xrrggbb. */
typedef struct {
    float neck, wing, wide;                         /* lengths in pixels */
    uint32_t back, belly, head, bill, arm, hand;    /* arm the wing's inner half, hand its tip and rear edge */
} Fowl;
enum { GOOSE, GULL, DUCK, STARLING, SWALLOW };
static const Fowl fowl[5] = {
    {11, 25, 9, 0x8a7860, 0xe6e0d2, 0x2a2624, 0x3a322c, 0xa08c70, 0x4a3e34},
    {4, 26, 7, 0xc8ced6, 0xfafaf6, 0xfcfcf8, 0xf0b030, 0xbcc4ce, 0x34363c},
    {7, 20, 7, 0x8c7c68, 0xd8d2c4, 0x1e6a3c, 0xe8c040, 0x9a8a74, 0x54483c},
    {3, 17, 6, 0x342e36, 0x443c48, 0x2a2630, 0xb09040, 0x3c3640, 0x1e1a22},
    {2, 21, 5, 0x243a62, 0xf2e8da, 0xa8482c, 0x20242c, 0x2c4674, 0x161e30},
};

/* within a + (b - a) * s, as wide as ra at a and rb at b; gives s */
static bool within(float x, float y, float ax, float ay, float bx, float by, float ra, float rb, float *s)
{
    float dx = bx - ax, dy = by - ay, k = SDL_clamp(((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy), 0, 1);
    float ex = x - ax - k * dx, ey = y - ay - k * dy, r = ra + (rb - ra) * k;
    *s = k;
    return ex * ex + ey * ey <= r * r;
}

/* the wing from the shoulder over the wrist to the tip, as a band whose edges run along the body */
static uint32_t wing_at(const Fowl *f, float x, float y, float sy, float wx, float wy, float tx, float ty)
{
    bool outer = (y - wy) * (ty - wy) > 0;
    float k = outer ? (y - wy) / (ty - wy) : (y - sy) / (wy - sy);
    if (k < 0 || k > 1)
        return 0;
    float front = outer ? wx + (tx - wx) * k : (wx - 1) * k + 1 * (1 - k), wide = outer ? f->wide * 0.9f * (1 - k * k * 0.85f) : f->wide * (1 - 0.1f * k);
    if (x > front || x < front - wide)
        return 0;
    return (outer && k > 0.35f) || x < front - wide * 0.68f ? f->hand : f->arm;
}

static uint32_t bird_at(const Fowl *f, float x, float y, float phase)
{
    float lift = 0.18f + 0.72f * sinf(phase * 6.2832f), rise = sinf(phase * 6.2832f + 1.57f);
    float len = f->wing * (rise > 0 ? 0.90f : 1), s, bob = -1.2f * sinf(phase * 6.2832f);
    y -= bob;
    /* the hand trails behind the arm */
    float late = 0.18f + 0.72f * sinf(phase * 6.2832f - 0.7f);
    for (int near = 1; near >= 0; near--) {
        float way = near ? 1 : -1;
        float wy = 0.45f * len * (0.62f * way * cosf(lift) - 0.80f * sinf(lift));
        float ty = wy + 0.55f * len * (0.62f * way * cosf(late) - 0.80f * sinf(late));
        /* the near wing hides the body, the body the far one */
        if (!near) {
            if (within(x, y, 6, -0.5f, 8 + f->neck, -1.5f, 2.4f, 1.6f, &s))
                return s > 0.45f ? f->head : f->back;
            if (within(x, y, 9 + f->neck, -1.2f, 12 + f->neck, -0.6f, 1.0f, 0.5f, &s))
                return f->bill;
            if (within(x, y, -9, 0.3f, 7, 0, 1.8f, 3.6f, &s))
                return y > 1 ? f->belly : f->back;
            if (within(x, y, -14, 0.4f, -8, 0.3f, 2.2f, 1.6f, &s))
                return s < 0.5f ? f->hand : f->belly;
        }
        uint32_t c = wing_at(f, x - 1, y, near ? 0.5f : -0.5f, 5, wy, -4, ty);
        if (c)
            return near ? c : (c >> 1 & 0x7f7f7f) + (c >> 2 & 0x3f3f3f);
    }
    return 0;
}

static void draw_bird(int id, const Fowl *f, float phase)
{
    enum { W = 50, H = 48, FINE = 4 };
    uint32_t *px = new_art(id, W, H);
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            int r = 0, g = 0, b = 0, n = 0;
            for (int i = 0; i < FINE * FINE; i++) {
                uint32_t c = bird_at(f, (float)x - 20 + ((float)(i % FINE) + 0.5f) / FINE, (float)y - 26 + ((float)(i / FINE) + 0.5f) / FINE, phase);
                if (c)
                    r += c >> 16, g += c >> 8 & 255, b += c & 255, n++;
            }
            if (n)
                px[y * ATLAS + x] = rgba((float)r / (float)n / 255, (float)g / (float)n / 255, (float)b / (float)n / 255, n * 250 / (FINE * FINE));
        }
}

/* ---- what grows and lies at the water ---- */

static void draw_lily(int id, int which)
{
    int w = 34, h = 17;
    uint32_t *px = new_art(id, w, h);
    for (int k = 0; k < 3 + which; k++) {
        float cx = 7 + 20 * hash1((uint32_t)k, 500 + (uint32_t)which), cy = 5 + 8 * hash1((uint32_t)k, 510 + (uint32_t)which), r = 4.0f + 1.8f * hash1((uint32_t)k, 520);
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                float dx = ((float)x + 0.5f - cx) / r, dy = ((float)y + 0.5f - cy) / (r * 0.55f), q = dx * dx + dy * dy;
                if (q < 1 && !(dx > 0 && fabsf(dy) < dx * 0.45f)) {
                    float l = q > 0.62f && dy > 0 ? 0.68f : 1 - 0.16f * dy;
                    px[y * ATLAS + x] = rgba(0.34f * l, 0.62f * l, 0.24f * l, 255);
                }
            }
        if (k == 1 && which) {
            int x = (int)cx - 3, y = (int)cy - 5;
            uint32_t petal = which == 1 ? rgba(0.96f, 0.95f, 0.92f, 255) : rgba(0.93f, 0.66f, 0.78f, 255), low = which == 1 ? rgba(0.76f, 0.79f, 0.80f, 255) : rgba(0.72f, 0.42f, 0.56f, 255);
            y = SDL_max(y, 0);
            box(px, w, h, x + 1, y, 4, 4, petal), box(px, w, h, x, y + 2, 6, 2, petal), box(px, w, h, x + 1, y + 4, 4, 1, low);
            box(px, w, h, x + 2, y + 1, 2, 2, rgba(0.94f, 0.78f, 0.28f, 255));
        }
    }
}

/* ---- the banks of a river ---- */

#include "world_paint.h"

static float tone_at(int x, int y, uint32_t seed) { return hash1((uint32_t)(x * 311 + y * 7919), seed); }

/* where a thing meets the ground: a soft shade, or in winter the snow that has drifted against it */
static void draw_foot(uint32_t *px, int w, int h, float half, bool snow)
{
    for (int y = h - 7; y < h; y++)
        for (int x = 0; x < w; x++) {
            float wide = snow ? half * 0.72f : half, dx = ((float)x + 0.5f - (float)w / 2) / wide, dy = ((float)y + 0.5f - (float)h + 3.5f) / 3.4f;
            float q = dx * dx + dy * dy + 0.5f * (tone_at(x / 2, y, 7) - 0.5f) + 0.25f * sinf((float)x * 0.7f), top = -0.5f + 0.35f * sinf((float)x * 0.5f);
            bool bare = px[y * ATLAS + x] >> 24 < 200;
            if (snow && q < 1.1f && (bare || dy > top))
                px[y * ATLAS + x] = rgba(0.86f - 0.12f * dy, 0.91f - 0.08f * dy, 0.99f, bare ? q < 0.7f ? 255 : 130 : 255);
            else if (!snow && q < 1 && bare)
                px[y * ATLAS + x] = rgba(0.05f, 0.09f, 0.03f, q < 0.5f ? 96 : 52);
        }
}

/* green, autumn, winter: what a blade is lit, plain and in the shade */
static const float blade[5][3][3][3] = {
    /* reeds */ {{{0.62f, 0.74f, 0.30f}, {0.36f, 0.55f, 0.17f}, {0.13f, 0.29f, 0.09f}}, {{0.86f, 0.72f, 0.40f}, {0.66f, 0.50f, 0.24f}, {0.35f, 0.25f, 0.12f}}, {{0.80f, 0.70f, 0.54f}, {0.58f, 0.46f, 0.32f}, {0.34f, 0.26f, 0.19f}}},
    /* iris */ {{{0.52f, 0.76f, 0.42f}, {0.25f, 0.52f, 0.24f}, {0.09f, 0.27f, 0.13f}}, {{0.80f, 0.72f, 0.34f}, {0.56f, 0.52f, 0.20f}, {0.28f, 0.27f, 0.10f}}, {{0.70f, 0.62f, 0.48f}, {0.48f, 0.40f, 0.30f}, {0.28f, 0.23f, 0.18f}}},
    /* sedge */ {{{0.70f, 0.78f, 0.34f}, {0.44f, 0.60f, 0.18f}, {0.18f, 0.34f, 0.08f}}, {{0.90f, 0.66f, 0.32f}, {0.70f, 0.44f, 0.18f}, {0.38f, 0.21f, 0.09f}}, {{0.84f, 0.76f, 0.60f}, {0.62f, 0.52f, 0.38f}, {0.38f, 0.30f, 0.22f}}},
    /* fern */ {{{0.50f, 0.72f, 0.26f}, {0.24f, 0.50f, 0.16f}, {0.08f, 0.25f, 0.09f}}, {{0.88f, 0.52f, 0.20f}, {0.62f, 0.31f, 0.11f}, {0.32f, 0.15f, 0.07f}}, {{0.66f, 0.48f, 0.34f}, {0.44f, 0.30f, 0.21f}, {0.26f, 0.18f, 0.14f}}},
    /* the pale grass of the beach */ {{{0.80f, 0.80f, 0.52f}, {0.62f, 0.65f, 0.38f}, {0.40f, 0.42f, 0.22f}}, {{0.80f, 0.80f, 0.52f}, {0.62f, 0.65f, 0.38f}, {0.40f, 0.42f, 0.22f}}, {{0.84f, 0.76f, 0.60f}, {0.62f, 0.52f, 0.38f}, {0.38f, 0.30f, 0.22f}}},
};
enum { REEDS, IRIS, SEDGE, FERN, DUNE };

/* A clump that grows from a round foot, the blades behind first and in the shade, those in front in the light;
 * they rise, bend over and taper. lean -1, 0 or 1: the way the wind has it. */
static void draw_clump(int id, int w, int h, int kind, int many, int age, int lean, uint32_t seed)
{
    uint32_t *px = new_art(id, w, h);
#define DOT(x, y, c) box(px, w, h, x, y, 1, 1, c)
    if (age == 2)
        many = many * 3 / 5;
    for (int k = 0; k < many; k++) {
        float front = (float)k / (float)many, a = hash1(seed, (uint32_t)k), b = hash1(seed + 1, (uint32_t)k), c = hash1(seed + 2, (uint32_t)k);
        float side = a * 2 - 1, high = (float)(h - 6) * (kind == REEDS ? 0.50f + 0.50f * b : 0.45f + 0.55f * b) * (1 - 0.30f * side * side) * (1 - 0.25f * front * (kind != REEDS));
        float foot = (float)w / 2 + side * (float)w * 0.17f, y0 = (float)h - 6 + front * 4;
        float bend = (kind == REEDS ? 5 : kind == IRIS ? 7 : (float)w * 0.40f) * side * (0.5f + c) + (kind == REEDS ? 2.2f : 1.4f) * (float)lean, droop = kind == SEDGE || kind == FERN || kind == DUNE ? 0.45f * fabsf(side) : kind == IRIS ? 0.10f : 0.05f;
        const float (*t)[3] = blade[kind][age];
        float shine = 0.72f + 0.36f * front + 0.14f * (b - 0.5f);
        int x = 0, y = 0, steps = (int)(high * 1.4f);
        bool head = kind == REEDS && k % 4 == 1 && b > 0.35f, bloom = kind == IRIS && !age && k % 5 == 2;
        for (int i = 0; i <= steps; i++) {
            float u = (float)i / (float)steps;
            x = (int)floorf(foot + bend * u * u + 0.5f), y = (int)floorf(y0 - high * (u - droop * u * u * u) + 0.5f);
            const float *q = u < 0.22f ? t[2] : u < 0.55f || (c < 0.35f && u < 0.8f) ? t[1] : t[0], *s = u < 0.45f ? t[2] : t[1];
            uint32_t m = rgba(q[0] * shine, q[1] * shine, q[2] * shine, 255), d = rgba(s[0] * shine * 0.9f, s[1] * shine * 0.9f, s[2] * shine * 0.9f, 255);
            DOT(x, y, m);
            if (u < (kind == IRIS ? 0.88f : kind == FERN ? 0 : 0.62f))
                DOT(x + 1, y, d);
            if (kind == FERN && u > 0.12f && i % 2 == 0) {
                int n = 1 + (int)(3.4f * sinf(3.0f * (1 - u) + 0.1f));
                for (int j = 1; j <= n; j++) {
                    DOT(x - (side > 0 ? 0 : j), y + (side > 0 ? j : j / 2), d);
                    DOT(x + (side > 0 ? j / 2 : 0), y - (side > 0 ? j : j / 2), m);
                    DOT(x + (side > 0 ? j : 0), y + j / 2, m);
                }
            }
        }
        if (head) {
            static const float brown[3][3] = {{0.62f, 0.38f, 0.18f}, {0.42f, 0.23f, 0.10f}, {0.23f, 0.12f, 0.06f}};
            int l = 6 + (int)(c * 4);
            for (int j = 0; j < l; j++)
                for (int i = -1; i < 2; i++)
                    if ((j && j < l - 1) || !i)
                        DOT(x + i, y + 3 + j, rgba(brown[i + 1][0], brown[i + 1][1], brown[i + 1][2], 255));
            DOT(x, y - 1, rgba(0.70f, 0.60f, 0.36f, 255));
            if (age == 2) {
                DOT(x - 1, y + 2, rgba(0.95f, 0.98f, 1, 255));
                DOT(x, y + 2, rgba(0.95f, 0.98f, 1, 255));
                DOT(x + 1, y + 2, rgba(0.80f, 0.88f, 0.96f, 255));
            }
        } else if (bloom) {
            bool gold = seed & 1;
            uint32_t p = gold ? rgba(0.99f, 0.86f, 0.28f, 255) : rgba(0.62f, 0.50f, 0.93f, 255), l = gold ? rgba(0.82f, 0.58f, 0.12f, 255) : rgba(0.38f, 0.27f, 0.68f, 255), e = gold ? rgba(1, 0.96f, 0.66f, 255) : rgba(0.97f, 0.88f, 0.46f, 255);
            DOT(x, y - 2, p), DOT(x - 1, y - 1, p), DOT(x, y - 1, p), DOT(x + 1, y - 1, p), DOT(x - 2, y, p), DOT(x - 1, y, p), DOT(x, y, e), DOT(x + 1, y, p), DOT(x + 2, y, l);
            DOT(x - 2, y + 1, l), DOT(x, y + 1, p), DOT(x + 2, y + 1, l), DOT(x, y + 2, l);
        } else if (age == 2 && b > 0.4f)
            DOT(x, y, rgba(0.94f, 0.97f, 1, 255));
    }
    draw_foot(px, w, h, (float)w * 0.33f, age == 2);
}

/* round stones, from the back to the front: x and y of the middle, half their width and height */
static void draw_stones(int id, int w, int h, const float (*s)[4], int age, uint32_t seed)
{
    uint32_t *px = new_art(id, w, h);
    for (int k = 0; s[k][2] > 0; k++) {
        float grey = 0.74f + 0.20f * hash1(seed, (uint32_t)k), warm = hash1(seed + 1, (uint32_t)k);
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                float wob = 0.10f * sinf((float)(x + k * 5) * 0.9f) + 0.08f * sinf((float)y * 1.3f + (float)k), dx = ((float)x + 0.5f - s[k][0]) / s[k][2], dy = ((float)y + 0.5f - s[k][1]) / s[k][3];
                float q = dx * dx + dy * dy + wob * 0.6f, shade = dx * dx * 0.8f + (dy - 0.95f) * (dy - 0.95f) * 6;
                if (q >= 1) {
                    if (shade < 1 && dy > 0.6f && px[y * ATLAS + x] >> 24 < 200)
                        px[y * ATLAS + x] = age == 2 ? rgba(0.62f, 0.72f, 0.84f, 120) : rgba(0.04f, 0.07f, 0.05f, 90);
                    continue;
                }
                float nz = sqrtf(SDL_max(0, 1 - q)), l = -0.42f * dx - 0.62f * dy + 0.52f * nz + 0.22f * (tone_at(x / 2, y / 2, seed + (uint32_t)k) - 0.5f);
                l = 0.26f + 0.17f * floorf(SDL_clamp(l + 0.35f, 0, 1.3f) * 4);
                if (q > 0.80f && dx + dy > 0.2f)
                    l *= 0.55f;
                float r = l * grey * (0.94f + 0.14f * warm), g = l * grey * 0.95f, b = l * grey * (0.92f - 0.14f * warm);
                float top = -dy + 0.45f * (tone_at(x / 2, y / 2, seed + 40) - 0.5f) - 0.25f * dx;
                if (age == 2 && top > 0.12f)
                    r = 0.72f + 0.26f * SDL_min(top + 0.3f, 1), g = 0.80f + 0.19f * SDL_min(top + 0.3f, 1), b = 0.92f + 0.08f * SDL_min(top + 0.3f, 1);
                else if (age < 2 && top > 0.42f && (k + (int)seed) % 3) {
                    float m = 0.55f + 0.55f * l + 0.25f * (tone_at(x, y, seed + 41) - 0.5f);
                    r = (age ? 0.56f : 0.38f) * m, g = (age ? 0.52f : 0.60f) * m, b = (age ? 0.20f : 0.17f) * m;
                }
                px[y * ATLAS + x] = rgba(r, g, b, 255);
            }
    }
}

/* A low bush of the waterside: a dark heart, and leaves over it from the back to the front, each with a light and a
 * dark side; its twigs hang over. In winter bare, with berries under snow. */
static void draw_bush(int id, int w, int h, int which, int age, int lean, uint32_t seed)
{
    static const float leaf[2][2][4][3] = {
        {{{0.66f, 0.76f, 0.30f}, {0.38f, 0.56f, 0.17f}, {0.20f, 0.36f, 0.10f}, {0.07f, 0.16f, 0.05f}}, {{0.92f, 0.74f, 0.28f}, {0.74f, 0.50f, 0.15f}, {0.47f, 0.28f, 0.08f}, {0.20f, 0.11f, 0.04f}}},
        {{{0.40f, 0.66f, 0.20f}, {0.16f, 0.46f, 0.12f}, {0.07f, 0.29f, 0.09f}, {0.02f, 0.11f, 0.04f}}, {{0.86f, 0.50f, 0.20f}, {0.64f, 0.27f, 0.11f}, {0.40f, 0.14f, 0.08f}, {0.15f, 0.05f, 0.04f}}},
    };
    uint32_t *px = new_art(id, w, h);
    float cx = (float)w / 2, base = (float)h - 5;
    for (int k = 0; k < 10 && age == 2; k++) {
        float side = ((float)k + 0.5f) / 10 * 2 - 1, high = ((float)h - 9) * (0.60f + 0.38f * hash1(seed, (uint32_t)k)) * (1 - 0.30f * side * side), tone = 0.75f + 0.5f * hash1(seed + 1, (uint32_t)k);
        for (int i = 0; i < 90; i++) {
            float u = (float)i / 89, way = u * (0.35f + 0.65f * u);
            int x = (int)(cx + side * 5 + side * (float)w * 0.36f * way + (float)lean * u * u + 1.2f * sinf(u * 9 + (float)k)), y = (int)(base - high * (u - 0.20f * u * u * u));
            DOT(x, y, rgba(0.42f * tone, 0.28f * tone, 0.18f * tone, 255));
            if (u < 0.4f)
                DOT(x + 1, y, rgba(0.20f, 0.13f, 0.09f, 255));
            /* side twigs */
            for (int j = 1; j < 6 && i % 15 == 8 && u > 0.25f; j++)
                DOT(x + ((i / 15 + k) % 2 ? j : -j), y - j * 2 / 3, rgba(0.36f * tone, 0.24f * tone, 0.16f * tone, 255));
            if ((i / 5 + k) % 4 == 0 && u > 0.45f && side * side < 0.99f)
                DOT(x, y - 1, rgba(0.93f, 0.96f, 1, 255));
            if (which && (i * 7 + k * 3) % 41 == 0 && u > 0.3f)
                box(px, w, h, x + 1, y + 1, 2, 2, rgba(0.84f, 0.13f, 0.11f, 255)), DOT(x + 1, y + 1, rgba(1, 0.52f, 0.42f, 255));
        }
    }
    const float (*t)[3] = leaf[which][age < 2 ? age : 0];
    for (int k = 0; k < 96 && !which && age < 2; k++) {
        /* a willow: long twigs that fall from the crown on all sides, those in front last */
        float a = hash1(seed + 2, (uint32_t)k) * 2 - 1, far = 0.70f + 0.30f * hash1(seed + 3, (uint32_t)k), own = hash1(seed + 5, (uint32_t)k), front = (float)k / 96;
        int steps = h * 3 / 2;
        for (int i = 0; i < steps * far; i++) {
            float u = (float)i / (float)steps, th = u * 1.5708f, r = (0.80f + 0.20f * front);
            int x = (int)(cx + a * (float)w * 0.46f * r * powf(sinf(th), 0.8f) + (float)lean * u * u * 1.5f), y = (int)(3 + (1 - r) * 20 + (base - 5 * a * a - 4) * r * (1 - cosf(th)));
            float l = 0.92f - 0.34f * a - 0.62f * u + 0.34f * (own - 0.5f) - 0.25f * (1 - front);
            int tone = l > 0.78f ? 0 : l > 0.46f ? 1 : l > 0.20f ? 2 : 3;
            const float *c = t[tone], *d = t[SDL_min(3, tone + 1)];
            DOT(x, y, rgba(c[0], c[1], c[2], 255));
            DOT(x + 1, y, rgba(d[0], d[1], d[2], 255));
            /* narrow leaves stand off it */
            if (i % 5 == k % 5 && u > 0.25f)
                DOT(x - 1, y + 1, rgba(c[0], c[1], c[2], 255));
        }
    }
    for (int k = 0; k < 150 && which && age < 2; k++) {
        float a = hash1(seed + 2, (uint32_t)k) * 2 - 1, v = (float)k / 150, dome = sqrtf(SDL_max(0, 1 - a * a));
        float up = dome * (1 - v) + 0.16f * a * a, l = 0.40f + 0.52f * up - 0.24f * a + 0.20f * (hash1(seed + 5, (uint32_t)k) - 0.5f);
        int x = (int)(cx + a * ((float)w * 0.42f) + (float)lean * up), y = (int)(base - 5 - up * ((float)h - 15)), dir = a + 0.4f * (hash1(seed + 7, (uint32_t)k) - 0.5f) > 0 ? 1 : -1;
        int tone = l > 0.80f ? 0 : l > 0.50f ? 1 : l > 0.30f ? 2 : 3, low = SDL_min(3, tone + 1);
        /* a broad pointed leaf, dark round it, its upper half in the light */
        static const int half[9] = {1, 2, 3, 3, 3, 2, 2, 1, 1};
        for (int j = -1; j < 10; j++) {
            int n = j < 0 || j > 8 ? 0 : half[j], X = x + dir * j, Y = y + j / 2;
            for (int q = -n - 1; q <= n; q++) {
                const float *c = q == -n - 1 || q == n || !n ? t[3] : q < 0 ? t[tone] : t[low];
                DOT(X, Y + q, rgba(c[0], c[1], c[2], 255));
            }
        }
    }
    for (int k = 0; k < 9 && which && !age; k++) {
        /* white blossom */
        float a = 1.5f * (hash1(seed + 8, (uint32_t)k) - 0.5f);
        int x = (int)(cx + a * (float)w * 0.42f), y = (int)(base - 6 - (0.25f + 0.65f * hash1(seed + 9, (uint32_t)k)) * sqrtf(1 - a * a) * ((float)h - 15));
        box(px, w, h, x - 2, y - 1, 5, 3, rgba(0.95f, 0.93f, 0.90f, 255)), box(px, w, h, x - 1, y - 2, 3, 5, rgba(0.99f, 0.98f, 0.95f, 255)), box(px, w, h, x - 1, y + 2, 3, 1, rgba(0.70f, 0.72f, 0.66f, 255)), box(px, w, h, x, y, 1, 1, rgba(0.96f, 0.70f, 0.22f, 255));
    }
    draw_foot(px, w, h, (float)w * 0.42f, age == 2);
}
#undef DOT

/* a fallen trunk with moss, mushrooms and the end where it broke */
static void draw_log(int id, int age)
{
    enum { W = 56, H = 24 };
    uint32_t *px = new_art(id, W, H);
    for (int x = 2; x < W - 2; x++) {
        float u = (float)x / W, mid = 15 - 5 * u, r = 6.0f - 1.6f * u + 0.5f * sinf((float)x * 0.5f);
        for (int y = 0; y < H; y++) {
            float v = ((float)y + 0.5f - mid) / r, e = ((float)x - 7) / 4;
            if (v > 1 && v < 1.55f && x > 5 && age < 2)
                px[y * ATLAS + x] = rgba(0.05f, 0.08f, 0.04f, 88);
            if (fabsf(v) > 1 || (x < 7 && e * e + v * v > 1))
                continue;
            float groove = tone_at(x / 5, (int)(v * 4 + 9), 71), l = 0.95f - 0.55f * (v + 0.3f) * (v > -0.3f ? 1 : -0.6f) + 0.40f * (groove - 0.5f);
            l = 0.30f + 0.15f * floorf(SDL_clamp(l, 0, 1.2f) * 5);
            float c[3] = {0.56f * l, 0.40f * l, 0.27f * l};
            if (e * e + v * v < 1 && x < 11) {
                float ring = sqrtf(e * e + v * v);
                float k = (int)(ring * 5) % 2 ? 0.80f : 1;
                c[0] = 0.80f * k, c[1] = 0.62f * k, c[2] = 0.40f * k;
            } else if (age == 2 && v < -0.15f + 0.4f * (tone_at(x / 3, 0, 72) - 0.5f))
                c[0] = 0.88f - 0.08f * v, c[1] = 0.93f - 0.04f * v, c[2] = 0.99f;
            else if (age < 2 && v < -0.05f + 0.9f * (tone_at(x / 4, 1, 73) - 0.5f))
                c[0] = (age ? 0.50f : 0.34f) * (l + 0.35f), c[1] = (age ? 0.46f : 0.55f) * (l + 0.35f), c[2] = 0.15f * (l + 0.35f);
            px[y * ATLAS + x] = rgba(c[0], c[1], c[2], 255);
        }
    }
    /* the stump of a bough, and in autumn mushrooms */
    for (int i = 0; i < 7; i++)
        box(px, W, H, 34 + i / 2, 7 - i, 2, 1, age == 2 && i > 4 ? rgba(0.94f, 0.97f, 1, 255) : rgba(0.42f, 0.30f, 0.20f, 255));
    for (int i = 0; i < 3 && age == 1; i++) {
        int x = 20 + i * 5, y = 8 - i;
        box(px, W, H, x + 1, y, 2, 3, rgba(0.93f, 0.87f, 0.74f, 255)), box(px, W, H, x - 1, y - 1, 6, 2, rgba(0.72f, 0.20f, 0.12f, 255)), box(px, W, H, x, y - 2, 4, 1, rgba(0.90f, 0.36f, 0.22f, 255)), box(px, W, H, x + 1, y - 1, 1, 1, rgba(1, 0.95f, 0.88f, 255));
    }
}

static void draw_banks(void)
{
    static const float stones[3][8][4] = {
        {{12, 11, 8, 6.5f}, {27, 13, 9, 7}, {18, 19, 6, 4.2f}, {36, 20, 4.5f, 3}, {8, 21, 3.6f, 2.4f}, {0}},
        {{21, 13, 12, 9.5f}, {35, 20, 5, 3.6f}, {9, 21, 5.5f, 3.8f}, {0}},
        {{8, 17, 5, 3.4f}, {19, 15, 6, 4.2f}, {30, 18, 5.4f, 3.6f}, {14, 22, 3.6f, 2.2f}, {25, 23, 3, 1.9f}, {37, 22, 3.4f, 2.2f}, {0}},
    };
    for (int age = 0; age < 3; age++) {
        for (int k = 0; k < 3; k++)
            draw_stones(ART_STONES + age * 3 + k, 42, 27, stones[k], age, 800 + (uint32_t)k * 7);
        draw_log(ART_LOG + age, age);
        for (int s = 0; s < 3; s++) {
            for (int k = 0; k < 2; k++) {
                draw_clump(ART_RUSH + (age * 2 + k) * 3 + s, 36 + 8 * k, 46 - 8 * k, REEDS, 20 + 6 * k, age, s - 1, 820 + (uint32_t)k * 9);
                draw_clump(ART_IRIS + (age * 2 + k) * 3 + s, 34, 32, IRIS, 19, age, s - 1, 840 + (uint32_t)k * 9);
                draw_clump(ART_SEDGE + (age * 2 + k) * 3 + s, 38 - 10 * k, 24 - 6 * k, SEDGE, 26 - 6 * k, age, s - 1, 860 + (uint32_t)k * 9);
                draw_clump(ART_DUNE + (age * 2 + k) * 3 + s, 34 - 6 * k, 26 - 4 * k, DUNE, 24, age, s - 1, 940 + (uint32_t)k * 9);
                draw_bush(ART_BUSH + (age * 2 + k) * 3 + s, 78 - 14 * k, 56 - 14 * k, k, age, s - 1, 900 + (uint32_t)k * 9);
            }
            draw_clump(ART_FERN + age * 3 + s, 42, 28, FERN, 11, age, s - 1, 880);
        }
    }
}

#include "world_beach.h"
#include "world_wonder.h"

static void draw_shores(void)
{
    static const char *const swan[2][13] = {
        {"..........ww...", ".........wwko..", ".........wwkoo.", ".........ww....", "..........ww...", "...www....ww...", ".wwwwwww..ww...", "wwwswwwwwwww...",
         ".wwwsswwwwws...", "..wwwwwwwws....", "...ssssssss....", 0},
        {"...............", "..........ww...", ".........wwko..", ".........wwkoo.", ".........ww....", "...www....ww...", ".wwwwwww..ww...", "wwwwwswwwwww...",
         ".wwssswwwwws...", "..wwwwwwwws....", "...ssssssss....", 0},
    };
    static const char *const duck[2][8] = {
        {".......gg..", "......gkgy.", "......gggyy", "b.....ww...", "bbaaaabbb..", ".aassaabbb.", "..aaaaabb..", 0},
        {"...........", ".......gg..", "......gkgy.", "bb....wwgyy", ".baaaabbb..", ".aassaabbb.", "..aaaaabb..", 0},
    };
    static const Ink swan_inks[] = {{'w', 236, 238, 236, 255}, {'s', 176, 190, 204, 255}, {'k', 26, 24, 24, 255}, {'o', 226, 120, 40, 255}, {0}};
    static const Ink drake[] = {{'g', 38, 112, 66, 255}, {'k', 14, 26, 18, 255}, {'y', 224, 176, 56, 255}, {'w', 226, 226, 216, 255}, {'b', 104, 62, 38, 255},
                                {'a', 158, 156, 150, 255}, {'s', 112, 110, 108, 255}, {0}};
    static const Ink hen_duck[] = {{'g', 140, 102, 62, 255}, {'k', 34, 24, 16, 255}, {'y', 196, 134, 56, 255}, {'w', 172, 134, 88, 255}, {'b', 116, 80, 46, 255},
                                   {'a', 146, 106, 64, 255}, {'s', 92, 62, 36, 255}, {0}};
    static const Ink grey_down[] = {{'g', 176, 170, 162, 255}, {'k', 30, 28, 28, 255}, {'y', 78, 72, 70, 255}, {'w', 186, 180, 172, 255}, {'b', 158, 152, 146, 255},
                                    {'a', 178, 172, 166, 255}, {'s', 140, 134, 130, 255}, {0}};
    static const char *const shell[3][9] = {
        {"..ppp..", ".pwpwp.", "pwpwpwp", "pwpwpwp", ".pwpws.", "..sss..", 0},
        {"...o...", "...o...", "ooooooo", ".oodoo.", "..odo..", ".oo.oo.", ".d...d.", 0},
        {"..www", ".wwws", "wpwws", "wwws.", ".ss..", 0},
    };
    static const Ink shell_inks[] = {{'w', 238, 226, 208, 255}, {'p', 214, 166, 146, 255}, {'s', 150, 116, 96, 255}, {'o', 206, 112, 70, 255}, {'d', 150, 72, 44, 255}, {0}};
    static const char *const pebble[] = {"...lll......", ".lllmmm.....", "llmmmmmd....", "lmmmmmdd.ll.", "mmmmmddllmm.", ".mmmdddlmmmd", "..dddd.mmddd", "........ddd.", 0};
    static const char *const drift[] = {"................ll......", "......l........lm.......", "ll....lm......lm....lll.", "mllllllmlllllllllllllmmd", "dmmmmmmmmmmdmmmmmmmmmddd",
                                        ".ddddmmddddddddmddddd...", ".....dd........dd.......", 0};
    /* the same under snow: only what looks up is white */
    static const Ink dry[] = {{'l', 176, 164, 146, 255}, {'m', 132, 120, 104, 255}, {'d', 84, 74, 64, 255}, {0}}, white[] = {{'l', 232, 240, 250, 255}, {'m', 146, 144, 144, 255}, {'d', 88, 86, 90, 255}, {0}};
    for (int k = 0; k < 2; k++) {
        draw_art(ART_SWAN + k, swan[k], swan_inks, true);
        draw_art(ART_DUCK + k, duck[k], drake, true);
        draw_art(ART_DUCK + 2 + k, duck[k], hen_duck, true);
        draw_art(ART_CYGNET + k, duck[k], grey_down, true);
        draw_art(ART_PEBBLE + k, pebble, k ? white : dry, false);
        draw_art(ART_DRIFT + k, drift, k ? white : dry, false);
    }
    for (int i = 0; i < 3; i++) {
        draw_lily(ART_LILY + i, i);
        draw_art(ART_SHELL + i, shell[i], shell_inks, false);
    }
    draw_banks();
    draw_beach();
    draw_wonders();
}

#define GHOST_W 34
#define GHOST_H 46
#define GHOST_LARGE 1.8f        /* taller than a settler */
/* a bent wraith to the right: a torn hood with a skull that only half shows, one bony hand, a shroud that drags behind */
/* how far a spot is from the line a b */
static float off_line(float x, float y, float ax, float ay, float bx, float by)
{
    float dx = bx - ax, dy = by - ay, k = SDL_clamp(((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy), 0, 1);
    return hypotf(x - ax - k * dx, y - ay - k * dy);
}

/* It bends forward to the right and drags its shroud behind. All its light comes from the upper left, as everywhere on
 * the map, in seven tones from violet to pale green; its face is only what shows in the dark of the hood. */
static void draw_ghost(int id, int frame)
{
    static const uint8_t tones[7][3] = {{16, 16, 34}, {32, 38, 66}, {52, 68, 96}, {80, 108, 128}, {118, 154, 158}, {168, 204, 192}, {222, 244, 222}};
    int w = (int)(GHOST_W * GHOST_LARGE), h = (int)(GHOST_H * GHOST_LARGE);
    uint32_t *px = new_art(id, w, h);
    float t = 6.2832f * (float)frame / GHOSTS, sway = sinf(t), claw = 0.6f * sinf(t + 1);
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            float x = ((float)i + 0.5f) / GHOST_LARGE, y = ((float)j + 0.5f) / GHOST_LARGE, v = SDL_clamp((y - 12) / 33, 0, 1);
            float lit = -1, a = 1;
            /* the far arm, behind and in the shade */
            float far = off_line(x, y, 21, 19, 27, 23 + claw);
            if (far < 1.7f)
                lit = 0.16f;
            for (int k = 0; k < 3; k++)
                if (off_line(x, y, 26.8f, 23 + claw, 29.2f - (float)k * 1.1f, 26.6f + (float)k * 0.5f + claw) < 0.42f)
                    lit = 0.42f;
            /* the shroud: folds hang from the shoulders and spread, its hem is torn into long strips */
            float mid = 16.5f - 6.5f * v * v + 1.5f * v * sinf(t - 3 * v), wide = 5.6f + 3.4f * sqrtf(v) - 2.2f * v * v, u = (x - mid) / wide;
            float strip = floorf((u + 1) * 3.6f), torn = 33 + 12.5f * hash1((uint32_t)(int)(strip + 9), 885) + sinf(t + strip * 2);
            float in_strip = fabsf((u + 1) * 3.6f - strip - 0.5f) * 2, end = torn - 5 * in_strip * in_strip;
            if (y > 13 + 2.5f * u * u && fabsf(u) < 1 && y < end) {
                float fold = 9 * u + 1.6f * v + 0.5f * sinf(t - 4 * v), deep = 0.25f + 0.75f * v;
                float nx = u * 0.85f - 0.55f * deep * cosf(fold);
                lit = 0.44f - 0.40f * nx + 0.10f * deep * sinf(fold) - 0.16f * v - (y < 19 && u > -0.4f ? 0.20f * (19 - y) / 6 : 0);
                a = 1 - 0.75f * SDL_clamp((y - 26) / 18, 0, 1);
            }
            /* the hood, its tip bent back */
            float hx = (x - 19.5f) / 6.6f, hy = (y - 10) / 7.4f, ball = hx * hx + hy * hy;
            float peak = off_line(x, y, 16.5f, 6, 11.5f, 4.5f + 0.5f * sway) - 0.45f * SDL_clamp(x - 11, 0, 6);
            if (ball < 1 || peak < 0.5f)
                lit = 0.52f - 0.36f * SDL_clamp(hx, -0.9f, 1) - 0.26f * hy + 0.07f * sinf(hx * 5 + hy * 4) - (ball < 1 ? 0 : 0.16f), a = 1;
            /* its opening: black, and in it a skull that only half comes out of the dark */
            float ox = (x - 21.6f) / 4.1f, oy = (y - 10.8f) / 5.7f, open = ox * ox + oy * oy;
            if (open < 1) {
                float bx = x - 22, by = y - 10.6f, bone = (bx * bx) / 9.6f + (by * by) / 17;
                lit = 0;
                if (bone < 1)
                    lit = 0.62f - 0.13f * bx - 0.045f * by - 0.25f * bone;
                bool socket = hypotf((bx + 1.35f) / 1.25f, (by + 0.7f) / 1.45f) < 1 || hypotf((bx - 1.35f) / 1.1f, (by + 0.7f) / 1.45f) < 1;
                bool jaw = fabsf(bx) < 1.35f - 0.1f * by && by > 2.1f + 0.2f * sway && by < 4.4f;
                if (socket || jaw || (fabsf(bx - 0.1f) < 0.35f && by > 0.8f && by < 1.7f))
                    lit = 0;
            }
            /* the near arm reaches out: a wide sleeve that hangs down, a bony hand with bent fingers */
            float k = SDL_clamp((x - 13) / 13, 0, 1), top = 18.5f + 0.5f * k + 1.2f * claw * k - 1.5f * sinf(3.1416f * k), low = top + 3.4f + 5.5f * k * k + 0.7f * sinf(x * 2.1f + t);
            if (x > 13 && x < 26 && y > top && y < low)
                lit = 0.74f - 0.55f * (y - top) / (low - top) + 0.08f * sinf(x * 1.3f - y * 0.5f), a = 0.96f;
            float hand = 20.3f + 1.2f * claw;
            if (off_line(x, y, 25.5f, hand, 28.2f, hand) < 1.05f)
                lit = 0.80f - 0.22f * (y - hand), a = 1;
            for (int n = 0; n < 3; n++) {
                float kx = 30.8f - (float)n * 1.5f, ky = hand + 0.4f + (float)n * 0.9f;
                if (off_line(x, y, 28, hand, kx, ky) < 0.45f || off_line(x, y, kx, ky, kx - 0.3f, ky + 3.2f) < 0.40f)
                    lit = n ? 0.66f : 0.90f, a = 1;
            }
            if (lit < 0)
                continue;
            const uint8_t *c = tones[SDL_clamp((int)(lit * 7), 0, 6)];
            px[j * ATLAS + i] = rgba((float)c[0] / 255, (float)c[1] / 255, (float)c[2] / 255, (int)(a * 240));
            /* two small lights far back in the sockets */
            if (hypotf(x - 20.8f, y - 10.1f) < 0.55f || hypotf(x - 23.4f, y - 10.1f) < 0.50f)
                px[j * ATLAS + i] = rgba(0.70f, 1, 0.80f, 255);
        }
}

/* Colours that belong together, for finer(). An alpha of 252 to 254 says how a pixel glows and has to be the same. */
static bool alike(uint32_t a, uint32_t b)
{
    int far = 0, p = (int)(a >> 24), q = (int)(b >> 24);
    if (p < 30 && q < 30)
        return true;
    if (p != q && (abs(p - q) > 60 || p / 3 == 84 || q / 3 == 84))
        return false;
    for (int i = 0; i < 24; i += 8)
        far += abs((int)(a >> i & 255) - (int)(b >> i & 255));
    return far < 84;
}

/* The sheet at twice the size, as fine as the game's own pictures by now: a pixel's corner takes the colour of the two
 * beside it where these are alike and go round it (Scale2x), so that a stair becomes a slope. */
static uint32_t *finer(void)
{
    uint32_t *out = malloc((size_t)ATLAS * ATLAS_HIGH * 16);
    if (!out)
        fatal("out of memory for the little pictures");
    for (int y = 0; y < ATLAS_HIGH; y++)
        for (int x = 0; x < ATLAS; x++) {
            const uint32_t *p = &atlas_px[y * ATLAS + x];
            const uint32_t up = y ? p[-ATLAS] : 0, down = y < ATLAS_HIGH - 1 ? p[ATLAS] : 0, left = x ? p[-1] : 0, right = x < ATLAS - 1 ? p[1] : 0;
            for (int k = 0; k < 4; k++) {
                const uint32_t v = k & 2 ? down : up, h = k & 1 ? right : left, v2 = k & 2 ? up : down, h2 = k & 1 ? left : right;
                out[(y * 2 + k / 2) * ATLAS * 2 + x * 2 + k % 2] = alike(v, h) && !alike(v, h2) && !alike(h, v2) ? v : *p;
            }
        }
    return out;
}

static GpuTex *make_atlas(void)
{
    static const char *const lamp[] = {"..kkkk..", ".kkkkkk.", ".kyyyyk.", ".kywwyk.", ".kywwyk.", ".kyyyyk.", ".kkkkkk.", "...bB...", "...bB...", "...bB...",
        "...bB...", "...bB...", "...bB...", "...bB...", "...bB...", "...bB...", "...bB...", "...bB...", "...bB...", "...bB...", "...bB...", "...bB...",
        "...bB...", "...bB...", "...bB...", "..bbBB..", 0};
    static const Ink lamp_inks[] = {{'k', 46, 38, 34, 255}, {'y', 255, 196, 84, 254}, {'w', 255, 240, 190, 254}, {'b', 112, 74, 38, 255}, {'B', 66, 40, 18, 255}, {0}};
    static const float wings[4][3] = {{1, 0.90f, 0.35f}, {1, 1, 1}, {1, 0.55f, 0.2f}, {0.45f, 0.7f, 1}};
    static const float leaf_colours[5][3] = {{1, 0.55f, 0.1f}, {0.9f, 0.25f, 0.08f}, {1, 0.8f, 0.2f}, {1, 0.78f, 0.9f}, {1, 0.95f, 0.97f}};
    for (int i = 0; i < 3; i++)
        draw_art(ART_TORCH + i, torches[i], torch_inks, false);
    draw_art(ART_LAMP, lamp, lamp_inks, false);
    for (int i = 0; i < 2; i++) {
        draw_art(ART_HEN + i, hen[i], hen_white, true);
        draw_art(ART_HEN + 2 + i, hen[i], hen_brown, true);
    }
    for (int i = 0; i < GHOSTS; i++)
        draw_ghost(ART_GHOST + i, i);
    draw_art(ART_TOY, toy, toy_red, true);
    draw_art(ART_TOY + 1, toy, toy_snow, true);
    for (int i = 0; i < 40; i++)
        draw_bird(ART_BIRD + i, &fowl[i / 8], (float)(i % 8) / 8);
    for (int i = 0; i < 12; i++) {
        int open = 5 - i % 3 * 2;
        const float *c = wings[i / 3];
        uint32_t *px = new_art(ART_FLY + i, 12, 8), top = rgba(c[0], c[1], c[2], 255), low = rgba(c[0] * 0.72f, c[1] * 0.72f, c[2] * 0.72f, 255);
        box(px, 12, 8, 5 - open, 0, open, 4, top), box(px, 12, 8, 7, 0, open, 4, top);
        box(px, 12, 8, 6 - open, 4, SDL_max(1, open - 1), 3, low), box(px, 12, 8, 7, 4, SDL_max(1, open - 1), 3, low);
        box(px, 12, 8, 5, 1, 2, 6, rgba(0.12f, 0.08f, 0.08f, 255));
    }
    for (int i = 0; i < 15; i++) {
        const float *c = leaf_colours[i / 3];
        static const int lw[3] = {4, 3, 2}, lh[3] = {2, 3, 3};
        uint32_t *px = new_art(ART_LEAF + i, 4, 4);
        box(px, 4, 4, 0, 0, lw[i % 3], lh[i % 3], rgba(c[0], c[1], c[2], 255));
        box(px, 4, 4, 0, 1, 2, 1, rgba(c[0] * 0.65f, c[1] * 0.65f, c[2] * 0.65f, 255));
    }
    for (int i = 0; i < 20; i++) {
        /* a leaf on the wind, larger and with a shape: four turns of each colour */
        const float *c = leaf_colours[i / 4];
        static const float turn[4] = {0.3f, 1.1f, 2.2f, 2.9f}, wide[4] = {2.6f, 1.3f, 2.3f, 0.9f};
        uint32_t *px = new_art(ART_GUST + i, 11, 11);
        for (int y = 0; y < 11; y++)
            for (int x = 0; x < 11; x++) {
                float co = cosf(turn[i % 4]), si = sinf(turn[i % 4]), u = (float)(x - 5) * co + (float)(y - 5) * si, v = (float)(y - 5) * co - (float)(x - 5) * si;
                float edge = wide[i % 4] * (1 - u * u / 20) * (u > 0 ? 1 : 1.15f), dark = fabsf(v) < 0.5f ? 0.62f : v > 0 ? 0.82f : 1;
                if (fabsf(u) < 4.4f && fabsf(v) <= edge)
                    box(px, 11, 11, x, y, 1, 1, rgba(c[0] * dark, c[1] * dark, c[2] * dark, 255));
                else if (u >= 4.4f && u < 5.6f && fabsf(v) < 0.6f)
                    box(px, 11, 11, x, y, 1, 1, rgba(c[0] * 0.45f, c[1] * 0.45f, c[2] * 0.45f, 255));
            }
    }
    for (int i = 0; i < 8; i++)
        draw_washing(ART_WASHING + i, i / 4, i % 4);
    for (int i = 0; i < PET_ART; i++)
        draw_cat(ART_CAT + i, i, false), draw_cat(ART_CAT + PET_ART + i, i, true), draw_dog(ART_DOG + i, i);
    for (int i = 0; i < FLAMES; i++)
        draw_flame(ART_FLAME + i, 26, 34, i, 3), draw_flame(ART_BLAZE + i, 62, 88, i, 11);
    for (int i = 0; i < 3; i++) {
        uint32_t *px = new_art(ART_EMBER + i, 2, 2);
        box(px, 2, 2, 0, 0, i < 2 ? 2 : 1, i < 1 ? 2 : 1, i == 0 ? rgba(1, 0.86f, 0.45f, 255) : i == 1 ? rgba(1, 0.58f, 0.16f, 255) : rgba(0.86f, 0.28f, 0.07f, 255));
    }
    draw_cinders(ART_CINDERS, 5), draw_cinders(ART_CINDERS + 1, 9);
    for (int i = 0; i < 4; i++) {
        int n = 26 + i * 16;
        uint32_t *px = new_art(ART_PUFF + i, n, n);
        for (int y = 0; y < n; y++)
            for (int x = 0; x < n; x++) {
                float dx = ((float)x + 0.5f) / (float)n * 2 - 1, dy = ((float)y + 0.5f) / (float)n * 2 - 1, d = 1 - dx * dx - dy * dy;
                d = d * (0.55f + 0.7f * hash1((uint32_t)(x / 3 + y / 3 * 40), 7 + (uint32_t)i));
                d = floorf(d * 4 + 0.6f * (float)((x ^ y) & 1)) / 4;
                float k = 0.24f + 0.09f * (float)i - 0.10f * (dx + dy);     /* sooty at first, thinner and paler later */
                if (d > 0)
                    px[y * ATLAS + x] = rgba(k, k * 0.97f, k * 0.95f, (int)(SDL_min(d * 1.5f, 1) * 215));
            }
    }
    /* a foot's print in the snow, for a walk to the right, down right, down and down left: a hollow in
     * shade and the rim the light falls on */
    for (int i = 0; i < 4; i++) {
        uint32_t *px = new_art(ART_PRINT + i, 11, 10);
        static const float along[4][2] = {{1, 0}, {0.8f, 0.6f}, {0, 1}, {-0.8f, 0.6f}};
        for (int y = 0; y < 10; y++)
            for (int x = 0; x < 11; x++)
                for (int rim = 1; rim >= 0; rim--) {
                    float dx = (float)x - 4.5f - (float)rim, dy = (float)y - 4 - (float)rim;
                    float l = (dx * along[i][0] + dy * along[i][1]) / 4.2f, w = (dy * along[i][0] - dx * along[i][1]) / 2.2f;
                    if (l * l + w * w <= 1)
                        px[y * ATLAS + x] = rim ? rgba(1, 1, 1, 130) : rgba(0.30f, 0.39f, 0.55f, 190);
                }
    }
    /* a fish under water, its tail to one side and the other, and one that leaps */
    static const char *const fish[2][8] = {
        {"d........ddddd.....", "dd.....ddddddddd...", ".dd..ddddssssssddd.", "..ddddssssssgggsssd", ".dd..ddsssssssssss.", "dd.....ddsssssdd...", "d........dd........", 0},
        {".........ddddd.....", ".d.....ddddddddd...", ".dd..ddddssssssddd.", "..ddddssssssgggsssd", "..d..ddsssssssssss.", ".dd....ddsssssdd...", ".........dd........", 0},
    };
    static const char *const leap[2][8] = {
        {"........ddd.", "......dddsk.", "....dddssss.", "...ddssww...", ".dddsww.....", "dd.sw.......", "d...........", 0},
        {"d...........", "dd.dd.......", ".ddddddd....", "...sssdddd..", ".....wsssdd.", ".......wwsk.", ".........s..", 0},
    };
    static const Ink fish_inks[] = {{'d', 24, 66, 90, 225}, {'s', 62, 122, 140, 225}, {'g', 158, 204, 208, 235}, {0}};
    static const Ink leap_inks[] = {{'d', 104, 140, 158, 255}, {'s', 192, 216, 224, 255}, {'w', 236, 246, 248, 255}, {'k', 16, 20, 24, 255}, {0}};
    for (int i = 0; i < 2; i++) {
        draw_art(ART_FISH + i, fish[i], fish_inks, false);
        draw_art(ART_LEAP + i, leap[i], leap_inks, false);
    }
    /* torn foam, thinner from one to the next */
    for (int i = 0; i < 4; i++) {
        uint32_t *px = new_art(ART_FOAM + i, 34, 18);
        for (int y = 0; y < 18; y++)
            for (int x = 0; x < 34; x++) {
                float dx = ((float)x - 16.5f) / 17, dy = ((float)y - 8.5f) / 9, d = 1 - dx * dx - dy * dy;
                float n = 0.6f * hash1((uint32_t)(x / 3 + y / 2 * 50), 300 + (uint32_t)i) + 0.4f * hash1((uint32_t)(x + y * 50), 310 + (uint32_t)i);
                if (d > 0 && n * (0.5f + 0.6f * d) > 0.40f + 0.06f * (float)i)
                    px[y * ATLAS + x] = n > 0.72f ? rgba(0.97f, 1, 1, 225) : rgba(0.74f, 0.90f, 0.93f, 200);
            }
    }
    for (int i = 0; i < 3; i++) {
        int w = 12 + i * 10, h = 6 + i * 5;
        uint32_t *px = new_art(ART_RING + i, w, h);
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                float dx = ((float)x + 0.5f) / (float)w * 2 - 1, dy = ((float)y + 0.5f) / (float)h * 2 - 1, d = sqrtf(dx * dx + dy * dy);
                if (d < 1 && d > 1 - 5.0f / (float)w - 0.10f)
                    px[y * ATLAS + x] = rgba(0.86f, 0.96f, 0.97f, 215 - i * 45);
            }
    }
    /* dust below fighting feet in the colour of the earth, and snow for the winter */
    for (int j = 0; j < 8; j++) {
        int i = j % 4, n = 40 + i * 18, h = n * 5 / 8;
        uint32_t *px = new_art(ART_DUST + j, n, h);
        for (int y = 0; y < h; y++)
            for (int x = 0; x < n; x++) {
                float dx = ((float)x + 0.5f) / (float)n * 2 - 1, dy = ((float)y + 0.5f) / (float)h * 2 - 1, d = 1 - dx * dx - dy * dy;
                d = floorf(d * (0.55f + 0.7f * hash1((uint32_t)(x / 5 + y / 4 * 40), 27 + (uint32_t)i)) * 4 + 0.6f * (float)((x ^ y) & 1)) / 4;
                float k = 1 - 0.16f * (dx + dy);
                if (d > 0)
                    px[y * ATLAS + x] = j < 4 ? rgba(0.80f * k, 0.68f * k, 0.48f * k, (int)(SDL_min(d * 1.5f, 1) * 225)) : rgba(0.90f * k, 0.95f * k, k, (int)(SDL_min(d * 1.5f, 1) * 225));
            }
    }
    static const char *const spark[3][8] = {
        {"...w...", "...y...", "..www..", "wywwwyw", "..www..", "...y...", "...w...", 0},
        {"y.....y", ".w...w.", "..w.w..", "...w...", "..w.w..", ".w...w.", "y.....y", 0},
        {"o.....y", ".......", "....o..", ".......", ".y.....", ".......", "o....o.", 0},
    };
    static const Ink spark_inks[] = {{'w', 255, 252, 226, 253}, {'y', 255, 214, 110, 253}, {'o', 255, 150, 50, 253}, {0}};
    for (int i = 0; i < 3; i++)
        draw_art(ART_SPARK + i, spark[i], spark_inks, false);
    uint32_t *spot = new_art(ART_SPOT, 4, 4);
    box(spot, 4, 4, 1, 0, 2, 4, rgba(0.62f, 0.95f, 0.20f, 253)), box(spot, 4, 4, 0, 1, 4, 2, rgba(0.62f, 0.95f, 0.20f, 253));
    box(spot, 4, 4, 1, 1, 2, 2, rgba(0.97f, 1, 0.66f, 253));
    draw_shores();
    uint32_t *fine = finer();
    GpuTex *t = gpu_tex_new(ATLAS * 2, ATLAS_HIGH * 2);
    gpu_tex_upload(t, fine, 0, 0, ATLAS * 2, ATLAS_HIGH * 2);
    free(fine);
    return t;
}

#define NOISE 1024
/* bicubic value noise that repeats after NOISE pixels, three octaves from cell s */
static void octaves(float *out, int s, uint32_t seed)
{
    memset(out, 0, NOISE * NOISE * sizeof *out);
    float amp = 1 / 1.75f;
    for (int o = 0; o < 3; o++, s /= 2, amp /= 2) {
        int n = NOISE / s;
        for (int y = 0; y < NOISE; y++) {
            float fy = (float)y / (float)s;
            int iy = (int)fy;
            float ty = fy - (float)iy;
            ty = ty * ty * (3 - 2 * ty);
            float a = 0, b = 0;
            for (int x = 0; x < NOISE; x++) {
                int ix = x / s;
                if (x % s == 0) {
#define AT(i, j) hash1((uint32_t)(((i) % n) + ((j) % n) * n), seed + (uint32_t)o)
                    a = AT(ix, iy) * (1 - ty) + AT(ix, iy + 1) * ty;
                    b = AT(ix + 1, iy) * (1 - ty) + AT(ix + 1, iy + 1) * ty;
#undef AT
                }
                float tx = (float)(x % s) / (float)s;
                tx = tx * tx * (3 - 2 * tx);
                out[y * NOISE + x] += amp * (a + (b - a) * tx);
            }
        }
    }
}

static GpuTex *make_noise(void)
{
    static const int sizes[4] = {8, 16, 64, 256};
    uint32_t *px = calloc(NOISE * NOISE, 4);
    float *f = malloc(NOISE * NOISE * sizeof *f);
    if (!px || !f)
        fatal("out of memory for the living map");
    for (int c = 0; c < 4; c++) {
        octaves(f, sizes[c], 100 + 10 * (uint32_t)c);
        for (int i = 0; i < NOISE * NOISE; i++)
            px[i] |= (uint32_t)(f[i] * 255 + 0.5f) << (8 * c);
    }
    GpuTex *t = gpu_tex_new(NOISE, NOISE);
    gpu_tex_upload(t, px, 0, 0, NOISE, NOISE);
    free(px), free(f);
    return t;
}
