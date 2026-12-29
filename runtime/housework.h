/* gpu.c: a house built in the order men would build it. The stones, beams and tiles are the finished picture's own;
 * what holds the roof (rafters, battens) is painted here with the timber of scaffold.h. Where the walls stand and
 * the roofs lie in each picture is told in house_plans.h, so all of it has the picture's own perspective. */
#include "house_plan.h"
#define HOUSE_ITEMS 400

/* by the kind of building and the size of its picture: that tells the peoples apart, too */
static const Plan *plan_of(int type, int w, int h)
{
    static Plan plans[SDL_arraysize(house_plans)];
    for (int i = 0; i < (int)SDL_arraysize(house_plans); i++) {
        Plan *p = &plans[i];
        if (house_plans[i].type != type || house_plans[i].w != w || house_plans[i].h != h)
            continue;
        if (p->read)
            return p;
        p->read = true;
        read_plan(p, house_plans[i].text);
        return p;
    }
    return NULL;
}

/* How far a joint lies from its place, in its own direction: no two stones are of one size. */
static float joint_off(int b, int c) { return 0.62f * (wood_rnd(b, c, 41) - 0.5f); }

/* The stone at a, in lengths of a stone along course c; ends: how far to its left and right end. */
static int stone_at(float a, int c, float ends[2])
{
    a += (float)c * 0.5f;
    int b = (int)floorf(a);
    if (a < (float)b + joint_off(b, c))
        b--;
    else if (a >= (float)(b + 1) + joint_off(b + 1, c))
        b++;
    if (ends)
        ends[0] = a - (float)b - joint_off(b, c), ends[1] = (float)(b + 1) + joint_off(b + 1, c) - a;
    return b;
}

/* The foundation walls, which follow the finished house (G in its plan): two courses of rough stone like the walls of
 * the game's houses, laid one after the other. gone: how many are out of sight again, once the house stands on them. */
static void footing(Wood *w, const Spot *g, int n, float laid, float gone)
{
    enum { COURSE = 5 * FINE_WOOD, COURSES = 2, HIGH = COURSE * COURSES };
    const float f = FINE_WOOD, tall = 1.75f, thick = 8.5f, block = 11.5f;        /* tall: the ground is seen at a slant */
    float from[PLAN_WALLS + 1], x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
    if (n < 3 || laid <= 0 || gone >= 1)
        return;
    bool inward[PLAN_WALLS];
    float turns = 0;
    from[0] = 0;
    for (int k = 0; k < n; k++)
        turns += g[k].x * g[(k + 1) % n].y - g[(k + 1) % n].x * g[k].y;
    for (int k = 0; k < n; k++) {
        const Spot a = g[k], b = g[(k + 1) % n], c = g[(k + n - 1) % n];
        inward[k] = ((a.x - c.x) * (b.y - a.y) - (b.x - a.x) * (a.y - c.y)) * turns < 0;
        from[k + 1] = from[k] + hypotf(b.x - a.x, (b.y - a.y) * tall);
        x0 = SDL_min(x0, a.x), x1 = SDL_max(x1, a.x), y0 = SDL_min(y0, a.y), y1 = SDL_max(y1, a.y);
    }
    const int left = SDL_max(0, (int)((x0 + WOOD_EDGE) * f)), right = SDL_min(w->W, (int)((x1 + WOOD_EDGE) * f) + 1);
    const int top = SDL_max(0, (int)((y0 + WOOD_EDGE) * f) - HIGH - 2), low = SDL_min(w->H, (int)((y1 + WOOD_EDGE) * f) + 1), wide = right - left, high = low - top;
    if (wide <= 0 || high <= 0)
        return;
    /* what stands on each spot of the ground: up to where, on which wall, how far along it and in from its face */
    typedef struct { uint8_t up, courses, edge; float along, in; } Ground;
    Ground *on = calloc((size_t)wide * (size_t)high, sizeof *on);
    if (!on)
        fatal("out of memory for a building site");
#define NUMBER(b, c) ((b) * 2 + (c))
    for (int y = 0; y < high; y++)
        for (int x = 0; x < wide; x++) {
            const float px = ((float)(x + left) + 0.5f) / f - WOOD_EDGE, py = ((float)(y + top) + 0.5f) / f - WOOD_EDGE;
            float best = thick, along = 0;
            int edge = -1;
            for (int k = 0; k < n; k++) {
                const float ax = g[k].x, ay = g[k].y * tall, dx = g[(k + 1) % n].x - ax, dy = g[(k + 1) % n].y * tall - ay, l = SDL_max(dx * dx + dy * dy, 0.01f);
                const float l2 = sqrtf(l), t = ((px - ax) * dx + (py * tall - ay) * dy) / l2, away = fabsf((px - ax) * dy - (py * tall - ay) * dx) / l2;
                /* at a corner that points into the house the walls run on, so that it is square */
                if (t >= (inward[k] ? -thick : 0) && t <= l2 + (inward[(k + 1) % n] ? thick : 0) && away < best)
                    best = away, edge = k, along = from[k] + SDL_clamp(t, 0, l2);
            }
            if (edge < 0 || !in_shape(g, n, px, py))
                continue;
            Ground *q = &on[y * wide + x];
            q->edge = (uint8_t)edge, q->along = along, q->in = best;
            for (int c = 0; c < COURSES; c++) {
                const int b = stone_at(along / block, c, NULL);
                if ((laid < 1 && ((float)c + (float)b * block / from[n]) / COURSES > laid - 0.001f) || wood_rnd(b, c, 11) < gone)
                    break;
                /* the upper edge is as uneven as the stones */
                q->courses++, q->up = (uint8_t)(q->courses * COURSE + (int)(wood_rnd(b, c, 12) * 3.99f) - 2);
            }
        }
    for (int y = 0; y < high; y++)
        for (int x = 0; x < wide; x++)
            for (int h = HIGH + 2; h > 0; h--) {
                if (y + h >= high || on[(y + h) * wide + x].up < h)
                    continue;
                const Ground *q = &on[(y + h) * wide + x];
                const bool flat = h == q->up;
                const int c = flat ? q->courses - 1 : SDL_min((h - 1) / COURSE, q->courses - 1);
                /* round the stone we look at: how far to its joints, in fine pixels */
                float ends[2];
                const float wob = 1.5f * (wood_noise((float)x * 0.21f, (float)(y + h) * 0.21f, 8) - 0.5f);
                const int b = stone_at(q->along / block, c, ends);
                const float a = ends[0] * block * f + wob, e = ends[1] * block * f - wob;
                const float under = flat ? (thick - q->in) * f + wob : (float)(h - c * COURSE) - 0.5f + wob, over = flat ? q->in * f + wob : (float)((c == q->courses - 1 ? q->up : (c + 1) * COURSE) - h) + wob;
                const float side = SDL_min(a, e), level = SDL_min(under, over), corner = side < 3 && level < 3 ? 3 - hypotf(3 - side, 3 - level) : SDL_min(side, level);
                const bool falls = (g[(q->edge + 1) % n].y > g[q->edge].y) == (g[(q->edge + 1) % n].x > g[q->edge].x);
                float l = flat ? 1.22f : falls ? 0.92f : 0.58f, col[3];
                if (corner < 1.0f)
                    l *= 0.20f;             /* the joint */
                else if (corner < 2.4f)     /* the stone's own edge: the light comes from the upper left */
                    l *= over < 2.4f || (falls ? a : e) < 2.4f ? 1.32f : 0.66f;
                /* earth and damp below */
                l *= flat ? 1 : 0.70f + 0.30f * SDL_clamp((float)h / (COURSE * 0.8f), 0, 1);
                rough_stone(col, l, NUMBER(b, c), (float)x, (float)(y + h * 2));
                for (int k = 0; k < 3; k++)
                    col[k] = flat && w->snow > 0.4f && corner > 1 ? 0.86f + 0.04f * (float)k : col[k];
                wood_put(w, x + left, y + top, 40 * f, col);
                break;
            }
#undef NUMBER
    free(on);
}

/* Both sides of a house's scaffold from its plan: false for a house without one. px as in wood_posts. */
static bool wood_sides(const Plan *plan, const uint32_t *px, int page, int w, int h, Side *front, Side *rear)
{
    *front = (Side){.cut = {NAN, NAN}}, *rear = (Side){.rear = true, .cut = {NAN, NAN}};
    if (plan && plan->bare)
        return false;
    if (!plan || plan->feet < 2 || plan->tops < 2) {
        front->n = wood_posts(px, page, w, h, plan ? plan->foot : NULL, plan ? plan->feet : 0, plan ? plan->top : NULL, plan ? plan->tops : 0, front->p, SDL_arraysize(front->p));
        return front->n > 0;
    }
    Spot foot[PLAN_SPOTS], top[PLAN_SPOTS], back[PLAN_WALLS], over[PLAN_WALLS];
    const int n = plan->feet, m = plan->tops, r = plan->backs;
    memcpy(foot, plan->foot, sizeof foot), memcpy(top, plan->top, sizeof top);
#define SLANT(a, b) (((b).y - (a).y) / SDL_max((b).x - (a).x, 1))
    /* it goes round where at both ends a front wall comes towards us and a back wall goes away */
    if (r > 2) {
        const float s[2][2] = {{SLANT(foot[0], foot[1]), SLANT(plan->back[0], plan->back[1])}, {SLANT(foot[n - 2], foot[n - 1]), SLANT(plan->back[r - 2], plan->back[r - 1])}};
        front->round = rear->round = s[0][0] > 0.1f && s[0][1] < -0.05f && s[1][0] < -0.05f && s[1][1] > 0.1f && s[0][0] - s[0][1] > 0.5f && s[1][1] - s[1][0] > 0.5f;
        for (int e = 0; e < 2 && front->round; e++) {
            const float a = s[e][0], b = s[e][1], dx = -2 * WOOD_DEEP / (a - b), dy = WOOD_DEEP + a * dx;
            Spot *f = &foot[e ? n - 1 : 0], *t = &top[e ? m - 1 : 0];
            front->corner[e] = rear->corner[e] = *f, front->cut[e] = rear->cut[e] = dy / dx;
            memcpy(back, plan->back, sizeof back);
            over[e].x = f->x + dx, over[e].y = f->y + dy;     /* the outer corner */
            f->x += dx, f->y += a * dx, t->x += dx, t->y += a * dx;
        }
    }
    front->n = wood_posts(px, page, w, h, foot, n, top, m, front->p, SDL_arraysize(front->p));
    /* at least one floor everywhere, or a pole would stand alone at a low corner */
    for (int i = 0; i < front->n; i++)
        front->p[i].top = SDL_max(front->p[i].top, WOOD_FLOOR + 1);
    if (!front->round)
        return front->n > 0;
    const Spot outer[2] = {over[0], over[1]};
    const float high[2] = {SDL_max(foot[0].y - top[0].y, WOOD_FLOOR + 1), SDL_max(foot[n - 1].y - top[m - 1].y, WOOD_FLOOR + 1)};
    for (int i = 0; i < r; i++)
        back[i].y -= WOOD_DEEP;
    back[0] = outer[0], back[r - 1] = outer[1];
    for (int i = 0; i < r; i++) {
        const float u = (back[i].x - back[0].x) / SDL_max(back[r - 1].x - back[0].x, 1);
        over[i] = (Spot){back[i].x, back[i].y - high[0] - (high[1] - high[0]) * u};
    }
#undef SLANT
    /* its corners may lie below the picture */
    rear->n = wood_posts(NULL, page, w, h + 400, back, r, over, r, rear->p, SDL_arraysize(rear->p));
    return front->n > 0;
}

/* how high the highest pole works */
static float side_high(const Side *s)
{
    float high = 0;
    for (int i = 0; i < s->n; i++)
        high = SDL_max(high, s->p[i].top);
    return high;
}

/* The order of work, from how far the game is with the frame: first the foundation, then all of the scaffold, and only
 * then the frame. */
static float site_footing(float done) { return SDL_clamp(done / 0.14f, 0, 1); }
static float site_scaffold(float done) { return SDL_clamp((done - 0.12f) / 0.36f, 0, 1); }
static float site_frame(float done) { return SDL_clamp((done - 0.5f) / 0.5f, 0, 1); }

/* 0 the walls, else the part's number from 1; a later one lies over an earlier */
static int part_at(const Plan *plan, float x, float y)
{
    for (int i = plan->n; i > 0; i--)
        if (in_shape(plan->part[i - 1].at, plan->part[i - 1].n, x, y)) {
            while (i > 1 && plan->part[i - 1].kind == 'P')
                i--;
            return i;
        }
    return 0;
}

static float off_line(Spot a, Spot b, float x, float y)
{
    float dx = b.x - a.x, dy = b.y - a.y;
    return fabsf((x - a.x) * dy - (y - a.y) * dx) / SDL_max(sqrtf(dx * dx + dy * dy), 0.01f);
}

static float side_of(Spot a, Spot b, float x, float y)
{
    return (x - a.x) * (b.y - a.y) - (y - a.y) * (b.x - a.x);
}

/* how far from side ab to side dc, below 0 before ab and over 1 past dc; one of them may be a single point */
static float between(Spot a, Spot b, Spot c, Spot d, float x, float y)
{
    if (hypotf(b.x - a.x, b.y - a.y) < 3)
        b = (Spot){a.x + c.x - d.x, a.y + c.y - d.y};
    if (hypotf(c.x - d.x, c.y - d.y) < 3)
        c = (Spot){d.x + b.x - a.x, d.y + b.y - a.y};
    float low = off_line(a, b, x, y), high = off_line(d, c, x, y);
    if (side_of(a, b, x, y) * side_of(a, b, d.x, d.y) < 0)
        low = -low;
    if (side_of(d, c, x, y) * side_of(d, c, a.x, a.y) < 0)
        high = -high;
    return low / SDL_max(low + high, 0.01f);
}

/* When a piece's turn comes: the walls in courses along their foot, the roofs row by row from the eaves up. */
static float house_turn(const Plan *plan, int part, float x, float y)
{
    if (!part) {
        float up = SDL_clamp((plan->feet > 1 ? line_at(plan->foot, plan->feet, x) : 400) - y + 20, 0, 420), along = x / 512;
        int course = (int)(up / 9);
        return 0.9f * ((float)course + (course % 2 ? 1 - along : along)) / 50;
    }
    const Part *p = &plan->part[part - 1];
    if ((p->kind == 'R' || p->kind == 'F') && p->n >= 4) {
        const Spot *q = p->at;
        float v = between(q[0], q[1], q[2], q[3], x, y), u = between(q[0], q[3], q[2], q[1], x, y);
        int rows = SDL_max(3, (int)(off_line(q[0], q[1], (q[2].x + q[3].x) / 2, (q[2].y + q[3].y) / 2) / 8));
        return (float)part + 0.95f * (SDL_floorf(SDL_clamp(v, 0, 0.99f) * (float)rows) + SDL_clamp(u, 0, 0.95f)) / (float)rows;
    }
    float low = -1e9f, high = 1e9f;
    for (int i = 0; i < p->n; i++)
        low = SDL_max(low, p->at[i].y), high = SDL_min(high, p->at[i].y);
    return (float)part + 0.95f * SDL_clamp((SDL_floorf((low - y) / 9) * 9 + 8 * x / 512) / SDL_max(low - high + 9, 1), 0, 1);
}

/* the game's own picture of the frame */
typedef struct { const uint32_t *px; int page, w, h; } Frame;

/* The back walls of a house with a flat roof, seen from inside until the roof lies on them: the finished picture has
 * nothing there. From the back of the foot up to the roof; done: how far they are. */
static void back_wall(Wood *w, const Plan *plan, float done, const Frame *frame)
{
    /* its own ground line where the plan draws it: from the left end round the far corner to the right end */
    const int last = plan->insides - 1;
    const Spot own[3] = {plan->inside[0], plan->inside[SDL_max(last, 0)], plan->inside[SDL_max(last - 1, 0)]};
    const Spot *back = last > 1 ? own : plan->back;
    const int backs = last > 1 ? 3 : plan->backs;
    float high = 0;
    for (int i = 0; i < plan->insides; i++)
        high = SDL_max(high, line_at(back, backs, plan->inside[i].x) - plan->inside[i].y);
    for (int i = 0; i < plan->n && !plan->insides; i++)
        for (int k = 0; plan->part[i].kind == 'F' && k < plan->part[i].n; k++)
            high = SDL_max(high, line_at(back, backs, plan->part[i].at[k].x) - plan->part[i].at[k].y);
    high *= done;
    const float f = FINE_WOOD, course = 5, block = 11;
    for (int x = 0; x < w->W; x++) {
        const float px = ((float)x + 0.5f) / f - WOOD_EDGE;
        if (px < back[0].x || px > back[backs - 1].x)
            continue;
        const float foot = line_at(back, backs, px), slope = line_at(back, backs, px + 1) - foot;
        bool under = false;
        for (int y = 0; y < w->H; y++) {
            const float py = ((float)y + 0.5f) / f - WOOD_EDGE, up = foot - py;
            if (plan->insides)
                under = in_shape(plan->inside, plan->insides, px, py);
            for (int i = 0; i < plan->n && !under && !plan->insides; i++)
                under = plan->part[i].kind == 'F' && in_shape(plan->part[i].at, plan->part[i].n, px, py);
            if (up < 0)
                break;
            if (!under || up > high)
                continue;
            /* the timbers of the frame stand before it */
            const int fx = (int)px, fy = (int)py;
            if (frame && !plan->offs && fx >= 0 && fy >= 0 && fx < frame->w && fy < frame->h && frame->px[fy * frame->page + fx] >> 24 > 200)
                continue;
            const int c = (int)(up / course);
            float ends[2], col[3];
            const int b = stone_at(px / block, c, ends);
            const float v = up - (float)c * course, joint = SDL_min(SDL_min(ends[0], ends[1]) * block, SDL_min(v, course - v)) * f;
            rough_stone(col, (slope < 0 ? 0.62f : 0.80f) * (joint < 0.9f ? 0.35f : v > course - 1 ? 1.2f : 1), b * 64 + c, (float)x, (float)y);
            wood_put(w, x, y, 0, col);
        }
    }
}

/* The roofs' timber, all of it before the first tile: posts and the ridge they carry, rafters, battens. When each comes
 * (at), or all that is up at now, the last one still on its way. */
static int house_timber(Wood *w, const Plan *plan, const Frame *frame, const float *turn, float now, const float wood[3], float *at)
{
    int n = 0;
    if (plan->inner && plan->backs > 1) {
        enum { COURSES = 24 };      /* as high as the front walls are */
        float front = 0, done = 0;
        for (int i = 0; i < plan->tops && plan->feet > 1; i++)
            front = SDL_max(front, line_at(plan->foot, plan->feet, plan->top[i].x) - plan->top[i].y);
        for (int c = 0; c < COURSES; c++, n++)
            if (at)
                at[n] = 0.9f * (front * (float)c / COURSES + 20) / 9 / 50;
            else if (now > turn[n])
                done = ((float)c + SDL_min(now - turn[n], 1)) / COURSES;
        if (!at)
            back_wall(w, plan, done, frame);
    }
    for (int i = 0; plan->posts && i < plan->feet; i++, n++) {
        if (at) {
            at[n] = 0.890f + 0.009f * (float)i / (float)plan->feet;
            continue;
        }
        Spot foot = plan->foot[i];
        foot.x += !i ? 4 : i == plan->feet - 1 ? -4 : 0;      /* within the walls to come */
        float up = foot.y;
        bool below = false;
        while (up > foot.y - 60 && !below) {
            up--;
            for (int k = 0; k < plan->n && !below; k++)
                below = plan->part[k].kind == 'R' && in_shape(plan->part[k].at, plan->part[k].n, foot.x, up + 3);
        }
        const float come = SDL_clamp(now - turn[n], 0, 1);
        if (below && come > 0)
            timber(w, foot.x, foot.y - 2, 4, foot.x, foot.y - 2 + (up - foot.y) * come, 4, 1.8f, wood, (uint32_t)i * 17);
    }
    for (int step = 0; step < 3; step++)
        for (int i = 0; i < plan->n; i++) {
            const Part *p = &plan->part[i];
            const Spot *q = p->at;
            const float ridge = hypotf(q[2].x - q[3].x, q[2].y - q[3].y);
            if ((p->kind != 'R' && (p->kind != 'F' || step != 1 || !plan->joists)) || p->n < 4 || (!step && ridge < 12))
                continue;
            /* a dormer rests on the roof it stands in and needs no posts */
            bool dormer = false;
            for (int j = 0; j < plan->n; j++)
                dormer |= j != i && plan->part[j].kind == 'R' && in_shape(plan->part[j].at, plan->part[j].n, q[0].x, q[0].y) && in_shape(plan->part[j].at, plan->part[j].n, q[1].x, q[1].y);
            if (!step && dormer)
                continue;
            float wide = SDL_max(hypotf(q[1].x - q[0].x, q[1].y - q[0].y), ridge);
            float high = SDL_max(hypotf(q[3].x - q[0].x, q[3].y - q[0].y), hypotf(q[2].x - q[1].x, q[2].y - q[1].y));
            int many = step ? SDL_clamp((int)((step == 2 ? high : wide) / 15 + 0.5f), 2, 12) : 4;
            for (int k = 0; k <= many && n < HOUSE_ITEMS; k++, n++) {
                if (at) {
                    static const float from[3] = {0.900f, 0.912f, 0.950f}, takes[3] = {0.011f, 0.037f, 0.039f};
                    at[n] = from[step] + takes[step] * ((float)i + (float)k / (float)(many + 1)) / (float)plan->n;
                    /* the eave before the rafters; where nothing is under the ridge it lies on the first of them */
                    if (p->kind == 'R' && step == 2 && !k)
                        at[n] = 0.911f;
                    else if (plan->offs && p->kind == 'R' && (!step || (step == 2 && k == many)))
                        at[n] = from[1] + takes[1] * ((float)i + 0.3f) / (float)plan->n;
                    continue;
                }
                float come = SDL_clamp(now - turn[n], 0, 1), u = 0.03f + 0.94f * (float)k / (float)many, deep = 6, r = 1.4f;
                /* where the frame's own roof was taken away nothing is under the ridge */
                if (come <= 0 || (k < 4 && !step && plan->offs))
                    continue;
                Spot from, to;
                if (step) {
                    Spot a = q[0], b = step == 2 ? q[3] : q[1], c = step == 2 ? q[1] : q[3], d = q[2];
                    from = (Spot){a.x + (b.x - a.x) * u, a.y + (b.y - a.y) * u}, to = (Spot){c.x + (d.x - c.x) * u, c.y + (d.y - c.y) * u};
                    r = step == 2 ? (!k ? 1.5f : 0.9f) : k == 0 || k == many ? 1.7f : 1.4f, deep = step == 2 ? 8 : 6;
                } else if (k < 4) {
                    /* under the ridge's end, on a tie beam from the eave back into the picture */
                    int e = k & 1;
                    to = q[3 - e], from = (Spot){to.x, q[e].y - fabsf(to.x - q[e].x) * 0.5f};
                    if (from.y - to.y < 5)
                        continue;
                    r = 1.9f, deep = 3;
                    if (k < 2)
                        to = from, from = q[e], r = 1.6f;
                } else {
                    /* a little below the ridge, or it would show beyond the finished roof */
                    from = (Spot){q[3].x + (q[0].x - q[3].x) * 0.04f, q[3].y + (q[0].y - q[3].y) * 0.04f};
                    to = (Spot){q[2].x + (q[1].x - q[2].x) * 0.04f, q[2].y + (q[1].y - q[2].y) * 0.04f};
                    r = 2.0f, deep = 5;
                }
                to.x = from.x + (to.x - from.x) * come, to.y = from.y + (to.y - from.y) * come;
                timber(w, from.x, from.y, deep, to.x, to.y, deep, r, wood, (uint32_t)n * 13);
            }
        }
    return n;
}

/* the colour of the timber in the game's own picture of the frame */
static void frame_wood(const uint32_t *px, int page, int w, int h, float out[3])
{
    float sum[4] = {0};
    for (int y = 0; px && y < h; y++)
        for (int x = 0; x < w; x++) {
            uint32_t c = px[y * page + x];
            float r = (float)(c & 255), g = (float)(c >> 8 & 255), b = (float)(c >> 16 & 255);
            if (c >> 24 > 200 && r > 90 && r > b * 1.35f && g < r && g > r * 0.35f)
                sum[0] += r, sum[1] += g, sum[2] += b, sum[3]++;
        }
    for (int i = 0; i < 3; i++)
        out[i] = sum[3] < 60 ? OAK[i] : 0.5f * OAK[i] + 0.5f * SDL_min(sum[i] / sum[0] * 0.72f, 1);
}

static int by_turn(const void *a, const void *b)
{
    float x = ((const float *)a)[0], y = ((const float *)b)[0];
    return x < y ? -1 : x > y;
}

/* Strips between the roofs' outlines and the sky are no walls: what does not reach down to where walls stand
 * belongs to the roof beside it, or it would hang in the air. */
static void no_loose_walls(const Plan *plan, uint8_t *part, const uint32_t *px, int page, int w, int h)
{
    int *queue = malloc((size_t)w * (size_t)h * sizeof *queue);
    uint8_t *had = calloc((size_t)w * (size_t)h, 1);
    if (!queue || !had)
        fatal("out of memory for a building site");
#define WALL(i) (!part[i] && px[(i) / w * page + (i) % w] >> 24 > 200)
    for (int i = 0; i < w * h; i++) {
        int n = 0, beside = 0;
        bool stands = false;
        if (had[i] || !WALL(i))
            continue;
        had[i] = 1, queue[n++] = i;
        for (int k = 0; k < n; k++) {
            const int j = queue[k], side[4] = {j % w ? j - 1 : -1, j % w < w - 1 ? j + 1 : -1, j - w, j + w < w * h ? j + w : -1};
            stands |= plan->feet > 1 ? (float)(j / w) > line_at(plan->foot, plan->feet, (float)(j % w)) - 30 : j / w > h * 2 / 3;
            for (int m = 0; m < 4; m++)
                if (side[m] >= 0 && part[side[m]])
                    beside = SDL_max(beside, part[side[m]]);
                else if (side[m] >= 0 && !had[side[m]] && WALL(side[m]))
                    had[side[m]] = 1, queue[n++] = side[m];
        }
        for (int k = 0; !stands && n < 900 && beside && k < n; k++)
            part[queue[k]] = (uint8_t)beside;
    }
#undef WALL
    free(queue), free(had);
}

/* What hangs in the air now goes as well. */
static void no_loose_ends(const Plan *plan, uint32_t *px, int w, int h)
{
    int *queue = malloc((size_t)(w * h) * sizeof *queue);
    uint8_t *had = calloc((size_t)(w * h), 1);
    if (!queue || !had)
        fatal("out of memory for a building site");
    for (int i = 0; i < w * h; i++) {
        int n = 0;
        bool stands = false;
        if (had[i] || px[i] >> 24 <= 200)
            continue;
        had[i] = 1, queue[n++] = i;
        for (int k = 0; k < n; k++) {
            const int x = queue[k] % w, y = queue[k] / w;
            stands |= plan->feet > 1 ? (float)y > line_at(plan->foot, plan->feet, (float)x) - 30 : y > h * 2 / 3;
            for (int v = SDL_max(y - 1, 0); v <= SDL_min(y + 1, h - 1); v++)
                for (int u = SDL_max(x - 1, 0); u <= SDL_min(x + 1, w - 1); u++)
                    if (!had[v * w + u] && px[v * w + u] >> 24 > 200)
                        had[v * w + u] = 1, queue[n++] = v * w + u;
        }
        for (int k = 0; k < n && !stands; k++)
            px[queue[k]] = 0;
    }
    free(queue), free(had);
}

/* The game's picture of the frame without the thatch and tiles that lie on it before their time. */
static uint32_t *bare_frame(const Plan *plan, const uint32_t *px, int page, int w, int h)
{
    uint32_t *out = malloc((size_t)(w * h) * sizeof *out);
    int8_t *cover = calloc((size_t)(w * h), 1);
    if (!out || !cover)
        fatal("out of memory for a building site");
    for (int i = 0; i < w * h; i++)
        out[i] = px[i / w * page + i % w];
    for (int k = 0; k < plan->offs; k++) {
        const Part *o = &plan->off[k];
        /* 1 thatch or tiles, -1 timber, 0 too dark to tell or neither */
        for (int i = 0; i < w * h; i++) {
            const float r = (float)(out[i] & 255), g = (float)(out[i] >> 8 & 255), b = (float)(out[i] >> 16 & 255);
            const bool timber = o->kind == 'Y' ? r < 60 || g < 0.62f * r || b > 0.62f * r : g > (o->kind == 'Z' ? 0.56f : 0.45f) * r && b < (o->kind == 'Z' ? 0.55f : 0.46f) * r;
            cover[i] = out[i] >> 24 <= 200 || SDL_max(r, SDL_max(g, b)) < 28 ? 0 : timber ? -1 : 1;
        }
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                const float fx = (float)x + 0.5f, fy = (float)y + 0.5f;
                int most = 0;
                bool in = o->n > 2 && in_shape(o->at, o->n, fx, fy);
                for (int i = 0; i < plan->n * 5 && o->n < 3 && !in; i++) {
                    /* a little beyond its edge, too */
                    static const int by[5][2] = {{0, 0}, {5, 0}, {-5, 0}, {0, 5}, {0, -5}};
                    const Part *p = &plan->part[i / 5];
                    in = p->kind != 'W' && (o->kind != 'X' || p->kind == 'R') && in_shape(p->at, p->n, fx + (float)by[i % 5][0], fy + (float)by[i % 5][1]);
                }
                for (int v = SDL_max(y - 2, 0); in && v <= SDL_min(y + 2, h - 1); v++)
                    for (int u = SDL_max(x - 2, 0); u <= SDL_min(x + 2, w - 1); u++)
                        most += cover[v * w + u];
                if (in && (o->kind == 'X' || most > 0))
                    out[y * w + x] = 0;
            }
    }
    free(cover);
    no_loose_ends(plan, out, w, h);
    return out;
}

/* Grows from seeds over the picture, smooth places first, so the borders end up in the dark joints. */
static int cut_pieces(const uint32_t *px, int page, int w, int h, const Plan *plan, bool frame, uint32_t *out, float *timber_turn)
{
    const Plan *stands = frame && plan && plan->feet > 1 ? plan : NULL;
    uint32_t *bare = frame && plan && plan->offs ? bare_frame(plan, px, page, w, h) : NULL;
    if (bare)
        px = bare, page = w;
    plan = frame ? NULL : plan;
    enum { ACROSS = 11, DOWN = 8, STEPS = 64 };
    int all = w * h, many = 0, *mark = malloc((size_t)all * sizeof *mark), *next = malloc((size_t)all * sizeof *next);
    uint8_t *rough = malloc((size_t)all), *part = calloc((size_t)all + 1, 1);
    float (*sum)[4] = calloc((size_t)all + 1, sizeof *sum);
    int first[STEPS], last[STEPS];
    if (!mark || !next || !rough || !part || !sum)
        fatal("out of memory for a building site");
#define SOLID(i) (px[(i) / w * page + (i) % w] >> 24 > 200)
#define PART(i) part[i]
#define GREEN(i) ((float)(px[(i) / w * page + (i) % w] >> 8 & 255))
    for (int i = 0; i < all; i++) {
        int x = i % w, y = i / w;
        mark[i] = -1, rough[i] = STEPS - 1;
        if (!SOLID(i))
            continue;
        if (plan)
            part[i] = (uint8_t)part_at(plan, (float)x + 0.5f, (float)y + 0.5f);
        float gx = x > 0 && x < w - 1 && SOLID(i - 1) && SOLID(i + 1) ? GREEN(i + 1) - GREEN(i - 1) : 40;
        float gy = y > 0 && y < h - 1 && SOLID(i - w) && SOLID(i + w) ? GREEN(i + w) - GREEN(i - w) : 40;
        rough[i] = (uint8_t)SDL_min(STEPS - 1, (int)((fabsf(gx) + fabsf(gy)) * 0.22f + SDL_max(0, 60 - GREEN(i)) * 0.5f));
    }
    if (plan)
        no_loose_walls(plan, part, px, page, w, h);
    for (int s = 0; s < STEPS; s++)
        first[s] = last[s] = -1;
#define PUT(i, s) do { int q_ = (s); next[i] = -1; if (first[q_] < 0) first[q_] = i; else next[last[q_]] = i; last[q_] = i; } while (0)
    for (int cy = 0; cy * DOWN < h; cy++)
        for (int cx = 0; cx * ACROSS < w; cx++) {
            int best = -1, shift = cy % 2 * ACROSS / 2;
            for (int y = cy * DOWN; y < SDL_min(h, (cy + 1) * DOWN); y++)
                for (int x = SDL_max(0, cx * ACROSS - shift); x < SDL_min(w, (cx + 1) * ACROSS - shift); x++)
                    if (SOLID(y * w + x) && (best < 0 || rough[y * w + x] < rough[best]))
                        best = y * w + x;
            if (best >= 0) {
                mark[best] = many++;
                PUT(best, rough[best]);
            }
        }
    for (int s = 0; s < STEPS;) {
        int i = first[s];
        if (i < 0) {
            s++;
            continue;
        }
        first[s] = next[i];
        const int side[4] = {i % w ? i - 1 : -1, i % w < w - 1 ? i + 1 : -1, i - w, i + w < all ? i + w : -1};
        for (int k = 0; k < 4; k++)
            if (side[k] >= 0 && mark[side[k]] < 0 && SOLID(side[k]) && PART(side[k]) == PART(i)) {
                mark[side[k]] = mark[i];
                PUT(side[k], SDL_max(s, rough[side[k]]));
            }
    }
#undef PUT
    /* what the borders of the parts cut off is a piece of its own, or a crumb of the one beside it */
    for (int i = 0; plan && i < all; i++) {
        if (mark[i] >= 0 || !SOLID(i))
            continue;
        int n = 0, beside = -1, head = i, tail = i;
        mark[i] = many, next[i] = -1;
        for (int j = i; j >= 0; j = next[j]) {
            const int side[4] = {j % w ? j - 1 : -1, j % w < w - 1 ? j + 1 : -1, j - w, j + w < all ? j + w : -1};
            n++;
            for (int k = 0; k < 4; k++) {
                if (side[k] < 0 || !SOLID(side[k]))
                    continue;
                if (mark[side[k]] < 0 && PART(side[k]) == PART(i))
                    mark[side[k]] = many, next[side[k]] = -1, next[tail] = side[k], tail = side[k];
                else if (mark[side[k]] >= 0 && mark[side[k]] != many)
                    beside = mark[side[k]];
            }
        }
        if (n < 10 && beside >= 0)
            for (int j = head; j >= 0; j = next[j])
                mark[j] = beside;
        else
            many++;
    }
    for (int i = 0; i < all; i++)
        if (mark[i] >= 0)
            sum[mark[i]][0] = (float)PART(i), sum[mark[i]][1] += (float)(i % w), sum[mark[i]][2] += (float)(i / w), sum[mark[i]][3]++;
    /* in courses from the ground up, each from one end to the other, not quite in line */
    float (*turn)[2] = malloc((size_t)(many + HOUSE_ITEMS + 1) * sizeof *turn);
    int *rank = malloc((size_t)(many + HOUSE_ITEMS + 1) * sizeof *rank);
    if (!turn || !rank)
        fatal("out of memory for a building site");
    for (int k = 0; k < many; k++) {
        float up = (stands ? line_at(stands->foot, stands->feet, sum[k][1] / sum[k][3]) : (float)h) - sum[k][2] / sum[k][3], along = sum[k][1] / sum[k][3] / (float)w;
        uint32_t z = (uint32_t)k * 2654435761u;
        turn[k][0] = up + 16 * ((int)(up / 16) % 2 ? 1 - along : along) + (float)(z >> 24) / 255 * 7, turn[k][1] = (float)k;
        if (plan)
            turn[k][0] = house_turn(plan, (int)sum[k][0], sum[k][1] / sum[k][3], sum[k][2] / sum[k][3]);
    }
    int stones = many;
    if (plan) {
        float at[HOUSE_ITEMS];
        for (int k = 0, n = house_timber(NULL, plan, NULL, NULL, 0, OAK, at); k < n; k++)
            turn[many][0] = at[k], turn[many][1] = (float)many, many++;
    }
    SDL_qsort(turn, (size_t)many, sizeof *turn, by_turn);
    for (int k = 0; k < many; k++)
        rank[(int)turn[k][1]] = k;
    for (int k = stones; k < many; k++)
        timber_turn[k - stones] = (float)rank[k];
    for (int i = 0; i < all; i++)
        out[i] = mark[i] < 0 ? 0 : 0xff000000u | (uint32_t)rank[mark[i]];
#undef SOLID
#undef PART
#undef GREEN
    free(bare), free(mark), free(next), free(rough), free(part), free(sum), free(turn), free(rank);
    return many;
}
