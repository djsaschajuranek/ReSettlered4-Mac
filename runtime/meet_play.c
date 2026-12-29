/* The connection of meet.c as the game's network. The game asks for messages only when it has
 * time (not while it loads a map), so a thread answers the other side and sends again what
 * got lost. */
#include "meet.h"

#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "peer.h"
#include "rt.h"

static Meet *meet;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static int dropped;
static pthread_t keeper;
static atomic_bool stop;

static uint64_t seconds(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec;
}

static void *keep(void *unused)
{
    (void)unused;
    for (uint64_t last = seconds(); !stop; usleep(5000)) {
        uint64_t now = seconds();
        pthread_mutex_lock(&lock);
        /* iOS stopped the program in the background and may have taken the sockets away */
        if (now - last > 2)
            meet_resume(meet);
        meet_tick(meet);
        pthread_mutex_unlock(&lock);
        last = now;
    }
    return NULL;
}

/* On the game's thread, for the log: every change, and once a minute how the line is */
static void report(void)
{
    static uint64_t next, minute;
    static MeetState state = MEET_CONNECTED;
    uint64_t now = seconds();
    if (now < next)
        return;
    next = now + 1;
    pthread_mutex_lock(&lock);
    MeetInfo i = meet_info(meet);
    int lost = dropped;
    pthread_mutex_unlock(&lock);
    if (i.state != state)
        rt_log("meet: %s", i.state == MEET_CONNECTED ? "connected again" : "the other side does not answer");
    if (i.state == MEET_CONNECTED && now >= minute) {
        rt_log("meet: IPv%d%s, answer in %d ms, at most %d, lost %d of %d, thrown away %d", i.family,
               i.cellular ? " cellular" : "", i.rtt_ms, i.rtt_max_ms, i.lost, i.sent, lost);
        minute = now + 60;
    }
    state = i.state;
}

static void link_send(const void *data, int len)
{
    pthread_mutex_lock(&lock);
    dropped += !meet_send(meet, data, len);
    pthread_mutex_unlock(&lock);
}

static bool link_offer(const void *data, int len)
{
    pthread_mutex_lock(&lock);
    bool sent = !meet_half_full(meet) && meet_send(meet, data, len);
    pthread_mutex_unlock(&lock);
    return sent;
}

void meet_say(uint32_t seq, const void *data, int len)
{
    pthread_mutex_lock(&lock);
    if (meet)
        meet_voice(meet, seq, data, len);
    pthread_mutex_unlock(&lock);
}

static int link_recv(void *data, int size)
{
    report();
    pthread_mutex_lock(&lock);
    int n = meet_recv(meet, data, size);
    pthread_mutex_unlock(&lock);
    return n;
}

static void start_keeper(void)
{
    stop = false;
    if (pthread_create(&keeper, NULL, keep, NULL))
        fatal("no thread for the connection to the other player");
}

void meet_go(void)
{
    static PeerLink link = {.send = link_send, .offer = link_offer, .recv = link_recv};
    pthread_mutex_lock(&lock);
    meet_start(meet);
    link.number = meet_number(meet);
    link.session++;
    dropped = 0;
    pthread_mutex_unlock(&lock);
    peer_link = &link;
}

void meet_play(Meet *m)
{
    meet = m;
    meet_go();
    start_keeper();
}

bool meet_begin(void)
{
    meet_end();
    meet = meet_open();
    if (meet)
        start_keeper();
    return meet != NULL;
}

void meet_end(void)
{
    peer_link = NULL;
    if (!meet)
        return;
    stop = true;
    pthread_join(keeper, NULL);
    pthread_mutex_lock(&lock);          /* the voice's thread may be sending */
    meet_close(meet);
    meet = NULL;
    pthread_mutex_unlock(&lock);
}

bool meet_own_code(char *out, size_t n)
{
    pthread_mutex_lock(&lock);
    bool ok = meet && meet_code(meet, out, n);
    pthread_mutex_unlock(&lock);
    return ok;
}

MeetJoin meet_other_code(const char *text)
{
    pthread_mutex_lock(&lock);
    MeetJoin j = meet ? meet_join(meet, text) : MEET_NO_CODE;
    pthread_mutex_unlock(&lock);
    return j;
}

bool meet_state(MeetInfo *i)
{
    pthread_mutex_lock(&lock);
    bool open = meet != NULL;
    if (open)
        *i = meet_info(meet);
    pthread_mutex_unlock(&lock);
    return open;
}

void meet_by_files(const char *own, const char *other)
{
    char code[MEET_CODE_MAX] = "", text[1000];
    Meet *m = meet_open();
    if (!m)
        fatal("--meet: no network");
    for (int i = 0; i < 6000; i++, usleep(10000)) {
        meet_tick(m);
        FILE *f;
        if (!*code && meet_code(m, code, sizeof code) && (f = fopen(own, "w"))) {
            fputs(code, f);
            fclose(f);
        }
        if (*code && i % 50 == 0 && (f = fopen(other, "r"))) {
            text[fread(text, 1, sizeof text - 1, f)] = 0;
            fclose(f);
            meet_join(m, text);
        }
        if (meet_info(m).state == MEET_CONNECTED) {
            meet_play(m);
            return;
        }
    }
    fatal("--meet: the other side did not answer within a minute");
}
