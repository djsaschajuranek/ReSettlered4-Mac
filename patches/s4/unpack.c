/* GfxEngine unpacks every figure anew for each frame, run by run into a cache page. Far out that was a fifth
 * of all the work: the same here in one piece. A byte above 1 is a colour of the palette; 0 and n are n clear
 * pixels, 1 and n are n of shadow, 1 and 0 the end. Clear ones may go on in the next row. */
#include <stdlib.h>
#include <string.h>

#include "addr.h"
#include "mod.h"

#define SHADOW 0x7000

void unpack(uint16_t *row, uint32_t pitch, int w, const uint8_t *in, const uint16_t *palette);      /* world.c, too */

/* gives the end of what it read, and in last the row it ended in */
static const uint8_t *unpack_to(uint16_t *row, uint32_t pitch, int w, const uint8_t *in, const uint16_t *palette, uint16_t **last)
{
    uint16_t *out = row;
    int left = w;
    for (;;) {
        int c = *in++, n;
        if (c > 1) {
            *out++ = palette[c];
            left--;
        } else {
            n = *in++;
            if (c && !n)
                break;
            if (!c && n > left) {
                memset(out, 0, (size_t)left * 2);
                n -= left, left = w;
                out = row = (uint16_t *)((uint8_t *)row + pitch);
            }
            for (int i = 0; i < n; i++)
                out[i] = c ? SHADOW : 0;
            out += n, left -= n;
        }
        if (left <= 0) {
            left = w;
            out = row = (uint16_t *)((uint8_t *)row + pitch);
        }
    }
    memset(out, 0, (size_t)left * 2);
    *last = row;
    return in;
}

void unpack(uint16_t *row, uint32_t pitch, int w, const uint8_t *in, const uint16_t *palette)
{
    uint16_t *last;
    unpack_to(row, pitch, w, in, palette, &last);
}

/* Nearly every figure of a frame was unpacked before: it is kept, with what it was made from, and copied while that
 * is still the same. */
#define KEPT 4096
#define COLOURS 256

typedef struct {
    uint32_t from;
    int w, rows;
    size_t length, room;
    uint8_t *bytes;                     /* the palette, the packed figure, the pixels */
} Kept;

static void unpack_next(void)
{
    static Kept kept[KEPT];
    const uint32_t from = RD(UNPACK_FROM), colours = RD(UNPACK_PALETTE), pitch = RD(UNPACK_PITCH);
    const int w = (int32_t)RD(UNPACK_WIDTH);
    const uint8_t *in = MEM_PTR(from);
    const uint16_t *palette = (const uint16_t *)MEM_PTR(colours);
    uint8_t *to = (uint8_t *)MEM_PTR(RD(UNPACK_TO));
    const size_t line = (size_t)w * 2, table = COLOURS * 2;
    Kept *k = &kept[(from ^ colours * 31) * 0x9e3779b1u >> 20];
    if (k->from == from && k->w == w && !memcmp(k->bytes, palette, table) && !memcmp(k->bytes + table, in, k->length)) {
        const uint8_t *px = k->bytes + table + k->length;
        for (int y = 0; y < k->rows; y++)
            memcpy(to + (size_t)y * pitch, px + (size_t)y * line, line);
        return;
    }
    uint16_t *last;
    size_t length = (size_t)(unpack_to((uint16_t *)to, pitch, w, in, palette, &last) - in);
    int rows = (int)(((uint8_t *)last - to) / pitch) + 1;
    size_t room = table + length + (size_t)rows * line;
    if (room > k->room) {
        free(k->bytes);
        k->bytes = malloc(room), k->room = k->bytes ? room : 0;
    }
    k->from = 0;
    if (!k->bytes)
        return;
    k->from = from, k->w = w, k->rows = rows, k->length = length;
    memcpy(k->bytes, palette, table);
    memcpy(k->bytes + table, in, length);
    for (int y = 0; y < rows; y++)
        memcpy(k->bytes + table + length + (size_t)y * line, to + (size_t)y * pitch, line);
}

MOD_HOOK(HOOK_UNPACK_FIGURE)
{
    unpack_next();
    return UNPACKED_FIGURE;
}

MOD_HOOK(HOOK_UNPACK_KEPT)
{
    unpack_next();
    return UNPACKED_KEPT;
}

MOD("unpack", 0);
