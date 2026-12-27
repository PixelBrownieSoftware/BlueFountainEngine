#ifndef SOUND_H
#define SOUND_H

#include <stdbool.h>
#include <stdint.h>

/*
 * SOUND.H
 *
 * Pluggable audio backend interface.
 *
 * C owns the audio device, decoding and software mixing. BEAL owns what
 * plays, when, where and how loud. Sound handles are opaque uint32 values
 * returned by sound_load(); voice ids identify individual playback instances.
 *
 * When no backend is available (headless mode, or SDL3 not compiled in),
 * sound_create() still returns a stub backend and sound_available() returns
 * false.
 */

typedef struct SoundBackend SoundBackend;
typedef uint32_t SoundHandle;
typedef uint32_t SoundVoiceId;

#define SOUND_HANDLE_INVALID 0
#define SOUND_VOICE_INVALID 0

/* Create a backend. Returns NULL if none is available. */
SoundBackend *sound_create(void);
void sound_destroy(SoundBackend **s);

/* Open the audio device. sample_rate/hz, channels, frames per callback. */
bool sound_init(SoundBackend *s, int sample_rate, int channels, int frames);

/* Close the audio device. */
void sound_shutdown(SoundBackend *s);

/* Load a sound file into memory. Returns a handle or SOUND_HANDLE_INVALID. */
SoundHandle sound_load(SoundBackend *s, const char *path);

/* Free a loaded sound. Stops any voices using it. */
void sound_free(SoundBackend *s, SoundHandle handle);

/* Play a sound. volume is 0..128 (SDL mix volume). loops: -1 = infinite, 0 = once. */
bool sound_play(SoundBackend *s, SoundHandle handle, uint8_t volume, int loops);

/* Play a sound and return its voice id (0 on failure). */
SoundVoiceId sound_play_voice(SoundBackend *s, SoundHandle handle, uint8_t volume, int loops);

/* Stop a specific playing instance by handle. Stops all instances of that sound. */
bool sound_stop(SoundBackend *s, SoundHandle handle);

/* Stop all currently playing sounds. */
bool sound_stop_all(SoundBackend *s);

/* Voice controls. Voice set_volume accepts normalized gain 0..1. */
bool sound_voice_stop(SoundBackend *s, SoundVoiceId voice);
bool sound_voice_pause(SoundBackend *s, SoundVoiceId voice, bool paused);
bool sound_voice_is_active(SoundBackend *s, SoundVoiceId voice);
bool sound_voice_set_volume(SoundBackend *s, SoundVoiceId voice, float gain);
bool sound_voice_set_pitch(SoundBackend *s, SoundVoiceId voice, float pitch);
bool sound_voice_set_pan(SoundBackend *s, SoundVoiceId voice, float pan);
bool sound_voice_set_position(SoundBackend *s, SoundVoiceId voice, float x, float y, float z);
bool sound_voice_set_spatial(SoundBackend *s, SoundVoiceId voice,
                             float x, float y, float z,
                             float min_distance, float max_distance, float rolloff);
bool sound_voice_fade(SoundBackend *s, SoundVoiceId voice, float target_gain, float seconds);
int sound_active_voices(SoundBackend *s);

/* 3D listener: position and forward vector. */
void sound_set_listener(SoundBackend *s, float x, float y, float z,
                        float fx, float fy, float fz);

/* Is an audio backend compiled in? */
bool sound_available(void);

/* Get the device's sample rate. */
int sound_sample_rate(SoundBackend *s);

/* Audio buses. Master scales both; handles default to SFX. */
typedef enum {
    SOUND_CHANNEL_SFX = 0,
    SOUND_CHANNEL_MUSIC = 1,
    SOUND_CHANNEL_COUNT = 2
} SoundChannel;

bool sound_set_master_volume(SoundBackend *s, float volume);
float sound_master_volume(SoundBackend *s);
bool sound_set_channel_volume(SoundBackend *s, int channel, float volume);
float sound_channel_volume(SoundBackend *s, int channel);
bool sound_set_handle_channel(SoundBackend *s, SoundHandle handle, int channel);
int sound_get_handle_channel(SoundBackend *s, SoundHandle handle);

#endif // SOUND_H
