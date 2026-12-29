/* world_art.h: cats and dogs, put together from rounded limbs with the light from the upper left, and fire */
typedef struct { float x0, y0, x1, y1, r0, r1; int tone; } Limb;
typedef struct { const float (*tone)[3]; float stripes; uint32_t seed; } Coat;

/* limbs in order, the later over the earlier; two pixels of a map's pixel, like everything of ours */
static void draw_limbs(uint32_t *px, int w, int h, const Limb *l, int n, const Coat *c)
{
    static uint8_t in[64][64];
    memset(in, 0, sizeof in);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            for (int i = 0; i < n; i++) {
                float fx = (float)x + 0.5f, fy = (float)y + 0.5f, ax = l[i].x1 - l[i].x0, ay = l[i].y1 - l[i].y0, long2 = ax * ax + ay * ay;
                float k = long2 > 0 ? SDL_clamp(((fx - l[i].x0) * ax + (fy - l[i].y0) * ay) / long2, 0, 1) : 0, r = l[i].r0 + (l[i].r1 - l[i].r0) * k;
                float nx = (fx - l[i].x0 - ax * k) / r, ny = (fy - l[i].y0 - ay * k) / r, d = nx * nx + ny * ny;
                if (d > 1)
                    continue;
                float lit = 0.66f - 0.26f * nx - 0.44f * ny + 0.16f * sqrtf(1 - d) + 0.12f * (hash1((uint32_t)(x + y * 64), c->seed) - 0.5f);
                if (c->stripes > 0 && l[i].tone == 0 && ny < 0.35f && sinf((fx + 0.35f * fy) * 1.25f) > 0.45f)
                    lit *= 1 - c->stripes;
                lit = SDL_clamp(floorf(lit * 7 + 0.5f) / 7, 0.34f, 1.12f);
                const float *t = c->tone[l[i].tone];
                px[y * ATLAS + x] = rgba(SDL_min(t[0] * lit, 1), SDL_min(t[1] * lit, 1), SDL_min(t[2] * lit, 1), 255);
                in[y][x] = 1;
            }
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            if (!in[y][x] && ((x && in[y][x - 1]) || (x < w - 1 && in[y][x + 1]) || (y && in[y - 1][x]) || (y < h - 1 && in[y + 1][x])))
                px[y * ATLAS + x] = rgba(0.10f, 0.07f, 0.05f, 165);
}

static void draw_shade(uint32_t *px, int w, float x, float y, float rx, float ry)
{
    for (int j = (int)(y - ry); j <= (int)(y + ry); j++)
        for (int i = SDL_max(0, (int)(x - rx)); i <= SDL_min(w - 1, (int)(x + rx)); i++)
            if ((i - x) * (i - x) / (rx * rx) + (j - y) * (j - y) / (ry * ry) < 1)
                px[j * ATLAS + i] = 90u << 24;
}

/* a leg from the hip to the ground, swung by the walk: forward on the ground it goes back, in the air it bends */
static int leg(Limb *l, float x, float y, float ground, float reach, float phase, float thick, int tone, int paw)
{
    float s = sinf(phase * 6.2832f), up = SDL_max(0, cosf(phase * 6.2832f)) * 2.2f, fx = x + reach * s, kx = (x + fx) / 2 + 0.8f, ky = (y + ground) / 2;
    l[0] = (Limb){x, y, kx, ky, thick * 1.5f, thick, tone};
    l[1] = (Limb){kx, ky, fx, ground - up, thick, thick * 0.8f, tone};
    l[2] = (Limb){fx, ground - up, fx + 0.9f, ground - up, thick * 0.85f, thick * 0.85f, paw};
    return 3;
}

enum { FUR, FUR_FAR, FUR_PALE, NOSE, INNER };

static void draw_cat(int id, int frame, bool grey)
{
    static const float red[5][3] = {{0.86f, 0.50f, 0.22f}, {0.60f, 0.33f, 0.14f}, {0.96f, 0.91f, 0.82f}, {0.80f, 0.44f, 0.42f}, {0.82f, 0.55f, 0.48f}};
    static const float slate[5][3] = {{0.47f, 0.47f, 0.50f}, {0.31f, 0.31f, 0.34f}, {0.92f, 0.92f, 0.92f}, {0.72f, 0.45f, 0.46f}, {0.66f, 0.50f, 0.52f}};
    const Coat coat = {grey ? slate : red, grey ? 0.26f : 0.30f, grey ? 5 : 3};
    const int w = 44, h = 32;
    uint32_t *px = new_art(id, w, h);
    Limb l[40];
    int n = 0;
    float ph = (float)frame / 4, hx, hy;
    if (frame == 4) {
        draw_shade(px, w, 19, 29, 13, 2.4f);
        l[n++] = (Limb){14, 27, 8, 28, 1.8f, 1.6f, FUR}, l[n++] = (Limb){8, 28, 5, 25, 1.6f, 1.3f, FUR};
        l[n++] = (Limb){17, 23.5f, 21, 15, 5.8f, 4.0f, FUR};
        l[n++] = (Limb){23, 18, 23.6f, 26, 2.2f, 1.5f, FUR_PALE}, l[n++] = (Limb){23.8f, 27.4f, 25.4f, 27.4f, 1.5f, 1.3f, FUR_PALE};
        l[n++] = (Limb){16, 25, 17, 25.4f, 4.4f, 3.6f, FUR}, l[n++] = (Limb){17, 28, 21, 28, 1.4f, 1.3f, FUR_PALE};
        hx = 23.5f, hy = 10;
    } else {
        float bob = frame % 2 ? 0.6f : 0, wave = sinf(ph * 6.2832f);
        draw_shade(px, w, 21, 29, 15, 2.2f);
        n += leg(l + n, 29, 20 + bob, 28, 3.6f, ph + 0.5f, 1.35f, FUR_FAR, FUR_FAR);
        n += leg(l + n, 13.5f, 20 + bob, 28, 3.6f, ph + 0.25f, 1.45f, FUR_FAR, FUR_FAR);
        l[n++] = (Limb){10, 16.5f + bob, 5.5f, 14, 1.8f, 1.5f, FUR}, l[n++] = (Limb){5.5f, 14, 3.6f + wave, 8, 1.5f, 1.3f, FUR};
        l[n++] = (Limb){3.6f + wave, 8, 6 + 1.4f * wave, 4.2f, 1.3f, 1.0f, FUR};
        l[n++] = (Limb){14, 18.4f + bob, 27, 18.4f + bob, 4.5f, 4.3f, FUR}, l[n++] = (Limb){17, 21 + bob, 26, 21 + bob, 2.0f, 2.2f, FUR_PALE};
        l[n++] = (Limb){27, 17 + bob, 32, 13.5f + bob, 3.9f, 3.1f, FUR};
        l[n++] = (Limb){14, 20 + bob, 14, 20.4f + bob, 3.8f, 3.6f, FUR};
        n += leg(l + n, 13, 21 + bob, 28, 3.6f, ph + 0.75f, 1.5f, FUR, FUR_PALE);
        n += leg(l + n, 28, 21 + bob, 28, 3.6f, ph, 1.4f, FUR, FUR_PALE);
        hx = 34, hy = 11.5f + bob;
    }
    l[n++] = (Limb){hx - 2.6f, hy - 3, hx - 3.4f, hy - 6.4f, 1.9f, 0.5f, FUR}, l[n++] = (Limb){hx + 1.8f, hy - 3.4f, hx + 2.4f, hy - 6.8f, 1.8f, 0.5f, FUR};
    l[n++] = (Limb){hx + 1.7f, hy - 3.6f, hx + 2.1f, hy - 5.2f, 0.8f, 0.4f, INNER};
    l[n++] = (Limb){hx - 0.4f, hy, hx + 0.6f, hy, 4.4f, 4.2f, FUR};
    l[n++] = (Limb){hx + 2.2f, hy + 1.9f, hx + 3.2f, hy + 1.9f, 2.0f, 1.6f, FUR_PALE};
    draw_limbs(px, w, h, l, n, &coat);
    int ex = (int)(hx + 1.4f), ey = (int)(hy - 1);
    box(px, w, h, ex, ey, 2, 2, grey ? rgba(0.72f, 0.86f, 0.34f, 255) : rgba(0.50f, 0.74f, 0.36f, 255));
    box(px, w, h, ex + 1, ey, 1, 2, rgba(0.05f, 0.06f, 0.04f, 255));
    box(px, w, h, (int)(hx + 4), (int)(hy + 0.8f), 1, 1, rgba(0.78f, 0.42f, 0.42f, 255));
}

static void draw_dog(int id, int frame)
{
    static const float tones[5][3] = {{0.80f, 0.68f, 0.52f}, {0.55f, 0.45f, 0.33f}, {0.97f, 0.93f, 0.86f}, {0.42f, 0.24f, 0.13f}, {0.12f, 0.09f, 0.08f}};
    const Coat coat = {tones, 0, 9};
    const int w = 54, h = 40;
    uint32_t *px = new_art(id, w, h);
    Limb l[40];
    int n = 0;
    float ph = (float)frame / 4, hx, hy;
    if (frame == 4) {
        draw_shade(px, w, 23, 37, 16, 2.6f);
        l[n++] = (Limb){15, 34, 8, 35, 1.9f, 1.4f, FUR}, l[n++] = (Limb){8, 35, 4.5f, 32, 1.4f, 1.0f, FUR_PALE};
        l[n++] = (Limb){20, 29, 26, 17, 6.6f, 5.0f, FUR}, l[n++] = (Limb){17, 24, 19, 21, 4.2f, 3.6f, NOSE}, l[n++] = (Limb){29, 19, 28.6f, 24, 3.2f, 2.8f, FUR_PALE};
        l[n++] = (Limb){28, 23, 29, 34, 2.4f, 1.7f, FUR}, l[n++] = (Limb){29.4f, 35, 31.4f, 35, 1.8f, 1.5f, FUR_PALE};
        l[n++] = (Limb){18, 31.4f, 20, 32, 5, 3.8f, FUR}, l[n++] = (Limb){21, 35.4f, 25, 35.4f, 1.7f, 1.5f, FUR_PALE};
        hx = 30, hy = 11;
    } else {
        float bob = frame % 2 ? 0.8f : 0, wave = sinf(ph * 6.2832f);
        draw_shade(px, w, 25, 37, 18, 2.4f);
        n += leg(l + n, 34.5f, 24 + bob, 35.5f, 4.6f, ph + 0.5f, 1.6f, FUR_FAR, FUR_FAR);
        n += leg(l + n, 15.5f, 24 + bob, 35.5f, 4.6f, ph + 0.05f, 1.7f, FUR_FAR, FUR_FAR);
        l[n++] = (Limb){11, 18 + bob, 5.5f, 13 + wave, 1.8f, 1.4f, FUR}, l[n++] = (Limb){5.5f, 13 + wave, 4.5f + 1.6f * wave, 8, 1.4f, 0.9f, FUR_PALE};
        l[n++] = (Limb){15, 21 + bob, 32, 21 + bob, 5.2f, 5.6f, FUR}, l[n++] = (Limb){20, 24.6f + bob, 31, 25 + bob, 2.0f, 2.6f, FUR_PALE};
        l[n++] = (Limb){19, 18.4f + bob, 25, 18 + bob, 3.6f, 3.4f, NOSE};
        l[n++] = (Limb){33, 19 + bob, 38.5f, 12.5f + bob, 4.6f, 3.6f, FUR}, l[n++] = (Limb){35.5f, 21.5f + bob, 36.6f, 19 + bob, 2.6f, 2.0f, FUR_PALE};
        n += leg(l + n, 14.5f, 24.6f + bob, 35.5f, 4.6f, ph + 0.55f, 1.8f, FUR, FUR_PALE);
        n += leg(l + n, 33.5f, 24.6f + bob, 35.5f, 4.6f, ph, 1.7f, FUR, FUR_PALE);
        hx = 41, hy = 10 + bob;
    }
    l[n++] = (Limb){hx - 0.6f, hy, hx + 0.4f, hy, 4.6f, 4.3f, FUR};
    l[n++] = (Limb){hx + 3, hy + 1.6f, hx + 7.4f, hy + 2, 2.6f, 1.9f, FUR_PALE};
    l[n++] = (Limb){hx - 2.4f, hy - 2.6f, hx - 3.4f, hy + 3.4f, 2.3f, 1.7f, NOSE};
    l[n++] = (Limb){hx + 8.4f, hy + 0.9f, hx + 8.6f, hy + 0.9f, 1.1f, 1.1f, INNER};
    draw_limbs(px, w, h, l, n, &coat);
    box(px, w, h, (int)(hx + 1.6f), (int)(hy - 1.4f), 2, 2, rgba(0.07f, 0.05f, 0.04f, 255));
    box(px, w, h, (int)(hx + 1.6f), (int)(hy - 1.4f), 1, 1, rgba(0.90f, 0.88f, 0.84f, 255));
}

/* noise that comes round again after so many steps upwards, so that the fire has no jump in it */
static float lick(float x, float y, int round, uint32_t seed)
{
    int ix = (int)floorf(x), iy = (int)floorf(y);
    float fx = x - (float)ix, fy = y - (float)iy, v[4];
    fx = fx * fx * (3 - 2 * fx), fy = fy * fy * (3 - 2 * fy);
    for (int i = 0; i < 4; i++)
        v[i] = hash1((uint32_t)(ix + i % 2 + 50), seed + 31 * (uint32_t)(((iy + i / 2) % round + round) % round));
    return (v[0] + (v[1] - v[0]) * fx) * (1 - fy) + (v[2] + (v[3] - v[2]) * fx) * fy;
}

/* Fire as the game's own pictures are painted: a few tongues out of one foot, each with its own beat, dark red at the
 * rim and only a small pale heart. The noise that climbs through it draws streaks; nothing breaks off in balls. */
static void draw_flame(int id, int w, int h, int frame, uint32_t seed)
{
    static const float heat[7][3] = {{0.33f, 0.07f, 0.04f}, {0.55f, 0.13f, 0.05f}, {0.76f, 0.24f, 0.06f}, {0.89f, 0.40f, 0.09f}, {0.95f, 0.58f, 0.16f}, {0.97f, 0.76f, 0.33f}, {0.98f, 0.89f, 0.60f}};
    const int tongues = w > 40 ? 5 : 3;
    uint32_t *px = new_art(id, w, h);
    float phase = (float)frame / FLAMES, grain = (float)w / (w > 40 ? 11.0f : 6.0f);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            float up = ((float)(h - 1 - y) + 0.5f) / (float)h, across = ((float)x + 0.5f) / (float)w * 2 - 1, hot = 0;
            for (int i = 0; i < tongues; i++) {
                /* the middle ones are the tallest; each rises and falls once or twice while the pictures go round */
                float own = hash1((uint32_t)i + 7, seed), at = ((float)i + 0.2f + 0.6f * own) / (float)tongues * 2 - 1, turn = 6.2832f * (phase * (float)(1 + i % 2) + own);
                float tall = (0.95f - 0.50f * at * at) * (0.80f + 0.18f * sinf(turn)), r = up / tall;
                if (r >= 1)
                    continue;
                float lean = at * 0.62f * (1 - 0.55f * up) + up * (0.20f * sinf(6.2832f * (phase + own) - up * 6) + 0.09f * sinf(6.2832f * (2 * phase + own) - up * 13));
                float wide = (0.78f / (float)tongues + 0.16f) * powf(1 - r, 0.85f) * (0.75f + 0.25f * SDL_min(1, r * 6));
                /* at the foot they are one body */
                float one = SDL_max(0, 1 - fabsf(across - lean) / wide) * (1.0f - 0.70f * r);
                hot += one * one;
            }
            if (hot <= 0)
                continue;
            hot = sqrtf(hot);
            float n = 0.6f * lick(across * (float)w / 2 / grain + 9, (float)y / (grain * 2.4f) + phase * 3, 3, seed) +
                      0.4f * lick(across * (float)w / grain + 5, (float)y / (grain * 1.2f) + phase * 6, 6, seed + 1) - 0.5f;
            hot += n * (0.45f + 0.55f * up) * SDL_min(1, hot * 5);
            hot -= (0.35f + 0.5f * across * across) * SDL_max(0, 1 - up * 9);          /* the foot glows, it does not shine */
            if (hot <= 0.02f)
                continue;
            int k = SDL_clamp((int)(hot * 6.4f + 0.45f * (float)((x ^ y) & 1)), 0, 6);
            px[y * ATLAS + x] = rgba(heat[k][0], heat[k][1], heat[k][2], k ? 245 : 170);
        }
}

/* what is left of the beams, with the glow still in their cracks */
static void draw_cinders(int id, uint32_t seed)
{
    const int w = 60, h = 28;
    uint32_t *px = new_art(id, w, h);
    draw_shade(px, w, 30, 19, 28, 8);
    for (int i = 0; i < 9; i++) {
        float x = 15 + 30 * hash1(seed, (uint32_t)i + 40), y = 13 + 9 * (float)i / 9, a = (hash1(seed, (uint32_t)i + 60) - 0.5f) * 1.5f, half = 7 + 9 * hash1(seed, (uint32_t)i + 80);
        for (int s = (int)-half; s <= (int)half; s++)
            for (int t = -2; t <= 2; t++) {
                int bx = (int)(x + (float)s * cosf(a)), by = (int)(y + (float)s * sinf(a) * 0.55f) + t;
                float q = hash1((uint32_t)(s / 2 + 40), seed + (uint32_t)i * 7), k = t == -2 ? 0.30f : t < 1 ? 0.17f : 0.09f;
                bool glows = (t == 0 && q > 0.55f) || (t == 1 && q > 0.80f);
                box(px, w, h, bx, by, 1, 1, glows ? rgba(1, 0.42f + 0.35f * (q - 0.55f), 0.10f, 255) : rgba(k, k * 0.90f, k * 0.84f, 255));
            }
    }
}
