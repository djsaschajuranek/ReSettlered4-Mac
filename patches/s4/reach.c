/* A finger covers about 44 points of a phone, many of the game's buttons are 12 to 20. With
 * touch_reach a touch beside a small one means it: the pointer GuiEngine gets goes to its edge. A
 * touch on any control stays there, one beside a locked button does not go to another, and larger
 * buttons reach less. Dialogs only, so the map keeps its touches. */
#include "addr.h"
#include "patchlist.h"

/* the GUI set's format (docs/game-notes.md, GUI sets, dialogs and GUI surfaces) */
#define SET_DIALOGS 4u
#define SET_SIZE 12u
#define SET_OFFSETS 16u
#define DIALOG_CONTROLS 12u
#define DIALOG_HEAD 14u
#define CONTROL 36u
#define C_TYPE 26u
#define C_FLAGS 29u
#define F_LOCKED 4u
#define F_HIDDEN 8u
#define TYPES 14            /* GuiEngine asks them from the last one down (0x18805ff0) */

#define FINGER 56           /* what a control is to measure for a finger, in GUI lines */
#define REACH 18            /* and the most it gets at each side */

/* 0 texts, pictures and sliders; what takes a click (tables at 0x18805f8c and 0x18805fcc) */
static bool takes_click(uint32_t type)
{
    return type < 0x15 && (0x1e202fu >> type & 1);
}

static int more(int size) { return size >= FINGER ? 0 : (FINGER - size) / 2 < REACH ? (FINGER - size) / 2 : REACH; }

/* how far v lies outside lo..hi (both on it, as GuiEngine counts) */
static int outside(int v, int lo, int hi) { return v < lo ? v - lo : v > hi ? v - hi : 0; }

void gui_reach(int *px, int *py)
{
    uint32_t set = RD(GUI_SET);
    int x = *px, y = *py;
    if (!patch_on(P_TOUCH_REACH) || !set)
        return;
    uint32_t dragged = RD(GUI_PRESSED);
    if (dragged && !takes_click(RB(dragged + C_TYPE - 2)))
        return;
    for (int t = TYPES - 1; t >= 0; t--) {
        uint32_t n = RD(GUI_OPEN_DIALOGS + 4 * (uint32_t)t);
        if (!n || n > RD(set + SET_DIALOGS))
            continue;
        uint32_t at = RD(set + SET_OFFSETS + 4 * (n - 1)), d = set + at;
        if (at + DIALOG_HEAD > RD(set + SET_SIZE) ||
            at + DIALOG_HEAD + CONTROL * RW(d + DIALOG_CONTROLS) > RD(set + SET_SIZE))
            continue;
        int dx = RW(d + 2), dy = RW(d + 4);
        if (x < dx || y < dy || x > dx + RW(d + 6) || y > dy + RW(d + 8))
            continue;
        if (!t && panel_on_minimap(x, y))
            return;
        int best = 1 << 30, to_x = x, to_y = y;
        for (uint32_t i = 0; i < RW(d + DIALOG_CONTROLS); i++) {
            uint32_t c = d + DIALOG_HEAD + CONTROL * i, flags = RB(c + C_FLAGS), type = RB(c + C_TYPE);
            int w = RW(c + 6), h = RW(c + 8), x0 = dx + RW(c + 2), y0 = dy + RW(c + 4);
            if (flags & F_HIDDEN)
                continue;
            int ox = outside(x, x0, x0 + w), oy = outside(y, y0, y0 + h);
            if (!ox && !oy && (takes_click(type) || type == 0x07 || type == 0x08 || type == 0x10))
                return;
            if (!takes_click(type) || ox > more(w) || -ox > more(w) || oy > more(h) || -oy > more(h))
                continue;
            int far = ox * ox + oy * oy;
            if (far < best) {
                best = far;
                /* a locked one keeps the touch and does nothing with it */
                to_x = flags & F_LOCKED ? x : x - ox, to_y = flags & F_LOCKED ? y : y - oy;
            }
        }
        *px = to_x, *py = to_y;
        return;
    }
}
