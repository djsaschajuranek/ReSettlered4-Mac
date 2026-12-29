/* the menus' stone wall beside the 4:3 picture (menu_wall.c) */
#ifndef S4R_MENU_WALL_H
#define S4R_MENU_WALL_H

#include <SDL3/SDL.h>

/* Draws it left and right of the picture at left, top; false while there is none: another kind of
 * picture, no room, or not ready yet. px is the frame of 800x600, fresh when it is a new one */
bool menu_wall(SDL_Renderer *r, const uint16_t *px, bool fresh, float left, float top, float scale);

#endif
