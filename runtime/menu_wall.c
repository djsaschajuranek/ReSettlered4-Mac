/* The menus are 4:3 pictures of a panel on a stone wall. On a wider screen the wall goes on at both
 * sides, made of the game's own pictures: its plain wall, joined along the line where the stones
 * match best, and the plants that the picture's edge cuts, mirrored there. */
#include "menu_wall.h"

#include <stdlib.h>

#include "launcher.h"
#include "rt.h"
#include "sharp_screen.h"

#ifdef WORLD_FX
#define WALL 49                 /* Gfx\0.gfx, docs/game-notes.md */
#define OVERLAP 28
#define WIDEST 390              /* the wall without the plants at its edges is 420 wide */
#define BESIDE 16               /* pixels of the picture kept for the sharpening, not shown */
/* rows and columns of the left edge that show stones on every page */
#define EDGE_TOP 205
#define EDGE_H 250
#define EDGE_W 16

/* the plants at the edges: the rows between bare_from and bare_to go on for 8 pixels only,
 * or the vine would close to a ring */
static const struct {
    int picture, side, y, bare_from, bare_to;
} plants[] = {{189, 0, 470, 0, 0}, {188, 0, 524, 0, 0}, {191, 1, 212, 50, 205}, {192, 1, 486, 0, 0}};

static struct {
    Picture wall, plant[SDL_arraysize(plants)];
    int width;
    uint32_t *out[2];           /* four times the size, width + BESIDE wide */
    bool good;
} job;
static SDL_AtomicInt state;     /* 0 nothing to do, 1 at work, 2 finished */
static int made_width;
static SDL_Texture *wall[2];
static SDL_Renderer *wall_of;

static int channel(uint32_t argb, int i) { return (int)(argb >> (16 - 8 * i) & 255); }

/* the wall seen from the picture's edge: x counts outwards from it, less than 0 inside */
static uint32_t stone(int side, int x, int y)
{
    x = x < 0 ? -1 - x : x;
    return job.wall.argb[y * SCREEN_W + (side ? SCREEN_W - 1 - x : x)];
}

/* the part of the wall that starts at column from, turned the other way round */
static uint32_t part(int side, int from, int x, int y) { return stone(side, from + job.width - 1 - x, y); }

/* Where to change from the mirrored edge to that part, for each row; the sum of the differences on
 * that line. Rows that a plant covers hardly count. */
static float seam(int side, int from, int *at)
{
    static float cost[SCREEN_H][OVERLAP];
    int wide = SDL_min(OVERLAP, job.width);
    for (int y = 0; y < SCREEN_H; y++)
        for (int x = 0; x < wide; x++) {
            uint32_t a = stone(side, x, y), b = part(side, from, x, y);
            float d = 0, above = 0;
            for (int i = 0; i < 3; i++)
                d += (float)((channel(a, i) - channel(b, i)) * (channel(a, i) - channel(b, i)));
            if (y >= 470 || (side && y >= 212))
                d *= 0.02f;
            if (y) {
                above = cost[y - 1][x];
                if (x)
                    above = SDL_min(above, cost[y - 1][x - 1]);
                if (x + 1 < wide)
                    above = SDL_min(above, cost[y - 1][x + 1]);
            }
            cost[y][x] = d + above;
        }
    int x = 0;
    for (int i = 1; i < wide; i++)
        x = cost[SCREEN_H - 1][i] < cost[SCREEN_H - 1][x] ? i : x;
    float sum = cost[SCREEN_H - 1][x];
    for (int y = SCREEN_H - 1; at && y >= 0; y--) {
        int best = x;
        for (int i = SDL_max(x - 1, 0); y < SCREEN_H - 1 && i <= x + 1 && i < wide; i++)
            best = cost[y][i] < cost[y][best] ? i : best;
        at[y] = x = best;
    }
    return sum;
}

static int SDLCALL work(void *arg)
{
    (void)arg;
    int whole = job.width + BESIDE, at[SCREEN_H];
    uint32_t *px = malloc((size_t)whole * SCREEN_H * 4);
    if (!px)
        fatal("out of memory for the menus' wall");
    job.good = true;
    for (int side = 0; side < 2 && job.good; side++) {
        int first = side ? 200 : 180, best = first;
        float least = seam(side, first, NULL);
        for (int from = first + 4; from + job.width <= first + 420; from += 4) {
            float sum = seam(side, from, NULL);
            if (sum < least)
                least = sum, best = from;
        }
        seam(side, best, at);
        for (int y = 0; y < SCREEN_H; y++)
            for (int x = -BESIDE; x < job.width; x++) {
                uint32_t a = stone(side, x, y), b = x < 0 ? a : part(side, best, x, y), p = 0xff000000;
                float edge = SDL_clamp((float)(at[y] + 2 - x) / 4, 0.f, 1.f);
                float dark = x < 0 ? 1 : 1 - 0.62f * SDL_powf((float)x / (float)job.width, 0.9f);
                int out = x < 0 ? -1 - x : x;
                for (size_t i = 0; i < SDL_arraysize(plants); i++) {
                    const Picture *q = &job.plant[i];
                    int row = y - plants[i].y;
                    if (plants[i].side != side || row < 0 || row >= q->h || out >= q->w ||
                        (out >= 8 && row >= plants[i].bare_from && row < plants[i].bare_to))
                        continue;
                    uint32_t c = q->argb[row * q->w + (side ? q->w - 1 - out : out)];
                    if (c >> 24 == 255)
                        a = b = c;
                }
                for (int i = 0; i < 3; i++)     /* red lowest, as SDL's ABGR8888 has it */
                    p |= (uint32_t)(((float)channel(a, i) * edge + (float)channel(b, i) * (1 - edge)) * dark + 0.5f) << (8 * i);
                px[y * whole + (side ? x + BESIDE : job.width - 1 - x)] = p;
            }
        job.out[side] = sharp_picture(px, whole, SCREEN_H);
        job.good = job.out[side] != NULL;
    }
    free(px);
    SDL_SetAtomicInt(&state, 2);
    return 0;
}

static void drop(void)
{
    for (int side = 0; side < 2; side++) {
        if (wall[side] && wall_of)
            SDL_DestroyTexture(wall[side]);
        wall[side] = NULL;
    }
}

static void take(SDL_Renderer *r)
{
    int whole = job.width + BESIDE;
    drop();
    for (int side = 0; side < 2; side++) {
        wall[side] = job.good ? SDL_CreateTexture(r, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, whole * 4, SCREEN_H * 4) : NULL;
        if (wall[side]) {
            SDL_UpdateTexture(wall[side], NULL, job.out[side], whole * 16);
            SDL_SetTextureScaleMode(wall[side], SDL_SCALEMODE_LINEAR);
            SDL_SetTextureBlendMode(wall[side], SDL_BLENDMODE_NONE);
        }
        free(job.out[side]);
        job.out[side] = NULL;
    }
    wall_of = r;
    SDL_SetAtomicInt(&state, 0);
}

/* once; without them (another release of the game) there is no wall */
static bool pictures(void)
{
    static bool tried, ok;
    if (tried)
        return ok;
    tried = true;
    ok = opt.game_dir && pictures_open(opt.game_dir) && picture_load(WALL, &job.wall) &&
         job.wall.w == SCREEN_W && job.wall.h == SCREEN_H;
    for (size_t i = 0; i < SDL_arraysize(plants); i++)
        ok = ok && picture_load(plants[i].picture, &job.plant[i]);
    pictures_close();
    return ok;
}

/* whether the frame shows that wall at its left edge; its colours have fewer bits than the wall's */
static bool on_the_wall(const uint16_t *px)
{
    int off = 0;
    for (int y = EDGE_TOP; y < EDGE_TOP + EDGE_H; y++)
        for (int x = 0; x < EDGE_W; x++)
            off += abs((px[y * SCREEN_W + x] >> 5 & 63) * 4 - channel(job.wall.argb[y * SCREEN_W + x], 1));
    return off < 14 * EDGE_H * EDGE_W;
}

bool menu_wall(SDL_Renderer *r, const uint16_t *px, bool fresh, float left, float top, float scale)
{
    static bool shown;
    if (SDL_GetAtomicInt(&state) == 2)
        take(r);
    int width = (int)SDL_ceilf(left / scale);
    if (width < 1 || width > WIDEST || !pictures())
        return false;
    if (fresh)
        shown = on_the_wall(px);
    if ((width != made_width || wall_of != r) && !SDL_GetAtomicInt(&state)) {
        if (wall_of != r)
            wall[0] = wall[1] = NULL;   /* gone with their renderer */
        drop();
        job.width = made_width = width;
        wall_of = r;
        SDL_SetAtomicInt(&state, 1);
        SDL_Thread *t = SDL_CreateThread(work, "menu wall", NULL);
        if (t)
            SDL_DetachThread(t);
    }
    if (!shown || width != made_width || !wall[0] || !wall[1])
        return false;
    for (int side = 0; side < 2; side++) {
        SDL_FRect from = {side ? BESIDE * 4 : 0, 0, (float)width * 4, SCREEN_H * 4};
        SDL_FRect at = {side ? left + SCREEN_W * scale : left - (float)width * scale, top, (float)width * scale, SCREEN_H * scale};
        SDL_RenderTexture(r, wall[side], &from, &at);
    }
    return true;
}

#else
bool menu_wall(SDL_Renderer *r, const uint16_t *px, bool fresh, float left, float top, float scale)
{
    (void)r, (void)px, (void)fresh, (void)left, (void)top, (void)scale;
    return false;
}
#endif
