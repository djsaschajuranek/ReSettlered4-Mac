/* the menus' picture at four times its size (sharp_screen.c) */
#ifndef S4R_SHARP_SCREEN_H
#define S4R_SHARP_SCREEN_H

#include <SDL3/SDL.h>

#include "sharp.h"

#define SCREEN_W 800
#define SCREEN_H 600

/* The texture with the last frame that is ready; fresh: px is a new frame. NULL where there is none,
 * and then plain says whether the frame itself is to be shown (a film) or nothing for the moment */
SDL_Texture *sharp_screen(SDL_Renderer *r, const uint16_t *px, bool fresh, bool *plain);
/* more squares are ready than were shown */
bool sharp_screen_news(void);
/* the picture shown is older than the frame */
bool sharp_screen_waits(void);
void sharp_screen_end(void);
/* a picture of the menus at four times its size, to free(), or NULL; the caller waits for it */
uint32_t *sharp_picture(const uint32_t *argb, int w, int h);

/* One square of a picture, with SQUARE_EDGE pixels around it as the network sees them, and the hash
 * of all that: at four times its size (SQUARE_SIDE * 4 squared), or NULL while it is not ready,
 * which orders it. Good until the next call. */
#define SQUARE_SIDE 100
#define SQUARE_EDGE 14
#define SQUARE_NET (SQUARE_SIDE + 2 * SQUARE_EDGE)
bool sharp_screen_on(void);
const uint32_t *sharp_square(const uint32_t *in, uint64_t hash);

#endif
