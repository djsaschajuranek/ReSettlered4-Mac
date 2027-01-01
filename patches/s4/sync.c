/* --sync-log FILE: after every tick of the simulation, the tick, the random generator, the
 * update check's CRC and what the game's own sync trace rings gained during the tick, so
 * two players' logs (tools/synccmp.py) show the first tick and step where they part.
 * Without it a network game keeps the last half minute of that in memory and writes it to
 * desync-TICK.txt in the data folder when the players' games part: both files together tell why. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "addr.h"
#include "mod.h"

void autosave_tick(uint32_t tick);      /* autosave.c */
void fairai_tick(uint32_t tick);        /* fairai.c */
void peace_tick(uint32_t tick);         /* peace.c */
void dark_tribe_tick(void);             /* dark_tribe.c */
void carriers_tick(void);               /* carriers.c */

static FILE *out;
#define KEPT (32u << 20)
static char *kept;
static uint64_t kept_n;

static void put(const char *s, size_t n)
{
    if (out) {
        fwrite(s, 1, n, out);
        return;
    }
    for (size_t i = 0; i < n; i++)
        kept[kept_n++ % KEPT] = s[i];
}

static void write_kept(uint32_t tick)
{
    char path[1200];
    snprintf(path, sizeof path, "%s/desync-%u.txt", opt.user_dir ? opt.user_dir : ".", tick);
    FILE *f = fopen(path, "wb");
    if (!f)
        return;
    uint64_t from = kept_n > KEPT ? kept_n - KEPT : 0;
    size_t at = (size_t)(from % KEPT), first = (size_t)(kept_n - from) < KEPT - at ? (size_t)(kept_n - from) : KEPT - at;
    fwrite(kept + at, 1, first, f);
    fwrite(kept, 1, (size_t)(kept_n - from) - first, f);
    fclose(f);
    rt_log("desync at tick %u: %s", tick, path);
}
static uint32_t ring_seen[2];

/* only number conversions: a game format with %s or %n is written as raw values */
static int format_ok(const char *f)
{
    for (; *f; f++) {
        if (*f != '%')
            continue;
        f++;
        while (*f == '-' || *f == '0' || *f == '#' || *f == ' ' || *f == '+' || (*f >= '1' && *f <= '9'))
            f++;
        if (!*f || !strchr("diuxXc%", *f))
            return 0;
    }
    return 1;
}

static void drain(int which, uint32_t ring_ptr)
{
    uint32_t ring = RD(ring_ptr);
    int32_t now = (int32_t)RD(ring);
    if (now < 0)
        return;
    char line[512];
    for (uint32_t i = ring_seen[which]; i != (uint32_t)now; i = (i + 1) % SYNC_RING_SIZE) {
        uint32_t e = ring + 8 + i * SYNC_RING_ENTRY;
        uint32_t a[5];
        for (int k = 0; k < 5; k++)
            a[k] = RD(e + 4 + 4 * k);
        const char *fmt = RD(e) ? gstr(RD(e)) : "";
        int n;
        if (format_ok(fmt)) {
            n = snprintf(line, sizeof line - 1, fmt, a[0], a[1], a[2], a[3], a[4]);
            if (n < 0 || n > (int)sizeof line - 2)
                n = (int)sizeof line - 2;
        } else
            n = snprintf(line, sizeof line, "%08x %08x %08x %08x %08x %08x", RD(e), a[0], a[1], a[2], a[3], a[4]);
        /* the trace's lines start with "==> " and some end in a newline */
        while (n > 0 && (line[n - 1] == '\n' || line[n - 1] == '\r'))
            n--;
        put(which ? "  b " : "  a ", 4);
        put(line, (size_t)n);
        put("\n", 1);
    }
    ring_seen[which] = (uint32_t)now;
}

static void rings_from_now(void)
{
    for (int w = 0; w < 2; w++) {
        int32_t i = (int32_t)RD(RD(w ? SYNC_RING_B_PTR : SYNC_RING_A_PTR));
        ring_seen[w] = i < 0 ? 0 : (uint32_t)i;
    }
}

static void note(uint32_t tick, uint32_t state)
{
    char line[160];
    int n = snprintf(line, sizeof line, "tick %u seed %08x count %u crc %08x\n", tick, RD(state + GAME_SEED),
                     RD(state + GAME_SEED_COUNT), RD(UPDATE_CRC));
    put(line, (size_t)n);
    drain(0, SYNC_RING_A_PTR);
    drain(1, SYNC_RING_B_PTR);
}

MOD_REPLACE(FN_GAME_RUN)
{
    static uint32_t last, parted, written;
    uint32_t state = RD(GAME_STATE_PTR), tick = RD(state + GAME_TICK);
    bool keeps = !opt.sync_log && RD(RD(GAME_SETTINGS_PTR) + GS_KIND) == GS_KIND_NETWORK;
    if (opt.sync_log && !out) {
        out = fopen(opt.sync_log, "wb");
        if (!out)
            fatal("--sync-log: cannot write %s", opt.sync_log);
        rings_from_now();
    }
    if (keeps && !kept)
        kept = malloc(KEPT);
    keeps &= kept != NULL;
    if (keeps && tick != last + 1)      /* another game */
        kept_n = 0, written = 0, parted = RD(DESYNC_RANDOM) ^ RD(DESYNC_UPDATE), rings_from_now();
    MOD_ORIGINAL(FN_GAME_RUN);
    last = tick;
    if (out || keeps)
        note(tick, state);
    if (out)
        fflush(out);
    uint32_t differ = RD(DESYNC_RANDOM) ^ RD(DESYNC_UPDATE);
    if (keeps && differ != parted && written < 2)
        written++, parted = differ, write_kept(tick);
    carriers_tick();
    fairai_tick(tick);
    peace_tick(tick);
    dark_tribe_tick();
    autosave_tick(tick);
}

MOD("sync_log", 0);
