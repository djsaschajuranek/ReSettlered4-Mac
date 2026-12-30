/* gpu.c: a scaffold, painted as the game's own houses were: solid timber with depth, one light from the upper left,
 * grain, dark joints, and shade on what lies behind. Lengths are in the game's pixels, the picture has FINE_WOOD
 * times as many. Larger depths are nearer to us. */
#define FINE_WOOD 2
#define WOOD_EDGE 60        /* room round the house's own picture */
/* deep: -1 nothing, SHADE_ONLY the ground in the shade of what stands on it, by c[0] */
#define SHADE_ONLY -100.0f
typedef struct { int w, h, W, H; float *deep; float (*c)[3]; float snow; } Wood;

static float wood_rnd(int x, int y, uint32_t s)
{
    uint32_t v = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + s * 2246822519u;
    v = (v ^ v >> 13) * 1274126177u;
    return (float)((v ^ v >> 16) & 0xffff) / 65535;
}

static uint32_t wood_mix(uint32_t s) { s = (s ^ s >> 15) * 2246822519u; return (s ^ s >> 13) * 3266489917u >> 4; }

static float wood_noise(float x, float y, uint32_t s)
{
    int i = (int)floorf(x), j = (int)floorf(y);
    float a = x - (float)i, b = y - (float)j;
    a = a * a * (3 - 2 * a), b = b * b * (3 - 2 * b);
    return (wood_rnd(i, j, s) * (1 - a) + wood_rnd(i + 1, j, s) * a) * (1 - b) + (wood_rnd(i, j + 1, s) * (1 - a) + wood_rnd(i + 1, j + 1, s) * a) * b;
}

/* from the dark of a joint to the edge the sun catches */
static void wood_tone(const float base[3], float l, float out[3])
{
    static const float dark[3] = {0.070f, 0.030f, 0.010f}, sun[3] = {0.96f, 0.68f, 0.30f};
    l = SDL_clamp(l, 0, 1.25f);
    for (int k = 0; k < 3; k++)
        out[k] = l < 0.62f ? dark[k] + (base[k] - dark[k]) * l / 0.62f : base[k] + (sun[k] - base[k]) * (l - 0.62f) * 0.85f;
}

static void wood_put(Wood *w, int x, int y, float deep, const float c[3])
{
    int at = y * w->W + x;
    if (deep >= w->deep[at])
        w->deep[at] = deep, memcpy(w->c[at], c, sizeof w->c[at]);
}

static const float OAK[3] = {0.54f, 0.29f, 0.08f}, PINE[3] = {0.60f, 0.37f, 0.12f}, RED_WOOD[3] = {0.50f, 0.21f, 0.05f}, ROPE[3] = {0.62f, 0.49f, 0.28f};

/* Weather: stains, and here and there a board gone grey. x runs along the wood, in fine pixels. */
static void weathered(float c[3], float x, float y, uint32_t seed)
{
    const float grey = 0.42f * wood_rnd((int)(seed % 997), 3, 17) * wood_noise(x * 0.03f, y * 0.12f, seed + 13);
    const float l = 0.76f + 0.46f * wood_noise(x * 0.045f, y * 0.22f, seed + 23), mean = (c[0] + c[1] + c[2]) / 3;
    for (int k = 0; k < 3; k++)
        c[k] = (c[k] + (mean * (1.06f - 0.05f * (float)k) - c[k]) * grey) * l;
}

/* a round timber from a to b; r its half width */
static void timber(Wood *w, float x0, float y0, float d0, float x1, float y1, float d1, float r, const float base[3], uint32_t seed)
{
    float f = FINE_WOOD, ax = (x0 + WOOD_EDGE) * f, ay = (y0 + WOOD_EDGE) * f, bx = (x1 + WOOD_EDGE) * f, by = (y1 + WOOD_EDGE) * f, R = r * f;
    float dx = bx - ax, dy = by - ay, l = SDL_max(sqrtf(dx * dx + dy * dy), 0.01f), ux = dx / l, uy = dy / l, nx = -uy, ny = ux;
    bool rope = base == ROPE;
    for (int y = SDL_max(0, (int)(SDL_min(ay, by) - R - 2)); y < SDL_min(w->H, (int)(SDL_max(ay, by) + R + 3)); y++)
        for (int x = SDL_max(0, (int)(SDL_min(ax, bx) - R - 2)); x < SDL_min(w->W, (int)(SDL_max(ax, bx) + R + 3)); x++) {
            float px = (float)x + 0.5f - ax, py = (float)y + 0.5f - ay, t = px * ux + py * uy, a = px * nx + py * ny;
            /* no trunk is quite straight or quite round */
            a += rope ? 0 : R * 0.16f * sinf(t * 0.035f + (float)(seed % 17)) + R * 0.10f * sinf(t * 0.13f + (float)(seed % 5));
            float q = a / (R * (1 - 0.10f * t / l));
            if (t < 0 || t > l || fabsf(q) >= 1)
                continue;
            float h = sqrtf(1 - q * q), li = -0.60f * q * nx - 0.72f * q * ny + 0.46f * h;
            float round_ = asinf(q) * 2.2f, grain = wood_noise(t * 0.055f, round_ * R * 0.55f, seed) * 0.6f + wood_noise(t * 0.16f, round_ * R * 0.9f, seed + 7) * 0.4f, c[3];
            float tone = 0.32f + 0.62f * li + 0.62f * (grain - 0.5f);
            if (grain < 0.33f)
                tone -= 0.22f;      /* a crack along the grain */
            float knot = wood_noise(t * 0.07f, round_ * 0.9f, seed + 31);
            tone -= rope ? 0 : 0.35f * SDL_clamp((knot - 0.80f) * 9, 0, 1);
            if (rope)
                tone = 0.42f + 0.40f * li + (fmodf(t + a * 0.7f + 40, 3.2f) < 1.1f ? -0.30f : 0.10f);
            wood_tone(base, tone, c);
            if (!rope)
                weathered(c, t, round_ * R, seed);
            /* snow lies on what looks up */
            float up = -q * ny;
            if (w->snow > 0 && up > 0.95f - 0.75f * w->snow + 0.4f * (wood_noise(t * 0.12f, 3, seed) - 0.5f))
                c[0] = 0.88f, c[1] = 0.93f, c[2] = 1;
            wood_put(w, x, y, (d0 + (d1 - d0) * t / l) * f + R * h, c);
        }
}

#include "house_plan.h"
typedef struct { float x, base, top; } Post;
typedef struct Side Side;
static bool past_cut(const Side *s, float x, float y);

/* A floor to walk on between two poles: four rows of long boards along the wall, seen from above, light on top and dark
 * at the edge towards us. Their ends and joints run as the other wall of the house does, aside to the left by aside at
 * the edge (to the right below 0); that makes them lie flat. open: an end no other floor meets, 1 the left, 2 the right.
 * laid: how much is done. side: whose floor it is, up above the ground; NULL for a floor alone. */
static void floor_boards(Wood *w, float x0, float y0, float x1, float y1, float deep, float aside, int open, float laid, uint32_t seed, const Side *side, float up)
{
    enum { ROWS = 4 };
    static const float *const woods[4] = {PINE, OAK, PINE, PINE};
    const float f = FINE_WOOD, slope = (y1 - y0) / SDL_max(x1 - x0, 0.01f), row = deep / ROWS, wide = row * f - 1;
    const float from = x0 - (open & 1 ? 3 + SDL_max(aside, 0) : 0), to = x1 + (open & 2 ? 3 + SDL_max(-aside, 0) : 0);
    for (int k = 0; k < ROWS && laid > 0.2f * (float)(k + 1); k++) {
        const uint32_t one = seed + (uint32_t)k;
        const float left = open & 1 ? 0 : -99, right = x1 - x0 + (open & 2 ? 0 : 99), thick = k == ROWS - 1 ? 2.6f * f : 1;
        const float joint = (k + seed) % 3 ? 9999 : (x1 - x0) * 0.5f;       /* over the timber in the middle */
        for (int x = SDL_max(0, (int)((from + WOOD_EDGE) * f)); x < SDL_min(w->W, (int)((to + WOOD_EDGE) * f)); x++) {
            const float px = ((float)x + 0.5f) / f - WOOD_EDGE;
            float top = (y0 + slope * (px - x0) + (float)k * row + 0.4f + WOOD_EDGE) * f;
            top += 0.5f * sinf(px * 0.1f + (float)(one % 9));
            for (int y = SDL_max(0, (int)top); y < SDL_min(w->H, (int)(top + wide + thick) + 1); y++) {
                const float v = (float)y + 0.5f - top, u = px + aside * SDL_clamp(((float)k * row + SDL_min(v, wide) / f) / deep, 0, 1) - x0;
                if (v < 0 || v > wide + thick || u < left || u > right || (side && past_cut(side, px, ((float)y + 0.5f) / f - WOOD_EDGE + up)))
                    continue;
                const bool face = v > wide, second = u > joint;
                const uint32_t it = one + (second ? 50 : 0);
                const float end = SDL_min(fabsf(u - joint), SDL_min(u - left, right - u)) * f, a = u * f;
                const float grain = wood_noise(a * 0.05f, v * 0.75f, it) * 0.6f + wood_noise(a * 0.17f, v * 1.2f, it + 3) * 0.4f;
                float c[3], tone = face ? 0.15f + 0.20f * (grain - 0.5f) : 0.68f + 0.72f * (grain - 0.5f) + 0.22f * (wood_rnd((int)(it % 991), 5, 3) - 0.5f);
                tone += !face && wide - v < 1.1f && k == ROWS - 1 ? 0.18f : 0;       /* the outer edge catches the light */
                tone -= end < 1.5f ? 0.55f : 0;
                tone += !face && end > 1.5f && end < 3 ? 0.14f : 0;
                /* a nail at each end */
                if (!face && fabsf(end - 6) < 1.1f && fabsf(v - wide * 0.5f) < 1.1f)
                    tone = 0.08f;
                tone -= !face && v < 1 ? 0.30f : 0;       /* the gap to the board before it */
                wood_tone(woods[(wood_mix(it * 131) >> 3) & 3], tone, c);
                weathered(c, a, v, it);
                if (!face && w->snow > 0 && wood_noise(a * 0.09f, v * 0.3f + (float)(it % 99), it) < w->snow * 1.05f - 0.12f)
                    c[0] = 0.87f, c[1] = 0.92f, c[2] = 1;
                wood_put(w, x, y, ((float)k * row + SDL_min(v / f, row)) * f + 0.6f, c);
            }
        }
    }
}

/* The stone of the houses' own walls: dark for the most part, with pale edges and stains of moss. l the light on it, one
 * the stone's own number, x, y its pixels. */
static void rough_stone(float c[3], float l, int one, float x, float y)
{
    static const float tint[4][3] = {{0.53f, 0.50f, 0.41f}, {0.47f, 0.47f, 0.42f}, {0.56f, 0.51f, 0.39f}, {0.45f, 0.46f, 0.44f}};
    const float *t = tint[(int)(wood_rnd(one, 1, 71) * 3.99f)], big = wood_noise(x * 0.13f, y * 0.17f, 72), small = wood_noise(x * 0.42f, y * 0.46f, 73);
    const float crack = fabsf(wood_noise(x * 0.10f + (float)(one % 13) * 3, y * 0.12f, 74) - 0.5f), moss = SDL_clamp((wood_noise(x * 0.055f, y * 0.075f, 75) - 0.60f) * 5, 0, 1);
    l *= (0.72f + 0.56f * wood_rnd(one, 2, 76)) * (0.60f + 0.42f * big + 0.38f * small + 0.16f * (wood_rnd((int)x, (int)y, 77) - 0.5f));
    l *= crack < 0.022f ? 0.55f : 1;
    /* pale where the light is, greenish and cool in the shade */
    const float pale = SDL_clamp((l - 0.80f) * 1.3f, 0, 1), cool = SDL_clamp((0.7f - l) * 0.8f, 0, 0.35f);
    for (int k = 0; k < 3; k++) {
        static const float sun[3] = {0.72f, 0.67f, 0.49f}, green[3] = {0.36f, 0.42f, 0.17f}, shade[3] = {0.40f, 0.45f, 0.42f};
        float b = t[k] + (sun[k] - t[k]) * pale;
        b += (shade[k] - b) * cool, b += (green[k] - b) * moss * 0.5f;
        c[k] = b * SDL_clamp(l, 0.05f, 1.16f);
    }
}

/* a sack, a stone: anything round that lies about */
static void lump(Wood *w, float x, float y, float d, float rx, float ry, const float base[3], uint32_t seed)
{
    float f = FINE_WOOD, cx = (x + WOOD_EDGE) * f, cy = (y + WOOD_EDGE) * f;
    for (int j = SDL_max(0, (int)(cy - ry * f)); j <= SDL_min(w->H - 1, (int)(cy + ry * f)); j++)
        for (int i = SDL_max(0, (int)(cx - rx * f)); i <= SDL_min(w->W - 1, (int)(cx + rx * f)); i++) {
            float a = ((float)i + 0.5f - cx) / (rx * f), b = ((float)j + 0.5f - cy) / (ry * f), q = a * a * a * a + b * b * b * b;
            if (q >= 1)
                continue;
            float h = sqrtf(1 - q), l = 0.50f - 0.34f * a - 0.44f * b * fabsf(b) + 0.16f * h + 0.35f * (wood_noise((float)i * 0.35f, (float)j * 0.35f, seed) - 0.5f), c[3];
            for (int k = 0; k < 3; k++)
                c[k] = base[k] * SDL_clamp(l * 1.35f, 0.10f, 1.35f);
            if (w->snow > 0.4f && b < -0.35f)
                c[0] = 0.88f, c[1] = 0.93f, c[2] = 1;
            wood_put(w, i, j, (d + rx * 0.5f * h) * f, c);
        }
}

/* a squared stone on corner, x, y the middle of its top: light on top, darkest to the right */
static void stone_block(Wood *w, float x, float y, float d, float ax, float ay, float thick, uint32_t seed)
{
    const float f = FINE_WOOD;
    for (int j = SDL_max(0, (int)((y - 2 * ay + WOOD_EDGE) * f)); j < SDL_min(w->H, (int)((y + 2 * ay + thick + WOOD_EDGE) * f) + 1); j++)
        for (int i = SDL_max(0, (int)((x - 2 * ax + WOOD_EDGE) * f)); i < SDL_min(w->W, (int)((x + 2 * ax + WOOD_EDGE) * f) + 1); i++) {
            const float px = ((float)i + 0.5f) / f - WOOD_EDGE - x, py = ((float)j + 0.5f) / f - WOOD_EDGE - y;
            const float u = (px / ax + py / ay) / 2, v = (py / ay - px / ax) / 2, side = 2 * ay * (1 - fabsf(px) / (2 * ax));
            const bool top = fabsf(u) < 1 && fabsf(v) < 1;
            if (!top && (fabsf(px) >= 2 * ax || py < 0 || py > side + thick))
                continue;
            float l = top ? 1.25f : px < 0 ? 0.88f : 0.52f, c[3];
            if (top ? fabsf(u) > 0.84f || fabsf(v) > 0.84f : py > side + thick - 0.5f || fabsf(px) > 2 * ax - 0.4f)
                l *= 0.45f;
            rough_stone(c, l, (int)(seed % 9973), (float)i, (float)j);
            for (int k = 0; k < 3; k++)
                c[k] = top && w->snow > 0.4f ? 0.88f + 0.05f * (float)k : c[k];
            wood_put(w, i, j, d * f, c);
        }
}

/* what they build with, 16 long at most, on a floor that runs along slope */
static void wood_goods(Wood *w, float x, float y, float d, float slope, uint32_t seed)
{
    static const float grey[3] = {0.46f, 0.45f, 0.39f}, sack[3] = {0.78f, 0.66f, 0.44f}, lime[3] = {0.90f, 0.88f, 0.80f};
    const float to = slope < 0 ? 1 : -1;       /* towards us on this floor */
    if (seed % 7 < 2) {
        /* boards, five in two layers, freshly sawn */
        static const float fresh[2][3] = {{0.95f, 0.74f, 0.38f}, {0.86f, 0.62f, 0.28f}};
        d += 6;
        for (int k = 0; k < 5; k++) {
            float q = (float)(k % 3) + (k > 2 ? 0.5f : 0), up = k > 2 ? 1.8f : 0, a = x + to * q * 2 + (float)(wood_mix(seed + (uint32_t)k) % 4), e = a + 14, b = y - 1.5f + q * 1.9f - up;
            timber(w, a, b + (a - x) * slope, d + q + up, e, b + (e - x) * slope, d + q + up, 1.25f, fresh[k & 1], seed + (uint32_t)k * 9);
        }
        return;
    }
    if (seed % 7 < 3) {
        /* three trunks, their pale ends towards us */
        static const float cut[3] = {0.95f, 0.74f, 0.42f}, bark[3] = {0.40f, 0.24f, 0.11f};
        d += 6;
        for (int k = 0; k < 3; k++) {
            float q = k == 2 ? 0.5f : (float)k, up = k == 2 ? 3.2f : 0, a = x + to * q * 3.4f + 1, e = a + 14, b = y - 2.5f + q * 2.6f - up, end = slope > 0 ? e : a;
            timber(w, a, b + (a - x) * slope, d + q * 2 + up, e, b + (e - x) * slope, d + q * 2 + up, 2.1f, bark, seed + (uint32_t)k * 5);
            lump(w, end, b + (end - x) * slope, d + q * 2 + up + 2, 1.5f, 2.0f, cut, seed);
        }
        return;
    }
    /* what stands beside another stands along the floor, not level */
    seed /= 7;
    if (seed % 5 < 4) {
        /* cut stones: two rows, and what is left of a second layer */
        const float ax = 2.2f, ay = 2.2f * SDL_clamp(fabsf(slope), 0.4f, 0.7f), thick = 3.4f;
        const int upper = 2 + (int)(wood_mix(seed + 3) % 3);
        for (int k = 0; k < 8 + upper; k++) {
            const int up = k > 7, row = up ? 1 - (k - 8) / 3 : k / 4;
            const float along = 2 + (float)(up ? (k - 8) % 3 : k % 4) * 2 * ax + (up ? ax : 0) + to * (float)row * 2 * ax;
            stone_block(w, x + along, y - 5.5f + (2 + (float)(up ? (k - 8) % 3 : k % 4) * 2 * ax + (up ? ax : 0)) * slope + (float)row * 2 * ay - (float)up * thick, d + 4 + (float)(row + up * 3), ax - 0.15f, ay, thick, seed + (uint32_t)k);
        }
        return;
    }
    seed /= 5;
    if (seed % 3 == 0) {
        for (int k = 0; k < 4; k++) {
            float along = k == 3 ? 3.2f : (float)(k % 2) * 5.6f + (k == 2 ? 2.4f * to : 0), out = k == 2 ? 2.6f : 0;
            lump(w, x + 3 + along, y - 1.6f + along * slope + out - (k == 3 ? 3.2f : 0), d + 5 + out + (k == 3 ? 3 : 0), 2.9f, 2.2f, grey, seed + (uint32_t)k);
        }
    } else if (seed % 3 == 1) {
        timber(w, x + 4, y - 6.5f + 4 * slope, d + 5, x + 4, y + 4 * slope, d + 5, 3.6f, RED_WOOD, seed);
        timber(w, x + 0.2f, y - 4.4f + 4 * slope, d + 6.2f, x + 7.8f, y - 4.4f + 4 * slope, d + 6.2f, 0.7f, ROPE, seed);
        lump(w, x + 4, y - 6.6f + 4 * slope, d + 6.4f, 3.2f, 1.2f, lime, seed);
    } else
        for (int k = 0; k < 2; k++)
            lump(w, x + 3 + (float)k * 5.4f, y - 2 + (3 + (float)k * 5.4f) * slope, d + 5 + (float)k, 3.2f, 3.4f, sack, seed + (uint32_t)k);
}

#define TUB_W 22
#define TUB_H 28
static const float IRON[3] = {0.34f, 0.33f, 0.36f};
/* the tub on the hoist's hook, full of stones: staves round an oval, two iron hoops, a rope on either side */
static void wood_tub(Wood *w)
{
    static const float stone[2][3] = {{0.56f, 0.52f, 0.41f}, {0.42f, 0.41f, 0.36f}};      /* the walls' own two tones */
    const float cx = TUB_W / 2.0f, top = 15.5f, foot = 24.5f;
    for (int k = 0; k < 7; k++)
        lump(w, cx - 5.4f + (float)k * 1.8f, top - 0.6f - (float)(k % 2) * 2.0f, 2 + (float)(k % 2) * 0.2f, 1.9f, 1.6f, stone[k * 5 % 7 & 1], 61 + (uint32_t)k);
    for (int k = -4; k <= 4; k++) {
        float u = (float)k / 4.4f, sag = 2.4f * sqrtf(1 - u * u);
        timber(w, cx + u * 8.2f, top + sag - 1, 4 + sag, cx + u * 6.8f, foot + sag - 1, 4 + sag, 1.15f, k % 2 ? OAK : RED_WOOD, 20 + (uint32_t)(k + 4));
    }
    for (int hoop = 0; hoop < 2; hoop++)
        for (int k = -5; k < 5; k++) {
            float y = hoop ? foot - 2.6f : top + 2.4f, wide = hoop ? 7.6f : 8.7f, u = (float)k / 5, v = (float)(k + 1) / 5;
            timber(w, cx + u * wide, y + 2.4f * sqrtf(1 - u * u) - 1, 9, cx + v * wide, y + 2.4f * sqrtf(1 - v * v) - 1, 9, 0.75f, IRON, 3);
        }
    for (int side = -1; side <= 1; side += 2)
        timber(w, cx, 4, 7, cx + (float)side * 7.6f, top + 1, 9, 0.75f, ROPE, 1);
    timber(w, cx, 1, 10, cx, 5, 10, 1.3f, IRON, 4);
}

#define WOOD_FLOOR 34
#define WOOD_DEEP 16

static float line_at(const Spot *f, int n, float x)
{
    int i = 1;
    while (i < n - 1 && x > f[i].x)
        i++;
    return f[i - 1].y + (f[i].y - f[i - 1].y) * SDL_clamp((x - f[i - 1].x) / SDL_max(f[i].x - f[i - 1].x, 1), -0.2f, 1.2f);
}

/* a wall that is a little too low for a floor gets one all the same */
static float wood_top(float high) { return high > 20 ? SDL_max(high, WOOD_FLOOR + 4) : SDL_max(high, 18); }

/* Where the poles stand along the front of a picture, a page's width apart; 0 when it is too small for any. line:
 * where the walls meet the ground from left to right, one pole at each of its corners; without it (feet 0) guessed
 * from the picture. over: how high they work there, else up to where the picture ends. px may be NULL with both. */
static int wood_posts(const uint32_t *px, int page, int w, int h, const Spot *line, int feet, const Spot *over, int tops, Post *out, int room)
{
    enum { FIELD = 44 };
    int foot[1024], roof[1024], from = -1, to = -1, most = 0, n = 0, seen = px ? w : 0;
    if (w > (int)SDL_arraysize(foot))
        return 0;
    for (int x = 0; x < seen; x++) {
        foot[x] = -1, roof[x] = h;
        for (int y = h - 1; y >= 0 && foot[x] < 0; y--)
            if (px[y * page + x] >> 24 > 200)
                foot[x] = y;
        /* a mast or a rope is no wall to work at */
        for (int y = 0; y < foot[x] && roof[x] == h; y++) {
            int solid = 0;
            for (int k = SDL_max(0, x - 5); k <= SDL_min(w - 1, x + 5); k++)
                solid += px[y * page + k] >> 24 > 200;
            if (solid >= 8 && px[y * page + x] >> 24 > 200)
                roof[x] = y;
        }
        roof[x] = SDL_min(roof[x], foot[x]);
        most = SDL_max(most, foot[x] - roof[x]);
    }
    /* what lies about beside the walls gets none */
    for (int x = 0; x < seen; x++)
        if (foot[x] - roof[x] > most * 2 / 5)
            from = from < 0 ? x : from, to = x;
    if (feet > 1) {
        for (int k = 1; k < feet; k++) {
            float a = line[k - 1].x, e = line[k].x;
            int fields = SDL_max(1, (int)((e - a) / FIELD + 0.5f));
            for (int i = k > 1 ? 1 : 0; i <= fields && n < room; i++) {
                float x = a + (e - a) * (float)i / (float)fields, high = (float)h;
                for (int j = SDL_max(0, (int)x - 5); j <= SDL_min(seen - 1, (int)x + 5); j++)
                    high = SDL_min(high, (float)roof[j]);
                float base = line_at(line, feet, x);
                high = tops > 1 ? line_at(over, tops, x) : high;
                out[n++] = (Post){x, SDL_min(base + 1, (float)h), wood_top(base - high)};
            }
        }
        return n;
    }
    if (from < 0 || to - from < 30)
        return 0;
    int corner = from;
    for (int x = from; x <= to; x++)
        if (foot[x] > foot[corner])
            corner = x;
    /* one at the corner the house turns to us, the others from there */
    for (int leg = 0; leg < 2; leg++) {
        int a = leg ? corner : from + 2, e = leg ? to - 2 : corner;
        if (e - a < 18)
            continue;
        int fields = SDL_max(1, (e - a + FIELD / 2) / FIELD);
        for (int i = n ? 1 : 0; i <= fields && n < room; i++)
            out[n++].x = (float)(a + (e - a) * i / fields);
    }
    for (int i = 0; i < n; i++) {
        int low = 0, high = h;
        for (int k = SDL_max(from, (int)out[i].x - 5); k <= SDL_min(to, (int)out[i].x + 5); k++)
            low = SDL_max(low, foot[k]), high = SDL_min(high, roof[k]);
        out[i].base = (float)SDL_min(low + 1, h), out[i].top = wood_top(out[i].base - (float)high);
    }
    return n;
}

/* how high a pole is when they work at reach */
static float wood_tall(const Post *p, int i, float reach, uint32_t id) { return SDL_min(reach + 10, SDL_floorf(p[i].top / WOOD_FLOOR) * WOOD_FLOOR + 19) + (float)(wood_mix(id * 31 + (uint32_t)i) % 5) - 1; }

/* the pole that carries the hoist and the tip of its boom; -1 while there is none */
static int wood_hoist(const Post *p, int n, float reach, uint32_t id, float *x, float *y, float *ground)
{
    int m = 0;
    if (n > 1 && wood_tall(p, n - 1, reach, id) > wood_tall(p, 0, reach, id))
        m = n - 1;       /* at an end: what hangs there must not hit a floor */
    if (n < 2 || reach < WOOD_FLOOR + 4 || wood_tall(p, m, reach, id) < WOOD_FLOOR + 8)
        return -1;
    *ground = p[m].base + WOOD_DEEP, *x = p[m].x + (m * 2 < n ? -19.0f : 19.0f), *y = *ground - wood_tall(p, m, reach, id) - 12;
    return m;
}

/* It leans on the boards between two poles, from one floor up to another. Its rungs run as that wall does and its foot
 * stands off as the other wall runs: only so does it stand in the picture's space. */
static void ladder(Wood *w, const Post *l, const Post *e, float from, float up, float place, uint32_t id)
{
    const float D = WOOD_DEEP;
    float slope = (e->base - l->base) / SDL_max(e->x - l->x, 1), way = slope < 0 ? 1 : -1, high = up - from + (up - from > WOOD_FLOOR ? 14 : 9);
    float off = from > 0 ? 6 : SDL_clamp(high * 0.22f, 9, 18), wide = SDL_min(10.5f, (e->x - l->x) * 0.4f);
    float tx = l->x + (e->x - l->x) * place - wide / 2 - way * 3, ground = l->base + D - from + (tx - l->x) * slope, ty = ground - high, fx = tx + way * off, fy = from > 0 ? l->base - from + (fx - l->x) * slope + D * 0.45f : ground + off * 0.6f;   /* on the boards, not on their edge */
    int rungs = (int)((fy - ty) / 6.8f);
    for (int k = 1; k <= rungs; k++) {
        float u = ((float)k - 0.4f) / (float)rungs, x = fx + (tx - fx) * u, y = fy + (ty - fy) * u;
        timber(w, x, y, D + 9, x + wide, y + wide * slope, D + 9, 1.5f, OAK, 90 + (uint32_t)k);
    }
    timber(w, tx, ty, D + 8, fx, fy, D + 14, 2.0f, PINE, wood_mix(id + 5));
    timber(w, tx + wide, ty + wide * slope, D + 8, fx + wide, fy + wide * slope, D + 14, 2.0f, PINE, wood_mix(id + 6));
}

/* From the wall to the outer edge of the floor between poles i - 1 and i, level and square to the wall: in the picture
 * that runs as the house's other wall does. Straight down, a floor would stand up like a fence. */
static Spot wood_out(const Post *p, int n, int i)
{
    float slope = (p[i].base - p[i - 1].base) / SDL_max(p[i].x - p[i - 1].x, 1), rise = 0, run = 0;
    for (int k = 1; k < n; k++)
        if ((p[k].base - p[k - 1].base) * slope < 0)
            rise += fabsf(p[k].base - p[k - 1].base), run += p[k].x - p[k - 1].x;
    float other = run > 12 ? SDL_clamp(rise / run, 0.35f, 0.85f) : 0.55f;
    float x = -WOOD_DEEP / (fabsf(slope) + other) * SDL_clamp(slope / 0.2f, -1, 1);
    return (Spot){x, WOOD_DEEP + slope * x};
}

/* the same at a pole: at a corner between both walls */
static Spot wood_out_at(const Post *p, int n, int i)
{
    Spot a = wood_out(p, n, SDL_max(i, 1)), b = wood_out(p, n, SDL_min(i + 1, n - 1));
    if (a.x * b.x < 0)
        return (Spot){0, WOOD_DEEP};       /* round a corner the two outer edges meet right below the inner one */
    return (Spot){(a.x + b.x) / 2, (a.y + b.y) / 2};
}

/* The scaffold of one side: along the front, or behind the house. corner: where the walls of both sides meet at the
 * left and the right end; there the floors go round the house, cut along the line from that corner outwards. */
struct Side { Post p[24]; int n; bool rear, round; Spot corner[2]; float cut[2]; };

/* beyond the corner of the house on the other side's half; y on the ground */
static bool past_cut(const Side *s, float x, float y)
{
    int e = x < s->corner[0].x ? 0 : x > s->corner[1].x ? 1 : -1;
    return s->round && e >= 0 && (y < s->corner[e].y + s->cut[e] * (x - s->corner[e].x)) != s->rear;
}

/* the timber across that a floor lies on, from the wall out past the boards; x, y is its place on their outer edge */
static void bearer(Wood *w, float x, float y, Spot out, bool rear, uint32_t seed)
{
    static const float end[3] = {0.95f, 0.74f, 0.42f};
    float l = SDL_max(hypotf(out.x, out.y), 1), over = 4.2f / l, dx = out.x * over, dy = out.y * over;
    y += 5.4f;
    timber(w, x - out.x, y - out.y, -0.9f, x + dx, y + dy, WOOD_DEEP + 1.5f, 2.3f, OAK, seed);
    if (!rear)
        lump(w, x + dx, y + dy, WOOD_DEEP + 2, 2.5f, 2.5f, end, seed);
}

/* the block a pole stands on, and the dark round it */
static void foot_plate(Wood *w, float x, float y, float d, uint32_t seed)
{
    const float f = FINE_WOOD, ax = 3.8f, ay = 2.1f, thick = 3.6f;
    for (int j = SDL_max(0, (int)((y - 8 + WOOD_EDGE) * f)); j < SDL_min(w->H, (int)((y + 10 + WOOD_EDGE) * f)); j++)
        for (int i = SDL_max(0, (int)((x - 14 + WOOD_EDGE) * f)); i < SDL_min(w->W, (int)((x + 16 + WOOD_EDGE) * f)); i++) {
            float px = ((float)i + 0.5f) / f - WOOD_EDGE - x, py = ((float)j + 0.5f) / f - WOOD_EDGE - y;
            float u = (px / ax + py / ay) / 2, v = (py / ay - px / ax) / 2, g = 1 - hypotf((px - 2.5f) / 11, (py - 1.6f) / 5.5f), c[3];
            int at = j * w->W + i;
            if (fabsf(u) < 1 && fabsf(v) < 1) {
                wood_tone(OAK, 0.72f + 0.4f * (wood_noise(u * 3, v * 9, seed) - 0.5f) - (fabsf(u) > 0.88f || fabsf(v) > 0.88f ? 0.2f : 0), c);
                wood_put(w, i, j, d * f, c);
            } else if (fabsf(px) < 2 * ax && py > 0 && py < 2 * ay * (1 - fabsf(px) / (2 * ax)) + thick) {
                wood_tone(OAK, px < 0 ? 0.42f : 0.27f, c);
                wood_put(w, i, j, d * f, c);
            } else if (g > 0 && w->deep[at] < 0 && (w->deep[at] > SHADE_ONLY / 2 || w->c[at][0] < g * 0.5f))
                w->deep[at] = SHADE_ONLY, w->c[at][0] = g * 0.5f;
        }
}

#define GAPS 24
static void wood_build(Wood *w, const Side *s, float reach, uint32_t id)
{
    static const float DARK[3] = {0.46f, 0.23f, 0.06f}, end[3] = {0.95f, 0.74f, 0.42f};
    const Post *p = s->p;
    const int n = s->n;
    /* the strong poles stand on the outer side, the thin ones at the wall */
    const float D = WOOD_DEEP, outer = s->rear ? 0 : D, near = s->rear ? 0 : D + 2;
    struct { int field, level; } gap[GAPS];
    int gaps = 0;
    for (int i = 0; i < n; i++) {
        bool ends = i == 0 || i == n - 1;
        if (s->round && s->rear && ends)
            continue;
        Spot out = n > 1 ? wood_out_at(p, n, i) : (Spot){0, D};
        float x = p[i].x - out.x, y = p[i].base + D - out.y, up = SDL_max(6, wood_tall(p, i, reach, id) - 7);
        if (s->rear)
            x = p[i].x + out.x, y = p[i].base + out.y;
        if (s->round && ends)
            x = s->corner[i > 0].x, y = s->corner[i > 0].y;
        timber(w, x, y - up, s->rear ? D + 1 : 0, x, y, s->rear ? D + 1 : 0, 2.7f, DARK, wood_mix(id + (uint32_t)i));
        /* beside the house nothing hides where it stands */
        if (!s->rear && !s->round && ends)
            foot_plate(w, x, y - 1, 0, wood_mix(id + 23 + (uint32_t)i));
    }
#define FLOORS(i) ((int)(SDL_min(reach, SDL_min(p[i].top, p[(i) - 1].top)) / WOOD_FLOOR))
    /* one ladder from each floor to the next, on both walls in turn */
    for (int level = 0; !s->rear && n > 1 && level < 9; level++) {
        int best = 0;
        for (int k = 1; k < n; k++) {
            int i = (level * 2 + 1 + k * ((n - 1) % 3 ? 3 : 1)) % (n - 1) + 1;      /* every one of them, whatever n */
            bool right = p[i].base < p[i - 1].base;
            if (FLOORS(i) > level && p[i].x - p[i - 1].x > 24 && (!best || (right == (level % 2 == 1) && (p[best].base < p[best - 1].base) != right)))
                best = i;
        }
        if (best && gaps < GAPS) {
            ladder(w, &p[best - 1], &p[best], (float)level * WOOD_FLOOR, (float)(level + 1) * WOOD_FLOOR, p[best].base < p[best - 1].base ? 0.42f : 0.58f, id + (uint32_t)level);
            gap[gaps].field = best, gap[gaps++].level = level + 1;
        }
    }
#undef FLOORS
    for (int up = WOOD_FLOOR, level = 1; up < w->h + 2 * WOOD_FLOOR; up += WOOD_FLOOR, level++)
        for (int i = 1; i < n; i++) {
            float slope = (p[i].base - p[i - 1].base) / SDL_max(p[i].x - p[i - 1].x, 1), ax = p[i - 1].x, ex = p[i].x, ay = p[i - 1].base - (float)up, ey = p[i].base - (float)up;
            bool ladders = false;
            for (int g = 0; g < gaps; g++)
                ladders |= gap[g].field == i && gap[g].level == level;
            /* braces against the wind, up from the foot that is nearer to us: those are seen at their full slant */
            float low = (float)(up - WOOD_FLOOR), to = SDL_min(SDL_min(wood_tall(p, i, reach, id), wood_tall(p, i - 1, reach, id)) - low, WOOD_FLOOR + 6) - 4;
            if (!ladders && (i + level) % 2 == 0 && to > 18) {
                float a = p[i - 1].base + outer - low - (slope > 0 ? to : 3), b = p[i].base + outer - low - (slope > 0 ? 3 : to);
                timber(w, ax, a, near - 1, ex, b, near - 1, 2.1f, OAK, wood_mix(id + 77 + (uint32_t)i));
            }
            /* no floor is begun that would never get all its boards */
            float most = SDL_min(p[i].top, p[i - 1].top), here = SDL_clamp((SDL_min(reach, most + 16) - (float)up) / 16, 0, 1);
            if (here <= 0 || most < (float)up)
                continue;
            uint32_t seed = wood_mix(id * 131 + (uint32_t)(level * 17 + i));
            int open = s->round ? 0 : (i == 1) | (i == n - 1) << 1;
            Spot out = wood_out(p, n, i);
            bearer(w, (ax + ex) / 2, (ay + ey) / 2 + D, out, s->rear, seed + 9);
            if (here > 0.2f)
                floor_boards(w, ax, ay, ex, ey, D, -out.x, open, (here - 0.2f) / 0.8f, seed, s, (float)up);
            /* what they build with, beside a pole; not where a ladder stands or arrives, nor across the cut at a corner */
            uint32_t what = wood_mix(seed + 41);
            bool far = s->round && n > 2 && (i == 1 || i == n - 1) ? i == 1 : what >> 5 & 1 && ex - ax > 40;
            for (int g = 0; g < gaps; g++)
                ladders |= gap[g].field == i && gap[g].level == level + 1;
            if (here >= 1 && !ladders && what % 9 < 6 && ex - ax > 26) {
                float in = far ? ex - ax - 24 : 6;
                wood_goods(w, ax + in, ay + in * slope + D * 0.6f, 9, slope, wood_mix(what + 5) >> 3);
            }
        }
    for (int i = 0; i < n; i++) {
        float y = p[i].base + outer, high = y - SDL_max(8, wood_tall(p, i, reach, id));
        if (s->rear && s->round && (i == 0 || i == n - 1))
            continue;       /* the front has them */
        foot_plate(w, p[i].x, y, SDL_max(near - 2, 0), wood_mix(id + 3 + (uint32_t)i));
        timber(w, p[i].x, high, near, p[i].x, y + 1, near, 4.0f, i % 2 ? OAK : PINE, wood_mix(id * 3 + (uint32_t)i));
        lump(w, p[i].x, high, near + 2, 3.8f, 2.0f, end, 5);       /* sawn off: the pale end */
        for (int up = WOOD_FLOOR; n > 1 && up < w->h + 2 * WOOD_FLOOR; up += WOOD_FLOOR)
            if (SDL_min(reach, p[i].top) >= (float)up) {
                /* the timbers' ends beside the pole, both at a corner, and the ropes round it */
                Spot a = wood_out(p, n, SDL_max(i, 1)), b = wood_out(p, n, SDL_min(i + 1, n - 1));
                if (!s->rear)
                    bearer(w, p[i].x, y - (float)up, a, false, 40 + (uint32_t)i);
                if (!s->rear && a.x * b.x < 0)
                    bearer(w, p[i].x, y - (float)up, b, false, 60 + (uint32_t)i);
                timber(w, p[i].x, y - (float)up + 7.6f, near + 1.6f, p[i].x, y - (float)up + 13, near + 1.6f, 4.7f, ROPE, 1);
                if (reach >= (float)up + 12)
                    timber(w, p[i].x, y - (float)up - 3.4f, near + 1.6f, p[i].x, y - (float)up + 2, near + 1.6f, 4.7f, ROPE, 1);
            }
    }
    float hx, hy, ground;
    int i = s->rear ? -1 : wood_hoist(p, n, reach, id, &hx, &hy, &ground);
    if (i >= 0) {
        float side = hx > p[i].x ? 1 : -1;
        timber(w, p[i].x, hy + 26, D + 3, p[i].x + side * 12, hy + 5, D + 4, 1.8f, RED_WOOD, 12);
        timber(w, p[i].x - side * 6, hy + 11, D + 5, hx, hy, D + 5, 2.5f, OAK, 3);
        timber(w, p[i].x - side * 1.6f, hy + 8, D + 8, p[i].x + side * 1.6f, hy + 6.4f, D + 8, 3.4f, ROPE, 1);
        /* the wheel the rope runs over */
        lump(w, hx, hy + 3.5f, D + 8, 3.4f, 3.4f, OAK, 9);
        lump(w, hx, hy + 3.5f, D + 11, 1.2f, 1.2f, IRON, 2);
    }
}

static Wood wood_new(int w, int h, float snow)
{
    Wood o = {w, h, (w + 2 * WOOD_EDGE) * FINE_WOOD, (h + 2 * WOOD_EDGE) * FINE_WOOD, .snow = snow};
    size_t all = (size_t)o.W * (size_t)o.H;
    o.deep = malloc(all * sizeof *o.deep), o.c = malloc(all * sizeof *o.c);
    for (size_t i = 0; o.deep && i < all; i++)
        o.deep[i] = -1;
    return o;
}

/* Shade, dark edges and out: walls (a page's width apart, NULL for none) are what the shade may fall on. */
static uint32_t *wood_finish(Wood *w, const uint32_t *walls, int page)
{
    uint32_t *out = malloc((size_t)w->W * (size_t)w->H * 4);
    for (int y = 0; out && y < w->H; y++)
        for (int x = 0; x < w->W; x++) {
            int at = y * w->W + x;
            float d = w->deep[at], shade = 0;
            bool wood = d >= 0;
            int gx = x / FINE_WOOD - WOOD_EDGE, gy = y / FINE_WOOD - WOOD_EDGE;
            bool wall = !wood && walls && gx >= 0 && gy >= 0 && gx < w->w && gy < w->h && walls[gy * page + gx] >> 24 > 200;
            out[at] = !wood && d <= SHADE_ONLY ? (uint32_t)(w->c[at][0] * 255) << 24 : 0;
            if (!wood && !wall)
                continue;
            float from = wood ? d : 0;
            for (int k = 2; k < 26; k++) {
                int sx = x - k * 5 / 9, sy = y - k;
                if (sx < 0 || sy < 0)
                    break;
                float over = w->deep[sy * w->W + sx] - from - (float)k * 0.72f;
                if (over > 0.5f && over < 14)
                    shade += 0.20f;
            }
            shade = SDL_min(shade, 1);
            if (!wood) {
                out[at] = (uint32_t)(shade * 128) << 24;
                continue;
            }
            float l = 1 - 0.52f * shade;
            /* the dark line the game has round everything */
            for (int k = 0; k < 4; k++) {
                int nx = x + (k == 0) - (k == 1), ny = y + (k == 2) - (k == 3);
                float o = nx < 0 || ny < 0 || nx >= w->W || ny >= w->H ? -1 : w->deep[ny * w->W + nx];
                if (o < d - 5)
                    l *= k == 1 || k == 3 ? 0.80f : 0.48f;
            }
            uint32_t c = 0xff000000u;
            for (int k = 0; k < 3; k++)
                c |= (uint32_t)SDL_clamp(w->c[at][k] * l * 255, 0, 255) << (8 * k);
            out[at] = c;
        }
    free(w->deep), free(w->c);
    return out;
}
