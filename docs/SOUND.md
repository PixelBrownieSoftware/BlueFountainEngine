# Sound — Architecture

> Originally extracted from RedFountainEngine; this is the BlueFountainEngine
> sound backend documentation. See `../README.md` for build and layout notes.

## Design principle

**C owns the audio device, decoding and mixing; BEAL owns what plays, when,
where and how loud.**

C is a platform boundary: SDL3 audio device/stream, WAV/Ogg Vorbis/MP3
decoding, and a small software mixer. BEAL issues play/stop/free/voice commands
through builtins, decides which sounds to load, and manages sound lifetimes.

Supported formats:

- `.wav` — decoded by SDL3 `SDL_LoadWAV` (PCM/float variants SDL accepts).
- `.ogg` — Ogg Vorbis decoded by vendored `stb_vorbis` (public domain/MIT).
- `.mp3` — MPEG Layer III decoded by vendored `dr_mp3` (public domain/MIT-0).
- Format selection is by case-insensitive file extension. All decoded audio is
  converted once to stereo float PCM at its source sample rate with
  `SDL_ConvertAudioSamples`.
- Third-party license details are in `THIRD_PARTY_NOTICES.md`.

## Why SDL3 (not FMOD/Wwise yet)

SDL3's audio device is enough for BFE's current engine needs while staying MIT
and dependency-light: it handles device enumeration/output and native format
conversion, and our own mixer gives us voices, looping, pitch, panning, 3D
attenuation, fades and SFX/music buses without an external SDK. FMOD/Wwise are
worth considering only if a project needs their authoring/middleware feature
set (adaptive music state systems, DSP buses/snapshots, convolution reverb,
occlusion/portals, profiling tools, console certification) and the team accepts
their proprietary licenses, SDK binaries and integration surface. The
`SoundBackend` interface keeps that swap possible later.

## Files

| File | Purpose |
|------|---------|
| `anima/include/sound.h` | Pluggable backend interface (opaque `SoundBackend`, sound handles) |
| `anima/src/sound.c` | SDL3 audio device + software mixer (`SDL_OpenAudioDeviceStream` callback); stub when `BFE_HAVE_SDL3` is not defined |
| `anima/src/native_runtime_host.c` | Thin `NH_OP_SOUND_*` host ops to the backend |
| `beal/runtime/runtime_native.beal` | BEAL `sound-*` wrappers, channel names and gain policy |

## Backend interface

The `SoundBackend` type is opaque. The backend provides:

- `sound_create()` / `sound_destroy()` — allocate/free
- `sound_init(sample_rate, channels, frames)` — open audio device
- `sound_shutdown()` — close device, free all sounds
- `sound_load(path)` → handle — decode WAV/Ogg Vorbis/MP3 into memory, return handle
- `sound_free(handle)` — free decoded audio data
- `sound_play(handle, volume, loops)` → bool — play a sound (volume 0..128, loops -1 = infinite)
- `sound_play_voice(handle, volume, loops)` → voice id — play and return an instance id
- `sound_voice_stop(id)` / `sound_voice_pause(id, paused)` / `sound_voice_is_active(id)`
- `sound_voice_set_volume(id, gain)` — normalized 0..1 voice gain
- `sound_voice_set_pitch(id, ratio)` — frequency ratio (0.1..8)
- `sound_voice_set_pan(id, pan)` — 2D balance -1..1
- `sound_voice_set_position(id, x, y, z)` and
  `sound_voice_set_spatial(id, x, y, z, min_distance, max_distance, rolloff)` —
  3D attenuation/panning against the listener
- `sound_voice_fade(id, target_gain, seconds)` — linear gain fade
- `sound_active_voices()` — count active voices (max 64)
- `sound_set_listener(x, y, z, fx, fy, fz)` — listener position and forward vector
- `sound_stop(handle)` → bool — stop all active instances of one handle
- `sound_stop_all()` → bool — stop all active voices
- `sound_set_master_volume(volume)` / `sound_master_volume()` — master bus gain (0..1)
- `sound_set_channel_volume(channel, volume)` / `sound_channel_volume(channel)` — `"sfx"` or `"music"` bus gain (0..1)
- `sound_set_handle_channel(handle, channel)` / `sound_get_handle_channel(handle)` — assign a loaded sound to a bus
- `sound_available()` — is a backend compiled in?
- `sound_sample_rate(s)` → int — device sample rate

When SDL3 is not installed, a stub backend is compiled instead: all calls
return `false`/nil, `sound_available()` returns `false`. This lets the engine
build and run headless without SDL3.

## Sound upload: C + BEAL split

Sound loading is deliberately shared between C and BEAL:

**C does:**
- Open and decode the audio file (SDL3 WAV loader, `stb_vorbis` for OGG,
  `dr_mp3` for MP3)
- Open the float stereo/mono audio device stream (`SDL_OpenAudioDeviceStream`)
- Pull mixed float chunks from our callback (voices, loops, resampling,
  panning, 3D attenuation, fades, master/channel gains)
- Return an opaque sound handle and per-play voice ids (`uint32`)
- Free decoded data on demand

**BEAL does:**
- Decide which sounds to load (`sound-load`)
- Store handles in entities or `define-persistent` state
- Issue play/stop/pause/fade/spatial commands (`sound-play-voice`,
  `sound-voice-*`, `sound-set-listener`, `sound-stop`, `sound-stop-all`)
- Free sounds when no longer needed (`sound-free`)

Example BEAL usage:

```lisp
(define jump-sound nil)

(define (init)
  (sound-init 44100 2 4096)
  (set! jump-sound (sound-load "assets/sfx/jump.wav")))

(define (update dt)
  (if (player-just-jumped?)
      (sound-play jump-sound 100 0)))
```

## Headless mode

`--headless` (and ARC `--cli`/`--arc`) never initializes SDL3 audio. The sound
backend pointer is NULL, and all sound builtins return nil/false. The headless
game loop runs BEAL `update` ticks deterministically and is suitable for
automated tests that ignore audio entirely.

Standalone exported builds include the engine host and project assets; an
exported windowed build keeps the SDL3 mixer and `sound-*` API, while a
headless/ARC export uses the stub audio backend. The exporter and
`examples/config/engine.beal` module setup do not require project-side sound C
code.

## Pluggable backends

The interface is designed so additional backends can be added behind the same
`SoundBackend` type (e.g., OpenAL, miniaudio, a silent/null backend). C
compiles in one backend at a time via `BFE_HAVE_SDL3`; BEAL never knows
which backend is active.

## Implemented scope and future extensions

- Supported file types are WAV, Ogg Vorbis and MP3. FLAC/Opus/etc. can be
  added behind `sound_load` if needed.
- Sound handles are never automatically garbage-collected; BEAL must call
  `sound-free()` explicitly.
- Mixing is a software float mixer in the SDL callback: up to 64 concurrent
  voices, linear-interpolation pitch/sample-rate conversion, balance panning,
  distance attenuation (inverse-distance rolloff with max-distance cutoff),
  linear fades, pauses and looping.
- Decoded audio is kept in memory as stereo float PCM, so very long music
  tracks use memory proportional to their decoded length (no streaming decode
  yet).
- No DSP effects/reverb/occlusion yet; the SoundBackend interface keeps that
  future work isolated.
- Audio defaults to 44.1 kHz stereo float; options adjust master, SFX and
  music gains through `sound-set-master-volume` / `sound-set-channel-volume`.

## How separate projects are organized

Same as the renderer: each project is a directory under `examples/` with a
`main.beal` entry point. The C game binary (`build/game`) takes a `.beal`
path. No per-project C code.
