/* A saved game for two goes on over the direct connection (peer.h). The host opens the save;
 * the other computer gets the file and enters the lobby by itself. On a Mac the lobby has a
 * button for it, which opens the code exchange (internet.c). */
#if defined(S4R_MEET)
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "addr.h"
#include "mod.h"
#include "peace.h"
#include "peer.h"
#include "rt.h"

/* The other side asks until it gets the offer: what is sent before both have left the code
 * page is lost. Then the file follows in parts, in order. Numbers are little endian. */
enum { ASK = 'A', OFFER = 'O', PART = 'P' };
#define NAME_MAX_LEN 63
#define OFFER_SIZE 6                    /* kind, seat, the file's size; the name follows */
#define PART_BYTES 1100                 /* one packet of meet.c */
#define SAVE_MAX (32u << 20)
#define AT(fn) AT_(fn)                  /* the address of a FN_ macro */
#define AT_(fn) 0x##fn##u

static unsigned session;
static char save_name[NAME_MAX_LEN + 1];        /* the host's save, then the one received */
/* host */
static bool asked;
static uint8_t *file;
static uint32_t file_size, file_at;
/* guest */
static bool offered, stored, joined, played;
static uint8_t seat;
static time_t next_ask;

static void drop_file(void)
{
    free(file);
    file = NULL;
}

static bool linked(void)
{
    if (!peer_link)
        return false;
    if (session != peer_link->session) {
        session = peer_link->session;
        asked = offered = stored = joined = played = false;
        next_ask = 0;
        drop_file();
    }
    return true;
}

static bool send_message(const uint8_t *body, uint32_t n)
{
    uint8_t m[PEER_PORTS + 1 + PART_BYTES] = {0};
    memcpy(m + PEER_PORTS, body, n);
    return peer_link->offer(m, (int)(PEER_PORTS + n));
}

/* the name comes from the other computer: it must stay a file in the folder Save */
static bool good_name(const char *s)
{
    if (!*s || *s == '.')
        return false;
    for (; *s; s++)
        if ((uint8_t)*s < ' ' || strchr("/\\:*?\"<>|", *s))
            return false;
    return true;
}

static uint8_t *read_all(const char *path, uint32_t *size)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    rewind(f);
    uint8_t *p = n > 0 && n <= (long)SAVE_MAX ? malloc((size_t)n) : NULL;
    if (p && fread(p, 1, (size_t)n, f) != (size_t)n) {
        free(p);
        p = NULL;
    }
    fclose(f);
    *size = p ? (uint32_t)n : 0;
    return p;
}

/* a save of the same name with other contents stays as NAME.exe.bak, .bak2 and so on */
static bool store(void)
{
    char guest[NAME_MAX_LEN + 16], host[1200], other[1210];
    snprintf(guest, sizeof guest, "Save\\%s.exe", save_name);
    if (!vfs_write_path(guest, host, sizeof host))
        return false;
    uint32_t old_size;
    uint8_t *old = read_all(host, &old_size);
    bool same = old && old_size == file_size && !memcmp(old, file, file_size);
    free(old);
    if (same)
        return true;
    snprintf(other, sizeof other, "%s.new", host);
    FILE *f = fopen(other, "wb");
    if (!f)
        return false;
    bool ok = fwrite(file, 1, file_size, f) == file_size;
    ok = !fclose(f) && ok;
    char bak[1210];
    snprintf(bak, sizeof bak, "%s.bak", host);
    for (int i = 2; i < 100 && !access(bak, F_OK); i++)
        snprintf(bak, sizeof bak, "%s.bak%d", host, i);
    if (ok && old && (!access(bak, F_OK) || rename(host, bak)))
        ok = false;
    if (!ok || rename(other, host)) {
        remove(other);
        return false;
    }
    return true;
}

static void control(const void *data, int len)
{
    const uint8_t *p = data;
    if (len < 1 || !linked())
        return;
    if (*p == ASK)
        asked = true;
    else if (*p == OFFER && time(NULL) > next_ask + 5)
        rt_log("invite: an offer nobody asked for");      /* a host never takes a file */
    else if (*p == OFFER && len > OFFER_SIZE && len - OFFER_SIZE <= NAME_MAX_LEN && !stored) {
        uint32_t size = p[2] | p[3] << 8 | p[4] << 16 | (uint32_t)p[5] << 24;
        char name[NAME_MAX_LEN + 1] = "";
        memcpy(name, p + OFFER_SIZE, (size_t)(len - OFFER_SIZE));
        if (p[1] >= 8 || !size || size > SAVE_MAX || !good_name(name)) {
            rt_log("invite: an offer that makes no sense");
            return;
        }
        drop_file();
        file = malloc(size);
        if (!file)
            return;
        strcpy(save_name, name);
        seat = p[1];
        file_size = size;
        file_at = 0;
        offered = true;
        rt_log("invite: %s.exe, %u bytes, seat %d", save_name, size, seat + 1);
    } else if (*p == PART && offered && !stored && file && (uint32_t)(len - 1) <= file_size - file_at) {
        memcpy(file + file_at, p + 1, (size_t)(len - 1));
        file_at += (uint32_t)(len - 1);
        if (file_at == file_size) {
            offered = stored = store();
            next_ask = time(NULL) + (stored ? 0 : 10);
            rt_log("invite: %s.exe %s", save_name, stored ? "received" : "could not be written");
            drop_file();
        }
    }
}

static uint32_t saved_network_game(bool host)
{
    uint32_t s = RD(GAME_SETTINGS_PTR);
    return s && RB(s + GS_SAVED) && RD(s + GS_KIND) == GS_KIND_NETWORK && !RB(s + GS_HOST) == !host ? s : 0;
}

/* the first other seat of a person, taken or not, -1 if none */
static int other_seat(uint32_t s, bool taken)
{
    for (uint32_t i = 0; i < RD(s + GS_SEATS) && i < 8; i++)
        if (i != RB(s + GS_SEAT) && RD(s + GS_SEAT_KIND + 4 * i) == GS_PERSON &&
            (taken || !RD(s + GS_SEAT_ADDRESS + 4 * i)))
            return (int)i;
    return -1;
}

/* The lobby announces a save by its map, "<NAME>" for a random one, else "Map\Multiplayer\NAME.map",
 * and the other computer lists it only if its own Save has NAME.exe. The file here may be called
 * otherwise, as every autosave is. */
static const char *announced_name(uint32_t s)
{
    static char name[NAME_MAX_LEN + 1];
    uint32_t text = RD(s + GS_MAP_NAME);
    const char *p = text ? gstr(text) : "", *cut = strrchr(p, '\\');
    if (cut)
        p = cut + 1;
    const char *end = *p == '<' ? strrchr(p++, '>') : strrchr(p, '.');
    if (!end || end <= p || end - p > NAME_MAX_LEN)
        return save_name;
    snprintf(name, sizeof name, "%.*s", (int)(end - p), p);
    return good_name(name) ? name : save_name;
}

static void serve(void)
{
    uint32_t s = saved_network_game(true);
    if (!linked() || !s || !*save_name || (offered && !stored))
        return;
    if (asked && !file) {
        char guest[NAME_MAX_LEN + 16], host[1200];
        int free_one = other_seat(s, false);
        snprintf(guest, sizeof guest, "Save\\%s.exe", save_name);
        if (free_one < 0 || !vfs_lookup(guest, host, sizeof host) || !(file = read_all(host, &file_size))) {
            asked = false;
            rt_log("invite: no free seat or no %s", guest);
            return;
        }
        const char *name = announced_name(s);
        size_t n = strlen(name);
        uint8_t m[OFFER_SIZE + NAME_MAX_LEN] = {OFFER, (uint8_t)free_one, (uint8_t)file_size, (uint8_t)(file_size >> 8),
                                                (uint8_t)(file_size >> 16), (uint8_t)(file_size >> 24)};
        memcpy(m + OFFER_SIZE, name, n);
        file_at = 0;
        if (!send_message(m, (uint32_t)(OFFER_SIZE + n))) {
            drop_file();
            return;
        }
        rt_log("invite: sending %s.exe as %s.exe, %u bytes, seat %d", save_name, name, file_size, free_one + 1);
    }
    while (file) {
        uint8_t m[1 + PART_BYTES] = {PART};
        uint32_t n = file_size - file_at < PART_BYTES ? file_size - file_at : PART_BYTES;
        memcpy(m + 1, file + file_at, n);
        if (!send_message(m, 1 + n))
            return;
        file_at += n;
        if (file_at == file_size) {
            drop_file();
            asked = false;              /* it asked again while the offer was on its way */
            rt_log("invite: sent");
        }
    }
}

MOD_REPLACE(FN_START_SAVE)
{
    /* std::string: allocator, text, length, capacity */
    uint32_t text = ARG(1), n = ARG(2);
    bool ok = text && n && n <= NAME_MAX_LEN;
    if (ok)
        memcpy(save_name, MEM_PTR(text), n);
    save_name[ok ? n : 0] = 0;
    MOD_ORIGINAL(FN_START_SAVE);
}

extern uint32_t invite_button;          /* menu.c */
bool internet_connected(void);          /* internet.c */
bool internet_page(bool invite);

static bool clicked;

static void gui(uint32_t import, uint32_t value)
{
    PUSH32(value);
    PUSH32(invite_button);
    PUSH32(LOBBY_DIALOG);
    PUSH32(RD(GUI_OBJECT));
    guest_call(RD(import));
}

MOD_REPLACE(FN_LOBBY_EVENT)
{
    static uint32_t text;
    uint32_t kind = ARG(0);
    if (invite_button && kind == MENU_EVENT_CLICK && (ARG(1) & 0xffff) == invite_button) {
        PUSH32(MENU_SOUND_CLICK);
        guest_call(FN_MENU_SOUND);
        ESP += 4;
        clicked = true;
        MOD_RETURN(0, 1);
        return;
    }
    MOD_ORIGINAL(FN_LOBBY_EVENT);
    if (kind || !invite_button)
        return;
    CPU saved = cpu;
    uint32_t s = saved_network_game(true);
    if (!text)
        text = guest_strdup(RD(GAME_LANGUAGE) == 1 ? "Spieler einladen" : "Invite player");
    gui(IMP_GUI_SET_TEXT, text);
    /* the dialog opens before the lobby clears the addresses of the last time */
    gui(IMP_GUI_VISIBILITY, s && other_seat(s, true) >= 0 && !internet_connected());
    cpu = saved;
}

/* the load screen's own start, for the network with the other player in it */
static void start_again(void)
{
    uint32_t n = (uint32_t)strlen(save_name);
    PUSH32(n + 2);
    guest_call(FN_NEW);
    ESP += 4;
    /* the byte before the text counts its other owners; the callee frees it */
    uint32_t block = EAX;
    WB(block, 0);
    gstrcpy(block + 1, save_name);
    PUSH32(n);
    PUSH32(n);
    PUSH32(block + 1);
    PUSH32(0);
    guest_call(AT(FN_START_SAVE));
    ESP += 16;
}

MOD_REPLACE(FN_LOBBY_FRAME)
{
    CPU saved = cpu;
    if (clicked) {
        clicked = false;
        if (*save_name && internet_page(true)) {
            start_again();
            cpu = saved;
            MOD_RETURN(0, 1);
            return;
        }
    }
    serve();
    cpu = saved;
    MOD_ORIGINAL(FN_LOBBY_FRAME);
}

static uint32_t event_number(uint32_t event) { return RD(event + 4); }

MOD_REPLACE(FN_LAN_EVENT)
{
    /* entering without the save ends in an error of the game */
    if (linked() && offered && !stored && event_number(ARG(0)) == LAN_JOIN) {
        MOD_RETURN(4, 1);
        return;
    }
    MOD_ORIGINAL(FN_LAN_EVENT);
}

MOD_REPLACE(FN_LAN_FRAME)
{
    static uint32_t event;
    if (linked()) {
        time_t now = time(NULL);
        /* back at this screen after a game: the host may have another save */
        if (played)
            offered = stored = joined = played = false, next_ask = 0;
        if (!offered && now >= next_ask) {
            uint8_t ask = ASK;
            next_ask = now + 1;
            send_message(&ask, 1);
        }
        if (stored && !joined && RD(LAN_FOUND) && RB(ECX + LAN_ENTRY_SAVED)) {
            CPU saved = cpu;
            joined = true;
            rt_log("invite: entering the game");
            if (!event)
                event = guest_alloc(32);
            WD(event + 4, LAN_JOIN);
            WD(LAN_SELECTED, 0);
            PUSH32(event);
            guest_call(AT(FN_LAN_EVENT));
            cpu = saved;
        }
    }
    MOD_ORIGINAL(FN_LAN_FRAME);
}

/* The save says where its owner sat; the invited one sits elsewhere. */
MOD_REPLACE(FN_SAVE_GENERAL)
{
    uint32_t path = ARG(0), out = ARG(1);
    char file_name[NAME_MAX_LEN + 8];
    snprintf(file_name, sizeof file_name, "%s.exe", save_name);     /* not the map of that name */
    const char *name = path ? gstr(path) : "", *cut = strrchr(name, '\\');
    bool mine = linked() && stored && !strcasecmp(cut ? cut + 1 : name, file_name);
    MOD_ORIGINAL(FN_SAVE_GENERAL);
    if (mine)
        WB(out + GENERAL_SEAT, seat);
}

MOD_REPLACE(FN_LOAD_PLAYERS)
{
    uint32_t stream = ARG(1);
    MOD_ORIGINAL(FN_LOAD_PLAYERS);
    peace_load(stream);
    if (linked() && stored && saved_network_game(false)) {
        WD(LOCAL_PLAYER, seat + 1u);
        played = true;
    }
}

static void init(void) { peer_control = control; }

MOD("invite", init);
#endif
