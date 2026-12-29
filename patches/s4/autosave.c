/* Saves the running game every ten minutes with the game's own save function, in turn as
 * Autosave1 to Autosave3, so a save cut off by a crash leaves two older ones. */
#include <stdio.h>
#include <sys/stat.h>
#include <time.h>

#include "addr.h"
#include "mod.h"
#include "rt.h"

#define SLOTS 3
#define PAUSE_GAP 2             /* seconds between two ticks that count as a pause */

/* the free slot, else the oldest */
static int next_slot(void)
{
    int best = 1;
    time_t oldest = 0;
    for (int i = 1; i <= SLOTS; i++) {
        char guest[32], host[1200];
        struct stat st;
        snprintf(guest, sizeof guest, "Save\\Autosave%d.exe", i);
        if (!vfs_lookup(guest, host, sizeof host) || stat(host, &st))
            return i;
        if (i == 1 || st.st_mtime < oldest) {
            oldest = st.st_mtime;
            best = i;
        }
    }
    return best;
}

static void save(void)
{
    static uint32_t name[SLOTS + 1], string;
    char s[32];
    int slot = next_slot();
    int n = snprintf(s, sizeof s, "Autosave%d.exe", slot);
    CPU saved = cpu;
    if (!name[slot])
        name[slot] = guest_strdup(s);
    if (!string)
        string = guest_alloc(16);
    /* std::string: allocator, text, length, capacity; the callee only reads it */
    WD(string, 0);
    WD(string + 4, name[slot]);
    WD(string + 8, (uint32_t)n);
    WD(string + 12, (uint32_t)n);
    PUSH32(string);
    guest_call(FN_SAVE_GAME);
    ESP += 4;
    bool ok = EAX & 0xff;
    rt_log("autosave: %s %s", s, ok ? "saved" : "failed");
    PUSH32(1);
    PUSH32(0);
    PUSH32(ok ? MESSAGE_SAVED : MESSAGE_SAVE_FAILED);
    guest_call(FN_SHOW_MESSAGE);
    cpu = saved;
}

/* after every tick of the simulation, between two ticks (sync.c) */
void autosave_tick(uint32_t tick)
{
    static uint32_t last_tick;
    static time_t last, played;
    int minutes = settings_get("autosave", 10);
    time_t now = time(NULL);
    if (tick != last_tick + 1)          /* another game */
        played = 0;
    else if (now > last && now - last <= PAUSE_GAP)
        played += now - last;
    last_tick = tick;
    last = now;
    if (minutes > 0 && played >= minutes * 60) {
        played = 0;
        save();
        last = time(NULL);
    }
}

MOD("autosave", 0);
