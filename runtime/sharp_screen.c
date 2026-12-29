/* sharp_pixels for the menus: they are pictures of 800x600, enlarged to the whole screen. The frame
 * goes through the network of sharp.c in squares, each drawn again only when it changed, and squares
 * already seen (a button lit and dark again) come back at once. Until all squares of a frame are
 * ready the last picture stays, or the coarse frame would flash up at every new page. */
#include "sharp_screen.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "rt.h"
#include "sharp.h"

#ifdef WORLD_FX
#define SIDE SQUARE_SIDE
#define EDGE SQUARE_EDGE
#define NET SQUARE_NET
#define COLS (SCREEN_W / SIDE)
#define ROWS (SCREEN_H / SIDE)
#define KEPT 256
#define WORKERS 3
#define PATIENCE 600            /* ms until squares that are ready are shown without the others */
#define FILM_SQUARES (ROWS * COLS / 2)  /* a film: so many change, so many frames running */
#define FILM_FRAMES 8

enum { FREE, WAITING, BUSY, DONE, FAILED };

typedef struct {
    uint64_t hash, used, ordered;
    int place;                  /* row * COLS + col, -1 for sharp_square()'s callers outside */
    SDL_AtomicInt state;
    uint32_t *in, *out;         /* NET x NET, and SIDE * 4 squared */
} Square;

static Square kept[KEPT];
static uint64_t shown[ROWS][COLS];      /* what the texture holds */
static uint64_t wanted[ROWS][COLS];
static uint64_t shown_order[ROWS][COLS];
static bool whole;                      /* the texture holds a picture */
static uint64_t waiting_since;          /* 0: nothing is missing */
static int film;                        /* frames running */
static uint64_t uses;
static SDL_Texture *big;
static SDL_Renderer *big_of;
static SDL_Mutex *lock;
static SDL_Condition *wake;
static SDL_AtomicInt news;
static bool running;

static bool enlarge(const uint32_t *from, uint32_t *to)
{
    int side = sharp_net_size(NET);
    _Float16 *in = malloc((size_t)side * side * 3 * sizeof *in), *out = malloc((size_t)side * side * 48 * sizeof *out);
    if (!in || !out)
        fatal("out of memory for a menu");
    for (int y = 0; y < side; y++)
        for (int x = 0; x < side; x++) {
            uint32_t c = from[SDL_min(y, NET - 1) * NET + SDL_min(x, NET - 1)];
            for (int k = 0; k < 3; k++)
                in[(size_t)(k * side + y) * side + x] = (_Float16)((float)(c >> (8 * k) & 255) / 255);
        }
    bool ok = sharp_run(in, out, side);
    int big_side = side * 4;
    /* Small letters: the network draws an e as an o. What each pixel of the result is off by on average goes
     * back on, softly and a few times over, until the picture says what the original said. */
    float *off = malloc((size_t)side * side * sizeof *off);
    if (!off)
        fatal("out of memory for a menu picture");
    for (int k = 0; ok && k < 3; k++) {
        _Float16 *of = out + (size_t)k * big_side * big_side;
        const _Float16 *was = in + (size_t)k * side * side;
        for (int turn = 0; turn < 4; turn++) {
            for (int i = 0; i < side * side; i++) {
                float sum = 0;
                for (int j = 0; j < 16; j++)
                    sum += (float)of[(size_t)(i / side * 4 + j / 4) * big_side + i % side * 4 + j % 4];
                /* small ones are the grain of the game's 16 bit colours, which is better gone */
                float by = (float)was[i] - sum / 16;
                off[i] = by * SDL_clamp((fabsf(by) - 0.03f) / 0.05f, 0, 1);
            }
            for (int y = 4; y < big_side - 4; y++)
                for (int x = 4; x < big_side - 4; x++) {
                    float fx = ((float)x + 0.5f) / 4 - 0.5f, fy = ((float)y + 0.5f) / 4 - 0.5f;
                    int ix = (int)fx, iy = (int)fy;
                    fx -= (float)ix, fy -= (float)iy;
                    const float *r = off + iy * side + ix;
                    of[(size_t)y * big_side + x] += (_Float16)((r[0] * (1 - fx) + r[1] * fx) * (1 - fy) + (r[side] * (1 - fx) + r[side + 1] * fx) * fy);
                }
        }
        for (int y = 0; y < SIDE * 4; y++)
            for (int x = 0; x < SIDE * 4; x++) {
                float v = (float)of[(size_t)(y + EDGE * 4) * big_side + x + EDGE * 4];
                uint32_t *c = &to[y * SIDE * 4 + x];
                *c = (k ? *c : 0xff000000) | (uint32_t)(SDL_clamp(v, 0.f, 1.f) * 255 + 0.5f) << (8 * k);
            }
    }
    free(off);
    free(in);
    free(out);
    return ok;
}

static void draw_square(Square *q)
{
    bool ok = enlarge(q->in, q->out);
    SDL_SetAtomicInt(&q->state, ok ? DONE : FAILED);
    SDL_SetAtomicInt(&news, 1);
}

static int SDLCALL work(void *arg)
{
    (void)arg;
    for (;;) {
        Square *q = NULL;
        SDL_LockMutex(lock);
        while (!q) {
            for (int i = 0; i < KEPT; i++)
                if (SDL_GetAtomicInt(&kept[i].state) == WAITING && (!q || kept[i].used > q->used))
                    q = &kept[i];
            if (!q)
                SDL_WaitCondition(wake, lock);
        }
        SDL_SetAtomicInt(&q->state, BUSY);
        SDL_UnlockMutex(lock);
        draw_square(q);
    }
    return 0;
}

static bool start(void)
{
    if (!sharp_ready())
        return false;
    if (!running) {
        lock = SDL_CreateMutex();
        wake = SDL_CreateCondition();
        for (int i = 0; i < WORKERS; i++) {
            SDL_Thread *t = SDL_CreateThread(work, "sharp menus", NULL);
            if (!t)
                break;
            SDL_DetachThread(t);
            running = true;
        }
        if (!running)
            return false;
    }
    return true;
}

static uint32_t rgba(uint16_t p)
{
    uint32_t r = p >> 11, g = p >> 5 & 63, b = p & 31;
    return (r << 3 | r >> 2) | (g << 2 | g >> 4) << 8 | (b << 3 | b >> 2) << 16 | 0xff000000;
}

/* the frame's square with its surroundings, the edge repeated */
static uint64_t cut(const uint16_t *px, int col, int row, uint32_t *to)
{
    uint64_t h = 0xcbf29ce484222325ull;
    for (int y = 0; y < NET; y++) {
        const uint16_t *line = px + SDL_clamp(row * SIDE + y - EDGE, 0, SCREEN_H - 1) * SCREEN_W;
        for (int x = 0; x < NET; x++) {
            uint16_t p = line[SDL_clamp(col * SIDE + x - EDGE, 0, SCREEN_W - 1)];
            h = (h ^ p) * 0x100000001b3ull;
            if (to)
                to[y * NET + x] = rgba(p);
        }
    }
    return h ? h : 1;
}

static Square *square_of(uint64_t hash)
{
    for (int i = 0; i < KEPT; i++)
        if (kept[i].hash == hash)
            return &kept[i];
    return NULL;
}

static bool idle(Square *q)
{
    int state = SDL_GetAtomicInt(&q->state);
    return state != WAITING && state != BUSY;
}

/* the square, ordered if nobody has yet; NULL when all places are taken */
static Square *order(const uint32_t *in, uint64_t hash, int place)
{
    Square *q = square_of(hash);
    if (q) {
        q->used = ++uses;
        return q;
    }
    for (int i = 0; i < KEPT; i++)
        if (idle(&kept[i]) && (!q || kept[i].used < q->used))
            q = &kept[i];
    if (!q)
        return NULL;
    if (!q->in && (!(q->in = malloc(NET * NET * 4)) || !(q->out = malloc(SIDE * SIDE * 64))))
        fatal("out of memory for a menu");
    memcpy(q->in, in, NET * NET * 4);
    q->hash = hash;
    q->place = place;
    q->used = q->ordered = ++uses;
    SDL_LockMutex(lock);
    SDL_SetAtomicInt(&q->state, WAITING);
    SDL_SignalCondition(wake);
    SDL_UnlockMutex(lock);
    return q;
}

const uint32_t *sharp_square(const uint32_t *in, uint64_t hash)
{
    Square *q = start() ? order(in, hash, -1) : NULL;
    return q && SDL_GetAtomicInt(&q->state) == DONE ? q->out : NULL;
}

/* what waits but is not of this frame any more */
static void drop_old(void)
{
    SDL_LockMutex(lock);
    for (int i = 0; i < KEPT; i++) {
        Square *q = &kept[i];
        if (q->place >= 0 && SDL_GetAtomicInt(&q->state) == WAITING && wanted[q->place / COLS][q->place % COLS] != q->hash) {
            q->hash = q->used = 0;
            SDL_SetAtomicInt(&q->state, FREE);
        }
    }
    SDL_UnlockMutex(lock);
}

static void show(int row, int col, Square *q)
{
    SDL_Rect at = {col * SIDE * 4, row * SIDE * 4, SIDE * 4, SIDE * 4};
    SDL_UpdateTexture(big, &at, q->out, SIDE * 16);
    shown[row][col] = q->hash;
    shown_order[row][col] = uses;
}

/* a place that changes all the time: the last of its squares that is ready */
static Square *latest(int row, int col)
{
    Square *best = NULL;
    for (int i = 0; i < KEPT; i++)
        if (kept[i].place == row * COLS + col && kept[i].ordered > shown_order[row][col] &&
            SDL_GetAtomicInt(&kept[i].state) == DONE && (!best || kept[i].ordered > best->ordered))
            best = &kept[i];
    return best;
}

SDL_Texture *sharp_screen(SDL_Renderer *r, const uint16_t *px, bool fresh, bool *plain)
{
    *plain = true;
    if (!start())
        return NULL;
    if (!big || big_of != r) {
        big = SDL_CreateTexture(r, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, SCREEN_W * 4, SCREEN_H * 4);
        big_of = r;
        memset(shown, 0, sizeof shown);
        whole = false;
        waiting_since = 0;
        film = 0;
        if (!big)
            return NULL;
        SDL_SetTextureScaleMode(big, SDL_SCALEMODE_LINEAR);
        SDL_SetTextureBlendMode(big, SDL_BLENDMODE_NONE);
    }
    SDL_SetAtomicInt(&news, 0);
    if (fresh) {
        int changed = 0;
        for (int row = 0; row < ROWS; row++)
            for (int col = 0; col < COLS; col++) {
                uint64_t h = cut(px, col, row, NULL);
                changed += h != wanted[row][col];
                wanted[row][col] = h;
            }
        film = changed >= FILM_SQUARES ? film + 1 : 0;
        if (changed)
            drop_old();
    }
    if (film >= FILM_FRAMES) {
        whole = false;
        waiting_since = 0;
        return NULL;
    }
    Square *next[ROWS][COLS];
    int missing = 0;
    for (int row = 0; row < ROWS; row++)
        for (int col = 0; col < COLS; col++) {
            next[row][col] = NULL;
            if (shown[row][col] == wanted[row][col])
                continue;
            uint32_t in[NET * NET];
            cut(px, col, row, in);
            Square *q = order(in, wanted[row][col], row * COLS + col);
            if (q && SDL_GetAtomicInt(&q->state) == DONE)
                next[row][col] = q;
            else
                missing++;
        }
    uint64_t now = SDL_GetTicks();
    if (!missing)
        waiting_since = 0;
    else if (!waiting_since)
        waiting_since = now;
    bool late = missing && now - waiting_since > PATIENCE;
    if (!missing || (whole && late))
        for (int row = 0; row < ROWS; row++)
            for (int col = 0; col < COLS; col++) {
                Square *q = next[row][col];
                if (!q && shown[row][col] != wanted[row][col])
                    q = latest(row, col);
                if (q)
                    show(row, col, q);
            }
    whole |= !missing;
    *plain = !whole && late;
    return whole ? big : NULL;
}

bool sharp_screen_on(void) { return start(); }
/* the picture shown is older than the frame */
bool sharp_screen_waits(void) { return waiting_since != 0; }
bool sharp_screen_news(void) { return SDL_GetAtomicInt(&news) != 0; }

/* the game itself needs the memory */
void sharp_screen_end(void)
{
    if (!big)
        return;
    SDL_DestroyTexture(big);
    big = NULL;
    for (int i = 0; i < KEPT; i++)
        if (idle(&kept[i])) {
            free(kept[i].in), free(kept[i].out);
            kept[i].in = kept[i].out = NULL;
            kept[i].hash = kept[i].used = 0;
            SDL_SetAtomicInt(&kept[i].state, FREE);
        }
}

/* where a picture is clear the network gets the nearest colour beside it, or the edges turn dark */
static void fill_clear(uint32_t *px, int w, int h)
{
    for (int y = 0; y < h; y++) {
        for (int x = 1; x < w; x++)
            if (!(px[y * w + x] >> 24))
                px[y * w + x] = px[y * w + x - 1] & 0xffffff;
        for (int x = w - 2; x >= 0; x--)
            if (!(px[y * w + x] >> 24) && !(px[y * w + x] & 0xffffff))
                px[y * w + x] = px[y * w + x + 1] & 0xffffff;
    }
}

uint32_t *sharp_picture(const uint32_t *argb, int w, int h)
{
    if (!start())
        return NULL;
    uint32_t *px = malloc((size_t)w * h * 4), *to = malloc((size_t)w * h * 64);
    uint32_t *in = malloc(NET * NET * 4), *out = malloc(SIDE * SIDE * 64);
    if (!px || !to || !in || !out)
        fatal("out of memory for a menu");
    memcpy(px, argb, (size_t)w * h * 4);
    fill_clear(px, w, h);
    bool ok = true;
    for (int top = 0; ok && top < h; top += SIDE)
        for (int left = 0; ok && left < w; left += SIDE) {
            for (int y = 0; y < NET; y++)
                for (int x = 0; x < NET; x++)
                    in[y * NET + x] = px[SDL_clamp(top + y - EDGE, 0, h - 1) * w + SDL_clamp(left + x - EDGE, 0, w - 1)];
            ok = enlarge(in, out);
            for (int y = 0; y < SDL_min(SIDE, h - top) * 4; y++)
                memcpy(to + (size_t)(top * 4 + y) * w * 4 + left * 4, out + y * SIDE * 4, (size_t)SDL_min(SIDE, w - left) * 16);
        }
    for (int y = 0; ok && y < h * 4; y++)
        for (int x = 0; x < w * 4; x++) {
            /* the outline between the four pixels around */
            float fx = ((float)x + 0.5f) / 4 - 0.5f, fy = ((float)y + 0.5f) / 4 - 0.5f, a = 0;
            int ix = (int)SDL_floorf(fx), iy = (int)SDL_floorf(fy);
            for (int j = 0; j < 2; j++)
                for (int i = 0; i < 2; i++) {
                    uint32_t p = argb[SDL_clamp(iy + j, 0, h - 1) * w + SDL_clamp(ix + i, 0, w - 1)];
                    a += (float)(p >> 24) * (i ? fx - (float)ix : 1 - fx + (float)ix) * (j ? fy - (float)iy : 1 - fy + (float)iy);
                }
            float edge = SDL_clamp((a - 127.5f) * 2 + 127.5f, 0.f, 255.f);
            uint32_t *p = &to[(size_t)y * w * 4 + x];
            *p = (*p & 0xffffff) | (uint32_t)(edge + 0.5f) << 24;
        }
    free(px), free(in), free(out);
    if (ok)
        return to;
    free(to);
    return NULL;
}

#else
const uint32_t *sharp_square(const uint32_t *in, uint64_t hash)
{
    (void)in, (void)hash;
    return NULL;
}
uint32_t *sharp_picture(const uint32_t *argb, int w, int h)
{
    (void)argb, (void)w, (void)h;
    return NULL;
}
SDL_Texture *sharp_screen(SDL_Renderer *r, const uint16_t *px, bool fresh, bool *plain)
{
    (void)r, (void)px, (void)fresh;
    *plain = true;
    return NULL;
}
bool sharp_screen_on(void) { return false; }
bool sharp_screen_waits(void) { return false; }
bool sharp_screen_news(void) { return false; }
void sharp_screen_end(void) {}
#endif
