/* What the patches draw in the look of the game's side panel: gold, stone and round boxes. Lengths
 * in GUI lines (panel.c, peace_view.c). */
#ifndef S4R_GOLD_H
#define S4R_GOLD_H

#include <math.h>
#include <stdint.h>

typedef struct {
    float r, g, b;
} Rgb;

static inline float clamp01(float t) { return t < 0 ? 0 : t > 1 ? 1 : t; }

static inline Rgb mix(Rgb a, Rgb b, float t)
{
    t = clamp01(t);
    return (Rgb){a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t};
}

static inline Rgb scale(Rgb a, float k) { return (Rgb){a.r * k, a.g * k, a.b * k}; }

static inline float lattice(int x, int y)
{
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u;
    h = (h ^ h >> 13) * 1274126177u;
    return (float)((h ^ h >> 16) & 0xffff) / 65535.f;
}

static inline float noise(float x, float y)
{
    int ix = (int)floorf(x), iy = (int)floorf(y);
    float fx = x - (float)ix, fy = y - (float)iy;
    fx = fx * fx * (3 - 2 * fx), fy = fy * fy * (3 - 2 * fy);
    float a = lattice(ix, iy), b = lattice(ix + 1, iy), c = lattice(ix, iy + 1), d = lattice(ix + 1, iy + 1);
    return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}

/* signed distance to a box with round corners */
static inline float box(float u, float v, float x0, float y0, float x1, float y1, float r)
{
    float dx = fabsf(u - (x0 + x1) / 2) - ((x1 - x0) / 2 - r), dy = fabsf(v - (y0 + y1) / 2) - ((y1 - y0) / 2 - r);
    float ox = dx > 0 ? dx : 0, oy = dy > 0 ? dy : 0;
    return sqrtf(ox * ox + oy * oy) + fminf(fmaxf(dx, dy), 0) - r;
}

static float edge_px;           /* screen pixels per GUI line, for the smoothing of edges */

static inline Rgb over(Rgb under, Rgb c, float distance) { return mix(under, c, 0.5f - distance * edge_px); }

static inline uint32_t opaque(Rgb c)
{
    return (uint32_t)(clamp01(c.r / 255) * 255) | (uint32_t)(clamp01(c.g / 255) * 255) << 8 |
           (uint32_t)(clamp01(c.b / 255) * 255) << 16 | 0xff000000u;
}

#endif
