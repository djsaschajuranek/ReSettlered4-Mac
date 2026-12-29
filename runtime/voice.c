/* Voice chat over the direct connection of two players (meet.c): held down, a key sends the
 * microphone. One thread owns both sound devices, as opening one may take half a second. The game
 * and its simulation know nothing of it. */
#include "voice.h"

#if defined(S4R_MEET)
#include <SDL3/SDL.h>

#include "meet.h"
#include "mod.h"
#include "rt.h"

#define RATE 16000
#define FRAME 320               /* samples in a packet: 20 ms */
#define FRAME_BYTES (FRAME * (int)sizeof(int16_t))
#define MS_BYTES (RATE / 1000 * (int)sizeof(int16_t))
#define TAIL 200                /* sent after the key is up: it is let go before the word ends */
#define MIC_KEPT 5000           /* closed soon: an open one turns Bluetooth headphones to call quality */
#define LEAD 80                 /* kept in hand against packets that come late */
#define MOST 400                /* more waiting than this is thrown away, or the talk lags ever more */
#define QUEUE 64

typedef struct {
    uint32_t seq;
    uint8_t data[FRAME];
} Heard;

static SDL_AtomicInt held, state;
static SDL_Mutex *lock;
static Heard queue[QUEUE];
static uint32_t put, got;
static SDL_AudioStream *mic, *speaker;
static uint64_t held_at, heard_at, mic_retry;

/* mu-law (G.711), a byte a sample: a lost packet harms none after it.
 * ponytail: 150 kbit/s while someone speaks, Opus if a line is ever too slow for that */
static uint8_t pack(int s)
{
    int sign = s < 0 ? 0x80 : 0, e = 7;
    s = SDL_min(s < 0 ? -s : s, 32635) + 132;
    while (e && !(s & 0x80 << e))
        e--;
    return (uint8_t)~(sign | e << 4 | (s >> (e + 3) & 15));
}

static int16_t unpack(uint8_t b)
{
    b = (uint8_t)~b;
    int s = ((((b & 15) << 3) + 132) << (b >> 4 & 7)) - 132;
    return (int16_t)(b & 0x80 ? -s : s);
}

/* on the connection's thread, which must not wait for a device */
static void heard(uint32_t seq, const void *data, int len)
{
    if (len != FRAME)
        return;
    SDL_LockMutex(lock);
    if (put - got < QUEUE) {
        queue[put % QUEUE].seq = seq;
        SDL_memcpy(queue[put++ % QUEUE].data, data, FRAME);
    }
    SDL_UnlockMutex(lock);
}

static bool next_heard(Heard *h)
{
    SDL_LockMutex(lock);
    bool any = put != got;
    if (any)
        *h = queue[got++ % QUEUE];
    SDL_UnlockMutex(lock);
    return any;
}

static SDL_AudioStream *open_device(SDL_AudioDeviceID which, const char *what)
{
    SDL_AudioSpec spec = {SDL_AUDIO_S16, 1, RATE};
    SDL_AudioStream *s = SDL_OpenAudioDeviceStream(which, &spec, NULL, NULL);
    if (s)
        SDL_ResumeAudioStreamDevice(s);
    rt_log("voice: %s %s", what, s ? "open" : SDL_GetError());
    return s;
}

static void listen(uint64_t now)
{
    static uint32_t last;
    static float quiet = 1;
    Heard h;
    while (next_heard(&h)) {
        /* after a pause the other side may be another one, counting from the start */
        if (now - heard_at > 1000)
            last = h.seq - 1;
        if ((int32_t)(h.seq - last) <= 0)
            continue;
        last = h.seq, heard_at = now;
        if (!speaker && !(speaker = open_device(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, "speaker")))
            continue;
        SDL_SetAudioStreamGain(speaker, (float)SDL_clamp(settings_get("voice_volume", 100), 0, 300) / 100);
        int waiting = SDL_GetAudioStreamQueued(speaker);
        int16_t s[FRAME], none[LEAD * RATE / 1000] = {0};
        if (waiting <= 0)
            SDL_PutAudioStreamData(speaker, none, sizeof none);
        for (int i = 0; i < FRAME; i++)
            s[i] = unpack(h.data[i]);
        if (waiting < MOST * MS_BYTES)
            SDL_PutAudioStreamData(speaker, s, sizeof s);
    }
    /* the game steps back while the other one speaks */
    float goal = heard_at && now - heard_at < 400 ? 0.4f : 1;
    if (SDL_fabsf(goal - quiet) > 0.005f)
        audio_gain(quiet += (goal - quiet) * 0.1f);
}

static void send_frame(int16_t *s)
{
    static float level = 0.2f, gain = 1;
    static uint32_t seq;
    int peak = 0;
    for (int i = 0; i < FRAME; i++)
        peak = SDL_max(peak, SDL_abs(s[i]));
    level = SDL_max((float)peak / 32768, level * 0.997f);
    float from = gain;
    gain = SDL_min(4, 0.6f / SDL_max(level, 0.01f));    /* a quiet microphone made louder, never a hiss alone */
    uint8_t p[FRAME];
    for (int i = 0; i < FRAME; i++)
        p[i] = pack(SDL_clamp((int)((float)s[i] * (from + (gain - from) * (float)i / FRAME)), -32767, 32767));
    meet_say(++seq, p, FRAME);
}

static void speak(uint64_t now)
{
    static int zeros;
    static bool flowing;
    bool on = SDL_GetAtomicInt(&held) != 0, sending = held_at && now - held_at < TAIL;
    if (on) {
        if (!sending)
            zeros = 0;
        held_at = now, sending = true;
        /* macOS gives nothing but zeros until the player allows the microphone, and maybe only to
         * one opened after that */
        if (mic && zeros > 50 && now >= mic_retry) {
            SDL_DestroyAudioStream(mic);
            mic = NULL;
        }
        if (!mic && now >= mic_retry) {
            mic = open_device(SDL_AUDIO_DEVICE_DEFAULT_RECORDING, "microphone");
            mic_retry = now + 3000, flowing = false;
        }
    }
    int16_t s[FRAME];
    while (mic && SDL_GetAudioStreamAvailable(mic) >= FRAME_BYTES && SDL_GetAudioStreamData(mic, s, FRAME_BYTES) == FRAME_BYTES) {
        flowing = true;
        if (!sending)
            continue;
        bool any = false;
        for (int i = 0; i < FRAME; i++)
            any = any || s[i];
        zeros = any ? 0 : zeros + 1;
        send_frame(s);
    }
    if (mic && !on && now - held_at > MIC_KEPT) {
        SDL_DestroyAudioStream(mic);
        mic = NULL;
        rt_log("voice: microphone closed");
    }
    int st = !on ? 0 : !mic || zeros > 50 ? VOICE_NO_SOUND : flowing ? VOICE_SPEAKING : VOICE_OPENING;
    SDL_SetAtomicInt(&state, st | (heard_at && now - heard_at < 300 ? VOICE_OTHER : 0));
}

static int SDLCALL run(void *unused)
{
    (void)unused;
    for (;; SDL_Delay(5)) {
        uint64_t now = SDL_GetTicks();
        listen(now);
        speak(now);
    }
    return 0;
}

static bool connected(void)
{
    MeetInfo i;
    return settings_get("voice_chat", 1) && meet_state(&i) && i.state == MEET_CONNECTED;
}

/* once a second at most, from the game's drawing: nothing runs without another player */
static bool ready(void)
{
    static bool started, on;
    static uint64_t next;
    uint64_t now = SDL_GetTicks();
    if (now < next)
        return on;
    next = now + 500;
    on = connected();
    if (on && !started && SDL_InitSubSystem(SDL_INIT_AUDIO) && (lock = SDL_CreateMutex())) {
        started = true;
        meet_heard = heard;
        SDL_DetachThread(SDL_CreateThread(run, "voice", NULL));
    }
    on = on && started;
    if (!on)
        SDL_SetAtomicInt(&held, 0);
    return on;
}

bool voice_key(int key, bool down, bool typing)
{
    static bool ours;
    if (key != settings_get("voice_key", '-'))
        return false;
    bool was = ours;
    if (!down)
        ours = false;
    else if (!ours)
        ours = !typing && ready();
    SDL_SetAtomicInt(&held, ours);
    return was || ours;
}

int voice_state(void) { return ready() ? SDL_GetAtomicInt(&state) : 0; }

#else
bool voice_key(int key, bool down, bool typing) { return (void)key, (void)down, (void)typing, false; }
int voice_state(void) { return 0; }
#endif
