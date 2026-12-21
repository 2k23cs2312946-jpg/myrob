#include "sfx.h"

#include <dlfcn.h>
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

/* Runtime-loaded ALSA subset — zero link-time dependency and clean fallback. */
typedef struct snd_pcm snd_pcm_t;
typedef long snd_pcm_sframes_t;
typedef unsigned long snd_pcm_uframes_t;

typedef int (*fn_pcm_open)(snd_pcm_t **, const char *, int, int);
typedef int (*fn_pcm_close)(snd_pcm_t *);
typedef int (*fn_pcm_set_params)(snd_pcm_t *, int, int, unsigned int, unsigned int, int, unsigned int);
typedef snd_pcm_sframes_t (*fn_pcm_writei)(snd_pcm_t *, const void *, snd_pcm_uframes_t);
typedef int (*fn_pcm_recover)(snd_pcm_t *, int, int);

#define SFX_RATE        44100
#define SFX_CHUNK       512
#define SFX_MAX_VOICES  8
#define SFX_MAX_FRAMES  (SFX_RATE * 3 / 4)

typedef struct Voice {
    uint8_t  sfx_id;
    uint32_t pos;
    float    gain;
} Voice;

struct SfxEngine {
    void             *dl;
    snd_pcm_t        *pcm;
    fn_pcm_close      pcm_close;
    fn_pcm_writei     pcm_writei;
    fn_pcm_recover    pcm_recover;

    pthread_t         thread;
    atomic_bool       running;
    atomic_bool       muted;
    pthread_mutex_t   lock;

    Voice             voices[SFX_MAX_VOICES];
    uint32_t          next_voice;

    float            *clips[SFX_COUNT];
    uint32_t          clip_len[SFX_COUNT];
};

static float env_decay(float t, float atk, float dec) {
    float a = atk > 0.0001f ? fminf(1.0f, t / atk) : 1.0f;
    return a * expf(-t * dec);
}

static void add_tone(float *buf, uint32_t len, float start_s, float freq, float dur_dec, float amp, float harm2) {
    uint32_t start = (uint32_t)(start_s * (float)SFX_RATE);
    for (uint32_t i = start; i < len; ++i) {
        float t = (float)(i - start) / (float)SFX_RATE;
        float e = env_decay(t, 0.003f, dur_dec);
        if (e < 0.001f) break;
        float w = 6.2831853f * freq * t;
        buf[i] += (sinf(w) + harm2 * sinf(w * 2.0f)) * e * amp;
    }
}

static void synth_clip(SfxEngine *s, SfxId id, float dur_s) {
    uint32_t n = (uint32_t)(dur_s * (float)SFX_RATE);
    if (n > SFX_MAX_FRAMES) n = SFX_MAX_FRAMES;
    float *buf = (float *)calloc(n, sizeof(float));
    if (!buf) return;

    switch (id) {
        case SFX_STEP:
            add_tone(buf, n, 0.0f, 340.0f, 38.0f, 0.24f, 0.25f);
            add_tone(buf, n, 0.0f, 680.0f, 60.0f, 0.09f, 0.0f);
            break;
        case SFX_DOUBLE:
            add_tone(buf, n, 0.0f,  410.0f, 38.0f, 0.22f, 0.2f);
            add_tone(buf, n, 0.07f, 540.0f, 36.0f, 0.24f, 0.2f);
            break;
        case SFX_BUMP:
            add_tone(buf, n, 0.0f, 125.0f, 32.0f, 0.28f, 0.15f);
            add_tone(buf, n, 0.0f, 88.0f,  26.0f, 0.20f, 0.0f);
            break;
        case SFX_BOX:
            add_tone(buf, n, 0.0f, 195.0f, 28.0f, 0.22f, 0.30f);
            add_tone(buf, n, 0.02f, 260.0f, 40.0f, 0.12f, 0.0f);
            break;
        case SFX_SWAP:
            add_tone(buf, n, 0.0f,  580.0f, 44.0f, 0.18f, 0.15f);
            add_tone(buf, n, 0.03f, 870.0f, 52.0f, 0.13f, 0.0f);
            break;
        case SFX_LATCH:
            add_tone(buf, n, 0.00f, 523.25f, 10.0f, 0.18f, 0.25f);
            add_tone(buf, n, 0.05f, 659.25f, 9.0f,  0.18f, 0.20f);
            add_tone(buf, n, 0.10f, 783.99f, 7.5f,  0.20f, 0.15f);
            break;
        case SFX_DEAD:
            for (uint32_t i = 0u; i < n; ++i) {
                float t = (float)i / (float)SFX_RATE;
                float f = 260.0f - t * 420.0f;
                if (f < 75.0f) f = 75.0f;
                float e = env_decay(t, 0.004f, 11.0f);
                buf[i] = (sinf(6.2831853f * f * t) + 0.35f * sinf(6.2831853f * f * 2.0f * t)) * e * 0.25f;
            }
            break;
        case SFX_WIN:
            add_tone(buf, n, 0.00f, 523.25f, 7.0f, 0.18f, 0.20f);
            add_tone(buf, n, 0.07f, 659.25f, 6.5f, 0.18f, 0.20f);
            add_tone(buf, n, 0.14f, 783.99f, 6.0f, 0.20f, 0.18f);
            add_tone(buf, n, 0.21f, 1046.5f, 4.5f, 0.22f, 0.12f);
            break;
        case SFX_UNDO:
            add_tone(buf, n, 0.0f,  460.0f, 42.0f, 0.14f, 0.10f);
            add_tone(buf, n, 0.03f, 320.0f, 44.0f, 0.12f, 0.10f);
            break;
        case SFX_RESET:
            add_tone(buf, n, 0.0f,  300.0f, 26.0f, 0.14f, 0.10f);
            add_tone(buf, n, 0.04f, 420.0f, 28.0f, 0.12f, 0.10f);
            break;
        default:
            break;
    }

    s->clips[id] = buf;
    s->clip_len[id] = n;
}

static void *sfx_thread_main(void *arg) {
    SfxEngine *s = (SfxEngine *)arg;
    int16_t out[SFX_CHUNK];
    while (atomic_load(&s->running)) {
        float mix[SFX_CHUNK];
        memset(mix, 0, sizeof(mix));

        bool is_muted = atomic_load(&s->muted);
        pthread_mutex_lock(&s->lock);
        for (int v = 0; v < SFX_MAX_VOICES; ++v) {
            Voice *vc = &s->voices[v];
            if (vc->gain <= 0.0f) continue;
            uint32_t len = s->clip_len[vc->sfx_id];
            const float *clip = s->clips[vc->sfx_id];
            if (!clip || vc->pos >= len) { vc->gain = 0.0f; continue; }
            for (int i = 0; i < SFX_CHUNK && vc->pos < len; ++i) {
                if (!is_muted) mix[i] += clip[vc->pos] * vc->gain;
                vc->pos++;
            }
            if (vc->pos >= len) vc->gain = 0.0f;
        }
        pthread_mutex_unlock(&s->lock);

        for (int i = 0; i < SFX_CHUNK; ++i) {
            float v = mix[i];
            if (v > 0.95f) v = 0.95f;
            if (v < -0.95f) v = -0.95f;
            out[i] = (int16_t)(v * 32767.0f);
        }

        snd_pcm_sframes_t written = s->pcm_writei(s->pcm, out, SFX_CHUNK);
        if (written < 0) {
            s->pcm_recover(s->pcm, (int)written, 1);
        }
    }
    return NULL;
}

SfxEngine *sfx_create(bool disabled) {
    SfxEngine *s = (SfxEngine *)calloc(1, sizeof(SfxEngine));
    if (!s) return NULL;
    pthread_mutex_init(&s->lock, NULL);
    atomic_init(&s->running, false);
    atomic_init(&s->muted, false);
    if (disabled) return s;

    void *dl = dlopen("libasound.so.2", RTLD_LAZY);
    if (!dl) return s;

    fn_pcm_open       p_open    = (fn_pcm_open)(uintptr_t)dlsym(dl, "snd_pcm_open");
    fn_pcm_close      p_close   = (fn_pcm_close)(uintptr_t)dlsym(dl, "snd_pcm_close");
    fn_pcm_set_params p_params  = (fn_pcm_set_params)(uintptr_t)dlsym(dl, "snd_pcm_set_params");
    fn_pcm_writei     p_writei  = (fn_pcm_writei)(uintptr_t)dlsym(dl, "snd_pcm_writei");
    fn_pcm_recover    p_recover = (fn_pcm_recover)(uintptr_t)dlsym(dl, "snd_pcm_recover");
    if (!p_open || !p_close || !p_params || !p_writei || !p_recover) {
        dlclose(dl);
        return s;
    }

    snd_pcm_t *pcm = NULL;
    /* SND_PCM_STREAM_PLAYBACK = 0, SND_PCM_FORMAT_S16_LE = 2, SND_PCM_ACCESS_RW_INTERLEAVED = 3 */
    if (p_open(&pcm, "default", 0, 0) < 0 || !pcm) {
        dlclose(dl);
        return s;
    }
    if (p_params(pcm, 2, 3, 1u, SFX_RATE, 1, 40000u) < 0) {
        p_close(pcm);
        dlclose(dl);
        return s;
    }

    s->dl = dl;
    s->pcm = pcm;
    s->pcm_close = p_close;
    s->pcm_writei = p_writei;
    s->pcm_recover = p_recover;

    synth_clip(s, SFX_STEP,   0.14f);
    synth_clip(s, SFX_DOUBLE, 0.22f);
    synth_clip(s, SFX_BUMP,   0.15f);
    synth_clip(s, SFX_BOX,    0.16f);
    synth_clip(s, SFX_SWAP,   0.14f);
    synth_clip(s, SFX_LATCH,  0.42f);
    synth_clip(s, SFX_DEAD,   0.32f);
    synth_clip(s, SFX_WIN,    0.65f);
    synth_clip(s, SFX_UNDO,   0.14f);
    synth_clip(s, SFX_RESET,  0.18f);

    atomic_store(&s->running, true);
    if (pthread_create(&s->thread, NULL, sfx_thread_main, s) != 0) {
        atomic_store(&s->running, false);
        p_close(pcm);
        s->pcm = NULL;
        dlclose(dl);
        s->dl = NULL;
    }
    return s;
}

void sfx_destroy(SfxEngine *s) {
    if (!s) return;
    if (atomic_load(&s->running)) {
        atomic_store(&s->running, false);
        pthread_join(s->thread, NULL);
    }
    if (s->pcm && s->pcm_close) s->pcm_close(s->pcm);
    if (s->dl) dlclose(s->dl);
    for (int i = 0; i < SFX_COUNT; ++i) free(s->clips[i]);
    pthread_mutex_destroy(&s->lock);
    free(s);
}

void sfx_play(SfxEngine *s, SfxId id) {
    if (!s || !s->pcm || (uint32_t)id >= SFX_COUNT) return;
    pthread_mutex_lock(&s->lock);
    Voice *vc = &s->voices[s->next_voice % SFX_MAX_VOICES];
    s->next_voice++;
    vc->sfx_id = (uint8_t)id;
    vc->pos = 0u;
    vc->gain = 0.85f;
    pthread_mutex_unlock(&s->lock);
}

void sfx_play_mask(SfxEngine *s, uint32_t mask) {
    if (!s || !mask) return;
    for (uint32_t i = 0u; i < SFX_COUNT; ++i) {
        if (mask & (1u << i)) sfx_play(s, (SfxId)i);
    }
}

void sfx_set_muted(SfxEngine *s, bool muted) {
    if (s) atomic_store(&s->muted, muted);
}

bool sfx_is_muted(const SfxEngine *s) {
    return s ? atomic_load(&s->muted) : true;
}

bool sfx_available(const SfxEngine *s) {
    return s && s->pcm != NULL;
}
