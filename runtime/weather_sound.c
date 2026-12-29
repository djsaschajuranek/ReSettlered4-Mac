/* Rain and wind that go on without a seam, footsteps and an owl, made here: the game's own rain and wind are
 * clips of a few seconds, and for the others it has none.
 * Mixed on SDL's audio thread, set each frame by patches/s4/world_sound.h. */
#include <SDL3/SDL.h>
#include <math.h>

#include "rt.h"

#define DROPS 24
#define STEPS 12

static struct { float rain, wind, volume; uint64_t seen; } want;
static struct { float age, pitch, loud, left, right, low, last; bool snow; } steps[STEPS];

static float noise(void)
{
    static uint32_t n = 0x1234567;
    n ^= n << 13, n ^= n >> 17, n ^= n << 5;
    return (float)(int32_t)n / 2147483648.0f;
}
static float dice(void) { return 0.5f + 0.5f * noise(); }

void weather_sound(float rain, float wind, float volume)
{
    audio_lock();
    want.rain = rain, want.wind = wind, want.volume = volume, want.seen = SDL_GetTicks();
    audio_unlock();
}

/* loud 0 to 1, side -1 left to 1 right */
void step_sound(float loud, float side, bool snow)
{
    static int next;
    audio_lock();
    int k = next++ % STEPS;
    float own = SDL_randf();
    steps[k].age = 0, steps[k].low = steps[k].last = 0, steps[k].pitch = 72 + 46 * own, steps[k].snow = snow;
    steps[k].loud = loud * (0.7f + 0.3f * own), steps[k].left = 0.5f - 0.4f * side, steps[k].right = 0.5f + 0.4f * side;
    audio_unlock();
}

/* a dull tread with a little grit; in snow a crunch that breaks in short pieces */
static void mix_steps(float *out, int frames, float dt)
{
    for (int k = 0; k < STEPS; k++) {
        for (int f = 0; f < frames && steps[k].loud > 0; f++) {
            float a = steps[k].age += dt, n = noise(), s;
            steps[k].low += (n - steps[k].low) * (steps[k].snow ? 0.42f : 0.20f);
            float grit = steps[k].low - steps[k].last;
            steps[k].last += (steps[k].low - steps[k].last) * 0.06f;
            if (steps[k].snow)
                s = grit * SDL_min(a * 90, 1) * expf(-a * 20) * (0.35f + 0.65f * fabsf(sinf(a * 210 + 3 * sinf(a * 60)))) * 0.30f;
            else
                s = SDL_min(a * 300, 1) * (sinf(6.2832f * steps[k].pitch * a) * expf(-a * 42) * 0.22f + grit * expf(-a * 34) * 0.16f);
            s *= steps[k].loud;
            out[2 * f] += s * steps[k].left, out[2 * f + 1] += s * steps[k].right;
            if (a > 0.22f)
                steps[k].loud = 0;
        }
    }
}

static struct { float age, pitch, loud, left, right; } owl;

void owl_sound(float loud, float side)
{
    audio_lock();
    owl.age = 0, owl.pitch = 440 * (0.94f + 0.12f * SDL_randf()), owl.loud = loud, owl.left = 0.5f - 0.4f * side, owl.right = 0.5f + 0.4f * side;
    audio_unlock();
}

/* a tawny owl: a long hoo, a rest, a short one, then one that trembles in and sinks */
static float hoot(float a, float pitch)
{
    static const struct { float at, long_, tremble; } notes[] = {{0, 0.75f, 0}, {1.9f, 0.16f, 0}, {2.35f, 1.35f, 1}};
    for (int i = 0; i < 3; i++) {
        float t = a - notes[i].at, whole = notes[i].long_;
        if (t < 0 || t > whole)
            continue;
        float swell = SDL_min(t / 0.07f, 1) * SDL_min((whole - t) / 0.18f, 1), turns = 6.2832f * pitch * (t + 0.05f * t * (1 - t / whole));
        swell *= 1 - notes[i].tremble * SDL_clamp((0.75f - t) / 0.2f, 0, 1) * (0.45f - 0.45f * sinf(6.2832f * 11 * t));
        return swell * (sinf(turns) + 0.12f * sinf(2 * turns) + 0.05f * sinf(3 * turns));
    }
    return 0;
}

/* far off among trees: softer, and heard twice again */
static void mix_owl(float *out, int frames, float dt)
{
    for (int f = 0; f < frames && owl.loud > 0; f++) {
        float a = owl.age += dt, near = hoot(a, owl.pitch), far = 0.34f * hoot(a - 0.23f, owl.pitch) + 0.16f * hoot(a - 0.49f, owl.pitch);
        out[2 * f] += owl.loud * 0.10f * (near * owl.left + far * 0.5f), out[2 * f + 1] += owl.loud * 0.10f * (near * owl.right + far * 0.5f);
        if (a > 4.4f)
            owl.loud = 0;
    }
}

void weather_mix(float *out, int frames)
{
    static float rain, wind, volume, hiss[2], soft[2], deep[2], rush[2], band[2], low[2], gust, gust_to;
    static struct { float age, pitch, loud, left, right; } drops[DROPS];
    const float dt = 1.0f / AUDIO_RATE;
    mix_steps(out, frames, dt);
    mix_owl(out, frames, dt);
    /* the menu shows no weather and says nothing: then it dies away */
    bool heard = want.seen && SDL_GetTicks() < want.seen + 600;
    float rain_to = heard ? want.rain : 0, wind_to = heard ? want.wind : 0, volume_to = heard ? want.volume : 0;
    if (rain_to + wind_to < 0.001f && rain < 0.001f && wind < 0.001f)
        return;
    for (int f = 0; f < frames; f++, out += 2) {
        rain += (rain_to - rain) * dt * 1.5f;
        wind += (wind_to - wind) * dt;
        volume += (volume_to - volume) * dt * 4;
        if (dice() < dt * 0.6f)
            gust_to = dice();
        gust += (gust_to - gust) * dt * 0.8f;
        float side[2] = {0, 0};
        if (rain > 0.001f) {
            for (int c = 0; c < 2; c++) {
                float n = noise();
                soft[c] += (n - soft[c]) * 0.55f;           /* below some 6 kHz */
                hiss[c] += (soft[c] - hiss[c]) * 0.12f;     /* below 1 kHz: what is taken off again */
                deep[c] += (hiss[c] - deep[c]) * 0.03f;
                side[c] = rain * ((soft[c] - hiss[c]) * (0.055f + 0.030f * gust) + (hiss[c] - deep[c]) * (0.16f + 0.10f * gust));
            }
            if (dice() < dt * 70 * rain) {
                int k = (int)(dice() * (DROPS - 0.01f));
                float pan = dice(), far = dice();
                drops[k].age = 0, drops[k].pitch = 900 + 3200 * dice() * dice(), drops[k].loud = 0.004f + 0.030f * far * far * far;
                drops[k].left = 1 - pan, drops[k].right = pan;
            }
            for (int k = 0; k < DROPS; k++)
                if (drops[k].loud > 0) {
                    float a = drops[k].age += dt, s = drops[k].loud * SDL_min(a * 2500, 1) * expf(-a * 170) * sinf(6.2832f * drops[k].pitch * a * (1 + 6 * a));
                    side[0] += s * drops[k].left, side[1] += s * drops[k].right;
                    if (a > 0.05f)
                        drops[k].loud = 0;
                }
        }
        if (wind > 0.001f) {
            /* a howl whose pitch follows the gusts: noise through a resonance, over a dull rush */
            float pitch = 2 * sinf(3.1416f * (260 + 420 * gust * gust) * dt), blow = wind * (0.25f + 0.75f * gust * gust);
            for (int c = 0; c < 2; c++) {
                float n = noise();
                rush[c] += (n - rush[c]) * (0.02f + 0.05f * gust);
                float high = n * 0.10f - low[c] - 0.10f * band[c];
                band[c] += pitch * high, low[c] += pitch * band[c];
                side[c] += blow * (rush[c] * 0.30f + band[c] * 0.045f);
            }
        }
        for (int c = 0; c < 2; c++) {
            float s = side[c] * volume * 1.6f;
            out[c] += s / (1 + fabsf(s) * 0.4f);
        }
    }
}
