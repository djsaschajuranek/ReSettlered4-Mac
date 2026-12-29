/* Do the scaffolds of all houses lie in the picture's perspective? Paints every floor of house_plans.h alone and
 * measures the picture: its open end must run as the house's other wall does, and it must be low enough to look flat.
 * No pole may stand without a floor. Needs no game files. */
#include <SDL3/SDL.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define fatal(...) (fprintf(stderr, __VA_ARGS__), exit(1))
#include "scaffold.h"
#include "housework.h"

#define MAX_OFF 3.0f        /* pixels of the game at the outer corner, 16 before the wall: a round house has no one other wall */
#define MIN_ASIDE 0.6f      /* of what the end must run to the side: with boards cut straight down there is no slant to measure */
#define MAX_HIGH 0.60f      /* of the room between two floors */

int main(void)
{
    int floors = 0, houses = 0, bad = 0;
    float worst = 0, highest = 0, least = 1;
    for (int i = 0; i < (int)SDL_arraysize(house_plans); i++) {
        int w = house_plans[i].w, h = house_plans[i].h;
        const Plan *plan = plan_of(house_plans[i].type, w, h);
        if (!plan || plan->bare || plan->feet < 2)
            continue;
        uint32_t *px = calloc((size_t)w * (size_t)h, 4);
        Side side[2];
        houses += wood_sides(plan, px, w, w, h, &side[0], &side[1]);
        free(px);
        for (int at = 0; at < side[0].n; at++)
            if (side[0].p[at].top <= WOOD_FLOOR)
                bad++, printf("house %d (%dx%d): pole %d has no floor\n", house_plans[i].type, w, h, at);
        for (int half = 0, k = 1; half < 2; k++) {
            const Post *p = side[half].p;
            const Spot *wall = half ? plan->back : plan->foot;
            const int n = side[half].n, walls = half ? plan->backs : plan->feet;
            if (k >= n) {
                half++, k = 0;
                continue;
            }
            /* the plan's own walls: the one this floor hangs on, and those that run the other way */
            float slope = (p[k].base - p[k - 1].base) / (p[k].x - p[k - 1].x), rise = 0, run = 0;
            for (int f = 1; f < walls; f++) {
                float a = wall[f].x - wall[f - 1].x, b = wall[f].y - wall[f - 1].y;
                if (b * slope < 0)
                    rise += fabsf(b), run += a;
            }
            if (fabsf(slope) < 0.2f || fabsf(slope) > 2)       /* level, or a step between two walls */
                continue;
            float want = run > 12 ? SDL_clamp(rise / run, 0.35f, 0.85f) : 0.55f, reach = p[k].x - p[k - 1].x;
            Wood o = wood_new((int)reach + 60, 200, 0);
            Spot out = wood_out(p, n, k);
            float y = slope > 0 ? 40 : 40 - slope * reach;
            floor_boards(&o, 30, y, 30 + reach, y + slope * reach, WOOD_DEEP, -out.x, 3, 1, 7, NULL, 0);
            /* the upper outline from the free end to where the wall's own slant begins */
            int from = -1, to = -1, *line = malloc(sizeof(int) * (size_t)o.W);
            for (int x = 0; x < o.W; x++) {
                line[x] = -1;
                for (int j = 0; j < o.H && line[x] < 0; j++)
                    if (o.deep[j * o.W + x] >= 0)
                        line[x] = j;
                if (line[x] >= 0)
                    from = from < 0 ? x : from, to = x;
            }
            int step = slope > 0 ? 1 : -1, at = slope > 0 ? from : to, top = at;
            for (int x = at; x >= from && x <= to && abs(x - at) < 80; x += step)
                if (line[x] < line[top])
                    top = x;
            float off = ((float)(line[at] - line[top]) - want * (float)abs(top - at)) / FINE_WOOD;
            float aside = (float)abs(top - at) / FINE_WOOD / SDL_min(WOOD_DEEP / (fabsf(slope) + want), reach);
            int mid = (from + to) / 2, high = 0;
            for (int j = 0; j < o.H; j++)
                high += o.deep[j * o.W + mid] >= 0;
            float tall = (float)high / FINE_WOOD / WOOD_FLOOR;
            free(line), free(o.deep), free(o.c);
            floors++, worst = SDL_max(worst, fabsf(off)), highest = SDL_max(highest, tall);
            least = SDL_min(least, aside);
            if (fabsf(off) > MAX_OFF || aside < MIN_ASIDE || tall > MAX_HIGH)
                bad++, printf("house %d (%dx%d) %s floor %d: outer corner %.1f pixels off, %.0f%% aside, %.0f%% of the room\n", house_plans[i].type, w, h, half ? "rear" : "front", k, off, aside * 100, tall * 100);
        }
    }
    printf("%d houses, %d floors, %d wrong; farthest %.1f pixels off, least aside %.0f%%, highest %.0f%%\n", houses, floors, bad, worst, least * 100, highest * 100);
    return bad > 0 || !floors;
}
