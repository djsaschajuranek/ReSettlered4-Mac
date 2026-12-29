/* Children come from the player's own files: whatever is in one, reading it stays inside (run it with ASan). Needs no
 * game files. */
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>

#include "children.h"

static Dot walk[WALK_WAYS * WALK_STEPS][FIGURE * FIGURE], sheet[SHEET_WIDE * SHEET_HIGH];

static uint32_t next(uint32_t *s) { return *s = *s * 1664525u + 1013904223u, *s >> 8; }

/* a file as the game has them: each figure a block 16 wide and 40 high, a shadow beside it */
static size_t make(uint8_t *x)
{
    size_t n = 20;
    for (int p = 0; p < 6 + WALK_WAYS * WALK_STEPS; p++) {
        const uint8_t head[8] = {48, 50, 24, 40};
        memcpy(x + n, head, 8), n += 8;
        for (int y = 0; y < 50; y++) {
            const bool on = y >= 5 && y < 45;
            x[n++] = 0, x[n++] = 16;
            if (on)
                memset(x + n, y < 18 ? 5 : 250, 16), n += 16;
            else
                x[n++] = 0, x[n++] = 16;
            x[n++] = on ? 1 : 0, x[n++] = 16;
        }
        x[n++] = 1, x[n++] = 0;
    }
    return n;
}

int main(void)
{
    static uint8_t good[1 << 20], x[1 << 20];
    uint8_t colours[512] = {0};
    for (int i = 0; i < 400; i++)
        colours[i] = (uint8_t)(i * 7 + 1);
    const size_t n = make(good);
    int bad = !walk_pictures(good, n, colours, walk) || walk[0][20 * FIGURE + 20].a != CLOTH || walk[77][10 * FIGURE + 20].a != 255 || walk[5][20 * FIGURE + 40].a != SHADE;
    for (int people = 0; people < 5; people++)
        for (int look = 0; look < CHILD_LOOKS; look++) {
            child_sheet(walk, people, look, sheet);
            for (int p = 0; p < WALK_WAYS * WALK_STEPS; p++) {
                /* every picture stands on the same line and is not cut off */
                const Dot *q = &sheet[p / WALK_STEPS * CHILD_HIGH * SHEET_WIDE + p % WALK_STEPS * CHILD_WIDE];
                bad += q[(CHILD_HIGH - 2) * SHEET_WIDE + CHILD_WIDE / 2].a != 255 || q[(CHILD_HIGH - 1) * SHEET_WIDE + CHILD_WIDE / 2].a == 255 || q[CHILD_WIDE / 2].a != 0;
            }
        }
    /* cut short anywhere, and with bytes changed */
    uint32_t seed = 7;
    int read = 0;
    for (int i = 0; i < 3000; i++) {
        size_t m = i % 3 ? n : next(&seed) % n;
        uint8_t *part = malloc(m + 1);      /* its own size, so that a step too far is seen */
        if (!part)
            return 1;
        memcpy(part, good, m);
        for (int k = i % 3 ? 1 + i % 40 : 0; k && m; k--)
            part[next(&seed) % m] = (uint8_t)next(&seed);
        const bool ok = walk_pictures(part, m, colours, walk);
        bad += m < n && ok;
        if (ok && read++ < 40)
            child_sheet(walk, i % 5, i % CHILD_LOOKS, sheet);
        free(part);
    }
    memset(x, 9, sizeof x);
    bad += walk_pictures(x, sizeof x, colours, walk);
    printf("children: %d changed files read, %d wrong\n", read, bad);
    return bad != 0;
}
