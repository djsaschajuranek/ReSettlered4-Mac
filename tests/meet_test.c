/* The connection test (runtime/meet.c) between two computers in a simulated internet:
 *   cc -Wall -Wextra -fsanitize=address,undefined tests/meet_test.c -o build/meet_test && build/meet_test */
#define MEET_SIM
#include "../runtime/meet.c"

#include <assert.h>
#include <stdio.h>

typedef enum { OPEN, FIREWALL, CONE, SYMMETRIC, NONE } Net;   /* what stands in front of a phone */
typedef struct { Addr to; uint16_t outside; } Flow;
typedef struct {
    Net v4, v6;
    int id;
    bool asleep;
    uint16_t base;              /* the outside port of a CONE */
    Flow flow[64];
    int nflow;
} Phone;
typedef struct { uint64_t at; Phone *phone; Addr from; int len; uint8_t data[1300]; } Packet;

static uint64_t clock_ms = 1000;
static Phone phones[2];
static Phone *opening;
static Packet wire[4096];
static int nwire, loss_percent, delay_ms, checks;

static uint64_t now_ms(void) { return clock_ms; }
static void random_bytes(void *p, size_t n) { while (n--) ((uint8_t *)p)[n] = (uint8_t)rand(); }
static void stun_lookup(void) {}
static bool net_open(Meet *m) { m->sim = m->sim ? m->sim : opening; m->port = 30000; return true; }
static void net_close(Meet *m) { (void)m; }

static Addr outside_ip(const Phone *p, int family)
{
    if (family == 6)
        return (Addr){6, {0x20, 1, 0, (uint8_t)(p->id + 1), [15] = 5}, 30000};
    return (Addr){4, {80, 1, 1, (uint8_t)(p->id + 1)}, 30000};
}

static Addr net_local(Meet *m, int family, bool *cellular)
{
    Phone *p = m->sim;
    *cellular = true;
    if ((family == 6 ? p->v6 : p->v4) == NONE)
        return (Addr){0};
    if (family == 6 || p->v4 == OPEN || p->v4 == FIREWALL)
        return outside_ip(p, family);
    return (Addr){4, {10, 0, 0, (uint8_t)(p->id + 1)}, 30000};
}

static bool stun_server(int family, int index, Addr *a)
{
    *a = family == 6 ? (Addr){6, {0x2a, [15] = (uint8_t)(index + 1)}, 3478}
                     : (Addr){4, {90, 0, 0, (uint8_t)(index + 1)}, 3478};
    return true;
}

static void deliver(Phone *p, const Addr *from, const void *data, int len)
{
    assert(nwire < 4096 && len <= 1300);
    if (rand() % 100 < loss_percent)
        return;
    Packet *k = &wire[nwire++];
    k->at = clock_ms + (uint64_t)(delay_ms + rand() % (delay_ms / 4 + 1));
    k->phone = p;
    k->from = *from;
    k->len = len;
    memcpy(k->data, data, (size_t)len);
}

static void net_send(Meet *m, const Addr *to, const void *data, int len)
{
    Phone *p = m->sim;
    Net net = to->family == 6 ? p->v6 : p->v4;
    if (net == NONE || p->asleep)
        return;
    Flow *f = NULL;
    for (int i = 0; i < p->nflow; i++)
        if (same_addr(&p->flow[i].to, to))
            f = &p->flow[i];
    if (!f) {
        assert(p->nflow < 64);
        f = &p->flow[p->nflow];
        f->to = *to;
        f->outside = net == SYMMETRIC ? (uint16_t)(p->base + 100 + p->nflow * 7) : net == CONE ? p->base : 30000;
        p->nflow++;
    }
    Addr from = outside_ip(p, to->family);
    from.port = f->outside;
    Addr server;
    for (int s = 0; s < NSTUN; s++)
        if (stun_server(to->family, s, &server) && same_addr(&server, to)) {
            uint8_t a[44] = {1, 1, 0, 0};
            int ipn = to->family == 6 ? 16 : 4;
            memcpy(a + 4, (const uint8_t *)data + 4, 16);
            a[3] = (uint8_t)(8 + ipn);
            a[21] = 0x20;
            a[23] = (uint8_t)(4 + ipn);
            a[25] = to->family == 6 ? 2 : 1;
            a[26] = (uint8_t)(from.port >> 8 ^ 0x21);
            a[27] = (uint8_t)(from.port ^ 0x12);
            for (int i = 0; i < ipn; i++)
                a[28 + i] = from.ip[i] ^ a[4 + i];
            deliver(p, to, a, 28 + ipn);
            return;
        }
    Phone *q = &phones[!p->id];
    Net other = to->family == 6 ? q->v6 : q->v4;
    Addr there = outside_ip(q, to->family);
    if (!same_ip(&there, to) || other == NONE)
        return;
    bool let_in = other == OPEN && to->port == 30000;
    /* the strict kind: only answers from the very address and port written to */
    for (int i = 0; i < q->nflow; i++)
        let_in |= q->flow[i].outside == to->port && same_addr(&q->flow[i].to, &from);
    if (let_in)
        deliver(q, &from, data, len);
}

static int net_recv(Meet *m, Addr *from, void *data, int size)
{
    for (int i = 0; i < nwire; i++)
        if (wire[i].phone == m->sim && wire[i].at <= clock_ms) {
            int n = wire[i].len;
            assert(n <= size);
            *from = wire[i].from;
            memcpy(data, wire[i].data, (size_t)n);
            wire[i] = wire[--nwire];
            return n;
        }
    return -1;
}

static Meet *a, *b;
static void run(int seconds)
{
    for (int i = 0; i < seconds * 20; i++, clock_ms += 50) {
        if (!phones[0].asleep)
            meet_tick(a);
        if (!phones[1].asleep)
            meet_tick(b);
    }
}

static void begin(Net a4, Net a6, Net b4, Net b6)
{
    if (a) {
        meet_close(a);
        meet_close(b);
    }
    nwire = 0;
    phones[0] = (Phone){.v4 = a4, .v6 = a6, .id = 0, .base = 41000};
    phones[1] = (Phone){.v4 = b4, .v6 = b6, .id = 1, .base = 52000};
    opening = &phones[0];
    a = meet_open();
    opening = &phones[1];
    b = meet_open();
    run(6);
}

static void give(Meet *from, Meet *to)
{
    char code[400], message[600];
    assert(meet_code(from, code, sizeof code));
    snprintf(message, sizeof message, "Siedler IV:\n%s\nBis gleich!", code);
    assert(meet_join(to, message) == MEET_JOINED);
}

static void expect(const char *what, bool want)
{
    MeetInfo i = meet_info(a), j = meet_info(b);
    bool got = i.state == MEET_CONNECTED && j.state == MEET_CONNECTED;
    printf("%-52s %-10s IPv%d %3d ms, lost %d of %d\n", what, got ? "connected" : "no way", i.family, i.rtt_ms, i.lost, i.sent);
    if (got != want) {
        printf("FAILED: expected the opposite\n");
        exit(1);
    }
    checks++;
}

static void both(const char *what, Net a4, Net a6, Net b4, Net b6, bool want)
{
    begin(a4, a6, b4, b6);
    give(a, b);
    run(20);                    /* the answer takes a while in the chat */
    give(b, a);
    run(35);
    expect(what, want);
}

/* Messages of all sizes the game sends, both ways at once: each arrives once, whole and in order */
static int sent[2], received[2], said, understood;
static void listener(uint32_t seq, const void *data, int len)
{
    assert(len == 320 && seq <= (uint32_t)said && ((const uint8_t *)data)[7] == (uint8_t)seq);
    understood++;
}
static void fill(uint8_t *d, int who, int k, int len)
{
    for (int i = 0; i < len; i++)
        d[i] = (uint8_t)(who * 91 + k * 7 + i * 13);
}

static int size_of(int k) { return k * 397 % 2057; }

static void talk(int seconds, bool more)
{
    Meet *side[2] = {a, b};
    uint8_t d[2100], want[2100];
    for (int i = 0; i < seconds * 100; i++, clock_ms += 10)
        for (int w = 0; w < 2; w++) {
            if (phones[w].asleep)
                continue;
            meet_tick(side[w]);
            if (more && w == 0) {       /* speech beside the game's messages */
                uint8_t v[320] = {[7] = (uint8_t)++said};
                meet_voice(a, (uint32_t)said, v, sizeof v);
            }
            if (more && i % 5 == 0) {
                fill(d, w, sent[w], size_of(sent[w]));
                sent[w] += meet_send(side[w], d, size_of(sent[w]));
            }
            for (int n; (n = meet_recv(side[w], d, sizeof d)) >= 0; received[w]++) {
                fill(want, !w, received[w], size_of(received[w]));
                assert(n == size_of(received[w]) && !memcmp(d, want, (size_t)n));
            }
        }
}

static void messages(const char *what, int loss, int delay)
{
    memset(sent, 0, sizeof sent);
    memset(received, 0, sizeof received);
    said = understood = 0;
    meet_heard = listener;
    loss_percent = 0;
    delay_ms = 40;
    both(what, CONE, FIREWALL, CONE, FIREWALL, true);
    assert(meet_number(a) + meet_number(b) == 3);
    uint8_t d[2100] = {0};
    assert(meet_send(a, d, 2000));      /* the other one is still on the page */
    run(3);
    meet_start(a);
    meet_start(b);
    loss_percent = loss;
    delay_ms = delay;
    talk(60, true);
    phones[1].asleep = true;            /* a call, the game in the background */
    talk(8, true);
    phones[1].asleep = false;
    meet_resume(b);
    talk(60, true);
    talk(20, false);
    printf("    %d and %d messages, all there\n", sent[0], sent[1]);
    assert(sent[0] > 1000 && sent[1] > 1000 && received[1] == sent[0] && received[0] == sent[1]);
    /* b was away for 8 of the 128 seconds; the twice of the line's loss is for chance */
    assert(understood > said * (100 - 2 * loss - 12) / 100 && understood <= said);
    loss_percent = 0;
    delay_ms = 40;
}

int main(void)
{
    srand(4);
    delay_ms = 40;
    both("IPv6 behind firewalls", NONE, FIREWALL, NONE, FIREWALL, true);
    assert(meet_info(a).family == 6 && !meet_info(a).local);
    both("IPv4 behind home routers", CONE, NONE, CONE, NONE, true);
    both("IPv4: a home router and a strict carrier", CONE, NONE, SYMMETRIC, NONE, false);
    assert(meet_info(b).v4_symmetric && !meet_info(a).v4_symmetric);
    both("IPv4: two strict carriers", SYMMETRIC, NONE, SYMMETRIC, NONE, false);
    both("two strict carriers with IPv6", SYMMETRIC, FIREWALL, SYMMETRIC, FIREWALL, true);
    both("one has only IPv4, the other only IPv6", CONE, NONE, NONE, FIREWALL, false);

    begin(NONE, OPEN, NONE, FIREWALL);
    give(a, b);
    run(5);
    expect("the host is open: one code is enough", true);
    assert(meet_info(a).one_code && !meet_info(b).one_code);

    begin(NONE, FIREWALL, NONE, FIREWALL);
    give(a, b);
    run(20);
    expect("a firewall and only one code", false);

    loss_percent = 20;
    delay_ms = 150;
    both("bad reception: a fifth of all packets lost", CONE, FIREWALL, CONE, FIREWALL, true);
    MeetInfo i = meet_info(a);
    assert(i.rtt_ms >= 300 && i.rtt_ms < 450 && i.lost > i.sent / 5 && i.lost < i.sent / 2 && i.large_sent > 20);
    loss_percent = 0;
    delay_ms = 40;

    messages("messages over a good line", 0, 25);
    messages("messages over a line that loses 5 %", 5, 60);
    messages("messages over a bad line", 20, 150);

    /* away in the chat, then back; and a break in the middle */
    begin(NONE, FIREWALL, NONE, FIREWALL);
    give(a, b);
    phones[0].asleep = true;
    run(120);
    phones[0].asleep = false;
    meet_resume(a);
    run(3);
    assert(!meet_info(a).code_changed);
    give(b, a);
    run(5);
    expect("the host spent two minutes in the chat", true);
    phones[1].asleep = true;
    run(10);
    assert(meet_info(a).state == MEET_SEARCHING);
    phones[1].asleep = false;
    meet_resume(b);
    run(5);
    expect("connected again after a break", true);

    /* what does not belong here */
    char code[400];
    assert(meet_code(a, code, sizeof code));
    assert(meet_join(a, code) == MEET_OWN_CODE);
    assert(meet_join(b, "hallo") == MEET_NO_CODE && meet_join(b, NULL) == MEET_NO_CODE && meet_join(b, CODE_PREFIX) == MEET_NO_CODE);
    for (size_t k = strlen(CODE_PREFIX); k < strlen(code); k++) {
        char bad[400];
        strcpy(bad, code);
        bad[k] = bad[k] == 'A' ? 'B' : 'A';
        /* the last letter may carry unused bits */
        assert(k == strlen(code) - 1 || meet_join(b, bad) == MEET_NO_CODE);
        strcpy(bad, code);
        bad[k] = 0;
        assert(k == strlen(code) - 1 || meet_join(b, bad) == MEET_NO_CODE);
    }
    begin(CONE, FIREWALL, CONE, FIREWALL);
    for (int k = 0; k < 200000; k++) {
        uint8_t junk[1300];
        int n = rand() % 90;
        random_bytes(junk, sizeof junk);
        if (k % 2) {
            junk[0] = junk[1] = 1;
            memcpy(junk + 4, COOKIE, 4);
            memcpy(junk + 8, a->txid, 12);
            junk[2] = 0;
        } else {
            memcpy(junk, MAGIC, 4);
        }
        Addr x = outside_ip(&phones[1], 4);
        packet(a, &x, junk, n, clock_ms);
    }
    assert(!a->has_peer);
    puts("wrong codes and foreign packets turned away");
    printf("%d connections as expected\n", checks);
    meet_close(a);
    meet_close(b);
}
