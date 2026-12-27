# Asset Provenance

BlueFountainEngine's source code is MIT licensed (`LICENSE`). Third-party
libraries are listed in `THIRD_PARTY_NOTICES.md`. This file records engine
artwork/model assets and their public-release status.

## Engine-owned / original assets

- `bluenfountaininteractivelogo.png` — BlueFountainEngine window icon/logo,
  designed by the project author and original to BlueFountainEngine.
- `BEAL demos/character-editor/assets/*.png` — layered character sprite-kit sheets
  created by the project author for the character editor and shared with the
  author's RedFountainEngine project.
- Both the logo and the `BEAL demos/character-editor` sprite sheets are original works of
  the project author and are licensed under the MIT License alongside the
  engine source (`LICENSE`).

## External worlds and reference assets (not in this repository)

Reference models, character GLBs, dialogue sources and world projects live in
separate external folders and are not distributed with the public engine
repository. Such external content is not covered by BlueFountainEngine's MIT
license unless its own project states otherwise. The public engine keeps only
generic BEAL libraries (for example `examples/lib/buildings3d.beal`, with
primitive fallback) and `tools/extract_glb_nodes.beal`.

## Generated / procedural assets

- `test/assets/audio/test-tone.{wav,ogg,mp3}` — synthetic 440 Hz test tone
  generated for this repository, dedicated to the public domain / CC0.
- The colour-picker gradient atlas is generated procedurally at runtime by C
  (`renderer-gradient-atlas`); no gradient PNG is required.
