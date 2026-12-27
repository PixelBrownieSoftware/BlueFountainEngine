#include "sound.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <ctype.h>
#include <math.h>
#include <limits.h>

#ifdef BFE_HAVE_SDL3
#include <SDL3/SDL.h>
/* Vendored single-file decoders (public domain / MIT-0; see
 * THIRD_PARTY_NOTICES.md). sound.c is the single implementation TU. */
#define DR_MP3_IMPLEMENTATION
#include "dr_mp3.h"
#include "stb_vorbis.c"
#endif

/*
 * SOUND.C
 *
 * Pluggable audio backend with a small software mixer.
 *
 * When BFE_HAVE_SDL3 is defined:
 *   - WAV/OGG/MP3 are decoded once into stereo float PCM at their source rate.
 *   - SDL3 opens a float stereo (or mono) device stream and pulls mixed chunks
 *     from our callback.
 *   - The mixer supports 64 overlapping voices per loaded sound handle, loops,
 *     pitch/sample-rate conversion, panning, 3D positional attenuation with a
 *     listener, bus/master gains, pauses and fades.
 *
 * When no SDL3 backend is compiled in, a stub backend returns false/0/nil.
 */

#define SOUND_MAX_HANDLES 256
#define SOUND_MAX_VOICES 64
#define SOUND_MIX_CHUNK 1024

typedef struct {
    float *pcm; /* stereo interleaved float PCM, source sample rate */
    uint32_t frames;
    int sample_rate;
    int channel;
    bool used;
} SoundSample;

typedef struct {
    bool active;
    bool paused;
    bool loop;
    bool spatial;
    bool has_pan;
    SoundHandle handle;
    SoundVoiceId id;
    int channel;
    double position; /* source frames */
    float volume;    /* 0..1 user gain (play volume / 128) */
    float pitch;     /* frequency ratio */
    float pan;       /* -1 left .. 1 right for non-spatial voices */
    float x, y, z;   /* 3D position */
    float min_distance;
    float max_distance;
    float rolloff;
    float fade_gain;
    float fade_target;
    float fade_speed; /* gain per second; 0 = instant */
} SoundVoice;

struct SoundBackend {
    bool available;
    int sample_rate;
    int channels;
    int frames;
    float master_gain;
    float channel_gain[SOUND_CHANNEL_COUNT];
#ifdef BFE_HAVE_SDL3
    SDL_AudioStream *stream;
    SoundSample samples[SOUND_MAX_HANDLES];
    uint32_t handle_high_water;
    SoundVoice voices[SOUND_MAX_VOICES];
    SoundVoiceId next_voice_id;
    float listener_x, listener_y, listener_z;
    float listener_fx, listener_fy, listener_fz;
    float listener_rx, listener_ry, listener_rz;
#endif
};

/* ============================ STUB BACKEND ============================ */

#ifndef BFE_HAVE_SDL3

static SoundBackend *stub_create(void) {
    SoundBackend *s = calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->available = false;
    s->master_gain = 1.0f;
    s->channel_gain[SOUND_CHANNEL_SFX] = 1.0f;
    s->channel_gain[SOUND_CHANNEL_MUSIC] = 1.0f;
    return s;
}

static void stub_destroy(SoundBackend **s) {
    if (s && *s) { free(*s); *s = NULL; }
}

static bool stub_init(SoundBackend *s, int sample_rate, int channels, int frames) {
    (void)s; (void)sample_rate; (void)channels; (void)frames;
    return false;
}

static void stub_shutdown(SoundBackend *s) { (void)s; }
static SoundHandle stub_load(SoundBackend *s, const char *path) { (void)s; (void)path; return SOUND_HANDLE_INVALID; }
static void stub_free(SoundBackend *s, SoundHandle handle) { (void)s; (void)handle; }
static bool stub_play(SoundBackend *s, SoundHandle handle, uint8_t volume, int loops) {
    (void)s; (void)handle; (void)volume; (void)loops; return false;
}
static SoundVoiceId stub_play_voice(SoundBackend *s, SoundHandle handle, uint8_t volume, int loops) {
    (void)s; (void)handle; (void)volume; (void)loops; return SOUND_VOICE_INVALID;
}
static bool stub_stop(SoundBackend *s, SoundHandle handle) { (void)s; (void)handle; return false; }
static bool stub_stop_all(SoundBackend *s) { (void)s; return false; }
static bool stub_voice_control(SoundBackend *s, SoundVoiceId id) {
    (void)s; (void)id; return false;
}
static bool stub_voice_fade(SoundBackend *s, SoundVoiceId id, float target, float seconds) {
    (void)s; (void)id; (void)target; (void)seconds; return false;
}
static int stub_active_voices(SoundBackend *s) { (void)s; return 0; }
static void stub_set_listener(SoundBackend *s, float x, float y, float z,
                              float fx, float fy, float fz) {
    (void)s; (void)x; (void)y; (void)z; (void)fx; (void)fy; (void)fz;
}
static bool stub_available(void) { return false; }
static int stub_sample_rate(SoundBackend *s) { (void)s; return 0; }
static bool stub_set_master_volume(SoundBackend *s, float volume) {
    if (!s) return false;
    if (volume < 0.0f) volume = 0.0f;
    if (volume > 1.0f) volume = 1.0f;
    s->master_gain = volume;
    return true;
}
static float stub_master_volume(SoundBackend *s) { return s ? s->master_gain : 0.0f; }
static bool stub_set_channel_volume(SoundBackend *s, int channel, float volume) {
    if (!s || channel < 0 || channel >= SOUND_CHANNEL_COUNT) return false;
    if (volume < 0.0f) volume = 0.0f;
    if (volume > 1.0f) volume = 1.0f;
    s->channel_gain[channel] = volume;
    return true;
}
static float stub_channel_volume(SoundBackend *s, int channel) {
    if (!s || channel < 0 || channel >= SOUND_CHANNEL_COUNT) return 0.0f;
    return s->channel_gain[channel];
}
static bool stub_set_handle_channel(SoundBackend *s, SoundHandle handle, int channel) {
    (void)s; (void)handle; (void)channel; return false;
}
static int stub_get_handle_channel(SoundBackend *s, SoundHandle handle) {
    (void)s; (void)handle; return SOUND_CHANNEL_SFX;
}

/* ============================ SDL3 BACKEND ============================ */

#else /* BFE_HAVE_SDL3 */

static void sdl_lock(SoundBackend *s) {
    if (s && s->stream) SDL_LockAudioStream(s->stream);
}

static void sdl_unlock(SoundBackend *s) {
    if (s && s->stream) SDL_UnlockAudioStream(s->stream);
}

static SoundBackend *sdl_create(void) {
    SoundBackend *s = calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->available = false;
    s->master_gain = 1.0f;
    s->channel_gain[SOUND_CHANNEL_SFX] = 1.0f;
    s->channel_gain[SOUND_CHANNEL_MUSIC] = 1.0f;
    s->listener_fx = 0.0f;
    s->listener_fy = 0.0f;
    s->listener_fz = -1.0f;
    s->listener_rx = 1.0f;
    s->listener_ry = 0.0f;
    s->listener_rz = 0.0f;
    s->next_voice_id = 1;
    return s;
}

static void sdl_free_samples(SoundBackend *s) {
    for (uint32_t i = 0; i < SOUND_MAX_HANDLES; i++) {
        free(s->samples[i].pcm);
        memset(&s->samples[i], 0, sizeof(s->samples[i]));
    }
    s->handle_high_water = 0;
}

static void sdl_shutdown(SoundBackend *s) {
    if (!s) return;
    if (s->stream) {
        SDL_PauseAudioStreamDevice(s->stream);
        sdl_lock(s);
        memset(s->voices, 0, sizeof(s->voices));
        sdl_free_samples(s);
        sdl_unlock(s);
        SDL_DestroyAudioStream(s->stream);
        s->stream = NULL;
    }
    if (s->available) {
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        s->available = false;
    }
}

static void sdl_destroy(SoundBackend **s) {
    if (!s || !*s) return;
    sdl_shutdown(*s);
    free(*s);
    *s = NULL;
}

static bool sdl_has_extension(const char *path, const char *extension) {
    if (!path || !extension) return false;
    size_t path_len = strlen(path);
    size_t ext_len = strlen(extension);
    if (path_len < ext_len) return false;
    const char *tail = path + path_len - ext_len;
    for (size_t i = 0; i < ext_len; i++) {
        if (tolower((unsigned char)tail[i]) !=
            tolower((unsigned char)extension[i]))
            return false;
    }
    return true;
}

/* Decode an Ogg Vorbis file into interleaved S16 PCM. */
static bool sdl_decode_ogg(const char *path, Uint8 **out_buffer,
                           Uint32 *out_length, SDL_AudioSpec *out_spec) {
    int error = 0;
    stb_vorbis *vorbis = stb_vorbis_open_filename(path, &error, NULL);
    if (!vorbis) return false;
    stb_vorbis_info info = stb_vorbis_get_info(vorbis);
    int channels = info.channels;
    unsigned int sample_rate = info.sample_rate;
    if (channels < 1 || channels > 8 || sample_rate == 0) {
        stb_vorbis_close(vorbis);
        return false;
    }
    const size_t chunk_frames = 4096;
    size_t capacity_shorts = chunk_frames * (size_t)channels;
    short *pcm = SDL_malloc(capacity_shorts * sizeof(short));
    if (!pcm) { stb_vorbis_close(vorbis); return false; }
    size_t used_shorts = 0;
    for (;;) {
        size_t needed = used_shorts + chunk_frames * (size_t)channels;
        if (needed > capacity_shorts) {
            size_t next = capacity_shorts * 2;
            if (next < needed) next = needed;
            if (next > SIZE_MAX / sizeof(short)) {
                SDL_free(pcm); stb_vorbis_close(vorbis); return false;
            }
            short *grown = SDL_realloc(pcm, next * sizeof(short));
            if (!grown) { SDL_free(pcm); stb_vorbis_close(vorbis); return false; }
            pcm = grown;
            capacity_shorts = next;
        }
        int got = stb_vorbis_get_samples_short_interleaved(
            vorbis, channels, pcm + used_shorts,
            (int)(chunk_frames * (size_t)channels));
        if (got <= 0) break;
        used_shorts += (size_t)got * (size_t)channels;
    }
    stb_vorbis_close(vorbis);
    if (used_shorts == 0 || used_shorts > (size_t)UINT32_MAX / sizeof(short)) {
        SDL_free(pcm);
        return false;
    }
    out_spec->freq = (int)sample_rate;
    out_spec->format = SDL_AUDIO_S16;
    out_spec->channels = (Uint8)channels;
    *out_buffer = (Uint8 *)pcm;
    *out_length = (Uint32)(used_shorts * sizeof(short));
    return true;
}

/* Decode an MP3 file into interleaved S16 PCM. */
static bool sdl_decode_mp3(const char *path, Uint8 **out_buffer,
                           Uint32 *out_length, SDL_AudioSpec *out_spec) {
    drmp3 mp3;
    if (!drmp3_init_file(&mp3, path, NULL)) return false;
    drmp3_uint32 channels = mp3.channels;
    drmp3_uint32 sample_rate = mp3.sampleRate;
    if (channels < 1 || channels > 8 || sample_rate == 0) {
        drmp3_uninit(&mp3);
        return false;
    }
    const size_t chunk_frames = 4096;
    size_t capacity_frames = chunk_frames;
    drmp3_int16 *pcm = SDL_malloc(
        capacity_frames * (size_t)channels * sizeof(drmp3_int16));
    if (!pcm) { drmp3_uninit(&mp3); return false; }
    size_t used_frames = 0;
    for (;;) {
        size_t needed = used_frames + chunk_frames;
        if (needed > capacity_frames) {
            size_t next = capacity_frames * 2;
            if (next < needed) next = needed;
            if (next > SIZE_MAX / ((size_t)channels * sizeof(drmp3_int16))) {
                SDL_free(pcm); drmp3_uninit(&mp3); return false;
            }
            drmp3_int16 *grown = SDL_realloc(
                pcm, next * (size_t)channels * sizeof(drmp3_int16));
            if (!grown) { SDL_free(pcm); drmp3_uninit(&mp3); return false; }
            pcm = grown;
            capacity_frames = next;
        }
        drmp3_uint64 got = drmp3_read_pcm_frames_s16(
            &mp3, (drmp3_uint64)chunk_frames,
            pcm + used_frames * (size_t)channels);
        if (got == 0) break;
        used_frames += (size_t)got;
    }
    drmp3_uninit(&mp3);
    size_t used_shorts = used_frames * (size_t)channels;
    if (used_shorts == 0 || used_shorts > (size_t)UINT32_MAX / sizeof(drmp3_int16)) {
        SDL_free(pcm);
        return false;
    }
    out_spec->freq = (int)sample_rate;
    out_spec->format = SDL_AUDIO_S16;
    out_spec->channels = (Uint8)channels;
    *out_buffer = (Uint8 *)pcm;
    *out_length = (Uint32)(used_shorts * sizeof(drmp3_int16));
    return true;
}

/* Convert decoded PCM (WAV/OGG/MP3) to stereo float at the source rate. */
static bool sdl_decode_float_stereo(const SDL_AudioSpec *src_spec,
                                    Uint8 *buffer, Uint32 length,
                                    float **out_pcm, uint32_t *out_frames,
                                    int *out_rate) {
    if (!src_spec || !buffer || length == 0 || length > (Uint32)INT_MAX ||
        src_spec->freq <= 0)
        return false;
    SDL_AudioSpec dst_spec;
    memset(&dst_spec, 0, sizeof(dst_spec));
    dst_spec.freq = src_spec->freq;
    dst_spec.format = SDL_AUDIO_F32;
    dst_spec.channels = 2;
    Uint8 *converted = NULL;
    int converted_len = 0;
    if (!SDL_ConvertAudioSamples(src_spec, buffer, (int)length,
                                 &dst_spec, &converted, &converted_len) ||
        !converted || converted_len < (int)(sizeof(float) * 2)) {
        if (converted) SDL_free(converted);
        return false;
    }
    uint32_t frames = (uint32_t)((size_t)converted_len / (sizeof(float) * 2));
    float *pcm = malloc((size_t)frames * 2 * sizeof(float));
    if (!pcm) {
        SDL_free(converted);
        return false;
    }
    memcpy(pcm, converted, (size_t)frames * 2 * sizeof(float));
    SDL_free(converted);
    *out_pcm = pcm;
    *out_frames = frames;
    *out_rate = src_spec->freq;
    return true;
}

static SoundSample *sdl_sample_for_handle(SoundBackend *s, SoundHandle handle) {
    if (!s || handle == SOUND_HANDLE_INVALID || handle > SOUND_MAX_HANDLES)
        return NULL;
    SoundSample *sample = &s->samples[handle - 1];
    return sample->used ? sample : NULL;
}

static SoundVoice *sdl_voice_by_id(SoundBackend *s, SoundVoiceId id) {
    if (!s || id == SOUND_VOICE_INVALID) return NULL;
    for (int i = 0; i < SOUND_MAX_VOICES; i++) {
        if (s->voices[i].active && s->voices[i].id == id)
            return &s->voices[i];
    }
    return NULL;
}

static float sdl_clampf(float value, float lo, float hi) {
    if (value < lo) return lo;
    if (value > hi) return hi;
    return value;
}

/* Called by SDL while the stream lock is held. */
static void SDLCALL sdl_mix_callback(void *userdata, SDL_AudioStream *stream,
                                     int additional_amount, int total_amount) {
    (void)total_amount;
    SoundBackend *s = (SoundBackend *)userdata;
    if (!s || !stream || additional_amount <= 0 || s->sample_rate <= 0)
        return;
    int out_channels = s->channels == 1 ? 1 : 2;
    int frame_bytes = out_channels * (int)sizeof(float);
    int total_frames = (additional_amount + frame_bytes - 1) / frame_bytes;
    int done = 0;
    float out[SOUND_MIX_CHUNK * 2];
    while (done < total_frames) {
        int chunk = total_frames - done;
        if (chunk > SOUND_MIX_CHUNK) chunk = SOUND_MIX_CHUNK;
        memset(out, 0, (size_t)chunk * 2 * sizeof(float));
        float dt = (float)chunk / (float)s->sample_rate;
        for (int vi = 0; vi < SOUND_MAX_VOICES; vi++) {
            SoundVoice *v = &s->voices[vi];
            if (!v->active) continue;
            SoundSample *sample = sdl_sample_for_handle(s, v->handle);
            if (!sample || !sample->pcm || sample->frames == 0) {
                v->active = false;
                continue;
            }
            if (v->paused) continue;
            if (v->fade_gain != v->fade_target) {
                if (v->fade_speed <= 0.0f) {
                    v->fade_gain = v->fade_target;
                } else {
                    float diff = v->fade_target - v->fade_gain;
                    float step = v->fade_speed * dt;
                    if (fabsf(diff) <= step) v->fade_gain = v->fade_target;
                    else v->fade_gain += diff > 0.0f ? step : -step;
                }
            }
            float channel_gain = s->channel_gain[
                (v->channel >= 0 && v->channel < SOUND_CHANNEL_COUNT)
                    ? v->channel : SOUND_CHANNEL_SFX];
            float gain = v->volume * s->master_gain * channel_gain * v->fade_gain;
            float atten = 1.0f;
            float pan = v->has_pan ? sdl_clampf(v->pan, -1.0f, 1.0f) : 0.0f;
            if (v->spatial) {
                float dx = v->x - s->listener_x;
                float dy = v->y - s->listener_y;
                float dz = v->z - s->listener_z;
                float dist = sqrtf(dx * dx + dy * dy + dz * dz);
                if (dist > 0.0001f) {
                    float inv = 1.0f / dist;
                    pan = sdl_clampf((dx * s->listener_rx +
                                      dy * s->listener_ry +
                                      dz * s->listener_rz) * inv, -1.0f, 1.0f);
                    float min_d = v->min_distance > 0.0001f ? v->min_distance : 0.0001f;
                    float max_d = v->max_distance;
                    if (max_d > 0.0f && dist >= max_d) {
                        atten = 0.0f;
                    } else if (dist <= min_d) {
                        atten = 1.0f;
                    } else {
                        float rolloff = v->rolloff > 0.0f ? v->rolloff : 1.0f;
                        atten = powf(min_d / dist, rolloff);
                        if (max_d > min_d) {
                            float cut = (max_d - dist) / (max_d - min_d);
                            if (cut < 1.0f) atten *= cut > 0.0f ? cut : 0.0f;
                        }
                    }
                } else {
                    pan = 0.0f;
                    atten = 1.0f;
                }
            }
            float left_gain = gain * atten * (pan > 0.0f ? 1.0f - pan : 1.0f);
            float right_gain = gain * atten * (pan < 0.0f ? 1.0f + pan : 1.0f);
            double pos = v->position;
            double step = (double)sample->sample_rate / (double)s->sample_rate *
                          (double)(v->pitch > 0.01f ? v->pitch : 0.01f);
            const float *pcm = sample->pcm;
            uint32_t frames = sample->frames;
            bool finished = false;
            for (int f = 0; f < chunk; f++) {
                if (pos >= (double)frames) {
                    if (v->loop) {
                        pos = fmod(pos, (double)frames);
                        if (pos < 0.0) pos = 0.0;
                    } else {
                        finished = true;
                        break;
                    }
                }
                if (pos < 0.0) pos = 0.0;
                uint32_t i0 = (uint32_t)pos;
                double frac_d = pos - (double)i0;
                float frac = (float)frac_d;
                uint32_t i1 = i0 + 1;
                if (i1 >= frames) i1 = v->loop ? 0 : frames - 1;
                float l0 = pcm[i0 * 2];
                float r0 = pcm[i0 * 2 + 1];
                float l1 = pcm[i1 * 2];
                float r1 = pcm[i1 * 2 + 1];
                float l = l0 + (l1 - l0) * frac;
                float r = r0 + (r1 - r0) * frac;
                out[f * 2] += l * left_gain;
                out[f * 2 + 1] += r * right_gain;
                pos += step;
            }
            v->position = pos;
            if (finished) v->active = false;
        }
        if (out_channels == 1) {
            for (int f = 0; f < chunk; f++) {
                float v = (out[f * 2] + out[f * 2 + 1]) * 0.5f;
                out[f] = sdl_clampf(v, -1.0f, 1.0f);
            }
        } else {
            for (int i = 0; i < chunk * 2; i++)
                out[i] = sdl_clampf(out[i], -1.0f, 1.0f);
        }
        SDL_PutAudioStreamData(stream, out,
                               chunk * out_channels * (int)sizeof(float));
        done += chunk;
    }
}

static bool sdl_init(SoundBackend *s, int sample_rate, int channels, int frames) {
    if (!s) return false;
    if (s->available) return true;
    if (sample_rate <= 0) sample_rate = 44100;
    if (channels <= 0 || channels > 2) channels = 2;
    (void)frames;
    if (!SDL_Init(SDL_INIT_AUDIO)) {
        fprintf(stderr, "[SOUND] SDL_Init(AUDIO) failed: %s\n", SDL_GetError());
        return false;
    }
    SDL_AudioSpec spec;
    memset(&spec, 0, sizeof(spec));
    spec.freq = sample_rate;
    spec.format = SDL_AUDIO_F32;
    spec.channels = (Uint8)channels;
    s->sample_rate = sample_rate;
    s->channels = channels;
    s->frames = frames > 0 ? frames : 4096;
    s->stream = SDL_OpenAudioDeviceStream(
        SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, sdl_mix_callback, s);
    if (!s->stream) {
        fprintf(stderr, "[SOUND] SDL_OpenAudioDeviceStream failed: %s\n", SDL_GetError());
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        return false;
    }
    s->available = true;
    SDL_ResumeAudioStreamDevice(s->stream);
    printf("[SOUND] SDL3 software mixer initialized: %d Hz, %d ch\n",
           s->sample_rate, s->channels);
    return true;
}

static SoundHandle sdl_load(SoundBackend *s, const char *path) {
    if (!s || !s->available || !path)
        return SOUND_HANDLE_INVALID;
    SDL_AudioSpec spec;
    memset(&spec, 0, sizeof(spec));
    Uint8 *buffer = NULL;
    Uint32 length = 0;
    bool decoded = false;
    if (sdl_has_extension(path, ".ogg")) {
        decoded = sdl_decode_ogg(path, &buffer, &length, &spec);
        if (!decoded) fprintf(stderr, "[SOUND] Ogg Vorbis decode failed for %s\n", path);
    } else if (sdl_has_extension(path, ".mp3")) {
        decoded = sdl_decode_mp3(path, &buffer, &length, &spec);
        if (!decoded) fprintf(stderr, "[SOUND] MP3 decode failed for %s\n", path);
    } else {
        decoded = SDL_LoadWAV(path, &spec, &buffer, &length);
        if (!decoded)
            fprintf(stderr, "[SOUND] WAV decode failed for %s: %s\n", path, SDL_GetError());
    }
    if (!decoded || !buffer || length == 0) {
        if (buffer) SDL_free(buffer);
        return SOUND_HANDLE_INVALID;
    }
    float *pcm = NULL;
    uint32_t frames = 0;
    int rate = 0;
    bool converted = sdl_decode_float_stereo(&spec, buffer, length,
                                             &pcm, &frames, &rate);
    SDL_free(buffer);
    if (!converted) {
        fprintf(stderr, "[SOUND] PCM conversion failed for %s\n", path);
        return SOUND_HANDLE_INVALID;
    }
    sdl_lock(s);
    uint32_t slot = SOUND_MAX_HANDLES;
    for (uint32_t i = 0; i < s->handle_high_water; i++) {
        if (!s->samples[i].used) { slot = i; break; }
    }
    if (slot == SOUND_MAX_HANDLES) {
        if (s->handle_high_water >= SOUND_MAX_HANDLES) {
            sdl_unlock(s);
            fprintf(stderr, "[SOUND] Sound handle table full (%u max)\n", SOUND_MAX_HANDLES);
            free(pcm);
            return SOUND_HANDLE_INVALID;
        }
        slot = s->handle_high_water++;
    }
    SoundSample *sample = &s->samples[slot];
    memset(sample, 0, sizeof(*sample));
    sample->pcm = pcm;
    sample->frames = frames;
    sample->sample_rate = rate;
    sample->channel = SOUND_CHANNEL_SFX;
    sample->used = true;
    sdl_unlock(s);
    return slot + 1;
}

static void sdl_free(SoundBackend *s, SoundHandle handle) {
    if (!s || handle == SOUND_HANDLE_INVALID || handle > SOUND_MAX_HANDLES) return;
    sdl_lock(s);
    for (int i = 0; i < SOUND_MAX_VOICES; i++) {
        if (s->voices[i].active && s->voices[i].handle == handle)
            s->voices[i].active = false;
    }
    SoundSample *sample = &s->samples[handle - 1];
    if (sample->used) {
        free(sample->pcm);
        memset(sample, 0, sizeof(*sample));
    }
    sdl_unlock(s);
}

static SoundVoiceId sdl_play_voice(SoundBackend *s, SoundHandle handle,
                                   uint8_t volume, int loops) {
    if (!s || !s->available || !s->stream) return SOUND_VOICE_INVALID;
    if (handle == SOUND_HANDLE_INVALID || handle > SOUND_MAX_HANDLES) return SOUND_VOICE_INVALID;
    sdl_lock(s);
    SoundSample *sample = sdl_sample_for_handle(s, handle);
    if (!sample) { sdl_unlock(s); return SOUND_VOICE_INVALID; }
    int slot = -1;
    for (int i = 0; i < SOUND_MAX_VOICES; i++) {
        if (!s->voices[i].active) { slot = i; break; }
    }
    if (slot < 0) {
        sdl_unlock(s);
        return SOUND_VOICE_INVALID;
    }
    SoundVoice *v = &s->voices[slot];
    memset(v, 0, sizeof(*v));
    v->active = true;
    v->handle = handle;
    SoundVoiceId id = s->next_voice_id++;
    if (s->next_voice_id == SOUND_VOICE_INVALID) s->next_voice_id = 1;
    v->id = id;
    v->channel = sample->channel;
    v->position = 0.0;
    v->volume = (float)(volume > 128 ? 128 : volume) / 128.0f;
    v->pitch = 1.0f;
    v->loop = loops < 0;
    v->min_distance = 1.0f;
    v->max_distance = 100.0f;
    v->rolloff = 1.0f;
    v->fade_gain = 1.0f;
    v->fade_target = 1.0f;
    v->fade_speed = 0.0f;
    sdl_unlock(s);
    return id;
}

static bool sdl_play(SoundBackend *s, SoundHandle handle, uint8_t volume, int loops) {
    return sdl_play_voice(s, handle, volume, loops) != SOUND_VOICE_INVALID;
}

static bool sdl_stop(SoundBackend *s, SoundHandle handle) {
    if (!s || handle == SOUND_HANDLE_INVALID || handle > SOUND_MAX_HANDLES) return false;
    sdl_lock(s);
    bool stopped = false;
    for (int i = 0; i < SOUND_MAX_VOICES; i++) {
        if (s->voices[i].active && s->voices[i].handle == handle) {
            s->voices[i].active = false;
            stopped = true;
        }
    }
    sdl_unlock(s);
    return stopped;
}

static bool sdl_stop_all(SoundBackend *s) {
    if (!s || !s->available) return false;
    sdl_lock(s);
    for (int i = 0; i < SOUND_MAX_VOICES; i++) s->voices[i].active = false;
    sdl_unlock(s);
    return true;
}

static bool sdl_voice_stop(SoundBackend *s, SoundVoiceId id) {
    if (!s) return false;
    sdl_lock(s);
    SoundVoice *v = sdl_voice_by_id(s, id);
    if (v) v->active = false;
    sdl_unlock(s);
    return v != NULL;
}

static bool sdl_voice_pause(SoundBackend *s, SoundVoiceId id, bool paused) {
    if (!s) return false;
    sdl_lock(s);
    SoundVoice *v = sdl_voice_by_id(s, id);
    if (v) v->paused = paused;
    sdl_unlock(s);
    return v != NULL;
}

static bool sdl_voice_is_active(SoundBackend *s, SoundVoiceId id) {
    if (!s) return false;
    sdl_lock(s);
    bool active = sdl_voice_by_id(s, id) != NULL;
    sdl_unlock(s);
    return active;
}

static bool sdl_voice_set_volume(SoundBackend *s, SoundVoiceId id, float gain) {
    if (!s) return false;
    sdl_lock(s);
    SoundVoice *v = sdl_voice_by_id(s, id);
    if (v) v->volume = sdl_clampf(gain, 0.0f, 1.0f);
    sdl_unlock(s);
    return v != NULL;
}

static bool sdl_voice_set_pitch(SoundBackend *s, SoundVoiceId id, float pitch) {
    if (!s) return false;
    sdl_lock(s);
    SoundVoice *v = sdl_voice_by_id(s, id);
    if (v) v->pitch = sdl_clampf(pitch, 0.1f, 8.0f);
    sdl_unlock(s);
    return v != NULL;
}

static bool sdl_voice_set_pan(SoundBackend *s, SoundVoiceId id, float pan) {
    if (!s) return false;
    sdl_lock(s);
    SoundVoice *v = sdl_voice_by_id(s, id);
    if (v) {
        v->spatial = false;
        v->has_pan = true;
        v->pan = sdl_clampf(pan, -1.0f, 1.0f);
    }
    sdl_unlock(s);
    return v != NULL;
}

static bool sdl_voice_set_position(SoundBackend *s, SoundVoiceId id,
                                   float x, float y, float z) {
    if (!s) return false;
    sdl_lock(s);
    SoundVoice *v = sdl_voice_by_id(s, id);
    if (v) { v->x = x; v->y = y; v->z = z; }
    sdl_unlock(s);
    return v != NULL;
}

static bool sdl_voice_set_spatial(SoundBackend *s, SoundVoiceId id,
                                  float x, float y, float z,
                                  float min_distance, float max_distance,
                                  float rolloff) {
    if (!s) return false;
    sdl_lock(s);
    SoundVoice *v = sdl_voice_by_id(s, id);
    if (v) {
        v->spatial = true;
        v->has_pan = false;
        v->x = x; v->y = y; v->z = z;
        v->min_distance = min_distance > 0.0f ? min_distance : 0.0001f;
        v->max_distance = max_distance > 0.0f ? max_distance : 0.0f;
        v->rolloff = rolloff > 0.0f ? rolloff : 1.0f;
    }
    sdl_unlock(s);
    return v != NULL;
}

static bool sdl_voice_fade(SoundBackend *s, SoundVoiceId id,
                           float target_gain, float seconds) {
    if (!s) return false;
    sdl_lock(s);
    SoundVoice *v = sdl_voice_by_id(s, id);
    if (v) {
        float target = sdl_clampf(target_gain, 0.0f, 1.0f);
        v->fade_target = target;
        if (seconds <= 0.0001f) {
            v->fade_gain = target;
            v->fade_speed = 0.0f;
        } else {
            v->fade_speed = fabsf(target - v->fade_gain) / seconds;
        }
    }
    sdl_unlock(s);
    return v != NULL;
}

static int sdl_active_voices(SoundBackend *s) {
    if (!s) return 0;
    sdl_lock(s);
    int count = 0;
    for (int i = 0; i < SOUND_MAX_VOICES; i++)
        if (s->voices[i].active) count++;
    sdl_unlock(s);
    return count;
}

static void sdl_set_listener(SoundBackend *s, float x, float y, float z,
                             float fx, float fy, float fz) {
    if (!s) return;
    float flen = sqrtf(fx * fx + fy * fy + fz * fz);
    if (flen < 0.0001f) { fx = 0.0f; fy = 0.0f; fz = -1.0f; flen = 1.0f; }
    fx /= flen; fy /= flen; fz /= flen;
    /* right = normalize(cross(forward, up=(0,1,0))) */
    float rx = -fz;
    float ry = 0.0f;
    float rz = fx;
    float rlen = sqrtf(rx * rx + rz * rz);
    if (rlen < 0.0001f) { rx = 1.0f; ry = 0.0f; rz = 0.0f; rlen = 1.0f; }
    rx /= rlen; rz /= rlen;
    sdl_lock(s);
    s->listener_x = x; s->listener_y = y; s->listener_z = z;
    s->listener_fx = fx; s->listener_fy = fy; s->listener_fz = fz;
    s->listener_rx = rx; s->listener_ry = ry; s->listener_rz = rz;
    sdl_unlock(s);
}

static bool sdl_set_master_volume(SoundBackend *s, float volume) {
    if (!s) return false;
    sdl_lock(s);
    s->master_gain = sdl_clampf(volume, 0.0f, 1.0f);
    sdl_unlock(s);
    return true;
}

static float sdl_master_volume(SoundBackend *s) {
    return s ? s->master_gain : 0.0f;
}

static bool sdl_set_channel_volume(SoundBackend *s, int channel, float volume) {
    if (!s || channel < 0 || channel >= SOUND_CHANNEL_COUNT) return false;
    sdl_lock(s);
    s->channel_gain[channel] = sdl_clampf(volume, 0.0f, 1.0f);
    sdl_unlock(s);
    return true;
}

static float sdl_channel_volume(SoundBackend *s, int channel) {
    if (!s || channel < 0 || channel >= SOUND_CHANNEL_COUNT) return 0.0f;
    return s->channel_gain[channel];
}

static bool sdl_set_handle_channel(SoundBackend *s, SoundHandle handle, int channel) {
    if (!s || handle == SOUND_HANDLE_INVALID || handle > SOUND_MAX_HANDLES ||
        channel < 0 || channel >= SOUND_CHANNEL_COUNT)
        return false;
    sdl_lock(s);
    SoundSample *sample = sdl_sample_for_handle(s, handle);
    if (sample) {
        sample->channel = channel;
        for (int i = 0; i < SOUND_MAX_VOICES; i++) {
            if (s->voices[i].active && s->voices[i].handle == handle)
                s->voices[i].channel = channel;
        }
    }
    sdl_unlock(s);
    return sample != NULL;
}

static int sdl_get_handle_channel(SoundBackend *s, SoundHandle handle) {
    if (!s || handle == SOUND_HANDLE_INVALID || handle > SOUND_MAX_HANDLES)
        return SOUND_CHANNEL_SFX;
    SoundSample *sample = sdl_sample_for_handle(s, handle);
    return sample ? sample->channel : SOUND_CHANNEL_SFX;
}

static bool sdl_available(void) { return true; }

static int sdl_sample_rate(SoundBackend *s) {
    if (!s) return 0;
    return s->sample_rate;
}

#endif /* BFE_HAVE_SDL3 */

/* ============================ PUBLIC API ============================ */

SoundBackend *sound_create(void) {
#ifndef BFE_HAVE_SDL3
    return stub_create();
#else
    return sdl_create();
#endif
}

void sound_destroy(SoundBackend **s) {
#ifndef BFE_HAVE_SDL3
    stub_destroy(s);
#else
    sdl_destroy(s);
#endif
}

bool sound_init(SoundBackend *s, int sample_rate, int channels, int frames) {
#ifndef BFE_HAVE_SDL3
    return stub_init(s, sample_rate, channels, frames);
#else
    return sdl_init(s, sample_rate, channels, frames);
#endif
}

void sound_shutdown(SoundBackend *s) {
#ifndef BFE_HAVE_SDL3
    stub_shutdown(s);
#else
    sdl_shutdown(s);
#endif
}

SoundHandle sound_load(SoundBackend *s, const char *path) {
#ifndef BFE_HAVE_SDL3
    return stub_load(s, path);
#else
    return sdl_load(s, path);
#endif
}

void sound_free(SoundBackend *s, SoundHandle handle) {
#ifndef BFE_HAVE_SDL3
    stub_free(s, handle);
#else
    sdl_free(s, handle);
#endif
}

bool sound_play(SoundBackend *s, SoundHandle handle, uint8_t volume, int loops) {
#ifndef BFE_HAVE_SDL3
    return stub_play(s, handle, volume, loops);
#else
    return sdl_play(s, handle, volume, loops);
#endif
}

SoundVoiceId sound_play_voice(SoundBackend *s, SoundHandle handle,
                              uint8_t volume, int loops) {
#ifndef BFE_HAVE_SDL3
    return stub_play_voice(s, handle, volume, loops);
#else
    return sdl_play_voice(s, handle, volume, loops);
#endif
}

bool sound_stop(SoundBackend *s, SoundHandle handle) {
#ifndef BFE_HAVE_SDL3
    return stub_stop(s, handle);
#else
    return sdl_stop(s, handle);
#endif
}

bool sound_stop_all(SoundBackend *s) {
#ifndef BFE_HAVE_SDL3
    return stub_stop_all(s);
#else
    return sdl_stop_all(s);
#endif
}

bool sound_voice_stop(SoundBackend *s, SoundVoiceId voice) {
#ifndef BFE_HAVE_SDL3
    return stub_voice_control(s, voice);
#else
    return sdl_voice_stop(s, voice);
#endif
}

bool sound_voice_pause(SoundBackend *s, SoundVoiceId voice, bool paused) {
#ifndef BFE_HAVE_SDL3
    (void)paused;
    return stub_voice_control(s, voice);
#else
    return sdl_voice_pause(s, voice, paused);
#endif
}

bool sound_voice_is_active(SoundBackend *s, SoundVoiceId voice) {
#ifndef BFE_HAVE_SDL3
    return stub_voice_control(s, voice);
#else
    return sdl_voice_is_active(s, voice);
#endif
}

bool sound_voice_set_volume(SoundBackend *s, SoundVoiceId voice, float gain) {
#ifndef BFE_HAVE_SDL3
    (void)gain;
    return stub_voice_control(s, voice);
#else
    return sdl_voice_set_volume(s, voice, gain);
#endif
}

bool sound_voice_set_pitch(SoundBackend *s, SoundVoiceId voice, float pitch) {
#ifndef BFE_HAVE_SDL3
    (void)pitch;
    return stub_voice_control(s, voice);
#else
    return sdl_voice_set_pitch(s, voice, pitch);
#endif
}

bool sound_voice_set_pan(SoundBackend *s, SoundVoiceId voice, float pan) {
#ifndef BFE_HAVE_SDL3
    (void)pan;
    return stub_voice_control(s, voice);
#else
    return sdl_voice_set_pan(s, voice, pan);
#endif
}

bool sound_voice_set_position(SoundBackend *s, SoundVoiceId voice,
                              float x, float y, float z) {
#ifndef BFE_HAVE_SDL3
    (void)x; (void)y; (void)z;
    return stub_voice_control(s, voice);
#else
    return sdl_voice_set_position(s, voice, x, y, z);
#endif
}

bool sound_voice_set_spatial(SoundBackend *s, SoundVoiceId voice,
                             float x, float y, float z,
                             float min_distance, float max_distance, float rolloff) {
#ifndef BFE_HAVE_SDL3
    (void)x; (void)y; (void)z;
    (void)min_distance; (void)max_distance; (void)rolloff;
    return stub_voice_control(s, voice);
#else
    return sdl_voice_set_spatial(s, voice, x, y, z,
                                 min_distance, max_distance, rolloff);
#endif
}

bool sound_voice_fade(SoundBackend *s, SoundVoiceId voice,
                      float target_gain, float seconds) {
#ifndef BFE_HAVE_SDL3
    return stub_voice_fade(s, voice, target_gain, seconds);
#else
    return sdl_voice_fade(s, voice, target_gain, seconds);
#endif
}

int sound_active_voices(SoundBackend *s) {
#ifndef BFE_HAVE_SDL3
    return stub_active_voices(s);
#else
    return sdl_active_voices(s);
#endif
}

void sound_set_listener(SoundBackend *s, float x, float y, float z,
                        float fx, float fy, float fz) {
#ifndef BFE_HAVE_SDL3
    stub_set_listener(s, x, y, z, fx, fy, fz);
#else
    sdl_set_listener(s, x, y, z, fx, fy, fz);
#endif
}

bool sound_available(void) {
#ifndef BFE_HAVE_SDL3
    return stub_available();
#else
    return sdl_available();
#endif
}

int sound_sample_rate(SoundBackend *s) {
#ifndef BFE_HAVE_SDL3
    return stub_sample_rate(s);
#else
    return sdl_sample_rate(s);
#endif
}

bool sound_set_master_volume(SoundBackend *s, float volume) {
#ifndef BFE_HAVE_SDL3
    return stub_set_master_volume(s, volume);
#else
    return sdl_set_master_volume(s, volume);
#endif
}

float sound_master_volume(SoundBackend *s) {
#ifndef BFE_HAVE_SDL3
    return stub_master_volume(s);
#else
    return sdl_master_volume(s);
#endif
}

bool sound_set_channel_volume(SoundBackend *s, int channel, float volume) {
#ifndef BFE_HAVE_SDL3
    return stub_set_channel_volume(s, channel, volume);
#else
    return sdl_set_channel_volume(s, channel, volume);
#endif
}

float sound_channel_volume(SoundBackend *s, int channel) {
#ifndef BFE_HAVE_SDL3
    return stub_channel_volume(s, channel);
#else
    return sdl_channel_volume(s, channel);
#endif
}

bool sound_set_handle_channel(SoundBackend *s, SoundHandle handle, int channel) {
#ifndef BFE_HAVE_SDL3
    return stub_set_handle_channel(s, handle, channel);
#else
    return sdl_set_handle_channel(s, handle, channel);
#endif
}

int sound_get_handle_channel(SoundBackend *s, SoundHandle handle) {
#ifndef BFE_HAVE_SDL3
    return stub_get_handle_channel(s, handle);
#else
    return sdl_get_handle_channel(s, handle);
#endif
}
