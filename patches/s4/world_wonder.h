/* world_art.h: what is seen only now and then (world_surprise.h). The light comes from the upper left, few tones each. */

static void dab(uint32_t *px, int w, int h, float x, float y, const uint8_t *c, int a) { box(px, w, h, (int)floorf(x), (int)floorf(y), 1, 1, rgba((float)c[0] / 255, (float)c[1] / 255, (float)c[2] / 255, a)); }

/* ---- the sea ---- */

static const uint8_t hide[6][3] = {{12, 22, 38}, {24, 40, 60}, {40, 62, 86}, {64, 92, 116}, {104, 136, 154}, {168, 196, 204}};

/* 0 its shape deep below, 1 and 2 the back that comes up, 3 and 4 the tail */
static void draw_whale(int id, int which)
{
    int w = which == 0 ? 176 : which < 3 ? 112 : 64, h = which == 0 ? 54 : which < 3 ? 30 : 46;
    uint32_t *px = new_art(id, w * 2, h * 2);
    for (int y = 0; y < h * 2; y++)
        for (int x = 0; x < w * 2; x++) {
            float fx = ((float)x + 0.5f) / 2, fy = ((float)y + 0.5f) / 2;
            if (which == 0) {
                /* it swims to the right: a long drop, two flippers, the flukes at the left end */
                float u = (fx - 26) / 146, half = u > 0 && u < 1 ? 15 * powf(sinf(3.1416f * powf(u, 1.35f)), 0.62f) + 1.5f : 0, dy = fabsf(fy - 27);
                float fin = fx - (112 - (dy - 10) * 1.1f), fluke = fx - (24 - dy * 0.95f);
                bool in = dy < half || (dy > 9 && dy < 25 && fin > 0 && fin < 17 - (dy - 9) * 0.8f) || (dy < 22 && fluke > -3 && fluke < 13 - dy * 0.55f);
                if (in)
                    px[y * ATLAS + x] = rgba(0.02f, 0.08f, 0.16f, dy < half - 3 ? 185 : 130);
            } else if (which < 3) {
                float u = fx / (float)w, tall = (which == 1 ? 13.0f : 23.0f) * powf(sinf(3.1416f * powf(u, 1.25f)), 0.62f), up = (float)h - 2 - fy;
                /* the small fin sits far behind */
                float fu = (fx - 24) / 13, fin = fu > 0 && fu < 1 ? 6.5f * (1 - fu) * sqrtf(fu) * 2.2f : 0;
                if (up < 0 || up > tall + (which == 2 ? fin : 0))
                    continue;
                float deep = (tall - up) / 23, l = 4.4f - 5.2f * deep - 1.6f * u + 0.5f * (0.5f * tone_at(x / 6, y / 3, 41) + 0.5f * tone_at(x / 2, y, 42));
                if (up > tall)
                    l = 2.4f;
                if (deep > 0.55f && ((y + x / 18) % 7) < 2)
                    l += 0.8f;                  /* the furrows of its throat */
                if (up < 2)
                    l = 3.2f;                   /* wet edge at the water */
                const uint8_t *c = hide[SDL_clamp((int)l, 0, 5)];
                dab(px, w * 2, h * 2, (float)x, (float)y, c, up < 1 ? 170 : 255);
            } else {
                /* a stem that rises and two blades that spread, each hanging a little at its end */
                float low = which == 3 ? 16 : 0, top = low + 8, dx = (fx - 32) / 30, a = fabsf(dx);
                float edge = top + 7 * a * a - 5 * sinf(3.1416f * SDL_min(a * 1.1f, 1)) + (a < 0.10f ? 5 * (1 - a * 10) : 0), thick = 9.5f * powf(SDL_max(0, 1 - a), 0.7f);
                float stem = 3.5f + 3.8f * SDL_max(0, (fy - top) / 30);
                bool blade_ = a < 1 && fy > edge && fy < edge + thick, body = fabsf(fx - 32) < stem && fy > top + 2;
                if ((!blade_ && !body) || fy > h - 1)
                    continue;
                float l = blade_ ? 4.6f - (fy - edge) / thick * 2.6f - dx * 0.9f : 2.9f - (fx - 32) / stem * 1.5f;
                if (blade_ && fy - edge < 1.2f)
                    l = 5;
                dab(px, w * 2, h * 2, (float)x, (float)y, hide[SDL_clamp((int)(l + 0.7f * (tone_at(x / 2, y, 43) - 0.5f)), 0, 5)], 255);
            }
        }
}

/* the breath: it shoots up, stands as a tree and drifts apart */
static void draw_spout(int id, int k)
{
    static const uint8_t mist_[3][3] = {{176, 208, 218}, {214, 234, 238}, {246, 252, 252}};
    static const float tall[5] = {24, 46, 56, 54, 48}, wide[5] = {3, 8, 14, 19, 23};
    const int w = 52, h = 62;
    uint32_t *px = new_art(id, w * 2, h * 2);
    for (int y = 0; y < h * 2; y++)
        for (int x = 0; x < w * 2; x++) {
            float up = ((float)(h * 2 - y) - 0.5f) / 2 / tall[k], dx = ((float)x + 0.5f) / 2 - 26;
            if (up > 1)
                continue;
            float half = 1.6f + wide[k] * powf(up, 1.8f) * sqrtf(SDL_max(0, 1.02f - up)) * 2.1f, q = fabsf(dx) / half, n = 0.45f * tone_at(x / 3, y / 7, 60 + (uint32_t)k) + 0.55f * tone_at(x, y / 2, 70 + (uint32_t)k);
            /* drops, close together in the stem and apart at the rim */
            if (q > 1 || n < 0.16f + 0.42f * q * q + 0.12f * (float)k * (0.5f + 0.5f * q) + (k > 2 ? 0.25f * (1 - up) : 0))
                continue;
            dab(px, w * 2, h * 2, (float)x, (float)y, mist_[SDL_clamp((int)(2.6f - 1.1f * q - dx * 0.03f + n - 0.5f), 0, 2)], 225 - 30 * k - (int)(60 * q));
        }
}

/* a dolphin on its leap, from up to down */
static void draw_dolphin(int id, int k)
{
    static const uint8_t back[4][3] = {{34, 52, 74}, {58, 82, 108}, {92, 122, 146}, {148, 178, 194}}, belly[2][3] = {{176, 194, 200}, {232, 240, 238}};
    const int w = 58, h = 52;
    uint32_t *px = new_art(id, w, h);
    float a = (-52 + 26 * (float)k) * 0.017453f, c = cosf(a), s = sinf(a);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            float fx = (float)x + 0.5f - 29, fy = (float)y + 0.5f - 26, u = fx * c + fy * s, v = -fx * s + fy * c;
            float bend = 0.012f * u * u - 1.6f, t = (u + 21) / 40, half = t > 0 && t < 1 ? 6.2f * powf(sinf(3.1416f * powf(t, 0.80f)), 0.75f) : 0;
            v -= bend;
            const uint8_t *q = NULL;
            float fin = (u + 5) / 9;
            if (fabsf(v) < half)
                q = v > half * 0.30f ? belly[v < half * 0.72f] : back[v < -half * 0.62f ? 3 : v < -half * 0.2f ? 2 : 1];
            else if (u > 17 && u < 21.8f && fabsf(v - 0.8f) < 1.5f)
                q = v < 0.8f ? back[2] : belly[0];              /* the beak */
            else if (fin > 0 && fin < 1 && v < -half + 1 && v > -half - 6.5f * fin * (1 - fin * fin) * 1.7f)
                q = back[fin < 0.45f ? 2 : 0];
            else if (u < -18 && u > -27 && fabsf(v) < (-18 - u) * 0.75f && fabsf(v) > (-23 - u) * 1.5f)
                q = back[v < 0 ? 2 : 0];                        /* the flukes */
            else if (u > 5 && u < 12 && v > half - 1 && v < half + (12 - u) * 0.8f - 0.5f)
                q = back[0];
            if (q)
                dab(px, w, h, (float)x, (float)y, q, 255);
        }
    box(px, w, h, (int)(29 + 14 * c - 0.6f * s), (int)(26 + 14 * s + 0.6f * c), 2, 2, rgba(0.05f, 0.07f, 0.10f, 255));
}

/* ---- the desert ---- */

static void draw_palm(uint32_t *px, int w, int h, float x, float y, float tall, float lean, uint32_t seed)
{
    static const uint8_t bark[3][3] = {{74, 50, 36}, {126, 90, 58}, {178, 138, 90}}, frond[4][3] = {{18, 58, 40}, {38, 98, 46}, {84, 146, 56}, {164, 196, 88}};
    float tx = x, ty = y;
    for (int i = 0; i <= (int)tall; i++) {
        float u = (float)i / tall;
        tx = x + lean * u * u, ty = y - (float)i;
        for (int j = -2; j <= 2; j++)
            if (abs(j) <= (u < 0.12f ? 2 : 1) + (i % 5 == 0))
                dab(px, w, h, tx + (float)j, ty, bark[i % 5 == 0 ? 0 : j < 0 ? 2 : j ? 0 : 1], 255);
    }
    for (int k = 0; k < 11; k++) {
        /* those behind first, dark; those in front hang lower and catch the light */
        float side = (float)((k * 7) % 11) / 5 - 1, long_ = 19 + 7 * hash1(seed, (uint32_t)k), up = 13 * (1 - fabsf(side)) + 5 * hash1(seed + 1, (uint32_t)k) - (k > 6 ? 5 : 0);
        for (int i = 0; i < 44; i++) {
            float u = (float)i / 43, fx = tx + side * long_ * u, fy = ty - up * sinf(u * 2.2f) + 13 * u * u * u;
            int l = SDL_clamp((k > 6 ? 2 : k > 3 ? 1 : 0) + (side < 0 && k > 3) - (u > 0.8f), 0, 3), leaf = 1 + (int)(5 * sinf(3.0f * u + 0.1f));
            dab(px, w, h, fx, fy, frond[SDL_min(l + 1, 3)], 255);
            for (int j = 1; j <= leaf && i % 2 == 0; j++)
                dab(px, w, h, fx - (side > 0 ? 0.5f : -0.5f) * (float)j, fy + (float)j, frond[j == leaf ? SDL_max(l - 1, 0) : l], 255);
        }
    }
    for (int k = 0; k < 3; k++)
        box(px, w, h, (int)tx - 3 + k * 3, (int)ty + 1 + k % 2, 3, 3, rgba(0.45f, 0.24f, 0.10f, 255)), box(px, w, h, (int)tx - 3 + k * 3, (int)ty + 1 + k % 2, 1, 1, rgba(0.80f, 0.52f, 0.26f, 255));
}

static void draw_oasis(int id)
{
    static const uint8_t pool[5][3] = {{22, 82, 112}, {36, 122, 146}, {74, 168, 178}, {146, 214, 208}, {234, 250, 240}}, meadow[4][3] = {{42, 82, 34}, {78, 122, 44}, {124, 160, 62}, {186, 198, 104}};
    const int w = 196, h = 118;
    uint32_t *px = new_art(id, w, h);
    for (int y = 60; y < h; y++)
        for (int x = 0; x < w; x++) {
            float dx = ((float)x + 0.5f - 98) / 92, dy = ((float)y + 0.5f - 90) / 25, wob = 0.10f * sinf((float)x * 0.21f) + 0.07f * sinf((float)x * 0.09f + (float)y * 0.4f), q = dx * dx + dy * dy + wob;
            float wx = ((float)x + 0.5f - 104) / 60, wy = ((float)y + 0.5f - 93) / 14, p = wx * wx + wy * wy + 0.6f * wob;
            if (p < 1) {
                int l = SDL_clamp((int)(1.2f + wy * 1.3f + wx * 0.4f + 0.5f * tone_at(x / 7, y / 2, 81)), 0, 3);
                if ((y % 5) == 1 && tone_at(x / 13, y, 82) > 0.62f)
                    l = 4;
                if (p > 0.90f)
                    l = wy < 0 ? 0 : 4;
                dab(px, w, h, (float)x, (float)y, pool[l], 255);
            } else if (q < 1) {
                int l = SDL_clamp((int)(1.9f - dy * 0.8f - dx * 0.5f + 1.6f * (tone_at(x / 2, y / 2, 83) - 0.5f)), 0, 3);
                dab(px, w, h, (float)x, (float)y, meadow[l], q > 0.86f && tone_at(x / 2, y / 2, 84) > 0.5f ? 0 : 255);
            }
        }
    /* what shows in the water, then those who stand by it */
    for (int k = 0; k < 3; k++)
        for (int i = 0; i < 12; i++)
            dab(px, w, h, 76 + 26 * (float)k + 1.5f * sinf((float)i), 88 + (float)i, pool[0], 255);
    draw_palm(px, w, h, 60, 82, 40, -11, 90);
    draw_palm(px, w, h, 128, 80, 50, 9, 91);
    draw_palm(px, w, h, 90, 79, 56, 5, 92);
    draw_palm(px, w, h, 158, 90, 34, 15, 93);
    for (int k = 0; k < 26; k++) {
        float a = hash1(95, (uint32_t)k) * 6.2832f, x = 102 + 68 * cosf(a), y = 95 + 17 * sinf(a);
        for (int i = 0; i < 7; i++)
            dab(px, w, h, x + (hash1(96, (uint32_t)k) - 0.5f) * (float)i, y - (float)i, meadow[SDL_min(3, i / 2)], 255);
    }
}

/* torn bands of flying sand */
static void draw_sand(int id, int k)
{
    const int w = 150, h = 44;
    uint32_t *px = new_art(id, w, h);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            float dx = ((float)x + 0.5f) / (float)w * 2 - 1, dy = ((float)y + 0.5f) / (float)h * 2 - 1, d = 1 - dx * dx - dy * dy;
            float n = 0.5f * lick((float)x / 26 + 3 * (float)k, (float)y / 7 + (float)x / 60, 40, 700 + (uint32_t)k) + 0.5f * lick((float)x / 11, (float)y / 3, 40, 710 + (uint32_t)k);
            float a = d * (n * 2.1f - 0.55f);
            if (a <= 0.06f)
                continue;
            float l = 0.92f + 0.20f * (n - 0.5f) - 0.10f * dy;
            px[y * ATLAS + x] = rgba(0.90f * l, 0.72f * l, 0.44f * l, (int)(floorf(SDL_min(a, 1) * 6 + 0.5f * (float)((x ^ y) & 1)) / 6 * 210));
        }
}

/* ---- meadow and wood ---- */

/* 0 to 3 it trots, 4 it stands and looks back; a cub is small with a large head, and its picture 5 lies on its back */
static void draw_fox(int id, int frame, bool cub)
{
    static const float tones[5][3] = {{0.88f, 0.44f, 0.15f}, {0.56f, 0.25f, 0.09f}, {0.98f, 0.94f, 0.86f}, {0.20f, 0.13f, 0.11f}, {0.09f, 0.06f, 0.06f}};
    const Coat coat = {tones, 0, 19};
    const float s = cub ? 0.60f : 0.94f, ground = 33;
    const int w = cub ? 40 : 62, h = cub ? 25 : 36;
    uint32_t *px = new_art(id, w, h);
    Limb l[44];
    int n = 0;
    bool stands = frame >= 4;
    float ph = stands ? 0.02f : (float)frame / 4, bob = frame == 1 || frame == 3 ? 0.7f : 0, reach = stands ? 0.4f : 4.4f, wave = stands ? 0 : sinf(ph * 6.2832f), big = cub ? 1.25f : 1;
    if (frame != 5)
        draw_shade(px, w, 33 * s, (ground + 1.5f) * s, 19 * s, 2.4f);
    n += leg(l + n, 41, 21 + bob, ground, reach, ph + 0.5f, 1.3f, FUR_FAR, NOSE);
    n += leg(l + n, 24.5f, 21 + bob, ground, reach, ph + 0.05f, 1.4f, FUR_FAR, NOSE);
    /* the brush: thick, held low, white at its end */
    l[n++] = (Limb){23, 19 + bob, 15, 22 + wave, 2.2f, 4.0f, FUR}, l[n++] = (Limb){15, 22 + wave, 9, 23.5f + 1.4f * wave, 4.0f, 3.0f, FUR}, l[n++] = (Limb){8, 23.8f + 1.4f * wave, 4.4f, 24.2f + 1.6f * wave, 2.7f, 1.0f, FUR_PALE};
    l[n++] = (Limb){25, 18.6f + bob, 40, 18.4f + bob, 4.6f, 4.8f, FUR}, l[n++] = (Limb){29, 22 + bob, 40, 22 + bob, 1.6f, 2.2f, FUR_PALE};
    n += leg(l + n, 23.5f, 21.4f + bob, ground, reach, ph + 0.55f, 1.6f, FUR, NOSE);
    n += leg(l + n, 40.5f, 21.4f + bob, ground, reach, ph, 1.5f, FUR, NOSE);
    float hx = frame == 4 ? 42 : 47, hy = (cub ? 12.5f : 13.5f) + bob, look = frame == 4 ? -1 : 1;
    l[n++] = (Limb){41, 17 + bob, hx - look, hy + 1, 4.0f, 3.2f, FUR}, l[n++] = (Limb){43, 20 + bob, 44, 18 + bob, 2.4f, 2.2f, FUR_PALE};
    l[n++] = (Limb){hx - 2.6f * look, hy - 2.4f, hx - 3.6f * look, hy - 7.0f * big, 2.0f * big, 0.6f, FUR}, l[n++] = (Limb){hx + 1.6f * look, hy - 2.8f, hx + 1.4f * look, hy - 7.6f * big, 2.0f * big, 0.6f, FUR};
    l[n++] = (Limb){hx + 1.5f * look, hy - 6.0f * big, hx + 1.4f * look, hy - 7.4f * big, 0.9f, 0.6f, NOSE};
    l[n++] = (Limb){hx - 0.6f * look, hy, hx + 0.8f * look, hy, 4.1f * big, 3.8f * big, FUR};
    l[n++] = (Limb){hx + 3 * look, hy + 1.6f, hx + 8 * look, hy + 2.2f, 2.3f * big, 1.0f, FUR}, l[n++] = (Limb){hx + 1.4f * look, hy + 2.8f, hx + 6.4f * look, hy + 3.0f, 1.7f * big, 0.9f, FUR_PALE};
    l[n++] = (Limb){hx + 8.6f * look, hy + 1.7f, hx + 8.7f * look, hy + 1.7f, 1.1f, 1.1f, INNER};
    float ex = (hx + 2.2f * look) * s, ey = (hy - 1) * s;
    for (int i = 0; i < n; i++) {
        l[i].x0 *= s, l[i].y0 *= s, l[i].x1 *= s, l[i].y1 *= s, l[i].r0 *= s, l[i].r1 *= s;
        if (frame == 5)
            l[i].y0 = (float)h - 1 - l[i].y0, l[i].y1 = (float)h - 1 - l[i].y1;
    }
    if (frame == 5) {
        for (int i = 0; i < n; i++)
            l[i].y0 += 6, l[i].y1 += 6;
        ey = (float)h + 5 - ey;
    }
    draw_limbs(px, w, h, l, n, &coat);
    box(px, w, h, (int)ex, (int)ey, cub ? 1 : 2, cub ? 1 : 2, rgba(0.07f, 0.05f, 0.04f, 255));
}

/* 0 it stands on the ridge, 1 it slides on its belly, wings half open */
static void draw_crow(int id, int slides)
{
    static const float tones[5][3] = {{0.25f, 0.26f, 0.34f}, {0.13f, 0.13f, 0.19f}, {0.36f, 0.39f, 0.52f}, {0.20f, 0.18f, 0.17f}, {0.08f, 0.08f, 0.10f}};
    const Coat coat = {tones, 0, 23};
    const int w = 38, h = 28;
    uint32_t *px = new_art(id, w, h);
    Limb l[14];
    int n = 0;
    if (slides) {
        l[n++] = (Limb){14, 17, 4, 12, 3.0f, 1.0f, FUR_FAR}, l[n++] = (Limb){18, 14, 12, 5, 2.8f, 1.0f, FUR_FAR};
        l[n++] = (Limb){11, 20, 25, 19, 3.4f, 5.0f, FUR}, l[n++] = (Limb){20, 19, 9, 23, 3.4f, 1.2f, FUR_PALE};
        l[n++] = (Limb){27, 17, 29, 14, 3.4f, 3.6f, FUR}, l[n++] = (Limb){32, 14.5f, 36, 15.6f, 1.5f, 0.6f, NOSE};
    } else {
        l[n++] = (Limb){17, 22, 16.6f, 26.4f, 0.8f, 0.7f, NOSE}, l[n++] = (Limb){20, 22, 20.4f, 26.4f, 0.8f, 0.7f, NOSE};
        l[n++] = (Limb){14, 18, 5, 23, 2.8f, 1.6f, FUR_FAR}, l[n++] = (Limb){14, 18, 22, 12.5f, 4.6f, 4.8f, FUR}, l[n++] = (Limb){18, 14, 9, 20, 3.2f, 1.4f, FUR_PALE};
        l[n++] = (Limb){23, 10, 25, 7, 3.4f, 3.6f, FUR}, l[n++] = (Limb){28, 7.4f, 33, 8.6f, 1.6f, 0.6f, NOSE};
    }
    draw_limbs(px, w, h, l, n, &coat);
    box(px, w, h, slides ? 29 : 25, slides ? 12 : 5, 2, 1, rgba(0.86f, 0.88f, 0.92f, 255));
}

/* ---- the village ---- */

static void draw_snowman(int id, int which)
{
    static const uint8_t snow_[6][3] = {{110, 132, 172}, {142, 166, 202}, {178, 200, 226}, {212, 226, 242}, {238, 245, 252}, {255, 255, 255}};
    static const float balls[3][3] = {{22, 52, 13}, {22, 34, 9.5f}, {22, 20, 7.2f}};
    const int w = 46, h = 68;
    uint32_t *px = new_art(id, w, h);
    draw_shade(px, w, 26, 63, 17, 3.6f);
    static const uint8_t wood[2][3] = {{64, 42, 30}, {120, 84, 54}};
    for (int side = -1; side <= 1; side += 2)
        for (int i = 0; i < 15; i++) {
            float x = 22 + (float)side * (8 + (float)i * 0.9f), y = 33 - (float)i * (side < 0 ? 0.75f : 0.35f);
            dab(px, w, h, x, y, wood[1], 255), dab(px, w, h, x, y + 1, wood[0], 255);
            if (i > 10)
                dab(px, w, h, x, y - (float)(i - 9), wood[1], 255), dab(px, w, h, x, y + (float)(i - 9), wood[0], 255);
        }
    for (int b = 0; b < 3; b++)
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                float dx = ((float)x + 0.5f - balls[b][0]) / balls[b][2], dy = ((float)y + 0.5f - balls[b][1]) / balls[b][2], q = dx * dx + dy * dy;
                if (q > 1)
                    continue;
                float l = 3.0f - 1.5f * dx - 1.9f * dy + 1.0f * sqrtf(1 - q) + 0.5f * (tone_at(x / 2, y / 2, 120 + (uint32_t)b) - 0.5f);
                /* the shade of the ball above */
                if (b < 2 && dy < -0.62f && dx > -0.5f)
                    l -= 1.6f;
                dab(px, w, h, (float)x, (float)y, snow_[SDL_clamp((int)l, 0, 5)], 255);
            }
    static const uint8_t coal[3] = {30, 28, 34}, carrot[2][3] = {{242, 142, 44}, {190, 88, 26}};
    box(px, w, h, 18, 17, 2, 2, rgba(0.12f, 0.11f, 0.14f, 255)), box(px, w, h, 24, 17, 2, 2, rgba(0.12f, 0.11f, 0.14f, 255));
    for (int i = 0; i < 8; i++)
        dab(px, w, h, 21 - (float)i, 20 + (float)i * 0.3f, carrot[0], 255), dab(px, w, h, 21 - (float)i, 21 + (float)i * 0.25f, carrot[i < 6], i < 7 ? 255 : 0);
    for (int i = 0; i < 5; i++)
        dab(px, w, h, 18 + 2 * (float)i, 24 + (i == 0 || i == 4 ? -1 : 0), coal, 255);
    for (int i = 0; i < 3; i++)
        box(px, w, h, 21, 30 + i * 4, 2, 2, rgba(0.12f, 0.11f, 0.14f, 255));
    if (which == 0) {
        /* a bucket for a hat and a red scarf */
        for (int y = 3; y < 14; y++)
            for (int x = 14 + (y < 11 ? (13 - y) / 4 : -1); x < 30 - (y < 11 ? (13 - y) / 4 : -1); x++) {
                float k = y == 11 || y == 5 ? 0.55f : x < 18 ? 1.15f : x < 24 ? 0.92f : 0.66f;
                box(px, w, h, x, y, 1, 1, rgba(0.52f * k, 0.38f * k, 0.25f * k, 255));
            }
    } else {
        /* an old straw hat */
        for (int y = 5; y < 15; y++)
            for (int x = 0; x < w; x++) {
                float dx = ((float)x + 0.5f - 22) / (y > 11 ? 13.0f : 7.0f);
                if (fabsf(dx) < 1 && (y > 11 ? dx * dx + (float)((y - 13) * (y - 13)) / 3 < 1 : y > 5 + (int)(3 * dx * dx))) {
                    float k = (y == 11 || y == 10 ? 0.45f : 1.0f) * (0.92f - 0.24f * dx) * ((x + y) % 3 ? 1 : 0.88f);
                    box(px, w, h, x, y, 1, 1, rgba(SDL_min(1, 0.93f * k), 0.74f * k, 0.36f * k, 255));
                }
            }
    }
    for (int i = 0; i < 17; i++) {
        float k = i < 6 ? 1.1f : i < 12 ? 0.9f : 0.68f, r = which ? 0.24f : 0.82f, g = which ? 0.46f : 0.16f, b = which ? 0.72f : 0.14f;
        box(px, w, h, 14 + i, 26 + (i < 3 || i > 13 ? 0 : 1), 1, 3, rgba(r * k, g * k, b * k, 255));
        if (i > 10 && i < 15)
            box(px, w, h, 14 + i, 29, 1, 9 - i % 2, rgba(r * k * 0.95f, g * k, b * k, 255));
    }
}

/* two posts and a line of paper lanterns for a feast, in two moments of the wind */
static void draw_lanterns(int id, int frame)
{
    static const float paper[4][3] = {{1.0f, 0.44f, 0.22f}, {1.0f, 0.80f, 0.30f}, {0.46f, 0.86f, 0.42f}, {0.42f, 0.70f, 1.0f}};
    const int w = 200, h = 88;
    uint32_t *px = new_art(id, w, h);
    for (int e = 0; e < 2; e++) {
        int x = e ? w - 12 : 8;
        draw_shade(px, w, (float)x + 5, h - 3, 9, 2.2f);
        box(px, w, h, x, 14, 2, h - 16, rgba(0.58f, 0.38f, 0.20f, 255)), box(px, w, h, x + 2, 14, 2, h - 16, rgba(0.34f, 0.20f, 0.10f, 255));
        /* green round the post, a small flag on top */
        for (int i = 0; i < 14; i++)
            box(px, w, h, x - 1 + (i * 3) % 5, 20 + i * 4, 2, 2, i % 3 ? rgba(0.24f, 0.50f, 0.18f, 255) : rgba(0.90f, 0.32f, 0.30f, 255));
        for (int i = 0; i < 11; i++)
            box(px, w, h, x + 3 + i, 4 + i / 3 + (int)lroundf(1.2f * sinf((float)i * 0.6f + (float)frame * 3)), 1, 9 - i * 2 / 3, e ? rgba(0.95f, 0.76f, 0.24f, 255) : rgba(0.84f, 0.22f, 0.20f, 255));
        box(px, w, h, x + 1, 2, 2, 14, rgba(0.58f, 0.38f, 0.20f, 255));
    }
    for (int x = 12; x < w - 12; x++) {
        float u = (float)(x - 12) / (float)(w - 24);
        box(px, w, h, x, (int)(18 + 64 * u * (1 - u)), 1, 1, rgba(0.30f, 0.20f, 0.14f, 255));
    }
    for (int k = 0; k < 7; k++) {
        float u = ((float)k + 0.8f) / 7.6f;
        int x0 = 12 + (int)(u * (float)(w - 24)) + (frame ? k % 2 : -(k % 2)), y0 = (int)(18 + 64 * u * (1 - u)) + 2;
        for (int y = 0; y < 13; y++)
            for (int x = -5; x <= 5; x++) {
                float dx = (float)x / 5.6f, dy = ((float)y - 6) / 7, q = dx * dx + dy * dy;
                if (q > 1)
                    continue;
                /* alpha 253: it shines by itself, like a torch */
                float l = 1.16f - 0.42f * q - (x % 3 == 0 ? 0.10f : 0), core = SDL_max(0, 0.62f - q);
                bool cap = y < 1 || y > 11;
                const float *c = paper[k % 4];
                box(px, w, h, x0 + x, y0 + y, 1, 1, cap ? rgba(0.26f, 0.16f, 0.10f, 255) : rgba(SDL_min(1, c[0] * l + core * 0.5f), SDL_min(1, c[1] * l + core * 0.6f), SDL_min(1, c[2] * l + core * 0.4f), 253));
            }
    }
}

/* a small cold flame that nobody lit */
static void draw_wisp(int id, int k)
{
    static const uint8_t cold[4][3] = {{40, 116, 140}, {76, 186, 190}, {150, 236, 216}, {236, 255, 246}};
    const int w = 20, h = 30;
    uint32_t *px = new_art(id, w, h);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            float up = ((float)(h - y) - 3) / 26, lean = 2.6f * sinf(up * 4 + (float)k * 1.571f) * up, dx = (float)x + 0.5f - 10 - lean, half = 6.4f * powf(SDL_max(0, 1 - up), 0.8f) * sqrtf(SDL_clamp(up * 5 + 0.25f, 0, 1));
            if (up < 0 || up > 1 || fabsf(dx) > half)
                continue;
            float hot = (1 - fabsf(dx) / half) * (1.15f - up);
            int l = SDL_clamp((int)(hot * 4.6f), 0, 3);
            dab(px, w, h, (float)x, (float)y, cold[l], l ? 253 : 150);
        }
}

static void draw_wonders(void)
{
    for (int i = 0; i < 5; i++)
        draw_whale(ART_WHALE + i, i), draw_spout(ART_SPOUT + i, i), draw_dolphin(ART_DOLPHIN + i, i), draw_fox(ART_FOX + i, i, false);
    for (int i = 0; i < 6; i++)
        draw_fox(ART_CUB + i, i, true);
    draw_oasis(ART_OASIS);
    for (int i = 0; i < 3; i++)
        draw_sand(ART_SAND + i, i);
    for (int i = 0; i < 2; i++)
        draw_crow(ART_CROW + i, i), draw_snowman(ART_SNOWMAN + i, i), draw_lanterns(ART_LANTERNS + i, i);
    for (int i = 0; i < 4; i++)
        draw_wisp(ART_WISP + i, i);
}
