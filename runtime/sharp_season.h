/* sharp.c, on its thread: the lights of a picture and its winter picture. Told by its colours only, as
 * the game says no more about a picture than whose it is. */

#define FORGE(t) ((t) == 21 || (t) == 22)
#define FARM_GLASS(t) ((t) == 11 || (t) == 12)     /* lilac */
#define METAL(t) ((t) >= 14 && (t) <= 22)       /* mines and smithies: iron on their roofs looks like glass */

static uint32_t rnd(uint32_t *s)
{
    *s = *s * 1664525u + 1013904223u;
    uint32_t h = *s;
    h = (h ^ h >> 15) * 0x2c1b3c6du;
    return h ^ h >> 13;
}
static float uni(uint32_t *s, float a, float b) { return a + (b - a) * (float)(rnd(s) & 0xffffff) / 16777216.0f; }
static float dots(int x, int y, uint32_t seed)
{
    uint32_t s = (uint32_t)x * 0x9e3779b1u ^ (uint32_t)y * 0x85ebca77u ^ seed;
    return uni(&s, 0, 1);
}
/* soft noise with cells of n pixels */
static float cloud(int x, int y, int n, uint32_t seed)
{
    int ix = x / n, iy = y / n;
    float fx = (float)(x % n) / (float)n, fy = (float)(y % n) / (float)n;
    fx = fx * fx * (3 - 2 * fx), fy = fy * fy * (3 - 2 * fy);
    float a = dots(ix, iy, seed) * (1 - fx) + dots(ix + 1, iy, seed) * fx;
    float b = dots(ix, iy + 1, seed) * (1 - fx) + dots(ix + 1, iy + 1, seed) * fx;
    return a * (1 - fy) + b * fy;
}

/* connected pixels of m, eight neighbours; calls out() for each group with its box and size */
typedef struct { int x0, y0, x1, y1, n, id; } Blob;
static int blobs(const uint8_t *m, int w, int h, int *label, Blob *out, int max)
{
    int *stack = malloc((size_t)w * h * sizeof *stack), found = 0;
    if (!stack)
        fatal("out of memory for a picture");
    memset(label, 0, (size_t)w * h * sizeof *label);
    for (int i = 0; i < w * h; i++) {
        if (!m[i] || label[i] || found == max)
            continue;
        Blob b = {w, h, 0, 0, 0, found + 1};
        int top = 0;
        stack[top++] = i, label[i] = b.id;
        while (top) {
            int j = stack[--top], x = j % w, y = j / w;
            b.x0 = x < b.x0 ? x : b.x0, b.x1 = x > b.x1 ? x : b.x1, b.y0 = y < b.y0 ? y : b.y0, b.y1 = y > b.y1 ? y : b.y1, b.n++;
            for (int dy = -1; dy <= 1; dy++)
                for (int dx = -1; dx <= 1; dx++) {
                    int xx = x + dx, yy = y + dy, k = yy * w + xx;
                    if (xx >= 0 && yy >= 0 && xx < w && yy < h && m[k] && !label[k])
                        label[k] = b.id, stack[top++] = k;
                }
        }
        out[found++] = b;
    }
    free(stack);
    return found;
}

static bool opaque(uint32_t p) { return p >> 24 > 250; }
#include "house_snow.h"
static bool teal(uint32_t p)
{
    float c[3];
    unpack(p, c);
    return opaque(p) && c[0] < 0.25f && c[1] > 0.33f && c[2] > 0.68f * c[1] && c[2] < 1.12f * c[1];
}

/* the panes (blue-green or light blue glass), and the fire in ovens and forges */
static void find_lights(Pic *p)
{
    int w = p->pub.w, h = p->pub.h;
    p->pub.nlights = 0;
    p->code = NULL;
    /* a house's for what lies before it, a donkey's for where it stands, and all that cast a shadow */
    if (!CASTS(p->pub.kind) || !throws_shadow(p->pub.kind, w, h))
        return;
    int16_t *bottom = malloc((size_t)w * sizeof *bottom);
    if (!bottom)
        fatal("out of memory for a picture");
    for (int x = 0; x < w; x++) {
        bottom[x] = -1;
        for (int y = 0; y < h; y++)
            if (opaque(p->px[y * w + x]))
                bottom[x] = (int16_t)y;
    }
    p->pub.bottom = bottom;
    if (p->pub.kind != SPRITE_BUILDING)
        return;
    uint8_t *m = calloc((size_t)w * h, 1), *was = malloc((size_t)w * h);
    int *label = malloc((size_t)w * h * sizeof *label);
    Blob b[256];
    p->code = calloc((size_t)w * h, 1);
    if (!m || !was || !label || !p->code)
        fatal("out of memory for a picture");
    for (int pass = 0; pass < 3; pass++) {
        for (int i = 0; i < w * h; i++) {
            float c[3];
            unpack(p->px[i], c);
            float l = lum(c);
            m[i] = 0;
            if (!opaque(p->px[i]))
                continue;
            if (pass == 0)          /* green-blue panes, and light blue ones */
                m[i] = teal(p->px[i]) ||
                       (c[2] > 0.62f && c[2] > c[0] * 1.22f && c[1] > c[0] * 1.05f && c[2] > c[1] * 1.03f && l > 0.45f && !METAL(p->species)) ||
                       (FARM_GLASS(p->species) && c[2] > 0.6f && c[2] > c[0] * 1.2f && fabsf(c[0] - c[1]) < 0.08f && c[0] > 0.4f);
            else if (pass == 1)     /* flames */
                m[i] = FORGE(p->species) && c[0] > 0.86f && c[1] > 0.30f && c[1] < 0.80f && c[2] < 0.22f && c[0] > c[1] * 1.22f;
            else                    /* dull panes */
                m[i] = !METAL(p->species) && l > 0.24f && l < 0.90f && c[2] > c[0] * 1.10f && c[2] < c[0] * 1.7f && c[2] >= c[1] * 1.02f;
        }
        if (pass == 0) {
            /* the bars between two panes are no gap */
            memcpy(was, m, (size_t)w * h);
            for (int i = w * 2; i < w * (h - 2); i++)
                m[i] = was[i] || ((was[i - 1] || was[i - 2]) && (was[i + 1] || was[i + 2])) || ((was[i - w] || was[i - 2 * w]) && (was[i + w] || was[i + 2 * w]));
            /* the houses have dull glass in a teal lattice, whose bars lie up to nine rows apart */
            for (int i = 0; i < w * h; i++)
                for (int d = 2; teal(p->px[i]) && d < 10 && i + d * w < w * h; d++)
                    if (teal(p->px[i + d * w])) {
                        for (int e = 1; e < d; e++)
                            m[i + e * w] = 1;
                        break;
                    }
        }
        int n = blobs(m, w, h, label, b, 256);
        for (int k = 0; k < n && p->pub.nlights < SHARP_LIGHTS; k++) {
            int bw = b[k].x1 - b[k].x0 + 1, bh = b[k].y1 - b[k].y0 + 1;
            bool ok;
            if (pass == 0)
                ok = b[k].n >= 14 && bw >= 3 && bh >= 7 && bw <= 22 && bh <= 24 && b[k].n > bw * bh * 0.38f && b[k].y0 > 8;
            else if (pass == 1)
                ok = b[k].n >= 7 && b[k].n < 160 && bw <= 18 && bh <= 18 && b[k].y0 > h * 0.5f;
            else
                ok = bw >= 7 && bh >= 8 && bw <= 28 && bh <= 34 && b[k].n > bw * bh * 0.60f && b[k].y0 > h * 0.2f;
            /* glass lies in a wall, not at the edge of the picture: a pond, the sky blue of a flag */
            int far = pass == 0 || pass == 2 ? 3 : 1;
            for (int y = b[k].y0 - far; ok && y <= b[k].y1 + far; y++)
                for (int x = b[k].x0 - far; x <= b[k].x1 + far; x++)
                    if (x < 0 || y < 0 || x >= w || y >= h || !opaque(p->px[y * w + x])) {
                        ok = false;
                        break;
                    }
            if (!ok)
                continue;
            int bars = 0;
            for (int i = b[k].y0 * w; i < (b[k].y1 + 1) * w; i++)
                bars += label[i] == b[k].id && teal(p->px[i]);
            bool lattice = pass == 0 && bars && bars * 2 < b[k].n;
            for (int y = b[k].y0; y <= b[k].y1; y++)
                for (int x = b[k].x0; x <= b[k].x1; x++)
                    if (lattice && label[y * w + x] == b[k].id)
                        p->code[y * w + x] = teal(p->px[y * w + x]) || (p->px[y * w + x] & 0xff) + (p->px[y * w + x] >> 16 & 0xff) < 50 ? ALPHA_BAR : ALPHA_WINDOW;
                    else if (label[y * w + x] == b[k].id)
                        p->code[y * w + x] = pass == 1 ? ALPHA_FIRE : pass == 0 && !was[y * w + x] ? ALPHA_BAR : ALPHA_WINDOW;
                    else if (pass % 2 == 0 && !lattice && !p->code[y * w + x])
                        p->code[y * w + x] = ALPHA_BAR;    /* bars and frame */
            p->pub.lights[p->pub.nlights++] = (SharpLight){(int16_t)b[k].x0, (int16_t)b[k].y0, (int16_t)bw, (int16_t)bh, pass == 1 ? LIGHT_FIRE : LIGHT_PANE};
        }
    }
    if (!p->pub.nlights)            /* a lamp on a pole before the house */
        for (int x = w * 2 / 5, y = h - 1; y > h / 2; y--)
            if (opaque(p->px[y * w + x])) {
                p->pub.lights[p->pub.nlights++] = (SharpLight){(int16_t)x, (int16_t)y, 1, 1, LIGHT_LAMP};
                break;
            }
    free(m), free(was), free(label);
}

/* the codes, on the opaque pixels of the finished picture */
/* what: a house's parts, some COVERED with snow (house_snow.h) */
static void put_lights(Pic *p, const uint8_t *what)
{
    int w = p->pub.w, h = p->pub.h;
    if (!p->code)
        return;
    for (uint32_t *hd = p->hd; hd; hd = hd == p->hd ? p->snow : NULL)
        for (int i = 0; i < w * h * 4; i++) {
            int at = i / (w * 2) / 2 * w + i % (w * 2) / 2, c = p->code[at];
            if (c && opaque(hd[i]) && !(hd == p->snow && what && what[at] & COVERED))
                hd[i] = (hd[i] & 0xffffff) | (uint32_t)c << 24;
        }
    free(p->code);
    p->code = NULL;
}

/* The game's smoke, told by its many shades of transparency: rounder, lit from the left, in few steps,
 * as white, grey or black as the game has it */
static bool smoke_picture(Pic *p)
{
    int w = p->pub.w, h = p->pub.h, W = w * 2, H = h * 2, shades = 0;
    bool seen[256] = {0};
    if (w * h > 81 * 240)
        return false;
    for (int i = 0; i < w * h; i++)
        if (!seen[p->px[i] >> 24])
            seen[p->px[i] >> 24] = true, shades++;
    if (shades < 8)
        return false;
    float *a = malloc((size_t)W * H * sizeof *a), *low = malloc((size_t)W * H * sizeof *low);
    p->hd = malloc((size_t)W * H * 4);
    if (!a || !low || !p->hd)
        fatal("out of memory for a picture");
    for (int i = 0; i < W * H; i++)
        a[i] = (float)(p->px[i / W / 2 * w + i % W / 2] >> 24) / 255;
    float tone = 0, share = 0;
    for (int i = 0; i < w * h; i++) {
        float c[3], k = (float)(p->px[i] >> 24);
        unpack(p->px[i], c);
        tone += lum(c) * k, share += k;
    }
    tone = share > 0 ? tone / share : 0.5f;
    blur(a, W, H, 1, 1.6f, false);
    memcpy(low, a, (size_t)W * H * sizeof *a);
    blur(low, W, H, 1, 6, false);
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            int i = y * W + x, j = (y - 6 < 0 ? 0 : y - 6) * W + (x - 6 < 0 ? 0 : x - 6);
            float puff = 0.55f + 0.9f * (0.6f * cloud(x + 64, y + 64, 14, 21) + 0.4f * cloud(x + 64, y + 64, 6, 22));
            float v = clamp1(a[i] * puff * 0.92f), edge = clamp1((low[i] - low[j]) * 2.2f + 0.35f);
            v = floorf(v * 7 + 0.15f + 0.7f * (float)((x ^ y) & 1)) / 7;
            float k = (0.13f + 0.95f * tone) * (1.18f - 0.45f * edge), c[3] = {clamp1(k * 0.98f), clamp1(k * 0.97f), clamp1(k)};
            p->hd[i] = pack(c, v > 0.94f ? 0.94f : v);
        }
    free(a), free(low);
    p->pub.nlights = 0;
    return true;
}

static void dab(uint32_t *px, int w, int h, float fx, float fy, float r, float g, float b)
{
    int x = (int)floorf(fx + 0.5f), y = (int)floorf(fy + 0.5f);
    if (x >= 0 && y >= 0 && x < w && y < h) {
        float c[3] = {r, g, b};
        px[y * w + x] = pack(c, 1);
    }
}

/* flower boxes under the panes of a house */
static void flower_boxes(Pic *p)
{
    int w = p->pub.w, h = p->pub.h, W = w * 2;
    static const float bloom[3][3] = {{0.95f, 0.18f, 0.20f}, {1, 0.55f, 0.75f}, {1, 0.88f, 0.30f}};
    if (p->pub.kind != SPRITE_BUILDING || p->species < 40 || p->species > 42)
        return;
    for (int k = 0; k < p->pub.nlights; k++) {
        const SharpLight *l = &p->pub.lights[k];
        if (l->what != LIGHT_PANE)
            continue;
        for (int x = l->x - 1; x <= l->x + l->w; x++) {
            /* on the slope of the wall: below the lowest pane pixel of this column */
            int col = x < l->x ? l->x : x >= l->x + l->w ? l->x + l->w - 1 : x, low = -1;
            for (int y = l->y; y < l->y + l->h; y++)
                if (p->code[y * w + col])
                    low = y;
            if (low < 0 || low + 5 >= h || x < 0 || x >= w || !opaque(p->px[(low + 5) * w + x]))
                continue;
            for (int s = 0; s < 2; s++) {
                int X = x * 2 + s, Y = low * 2 + 4;
                uint32_t seed = (uint32_t)(X * 131 + l->y * 17);
                for (int v = 0; v < 6; v++) {
                    float t = v == 0 ? 1.25f : v == 5 ? 0.55f : 0.85f + 0.15f * (float)(X / 5 % 2);
                    dab(p->hd, W, h * 2, (float)X, (float)(Y + v), 0.72f * t, 0.42f * t, 0.18f * t);
                }
                int tall = 3 + (int)uni(&seed, 0, 5);
                for (int v = 1; v < tall; v++) {
                    bool dark = uni(&seed, 0, 1) < 0.6f;
                    dab(p->hd, W, h * 2, (float)X, (float)(Y - v), dark ? 0.14f : 0.22f, dark ? 0.42f : 0.56f, dark ? 0.10f : 0.14f);
                }
                if (X % 4 == 0) {
                    const float *c = bloom[(l->x + (int)uni(&seed, 0, 2)) % 3];
                    int up = Y - 2 - (int)uni(&seed, 0, 5);
                    for (int i = 0; i < 9; i++)
                        dab(p->hd, W, h * 2, (float)(X + i % 3), (float)(up + i / 3), c[0], c[1], c[2]);
                }
            }
        }
    }
}

/* ---- winter ---- */


typedef struct { uint32_t *px, *snow; int w, h; float y0, tall; uint32_t seed; const float *bark; bool birch; } Bough;

static void bough(Bough *t, float x, float y, float a, float len, float wide, int depth)
{
    int n = (int)len;
    float bend = uni(&t->seed, -0.012f, 0.012f);
    for (int s = 0; s < n; s++) {
        x += cosf(a), y += sinf(a);
        a += bend + uni(&t->seed, -0.06f, 0.06f);
        int m = (int)(fmaxf(1, wide * (1 - 0.35f * (float)s / (float)n)) + 0.5f);
        for (int v = 0; v < m; v++) {
            float k = m > 1 ? 1.35f - 0.85f * (float)v / (float)(m - 1) : 0.9f;
            if (m > 4)          /* furrows along the bark, as on the painted foot */
                k *= 0.62f + 0.65f * dots(v, (int)(t->y0 - y) / 7 + v * 3, 31);
            bool spot = t->birch && uni(&t->seed, 0, 1) < 0.22f;
            dab(t->px, t->w, t->h, x + (float)v - (float)m / 2, y, spot ? 0.12f : t->bark[0] * k, spot ? 0.11f : t->bark[1] * k,
                spot ? 0.11f : t->bark[2] * k);
        }
        if (fabsf(cosf(a)) > 0.33f) {
            float up = y - 1 - (m > 2 ? (float)m / 4 : 0);
            dab(t->snow, t->w, t->h, x, up, 0.95f, 0.97f, 1);
            if (m >= 3) {
                dab(t->snow, t->w, t->h, x, up - 1, 0.95f, 0.97f, 1);
                dab(t->snow, t->w, t->h, x + (float)m * 0.3f, y - 1, 0.80f, 0.87f, 0.97f);
            }
        }
    }
    if (depth <= 0)
        return;
    int parts = depth > 2 && uni(&t->seed, 0, 1) < 0.6f ? 3 : 2;
    for (int z = 0; z < parts; z++)
        bough(t, x, y, a + ((float)z - (float)(parts - 1) / 2) * uni(&t->seed, 0.55f, 0.85f) + uni(&t->seed, -0.16f, 0.16f) - 0.10f * cosf(a),
              len * uni(&t->seed, 0.64f, 0.82f), fmaxf(1, wide * 0.62f), depth - 1);
}

static bool leaf(const float *c) { return c[1] > c[0] * 1.08f && c[1] > c[2] * 1.05f; }

/* snow on what looks up: outlines from above, and flat roofs by share of the height */
static void dust(Pic *p, float roof, float caps)
{
    int W = p->pub.w * 2, H = p->pub.h * 2;
    float *l = malloc((size_t)W * H * sizeof *l), *low = malloc((size_t)W * H * sizeof *low);
    int *top = malloc((size_t)W * sizeof *top), *end = malloc((size_t)W * sizeof *end);
    if (!l || !low || !top || !end)
        fatal("out of memory for a picture");
    for (int i = 0; i < W * H; i++) {
        float c[3];
        unpack(p->hd[i], c);
        low[i] = l[i] = opaque(p->hd[i]) ? lum(c) : 0.3f;
    }
    blur(low, W, H, 1, 5, false);
    for (int x = 0; x < W; x++) {
        top[x] = H, end[x] = 0;
        for (int y = 0; y < H; y++)
            if (opaque(p->hd[y * W + x]))
                top[x] = y < top[x] ? y : top[x], end[x] = y;
    }
    if (p->reach)
        for (int x = 0; x < W; x++)
            top[x] = p->reach[x / 2 * 2] * 2, end[x] = p->reach[x / 2 * 2 + 1] * 2;
    /* the grain of the snow is fixed to the foot of a plant and to the wall of a house, or it would
     * jump with every step of the picture */
    int gx = p->ax * 2, gy = p->ay * 2;
    if (!p->reach) {
        long sum = 0, cnt = 0;
        for (int y = 0; y < H; y++)
            for (int x = 0; x < W; x++)
                if (opaque(p->hd[y * W + x]))
                    gy = y;
        for (int y = SDL_max(gy - 7, 0); y <= gy; y++)
            for (int x = 0; x < W; x++)
                if (opaque(p->hd[y * W + x]))
                    sum += x, cnt++;
        gx = cnt ? (int)(sum / cnt) & ~1 : 0;
    }
    for (int x = 0; x < W; x++) {
        int open = 99;              /* rows since the last gap above */
        float up = 0;               /* the outline over a few columns, so that a chimney is no roof edge */
        int cnt = 0, high = H, deep = 0;
        for (int k = x - 10 < 0 ? 0 : x - 10; k < W && k <= x + 10; k++)
            if (end[k])
                up += (float)top[k], cnt++, high = top[k] < high ? top[k] : high, deep = end[k] > deep ? end[k] : deep;
        up = cnt ? up / (float)cnt : (float)H;
        for (int y = 0; y < H; y++) {
            int i = y * W + x;
            if (!opaque(p->hd[i])) {
                open = 0;
                continue;
            }
            open++;
            float c[3], n = cloud(x - gx + 9000, y - gy + 9000, 9, 77) * 0.6f + dots(x - gx, y - gy, 5) * 0.4f, s = 0;
            unpack(p->hd[i], c);
            if (open <= 1 + (int)(caps * (0.4f + n)) && open < 40)
                s = 1;
            float under = ((float)y - up) / (fmaxf(1, (float)deep - up));
            /* a low roof of blue slate reaches further down than a wall may be white */
            bool slate = c[2] > c[0] * 1.2f && c[2] > c[1] * 1.05f && l[i] > 0.12f;
            if (roof > 0 && under < roof + (slate ? 0.20f : 0) - 0.12f * n) {
                float t = (n + 0.9f * (l[i] - low[i]) * 2 - 0.30f) / 0.22f;
                if (p->pub.kind != SPRITE_BUILDING) /* less and less down to the lowest boughs */
                    t -= 2.6f * clamp1((under - 0.45f) / 0.6f);
                t = floorf(clamp1(t) * 4 + dots(x - gx, y - gy, 9) * 0.9f) / 4 * 0.92f;
                s = s > t ? s : t;
            }
            if (s <= 0)
                continue;
            float k = 0.72f + 0.45f * (l[i] < 0.6f ? l[i] : 0.6f);
            if (open <= 2)
                k = 1.02f;
            const float white[3] = {0.88f * k, 0.94f * k, 1.0f * k};
            for (int j = 0; j < 3; j++)
                c[j] = clamp1(c[j] * (1 - s) + white[j] * s);
            p->snow[i] = pack(c, 1);
        }
    }
    free(l), free(low), free(top), free(end);
}

/* painted bark less gaudy than in the green, so that it is one with the boughs */
static uint32_t weathered(float *c, const float *bark)
{
    float k = lum(c) / fmaxf(lum(bark), 0.05f);
    for (int j = 0; j < 3; j++)
        c[j] = clamp1(0.35f * c[j] + 0.65f * fminf(bark[j] * k, 1.0f));
    return pack(c, 1);
}

/* a felled tree in winter: its stem as painted, boughs instead of the crown. From the foot to the middle of
 * the leaves, in the game's pixels. */
static bool bare_felled(Pic *p, float foot, float end, float lx, float ly)
{
    int w = p->pub.w, h = p->pub.h, W = w * 2, H = h * 2;
    float dx = lx - foot, dy = ly - end, far = sqrtf(dx * dx + dy * dy), from = 0;
    if (far < 12)
        return false;
    dx /= far, dy /= far;
    float bark[3] = {0}, nb = 0;
    for (float t = 4; t < far; t++) {
        int leaves = 0, all = 0;
        for (int j = -3; j <= 3; j++)
            for (int i = -3; i <= 3; i++) {
                int x = (int)(foot + dx * t) + i, y = (int)(end + dy * t) + j;
                float c[3];
                if (x < 0 || y < 0 || x >= w || y >= h || !opaque(p->px[y * w + x]))
                    continue;
                unpack(p->px[y * w + x], c);
                all++;
                if (leaf(c))
                    leaves++;
                else if (lum(c) > 0.08f)
                    bark[0] += c[0], bark[1] += c[1], bark[2] += c[2], nb++;
            }
        if (t > far * 0.35f && leaves * 5 > all * 2)
            break;
        from = t;
    }
    if (nb < 1)
        return false;
    for (int j = 0; j < 3; j++)
        bark[j] = bark[j] / nb * 0.85f;
    uint32_t *over = calloc((size_t)W * H, 4);
    if (!over)
        fatal("out of memory for a picture");
    float fx = foot * 2, fy = end * 2, crown = 0;
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            uint32_t *q = &p->snow[y * W + x];
            float t = ((float)x - fx) * dx + ((float)y - fy) * dy, side = ((float)y - fy) * dx - ((float)x - fx) * dy;
            if (!opaque(*q)) {
                uint32_t a = *q >> 24;
                *q = (*q & 0xffffff) && a > 90 ? 0 : (*q & 0xffffff) | (a * (cloud(x, y, 5, 3) > 0.5f ? 3 : 2) / 6) << 24;
                continue;
            }
            crown = fmaxf(crown, t);
            float c[3];
            unpack(*q, c);
            if (leaf(c) || t > from * 2 || fabsf(side) > 18 + fmaxf(0, 40 - t))
                *q = 0;
            else
                *q = weathered(c, bark);
        }
    Bough t = {p->snow, over, W, H, fy, crown, 700u + (uint32_t)p->species * 31u, bark, fabsf(bark[0] - bark[2]) < 0.10f && lum(bark) > 0.28f};
    bough(&t, fx + dx * (from * 2 - 3), fy + dy * (from * 2 - 3), atan2f(dy, dx) + (dx > 0 ? 0.2f : -0.2f), (crown - from * 2) * 0.32f, fminf(fmaxf(crown * 0.09f, 3), 16), 5);
    for (int i = 0; i < W * H; i++)
        if (over[i])
            p->snow[i] = over[i];
    free(over);
    return true;
}

/* a tree in leaf becomes its trunk and boughs of our own; false when it stands no more */
static bool bare(Pic *p)
{
    int w = p->pub.w, h = p->pub.h, W = w * 2, H = h * 2;
    int x0 = w, x1 = 0, y0 = h, y1 = 0, nleaf = 0, nop = 0;
    float leaves_y = 0, leaves_x = 0;
    for (int i = 0; i < w * h; i++) {
        if (!opaque(p->px[i]))
            continue;
        float c[3];
        unpack(p->px[i], c);
        int x = i % w, y = i / w;
        x0 = x < x0 ? x : x0, x1 = x > x1 ? x : x1, y0 = y < y0 ? y : y0, y1 = y > y1 ? y : y1;
        nop++;
        if (leaf(c))
            nleaf++, leaves_y += (float)y, leaves_x += (float)x;
    }
    int tall = y1 - y0 + 1;
    if (nop < 60 || nleaf < nop / 5)
        return false;
    leaves_y /= (float)nleaf, leaves_x /= (float)nleaf;
    /* the trunk: what is no leaf in the lowest rows */
    float foot = 0, foot_n = 0, wide = 0;
    int fx0 = w, fx1 = 0;
    for (int y = y1 - tall / 7; y <= y1; y++)
        for (int x = x0; x <= x1; x++)
            if (opaque(p->px[y * w + x])) {
                float c[3];
                unpack(p->px[y * w + x], c);
                if (leaf(c))
                    continue;
                foot += (float)x, foot_n++;
                fx0 = x < fx0 ? x : fx0, fx1 = x > fx1 ? x : fx1;
            }
    foot /= fmaxf(foot_n, 1), wide = (float)(fx1 - fx0 + 1);
    /* felled: the crown lies beside the stump */
    if (tall >= 26 && fabsf(leaves_x - foot) > 0.30f * (float)tall)
        return bare_felled(p, leaves_x > foot ? (float)fx0 + 12 : (float)fx1 - 12, (float)y1 - 8, leaves_x, leaves_y);
    /* felled: nothing between the stump and the crown */
    for (int y = y1 - tall / 3; y < y1; y++) {
        int n = 0;
        for (int x = (int)(foot - wide / 2) - 3; x <= (int)(foot + wide / 2) + 3; x++)
            n += x >= 0 && x < w && y >= 0 && opaque(p->px[y * w + x]);
        if (!n)
            return false;
    }
    if (tall < 26 || leaves_y > (float)y0 + 0.62f * (float)tall || wide > 0.62f * (float)(x1 - x0 + 1))
        return false;
    /* the same boughs for all pictures of one tree, which differ by a pixel or two */
    static struct { int species, tall; } seen[96];
    static int nseen;
    static SDL_SpinLock spin;
    int size = tall;
    SDL_LockSpinlock(&spin);
    for (int i = 0; i < nseen; i++)
        if (seen[i].species == p->species && abs(seen[i].tall - tall) <= 4)
            size = seen[i].tall;
    if (size == tall && nseen < 96)
        seen[nseen].species = p->species, seen[nseen++].tall = tall;
    SDL_UnlockSpinlock(&spin);

    float hh = (float)size * 2, fy = (float)y1 * 2 + 1, fx = foot * 2 + 0.5f;
    /* bark in the trunk's own colour */
    float bark[3] = {0}, nb = 0;
    for (int y = y1 - tall / 3; y <= y1; y++)
        for (int x = (int)foot - 5; x <= (int)foot + 5; x++)
            if (x >= 0 && x < w && y >= 0 && opaque(p->px[y * w + x])) {
                float c[3];
                unpack(p->px[y * w + x], c);
                if (!leaf(c) && lum(c) > 0.08f)
                    bark[0] += c[0], bark[1] += c[1], bark[2] += c[2], nb++;
            }
    if (nb < 1)
        bark[0] = 0.35f, bark[1] = 0.23f, bark[2] = 0.14f, nb = 1;
    for (int j = 0; j < 3; j++)
        bark[j] = bark[j] / nb * 0.85f;
    bool birch = fabsf(bark[0] - bark[2]) < 0.10f && lum(bark) > 0.28f;
    float grey = lum(bark);
    for (int j = 0; j < 3; j++)
        bark[j] = bark[j] * 0.8f + grey * 0.2f;

    float line = fy - hh * 0.30f;               /* below it the trunk stays as painted */
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            uint32_t *q = &p->snow[y * W + x];
            if (!opaque(*q)) {
                /* a thinner shadow, in patches */
                uint32_t a = *q >> 24;
                if ((float)y < line + 8 && (*q & 0xffffff) && a > 90) {
                    *q = 0;         /* the leaves' soft outline */
                    continue;
                }
                a = a * (cloud(x, y, 5, 3) > 0.5f ? 3 : 2) / 6;
                *q = (*q & 0xffffff) | a << 24;
                continue;
            }
            float c[3];
            unpack(*q, c);
            float ragged = 5 * dots(x, 1, 8);
            if (leaf(c)) {
                float k = lum(c) * 1.5f / fmaxf(grey, 0.05f);
                for (int j = 0; j < 3; j++)
                    c[j] = clamp1(bark[j] * k);
                *q = pack(c, 1);
            } else {
                *q = weathered(c, bark);
            }
            if ((float)y < line + ragged || fabsf((float)x - fx) > wide * 0.75f + 5)
                *q = 0;
        }
    uint32_t *over = calloc((size_t)W * H, 4);
    if (!over)
        fatal("out of memory for a picture");
    /* as thick as the painted trunk where it is slimmest below its end */
    int left = 0, right = W, from = (int)line + 5, until = (int)(line + hh * 0.13f);
    for (int y = from < 0 ? 0 : from; y < until && y < H; y++) {
        int a = (int)fx, b;
        for (int d = 0; d < 12 && !opaque(p->snow[y * W + a]); d++)
            a = (int)fx + (d & 1 ? d / 2 + 1 : -d / 2 - 1), a = a < 0 ? 0 : a >= W ? W - 1 : a;
        if (!opaque(p->snow[y * W + a]))
            continue;
        for (b = a; b + 1 < W && opaque(p->snow[y * W + b + 1]); b++)
            ;
        for (; a > 0 && opaque(p->snow[y * W + a - 1]); a--)
            ;
        if (b - a < right - left)
            left = a, right = b;
    }
    bool found = right - left < W;
    float thick = found ? (float)(right - left + 1) : hh * 0.045f, sx = found ? (float)(left + right) / 2 : fx;
    thick = fminf(fmaxf(thick, fmaxf(2, hh * 0.03f)), hh * 0.085f);
    /* what is left of the crown beside it goes, or it would be a brim around the trunk */
    for (int y = (int)line < 0 ? 0 : (int)line; y < (int)(line + hh * 0.17f) && y < H; y++)
        for (int x = 0; x < W; x++)
            if (opaque(p->snow[y * W + x]) && fabsf((float)x - sx) > thick / 2 + 1 + ((float)y - line) * 0.22f + 2 * dots(x / 2, y / 3, 6))
                p->snow[y * W + x] = 0;
    Bough t = {p->snow, over, W, H, fy, hh, 300u + (uint32_t)p->species * 31u + (uint32_t)size, bark, birch};
    bough(&t, sx, line + hh * 0.05f, -1.5708f + uni(&t.seed, -0.08f, 0.08f), hh * 0.20f, thick, hh > 130 ? 6 : hh > 80 ? 5 : 4);
    for (int i = 0; i < W * H; i++)
        if (over[i])
            p->snow[i] = over[i];
    free(over);
    return true;
}

/* what a geologist found: sulfur's sign is the one that gets lost, its yellow is close to grass and dry leaves */
static void sulfur_sign(Pic *p)
{
    if (p->pub.kind != SPRITE_DECO || !SULFUR_SIGN(p->species))
        return;
    for (int i = 0; i < p->pub.w * p->pub.h * 4; i++) {
        float c[3], l;
        unpack(p->hd[i], c);
        if (!opaque(p->hd[i]) || c[1] < c[0] * 0.8f || c[1] < c[2] * 1.3f)
            continue;
        l = lum(c) * 1.35f;
        const float yellow[3] = {l * 1.12f, l * 1.02f, l * 0.06f};
        for (int j = 0; j < 3; j++)
            c[j] = clamp1(yellow[j]);
        p->hd[i] = pack(c, 1);
    }
}

/* A banner over a tower or castle says whose it is: snow would hide the colour. It is the one small, full patch of strong
 * colour near the top; roofs are wider. */
static void bare_banner(Pic *p)
{
    int W = p->pub.w * 2, H = p->pub.h * 2, top = H * 3 / 10;
    uint8_t *m = calloc((size_t)W, (size_t)H);
    int *label = malloc((size_t)W * H * sizeof *label);
    Blob b[64];
    if (!m || !label)
        fatal("out of memory for a picture");
    for (int i = 0; i < W * H; i++) {
        float c[3];
        unpack(p->hd[i], c);
        m[i] = opaque(p->hd[i]) && fmaxf(c[0], fmaxf(c[1], c[2])) - fminf(c[0], fminf(c[1], c[2])) > 0.40f;
    }
    int n = blobs(m, W, H, label, b, 64);
    for (int k = 0; k < n; k++) {
        int w = b[k].x1 - b[k].x0 + 1, h = b[k].y1 - b[k].y0 + 1;
        if (b[k].y0 > top || w < 24 || w > 64 || h < 24 || h > 76 || b[k].n * 2 < w * h)
            continue;
        for (int y = b[k].y0; y <= b[k].y1; y++)
            memcpy(p->snow + y * W + b[k].x0, p->hd + y * W + b[k].x0, (size_t)w * 4);
    }
    free(m), free(label);
}

/* The roof next to a mill's sails, where roof_of does not know it, and through a fisher's net, by its colour: straw is yellow where the sails' wood
 * is redder and their cloth grey, and a net is grey, too. */
static bool roof_there(const uint32_t *px, int stride, int species)
{
    int near = 0;
    for (int j = -1; j <= 1; j++)
        for (int i = -1; i <= 1; i++) {
            float c[3];
            unpack(px[j * stride + i], c);
            bool on = species == WINDMILL ? c[0] > 0.45f && c[2] < 0.45f * c[0] && c[1] > 0.56f * c[0] + 0.44f * c[2] && c[1] <= c[0] * 1.02f : c[2] < 0.6f * SDL_max(c[0], c[1]);
            if (!i && !j && !on && species == FISHERHUT)
                return false;
            near += on;
        }
    return near > (species == WINDMILL ? 4 : 1);
}

static bool behind(const Pic *p, int at)
{
    int w = p->pub.w, x = at % w, y = at / w, near = 0;
    if (p->back) {
        for (int j = -1; j <= 1 && x > 0 && y > 0 && x < w - 1 && y < p->pub.h - 1; j++)
            for (int i = -1; i <= 1; i++)
                near += p->px[at + j * w + i] == p->back[at + j * w + i];
        return near > 6 && p->px[at] == p->back[at];
    }
    return (p->species == WINDMILL || p->species == FISHERHUT) && x > 0 && y > 0 && x < w - 1 && y < p->pub.h - 1 && roof_there(p->px + at, w, p->species);
}

/* The wind drives snow against one side of a cactus: it sticks between the spines there, in patches. */
static void blown_on(Pic *p)
{
    int W = p->pub.w * 2, H = p->pub.h * 2;
    for (int y = 0; y < H; y++)
        for (int x = 0, in = 0; x < W; x++) {
            uint32_t *q = &p->snow[y * W + x];
            in = opaque(*q) ? in + 1 : 0;
            float n = 0.75f * cloud(x / 2 + 500, y + 500, 9, 41) + 0.25f * dots(x, y, 43), c[3];
            if (!in || (float)in > 7 * (n - 0.30f) / 0.35f)
                continue;
            unpack(*q, c);
            float k = in == 1 ? 0.80f : 0.98f - 0.03f * (float)in;
            const float white[3] = {0.88f * k, 0.94f * k, k};
            for (int j = 0; j < 3; j++)
                c[j] = clamp1(0.12f * c[j] + 0.88f * white[j]);
            *q = pack(c, 1);
        }
}

/* The game's timber frames are black on the side away from the light; beside a scaffold in full colour that looks
 * burnt. They get the dark brown of wood in the shade, where wood is near and not stone; the outline stays. */
static void shaded_timber(Pic *p)
{
    int W = p->pub.w * 2, H = p->pub.h * 2;
    int (*sum)[2] = calloc((size_t)(W + 1) * (H + 1), sizeof *sum);
    if (!sum)
        fatal("out of memory for a picture");
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            float c[3];
            unpack(p->hd[y * W + x], c);
            bool lit = opaque(p->hd[y * W + x]) && SDL_max(c[0], c[1]) > 0.24f, wood = c[0] > 1.35f * c[2] && c[0] >= c[1];
            for (int k = 0; k < 2; k++)
                sum[(y + 1) * (W + 1) + x + 1][k] = (lit && wood == !k) + sum[y * (W + 1) + x + 1][k] + sum[(y + 1) * (W + 1) + x][k] - sum[y * (W + 1) + x][k];
        }
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            uint32_t *q = &p->hd[y * W + x];
            float c[3], v, near[2];
            unpack(*q, c);
            v = SDL_max(c[0], SDL_max(c[1], c[2]));
            if (!opaque(*q) || v > 0.40f)
                continue;
            int x0 = SDL_max(x - 9, 0), x1 = SDL_min(x + 10, W), y0 = SDL_max(y - 9, 0), y1 = SDL_min(y + 10, H);
            for (int k = 0; k < 2; k++)
                near[k] = (float)(sum[y1 * (W + 1) + x1][k] - sum[y0 * (W + 1) + x1][k] - sum[y1 * (W + 1) + x0][k] + sum[y0 * (W + 1) + x0][k]);
            bool rim = !x || !y || x == W - 1 || y == H - 1 || !opaque(q[-1]) || !opaque(q[1]) || !opaque(q[-W]) || !opaque(q[W]);
            float much = (near[0] + 6) / (near[0] + 2.5f * near[1] + 6) * (rim ? 0.45f : 1);
            /* its grain runs up the beams */
            float to = 0.19f + 0.525f * v + 0.05f * (cloud(x + 300, y / 5 + 300, 3, 61) - 0.5f);
            const float brown[3] = {to, 0.60f * to, 0.33f * to};
            for (int k = 0; k < 3; k++)
                c[k] += (SDL_max(brown[k], c[k]) - c[k]) * much;
            *q = pack(c, 1);
        }
    free(sum);
}

static void winter_picture(Pic *p)
{
    int W = p->pub.w * 2, H = p->pub.h * 2, kind = p->pub.kind;
    if (p->boxes)
        flower_boxes(p);
    if (kind != SPRITE_TREE && kind != SPRITE_BUILDING && kind != SPRITE_DECO && kind != SPRITE_STONE && kind != SPRITE_PLANT) {
        put_lights(p, NULL);
        return;
    }
    if (p->part.w && !SDL_GetAtomicInt(&snows)) {
        /* for a few tiles of a house: they are made again when winter comes near */
        p->green = true;
        put_lights(p, NULL);
        return;
    }
    p->snow = malloc((size_t)W * H * 4);
    if (!p->snow)
        fatal("out of memory for a picture");
    memcpy(p->snow, p->hd, (size_t)W * H * 4);
    if (p->bare || (kind == SPRITE_TREE && !CONIFER(p->species) && bare(p))) {
        put_lights(p, NULL);
        return;
    }
    if ((kind == SPRITE_DECO && !SIGN(p->species)) || kind == SPRITE_PLANT)
        /* greens dry up, so that they do not shine out of the snow */
        for (int i = 0; i < W * H; i++) {
            float c[3], l;
            unpack(p->hd[i], c);
            if (!opaque(p->hd[i]))
                continue;
            l = lum(c);
            if (!leaf(c)) {
                /* ripe corn and dry blades: paler, too */
                for (int j = 0; j < 3; j++)
                    c[j] = clamp1(0.55f * c[j] + 0.45f * l + 0.03f);
                p->snow[i] = pack(c, 1);
                continue;
            }
            const float dry[3] = {1.18f, 1.08f, 0.88f};
            for (int j = 0; j < 3; j++)
                c[j] = clamp1(0.25f * c[j] + 0.75f * l * dry[j] + 0.06f);
            p->snow[i] = pack(c, 1);
        }
    uint8_t *what = NULL;
    uint32_t *hd = p->hd;
    bool bush = kind == SPRITE_DECO && BUSH(p->species), cactus = kind == SPRITE_DECO && CACTUS(p->species);
    p->hd = kind == SPRITE_DECO || kind == SPRITE_PLANT ? p->snow : p->hd;
    if (kind != SPRITE_BUILDING)
        dust(p, kind == SPRITE_TREE || bush ? 1.15f : 0, cactus ? 11 : kind == SPRITE_TREE || bush ? 5 : 4);
    else if (!(what = house_snow(p)))
        dust(p, W * H < 24000 ? 0 : 0.56f, 4);
    p->hd = hd;
    if (cactus)
        blown_on(p);
    if (kind == SPRITE_BUILDING && p->species >= 45 && p->species <= 48)
        bare_banner(p);
    if (kind == SPRITE_BUILDING)
        /* nor on a warm window */
        for (int i = 0; i < W * H; i++) {
            int at = i / W / 2 * p->pub.w + i % W / 2;
            if ((p->moves && p->moves[at] && !(what && (what[at] & ~COVERED) >= ROOF && behind(p, at))) || (p->code && p->code[at] && !(what && what[at] & COVERED)))
                p->snow[i] = p->hd[i];
        }
    for (int i = 0; what && i < p->pub.nlights; i++) {
        SharpLight *l = &p->pub.lights[i];
        if (l->what == LIGHT_PANE && what[(l->y + l->h / 2) * p->pub.w + l->x + l->w / 2] & COVERED)
            l->what = LIGHT_ROOF;
    }
    put_lights(p, what);
    free(what);
}
