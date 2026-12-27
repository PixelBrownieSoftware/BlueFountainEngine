# Contributing to BlueFountainEngine

BlueFountainEngine is MIT-licensed. Contributions are accepted under the same
MIT License unless explicitly stated otherwise.

## Development workflow

- Engine/platform primitives live in C under `anima/`; behavior, UI, game
  policy, configuration, manifests and structured data live in `.beal` files
  (`beal/`, `examples/`, `compiler/`).
- Keep public `compiler/bluestoneforge/*.beal` changes accompanied by a refreshed
  bootstrap seed:
  ```sh
  tools/update_bootstrap_seed.sh
  ```
- The watched runtime reloads `.beal` files in place; do not restart/rebuild
  the engine for `.beal`-only changes.
- Do not commit private worlds, external asset dumps, personal paths,
  generated saves/logs, or local notes.

## Build and test

```sh
cmake --preset linux-headless-release
cmake --build --preset linux-headless-release --parallel
ctest --test-dir build/linux-headless-release --output-on-failure
```

Windowed/SDL builds use `cmake --preset linux-release` (SDL3/SDL3_ttf are
resolved locally or fetched at pinned versions by CMake). `./build.sh test` is
the convenience wrapper for the same suite.

Bootstrap provenance and compiler checks:

```sh
sh test/bootstrap_seed_test.sh
sh tools/verify_bootstrap_seed.sh seed
sh test/bluestone_cli_test.sh build/linux-headless-release/bin/bluestone
sh test/bluestone_parity_test.sh build/linux-headless-release/game build/linux-headless-release/bin/bluestone
```

## Code and content rules

See `AGENTS.md` for architecture and public-release rules. In particular:
prefer small focused BEAL functions/modules, edit structured records directly
instead of packed text blobs, keep platform code thin, and preserve provenance
in `THIRD_PARTY_NOTICES.md` / `ASSET_PROVENANCE.md` when borrowing code or
assets.
