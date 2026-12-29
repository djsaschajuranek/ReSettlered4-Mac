/* The game runs 14 ticks a second and shows as many frames between two of them as fit in whole: when the
 * last frame took longer than what is left, it sleeps until the tick. Far out, where a frame takes 20 ms,
 * that was a quarter of the time. Here a frame may end after the tick by up to half its length; the tick
 * comes that much later, and the one after it is on time again. */
#include "addr.h"
#include "mod.h"

MOD_REPLACE(FN_DRAW_FRAME)
{
    uint32_t took = ECX + LOOP_FRAME_MS;
    MOD_ORIGINAL(FN_DRAW_FRAME);
    WD(took, RD(took) / 2);
}

MOD("frames", 0);
