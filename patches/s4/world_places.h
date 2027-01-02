/* world.c: what makes each map another one, for the eye only. Round every player's start the land looks like its
 * people: the trees, flowers and stones, and the ground (world.metal: homeland). Out in the land lie a few old places.
 * Where they lie follows from the number this game was given (season_start) and from the land: so they are the same for
 * both players and after a load. Only where magic has turned desert or swamp into meadow may a load move some. What the
 * player sees standing in their way hides them. */

/* ---- the peoples' land ---- */

#define STARTS 8
#define HOME_NEAR 20.0f                 /* cells from the start to where it begins to fade, and to where it ends */
#define HOME_FAR 52.0f
typedef struct { int x, y, people; float turn; } Start;
static Start homelands[STARTS];
static int nhomelands;

/* from a start to a cell, in its widths; world.metal reckons the same */
static float home_far(const Start *h, float x, float y)
{
    float dy = (y - (float)h->y) * 0.5f, dx = x - (float)h->x - dy;
    return hypotf(dx, dy * 1.27f) + 3.5f * sinf(dx * 0.21f + h->turn) + 3.0f * sinf(dy * 0.27f + dx * 0.10f + h->turn * 1.3f);
}

static float home_share(int x, int y, int *people)
{
    float most = 0;
    for (int i = 0; i < nhomelands; i++) {
        float k = ramp(-home_far(&homelands[i], (float)x, (float)y), -HOME_FAR, -HOME_NEAR);
        if (k > most)
            most = k, *people = homelands[i].people;
    }
    return most;
}

/* Romans, Vikings, Maya, the Dark Tribe, Trojans */
#define PEOPLES 5
static const uint8_t home_trees[PEOPLES][6] = {{15, 15, 16, 16, 1, 15}, {9, 9, 10, 10, 5, 9}, {11, 12, 21, 22, 13, 14}, {17, 18, 17, 18, 17, 18}, {17, 17, 18, 18, 19, 17}};
static const uint16_t dark_trees[6] = {243, 244, 245, 247, 326, 324};
static const uint16_t home_small[PEOPLES][8] = {
    {412, 412, 410, 409, 268, 296, 410, 412}, {303, 304, 411, 411, 406, 266, 303, 411}, {485, 264, 267, 446, 408, 269, 485, 267},
    {323, 331, 467, 468, 404, 332, 403, 331}, {296, 298, 404, 333, 263, 409, 296, 298},
};
static const uint16_t home_stones[PEOPLES][4] = {{289, 377, 290, 379}, {286, 291, 289, 287}, {289, 286, 289, 291}, {321, 319, 320, 314}, {281, 277, 285, 276}};
static const uint16_t home_large[PEOPLES][4] = {{375, 377, 336, 379}, {292, 271, 288, 293}, {481, 309, 310, 481}, {316, 486, 319, 321}, {416, 378, 377, 274}};

/* a picture of the scenery into an object's info: what the game's own objects ask for */
static void scenery(uint32_t info, int job, int frame)
{
    CPU saved = cpu;
    PUSH32(1), PUSH32((uint32_t)frame), PUSH32((uint32_t)job), PUSH32(info);
    ECX = RD(GFX_MANAGER);
    guest_call(FN_SCENERY_PICTURE);
    cpu = saved;
}

/* how many pictures a job has; the game takes the first for one past the last */
static int scenery_frames(int job)
{
    static uint8_t known[600];
    if (!known[job]) {
        CPU saved = cpu;
        PUSH32((uint32_t)job);
        ECX = RD(GFX_MANAGER);
        guest_call(FN_SCENERY_FRAMES);
        known[job] = (uint8_t)SDL_clamp((int)EAX, 1, 255);
        cpu = saved;
    }
    return known[job];
}

/* A tree keeps its age and what happens to it, but is of the kind that grows with the people. One object stands for
 * all full-grown ones of a kind, so where this one is only the pass knows. */
static void home_tree(uint32_t o, uint32_t info)
{
    int people = 0, x = (int)RD(EBP - PASS_COLUMN), y = now.row;
    uint32_t at = (uint32_t)y << 16 | (uint32_t)x;
    float k = home_share(x, y, &people);
    int age = (int)RW(o + TREE_JOB) - (4 + 11 * (now.s.species - 1));
    if (hash1(at, 901) >= k || age < -3 || age > 7 || now.s.species < 1 || now.s.species > 22)
        return;
    uint32_t own = (uint32_t)(hash1(at, 902) * 6);
    int want = home_trees[people][own];
    now.s.species = want, now.s.id ^= (uint32_t)want << 24;
    int job = people == PEOPLE_DARK_TRIBE && age == 0 ? dark_trees[own] : 4 + 11 * (want - 1) + age, frame = RB(o + TREE_FRAME);
    /* it falls in as many steps as its real kind, from the first picture to the last */
    if (age == 1 || age == 7) {
        int real = scenery_frames(RW(o + TREE_JOB));
        frame = real > 1 ? SDL_min(frame, real - 1) * (scenery_frames(job) - 1) / (real - 1) : 0;
    }
    scenery(info, job, frame);
}

/* ---- the spots: single pictures at a cell ---- */

typedef struct {
    uint16_t x, y, job;
    uint8_t reach;                      /* so many cells round it must be free */
} Spot;
static Spot *spots;
static int nspots, cap_spots, next_spot;
static uint32_t places_key, places_map;

static void add_spot(float x, float y, int job, int reach)
{
    int n = (int)RD(MAP_WIDTH);
    if (x < 4 || y < 4 || x > (float)n - 5 || y > (float)n - 5)
        return;
    if (nspots == cap_spots && !(spots = realloc(spots, (size_t)(cap_spots = cap_spots * 2 + 512) * sizeof *spots)))
        fatal("out of memory for the living map");
    spots[nspots++] = (Spot){(uint16_t)lroundf(x), (uint16_t)lroundf(y), (uint16_t)job, (uint8_t)reach};
}

static int spot_order(const void *a, const void *b)
{
    const Spot *p = a, *q = b;
    return p->y != q->y ? p->y - q->y : p->x - q->x;
}

/* meadow, and the ways and grounds of houses that were one */
static bool green(uint32_t type) { return type >= 16 && type <= 31; }
static bool sand_type(uint32_t type) { return type == 64 || type == 65; }
enum { ON_GREEN = 1, ON_SAND = 2 };
static bool place_on(uint32_t map, int x, int y, int ground)
{
    uint32_t type = RB(map + cell_at(x, y) * 4 + 1);
    return ((ground & ON_GREEN) && green(type)) || ((ground & ON_SAND) && sand_type(type));
}

static bool built_on(uint32_t at)
{
    return house_ground(at) || stands_here(at);
}

/* Something else of the game's scenery has the cell. Who only walks there is none of it. */
static bool scenery_here(uint32_t at)
{
    for (int l = 0; l < 2; l++) {
        uint32_t id = RW(RD(l ? MAP_LAYER_LOWER : MAP_LAYER_UPPER) + at * 2), o = id ? RD(MAP_OBJECTS + id * 4) : 0;
        if (o && RD(o) == VT_DECO)
            return true;
    }
    return false;
}

/* ---- the old places ---- */

typedef struct { int16_t job, x, y; uint8_t reach; } Piece;     /* in the game's pixels from the middle */
typedef struct { uint8_t ground, theme; Piece p[9]; } Group;
/* themes: 1 the lost empire, 2 the north, 3 the jungle, 4 the peasants', 5 the caravan's, 6 the ghosts' */
/* nothing that a house makes or takes: no vines, hives, sunflowers, grey rocks */
static const Group groups[] = {
    {ON_GREEN | ON_SAND, 1, {{376, 0, 0, 3}, {378, -96, 36, 1}, {377, 104, 44, 2}, {336, -66, -52, 1}, {379, 70, -48, 2}, {374, 168, -8, 2}}},
    {ON_GREEN | ON_SAND, 1, {{336, 0, 0, 1}, {377, 62, 26, 2}, {268, -36, 14, 0}, {296, 40, -16, 0}}},
    {ON_GREEN, 2, {{292, -84, 0, 1}, {288, -40, -40, 1}, {292, 30, -42, 1}, {293, 80, -4, 1}, {288, 40, 38, 1}, {292, -36, 40, 1}, {411, 0, 0, 0}}},
    {ON_GREEN, 2, {{271, 0, 0, 2}, {288, -92, 12, 1}, {411, 60, 20, 0}, {303, -40, 34, 0}, {292, 84, -30, 1}}},
    {ON_GREEN | ON_SAND, 3, {{481, -92, 4, 1}, {481, -22, -18, 1}, {481, 52, 0, 1}, {482, 128, 42, 2}, {485, -56, 30, 0}}},
    {ON_GREEN, 3, {{310, 0, 0, 3}, {289, 96, 8, 1}, {267, -84, 20, 0}, {446, 60, 40, 0}, {481, -110, -36, 1}}},
    {ON_GREEN, 4, {{311, 0, 0, 1}, {410, 62, 0, 0}, {409, -62, 18, 0}, {412, 10, 48, 0}, {408, 44, 34, 0}, {411, -38, -16, 0}}},
    {ON_GREEN, 4, {{309, 0, 0, 3}, {391, -78, 4, 1}, {390, 76, -28, 1}, {387, 82, 22, 1}, {409, -40, 48, 0}}},
    {ON_GREEN | ON_SAND, 5, {{274, 0, 0, 2}, {272, 104, 22, 1}, {273, -64, 36, 1}, {404, 46, -38, 0}}},
    {ON_SAND, 5, {{279, 0, 0, 1}, {281, 76, 14, 1}, {283, -76, 10, 1}, {340, 34, 48, 0}, {272, -30, 62, 1}}},
    {ON_SAND, 5, {{270, 0, 0, 0}, {341, 58, -24, 0}, {272, 72, 26, 1}, {340, -66, 18, 0}, {277, -120, -14, 1}}},
    {ON_GREEN, 6, {{271, 0, 0, 2}, {295, 76, 10, 1}, {295, -74, -14, 1}, {273, -58, 36, 1}, {486, 112, 46, 1}, {403, 34, -40, 1}}},
    {ON_GREEN, 6, {{312, 0, 0, 2}, {405, 76, 6, 0}, {405, -74, 22, 0}, {406, -50, -28, 0}, {404, 50, -40, 1}}},
    {ON_GREEN, 6, {{339, 0, 0, 3}, {292, -124, 8, 1}, {331, 74, 26, 0}, {331, -60, 40, 0}, {288, 110, -36, 1}}},
    {ON_GREEN | ON_SAND, 1, {{262, 0, 0, 4}, {264, -96, 30, 0}, {296, 92, 28, 0}, {296, 20, 54, 0}}},
};
#define GROUPS (int)SDL_arraysize(groups)
#define MAGIC_GATE 339

/* ---- the great ones: pictures of our own sheet, in half pixels ---- */

typedef struct { float x, y; } Foot;
enum { RUIN, BEACON, COLOSSUS, GREATS };
typedef struct {
    int x, y, w, h;                     /* on the sheet; for the winter one sheet further down */
    float mx, my;                       /* the point that lies on its cell */
    Foot foot[40];                      /* where the water breaks */
    int feet;
} Great;
static Great greats[GREATS];
static uint32_t *great_px;
static GpuTex *great_tex;
#define GREAT_W 1280
#define GREAT_H 920

typedef struct { int kind, x, y; bool flip, taken, ship; float shown; uint64_t at, looked; } Site;
#define SITES 6
#define GREAT_EDGE 44                   /* cells from the map's edge */
static Site sites[SITES];
static int nsites;

#ifdef __APPLE__
extern const unsigned char world_ruin[], world_rock[];
#endif

static uint32_t *great_at(int x, int y) { return x < 0 || y < 0 || x >= GREAT_W || y >= GREAT_H ? NULL : &great_px[y * GREAT_W + x]; }

#ifdef __APPLE__
/* one of our own pictures: width and height, 256 colours, a byte for each dot */
static void place_own(const unsigned char *file, int x0, int y0, int *w, int *h)
{
    *w = file[0] | file[1] << 8, *h = file[2] | file[3] << 8;
    for (int y = 0; y < *h; y++)
        for (int x = 0; x < *w; x++) {
            const unsigned char *c = file + 4 + 4 * file[4 + 1024 + y * *w + x];
            uint32_t *to = great_at(x0 + x, y0 + y);
            if (to && c[3])
                *to = (uint32_t)c[3] << 24 | (uint32_t)c[2] << 16 | (uint32_t)c[1] << 8 | c[0];
        }
}

/* One of the game's, from the player's copy, smaller: its foot comes to lie at fx, fy. What burns on it glows. */
static bool place_theirs(int job, float size, int fx, int fy, float burns)
{
    int w = 0, h = 0, low = 0, left = 9999, right = 0;
    uint32_t *from = game_picture(opt.game_dir, SCENERY_FILE, job, 0, &w, &h);
    if (!from || w > 1000 || h > 1000) {
        rt_log("no great places: picture %d cannot be read", job);
        free(from);
        return false;
    }
    for (int i = 0; i < w * h; i++)
        if (from[i] >> 24 == 255)
            low = i / w, left = SDL_min(left, i % w), right = SDL_max(right, i % w);
    int W = (int)((float)w * size), H = (int)((float)h * size), x0 = fx - (int)((float)(left + right) / 2 * size), y0 = fy - (int)((float)low * size);
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            float sum[3] = {0}, solid = 0, shade = 0, all = 0;
            for (float v = (float)y / size; v < ((float)y + 1) / size; v += 0.5f)
                for (float u = (float)x / size; u < ((float)x + 1) / size; u += 0.5f) {
                    uint32_t c = from[SDL_min((int)v, h - 1) * w + SDL_min((int)u, w - 1)];
                    bool is = c >> 24 == 255;
                    for (int i = 0; i < 3 && is; i++)
                        sum[i] += (float)(c >> (16 - 8 * i) & 255);
                    solid += is, shade += !is && c, all++;
                }
            uint32_t *to = great_at(x0 + x, y0 + y);
            if (!to || (solid < all / 2 && shade < all / 2))
                continue;
            if (solid < all / 2) {
                if (*to >> 24 < 255)
                    *to = 90u << 24;
                else
                    *to = blended(*to, 0.34f, 0, 0, 0, 1);
                continue;
            }
            float r = sum[0] / solid, g = sum[1] / solid, b = sum[2] / solid;
            bool fire = (float)y < burns * (float)H && r > 185 && r > b * 1.9f && g > 70;
            *to = (fire ? 253u : 255u) << 24 | (uint32_t)b << 16 | (uint32_t)g << 8 | (uint32_t)r;
        }
    free(from);
    return true;
}

#endif

static void make_greats(void)
{
    int w = 0, h = 0;
    great_px = calloc((size_t)GREAT_W * GREAT_H * 2, 4);
    if (!great_px)
        fatal("out of memory for the living map");
#ifdef __APPLE__
    place_own(world_ruin, 0, 0, &w, &h);
    greats[RUIN] = (Great){.w = w, .h = h, .mx = 400, .my = 400};
    place_own(world_rock, 880, 240, &w, &h);
    if (place_theirs(479, 0.76f, 880 + 222, 240 + 66, 0.3f))
        greats[BEACON] = (Great){.x = 880, .w = SDL_min(w, GREAT_W - 880), .h = 240 + h, .mx = 205, .my = 240 + 170};
    if (place_theirs(480, 0.66f, 130, 650 + 245, 0.35f))
        greats[COLOSSUS] = (Great){.y = 650, .w = 320, .h = 262, .mx = 130, .my = 225};
#endif
    for (int i = 0; i < GREATS; i++) {
        Great *g = &greats[i];
        for (int x = 12; x < g->w && i != COLOSSUS && g->feet < (int)SDL_arraysize(g->foot); x += 22)
            for (int y = g->h - 1; y > 0; y--)
                if (*great_at(g->x + x, g->y + y) >> 24 == 255) {
                    if (y > g->h / 2)
                        g->foot[g->feet++] = (Foot){(float)x, (float)y};
                    break;
                }
    }
    /* snow on every edge that looks up */
    for (int x = 0; x < GREAT_W; x++) {
        int left = 0, thick = 5 + (int)(3 * sinf((float)x * 0.21f) + 2 * sinf((float)x * 0.083f) + 2 * hash1((uint32_t)x / 3, 12));
        uint32_t above = 0;
        for (int y = 0; y < GREAT_H; y++) {
            uint32_t c = great_px[y * GREAT_W + x], dot = c;
            bool solid = c >> 24 == 255;
            int r = (int)(c & 255), g = (int)(c >> 8 & 255), b = (int)(c >> 16 & 255);
            if (!solid || (g > b + 14 && g >= r - 6))
                left = SDL_max(left, thick);            /* grass is white all over, and so is what rises from behind */
            /* a ledge: bright below dark */
            else if (above && left <= 0 && r + g + b > (int)((above & 255) + (above >> 8 & 255) + (above >> 16 & 255)) + 130 && hash1((uint32_t)(x / 4 + y / 3 * 997), 13) < 0.6f)
                left = 3;
            if (solid && left-- > 0) {
                float l = 0.80f + 0.20f * (float)(r + g + b) / 420 - (left ? 0 : 0.14f);
                dot = rgba(SDL_min(l * 0.93f, 0.95f), SDL_min(l * 0.97f, 0.98f), SDL_min(l * 1.04f, 1), 255);
            }
            above = solid ? c : 0;
            great_px[(y + GREAT_H) * GREAT_W + x] = dot;
        }
    }
    great_tex = gpu_tex_new(GREAT_W, GREAT_H * 2);
    gpu_tex_upload_own(great_tex, great_px, 0, 0, GREAT_W, GREAT_H * 2);
    great_px = NULL;
}

/* where a dot of the picture lies, in cells from the site's own */
static void great_cell(const Site *s, float dx, float dy, int *x, int *y)
{
    const Great *g = &greats[s->kind];
    float px = (dx - g->mx) / 2 * (s->flip ? -1 : 1), py = (dy - g->my) / 2;
    *y = s->y + (int)lroundf(py / 12), *x = s->x + (int)lroundf(px / 24 + py / 24);
}

/* dots that must lie in the sea, and dots that must lie on land */
static const Foot ruin_sea[] = {{220, 430}, {320, 520}, {430, 570}, {560, 560}, {660, 500}, {700, 400}, {560, 400}, {430, 460}, {740, 600}, {330, 590}, {560, 625}, {800, 460}, {640, 330}},
                  ruin_land[] = {{60, 270}, {150, 190}, {20, 200}, {100, 120}}, beacon_sea[] = {{70, 400}, {130, 480}, {220, 510}, {300, 480}, {330, 400}, {210, 430}, {350, 500}},
                  beacon_land[] = {{30, 300}, {60, 260}, {0, 250}};

static bool great_fits(uint32_t map, const Site *s)
{
    int n = (int)RD(MAP_WIDTH), x, y, wrong = 0;
    if (s->kind == COLOSSUS) {
        for (int b = -6; b <= 6; b += 3)
            for (int a = -5; a <= 5; a += 2)
                wrong += !place_on(map, s->x + a + b / 2, s->y + b, ON_GREEN | ON_SAND) && RB(map + cell_at(s->x + a + b / 2, s->y + b) * 4 + 1) != 48;
        return wrong < 3;
    }
    const Foot *sea = s->kind == RUIN ? ruin_sea : beacon_sea, *land = s->kind == RUIN ? ruin_land : beacon_land;
    int nsea = s->kind == RUIN ? (int)SDL_arraysize(ruin_sea) : (int)SDL_arraysize(beacon_sea), nland = s->kind == RUIN ? (int)SDL_arraysize(ruin_land) : (int)SDL_arraysize(beacon_land);
    for (int i = 0; i < nsea; i++) {
        great_cell(s, sea[i].x, sea[i].y, &x, &y);
        if (x < 3 || y < 3 || x > n - 4 || y > n - 4 || water[cell_at(x, y)] != WATER_SEA || shore[cell_at(x, y)] <= 128)
            return false;
    }
    for (int i = 0; i < nland; i++) {
        great_cell(s, land[i].x, land[i].y, &x, &y);
        wrong += x < 3 || y < 3 || x > n - 4 || y > n - 4 || shore[cell_at(x, y)] > 128;
    }
    return !wrong;
}

static bool far_from_all(const int (*at)[2], int nat, int x, int y, float starts, float others)
{
    for (int i = 0; i < nhomelands; i++)
        if (home_far(&homelands[i], (float)x, (float)y) < starts)
            return false;
    for (int i = 0; i < nat; i++) {
        float dy = (float)(y - at[i][1]) / 2, dx = (float)(x - at[i][0]) - dy;
        if (hypotf(dx, dy) < others)
            return false;
    }
    return true;
}

static void find_places(uint32_t map, uint32_t n)
{
    int at[40][2], nat = 0, size = (int)n;
    uint32_t mix = season_start();
    nhomelands = 0;
    for (uint32_t p = 1; p <= RD(PLAYER_COUNT) && nhomelands < STARTS; p++) {
        uint32_t a = PLAYER_PEOPLE + p * PLAYER_SIZE, x = RD(a + PLAYER_START_X), y = RD(a + PLAYER_START_Y), people = RD(a);
        if (!x || !y || x >= n || y >= n || people >= PEOPLES)
            continue;
        homelands[nhomelands++] = (Start){(int)x, (int)y, (int)people, 6.28f * hash1(x * 1031 + y, 903)};
        mix = mix * 31 + x * 1009 + y;
    }
    nspots = nsites = 0;
    places_map = map;
    if (!great_tex)
        make_greats();
    /* the great ones first: they fit in few places */
    for (int i = 0; i < 4; i++) {
        int kind = i == 3 ? BEACON : i;
        if (!greats[kind].w || (i == 3 && n < 640) || hash1(mix, 910 + (uint32_t)i) > 0.8f)
            continue;
        Site best = {.kind = kind};
        float most = 0;
        /* mirrored their shadow falls to the wrong side: only where it fits no other way */
        for (int f = 0; f < (kind == COLOSSUS ? 1 : 2) && most <= 0; f++)
            for (int y = GREAT_EDGE; y < size - GREAT_EDGE; y++)
                for (int x = GREAT_EDGE; x < size - GREAT_EDGE; x++) {
                    uint32_t c = (uint32_t)y * n + (uint32_t)x;
                    int far = (int)shore[c] - 128;
                    if (water[c] != WATER_SEA || (kind == COLOSSUS ? far > -30 || far < -80 : far < 8))
                        continue;
                    Site s = {.kind = kind, .x = x, .y = y, .flip = f};
                    float own = hash1(c, mix + (uint32_t)i);
                    if (own > most && great_fits(map, &s) && far_from_all(at, nat, x, y, 45, 34))
                        best = s, most = own;
                }
        if (most > 0)
            sites[nsites++] = best, at[nat][0] = best.x, at[nat++][1] = best.y;
    }
    /* then the others: the chief theme's, a second one's and some of all */
    int want = SDL_clamp((int)(n * n / 45000), 4, 12) + nat, chief = 1 + (int)(hash1(mix, 920) * 6), second = 1 + (int)(hash1(mix, 921) * 6);
    uint32_t used = 0;
    for (int t = 0; t < 9000 && nat < want; t++) {
        uint32_t s = mix + (uint32_t)t * 7;
        int k = (int)(hash1(s, 922) * (float)GROUPS), x = 14 + (int)(hash1(s, 923) * (float)(size - 28)), y = 14 + (int)(hash1(s, 924) * (float)(size - 28));
        const Group *g = &groups[k];
        if ((used >> k & 1 && t < 6000) || (g->theme != chief && hash1(s, 925) > (g->theme == second ? 0.7f : 0.3f)))
            continue;
        bool fits = far_from_all(at, nat, x, y, 45, 28);
        for (int b = -8; b <= 8 && fits; b += 4)
            for (int a = -7; a <= 7 && fits; a += 2)
                fits = place_on(map, x + a + b / 2, y + b, g->ground);
        if (!fits)
            continue;
        used |= 1u << k;
        at[nat][0] = x, at[nat++][1] = y;
        bool flip = hash1(s, 926) < 0.5f;
        for (int i = 0; i < (int)SDL_arraysize(g->p) && g->p[i].job; i++) {
            float py = (float)g->p[i].y / 12, px = (float)g->p[i].x / 24 * (flip ? -1 : 1);
            add_spot((float)x + px + py / 2, (float)y + py, g->p[i].job, g->p[i].reach);
        }
    }
    /* the peoples' own */
    for (int i = 0; i < nhomelands; i++) {
        const Start *h = &homelands[i];
        for (int y = h->y - 100; y <= h->y + 100; y++)
            for (int x = h->x - 100; x <= h->x + 100; x++) {
                int people = 0;
                if (x < 4 || y < 4 || x >= size - 4 || y >= size - 4 || !green(RB(map + cell_at(x, y) * 4 + 1)))
                    continue;
                float k = home_far(h, (float)x, (float)y) < HOME_FAR ? home_share(x, y, &people) : 0;
                uint32_t c = cell_at(x, y);
                if (k <= 0 || people != h->people || hash1(c, 930) > k)
                    continue;
                /* in the middle of each block one larger thing at most */
                float own = hash1(c, 931);
                uint32_t pick = (uint32_t)(hash1(c, 932) * 8);
                bool wide = true;               /* no river, rock or shore beside it */
                for (int i = 0; i < 9 && own < 0.28f; i++)
                    wide &= green(RB(map + cell_at(x + (i % 3 - 1) * 3, y + (i / 3 - 1) * 4) * 4 + 1));
                if (x % 13 == 6 && y % 22 == 11 && own < 0.28f && wide)
                    add_spot((float)x, (float)y, home_large[people][pick / 2], 2);
                else if (own < 0.004f && wide)
                    add_spot((float)x, (float)y, home_stones[people][pick / 2], 1);
                else if (own < 0.055f && hash1((uint32_t)(x / 5 + y / 8 * 211), 933) < 0.7f)
                    add_spot((float)x, (float)y, home_small[people][pick], 0);
            }
    }
    /* two starts side by side may both have asked for a cell */
    qsort(spots, (size_t)nspots, sizeof *spots, spot_order);
    int kept = 0;
    for (int i = 0; i < nspots; i++)
        if (!kept || spot_order(&spots[i], &spots[kept - 1]))
            spots[kept++] = spots[i];
    nspots = kept;
}

/* the number and the starts come a moment after the map, in a game for two */
static void look_for_places(uint32_t map, uint32_t n)
{
    uint32_t key = season_start() * 31 + n;
    for (uint32_t p = 1; p <= RD(PLAYER_COUNT) && p <= STARTS; p++)
        for (uint32_t i = 0; i < 3; i++)
            key = key * 31 + RD(PLAYER_PEOPLE + p * PLAYER_SIZE + (const uint32_t[]){0, PLAYER_START_X, PLAYER_START_Y}[i]);
    if (key != places_key || map != places_map)
        places_key = key, find_places(map, n);
    /* no wreck at the foot of a great one */
    for (int i = 0; i < nsites; i++)
        for (int k = 0; k < 256; k++) {
            float dy = (float)(wrecks[k / 16][k % 16].y - sites[i].y) / 2, dx = (float)(wrecks[k / 16][k % 16].x - sites[i].x) - dy;
            wrecks[k / 16][k % 16].there &= hypotf(dx, dy) > 22;
        }
}

/* the starts in view, for the ground */
static void homes_in_view(void)
{
    int k = 0;
    for (int i = 0; i < nhomelands && patch_on(P_NATURE); i++) {
        const Start *h = &homelands[i];
        float x = ((float)h->x - (float)h->y / 2) * 24, y = (float)h->y * 12, z = world.v[0][1], reach = (HOME_FAR + 8) * 24;
        float left = -world.v[1][0] / z, top = -world.v[1][1] / z;
        if (x < left - reach || y < top - reach || x > left + world.v[1][2] / z + reach || y > top + world.v[1][3] / z + reach)
            continue;
        float *v = world.v[10 + k++];
        v[0] = x, v[1] = y, v[2] = (float)h->people, v[3] = h->turn;
    }
    world.v[9][2] = (float)k;
}

/* ---- drawing ---- */

static bool draws_spot;

static void draw_spot(const Spot *s)
{
    static uint32_t info;
    uint32_t at = cell_at(s->x, s->y), c = RD(MAP_CELLS) + at * 4;
    float px, py, z = world.v[0][1];
    cell_place(s->x, s->y, c, &px, &py);
    if (px < -160 * z || py < -60 * z || px > (float)view_w + 160 * z || py > (float)view_h + 260 * z)
        return;
    uint32_t light_now = object_light(at);
    if (light_now <= 0x11 || wear[at] > 90 || scenery_here(at))
        return;
    for (int b = -s->reach; b <= s->reach; b++)
        for (int a = -s->reach; a <= s->reach; a++)
            if (built_on(cell_at(s->x + a, s->y + b)))
                return;
    if (!info) {
        info = guest_alloc(0x2d0);
        memset(MEM_PTR(info), 0, 0x2d0);
    }
    uint32_t frames = 0;
    if (s->job == MAGIC_GATE) {
        frames = (uint32_t)scenery_frames(s->job);
        float k = night * game_light(c);
        light(px, py - 70 * z, 60, 0.95f, 0.85f, 0.30f, 0.9f * k), light(px, py - 20 * z, 130, 0.9f, 0.75f, 0.25f, 0.5f * k);
    }
    scenery(info, s->job, frames > 1 ? (int)(SDL_GetTicks() / 90 % frames) : 0);
    if (!RD(info) || !RD(info + 4))
        return;
    WB(info + INFO_OVER, 0), WB(info + INFO_KIND, 0x10), WB(info + INFO_SHOWN, 1);
    Tag before = now;
    bool was = asked;
    memset(&now, 0, sizeof now);
    now.mill = -1, now.row = s->y, now.place = (uint32_t)s->y << 16 | s->x;
    now.s.kind = SPRITE_DECO, now.s.id = 0x100000u + at;
    now.s.species = s->job >= 263 && s->job <= 269 ? 43 : s->job == 270 ? 50 : s->job >= 340 && s->job <= 342 ? s->job - 220 : 1000 + s->job;
    asked = true;
    CPU saved = cpu;
    PUSH32(info), PUSH32((uint32_t)(int32_t)(py * 65536)), PUSH32((uint32_t)(int32_t)(px * 65536)), PUSH32(light_now);
    guest_call(RD(OBJECT_DRAW_PTR));
    cpu = saved;
    now = before, asked = was;
}

/* before the objects of a row come those of the rows above it */
static void spots_until(int row)
{
    if (draws_spot || !patch_on(P_NATURE))
        return;
    draws_spot = true;
    while (next_spot < nspots && (int)spots[next_spot].y < row)
        draw_spot(&spots[next_spot++]);
    draws_spot = false;
}

static void spots_begin(void)
{
    int lo = 0, hi = nspots, top = (int)(-world.v[1][1] / world.v[0][1] / 12) - 8;
    while (lo < hi) {
        int m = (lo + hi) / 2;
        if ((int)spots[m].y < top)
            lo = m + 1;
        else
            hi = m;
    }
    next_spot = lo;
}

/* What is built there makes it go, and a ship that comes close lets it thin out: it must not sail through a rock. */
static void look_round(Site *s)
{
    const Great *g = &greats[s->kind];
    static const uint32_t ships[] = VT_SHIPS;
    bool statue = s->kind == COLOSSUS;
    float from = (float)g->h * (statue ? 0.45f : 0.22f), wide = statue ? 260 : (float)g->w * 0.9f, more = statue ? 0 : 140;    /* a ship is wide */
    s->taken = s->ship = false;
    for (float dy = from - more / 2; dy < (float)g->h + more / 2; dy += 20)
        for (float dx = -more; dx < wide + more; dx += 40) {
            int x, y;
            great_cell(s, dx, dy, &x, &y);
            uint32_t at = cell_at(x, y);
            bool under = dx >= 0 && dx < wide && dy >= from && dy < (float)g->h, show = houses_show(at);
            s->taken |= under && house_ground(at);
            for (int l = 0; l < 2 && show; l++) {
                uint32_t id = RW(RD(l ? MAP_LAYER_LOWER : MAP_LAYER_UPPER) + at * 2), o = id ? RD(MAP_OBJECTS + id * 4) : 0;
                if (!o)
                    continue;
                s->taken |= under && settlers_thing(RD(o));
                for (uint32_t i = 0; i < SDL_arraysize(ships); i++)
                    s->ship |= RD(o) == ships[i];
            }
        }
}

static float great_shade(float x, float y)
{
    int cx, cy;
    float z = world.v[0][1];
    if (!cell_below((x - world.v[1][0]) / z, (y - world.v[1][1]) / z, &cx, &cy))
        return 0;
    uint32_t at = cell_at(cx, cy);
    return powf(SDL_GetTicks() - lit_at[at] < 400 ? SDL_min(lit[at], 1) : fog_light(RD(MAP_CELLS) + at * 4), 1.6f);
}

static bool site_place(const Site *s, float *x, float *y, float *w, float *h)
{
    const Great *g = &greats[s->kind];
    float z = world.v[0][1] / 2;
    cell_place(s->x, s->y, RD(MAP_CELLS) + cell_at(s->x, s->y) * 4, x, y);
    *w = (float)g->w * z, *h = (float)g->h * z;
    *x -= (s->flip ? (float)g->w - g->mx : g->mx) * z, *y -= g->my * z;
    *x = floorf((*x - world.v[1][0]) / z) * z + world.v[1][0], *y = floorf((*y - world.v[1][1]) / z) * z + world.v[1][1];
    return *x < (float)view_w && *y < (float)view_h && *x + *w > 0 && *y + *h > 0;
}

/* in tiles, each corner as bright as the ground under it: none of it stands out of the unknown land */
static void draw_site(const Site *s)
{
    const Great *g = &greats[s->kind];
    float x, y, w, h, white = ramp(world.v[2][2], 0.20f, 0.60f);
    if (!site_place(s, &x, &y, &w, &h))
        return;
    enum { ACROSS = 14, DOWN = 11 };
    float shade[DOWN + 1][ACROSS + 1];
    for (int j = 0; j <= DOWN; j++)
        for (int i = 0; i <= ACROSS; i++)
            shade[j][i] = great_shade(x + w * (float)i / ACROSS, y + h * (float)j / DOWN);
    GpuState st = {.blend = true, .scissor = {0, 0, view_w, view_h}};
    gpu_world_sprite(&(GpuSprite){.kind = SPRITE_ATLAS});
    for (int snow = 0; snow < 2; snow++) {
        float alpha = s->shown * (snow ? white : 1);
        if (alpha <= 0.01f || (!snow && white >= 1))
            continue;
        Vert v[ACROSS * DOWN * 6];
        for (int j = 0, n = 0; j < DOWN; j++)
            for (int i = 0; i < ACROSS; i++, n += 6) {
                float u0 = (float)i / ACROSS, u1 = (float)(i + 1) / ACROSS, v0 = (float)j / DOWN, v1 = (float)(j + 1) / DOWN;
#define ALONG(u) (((float)g->x + (s->flip ? 1 - (u) : (u)) * (float)g->w) / GREAT_W)
#define BELOW(q) (((float)(g->y + snow * GREAT_H) + (q) * (float)g->h) / (GREAT_H * 2))
                rect(v + n, x + w * u0, y + h * v0, x + w * u1, y + h * v1, ALONG(u0), BELOW(v0), ALONG(u1), BELOW(v1), 0);
                static const uint8_t corner[6][2] = {{0, 0}, {0, 1}, {1, 0}, {0, 1}, {1, 1}, {1, 0}};
                for (int k = 0; k < 6; k++) {
                    float l = shade[j + corner[k][0]][i + corner[k][1]];
                    v[n + k].color = bgra(l, l, l, alpha);
                }
            }
        gpu_draw_tl(target_now, great_tex, v, ACROSS * DOWN * 6, &st);
    }
}

static void draw_site_of(int i) { draw_site(&sites[i]); }

/* among the other things, by the row of its foot */
static void sites_among(void)
{
    float z = world.v[0][1], t = world.v[0][0];
    uint64_t ms = SDL_GetTicks();
    for (int i = 0; i < nsites; i++) {
        Site *s = &sites[i];
        float x, y, w, h;
        if (!site_place(s, &x, &y, &w, &h)) {
            s->at = 0;
            continue;
        }
        if (ms > s->looked + 250)
            look_round(s), s->looked = ms;
        float to = s->taken ? 0 : s->ship ? 0.45f : 1;
        s->shown = s->at && ms - s->at < 1000 ? s->shown + SDL_clamp(to - s->shown, -0.0012f * (float)(ms - s->at), 0.0012f * (float)(ms - s->at)) : to;
        s->at = ms;
        if (s->shown <= 0.02f || nthings == THINGS)
            continue;
        int fx, fy;
        great_cell(s, greats[s->kind].mx, s->kind == COLOSSUS ? 235 : (float)greats[s->kind].h * 0.80f, &fx, &fy);
        things[nthings] = (Thing){.row = (float)fy, .n = nthings, .art = ART_COUNT + i, .alpha = 1};
        nthings++;
        if (s->kind == RUIN || night <= 0.05f || !patch_on(P_DAY_NIGHT))
            continue;
        /* the fire, and the lighthouse's beam that goes round over the sea */
        float fire[2] = {s->kind == BEACON ? 222 : 22, s->kind == BEACON ? 44 : 40}, k = night * s->shown * game_light(RD(MAP_CELLS) + cell_at(s->x, s->y) * 4);
        float lx = x + (s->flip ? w - fire[0] * z / 2 : fire[0] * z / 2), ly = y + fire[1] * z / 2, flick = 1 + 0.10f * sinf(t * 11) + 0.06f * sinf(t * 19);
        light(lx, ly, 34, 1, 0.66f, 0.28f, 1.1f * k * flick), light(lx, ly + 30 * z, 110, 1, 0.55f, 0.20f, 0.55f * k * flick);
        if (s->kind == BEACON)
            for (int b = 0; b < 2; b++)
                for (int q = 1; q < 9; q++) {
                    float turn = t * 0.55f + (float)b * 3.14159f, far = (float)q * 46 * z;
                    light(lx + cosf(turn) * far, ly + 120 * z + sinf(turn) * far * 0.6f, 22 + 7 * (float)q, 1, 0.86f, 0.52f, 0.42f * k * (1 - (float)q / 10));
                }
    }
}

/* the sea breaks at their foot */
static void surf_at_sites(void)
{
    float z = world.v[0][1], t = world.v[0][0];
    for (int i = 0; i < nsites; i++) {
        const Site *s = &sites[i];
        const Great *g = &greats[s->kind];
        float x, y, w, h;
        if (s->shown <= 0.02f || world.v[2][2] > 0.6f || !site_place(s, &x, &y, &w, &h))
            continue;
        for (int k = 0; k < g->feet; k++) {
            float u = t * 0.28f + hash1((uint32_t)(k + i * 64), 940), a = u - floorf(u), dx = g->foot[k].x * z / 2;
            int cx, cy;
            great_cell(s, g->foot[k].x, g->foot[k].y, &cx, &cy);
            if (shore[cell_at(cx, cy)] > 128)
                afloat(ART_FOAM + SDL_min(3, (int)(a * 4)), x + (s->flip ? w - dx : dx), y + g->foot[k].y * z / 2 + (5 * a - 1) * z, k & 1, 1.5f, 0.95f * sinf(a * 3.14159f) * s->shown);
        }
    }
}
