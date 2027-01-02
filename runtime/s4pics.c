/* The menu pictures of the player's copy, read each time the window opens;
 * the formats are in docs/game-notes.md, Menu pictures. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "../recomp/recomp.h"
#include "launcher.h"
#include "rt.h"

static FILE *gfx;
static uint8_t *gil, *pil, *pa6;
static uint32_t gil_n, pil_n, pa6_n;

static uint32_t le32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint16_t le16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }

/* the directory entry of a file of an archive, read as S4_Main 0x59cf60 does */
static bool lib_entry(FILE *f, const char *name, uint8_t entry[24])
{
    uint8_t w[24];
    if (fseek(f, -4, SEEK_END) || fread(w, 1, 4, f) != 4)
        return false;
    uint32_t dir = le32(w);
    if (fseek(f, (long)dir, SEEK_SET) || fread(w, 1, 24, f) != 24 || le32(w + 4) != 0x1000)
        return false;
    uint32_t dirs_size = le32(w + 8), names_size = le32(w + 16), count = le32(w + 20);
    uint8_t *names = malloc(names_size + 1), *ent = malloc((size_t)count * 24);
    bool found = false;
    if (names && ent && !fseek(f, (long)(dir + 24 + dirs_size), SEEK_SET) &&
        fread(names, 1, names_size, f) == names_size && fread(ent, 24, count, f) == count) {
        names[names_size] = 0;
        const char *n = (const char *)names;
        for (uint32_t i = 0; i < count && n < (const char *)names + names_size; i++, n += strlen(n) + 1)
            if (!SDL_strcasecmp(n, name)) {
                memcpy(entry, ent + 24 * i, 24);
                found = true;
                break;
            }
    }
    free(names);
    free(ent);
    return found;
}

/* only unpacked files: the launcher has no unpacker */
static uint8_t *lib_file(FILE *f, const char *name, uint32_t *size)
{
    uint8_t e[24];
    if (!lib_entry(f, name, e) || le32(e + 0x10) & 1)
        return NULL;
    *size = le32(e + 8);
    uint8_t *data = malloc(*size);
    if (!data || fseek(f, (long)le32(e), SEEK_SET) || fread(data, 1, *size, f) != *size) {
        free(data);
        return NULL;
    }
    return data;
}

bool lib_has(const char *path, const char *name)
{
    FILE *f = fopen(path, "rb");
    uint8_t e[24];
    bool found = f && lib_entry(f, name, e);
    if (f)
        fclose(f);
    return found;
}

/* the first bytes of a file, at most that many */
static uint8_t *file_start(const char *path, size_t most, uint32_t *size)
{
    FILE *f = fopen(path, "rb");
    uint8_t *data = f ? malloc(most) : NULL;
    if (data)
        *size = (uint32_t)fread(data, 1, most, f);
    if (f)
        fclose(f);
    return data;
}

/* a file of the archive, or beside the pictures, where a later people's are */
static uint8_t *settler_file(FILE *lib, const char *gfx_dir, const char *name, uint32_t *size)
{
    uint8_t *data = lib ? lib_file(lib, name, size) : NULL;
    char *path = data ? NULL : find_file(gfx_dir, name);
    if (path)
        data = file_start(path, 1100000, size);
    free(path);
    return data;
}

static uint32_t argb(uint16_t v)
{
    uint32_t r = v >> 11 & 31, g = v >> 5 & 63, b = v & 31;
    return 0xff000000u | (r << 3 | r >> 2) << 16 | (g << 2 | g >> 4) << 8 | (b << 3 | b >> 2);
}

/* 00 n: n transparent, 01 n: n shadow, 01 00: the end, else a palette index */
static void unpack(const uint8_t *src, size_t len, const uint8_t *colours, size_t raw, uint32_t *out)
{
    size_t i = 0, k = 0;
    while (k < len && i < raw) {
        uint8_t b = src[k++];
        if (b > 1) {
            out[i++] = argb(le16(colours + 2 * b));
            continue;
        }
        if (k >= len)
            break;
        uint8_t count = src[k++];
        if (b == 1 && !count)
            break;
        for (uint8_t c = 0; c < count && i < raw; c++, i++)
            out[i] = b ? 0x80000000u : 0;       /* shadow: half dark */
    }
}

/* entry i of an index file, without its head of 20 bytes */
static uint32_t entry_at(const uint8_t *file, uint32_t size, uint32_t i) { return i < 1u << 20 && 24 + 4 * i <= size ? le32(file + 20 + 4 * i) : UINT32_MAX; }

uint32_t *game_picture(const char *game_dir, int file, int job, int turn, int *w, int *h)
{
    static const char *const kinds[] = {"jil", "dil", "gil", "pi4", "p46"};
    char *lib_path = find_file(game_dir, "gfx.lib"), *gfx_dir = find_file(game_dir, "Gfx"), name[16];
    FILE *lib = lib_path ? fopen(lib_path, "rb") : NULL;
    uint8_t *part[5] = {0}, head[12], *src = NULL;
    const bool people = file >= 20 && file < 30;      /* their pictures have a small head: sizes of a byte */
    uint32_t size[5] = {0}, *out = NULL;
    bool good = gfx_dir != NULL;
    for (int i = 0; i < 5 && good; i++) {
        snprintf(name, sizeof name, "%d.%s", file, kinds[i]);
        good = (part[i] = settler_file(lib, gfx_dir, name, &size[i])) != NULL;
    }
    snprintf(name, sizeof name, "%d.gfx", file);
    char *path = good ? find_file(gfx_dir, name) : NULL;
    FILE *f = path ? fopen(path, "rb") : NULL;
    if (f) {
        /* one of the job's directions, and its first picture */
        uint32_t dir = entry_at(part[0], size[0], (uint32_t)job), pic = dir == UINT32_MAX ? dir : entry_at(part[1], size[1], (dir - 20) / 4 + (uint32_t)turn);
        uint32_t at = pic == UINT32_MAX ? pic : entry_at(part[2], size[2], (pic - 20) / 4), end = pic == UINT32_MAX ? pic : entry_at(part[2], size[2], (pic - 20) / 4 + 1);
        uint32_t pal = entry_at(part[3], size[3], (uint32_t)job);
        if (at < end && end - at > 12 && end - at < 1u << 20 && size[4] >= 512 && pal <= size[4] - 512 && !fseek(f, (long)at, SEEK_SET) && fread(head, 1, 12, f) == 12) {
            const uint32_t skip = people ? 8 : 12, wide = people ? head[0] : le16(head), high = people ? head[1] : le16(head + 2);
            size_t len = end - at - skip, raw = (size_t)wide * high;
            src = malloc(len), out = raw && raw < 1u << 20 && (people || head[8] != 0x20) ? calloc(raw, 4) : NULL;
            if (src && out && !fseek(f, (long)(at + skip), SEEK_SET) && fread(src, 1, len, f) == len)
                unpack(src, len, part[4] + pal, raw, out), *w = (int)wide, *h = (int)high;
            else
                free(out), out = NULL;
        }
        fclose(f);
    }
    if (lib)
        fclose(lib);
    for (int i = 0; i < 5; i++)
        free(part[i]);
    free(src), free(path), free(lib_path), free(gfx_dir);
    return out;
}

uint8_t *settler_pictures(const char *game_dir, int people, uint32_t *n, uint8_t colours[512])
{
    char *lib_path = find_file(game_dir, "gfx.lib"), *gfx_dir = find_file(game_dir, "Gfx"), name[16];
    FILE *lib = lib_path ? fopen(lib_path, "rb") : NULL;
    uint8_t *part[3] = {0};
    uint32_t size[3] = {0};
    for (int i = 0; gfx_dir && i < 3; i++) {
        snprintf(name, sizeof name, "%d.%s", 20 + people, (const char *const[]){"gfx", "pi4", "p46"}[i]);
        part[i] = settler_file(i ? lib : NULL, gfx_dir, name, &size[i]);
    }
    /* the second figure of the file, the carrier: where its colours are */
    const uint32_t at = part[1] && size[1] >= 28 ? le32(part[1] + 24) : UINT32_MAX;
    const bool good = part[0] && part[2] && size[2] >= 512 && at <= size[2] - 512;
    if (good)
        memcpy(colours, part[2] + at, 512);
    if (lib)
        fclose(lib);
    free(lib_path);
    free(gfx_dir);
    free(part[1]);
    free(part[2]);
    *n = size[0];
    if (!good)
        free(part[0]);
    return good ? part[0] : NULL;
}

bool pictures_open(const char *game_dir)
{
    pictures_close();
    char *lib_path = find_file(game_dir, "gfx.lib");
    char *gfx_dir = find_file(game_dir, "Gfx");
    char *gfx_path = gfx_dir ? find_file(gfx_dir, "0.gfx") : NULL;
    FILE *lib = lib_path ? fopen(lib_path, "rb") : NULL;
    gfx = gfx_path ? fopen(gfx_path, "rb") : NULL;
    if (lib) {
        gil = lib_file(lib, "0.gil", &gil_n);
        pil = lib_file(lib, "0.pil", &pil_n);
        pa6 = lib_file(lib, "0.pa6", &pa6_n);
        fclose(lib);
    }
    free(lib_path);
    free(gfx_dir);
    free(gfx_path);
    if (!gfx || !gil || !pil || !pa6 || gil_n != pil_n || gil_n < 0x18) {
        rt_log("launcher: the game's menu pictures cannot be read, drawing my own");
        pictures_close();
        return false;
    }
    return true;
}

void pictures_close(void)
{
    if (gfx)
        fclose(gfx);
    gfx = NULL;
    free(gil);
    free(pil);
    free(pa6);
    gil = pil = pa6 = NULL;
}

/* where the game draws other pictures: magenta, and white on the page panels */
#define KEY_MAGENTA 0xf81f
#define KEY_WHITE 0xffff

bool picture_load(int index, Picture *p)
{
    memset(p, 0, sizeof *p);
    uint32_t n = (gil_n - 0x14) / 4;
    if (!gfx || index < 0 || (uint32_t)index >= n)
        return false;
    uint32_t off = le32(gil + 0x14 + 4 * index), pal = le32(pil + 0x14 + 4 * index);
    uint32_t end = (uint32_t)index + 1 < n ? le32(gil + 0x14 + 4 * (index + 1)) : 0;
    uint8_t head[12];
    if (fseek(gfx, (long)off, SEEK_SET) || fread(head, 1, 12, gfx) != 12)
        return false;
    int w = le16(head), h = le16(head + 2), type = head[8];
    if (w <= 0 || h <= 0 || w > 2048 || h > 2048 || pal + 512 > pa6_n)
        return false;
    size_t raw = (size_t)w * h, len = type == 0x20 ? raw : end > off + 12 ? end - off - 12 : 0;
    uint8_t *src = len ? malloc(len) : NULL;
    p->argb = calloc(raw, 4);
    if (!src || !p->argb || fread(src, 1, len, gfx) != len) {
        free(src);
        free(p->argb);
        p->argb = NULL;
        return false;
    }
    const uint8_t *colours = pa6 + pal;
    if (type == 0x20) {
        for (size_t i = 0; i < raw; i++) {
            uint16_t v = le16(colours + 2 * src[i]);
            p->argb[i] = v == KEY_MAGENTA || v == KEY_WHITE ? 0 : argb(v);
        }
    } else {
        unpack(src, len, colours, raw, p->argb);
    }
    free(src);
    p->w = w;
    p->h = h;
    return true;
}

void picture_free(Picture *p)
{
    free(p->argb);
    p->argb = NULL;
}

/* q over p at x, y, by q's alpha */
void picture_draw(Picture *p, const Picture *q, int x, int y)
{
    for (int j = 0; j < q->h; j++) {
        if (y + j < 0 || y + j >= p->h)
            continue;
        for (int i = 0; i < q->w; i++) {
            if (x + i < 0 || x + i >= p->w)
                continue;
            uint32_t s = q->argb[(size_t)j * q->w + i], *d = &p->argb[(size_t)(y + j) * p->w + x + i];
            uint32_t a = s >> 24;
            if (a == 0xff)
                *d = s;
            else if (a) {
                uint32_t out = 0xff000000u;
                for (int sh = 0; sh < 24; sh += 8) {
                    uint32_t sc = s >> sh & 0xff, dc = *d >> sh & 0xff;
                    out |= ((sc * a + dc * (255 - a)) / 255) << sh;
                }
                *d = out;
            }
        }
    }
}
