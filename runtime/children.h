/* Children, made from the player's own copy: a people's carrier walks in the game's pictures, and here he is made
 * smaller, his head less than the rest, in clothes and hair of other colours. */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define WALK_WAYS 6                     /* right, right down, left down, left, left up, right up */
#define WALK_STEPS 13                   /* standing, then twelve of a walk */
#define FIGURE 64                       /* the side of a carrier's picture here */
#define CHILD_WIDE 44
#define CHILD_HIGH 42
#define CHILD_LOOKS 4
#define SHEET_WIDE (CHILD_WIDE * WALK_STEPS)
#define SHEET_HIGH (CHILD_HIGH * WALK_WAYS)
typedef struct { uint8_t r, g, b, a; } Dot;     /* a: 255 seen, CLOTH the player's colour as a grey, SHADE a shadow, 0 nothing */
enum { SHADE = 97, CLOTH = 254 };

/* The carrier's walk in a people's file x: its first pictures, one after the other (docs/game-notes.md, Menu pictures). */
static bool walk_pictures(const uint8_t *x, size_t n, const uint8_t colours[512], Dot (*out)[FIGURE * FIGURE])
{
    int player = 256;                   /* from here on the player's colours, which the file leaves at 0 */
    while (player > 0 && !colours[2 * player - 1] && !colours[2 * player - 2])
        player--;
    size_t at = 20;
    memset(out, 0, sizeof *out * WALK_WAYS * WALK_STEPS);
    for (int p = 0; p < 6 + WALK_WAYS * WALK_STEPS; p++) {      /* six of something else come first */
        if (at + 8 > n)
            return false;
        const int w = x[at], h = x[at + 1];
        if (!w || !h || w > FIGURE || h > FIGURE)
            return false;
        int i = 0;
        for (at += 8;;) {
            if (at + 2 > n)
                return false;
            const int c = x[at], many = c > 1 ? 1 : x[at + 1];
            at += c > 1 ? 1 : 2;
            if (c == 1 && !many)
                break;
            if (many > w * h - i)
                return false;
            const int v = colours[2 * c] | colours[2 * c + 1] << 8, k = 30 + 225 * (c - player) / SDL_max(255 - player, 1);
            const Dot d = c == 0 ? (Dot){0} : c == 1 ? (Dot){0, 0, 0, SHADE} : c >= player ? (Dot){(uint8_t)k, (uint8_t)k, (uint8_t)k, CLOTH}
                          : (Dot){(uint8_t)((v >> 11) * 255 / 31), (uint8_t)((v >> 5 & 63) * 255 / 63), (uint8_t)((v & 31) * 255 / 31), 255};
            for (int e = i + many; p >= 6 && i < e; i++)
                out[p - 6][i / w * FIGURE + i % w] = d;
            i += p >= 6 ? 0 : many;
        }
    }
    return true;
}

/* one dot of the carrier in the child's colours; head: above the neck, face: a little further down */
static void child_dot(const Dot *d, int people, int look, bool head, bool face, float c[3])
{
    static const float cloth[CHILD_LOOKS][3] = {{210, 182, 128}, {190, 74, 34}, {104, 134, 46}, {214, 148, 40}};
    static const float hair[CHILD_LOOKS][3] = {{96, 58, 30}, {206, 158, 74}, {176, 84, 36}, {60, 46, 40}};
    const int r = d->r, g = d->g, b = d->b, most = SDL_max(r, SDL_max(g, b)), least = SDL_min(r, SDL_min(g, b));
    c[0] = (float)r, c[1] = (float)g, c[2] = (float)b;
    const float *dye = NULL;
    float l = 1;
    if (d->a == CLOTH) {
        dye = cloth[look], l = 0.10f + 1.25f * (float)most / 255;
    } else if (people == 1 && face && r > 170 && g > 110 && b < 90) {
        static const float skin[3] = {214, 162, 120};       /* no beard */
        dye = skin;
    } else if (head && (people == 1 ? r * 10 > g * 17 && b < 60 : people == 4 ? b >= r - 6 : most - least < 34 || most < 60)) {
        dye = hair[look], l = SDL_min(0.42f + 0.95f * (float)most / (people == 1 ? 200 : 110), 1.6f);
    }
    /* made small it loses the dark lines and the lights, so it gets a little more of both */
    for (int k = 0; k < 3; k++)
        c[k] = SDL_clamp(((dye ? dye[k] * l : c[k]) - 92) * 1.22f + 90, 0, 255);
}

/* all pictures of one child, a row of steps for each way; its feet stand on the last line but one */
static void child_sheet(Dot (*const walk)[FIGURE * FIGURE], int people, int look, Dot *sheet)
{
    enum { FINE = 4 };
    const float HEAD = 0.74f, BODY = 0.58f;
    memset(sheet, 0, sizeof *sheet * SHEET_WIDE * SHEET_HIGH);
    for (int way = 0; way < WALK_WAYS; way++) {
        int tall = 0, base = 0;
        float mid = FIGURE / 2;
        for (int step = 0; step < WALK_STEPS; step++) {
            const Dot *f = walk[way * WALK_STEPS + step];
            int top = -1, low = 0;
            for (int i = 0; i < FIGURE * FIGURE; i++)
                if (f[i].a > SHADE)
                    top = top < 0 ? i / FIGURE : top, low = i / FIGURE + 1;
            if (top < 0)
                continue;
            if (!step) {
                tall = low - top;
                int x0 = FIGURE, x1 = 0;
                for (int i = 0; i < FIGURE * FIGURE; i++)
                    if (f[i].a > SHADE && i / FIGURE < top + tall / 3)
                        x0 = SDL_min(x0, i % FIGURE), x1 = SDL_max(x1, i % FIGURE + 1);
                mid = (float)(x0 + x1) / 2;
                for (int s = 0; s < WALK_STEPS * FIGURE * FIGURE; s++)
                    if (f[s].a > SHADE)
                        base = SDL_max(base, s % (FIGURE * FIGURE) / FIGURE + 1);
            }
            const int neck = top + (int)((float)tall * 0.335f + 0.5f), foot = CHILD_HIGH - 1, chin = foot - (int)((float)(base - neck) * BODY + 0.5f);
            for (int y = 0; y < CHILD_HIGH; y++)
                for (int x = 0; x < CHILD_WIDE; x++) {
                    float sum[3] = {0};
                    int seen = 0, dark = 0;
                    for (int s = 0; s < FINE * FINE; s++) {
                        const float u = (float)x + ((float)(s % FINE) + 0.5f) / FINE - CHILD_WIDE / 2, v = (float)y + ((float)(s / FINE) + 0.5f) / FINE - (float)chin;
                        const int i = (int)SDL_floorf(mid + u / (v < 0 ? HEAD : BODY * 1.06f)), j = (int)SDL_floorf((float)neck + v / (v < 0 ? HEAD : BODY));
                        if (i < 0 || j < 0 || i >= FIGURE || j >= FIGURE)
                            continue;
                        const Dot *d = &f[j * FIGURE + i];
                        float c[3];
                        if (d->a > SHADE) {
                            child_dot(d, people, look, j <= neck, j < neck + 3, c);
                            sum[0] += c[0], sum[1] += c[1], sum[2] += c[2], seen++;
                        } else {
                            dark += d->a == SHADE;
                        }
                    }
                    Dot *o = &sheet[(way * CHILD_HIGH + y) * SHEET_WIDE + step * CHILD_WIDE + x];
                    if (seen * 20 >= FINE * FINE * 9)
                        *o = (Dot){(uint8_t)(sum[0] / (float)seen), (uint8_t)(sum[1] / (float)seen), (uint8_t)(sum[2] / (float)seen), 255};
                    else if ((seen + dark) * 2 >= FINE * FINE)
                        o->a = SHADE;
                }
        }
    }
}
