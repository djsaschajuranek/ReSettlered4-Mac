/* The connection test over the real network, from a Mac's command line:
 *   cc -Iruntime tests/meet_live.c runtime/meet.c -o build/meet_live && build/meet_live [seconds]
 * It prints its code and reads the other side's from standard input. */
#include "meet.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    int seconds = argc > 1 ? atoi(argv[1]) : 120;
    char code[MEET_CODE_MAX] = "", line[1000];
    MeetState last = MEET_PREPARING;
    Meet *m = meet_open();
    if (!m)
        return 1;
    fcntl(0, F_SETFL, O_NONBLOCK);
    for (int t = 0; t < seconds * 100; t++, usleep(10000)) {
        meet_tick(m);
        if (!*code && meet_code(m, code, sizeof code)) {
            puts(code);
            fflush(stdout);
        }
        ssize_t n = read(0, line, sizeof line - 1);
        if (n > 0) {
            line[n] = 0;
            fprintf(stderr, "join: %d\n", meet_join(m, line));
        }
        MeetInfo i = meet_info(m);
        if (i.state != last || t == seconds * 100 - 1)
            fprintf(stderr, "%5.1f s state %d IPv%d local %d one_code %d v4 %d v6 %d symmetric %d rtt %d max %d lost %d/%d large %d/%d\n",
                    t / 100., i.state, i.family, i.local, i.one_code, i.has_v4, i.has_v6, i.v4_symmetric, i.rtt_ms,
                    i.rtt_max_ms, i.lost, i.sent, i.large_lost, i.large_sent);
        last = i.state;
    }
    meet_close(m);
}
