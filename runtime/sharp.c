/* sharp_pixels: every picture of the texture cache, by its content, goes through a small network
 * (sharp_net_mac.m) on a thread of its own and comes back as clean pixels at twice the size. The
 * sheets stay as the game laid them out, so a draw only takes the other sheet. */
#include <pthread.h>
#include <SDL3/SDL.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "patchlist.h"
#include "rt.h"
#include "house_plan.h"
#include "sharp.h"

#ifdef WORLD_FX
#define PAD 16                  /* the network looks this far beside a pixel */
#define FINE_SHARE 0.38f        /* of the finer picture, the rest is the clean one */
#define TONES 26                /* steps of brightness, as drawn by hand */
#define BUCKETS 16384
#define WORKERS 3               /* they share the network, the rest of a picture takes as long */
#define PAGE 4096
#define PAGES 3                 /* 64 MB each, for figures; and as many with a winter page each */
#define CELL 16
#define GRID (PAGE / CELL)
#define FRAME_BYTES (12u << 20) /* new pictures a frame */

typedef struct Pic {
    struct Pic *next, *queue;
    uint64_t hash;
    int species;
    uint32_t *px;               /* the original, until the thread is done with it */
    uint8_t *code;              /* what glows, for each pixel of the original */
    uint32_t *hd, *snow;        /* double size, straight alpha, until they are on the card */
    int page;
    SDL_AtomicInt done, asked;  /* asked for in so many frames: what is always there comes first */
    uint64_t last;
    bool failed;
    struct Pic *base, *next_house;  /* of a picture made for its tiles only: its house */
    bool house, orphan, boxes;      /* boxes: flowers at the windows (village_life) */
    SDL_Rect part;                  /* all of its tiles, with some room */
    uint8_t *moves;                 /* of a house: the pixels that ever changed (flag, wheel, workers), no snow lies there */
    bool loose[SHARP_TILES];        /* the tiles with some */
    bool *sails;                    /* those a windmill's sails pass */
    int grown;                      /* pixels new in moves since it was drawn, the last one when */
    uint64_t grew, born;
    int ax, ay;                     /* where the grain of its snow begins, in pixels: the same spot in every picture of it */
    uint32_t *laid, *drawn;         /* of a house: its picture in snow, for the others of its kind (keep_snow), and without */
    int16_t *reach;                 /* a house: top and lowest row of each column, without who walks by later */
    int16_t *stand;                 /* a house: the lowest row of each column in every picture of it, so no worker's: its shadow's foot */
    bool mate;                      /* learn_moves found the last new house to be the same */
    bool bare;                      /* a windmill whose sails are not known yet: snow would stick to them */
    const uint32_t *back;           /* a windmill: what is behind its sails (roof_of) */
    bool green;                     /* made without snow */
    bool old;                       /* it knew too little of what moves: another one takes its place */
    SharpPic pub;
} Pic;

static struct {
    GpuTex *hd, *snow;
    uint8_t grid[GRID * GRID];  /* what is taken */
} pages[PAGES * 2];

static void mark(const Pic *p, uint8_t used);
static Pic *buckets[BUCKETS];
static uint64_t frame = 1;
static Pic *houses;
static int jobs;                /* pictures on their way for their tiles only */
static Pic *finished;            /* to the card at the start of the next frame, between two batches */
static bool ground_changed;

static SDL_Mutex *lock;
static SDL_Condition *wake;
static Pic *waiting;
static SDL_Mutex *opening;
static SDL_Mutex *busy;         /* held while the network runs */
static bool stopped, stops;
static int state;               /* 0 unknown, 1 on, -1 off */
static SDL_AtomicInt hurry;     /* a view is waited for (sharp_lacking) */
static SDL_AtomicInt snows;     /* winter is near or there (sharp_snow) */

#include "sharp_keep.h"

/* ---- the thread: one picture ---- */

static inline float lum(const float *c) { return 0.3f * c[0] + 0.59f * c[1] + 0.11f * c[2]; }
static inline float clamp1(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

static void blur(float *a, int w, int h, int n, float sigma, bool wrap)
{
    int r = (int)ceilf(sigma * 3);
    float k[64], sum = 0;
    float *t = malloc((size_t)(w > h ? w : h) * n * sizeof *t);
    if (!t)
        fatal("out of memory for a picture");
    for (int i = 0; i <= r; i++)
        sum += (i ? 2 : 1) * (k[i] = expf(-(float)(i * i) / (2 * sigma * sigma)));
    for (int i = 0; i <= r; i++)
        k[i] /= sum;
    for (int pass = 0; pass < 2; pass++) {
        int len = pass ? h : w, lines = pass ? w : h, step = (pass ? w : 1) * n, next = (pass ? 1 : w) * n;
        if (pass && !wrap) {
            /* whole rows at once, the same sums in the same order: the machine adds many of them in one go */
            size_t row = (size_t)w * n;
            float *all = malloc(row * h * sizeof *all);
            if (!all)
                fatal("out of memory for a picture");
            for (int y = 0; y < h; y++) {
                float *restrict s = all + y * row;
                const float *mid = a + y * row;
                for (size_t x = 0; x < row; x++)
                    s[x] = mid[x] * k[0];
                for (int j = 1; j <= r; j++) {
                    const float *lo = a + (size_t)(y - j < 0 ? 0 : y - j) * row, *hi = a + (size_t)(y + j >= h ? h - 1 : y + j) * row;
                    for (size_t x = 0; x < row; x++)
                        s[x] += k[j] * (lo[x] + hi[x]);
                }
            }
            memcpy(a, all, row * h * sizeof *a);
            free(all);
            break;
        }
        for (int l = 0; l < lines; l++) {
            float *p = a + (size_t)l * next;
            if (!pass && !wrap && w > 2 * r) {
                /* the same along a row, where nothing lies beyond its ends */
                float *restrict s = t;
                size_t from = (size_t)r * n, to = (size_t)(w - r) * n;
                for (size_t x = from; x < to; x++)
                    s[x] = p[x] * k[0];
                for (int j = 1; j <= r; j++) {
                    const float *lo = p - j * n, *hi = p + j * n;
                    for (size_t x = from; x < to; x++)
                        s[x] += k[j] * (lo[x] + hi[x]);
                }
            }
            for (int i = 0; i < len; i++) {
                if (!pass && !wrap && w > 2 * r && i == r)
                    i = w - r;
                for (int c = 0; c < n; c++) {
                    float s = p[i * step + c] * k[0];
                    for (int j = 1; j <= r; j++) {
                        int lo = i - j, hi = i + j;
                        if (wrap)
                            lo = (lo + len * 64) % len, hi %= len;
                        else
                            lo = lo < 0 ? 0 : lo, hi = hi >= len ? len - 1 : hi;
                        s += k[j] * (p[lo * step + c] + p[hi * step + c]);
                    }
                    t[i * n + c] = s;
                }
            }
            for (int i = 0; i < len; i++)
                memcpy(p + i * step, t + i * n, (size_t)n * sizeof *t);
        }
    }
    free(t);
}

/* colours of the nearest opaque pixel below transparent ones: no foreign colour at an outline */
static void spread(uint32_t *px, const bool *op, int w, int h)
{
    int *from = malloc((size_t)w * h * sizeof *from);
    if (!from)
        fatal("out of memory for a picture");
#define NEAR(i, j) do { int f_ = from[j]; if (f_ >= 0) { \
        int dx_ = f_ % w - x, dy_ = f_ / w - y, d_ = dx_ * dx_ + dy_ * dy_; \
        if (d_ < best) best = d_, from[i] = f_; } } while (0)
    for (int i = 0; i < w * h; i++)
        from[i] = op[i] ? i : -1;
    for (int pass = 0; pass < 2; pass++)
        for (int n = 0; n < w * h; n++) {
            int i = pass ? w * h - 1 - n : n, x = i % w, y = i / w;
            if (op[i])
                continue;
            int best = 1 << 30;
            NEAR(i, i);
            if (x > 0) NEAR(i, i - 1);
            if (x < w - 1) NEAR(i, i + 1);
            if (y > 0) NEAR(i, i - w);
            if (y < h - 1) NEAR(i, i + w);
        }
#undef NEAR
    for (int i = 0; i < w * h; i++)
        if (!op[i])
            px[i] = from[i] >= 0 ? px[from[i]] : 0;
    free(from);
}

/* the network's picture at s times the original size, sharpened and in steps of brightness */
static float *clean(const _Float16 *net, int side, int w, int h, int s, bool wrap)
{
    int W = w * s, H = h * s, box = 4 / s;
    float *a = malloc((size_t)W * H * 3 * sizeof *a), *b = malloc((size_t)W * H * 3 * sizeof *b);
    if (!a || !b)
        fatal("out of memory for a picture");
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++)
            for (int c = 0; c < 3; c++) {
                const _Float16 *p = net + (size_t)c * side * side + (size_t)(PAD * 4 + y * box) * side + PAD * 4 + x * box;
                float t = 0;
                for (int j = 0; j < box; j++)
                    for (int i = 0; i < box; i++)
                        t += clamp1((float)p[j * side + i]);
                a[(y * W + x) * 3 + c] = t / (float)(box * box);
            }
    memcpy(b, a, (size_t)W * H * 3 * sizeof *a);
    blur(b, W, H, 3, 1.0f, wrap);
    for (int i = 0; i < W * H; i++) {
        float *p = a + i * 3;
        for (int c = 0; c < 3; c++) {
            float d = p[c] - b[i * 3 + c];
            if (fabsf(d) > 2 / 255.f)
                p[c] = clamp1(p[c] + 0.15f * d);
        }
        float l = lum(p), q = roundf(l * TONES) / TONES, k = (q + 4 / 255.f) / (l + 4 / 255.f);
        for (int c = 0; c < 3; c++)
            p[c] = clamp1(p[c] * (0.55f + 0.45f * k));
    }
    free(b);
    return a;
}

static uint32_t pack(const float *c, float a)
{
    return (uint32_t)(clamp1(c[0]) * 255 + 0.5f) | (uint32_t)(clamp1(c[1]) * 255 + 0.5f) << 8 |
           (uint32_t)(clamp1(c[2]) * 255 + 0.5f) << 16 | (uint32_t)(clamp1(a) * 255 + 0.5f) << 24;
}

static void unpack(uint32_t p, float *c)
{
    c[0] = (float)(p & 255) / 255, c[1] = (float)(p >> 8 & 255) / 255, c[2] = (float)(p >> 16 & 255) / 255;
}

/* The network's library is torn down in exit(): nothing may run on it then. Registered after its first
 * use, so that this comes before what the library itself registered. */
static void stop(void)
{
    SDL_LockMutex(busy);
    stopped = true;
    SDL_UnlockMutex(busy);
}

/* The network's memory grows with the tile, so a large picture is made of tiles that overlap by what
 * the network looks beside a pixel. */
#define TILE 288
#define STEP (TILE - 2 * PAD)
static int net_side(int need)
{
    int side = sharp_net_size(need), n = (need - 2 * PAD + STEP - 1) / STEP;
    return side ? side : n <= 4 ? n * STEP + 2 * PAD : 0;
}

static bool run_net(const _Float16 *in, _Float16 *out, int side)
{
    if (side > TILE) {
        _Float16 *a = malloc((size_t)TILE * TILE * 3 * sizeof *a), *b = malloc((size_t)TILE * TILE * 48 * sizeof *b);
        if (!a || !b)
            fatal("out of memory for a picture");
        bool ok = true;
        for (int ty = 0; ok && ty + TILE <= side; ty += STEP)
            for (int tx = 0; ok && tx + TILE <= side; tx += STEP) {
                for (int c = 0; c < 3; c++)
                    for (int y = 0; y < TILE; y++)
                        memcpy(a + (size_t)(c * TILE + y) * TILE, in + (size_t)(c * side + ty + y) * side + tx, TILE * sizeof *a);
                ok = run_net(a, b, TILE);
                for (int c = 0; ok && c < 3; c++)
                    for (int y = PAD * 4; y < (TILE - PAD) * 4; y++)
                        memcpy(out + (size_t)(c * side * 4 + ty * 4 + y) * side * 4 + tx * 4 + PAD * 4,
                               b + (size_t)(c * TILE * 4 + y) * TILE * 4 + PAD * 4, STEP * 4 * sizeof *b);
            }
        free(a), free(b);
        return ok;
    }
    SDL_LockMutex(busy);
    bool ok = !stopped && sharp_net_run(in, out, side);
    if (ok && !stops) {
        stops = true;
        atexit(stop);
    }
    SDL_UnlockMutex(busy);
    return ok;
}

bool sharp_run(const _Float16 *in, _Float16 *out, int side) { return run_net(in, out, side); }

/* what lies between the six-sided pieces of a landscape texture: pink, or a blue that no water has */
static bool filler(uint32_t c)
{
    int r = c & 255, g = c >> 8 & 255, b = c >> 16 & 255;
    return (r > 100 && b > 100 && g * 2 < r && g * 2 < b) || (r < 25 && g > 185 && g < 219 && b > 230);
}

/* Those gaps with a rim of one pixel, which has a little of them in it; they are black or white, too. A single
 * black or white pixel is the texture's own. */
static void find_gaps(const uint32_t *px, bool *op, int w, int h)
{
    bool *gap = malloc((size_t)w * h);
    if (!gap)
        fatal("out of memory for a picture");
    for (int i = 0; i < w * h; i++) {
        int n = 0;
        for (int k = 0; k < 9; k++) {
            int x = i % w + k % 3 - 1, y = i / w + k / 3 - 1;
            n += x < 0 || y < 0 || x >= w || y >= h || !op[y * w + x];
        }
        gap[i] = !op[i] && (n > 4 || filler(px[i] & 0xffffff));
    }
    for (int i = 0; i < w * h; i++) {
        op[i] = true;
        for (int k = 0; k < 9; k++) {
            int x = i % w + k % 3 - 1, y = i / w + k / 3 - 1;
            if (x >= 0 && y >= 0 && x < w && y < h && gap[y * w + x])
                op[i] = false;
        }
    }
    free(gap);
}

static bool draw_big(Pic *p)
{
    int w = p->pub.w, h = p->pub.h, side = net_side((w > h ? w : h) + 2 * PAD);
    if (!side)
        return false;
    bool ground = p->pub.kind == SPRITE_GROUND, whole = true;
    bool *op = malloc((size_t)w * h);
    uint32_t *src = malloc((size_t)w * h * 4);
    _Float16 *in = malloc((size_t)side * side * 3 * sizeof *in);
    _Float16 *out = malloc((size_t)side * side * 48 * sizeof *out);
    if (!op || !src || !in || !out)
        fatal("out of memory for a picture");
    memcpy(src, p->px, (size_t)w * h * 4);
    int marked = 0;
    for (int i = 0; i < w * h; i++) {
        uint32_t c = src[i] & 0xffffff;
        op[i] = ground ? !filler(c) && c != 0xffffff && c != 0 : src[i] >> 24 > 200;
        marked += !op[i];
    }
    /* a few black or white pixels of a landscape texture are its own */
    if (ground && marked * 50 < w * h)
        memset(op, 1, (size_t)w * h);
    else
        whole = false;
    if (ground && !whole)
        find_gaps(src, op, w, h);
    if (!whole)
        spread(src, op, w, h);
    for (int y = 0; y < side; y++)
        for (int x = 0; x < side; x++) {
            int sx = x - PAD, sy = y - PAD;
            if (ground && whole)
                sx = (sx + w * 4) % w, sy = (sy + h * 4) % h;
            else
                sx = sx < 0 ? 0 : sx >= w ? w - 1 : sx, sy = sy < 0 ? 0 : sy >= h ? h - 1 : sy;
            float c[3];
            unpack(src[sy * w + sx], c);
            for (int k = 0; k < 3; k++)
                in[(size_t)k * side * side + (size_t)y * side + x] = (_Float16)c[k];
        }
    bool ok = run_net(in, out, side);
    free(in);
    if (ok) {
        int W = w * 2, H = h * 2;
        float *one = clean(out, side * 4, w, h, 1, ground && whole), *two = clean(out, side * 4, w, h, 2, ground && whole);
        float *edge = NULL;
        p->hd = malloc((size_t)W * H * 4);
        if (!p->hd)
            fatal("out of memory for a picture");
        if (!ground) {
            /* the finer outline: the opaque pixels enlarged and rounded */
            edge = malloc((size_t)W * H * sizeof *edge);
            if (!edge)
                fatal("out of memory for a picture");
            for (int y = 0; y < H; y++)
                for (int x = 0; x < W; x++) {
                    float fx = ((float)x + 0.5f) / 2 - 0.5f, fy = ((float)y + 0.5f) / 2 - 0.5f;
                    int ix = (int)floorf(fx), iy = (int)floorf(fy);
                    float t = 0;
                    for (int j = 0; j < 2; j++)
                        for (int i = 0; i < 2; i++) {
                            int xx = ix + i < 0 ? 0 : ix + i >= w ? w - 1 : ix + i;
                            int yy = iy + j < 0 ? 0 : iy + j >= h ? h - 1 : iy + j;
                            t += op[yy * w + xx] * (i ? fx - (float)ix : 1 - fx + (float)ix) *
                                 (j ? fy - (float)iy : 1 - fy + (float)iy);
                        }
                    edge[y * W + x] = t;
                }
            blur(edge, W, H, 1, 0.7f, false);
        }
        for (int y = 0; y < H; y++)
            for (int x = 0; x < W; x++) {
                int i = (y / 2) * w + x / 2, j = y * W + x;
                float a1 = 1, a2 = 1, c[3];
                if (!ground) {
                    float shade = (float)(p->px[i] >> 24) / 255;
                    a1 = op[i] ? 1 : shade;
                    a2 = edge[j] > 0.5f ? 1 : op[i] ? 0 : shade;
                }
                float a = (1 - FINE_SHARE) * a1 + FINE_SHARE * a2;
                /* below the outline only the shadow, which is black */
                float k1 = ground || op[i] ? (1 - FINE_SHARE) : 0;
                float k2 = ground || edge[j] > 0.5f ? FINE_SHARE : 0;
                for (int k = 0; k < 3; k++)
                    c[k] = a > 0 ? (one[i * 3 + k] * k1 + two[j * 3 + k] * k2) / a : 0;
                p->hd[j] = pack(c, a);
            }
        if (ground) {
            /* calmer ground, so that what stands on it shows; the pixels stay hard */
            float *low = malloc((size_t)W * H * 3 * sizeof *low);
            if (!low)
                fatal("out of memory for a picture");
            for (int i = 0; i < W * H; i++)
                unpack(p->hd[i], low + i * 3);
            blur(low, W, H, 3, 10, whole);
            for (int i = 0; i < W * H; i++) {
                float c[3];
                unpack(p->hd[i], c);
                for (int k = 0; k < 3; k++)
                    c[k] = low[i * 3 + k] + (c[k] - low[i * 3 + k]) * 0.6f;
                p->hd[i] = pack(c, 1);
            }
            free(low);
        }
        free(edge);
        free(one);
        free(two);
    }
    free(op);
    free(src);
    free(out);
    return ok;
}

#define FISHERHUT 6             /* the houses with something that moves in front of the roof: a net, sails */
#define WINDMILL 9
#include "sharp_season.h"

/* The network drives light and dark spots apart: closer together again, or everything looks overdrawn. Leaves and rock
 * are nothing but such spots and need it most; their brightest are held down too, or they glare beside the calm ground. */
static void calm(Pic *p)
{
    int kind = p->pub.kind, W = p->pub.w * 2, H = p->pub.h * 2;
    float *low = malloc((size_t)W * H * 4 * sizeof *low), keep = kind == SPRITE_STONE ? 0.62f : kind == SPRITE_TREE ? 0.72f : 0.80f, top = kind == SPRITE_STONE ? 0.50f : kind == SPRITE_TREE ? 0.60f : 0.80f;
    if (!low)
        fatal("out of memory for a picture");
    for (int i = 0; i < W * H; i++) {
        float c[3], in = opaque(p->hd[i]) ? 1 : 0;
        unpack(p->hd[i], c);
        for (int k = 0; k < 3; k++)
            low[i * 4 + k] = c[k] * in;
        low[i * 4 + 3] = in;
    }
    blur(low, W, H, 4, 5, false);
    for (int i = 0; i < W * H; i++) {
        float c[3], l, held;
        if (!opaque(p->hd[i]))
            continue;
        unpack(p->hd[i], c);
        for (int k = 0; k < 3; k++) {
            float m = low[i * 4 + k] / low[i * 4 + 3];
            c[k] = m + (c[k] - m) * keep;
        }
        l = lum(c), held = l > top ? top + (l - top) * 0.45f : l;
        for (int k = 0; k < 3; k++)
            c[k] = clamp1(c[k] * held / fmaxf(l, 0.01f));
        p->hd[i] = pack(c, 1);
    }
    free(low);
}

/* only the part goes through the network; the rest is there for the snow, which looks at the whole roof */
static bool draw_part(Pic *p)
{
    int w = p->pub.w, h = p->pub.h, W = w * 2;
    SDL_Rect r = p->part;
    Pic q = {.pub = {.w = r.w, .h = r.h, .kind = p->pub.kind}, .px = malloc((size_t)r.w * r.h * 4)};
    p->hd = malloc((size_t)W * h * 8);
    if (!q.px || !p->hd)
        fatal("out of memory for a picture");
    for (int y = 0; y < r.h; y++)
        memcpy(q.px + (size_t)y * r.w, p->px + (size_t)(r.y + y) * w + r.x, (size_t)r.w * 4);
    bool ok = draw_big(&q);
    if (ok)
        calm(&q);       /* its blur reaches less far than the room around the tiles */
    for (int i = 0; ok && i < W * h * 2; i++)
        p->hd[i] = p->px[i / W / 2 * w + i % W / 2];
    for (int y = 0; ok && y < r.h * 2; y++)
        memcpy(p->hd + (size_t)(r.y * 2 + y) * W + r.x * 2, q.hd + (size_t)y * r.w * 2, (size_t)r.w * 8);
    if (!ok)
        free(p->hd), p->hd = NULL;
    free(q.px), free(q.hd);
    return ok;
}

/* Those without a bed carry a white cloth with a sign in crimson: paper white and signal red are nowhere else in this
 * world, so it becomes old linen and faded paint. Told by the game's own picture: the network turns white bluish, and
 * bluish white is what Trojans wear. */
static void old_cloth(const Pic *p, uint32_t *big)
{
    static const float linen[3] = {0.80f, 0.71f, 0.53f}, paint[3] = {0.60f, 0.20f, 0.14f};
    int W = p->pub.w * 2, H = p->pub.h * 2;
    float *m = malloc((size_t)W * H * 3 * sizeof *m), c[3];
    if (!m)
        fatal("out of memory for a picture");
    for (int i = 0; i < W * H; i++) {
        uint32_t own = p->px[i / W / 2 * p->pub.w + i % W / 2];
        unpack(own, c);
        float least = fminf(c[0], fminf(c[1], c[2])), most = fmaxf(c[0], fmaxf(c[1], c[2])), in = opaque(own) ? 1 : 0;
        float red = clamp1((c[0] - c[1] - 0.12f) / 0.15f) * clamp1((c[2] - c[1] + 0.02f) / 0.04f) * clamp1((c[0] - 0.45f) / 0.15f);
        m[i * 3 + 1] = red * in;
        m[i * 3] = in * (1 - red) * clamp1((least - 0.40f) / 0.15f) * clamp1((0.24f - (most - least)) / 0.08f) * clamp1((c[0] - c[2] + 0.02f) / 0.02f);
        m[i * 3 + 2] = in;
    }
    blur(m, W, H, 3, 0.8f, false);
    for (int i = 0; i < W * H; i++) {
        if (!opaque(big[i]) || m[i * 3 + 2] <= 0)
            continue;
        unpack(big[i], c);
        float white = m[i * 3] / m[i * 3 + 2], red = m[i * 3 + 1] / m[i * 3 + 2], most = fmaxf(c[0], fmaxf(c[1], c[2]));
        for (int k = 0; k < 3; k++)
            c[k] += (linen[k] * most - c[k]) * white + (paint[k] * (0.4f + 0.6f * most) - c[k]) * red;
        big[i] = pack(c, 1);
    }
    free(m);
}

/* The game's figures are smooth clay with hardly a line in them, and the network makes them smoother still. They get a
 * dark rim, light from the upper left by their outline and on every part of its own, more of the faint folds they have,
 * and lines where one part meets another, as houses have them. Nothing here is a pattern: it would crawl as they walk. */
static void figure(Pic *p)
{
    int W = p->pub.w * 2, H = p->pub.h * 2;
    float *low = malloc((size_t)W * H * 4 * sizeof *low), *wide = malloc((size_t)W * H * 4 * sizeof *wide), *body = malloc((size_t)W * H * sizeof *body);
    uint32_t *old = malloc((size_t)W * H * 4);
    if (!low || !wide || !body || !old)
        fatal("out of memory for a picture");
    memcpy(old, p->hd, (size_t)W * H * 4);
    if (p->pub.kind == SPRITE_SETTLER && p->species == PROTEST)
        old_cloth(p, old);
    for (int i = 0; i < W * H; i++) {
        float c[3], in = opaque(old[i]) ? 1 : 0;
        unpack(old[i], c);
        for (int k = 0; k < 3; k++)
            low[i * 4 + k] = c[k] * in;
        low[i * 4 + 3] = body[i] = in;
    }
    memcpy(wide, low, (size_t)W * H * 4 * sizeof *wide);
    blur(low, W, H, 4, 1.6f, false);
    blur(wide, W, H, 4, 5, false);
    blur(body, W, H, 1, 3, false);
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            int i = y * W + x, l = x ? i - 1 : i, r = x < W - 1 ? i + 1 : i, u = y ? i - W : i, d = y < H - 1 ? i + W : i;
            float c[3], a[3], b[3], own[3], part_x = 0, part_y = 0, side = 0;
            if (!opaque(old[i]))
                continue;
            unpack(old[i], own), unpack(old[r], a), unpack(old[d], b);
            bool rim = l == i || r == i || u == i || d == i || !opaque(old[l]) || !opaque(old[r]) || !opaque(old[u]) || !opaque(old[d]);
            float lit = 1 + SDL_clamp(2.6f * (0.375f * (body[r] - body[l]) + 0.475f * (body[d] - body[u])), -0.34f, 0.30f);
            /* each part is round of its own: where most of it lies to the lower right, this is its lit side */
            float mass = 0, dx = 0, dy = 0;
            for (int Y = SDL_max(y - 12, 0); Y <= SDL_min(y + 12, H - 1); Y += 3)
                for (int X = SDL_max(x - 12, 0); X <= SDL_min(x + 12, W - 1); X += 3) {
                    const float *q = &low[(Y * W + X) * 4], *o = &low[i * 4];
                    if (!opaque(old[Y * W + X]) || (X - x) * (X - x) + (Y - y) * (Y - y) > 150)
                        continue;
                    float far = 0;
                    for (int k = 0; k < 3; k++)
                        far += fabsf(q[k] / q[3] - o[k] / o[3]);
                    float same = clamp1(1.5f - far * 5);
                    mass += same, dx += same * (float)(X - x), dy += same * (float)(Y - y);
                }
            side = SDL_clamp((0.45f * dx + 0.70f * dy) / fmaxf(mass, 1) / 4.2f, -1, 1);
            float fold = 0, tone = 0;
            for (int k = 0; k < 3; k++) {
                float m = low[i * 4 + k] / low[i * 4 + 3], g = wide[i * 4 + k] / wide[i * 4 + 3];
                c[k] = m + (own[k] - m) * 1.7f;
                fold += m - g, tone += g;
                part_x += fabsf(a[k] - own[k]), part_y += fabsf(b[k] - own[k]);
            }
            lit *= 1 + SDL_clamp(0.7f * fold / fmaxf(tone, 0.2f), -0.18f, 0.18f) + side * (0.38f + 0.34f * clamp1(1 - tone * 0.8f));
            float bright = lum(c) * lit;
            lit *= bright > 0.70f ? (0.70f + (bright - 0.70f) * 0.35f) / bright : 1;       /* skin and steel stay below white */
            float line = rim ? 0.40f : 1 - 0.42f * clamp1((fmaxf(part_x, part_y) - 0.28f) / 0.4f);
            for (int k = 0; k < 3; k++)
                c[k] = clamp1(c[k] * lit * line);
            p->hd[i] = pack(c, 1);
        }
    free(low), free(wide), free(body), free(old);
}

static uint64_t hash_of(const uint32_t *px, int stride, int w, int h, uint64_t v);

/* the network's picture, from the file if it was made before */
static bool draw_kept(Pic *p)
{
    int w = p->pub.w, h = p->pub.h;
    uint32_t raw = (uint32_t)(w * h * 16);
    uint64_t key = hash_of(p->px, w, w, h, 0x9e3779b97f4a7c15u ^ (uint64_t)w << 40 ^ (uint64_t)h << 20 ^ (p->pub.kind == SPRITE_GROUND) * 3);
    key += !key;
    if (!(p->hd = malloc(raw)))
        fatal("out of memory for a picture");
    if (kept_read(key, p->hd, raw))
        return true;
    free(p->hd), p->hd = NULL;
    if (!draw_big(p))
        return false;
    kept_write(key, p->hd, raw);
    return true;
}

/* a ground is asked for only when it is drawn anew, and that is seldom while the view rests */
static SDL_AtomicInt ground_done;

static int SDLCALL work(void *arg)
{
    (void)arg;
    static bool opened;
    SDL_LockMutex(opening);
    if (!opened)
        opened = true, kept_open();
    SDL_UnlockMutex(opening);
    for (;;) {
        /* on the small cores, if there are any, as the game needs a fast one: but not while a view is waited for */
        pthread_set_qos_class_self_np(SDL_GetAtomicInt(&hurry) ? QOS_CLASS_USER_INITIATED : QOS_CLASS_UTILITY, 0);
        SDL_LockMutex(lock);
        while (!waiting)
            SDL_WaitCondition(wake, lock);
        Pic **best = &waiting;
        int most = -1;
        for (Pic **at = &waiting; *at; at = &(*at)->queue) {
            /* houses and trees before the many figures: they show the season. A house's tiles are not asked
             * for again: as if for a second already. The few grounds ask seldom and lie under everything. */
            int n = (*at)->pub.kind == SPRITE_GROUND ? 960 : (*at)->part.w ? 240 : SDL_GetAtomicInt(&(*at)->asked) * ((*at)->pub.w * (*at)->pub.h > 48 * 48 ? 4 : 1) + ((*at)->pub.kind == SPRITE_BUILDING ? 480 : (*at)->pub.kind == SPRITE_TREE || (*at)->pub.kind == SPRITE_PLANT ? 300 : 0);
            if (n >= most)      /* the oldest of equals, so that none waits for good */
                most = n, best = at;
        }
        Pic *p = *best;
        *best = p->queue;
        SDL_UnlockMutex(lock);
        if (p->pub.kind == SPRITE_BUILDING && smoke_picture(p)) {
            SDL_SetAtomicInt(&p->done, 1);
            continue;
        }
        find_lights(p);
        bool drawn = p->part.w ? draw_part(p) : draw_kept(p);
        if (drawn) {
            if (!p->part.w)
                calm(p);
            if (p->pub.kind == SPRITE_SETTLER || p->pub.kind == SPRITE_ANIMAL)
                figure(p);
            sulfur_sign(p);
            if (p->pub.kind == SPRITE_PILE && p->species >= FRAMEWORK && p->species < EFFECT)
                shaded_timber(p);
            winter_picture(p);
        }
        bool ground = p->pub.kind == SPRITE_GROUND;     /* once it is done the game may free it */
        SDL_SetAtomicInt(&p->done, 1);
        if (ground)
            SDL_SetAtomicInt(&ground_done, 1);
    }
    return 0;
}

/* ---- the game's thread ---- */

static bool sharp_on(void)
{
    if (!state) {
        state = sharp_net_open() ? 1 : -1;
        if (state > 0) {
            lock = SDL_CreateMutex();
            busy = SDL_CreateMutex();
            opening = SDL_CreateMutex();
            wake = SDL_CreateCondition();
            for (int i = 0; i < WORKERS; i++) {
                SDL_Thread *t = SDL_CreateThread(work, "sharp pixels", NULL);
                if (t)
                    SDL_DetachThread(t);
                else if (!i)
                    state = -1;
            }
        }
        if (state < 0)
            rt_log("sharp_pixels: not on this machine");
    }
    return state > 0 && patch_on(P_SHARP_PIXELS);
}

bool sharp_ready(void) { return sharp_on(); }

static int lacks;

int sharp_lacking(bool many)
{
    SDL_SetAtomicInt(&hurry, many);
    return state > 0 ? lacks : 0;
}

static void no_house(Pic *p)
{
    /* the shadow of its kind is the next one's now */
    Pic *heir = NULL;
    int off = 0;
    for (Pic *b = houses; b; b = b->next_house)
        if (b->pub.shade == &p->pub) {
            if (!heir)
                heir = b, off = b->pub.shade_off;
            b->pub.shade = b == heir ? NULL : &heir->pub, b->pub.shade_off -= off;
        }
    for (Pic **at = &houses; *at; at = &(*at)->next_house)
        if (*at == p) {
            *at = p->next_house;
            break;
        }
    p->house = false;
}

static void forget(Pic *p)
{
    for (Pic **at = &buckets[p->hash % BUCKETS]; *at; at = &(*at)->next)
        if (*at == p) {
            *at = p->next;
            break;
        }
    if (p->house)
        no_house(p);
    if (p->pub.hd && p->pub.kind != SPRITE_GROUND)
        mark(p, 0);
    jobs -= p->base || p->orphan;
    free(p->px), free(p->hd), free(p->snow), free(p->code), free(p->moves), free(p->reach), free(p->stand), free(p->sails), free(p->laid), free(p->drawn), free((void *)p->pub.bottom);
    free(p);
}

/* Workers, goods and flags are part of a house's picture, so a house at work never looks the same for
 * long. One picture of it is kept whole (houses, with px to compare with); of the others only the tiles
 * that differ, on a page of their own that is written around and around. */
#define TILE_SIDE 32
#define TILES_WIDE (PAGE / 2 / TILE_SIDE)
#define TILES_HIGH 128
#define TILES (TILES_WIDE * TILES_HIGH)
#define ROUGH_TILES 3072        /* the first places: what is seen once must not push out what comes again */
#define JOBS 48                 /* pictures of houses at work waiting at the same time */
typedef struct Tile {
    struct Tile *next;
    uint64_t key, wanted;       /* the frame it was drawn in last */
    uint64_t ordered;           /* the frame its sharp picture was asked for in, or 0 */
    int slot;                   /* -1 until it is there */
    uint64_t born;              /* when it was first seen, in ms */
    int frames;                 /* it was drawn in */
    bool often;                 /* it came back */
    bool green;                 /* made without snow, as winter was far */
    int w, h;
    bool rough;                 /* what moves in it is the game's own still */
    struct Tile *made;          /* rough ones on their way to the card */
    uint32_t *px;               /* their pixels, without snow and with */
} Tile;
static Tile *tiles[BUCKETS], *in_slot[TILES];
static GpuTex *tiles_hd, *tiles_snow;
static int next_slot[2] = {ROUGH_TILES, 0};
static Tile *made;
static uint64_t written, slot_written[TILES];   /* the tiles that came so far; the last one in each place */

static bool tile_ready(const Tile *t) { return t->slot >= 0 && !t->rough && !(t->green && SDL_GetAtomicInt(&snows)); }

void sharp_snow(bool near)
{
    SDL_SetAtomicInt(&snows, near);
}

/* Someone who walks past a house, and the smoke of a forge, look different in every tick, and each look would cost a
 * sharp picture that comes too late: three cores were busy with those for as long as a village was in view. Such
 * looks get so many a second, more of them if they came back; what stays is always made. */
typedef struct { float a_second, most, left; uint64_t at; } Firsts;

static bool may_first(Firsts *f)
{
    uint64_t now = SDL_GetTicks();
    f->left = SDL_min(f->most, f->left + (float)(now - f->at) * f->a_second / 1000), f->at = now;
    if (f->left < 1)
        return false;
    f->left--;
    return true;
}

static Tile *tile_of(uint64_t key)
{
    Tile *t = tiles[key % BUCKETS];
    while (t && t->key != key)
        t = t->next;
    return t;
}

static void drop_tile(Tile *t)
{
    for (Tile **at = &tiles[t->key % BUCKETS]; *at; at = &(*at)->next)
        if (*at == t) {
            *at = t->next;
            break;
        }
    free(t);
}

/* round and round, but past what was in view a moment ago */
static void take_slot(Tile *t, bool rough)
{
    int from = rough ? 0 : ROUGH_TILES, n = rough ? ROUGH_TILES : TILES - ROUGH_TILES, at = next_slot[rough];
    for (int k = 0; k < n / 2 && in_slot[at] && in_slot[at]->wanted + 60 > frame; k++)
        at = from + (at - from + 1) % n;
    next_slot[rough] = from + (at - from + 1) % n;
    if (t->slot >= 0)
        in_slot[t->slot] = NULL;
    t->slot = at;
    slot_written[at] = ++written;
    if (in_slot[at])
        drop_tile(in_slot[at]);
    in_slot[t->slot] = t;
}

static void tiles_page(void)
{
    if (!tiles_hd)
        tiles_hd = gpu_tex_new(TILES_WIDE * TILE_SIDE * 2, TILES_HIGH * TILE_SIDE * 2), tiles_snow = gpu_tex_new(TILES_WIDE * TILE_SIDE * 2, TILES_HIGH * TILE_SIDE * 2);
}

/* whether snow lies within two pixels of this one in the finished picture */
static bool snowy_near(const Pic *b, int x, int y)
{
    int w = b->pub.w;
    for (int j = SDL_max(y - 2, 0); j <= SDL_min(y + 2, b->pub.h - 1); j += 2)
        for (int i = SDL_max(x - 2, 0); i <= SDL_min(x + 2, w - 1); i += 2)
            if (b->laid[(size_t)j * w * 4 + i * 2] != b->drawn[(size_t)j * w * 4 + i * 2])
                return true;
    return false;
}

/* every picture of every frame passes here: four lanes of two pixels */
static uint64_t hash_of(const uint32_t *px, int stride, int w, int h, uint64_t v)
{
    uint64_t k[4] = {v, v ^ 0x243f6a8885a308d3u, v ^ 0x13198a2e03707344u, v ^ 0xa4093822299f31d0u};
    for (int y = 0; y < h; y++) {
        const uint32_t *row = px + (size_t)y * stride;
        int x = 0;
        for (; x + 8 <= w; x += 8) {
            uint64_t a[4];
            memcpy(a, row + x, sizeof a);
            for (int i = 0; i < 4; i++)
                k[i] = (k[i] ^ a[i]) * 0x9e3779b97f4a7c15u, k[i] ^= k[i] >> 29;
        }
        for (; x < w; x++)
            k[x & 3] = (k[x & 3] ^ row[x]) * 0x9e3779b97f4a7c15u, k[x & 3] ^= k[x & 3] >> 29;
    }
    for (int i = 0; i < 4; i++)
        v = (v ^ k[i]) * 0x9e3779b97f4a7c15u, v ^= v >> 29;
    return v;
}

/* What is behind a windmill's sails: the game's picture of the mill without them, for each people (sharp_mill), and the
 * same laid under each size of picture that comes, which may have a flag at its top. Kept for good: a picture may be
 * made with it at any time. */
static struct { int w, h; float x, y, shape; uint32_t *px; } mills[4];
static struct { int w, h; float shape; uint32_t *back; } roofs[12];

bool sharp_mill(const uint16_t *argb4, int w, int h, float x, float y, float shape)
{
    size_t m = 0;
    while (m < SDL_arraysize(mills) && mills[m].px && mills[m].shape != shape)
        m++;
    if (m == SDL_arraysize(mills) || mills[m].px)
        return false;
    if (!argb4 || !(mills[m].px = malloc((size_t)w * h * 4)))
        return true;
    mills[m].w = w, mills[m].h = h, mills[m].x = x, mills[m].y = y, mills[m].shape = shape;
    for (int i = 0; i < w * h; i++) {
        uint32_t c = argb4[i];
        mills[m].px[i] = c >> 12 < 15 ? 0 : (c >> 8 & 15) * 17 | (c >> 4 & 15) * 17 << 8 | (c & 15) * 17 << 16 | 0xff000000u;
    }
    return false;
}

static const uint32_t *roof_of(const uint32_t *px, int stride, int w, int h, const float *sails)
{
    size_t r = 0, m = 0;
    while (r < SDL_arraysize(roofs) && roofs[r].back && (roofs[r].w != w || roofs[r].h != h || roofs[r].shape != sails[2]))
        r++;
    if (r == SDL_arraysize(roofs) || roofs[r].back)
        return r < SDL_arraysize(roofs) ? roofs[r].back : NULL;
    while (m < SDL_arraysize(mills) && (!mills[m].px || mills[m].shape != sails[2]))
        m++;
    if (m == SDL_arraysize(mills) || !(roofs[r].back = calloc((size_t)w * h, 4)))
        return NULL;
    roofs[r].w = w, roofs[r].h = h, roofs[r].shape = sails[2];
    /* the picture lost a rim on its way, for all peoples 2 pixels so far: where most is the same */
    int x0 = 0, y0 = 0, most = -1;
    for (int k = 0; k < 81; k++) {
        int i = (int)lroundf(sails[0] - mills[m].x) + k % 9 - 4, j = (int)lroundf(sails[1] - mills[m].y) + k / 9 - 4, same = 0;
        for (int y = SDL_max(j, 0); y < h && y - j < mills[m].h; y += 2)
            for (int x = SDL_max(i, 0); x < w && x - i < mills[m].w; x++) {
                uint32_t c = mills[m].px[(y - j) * mills[m].w + x - i];
                same += c && c == px[(size_t)y * stride + x];
            }
        if (same > most)
            most = same, x0 = i, y0 = j;
    }
    for (int y = SDL_max(y0, 0); y < h && y - y0 < mills[m].h; y++)
        for (int x = SDL_max(x0, 0); x < w && x - x0 < mills[m].w; x++)
            roofs[r].back[y * w + x] = mills[m].px[(y - y0) * mills[m].w + x - x0];
    return roofs[r].back;
}

/* A tile not seen before is the house's with the game's own pixels where those differ, until the sharp one
 * is there: a house that waited for all of its tiles would stand still for seconds. */
static void make_rough(Tile *t, const Pic *b, const uint32_t *px, int stride, int x, int y, int tw, int th)
{
    int w = b->pub.w;
    if (!b->drawn || !(t->px = malloc((size_t)tw * th * 32)))
        return;
    for (int k = 0; k < 2; k++) {
        const uint32_t *from = k && b->laid ? b->laid : b->drawn;
        uint32_t *to = t->px + (size_t)k * tw * th * 4;
        for (int j = 0; j < th * 2; j++)
            for (int i = 0; i < tw * 2; i++) {
                int bx = x + i / 2, by = y + j / 2;
                const uint32_t *at = px + (size_t)(j / 2) * stride + i / 2;
                uint32_t own = *at;
                /* the roof a net or a sail has just left has its snow, too */
                bool same = own == b->px[by * w + bx] || (k && b->laid && (b->species == WINDMILL || b->species == FISHERHUT) &&
                    bx > 0 && by > 0 && bx < w - 1 && by < b->pub.h - 1 && (b->back ? own == b->back[by * w + bx] : roof_there(at, stride, b->species)) && snowy_near(b, bx, by));
                to[j * tw * 2 + i] = same ? from[(size_t)(y * 2 + j) * w * 2 + x * 2 + i] : own;
            }
    }
    t->made = made, made = t;
}

static void put_rough(void)
{
    while (made) {
        Tile *t = made;
        made = t->made;
        if (t->slot < 0) {
            tiles_page();
            take_slot(t, true);
            t->rough = true;
            for (int k = 0; k < 2; k++)
                gpu_tex_upload(k ? tiles_snow : tiles_hd, t->px + (size_t)k * t->w * t->h * 4, t->slot % TILES_WIDE * TILE_SIDE * 2, t->slot / TILES_WIDE * TILE_SIDE * 2, t->w * 2, t->h * 2);
        }
        free(t->px);
        t->px = NULL;
    }
}

static bool tile_differs(const uint32_t *a, int wa, const uint32_t *b, int wb, int w, int h)
{
    for (int y = 0; y < h; y++)
        if (memcmp(a + (size_t)y * wa, b + (size_t)y * wb, (size_t)w * 4))
            return true;
    return false;
}

static uint64_t tile_key(const Pic *b, int n, const uint32_t *px, int stride, int w, int h)
{
    uint64_t v = b->hash ^ (uint64_t)(n + 1) * 0xd6e8feb86659fd93u ^ (uint64_t)(b->back != NULL) << 61;
    /* two pixels a step in four chains, which the processor works on side by side */
    uint64_t c[4] = {v, v + 1, v + 2, v + 3}, two;
    for (int y = 0; y < h; y++) {
        const uint32_t *row = px + (size_t)y * stride;
        int x = 0;
        for (; x + 8 <= w; x += 8)
            for (int k = 0; k < 4; k++)
                memcpy(&two, row + x + 2 * k, 8), c[k] = (c[k] ^ two) * 0x9e3779b97f4a7c15u, c[k] ^= c[k] >> 29;
        for (; x < w; x++)
            c[0] = (c[0] ^ row[x]) * 0x9e3779b97f4a7c15u, c[0] ^= c[0] >> 29;
    }
    for (int k = 0; k < 4; k++)
        v = (v ^ c[k]) * 0x9e3779b97f4a7c15u, v ^= v >> 29;
    return v;
}

/* what differs of a picture from its house: a bit for each tile, or -1 for more than half */
static int differing(const Pic *b, const uint32_t *px, int stride, uint8_t *diff)
{
    int w = b->pub.w, h = b->pub.h, cols = (w + TILE_SIDE - 1) / TILE_SIDE, rows = (h + TILE_SIDE - 1) / TILE_SIDE, n = 0;
    for (int i = 0; i < cols * rows; i++) {
        int x = i % cols * TILE_SIDE, y = i / cols * TILE_SIDE;
        diff[i] = tile_differs(px + (size_t)y * stride + x, stride, b->px + (size_t)y * w + x, w, SDL_min(TILE_SIDE, w - x), SDL_min(TILE_SIDE, h - y));
        n += diff[i] && !(b->sails && b->sails[i]);
        if (n * 2 > cols * rows)
            return -1;
    }
    return n;
}

static Pic *house_of(const uint32_t *px, int stride, int w, int h, int species, uint8_t *diff)
{
    int cells = ((w + TILE_SIDE - 1) / TILE_SIDE) * ((h + TILE_SIDE - 1) / TILE_SIDE);
    for (Pic *b = cells <= SHARP_TILES ? houses : NULL; b; b = b->next_house)
        if (!b->old && b->species == species && b->boxes == patch_on(P_VILLAGE) && b->pub.w == w && b->pub.h == h && differing(b, px, stride, diff) >= 0)
            return b;
    return NULL;
}

/* how much of a house, in a sample of its pixels, is the same as in another of its kind, 0 for less than two
 * thirds; off: how many columns further left it stands there */
static int shared(const Pic *p, const Pic *b, int *off)
{
    int w = p->pub.w, bw = b->pub.w, most = 0;
    *off = 0;
    if (b == p || b->species != p->species || b->boxes != p->boxes)
        return 0;
    for (int k = 0; k < (bw == w ? 1 : 2); k++) {
        int dx = k ? w - bw : 0, same = 0, all = 0;
        for (int y = 0; y < SDL_min(p->pub.h, b->pub.h); y += 3)
            for (int x = SDL_max(dx, 0); x < SDL_min(w, bw + dx); x += 3) {
                uint32_t c = p->px[y * w + x];
                all += c >> 24 > 250, same += c >> 24 > 250 && c == b->px[y * bw + x - dx];
            }
        if (same * 3 > all * 2 && same > most)
            most = same, *off = dx;
    }
    return most;
}

/* Where the game's pixels are the same the snow is, too: laid anew it would jump at every worker who steps
 * out. Not where something was seen moving that the other one did not know of. */
static void keep_snow(Pic *p, const Pic *b, int off)
{
    int w = p->pub.w, bw = b->pub.w, h = SDL_min(p->pub.h, b->pub.h);
    if (!p->snow || !b->laid)
        return;
    for (int y = 1; y < h - 1; y++)
        for (int x = SDL_max(off, 0) + 1; x < SDL_min(w, bw + off) - 1; x++) {
            const uint32_t *a = p->px + (size_t)y * w + x, *c = b->px + (size_t)y * bw + x - off;
            if (a[0] != c[0] || a[-1] != c[-1] || a[1] != c[1] || a[-w] != c[-bw] || a[w] != c[bw] || (b->old && b->moves && b->moves[y * bw + x - off]) ||
                (!p->base && p->moves && p->moves[y * w + x]))
                continue;
            for (int j = 0; j < 2; j++)
                memcpy(p->snow + (size_t)(y * 2 + j) * w * 2 + x * 2, b->laid + (size_t)(y * 2 + j) * bw * 2 + (x - off) * 2, 8);
        }
}

/* the tiles of a finished picture that are not there yet */
static size_t put_tiles(Pic *p)
{
    Pic *b = p->base;
    static uint32_t part[TILE_SIDE * TILE_SIDE * 4];
    uint8_t diff[SHARP_TILES];
    int w = p->pub.w, h = p->pub.h, cols = (w + TILE_SIDE - 1) / TILE_SIDE, rows = (h + TILE_SIDE - 1) / TILE_SIDE;
    size_t sent = 0;
    if (!p->hd || differing(b, p->px, w, diff) < 0)
        return 0;
    tiles_page();
    keep_snow(p, b, 0);
    /* who walks by has none on him */
    for (int i = 0; p->snow && i < w * h; i++)
        if (p->px[i] != b->px[i] && !behind(p, i))
            for (int j = 0; j < 2; j++) {
                size_t at = (size_t)(i / w * 2 + j) * w * 2 + (size_t)(i % w) * 2;
                memcpy(p->snow + at, p->hd + at, 8);
            }
    for (int i = 0; i < cols * rows; i++) {
        if (!diff[i] && !b->loose[i])
            continue;
        int x = i % cols * TILE_SIDE, y = i / cols * TILE_SIDE, tw = SDL_min(TILE_SIDE, w - x), th = SDL_min(TILE_SIDE, h - y);
        Tile *t = tile_of(tile_key(b, i, p->px + (size_t)y * w + x, w, tw, th));
        if (!t || tile_ready(t) || x + tw > p->part.x + p->part.w || y + th > p->part.y + p->part.h || x < p->part.x || y < p->part.y)
            continue;
        if (t->slot < 0 || t->rough)
            take_slot(t, false);
        t->rough = false, t->green = p->green;
        for (int k = 0; k < 2; k++) {
            const uint32_t *from = k && p->snow ? p->snow : p->hd;
            for (int j = 0; j < th * 2; j++)
                memcpy(part + (size_t)j * tw * 2, from + (size_t)(y * 2 + j) * w * 2 + x * 2, (size_t)tw * 8);
            gpu_tex_upload(k ? tiles_snow : tiles_hd, part, t->slot % TILES_WIDE * TILE_SIDE * 2, t->slot / TILES_WIDE * TILE_SIDE * 2, tw * 2, th * 2);
        }
        sent += (size_t)tw * th * 32;
    }
    return sent;
}

/* pictures on their way for a house's tiles outlive the house */
static void evict(Pic *old)
{
    for (Pic *p = buckets[0]; p; p = p->next)
        if (p->base == old)
            p->base = NULL, p->orphan = true;
    forget(old);
}

static int by_age(const void *a, const void *b)
{
    uint64_t x = (*(Pic *const *)a)->last, y = (*(Pic *const *)b)->last;
    return (x > y) - (x < y);
}

/* the quarter that was out of view longest makes room, but nothing the last two frames showed */
static bool make_room(int group)
{
    static Pic **all;
    static int cap;
    int n = 0, gone = 0;
    for (int b = 0; b < BUCKETS; b++)
        for (Pic *p = buckets[b]; p; p = p->next)
            if (p->pub.hd && p->pub.kind != SPRITE_GROUND && p->page / PAGES == group) {
                if (n == cap && !(all = realloc(all, (size_t)(cap = cap * 2 + 1024) * sizeof *all)))
                    fatal("out of memory for pictures");
                all[n++] = p;
            }
    qsort(all, (size_t)n, sizeof *all, by_age);
    for (; gone <= n / 4 && gone < n && all[gone]->last + 2 < frame; gone++)
        evict(all[gone]);
    return gone > 0;
}

static void mark(const Pic *p, uint8_t used)
{
    int w = (p->pub.w * 2 + CELL - 1) / CELL, h = (p->pub.h * 2 + CELL - 1) / CELL;
    for (int y = 0; y < h; y++)
        memset(pages[p->page].grid + (p->pub.y / CELL + y) * GRID + p->pub.x / CELL, used, (size_t)w);
}

static bool place(Pic *p)
{
    static uint64_t full[2];
    int w = (p->pub.w * 2 + CELL - 1) / CELL, h = (p->pub.h * 2 + CELL - 1) / CELL, group = p->snow ? 1 : 0;
    if (full[group] == frame)
        return false;
    do
        for (int n = group * PAGES; n < (group + 1) * PAGES; n++) {
            if (!pages[n].hd)
                pages[n].hd = gpu_tex_new(PAGE, PAGE);
            for (int y = 0; y + h <= GRID; y++)
                for (int x = 0, last; x + w <= GRID; x = last + 1) {
                    last = -1;
                    for (int r = 0; r < h; r++)
                        for (int c = x + w - 1; c >= x && c > last; c--)
                            if (pages[n].grid[(y + r) * GRID + c])
                                last = c;
                    if (last < 0) {
                        p->page = n, p->pub.x = x * CELL, p->pub.y = y * CELL;
                        mark(p, 1);
                        return true;
                    }
                }
        }
    while (make_room(group));
    full[group] = frame;
    return false;               /* all of it is in view */
}

static size_t put(Pic *p)
{
    int w = p->pub.w * 2, h = p->pub.h * 2;
    if (p->base || p->orphan) {
        size_t sent = p->base ? put_tiles(p) : 0;
        forget(p);
        return sent;
    }
    if (p->pub.kind == SPRITE_GROUND) {
        p->pub.hd = gpu_tex_new(w, h);
        ground_changed = true;
    } else {
        if (!place(p)) {
            p->failed = false;  /* asked for again */
            return 0;
        }
        p->pub.hd = pages[p->page].hd;
        if (p->snow) {
            Pic *like = NULL;
            int most = 0, at = 0, off;
            for (Pic *b = p->house ? houses : NULL; b; b = b->next_house) {
                int n = b->laid ? shared(p, b, &off) : 0;
                if (n > most)
                    most = n, at = off, like = b;
            }
            if (like)
                keep_snow(p, like, at);
            if (!pages[p->page].snow)
                pages[p->page].snow = gpu_tex_new(PAGE, PAGE);
            gpu_tex_upload(p->pub.snow = pages[p->page].snow, p->snow, p->pub.x, p->pub.y, w, h);
        }
    }
    gpu_tex_upload(p->pub.hd, p->hd, p->pub.x, p->pub.y, w, h);
    if (p->house && p->pub.bottom)
        memcpy((int16_t *)p->pub.bottom, p->stand, (size_t)p->pub.w * sizeof *p->stand);
    if (p->house)
        p->laid = p->snow, p->drawn = p->hd, p->snow = p->hd = NULL;
    free(p->hd), free(p->snow);
    p->hd = p->snow = NULL;
    if (!p->house)
        free(p->px), p->px = NULL;
    return (size_t)w * h * 4;
}

void sharp_upload(SharpSheet **at, const uint32_t *rgba, int tw, int th, int x, int y, int w, int h)
{
    if (!sharp_on()) {
        sharp_free(*at);        /* it would miss this change */
        *at = NULL;
        return;
    }
    SharpSheet *s = *at;
    if (!s) {
        if (!(s = *at = calloc(1, sizeof *s)) || !(s->px = calloc((size_t)tw * th, 4)))
            fatal("out of memory for a sheet");
        s->w = tw, s->h = th;
    }
    for (int i = 0; i < h; i++)
        memcpy(s->px + (size_t)(y + i) * tw + x, rgba + (size_t)i * w, (size_t)w * 4);
    static uint64_t uploads;
    s->written = ++uploads;
    s->whole = NULL;
    s->filled += s->filled < 2;
}

void sharp_free(SharpSheet *s)
{
    if (!s)
        return;
    free(s->px);
    free(s);
}

static Pic *order(const uint32_t *px, int stride, int w, int h, int kind, int species, uint64_t hash, const uint32_t *back)
{
    Pic *p = calloc(1, sizeof *p);
    if (!p || !(p->px = malloc((size_t)w * h * 4)))
        fatal("out of memory for a picture");
    for (int y = 0; y < h; y++)
        memcpy(p->px + (size_t)y * w, px + (size_t)y * stride, (size_t)w * 4);
    p->back = back;
    p->hash = hash, p->species = species, p->boxes = patch_on(P_VILLAGE);
    p->pub.w = w, p->pub.h = h, p->pub.kind = kind, p->pub.key = hash;
    p->next = buckets[hash % BUCKETS];
    buckets[hash % BUCKETS] = p;
    return p;
}

static void send_out(Pic *p)
{
    SDL_LockMutex(lock);
    p->queue = waiting;
    waiting = p;
    SDL_SignalCondition(wake);
    SDL_UnlockMutex(lock);
}

/* A worker who steps out makes the picture larger, and it is another house then. What moves is known from
 * the others of its kind, which share its upper left or upper right corner. */
static void outline(Pic *p)
{
    int w = p->pub.w, h = p->pub.h;
    if (!(p->reach = malloc((size_t)w * 2 * sizeof *p->reach)) || !(p->stand = malloc((size_t)w * sizeof *p->stand)))
        fatal("out of memory for a picture");
    for (int x = 0; x < w; x++) {
        int top = h, end = 0;
        for (int y = 0; y < h; y++)
            if (p->px[y * w + x] >> 24 > 250)
                top = y < top ? y : top, end = y;
        p->reach[x * 2] = (int16_t)top, p->reach[x * 2 + 1] = (int16_t)end;
        p->stand[x] = (int16_t)(top < h ? end : -1);
    }
}

static void stands(Pic *p, int x, int row)
{
    p->stand[x] = (int16_t)SDL_min(p->stand[x], row);
    if (p->pub.hd && p->pub.bottom)
        ((int16_t *)p->pub.bottom)[x] = p->stand[x];
}

/* the outline and grain of a house of its kind, off columns further left there, unless it was built higher since */
static void same_snow(Pic *p, const Pic *b, int off)
{
    int w = p->pub.w, bw = b->pub.w, other = 0, from = SDL_max(off, 0), to = SDL_min(w, bw + off);
    for (int x = from; x < to; x++)
        other += abs(p->reach[x * 2] - b->reach[(x - off) * 2]) > 3;
    if (p->pub.h != b->pub.h || other * 6 > to - from)
        return;
    p->ax = b->ax + off, p->ay = b->ay;
    p->pub.ax = p->ax, p->pub.ay = p->ay;
    for (int x = from; x < to; x++)
        p->reach[x * 2] = b->reach[(x - off) * 2], p->reach[x * 2 + 1] = b->reach[(x - off) * 2 + 1];
}

/* no snow where a mill's sails turn: known from the first picture on, not only once they went round */
static void know_sails(Pic *p, const float *e)
{
    int w = p->pub.w, h = p->pub.h, cols = (w + TILE_SIDE - 1) / TILE_SIDE;
    if (!(p->sails = calloc(SHARP_TILES, sizeof *p->sails)) || (!p->moves && !(p->moves = calloc((size_t)w, (size_t)h))))
        fatal("out of memory for a picture");
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            float dx = (float)x - e[0], dy = (float)y - e[1];
            int n = y / TILE_SIDE * cols + x / TILE_SIDE;
            if (n < SHARP_TILES && e[2] * dx * dx + 2 * e[3] * dx * dy + e[4] * dy * dy < 1)
                p->moves[y * w + x] = 1, p->loose[n] = p->sails[n] = true;
        }
    p->pub.sails = p->sails;
}

/* The others of its kind have snow on a wheel that turns, too: as they came by it would lie there again. */
static void tell_mates(const Pic *b)
{
    int bw = b->pub.w, all = 0;
    for (int i = 0; b->moves && i < bw * b->pub.h; i++)
        all += b->moves[i];
    for (Pic *p = houses; p; p = p->next_house) {
        int w = p->pub.w, off, new_ones = 0;
        if (all * 50 <= w * p->pub.h || p->old || !shared(p, b, &off))
            continue;
        for (int y = 0; y < SDL_min(p->pub.h, b->pub.h); y++)
            for (int x = SDL_max(off, 0); x < SDL_min(w, bw + off); x++)
                new_ones += b->moves[y * bw + x - off] && !(p->moves && p->moves[y * w + x]);
        p->old = new_ones * 50 > w * p->pub.h;
    }
}

static void learn_moves(Pic *p)
{
    outline(p);
    int w = p->pub.w, h = p->pub.h, cols = (w + TILE_SIDE - 1) / TILE_SIDE, mates = 0;
    for (Pic *b = houses; b; b = b->next_house) {
        int bw = b->pub.w, off;
        /* the newest know what the older ones knew */
        b->mate = mates < 8 && shared(p, b, &off) > 0;
        if (!b->mate)
            continue;
        mates++;
        same_snow(p, b, off);
        if (!p->pub.shade)
            p->pub.shade = b->pub.shade ? b->pub.shade : &b->pub, p->pub.shade_off = off + (b->pub.shade ? b->pub.shade_off : 0);
        for (int x = SDL_min(off, 0); x < SDL_max(w, bw + off); x++) {
            bool mine = x >= 0 && x < w, its = x >= off && x < bw + off;
            int row = mine && its ? SDL_min(p->stand[x], b->stand[x - off]) : -1;
            if (mine)
                stands(p, x, row);
            if (its)
                stands(b, x - off, row);
        }
        if (!p->moves && !(p->moves = calloc((size_t)w, (size_t)h)))
            fatal("out of memory for a picture");
        for (int y = 0; y < SDL_min(h, b->pub.h); y++)
            for (int x = SDL_max(off, 0); x < SDL_min(w, bw + off); x++) {
                int i = y * w + x, j = y * bw + x - off, n = y / TILE_SIDE * cols + x / TILE_SIDE;
                if (n < SHARP_TILES && (p->px[i] != b->px[j] || (b->moves && b->moves[j])))
                    p->moves[i] = 1, p->loose[n] = true;
            }
    }
}

/* the tiles that differ from the house: their place, or the game's own pixels until they are there */
static const uint32_t *tiles_for(Pic *b, const uint32_t *px, int stride, const uint8_t *diff)
{
    static uint32_t grid[SHARP_TILES];
    int w = b->pub.w, h = b->pub.h, cols = (w + TILE_SIDE - 1) / TILE_SIDE, rows = (h + TILE_SIDE - 1) / TILE_SIDE;
    bool any = false, missing = false;
    int x0 = w, y0 = h, x1 = 0, y1 = 0;
    memset(grid, 0, sizeof grid);
    /* once the sails went all the way round: its snow and the tiles knew only a part of their way */
    if (b->grew && b->grew + 240 < frame) {
        b->old = b->grown * 50 > w * h;
        if (b->old)
            tell_mates(b);
        b->grew = 0, b->grown = 0;
    }
    /* a mill that stands still gets its snow all the same */
    if (!b->born)
        b->born = frame;
    if (b->bare && !b->old && !b->grew && b->born + 480 < frame)
        b->old = true, b->bare = false;
    for (int i = 0; i < cols * rows; i++) {
        if (!diff[i] && !b->loose[i])
            continue;
        any = true;
        int x = i % cols * TILE_SIDE, y = i / cols * TILE_SIDE;
        if (diff[i]) {
            if (!b->moves && !(b->moves = calloc((size_t)w, (size_t)h)))
                fatal("out of memory for a picture");
            b->loose[i] = true;
            for (int yy = y; yy < SDL_min(y + TILE_SIDE, h); yy++)
                for (int xx = x; xx < SDL_min(x + TILE_SIDE, w); xx++)
                    if (!b->moves[yy * w + xx] && px[(size_t)yy * stride + xx] != b->px[yy * w + xx])
                        b->moves[yy * w + xx] = 1, b->grown++, b->grew = frame;
            for (int xx = x; b->stand && xx < SDL_min(x + TILE_SIDE, w); xx++) {
                int row = b->stand[xx];
                while (row >= 0 && px[(size_t)row * stride + xx] >> 24 <= 250)
                    row--;
                if (row < b->stand[xx])
                    stands(b, xx, row);
            }
        }
        const uint32_t *part = px + (size_t)y * stride + x;
        int tw = SDL_min(TILE_SIDE, w - x), th = SDL_min(TILE_SIDE, h - y);
        uint64_t key = tile_key(b, i, part, stride, tw, th);
        Tile *t = tile_of(key);
        if (!t) {
            if (!(t = calloc(1, sizeof *t)))
                fatal("out of memory for a tile");
            t->key = key, t->slot = -1, t->w = tw, t->h = th, t->born = SDL_GetTicks();
            t->next = tiles[key % BUCKETS];
            tiles[key % BUCKETS] = t;
            make_rough(t, b, part, stride, x, y, tw, th);
        }
        t->often |= (t->wanted && t->wanted + 2 < frame) ;
        bool stays = ++t->frames > 8 && t->born + 250 < SDL_GetTicks();
        grid[i] = t->slot >= 0 ? 2 + (uint32_t)t->slot : 1, t->wanted = frame;
        if (tile_ready(t) || jobs >= JOBS || (t->ordered && t->ordered + 600 > frame))
            continue;
        static Firsts firsts = {.a_second = 12, .most = 24}, again = {.a_second = 40, .most = 120};
        if (!stays && !may_first(t->often ? &again : &firsts))
            continue;
        t->ordered = frame;
        missing = true;
        x0 = SDL_min(x0, x), x1 = SDL_max(x1, x + TILE_SIDE), y0 = SDL_min(y0, y), y1 = SDL_max(y1, y + TILE_SIDE);
    }
    if (missing) {
        Pic *p = order(px, stride, w, h, b->pub.kind, b->species, 0, b->back);
        p->base = b, p->bare = b->bare;
        if (!(p->moves = malloc((size_t)w * h)))
            fatal("out of memory for a picture");
        memcpy(p->moves, b->moves, (size_t)w * h);
        if (!(p->reach = malloc((size_t)w * 2 * sizeof *p->reach)))
            fatal("out of memory for a picture");
        memcpy(p->reach, b->reach, (size_t)w * 2 * sizeof *p->reach);
        p->ax = b->ax, p->ay = b->ay;
        p->pub.ax = p->ax, p->pub.ay = p->ay;
        x0 = SDL_max(x0 - 8, 0), y0 = SDL_max(y0 - 8, 0), x1 = SDL_min(x1 + 8, w), y1 = SDL_min(y1 + 8, h);
        p->part = (SDL_Rect){x0, y0, x1 - x0, y1 - y0};
        jobs++;
        send_out(p);
    }
    return any ? grid : NULL;
}

/* The same tuft of grass is drawn hundreds of times a frame from the same place of a sheet: its hash holds until
 * the sheet is written to. */
static uint64_t hash_at(const SharpSheet *s, int x, int y, int w, int h, int kind, int species)
{
    static struct { uint64_t written, where, what, hash; } known[4096];
    uint64_t where = (uint64_t)x << 48 | (uint64_t)y << 32 | (uint64_t)w << 16 | (uint64_t)h;
    uint64_t what = (uint64_t)kind << 32 | (uint32_t)species, i = (where ^ what << 7 ^ s->written) * 0x9e3779b97f4a7c15u >> 52;
    if (known[i].written != s->written || known[i].where != where || known[i].what != what) {
        known[i].written = s->written, known[i].where = where, known[i].what = what;
        known[i].hash = hash_of(s->px + (size_t)y * s->w + x, s->w, w, h,
                                0xcbf29ce484222325u ^ (uint64_t)w << 40 ^ (uint64_t)h << 20 ^ (uint64_t)kind << 12 ^ (uint64_t)species);
    }
    return known[i].hash;
}

/* A house whose picture is larger for a moment, as someone steps out: not worth one of its own unless it comes back
 * or stays. gpu.c shows the last one so long. */
static bool passing(uint64_t hash, int species, int w, int h)
{
    static struct { uint64_t hash, frame, born; int frames; bool often; } looks[1024];
    static Firsts firsts = {.a_second = 2, .most = 8};
    bool like = false;
    for (Pic *b = houses; b && !like; b = b->next_house)
        like = b->species == species && b->pub.hd && b->last + 120 > frame && abs(b->pub.w - w) < 40 && abs(b->pub.h - h) < 40;
    if (!like)
        return false;
    uint64_t i = hash % SDL_arraysize(looks), now = SDL_GetTicks();
    if (looks[i].hash != hash)
        looks[i].hash = hash, looks[i].born = now, looks[i].frames = 0, looks[i].often = may_first(&firsts);
    else
        looks[i].often |= looks[i].frame + 2 < frame || (++looks[i].frames > 8 && looks[i].born + 250 < now);
    looks[i].frame = frame;
    return !looks[i].often;
}

static void seen(Pic *p)
{
    p->last = frame;
    if (p->pub.shade)
        ((Pic *)((char *)p->pub.shade - offsetof(Pic, pub)))->last = frame;
}

const SharpPic *sharp_pic(SharpSheet *s, int x0, int y0, int x1, int y1, int kind, int species, const float *sails)
{
    int w = x1 - x0, h = y1 - y0;
    if (!s || x0 < 0 || y0 < 0 || x1 > s->w || y1 > s->h || w < 2 || h < 2 || !sharp_on())
        return NULL;
    bool ground = kind == SPRITE_GROUND;
    if (ground && (w > 256 || s->filled > 1))     /* figures: a new picture at their every step, kept for good */
        return NULL;
    const uint32_t *px = s->px + (size_t)y0 * s->w + x0;
    uint8_t diff[SHARP_TILES];
    Pic *p = ground ? s->whole : NULL;      /* its texture stays, a sprite's place changes every frame */
    if (kind == SPRITE_BUILDING)
        p = house_of(px, s->w, w, h, species, diff);
    bool known = p != NULL;
    if (!p) {
        uint64_t v = hash_at(s, x0, y0, w, h, kind, species);
        v ^= (uint64_t)(kind == SPRITE_BUILDING && patch_on(P_VILLAGE)) << 62;
        v += !v;                /* 0 is for the pictures that only bring tiles */
        for (p = buckets[v % BUCKETS]; p && (p->hash != v || p->old || p->pub.w != w || p->pub.h != h); p = p->next)
            ;
        if (!p && kind == SPRITE_BUILDING && passing(v, species, w, h))
            return NULL;
        if (!p) {
            p = order(px, s->w, w, h, kind, species, v, kind == SPRITE_BUILDING && species == WINDMILL && sails ? roof_of(px, s->w, w, h, sails) : NULL);
            if (kind == SPRITE_BUILDING) {
                learn_moves(p);
                if (sails)
                    know_sails(p, sails);
                int moving = 0;
                for (int i = 0; p->moves && i < w * h; i++)
                    moving += p->moves[i];
                p->bare = species == WINDMILL && !sails && moving * 10 < w * h;
                for (Pic *b = houses; b; b = b->next_house)
                    p->bare &= !b->mate || b->bare;
                for (Pic *b = houses; b; b = b->next_house)
                    b->old |= b->mate && b->bare && !p->bare;
                p->house = true, p->next_house = houses, houses = p;
                tell_mates(p);
            }
            send_out(p);
        }
        if (ground)
            s->whole = p;
    }
    if (!p->pub.hd) {
        if (p->last != frame) {
            p->last = frame;
            SDL_AddAtomicInt(&p->asked, 1);
        }
        /* figures and flowers come a few at a time all along */
        lacks += (!p->failed || p->hd) && (kind == SPRITE_BUILDING || kind == SPRITE_STONE || kind == SPRITE_TREE || kind == SPRITE_CONIFER || kind == SPRITE_DEAD_TREE || w * h > 40 * 40);
        if (SDL_GetAtomicInt(&p->done) && !p->failed) {
            p->failed = true;   /* too large for the network, or on its way with the next frame */
            if (p->hd)
                p->queue = finished, finished = p;
        }
        return NULL;
    }
    seen(p);
    if (kind == SPRITE_BUILDING) {
        p->pub.tiles = known ? tiles_for(p, px, s->w, diff) : NULL;
        p->pub.tiles_hd = tiles_hd, p->pub.tiles_snow = tiles_snow, p->pub.written = written;
    }
    return &p->pub;
}

bool sharp_still(const SharpPic *pic, uint64_t key, const uint32_t *grid, uint64_t since)
{
    for (int i = 0; grid && i < SHARP_TILES; i++)
        if (grid[i] > 1) {
            if (slot_written[grid[i] - 2] > since)
                return false;
            if (in_slot[grid[i] - 2])       /* else its sharp one has another place, and this one's picture is still there */
                in_slot[grid[i] - 2]->wanted = frame;
        }
    for (Pic *p = buckets[key % BUCKETS]; p; p = p->next)
        if (&p->pub == pic && p->hash == key && p->pub.hd) {
            seen(p);
            return true;
        }
    return false;
}

/* finished, but out of view before it went to the card */
static void sweep(void)
{
    static int b;
    for (int i = 0; i < 16; i++, b = (b + 1) % BUCKETS)
        for (Pic *p = buckets[b], *next; p; p = next) {
            next = p->next;
            if (SDL_GetAtomicInt(&p->done) && !p->pub.hd && !p->failed && !p->base && !p->orphan &&
                p->pub.kind != SPRITE_GROUND && p->last + 600 < frame)
                forget(p);
        }
}

void sharp_frame(void)
{
    frame++;
    lacks = 0;
    sweep();
    if (SDL_SetAtomicInt(&ground_done, 0))
        ground_changed = true;
    for (Pic *p = state > 0 && jobs ? buckets[0] : NULL; p; p = p->next)
        if ((p->base || p->orphan) && !p->failed && SDL_GetAtomicInt(&p->done))
            p->failed = true, p->queue = finished, finished = p;
    for (size_t sent = 0; finished && sent < FRAME_BYTES * (SDL_GetAtomicInt(&hurry) ? 4 : 1);) {
        Pic *p = finished;
        finished = p->queue;
        sent += put(p);
    }
    put_rough();
}

bool sharp_ground_changed(void)
{
    bool c = ground_changed;
    ground_changed = false;
    return c;
}

#else
void sharp_snow(bool near) { (void)near; }
int sharp_lacking(bool many) { (void)many; return 0; }
void sharp_upload(SharpSheet **at, const uint32_t *rgba, int tw, int th, int x, int y, int w, int h)
{
    (void)at, (void)rgba, (void)tw, (void)th, (void)x, (void)y, (void)w, (void)h;
}
void sharp_free(SharpSheet *s) { (void)s; }
bool sharp_mill(const uint16_t *argb4, int w, int h, float x, float y, float shape)
{
    (void)argb4, (void)w, (void)h, (void)x, (void)y, (void)shape;
    return false;
}
const SharpPic *sharp_pic(SharpSheet *s, int x0, int y0, int x1, int y1, int kind, int species, const float *sails)
{
    (void)s, (void)x0, (void)y0, (void)x1, (void)y1, (void)kind, (void)species, (void)sails;
    return NULL;
}
bool sharp_still(const SharpPic *pic, uint64_t key, const uint32_t *grid, uint64_t since)
{
    (void)pic, (void)key, (void)grid, (void)since;
    return false;
}
void sharp_frame(void) {}
bool sharp_ground_changed(void) { return false; }
#endif
