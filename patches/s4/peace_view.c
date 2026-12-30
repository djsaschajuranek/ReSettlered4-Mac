/* The window for war and peace: a button at the map's top right corner opens it, a banner at the
 * top tells what changes. Drawn over the game's GUI in its look; it reads the terms of peace.c and
 * changes them by orders alone. The voice chat's sign (voice.h) shares its place and look. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "addr.h"
#include "gold.h"
#include "host.h"
#include "patchlist.h"
#include "peace.h"
#include "voice.h"

/* in GUI lines */
#define BUTTON 36
#define MARGIN 8
#define WIDTH 560
#define HEAD 36
#define ROW 46
#define PUSH_W 116
#define PUSH_GAP 6
#define PUSH_H 27
#define BANNER_H 36
#define NEWS_KEPT 6
#define NEWS_TIME 7000000u
#define SURE_TIME 3000000u      /* war needs a second click within this */

typedef struct {
    int x0, y0, x1, y1;
} Rect;

typedef struct {
    int w, h;                   /* screen pixels */
    uint32_t *stone, *pic, key;
} Picture;

/* what a click does: an order, or a step in the choice of a tribute */
typedef enum { SEND, ASK, NEXT_GOOD, NEXT_NUMBER, BACK } Act;

typedef struct {
    Rect r;                     /* in the window */
    Act act;
    PeaceOrder order;
    uint32_t to;
    bool dead, warlike;
    const char *text;
} Push;

typedef struct {
    PeaceNews what;
    uint32_t who, tribute;
    bool mine;
} News;

enum { RED = 0x5a64ff, ORANGE = 0x3ca0ff, GREEN = 0x5fd278, GOLD = 0x78dcfc, PALE = 0xc8dce6 };     /* 0xbbggrr */

static bool open_, sure, map_drag, held;
static uint32_t sure_to, asking;       /* of whom a tribute is being chosen */
static int good_at, number_at = 1;
static uint64_t sure_time, news_since;
static News news[NEWS_KEPT];
static int nnews;

static bool german(void) { return RD(GAME_LANGUAGE) == 1; }
static const char *say(const char *de, const char *en) { return german() ? de : en; }
static uint32_t me(void) { return RD(LOCAL_PLAYER); }
static uint32_t now_tick(void) { return RD(RD(GAME_STATE_PTR) + GAME_TICK); }
static bool shown(void) { return RD(MAP_HANDLER) && peace_running() && peace_player(me()); }

static int screen_width(void)
{
    int w, h;
    video_mode_size(&w, &h);
    return w * 100 / ui_percent();
}

static int players(void)
{
    uint32_t n = RD(PLAYER_COUNT);
    return n < PEACE_PLAYERS ? (int)n : PEACE_PLAYERS - 1;
}

/* who has a row in the window */
static bool listed(uint32_t p) { return p != me() && !peace_beaten(p); }

static int rows(void)
{
    int n = 0;
    for (uint32_t p = 1; p <= (uint32_t)players(); p++)
        n += listed(p);
    return n;
}

static Rect button_place(void)
{
    int x = screen_width() - BUTTON - MARGIN;
    return (Rect){x, MARGIN, x + BUTTON, MARGIN + BUTTON};
}

static Rect window_place(void)
{
    int x = screen_width() - WIDTH - MARGIN, y = MARGIN + BUTTON + 6;
    return (Rect){x, y, x + WIDTH, y + HEAD + ROW * SDL_max(rows(), 1) + 10};
}

static bool inside(Rect r, int x, int y) { return x >= r.x0 && x < r.x1 && y >= r.y0 && y < r.y1; }

static void name_of(uint32_t p, char *out, size_t size)
{
    static const char *const de[] = {"Römer", "Wikinger", "Maya", "Dunkles Volk", "Trojaner"},
                      *const en[] = {"Romans", "Vikings", "Mayans", "Dark Tribe", "Trojans"};
    uint32_t at = p * PLAYER_SIZE, text = RD(PLAYER_NAME + at), n = RD(PLAYER_NAME_LENGTH + at), who = RD(PLAYER_PEOPLE + at);
    size_t k = 0;
    if (RD(PLAYER_KIND + at) == GS_PERSON && text && n && n < 64) {
        for (uint32_t i = 0; i < n && i < 16 && k + 4 < size; i++) {
            uint32_t c = RW(text + 2 * i);
            if (c < 0x80)
                out[k++] = (char)c;
            else if (c < 0x800)
                out[k++] = (char)(0xc0 | c >> 6), out[k++] = (char)(0x80 | (c & 63));
            else
                out[k++] = (char)(0xe0 | c >> 12), out[k++] = (char)(0x80 | (c >> 6 & 63)), out[k++] = (char)(0x80 | (c & 63));
        }
        out[k] = 0;
    } else {
        snprintf(out, size, "%s", who < 5 ? say(de[who], en[who]) : say("Spieler", "Player"));
    }
}

static const uint8_t goods[] = {GOOD_GOLD_BAR, GOOD_IRON_BAR, GOOD_COAL, GOOD_STONE, GOOD_BOARD}, numbers[] = {5, 10, 20, TRIBUTE_MOST};

static const char *good_name(uint32_t good)
{
    switch (good) {
    case GOOD_GOLD_BAR: return say("Goldbarren", "gold bars");
    case GOOD_IRON_BAR: return say("Eisenbarren", "iron bars");
    case GOOD_COAL: return say("Kohle", "coal");
    case GOOD_STONE: return say("Steine", "stones");
    default: return say("Bretter", "boards");
    }
}

/* counted twice a second: it goes through all objects */
static uint32_t my_stock(uint32_t good)
{
    static struct { uint64_t since; uint32_t n; } of[256];
    if (!of[good & 255].since || host_time_us() - of[good & 255].since > 500000)
        of[good & 255].since = host_time_us(), of[good & 255].n = peace_stock(me(), good);
    return of[good & 255].n;
}

static Rgb color_of(uint32_t p)
{
    static uint32_t out;
    uint32_t gfx = RD(GFX_ENGINE_PTR);
    if (!gfx)
        return (Rgb){128, 128, 128};
    if (!out)
        out = guest_alloc(12);
    CPU saved = cpu;
    PUSH32(out);
    PUSH32(RD(PLAYER_COLOR + p * PLAYER_SIZE));
    PUSH32(gfx);
    guest_call(RD(IMP_PLAYER_COLOR));
    cpu = saved;
    return (Rgb){(float)(RD(out) & 255), (float)(RD(out + 4) & 255), (float)(RD(out + 8) & 255)};
}

/* a row's buttons, from the right to the left */
static void push(Push *out, int *n, int *x, int y, int w, Push p)
{
    p.r = (Rect){*x - w, y, *x, y + PUSH_H};
    *x -= w + PUSH_GAP;
    out[(*n)++] = p;
}

static int pushes(Push *out)
{
    static char number[8], good[32];
    int n = 0, row = 0;
    if (asking && !peace_offered(asking, me()))
        asking = 0;
    for (uint32_t p = 1; p <= (uint32_t)players(); p++) {
        if (!listed(p))
            continue;
        int y = HEAD + ROW * row++ + (ROW - PUSH_H) / 2, x = WIDTH - 14;
        if (!peace_between(p, me()))
            continue;
        uint32_t wants = peace_demand(p, me());
        if (peace_until(p, me()) == PEACE_OPEN) {
            bool asked = sure && sure_to == p;
            push(out, &n, &x, y, PUSH_W, (Push){.order = PEACE_WAR, .to = p, .warlike = true,
                 .text = asked ? say("Wirklich?", "Really?") : say("Krieg erklären", "Declare war")});
        } else if (wants) {
            push(out, &n, &x, y, 88, (Push){.order = PEACE_REFUSE, .to = p, .warlike = true, .text = say("Ablehnen", "Refuse")});
            push(out, &n, &x, y, 88, (Push){.order = PEACE_PAY, .to = p, .dead = my_stock(TRIBUTE_GOOD(wants)) < TRIBUTE_NUMBER(wants),
                 .text = say("Zahlen", "Pay")});
        } else if (asking == p) {
            uint32_t tribute = TRIBUTE(goods[good_at], numbers[number_at]);
            snprintf(number, sizeof number, "%u  >", numbers[number_at]);
            snprintf(good, sizeof good, "%s  >", good_name(goods[good_at]));
            push(out, &n, &x, y, 72, (Push){.act = BACK, .warlike = true, .text = say("Zurück", "Back")});
            push(out, &n, &x, y, 84, (Push){.order = PEACE_DEMAND, .to = PEACE_TO(p, tribute), .text = say("Verlangen", "Demand")});
            push(out, &n, &x, y, 112, (Push){.act = NEXT_GOOD, .text = good});
            push(out, &n, &x, y, 50, (Push){.act = NEXT_NUMBER, .text = number});
        } else if (peace_offered(p, me())) {
            push(out, &n, &x, y, 88, (Push){.order = PEACE_REFUSE, .to = p, .warlike = true, .text = say("Ablehnen", "Refuse")});
            push(out, &n, &x, y, 104, (Push){.act = ASK, .to = p, .text = say("Bedingung ...", "Condition ...")});
            push(out, &n, &x, y, 88, (Push){.order = PEACE_ACCEPT, .to = p, .text = say("Annehmen", "Accept")});
        } else {
            bool mine = peace_offered(me(), p), asked = peace_demand(me(), p);
            push(out, &n, &x, y, PUSH_W, (Push){.order = PEACE_OFFER, .to = p, .dead = mine || asked,
                 .text = mine ? say("Angeboten", "Offered") : asked ? say("Verlangt", "Demanded") : say("Frieden anbieten", "Offer peace")});
        }
    }
    return n;
}

static uint32_t state_of(uint32_t p, char *out, size_t size)
{
    if (!peace_between(p, me())) {
        bool foe = at_war(me(), p);
        snprintf(out, size, "%s", foe ? say("Krieg", "At war") : say("Verbündet", "Allied"));
        return foe ? RED : GREEN;
    }
    uint32_t until = peace_until(p, me()), now = now_tick(), left = until > now ? until - now : 0;
    uint32_t wants = peace_demand(p, me()), asked = peace_demand(me(), p);
    if (wants) {
        snprintf(out, size, say("Will %u %s, du hast %u", "Wants %u %s, you have %u"), TRIBUTE_NUMBER(wants), good_name(TRIBUTE_GOOD(wants)),
                 my_stock(TRIBUTE_GOOD(wants)));
        return ORANGE;
    }
    if (asked) {
        snprintf(out, size, say("Du willst %u %s", "You want %u %s"), TRIBUTE_NUMBER(asked), good_name(TRIBUTE_GOOD(asked)));
        return ORANGE;
    }
    if (asking == p) {
        snprintf(out, size, "%s", say("Was willst du dafür?", "What do you want for it?"));
        return ORANGE;
    }
    if (peace_offered(p, me())) {
        snprintf(out, size, "%s", say("Bietet dir Frieden an", "Offers you peace"));
        return ORANGE;
    }
    if (peace_leave(me(), p) > now) {
        snprintf(out, size, say("Soldaten abziehen: %u s", "Withdraw soldiers: %u s"), (peace_leave(me(), p) - now + 13) / 14);
        return ORANGE;
    }
    if (until == PEACE_OPEN) {
        snprintf(out, size, "%s", peace_mates(p, me()) ? say("Verbündet", "Allied") : say("Frieden", "At peace"));
        return GREEN;
    }
    if (!left) {
        snprintf(out, size, "%s", say("Krieg", "At war"));
        return RED;
    }
    snprintf(out, size, say("Krieg in %u s", "War in %u s"), (left + 13) / 14);
    return ORANGE;
}

/* ---- drawing ---- */

/* the frame and its stone once a size, then only what stands on it */
static bool begin(Picture *p, int w, int h, uint32_t key)
{
    edge_px = (float)ui_percent() / 100;
    int pw = ui_scaled(w), ph = ui_scaled(h);
    if (p->w != pw || p->h != ph) {
        free(p->stone), free(p->pic);
        p->w = pw, p->h = ph;
        p->stone = malloc((size_t)pw * ph * 4), p->pic = malloc((size_t)pw * ph * 4);
        if (!p->stone || !p->pic)
            fatal("out of memory for the window of war and peace");
        for (int y = 0; y < ph; y++)
            for (int x = 0; x < pw; x++) {
                float u = ((float)x + 0.5f) / edge_px, v = ((float)y + 0.5f) / edge_px, fw = (float)w, fh = (float)h;
                float d = box(u, v, 1, 1, fw - 1, fh - 1, 4);
                Rgb c = {45, 28, 4};
                c = over(c, mix((Rgb){245, 205, 95}, (Rgb){150, 98, 12}, (u / fw + v / fh - 0.6f) * 2.5f), d);
                c = over(c, (Rgb){45, 28, 4}, box(u, v, 3, 3, fw - 3, fh - 3, 3));
                Rgb face = mix((Rgb){74, 78, 48}, (Rgb){48, 51, 31}, v / fh);
                float n = 0.55f * noise(u * 0.16f, v * 0.16f) + 0.45f * noise(u * 0.8f, v * 0.8f);
                c = over(c, scale(face, 0.72f + 0.56f * n), box(u, v, 4, 4, fw - 4, fh - 4, 2));
                p->stone[y * pw + x] = d > 1 ? 0 : opaque(c);
            }
        p->key = ~key;
    }
    if (p->key == key)
        return false;
    p->key = key;
    memcpy(p->pic, p->stone, (size_t)pw * ph * 4);
    return true;
}

static Rgb pixel(uint32_t c) { return (Rgb){(float)(c & 255), (float)(c >> 8 & 255), (float)(c >> 16 & 255)}; }

/* a raised box: a player's color, a button */
static void plate(Picture *p, Rect r, Rgb face, Rgb rim)
{
    int x1 = ui_scaled(r.x1 + 2), y1 = ui_scaled(r.y1 + 2);
    for (int y = ui_scaled(r.y0 - 2); y < y1 && y < p->h; y++)
        for (int x = ui_scaled(r.x0 - 2); x < x1 && x < p->w; x++) {
            float u = ((float)x + 0.5f) / edge_px, v = ((float)y + 0.5f) / edge_px;
            float fx0 = (float)r.x0, fy0 = (float)r.y0, fx1 = (float)r.x1, fy1 = (float)r.y1;
            uint32_t *at = &p->pic[y * p->w + x];
            Rgb c = over(pixel(*at), (Rgb){30, 20, 6}, box(u, v, fx0 - 1, fy0 - 1, fx1 + 1, fy1 + 1, 4));
            c = over(c, rim, box(u, v, fx0, fy0, fx1, fy1, 3));
            c = over(c, scale(face, 1.18f - 0.36f * (v - fy0) / (fy1 - fy0)), box(u, v, fx0 + 1.5f, fy0 + 1.5f, fx1 - 1.5f, fy1 - 1.5f, 2));
            *at = opaque(c);
        }
}

static int text_width(int px, bool bold, const char *s) { return gdi_write(NULL, 0, 0, 0, 0, ui_scaled(px), bold, 0, s); }

/* with a shadow, as the game's own labels; x and y in GUI lines */
static void text(Picture *p, int x, int y, int px, bool bold, uint32_t color, const char *s)
{
    int off = ui_scaled(1);
    gdi_write(p->pic, p->w, p->h, ui_scaled(x) + off, ui_scaled(y) + off, ui_scaled(px), bold, 0x0a1014, s);
    gdi_write(p->pic, p->w, p->h, ui_scaled(x), ui_scaled(y), ui_scaled(px), bold, color, s);
}

static float stroke(float u, float v, float x0, float y0, float x1, float y1, float r)
{
    float dx = x1 - x0, dy = y1 - y0, t = clamp01(((u - x0) * dx + (v - y0) * dy) / (dx * dx + dy * dy));
    float ex = u - x0 - t * dx, ey = v - y0 - t * dy;
    return sqrtf(ex * ex + ey * ey) - r;
}

/* a white flag in peace, crossed swords with a war on */
static void sign(Picture *p, bool war)
{
    for (int y = 0; y < p->h; y++)
        for (int x = 0; x < p->w; x++) {
            float u = ((float)x + 0.5f) / edge_px, v = ((float)y + 0.5f) / edge_px;
            uint32_t *at = &p->pic[y * p->w + x];
            if (!*at)
                continue;
            Rgb c = pixel(*at), dark = {28, 18, 6};
            if (war) {
                for (int k = 0; k < 2; k++) {
                    float m = k ? BUTTON - u : u;
                    float blade = stroke(m, v, 9, 8, 24, 24, 1.7f), guard = stroke(m, v, 19.5f, 26, 26, 19.5f, 1.3f);
                    float grip = stroke(m, v, 24, 24, 27.5f, 27.7f, 1.5f);
                    c = over(c, dark, fminf(blade, fminf(guard, grip)) - 1.2f);
                    c = over(c, m > v ? (Rgb){240, 244, 250} : (Rgb){160, 170, 186}, blade);
                    c = over(c, (Rgb){236, 184, 70}, fminf(guard, grip));
                }
            } else {
                float wave = 1.3f * sinf((u - 11) * 0.42f), pole = stroke(u, v, 11, 8, 11, 29, 1.2f);
                float cloth = box(u, v - wave, 12, 9, 27, 20, 1);
                c = over(c, dark, fminf(pole, cloth) - 1.2f);
                c = over(c, scale((Rgb){250, 250, 244}, 0.9f + 0.1f * cosf((u - 11) * 0.42f)), cloth);
                c = over(c, (Rgb){214, 158, 66}, pole);
            }
            *at = opaque(c);
        }
}

static uint32_t hashed(uint32_t h, const char *s)
{
    while (*s)
        h = (h ^ (uint8_t)*s++) * 16777619u;
    return h;
}

static void draw_button(uint32_t back)
{
    static Picture pic;
    bool war = false, offer = false;
    for (uint32_t p = 1; p <= (uint32_t)players(); p++) {
        war = war || (peace_between(p, me()) && !peace_until(p, me()));
        offer = offer || (peace_between(p, me()) && (peace_offered(p, me()) || peace_demand(p, me())));
    }
    bool lit = open_ || (offer && host_time_us() / 500000 % 2);
    Rect r = button_place();
    bool changed = begin(&pic, BUTTON, BUTTON, 1u + war + 2u * lit);
    if (changed) {
        if (lit)
            plate(&pic, (Rect){5, 5, BUTTON - 5, BUTTON - 5}, (Rgb){150, 112, 34}, (Rgb){190, 146, 50});
        sign(&pic, war);
    }
    ddraw_overlay(9, back, ui_scaled(r.x0), ui_scaled(r.y0), pic.w, pic.h, pic.pic, changed);
}

static void draw_window(uint32_t back)
{
    static Picture pic;
    char name[PEACE_PLAYERS][64], state[PEACE_PLAYERS][64];
    uint32_t color[PEACE_PLAYERS], key = 2166136261u;
    Push list[4 * PEACE_PLAYERS];
    int n = pushes(list), row = 0;
    for (uint32_t p = 1; p <= (uint32_t)players(); p++) {
        name_of(p, name[p], sizeof name[p]);
        color[p] = p == me() ? 0 : state_of(p, state[p], sizeof state[p]);
        Rgb c = color_of(p);        /* the next game's players have others */
        if (listed(p))
            key = hashed(hashed(key ^ ((uint32_t)c.r << 16 | (uint32_t)c.g << 8 | (uint32_t)c.b), name[p]), state[p]);
    }
    for (int i = 0; i < n; i++)
        key = hashed(key ^ list[i].to ^ list[i].dead << 30, list[i].text);
    Rect r = window_place();
    bool changed = begin(&pic, WIDTH, r.y1 - r.y0, key);
    if (changed) {
        text(&pic, 16, 10, 18, true, GOLD, say("Krieg und Frieden", "War and peace"));
        for (uint32_t p = 1; p <= (uint32_t)players(); p++) {
            if (!listed(p))
                continue;
            int y = HEAD + ROW * row++;
            plate(&pic, (Rect){16, y + 12, 38, y + 34}, color_of(p), (Rgb){236, 196, 96});
            text(&pic, 50, y + 6, 17, true, 0xf0f8ff, name[p]);
            text(&pic, 50, y + 25, 14, false, color[p], state[p]);
        }
        if (!rows())
            text(&pic, 16, HEAD + 14, 16, false, PALE, say("Alle anderen sind besiegt.", "All others are beaten."));
        for (int i = 0; i < n; i++) {
            const Push *b = &list[i];
            plate(&pic, b->r, b->dead ? (Rgb){74, 72, 62} : b->warlike ? (Rgb){136, 40, 28} : (Rgb){52, 104, 50},
                  b->dead ? (Rgb){116, 108, 84} : (Rgb){226, 180, 78});
            int px = 14, wide = b->r.x1 - b->r.x0, room = ui_scaled(wide - 8);
            while (px > 9 && text_width(px, true, b->text) > room)
                px--;
            int w = text_width(px, true, b->text) * 100 / ui_percent();
            text(&pic, b->r.x0 + (wide - w) / 2, b->r.y0 + (PUSH_H - px) / 2, px, true, b->dead ? 0x96a0a0 : 0xf0f8ff, b->text);
        }
    }
    ddraw_overlay(10, back, ui_scaled(r.x0), ui_scaled(r.y0), pic.w, pic.h, pic.pic, changed);
}

static void draw_news(uint32_t back)
{
    static Picture pic;
    uint64_t now = host_time_us();
    if (nnews && now - news_since > (nnews > 1 ? NEWS_TIME / 2 : NEWS_TIME)) {
        memmove(news, news + 1, sizeof *news * (size_t)--nnews);
        news_since = now;
    }
    if (!nnews)
        return;
    const News *it = &news[0];
    const char *what = "", *good = good_name(TRIBUTE_GOOD(it->tribute));
    uint32_t color = GREEN, number = TRIBUTE_NUMBER(it->tribute);
    char line[128];
    switch (it->what) {
    case NEWS_DECLARED:
        what = it->mine ? say("Du hast den Krieg erklärt. Los geht es in 1 Minute.", "You declared war. It starts in 1 minute.")
                        : say("Kriegserklärung an dich! Los geht es in 1 Minute.", "They declare war on you! It starts in 1 minute.");
        color = ORANGE;
        break;
    case NEWS_WAR: what = say("Ab jetzt ist Krieg.", "You are at war now."), color = RED; break;
    case NEWS_OFFER:
        what = it->mine ? say("Dein Friedensangebot ist unterwegs.", "Your offer of peace is on its way.")
                        : say("Bietet dir Frieden an. Klick oben rechts auf das Zeichen.", "Offers you peace. Click the sign at the top right.");
        break;
    case NEWS_REFUSED: what = say("Lehnt den Frieden ab.", "Refuses peace."), color = ORANGE; break;
    case NEWS_PEACE: what = say("Ab jetzt ist Frieden.", "You are at peace now."); break;
    case NEWS_DEMAND:
        snprintf(line, sizeof line, it->mine ? say("Du willst %u %s für den Frieden.", "You want %u %s for peace.")
                                             : say("Will %u %s für den Frieden. Klick oben rechts auf das Zeichen.", "Wants %u %s for peace. Click the sign at the top right."),
                 number, good);
        what = line, color = ORANGE;
        break;
    case NEWS_PAID:
        snprintf(line, sizeof line, it->mine ? say("Ab jetzt ist Frieden. Du hast %u %s gezahlt.", "You are at peace now. You paid %u %s.")
                                             : say("Ab jetzt ist Frieden. Du bekommst %u %s.", "You are at peace now. You get %u %s."),
                 number, good);
        what = line;
        break;
    case NEWS_UNPAID:
        what = it->mine ? say("Dir fehlen die Waren. Es gibt noch keinen Frieden.", "You lack the goods. There is no peace yet.")
                        : say("Kann nicht zahlen. Es gibt noch keinen Frieden.", "Cannot pay. There is no peace yet.");
        color = ORANGE;
        break;
    case NEWS_TRESPASS:
        what = say("Zieh deine Soldaten in 2 Minuten von meinem Land ab, sonst gibt es Krieg!", "Withdraw your soldiers from my land within 2 minutes, or it is war!");
        color = ORANGE;
        break;
    case NEWS_WITHDRAWN: what = say("Deine Soldaten sind weg. Der Frieden bleibt.", "Your soldiers are gone. The peace holds."); break;
    }
    char name[64];
    name_of(it->who, name, sizeof name);
    int at = 46 + text_width(17, true, name) * 100 / ui_percent() + 12;
    int w = at + text_width(16, false, what) * 100 / ui_percent() + 18, x = (screen_width() + PANEL_W - w) / 2;
    bool changed = begin(&pic, w, BANNER_H, hashed(hashed(2166136261u ^ it->who, name), what));
    if (changed) {
        plate(&pic, (Rect){14, 9, 32, 27}, color_of(it->who), (Rgb){236, 196, 96});
        text(&pic, 46, 9, 17, true, 0xf0f8ff, name);
        text(&pic, at, 10, 16, false, color, what);
    }
    ddraw_overlay(11, back, ui_scaled(x > PANEL_W ? x : PANEL_W), ui_scaled(MARGIN), pic.w, pic.h, pic.pic, changed);
}

/* who speaks in the voice chat, under the banner */
static void draw_voice(uint32_t back)
{
    static Picture pic;
    int st = voice_state();
    if (!st)
        return;
    const char *what = st & VOICE_NO_SOUND ? say("Kein Ton vom Mikrofon", "No sound from the microphone")
                     : st & VOICE_OPENING  ? say("Mikrofon startet ...", "Microphone starting ...")
                     : (st & VOICE_SPEAKING) && (st & VOICE_OTHER) ? say("Ihr sprecht beide", "You are both speaking")
                     : st & VOICE_SPEAKING ? say("Du sprichst", "You are speaking")
                                           : say("Dein Mitspieler spricht", "The other player is speaking");
    Rgb lamp = st & VOICE_NO_SOUND ? (Rgb){200, 52, 36} : st & VOICE_OPENING ? (Rgb){214, 150, 40}
             : st & VOICE_SPEAKING ? (Rgb){70, 180, 70} : (Rgb){70, 130, 210};
    int w = 46 + text_width(16, true, what) * 100 / ui_percent() + 18, x = (screen_width() + PANEL_W - w) / 2;
    bool changed = begin(&pic, w, BANNER_H, hashed(2166136261u, what));
    if (changed) {
        plate(&pic, (Rect){14, 9, 32, 27}, lamp, (Rgb){236, 196, 96});
        text(&pic, 46, 10, 16, true, 0xf0f8ff, what);
    }
    ddraw_overlay(12, back, ui_scaled(x > PANEL_W ? x : PANEL_W), ui_scaled(MARGIN + BANNER_H + 6), pic.w, pic.h, pic.pic, changed);
}

/* The game puts its clock into the corner, where the button is: beside it, and back without it */
void peace_place_clock(void)
{
    static uint32_t out;
    uint32_t view = RD(GAME_VIEW_PTR), gui = RD(GUI_OBJECT);
    if (!view || !gui || RD(view + VIEW_CLOCK) != CLOCK_DIALOG)
        return;
    if (!out)
        out = guest_alloc(16);
    CPU saved = cpu;
    PUSH32(out);
    PUSH32(CLOCK_DIALOG);
    PUSH32(gui);
    guest_call(RD(IMP_GUI_DIALOG_RECT));
    cpu = saved;
    int right = shown() ? button_place().x0 - 4 : (int)RD(view + VIEW_WIDTH), by = right - 1 - (int)RD(out + 8);
    if (!by)
        return;
    PUSH32(RD(out + 4));
    PUSH32(RD(out) + (uint32_t)by);
    PUSH32(CLOCK_DIALOG);
    PUSH32(gui);
    guest_call(RD(IMP_GUI_MOVE_DIALOG));
    cpu = saved;
}

/* over the game's GUI, each frame (uiscale.c) */
void peace_draw(void)
{
    uint32_t engine = RD(GFX_ENGINE), wrap = engine ? RD(engine + GFX_ENGINE_BACK) : 0, back = wrap ? RD(wrap + GFX_WRAPPED_SURFACE) : 0;
    if (back && RD(MAP_HANDLER))
        draw_voice(back);
    if (!shown()) {
        open_ = sure = held = map_drag = false;
        nnews = 0, asking = 0;
        return;
    }
    if (!back)
        return;
    if (sure && host_time_us() - sure_time > SURE_TIME)
        sure = false;
    draw_button(back);
    if (open_)
        draw_window(back);
    draw_news(back);
}

/* ---- the pointer ---- */

bool peace_at(int x, int y) { return shown() && (inside(button_place(), x, y) || (open_ && inside(window_place(), x, y))); }

static void clicked(int x, int y)
{
    if (inside(button_place(), x, y)) {
        open_ = !open_, sure = false, asking = 0;
        return;
    }
    Push list[4 * PEACE_PLAYERS];
    Rect r = window_place();
    int n = pushes(list);
    for (int i = 0; i < n; i++) {
        const Push *b = &list[i];
        if (!inside(b->r, x - r.x0, y - r.y0) || b->dead)
            continue;
        if (b->order == PEACE_WAR && !(sure && sure_to == b->to)) {
            sure = true, sure_to = b->to, sure_time = host_time_us();
            return;
        }
        sure = false;
        switch (b->act) {
        case SEND: peace_send(b->order, b->to), asking = 0; break;
        case ASK: asking = b->to; break;
        case NEXT_GOOD: good_at = (good_at + 1) % (int)sizeof goods; break;
        case NEXT_NUMBER: number_at = (number_at + 1) % (int)sizeof numbers; break;
        case BACK: asking = 0; break;
        }
        return;
    }
}

/* true when the game must not see it; a drag that began on the map stays the map's */
bool peace_pointer(uint32_t code, int x, int y)
{
    if (code == GUI_EV_TICK || !shown())
        return false;
    bool on = peace_at(x, y), down = code == GUI_EV_LEFT_DOWN || code == GUI_EV_RIGHT_DOWN;
    bool up = code == GUI_EV_LEFT_UP || code == GUI_EV_RIGHT_UP;
    if (down) {
        held = on, map_drag = !on;
        if (on && code == GUI_EV_LEFT_DOWN)
            clicked(x, y);
        return on;
    }
    if (up) {
        bool ours = held;
        held = map_drag = false;
        return ours;
    }
    return held || (on && !map_drag);
}

/* told by the simulation, on every computer: only what concerns the player at this one */
void peace_news(PeaceNews what, uint32_t from, uint32_t to, uint32_t tribute)
{
    rt_log("peace: news %d from %u to %u", what, from, to);
    uint32_t who = from == me() ? to : from;
    if ((from != me() && to != me()) || (what == NEWS_REFUSED && from == me()))
        return;
    if (nnews == NEWS_KEPT)
        memmove(news, news + 1, sizeof *news * (size_t)--nnews);
    if (!nnews)
        news_since = host_time_us();
    news[nnews++] = (News){what, who, tribute, from == me()};
}

MOD("peace_view", 0);
