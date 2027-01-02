/* world.c: what lies and lives on the sea's beach. A wreck is one of the game's own ships from the player's copy, its
 * mast broken, holed, weathered, heeled over and half under water. */

typedef struct { int16_t x, y; } Corner;        /* on the ship's picture; a shape ends at x < 0 */
typedef struct {
    int people, job;
    Corner gone[3][13];                         /* sail, crew and what else is no longer there */
    Corner mast[8], inside[14], hole[9];        /* what is left of the mast; the hull's inside; the hole in her side */
    float heel, water, bow;                     /* degrees; where the water stands at the stern and the bow, 0 her top, 1 her keel */
    bool turned;                                /* the high end is on the picture's left */
} Wreck;

static const Wreck wreck_kinds[] = {
    {1, 1, {{{56, 0}, {272, 0}, {272, 118}, {250, 136}, {212, 140}, {196, 128}, {182, 142}, {170, 152}, {155, 158}, {150, 150}, {150, 100}, {56, 107}, {-1, 0}},
            {{46, 90}, {68, 90}, {68, 146}, {46, 142}, {-1, 0}}, {{92, 80}, {104, 80}, {104, 119}, {153, 119}, {153, 151}, {92, 151}, {-1, 0}}},
     {{155, 72}, {158, 66}, {161, 74}, {163, 70}, {163, 140}, {155, 140}, {-1, 0}},
     {{16, 114}, {60, 106}, {120, 104}, {180, 104}, {240, 107}, {284, 122}, {288, 131}, {240, 146}, {180, 152}, {120, 151}, {60, 143}, {18, 126}, {-1, 0}},
     {{168, 154}, {196, 152}, {214, 155}, {222, 166}, {210, 176}, {186, 178}, {172, 170}, {-1, 0}}, 9, 0.80f, 0.71f, false},
    {2, 19, {{{100, 0}, {300, 0}, {300, 152}, {255, 152}, {249, 138}, {248, 133}, {236, 133}, {226, 123}, {212, 116}, {196, 109}, {186, 103}, {100, 103}, {-1, 0}}, {{-1, 0}}, {{-1, 0}}},
     {{181, 64}, {184, 58}, {188, 66}, {188, 112}, {181, 112}, {-1, 0}},
     {{190, 105}, {205, 109}, {226, 118}, {247, 131}, {247, 140}, {230, 134}, {-1, 0}},
     {{96, 163}, {128, 163}, {150, 166}, {148, 174}, {110, 172}, {-1, 0}}, -11, 0.86f, 0.80f, true},
};
static float wreck_water[SDL_arraysize(wreck_kinds)];   /* the waterline below the picture's middle, in its dots */

static bool inside_shape(const Corner *c, float x, float y)
{
    bool in = false;
    int n = 0;
    while (c[n].x >= 0)
        n++;
    for (int i = 0, j = n - 1; i < n; j = i++)
        if ((c[i].y > y) != (c[j].y > y) && x < (float)(c[j].x - c[i].x) * (y - (float)c[i].y) / (float)(c[j].y - c[i].y) + (float)c[i].x)
            in = !in;
    return in;
}

/* the ship's picture as a wreck, before she heels over */
#define LOOKS_UP 251                    /* as a dot's alpha: snow lies on it */
static uint32_t wreck_dot(const Wreck *k, const short (*hull)[2], const uint32_t *from, int w, int h, int x, int y)
{
    if (x < 0 || y < 0 || x >= w || y >= h)
        return 0;
    uint32_t c = from[y * w + x];
    float px = (float)x + 0.5f, py = (float)y + 0.5f, r = (float)(c >> 16 & 255) / 255, g = (float)(c >> 8 & 255) / 255, b = (float)(c & 255) / 255;
    bool looks_up = false, in = inside_shape(k->inside, px, py), gone = c >> 24 < 255;
    for (int i = 0; i < 3 && !gone; i++)
        gone = inside_shape(k->gone[i], px, py) && !inside_shape(k->mast, px, py);
    if (gone && !in)
        return 0;
    if (gone) {
        float top = hull[x][0], deep = SDL_max(hull[x][1] - top, 1), u = ((float)y - top) / deep, grain = 0.22f * (hash1((uint32_t)(y * 977 + x / 5), 6) - 0.5f), t;
        float side = 1.15f - 0.35f * (float)x / (float)w, wall = SDL_min(13 / deep, 0.45f);
        if (u < wall) {
            /* the far side from within: ribs in the light, and it gets dark towards the deck */
            int rib = (x + 400 - (int)(6 * u)) % 15;
            t = (rib < 3 ? 2.1f : rib < 5 ? 0.35f : (int)(u * deep) % 5 == 4 ? 0.5f : 1.15f) * (1.05f - 0.75f * u / wall) + grain;
        } else {
            /* planks that bend with her side, each of its own colour, some of them gone */
            float v = (u - wall) / (1 - wall) * SDL_max(3, floorf(deep * (1 - wall) / 5));
            int plank = (int)v, butt = (x + plank * 37) / 46;
            bool lost = hash1((uint32_t)(plank * 53 + butt), 7) < 0.11f;
            looks_up = true;
            t = lost ? ((x + plank * 37) % 15 < 3 ? 0.60f : 0.16f) : v - (float)plank < 0.22f || (x + plank * 37) % 46 == 0 ? 0.30f : (1.30f + 0.65f * hash1((uint32_t)(plank * 31 + butt), 5) + grain) * (0.62f + 0.5f * SDL_min((u - wall) * 3, 1));
        }
        if (hull[x][1] - y < 3)
            t = hull[x][1] - y < 2 ? 2.5f : 0.5f, looks_up = true;
        t *= side, r = 0.33f * t, g = 0.205f * t, b = 0.115f * t;
    } else if (inside_shape(k->hole, px, py) && hash1((uint32_t)(y / 4 * 17 + x / 4), 9) > 0.10f) {
        int rib = (x + y / 6) % 17;
        float t = !inside_shape(k->hole, px, py - 1) ? 0.18f : rib < 2 ? 0.9f : rib < 4 ? 0.6f : 0.28f;
        r = 0.38f * t, g = 0.24f * t, b = 0.14f * t;
    }
    float grey = 0.38f * (r + g + b) / 3;
    /* some of it lies on the other kind's deck as well */
    if (!in && k->turned && py > 0.48f * (float)h && r + g + b > 0.16f && hash1((uint32_t)(y / 3 * 977 + x / 9), 15) < 0.8f)
        looks_up = true;
    return (looks_up ? LOOKS_UP : 255u) << 24 | (uint32_t)((0.62f * b + grey) * 0.90f * 255) << 16 | (uint32_t)((0.62f * g + grey) * 0.95f * 255) << 8 | (uint32_t)((0.62f * r + grey) * 0.98f * 255);
}

static uint32_t blended(uint32_t c, float share, float r, float g, float b, float alpha)
{
    float q = 1 - share;
    return rgba((float)(c & 255) / 255 * q + r * share, (float)(c >> 8 & 255) / 255 * q + g * share, (float)(c >> 16 & 255) / 255 * q + b * share, (int)(alpha * 255));
}

static void draw_wreck(int id, int which)
{
    const Wreck *k = &wreck_kinds[which];
    int w = 0, h = 0;
    uint32_t *from = game_picture(opt.game_dir, VEHICLE_FILES + k->people, k->job, 0, &w, &h);
    int W = w + h / 2, H = h + w / 2, x0 = W, x1 = -1, y0 = H, y1 = -1;
    uint32_t *to = from ? calloc((size_t)W * (size_t)H, 4) : NULL;
    if (!to) {
        rt_log("no wrecks of people %d: its ship's picture cannot be read", k->people);
        free(from);
        return;
    }
    /* in each column of dots, from where to where one looks into her */
    short (*hull)[2] = calloc((size_t)w, sizeof *hull);
    for (int x = 0; x < w && hull; x++)
        for (int y = 0; y < h; y++)
            if (inside_shape(k->inside, (float)x + 0.5f, (float)y + 0.5f))
                hull[x][0] = hull[x][0] ? hull[x][0] : (short)y, hull[x][1] = (short)y;
    if (!hull) {
        free(to), free(from);
        return;
    }
    float s = sinf(k->heel * 0.0174533f), c = cosf(k->heel * 0.0174533f);
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            float dx = (float)(x - W / 2) + 0.5f, dy = (float)(y - H / 2) + 0.5f;
            uint32_t *p = &to[y * W + (k->turned ? W - 1 - x : x)];
            *p = wreck_dot(k, hull, from, w, h, (int)floorf(dx * c - dy * s + (float)w / 2), (int)floorf(dx * s + dy * c + (float)h / 2));
            if (*p)
                x0 = SDL_min(x0, (int)(p - to) % W), x1 = SDL_max(x1, (int)(p - to) % W), y0 = SDL_min(y0, y), y1 = SDL_max(y1, y);
        }
    free(from), free(hull);
    w = x1 - x0 + 1, h = y1 - y0 + 1;
    if (x1 < 0 || w > 400 || h > 400) {         /* not the picture of a ship */
        free(to);
        return;
    }
    wreck_water[which] = (float)h * ((k->water + k->bow) / 2 - 0.5f);
    for (int snow = 0; snow < 2; snow++) {
        uint32_t *px = new_art(id + snow, w, h);
        for (int x = 0; x < w; x++) {
            float line = (float)h * (k->water + (k->bow - k->water) * (float)x / (float)w) + 1.6f * sinf((float)x * 0.21f) + 1.2f * sinf((float)x * 0.083f + 1);
            int thick = 2 + (int)(5 * hash1((uint32_t)x / 7, 12) * hash1((uint32_t)x / 7, 14) + 1.9f * hash1((uint32_t)x / 2, 12)), left = 0;
            for (int y = 0; y < h; y++) {
                uint32_t dot = to[(y + y0) * W + x + x0];
                float d = (float)y - line;
                bool flat = dot >> 24 == LOOKS_UP;
                /* on her deck it lies in drifts, deeper towards the near side */
                float lies = flat ? sinf((float)x * 0.090f + 1.7f * sinf((float)y * 0.16f)) + 0.6f * sinf((float)x * 0.23f + (float)y * 0.31f) + 1.3f * (hash1((uint32_t)(y / 2 * 977 + x / 4), 13) - 0.5f) : -9;
                dot |= dot ? 0xff000000u : 0;
                /* snow on every edge that looks up */
                if (!dot)
                    left = thick;
                else if (snow && lies > -0.15f && d < -2)
                    dot = lies < 0.05f ? rgba(0.62f, 0.69f, 0.81f, 255) : rgba(0.84f, 0.89f, 0.96f, 255);
                else if (snow && left-- > 0 && d < -4)
                    dot = left ? rgba(0.87f, 0.91f, 0.97f, 255) : rgba(0.69f, 0.76f, 0.87f, 255);
                if (dot && snow && d > -2.5f)
                    dot = d < 1 ? rgba(0.80f, 0.87f, 0.95f, 255) : 0;         /* frozen in, the ice up against her side */
                else if (dot && d > 0)
                    dot = blended(dot, 0.55f, 0.08f, 0.27f, 0.34f, 0.59f * SDL_max(1 - d / 22, 0) * SDL_min(1, (float)SDL_min(x, w - 1 - x) / 40));        /* under water */
                else if (dot && !snow && d > -16)
                    dot = blended(dot, 0.36f * (1 + d / 16), 0.05f, 0.10f, 0.06f, 1);           /* wet, and green */
                px[y * ATLAS + x] = dot;
            }
        }
    }
    free(to);
}

#ifdef __APPLE__
extern const unsigned char world_finds[];
#endif

/* Boats, driftwood, cargo, stones and kelp, our own pictures: how many, 256 colours, then for each its width, its height and a byte for
 * each dot. The sand or the snow they lie in belongs to them. They are never mirrored: their shadows all fall to the right. */
static void place_finds(void)
{
#ifdef __APPLE__
    static const short kinds[][2] = {{ART_BOAT, BOATS}, {ART_DRIFT, DRIFTS}, {ART_CARGO, CARGOS}, {ART_STONES, STONES}, {ART_PEBBLE, PEBBLES}, {ART_LOG, LOGS}, {ART_WEED, WEEDS}};
    const unsigned char *colours = world_finds + 2, *at = colours + 1024;
    for (int i = 0, kind = 0, k0 = 0; i < world_finds[0] && kind < (int)SDL_arraysize(kinds); i++) {
        int id = kinds[kind][0] + i - k0;
        if (i - k0 == 2 * kinds[kind][1] - 1)
            k0 = i + 1, kind++;
        int w = at[0] | at[1] << 8, h = at[2] | at[3] << 8;
        uint32_t *px = new_art(id, w, h);
        at += 4;
        for (int k = 0; k < w * h; k++) {
            const unsigned char *c = colours + 4 * *at++;
            px[k / w * ATLAS + k % w] = (uint32_t)c[3] << 24 | (uint32_t)c[2] << 16 | (uint32_t)c[1] << 8 | c[0];
        }
    }
#endif
}

static void draw_beach(void)
{
    static const char *const crab[3][9] = {
        {".rr.......rr.", ".r..k...k..r.", ".rr.o...o.rr.", "..rrllllrrr..", "d..rlllrrrd..", ".ddrrrrrrrddd", "d..dssssdd..d", ".d..d...d..d.", 0},
        {"rr.........rr", "r...k...k...r", "rr..o...o..rr", ".rrrllllrrrr.", "..drlllrrrd.d", "ddddrrrrrrdd.", "..d.dsssdd.d.", ".d...d.d....d", 0},
        {".rr.......rr.", "..r.k...k.r..", ".rr.o...o.rr.", "..rrllllrrr..", ".d.rlllrrr.d.", "d.drrrrrrrd.d", ".dd.dsssd.dd.", "d..d..d..d...", 0},
    };
    static const Ink crab_inks[] = {{'r', 206, 74, 40, 255}, {'l', 240, 128, 72, 255}, {'s', 134, 40, 26, 255}, {'d', 160, 52, 30, 255}, {'o', 220, 96, 54, 255}, {'k', 18, 14, 16, 255}, {0}};
    static const char *const turtle[2][9] = {
        {"......mmmm.......", "....mmlmlmmm.....", "...mlmmlmmlmm.gg.", "..mmmlmmmlmmmgggk", ".gmlmmmlmmmlmmggg", "ggddmmmdmmmddg...", ".g.ddddddddd.gg..", "..gg........gg...", 0},
        {"......mmmm.......", "....mmlmlmmm.....", "...mlmmlmmlmm..gg", "..mmmlmmmlmmmgggk", ".gmlmmmlmmmlmmggg", ".gddmmmdmmmdd....", "..gddddddddd.g...", ".gg.........ggg..", 0},
    };
    static const Ink turtle_inks[] = {{'m', 104, 92, 44, 255}, {'l', 158, 138, 70, 255}, {'d', 62, 54, 30, 255}, {'g', 106, 132, 72, 255}, {'k', 22, 24, 16, 255}, {0}};
    static const char *const piper[3][10] = {
        {".......bb..", "......bbkb.", "......wwbnn", "bb...bww...", ".baabbbw...", "..aaabww...", "...wwww....", "...n..n....", "..n....n...", 0},
        {".......bb..", "......bbkb.", "......wwbnn", "bb...bww...", ".baabbbw...", "..aaabww...", "...wwww....", "....nn.....", "....n.n....", 0},
        {"...........", "...........", "bb.........", ".bbaabb....", "..aaabbbb..", "...wwwwbkb.", "....ww.wwbn", "....n.n...n", "....n.n...n", 0},
    };
    static const Ink piper_inks[] = {{'b', 146, 118, 88, 255}, {'a', 108, 84, 62, 255}, {'w', 238, 234, 224, 255}, {'k', 20, 18, 18, 255}, {'n', 48, 42, 40, 255}, {0}};
    static const char *const bottle[] = {".........cc.", "........gc..", "...gggggg...", "..gwwwpgg...", ".gwppppgG...", ".ggppggG....", "..gGGGG.....", 0};
    static const Ink bottle_inks[] = {{'g', 70, 142, 104, 230}, {'G', 34, 84, 62, 240}, {'w', 196, 236, 214, 240}, {'p', 232, 214, 160, 255}, {'c', 160, 110, 64, 255}, {0}};
    static const char *const star[] = {"......o......", ".....olo.....", ".....olo.....", "ooooollloooo.", ".olllplplllo.", "..ooloplooo..", "...olllolo...", "..olloooloo..", ".oloo...oolo.", ".oo.......oo.", 0};
    static const Ink star_inks[] = {{'o', 188, 74, 42, 255}, {'l', 236, 128, 66, 255}, {'p', 252, 188, 120, 255}, {0}};
    for (int i = 0; i < 3; i++) {
        draw_art(ART_CRAB + i, crab[i], crab_inks, true);
        draw_art(ART_PIPER + i, piper[i], piper_inks, true);
    }
    for (int i = 0; i < 2; i++) {
        draw_art(ART_TURTLE + i, turtle[i], turtle_inks, true);
        draw_wreck(ART_WRECK + i * 2, i);
    }
    place_finds();
    draw_art(ART_FIND, bottle, bottle_inks, false);
    draw_art(ART_FIND + 1, star, star_inks, false);
}
