/* world.c: life around the houses, birds, butterflies, leaves, worn paths and the traces of fights.
 * Positions are pixels of the map (24 for a cell, zoom 1), so everything stays where it is while the
 * view moves. It looks at the game's objects and leaves them alone. */

#define HOUSE(t) ((t) >= 40 && (t) <= 42)
#define FARM(t) ((t) == 11 || (t) == 12)
#define SOLDIER(t) (((t) >= 29 && (t) <= 37) || (t) == 44)
#define DONKEY 60

static float to_x(float x) { return x * world.v[0][1] + world.v[1][0]; }
static float to_y(float y) { return y * world.v[0][1] + world.v[1][1]; }

/* the cell below a point of the map */
static bool cell_below(float x, float y, int *cx, int *cy)
{
    int n = (int)RD(MAP_WIDTH);
    float lift = cam.lift / world.v[0][1], row = y / 12;
    for (int i = 0; i < 4; i++) {
        int r = (int)roundf(row), c = (int)roundf(x / 24 + row / 2);
        if (r < 0 || c < 0 || r >= n || c >= n)
            return false;
        row = (y - (float)RB(RD(MAP_CELLS) + cell_at(c, r) * 4) * lift) / 12;
    }
    *cy = (int)roundf(row), *cx = (int)roundf(x / 24 + row / 2);
    return *cx >= 0 && *cy >= 0 && *cx < n && *cy < n;
}

/* how bright the game draws a cell's objects, and whether that is enough for all but full-grown trees: what stands in land
 * the player does not see now must not show by what gives way to it. The ground itself the game shows as it is. */
static uint32_t object_light(uint32_t at)
{
    uint32_t fog = RB(RD(MAP_CELLS) + at * 4 + 3);
    return RD(FOG_LIGHT + 8 * ((fog >> 3 & 7) + 8 * ((fog & 7) + 128 * RD(FOG_PHASE)))) & 0xff;
}
static bool houses_show(uint32_t at) { return object_light(at) > 0x3b; }
/* the ways and grounds of houses, where the land is not black */
static bool house_ground(uint32_t at)
{
    uint32_t type = RB(RD(MAP_CELLS) + at * 4 + 1);
    return (type == 28 || type == 29) && object_light(at) > 0x11;
}
/* what settlers put on the land beside trees and stones */
static bool settlers_thing(uint32_t t)
{
    return t == VT_BUILDING || t == VT_PILE || t == VT_PLANT || t == VT_HIVE || t == VT_MUSHROOM || t == VT_SHADOW_HERB;
}

static bool stands_here(uint32_t at)
{
    for (int l = 0; l < 2; l++) {
        uint32_t id = RW(RD(l ? MAP_LAYER_LOWER : MAP_LAYER_UPPER) + at * 2), o = id ? RD(MAP_OBJECTS + id * 4) : 0;
        if (!o)
            continue;
        uint32_t t = RD(o);
        bool tree = t == VT_TREE;
        if ((tree && RB(o + TREE_STATE) == 3) || ((tree || t == VT_STONE || settlers_thing(t)) && houses_show(at)))
            return true;
    }
    return false;
}

/* open, dry, seen ground */
static bool open_ground(float x, float y)
{
    int cx, cy;
    if (!cell_below(x, y, &cx, &cy))
        return false;
    uint32_t at = cell_at(cx, cy), c = RD(MAP_CELLS) + at * 4, type = RB(c + 1);
    return ((type >= 16 && type <= 32) || type == 48) && !(RB(c + 3) & 63) && !stands_here(at);
}

/* ---- the houses in view ---- */

typedef struct {
    uint32_t id;
    int type, kept, player;
    float r[4], step;           /* its picture on the target, target pixels for one of its own */
    const int16_t *bottom;
    int w;
} House;
static House houses[KEPT_HOUSES], before[KEPT_HOUSES];
static int nhouses, nbefore;

/* Those of the last frame, for the game's thread. The drawer goes on with the line they stand on: a copy of it. */
static void houses_before(void)
{
    static int16_t *feet;
    static size_t cap;
    size_t n = 0;
    for (int i = 0; i < nhouses; i++)
        n += (size_t)houses[i].w;
    if (n > cap && !(feet = realloc(feet, (cap = n * 2) * sizeof *feet)))
        fatal("out of memory for the living map");
    n = 0;
    for (int i = 0; i < nhouses; n += (size_t)houses[i++].w) {
        before[i] = houses[i];
        before[i].bottom = memcpy(feet + n, houses[i].bottom, (size_t)houses[i].w * sizeof *feet);
    }
    nbefore = nhouses, nhouses = 0;
}

/* whether a house's picture covers this point of the target */
static bool covered(float x, float y)
{
    for (int i = 0; i < nbefore; i++) {
        const House *h = &before[i];
        if (x < h->r[0] || x >= h->r[2] || y < h->r[1])
            continue;
        int col = (int)((x - h->r[0]) / h->step);
        if (col >= 0 && col < h->w && h->bottom[col] >= 0 && y < h->r[1] + ((float)h->bottom[col] + 2) * h->step)
            return true;
    }
    return false;
}

/* the line a house stands on, for each column of its picture: the lower hull of what is lowest there, so
 * that it runs straight on below an archway */
static void foot_line(const House *h, float *line)
{
    static int hull[2048];
    int n = 0;
    for (int c = 0; c < h->w; c++) {
        line[c] = -1;
        if (h->bottom[c] < 0)
            continue;
        while (n > 1 && (h->bottom[hull[n - 1]] - h->bottom[hull[n - 2]]) * (c - hull[n - 2]) <=
                            (h->bottom[c] - h->bottom[hull[n - 2]]) * (hull[n - 1] - hull[n - 2]))
            n--;
        hull[n++] = c;
    }
    for (int k = 0; k + 1 < n; k++)
        for (int c = hull[k]; c <= hull[k + 1]; c++)
            line[c] = (float)h->bottom[hull[k]] + (float)((h->bottom[hull[k + 1]] - h->bottom[hull[k]]) * (c - hull[k])) / (float)(hull[k + 1] - hull[k]);
}

/* A donkey walks through the archway of a house. The game draws every sprite whole, by its row, and lets
 * the head stick out over the roof: with its front hooves below the arch, the house is drawn once more
 * over the part that is inside. */
static void below_the_arch(const Tag *t, const SharpPic *p)
{
    float r[4];
    gpu_world_last(r);
    if (t->s.species != DONKEY || r[0] >= r[2] || !p || !p->bottom || p->w > 256)
        return;
    /* where it stands: a line through the lowest point of its left and of its right half */
    int lx = -1, rx = -1;
    for (int c = 0; c < p->w; c++) {
        int *side = c * 2 < p->w ? &lx : &rx;
        if (p->bottom[c] >= 0 && (*side < 0 || p->bottom[c] > p->bottom[*side]))
            *side = c;
    }
    if (lx < 0 || rx - lx < 4)
        return;
    float step = (r[2] - r[0]) / (float)p->w, slope = (float)(p->bottom[rx] - p->bottom[lx]) / (float)(rx - lx);
    static float line[2048];
    for (int i = 0; i < nhouses; i++) {
        const House *h = &houses[i];
        if (r[2] <= h->r[0] || r[0] >= h->r[2] || r[3] <= h->r[1] || r[1] >= h->r[3] || h->w > 2048)
            continue;
        foot_line(h, line);
        bool inside = false;
        for (int k = 0; k < 2 && !inside; k++) {
            int hoof = k ? rx : lx, c = (int)((r[0] + (float)hoof * step - h->r[0]) / h->step);
            float y = (r[1] + (float)p->bottom[hoof] * step - h->r[1]) / h->step;
            inside = c >= 0 && c < h->w && line[c] >= 0 && y < line[c] - 2 && (float)h->bottom[c] < line[c] - 12 && y > (float)h->bottom[c];
        }
        if (!inside)
            continue;
        int from = -1, c0 = SDL_max(0, (int)((r[0] - h->r[0]) / h->step)), c1 = SDL_min(h->w - 1, (int)((r[2] - h->r[0]) / h->step));
        for (int c = c0; c <= c1 + 1; c++) {
            float at = (h->r[0] + ((float)c + 0.5f) * h->step - r[0]) / step;
            float y = (r[1] + ((float)p->bottom[lx] + (at - (float)lx) * slope) * step - h->r[1]) / h->step;
            bool front = c <= c1 && line[c] >= 0 && y < line[c];
            if (front && from < 0)
                from = c;
            if (!front && from >= 0) {
                int x0 = (int)(h->r[0] + (float)from * h->step), x1 = (int)ceilf(h->r[0] + (float)c * h->step);
                gpu_world_again(h->kept, (int[4]){x0, (int)r[1], x1 - x0, (int)(r[3] - r[1])});
                from = -1;
            }
        }
    }
}

/* ---- things that wait for their row ---- */

typedef struct {
    float row, x, y, alpha;     /* on the target, top left */
    int art, n;                 /* for a child: which of its pictures */
    bool flip;
    GpuTex *child;              /* its pictures, else NULL */
    GpuSprite s;
} Thing;
static Thing things[THINGS];
static int nthings, next_thing;

static void add_thing(int art, float x, float foot, float mx, float my, bool flip, float alpha)
{
    int cx, cy;
    if (nthings == THINGS || alpha <= 0.02f || !cell_below(mx, my, &cx, &cy))
        return;
    float z = world.v[0][1] / 2;
    things[nthings] = (Thing){.row = (float)cy, .n = nthings, .x = x - (float)arts[art].w * z / 2, .y = foot - (float)arts[art].h * z,
                                .alpha = alpha, .art = art, .flip = flip};
    nthings++;
}

static int by_row(const void *a, const void *b)
{
    const Thing *s = a, *t = b;
    /* in one row as they came, or a fire and its beams change places from frame to frame */
    return s->row != t->row ? (s->row < t->row ? -1 : 1) : s->n - t->n;
}

static void draw_child(const Thing *t)
{
    const float z = world.v[0][1], x = t->x, y = t->y, u = (float)(t->art % WALK_STEPS) / WALK_STEPS, v = (float)(t->art / WALK_STEPS) / WALK_WAYS;
    Vert q[6];
    rect(q, x, y, x + CHILD_WIDE * z, y + CHILD_HIGH * z, u, v, u + 1.0f / WALK_STEPS, v + 1.0f / WALK_WAYS, bgra(1, 1, 1, t->alpha));
    GpuState st = {.blend = true, .scissor = {0, 0, view_w, view_h}};
    gpu_world_sprite(&t->s);
    gpu_draw_tl(target_now, t->child, q, 6, &st);
}

static void draw_site_of(int i);         /* world_places.h */

static void things_until(int row)
{
    while (next_thing < nthings && things[next_thing].row <= (float)row) {
        const Thing *t = &things[next_thing++];
        if (t->art >= ART_COUNT)
            draw_site_of(t->art - ART_COUNT);
        else if (t->child)
            draw_child(t);
        else
            picture(target_now, t->art, t->x, t->y, t->flip, 1, t->alpha);
    }
}

/* ---- homes: who lives where ---- */

typedef struct {
    float x, y, went, dx, dy;   /* where it is, how far it has run, where it looks */
    float way;                  /* its place on the eight they chase each other along */
    bool runs;
} Kid;
#define KIDS 4

typedef struct {
    uint32_t id;
    uint64_t looked;
    float x, y, wx, wy;         /* the animals' ground, the washing's; pixels of the map */
    bool yard, line, full;      /* full: others stand all over it */
    uint64_t there[12];         /* who stood in the yard at the last look, and where */
    Kid kid[KIDS];
    float seen, inside;         /* when the children were moved last; 0 they play, 1 they are in the house */
    float thrown, bx, by, sx[2], sy[2]; /* when the ball left whose hands, and where the two want to stand */
    int thrower, throws;
} Home;
#define HOMES 512
static Home homes[HOMES];

/* a house's own place, or that of the one not seen for longest */
static Home *home_of(uint32_t id)
{
    Home *old = &homes[id % HOMES];
    for (uint32_t i = 0; i < 16; i++) {
        Home *m = &homes[(id + i * 37) % HOMES];
        if (m->id == id)
            return m;
        if (m->looked < old->looked)
            old = m;
    }
    *old = (Home){.id = id};
    return old;
}

static bool roomy(float x, float y, float rx, float ry)
{
    for (int i = -2; i <= 2; i++)
        for (int j = -1; j <= 1; j++) {
            float mx = x + rx * (float)i / 2, my = y + ry * (float)j;
            if (!open_ground(mx, my) || covered(to_x(mx), to_y(my)))
                return false;
        }
    return true;
}

static void find_yard(Home *m, const House *h)
{
    float z = world.v[0][1], left = (h->r[0] - world.v[1][0]) / z, top = (h->r[1] - world.v[1][1]) / z;
    float right = left + (float)h->w * h->step / z, low = top + (h->r[3] - h->r[1]) / z + 60;
#define BESIDE(px, py) (px > left - 40 && px < right + 40 && py > top && py < low)
    bool yard = m->yard && BESIDE(m->x, m->y) && roomy(m->x, m->y, 40, 12), line = m->line && BESIDE(m->wx, m->wy) && roomy(m->wx, m->wy, 42, 8);
    for (int k = 0; k < 12 && (!yard || !line); k++) {
        int c = (int)((float)h->w * (0.12f + 0.09f * (float)((k * 5 + (int)h->id) % 9)));
        if (h->bottom[c] < 0)
            continue;
        float x = left + (float)c * h->step / z, y = top + (float)h->bottom[c] * h->step / z + 18 + 7 * (float)(k / 4);
        if (!yard && roomy(x, y, 40, 12))
            m->x = x, m->y = y, yard = true;
        else if (!line && !(yard && fabsf(x - m->x) < 70 && fabsf(y - m->y) < 26) && roomy(x, y + 8, 42, 8))
            m->wx = x, m->wy = y + 8, line = true;
    }
    m->yard = yard, m->line = line;
#undef BESIDE
}

static float still(float k) { k = SDL_clamp(k, 0, 1); return k * k * (3 - 2 * k); }

static void animal(int art, float x, float y, float rx, float ry, int q, bool hen, float alpha)
{
    float t = world.v[0][0], ph = (hen ? 0.55f : 0.42f) * (q % 2 ? 0.85f : 1) * t + (float)q * 2.1f, face;
    bool walks;
    if (hen) {
        walks = sinf(t * 2.1f + (float)q * 1.7f) < 0.35f, face = cosf(ph);
        x += rx * sinf(ph), y += ry * cosf(ph * 0.7f + (float)q);
    } else {
        /* trots, stops for a while, goes back */
        float k = ph / 3.14159f, whole = floorf(k), e = still((k - whole) / 0.72f);
        walks = k - whole < 0.70f, face = (int)whole % 2 ? 1 : -1;
        x += rx * face * (2 * e - 1) / 2, y += ry * sinf(whole + e);
    }
    int step = (int)(t * (hen ? 7 : 9) + (float)q), frame = hen ? !walks : walks ? step % 4 : PET_ART - 1;
    add_thing(art + frame, to_x(x), to_y(y) - (hen && walks && step % 2 ? world.v[0][1] / 2 : 0), x, y, face < 0, alpha);
}

/* Children play in front of some homes once a town has a few of them: they chase each other, or throw a ball,
 * a snowball in winter. They are the game's own carriers made small (children.h), so they look and are lit like
 * every settler. */
#define TOWN 5                          /* homes */
#define PEOPLES 5
static int homes_of[16];

/* the pictures of a child of that people, made when first wanted; NULL without them */
static GpuTex *child_pictures(uint32_t people, int look)
{
    static Dot (*walk[PEOPLES])[FIGURE * FIGURE], sheet[SHEET_WIDE * SHEET_HIGH];
    static bool tried[PEOPLES];
    static GpuTex *made[PEOPLES][CHILD_LOOKS];
    if (people >= PEOPLES)
        return NULL;
    if (!tried[people]) {
        tried[people] = true;
        uint8_t colours[512];
        uint32_t n = 0;
        uint8_t *file = settler_pictures(opt.game_dir, (int)people, &n, colours);
        walk[people] = file ? malloc(sizeof **walk * WALK_WAYS * WALK_STEPS) : NULL;
        if (walk[people] && !walk_pictures(file, n, colours, walk[people])) {
            free(walk[people]);
            walk[people] = NULL;
        }
        if (!walk[people])
            rt_log("no children of people %u: its carrier's pictures cannot be read", people);
        free(file);
    }
    if (walk[people] && !made[people][look]) {
        child_sheet(walk[people], (int)people, look, sheet);
        made[people][look] = gpu_tex_new(SHEET_WIDE, SHEET_HIGH);
        gpu_tex_fill(made[people][look], sheet, SHEET_WIDE * 4, NULL, 0, 0, SHEET_WIDE, SHEET_HIGH, true);
    }
    GpuTex *t = walk[people] ? made[people][look] : NULL;
    /* its sharp pictures are made from a copy, which goes when they are switched off (win32/ddraw.c) */
    if (t && sharp_ready() != gpu_tex_keeps(t)) {
        child_sheet(walk[people], (int)people, look, sheet);
        gpu_tex_fill(t, sheet, SHEET_WIDE * 4, NULL, 0, 0, SHEET_WIDE, SHEET_HIGH, true);
    }
    return t;
}

/* one child at a point of the map; dx, dy where it looks, went: how far it has run, below 0 when it stands */
static void child(const House *h, int k, float x, float y, float hop, float dx, float dy, float went, float alpha)
{
    int cx, cy;
    GpuTex *t = child_pictures(RD(PLAYER_PEOPLE + ((uint32_t)h->player & 15) * PLAYER_SIZE), (int)((h->id + (uint32_t)k) % CHILD_LOOKS));
    if (!t || nthings == THINGS || alpha <= 0.02f || !cell_below(x, y, &cx, &cy))
        return;
    /* right, right down, left down, left, left up, right up */
    const int way = fabsf(dy) < 0.36f * fabsf(dx) ? (dx < 0 ? 3 : 0) : dy > 0 ? (dx < 0 ? 2 : 1) : dx < 0 ? 4 : 5;
    const int step = went < 0 ? 0 : 1 + (int)(went / 1.9f) % (WALK_STEPS - 1);
    const uint32_t place = (uint32_t)cy << 16 | (uint32_t)cx;
    /* on the map's own grid of pixels, so that nothing shimmers */
    const float left = floorf((x - CHILD_WIDE / 2) * 2) / 2, top = floorf((y - hop - CHILD_HIGH + 2) * 2) / 2;
    things[nthings] = (Thing){.row = (float)cy, .n = nthings, .x = to_x(left), .y = to_y(top), .alpha = alpha, .art = way * WALK_STEPS + step, .child = t,
                              .s = {.kind = SPRITE_SETTLER, .species = 1, .id = h->id * 4 + (uint32_t)k, .dim = light_missing(place)}};
    nthings++;
}

/* A point next to it when a settler stands there: children step aside. */
static void beside_others(float *x, float *y)
{
    int cx, cy, n = (int)RD(MAP_WIDTH);
    const float lift = cam.lift / world.v[0][1];
    if (!cell_below(*x, *y, &cx, &cy))
        return;
    for (int r = SDL_max(cy - 2, 0); r <= SDL_min(cy + 2, n - 1); r++)
        for (int c = SDL_max(cx - 2, 0); c <= SDL_min(cx + 2, n - 1); c++) {
            const uint32_t at = cell_at(c, r), id = RW(RD(MAP_LAYER_UPPER) + at * 2), o = id ? RD(MAP_OBJECTS + id * 4) : 0;
            if (!o || RD(o) != VT_SETTLER)
                continue;
            const float sx = ((float)c - (float)r / 2) * 24, sy = (float)r * 12 + (float)RB(RD(MAP_CELLS) + at * 4) * lift;
            const float dx = *x - sx, dy = (*y - sy) * 2, far = sqrtf(dx * dx + dy * dy);
            if (far < 20)
                *x = sx + (far < 1 ? 20 : dx / far * 20), *y = sy + (far < 1 ? 0 : dy / far * 10);
        }
}

/* Two or more have not moved since the last look: soldiers wait there, no room to play. Who just walks by is let past. */
static bool full_yard(Home *m)
{
    int cx, cy, found = 0, now = 0, n = (int)RD(MAP_WIDTH);
    uint64_t there[SDL_arraysize(m->there)] = {0};
    if (!cell_below(m->x, m->y, &cx, &cy))
        return true;
    for (int r = SDL_max(cy - 2, 0); r <= SDL_min(cy + 2, n - 1); r++)
        for (int c = SDL_max(cx - 3, 0); c <= SDL_min(cx + 3, n - 1); c++) {
            const uint32_t at = cell_at(c, r), id = RW(RD(MAP_LAYER_UPPER) + at * 2), o = id ? RD(MAP_OBJECTS + id * 4) : 0;
            if (!o || RD(o) != VT_SETTLER || now == SDL_arraysize(there))
                continue;
            there[now] = (uint64_t)id << 32 | at;
            for (int i = 0; i < (int)SDL_arraysize(there); i++)
                found += m->there[i] == there[now];
            now++;
        }
    memcpy(m->there, there, sizeof there);
    return found > 1;
}

/* runs there as fast as its legs move, and stands once it is there */
static void run_to(Kid *k, float x, float y, float speed, float passed)
{
    beside_others(&x, &y);
    const float dx = x - k->x, dy = y - k->y, far = sqrtf(dx * dx + dy * dy), step = SDL_min(far, speed * passed);
    k->runs = far > (k->runs ? 0.7f : 4);
    if (!k->runs)
        return;
    const float turn = SDL_min(1, passed * 12);
    k->x += dx / far * step, k->y += dy / far * step, k->went += step;
    k->dx += (dx / far - k->dx) * turn, k->dy += (dy / far - k->dy) * turn;
}

/* where the one on that side stands next */
static void new_spot(Home *m, int side)
{
    const uint32_t n = 50 + (uint32_t)(m->throws % 97) * 2;
    m->sx[side] = m->x + (side ? 34.0f : -34.0f) + 36 * (hash1(m->id, n) - 0.5f), m->sy[side] = m->y + 20 * (hash1(m->id, n + 1) - 0.5f);
}

#define CHILD_PACE 44.0f                       /* pixels of the map in a second */
#define FLIGHT 0.95f                    /* seconds */
#define HELD 0.6f

/* wants: they may be outside; hx, hy: the middle of the house, where they run when it rains, gets dark or crowded */
static void children(Home *m, const House *h, float winter, bool wants, float hx, float hy)
{
    const uint32_t id = h->id;
    const int many = 2 + (int)(hash1(id, 41) * 2.99f);
    const float t = world.v[0][0], gone = t - m->seen;
    const bool chase = hash1(id, 42) < 0.6f, fresh = !m->throws || gone < 0 || gone > 1 || fabsf(m->x - m->kid[0].x) + fabsf(m->y - m->kid[0].y) > 160;
    const float passed = fresh ? 0 : SDL_min(gone, 0.1f);
    m->seen = t;
    if (fresh) {
        m->inside = wants ? 0 : 1, m->throws = 1 + (int)(id % 90), m->thrower = 0, m->thrown = t - (float)(id % 7) * 0.1f;
        new_spot(m, 0), m->throws++, new_spot(m, 1);
        m->bx = m->sx[0], m->by = m->sy[0];
        for (int k = 0; k < KIDS; k++)
            m->kid[k] = (Kid){.x = m->x + 14 * (float)(k - 1), .y = m->y + 5 * (float)(k % 2), .went = 7 * (float)k, .dx = 1, .way = (float)(id % 6) - 0.55f * (float)k};
        for (int k = 0; k < 2 && !chase; k++)
            m->kid[k].x = m->sx[k], m->kid[k].y = m->sy[k];
        for (int k = 0; k < many && chase; k++)
            m->kid[k].x = m->x + 42 * sinf(m->kid[k].way), m->kid[k].y = m->y + 11 * sinf(m->kid[k].way * 2) + 2;
    }
    m->inside = SDL_clamp(m->inside + (wants ? -passed : passed) / 1.3f, 0, 1);
    if (m->inside >= 1)
        return;
    const float alpha = 1 - ramp(m->inside, 0.5f, 1), hop_t = t + (float)(id % 50);
    if (!wants || (m->inside > 0 && !chase)) {
        for (int k = 0; k < many && (chase || k < 3); k++) {
            Kid *c = &m->kid[k];
            run_to(c, wants ? m->x + 20 * (float)(k - 1) : hx, wants ? m->y : hy, CHILD_PACE, passed);
            child(h, k, c->x, c->y, 0, c->dx, c->dy, c->runs ? c->went : -1, alpha);
        }
        m->thrown = t;
        return;
    }
    if (chase) {
        /* one runs in an eight, the others after it; now and then they stop for a moment and jump
         * for joy, high enough to be seen: who only stands there looks stuck */
        const float in = fmodf(hop_t, 13);
        for (int k = 0; k < many; k++) {
            Kid *c = &m->kid[k];
            /* all at the same speed, however narrow the bend */
            const float ax = 42 * cosf(c->way), ay = 22 * cosf(c->way * 2);
            if (in < 11.4f)
                c->way += CHILD_PACE * passed / sqrtf(ax * ax + ay * ay);
            run_to(c, m->x + 42 * sinf(c->way), m->y + 11 * sinf(c->way * 2) + 2, CHILD_PACE * 1.35f, passed);
            child(h, k, c->x, c->y, c->runs || in < 11.4f ? 0 : 7 * fabsf(sinf((hop_t + (float)k * 0.23f) * 7)), c->dx, c->dy, c->runs ? c->went : -1, alpha);
        }
        return;
    }
    /* Two throw a ball, a snowball in winter. Who has thrown runs to another place and stands there before it comes back. */
    float f = (t - m->thrown) / FLIGHT;
    if (f < 0 || f > 3)
        m->thrown = t, f = 0;
    if (f * FLIGHT > FLIGHT + HELD) {
        m->thrower = !m->thrower, m->thrown = t, m->throws++, f = 0;
        m->bx = m->kid[m->thrower].x, m->by = m->kid[m->thrower].y;
        new_spot(m, m->thrower);
    }
    const Kid *to = &m->kid[!m->thrower];
    const bool flies = f < 1;
    for (int k = 0; k < 2; k++) {
        Kid *c = &m->kid[k];
        const bool throws = k == m->thrower && f < 0.22f;
        if (!throws)
            run_to(c, m->sx[k], m->sy[k], CHILD_PACE, passed);
        const Kid *other = &m->kid[!k];
        const float ox = other->x - c->x, oy = other->y - c->y;
        /* a step forward for the throw, a small jump for the catch */
        child(h, k, c->x, c->y, k != m->thrower && f > 0.85f && f < 1.15f ? 2 : 0, c->runs && !throws ? c->dx : ox, c->runs && !throws ? c->dy : oy,
              throws ? 6 : c->runs ? c->went : -1, alpha);
    }
    /* the ball: in the air, then in the hands of who caught it */
    const float side = m->thrower ? 1 : -1, x0 = m->bx - 5 * side, x1 = to->x + 5 * side;
    const float x = flies ? x0 + (x1 - x0) * f : x1, y = flies ? m->by + (to->y - m->by) * f : to->y;
    /* a third runs after it and jumps for it */
    if (many > 2) {
        Kid *c = &m->kid[2];
        run_to(c, m->x + (x - m->x) * 0.55f, m->y + 8, CHILD_PACE * 0.9f, passed);
        child(h, 2, c->x, c->y, flies ? 6 * still((f - 0.25f) * 4) * still((0.75f - f) * 4) : 0, c->runs ? c->dx : x - c->x, c->runs ? c->dy : 0, c->runs ? c->went : -1, alpha);
    }
    add_thing(ART_TOY + (winter > 0.5f), to_x(x), to_y(y + 1 - (flies ? 14 + 60 * f * (1 - f) : 11)), x, y + 1, false, alpha);
}

static void village(void)
{
    float winter = world.v[2][2], day = 1 - ramp(night, 0.1f, 0.5f), dry = 1 - ramp(rain, 0.1f, 0.6f), t = world.v[0][0];
    for (int i = 0; i < nbefore; i++) {
        const House *h = &before[i];
        if (!HOUSE(h->type) && !FARM(h->type))
            continue;
        Home *m = home_of(h->id);
        if (!m->looked || SDL_GetTicks() > m->looked) {
            find_yard(m, h);
            m->full = m->yard && full_yard(m);
            m->looked = SDL_GetTicks() + 3000 + h->id % 1500;
        }
        float a = hash1(h->id, 21), b = hash1(h->id, 22), c = hash1(h->id, 23);
        int q = (int)(h->id % 1000);
        bool play = m->yard && HOUSE(h->type) && homes_of[h->player & 15] >= TOWN && hash1(h->id, 40) < 0.4f;
        if (play)
            children(m, h, winter, day * dry > 0.5f && !m->full, (h->r[0] + (float)h->w * h->step / 2 - world.v[1][0]) / world.v[0][1], m->y - 14);
        else if (m->yard) {
            int hens = a < (FARM(h->type) ? 0.7f : 0.34f) ? 2 + (int)(b * 2.99f) : 0;
            for (int k = 0; k < hens; k++)
                animal(ART_HEN + (hash1(h->id, 30 + (uint32_t)k) < 0.35f ? 2 : 0), m->x + 13 * (float)(k % 3 - 1), m->y + 5 * (float)(k % 2) - 2, 15, 6, q + k, true,
                       day * dry * (1 - ramp(winter, 0.3f, 0.6f)));
            if (!hens && a < 0.34f + 0.17f)
                animal(ART_CAT + (b < 0.5f ? PET_ART : 0), m->x, m->y, 52, 7, q, false, 1);
            else if (!hens && a > 0.86f)
                animal(ART_DOG, m->x, m->y, 70, 9, q, false, dry);
        }
        if (m->line && HOUSE(h->type) && c < 0.36f) {
            float gone = SDL_min(day * dry, 1 - ramp(winter, 0.1f, 0.4f));
            add_thing(ART_WASHING + (b < 0.5f ? 4 : 0) + (int)(t * 5) % 4, to_x(m->wx), to_y(m->wy + 4), m->wx, m->wy, false, gone);
        }
    }
}

/* ---- in the air ---- */

static float seen_at(float mx, float my)
{
    int cx, cy;
    return cell_below(mx, my, &cx, &cy) ? 1 - (float)(RB(RD(MAP_CELLS) + cell_at(cx, cy) * 4 + 3) & 63) / 63 : 0;
}

/* the kind of the water at a point of the map, 0 on land and too close to it */
static int water_at(float mx, float my, int off)
{
    int cx, cy;
    if (!shore_n || !cell_below(mx, my, &cx, &cy))
        return 0;
    uint32_t at = cell_at(cx, cy);
    return shore[at] >= 128 + off ? water[at] : 0;
}

static struct { float x, y, vx, vy, born; int n, fowl; bool on; } flocks[2];

/* a bird's picture: it beats its wings some times a second and glides now and then */
static int bird_art(int kind, float t, float beats, float own, float glides)
{
    bool still = sinf(t * 0.7f + own * 9) < glides * 2 - 1;
    return ART_BIRD + kind * 8 + (still ? 0 : (int)((t * beats + own) * 8) % 8);
}

static void birds(void)
{
    float t = world.v[0][0], z = world.v[0][1], lit = 0.45f + 0.55f * (1 - night);
    for (int i = 0; i < 2; i++) {
        float age = t - flocks[i].born;
        if (age < -60)          /* the clock began again */
            flocks[i].on = false, flocks[i].born = t + 6;
        if (!flocks[i].on) {
            if (age < 0 || night > 0.4f || rain > 0.3f)
                continue;
            uint32_t s = (uint32_t)(t * 10) + (uint32_t)i * 7919;
            float left = -world.v[1][0] / z, top = -world.v[1][1] / z, w = world.v[1][2] / z, h = world.v[1][3] / z;
            bool back = hash1(s, 1) < 0.5f;
            flocks[i].on = true, flocks[i].born = t, flocks[i].n = 3 + (int)(hash1(s, 2) * 5), flocks[i].fowl = water_at(left + w / 2, top + h / 2, 0) == WATER_SEA ? GULL : DUCK;
            flocks[i].x = back ? left + w + 60 : left - 60, flocks[i].y = top + h * (0.1f + 0.7f * hash1(s, 3));
            flocks[i].vx = (back ? -1 : 1) * (62 + 26 * hash1(s, 4)), flocks[i].vy = -14 + 34 * hash1(s, 5);
            age = 0;
        }
        if (age > (world.v[1][2] / z + 400) / fabsf(flocks[i].vx)) {
            flocks[i].on = false;
            flocks[i].born = t + 12 + 30 * hash1((uint32_t)(t * 7), 9);     /* the next one */
            continue;
        }
        for (int pass = 0; pass < 2; pass++)
            for (int k = 0; k < flocks[i].n; k++) {
                float side = (float)((k + 1) / 2 * (k % 2 ? 1 : -1)), dir = flocks[i].vx < 0 ? -1 : 1;
                float x = flocks[i].x + flocks[i].vx * age - dir * (float)((k + 1) / 2) * 27 - 8 * hash1((uint32_t)k, 11);
                float y = flocks[i].y + flocks[i].vy * age + side * 20 + 5 * sinf(t * 1.7f + (float)k);
                if (seen_at(x, y + 90) < 0.6f)
                    continue;
                bool gull = flocks[i].fowl == GULL;
                int art = bird_art(flocks[i].fowl, t, gull ? 1.9f : 3.4f, hash1((uint32_t)k, 12), gull ? 0.45f : 0.1f);
                if (!pass)
                    picture(target_now, art, to_x(x + 38), to_y(y + 88), dir < 0, 0, 0.30f * (1 - night));
                else
                    picture(target_now, art, to_x(x), to_y(y), dir < 0, lit, 1);
            }
    }
}

static void butterflies(void)
{
    float t = world.v[0][0], z = world.v[0][1], alpha = (1 - ramp(night, 0.05f, 0.3f)) * (1 - ramp(rain, 0.05f, 0.4f)) * world.v[6][3];
    if (alpha < 0.05f || z < 0.55f)
        return;
    int x0 = (int)floorf(-world.v[1][0] / z / 230), y0 = (int)floorf(-world.v[1][1] / z / 190);
    int nx = (int)(world.v[1][2] / z / 230) + 2, ny = (int)(world.v[1][3] / z / 190) + 2;
    for (int j = y0; j < y0 + ny; j++)
        for (int i = x0; i < x0 + nx; i++) {
            uint32_t s = (uint32_t)(i * 4099 + j);
            float k = hash1(s, 51) * 40;
            if (hash1(s, 50) > 0.45f)
                continue;
            float bx = ((float)i + hash1(s, 52)) * 230, by = ((float)j + hash1(s, 53)) * 190;
            int cx, cy;
            if (!cell_below(bx, by, &cx, &cy) || grass_on(RB(RD(MAP_CELLS) + cell_at(cx, cy) * 4 + 1)) < 0.9f || seen_at(bx, by) < 1)
                continue;
            float x = bx + 30 * sinf(t * 0.9f + k) + 10 * sinf(t * 3.1f + k * 2), y = by + 20 * cosf(t * 0.7f + k * 3) + 5 * sinf(t * 4 + k);
            int art = ART_FLY + (int)(s % 4) * 3 + (int)(t * 11 + k) % 3;
            picture(target_now, art, to_x(x + 3), to_y(y + 9), false, 0, 0.25f * alpha);
            picture(target_now, art, to_x(x), to_y(y), false, 1, alpha);
        }
}

static double life_clock;               /* the game's ticks seen in this view: stands still with the game */

/* over grass in warm nights, each blinking in its own time */
static void fireflies(void)
{
    float t = world.v[0][0], z = world.v[0][1], alpha = ramp(night, 0.45f, 0.8f) * (1 - ramp(rain, 0.05f, 0.3f)) * world.v[6][3];
    if (alpha < 0.05f || z < 0.55f)
        return;
    int x0 = (int)floorf(-world.v[1][0] / z / 105), y0 = (int)floorf(-world.v[1][1] / z / 85);
    int nx = (int)(world.v[1][2] / z / 105) + 2, ny = (int)(world.v[1][3] / z / 85) + 2;
    for (int j = y0; j < y0 + ny; j++)
        for (int i = x0; i < x0 + nx; i++) {
            uint32_t s = (uint32_t)(i * 4099 + j);
            /* they keep together: some meadows have many, most none */
            if (hash1((uint32_t)(i >> 2), 71 + (uint32_t)(j >> 2)) > 0.40f || hash1(s, 72) > 0.62f)
                continue;
            float k = hash1(s, 73) * 40, lit = SDL_clamp(sinf(t * (0.9f + 0.5f * hash1(s, 74)) + k) * 1.8f - 0.3f, 0, 1) * alpha;
            float bx = ((float)i + hash1(s, 75)) * 105, by = ((float)j + hash1(s, 76)) * 85;
            int cx, cy;
            if (lit < 0.05f || !cell_below(bx, by, &cx, &cy) || grass_on(RB(RD(MAP_CELLS) + cell_at(cx, cy) * 4 + 1)) < 0.9f || seen_at(bx, by) < 1)
                continue;
            float x = bx + 16 * sinf(t * 0.5f + k) + 5 * sinf(t * 1.7f + k * 2), y = by - 12 + 9 * cosf(t * 0.4f + k * 3) + 3 * sinf(t * 2.3f + k);
            picture(target_now, ART_SPOT, to_x(x), to_y(y), false, 1, lit);
            light(to_x(x + 0.75f), to_y(y + 0.75f), 15, 0.62f, 0.95f, 0.22f, 0.40f * lit);
        }
}

/* the desert, by its ground */
static bool desert(float x, float y)
{
    int cx, cy;
    if (!cell_below(x, y, &cx, &cy) || seen_at(x, y) < 0.4f)
        return false;
    uint32_t at = cell_at(cx, cy), type = RB(RD(MAP_CELLS) + at * 4 + 1);
    return (type == 64 || type == 65) && !stands_here(at);
}

/* Now and then on a dry night one or two ghosts rise in the desert, where the bones lie. They stand and stare, glide on
 * a little without a sound, stand again, and fade. */
static struct { float x, y, dx, dy, born, next; int n; } ghost;

static void ghosts(void)
{
    const float RISE = 3, REST = 9, GLIDE = 13, ALL = RISE + REST + GLIDE + REST + RISE;
    float t = world.v[0][0], z = world.v[0][1], alpha = ramp(night, 0.5f, 0.85f) * (1 - ramp(rain, 0.1f, 0.4f));
    if (t < ghost.next - 120 || t < ghost.born - 1)      /* the clock began again */
        ghost.n = 0, ghost.born = t, ghost.next = t + 5;
    if (ghost.n && t > ghost.born + ALL + 4)
        ghost.n = 0, ghost.next = t + 14 + 32 * SDL_randf();
    if (alpha < 0.05f || z < 0.55f)
        return;
    for (int k = 0; k < 6 && !ghost.n && t > ghost.next; k++) {
        float x = (world.v[1][2] * (0.1f + 0.8f * SDL_randf()) - world.v[1][0]) / z, y = (world.v[1][3] * (0.1f + 0.8f * SDL_randf()) - world.v[1][1]) / z;
        float turn = 6.2832f * SDL_randf(), dx = 130 * cosf(turn), dy = 55 * sinf(turn);
        bool free_ = fabsf(dx) > 45;
        for (int i = 0; i <= 8 && free_; i++)
            free_ = desert(x + dx * (float)i / 8, y + dy * (float)i / 8);
        if (free_)
            ghost.x = x, ghost.y = y, ghost.dx = dx, ghost.dy = dy, ghost.born = t, ghost.n = SDL_randf() < 0.45f ? 2 : 1;
    }
    for (int k = 0; k < ghost.n; k++) {
        float age = t - ghost.born - 3.5f * (float)k, on = SDL_min(ramp(age, 0, RISE), 1 - ramp(age, ALL - RISE, ALL)) * alpha;
        float e = still((age - RISE - REST) / GLIDE), up = 6 * (1 - ramp(age, 0, RISE));
        float x = ghost.x + ghost.dx * e + (k ? 34 : 0), y = ghost.y + ghost.dy * e + (float)k * 11, hover = 7 + 2.2f * sinf(age * 1.1f + (float)k) - up;
        /* where it stands its head turns now and then, slowly enough to be noticed too late */
        bool left = ghost.dx < 0;
        if (e <= 0 || e >= 1)
            left ^= sinf(age * 0.55f + 2 * (float)k) > 0.35f;
        if (on < 0.03f || !desert(x, y))
            continue;
        /* it wavers like a candle, and for a moment it is almost gone */
        on *= (0.86f + 0.14f * sinf(age * 2.3f)) * (1 - 0.75f * ramp(sinf(age * 0.83f + 1.7f * (float)k), 0.955f, 0.985f)) * (0.35f + 0.65f * seen_at(x, y));
        add_thing(ART_GHOST + (int)(age * 4) % GHOSTS, to_x(x), to_y(y - hover), x, y, left, 0.88f * on);
        light(to_x(x), to_y(y - hover - 22), 50, 0.42f, 0.90f, 0.72f, 0.40f * on);
    }
}

/* ---- on the water, below everything that floats ---- */

static Mesh water_mesh;                 /* also what flies high, drawn at another time */

static void sized(int art, float x, float y, bool flip, float size, float shade, float alpha)
{
    const Art *a = &arts[art];
    float z = world.v[0][1] / 2, w = (float)a->w * z * size, h = (float)a->h * z * size;
    if (alpha <= 0.02f || x < -w || y < -h || x > (float)view_w + w || y > (float)view_h + h)
        return;
    x = floorf((x - w / 2 - world.v[1][0]) / z) * z + world.v[1][0], y = floorf((y - h / 2 - world.v[1][1]) / z) * z + world.v[1][1];
    float u0 = (float)a->x / ATLAS, u1 = (float)(a->x + a->w) / ATLAS;
    rect(more(&water_mesh, 6), x, y, x + w, y + h, flip ? u1 : u0, (float)a->y / ATLAS_HIGH, flip ? u0 : u1, (float)(a->y + a->h) / ATLAS_HIGH, bgra(shade, shade, shade, alpha));
}

/* as dark as the ground is in the fog (world_ground) */
static float ground_shade(uint32_t at) { return powf(SDL_min(lit[at], 1), 1.6f); }

static void afloat(int art, float x, float y, bool flip, float size, float alpha)
{
    int cx, cy;
    float z = world.v[0][1];
    sized(art, x, y, flip, size, lit && cell_below((x - world.v[1][0]) / z, (y - world.v[1][1]) / z, &cx, &cy) ? ground_shade(cell_at(cx, cy)) : 1, alpha);
}

static void draw_sized(void)
{
    GpuState st = {.blend = true, .scissor = {0, 0, view_w, view_h}};
    gpu_world_sprite(&(GpuSprite){.kind = SPRITE_ATLAS});
    gpu_draw_tl(target_now, atlas, water_mesh.v, water_mesh.n, &st);
    gpu_world_sprite(NULL);
    water_mesh.n = 0;
}

/* Round the Manacopter the player has chosen, as the game marks only what it lets him choose itself. */
static void chosen_copter(void)
{
    uint32_t ids = RD(SELECTION_BEGIN), o = ids && RD(SELECTION_END) != ids ? RD(MAP_OBJECTS + RW(ids) * 4) : 0;
    if (!o || RD(o) != VT_COPTER || RB(o + COPTER_STATE) & 1)
        return;
    int cx = (int)(RD(o + OBJ_PLACE) & 0xffff), cy = (int)(RD(o + OBJ_PLACE) >> 16);
    float x = ((float)cx - (float)cy / 2) * 24 - 21, t = world.v[0][0];
    float y = (float)cy * 12 + (float)RB(RD(MAP_CELLS) + cell_at(cx, cy) * 4) * cam.lift / world.v[0][1] - 14;
    for (int i = 0; i < 24; i++) {
        float a = t * 0.3f + (float)i * 6.2832f / 24;
        sized(ART_SPOT, to_x(x + 78 * cosf(a)), to_y(y + 42 * sinf(a)), false, 3, 1, 1);
    }
    draw_sized();
    light(to_x(x), to_y(y), 90, 0.62f, 0.95f, 0.22f, 0.25f);
}

/* From far out great flocks cross the land, high up and so larger than the birds below: a wedge of
 * wild geese, or starlings that turn as one cloud. */
#define HIGH_BIRDS 110
static struct { float x, y, vx, vy, born, last; int n; bool on, cloud; } high;

static void high_birds(void)
{
    float t = world.v[0][0], z = world.v[0][1], age = t - high.born, alpha = ramp(-z, -0.98f, -0.82f);
    if (age < -100)                     /* the clock began again */
        high.on = false, high.born = t;
    if (!high.on) {
        if (t < high.born || alpha <= 0 || night > 0.3f || rain > 0.3f)
            return;
        uint32_t s = (uint32_t)(t * 10);
        float w = world.v[1][2] / z, h = world.v[1][3] / z;
        bool back = hash1(s, 91) < 0.5f;
        high.on = true, high.cloud = hash1(s, 92) < 0.35f, high.born = t;
        high.n = high.cloud ? HIGH_BIRDS : 17 + (int)(hash1(s, 93) * 16);
        high.vx = (back ? -1 : 1) * (95 + 30 * hash1(s, 94)), high.vy = -28 + 56 * hash1(s, 95);
        high.x = -world.v[1][0] / z + (back ? w + 350 : -350);
        high.y = -world.v[1][1] / z + h * (0.2f + 0.4f * hash1(s, 96)) - high.vy * w / fabsf(high.vx) / 2;
        high.last = (w + 1300) / fabsf(high.vx);
        age = 0;
    }
    if (age > high.last) {
        high.on = false, high.born = t + 40 + 60 * hash1((uint32_t)(t * 7), 97);
        return;
    }
    if (alpha <= 0)
        return;
    float dir = high.vx < 0 ? -1 : 1, lean = high.vy / high.vx, lit = (0.45f + 0.55f * (1 - night));
    float turn = sinf(t * 0.18f), size = high.cloud ? 1.2f : 2.8f;
    for (int pass = 0; pass < 2; pass++)        /* the shadows on the ground first */
        for (int k = 0; k < high.n; k++) {
            float x = high.x + high.vx * age, y = high.y + high.vy * age, a = hash1((uint32_t)k, 98) * 6.283f, r = sqrtf(hash1((uint32_t)k, 99));
            if (high.cloud) {
                /* each keeps its place, and slow waves go through the whole, which is drawn long and pressed flat by turns */
                float u = a + 0.45f * sinf(t * 0.16f + r * 1.5f), across = r * sinf(u) * (150 - 45 * turn), wave = sinf(t * 0.55f - r * cosf(a) * 2.2f);
                x += r * cosf(u) * (270 + 60 * turn) + 0.6f * across * turn, y += across + 26 * wave + 6 * sinf(t * 0.9f + (float)k * 1.7f);
            } else {
                int row = (k + 1) / 2;
                float back = (float)row * 66 + 14 * hash1((uint32_t)k, 98), side = (k % 2 ? 1.0f : -1.0f) * (float)row * 40;
                x -= dir * back - 5 * sinf(t * 0.9f + (float)k), y += side - dir * back * lean + 5 * sinf(t * 1.3f + (float)k * 1.9f);
            }
            if (SDL_max(seen_at(x, y), seen_at(x, y + 230)) < 0.6f)
                continue;
            /* the geese's beat runs down the wedge */
            int art = high.cloud ? bird_art(STARLING, t, 4.5f, a, 0.3f) : bird_art(GOOSE, t, 1.9f, 9 - 0.11f * (float)((k + 1) / 2), 0.12f);
            if (!pass)
                sized(art, to_x(x + 100), to_y(y + 230), dir < 0, size * 0.8f, 0, 0.20f * alpha * (1 - night));
            else
                sized(art, to_x(x), to_y(y), dir < 0, size, lit, alpha);
        }
    draw_sized();
}

/* Swallows hunt low over a lake, each on wide loops of its own: along the water, up at the ends, back again. */
static void swallows(void)
{
    float t = world.v[0][0], z = world.v[0][1], alpha = (1 - ramp(night, 0.1f, 0.35f)) * (1 - ramp(rain, 0.2f, 0.6f)) * (1 - ramp(world.v[2][2], 0.05f, 0.2f));
    if (alpha < 0.05f || z < 0.45f)
        return;
    int x0 = (int)floorf(-world.v[1][0] / z / 420) - 1, y0 = (int)floorf(-world.v[1][1] / z / 280) - 1;
    int nx = (int)(world.v[1][2] / z / 420) + 3, ny = (int)(world.v[1][3] / z / 280) + 3;
    for (int j = y0; j < y0 + ny; j++)
        for (int i = x0; i < x0 + nx; i++) {
            uint32_t s = (uint32_t)(i * 6007 + j);
            float mx = ((float)i + hash1(s, 121)) * 420, my = ((float)j + hash1(s, 122)) * 280;
            if (water_at(mx, my, 6) != WATER_LAKE || seen_at(mx, my) < 1)
                continue;
            int many = 2 + (int)(hash1(s, 123) * 3.9f);
            for (int k = 0; k < many; k++) {
                float a = hash1(s, 130 + (uint32_t)k), b = hash1(s, 140 + (uint32_t)k), ph = t * (0.52f + 0.16f * a) + 40 * b;
                float wide = 120 + 60 * a, high = 34 + 22 * b, up = 34 + 16 * sinf(ph * 2 + 1.2f) + 10 * a;
                float x = mx + wide * sinf(ph) + 26 * sinf(ph * 2.3f + 7 * a), y = my + high * sinf(ph * 2 + b) - up, vx = wide * cosf(ph) + 60 * cosf(ph * 2.3f + 7 * a);
                if (seen_at(x, y + up) < 0.6f)
                    continue;
                int art = bird_art(SWALLOW, t, 5.2f, a, 0.5f);
                sized(art, to_x(x + up * 0.45f), to_y(y + up), vx < 0, 0.62f, 0, 0.26f * alpha);
                sized(art, to_x(x), to_y(y), vx < 0, 0.72f, 0.45f + 0.55f * (1 - night), alpha);
            }
        }
    draw_sized();
}

/* v within 0 and w. A large multiple of w added instead would leave a float no room for less than some pixels. */
static float wrapped(float v, float w)
{
    v = SDL_fmodf(v, w);
    return v < 0 ? v + w : v;
}

/* gusts carry autumn's leaves over the land, in spring a few petals; the pattern repeats with the view's size */
static void blown_leaves(void)
{
    float t = world.v[0][0], z = world.v[0][1], autumn = world.v[2][1] * (1 - ramp(world.v[2][2], 0.2f, 0.6f)), spring = world.v[2][0];
    float gust = SDL_clamp(0.65f + 0.45f * sinf(t * 0.23f) + 0.35f * sinf(t * 0.61f + 1), 0, 1), share = SDL_max(autumn, 0.35f * spring) * gust;
    if (share < 0.05f || z < 0.55f)
        return;
    float left = -world.v[1][0] / z, top = -world.v[1][1] / z, w = world.v[1][2] / z + 80, h = world.v[1][3] / z + 80;
    int n = (int)(w * h / 7000);
    for (int k = 0; k < SDL_min(n, 260); k++) {
        float a = hash1((uint32_t)k, 101), b = hash1((uint32_t)k, 102), c = hash1((uint32_t)k, 103);
        if (c > share)
            continue;
        float x = a * w + t * (62 + 46 * b) + 14 * sinf(t * 1.9f + a * 40), y = b * h + t * (12 + 16 * a) + 16 * sinf(t * 1.3f + b * 50) - 7 * fabsf(sinf(t * 2.7f + a * 30));
        x = left - 40 + wrapped(x - left, w), y = top - 40 + wrapped(y - top, h);
        if (seen_at(x, y) < 0.6f)
            continue;
        int hue = autumn > 0.2f ? k % 3 : 3 + k % 2, art = ART_GUST + hue * 4 + (int)(t * (4 + 3 * b) + a * 20) % 4;
        float alpha = SDL_min(1, (share - c) * 6);
        sized(art, to_x(x + 10), to_y(y + 24), false, 2, 0, 0.3f * alpha);
        sized(art, to_x(x), to_y(y), false, 2, 1, alpha);
    }
    draw_sized();
}

/* how far the shore is from a point on open water, in the game's pixels; 0 on land and rivers */
static float deep_at(float mx, float my)
{
    int cx, cy;
    if (!shore_n || !cell_below(mx, my, &cx, &cy))
        return 0;
    uint32_t at = cell_at(cx, cy);
    return is_sea(RB(RD(MAP_CELLS) + at * 4 + 1)) && shore[at] > 128 ? (float)(shore[at] - 128) * 2 : 0;
}

/* A ship leaves foam at every cell it comes from: its place moves cell by cell, its picture may change shape
 * with every turn. */
#define WAKES 1024
#define WAKE_LIFE 84                    /* ticks, six seconds */
static struct { float x, y, dx, dy; double born; } wakes[WAKES];
static struct { uint32_t id, place; } sailing[4096];
static uint32_t next_wake;
static bool ships_seen;

static void ship_moves(const Tag *t)
{
    uint32_t k = t->s.id % 4096, was = sailing[k].place;
    ships_seen = true;
    if (sailing[k].id == t->s.id && was == t->place)
        return;
    bool known = sailing[k].id == t->s.id;
    sailing[k].id = t->s.id, sailing[k].place = t->place;
    int x0 = (int)(was & 0xffff), y0 = (int)(was >> 16), x1 = (int)(t->place & 0xffff), y1 = (int)(t->place >> 16);
    if (!known || abs(x1 - x0) > 3 || abs(y1 - y0) > 3)
        return;
    float ax, ay, bx, by, z = world.v[0][1];
    cell_place(x0, y0, RD(MAP_CELLS) + cell_at(x0, y0) * 4, &ax, &ay);
    cell_place(x1, y1, RD(MAP_CELLS) + cell_at(x1, y1) * 4, &bx, &by);
    float dx = (bx - ax) / z, dy = (by - ay) / z, far = SDL_max(sqrtf(dx * dx + dy * dy), 1);
    uint32_t w = next_wake++ % WAKES;
    wakes[w].x = (ax - world.v[1][0]) / z, wakes[w].y = (ay - world.v[1][1]) / z;
    wakes[w].dx = dx / far, wakes[w].dy = dy / far, wakes[w].born = life_clock;
}

/* Swans on lakes, some with their young, ducks there and where a river is wide: slowly round a spot of their own. */
static void water_birds(float open)
{
    float t = world.v[0][0], z = world.v[0][1];
    int x0 = (int)floorf(-world.v[1][0] / z / 170), y0 = (int)floorf(-world.v[1][1] / z / 110);
    int nx = (int)(world.v[1][2] / z / 170) + 2, ny = (int)(world.v[1][3] / z / 110) + 2;
    for (int j = y0; j < y0 + ny; j++)
        for (int i = x0; i < x0 + nx; i++) {
            uint32_t s = (uint32_t)(i * 5003 + j);
            float mx = ((float)i + hash1(s, 101)) * 170, my = ((float)j + hash1(s, 102)) * 110;
            int kind = water_at(mx, my, 3);
            if (!kind || kind == WATER_SEA || hash1(s, 103) > 0.62f || seen_at(mx, my) < 1)
                continue;
            float wide = kind == WATER_RIVER ? 11 : 40, high = kind == WATER_RIVER ? 2 : 11;
            int off = kind == WATER_RIVER ? 1 : 8;
            if (water_at(mx - wide - 8, my, off) != kind || water_at(mx + wide + 8, my, off) != kind || deep_at(mx, my) > 200)
                continue;
            bool swans = kind == WATER_LAKE && hash1(s, 104) < 0.55f;
            int young = swans ? (int)(hash1(s, 105) * 4.5f) : 0, many = swans ? 2 + young : 2 + (int)(hash1(s, 106) * (kind == WATER_LAKE ? 2.9f : 1));
            for (int f = 0; f < many; f++) {
                bool small = swans && f > 1;
                float ph = t * (0.075f + 0.03f * hash1(s, 107)) * (kind == WATER_RIVER ? 1.6f : 1) + 40 * hash1(s, 108) - (small ? 0.42f + 0.24f * (float)f : 0.85f * (float)f);
                float x = mx + wide * sinf(ph), y = my + high * cosf(ph) + (small ? 4 : 12) * (float)(f % 2) * (kind == WATER_RIVER ? 0.4f : 1);
                int step = sinf(t * 0.5f + (float)f * 2.3f + 9 * hash1(s, 109)) > 0.75f;        /* it lowers its head for a while */
                int art = small ? ART_CYGNET + step : swans ? ART_SWAN + step : ART_DUCK + (f % 2) * 2 + step;
                afloat(ART_RING, to_x(x), to_y(y + (swans && !small ? 4 : 3)), false, small ? 1.5f : 2.6f, 0.30f * open);
                afloat(art, to_x(x), to_y(y), cosf(ph) < 0, small ? 1 : swans ? 1.6f : 1.4f, open);
            }
        }
}

/* A ship that ran aground: at most one in a stretch of coast, and not on every one. The places come from the map alone,
 * so that they are the same in every game on it. */
#define WRECK_LAND 72                   /* cells */
static struct { uint16_t x, y; bool there; } wrecks[16][16], boats[16][16];

/* one of the game's plants, or its posts along a border */
static bool grows_here(uint32_t at)
{
    for (int l = 0; l < 2; l++) {
        uint32_t id = RW(RD(l ? MAP_LAYER_LOWER : MAP_LAYER_UPPER) + at * 2), o = id ? RD(MAP_OBJECTS + id * 4) : 0;
        if (o && (RD(o) == VT_DECO || RD(o) == VT_TREE || RD(o) == VT_STONE))
            return true;
    }
    return false;
}
static uint32_t owner_of(uint32_t at) { return RD(LANDS + RW(RD(LAND_OF_CELL_PTR) + at * 2) * LAND_SIZE) & 15; }
static bool border_here(uint32_t at) { return houses_show(at) && (owner_of(at) != owner_of(at + 1) || owner_of(at) != owner_of(at + RD(MAP_WIDTH))); }

/* room for a whole boat on the dry beach */
static bool boat_fits(uint32_t n, int x, int y)
{
    static const int8_t foot[11][2] = {{-1, 2}, {-3, 0}, {3, 0}, {-2, 0}, {2, 0}, {-1, -2}, {1, 2}, {1, -1}, {-1, 1}, {-2, -2}, {2, 2}};
    for (int i = 0; i < 11; i++)
        if (shore[(uint32_t)(y + foot[i][1]) * n + (uint32_t)(x + foot[i][0])] > (i ? 124 : 127))
            return false;
    for (int i = 0; i < 77; i++)
        if (grows_here((uint32_t)(y + i / 11 - 3) * n + (uint32_t)(x + i % 11 - 5)))
            return false;
    return true;
}

static void find_wrecks(uint32_t map, uint32_t n)
{
    static float best[16][16], most[16][16];
    memset(wrecks, 0, sizeof wrecks), memset(boats, 0, sizeof boats);
    for (uint32_t y = 8; y + 8 < n; y++)
        for (uint32_t x = 8; x + 8 < n; x++) {
            uint32_t at = y * n + x, j = SDL_min(y / WRECK_LAND, 15), i = SDL_min(x / WRECK_LAND, 15);
            int far = (int)shore[at] - 128;
            float lies = hash1(at, 161);
            if (water[at] == WATER_SEA && far <= -9 && far >= -30 && RB(map + at * 4 + 1) == 48 && hash1(j * 16 + i, 155) < 0.6f && (!boats[j][i].there || lies > most[j][i]) && boat_fits(n, (int)x, (int)y))
                most[j][i] = lies, boats[j][i].x = (uint16_t)x, boats[j][i].y = (uint16_t)y, boats[j][i].there = true;
            if (water[at] != WATER_SEA || far < 10 || far > 24 || hash1(j * 16 + i, 151) > 0.60f)
                continue;
            float own = 1 + hash1(at, 152);
            if (wrecks[j][i].there && own <= best[j][i])
                continue;
            /* she is as long as a dozen cells, and afloat or aground in the shallows with all of them */
            bool dry = false;
            for (int k = -6; k <= 6 && !dry; k += 2)
                dry = shore[y * n + SDL_clamp((int)x + k, 0, (int)n - 1)] < 131;
            if (dry)
                continue;
            /* sand on one side, open sea on the other */
            int sand = 0, sea = 0;
            for (int k = 0; k < 8; k++) {
                static const int way[8][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {-1, -1}, {4, 2}, {-4, -2}};
                uint32_t o = (uint32_t)((int)y + way[k][1] * 7 / (k > 5 ? 4 : 1)) * n + (uint32_t)((int)x + way[k][0] * 7 / (k > 5 ? 4 : 1));
                sand += RB(map + o * 4 + 1) == 48, sea += (int)shore[o] - 128 > 14 && water[o] == WATER_SEA;
            }
            if (sand && sea > 1)
                best[j][i] = own, wrecks[j][i].x = (uint16_t)x, wrecks[j][i].y = (uint16_t)y, wrecks[j][i].there = true;
        }
    /* none beside a ship */
    for (int k = 0; k < 256 * 9; k++) {
        int j = k / 9 / 16, i = k / 9 % 16, j2 = SDL_clamp(j + k % 9 / 3 - 1, 0, 15), i2 = SDL_clamp(i + k % 3 - 1, 0, 15);
        if (wrecks[j2][i2].there && abs(wrecks[j2][i2].x - boats[j][i].x) < 18 && abs(wrecks[j2][i2].y - boats[j][i].y) < 14)
            boats[j][i].there = false;
    }
}

static void draw_wrecks(float share)
{
    uint32_t map = RD(MAP_CELLS), n = RD(MAP_WIDTH);
    float t = world.v[0][0], z = world.v[0][1], winter = world.v[2][2];
    if (!shore_n || shore_n != n || !lit || lit_n != n)
        return;
    for (int j = 0; j < 16; j++)
        for (int i = 0; i < 16; i++) {
            int x = wrecks[j][i].x, y = wrecks[j][i].y;
            uint32_t at = (uint32_t)y * n + (uint32_t)x, c = map + at * 4;
            float px, py, own = hash1(at, 153);
            if (!wrecks[j][i].there || game_light(c) < 0.02f || lit[at] < 0.04f)
                continue;
            cell_place(x, y, c, &px, &py);
            if (px < -200 * z || py < -120 * z || px > (float)view_w + 200 * z || py > (float)view_h + 120 * z)
                continue;
            /* a harbour or a house may be built there one day */
            bool taken = false;
            int land = 0;                       /* above 0: more of it on her right */
            for (int b = -8; b <= 8 && !taken; b++)
                for (int a = -10; a <= 10 && !taken; a++) {
                    uint32_t o = (uint32_t)SDL_clamp(y + b, 0, (int)n - 1) * n + (uint32_t)SDL_clamp(x + a, 0, (int)n - 1);
                    taken = stands_here(o) || house_ground(o);
                    land += (shore[o] <= 128) * (2 * a - b > 0 ? 1 : -1);
                }
            if (taken)
                continue;
            /* her high end lies towards the land */
            int which = own < 0.5f, snow = winter > 0.35f;
            if (!arts[ART_WRECK + which * 2].w)
                continue;
            float shade = ground_shade(at), size = 1.6f, line = wreck_water[which] * size / 2, half = (float)arts[ART_WRECK + which * 2].w * size / 4;
            bool left = land < 0;
            sized(ART_WRECK + which * 2 + snow, px, py - line * z, left, size, shade, share);
            /* the swell breaks along her side */
            for (int k = 0; k < 13 && winter < 0.4f; k++) {
                float u = t * 0.30f + hash1(at + (uint32_t)k, 154), a = u - floorf(u), along = ((float)k - 6) / 6.5f;
                if (shore[cell_at(x + (int)roundf(along * half * z / cam.sx), y)] <= 129)
                    continue;
                sized(ART_FOAM + SDL_min(3, (int)(a * 4)), px + along * half * z, py + ((left ? along : -along) * 5 + 3 + 5 * a) * z, k & 1, 1.0f, shade * 0.95f, 0.62f * sinf(a * 3.14f) * share);
            }
        }
}

/* under a boat or a wreck */
static bool boat_here(int x, int y)
{
    for (int k = 0; k < 9; k++) {
        int j = y / WRECK_LAND + k / 3 - 1, i = x / WRECK_LAND + k % 3 - 1;
        if (j < 0 || i < 0 || j > 15 || i > 15)
            continue;
        float dy = (float)(y - boats[j][i].y) / 2, dx = (float)(x - boats[j][i].x) - dy, wy = (float)(y - wrecks[j][i].y) / 2, wx = (float)(x - wrecks[j][i].x) - wy;
        if ((boats[j][i].there && dx * dx / 6.8f + dy * dy / 4 < 1) || (wrecks[j][i].there && wx * wx / 25 + wy * wy / 4 < 1))
            return true;
    }
    return false;
}

static void draw_boats(float share)
{
    uint32_t map = RD(MAP_CELLS), n = RD(MAP_WIDTH);
    if (!shore_n || shore_n != n || !lit || lit_n != n)
        return;
    for (int k = 0; k < 256; k++) {
        int x = boats[k / 16][k % 16].x, y = boats[k / 16][k % 16].y;
        uint32_t at = (uint32_t)y * n + (uint32_t)x, c = map + at * 4;
        float px, py;
        bool taken = !boats[k / 16][k % 16].there || game_light(c) < 0.02f || lit[at] < 0.04f;
        /* a shipyard or a jetty needs the place */
        for (int i = 0; i < 99 && !taken; i++) {
            uint32_t o = cell_at(x + i % 11 - 5, y + i / 11 - 4);
            taken = stands_here(o) || house_ground(o) || border_here(o);
        }
        if (taken)
            continue;
        cell_place(x, y, c, &px, &py);
        /* the next stretches of coast have other ones */
        sized(ART_BOAT + (k / 16 * 3 + k % 16 * 5) % BOATS * 2 + (world.v[2][2] > 0.35f), px, py, false, 1, ground_shade(at), share * (1 - ramp((float)wear[at], 20, 70)));
    }
}

/* What the beach has only now and then, by the number of its cell: cargo that was washed up, and small life */
static void beach_find(uint32_t at, int x, int y, uint32_t c, int age, float share)
{
    float r = hash1(at, 160), own = hash1(at, 161), t = world.v[0][0], z = world.v[0][1], px, py, shade = ground_shade(at);
    float alpha = stands_here(at) || boat_here(x, y) ? 0 : share * (1 - ramp((float)wear[at], 20, 70));
    if (r > 0.16f || alpha <= 0.02f)
        return;
    cell_place(x, y, c, &px, &py);
    bool left = own < 0.5f;
    if (r < 0.056f) {
        int what = r < 0.012f ? left : r < 0.021f ? 2 + left : r < 0.026f ? 5 : r < 0.031f ? 4 : 6;
        if (what < CARGOS)
            sized(ART_CARGO + what * 2 + (age == 2), px, py, false, 1, shade, alpha);
        else if (age < 2)
            sized(ART_FIND + what - CARGOS, px, py, left, 1, shade, alpha);
    } else if (age == 2 || z < 0.55f)
        return;                         /* the small ones stay away in winter */
    else if (r < 0.110f) {
        /* a crab: a quick run sideways, then it sits */
        float u = t * (0.16f + 0.08f * own) + 30 * own, part = u - floorf(u), go = ramp(part, 0.30f, 0.52f);
        float from = 22 * (hash1(at + (uint32_t)u, 162) - 0.5f), to = 22 * (hash1(at + (uint32_t)u + 1, 162) - 0.5f);
        bool runs = go > 0 && go < 1;
        sized(ART_CRAB + (runs ? (int)(t * 11) & 1 : sinf(t * 1.7f + 9 * own) > 0.8f ? 2 : 0), px + (from + (to - from) * go) * z, py, left, 0.46f, shade, alpha);
    } else if (r < 0.118f) {
        /* a turtle on its long way over the sand */
        float u = t / 64 + own, part = 2 * fabsf(u - floorf(u) - 0.5f);
        sized(ART_TURTLE + ((int)(t * 1.6f) & 1), px + (part - 0.5f) * 40 * z, py, u - floorf(u) < 0.5f, 0.66f, shade, alpha);
    } else if (r < 0.150f) {
        /* sandpipers trip along the edge of the water, stop and pick */
        for (int k = 0; k < 2 + (int)(own * 2.9f); k++) {
            float mine = hash1(at + (uint32_t)k, 163), u = t * 0.22f + 0.05f * mine + 20 * own, part = u - floorf(u), go = ramp(part, 0.10f + 0.1f * mine, 0.55f + 0.1f * mine);
            uint32_t step = (uint32_t)(int)floorf(u);
            float from = 54 * (hash1(at + step, 164) - 0.5f), to = 54 * (hash1(at + step + 1, 164) - 0.5f);
            bool runs = go > 0 && go < 1;
            int art = runs ? ART_PIPER + ((int)(t * 13 + 5 * mine) & 1) : ART_PIPER + (sinf(t * 5 + 9 * mine) > 0.45f ? 2 : 0);
            sized(art, px + (from + (to - from) * go + 13 * ((float)k - 1)) * z, py + (7 * mine - 3) * z, to < from, 0.44f, shade, alpha);
        }
    }
}

/* What grows and lies at a cell by the water: a picture's number, -1 for nothing, A_FIND for what the beach has only now and then. */
#define A_FIND -2
static int shore_art(uint32_t at, int x, int y, int age)
{
    int far = (int)shore[at] - 128, type = RB(RD(MAP_CELLS) + at * 4 + 1), art = -1;
    float r = hash1(at, 90), own = hash1(at, 92), group = hash1((uint32_t)(x / 5 * 4099 + y / 7), 91);
    bool land = far < 0, sand = type == 48, meadow = type >= 16 && type <= 25;
    int two = hash1(at, 94) < 0.5f, one = (int)(hash1(at, 97) * 2.99f);
#define LEANS(what) (what) + (age * 2 + two) * 3
#define ROCKS(which) ART_STONES + (which) * 2 + (age == 2)
    if (water[at] == WATER_RIVER && land && meadow && far >= -12) {
        /* every few steps the bank is another: a bed of reeds, stones, bushes, irises, or nearly bare */
        bool edge = far >= -8;
        if (group < 0.22f)
            art = edge && r < 0.40f ? LEANS(ART_RUSH) : r < 0.52f ? LEANS(ART_SEDGE) : r < 0.58f ? ROCKS(2) : -1;
        else if (group < 0.42f)
            art = r < 0.24f ? ROCKS(one) : r < 0.30f ? ART_LOG + two * 2 + (age == 2) : r < 0.42f ? LEANS(ART_SEDGE) : r < 0.47f ? ART_FERN + age * 3 : -1;
        else if (group < 0.62f)
            art = r < 0.09f ? LEANS(ART_BUSH) : r < 0.24f ? ART_FERN + age * 3 : r < 0.33f ? ROCKS(2) : r < 0.42f ? LEANS(ART_SEDGE) : -1;
        else if (group < 0.80f)
            art = edge && r < 0.30f ? LEANS(ART_IRIS) : r < 0.42f ? LEANS(ART_SEDGE) : r < 0.48f ? ROCKS(2) : -1;
        else
            art = r < 0.08f ? ROCKS(2) : r < 0.16f ? LEANS(ART_SEDGE) : -1;
    } else if (water[at] == WATER_RIVER && !land) {
        if (group < 0.22f && far > 2 && r < 0.22f && !age)
            art = ART_LILY + one;
        else if (group >= 0.22f && group < 0.62f && r < 0.07f)
            art = ROCKS(2);
    } else if (water[at] == WATER_LAKE && land && (sand || meadow) && far >= -20) {
        if (group < 0.5f && far >= -9 && r < 0.45f)
            art = LEANS(ART_RUSH);
        else if (r < 0.20f)
            art = LEANS(ART_SEDGE);
        else if (r < 0.28f && group > 0.5f)
            art = far >= -9 ? LEANS(ART_IRIS) : meadow ? LEANS(ART_BUSH) : -1;
        else if (r < 0.34f)
            art = ROCKS(one);
    } else if (water[at] == WATER_LAKE && !land) {
        if (group < 0.5f && far <= 9 && r < 0.60f)
            art = LEANS(ART_RUSH);
        else if (group > 0.30f && group < 0.78f && far > 6 && r < 0.30f && !age)
            art = ART_LILY + one;
    } else if (water[at] == WATER_SEA && land && sand) {
        /* the sea threw cargo up a little higher than what lies at its edge */
        if (far < -9 && far >= -16 && r > 0.62f && hash1(at, 160) < 0.031f)
            art = A_FIND;
        else if (far < -10 && r > 0.20f) {
            if (group < 0.70f && r < 0.62f)
                art = LEANS(ART_DUNE);
        } else if (r < 0.09f)
            art = age < 2 ? ART_SHELL + one : -1;
        else if (r < 0.16f)
            art = ART_PEBBLE + (int)(own * ((float)PEBBLES - 0.01f)) * 2 + (age == 2);
        else if (r < 0.20f)
            art = ART_DRIFT + (int)(own * ((float)DRIFTS - 0.01f)) * 2 + (age == 2);
        else if (r < 0.235f && far >= -7)
            art = ART_WEED + one * 2 + (age == 2);
        else if (r > 0.55f && far >= -9)
            art = A_FIND;
    }
#undef LEANS
#undef ROCKS
    return art;
}

/* trunks, rocks and cargo: they need a place of their own */
static bool large_thing(int art, uint32_t at)
{
    return (art >= ART_DRIFT && art < ART_SWAN) || (art >= ART_STONES && art < ART_GHOST) || (art == A_FIND && hash1(at, 160) < 0.031f);
}

/* nothing lies on a large thing or against it, and none of them half in the sea */
static bool crowded(int art, uint32_t at, int x, int y, uint32_t n)
{
    bool large = large_thing(art, at);
    if (x < 3 || y < 2 || x + 3 >= (int)n || y + 2 >= (int)n)
        return true;
    uint32_t wide = art == A_FIND ? 1 : 2;        /* cargo is smaller than a trunk */
    if (large && water[at] == WATER_SEA && SDL_max(SDL_max(shore[at - wide], shore[at + wide]), SDL_max(shore[at - n], SDL_max(shore[at + n], shore[at + n + 1]))) > 127)
        return true;
    for (int k = 0; k < 35; k++) {
        int dx = k % 7 - 3, dy = k / 7 - 2;
        uint32_t o = at + (uint32_t)(dy * (int)n + dx);
        if (large && abs(dx) < 3 && abs(dy) < 2 && border_here(o))
            return true;
        if (o == at || abs(2 * dx - dy) >= 6)
            continue;
        int other = shore_art(o, x + dx, y + dy, 0), first = (other == A_FIND) - (art == A_FIND);        /* cargo is rare: trunks make room for it */
        if (large_thing(other, o) && (!large || first > 0 || (!first && o < at)))
            return true;
    }
    return false;
}

/* What grows and lies at the water, by its kind: reeds, grass and flowers at a river; reeds and lilies in a lake;
 * shells, stones, driftwood and dry grass on the sea's beach. Each belongs to its cell and never moves. */
static void shore_things(float share)
{
    uint32_t map = RD(MAP_CELLS), n = RD(MAP_WIDTH);
    if (!shore_n || !lit || lit_n != n || shore_n != n)
        return;
    float t = world.v[0][0], z = world.v[0][1], autumn = world.v[2][1], winter = world.v[2][2];
    int y0 = (int)(-cam.y0 / cam.sy) - 2, y1 = (int)(((float)view_h - cam.y0 - 150 * cam.lift) / cam.sy) + 4, cols = (int)((float)view_w / cam.sx) + 6;
    for (int y = SDL_max(y0, 1); y <= y1 && y < (int)n - 1; y++) {
        int x0 = (int)floorf(-cam.x0 / cam.sx + (float)(y & ~1) / 2) - 1;
        for (int x = SDL_max(x0, 1); x < x0 + cols && x < (int)n - 1; x++) {
            uint32_t at = (uint32_t)y * n + (uint32_t)x, c = map + at * 4;
            int far = (int)shore[at] - 128;
            if (far < -26 || far > 24 || game_light(c) < 0.02f || lit[at] < 0.04f)
                continue;
            float own = hash1(at, 92), size = 1.35f + 0.35f * hash1(at, 93);
            /* each at its own time */
            int age = winter > 0.12f + 0.6f * own ? 2 : autumn > 0.12f + 0.7f * own ? 1 : 0, art = shore_art(at, x, y, age);
            bool land = far < 0;
            if (art == -1 || crowded(art, at, x, y, n))
                continue;
            if (art == A_FIND) {
                beach_find(at, x, y, c, age, share);
                continue;
            }
            bool tall = art >= ART_RUSH && art < ART_LILY;
            /* not where somebody walks, builds or something stands already */
            bool taken = stands_here(at) || boat_here(x, y);
            for (int k = 0; k < 9 && land && !taken; k++)
                taken = house_ground(at + (uint32_t)(k / 3) * n + (uint32_t)(k % 3) - n - 1);
            float alpha = taken ? 0 : share * (1 - ramp((float)wear[at], 20, 70)), px, py;
            if (alpha <= 0.02f)
                continue;
            cell_place(x, y, c, &px, &py);
            px += (hash1(at, 95) - 0.5f) * 14 * z, py += (hash1(at, 96) - 0.5f) * 9 * z;
            if (tall) {
                /* they give way to the wind in turn, stiff with frost */
                float wind = age == 2 ? 0 : sinf(t * 0.9f - (float)x * 0.35f - (float)y * 0.12f) + 0.3f * sinf(t * 2.3f + 6 * own);
                art += wind > 0.55f ? 2 : wind < -0.55f ? 0 : 1;
                py -= (float)arts[art].h * z / 4 * (art >= ART_BUSH ? 1 : size);
            }
            /* rendered ones: their shadow belongs to them, and their dots are the right size */
            bool lies = (art >= ART_PEBBLE && art < ART_SWAN) || (art >= ART_STONES && art < ART_GHOST) || (art >= ART_WEED && art < ART_TURTLE);
            sized(art, px, py, own > 0.5f && !lies, lies ? 1 : art >= ART_STONES ? size : art >= ART_BUSH && art < ART_LILY ? 1 + 0.1f * (float)(int)(own * 2.99f) : art >= ART_SHELL ? size * 1.5f : art >= ART_LILY ? size * 1.2f : size, ground_shade(at), alpha);
        }
    }
}

/* What fishers can still catch from the shore, in squares of FISH_SIDE cells. A row of them with each picture:
 * the whole map is looked at anew every few seconds. */
#define FISH_SIDE 8
static uint16_t fishy[256][256];

static void count_fish(void)
{
    static uint32_t row, map;
    uint32_t n = shore_n, side = SDL_min(n / FISH_SIDE, 256), from = row, to = row + 1, fish = RD(TREASURE_PTR);
    if (!side || !fish || RD(MAP_WIDTH) != n)
        return;
    if (map != shore_map || row >= side)
        from = 0, to = map != shore_map ? side : 1, map = shore_map;
    for (uint32_t r = from; r < to; r++)
        for (uint32_t c = 0; c < side; c++) {
            uint32_t sum = 0;
            for (uint32_t k = 0; k < FISH_SIDE * FISH_SIDE; k++) {
                uint32_t at = (r * FISH_SIDE + k / FISH_SIDE) * n + c * FISH_SIDE + k % FISH_SIDE, v = RB(fish + at);
                if (v >= 1 && v <= 15 && shore[at] > 128 && shore[at] <= 128 + 22)
                    sum += v;
            }
            fishy[r][c] = (uint16_t)sum;
        }
    row = to;
}

/* 0 none, 1 a few, 2 some, 3 plenty: the four squares around a place, about what a fisher's hut reaches */
static int fish_at(float mx, float my)
{
    int cx, cy, sum = 0;
    if (!cell_below(mx, my, &cx, &cy))
        return 0;
    int c = (cx + FISH_SIDE / 2) / FISH_SIDE, r = (cy + FISH_SIDE / 2) / FISH_SIDE;
    for (int k = 0; k < 4; k++)
        if (c - (k & 1) >= 0 && r - (k >> 1) >= 0 && c - (k & 1) < 256 && r - (k >> 1) < 256)
            sum += fishy[r - (k >> 1)][c - (k & 1)];
    return sum < 12 ? 0 : sum < 60 ? 1 : sum < 130 ? 2 : 3;
}

static void wonders_below(void);        /* world_surprise.h */

static void surf_at_sites(void);         /* world_places.h */

static void on_the_water(void)
{
    float t = world.v[0][0], z = world.v[0][1], open = 1 - ramp(world.v[2][2], 0.15f, 0.45f);
    water_mesh.n = 0;
    surf_at_sites();
    for (uint32_t i = 0; i < SDL_min(next_wake, WAKES); i++) {
        float u = (float)((life_clock - wakes[i].born) / WAKE_LIFE), x = to_x(wakes[i].x), y = to_y(wakes[i].y);
        if (u < 0 || u >= 1)
            continue;
        /* two arms that part, and what the hull stirred up between them */
        float wide = (4 + 17 * u) * z, a = (1 - u) * (1 - u) * 0.95f;
        for (int k = -1; k <= 1; k += 2)
            afloat(ART_FOAM + SDL_min(3, (int)(u * 3) + 1), x - wakes[i].dy * wide * (float)k, y + wakes[i].dx * wide * 0.7f * (float)k, k > 0, 0.75f + 0.45f * u, a);
        afloat(ART_FOAM + SDL_min(3, (int)(u * 5)), x, y, i & 1, 0.95f, (1 - u * 1.7f) * 0.9f);
    }
    if (open > 0.05f && z >= 0.42f) {
        /* fish where a hut would live well: how many and how often one leaps tells how many are left */
        static const float every[] = {0, 16, 6, 2.2f};
        static const int shoal[] = {0, 2, 5, 9};
        int x0 = (int)floorf(-world.v[1][0] / z / 190), y0 = (int)floorf(-world.v[1][1] / z / 130);
        int nx = (int)(world.v[1][2] / z / 190) + 2, ny = (int)(world.v[1][3] / z / 130) + 2;
        count_fish();
        for (int j = y0; j < y0 + ny; j++)
            for (int i = x0; i < x0 + nx; i++) {
                uint32_t s = (uint32_t)(i * 4099 + j);
                float mx = 0, my = 0;
                int rich = 0;
                for (uint32_t k = 0; k < 4 && !rich; k++) {
                    mx = ((float)i + hash1(s + k * 77003, 82)) * 190, my = ((float)j + hash1(s + k * 77003, 83)) * 130;
                    /* the whole round they swim lies in water */
                    if (deep_at(mx, my) >= 30 && deep_at(mx, my) <= 90 && deep_at(mx - 50, my) >= 16 && deep_at(mx + 50, my) >= 16)
                        rich = fish_at(mx, my);
                }
                /* the sea along the own coast is half seen at best, so any look at it will do */
                float clear = open * ramp(seen_at(mx, my), 0.05f, 0.25f);
                if (!rich || clear < 0.05f)
                    continue;
                float turn = hash1(s, 84) * 40;
                for (int f = 0; f < shoal[rich] && z >= 0.55f; f++) {
                    float ph = t * (0.33f + 0.1f * hash1(s, 86)) + turn - 0.24f * (float)f;
                    float x = mx + 42 * sinf(ph), y = my + 13 * cosf(ph) + 8 * (float)(f % 3 - 1) + 2 * sinf(t * 1.3f + (float)f);
                    afloat(ART_FISH + ((int)(t * 6 + (float)f) & 1), to_x(x), to_y(y), cosf(ph) < 0, 2, 0.95f * open * ramp(seen_at(x, y), 0.05f, 0.25f) * (1 - 0.4f * night));
                }
                /* one leaps, and rings show where it left the water and fell back */
                float beat = t / every[rich] + hash1(s, 87) * 5, part = (beat - floorf(beat)) * every[rich];
                uint32_t leap = s + (uint32_t)beat;
                float side = hash1(leap, 89) > 0.5f ? 1 : -1, jx = mx + 60 * (hash1(leap, 88) - 0.5f), jy = my + 8 + 16 * (hash1(leap, 90) - 0.5f);
                clear = open * SDL_min(ramp(seen_at(jx - 15, jy), 0.05f, 0.25f), ramp(seen_at(jx + 15, jy), 0.05f, 0.25f));
                if (part < 0.8f) {
                    float u = part / 0.8f;
                    afloat(ART_LEAP + (u > 0.5f), to_x(jx + side * (u * 30 - 15)), to_y(jy - 110 * u * (1 - u)), side < 0, 2.8f, clear);
                }
                for (int e = 0; e < 2; e++) {
                    float u = (part - 0.8f * (float)e) / 0.7f;
                    if (u < 0 || u >= 1)
                        continue;
                    float ex = to_x(jx + side * (float)(e * 30 - 15));
                    afloat(ART_RING + (int)(u * 3), ex, to_y(jy + 2), false, 2.3f, 0.7f * (1 - u) * clear);
                    afloat(ART_FOAM + SDL_min(3, (int)(u * 4)), ex, to_y(jy + 2 - 4 * (1 - u)), e, 0.6f, (1 - u) * clear);
                }
            }
    }
    float near = ramp(z, 0.42f, 0.60f);
    if (near > 0.02f && open > 0.05f)
        water_birds(open * near);
    if (near > 0.02f)
        draw_boats(near), shore_things(near), draw_wrecks(near);
    wonders_below();
    if (!water_mesh.n)
        return;
    draw_sized();
}

/* a leaf in autumn, a petal in spring, from the crown that was just drawn */
static void falling_leaf(const Tag *t, const float r[4])
{
    float share = world.v[2][1] * (1 - ramp(world.v[2][2], 0.2f, 0.6f)) * 0.55f + world.v[2][0] * 0.22f, time = world.v[0][0], z = world.v[0][1];
    if (CONIFER(t->s.species) || hash1(t->s.id, 41) > share || (r[3] - r[1]) < 50 * z || z < 0.55f)
        return;
    float span = 3.2f + 2.3f * hash1(t->s.id, 42), ph = time / span + hash1(t->s.id, 43), u = ph - floorf(ph);
    uint32_t c = t->s.id * 31 + (uint32_t)ph;
    float x = r[0] + (r[2] - r[0]) * (0.08f + 0.5f * hash1(c, 44)) + (u * 35 + 8 * sinf(u * 13 + (float)(c % 7))) * z;
    float y = r[1] + (r[3] - r[1]) * (0.15f + 0.35f * hash1(c, 45)) + u * (35 + 30 * hash1(c, 46)) * z;
    int hue = world.v[2][1] > 0.2f ? (int)(c % 3) : 3 + (int)(c % 2);
    gpu_world_sprite(NULL);
    picture(target_now, ART_LEAF + hue * 3 + (int)(time * 7 + (float)(c % 5)) % 3, x, y, false, 1, SDL_min(1, (1 - u) * 6));
}

/* ---- the ground remembers ---- */

typedef struct { uint32_t uid, cell; uint8_t player, what; } Seen;     /* what: 1 a soldier, 2 a building */
static Seen *seen_last;
static struct { int x, y; uint32_t tick; } fires[24];
static uint32_t last_second, fire_n;

/* the ground keeps only what the player saw happen on it */
static bool in_sight(uint32_t at) { return !(RB(RD(MAP_CELLS) + at * 4 + 3) & 63); }

static void scorch(int x, int y, int radius)
{
    for (int j = -radius; j <= radius; j++)
        for (int i = -radius; i <= radius; i++) {
            /* rows lie half a cell beside each other */
            float dx = ((float)i - (float)j / 2) * 2, dy = (float)j, d = sqrtf(dx * dx + dy * dy) / (float)(radius * 2 - 1);
            if (d >= 1 || x + i < 0 || y + j < 0 || x + i >= (int)shore_n || y + j >= (int)shore_n)
                continue;
            uint32_t at = (uint32_t)(y + j) * shore_n + (uint32_t)(x + i);
            uint8_t *b = &burnt[at];
            if (!in_sight(at))
                continue;
            int v = *b + (int)(255 * SDL_min(1, (1 - d) * 1.6f));
            *b = (uint8_t)SDL_min(v, 255);
        }
}

/* ---- where swords meet ---- */

#define FIGHTS 96
static struct { int x, y; uint32_t seed; int rest; float thick; } fights[FIGHTS];    /* rest: seconds it still raises dust */
static int nfights;

static int by_cell(const void *a, const void *b)
{
    uint32_t p = *(const uint32_t *)a & 0xfff0fff, q = *(const uint32_t *)b & 0xfff0fff;
    return p < q ? -1 : p > q;
}

/* two soldiers at war beside each other: they raise dust and tread the grass down; f holds y << 16 | x, and the
 * player twice */
static void find_fights(uint32_t *f, int n)
{
    int kept = 0;
    for (int i = 0; i < nfights; i++)
        if (--fights[i].rest > -2)
            fights[kept++] = fights[i];
    nfights = kept;
    qsort(f, (size_t)n, sizeof *f, by_cell);
    for (int i = 0; i < n; i++)
        for (int k = i + 1; k < n && (int)(f[k] >> 16 & 0xfff) - (int)(f[i] >> 16 & 0xfff) <= 2; k++) {
            int x = (int)(f[i] & 0xfff), y = (int)(f[i] >> 16 & 0xfff), at = 0;
            if (abs((int)(f[k] & 0xfff) - x) > 2 || !at_war(f[i] >> 28, f[k] >> 28))
                continue;
            uint32_t cell = (uint32_t)y * shore_n + (uint32_t)x;
            if (in_sight(cell))
                burnt[cell] = (uint8_t)SDL_max(burnt[cell], SDL_min(burnt[cell] + 30, 170));
            while (at < nfights && (abs(fights[at].x - x) > 1 || abs(fights[at].y - y) > 1))
                at++;
            if (at == nfights) {
                if (nfights == FIGHTS)
                    return;
                fights[nfights].x = x, fights[nfights].y = y, fights[nfights].seed = f[i] ^ f[k] * 31, fights[nfights++].thick = 0;
            }
            fights[at].rest = 3;
            break;
        }
}

static void fighting(void)
{
    float t = world.v[0][0], z = world.v[0][1], dry = 1 - 0.7f * ramp(rain, 0.1f, 0.6f);
    bool snow = world.v[2][2] > 0.5f;
    for (int i = 0; i < nfights; i++) {
        uint32_t at = cell_at(fights[i].x, fights[i].y), c = RD(MAP_CELLS) + at * 4;
        fights[i].thick += ((fights[i].rest > 0) - fights[i].thick) * 0.04f;
        float x, y;
        cell_place(fights[i].x, fights[i].y, c, &x, &y);
        if ((RB(c + 3) & 63) || x < -60 * z || y < -60 * z || x > (float)view_w + 60 * z || y > (float)view_h + 60 * z)
            continue;
        float mx = (x - world.v[1][0]) / z, my = (y - world.v[1][1]) / z;
        for (int k = 0; k < 4; k++) {
            float u = t * 0.85f + (float)k / 4 + hash1(fights[i].seed, 91);
            uint32_t turn = (uint32_t)u + fights[i].seed + (uint32_t)k * 7;
            u -= floorf(u);
            float dx = 54 * (hash1(turn, 92) - 0.5f), a = (1 - u * u) * SDL_min(1, u * 8) * dry * fights[i].thick;
            add_thing((snow ? ART_POWDER : ART_DUST) + SDL_min(3, (int)(u * 4)), x + dx * (0.6f + 0.6f * u) * z, y + (13 - 18 * u) * z, mx, my + 14, turn & 1, a);
        }
        /* blades strike about once in a second, a spark for a tenth */
        float beat = t * 1.15f + 7 * hash1(fights[i].seed, 93), part = beat - floorf(beat);
        uint32_t blow = (uint32_t)beat + fights[i].seed;
        if (fights[i].rest > 1 && part < 0.16f && hash1(blow, 94) < 0.65f) {
            float sx = x + 14 * (hash1(blow, 95) - 0.5f) * z, sy = y - (13 + 7 * hash1(blow, 96)) * z;
            add_thing(ART_SPARK + (int)(part / 0.16f * 3), sx, sy, mx, my + 14, false, 1);
            light(sx, sy, 22, 1, 0.8f, 0.4f, 0.7f * night);
        }
    }
}

/* ---- footprints in the snow ---- */

#define PRINTS 8192
#define WALKERS 16384
#define GROUND_SITE 28                  /* ways and the ground of buildings: brown in winter too */
#define PRINT_LIFE 1700                 /* ticks, two minutes; fresh snow fills them sooner */
static struct {
    float x, y;                         /* its middle on the map */
    uint32_t cell;
    int art;
    double born;                        /* on snow_clock */
} prints[PRINTS];
static struct {
    uint32_t id;
    float x, y;
    bool left;
} walkers[WALKERS];
static uint32_t next_print;
static double snow_clock;

/* the player's own volume for effects, 0 to 1 */
static float effects_volume(void)
{
    uint32_t sounds = RD(SOUND_MANAGER);
    return sounds ? (float)RD(sounds + SOUND_EFFECTS) * (float)RD(sounds + SOUND_ALL) / 10000 : 0;
}

/* how near the look is: 0 from the usual distance on, 1 close up */
static float close_up(void) { return ramp(world.v[0][1], 1.6f, 3.2f); }

/* Heard only close up and near the middle, and never more than a few at once: a column marches, it does not drum. */
static void tread(float x, float y, bool snow)
{
    static uint64_t next;
    float w = world.v[1][2], h = world.v[1][3], dx = (to_x(x) - w / 2) / w * 2, dy = (to_y(y) - h / 2) / h * 2;
    float loud = close_up() * effects_volume() * (1 - ramp(sqrtf(dx * dx + dy * dy), 0.25f, 1.1f));
    uint64_t now = SDL_GetTicks();
    if (loud < 0.02f || now < next || !patch_on(P_NATURE))
        return;
    next = now + 55 + (uint64_t)(60 * SDL_randf());
    step_sound(loud, SDL_clamp(dx, -1, 1), snow);
}

/* where the figures of the last frame stood on the map: the drawer finds it out, footprints() reads it a frame later */
static struct { uint32_t id; float x, y; } feet[SPRITES];
static int nfeet;

static void stands_at(const Tag *t, const SharpPic *p, const float r[4])
{
    if ((world.v[2][2] < 0.6f && close_up() <= 0) || nfeet == SPRITES)
        return;
    float z = world.v[0][1], x = (r[0] + r[2]) / 2, y = r[3] - 2 * z;
    if (p && p->bottom) {
        /* the feet, without the shadow beside them */
        int low = -1, sum = 0, n = 0;
        for (int c = 0; c < p->w; c++)
            low = SDL_max(low, p->bottom[c]);
        for (int c = 0; c < p->w; c++)
            if (p->bottom[c] >= 0 && p->bottom[c] >= low - 4)
                sum += c, n++;
        if (!n)
            return;
        float step = (r[2] - r[0]) / (float)p->w;
        x = r[0] + ((float)sum / (float)n + 0.5f) * step, y = r[1] + (float)low * step;
    }
    feet[nfeet].id = t->s.id, feet[nfeet].x = (x - world.v[1][0]) / z, feet[nfeet++].y = (y - world.v[1][1]) / z;
}

/* a figure's way over the ground, step by step: its sound, and in winter its prints */
static void footprint(uint32_t id, float x, float y)
{
    bool winter = world.v[2][2] >= 0.6f;
    uint32_t w = id % WALKERS;
    float dx = x - walkers[w].x, dy = y - walkers[w].y, far = sqrtf(dx * dx + dy * dy * 2);
    bool known = walkers[w].id == id;
    if (known && far < 10)
        return;
    walkers[w].id = id, walkers[w].x = x, walkers[w].y = y;
    int cx, cy;
    /* out of sight for a while: no line of prints to where it is now */
    if (!known || far > 40 || !cell_below(x, y, &cx, &cy))
        return;
    uint32_t at = cell_at(cx, cy), cell = RD(MAP_CELLS) + at * 4;
    bool snowy = winter && snow_on(RB(cell + 1)) >= 1 && RB(cell + 1) != GROUND_SITE && wear[at] <= 90;
    if (!(RB(cell + 3) & 63))
        tread(x, y, snowy);
    if (!winter || snow_on(RB(cell + 1)) < 1 || RB(cell + 1) == GROUND_SITE || RB(cell + 3) & 63 || wear[at] > 90 || stands_here(at))
        return;
    walkers[w].left = !walkers[w].left;
    float side = walkers[w].left ? 3 : -3;
    if (dy < 0)
        dx = -dx, dy = -dy;
    int art = dy < fabsf(dx) * 0.35f ? 0 : dy > fabsf(dx) * 2.4f ? 2 : dx > 0 ? 1 : 3;
    prints[next_print % PRINTS].x = x - dy / far * side, prints[next_print % PRINTS].y = y + dx / far * side * 0.7f;
    prints[next_print % PRINTS].cell = at, prints[next_print % PRINTS].art = ART_PRINT + art;
    prints[next_print++ % PRINTS].born = snow_clock;
}

static void footprints(void)
{
    for (int i = 0; i < nfeet; i++)
        footprint(feet[i].id, feet[i].x, feet[i].y);
    nfeet = 0;
}

/* all in one draw, on the ground and below everything that stands on it */
static void draw_prints(uint32_t passed)
{
    static Mesh mesh;
    snow_clock += passed * (1.0 + 2.0 * world.v[3][1]);
    float winter = ramp(world.v[2][2], 0.6f, 0.95f), z = world.v[0][1] / 2;
    uint32_t map = RD(MAP_CELLS);
    mesh.n = 0;
    for (uint32_t i = 0; i < SDL_min(next_print, PRINTS) && winter > 0; i++) {
        float left = 1 - (float)((snow_clock - prints[i].born) / PRINT_LIFE), x = to_x(prints[i].x), y = to_y(prints[i].y);
        /* a way trodden free of snow, or a building site, takes them along */
        left = SDL_min(left, (float)(110 - wear[prints[i].cell]) / 40);
        if (left <= 0 || RB(map + prints[i].cell * 4 + 1) == GROUND_SITE || x < -20 || y < -20 || x > (float)view_w + 20 || y > (float)view_h + 20 || RB(map + prints[i].cell * 4 + 3) & 63)
            continue;
        const Art *a = &arts[prints[i].art];
        x = floorf((x - world.v[1][0]) / z - 5) * z + world.v[1][0], y = floorf((y - world.v[1][1]) / z - 4) * z + world.v[1][1];
        rect(more(&mesh, 6), x, y, x + (float)a->w * z, y + (float)a->h * z, (float)a->x / ATLAS, (float)a->y / ATLAS_HIGH,
             (float)(a->x + a->w) / ATLAS, (float)(a->y + a->h) / ATLAS_HIGH, bgra(1, 1, 1, winter * SDL_min(left * 2, 1)));
    }
    if (!mesh.n)
        return;
    GpuState st = {.blend = true, .scissor = {0, 0, view_w, view_h}};
    gpu_world_sprite(&(GpuSprite){.kind = SPRITE_ATLAS});
    gpu_draw_tl(target_now, atlas, mesh.v, mesh.n, &st);
    gpu_world_sprite(NULL);
}

/* another game or a saved one: what was kept belongs to the last */
static uint32_t places_map;             /* world_places.h: the map they were sought on */

static void new_game(void)
{
    places_map = 0;
    next_wake = 0, nfights = 0, nhouses = 0, nfeet = 0;
    memset(sailing, 0, sizeof sailing);
    memset(walkers, 0, sizeof walkers);
    next_print = 0;
    memset(homes, 0, sizeof homes);
    memset(fires, 0, sizeof fires);
    memset(flocks, 0, sizeof flocks);
    memset(&ghost, 0, sizeof ghost);
    memset(&high, 0, sizeof high);
    last_second = UINT32_MAX;
    shore_map = 0;
}

/* once in a second of the game */
static void remember(uint32_t tick)
{
    if (tick / 14 == last_second)
        return;
    bool jump = tick / 14 != last_second + 1;
    last_second = tick / 14;
    if (!seen_last && !(seen_last = calloc(65536, sizeof *seen_last)))
        fatal("out of memory for the living map");
    if (jump) {
        /* another game, or a saved one */
        memset(seen_last, 0, 65536 * sizeof *seen_last);
        memset(fires, 0, sizeof fires);
    }
    uint32_t n = shore_n;
    for (uint32_t i = last_second % 8 * n / 8 * n; i < (last_second % 8 + 1) * n / 8 * n; i++) {
        wear[i] = (uint8_t)(wear[i] > 3 ? wear[i] - 3 : 0);
        burnt[i] = (uint8_t)(burnt[i] > 7 ? burnt[i] - 7 : 0);
    }
    static Seen gone[64];
    static uint32_t fighters[2048];
    int ngone = 0, nf = 0;
    memset(homes_of, 0, sizeof homes_of);
    for (uint32_t id = 1; id < 65536; id++) {
        uint32_t o = RD(MAP_OBJECTS + id * 4), vt = o ? RD(o) : 0, cell = 0;
        Seen s = {0};
        if (vt == VT_SETTLER || vt == VT_BUILDING) {
            uint32_t type = RD(o + OBJ_TYPE) & 0xffff;
            cell = RD(o + OBJ_PLACE);
            uint32_t x = cell & 0xffff, y = cell >> 16;
            if (x < n && y < n) {
                s = (Seen){RD(o + 4), cell, RB(o + OBJ_PLAYER) >> 4, vt == VT_BUILDING ? 2 : SOLDIER(type) ? 1 : 0};
                if (vt == VT_BUILDING && HOUSE(type) && (RD(o + OBJ_STATE) & OBJ_FINISHED))
                    homes_of[s.player & 15]++;
                if (vt == VT_SETTLER && in_sight(y * n + x)) {
                    uint8_t *w = &wear[y * n + x];
                    *w = (uint8_t)SDL_min(*w + 13, 255);
                    if (x + 1 < n)
                        w[1] = (uint8_t)SDL_min(w[1] + 5, 255);
                }
                if (s.what == 1 && nf < 2048)
                    fighters[nf++] = cell | (uint32_t)s.player << 12 | (uint32_t)s.player << 28;
            }
        }
        if (seen_last[id].what && seen_last[id].uid != s.uid && ngone < 64)
            gone[ngone++] = seen_last[id];
        seen_last[id] = s;
    }
    find_fights(fighters, nf);
    for (int i = 0; i < ngone; i++) {
        int x = (int)(gone[i].cell & 0xffff), y = (int)(gone[i].cell >> 16), reach = gone[i].what == 2 ? 22 : 12;
        bool fight = false;
        for (int k = 0; k < nf && !fight; k++)
            fight = at_war(fighters[k] >> 28, gone[i].player) && abs((int)(fighters[k] & 0xfff) - x) < reach &&
                    abs((int)(fighters[k] >> 16 & 0xfff) - y) < reach;
        if (!fight)
            continue;
        scorch(x, y, gone[i].what == 2 ? 7 : 3);
        /* only a lost house burns: soldiers fight with swords */
        for (int k = 0; k < (gone[i].what == 2 ? 6 : 0); k++) {
            int f = (int)(fire_n++ % 24);
            fires[f].x = x + (int)(5 * hash1(gone[i].uid + (uint32_t)k, 1)) - 2;
            fires[f].y = y + (int)(5 * hash1(gone[i].uid + (uint32_t)k, 2)) - 2;
            fires[f].tick = tick;
        }
    }
}

static float fires_near;                /* what burns in the picture, 1 for a good fire */

static void burning(uint32_t tick)
{
    fires_near = 0;
    float t = world.v[0][0], z = world.v[0][1];
    for (int i = 0; i < 24; i++) {
        float age = (float)(tick - fires[i].tick) / 14, left = 1 - age / 42;
        if (!fires[i].tick || age < 0 || left <= 0 || !shore_n)
            continue;
        uint32_t at = cell_at(fires[i].x, fires[i].y), c = RD(MAP_CELLS) + at * 4;
        float x, y;
        cell_place(fires[i].x, fires[i].y, c, &x, &y);
        if ((RB(c + 3) & 63) || x < -100 * z || y < -40 * z || x > (float)view_w + 60 * z || y > (float)view_h + 160 * z)
            continue;
        float mx = (x - world.v[1][0]) / z, my = (y - world.v[1][1]) / z;
        fires_near += left / 3;
        /* it catches, stands high, falls together and leaves the beams glowing; rain keeps it low */
        float own = hash1((uint32_t)i, 91), high = SDL_min(age / 2.5f, 1) * ramp(left, 0.12f, 0.5f) * (1 - 0.6f * rain);
        int art = high > 0.55f && own < 0.62f ? ART_BLAZE : ART_FLAME;
        if (high > 0.08f)
            add_thing(art + ((int)(t * 22 + own * FLAMES) % FLAMES), x, y + 3 * z, mx, my, own * 7 - floorf(own * 7) < 0.5f, 1);
        /* it burns between the beams */
        add_thing(ART_CINDERS + i % 2, x, y + 9 * z, mx, my, own < 0.5f, SDL_min(1, left * 5));
        const float top = 12 + (art == ART_BLAZE ? 34 : 12) * high;      /* the smoke begins above the flame, not before it */
        light(x, y - 6 * z, 26 + 30 * high, 1, 0.5f, 0.14f, (0.3f + 0.6f * high) * (1 + 0.12f * sinf(t * 11 + (float)i)));
        for (int k = 0; k < 5 && high > 0.3f; k++) {
            float u = t * 0.6f + (float)k / 5 + own;
            u -= floorf(u);
            add_thing(ART_EMBER + SDL_min(2, (int)(u * 3)), x + (14 * sinf(own * 40 + (float)k * 2 + u * 3) + u * 16) * z, y - (16 + u * 62) * z, mx, my + 1, false, 1 - u);
        }
        for (int k = 0; k < 6; k++) {
            float u = t * 0.16f + (float)k / 6 + (float)i * 0.31f;
            u -= floorf(u);
            int art = ART_PUFF + SDL_min(3, (int)(u * 4));
            add_thing(art, x + (u * 55 + 6 * sinf(u * 7 + (float)k * 2)) * z, y - (top + u * 95) * z, mx, my + 1, k % 2, (1 - u * u) * SDL_min(1, u * 8) * SDL_min(1, left * 3));
        }
    }
}
