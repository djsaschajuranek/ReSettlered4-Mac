/* The side panel on a screen shorter than its 1024 lines (a monitor's mode, or the interface size
 * dividing it). The game opens a box above the one before by the height alone, so between 600, 768
 * and 1024 lines it cut the lowest box off. panel_scroll opens all boxes and scrolls everything
 * below the minimap, by a bar beside the column and by the wheel; without it, whole_panel opens
 * only the boxes the screen holds whole. */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "addr.h"
#include "gold.h"
#include "host.h"
#include "patchlist.h"
#include "peace.h"

/* the GUI set's format (docs/game-notes.md, GUI sets, dialogs and GUI surfaces) */
#define SET_DIALOGS 4u
#define SET_SIZE 12u
#define SET_OFFSETS 16u
#define DIALOG_X 2u
#define DIALOG_Y 4u
#define DIALOG_W 6u
#define DIALOG_H 8u
#define DIALOG_CONTROLS 12u
#define DIALOG_HEAD 14u
#define CONTROL 36u
#define C_X 2u
#define C_Y 4u
#define C_W 6u
#define C_H 8u
#define C_TYPE 26u
/* control types that take the wheel themselves: slider parts and list rows */
#define C_SLIDER 0x07u
#define C_SLIDER_2 0x10u
#define C_LIST_ROWS 0x13u

/* the bar in GUI lines, and how far a wheel notch and an arrow scroll */
#define BAR_W 20
#define BUTTON_H 16
#define THUMB_MIN 28
#define NOTCH_LINES 40
#define ARROW_LINES 20
/* GuiEngine's 100 ms events before a held arrow or track repeats */
#define REPEAT_AFTER 4

/* panel_scroll as the boxes opened for this map and size: switched in a game, it waits for the
 * next, where GfxEngine makes the surfaces again */
static bool scrolling;

bool panel_scrolling(void) { return scrolling; }

MOD_HOOK(HOOK_PANEL_BOXES)
{
    int h = (int)ECX, fits;
    scrolling = patch_on(P_PANEL_SCROLL);
    if (scrolling && h < PANEL_LAST_BOX_END)
        fits = PANEL_LAST_BOX_END;
    else if (patch_on(P_WHOLE_PANEL))
        fits = h >= PANEL_LAST_BOX_END ? h : h >= PANEL_FIRST_BOX_END ? PANEL_FIRST_BOX_END : PANEL_SHORT_HEIGHT;
    else
        return 0;
    /* the game never closes the small view; GfxEngine would go on drawing it over the map */
    if (fits < PANEL_LAST_BOX_END)
        WD(CAMERA_W, 0);
    ECX = (uint32_t)fits;
    return fits > PANEL_SHORT_HEIGHT ? PANEL_BOXES_MORE : PANEL_BOXES_NONE;
}

static bool in_column(uint32_t type) { return type < 32 && (PANEL_TYPES >> type & 1); }

/* GfxEngine makes a surface only from the class its table names: below 1024x768 the statistics box
 * and the small view's box get none, GuiEngine stops drawing the boxes after them, and without
 * surface 13 the small view is not drawn. With panel_scroll the column's surfaces and that one come
 * in every class, at the largest class's size. */
MOD_REPLACE(FN_GFX_MAKE_GUI_SURFACES)
{
    if (!patch_on(P_PANEL_SCROLL)) {
        MOD_ORIGINAL(FN_GFX_MAKE_GUI_SURFACES);
        return;
    }
    uint32_t table[GFX_GUI_SURFACES * GFX_GUI_SIZE_ENTRY / 4];
    for (uint32_t i = 0; i < GFX_GUI_SURFACES * GFX_GUI_SIZE_ENTRY / 4; i++)
        table[i] = RD(GFX_GUI_SIZES + 4 * i);
    for (uint32_t i = 0; i < GFX_GUI_SURFACES; i++) {
        uint32_t e = GFX_GUI_SIZES + GFX_GUI_SIZE_ENTRY * i;
        if (!in_column(i) && i != GFX_VIEW_SURFACE)
            continue;
        for (uint32_t k = 0; k < GFX_GUI_SIZE_LARGEST; k += 8) {
            WD(e + k, RD(e + GFX_GUI_SIZE_LARGEST));
            WD(e + k + 4, RD(e + GFX_GUI_SIZE_LARGEST + 4));
        }
        WD(e + GFX_GUI_NEEDS, 1);
    }
    MOD_ORIGINAL(FN_GFX_MAKE_GUI_SURFACES);
    for (uint32_t i = 0; i < GFX_GUI_SURFACES * GFX_GUI_SIZE_ENTRY / 4; i++)
        WD(GFX_GUI_SIZES + 4 * i, table[i]);
}

typedef struct {
    int x0, y0, x1, y1;
} Rect;

typedef struct {
    int top, bottom, track_top, track_bottom, thumb_top, thumb_bottom;
} Bar;

enum { HELD_NONE, HELD_UP, HELD_DOWN, HELD_PAGE_UP, HELD_PAGE_DOWN, HELD_THUMB };

static int offset;              /* the lines the column is scrolled by */
static int pointer_shift;       /* what GuiEngine's last pointer was moved by */
static int held, held_ticks, grab_y, grab_offset, last_y;
static int wheel_rest;          /* wheel delta short of a line, times NOTCH_LINES */

static int gui_lines(void)
{
    int w, h;
    video_mode_size(&w, &h);
    return h * 100 / ui_percent();
}

/* 0 in the menus, with the patch off or the column on the screen whole */
static int scroll_max(void)
{
    int m = PANEL_LAST_BOX_END - gui_lines();
    m = scrolling && RD(MAP_HANDLER) && m > 0 ? m : 0;
    if (offset > m)
        offset = m;
    return m;
}

static void scroll_to(int v, int max) { offset = v < 0 ? 0 : v > max ? max : v; }

static uint32_t open_dialog(uint32_t type, Rect *r);
static bool inside(const Rect *r, int x, int y) { return x >= r->x0 && x < r->x1 && y >= r->y0 && y < r->y1; }

/* A phone's rounded corner covers the icons at the top left. There the head (the minimap with its
 * icons, down to its rim) moves right by the inset and the room beside it gets the panel's stone;
 * the column under it stays at the screen's edge. With the camera at that side the column moves
 * as well. GuiEngine keeps its layout: only the blits and the pointer change. */
#define HEAD_END 172
#define HEAD_SURFACE 0u
#define HEAD_KEY 0xffff0000u     /* its colour key, blue, as ddraw_pixel gives it */
#define TOP_SURFACES (1u << HEAD_SURFACE | 1u << 11 | 1u << 12)   /* and the boxes beside it */

static int pointer_dx;          /* what GuiEngine's last pointer was moved left by */
static bool pressed;

int panel_inset(void)
{
    int px = video_panel_inset();
    return RD(MAP_HANDLER) ? ((px < 0 ? -px : px) * 100 + ui_percent() - 1) / ui_percent() : 0;
}

static int column_inset(void) { return video_panel_inset() < 0 ? panel_inset() : 0; }

static int surface_inset(uint32_t i)
{
    return i == GUI_TOOLTIP_SURFACE ? pointer_dx : TOP_SURFACES >> i & 1 ? panel_inset() : column_inset();
}

static bool surface_at(uint32_t i, int x, int y)
{
    uint32_t r = GFX_GUI_RECT + GFX_GUI_RECT_SIZE * i;
    x -= surface_inset(i);
    return i != GUI_TOOLTIP_SURFACE && RB(GFX_GUI_SHOWN + i) && x >= (int)RD(r) && y >= (int)RD(r + 4) &&
           x < (int)RD(r + 8) && y < (int)RD(r + 12);
}

/* hide_panel: after HIDE_AFTER without a pointer on it the panel slides out at the left. A finger
 * where it was catches it on the way. The
 * minimap sets off with it, slows down and stays, as far from the corner as a rounded one asks
 * for; on the way its golden frame opens from the head's slanted one to a rectangle around the
 * whole picture, which stays as it is. The message window and the boxes at the top stay. The grip
 * lies below the minimap and above a camera in the middle of the edge; with the panel in place it
 * is at the panel's right edge and sends it out at once. */
#define HIDE_AFTER 10000000u
#define OUT_TIME 480000.f
#define IN_TIME 400000.f
#define SLIDING (PANEL_TYPES | 1u << HEAD_SURFACE | 1u << GUI_TOOLTIP_SURFACE)
#define HEAD_W 281
#define GRIP_Y 178              /* and what the minimap comes down */
#define GRIP_W 22
#define GRIP_H 40
/* the minimap's picture in the head: its box, slanted by a column every two lines */
#define MAP_X 15
#define MAP_Y 8
#define MAP_RIM 3.6f            /* the head's golden rim around it */
#define GRIP_REACH 44           /* what a finger hits */
#define MESSAGE_SURFACE 1u      /* and its dialog; the surface is as wide as the open window */
#define MESSAGE_CLOSED_W 48     /* closed it is 33 wide */
#define MESSAGE_REACH 24
#define LETTER_W 52             /* its envelope at one and a half with a rim, for a finger */
#define CLOSE_W 40              /* and the open window's closing cross */
#define CLOSE_UP 29             /* above the window */
#define C_ARROW 17u

static bool hidden, grip_held, panel_pressed, caught;
static bool sent;               /* out by the grip: a pointer still there does not catch it */
static float slid;              /* 0 in place, 1 out */
static uint64_t last_use, last_frame;
static uint32_t slide_set;

bool panel_hides(void) { return RD(MAP_HANDLER) && patch_on(P_HIDE_PANEL); }

/* the way out in screen pixels */
static int slide_way(void)
{
    int w = HEAD_W + panel_inset();
    for (uint32_t i = 0; i < GFX_GUI_SURFACES; i++) {
        int right = (int)RD(GFX_GUI_RECT + GFX_GUI_RECT_SIZE * i + 8) + surface_inset(i);
        if ((PANEL_TYPES >> i & 1) && RB(GFX_GUI_SHOWN + i) && right > w)
            w = right;
    }
    return ui_scaled(w);
}

static float eased(float t) { return t = clamp01(t), t * t * (3 - 2 * t); }
static int slide_px(void) { return (int)lroundf(eased(slid) * (float)slide_way()); }

/* the minimap's frame: 0 slanted as in the head, 1 a rectangle */
static float swing(void) { return eased(slid); }

/* how far the minimap went: as fast as the panel at first, then ever slower to its place */
static int map_px(void)
{
    if (slid <= 0)
        return 0;
    int left = panel_inset() * 2 / 5;
    float rest = (float)ui_scaled(MAP_X - 4 + panel_inset() - (left > 4 ? left : 4));
    return (int)lroundf(rest * (1 - expf(-(float)slide_px() / rest)) / (1 - expf(-(float)slide_way() / rest)));
}

/* and how far down, in lines, clear of a rounded corner */
static int map_down(void)
{
    int top = panel_inset() * 2 / 9;
    return top > 4 ? top - 4 : 0;
}

static int map_dy(void) { return (int)lroundf(swing() * (float)ui_scaled(map_down())); }

/* where the frame's sides are on a line of the head */
static float frame_left(float v, float open) { return MAP_X + (1 - open) * (MAP_Y + MINIMAP_H - v) / 2; }
static float frame_right(float v, float open)
{
    return MAP_X + MINIMAP_W - (1 - open) * (v - MAP_Y) / 2;
}

/* a point of the screen in the head's lines, as if the minimap still were in its place; in the
 * frame's corners beside the picture the nearest of its points */
void panel_map_point(int *x, int *y)
{
    float scale = 100.f / (float)ui_percent(), v = (float)*y - (float)map_dy() * scale;
    float u = (float)(*x - panel_inset()) + (float)map_px() * scale, open = swing();
    if (slid > 0 && v >= MAP_Y && v < MAP_Y + MINIMAP_H && u >= frame_left(v, open) && u < frame_right(v, open))
        u = fminf(fmaxf(u, frame_left(v, 0) + 1), frame_right(v, 0) - 1);
    *x = (int)lroundf(u);
    *y = (int)lroundf(v);
}

/* how far a point of the head lies outside the minimap */
static float map_edge(float u, float v)
{
    float left = MAP_X + (MAP_Y + MINIMAP_H - v) / 2;
    return fmaxf(fmaxf(left - u, u - left - (MINIMAP_W - MINIMAP_H / 2)) * 0.894f, fmaxf(MAP_Y - v, v - MAP_Y - MINIMAP_H));
}

/* a point of the head as GuiEngine has it, on the minimap in its place */
bool panel_on_minimap(int x, int y) { return RD(MAP_HANDLER) && map_edge((float)x, (float)y) <= 0; }

static bool on_map(int x, int y)
{
    float scale = 100.f / (float)ui_percent(), v = (float)y - (float)map_dy() * scale;
    float u = (float)(x - panel_inset()) + (float)map_px() * scale, open = swing();
    return v > MAP_Y - MAP_RIM && v < MAP_Y + MINIMAP_H + MAP_RIM && u > frame_left(v, open) - MAP_RIM &&
           u < frame_right(v, open) + MAP_RIM;
}

static bool on_panel(int x, int y)
{
    if (x < (y < HEAD_END ? panel_inset() : column_inset()))
        return true;
    for (uint32_t i = 0; i < GFX_GUI_SURFACES; i++)
        if ((SLIDING >> i & 1) && surface_at(i, x, y))
            return true;
    return false;
}

/* beside the bar, which begins lower than the column */
static int grip_y(void)
{
    int y = GRIP_Y + map_down();
    return panel_bar_width() && y < PANEL_TOP + 2 ? PANEL_TOP + 2 : y;
}

/* in screen pixels the panel's right edge at the grip, with a wide menu that reaches over it; on
 * the way out the grip goes along as far as the screen's edge */
static int grip_px(void)
{
    int right = PANEL_W + panel_bar_width(), top = grip_y();
    for (uint32_t t = 0; t < GUI_DIALOG_TYPES; t++) {
        Rect r;
        if ((PANEL_TYPES >> t & 1) && open_dialog(t, &r) && r.x1 > right && panel_shown_y(t, r.y0) < top + GRIP_H &&
            panel_shown_y(t, r.y1) > top)
            right = r.x1;
    }
    right = ui_scaled(right + column_inset()) - slide_px();
    return right > 0 ? right : 0;
}

static bool on_grip(int x, int y)
{
    int left = grip_px() * 100 / ui_percent(), v = y - grip_y();
    if (x < left || x >= left + GRIP_REACH || v < -5 || v >= GRIP_H + 20)
        return false;
    /* by the dialogs: the column's surfaces are wider than what they show */
    for (uint32_t t = 0; slid <= 0 && t < GUI_DIALOG_TYPES; t++) {
        Rect r;
        if (!(SLIDING >> t & 1) && open_dialog(t, &r) && inside(&r, x - surface_inset(t), y))
            return false;
    }
    return true;
}

static void slide_blits(bool gui)
{
    int at[GFX_GUI_SURFACES][2], n = 0;
    for (uint32_t i = 0; gui && i < GFX_GUI_SURFACES; i++)
        if ((SLIDING >> i & 1) && RB(GFX_GUI_SHOWN + i))
            at[n][0] = (int)RD(GFX_GUI_DEST + 16 * i), at[n++][1] = (int)RD(GFX_GUI_DEST + 16 * i + 4);
    ddraw_slide(slid > 0 ? slide_px() : 0, n, at[0]);
}

/* A tap on a building of one's own selects it and opens its menu in the panel. A double tap on one
 * brings the panel in as well. The menus of buildings, as dialogs of the set (0x560e27 to 0x561102
 * open them with callbacks 0x5271f0 to 0x52f840): 14 to 20, 22 to 24, 40 to 45. */
#define MENU_TYPE 2u
#define BUILDING_MENUS (0x7full << 14 | 0x7ull << 22 | 0x3full << 40)
#define DOUBLE_TAP 500000u
#define DOUBLE_REACH 30
#define MENU_AFTER 150000u      /* what the game takes to open it */
#define MENU_LATEST 800000u

static bool gui_at(int x, int y);
static uint64_t tap_time;       /* the last tap on the map, 0 when done with */
static bool tap_waits, tap_double;

static bool building_menu(void)
{
    uint32_t n = RD(GUI_OPEN_DIALOGS + 4 * MENU_TYPE);
    return n && n <= 64 && (BUILDING_MENUS >> (n - 1) & 1);
}

static void map_tap(int x, int y)
{
    static int last_x, last_y;
    uint64_t now = host_time_us();
    tap_double = !tap_double && tap_time && now - tap_time < DOUBLE_TAP && fabsf((float)(x - last_x)) < DOUBLE_REACH &&
                 fabsf((float)(y - last_y)) < DOUBLE_REACH;
    tap_time = now, last_x = x, last_y = y;
    tap_waits = true;
}

static void open_tapped(uint64_t now)
{
    if (!tap_waits || now - tap_time < MENU_AFTER)
        return;
    if (building_menu()) {
        if (tap_double)
            hidden = false;
        if (!hidden)
            last_use = now;
        tap_waits = false;
    } else if (now - tap_time > MENU_LATEST) {
        tap_waits = false;
    }
}

void panel_slide_frame(void)
{
    uint64_t now = host_time_us();
    float step = (float)(now - last_frame) / (hidden ? OUT_TIME : IN_TIME);
    last_frame = now;
    /* a new map begins with the panel in place, and a text field keeps it */
    if (!panel_hides() || RD(GUI_SET) != slide_set) {
        slide_set = RD(GUI_SET);
        hidden = false, slid = 0, last_use = now;
        tap_waits = tap_double = false, tap_time = 0;
    }
    open_tapped(now);
    if (RD(GUI_FOCUS) || panel_pressed || held)
        last_use = now;
    if (now - last_use > HIDE_AFTER)
        hidden = true;
    slid = clamp01(slid + (hidden ? 1.f : -1.f) * (step < 0.25f ? step : 0.25f));
    caught = caught && slid > 0;
    sent = sent && hidden;
    slide_blits(false);
    ddraw_hold(slid > 0, (int)RD(GFX_MINIMAP_RECT), (int)RD(GFX_MINIMAP_RECT + 4));
}

static bool catches(int x, int y) { return hidden && !sent && slid > 0 && slid < 1 && on_panel(x, y); }

/* the grip's events, and those on a panel under way: neither GuiEngine nor the map gets them */
PanelPointer panel_grip(uint32_t ev, int x, int y)
{
    uint32_t code = RD(ev);
    bool up = code == GUI_EV_LEFT_UP || (code == GUI_EV_MOVE && !(RD(ev + GUI_EV_WPARAM) & MK_LBUTTON));
    if (up)
        panel_pressed = false;
    if (grip_held) {
        grip_held = !up;
        return PANEL_TAKEN;
    }
    if (code == GUI_EV_TICK || !panel_hides())
        return PANEL_PASS;
    if (code == GUI_EV_LEFT_DOWN && !gui_at(ui_scaled(x), ui_scaled(y)))
        map_tap(x, y);
    /* a finger comes down as a move without a button; from then on the panel counts as in place */
    if (catches(x, y) && (code == GUI_EV_LEFT_DOWN || (code == GUI_EV_MOVE && !(RD(ev + GUI_EV_WPARAM) & 3)))) {
        hidden = false, caught = true;
        last_use = host_time_us();
    }
    if (slid <= 0 && code == GUI_EV_LEFT_DOWN && on_grip(x, y)) {
        hidden = sent = grip_held = true;
        return PANEL_TAKEN;
    }
    if (slid <= 0 || caught) {
        if (on_panel(x, y)) {
            last_use = host_time_us();
            panel_pressed = panel_pressed || code == GUI_EV_LEFT_DOWN;
        }
        return PANEL_PASS;
    }
    if (!on_grip(x, y) && !(slid < 1 && on_panel(x + slide_px() * 100 / ui_percent(), y)))
        return PANEL_PASS;
    if (code == GUI_EV_LEFT_DOWN) {
        hidden = false, grip_held = true;
        last_use = host_time_us();
    }
    return PANEL_TAKEN;
}

/* The two icons beside the minimap (options, extras) are 30 lines wide, too small for a finger.
 * With the room beside them they take the stone around: the pointer goes to the icon's middle. */
static void snap_to_icon(int *x, int *y)
{
    Rect r, a = {0, 0, 0, 0}, b = a;
    uint32_t d;
    if (*y >= 112 || *x >= 90 - *y / 2 || !(d = open_dialog(HEAD_SURFACE, &r)))
        return;
    for (uint32_t i = 0, n = RW(d + DIALOG_CONTROLS); i < n; i++) {
        uint32_t c = d + DIALOG_HEAD + CONTROL * i, type = RB(c + C_TYPE);
        Rect k = {r.x0 + (int16_t)RW(c + C_X), r.y0 + (int16_t)RW(c + C_Y), 0, 0};
        k.x1 = k.x0 + (int16_t)RW(c + C_W), k.y1 = k.y0 + (int16_t)RW(c + C_H);
        if (type > 2 || k.x1 > 60 || k.y1 > 100)
            continue;
        if (!a.y1 || k.y0 < a.y0)
            b = a, a = k;
        else
            b = k;
    }
    if (!a.y1 || !b.y1)
        return;
    const Rect *to = *y < (a.y1 + b.y0) / 2 ? &a : &b;
    *x = (to->x0 + to->x1) / 2, *y = (to->y0 + to->y1) / 2;
}

/* The closed message window is a small envelope on the bottom edge, where a phone waits for its own
 * swipe, the open one has a cross of ten lines and two small arrows. A phone gets them larger
 * (draw_message), and a finger beside them means them too, unless something else is there. */
static bool near_message(int x, int y, int *to_x, int *to_y)
{
    Rect r, other, best = {0, 0, 0, 0};
    uint32_t d;
    if (!panel_inset() || !(d = open_dialog(MESSAGE_SURFACE, &r)) ||
        (slid <= 0 && x < column_inset() + PANEL_W + panel_bar_width()))
        return false;
    int in = surface_inset(MESSAGE_SURFACE), u = x - in;
    if (r.x1 - r.x0 <= MESSAGE_CLOSED_W) {
        if (u >= r.x0 - MESSAGE_REACH && u < r.x0 + LETTER_W + MESSAGE_REACH && y >= r.y1 - LETTER_W - MESSAGE_REACH)
            best = r;
    } else if (u >= r.x1 - CLOSE_W - 10 && u < r.x1 + MESSAGE_REACH && y >= r.y0 - CLOSE_UP - 10) {
        bool cross = y < r.y0 + CLOSE_W - CLOSE_UP, low = y >= (r.y0 + r.y1) / 2;
        for (uint32_t i = 0, n = RW(d + DIALOG_CONTROLS); i < n; i++) {
            uint32_t c = d + DIALOG_HEAD + CONTROL * i, type = RB(c + C_TYPE);
            Rect k = {r.x0 + (int16_t)RW(c + C_X), r.y0 + (int16_t)RW(c + C_Y), 0, 0};
            k.x1 = k.x0 + (int16_t)RW(c + C_W), k.y1 = k.y0 + (int16_t)RW(c + C_H);
            if (cross ? type == 0 && k.x1 > r.x1 - CLOSE_W : type == C_ARROW && (k.y0 >= (r.y0 + r.y1) / 2) == low)
                best = k;
        }
    }
    if (!best.x1)
        return false;
    for (uint32_t t = 0; t < GUI_DIALOG_TYPES; t++)
        if (t != MESSAGE_SURFACE && (slid <= 0 || !(SLIDING >> t & 1)) && open_dialog(t, &other) &&
            inside(&other, x - surface_inset(t), y))
            return false;
    *to_x = (best.x0 + best.x1) / 2 + in, *to_y = (best.y0 + best.y1) / 2;
    return true;
}

/* a press that began there stays with it, one that began elsewhere passes */
static void snap_to_message(uint32_t ev, int *x, int *y)
{
    static bool held;
    uint32_t code = RD(ev);
    int to_x, to_y;
    bool near = near_message(*x, *y, &to_x, &to_y);
    if (code == GUI_EV_LEFT_DOWN)
        held = near;
    bool take = near && (code == GUI_EV_LEFT_DOWN || (code == GUI_EV_LEFT_UP && held) ||
                         (code == GUI_EV_MOVE && (held || !(RD(ev + GUI_EV_WPARAM) & 3))));
    if (code == GUI_EV_LEFT_UP)
        held = false;
    if (take)
        *x = to_x, *y = to_y;
}

/* how far what is at a point of the screen was moved right */
static int inset_at(int x, int y)
{
    int head = panel_inset(), column = column_inset();
    if (y >= HEAD_END || head == column)
        return column;
    for (uint32_t i = 0; i < GFX_GUI_SURFACES; i++) {
        uint32_t r = GFX_GUI_RECT + GFX_GUI_RECT_SIZE * i;
        if (!(TOP_SURFACES >> i & 1) && i != GUI_TOOLTIP_SURFACE && RB(GFX_GUI_SHOWN + i) &&
            x - column >= (int)RD(r) && y >= (int)RD(r + 4) && x - column < (int)RD(r + 8) && y < (int)RD(r + 12))
            return column;
    }
    return head;
}

/* a drag stays with the part it began in; the room at the left counts as the head's edge */
int panel_pointer_x(uint32_t ev, int x, int *y)
{
    uint32_t code = RD(ev);
    snap_to_message(ev, &x, y);
    if (slid > 0 && !caught) {
        /* the panel is out: only what stays has the pointer, else it waits where no dialog is */
        pointer_dx = 0, pressed = false;
        for (uint32_t i = 0; i < GFX_GUI_SURFACES; i++)
            if (!(SLIDING >> i & 1) && surface_at(i, x, *y))
                return x - (pointer_dx = surface_inset(i));
        int w, h;
        video_mode_size(&w, &h);
        *y = gui_lines() / 2;
        return w * 100 / ui_percent() - 1;
    }
    if (code == GUI_EV_MOVE && !(RD(ev + GUI_EV_WPARAM) & MK_LBUTTON))
        pressed = false;
    if (!pressed)
        pointer_dx = inset_at(x, *y);
    if (code == GUI_EV_LEFT_DOWN)
        pressed = true;
    else if (code == GUI_EV_LEFT_UP)
        pressed = false;
    x -= pointer_dx;
    if (panel_inset() && pointer_dx == panel_inset() && *y < HEAD_END)
        snap_to_icon(&x, y);
    return pointer_dx && x < 0 ? 0 : x;
}

int panel_pointer_dx(void) { return pointer_dx; }

int panel_shown_x(uint32_t type, int x) { return type < GFX_GUI_SURFACES ? x + surface_inset(type) : x; }

/* GuiEngine's open dialog of a type in the set, 0 for none, and where the set places it in GUI
 * lines. While a map starts the table still holds the menus' indices for the new set. */
static uint32_t open_dialog(uint32_t type, Rect *r)
{
    uint32_t n = RD(GUI_OPEN_DIALOGS + 4 * type), set = RD(GUI_SET);
    if (!n || !set || n > RD(set + SET_DIALOGS))
        return 0;
    uint32_t at = RD(set + SET_OFFSETS + 4 * (n - 1)), size = RD(set + SET_SIZE);
    if (at + DIALOG_HEAD > size || at + DIALOG_HEAD + CONTROL * RW(set + at + DIALOG_CONTROLS) > size)
        return 0;
    uint32_t d = set + at;
    r->x0 = (int16_t)RW(d + DIALOG_X), r->y0 = (int16_t)RW(d + DIALOG_Y);
    r->x1 = r->x0 + (int16_t)RW(d + DIALOG_W), r->y1 = r->y0 + (int16_t)RW(d + DIALOG_H);
    return d;
}

/* a list or its slider of a column's dialog at a point of the column's layout */
static bool list_at(int x, int y)
{
    for (uint32_t t = 0; t < GUI_DIALOG_TYPES; t++) {
        Rect r;
        uint32_t d = in_column(t) ? open_dialog(t, &r) : 0;
        if (!d || !inside(&r, x, y))
            continue;
        for (uint32_t i = 0, n = RW(d + DIALOG_CONTROLS); i < n; i++) {
            uint32_t c = d + DIALOG_HEAD + CONTROL * i, type = RB(c + C_TYPE);
            Rect cr = {r.x0 + (int16_t)RW(c + C_X), r.y0 + (int16_t)RW(c + C_Y), 0, 0};
            cr.x1 = cr.x0 + (int16_t)RW(c + C_W), cr.y1 = cr.y0 + (int16_t)RW(c + C_H);
            if ((type == C_SLIDER || type == C_SLIDER_2 || type == C_LIST_ROWS) && inside(&cr, x, y))
                return true;
        }
    }
    return false;
}

/* Under the minimap's dialog down to the screen's end, or to a window GfxEngine shows beside the
 * column (the message window's envelope); the thumb as long as the share of the column shown. */
static Bar bar_for(int max)
{
    int h = gui_lines();
    Bar b = {PANEL_TOP, h, 0, 0, 0, 0};
    for (uint32_t i = 0; i < GFX_GUI_SURFACES; i++) {
        uint32_t r = GFX_GUI_RECT + GFX_GUI_RECT_SIZE * i;
        int left = (int)RD(r), top = (int)RD(r + 4), right = (int)RD(r + 8);
        if (!in_column(i) && i != GUI_TOOLTIP_SURFACE && RB(GFX_GUI_SHOWN + i) && left < PANEL_W + BAR_W &&
            right > PANEL_W && top > b.top && top < b.bottom)
            b.bottom = top;
    }
    b.track_top = b.top + BUTTON_H, b.track_bottom = b.bottom - BUTTON_H;
    int len = b.track_bottom - b.track_top, thumb = len * (h - PANEL_TOP) / (PANEL_LAST_BOX_END - PANEL_TOP);
    thumb = thumb < THUMB_MIN ? THUMB_MIN : thumb > len ? len : thumb;
    b.thumb_top = b.track_top + (len - thumb) * offset / max;
    b.thumb_bottom = b.thumb_top + thumb;
    return b;
}

/* a point on the column as it is shown: left of the bar, or on one of its dialogs reaching over
 * it (the boxes beside the menu, the wide menus) */
static bool on_column(int x, int y)
{
    if (y < PANEL_TOP || y >= gui_lines())
        return false;
    if (x < PANEL_W)
        return true;
    for (uint32_t t = 0; t < GUI_DIALOG_TYPES; t++) {
        Rect r;
        if (in_column(t) && open_dialog(t, &r) && inside(&r, x, y + offset))
            return true;
    }
    return false;
}

static void step(const Bar *b, int max)
{
    int page = gui_lines() - PANEL_TOP - NOTCH_LINES;
    if (held == HELD_UP)
        scroll_to(offset - ARROW_LINES, max);
    else if (held == HELD_DOWN)
        scroll_to(offset + ARROW_LINES, max);
    /* the track pages until the thumb reaches the pointer */
    else if (held == HELD_PAGE_UP && last_y < b->thumb_top)
        scroll_to(offset - page, max);
    else if (held == HELD_PAGE_DOWN && last_y >= b->thumb_bottom)
        scroll_to(offset + page, max);
}

static void press(const Bar *b, int y, int max)
{
    held_ticks = 0, last_y = y;
    held = y < b->track_top ? HELD_UP : y >= b->track_bottom ? HELD_DOWN : y < b->thumb_top ? HELD_PAGE_UP
         : y >= b->thumb_bottom ? HELD_PAGE_DOWN : HELD_THUMB;
    grab_y = y, grab_offset = offset;
    step(b, max);
}

static void wheel(uint32_t ev, int max)
{
    wheel_rest += (int16_t)(RD(ev + GUI_EV_WPARAM) >> 16) * NOTCH_LINES;
    scroll_to(offset - wheel_rest / 120, max);
    wheel_rest %= 120;
}

/* Over the column the pointer moves into it by the offset; the bar keeps its events from
 * GuiEngine and the map. A press on it holds until the left button is up again, which a move
 * without the button also tells. */
PanelPointer panel_pointer(uint32_t ev, int x, int *y)
{
    uint32_t code = RD(ev);
    int max = scroll_max();
    pointer_shift = 0;
    if (!max) {
        held = HELD_NONE;
        return PANEL_PASS;
    }
    Bar b = bar_for(max);
    if (held) {
        if (code == GUI_EV_LEFT_UP || (code == GUI_EV_MOVE && !(RD(ev + GUI_EV_WPARAM) & MK_LBUTTON))) {
            held = HELD_NONE;
        } else if (code == GUI_EV_MOVE) {
            last_y = *y;
            int room = (b.track_bottom - b.track_top) - (b.thumb_bottom - b.thumb_top);
            if (held == HELD_THUMB && room > 0)
                scroll_to(grab_offset + (*y - grab_y) * max / room, max);
        } else if (code == GUI_EV_TICK && ++held_ticks > REPEAT_AFTER) {
            step(&b, max);
        }
        return PANEL_TAKEN;
    }
    if (on_column(x, *y)) {
        /* GuiEngine takes the wheel on any dialog and does nothing with it */
        if (code == GUI_EV_WHEEL && !list_at(x, *y + offset)) {
            wheel(ev, max);
            return PANEL_TAKEN;
        }
        *y += pointer_shift = offset;
        return PANEL_PASS;
    }
    if (x < PANEL_W || x >= PANEL_W + BAR_W || *y < b.top || *y >= b.bottom)
        return PANEL_PASS;
    if (code == GUI_EV_WHEEL)
        wheel(ev, max);
    else if (code == GUI_EV_LEFT_DOWN)
        press(&b, *y, max);
    return PANEL_TAKEN;
}

int panel_pointer_shift(void) { return pointer_shift; }

int panel_bar_width(void) { return scroll_max() ? BAR_W : 0; }

/* where a line of a dialog of that type is on the screen */
int panel_shown_y(uint32_t type, int y)
{
    return scroll_max() && in_column(type) ? y - offset : y;
}

/* GfxEngine's GUI surfaces moved up and cut, for its blits of one frame */
static struct {
    uint32_t top, dest[4], src[4];
    uint8_t shown;
} kept[GFX_GUI_SURFACES];
static uint32_t moved;

static void keep_surface(uint32_t i)
{
    uint32_t r = GFX_GUI_RECT + GFX_GUI_RECT_SIZE * i, d = GFX_GUI_DEST + 16 * i, s = GFX_GUI_SRC + 16 * i;
    if (moved >> i & 1)
        return;
    moved |= 1u << i;
    kept[i].top = RD(r + 4), kept[i].shown = RB(GFX_GUI_SHOWN + i);
    for (uint32_t k = 0; k < 4; k++)
        kept[i].dest[k] = RD(d + 4 * k), kept[i].src[k] = RD(s + 4 * k);
}

/* to the right by screen pixels, cut at the screen's end: a blit off it fails */
static void inset_surface(uint32_t i, int by)
{
    uint32_t d = GFX_GUI_DEST + 16 * i, s = GFX_GUI_SRC + 16 * i;
    int x0 = (int)RD(d) + by, x1 = (int)RD(d + 8) + by, end = ui_scaled((int)RD(GFX_SCREEN_W));
    int s0 = (int)RD(s), s1 = (int)RD(s + 8);
    keep_surface(i);
    if (x0 >= end) {
        WB(GFX_GUI_SHOWN + i, 0);
        return;
    }
    if (x1 > end)
        s1 = s0 + (s1 - s0) * (end - x0) / (x1 - x0), x1 = end;
    if (s1 <= s0) {
        WB(GFX_GUI_SHOWN + i, 0);
        return;
    }
    WD(d, (uint32_t)x0);
    WD(d + 8, (uint32_t)x1);
    WD(s + 8, (uint32_t)s1);
}

static void move_surface(uint32_t i, int by, int from, int to)
{
    uint32_t r = GFX_GUI_RECT + GFX_GUI_RECT_SIZE * i, d = GFX_GUI_DEST + 16 * i, s = GFX_GUI_SRC + 16 * i;
    keep_surface(i);
    int top = (int)RD(r + 4) - by, bottom = (int)RD(r + 12) - by;
    int y0 = top > from ? top : from, y1 = bottom < to ? bottom : to;
    if (y1 <= y0) {
        WB(GFX_GUI_SHOWN + i, 0);
        return;
    }
    /* GfxEngine skips a surface whose top is below the screen */
    WD(r + 4, (uint32_t)y0);
    WD(d + 4, (uint32_t)ui_scaled(y0));
    WD(d + 12, (uint32_t)ui_scaled(y1));
    WD(s + 4, (uint32_t)(y0 - top));
    WD(s + 12, (uint32_t)(y1 - top));
}

/* the column below the minimap, cut to the lines under it; GuiEngine's tooltip, which it puts by
 * the pointer it saw, by as much as that was moved */
void panel_draw_begin(void)
{
    moved = 0;
    if (scroll_max()) {
        int h = gui_lines();
        for (uint32_t i = 0; i < GFX_GUI_SURFACES; i++)
            if (in_column(i) && RB(GFX_GUI_SHOWN + i))
                move_surface(i, offset, PANEL_TOP, h);
        if (pointer_shift && RB(GFX_GUI_SHOWN + GUI_TOOLTIP_SURFACE))
            move_surface(GUI_TOOLTIP_SURFACE, pointer_shift, 0, h);
    }
    for (uint32_t i = 0; panel_inset() && i < GFX_GUI_SURFACES; i++)
        if (RB(GFX_GUI_SHOWN + i) && surface_inset(i))
            inset_surface(i, ui_scaled(surface_inset(i)));
    /* the head's surface goes on below the minimap's rim with the first row of tabs, the column's */
    if (panel_inset() != column_inset())
        ddraw_split((int)RD(GFX_GUI_DEST + 16 * HEAD_SURFACE), (int)RD(GFX_GUI_DEST + 16 * HEAD_SURFACE + 4),
                    ui_scaled(HEAD_END), ui_scaled(column_inset()) - ui_scaled(panel_inset()));
    slide_blits(true);
}

/* the minimap on its way out and in the corner, over the panel: the dark ground, its picture and
 * the frame, whose gold is the rim the head has around it, with a dark line that sets it off from
 * the land. The frame is made again while it opens. */
#define FRAME_W (MAP_X + MINIMAP_W + 6)
#define FRAME_H (MAP_Y + MINIMAP_H + 6)
#define GROUND 0xff080808u      /* the picture's own where nothing is known */

static uint32_t head_pic[FRAME_H][FRAME_W];

static uint32_t rim_pixel(float u, float v, float open, float *distance)
{
    float left = frame_left(v, open), right = frame_right(v, open), lean = (1 - open) / 2;
    float flat = 1 / sqrtf(1 + lean * lean), dl = (left - u) * flat, dr = (u - right) * flat;
    float side = fmaxf(dl, dr), ends = fmaxf(MAP_Y - v, v - MAP_Y - MINIMAP_H);
    *distance = fmaxf(side, ends);
    if (side > ends)
        u += dl > dr ? frame_left(v, 0) - left : frame_right(v, 0) - right;
    else if (v < MAP_Y + MINIMAP_H / 2)     /* the gold goes on mirrored where the head has none */
        u = u < 108 ? 216 - u : u;
    else
        u = u > 172 ? 344 - u : u;
    int x = (int)floorf(u), y = (int)floorf(v);
    return x < 0 || y < 0 || x >= FRAME_W || y >= FRAME_H ? HEAD_KEY : head_pic[y][x];
}

static void draw_map(void)
{
    static uint32_t *rim, *ground, key;
    static int size[2];
    static float opened;
    uint32_t engine = RD(GFX_ENGINE), wrap = engine ? RD(engine + GFX_ENGINE_BACK) : 0, back, head;
    if (slid <= 0 || !wrap || !(back = RD(wrap + GFX_WRAPPED_SURFACE)) ||
        !(wrap = RD(engine + GFX_ENGINE_GUI + 4 * HEAD_SURFACE)) || !(head = RD(wrap + GFX_WRAPPED_SURFACE))) {
        ddraw_draw_held(-map_px(), map_dy());
        return;
    }
    int w = ui_scaled(FRAME_W), h = ui_scaled(FRAME_H);
    float open = swing();
    uint32_t sum = 0;
    for (int y = MAP_Y; y < MAP_Y + MINIMAP_H; y += 3)
        sum = sum * 31 + ddraw_pixel(head, MAP_X - 2 + (MAP_Y + MINIMAP_H - y) / 2, y);
    bool changed = !rim || size[0] != w || size[1] != h || key != sum || opened != open;
    if (!rim || size[0] != w || size[1] != h) {
        free(rim), free(ground);
        rim = malloc((size_t)w * h * 4), ground = malloc((size_t)w * h * 4);
        if (!rim || !ground)
            fatal("out of memory for the minimap's frame");
        key = ~sum;
    }
    if (key != sum)
        for (int y = 0; y < FRAME_H; y++)
            for (int x = 0; x < FRAME_W; x++)
                head_pic[y][x] = ddraw_pixel(head, x, y);
    size[0] = w, size[1] = h, key = sum, opened = open;
    float lines = 100.f / (float)ui_percent();
    for (int y = 0; changed && y < h; y++) {
        float v = ((float)y + 0.5f) * lines, left = frame_left(v, open), right = frame_right(v, open);
        bool end = v < MAP_Y + 6 || v > MAP_Y + MINIMAP_H - 6;
        for (int x = 0; x < w; x++) {
            float u = ((float)x + 0.5f) * lines, d;
            uint32_t *r = rim + y * w + x, *g = ground + y * w + x;
            *r = 0, *g = GROUND;
            if (!end && u > left + 6 && u < right - 6)
                continue;
            uint32_t c = rim_pixel(u, v, open, &d);
            *g = d < 1 ? GROUND : 0;
            if (d >= -MAP_RIM && d <= MAP_RIM + 1.2f)
                *r = d > MAP_RIM ? 0xff04182du : c == HEAD_KEY ? 0 : c;
        }
    }
    int x = ui_scaled(panel_inset()) - map_px(), y = map_dy();
    ddraw_overlay(6, back, x, y, w, h, ground, changed);
    ddraw_draw_held(-map_px(), y);
    ddraw_overlay(4, back, x, y, w, h, rim, changed);
}

static void draw_message(uint32_t back);

void panel_draw_end(void)
{
    ddraw_split(0, 0, 0, 0);
    slide_blits(false);
    draw_map();
    uint32_t engine = RD(GFX_ENGINE), wrap = engine ? RD(engine + GFX_ENGINE_BACK) : 0;
    if (wrap && RD(wrap + GFX_WRAPPED_SURFACE))
        draw_message(RD(wrap + GFX_WRAPPED_SURFACE));
    for (uint32_t i = 0; i < GFX_GUI_SURFACES; i++) {
        if (!(moved >> i & 1))
            continue;
        uint32_t d = GFX_GUI_DEST + 16 * i, s = GFX_GUI_SRC + 16 * i;
        WD(GFX_GUI_RECT + GFX_GUI_RECT_SIZE * i + 4, kept[i].top);
        WB(GFX_GUI_SHOWN + i, kept[i].shown);
        for (uint32_t k = 0; k < 4; k++)
            WD(d + 4 * k, kept[i].dest[k]), WD(s + 4 * k, kept[i].src[k]);
    }
    moved = 0;
}

/* The bar's picture in the panel's look: its stone with a gold rim, a dark groove framed in gold,
 * buttons with a gold pyramid and a gold capsule as the thumb. Lengths in GUI lines. */
/* signed distance to the side of a line through a and b, positive to the right of a to b */
static float side(float u, float v, float ax, float ay, float bx, float by)
{
    float ex = bx - ax, ey = by - ay;
    return ((u - ax) * ey - (v - ay) * ex) / sqrtf(ex * ex + ey * ey);
}

static uint32_t *pic;
static int pic_size, pic_key[7];

/* a button's frame, face and pyramid, pointing up or down */
static Rgb button(Rgb c, float u, float v, float y0, bool up, bool pressed)
{
    float y1 = y0 + BUTTON_H - 1, f = up ? v : 2 * y0 + BUTTON_H - 1 - v;
    c = over(c, (Rgb){45, 28, 4}, box(u, v, 1.5f, y0, 15.5f, y1, 1.2f));
    bool lit = (u - 1.5f) + (v - y0) < (15.5f - u) + (y1 - v);
    c = over(c, lit != pressed ? (Rgb){245, 205, 95} : (Rgb){150, 98, 12}, box(u, v, 2.3f, y0 + 0.8f, 14.7f, y1 - 0.8f, 0.8f));
    Rgb face = mix((Rgb){82, 84, 68}, (Rgb){42, 44, 34}, (v - y0) / (BUTTON_H - 1));
    c = over(c, pressed ? scale(face, 0.7f) : face, box(u, v, 3.6f, y0 + 2.1f, 13.4f, y1 - 2.1f, 0.5f));
    /* in the button's own lines, the pyramid's tip at the top */
    float top = y0 + 3.4f + (pressed ? 0.5f : 0), base = y0 + 11.2f + (pressed ? 0.5f : 0);
    float d = fmaxf(f - base, fmaxf(side(u, f, 4.4f, base, 8.5f, top), side(u, f, 8.5f, top, 12.6f, base)));
    Rgb gold = u < 8.5f ? (Rgb){252, 220, 120} : (Rgb){196, 140, 30};
    if (f > base - 1.3f)
        gold = (Rgb){150, 100, 15};
    c = over(c, (Rgb){60, 38, 4}, d - 0.5f);
    return over(c, pressed ? scale(gold, 0.85f) : gold, d + 0.3f);
}

static Rgb thumb(Rgb c, float u, float v, float t0, float t1, bool held_now)
{
    float body = box(u, v, 3.4f, t0 + 2.2f, 13.6f, t1 - 2.2f, 4.6f);
    float knobs = fminf(box(u, v, 6.5f, t0 + 0.2f, 10.5f, t0 + 3, 1.4f), box(u, v, 6.5f, t1 - 3, 10.5f, t1 - 0.2f, 1.4f));
    float d = fminf(body, knobs);
    c = over(c, scale(c, 0.55f), fminf(box(u - 0.7f, v - 0.8f, 3.4f, t0 + 2.2f, 13.6f, t1 - 2.2f, 4.6f), knobs));
    /* a cylinder lit from the upper left, engraved, with a collar near each end */
    float s = (u - 7.6f) / 5.1f, light = clamp01(1 - s * s);
    Rgb gold = mix((Rgb){92, 56, 0}, (Rgb){206, 148, 18}, light * 1.6f);
    gold = mix(gold, (Rgb){255, 228, 120}, (light - 0.75f) * 3);
    float engraving = noise(u * 1.5f + 3, (v - t0) * 1.1f), grain = noise(u * 3.1f, (v - t0) * 3.1f);
    gold = scale(gold, (1 - 0.45f * clamp01((engraving - 0.5f) * 4)) * (0.9f + 0.2f * grain) * (held_now ? 1.1f : 1));
    float collar = fminf(fabsf(v - (t0 + 5)), fabsf(v - (t1 - 5)));
    gold = mix(gold, (Rgb){90, 54, 0}, 1 - collar / 0.7f);
    gold = mix(gold, (Rgb){80, 48, 0}, (d + 1.1f) / 1.1f);
    c = over(c, (Rgb){55, 32, 2}, d);
    return over(c, gold, d + 0.6f);
}

/* the picture for the bar, made again only when it changes; true when it did */
static bool paint(const Bar *b, int w, int h)
{
    int key[7] = {w, h, b->track_top - b->top, b->thumb_top - b->top, b->thumb_bottom - b->top, held, ui_percent()};
    if (pic && !memcmp(key, pic_key, sizeof key))
        return false;
    if (w * h > pic_size) {
        free(pic);
        if (!(pic = malloc((size_t)w * h * 4)))
            fatal("out of memory for the side panel's bar");
        pic_size = w * h;
    }
    memcpy(pic_key, key, sizeof key);
    float len = (float)(b->bottom - b->top), su = (float)BAR_W / (float)w, sv = len / (float)h;
    float t0 = (float)(b->thumb_top - b->top), t1 = (float)(b->thumb_bottom - b->top);
    edge_px = 1 / su;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            float u = ((float)x + 0.5f) * su, v = ((float)y + 0.5f) * sv;
            float grain = 0.6f * noise(u * 0.9f, v * 0.9f) + 0.4f * noise(u * 2.3f + 17, v * 2.3f);
            Rgb c = mix((Rgb){72, 52, 28}, (Rgb){158, 128, 86}, grain);
            /* the gold rim at the right, as the panel's own edge */
            c = over(c, mix((Rgb){247, 186, 16}, (Rgb){150, 90, 8}, fabsf(u - 18.1f) / 1.1f), box(u, v, 17, -1, 19.2f, len + 1, 0));
            c = over(c, (Rgb){60, 36, 6}, 19.2f - u);
            /* the groove under the thumb, framed in gold */
            float g0 = BUTTON_H - 1.0f, g1 = len - BUTTON_H + 1;
            c = over(c, (Rgb){50, 30, 5}, box(u, v, 2.8f, g0, 14.2f, g1, 0.8f));
            c = over(c, u < 8.5f ? (Rgb){230, 175, 50} : (Rgb){160, 105, 15}, box(u, v, 3.4f, g0, 13.6f, g1, 0.6f));
            Rgb groove = mix((Rgb){20, 20, 18}, (Rgb){46, 46, 42}, fminf((u - 4.4f) / 1.2f, (v - g0) / 1.5f));
            c = over(c, groove, box(u, v, 4.4f, g0, 12.6f, g1, 0.4f));
            c = thumb(c, u, v, t0, t1, held == HELD_THUMB);
            c = button(c, u, v, 0, true, held == HELD_UP);
            c = button(c, u, v, len - BUTTON_H, false, held == HELD_DOWN);
            pic[y * w + x] = (uint32_t)lroundf(clamp01(c.r / 255) * 255) | (uint32_t)lroundf(clamp01(c.g / 255) * 255) << 8 |
                             (uint32_t)lroundf(clamp01(c.b / 255) * 255) << 16 | 0xff000000u;
        }
    return true;
}

/* drawn before the GUI, so the column's dialogs that reach over it (the boxes beside the menu,
 * the wide menus) and the message window stay on top */
void panel_draw_bar(void)
{
    int max = scroll_max();
    uint32_t engine = RD(GFX_ENGINE), wrap = engine ? RD(engine + GFX_ENGINE_BACK) : 0, back;
    if (!max || !wrap || !(back = RD(wrap + GFX_WRAPPED_SURFACE)))
        return;
    Bar b = bar_for(max);
    int x = ui_scaled(PANEL_W + column_inset()), y = ui_scaled(b.top), w = ui_scaled(PANEL_W + BAR_W) - ui_scaled(PANEL_W), h = ui_scaled(b.bottom) - y;
    if (w <= 0 || h <= 0)
        return;
    bool changed = paint(&b, w, h);     /* first: it may make another pic */
    ddraw_overlay(0, back, x - (slid > 0 ? slide_px() : 0), y, w, h, pic, changed);
}

/* The stone beside the head: pieces of the panel's own free stone (between the icons and the
 * minimap, whatever the people's set looks like) laid over each other with soft edges; and the
 * rim under the head's end. */
#define STONE_TOP 84
#define STONE_END 150
#define PIECE 16
#define PIECE_STEP 11
static int stone_width(int y) { return 48 - (y - STONE_TOP) / 2; }

static uint32_t *stone_picture(uint32_t head, int in, int lines, int w, int h)
{
    float *sum = malloc((size_t)(in * lines) * 4 * sizeof *sum);
    uint32_t *out = malloc((size_t)w * h * 4);
    if (!sum || !out)
        fatal("out of memory for the side panel's edge");
    memset(sum, 0, (size_t)(in * lines) * 4 * sizeof *sum);
    for (int py = -4; py < lines; py += PIECE_STEP)
        for (int px = -4; px < in; px += PIECE_STEP) {
            /* a place in the free stone, mirrored or not, by the piece's place */
            int sy = STONE_TOP + (int)(lattice(px, py) * (STONE_END - STONE_TOP - PIECE));
            int sx = (int)(lattice(py + 7, px) * (float)(stone_width(sy + PIECE) - PIECE));
            bool flip = lattice(px + 3, py + 5) > 0.5f;
            for (int y = 0; y < PIECE; y++)
                for (int x = 0; x < PIECE; x++) {
                    int tx = px + x, ty = py + y;
                    if (tx < 0 || ty < 0 || tx >= in || ty >= lines)
                        continue;
                    uint32_t c = ddraw_pixel(head, sx + (flip ? PIECE - 1 - x : x), sy + y);
                    int ex = x < PIECE - 1 - x ? x : PIECE - 1 - x, ey = y < PIECE - 1 - y ? y : PIECE - 1 - y;
                    float k = clamp01((float)(ex + 1) / 5) * clamp01((float)(ey + 1) / 5), *t = sum + 4 * (ty * in + tx);
                    t[0] += k * (float)(c & 255), t[1] += k * (float)(c >> 8 & 255), t[2] += k * (float)(c >> 16 & 255);
                    t[3] += k;
                }
        }
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            const float *t = sum + 4 * (y * lines / h * in + x * in / w);
            float k = t[3] > 0 ? 1 / t[3] : 0;
            out[y * w + x] = (uint32_t)(t[0] * k) | (uint32_t)(t[1] * k) << 8 | (uint32_t)(t[2] * k) << 16 | 0xff000000u;
        }
    free(sum);
    return out;
}

/* a golden frame with an arrow, which points where the panel goes */
static void draw_grip(uint32_t back)
{
    static uint32_t *grip;
    static int size[2];
    static bool out;
    int w = ui_scaled(GRIP_W), h = ui_scaled(GRIP_H);
    bool changed = !grip || size[0] != w || size[1] != h || out != hidden;
    if (changed) {
        free(grip);
        if (!(grip = malloc((size_t)w * h * 4)))
            fatal("out of memory for the side panel's grip");
        size[0] = w, size[1] = h, out = hidden;
        edge_px = (float)w / GRIP_W;
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                float u = ((float)x + 0.5f) / edge_px, v = ((float)y + 0.5f) / edge_px;
                Rgb c = {45, 28, 4};
                c = over(c, u + v < GRIP_H ? (Rgb){245, 205, 95} : (Rgb){150, 98, 12}, box(u, v, -5, 1, GRIP_W - 1, GRIP_H - 1, 2));
                Rgb face = mix((Rgb){82, 84, 50}, (Rgb){52, 54, 32}, v / GRIP_H);
                c = over(c, scale(face, 0.85f + 0.3f * noise(u * 0.7f, v * 0.7f)), box(u, v, -5, 3, GRIP_W - 3, GRIP_H - 3, 1));
                float a = out ? u : GRIP_W - 2 - u, d = fmaxf((fabsf(v - GRIP_H / 2.f) - (16 - a)) * 0.7f, 5 - a);
                c = over(c, (Rgb){60, 38, 4}, d - 1);
                c = over(c, v < GRIP_H / 2.f ? (Rgb){252, 220, 120} : (Rgb){196, 140, 30}, d);
                grip[y * w + x] = (uint32_t)(clamp01(c.r / 255) * 255) | (uint32_t)(clamp01(c.g / 255) * 255) << 8 |
                                  (uint32_t)(clamp01(c.b / 255) * 255) << 16 | 0xff000000u;
            }
        memset(pic_key, 0, sizeof pic_key);     /* the bar's picture sets edge_px for itself */
    }
    ddraw_overlay(3, back, grip_px(), ui_scaled(grip_y()), w, h, grip, changed);
}

/* The envelope lies on a piece of stone and grass that ends hard on the map: with a golden rim it is a button. */
static void draw_rim(uint32_t back, const Rect *r)
{
    static uint32_t *rim;
    static int w, h;
    int n = ui_scaled(r->x1 - r->x0), m = ui_scaled(r->y1 - r->y0);
    bool changed = n != w || m != h;
    if (changed) {
        free(rim);
        w = n, h = m, rim = calloc((size_t)w * h, 4);
        if (!rim)
            fatal("out of memory for the message window's rim");
        edge_px = (float)ui_percent() / 100;
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                float u = ((float)x + 0.5f) / edge_px, v = ((float)y + 0.5f) / edge_px, W = (float)w / edge_px, H = (float)h / edge_px;
                float in = fminf(fminf(u, v), fminf(W - u, H - v));
                if (in < 2.5f)
                    rim[y * w + x] = opaque(in < 0.7f || in > 1.9f ? (Rgb){45, 28, 4} : u < 2.5f || v < 2.5f ? (Rgb){245, 205, 95} : (Rgb){176, 122, 26});
            }
        memset(pic_key, 0, sizeof pic_key);     /* the bar's picture sets edge_px for itself */
    }
    ddraw_overlay(7, back, ui_scaled(r->x0), ui_scaled(r->y0), w, h, rim, changed);
}

/* the envelope and the cross at a finger's size over the game's own (near_message) */
static void draw_message(uint32_t back)
{
    static uint32_t *letter, *cross, key;
    static bool letter_new, cross_new;
    static int size;
    Rect r;
    uint32_t engine = RD(GFX_ENGINE), wrap = RD(engine + GFX_ENGINE_GUI + 4 * MESSAGE_SURFACE), pic;
    if (!RB(GFX_GUI_SHOWN + MESSAGE_SURFACE) || !open_dialog(MESSAGE_SURFACE, &r) || !wrap ||
        !(pic = RD(wrap + GFX_WRAPPED_SURFACE)))
        return;
    if (!panel_inset()) {
        if (r.x1 - r.x0 <= MESSAGE_CLOSED_W)
            draw_rim(back, &r);
        return;
    }
    int in = surface_inset(MESSAGE_SURFACE), n = ui_scaled(LETTER_W), m = ui_scaled(CLOSE_W);
    if (size != n) {
        free(letter), free(cross);
        letter = malloc((size_t)n * n * 4), cross = malloc((size_t)m * m * 4);
        if (!letter || !cross)
            fatal("out of memory for the message window's buttons");
        size = n, letter_new = cross_new = true;
    }
    edge_px = (float)ui_percent() / 100;
    if (r.x1 - r.x0 > MESSAGE_CLOSED_W) {
        for (int y = 0; cross_new && y < m; y++)
            for (int x = 0; x < m; x++) {
                float u = ((float)x + 0.5f) / edge_px, v = ((float)y + 0.5f) / edge_px, h = CLOSE_W / 2.f;
                Rgb c = {45, 28, 4};
                c = over(c, u + v < CLOSE_W ? (Rgb){245, 205, 95} : (Rgb){150, 98, 12}, box(u, v, 1, 1, CLOSE_W - 1, CLOSE_W - 1, 2));
                Rgb face = mix((Rgb){82, 84, 50}, (Rgb){52, 54, 32}, v / CLOSE_W);
                c = over(c, scale(face, 0.85f + 0.3f * noise(u * 0.7f, v * 0.7f)), box(u, v, 3, 3, CLOSE_W - 3, CLOSE_W - 3, 1));
                float p = fabsf(u - h), q = fabsf(v - h);
                float d = fmaxf(fabsf(p - q) * 0.707f - 2.6f, fmaxf(p, q) - 10);
                c = over(c, (Rgb){60, 38, 4}, d - 1);
                c = over(c, v < h ? (Rgb){252, 220, 120} : (Rgb){196, 140, 30}, d);
                cross[y * m + x] = opaque(c);
            }
        ddraw_overlay(8, back, ui_scaled(r.x1 + in - CLOSE_W), ui_scaled(r.y0 - CLOSE_UP), m, m, cross, cross_new);
        cross_new = false;
        memset(pic_key, 0, sizeof pic_key);
        return;
    }
    uint32_t sum = 0;
    int w = r.x1 - r.x0, h = r.y1 - r.y0;
    for (int y = 0; y < h; y += 2)
        for (int x = y / 2 % 2; x < w; x += 2)
            sum = sum * 31 + ddraw_pixel(pic, x, y);
    bool changed = letter_new || key != sum;
    key = sum, letter_new = false;
    for (int y = 0; changed && y < n; y++)
        for (int x = 0; x < n; x++) {
            float u = ((float)x + 0.5f) / edge_px, v = ((float)y + 0.5f) / edge_px;
            int sx = (int)floorf((u - LETTER_W / 2.f) / 1.5f + (float)w / 2), sy = (int)floorf((v - LETTER_W / 2.f) / 1.5f + (float)h / 2);
            Rgb c = {45, 28, 4};
            c = over(c, u + v < LETTER_W ? (Rgb){245, 205, 95} : (Rgb){150, 98, 12}, box(u, v, 1, 1, LETTER_W - 1, LETTER_W - 1, 2));
            letter[y * n + x] = box(u, v, 3, 3, LETTER_W - 3, LETTER_W - 3, 0) < 0 && sx >= 0 && sy >= 0 && sx < w && sy < h
                                    ? ddraw_pixel(pic, sx, sy) | 0xff000000u : opaque(c);
        }
    ddraw_overlay(7, back, ui_scaled(r.x0 + in), ui_scaled(r.y1 - LETTER_W), n, n, letter, changed);
    memset(pic_key, 0, sizeof pic_key);
}

/* the head's hole goes dark when the minimap leaves it: the land would flash through */
static void draw_hole(uint32_t back)
{
    static uint32_t *hole;
    static int size[2];
    int w = ui_scaled(MAP_X + MINIMAP_W + 6), h = ui_scaled(MAP_Y + MINIMAP_H + 6);
    bool changed = !hole || size[0] != w || size[1] != h;
    if (changed) {
        free(hole);
        if (!(hole = malloc((size_t)w * h * 4)))
            fatal("out of memory for the minimap's hole");
        size[0] = w, size[1] = h;
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++)
                hole[y * w + x] = map_edge((float)(x * 100 / ui_percent()), (float)(y * 100 / ui_percent())) < 2 ? 0xff080b10u : 0;
    }
    ddraw_overlay(5, back, ui_scaled(panel_inset()) - slide_px(), 0, w, h, hole, changed);
}

void panel_draw_room(void)
{
    if (panel_hides()) {
        uint32_t engine = RD(GFX_ENGINE), wrap = engine ? RD(engine + GFX_ENGINE_BACK) : 0;
        if (wrap && RD(wrap + GFX_WRAPPED_SURFACE)) {
            draw_grip(RD(wrap + GFX_WRAPPED_SURFACE));
            if (slid > 0)
                draw_hole(RD(wrap + GFX_WRAPPED_SURFACE));
        }
    }
    static uint32_t *stone, *rim, key[4];
    int in = panel_inset(), column = column_inset(), lines = HEAD_END;
    uint32_t engine = RD(GFX_ENGINE), wrap = engine ? RD(engine + GFX_ENGINE_BACK) : 0, back, head;
    if (!in || !wrap || !(back = RD(wrap + GFX_WRAPPED_SURFACE)) || !RB(GFX_GUI_SHOWN + HEAD_SURFACE) ||
        !(wrap = RD(engine + GFX_ENGINE_GUI + 4 * HEAD_SURFACE)) || !(head = RD(wrap + GFX_WRAPPED_SURFACE)))
        return;
    /* beside the column too when it moved */
    int scrolled = scroll_max() ? offset : 0;
    for (uint32_t t = 0; column && t < GUI_DIALOG_TYPES; t++) {
        Rect r;
        if (in_column(t) && open_dialog(t, &r) && r.x0 == 0 && r.y1 - scrolled > lines)
            lines = r.y1 - scrolled;
    }
    lines = lines < gui_lines() ? lines : gui_lines();
    uint32_t sum = 0;
    for (int y = STONE_TOP; y < STONE_END; y += 3)
        for (int x = 0; x < stone_width(y); x += 3)
            sum = sum * 31 + ddraw_pixel(head, x, y);
    int w = ui_scaled(in), h = ui_scaled(lines), rw = ui_scaled(PANEL_W + in) - ui_scaled(PANEL_W), rh = ui_scaled(4);
    uint32_t now[4] = {sum, (uint32_t)w, (uint32_t)h, (uint32_t)ui_percent()};
    bool changed = memcmp(now, key, sizeof key) != 0;
    if (changed) {
        memcpy(key, now, sizeof key);
        free(stone), free(rim);
        stone = stone_picture(head, in, lines, w, h);
        if (!(rim = malloc((size_t)rw * rh * 4)))
            fatal("out of memory for the side panel's edge");
        /* gold over a dark line, as the panel's right edge */
        static const uint32_t gold[4] = {0xff0a3c5au, 0xff30c8fau, 0xff1088c8u, 0xff041828u};
        for (int y = 0; y < rh; y++)
            for (int x = 0; x < rw; x++)
                rim[y * rw + x] = gold[y * 4 / rh];
    }
    ddraw_overlay(1, back, slid > 0 ? -slide_px() : 0, 0, w, h, stone, changed);
    if (!column)
        ddraw_overlay(2, back, ui_scaled(PANEL_W) - (slid > 0 ? slide_px() : 0), ui_scaled(HEAD_END), rw, rh, rim, changed);
}

/* The small view moves with its box and is cut to the screen for one frame: a blit off it makes
 * GfxEngine start again every frame. */
static uint32_t view_x, view_y, view_w, view_h;

/* The small view shows what is clicked on the map, else the middle of the screen, larger or smaller by its
 * magnifiers. The game's crosshair button goes on working: a place chosen with it stays until the next click. */
static void follow_selection(void)
{
    static uint32_t last;
    uint32_t begin = RD(SELECTION_BEGIN), id = begin && RD(SELECTION_END) > begin ? RW(begin) : 0;
    uint32_t object = id && RD(MAP_HANDLER) ? RD(MAP_OBJECTS + id * 4) : 0;
    static int mine[2], x, y;
    if (id == last) {
        if (object || RW(CAMERA_OBJECT) || (((int)RD(CAMERA_PLACE_X) != mine[0] || (int)RD(CAMERA_PLACE_Y) != mine[1]) && RD(CAMERA_PLACE_X)))
            return;
        if (world_middle(&x, &y))
            WD(CAMERA_PLACE_X, mine[0] = x), WD(CAMERA_PLACE_Y, mine[1] = y);
        return;
    }
    last = id;
    if (!object) {
        WW(CAMERA_OBJECT, 0);
        WD(CAMERA_OBJECT_ID, 0);
        mine[0] = (int)RD(CAMERA_PLACE_X), mine[1] = (int)RD(CAMERA_PLACE_Y);
        return;
    }
    bool settler = RD(object) != VT_BUILDING;
    WW(CAMERA_OBJECT, settler ? id : 0);
    WD(CAMERA_OBJECT_ID, settler ? RD(object + 4) : 0);
    WD(CAMERA_PLACE_X, RD(object + OBJ_PLACE) & 0xffff);
    WD(CAMERA_PLACE_Y, RD(object + OBJ_PLACE) >> 16);
}

/* the game puts what it shows into the middle of 174 by 190 pixels, whatever the interface's size */
MOD_REPLACE(FN_CAMERA_POSITION)
{
    int wider = (int)RD(CAMERA_W) - 174, taller = (int)RD(CAMERA_H) - 190;
    if (wider > 0)
        WD(ESP + 8, ARG(1) - (uint32_t)(wider / 2));
    if (taller > 0)
        WD(ESP + 12, ARG(2) - (uint32_t)(taller / 2));
    MOD_ORIGINAL(FN_CAMERA_POSITION);
}

/* the wheel over the small view does what its three magnifiers do */
bool panel_view_wheel(uint32_t ev)
{
    static const uint32_t sizes[] = {10, 24, 48};       /* the buttons' own */
    if (RD(ev) != GUI_EV_WHEEL || !RD(MAP_HANDLER) || (int)RD(CAMERA_W) <= 0 || slid > 0)
        return false;
    int x = (int16_t)RD(ev + GUI_EV_POINTER) - (int)RD(CAMERA_X), y = (int16_t)(RD(ev + GUI_EV_POINTER) >> 16) - (int)RD(CAMERA_Y);
    if (scrolling)
        x -= ui_scaled(column_inset()), y += scroll_max() ? ui_scaled(offset) : 0;
    if (x < 0 || y < 0 || x >= (int)RD(CAMERA_W) || y >= (int)RD(CAMERA_H))
        return false;
    int i = 0, by = (int16_t)(RD(ev + GUI_EV_WPARAM) >> 16);
    while (i < 2 && sizes[i] < RD(CAMERA_SIZE))
        i++;
    i += (by > 0 && i < 2) - (by < 0 && i > 0);
    CPU saved = cpu;
    WD(CAMERA_SIZE, sizes[i]);
    PUSH32(sizes[i] << 16);
    PUSH32(RD(GAME_GFX));
    guest_call(RD(IMP_CAMERA_SIZE));
    cpu = saved;
    return true;
}

static int view_at[4];

void panel_view_rect(int at[4]) { memcpy(at, view_at, sizeof view_at); }

static void keep_rect(void)
{
    for (uint32_t i = 0; i < 4; i++)
        view_at[i] = (int)RD(CAMERA_X + i * 4);
}

void panel_view_begin(void)
{
    follow_selection();
    keep_rect();
    if (!scrolling)
        return;
    view_x = RD(CAMERA_X), view_y = RD(CAMERA_Y), view_w = RD(CAMERA_W), view_h = RD(CAMERA_H);
    int y = (int)view_y - (scroll_max() ? ui_scaled(offset) : 0), h = (int)view_h;
    int top = scroll_max() ? ui_scaled(PANEL_TOP) : 0, bottom = (int)RD(GFX_SCREEN_H);
    if (y + h > bottom)
        h = bottom - y;
    WD(CAMERA_X, view_x + (uint32_t)ui_scaled(column_inset()));
    WD(CAMERA_Y, (uint32_t)y);
    WD(CAMERA_H, (uint32_t)(h > 0 ? h : 0));
    if (h <= 0 || y < top || slid > 0)
        WD(CAMERA_W, 0);
    keep_rect();
}

void panel_view_end(void)
{
    if (!scrolling)
        return;
    WD(CAMERA_X, view_x);
    WD(CAMERA_Y, view_y);
    WD(CAMERA_W, view_w);
    WD(CAMERA_H, view_h);
}

/* A point of the frame on the game's GUI, where a touch drag holds the left button: the menus, a
 * shown GUI surface but the tooltip, the scrolling column and its bar */
static bool gui_at(int x, int y)
{
    if (!RD(MAP_HANDLER))
        return true;
    x = x * 100 / ui_percent(), y = y * 100 / ui_percent();
    int to_x, to_y;
    if (peace_at(x, y) || near_message(x, y, &to_x, &to_y))
        return true;
    if (slid > 0 && !caught) {
        for (uint32_t i = 0; i < GFX_GUI_SURFACES; i++)
            if (!(SLIDING >> i & 1) && surface_at(i, x, y))
                return true;
        return on_grip(x, y) || on_map(x, y) || catches(x, y);
    }
    if (panel_hides() && on_grip(x, y))
        return true;
    if ((x -= inset_at(x, y)) < 0)
        return true;
    if (scroll_max() && x < PANEL_W + BAR_W && y < gui_lines())
        return true;
    for (uint32_t i = 0; i < GFX_GUI_SURFACES; i++) {
        uint32_t r = GFX_GUI_RECT + GFX_GUI_RECT_SIZE * i;
        if (i != GUI_TOOLTIP_SURFACE && RB(GFX_GUI_SHOWN + i) && x >= (int)RD(r) && y >= (int)RD(r + 4) &&
            x < (int)RD(r + 8) && y < (int)RD(r + 12))
            return true;
    }
    return false;
}

static void init(void) { video_gui_test(gui_at); }

MOD("whole_panel", init);
