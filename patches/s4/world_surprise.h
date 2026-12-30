/* world.c: what happens only now and then, so that it stays a surprise. One clock for the whole view starts one of the
 * WONDERS every few minutes where the land, the hour and the season suit it, and never two at once. The snowmen, the
 * feasts, the lights of the swamp and the glowing sea belong to a place and a day and are the same in every view.
 * Nothing here touches the game or its random numbers. */

enum { WHALE, DOLPHINS, MIRAGE, FOXES, CROW, SANDSTORM, WHIRL, WONDERS };
static const float lasts[WONDERS] = {30, 17, 17, 21, 14, 38, 8};
static struct { int what, last; bool on, heard[4]; float x, y, dir, born; uint32_t id; uint64_t next; } wonder = {.last = -1};
static float sand_near, feast_near;     /* for the sounds, 0 to 1 */

/* another game: none of the last one goes on in it */
static void no_wonder(void)
{
    wonder.on = false, wonder.next = 0;
    sand_near = feast_near = 0;
}

static float in_view(float mx, float my, float *side)
{
    float dx = to_x(mx) / (float)view_w * 2 - 1, dy = to_y(my) / (float)view_h * 2 - 1;
    *side = SDL_clamp(dx, -1, 1);
    return (0.35f + 0.65f * ramp(world.v[0][1], 0.8f, 2.4f)) * (1 - ramp(sqrtf(dx * dx + dy * dy), 0.5f, 1.4f)) * effects_volume();
}

static void heard(int once, int what, float mx, float my, float loud)
{
    float side;
    if (wonder.heard[once])
        return;
    wonder.heard[once] = true;
    loud *= in_view(mx, my, &side);
    if (loud > 0.01f)
        wonder_sound(what, loud, side);
}

static bool meadow(float x, float y)
{
    int cx, cy;
    return open_ground(x, y) && cell_below(x, y, &cx, &cy) && grass_on(RB(RD(MAP_CELLS) + cell_at(cx, cy) * 4 + 1)) > 0.9f;
}

static const House *house_of(uint32_t id)
{
    for (int i = 0; i < nbefore; i++)
        if (before[i].id == id)
            return &before[i];
    return NULL;
}

/* whether it may happen at this point of the map */
static bool suits(int what, float x, float y, float dir)
{
    float winter = world.v[2][2], day = 1 - night;
    bool dry = rain < 0.1f;
    if (what == WHALE || what == DOLPHINS) {
        float far = what == WHALE ? 95 : 50, step = what == WHALE ? 42 : 55;
        for (int i = -2; i <= 2; i++)
            if (deep_at(x + dir * step * (float)(i + 1), y) < far || seen_at(x + dir * step * (float)(i + 1), y) < 0.7f)
                return false;
        return day > 0.6f && winter < 0.4f && !(what == DOLPHINS && deep_at(x, y) > 235);
    }
    if (what == MIRAGE || what == SANDSTORM) {
        for (int i = 0; i < 9; i++)
            if (!desert(x + (float)(i % 3 - 1) * (what == MIRAGE ? 88 : 55), y + (float)(i / 3 - 1) * 26 - 8))
                return false;
        return day > 0.95f && dry && (what == SANDSTORM || (world.v[0][3] < 0.05f && winter < 0.3f));
    }
    if (what == FOXES) {
        for (int i = -3; i <= 9; i++)
            if (!meadow(x + dir * 20 * (float)i, y + 3 * sinf((float)i)))
                return false;
        return day > 0.3f && world.v[0][3] > 0.05f && dry && world.v[2][0] > 0.2f;
    }
    return false;
}

static void wonder_clock(void)
{
    float t = world.v[0][0], z = world.v[0][1];
    uint64_t now = SDL_GetTicks();
    if (wonder.on && (t < wonder.born || t > wonder.born + lasts[wonder.what]))
        wonder.on = false, wonder.last = wonder.what, wonder.next = now + 100000 + (uint64_t)(200000 * SDL_randf());
    if (!wonder.next)
        wonder.next = now + 40000 + (uint64_t)(60000 * SDL_randf());
    if (wonder.on || now < wonder.next || z < 0.5f)
        return;
    wonder.next = now + 1500;               /* nothing here that suits: another look soon */
    for (int k = 0; k < 24; k++) {
        int what = (int)(SDL_randf() * 0.9999f * WONDERS);
        float dir = SDL_randf() < 0.5f ? -1 : 1, x = (world.v[1][2] * (0.15f + 0.7f * SDL_randf()) - world.v[1][0]) / z, y = (world.v[1][3] * (0.18f + 0.64f * SDL_randf()) - world.v[1][1]) / z;
        uint32_t id = 0;
        if (what == wonder.last)
            continue;
        if (what == CROW || what == WHIRL) {
            const House *h = nbefore ? &before[(int)(SDL_randf() * 0.9999f * (float)nbefore)] : NULL;
            const Home *m = h ? &homes[h->id % HOMES] : NULL;
            if (!h || !HOUSE(h->type) || h->r[0] < 0 || h->r[1] < 40 * z || h->r[2] > (float)view_w || h->r[3] > (float)view_h || night > 0.2f || rain > 0.1f)
                continue;
            if (what == CROW ? world.v[2][2] < 0.7f : world.v[2][1] < 0.4f || world.v[2][2] > 0.2f || m->id != h->id || !m->yard)
                continue;
            id = h->id;
            if (what == WHIRL)
                x = m->x, y = m->y;
        } else if (!suits(what, x, y, dir))
            continue;
        wonder.on = true, wonder.what = what, wonder.x = x, wonder.y = y, wonder.dir = dir, wonder.born = t, wonder.id = id;
        memset(wonder.heard, 0, sizeof wonder.heard);
        return;
    }
}

/* ---- on the water and flat on the ground ---- */

static void foam_at(float x, float y, float size, float alpha, int k) { afloat(ART_FOAM + SDL_clamp(k, 0, 3), to_x(x), to_y(y), k & 1, size, alpha); }

static void whale(float age)
{
    float dir = wonder.dir, x = wonder.x + dir * 6.5f * age, y = wonder.y + 1.5f * sinf(age * 0.5f), t = world.v[0][0];
    bool left = dir < 0;
    /* twice it comes up to breathe, then its tail rises and it is gone */
    float up = SDL_max(ramp(age, 5, 7) * (1 - ramp(age, 10.5f, 12.5f)), ramp(age, 15, 17) * (1 - ramp(age, 20, 21.5f)));
    float tail = ramp(age, 21.5f, 23.2f) * (1 - ramp(age, 24.8f, 26.2f));
    sized(ART_WHALE, to_x(x), to_y(y), left, 2.3f, 1, 0.80f * ramp(age, 0, 4) * (1 - ramp(age, 25, 30)) * (1 - 0.3f * up));
    if (up > 0.02f) {
        int art = ART_WHALE + (up > 0.55f ? 2 : 1);
        float bx = x + dir * 20, foot = y + 6;
        sized(art, to_x(bx), to_y(foot - (float)arts[art].h * 0.5f), left, 2.0f, 1.15f, SDL_min(1, up * 3));
        for (int k = 0; k < 9; k++) {
            float u = t * 0.5f + hash1((uint32_t)k, 171), a = u - floorf(u);
            foam_at(bx + ((float)k - 4) * 13 - dir * 10 * a, foot + 1 + 3 * hash1((uint32_t)k, 172), 0.8f, 0.8f * sinf(a * 3.14f) * up, (int)(a * 4));
        }
    }
    for (int b = 0; b < 2; b++) {
        float a = age - (b ? 16.8f : 6.8f);
        if (a > 0 && a < 2.6f) {
            int k = SDL_min(4, (int)(a < 0.6f ? a * 5 : 3 + (a - 0.6f)));
            heard(b, 0, x, y, 0.9f);
            sized(ART_SPOUT + k, to_x(x + dir * 48 - 5 * a), to_y(y - 16 - 26 + 2 * a), left, 1.8f, 1, 0.95f * (1 - ramp(a, 1.3f, 2.6f)));
        }
    }
    if (tail > 0.02f) {
        int art = ART_WHALE + (tail > 0.6f ? 4 : 3);
        float tx = x - dir * 48;
        sized(art, to_x(tx), to_y(y - 15), left, 1.9f, 1.15f, SDL_min(1, tail * 3));
        for (int k = 0; k < 5; k++)
            foam_at(tx + ((float)k - 2) * 11, y + 5 + (float)(k % 2), 0.8f, 0.8f * tail, 1 + (int)(t * 3 + (float)k) % 3);
    }
    if (age > 25.6f) {
        float a = (age - 25.6f) / 3.5f;
        heard(2, 1, x, y, 0.7f);
        for (int k = 0; k < 3 && a < 1; k++)
            afloat(ART_RING + 2, to_x(x - dir * 48), to_y(y + 6), false, 1.6f + 2.6f * a + 0.7f * (float)k, 0.7f * (1 - a));
    }
}

static void dolphins(float age)
{
    for (int k = 0; k < 4; k++) {
        /* they swim side by side and leap one after the other */
        float own = hash1((uint32_t)k, 173), a = age - 0.5f - 0.55f * (float)k - 0.3f * own, y = wonder.y + 15 * (float)(k % 3 - 1) + 7 * own;
        float beat = a / 2.9f, n = floorf(beat), in = (beat - n) * 2.9f, x = wonder.x + wonder.dir * (a * 24 - 90 - 13 * (float)k);
        if (a < 0 || n > 4 || deep_at(x, y) < 14)
            continue;
        bool left = wonder.dir < 0;
        float fade = ramp(a, 0, 1) * (1 - ramp(a, 13, 14.5f));
        if (in < 1.05f) {
            float u = in / 1.05f;
            sized(ART_DOLPHIN + SDL_min(4, (int)(u * 5)), to_x(x), to_y(y - 104 * u * (1 - u)), left, 0.95f, 1, fade);
            afloat(ART_WHALE, to_x(x), to_y(y + 4), left, 0.26f, 0.35f * fade);
        } else
            afloat(ART_WHALE, to_x(x), to_y(y + 4), left, 0.34f, 0.6f * fade);
        for (int e = 0; e < 2; e++) {
            float s = (in - 1.05f * (float)e) / 0.9f, sx = wonder.x + wonder.dir * ((n * 2.9f + 1.05f * (float)e) * 24 - 90 - 13 * (float)k);
            if (s > 0 && s < 1)
                afloat(ART_RING + SDL_min(2, (int)(s * 3)), to_x(sx), to_y(y + 4), false, 1.6f + s, (1 - s) * fade), foam_at(sx, y + 3 - 3 * (1 - s), 0.6f, (1 - s) * fade, 1 + (int)(s * 3));
        }
        if (k < 4 && a > 1.05f)
            heard(k, 1, x, y, 0.35f);
    }
}

/* Palms and water where there are none. The hot air bends it, and before anybody comes there it melts away. */
static void mirage(float age)
{
    const Art *a = &arts[ART_OASIS];
    float t = world.v[0][0], z = world.v[0][1] / 2, on = ramp(age, 0, 4) * (1 - ramp(age, 11, 16.5f)), w = (float)a->w * z * 2, h = (float)a->h * z * 2;
    float x = to_x(wonder.x) - w / 2, y = to_y(wonder.y + 14) - h, u0 = (float)a->x / ATLAS, u1 = (float)(a->x + a->w) / ATLAS;
    const int rows = a->h / 2;
    for (int i = 0; i < rows; i++) {
        float v = (float)i / (float)rows, wild = (1 + 5 * (1 - on)) * (0.6f + 0.8f * v), s = floorf(1.5f * wild * sinf(t * 3.1f + (float)i * 0.45f) + 0.8f * sinf(t * 5.3f - (float)i * 1.1f)) * z;
        /* torn into bands where it comes and goes */
        float part = SDL_clamp(on * 1.9f - 0.9f * hash1((uint32_t)i / 2, 174), 0, 1) * (0.86f + 0.14f * sinf(t * 2.3f + (float)i * 0.3f));
        rect(more(&water_mesh, 6), x + s, y + v * h, x + s + w, y + v * h + h / (float)rows, u0, ((float)a->y + (float)(i * 2)) / ATLAS_HIGH, u1, ((float)a->y + (float)(i * 2 + 2)) / ATLAS_HIGH, bgra(1, 1, 1, 0.88f * part));
    }
}

static void wonders_below(void)
{
    if (!wonder.on)
        return;
    float age = world.v[0][0] - wonder.born;
    if (wonder.what == WHALE)
        whale(age);
    else if (wonder.what == DOLPHINS)
        dolphins(age);
    else if (wonder.what == MIRAGE)
        mirage(age);
}

/* ---- among the houses and on the meadows ---- */

/* A vixen crosses the clearing with her three; halfway she looks round for them. The last one stumbles, lies on its
 * back for a moment, and runs after the others. */
static void foxes(float age)
{
    const float PACE = 17;
    float on = ramp(age, 0, 1.2f) * (1 - ramp(age, 19, 21));
    bool left = wonder.dir < 0;
    for (int k = 0; k < 4; k++) {
        float a = age, way, hop = 0;
        int frame;
        if (!k) {
            float rest = SDL_clamp(age - 6, 0, 4.5f);
            way = PACE * (age - rest);
            frame = rest > 0 && rest < 4.5f ? 4 : (int)(age * 8) % 4;
        } else {
            float late = 1.5f * (float)k, fall = k == 3 ? SDL_clamp(age - 7, 0, 2.4f) : 0;
            a = age - late;
            way = PACE * a * (age < 11 ? 1 : 0) - (k == 3 ? PACE * SDL_min(fall, 2.4f) : 0);
            /* they catch up while she waits, sit about, and go on when she does */
            float stop = PACE * 6 - 19 * (float)k;
            bool waits = way >= stop && age < 10.5f;
            if (waits)
                way = stop;
            if (age >= 11 || (age >= 10.5f && way >= stop))
                way = SDL_min(stop + PACE * SDL_max(0, age - 10.5f - 0.15f * (float)k) * 1.02f, PACE * (age - 4.5f) - 17 * (float)k);
            frame = waits ? 4 : (int)(a * 11 + (float)k) % 4, hop = waits ? 0 : 2.4f * fabsf(sinf(a * 5.5f + (float)k));
            if (fall > 0 && fall < 2.4f)
                frame = 5, hop = fall < 0.3f ? 14 * fall * (0.3f - fall) * 10 : 0.8f * fabsf(sinf(fall * 9));
        }
        float x = wonder.x + wonder.dir * (way - 20), y = wonder.y + 3 * sinf(way * 0.05f) + (float)(k % 2) * 4;
        add_thing((k ? ART_CUB : ART_FOX) + frame, to_x(x), to_y(y + 2 - hop), x, y, left, a < 0 ? 0 : on * ramp(a, 0, 0.8f));
    }
}

/* A crow lands on a snowy ridge, slides down the roof on its belly, flies up and does it once more. */
static void crow(float age)
{
    const House *h = house_of(wonder.id);
    if (!h)
        return;
    float z = world.v[0][1], t = world.v[0][0], dir = wonder.dir, left = (h->r[0] - world.v[1][0]) / z, top = (h->r[1] - world.v[1][1]) / z, w = (float)h->w * h->step / z, low = (h->r[3] - world.v[1][1]) / z;
    float high = low - top, x0 = left + w * (0.50f - 0.04f * dir), y0 = top + high * 0.17f, x1 = x0 + dir * w * 0.25f, y1 = top + high * 0.40f;
    float x, y;
    int art = ART_CROW;
    bool flies = false, look = dir < 0;
    if (age < 2.2f) {
        float u = still(age / 2.2f);
        flies = true, x = x0 - dir * 170 * (1 - u), y = y0 - 90 * (1 - u) * (1 - u);
    } else if (age < 12) {
        float in = fmodf(age - 2.2f, 4.9f);
        if (in < 1.6f)
            x = x0, y = y0, look ^= sinf(t * 2.2f) > 0.6f;
        else if (in < 2.9f) {
            float u = (in - 1.6f) / 1.3f;
            u *= u;
            art = ART_CROW + 1, x = x0 + (x1 - x0) * u, y = y0 + (y1 - y0) * u;
            for (int k = 0; k < 5; k++) {
                float a = u - 0.10f * (float)k;
                if (a > 0)
                    add_thing(ART_POWDER, to_x(x0 + (x1 - x0) * a), to_y(y0 + (y1 - y0) * a + 3 - 2 * (float)k), x, low + 14, k & 1, 0.55f * (1 - 0.18f * (float)k));
            }
        } else {
            float u = still((in - 2.9f) / 2.0f);
            flies = true, look ^= true, x = x1 + (x0 - x1) * u + dir * 22 * sinf(3.14f * u), y = y1 + (y0 - y1) * u - 34 * sinf(3.14f * u);
        }
        if (in < 1.6f)
            heard(age > 5, 2, x, y, 0.5f);
    } else {
        float u = (age - 12) / 2;
        flies = true, x = x0 + dir * 240 * u * u, y = y0 - 130 * u;
    }
    if (flies)
        art = bird_art(STARLING, t, 3.6f, 0.3f, 0);
    add_thing(art, to_x(x), to_y(y + (flies ? 12 : 2)), x, low + 15, look, 1 - ramp(age, 13, 14));
}

/* The feast of a home on some evenings: a fire, lanterns on a line, and the children dance round it hand in hand. */
static bool feast(const House *h, const Home *m)
{
    float on = ramp(hour, 0.700f, 0.725f) * (1 - ramp(hour, 0.865f, 0.89f)) * (1 - ramp(rain, 0.05f, 0.3f)), t = world.v[0][0];
    float rare = 0.13f;
    if (on < 0.02f || !m->yard || m->full || homes_of[h->player & 15] < TOWN || hash1(h->id, 180 + today) > rare)
        return false;
    float x = m->x, y = m->y, side;
    add_thing(ART_LANTERNS + ((int)(t * 1.6f) & 1), to_x(x), to_y(y - 13), x, y - 15, false, on);
    for (int k = 0; k < 7; k++) {
        static const float glow_[4][3] = {{1, 0.40f, 0.18f}, {1, 0.72f, 0.24f}, {0.50f, 0.90f, 0.40f}, {0.40f, 0.62f, 1}};
        float u = ((float)k + 0.8f) / 7.6f;
        light(to_x(x - 44 + 88 * u), to_y(y - 13 - 34 + 32 * u * (1 - u)), 30, glow_[k % 4][0], glow_[k % 4][1], glow_[k % 4][2], 0.26f * on);
    }
    add_thing(ART_CINDERS, to_x(x), to_y(y + 6), x, y, false, on);
    add_thing(ART_FLAME + (int)(t * 22 + 7 * hash1(h->id, 181)) % FLAMES, to_x(x), to_y(y), x, y + 0.5f, false, on);
    light(to_x(x), to_y(y - 8), 74, 1, 0.55f, 0.18f, (0.62f + 0.06f * sinf(t * 11)) * on);
    for (int k = 0; k < 6; k++) {
        /* they run round, turn about after a while, and hop to the drum */
        float turn = 10 * sinf(t * 0.09f + (float)(h->id % 7)), a = turn + 1.0472f * (float)k, d = cosf(t * 0.09f + (float)(h->id % 7)) < 0 ? -1.0f : 1.0f;
        float cx = x + 31 * cosf(a), cy = y + 2 + 11 * sinf(a);
        child(h, k, cx, cy, 3.5f * fabsf(sinf(t * 6.2832f + 1.57f * (float)(k & 1))), -31 * sinf(a) * d, 11 * cosf(a) * d, 31 * fabsf(turn) + (float)k * 3, on);
    }
    feast_near = SDL_max(feast_near, in_view(x, y, &side) * on);
    return true;
}

/* the ground of a swamp */
static bool swamp(float x, float y)
{
    int cx, cy;
    if (!cell_below(x, y, &cx, &cy) || seen_at(x, y) < 0.8f)
        return false;
    uint32_t at = cell_at(cx, cy), type = RB(RD(MAP_CELLS) + at * 4 + 1);
    return (type == 80 || type == 81 || type == 21) && !stands_here(at);
}

/* Small cold flames that wander over the swamp at night, go out, and burn again somewhere else. */
static void wisps(void)
{
    float t = world.v[0][0], z = world.v[0][1], alpha = ramp(night, 0.5f, 0.85f) * (1 - ramp(rain, 0.1f, 0.5f)) * (1 - 0.7f * world.v[2][2]);
    if (alpha < 0.05f || z < 0.45f)
        return;
    int x0 = (int)floorf(-world.v[1][0] / z / 130), y0 = (int)floorf(-world.v[1][1] / z / 90);
    int nx = (int)(world.v[1][2] / z / 130) + 2, ny = (int)(world.v[1][3] / z / 90) + 2;
    for (int j = y0; j < y0 + ny; j++)
        for (int i = x0; i < x0 + nx; i++) {
            uint32_t s = (uint32_t)(i * 5003 + j);
            float u = t / 19 + hash1(s, 191), n = floorf(u), a = u - n;
            uint32_t now_ = s + (uint32_t)n * 977;
            if (hash1(now_, 192) > 0.62f)
                continue;
            float x = ((float)i + hash1(now_, 193)) * 130 + 26 * sinf(a * 5 + 6 * hash1(s, 194)), y = ((float)j + hash1(now_, 195)) * 90 + 9 * sinf(a * 8);
            float on = alpha * ramp(a, 0, 0.14f) * (1 - ramp(a, 0.80f, 1)) * (0.80f + 0.20f * sinf(t * 7 + 9 * hash1(s, 196)));
            if (on < 0.03f || !swamp(x, y))
                continue;
            float up = 7 + 3 * sinf(t * 1.3f + 7 * hash1(s, 197));
            add_thing(ART_WISP + (int)(t * 7 + 4 * hash1(s, 198)) % 4, to_x(x), to_y(y - up), x, y, hash1(s, 199) < 0.5f, on);
            light(to_x(x), to_y(y - up - 6), 40, 0.26f, 0.86f, 0.84f, 0.42f * on);
        }
}

static void wonders_among(void)
{
    float winter = world.v[2][2];
    wonder_clock();
    feast_near = 0;
    for (int i = 0; i < nbefore && patch_on(P_VILLAGE); i++) {
        const House *h = &before[i];
        const Home *m = &homes[h->id % HOMES];
        if (!HOUSE(h->type) || m->id != h->id)
            continue;
        feast(h, m);
        /* where the washing hangs in summer some build a snowman */
        float mine = hash1(h->id, 185);
        if (m->line && mine < 0.20f)
            add_thing(ART_SNOWMAN + (hash1(h->id, 186) < 0.5f), to_x(m->wx), to_y(m->wy + 5), m->wx, m->wy, false, ramp(winter, 0.62f, 0.85f));
    }
    wisps();
    if (wonder.on && wonder.what == FOXES)
        foxes(world.v[0][0] - wonder.born);
    if (wonder.on && wonder.what == CROW)
        crow(world.v[0][0] - wonder.born);
}

/* ---- in the air ---- */

/* how much desert lies round a point, 0 to 1 */
static float sandy(float x, float y)
{
    static const float at[5][2] = {{0, 0}, {60, 0}, {-60, 0}, {0, 34}, {0, -34}};
    float sum = 0;
    for (int i = 0; i < 5; i++) {
        int cx, cy;
        if (cell_below(x + at[i][0], y + at[i][1], &cx, &cy)) {
            uint32_t type = RB(RD(MAP_CELLS) + cell_at(cx, cy) * 4 + 1);
            sum += type == 64 || type == 65 || type == 20 ? 0.2f : 0;
        }
    }
    return sum;
}

/* It rises over the whole desert, fast and low; grass and rock beside it stay clear. */
static void sandstorm(float age)
{
    float t = world.v[0][0], z = world.v[0][1], on = ramp(age, 0, 8) * (1 - ramp(age, 28, 38)), gust = 0.75f + 0.25f * sinf(t * 0.9f), dir = wonder.dir, much = 0;
    const float W = 1100, H = 620;
    for (int k = 0; k < 230; k++) {
        float a = hash1((uint32_t)k, 201), b = hash1((uint32_t)k, 202), c = hash1((uint32_t)k, 203), fast = 150 + 130 * c;
        float x = wonder.x + SDL_fmodf(a * W + t * fast + 1e4f, W) * dir - W / 2 * dir, y = wonder.y + (b - 0.5f) * H + 9 * sinf(t * 1.7f + 20 * a);
        float edge = 1 - ramp(fabsf(x - wonder.x) / W * 2, 0.75f, 1), here = sandy(x, y) * edge * seen_at(x, y);
        /* heard where it is seen */
        if (to_x(x) > 0 && to_x(x) < (float)view_w && to_y(y) > 0 && to_y(y) < (float)view_h)
            much += here;
        sized(ART_SAND + k % 3, to_x(x), to_y(y - 10 - 22 * c), dir < 0, 1.9f + 2.3f * c, (0.90f + 0.16f * b) * (0.35f + 0.65f * (1 - night)), SDL_min(0.94f, on * gust * here * (0.85f + 0.45f * a)));
    }
    sand_near = SDL_min(1, much / 60) * on * SDL_min(1, z);
    draw_sized();
}

/* a gust catches the leaves between the houses and turns them up in a ring */
static void whirl(float age)
{
    float t = world.v[0][0], on = ramp(age, 0, 1.2f) * (1 - ramp(age, 5.6f, 8)), mx = wonder.x + wonder.dir * 9 * (age - 3) + 6 * sinf(age * 1.4f), my = wonder.y + 4 * sinf(age);
    for (int k = 0; k < 34; k++) {
        float a = hash1((uint32_t)k, 211), b = hash1((uint32_t)k, 212), u = t * (0.16f + 0.10f * a) + b, up = u - floorf(u), wide = (5 + 21 * powf(up, 0.8f)) * (0.75f + 0.5f * b);
        float turn = age * (5.4f - 2.2f * up) + 6.2832f * a + 9 * b, x = mx + wide * cosf(turn) + 5 * up * sinf(age * 2), y = my + 0.36f * wide * sinf(turn) - 62 * up;
        float alpha = on * SDL_min(1, up * 8) * (1 - ramp(up, 0.75f, 1));
        int art = ART_GUST + (k % 3) * 4 + (int)(t * 9 + 20 * a) % 4;
        if (up < 0.4f)
            sized(art, to_x(x), to_y(my + 0.36f * wide * sinf(turn) + 3), false, 1.7f, 0, 0.25f * alpha);
        sized(art, to_x(x), to_y(y), false, 1.9f, 0.92f + 0.08f * sinf(turn), alpha);
    }
    draw_sized();
}

static void wonders_above(void)
{
    sand_near = 0;
    if (!wonder.on)
        return;
    if (wonder.what == SANDSTORM)
        sandstorm(world.v[0][0] - wonder.born);
    else if (wonder.what == WHIRL)
        whirl(world.v[0][0] - wonder.born);
}
