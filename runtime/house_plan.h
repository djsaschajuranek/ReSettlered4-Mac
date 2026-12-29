/* Where walls and roofs lie in the picture of each building, for gpu.c (housework.h) and the snow (house_snow.h).
 * A plan is a row of letters with points: S the foot of the walls along the front, where the scaffold stands; T how
 * high they work there; N no scaffold; then the parts in the order of work, after the walls: R a roof (eave a, eave b,
 * ridge b, ridge a) that gets rafters and battens, F the same without (the frame has a roof already), W anything else, from its foot up; P more of
 * the roof before it. Last G the foundation walls all round, with a bay for each gate, and B the foot of the walls
 * behind the house from left to right. The game's picture of the frame often has thatch or tiles on it already, which
 * would lie there before the walls and below our rafters: X everything goes from this part of it, Y the thatch, Z what
 * is not of brown timber, V the same where the timber is reddish; without points: from every roof.
 * C: with that the roof has nothing to rest on until it is done, so posts go up from the corners of the foot.
 * J: joists under the flat roofs (F), where the frame has none.
 * K: the back walls are to be seen from inside until the flat roof lies on them: there, or without points up to the
 * roofs of kind F.
 * D: a paved yard or a lawn before the house, for the snow. */
#ifndef S4R_HOUSE_PLAN_H
#define S4R_HOUSE_PLAN_H
typedef struct { float x, y; } Spot;
#define PLAN_PARTS 24
#define PLAN_SPOTS 14
#define PLAN_WALLS 24
#define PLAN_BARE 4
typedef struct { char kind; int n; Spot at[PLAN_SPOTS]; } Part;
typedef struct { bool read, bare, posts, joists, inner;
    int insides; Spot inside[PLAN_WALLS]; int feet, tops, walls, backs, n; Spot foot[PLAN_SPOTS], top[PLAN_SPOTS], wall[PLAN_WALLS], back[PLAN_WALLS]; Part part[PLAN_PARTS], off[PLAN_BARE]; int offs, yards; Spot yard[PLAN_WALLS]; } Plan;

static const struct { short type, w, h; const char *text; } house_plans[] = {
#include "house_plans.h"
};

static void read_plan(Plan *p, const char *s)
{
    Spot *at = NULL, q;
    int *n = NULL, used, most = 0;
    while (*s) {
        used = 0;
        if (SDL_isalpha(*s)) {
            at = NULL, n = NULL, most = PLAN_SPOTS;
            if (*s == 'S')
                at = p->foot, n = &p->feet;
            else if (*s == 'T')
                at = p->top, n = &p->tops;
            else if (*s == 'G')
                at = p->wall, n = &p->walls, most = PLAN_WALLS;
            else if (*s == 'B')
                at = p->back, n = &p->backs, most = PLAN_WALLS;
            else if (*s == 'D')
                at = p->yard, n = &p->yards, most = PLAN_WALLS;
            else if (*s == 'N')
                p->bare = true;
            else if (*s == 'K')
                p->inner = true, at = p->inside, n = &p->insides, most = PLAN_WALLS;
            else if (*s == 'J')
                p->joists = true;
            else if (*s == 'C')
                p->posts = true;
            else if (strchr("XYZV", *s)) {
                if (p->offs < PLAN_BARE)
                    p->off[p->offs].kind = *s, at = p->off[p->offs].at, n = &p->off[p->offs++].n;
            } else if (p->n < PLAN_PARTS)
                p->part[p->n].kind = *s, at = p->part[p->n].at, n = &p->part[p->n++].n;
            s++;
        } else if (sscanf(s, "%f,%f%n", &q.x, &q.y, &used) == 2 && used) {
            if (n && *n < most)
                at[(*n)++] = q;
            s += used;
        } else
            s++;
    }
}

static bool in_shape(const Spot *p, int n, float x, float y)
{
    bool in = false;
    for (int i = 0, j = n - 1; i < n; j = i++)
        if ((p[i].y > y) != (p[j].y > y) && x < (p[j].x - p[i].x) * (y - p[i].y) / (p[j].y - p[i].y) + p[i].x)
            in = !in;
    return in;
}
#endif
