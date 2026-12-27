# Third-Party Notices

BlueFountainEngine vendors the following single-file libraries in source form.
Their original license headers remain in the files.

## stb_image.h

- Purpose: PNG/image decoding for textures and window icon.
- License: public domain / MIT (see header of `anima/include/stb_image.h`).
- Source: https://github.com/nothings/stb

## stb_vorbis.c (v1.25)

- Purpose: Ogg Vorbis decoding for `sound-load`.
- License: public domain / MIT (see header and end of `anima/include/stb_vorbis.c`).
- Source: https://github.com/nothings/stb

## dr_mp3.h (v0.7.5)

- Purpose: MP3 decoding for `sound-load`.
- License: public domain / MIT-0 (see header and end of `anima/include/dr_mp3.h`).
- Source: https://github.com/mackron/dr_libs
- Based on minimp3 by lieff: https://github.com/lieff/minimp3

## Monocypher

- Purpose: XChaCha20-Poly1305 authenticated encryption and BLAKE2b key
  derivation for `.besvsl` vessel saves.
- License: dual BSD-2-Clause / CC0 (`third_party/monocypher/LICENCE.md`).
- Source: https://github.com/LoupVaillant/Monocypher

## Borrowed first-party source: RedFountainEngine / Blue Stone Forge

- `compiler/bluestoneforge/*.beal` is adapted from the MIT-licensed
  RedFountainEngine Red Stone Forge compiler
  (`compiler/redstoneforge/*.real`), Copyright (c) 2026 Reden Fountain
  Interactive. The upstream MIT license text is included at
  `LICENSES/RedFountainEngine-MIT.txt`. Names, module paths, manifest format,
  payload envelope magic/identity and BEAL bootstrap loading were adapted for
  BlueFountainEngine.
- `anima/src/platform_host_main.c` follows the Red Stone Forge grey-box host
  packaging contract (BFEP envelope verification, ELF payload mapping and
  boot descriptor) and is licensed with BlueFountainEngine under MIT.
- `seed/redstone` is the Red Stone Forge REAL compiler seed built from the
  same MIT-licensed RedFountainEngine compiler sources; `seed/bluestone-stage0`
  is generated from `seed/redstone` and `compiler/bluestoneforge/*.beal` and
  is verified by `tools/verify_bootstrap_seed.sh` and the CI bootstrap-seed
  job. See `seed/README.md` for provenance and verification commands.

## SDL3 / SDL3_ttf (build-time dependencies, not vendored in this repository)

- SDL3 (`release-3.2.20` pinned in `CMakeLists.txt`), license: zlib.
  Source: https://github.com/libsdl-org/SDL
- SDL3_ttf (`release-3.2.2` pinned in `CMakeLists.txt`), license: zlib.
  Source: https://github.com/libsdl-org/SDL_ttf
- Resolved from the local system when available, otherwise fetched by CMake
  FetchContent into the build directory; not part of the source tree. When
  distributing a binary linked against SDL3/SDL3_ttf, include the SDL zlib
  license notice accompanying that binary.

The synthetic audio files under `test/assets/audio/` are generated test tones
(440 Hz sine wave) dedicated to the public domain / CC0 for this repository.
