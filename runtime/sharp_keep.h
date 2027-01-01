/* sharp.c: what the network made is kept in a file of the user folder, sharp.cache. A great battle has more
 * pictures than the card holds, so they come and go; and the next game shows its first view at once. The file holds
 * pictures made from the game's own: it stays on this computer, and may be deleted at any time. */
#include <compression.h>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#define KEPT_MAGIC 0x31504b5334ull      /* another number for another network or another draw_big */
#define KEPT_LARGEST (3ll << 30)        /* begun anew when it is larger at the start */
#define KEPT_SLOTS (1u << 19)

typedef struct { uint64_t key; uint32_t packed, raw; } KeptHead;
static struct { uint64_t key; int64_t at; uint32_t packed, raw; } *kept;
static uint32_t nkept;
static int kept_file = -1;
static int64_t kept_end;
static SDL_Mutex *kept_lock;

/* its place in the table, or the free one for it */
static uint32_t kept_slot(uint64_t key)
{
    uint32_t i = (uint32_t)(key >> 20) % KEPT_SLOTS;
    while (kept[i].key && kept[i].key != key)
        i = (i + 1) % KEPT_SLOTS;
    return i;
}

static void kept_note(uint64_t key, int64_t at, uint32_t packed, uint32_t raw)
{
    uint32_t i = kept_slot(key);
    nkept += !kept[i].key;
    kept[i].key = key, kept[i].at = at, kept[i].packed = packed, kept[i].raw = raw;
}

/* a large one takes seconds, so the threads do it, from the menu on (work) */
static void kept_open(void)
{
    char path[1200];
    struct stat st;
    uint64_t magic = KEPT_MAGIC, was = 0;
    snprintf(path, sizeof path, "%s/sharp.cache", opt.user_dir);
    int f = open(path, O_RDWR | O_CREAT, 0644);
    /* a second game with the same folder does without */
    if (f < 0 || flock(f, LOCK_EX | LOCK_NB) || fstat(f, &st) || !(kept = calloc(KEPT_SLOTS, sizeof *kept)) || !(kept_lock = SDL_CreateMutex())) {
        if (f >= 0)
            close(f);
        return;
    }
    if (st.st_size > KEPT_LARGEST || pread(f, &was, 8, 0) != 8 || was != magic) {
        st.st_size = 8;
        if (ftruncate(f, 0) || pwrite(f, &magic, 8, 0) != 8) {
            close(f);
            return;
        }
    }
    KeptHead h;
    for (kept_end = 8; nkept < KEPT_SLOTS / 2 && pread(f, &h, sizeof h, kept_end) == sizeof h; kept_end += (int64_t)sizeof h + h.packed) {
        /* the end of a record is missing: written over */
        if (!h.key || !h.packed || kept_end + (int64_t)sizeof h + h.packed > st.st_size)
            break;
        kept_note(h.key, kept_end + (int64_t)sizeof h, h.packed, h.raw);
    }
    /* full: begun anew, or nothing would ever be added to it */
    if (nkept >= KEPT_SLOTS / 2) {
        memset(kept, 0, KEPT_SLOTS * sizeof *kept);
        nkept = 0, kept_end = 8;
        if (ftruncate(f, 8)) {
            close(f);
            return;
        }
    }
    kept_file = f;
    rt_log("sharp_pixels: %u pictures kept, %lld MB", nkept, (long long)(kept_end >> 20));
}

static bool kept_read(uint64_t key, void *to, uint32_t raw)
{
    if (kept_file < 0)
        return false;
    SDL_LockMutex(kept_lock);
    uint32_t i = kept_slot(key), n = kept[i].key && kept[i].raw == raw ? kept[i].packed : 0;
    int64_t at = kept[i].at;
    SDL_UnlockMutex(kept_lock);
    uint8_t *b = n ? malloc(n) : NULL;
    bool ok = b && pread(kept_file, b, n, at) == (ssize_t)n && compression_decode_buffer(to, raw, b, n, NULL, COMPRESSION_LZFSE) == raw;
    free(b);
    return ok;
}

static void kept_write(uint64_t key, const void *from, uint32_t raw)
{
    if (kept_file < 0)
        return;
    uint8_t *b = malloc(sizeof(KeptHead) + raw);
    size_t n = b ? compression_encode_buffer(b + sizeof(KeptHead), raw, from, raw, NULL, COMPRESSION_LZFSE) : 0;
    if (n) {
        KeptHead h = {key, (uint32_t)n, raw};
        memcpy(b, &h, sizeof h);
        SDL_LockMutex(kept_lock);
        if (nkept < KEPT_SLOTS / 2 && !kept[kept_slot(key)].key && pwrite(kept_file, b, sizeof h + n, kept_end) == (ssize_t)(sizeof h + n)) {
            kept_note(key, kept_end + (int64_t)sizeof h, h.packed, raw);
            kept_end += (int64_t)(sizeof h + n);
        }
        SDL_UnlockMutex(kept_lock);
    }
    free(b);
}
