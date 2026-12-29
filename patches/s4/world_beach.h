/* world.c: what lies and lives on the sea's beach. A ship's hull is worked out in space, so that its planks and ribs
 * keep the map's perspective: seen from the south, 60 degrees from above, in light from the left. */

typedef struct { float x, y, z; } Point;
typedef struct { uint32_t *px; float *deep; int w, h; float cx, base; bool snow; } Hulk;

static Point turned(Point p, float roll, float pitch, float yaw)
{
    float c = cosf(roll), s = sinf(roll);
    p = (Point){p.x, p.y * c - p.z * s, p.y * s + p.z * c};
    c = cosf(pitch), s = sinf(pitch);
    p = (Point){p.x * c - p.z * s, p.y, p.x * s + p.z * c};
    c = cosf(yaw), s = sinf(yaw);
    return (Point){p.x * c - p.y * s, p.x * s + p.y * c, p.z};
}

/* a speck of the hulk, with its colour and which way it looks; what is below the ground is not seen */
static void hulk_speck(Hulk *o, Point p, Point n, const float c[3], int side)
{
    if (p.z < 0)
        return;
    int x = (int)floorf(o->cx + p.x), y = (int)floorf(o->base + p.y * 0.5f - p.z * 0.86f);
    int sx = (int)floorf(o->cx + p.x + p.z * 0.55f), sy = (int)floorf(o->base + p.y * 0.5f);
    float deep = p.y * 0.86f + p.z * 0.5f;
    if (sx >= 0 && sy >= 0 && sx < o->w && sy < o->h && !o->px[sy * ATLAS + sx])
        o->px[sy * ATLAS + sx] = 84u << 24;
    if (n.y * 0.86f + n.z * 0.5f < 0)
        n = (Point){-n.x, -n.y, -n.z};
    float light = 0.52f + 0.62f * SDL_max(0, -0.62f * n.x + 0.18f * n.y + 0.76f * n.z) - (side < 0 ? 0.16f : 0);
    /* wet and green near the water */
    float wet = SDL_clamp(1 - p.z / 9, 0, 1), to[3] = {c[0] * light, c[1] * light, c[2] * light};
    to[0] *= 1 - 0.55f * wet, to[1] *= 1 - 0.36f * wet, to[2] *= 1 - 0.50f * wet;
    if (o->snow && n.z > 0.56f && p.z > 5)
        to[0] = 0.86f, to[1] = 0.91f, to[2] = 0.98f;
    for (int j = 0; j < 2; j++)
        for (int i = 0; i < 2; i++) {
            if (x + i < 0 || y + j < 0 || x + i >= o->w || y + j >= o->h || (deep <= o->deep[(y + j) * o->w + x + i] && o->px[(y + j) * ATLAS + x + i] >> 24 == 255))
                continue;
            o->deep[(y + j) * o->w + x + i] = deep;
            o->px[(y + j) * ATLAS + x + i] = rgba(SDL_min(to[0], 1), SDL_min(to[1], 1), SDL_min(to[2], 1), 255);
        }
}

/* a round beam from a to b */
static void hulk_beam(Hulk *o, Point a, Point b, float r, float thin, const float c[3], uint32_t seed)
{
    float dx = b.x - a.x, dy = b.y - a.y, dz = b.z - a.z, far = SDL_max(sqrtf(dx * dx + dy * dy + dz * dz), 0.01f);
    Point u = {dy / far, -dx / far, 0}, v;
    float flat = sqrtf(u.x * u.x + u.y * u.y);
    if (flat < 0.05f)
        u = (Point){1, 0, 0}, flat = 1;
    u.x /= flat, u.y /= flat;
    v = (Point){(dy * u.z - dz * u.y) / far, (dz * u.x - dx * u.z) / far, (dx * u.y - dy * u.x) / far};
    for (int i = 0; i <= (int)(far * 2); i++) {
        float t = (float)i / (far * 2), k = r * (1 - thin * t);
        for (int j = 0; j < 20; j++) {
            float w = (float)j * 0.31416f, s = sinf(w), q = cosf(w), tone = 0.82f + 0.36f * hash1((uint32_t)(j / 3), seed) - (hash1((uint32_t)(j / 2 * 97 + i / 9), seed + 1) < 0.16f ? 0.25f : 0);
            Point n = {u.x * s + v.x * q, u.y * s + v.y * q, u.z * s + v.z * q};
            hulk_speck(o, (Point){a.x + dx * t + n.x * k, a.y + dy * t + n.y * k, a.z + dz * t + n.z * k}, n, (float[3]){c[0] * tone, c[1] * tone, c[2] * tone}, 1);
        }
    }
}

typedef struct { float length, wide, deep, roll, pitch, yaw, sunk, from, to, decay; int planks, ribs; float wood[3]; } Shape;

/* a place on the hull: along 0 at the stern, 1 at the bow; round -1 to 1 from rail to rail; in: how far inside */
static Point hull_at(const Shape *s, float along, float round, float in)
{
    float e = 2 * along - 1, full = e > 0 ? 1 - powf(e, 2.3f) : 1 - 0.62f * powf(-e, 3.5f), a = round * 1.5f;
    float half = SDL_max(0, s->wide * full - in), keel = s->deep * (e > 0 ? 0.55f * powf(e, 5) : 0.20f * powf(-e, 5)), rail = s->deep * (1 + 0.42f * e * e);
    return (Point){e * s->length / 2 + (e > 0 ? 0.10f * s->length * e * e * (1 - cosf(a)) : 0), half * powf(fabsf(sinf(a)), 0.8f) * (a < 0 ? -1 : 1), keel + in + (rail - keel - in) * (1 - cosf(a)) / 0.93f};
}

static void draw_hulk(Hulk *o, const Shape *s, uint32_t seed)
{
#define SET(p) (p = turned(p, s->roll, s->pitch, s->yaw), p.z -= s->sunk)
    int nu = (int)(s->length * 2.4f), nv = (int)((s->wide + s->deep) * 5);
    for (int i = 0; i <= nu; i++)
        for (int j = 0; j <= nv; j++) {
            float along = (float)i / (float)nu, round = (float)j / (float)nv * 2 - 1, at = (round + 1) / 2 * (float)s->planks;
            int plank = SDL_min((int)at, s->planks - 1), piece = (int)(along * 5 + hash1((uint32_t)plank, seed) * 3);
            uint32_t own = (uint32_t)(plank * 41 + piece);
            /* the upper planks went first, and most where she broke */
            float torn = s->decay * (0.25f + 1.1f * fabsf(round) * fabsf(round)) + (s->to < 0.97f ? 14 * SDL_max(0, along - s->to + 0.10f) : 0) + (s->from > 0.03f ? 17 * SDL_max(0, s->from + 0.08f - along) : 0);
            float ragged = 0.012f * (hash1(own * 3 + (uint32_t)(at * 6), seed + 4) - 0.5f);
            if (s->decay > 0 && (hash1(own, seed + 1) < torn || along + ragged > s->to || along + ragged < s->from))
                continue;
            Point p = hull_at(s, along, round, 0), q = hull_at(s, along + 0.01f, round, 0), r = hull_at(s, along, round + 0.02f, 0);
            SET(p), SET(q), SET(r);
            Point a = {q.x - p.x, q.y - p.y, q.z - p.z}, b = {r.x - p.x, r.y - p.y, r.z - p.z}, n = {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
            float len = SDL_max(sqrtf(n.x * n.x + n.y * n.y + n.z * n.z), 1e-5f);
            n = (Point){-n.x / len, -n.y / len, -n.z / len};
            float seam = at - floorf(at), tone = 0.80f + 0.36f * hash1(own, seed + 2) + 0.14f * (hash1((uint32_t)(at * 5) * 7 + (uint32_t)(along * 30), seed + 3) - 0.5f);
            if (seam < 0.17f)
                tone *= 0.48f;
            else if (seam > 0.80f)
                tone *= 1.14f;
            float joint = along * 5 + hash1((uint32_t)plank, seed) * 3;
            if (joint - floorf(joint) < 0.03f)
                tone *= 0.55f;
            hulk_speck(o, p, n, (float[3]){s->wood[0] * tone, s->wood[1] * tone, s->wood[2] * tone}, n.y * 0.86f + n.z * 0.5f < 0 ? -1 : 1);
        }
    /* ribs from rail to rail, some broken off */
    float rib[3] = {s->wood[0] * 0.86f, s->wood[1] * 0.84f, s->wood[2] * 0.80f}, thick = s->decay > 0 ? 2.1f : 0.9f;
    for (int k = 0; k < s->ribs; k++) {
        float along = 0.09f + 0.84f * ((float)k + 0.5f) / (float)s->ribs, ends[2] = {-1.10f, 1.10f};
        if (along < s->from - 0.10f || along > s->to + 0.16f)
            continue;
        for (int e = 0; e < 2 && s->decay > 0; e++)
            ends[e] *= 1 - 0.55f * powf(hash1((uint32_t)(k * 2 + e), seed + 6), 2.5f);
        Point was = {0};
        for (int i = 0; i <= 22; i++) {
            Point p = hull_at(s, along, ends[0] + (ends[1] - ends[0]) * (float)i / 22, thick);
            SET(p);
            if (i)
                hulk_beam(o, was, p, thick, 0, rib, seed + 20 + (uint32_t)k);
            was = p;
        }
    }
    /* the keel, and up the stem */
    Point was = {0};
    for (int i = 0; i <= 30; i++) {
        float along = SDL_max(s->from - 0.08f, 0) + (SDL_min(s->to + 0.12f, 1) - SDL_max(s->from - 0.08f, 0)) * (float)i / 30;
        Point p = hull_at(s, along, 0, -thick);
        SET(p);
        if (i)
            hulk_beam(o, was, p, thick * 1.2f, 0, rib, seed + 50);
        was = p;
    }
    if (s->to > 0.97f) {
        for (int i = 0; i <= 12; i++) {
            Point p = hull_at(s, 1, (float)i / 12, 0);
            p.y = 0, p.z += (float)i * 0.35f;
            SET(p);
            if (i)
                hulk_beam(o, was, p, thick * 1.4f, 0, rib, seed + 51);
            was = p;
        }
    }
#undef SET
}

static Hulk hulk_new(int id, int w, int h, float cx, float base, bool snow)
{
    Hulk o = {new_art(id, w, h), malloc((size_t)w * (size_t)h * sizeof(float)), w, h, cx, base, snow};
    if (!o.deep)
        fatal("out of memory for a wreck");
    return o;
}

/* a dark line round it, as the game's own pictures have */
static void hulk_done(Hulk *o)
{
    for (int y = 0; y < o->h; y++)
        for (int x = 0; x < o->w; x++) {
            uint32_t *p = &o->px[y * ATLAS + x], c = *p;
            if (c >> 24 != 255)
                continue;
            bool rim = !x || !y || x == o->w - 1 || y == o->h - 1 || p[-1] >> 24 < 255 || p[1] >> 24 < 255 || p[-ATLAS] >> 24 < 255 || p[ATLAS] >> 24 < 255;
            if (rim)
                o->deep[y * o->w + x] = -9e9f;
        }
    for (int i = 0; i < o->w * o->h; i++) {
        uint32_t *p = &o->px[i / o->w * ATLAS + i % o->w], c = *p;
        if (c >> 24 == 255 && o->deep[i] < -8e9f)
            *p = 0xff000000u | (c >> 16 & 255) * 45 / 100 << 16 | (c >> 8 & 255) * 45 / 100 << 8 | (c & 255) * 45 / 100;
    }
    free(o->deep);
}

/* canvas in rags from a yard down */
static void rags(Hulk *o, Point a, Point b, float down, uint32_t seed)
{
    for (int i = 0; i <= 90; i++) {
        float t = (float)i / 90, end = down * (0.35f + 0.65f * hash1((uint32_t)(i / 7), seed)) * (0.8f + 0.2f * sinf((float)i * 0.9f));
        for (float k = 0; k < end; k += 0.45f) {
            if (hash1((uint32_t)(i / 6 * 31 + (int)(k / 5)), seed + 1) < 0.12f)
                continue;
            float fold = sinf((float)i * 0.42f + k * 0.06f), tone = 0.86f + 0.14f * fold;
            hulk_speck(o, (Point){a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t + 2.5f * fold + 0.15f * k, a.z + (b.z - a.z) * t - k}, (Point){-0.4f * fold, 0.8f, 0.4f}, (float[3]){0.94f * tone, 0.86f * tone, 0.70f * tone}, 1);
        }
    }
}

static void draw_wreck(int id, int which, bool snow)
{
    static const float grey[3] = {0.66f, 0.50f, 0.35f};
    Hulk o;
    if (!which) {
        /* she lies on her side, the bow whole, open towards the stern */
        o = hulk_new(id, 250, 156, 118, 104, snow);
        Shape s = {188, 34, 40, 0.62f, 0.10f, -0.22f, 4, 0.16f, 1, 0.34f, 15, 13, {0.62f, 0.44f, 0.28f}};
        draw_hulk(&o, &s, 4711);
        Point foot = turned((Point){8, 0, 6}, 0.62f, 0.10f, -0.22f), top = turned((Point){20, 0, 100}, 0.62f, 0.10f, -0.22f), l = turned((Point){-20, -12, 68}, 0.62f, 0.10f, -0.22f), r = turned((Point){54, 12, 76}, 0.62f, 0.10f, -0.22f);
        hulk_beam(&o, foot, top, 3.4f, 0.3f, grey, 1);
        hulk_beam(&o, l, r, 1.8f, 0.1f, grey, 2);
        rags(&o, l, r, 40, 7);
    } else {
        /* only her ribs are left, and some planks low down */
        o = hulk_new(id, 224, 120, 112, 82, snow);
        Shape s = {176, 32, 40, -0.16f, -0.05f, 0.30f, 9, 0.05f, 0.96f, 0.80f, 13, 12, {0.56f, 0.45f, 0.33f}};
        draw_hulk(&o, &s, 815);
        hulk_beam(&o, (Point){-74, 26, 0}, (Point){-24, 48, 4}, 2.6f, 0.2f, grey, 3);
    }
    hulk_done(&o);
}

static void draw_boat(int id, bool snow)
{
    Hulk o = hulk_new(id, 84, 52, 42, 34, snow);
    Shape s = {66, 13, 12, 0.20f, 0.02f, -0.34f, 1, 0, 1, 0, 9, 7, {0.70f, 0.40f, 0.20f}};
    draw_hulk(&o, &s, 99);
    static const float pale[3] = {0.86f, 0.64f, 0.38f};
    for (int k = -1; k < 2; k++) {
        Point a = turned((Point){(float)k * 15, -11, 9}, 0.20f, 0.02f, -0.34f), b = turned((Point){(float)k * 15, 11, 9}, 0.20f, 0.02f, -0.34f);
        for (int j = 0; j < 4; j++)
            hulk_beam(&o, (Point){a.x + (float)j, a.y, a.z}, (Point){b.x + (float)j, b.y, b.z}, 0.8f, 0, pale, 5);
    }
    hulk_beam(&o, (Point){-26, 8, 11}, (Point){22, 14, 9}, 0.9f, 0, pale, 6);
    hulk_done(&o);
}

/* kelp the last high tide left: brown and green ribbons in a heap */
static void draw_weed(int id, int which)
{
    int w = 44, h = 18;
    uint32_t *px = new_art(id, w, h);
    static const float tone[4][3] = {{0.30f, 0.30f, 0.08f}, {0.24f, 0.17f, 0.06f}, {0.42f, 0.40f, 0.12f}, {0.16f, 0.24f, 0.09f}};
    for (int k = 0; k < 15; k++) {
        float x = 6 + 32 * hash1((uint32_t)k, 700 + (uint32_t)which), y = 6 + 8 * hash1((uint32_t)k, 710 + (uint32_t)which), a = 6.3f * hash1((uint32_t)k, 720 + (uint32_t)which);
        const float *c = tone[k % 4];
        for (int i = 0; i < 15; i++) {
            x += cosf(a), y += 0.45f * sinf(a), a += 0.5f * sinf((float)i * 0.8f + (float)k);
            box(px, w, h, (int)x, (int)y + 1, 2, 1, rgba(0.10f, 0.08f, 0.04f, 200));
            box(px, w, h, (int)x, (int)y, 2, 1, rgba(c[0] * (i % 4 ? 1 : 1.35f), c[1] * (i % 4 ? 1 : 1.35f), c[2], 255));
        }
    }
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
    static const char *const barrel[] = {"...hhh.........", "..hwwwhoiooio...", ".hwwwwwhwiwwiwo.", ".hwwdwwhwiwwiwwo", ".hwwwwwhoioooioo", ".hwdwwwhoiooiood", ".hwwwwwhdiddiddd", "..hwwwhddiddidd.", "...hhhddidddi...", "......dddddd....", 0};
    static const Ink barrel_inks[] = {{'h', 92, 56, 28, 255}, {'w', 206, 150, 88, 255}, {'o', 164, 104, 52, 255}, {'d', 98, 58, 28, 255}, {'i', 92, 94, 100, 255}, {0}};
    static const char *const crate[] = {".......lll........", "....llllwlll......", ".lllwllllllwlll...", "llllllllwllllllll.", "dhhhllwllllllhhooo", "dmmhhhhlllhhhooood", "dmhmmmmhhhoooohodd", "dmmhmmmmdoohoooodd", "dmmmhmmmdoooohoodd", ".dddmhmmdoohooddd.", "...dddmmdoooddd...", "......dddddd......", 0};
    static const Ink crate_inks[] = {{'l', 206, 160, 100, 255}, {'w', 166, 120, 70, 255}, {'h', 112, 74, 40, 255}, {'m', 156, 108, 60, 255}, {'o', 118, 78, 44, 255}, {'d', 66, 42, 24, 255}, {0}};
    static const char *const bottle[] = {".........cc.", "........gc..", "...gggggg...", "..gwwwpgg...", ".gwppppgG...", ".ggppggG....", "..gGGGG.....", 0};
    static const Ink bottle_inks[] = {{'g', 70, 142, 104, 230}, {'G', 34, 84, 62, 240}, {'w', 196, 236, 214, 240}, {'p', 232, 214, 160, 255}, {'c', 160, 110, 64, 255}, {0}};
    static const char *const anchor[] = {"......iii.......", ".....ii.ii......", "......iii.......", "...iiiilliii....", "......il........", "......ilI.......", "..i....ilI......", ".iii...ilI......", "ii.....ilI...ii.", ".ii.....ilI.iii.", "..iiii..ilIii...", "...IIiiiiiiiI...", "....sIIIIIIIss..", "..sssssssssss...", 0};
    static const Ink anchor_inks[] = {{'i', 112, 86, 70, 255}, {'l', 172, 128, 96, 255}, {'I', 62, 46, 40, 255}, {'s', 0, 0, 0, 80}, {0}};
    static const char *const star[] = {"......o......", ".....olo.....", ".....olo.....", "ooooollloooo.", ".olllplplllo.", "..ooloplooo..", "...olllolo...", "..olloooloo..", ".oloo...oolo.", ".oo.......oo.", 0};
    static const Ink star_inks[] = {{'o', 188, 74, 42, 255}, {'l', 236, 128, 66, 255}, {'p', 252, 188, 120, 255}, {0}};
    for (int i = 0; i < 3; i++) {
        draw_art(ART_CRAB + i, crab[i], crab_inks, true);
        draw_art(ART_PIPER + i, piper[i], piper_inks, true);
        draw_weed(ART_WEED + i, i);
    }
    for (int i = 0; i < 2; i++) {
        draw_art(ART_TURTLE + i, turtle[i], turtle_inks, true);
        draw_boat(ART_BOAT + i, i);
        for (int k = 0; k < 2; k++)
            draw_wreck(ART_WRECK + i * 2 + k, i, k);
    }
    draw_art(ART_CARGO, barrel, barrel_inks, true);
    draw_art(ART_CARGO + 1, crate, crate_inks, true);
    draw_art(ART_CARGO + 2, bottle, bottle_inks, false);
    draw_art(ART_CARGO + 3, anchor, anchor_inks, false);
    draw_art(ART_CARGO + 4, star, star_inks, false);
}
