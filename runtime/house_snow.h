/* sharp.c, on its thread: the snow on a house whose roofs are known (house_plan.h). A flat roof carries one thick
 * cover. From a slope it slides: slabs with an edge along the eaves, tiles between them, more of it towards the
 * ridge. The shader lets it grow in patches (world.metal, roof_white). */

#define QUAY(t) (((t) >= 48 && (t) <= 63) || ((t) >= 76 && (t) <= 79))      /* ports and shipyards */
#define COVERED 128
enum { BARE_WALL, TOP_PART, PAVED, ROOF };         /* ROOF + the number of its slope */

/* The plan of the house in this picture and where the house begins in it: a worker who steps out makes the picture
 * larger to any side. The one whose roofs are all filled and that leaves the least over. */
static bool plan_for(const Pic *p, Plan *best, int *ox, int *oy)
{
    int w = p->pub.w, h = p->pub.h, top[1024], line[1024];
    const uint32_t *px = p->back ? p->back : p->px;         /* a mill's sails would change its outline */
    float most = 0.45f;
    if (w > 1024)
        return false;
    for (int x = 0; x < w; x++)
        for (top[x] = 0; top[x] < h && !opaque(px[top[x] * w + x]);)
            top[x]++;
    for (int i = 0; i < (int)SDL_arraysize(house_plans); i++) {
        int pw = house_plans[i].w, ph = house_plans[i].h, dx = w - pw, dy = h - ph, x0 = 0, y0 = 0, in = 0, full = 0;
        if (house_plans[i].type != p->species || dx < 0 || dy < 0 || dx > 60 || dy > 60)
            continue;
        Plan plan = {0};
        read_plan(&plan, house_plans[i].text);
        for (int x = 0; x < pw; x += 4) {
            bool on = false;
            for (line[x] = 0; line[x] < ph && !on; line[x] += !on)
                for (int j = 0; j < plan.n && !on; j++)
                    on = in_shape(plan.part[j].at, plan.part[j].n, (float)x + 0.5f, (float)line[x] + 0.5f);
        }
        /* a worker outside or a flag makes the picture larger on any side: the outline from above tells where the
         * house lies in it, and that it is not another people's */
        float off = 20;
        for (int ty = 0; ty <= dy; ty++)
            for (int tx = 0; tx <= dx; tx++) {
                int sum = 0, n = 0;
                for (int x = 0; x < pw; x += 4)
                    if (line[x] < ph && top[x + tx] < h)
                        sum += SDL_min(abs(top[x + tx] - line[x] - ty), 20), n++;
                if (n && (float)sum / (float)n < off)
                    off = (float)sum / (float)n, x0 = tx, y0 = ty;
            }
        for (int y = 0; y < ph; y += 3)
            for (int x = 0; x < pw; x += 3)
                for (int j = 0; j < plan.n; j++)
                    if (in_shape(plan.part[j].at, plan.part[j].n, (float)x + 0.5f, (float)y + 0.5f)) {
                        in++, full += opaque(px[(y + y0) * w + x + x0]);
                        break;
                    }
        float fits = (in ? (float)full / (float)in : 1) - 0.002f * (float)(dx + dy) - (plan.n ? 0.03f * off : 0.3f);     /* one without roofs says little */
        if (fits > most || (!dx && !dy && most < 1.5f))
            most = dx || dy ? fits : 2, *best = plan, *ox = x0, *oy = y0;
    }
    return most > 0.45f;
}

/* what is what in the picture, for each of its own pixels */
/* in one of the outlines P after part j, which go round the tiles themselves */
static bool in_tiles(const Plan *plan, int j, float x, float y)
{
    while (j < plan->n && plan->part[j].kind != 'P')
        j++;
    for (; j < plan->n && plan->part[j].kind == 'P'; j++)
        if (in_shape(plan->part[j].at, plan->part[j].n, x, y))
            return true;
    return false;
}

static uint8_t *house_parts(const Pic *p, const Plan *plan, int ox, int oy)
{
    int w = p->pub.w, h = p->pub.h;
    bool paved = p->species == 33 || p->species == 34;      /* a market or store is a square, not a roof */
    bool quay = QUAY(p->species);
    uint8_t *what = calloc((size_t)w, (size_t)h);
    if (!what)
        fatal("out of memory for a picture");
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            if (!opaque(p->px[y * w + x]))
                continue;
            uint8_t k = paved ? PAVED : BARE_WALL;
            if (quay && plan->feet > 1) {
                /* beside the tower and before its foot */
                float fx = (float)(x - ox), foot = -1;
                for (int j = 1; j < plan->feet; j++)
                    if (fx >= plan->foot[j - 1].x && fx <= plan->foot[j].x)
                        foot = plan->foot[j - 1].y + (plan->foot[j].y - plan->foot[j - 1].y) * (fx - plan->foot[j - 1].x) / fmaxf(plan->foot[j].x - plan->foot[j - 1].x, 1);
                float side = fx < plan->foot[0].x ? plan->foot[0].y : plan->foot[plan->feet - 1].y;
                bool far = fx < plan->foot[0].x - 10 || fx > plan->foot[plan->feet - 1].x + 10;
                if (far || (float)(y - oy) > (foot < 0 ? side - 34 : foot + 3))
                    k = PAVED;
            }
            if (plan->yards && in_shape(plan->yard, plan->yards, (float)(x - ox) + 0.5f, (float)(y - oy) + 0.5f))
                k = PAVED;
            what[y * w + x] = k;
        }
    for (int j = 0; j < plan->n; j++)
        for (int pass = 0, all = 0, deck = 0, tiled = 0; pass < 2; pass++)
            for (int i = 0; i < w * h; i++)
                if (opaque(p->px[i]) && in_shape(plan->part[j].at, plan->part[j].n, (float)(i % w - ox) + 0.5f, (float)(i / w - oy) + 0.5f)) {
                    bool tile = plan->part[j].kind != 'R' && plan->part[j].kind != 'F' ? true : in_tiles(plan, j, (float)(i % w - ox) + 0.5f, (float)(i / w - oy) + 0.5f);
                    all += !pass, deck += !pass && what[i] == PAVED, tiled += !pass && tile;
                    /* a roof drawn with straight edges takes in some of the wall below its tiles */
                    if (pass && !tile && tiled * 5 > all * 4)
                        continue;
                    /* the planks of a landing stage are floor */
                    if (pass && !(quay && deck * 3 > all * 2))
                        what[i] = plan->part[j].kind == 'W' ? TOP_PART : (uint8_t)(ROOF + j);
                }
    return what;
}

/* Flat, not a slope: both edges from its near corner run along the ground's own lines. What P adds goes with it. */
static bool lies_flat(const Plan *plan, int j)
{
    while (j > 0 && plan->part[j].kind == 'P')
        j--;
    const Part *q = &plan->part[j];
    if (q->kind != 'F' || q->n < 4)
        return false;
    float a = (q->at[1].y - q->at[0].y) / fmaxf(fabsf(q->at[1].x - q->at[0].x), 1);
    float b = (q->at[2].y - q->at[1].y) / fmaxf(fabsf(q->at[2].x - q->at[1].x), 1);
    return a * b < 0 && fabsf(a) > 0.35f && fabsf(a) < 0.85f && fabsf(b) > 0.35f && fabsf(b) < 0.85f;
}

/* How thick it lies on a slope, over 0.5 for a cover: from the rows of roof below and above each pixel, so that all
 * slabs end along the eaves, whichever way the roof looks. rough: thatch and turf hold more of it. */
static float *slope_snow(const uint8_t *on, const float *fine, const int *below, int W, int H, int ox, bool rough)
{
    float *t = malloc((size_t)W * H * sizeof *t);
    int *above = calloc((size_t)W, sizeof *above);
    if (!t || !above)
        fatal("out of memory for a picture");
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            int i = y * W + x, gx = x - ox;
            above[x] = on[i] ? above[x] + 1 : 0;
            t[i] = 0;
            if (!on[i])
                continue;
            float v = (float)below[i], len = v + (float)above[x], u = v / len;
            /* down there it went off, in every strip to another height; short roofs lose less */
            float slid = (0.72f * cloud(gx, 500, 46, 51) + 0.28f * cloud(gx, below[i] + 900, 17, 54) - 0.34f) * 1.6f * SDL_min(len / 90, 1);
            float slab = cloud(gx, below[i] * 2 + 700, 34, 52), torn = cloud(gx, below[i] * 2 + 300, 11, 53);
            float thick = (rough ? 0.77f : 0.69f) + 1.00f * (slab - 0.5f) + 0.38f * (torn - 0.5f) + 0.26f * (u - 0.45f);
            if (u < slid)
                thick -= (rough ? 0.40f : 0.50f) * SDL_min((slid - u) * 5, 1);
            if (above[x] < 7)
                thick += 0.07f * (float)(7 - above[x]);     /* what lies on the ridge stays */
            t[i] = thick + SDL_clamp(fine[i] * 0.55f, -0.10f, 0.05f);     /* joints and shaded rows come through first */
        }
    free(above);
    return t;
}

/* The outline of a chimney in the plan takes in some of the tiles around it: what has the roof's colour there is roof. */
static void tiles_round(const Pic *p, uint8_t *what)
{
    int w = p->pub.w, h = p->pub.h, any = ROOF;
    float sum[256][4] = {0};
    for (int i = 0; i < w * h; i++) {
        float c[3];
        unpack(p->px[i], c);
        for (int j = 0; j < 3 && what[i] >= ROOF; j++)
            sum[what[i]][j] += c[j];
    }
    for (int y = 1; y + 1 < h; y++)
        for (int x = 1; x + 1 < w; x++) {
            int i = y * w + x, alike = 0;
            if (what[i] != TOP_PART)
                continue;
            /* the nearest roof to the left and right */
            int a = x, b = x;
            while (a > 0 && x - a < 40 && what[y * w + a] == TOP_PART)
                a--;
            while (b < w - 1 && b - x < 40 && what[y * w + b] == TOP_PART)
                b++;
            a = what[y * w + a], b = what[y * w + b], any = a >= ROOF ? a : b;
            if (any < ROOF)
                continue;
            const float *s = sum[any];
            float all = fmaxf(s[0] + s[1] + s[2], 1);
            for (int j = i - w; j <= i + w; j += w)
                for (int m = j - 1; m <= j + 1; m++) {
                    float c[3], t;
                    unpack(p->px[m], c);
                    t = fmaxf(c[0] + c[1] + c[2], 0.02f);
                    alike += t < 0.25f || fabsf(c[0] / t - s[0] / all) + fabsf(c[2] / t - s[2] / all) < 0.13f;
                }
            if (alike >= 6)
                what[i] = (uint8_t)(any | COVERED);
        }
    for (int i = 0; i < w * h; i++)
        what[i] &= (uint8_t)~COVERED;
}

/* A yard in the middle of a flat roof is open to the sky: its grey stones among the yellow tiles are no roof. */
static void open_yards(const Pic *p, const Plan *plan, uint8_t *what)
{
    const int w = p->pub.w, h = p->pub.h;
    float *in = malloc((size_t)w * h * sizeof *in), *grey = malloc((size_t)w * h * sizeof *grey);
    if (!in || !grey)
        fatal("out of memory for a picture");
    for (int j = 0; j < plan->n; j++) {
        if (!lies_flat(plan, j))
            continue;
        float mean = 0, n = 0, tiles = 0, m = 0;
        for (int i = 0; i < w * h; i++) {
            float c[3];
            unpack(p->px[i], c);
            in[i] = what[i] == ROOF + j, grey[i] = (c[0] - c[2]) / (c[0] + c[1] + c[2] + 0.05f);
            mean += in[i] * grey[i], n += in[i];
        }
        for (int i = 0; i < w * h; i++)
            if (in[i] > 0 && grey[i] * n > mean)
                tiles += grey[i], m++;
        tiles /= fmaxf(m, 1);
        if (tiles < 0.12f)
            continue;
        for (int i = 0; i < w * h; i++)
            grey[i] = in[i] > 0 && grey[i] < 0.5f * tiles;
        blur(in, w, h, 1, 2.5f, false);
        blur(grey, w, h, 1, 2.5f, false);
        for (int i = 0; i < w * h; i++)
            if (what[i] == ROOF + j && in[i] > 0.97f && grey[i] > 0.5f)
                what[i] = TOP_PART;
    }
    free(in), free(grey);
}

/* NULL without a plan; else what is what, with COVERED where nothing shines through */
static uint8_t *house_snow(Pic *p)
{
    int w = p->pub.w, W = w * 2, H = p->pub.h * 2, ox = 0, oy = 0;
    Plan plan = {0};
    if (!plan_for(p, &plan, &ox, &oy))
        return NULL;
    p->pub.ax = p->ax = ox, p->pub.ay = p->ay = oy;
    uint8_t *what = house_parts(p, &plan, ox, oy), *ledge = malloc((size_t)W * H);
    tiles_round(p, what);
    if (plan.joists || plan.inner)
        open_yards(p, &plan, what);
    float *l = malloc((size_t)W * H * sizeof *l), *flat = malloc((size_t)W * H * sizeof *flat);
    /* the broad ones in the game's own pixels: a fourth of the work */
    float *low = calloc((size_t)w * p->pub.h, sizeof *low), *in = calloc((size_t)w * p->pub.h, sizeof *in), *all = calloc((size_t)w * p->pub.h, sizeof *all);
    int *left = malloc((size_t)W * H * sizeof *left);       /* rows of roof still below, this one too */
    if (!ledge || !l || !low || !in || !flat || !all || !left)
        fatal("out of memory for a picture");
    float sum = 0, n = 0;
#define WHAT(x, y) what[(y) / 2 * w + (x) / 2]
#define SNOWY(k) ((k) >= PAVED)
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            int i = y * W + x, at = y / 2 * w + x / 2;
            float c[3];
            unpack(p->hd[i], c);
            bool on = opaque(p->hd[i]) && SNOWY(WHAT(x, y));
            l[i] = lum(c), low[at] += on ? l[i] / 4 : 0, in[at] += on ? 0.25f : 0;
            flat[i] = opaque(p->hd[i]) ? l[i] : 0.15f, all[at] += flat[i] / 4;
            sum += on ? l[i] : 0, n += on;
        }
    blur(low, w, p->pub.h, 1, 2.5f, false);
    blur(in, w, p->pub.h, 1, 2.5f, false);
    blur(flat, W, H, 1, 1.6f, false);
    blur(all, w, p->pub.h, 1, 4.5f, false);
    sum = n ? fmaxf(sum / n, 0.05f) : 0.3f;
    for (int y = H - 1; y >= 0; y--)
        for (int x = 0; x < W; x++) {
            int i = y * W + x;
            left[i] = opaque(p->hd[i]) && SNOWY(WHAT(x, y)) ? (y + 1 < H ? left[i + W] : 0) + 1 : 0;
        }
    bool level[PLAN_PARTS] = {0};
    for (int j = 0; j < plan.n; j++)
        level[j] = (plan.joists || plan.inner) && lies_flat(&plan, j);
    uint8_t *slope = calloc((size_t)W, (size_t)H), *lying = calloc((size_t)W, (size_t)H);
    float *fine = malloc((size_t)W * H * sizeof *fine), tone[3] = {0};
    if (!slope || !lying || !fine)
        fatal("out of memory for a picture");
    for (int i = 0; i < W * H; i++) {
        int at = i / W / 2 * w + i % W / 2;
        slope[i] = left[i] && what[at] >= ROOF && !level[what[at] - ROOF];
        fine[i] = l[i] - low[at] / fmaxf(in[at], 0.02f);
        if (slope[i]) {
            float c[3];
            unpack(p->hd[i], c);
            for (int j = 0; j < 3; j++)
                tone[j] += c[j];
        }
    }
    bool rough = tone[1] > tone[0] * 0.74f && tone[2] < tone[1] * 0.62f;
    float *thick = slope_snow(slope, fine, left, W, H, ox * 2 - 9000, rough);
    for (int i = 0; i < W * H; i++)
        lying[i] = slope[i] && thick[i] > 0.5f;
    /* no single specks and no pinholes */
    for (int n = 0; n < 2; n++) {
        uint8_t *was = slope + 0;
        for (int i = 0; i < W * H; i++)
            was[i] = (uint8_t)((was[i] & 1) | lying[i] << 1);
        for (int y = 1; y + 1 < H; y++)
            for (int x = 1; x + 1 < W; x++) {
                int i = y * W + x, in_ = 0, of = 0;
                for (int j = i - W; j <= i + W; j += W)
                    for (int m = j - 1; m <= j + 1; m++)
                        in_ += was[m] >> 1, of += was[m] & 1;
                if (was[i] & 1)
                    lying[i] = in_ * 2 > of || (in_ * 2 == of && was[i] >> 1);
            }
    }
    /* what looks up is painted brighter than the wall below it: ledges, battlements, steps */
    for (int i = 0; i < W * H; i++) {
        float more = what[i / W / 2 * w + i % W / 2] == TOP_PART ? 1 : 1.06f;
        ledge[i] = i < W * (H - 7) && opaque(p->hd[i]) && flat[i] > 0.20f && flat[i] > all[i / W / 2 * w + i % W / 2] * 1.16f * more && flat[i] > flat[i + W * 7] * 1.25f * more;
    }
    for (int x = 0; x < W; x++) {
        int open = 99, gx = x - ox * 2 + 9000;
        bool above = false;
        float foot = QUAY(p->species) || plan.feet < 2 ? 1e9f : -1e9f;     /* on the ground it would be specks */
        for (int j = 1; j < plan.feet && foot < 0; j++)
            if (x >= (int)(plan.foot[j - 1].x + (float)ox) * 2 && x <= (int)(plan.foot[j].x + (float)ox) * 2)
                foot = 2 * SDL_min(plan.foot[j - 1].y, plan.foot[j].y);
        for (int y = 0; y < H; y++) {
            int i = y * W + x, at = y / 2 * w + x / 2, gy = y - oy * 2 + 9000, k = WHAT(x, y) & ~COVERED;
            if (!opaque(p->hd[i])) {
                open = 0, above = false;
                continue;
            }
            open++;
            float c[3], soft = cloud(gx, gy, 26, 41);
            unpack(p->hd[i], c);
            /* the last rows of tiles look out below, and the snow ends in a lip with its shade */
            int free_ = k >= ROOF ? 2 + (int)(11 * cloud(gx, gy / 3, 13, 43)) : 0;
            bool sloped = slope[i] & 1;
            bool lies = sloped ? lying[i] && left[i] > 1 : k >= ROOF ? left[i] > free_ : k == PAVED ? cloud(gx, gy, 9, 44) * 0.6f + soft * 0.4f > 0.24f : false;
            /* a cap on every wall and chimney that ends in the open */
            bool cap = !lies && k < ROOF && open <= 3 + (int)(4 * cloud(gx, gy, 7, 45)) && open < 40;
            if (!lies && !cap && k <= TOP_PART && y - oy * 2 < foot && y > 2 && y + 2 < H && x > 4 && x + 4 < W) {
                /* no single specks */
                int many = 0;
                for (int j = i - 2 * W; j <= i + 2 * W && ledge[i]; j += W)
                    for (int m = j - 4; m <= j + 4; m++)
                        many += ledge[m];
                cap = many > (k == TOP_PART ? 14 : 19);
            }
            if (lies)
                WHAT(x, y) |= COVERED;
            if (lies || cap) {
                float side = in[at] > 0.02f && !cap ? low[at] / in[at] / sum : 1, k2 = 0.89f + 0.34f * (SDL_clamp(side, 0.4f, 1.5f) - 1);
                k2 += cap ? 0 : 0.10f * SDL_clamp(l[i] - low[at] / fmaxf(in[at], 0.02f), -0.4f, 0.4f) + 0.06f * (soft - 0.5f);
                int last = cap ? 99 : left[i] - free_;
                if (sloped && !cap) {
                    /* the end of a slab below, and how the cover swells towards its middle */
                    for (last = 1; last < 5 && y + last < H && lying[i + last * W];)
                        last++;
                    float a = thick[i], b = x > 2 && y > 2 && slope[i - 2 * W - 2] & 1 ? thick[i - 2 * W - 2] : a;
                    k2 += SDL_clamp((SDL_min(a, 0.85f) - SDL_min(b, 0.85f)) * 1.1f, -0.10f, 0.08f) - 0.02f;
                    k2 -= SDL_clamp(0.60f - a, 0, 0.1f) * 0.9f;       /* thin: the tiles shine through */
                }
                /* where two slopes meet */
                int q = k >= ROOF && x > 1 && y > 1 ? WHAT(x - 2, y - 2) & ~COVERED : k, e = k >= ROOF && x + 2 < W && y > 1 ? WHAT(x + 2, y - 2) & ~COVERED : k;
                if ((q >= ROOF && q != k) || (e >= ROOF && e != k))
                    k2 -= 0.09f;
                if (open <= 2)
                    k2 = 1.0f;
                else if (k >= ROOF && last <= 2)
                    k2 -= 0.13f;
                else if (k >= ROOF && last <= 4)
                    k2 = fmaxf(k2, 0.96f);
                k2 = floorf(k2 * 28 + 0.5f) / 28;
                /* the shaded side is blue, the lit one nearly white */
                float cold = clamp1((1.0f - k2) * 3.2f);
                c[0] = clamp1(k2 * (0.965f - 0.13f * cold)), c[1] = clamp1(k2 * (0.985f - 0.05f * cold)), c[2] = clamp1(k2 * (1.0f + 0.06f * cold));
                p->snow[i] = pack(c, 1);
            } else if (sloped) {
                /* wet tiles, a breath of white where it was thicker, and the shade of the slab above */
                float white = 0.10f + SDL_clamp((thick[i] - 0.24f) * 1.5f, 0, 0.30f), dark = 0.84f, grey = lum(c);
                for (int j = 1; j <= 3 && y >= j; j++)
                    if (lying[i - j * W])
                        dark = 0.42f + 0.11f * (float)j, white = 0, j = 3;
                const float frost[3] = {0.80f, 0.87f, 0.97f};
                for (int j = 0; j < 3; j++)
                    c[j] = (0.78f * c[j] + 0.22f * grey) * dark * (1 - white) + frost[j] * white;
                p->snow[i] = pack(c, 1);
            } else if (above || (k >= ROOF && left[i] >= free_ - 1)) {
                for (int j = 0; j < 3; j++)
                    c[j] *= j == 2 ? 0.72f : 0.60f;
                p->snow[i] = pack(c, 1);
            }
            above = cap || lies;
        }
    }
#undef WHAT
#undef SNOWY
    free(ledge), free(l), free(low), free(in), free(flat), free(all), free(left);
    free(slope), free(lying), free(fine), free(thick);
    return what;
}
