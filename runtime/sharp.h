/* sharp_pixels: the map's pictures at twice their size, drawn anew by a small network and brought
 * back to clean pixels, with what the seasons and the night need of each (sharp.c); the network
 * itself is sharp_net_mac.m. */
#ifndef S4R_SHARP_H
#define S4R_SHARP_H

#include <stdbool.h>

#include <stdint.h>

/* where the living map runs: a Mac, for Metal and Apple's neural network library */
#if defined(__APPLE__)
#define WORLD_FX

/* the smallest tile the network takes that holds this many pixels, 0 for none */
int sharp_net_size(int need);
bool sharp_net_open(void);
/* planes R, G, B of size x size in 0..1; out the same at four times the size */
bool sharp_net_run(const _Float16 *in, _Float16 *out, int size);

/* for sharp_screen.c: the patch is on and the network there; the network, one caller at a time */
bool sharp_ready(void);
/* how many of the last frame's pictures were still the game's own; many: a new place came into view, be quick */
int sharp_lacking(bool many);
bool sharp_run(const _Float16 *in, _Float16 *out, int side);
#endif

/* what a picture shows, which decides what the seasons do to it */
enum {
    SPRITE_PLAIN, SPRITE_GROUND, SPRITE_TREE, SPRITE_CONIFER, SPRITE_DEAD_TREE, SPRITE_BUILDING, SPRITE_SETTLER,
    SPRITE_ANIMAL, SPRITE_DECO, SPRITE_STONE, SPRITE_PILE, SPRITE_PLANT,
    SPRITE_OWN,                 /* from here drawn by world.metal, without a picture of the game */
    SPRITE_TORCH = SPRITE_OWN, SPRITE_ATLAS,
};

/* what throws a shadow that wanders with the sun; goods and what lies flat keep the one painted under them */
#define CASTS(k) ((k) == SPRITE_TREE || (k) == SPRITE_CONIFER || (k) == SPRITE_DEAD_TREE || (k) == SPRITE_BUILDING || \
                  (k) == SPRITE_SETTLER || (k) == SPRITE_ANIMAL || (k) == SPRITE_STONE || (k) == SPRITE_DECO || (k) == SPRITE_PLANT)

/* not a house's small parts, nor what lies flat */
static inline bool throws_shadow(int kind, int w, int h)
{
    return !(kind == SPRITE_BUILDING && w * h < 6000) && !(kind == SPRITE_DECO && w * 2 > h * 5);
}

/* alpha of an opaque pixel that glows at night; 255 for the others */
#define ALPHA_WINDOW 254
#define ALPHA_FIRE 253

/* where a picture glows, in its own pixels */
enum { LIGHT_PANE, LIGHT_FIRE, LIGHT_LAMP, LIGHT_ROOF };     /* the last: a pane in a roof, dark under snow */
typedef struct {
    int16_t x, y, w, h;
    uint8_t what;               /* LIGHT_ */
} SharpLight;
#define ALPHA_BAR 252           /* of a window */
#define PROTEST 9001       /* and among settlers: one without a bed, with the cloth */
#define FRAMEWORK 8000                          /* the timber of a house being built: this and its type, among SPRITE_PILE */
#define EFFECT 9000                             /* smoke of a house torn down, birds: no object's, among SPRITE_PILE */
#define SIGN(t) ((t) >= 193 && (t) <= 208)     /* a geologist's, among SPRITE_DECO */
#define SULFUR_SIGN(t) ((t) >= 206 && (t) <= 208)
#define BUSH(t) ((t) >= 43 && (t) <= 49)        /* among SPRITE_DECO, too */
#define CACTUS(t) ((t) == 50 || ((t) >= 120 && (t) <= 122))
#define CONIFER(t) ((t) == 9 || (t) == 10)
#define SHARP_LIGHTS 16
#define SHARP_TILES 192

struct GpuTex;
typedef struct SharpPic_ {
    struct GpuTex *hd, *snow;   /* double size; snow may be NULL */
    int x, y;                   /* its place on them */
    int w, h;                   /* the original's size */
    const uint32_t *tiles;      /* a house that looks different now, or NULL: for each tile of 32 pixels 0,
                                 * 1 for the game's own pixels, or 2 + its number on tiles_hd; until the next call */
    struct GpuTex *tiles_hd, *tiles_snow;
    int kind;
    uint64_t key, written;      /* for sharp_still */
    const bool *sails;          /* a windmill: the tiles its sails pass, or NULL */
    int nlights;
    const int16_t *bottom;      /* of what CASTS: the last opaque row of each column, -1 for none; NULL for small houses and flat things */
    SharpLight lights[SHARP_LIGHTS];
    const struct SharpPic_ *shade;  /* a house: the picture whose shadow all of its pictures throw, or NULL for its own */
    int ax, ay;                 /* a house: its corner in every picture of it, for snow that lies still */
    int shade_off;              /* how many columns further left that one begins */
} SharpPic;

/* a texture of the game with its pixels kept, so that a picture on it can be recognised */
typedef struct SharpSheet_ {
    uint32_t *px;
    int w, h;
    struct Pic *whole;          /* the picture of a landscape texture */
    int filled;                 /* a landscape texture is filled once, the figures' cache all the time */
    uint64_t written;           /* the number of its last upload, among all sheets' */
} SharpSheet;

/* the pixels of a sheet that is about to change, a new one if there is none; NULL and none any more when not on */
uint32_t *sharp_sheet(SharpSheet **s, bool on, int tw, int th);
/* four lanes of two pixels: fast enough for every picture of every frame */
uint64_t sharp_hash(const uint32_t *px, int stride, int w, int h, uint64_t v);
void sharp_free(SharpSheet *s);
/* The picture at x0..x1, y0..y1 of the sheet; the first call orders it, NULL until it is there. sails: NULL, or
 * the ellipse a windmill's sails sweep, its middle in pixels of the picture and xx, xy, yy of its shape. */
/* A windmill as the game keeps it, without its sails, 16-bit ARGB: x, y where they turn, shape tells its people. True
 * while that is not known: then with the picture, else NULL will do. */
bool sharp_mill(const uint16_t *argb4, int w, int h, float x, float y, float shape);
const SharpPic *sharp_pic(SharpSheet *s, int x0, int y0, int x1, int y1, int kind, int species, const float *sails);
/* whether a picture of an earlier frame and its tiles are still there; it stays for this frame then */
bool sharp_still(const SharpPic *pic, uint64_t key, const uint32_t *grid, uint64_t since);
void sharp_frame(void);
/* true once after a landscape texture was finished: what is drawn with it is out of date */
bool sharp_ground_changed(void);

/* whether snow lies or soon will: only then what changes at a house is made with it, too */
void sharp_snow(bool near);

#endif
