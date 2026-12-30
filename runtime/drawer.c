/* The drawer: a thread of its own for everything gpu.c and sharp.c do. The game's thread writes what is to be drawn into
 * a ring, with copies of all it needs, and goes on; the drawer works through it in the same order. It never reads or
 * writes the game's memory, so the simulation, which has to run the same on every computer of a game, knows nothing of
 * it. At the end of a frame (gpu_flush) the game's thread waits until the ring is empty: no frame is ever behind.
 *
 * Functions with two sides begin with draw_here(): false on the game's thread, which then leaves a job; true on the
 * drawer, and everywhere when there is none. */
#include <SDL3/SDL.h>
#include <stdlib.h>
#include <string.h>

#include "host.h"
#include "mod.h"
#include "rt.h"

#define RING (8u << 20)
#define LARGE (1u << 20)        /* from here on in memory of its own */
#define SPIN_NS 40000           /* a look at the ring costs less than a sleep, for so long */

typedef struct {
    void (*run)(void *);        /* NULL: go on at the ring's start */
    void *large;
    uint32_t size;              /* with this header */
    uint32_t pad[3];
} Job;
SDL_COMPILE_TIME_ASSERT(job, sizeof(Job) == 32);

static uint8_t *ring;
static SDL_AtomicU32 written, done;     /* bytes since the start, around and around */
static SDL_AtomicU32 wanted;            /* what the game's thread waits for */
static uint32_t room_end;
static SDL_AtomicInt sleeps, waits, failed;
static SDL_Mutex *lock;
static SDL_Condition *work, *ready;
static char failure[4096];
static _Thread_local bool drawer;

bool draw_here(void)
{
    static bool told;
    if (drawer || !ring)
        return true;
    if (!SDL_GetAtomicInt(&failed))
        return false;
    if (!told) {
        told = true;
        fatal("%s", failure);
    }
    return true;
}

bool draw_failed(void) { return ring && SDL_GetAtomicInt(&failed); }

/* Whether the drawer has come to a mark. Counted back from what is written, as a mark may be older than half a turn of
 * the counter. */
static bool there(uint32_t to)
{
    uint32_t w = SDL_GetAtomicU32(&written);
    return w - SDL_GetAtomicU32(&done) <= w - to;
}

static void run_all(uint32_t to)
{
    for (uint32_t at = SDL_GetAtomicU32(&done); at != to;) {
        Job *j = (Job *)(ring + at % RING);
        if (j->run)
            j->run(j->large ? j->large : j + 1);
        free(j->large);
        at += j->size;
        SDL_SetAtomicU32(&done, at);
        if (SDL_GetAtomicInt(&waits) && there(SDL_GetAtomicU32(&wanted))) {
            SDL_LockMutex(lock);
            SDL_SignalCondition(ready);
            SDL_UnlockMutex(lock);
        }
    }
}

static int SDLCALL draw(void *arg)
{
    (void)arg;
    drawer = true;
    SDL_SetCurrentThreadPriority(SDL_THREAD_PRIORITY_HIGH);
    for (;;) {
        uint32_t at = SDL_GetAtomicU32(&done), to = SDL_GetAtomicU32(&written);
        for (uint64_t from = SDL_GetTicksNS(); to == at && SDL_GetTicksNS() - from < SPIN_NS; to = SDL_GetAtomicU32(&written))
            SDL_CPUPauseInstruction();
        if (to != at) {
            run_all(to);
            continue;
        }
        SDL_LockMutex(lock);
        SDL_SetAtomicInt(&sleeps, 1);
        while (SDL_GetAtomicU32(&written) == at)
            SDL_WaitCondition(work, lock);
        SDL_SetAtomicInt(&sleeps, 0);
        SDL_UnlockMutex(lock);
    }
    return 0;
}

/* the game's thread: until the drawer has come so far */
static void wait_until(uint32_t to)
{
    for (uint64_t from = SDL_GetTicksNS(); !there(to) && SDL_GetTicksNS() - from < SPIN_NS;)
        SDL_CPUPauseInstruction();
    if (!there(to)) {
        SDL_LockMutex(lock);
        SDL_SetAtomicU32(&wanted, to);
        SDL_SetAtomicInt(&waits, 1);
        while (!there(to) && !SDL_GetAtomicInt(&failed))
            SDL_WaitConditionTimeout(ready, lock, 20);  /* a drawer that failed does not signal */
        SDL_SetAtomicInt(&waits, 0);
        SDL_UnlockMutex(lock);
    }
    draw_here();                /* says so if it failed */
}

/* the card's library must not be taken down under it */
static void finish(void)
{
    if (!drawer && !SDL_GetAtomicInt(&failed))
        wait_until(SDL_GetAtomicU32(&written));
}

void draw_start(void)
{
    if (ring || !settings_get("draw_thread", 1) || SDL_GetNumLogicalCPUCores() < 2)
        return;
    uint8_t *mem = SDL_aligned_alloc(64, RING);
    lock = SDL_CreateMutex(), work = SDL_CreateCondition(), ready = SDL_CreateCondition();
    SDL_Thread *t = mem && lock && work && ready ? (ring = mem, SDL_CreateThread(draw, "drawer", NULL)) : NULL;
    if (t) {
        SDL_DetachThread(t);
        atexit(finish);
        return;
    }
    ring = NULL;
    SDL_aligned_free(mem);
    rt_log("no thread for drawing: %s", SDL_GetError());
}

void draw_wait(uint32_t mark)
{
    if (!draw_here())
        wait_until(mark);
}

uint32_t draw_mark(void) { return SDL_GetAtomicU32(&written); }

/* room for n bytes that go with a job; draw_post sends it off */
void *draw_room(void (*run)(void *), size_t n)
{
    void *large = NULL;
    if (n >= LARGE && !(large = malloc(n)))
        fatal("out of memory for what is to be drawn");
    uint32_t size = (uint32_t)(sizeof(Job) + (large ? 0 : (n + 31) & ~(size_t)31)), at = SDL_GetAtomicU32(&written), left = RING - at % RING;
    if (left < size) {
        wait_until(at + left - RING);
        *(Job *)(ring + at % RING) = (Job){.size = left};
        at += left;             /* goes off with the job: nobody would wake the drawer for this alone */
    }
    wait_until(at + size - RING);
    Job *j = (Job *)(ring + at % RING);
    *j = (Job){.run = run, .large = large, .size = size};
    room_end = at + size;
    return large ? large : j + 1;
}

void draw_post(void)
{
    SDL_SetAtomicU32(&written, room_end);
    if (SDL_GetAtomicInt(&sleeps)) {
        SDL_LockMutex(lock);
        SDL_SignalCondition(work);
        SDL_UnlockMutex(lock);
    }
}

void draw_later(void (*run)(void *), const void *args, size_t n)
{
    if (draw_here()) {
        run((void *)args);
        return;
    }
    memcpy(draw_room(run, n), args, n);
    draw_post();
}

/* fatal() on the drawer: the window with the message and the screenshot need the game's thread, which hears of it as soon
 * as it waits. Does not return there. */
void draw_fatal(const char *msg)
{
    if (!drawer)
        return;
    host_backtrace();
    SDL_strlcpy(failure, msg, sizeof failure);
    SDL_SetAtomicInt(&failed, 1);
    for (;;)
        SDL_Delay(1000);
}
