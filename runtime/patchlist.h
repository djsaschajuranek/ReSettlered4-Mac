/* The patches a player can switch, keys in settings.ini (or --set key=0/1); off, a patch
 * falls through to the original function and the game is as it shipped. */
#ifndef S4R_PATCHLIST_H
#define S4R_PATCHLIST_H

#include "mod.h"

typedef enum {
    P_SOFTWARE_RENDER,
    P_DRAG_SCROLL,
    P_DRAG_BOARD,
    P_KEYBOARD_SCROLL,
    P_MIDDLE_SCROLL,
    P_SKIP_INTRO,
    P_WHEEL_ZOOM,
    P_WHOLE_PANEL,
    P_PANEL_SCROLL,
    P_MAP_UNDER_PANEL,
    P_SHARP_SCALING,
    P_FINE_FILTER,
    P_SMOOTH_FIGURES,
    P_SHARP_PIXELS,
    P_DAY_NIGHT,
    P_SEASONS,
    P_WEATHER,
    P_NATURE,
    P_VILLAGE,
    P_HIDE_PANEL,
    P_TOUCH_REACH,
    P_COUNT
} PatchId;

/* Where the launcher's Patches page lists a patch: comfort on the page,
 * technical switches under Settings */
typedef enum {
    PATCH_COMFORT,
    PATCH_TECH,
} PatchGroup;

typedef struct {
    const char *key;
    int fallback;               /* the value when settings.ini has none */
    PatchGroup group;
    bool at_start;              /* read only as the game starts: switched in the game, it needs a restart */
} PatchDef;

static const PatchDef patch_defs[P_COUNT] = {
    /* the game's own software renderer for landscape and objects; off, the card draws
     * the Direct3D path when SDL_GPU finds one (patches/s4/render.c) */
    [P_SOFTWARE_RENDER] = {"software_render", 0, PATCH_TECH},
    /* scrolling by dragging with the right button also when scrolling at
     * the screen border is on (patches/s4/scroll.c) */
    [P_DRAG_SCROLL] = {"drag_scroll", 1, PATCH_COMFORT},
    /* the right button grabs the map, as in ReSettlered II: the map
     * follows the pointer, which stays free (patches/s4/scroll.c) */
    [P_DRAG_BOARD] = {"drag_board", 1, PATCH_COMFORT},
    /* the arrow keys put the pointer the game sees at the screen edge, so its
     * own scrolling at the screen border runs (runtime/win32/window.c) */
    [P_KEYBOARD_SCROLL] = {"keyboard_scroll", 1, PATCH_COMFORT},
    /* the middle button sends the right button's messages, so it grabs the map
     * like the right one (runtime/win32/window.c) */
    [P_MIDDLE_SCROLL] = {"middle_scroll", 1, PATCH_COMFORT},
    /* none of the startup videos (both logos and S4.bik), straight to the
     * main menu (patches/s4/intro.c) */
    [P_SKIP_INTRO] = {"skip_intro", 0, PATCH_COMFORT, true},
    /* the game's wheel zoom also for parts of a notch, at once: a pinch on Android
     * (patches/s4/zoom.c) */
    [P_WHEEL_ZOOM] = {"wheel_zoom", 1, PATCH_COMFORT},
    /* with panel_scroll off, the side panel opens a box only where the screen holds it whole,
     * at any height and interface size; the game's own tests cut boxes off between 600, 768
     * and 1024 lines (patches/s4/panel.c) */
    [P_WHOLE_PANEL] = {"whole_panel", 1, PATCH_COMFORT},
    /* the side panel opens all its boxes on a screen shorter than its 1024 lines and scrolls
     * below the minimap, by a bar beside it and the wheel (patches/s4/panel.c) */
    [P_PANEL_SCROLL] = {"panel_scroll", 0, PATCH_COMFORT},
    /* the map also under and below the side panel, which ends at line 1024; off, the strip
     * below it stays black (patches/s4/uiscale.c) */
    [P_MAP_UNDER_PANEL] = {"map_under_panel", 1, PATCH_COMFORT},
    /* an enlarged blit (the GUI above 100 %, the minimap's picture) as sharp bilinear: every
     * source pixel the same size, blended only along its edges; off, nearest neighbour
     * (runtime/win32/ddraw.c) */
    [P_SHARP_SCALING] = {"sharp_scaling", 1, PATCH_COMFORT},
    /* enlarged textures of the map (landscape, buildings, settlers) through a Catmull-Rom filter
     * in place of bilinear: crisper, without steps; Metal only (runtime/gpu.c, tl_fine_msl.h) */
    [P_FINE_FILTER] = {"fine_filter", 1, PATCH_COMFORT},
    /* with fine_filter, enlarged settlers and buildings get smooth edges in place of steps (xBR);
     * the landscape would turn blotchy; Metal only (runtime/gpu.c, tl_fine_msl.h) */
    [P_SMOOTH_FIGURES] = {"smooth_figures", 1, PATCH_COMFORT},
    /* the map's pictures at twice their size with clean pixels, by a small network; needs Metal like
     * the five below, elsewhere all of them do nothing (runtime/sharp.c) */
    [P_SHARP_PIXELS] = {"sharp_pixels", 1, PATCH_COMFORT},
    /* day and night by the game's clock, light in windows, torches (patches/s4/world.c) */
    [P_DAY_NIGHT] = {"day_night", 1, PATCH_COMFORT},
    /* spring, summer, autumn and winter, a day each (patches/s4/world.c) */
    [P_SEASONS] = {"seasons", 1, PATCH_COMFORT},
    /* rain, snow, mist and the shadows of clouds (patches/s4/world.c) */
    [P_WEATHER] = {"weather", 1, PATCH_COMFORT},
    /* trees in the wind, water with foam, birds, flowers (patches/s4/world.c) */
    [P_NATURE] = {"living_nature", 1, PATCH_COMFORT},
    /* animals in the villages, washing lines, trodden paths, traces of fights (patches/s4/world.c) */
    [P_VILLAGE] = {"village_life", 1, PATCH_COMFORT},
    /* the side panel slides out at the left after ten seconds without a touch and leaves a grip
     * that brings it back; on by default on a phone's small screen (patches/s4/panel.c) */
    [P_HIDE_PANEL] = {"hide_panel", 0, PATCH_COMFORT},
    /* a touch just beside a small button of the game's GUI means it (patches/s4/reach.c) */
    [P_TOUCH_REACH] = {"touch_reach", 0, PATCH_TECH},
};

/* The chosen size (0, the game's own mode) and how it is shown (patches/s4/display.c,
 * always on like patches/s4/objects.c: no switches, the game needs them on a modern screen) */
#define SET_DISPLAY_WIDTH "display_width"
#define SET_DISPLAY_HEIGHT "display_height"
#define SET_DISPLAY_MODE "display_mode"
enum { DISPLAY_FULLSCREEN, DISPLAY_BORDERLESS, DISPLAY_WINDOW };
/* -1, the window keeps the size it opened with */
#if defined(__APPLE__)
#define DEFAULT_DISPLAY_MODE DISPLAY_BORDERLESS
bool video_retina(void);        /* video.c: the window has two pixels to a point */
#else
#define DEFAULT_DISPLAY_MODE -1
#endif

/* the in-game GUI's size in percent, 100 to 200; the map stays at the screen's own size
 * (patches/s4/uiscale.c) */
#define SET_UI_SCALE "ui_scale"
#if defined(__ANDROID__)
#define DEFAULT_UI_SCALE 200
#elif defined(__APPLE__)
#define DEFAULT_UI_SCALE (video_retina() ? 200 : 100)
#else
#define DEFAULT_UI_SCALE 100
#endif

/* the map's zoom when a game starts, in percent of the game's own (patches/s4/zoom.c) */
#define SET_START_ZOOM "start_zoom"
#if defined(__APPLE__)
#define DEFAULT_START_ZOOM (video_retina() ? 150 : 100)
#else
#define DEFAULT_START_ZOOM 100
#endif

/* the game's text language, an index of Txt/S4_Texts.dat<n>; unset or -1 is
 * the copy's own (patches/s4/language.c) */
#define SET_GAME_LANGUAGE "game_language"

/* the frame rate and frame times in the game window's top left corner (video.c) */
#define SET_SHOW_FPS "show_fps"
/* the game window waits for the display's refresh, against tearing; on unless switched off (video.c) */
#define SET_VSYNC "vsync"
#define SET_DISCORD "discord"

/* patches/s4/uiscale.c: the scale in force (the setting, as far as the screen holds the GUI),
 * and a length of the GUI's picture on the screen */
int ui_percent(void);
int ui_percent_for(int w, int h);
int ui_scaled(int v);

/* patches/s4/panel.c for uiscale.c: the scrolled column around GfxEngine's GUI blits and its
 * small view, and a GuiEngine event with the pointer in GUI lines (y moved into the column) */
typedef enum {
    PANEL_PASS,                 /* on to GuiEngine */
    PANEL_TAKEN,                /* the panel's: neither GuiEngine nor the map gets it */
} PanelPointer;
bool panel_scrolling(void);
void panel_draw_bar(void);
void panel_draw_begin(void);
void panel_draw_end(void);
void panel_view_begin(void);
void panel_view_end(void);
/* where the small view is on the screen: while GfxEngine draws it, CAMERA_X and so on hold the whole screen */
void panel_view_rect(int at[4]);
bool world_middle(int *x, int *y);     /* world.c: the cell in the middle of the main view */
PanelPointer panel_pointer(uint32_t event, int x, int *y);
int panel_bar_width(void);
int panel_shown_y(uint32_t dialog_type, int y);
int panel_pointer_shift(void);
/* true: the wheel turned over the small view and is used up */
bool panel_view_wheel(uint32_t event);
/* room for a phone's rounded corner (panel.c), in GUI lines */
int panel_inset(void);
int panel_pointer_x(uint32_t event, int x, int *y);
/* the panel sliding out (hide_panel) */
bool panel_hides(void);
void panel_map_point(int *x, int *y);
void panel_slide_frame(void);
PanelPointer panel_grip(uint32_t event, int x, int y);
int panel_pointer_dx(void);
int panel_shown_x(uint32_t dialog_type, int x);
/* the Dark Tribe's pages in the side panel (dark_view.c): into the GUI set just loaded, and now and then */
void dark_set(uint32_t set);
void dark_tick(void);
void panel_draw_room(void);
/* the pointer from beside a small button onto it (reach.c), in GuiEngine's lines */
void gui_reach(int *x, int *y);
bool panel_on_minimap(int x, int y);

/* asked for every figure on the screen: looked up once after each change of the settings */
static inline int patch_get(PatchId p)
{
    static int value[P_COUNT];
    static uint32_t from[P_COUNT];
    /* the drawer asks, too: both may look it up, and then write the same */
    uint32_t now = __atomic_load_n(&settings_changes, __ATOMIC_ACQUIRE);
    if (__atomic_load_n(&from[p], __ATOMIC_ACQUIRE) != now) {
        __atomic_store_n(&value[p], settings_get(patch_defs[p].key, patch_defs[p].fallback), __ATOMIC_RELAXED);
        __atomic_store_n(&from[p], now, __ATOMIC_RELEASE);
    }
    return __atomic_load_n(&value[p], __ATOMIC_RELAXED);
}
static inline bool patch_on(PatchId p) { return patch_get(p) != 0; }

#endif
