/* The connection (meet.h). tests/meet_test.c includes this file with MEET_SIM and
 * brings its own net_* functions: two phones behind simulated networks. */
#include "meet.h"

#include <stdlib.h>
#include <string.h>

typedef struct {
    int family;                 /* 4, 6 or 0 for none */
    uint8_t ip[16];
    uint16_t port;              /* host order */
} Addr;

#define NSTUN 2
static uint64_t now_ms(void);
static bool net_open(Meet *m);
static void net_close(Meet *m);
static void net_send(Meet *m, const Addr *to, const void *data, int len);
static int net_recv(Meet *m, Addr *from, void *data, int size);   /* -1: nothing there */
static Addr net_local(Meet *m, int family, bool *cellular);
static void stun_lookup(void);
static bool stun_server(int family, int index, Addr *a);   /* false: not looked up yet */
static void random_bytes(void *p, size_t n);

/* raised when the simulation changes: two such apps would run apart. 2 had no fairai.c, 4 no peace.c,
 * 5 no war inside a team, 6 no conditions for peace and no carriers.c,
 * 7 ended the game when the last enemies made peace, 8 had no warning at a computer player's border,
 * 9 let an army search on after peace and dropped what old saves held in piles of more than eight,
 * B had no scouts and took the nearest tower for no better than a far one, C no Dark Tribe for a person,
 * D none that he could build and train with, E only farms for it, F scouts that stopped outside the settlement */
#define CODE_PREFIX "S4MG."
#define TOKEN 8
#define MAX_CANDS 12
#define RING 300                /* 30 seconds of pings */
#define PING_EVERY 100
#define KNOCK_EVERY 200
#define LOST_AFTER 2000
#define GONE_AFTER 5000
#define STUN_WAIT 4000
#define SMALL 48
#define LARGE 1200              /* fits every IPv6 path unfragmented */
#define HEAD 28

#define PART (LARGE - HEAD)
#define WINDOW 256              /* parts under way at most */

enum { PING = 1, PONG = 2, DATA = 3, ACK = 4, VOICE = 5 };
enum { FIRST = 1, LAST = 2 };

/* A piece of a message, kept until the other side has it (tx) or the game takes it (rx) */
typedef struct {
    bool used;
    uint8_t flags;
    int len;
    uint64_t sent;
    uint8_t data[PART];
} Part;

struct Meet {
    int fd4, fd6;
    uint16_t port;
    void *sim;
    uint8_t me[TOKEN], peer[TOKEN];
    bool has_peer, peer_by_code, one_code, cellular;
    Addr local4, local6;
    Addr seen[2][NSTUN];        /* what the STUN servers saw: IPv4, IPv6 */
    uint8_t txid[12];
    uint64_t asked_at, stun_next, stun_since;
    Addr cand[MAX_CANDS];
    int ncand;
    uint64_t search_since, knock_next, last_pong;
    bool connected, code_given;
    Addr with;
    uint8_t given[256];
    int given_len;
    uint32_t seq;
    struct {
        uint32_t seq;
        uint64_t at;
        int rtt;                /* -1: no answer yet */
        bool large, counted;
    } ring[RING];
    bool playing;
    int srtt;
    uint32_t tx_first, tx_next; /* not confirmed yet: from the first up to the next */
    uint32_t rx_read, rx_next;  /* complete, for the game to read: the same way */
    Part tx[WINDOW], rx[WINDOW];
};

static bool same_addr(const Addr *a, const Addr *b)
{
    return a->family == b->family && a->port == b->port &&
           !memcmp(a->ip, b->ip, a->family == 6 ? 16 : 4);
}

static bool same_ip(const Addr *a, const Addr *b)
{
    return a->family == b->family && !memcmp(a->ip, b->ip, a->family == 6 ? 16 : 4);
}

/* A code comes from outside: only addresses one phone may have, never a loopback,
 * multicast or broadcast one or a system port */
static bool usable(const Addr *a)
{
    if (a->port < 1024)
        return false;
    if (a->family == 6)
        return (a->ip[0] & 0xe0) == 0x20;
    return a->family == 4 && a->ip[0] != 0 && a->ip[0] != 127 && a->ip[0] < 224;
}

static bool private4(const Addr *a)
{
    return a->family == 4 && (a->ip[0] == 10 || (a->ip[0] == 172 && (a->ip[1] & 0xf0) == 16) ||
                              (a->ip[0] == 192 && a->ip[1] == 168));
}

static void add_cand(Meet *m, const Addr *a)
{
    if (!usable(a))
        return;
    for (int i = 0; i < m->ncand; i++)
        if (same_addr(&m->cand[i], a))
            return;
    if (m->ncand == MAX_CANDS)          /* the oldest goes: a phone or a router may change its address all day */
        memmove(m->cand, m->cand + 1, (size_t)--m->ncand * sizeof *m->cand);
    m->cand[m->ncand++] = *a;
}

static uint16_t crc16(const uint8_t *p, int n)
{
    uint16_t c = 0xffff;
    for (int i = 0; i < n; i++) {
        c ^= (uint16_t)(p[i] << 8);
        for (int b = 0; b < 8; b++)
            c = (uint16_t)(c & 0x8000 ? c << 1 ^ 0x1021 : c << 1);
    }
    return c;
}

/* ---- STUN (RFC 8489): a server says which address it sees ---- */

static const uint8_t COOKIE[4] = {0x21, 0x12, 0xa4, 0x42};

static void ask_stun(Meet *m, uint64_t now)
{
    for (int f = 0; f < 2; f++)
        for (int s = 0; s < NSTUN; s++) {
            Addr to;
            if (!stun_server(f ? 6 : 4, s, &to) || !to.family)
                continue;
            uint8_t q[20] = {0, 1};
            memcpy(q + 4, COOKIE, 4);
            memcpy(q + 8, m->txid, 12);
            q[19] = (uint8_t)(m->txid[11] ^ (f << 1 | s));
            net_send(m, &to, q, sizeof q);
        }
    m->stun_next = now + 500;
}

static bool stun_answer(Meet *m, const uint8_t *p, int len)
{
    if (len < 20 || p[0] != 1 || p[1] != 1 || memcmp(p + 4, COOKIE, 4) || memcmp(p + 8, m->txid, 11))
        return false;
    int which = p[19] ^ m->txid[11];
    if (which > 3)
        return false;
    int end = 20 + (p[2] << 8 | p[3]);
    if (end > len)
        return false;
    for (int at = 20; at + 4 <= end;) {
        int type = p[at] << 8 | p[at + 1], n = p[at + 2] << 8 | p[at + 3];
        const uint8_t *v = p + at + 4;
        if (at + 4 + n > end)
            return false;
        if (type == 0x20 && n >= 8) {
            Addr a = {.family = v[1] == 2 ? 6 : 4};
            int ipn = a.family == 6 ? 16 : 4;
            if (n < 4 + ipn || a.family != (which >> 1 ? 6 : 4))
                return false;
            a.port = (uint16_t)((v[2] << 8 | v[3]) ^ 0x2112);
            for (int i = 0; i < ipn; i++)
                a.ip[i] = v[4 + i] ^ p[4 + i];
            m->seen[which >> 1][which & 1] = a;
            return true;
        }
        at += 4 + (n + 3) / 4 * 4;
    }
    return false;
}

static bool stun_complete(const Meet *m)
{
    for (int f = 0; f < 2; f++)
        for (int s = 0; s < NSTUN; s++) {
            Addr to;
            /* no local address of a family: nothing will come back */
            if ((f ? m->local6 : m->local4).family &&
                (!stun_server(f ? 6 : 4, s, &to) || (to.family && !m->seen[f][s].family)))
                return false;
        }
    return true;
}

bool meet_ready(const Meet *m)
{
    return stun_complete(m) || now_ms() - m->stun_since >= STUN_WAIT;
}

/* ---- the code ---- */

static int put_addr(uint8_t *b, int n, const Addr *a)
{
    int ipn = a->family == 6 ? 16 : 4;
    b[n++] = (uint8_t)a->family;
    memcpy(b + n, a->ip, (size_t)ipn);
    n += ipn;
    b[n++] = (uint8_t)(a->port >> 8);
    b[n++] = (uint8_t)a->port;
    return n;
}

static int build_code(const Meet *m, uint8_t *b)
{
    const Addr *all[] = {&m->local4, &m->local6, &m->seen[0][0], &m->seen[0][1], &m->seen[1][0], &m->seen[1][1]};
    int n = 0, count = 0;
    b[n++] = 1;
    memcpy(b + n, m->me, TOKEN);
    n += TOKEN;
    int count_at = n++;
    for (int i = 0; i < 6; i++) {
        bool twice = !usable(all[i]);
        for (int k = 0; k < i && !twice; k++)
            twice = same_addr(all[k], all[i]);
        if (twice)
            continue;
        n = put_addr(b, n, all[i]);
        count++;
    }
    b[count_at] = (uint8_t)count;
    uint16_t c = crc16(b, n);
    b[n++] = (uint8_t)(c >> 8);
    b[n++] = (uint8_t)c;
    return n;
}

/* base32: chats turn _ * and ~ into bold or italic text */
static const char B32[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";

bool meet_code(Meet *m, char *out, size_t size)
{
    uint8_t b[256];
    if (!meet_ready(m))
        return false;
    int n = build_code(m, b);
    if (!b[1 + TOKEN] || size < strlen(CODE_PREFIX) + (size_t)(n * 8 + 4) / 5 + 1)
        return false;
    memcpy(m->given, b, (size_t)n);
    m->given_len = n;
    m->code_given = true;
    char *o = out + strlen(strcpy(out, CODE_PREFIX));
    uint32_t acc = 0;
    int bits = 0;
    for (int i = 0; i < n; i++) {
        acc = acc << 8 | b[i];
        for (bits += 8; bits >= 5; bits -= 5)
            *o++ = B32[acc >> (bits - 5) & 31];
    }
    if (bits)
        *o++ = B32[acc << (5 - bits) & 31];
    *o = 0;
    return true;
}

static void forget_peer(Meet *m)
{
    m->has_peer = m->peer_by_code = m->one_code = m->connected = false;
    m->ncand = 0;
    memset(m->ring, 0, sizeof m->ring);
    m->srtt = 0;
    m->tx_first = m->tx_next = m->rx_read = m->rx_next = 0;
    memset(m->tx, 0, sizeof m->tx);
    memset(m->rx, 0, sizeof m->rx);
}

MeetJoin meet_join(Meet *m, const char *text)
{
    const char *p = text ? strstr(text, CODE_PREFIX) : NULL;
    if (!p)
        return MEET_NO_CODE;
    uint8_t b[256];
    int n = 0, bits = 0;
    uint32_t acc = 0;
    for (p += strlen(CODE_PREFIX); *p; p++) {
        const char *d = strchr(B32, *p);
        if (!d || n == (int)sizeof b)
            break;
        acc = acc << 5 | (uint32_t)(d - B32);
        if ((bits += 5) >= 8)
            b[n++] = (uint8_t)(acc >> (bits -= 8));
    }
    if (n < 1 + TOKEN + 1 + 2 || b[0] != 1 || crc16(b, n - 2) != (b[n - 2] << 8 | b[n - 1]))
        return MEET_NO_CODE;
    if (!memcmp(b + 1, m->me, TOKEN))
        return MEET_OWN_CODE;
    if (m->has_peer && memcmp(b + 1, m->peer, TOKEN))
        forget_peer(m);
    if (!m->has_peer)
        m->search_since = now_ms();
    memcpy(m->peer, b + 1, TOKEN);
    m->has_peer = m->peer_by_code = true;
    int at = 1 + TOKEN, count = b[at++];
    if (!m->connected)
        m->ncand = 0;
    for (int i = 0; i < count; i++) {
        Addr a = {0};
        int ipn = at < n - 2 && b[at] == 6 ? 16 : 4;
        if (at + 1 + ipn + 2 > n - 2)
            break;
        a.family = b[at++];
        memcpy(a.ip, b + at, (size_t)ipn);
        at += ipn;
        a.port = (uint16_t)(b[at] << 8 | b[at + 1]);
        at += 2;
        add_cand(m, &a);
    }
    return MEET_JOINED;
}

/* ---- knocking and measuring ---- */

static const uint8_t MAGIC[4] = {'S', '4', 'M', 'T'};

static void head(const Meet *m, uint8_t *p, int kind, uint32_t seq)
{
    memset(p, 0, HEAD);
    memcpy(p, MAGIC, 4);
    p[4] = (uint8_t)kind;
    memcpy(p + 8, m->peer, TOKEN);
    memcpy(p + 16, m->me, TOKEN);
    memcpy(p + 24, &seq, 4);
}

static void send_ping(Meet *m, const Addr *to, uint32_t seq, int len)
{
    uint8_t p[LARGE] = {0};
    head(m, p, PING, seq);
    net_send(m, to, p, len);
}

static uint32_t next_ping(Meet *m, uint64_t now, bool large, bool counted)
{
    uint32_t seq = ++m->seq;
    m->ring[seq % RING].seq = seq;
    m->ring[seq % RING].at = now;
    m->ring[seq % RING].rtt = -1;
    m->ring[seq % RING].large = large;
    m->ring[seq % RING].counted = counted;
    return seq;
}

/* ---- the game's messages: in parts, each sent again until the other side confirms it ---- */

int meet_number(const Meet *m) { return memcmp(m->me, m->peer, TOKEN) < 0 ? 1 : 2; }

void meet_start(Meet *m) { m->playing = true; }

static void send_part(Meet *m, uint32_t seq, uint64_t now)
{
    Part *t = &m->tx[seq % WINDOW];
    uint8_t p[LARGE];
    head(m, p, DATA, seq);
    p[5] = t->flags;
    memcpy(p + HEAD, t->data, (size_t)t->len);
    net_send(m, &m->with, p, HEAD + t->len);
    t->sent = now;
}

bool meet_half_full(const Meet *m) { return m->tx_next - m->tx_first >= WINDOW / 2; }

bool meet_send(Meet *m, const void *data, int len)
{
    int parts = len > PART ? (len + PART - 1) / PART : 1;
    if (len < 0 || !m->has_peer || m->tx_next - m->tx_first + (uint32_t)parts > WINDOW)
        return false;
    for (int i = 0; i < parts; i++) {
        Part *t = &m->tx[m->tx_next % WINDOW];
        t->used = true;
        t->flags = (uint8_t)((i ? 0 : FIRST) | (i == parts - 1 ? LAST : 0));
        t->len = i == parts - 1 ? len - i * PART : PART;
        t->sent = 0;
        memcpy(t->data, (const uint8_t *)data + i * PART, (size_t)t->len);
        if (m->connected)
            send_part(m, m->tx_next, now_ms());
        m->tx_next++;
    }
    return true;
}

void (*meet_heard)(uint32_t seq, const void *data, int len);

void meet_voice(Meet *m, uint32_t seq, const void *data, int len)
{
    uint8_t p[LARGE];
    if (!m->connected || len < 0 || len > PART)
        return;
    head(m, p, VOICE, seq);
    memcpy(p + HEAD, data, (size_t)len);
    net_send(m, &m->with, p, HEAD + len);
}

static void send_again(Meet *m, uint64_t now)
{
    uint64_t wait = (uint64_t)(m->srtt < 40 ? 80 : m->srtt > 500 ? 1000 : m->srtt * 2);
    int most = 32;              /* a tick: a stalled line is not to be flooded */
    for (uint32_t s = m->tx_first; s != m->tx_next && most; s++)
        if (m->tx[s % WINDOW].used && now - m->tx[s % WINDOW].sent >= wait) {
            send_part(m, s, now);
            most--;
        }
}

int meet_recv(Meet *m, void *out, int size)
{
    int len = -1;               /* none begun: the rest of one thrown away before meet_start */
    uint32_t s = m->rx_read;
    while (s != m->rx_next) {
        const Part *r = &m->rx[s++ % WINDOW];
        if (r->flags & FIRST)
            len = 0;
        if (len >= 0 && len + r->len <= size) {
            memcpy((uint8_t *)out + len, r->data, (size_t)r->len);
            len += r->len;
        } else
            len = -1;           /* too long for the caller, as no message of the game is */
        if (!(r->flags & LAST))
            continue;
        while (m->rx_read != s)
            m->rx[m->rx_read++ % WINDOW].used = false;
        if (len >= 0)
            return len;
    }
    return -1;
}

static void got_part(Meet *m, const Addr *from, uint32_t seq, int flags, const uint8_t *data, int len)
{
    Part *r = &m->rx[seq % WINDOW];
    if (seq - m->rx_read < WINDOW && !r->used) {
        r->used = true;
        r->flags = (uint8_t)flags;
        r->len = len;
        memcpy(r->data, data, (size_t)len);
        while (m->rx_next - m->rx_read < WINDOW && m->rx[m->rx_next % WINDOW].used)
            m->rx_next++;
    }
    while (!m->playing && m->rx_read != m->rx_next)
        m->rx[m->rx_read++ % WINDOW].used = false;
    /* everything before rx_next is there, and of the 32 after it the ones with a bit */
    uint8_t p[HEAD + 4];
    uint32_t more = 0;
    for (uint32_t i = 0; i < 32; i++) {
        uint32_t s = m->rx_next + 1 + i;
        if (s - m->rx_read < WINDOW && m->rx[s % WINDOW].used)
            more |= 1u << i;
    }
    head(m, p, ACK, m->rx_next);
    memcpy(p + HEAD, &more, 4);
    net_send(m, from, p, sizeof p);
}

static void got_ack(Meet *m, uint32_t next, uint32_t more)
{
    uint32_t open = m->tx_next - m->tx_first;
    if (next - m->tx_first > open)
        return;                 /* an old one, overtaken on the way */
    for (uint32_t s = m->tx_first; s != next; s++)
        m->tx[s % WINDOW].used = false;
    for (uint32_t i = 0; i < 32; i++)
        if (more >> i & 1 && next + 1 + i - m->tx_first < open)
            m->tx[(next + 1 + i) % WINDOW].used = false;
    while (m->tx_first != m->tx_next && !m->tx[m->tx_first % WINDOW].used)
        m->tx_first++;
}

static void packet(Meet *m, const Addr *from, uint8_t *p, int len, uint64_t now)
{
    if (stun_answer(m, p, len))
        return;
    /* the receiver's token is only in its code: who sends it was invited */
    if (len < HEAD || (p[4] < DATA && len < SMALL) || memcmp(p, MAGIC, 4) || memcmp(p + 8, m->me, TOKEN) || !memcmp(p + 16, m->me, TOKEN))
        return;
    if (m->has_peer && memcmp(p + 16, m->peer, TOKEN))
        return;
    if (!m->has_peer) {
        memcpy(m->peer, p + 16, TOKEN);
        m->has_peer = true;
        m->search_since = now;
    }
    /* the port may differ from the one in the code: answer where it really comes from */
    add_cand(m, from);
    if (p[4] == PING) {
        p[4] = PONG;
        memcpy(p + 8, m->peer, TOKEN);
        memcpy(p + 16, m->me, TOKEN);
        net_send(m, from, p, len);
    } else if (p[4] == PONG) {
        uint32_t seq;
        memcpy(&seq, p + 24, 4);
        if (m->ring[seq % RING].seq != seq || !m->ring[seq % RING].at)
            return;
        if (m->ring[seq % RING].rtt < 0) {
            int rtt = m->ring[seq % RING].rtt = (int)(now - m->ring[seq % RING].at);
            m->srtt = m->srtt ? (7 * m->srtt + rtt) / 8 : rtt;
        }
        m->last_pong = now;
        if (!m->connected) {
            m->connected = true;
            m->one_code = !m->peer_by_code;
            m->with = *from;
            m->knock_next = now;
        }
    } else if (p[4] == DATA && len - HEAD <= PART) {
        uint32_t seq;
        memcpy(&seq, p + 24, 4);
        got_part(m, from, seq, p[5], p + HEAD, len - HEAD);
    } else if (p[4] == ACK && len >= HEAD + 4) {
        uint32_t next, more;
        memcpy(&next, p + 24, 4);
        memcpy(&more, p + HEAD, 4);
        got_ack(m, next, more);
    } else if (p[4] == VOICE && m->connected && meet_heard) {
        uint32_t seq;
        memcpy(&seq, p + 24, 4);
        meet_heard(seq, p + HEAD, len - HEAD);
    }
}

void meet_tick(Meet *m)
{
    uint64_t now = now_ms();
    uint8_t p[2048];
    Addr from;
    for (int i = 0, n; i < 200 && (n = net_recv(m, &from, p, sizeof p)) >= 0; i++)
        packet(m, &from, p, n, now);

    /* asked again every 10 seconds, so a home router keeps the port open */
    if (now >= m->stun_next && !m->connected) {
        if (now - m->stun_since < STUN_WAIT && !stun_complete(m))
            ask_stun(m, now);
        else if (now - m->asked_at >= 10000) {
            m->asked_at = now;
            ask_stun(m, now);
        }
    }
    if (m->connected && now - m->last_pong > GONE_AFTER) {
        m->connected = false;
        m->search_since = now;
        memset(m->ring, 0, sizeof m->ring);
    }
    if (m->connected)
        send_again(m, now);
    if (!m->has_peer || now < m->knock_next)
        return;
    if (m->connected) {
        bool large = !m->playing && m->seq % 5 == 4;
        send_ping(m, &m->with, next_ping(m, now, large, true), large ? LARGE : SMALL);
        m->knock_next = now + PING_EVERY;
    } else {
        uint32_t seq = next_ping(m, now, false, false);
        for (int i = 0; i < m->ncand; i++)
            send_ping(m, &m->cand[i], seq, SMALL);
        m->knock_next = now + KNOCK_EVERY;
    }
}

static int by_size(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }

MeetInfo meet_info(const Meet *m)
{
    uint64_t now = now_ms();
    MeetInfo r = {.cellular = m->cellular, .one_code = m->one_code};
    r.has_v4 = m->seen[0][0].family || m->seen[0][1].family;
    r.has_v6 = m->seen[1][0].family || m->seen[1][1].family;
    r.v4_symmetric = m->seen[0][0].family && m->seen[0][1].family && !same_addr(&m->seen[0][0], &m->seen[0][1]);
    r.state = m->connected ? MEET_CONNECTED : m->has_peer ? MEET_SEARCHING : meet_ready(m) ? MEET_READY : MEET_PREPARING;
    if (m->has_peer && !m->connected)
        r.searching_s = (int)((now - m->search_since) / 1000);
    if (m->code_given && meet_ready(m)) {
        uint8_t b[256];
        int n = build_code(m, b);
        r.code_changed = n != m->given_len || memcmp(b, m->given, (size_t)n);
    }
    if (!m->connected)
        return r;
    r.family = m->with.family;
    /* a carrier's own network has private addresses too, except a phone hotspot's */
    r.local = private4(&m->with) && (!m->cellular || (m->with.ip[0] == 172 && m->with.ip[1] == 20 && m->with.ip[2] == 10));
    for (int s = 0; s < NSTUN; s++)     /* the same router, seen from outside */
        r.local |= !m->cellular && same_ip(&m->with, &m->seen[0][s]);
    if (m->with.family == 6 && m->local6.family)
        r.local = !memcmp(m->with.ip, m->local6.ip, 8);
    int rtts[RING], n = 0;
    for (int i = 0; i < RING; i++) {
        if (!m->ring[i].at || !m->ring[i].counted)
            continue;
        bool lost = m->ring[i].rtt < 0;
        if (lost && now - m->ring[i].at < LOST_AFTER)
            continue;
        r.sent++;
        r.lost += lost;
        r.large_sent += m->ring[i].large;
        r.large_lost += m->ring[i].large && lost;
        if (!lost)
            rtts[n++] = m->ring[i].rtt;
    }
    if (n) {
        qsort(rtts, (size_t)n, sizeof *rtts, by_size);
        r.rtt_ms = rtts[n / 2];
        r.rtt_max_ms = rtts[n - 1];
    }
    return r;
}

static void look_around(Meet *m)
{
    m->cellular = false;
    m->local4 = net_local(m, 4, &m->cellular);
    m->local6 = net_local(m, 6, &m->cellular);
    memset(m->seen, 0, sizeof m->seen);
    random_bytes(m->txid, sizeof m->txid);
    m->stun_since = m->asked_at = now_ms();
    m->stun_next = 0;
    stun_lookup();
}

Meet *meet_open(void)
{
    Meet *m = calloc(1, sizeof *m);
    if (!m)
        return NULL;
    m->fd4 = m->fd6 = -1;
    random_bytes(m->me, sizeof m->me);
    if (!net_open(m)) {
        free(m);
        return NULL;
    }
    look_around(m);
    return m;
}

void meet_resume(Meet *m)
{
    net_close(m);
    net_open(m);            /* on the same port: the code stays good */
    look_around(m);
    if (m->has_peer && !m->connected)
        m->search_since = now_ms();
}

void meet_close(Meet *m)
{
    if (!m)
        return;
    net_close(m);
    free(m);
}

#ifndef MEET_SIM
#include <arpa/inet.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <netdb.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

/* Two operators, so a network that hands out a port per destination shows itself. They
 * see the phone's address and nothing else. */
static const struct { const char *host, *port; } servers[NSTUN] = {
    {"stun.cloudflare.com", "3478"}, {"stun.nextcloud.com", "443"}};

static uint64_t now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000 + (uint64_t)t.tv_nsec / 1000000;
}

static void random_bytes(void *p, size_t n) { arc4random_buf(p, n); }

static socklen_t to_sys(const Addr *a, struct sockaddr_storage *ss)
{
    memset(ss, 0, sizeof *ss);
    if (a->family == 6) {
        struct sockaddr_in6 *s = (void *)ss;
        s->sin6_family = AF_INET6;
        s->sin6_port = htons(a->port);
        memcpy(&s->sin6_addr, a->ip, 16);
        return sizeof *s;
    }
    struct sockaddr_in *s = (void *)ss;
    s->sin_family = AF_INET;
    s->sin_port = htons(a->port);
    memcpy(&s->sin_addr, a->ip, 4);
    return sizeof *s;
}

static Addr from_sys(const void *sa)
{
    Addr a = {0};
    const struct sockaddr *s = sa;
    if (s->sa_family == AF_INET6) {
        const struct sockaddr_in6 *v = sa;
        a.family = 6;
        a.port = ntohs(v->sin6_port);
        memcpy(a.ip, &v->sin6_addr, 16);
    } else if (s->sa_family == AF_INET) {
        const struct sockaddr_in *v = sa;
        a.family = 4;
        a.port = ntohs(v->sin_port);
        memcpy(a.ip, &v->sin_addr, 4);
    }
    return a;
}

static int udp_socket(int family, uint16_t port)
{
    int fd = socket(family == 6 ? AF_INET6 : AF_INET, SOCK_DGRAM, 0), on = 1;
    if (fd < 0)
        return -1;
    if (family == 6)
        setsockopt(fd, IPPROTO_IPV6, IPV6_V6ONLY, &on, sizeof on);
#ifdef SO_NOSIGPIPE
    setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on);
#endif
    Addr any = {.family = family, .port = port};
    struct sockaddr_storage ss;
    socklen_t n = to_sys(&any, &ss);
    if (bind(fd, (struct sockaddr *)&ss, n) || fcntl(fd, F_SETFL, O_NONBLOCK)) {
        close(fd);
        return -1;
    }
    return fd;
}

static bool net_open(Meet *m)
{
    for (int tries = 0; tries < 20; tries++) {
        uint16_t port = m->port;
        if (!port)
            port = (uint16_t)(20000 + arc4random_uniform(40000));
        m->fd4 = udp_socket(4, port);
        m->fd6 = udp_socket(6, port);
        if (m->fd4 >= 0 || m->fd6 >= 0) {
            m->port = port;
            return true;
        }
        m->port = 0;
    }
    return false;
}

static void net_close(Meet *m)
{
    if (m->fd4 >= 0)
        close(m->fd4);
    if (m->fd6 >= 0)
        close(m->fd6);
    m->fd4 = m->fd6 = -1;
}

static void send_now(Meet *m, const Addr *to, const void *data, int len)
{
    int fd = to->family == 6 ? m->fd6 : m->fd4;
    struct sockaddr_storage ss;
    socklen_t n = to_sys(to, &ss);
    if (fd >= 0)
        sendto(fd, data, (size_t)len, 0, (struct sockaddr *)&ss, n);
}

/* Tests: S4_BAD_NET=LOSS,DELAY,JITTER (percent, ms, ms) makes the way out a bad one */
static struct { uint64_t at; Addr to; int len; uint8_t data[LARGE]; } late[512];

static void net_send(Meet *m, const Addr *to, const void *data, int len)
{
    static int loss = -1, delay, jitter;
    if (loss < 0) {
        const char *e = getenv("S4_BAD_NET");
        if (!e || sscanf(e, "%d,%d,%d", &loss, &delay, &jitter) != 3)
            loss = delay = jitter = 0;
    }
    if (loss && (int)arc4random_uniform(100) < loss)
        return;
    if (!delay && !jitter) {
        send_now(m, to, data, len);
        return;
    }
    for (int i = 0; i < 512; i++)
        if (!late[i].at) {
            late[i].at = now_ms() + (uint64_t)delay + arc4random_uniform((uint32_t)jitter + 1);
            late[i].to = *to;
            late[i].len = len;
            memcpy(late[i].data, data, (size_t)len);
            return;
        }
}

static void late_ones(Meet *m)
{
    for (int i = 0; i < 512; i++)
        if (late[i].at && late[i].at <= now_ms()) {
            send_now(m, &late[i].to, late[i].data, late[i].len);
            late[i].at = 0;
        }
}

static int net_recv(Meet *m, Addr *from, void *data, int size)
{
    late_ones(m);
    int fds[2] = {m->fd4, m->fd6};
    for (int i = 0; i < 2; i++) {
        struct sockaddr_storage ss;
        socklen_t n = sizeof ss;
        ssize_t got = fds[i] < 0 ? -1 : recvfrom(fds[i], data, (size_t)size, 0, (struct sockaddr *)&ss, &n);
        if (got >= 0) {
            *from = from_sys(&ss);
            return (int)got;
        }
    }
    return -1;
}

/* The address the system would send from: connecting a UDP socket sends nothing */
static Addr net_local(Meet *m, int family, bool *cellular)
{
    Addr out = {.family = family, .port = 9}, a = {0};
    if (family == 6)
        memcpy(out.ip, (uint8_t[]){0x20, 0x01, 0x48, 0x60, 0x48, 0x60, 0, 0, 0, 0, 0, 0, 0, 0, 0x88, 0x88}, 16);
    else
        memcpy(out.ip, (uint8_t[]){8, 8, 8, 8}, 4);
    struct sockaddr_storage ss;
    socklen_t n = to_sys(&out, &ss);
    int fd = socket(family == 6 ? AF_INET6 : AF_INET, SOCK_DGRAM, 0);
    if (fd < 0)
        return a;
    if (!connect(fd, (struct sockaddr *)&ss, n)) {
        n = sizeof ss;
        if (!getsockname(fd, (struct sockaddr *)&ss, &n))
            a = from_sys(&ss);
    }
    close(fd);
    a.port = m->port;
    if (!usable(&a))
        return (Addr){0};
    struct ifaddrs *all, *i;
    if (!getifaddrs(&all)) {
        for (i = all; i; i = i->ifa_next) {
            Addr b = i->ifa_addr ? from_sys(i->ifa_addr) : (Addr){0};
            if (b.family && same_ip(&a, &b))
                *cellular = !strncmp(i->ifa_name, "pdp_ip", 6);
        }
        freeifaddrs(all);
    }
    return a;
}

/* Looking names up can take seconds, so a thread does it and the result stays */
static Addr found[2][NSTUN];
static atomic_int lookup;       /* 0 not yet, 1 running, 2 done */

static void *look_up(void *unused)
{
    (void)unused;
    Addr r[2][NSTUN] = {0};
    bool any = false;
    for (int s = 0; s < NSTUN; s++)
        for (int f = 0; f < 2; f++) {
            struct addrinfo hint = {.ai_family = f ? AF_INET6 : AF_INET, .ai_socktype = SOCK_DGRAM}, *ai;
            if (getaddrinfo(servers[s].host, servers[s].port, &hint, &ai))
                continue;
            r[f][s] = from_sys(ai->ai_addr);
            any = true;
            freeaddrinfo(ai);
        }
    memcpy(found, r, sizeof found);
    atomic_store(&lookup, any ? 2 : 0);
    return NULL;
}

static void stun_lookup(void)
{
    int idle = 0;
    pthread_t t;
    if (!atomic_compare_exchange_strong(&lookup, &idle, 1))
        return;
    if (pthread_create(&t, NULL, look_up, NULL))
        atomic_store(&lookup, 0);
    else
        pthread_detach(t);
}

static bool stun_server(int family, int index, Addr *a)
{
    if (atomic_load(&lookup) != 2)
        return false;
    *a = found[family == 6][index];
    return true;
}
#endif
