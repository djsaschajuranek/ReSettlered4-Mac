/* What the seasons and the weather sound like, softly under the game: part of world.c. The clips are the game's
 * own, which it hardly uses (rain and thunder never); rain, wind,
 * footsteps, the owl and a feast's tune are made in runtime/weather_sound.c. */
enum { CLIP_BIRD = 1, CLIP_GULL = 25, CLIP_CRICKET = 27, CLIP_SEA = 35, CLIP_RIVER = 36, CLIP_FIRE = 48, CLIP_THUNDER = 51 };

/* loud 0 to 100, side -1 left to 1 right; rand is the C library's, which the game uses for its clips too */
static void clip(int which, float loud, float side)
{
    uint32_t sounds = RD(SOUND_MANAGER);
    if (!sounds || !RD(SOUND_ENGINE) || loud < 1)
        return;
    CPU saved = cpu;
    PUSH32(0);                          /* once */
    PUSH32(100);                        /* its own speed */
    PUSH32((uint32_t)(64 + 40 * side));
    PUSH32((uint32_t)loud);
    PUSH32((uint32_t)which);
    ECX = sounds;
    guest_call(FN_PLAY_SOUND);
    cpu = saved;
}

/* true about every so many seconds, at uneven times */
static bool due(uint64_t *next, float seconds)
{
    uint64_t now = SDL_GetTicks();
    if (now < *next)
        return false;
    bool first = !*next;
    *next = now + (uint64_t)(1000 * seconds * (0.4f + 1.2f * SDL_randf()));
    return !first;
}

/* What lies around the middle of the picture is heard close up: the water, by its kind, and a fire. */
static void close_sounds(float day)
{
    static uint64_t waters, gull, fire;
    float near = close_up(), z = world.v[0][1], w = world.v[1][2] / z, h = world.v[1][3] / z;
    if (near <= 0)
        return;
    int seen[4] = {0}, side[4] = {0};
    for (int i = 0; i < 25; i++) {
        int kind = water_at((float)(i % 5 + 1) / 6 * w - world.v[1][0] / z, (float)(i / 5 + 1) / 6 * h - world.v[1][1] / z, 0);
        if (kind > 0 && kind < 4)
            seen[kind]++, side[kind] += i % 5 - 2;
    }
    int most = seen[WATER_SEA] ? WATER_SEA : seen[WATER_RIVER] ? WATER_RIVER : seen[WATER_LAKE] ? WATER_LAKE : 0;
    float much = most ? SDL_min((float)seen[most] / 6, 1) : 0, pan = most ? (float)side[most] / (float)seen[most] / 2 : 0;
    /* ice and snow hush a river, and a lake says little at any time */
    if (most == WATER_SEA && due(&waters, 4.5f))
        clip(CLIP_SEA, near * (10 + 16 * much), pan);
    if (most == WATER_RIVER && due(&waters, 4))
        clip(CLIP_RIVER, near * (9 + 13 * much) * (1 - 0.6f * world.v[2][2]), pan);
    if (most == WATER_LAKE && due(&waters, 9))
        clip(CLIP_RIVER, near * (4 + 6 * much) * (1 - 0.8f * world.v[2][2]), pan);
    if (most == WATER_SEA && day > 0.5f && rain < 0.4f && due(&gull, 9))
        clip(CLIP_GULL, near * 14, SDL_randf() * 2 - 1);
    if (fires_near > 0 && due(&fire, 2.2f))
        clip(CLIP_FIRE, near * 24 * SDL_min(fires_near, 1), 0);
}

static uint64_t thunder;                /* when the last flash will be heard */

static void nature_sounds(float bolt)
{
    static uint64_t bird, cricket, owl;
    uint32_t sounds = RD(SOUND_MANAGER);
    float spring = world.v[2][0], autumn = world.v[2][1], winter = world.v[2][2], snow = world.v[3][1], storm = world.v[4][1];
    float summer = SDL_max(0, 1 - spring - autumn - winter), side = SDL_randf() * 2 - 1;
    /* the pioneer digs like the digger, picture for picture, yet the game gives only the digger a sound */
    if (!RD(JOB_SOUNDS + LIST_PIONEER_DIGS * 8))
        for (uint32_t i = 0; i < 8; i += 4)
            WD(JOB_SOUNDS + LIST_PIONEER_DIGS * 8 + i, RD(JOB_SOUNDS + LIST_DIGGER_DIGS * 8 + i));
    if (!sounds || !RD(SOUND_ENGINE))
        return;
    float volume = effects_volume();
    if (patch_on(P_WEATHER)) {
        /* a storm of snow is wind alone, muffled snowfall next to none */
        float wind = SDL_max(storm, SDL_max(0.30f * winter, 0.22f * autumn)) + 0.12f * rain;
        wind = SDL_max(wind, 0.95f * sand_near);
        weather_sound(rain * (0.7f + 0.3f * storm), SDL_min(wind * (1 - 0.35f * snow * (1 - storm)), 1), volume);
        if (bolt > 0.6f && !thunder)
            thunder = SDL_GetTicks() + 500 + (uint64_t)(1800 * SDL_randf());
        if (thunder && SDL_GetTicks() >= thunder) {
            clip(CLIP_THUNDER, 38 + 22 * SDL_randf(), side * 0.6f);
            thunder = 0;
        }
    }
    if (!patch_on(P_NATURE))
        return;
    feast_sound(patch_on(P_VILLAGE) ? feast_near : 0);
    float day = 1 - night, dry = 1 - SDL_min(1, rain * 1.5f);
    float sing = day * dry * (spring + 0.45f * summer + 0.2f * autumn);
    if (sing > 0.05f && due(&bird, 1.6f / sing))
        clip(CLIP_BIRD, 7 + 12 * SDL_randf(), side);
    float chirp = dry * summer * (0.55f + 0.45f * night);
    if (chirp > 0.05f && due(&cricket, 1.4f / chirp))
        clip(CLIP_CRICKET, 8 + 10 * SDL_randf(), side);
    if (night > 0.6f && dry > 0.6f && due(&owl, 26))
        owl_sound((0.35f + 0.45f * SDL_randf()) * volume, side * 0.8f);
    close_sounds(1 - night);
}
