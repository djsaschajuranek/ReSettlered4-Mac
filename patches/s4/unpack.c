/* GfxEngine unpacks every figure anew for each frame, run by run into a cache page. Far out that was a fifth
 * of all the work: the same here in one piece. A byte above 1 is a colour of the palette; 0 and n are n clear
 * pixels, 1 and n are n of shadow, 1 and 0 the end. Clear ones may go on in the next row. */
#include <string.h>

#include "addr.h"
#include "mod.h"

#define SHADOW 0x7000

void unpack(uint16_t *row, uint32_t pitch, int w, const uint8_t *in, const uint16_t *palette);      /* world.c, too */

void unpack(uint16_t *row, uint32_t pitch, int w, const uint8_t *in, const uint16_t *palette)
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
}

static void unpack_next(void)
{
    unpack((uint16_t *)MEM_PTR(RD(UNPACK_TO)), RD(UNPACK_PITCH), (int32_t)RD(UNPACK_WIDTH),
           MEM_PTR(RD(UNPACK_FROM)), (const uint16_t *)MEM_PTR(RD(UNPACK_PALETTE)));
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
