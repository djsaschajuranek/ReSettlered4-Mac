/* The drawer's ring: every job runs once, in order, with what it was given, and a wait ends. The
 * counters turn over on the way. Worth building with -fsanitize=thread, too. */
#include <SDL3/SDL.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

/* SDL's own are in a library the thread sanitizer does not see into */
#define SDL_GetAtomicU32(a) __atomic_load_n(&(a)->value, __ATOMIC_SEQ_CST)
#define SDL_SetAtomicU32(a, v) __atomic_exchange_n(&(a)->value, v, __ATOMIC_SEQ_CST)
#define SDL_GetAtomicInt(a) __atomic_load_n(&(a)->value, __ATOMIC_SEQ_CST)
#define SDL_SetAtomicInt(a, v) __atomic_exchange_n(&(a)->value, v, __ATOMIC_SEQ_CST)
#include "../runtime/drawer.c"

#define JOBS 300000u

static uint32_t ran, bytes_wrong, order_wrong;      /* the drawer's until draw_wait */
static bool expect_fatal;

int settings_get(const char *key, int fallback) { (void)key; return fallback; }
void rt_log(const char *fmt, ...) { (void)fmt; }
void host_backtrace(void) {}
void fatal(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    puts(expect_fatal ? ": told, as it should" : ": not expected");
    fflush(stdout);
    _Exit(expect_fatal ? 0 : 1);
}

typedef struct { uint32_t number, n; uint8_t px[]; } Given;

static void take(void *args)
{
    const Given *g = args;
    order_wrong += g->number != ran++;
    for (uint32_t i = 0; i < g->n; i += g->n > 4096 ? 997 : 1)
        bytes_wrong += g->px[i] != (uint8_t)(g->number + i);
    if (g->number % 5003 == 0)
        SDL_DelayNS(300000);    /* the ring fills up */
}

static void fail(void *args)
{
    (void)args;
    draw_fatal("a job that fails");
}

int main(void)
{
    Uint64 seed = 7;
    draw_start();
    if (draw_here())
        return puts("no second core, nothing to test"), 0;
    uint32_t old = draw_mark();
    for (uint32_t k = 0; k < JOBS; k++) {
        uint32_t r = SDL_rand_bits_r(&seed), n = r % 1000 == 0 ? LARGE + r % 5000 : r % 5 == 0 ? r % 200000 : r % 400;
        Given *g = draw_room(take, sizeof *g + n);
        g->number = k, g->n = n;
        for (uint32_t i = 0; i < n; i += n > 4096 ? 997 : 1)
            g->px[i] = (uint8_t)(k + i);
        draw_post();
        if (r % 700 == 1)
            SDL_DelayNS(100000);        /* it falls asleep */
        if (r % 300 == 2) {
            draw_wait(draw_mark());
            if (ran != k + 1)
                return printf("waited, but %u of %u ran\n", ran, k + 1), 1;
        }
        if (k % 1000 == 0)
            draw_wait(old);             /* a mark from long ago, more than a turn of the counters */
    }
    draw_wait(draw_mark());
    printf("%u jobs, %u out of order, %u wrong bytes, counter at %u\n", ran, order_wrong, bytes_wrong, draw_mark());
    if (ran != JOBS || order_wrong || bytes_wrong)
        return 1;
    expect_fatal = true;
    draw_later(fail, &(int){0}, sizeof(int));
    for (int i = 0; i < 5000; i++) {
        draw_here();
        SDL_Delay(1);
    }
    return puts("a failure was not told"), 1;
}
