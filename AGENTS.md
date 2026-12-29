# BlueFountainEngine — agent instructions

Read this file before changing the repository. It applies to human and AI
contributors. `CLAUDE.md` points here.

## Core rules

1. **BEAL owns behavior and content.** All runtime logic, UI/game policy,
   project content, configuration, manifests and structured data are `.beal`
   files. Exceptions: C engine/platform code, binary assets/formats (PNG,
   fonts, models, `.besvsl`), and non-runtime repository tooling/docs (CMake
   files, Markdown, license, CI/tooling scripts).
2. **The engine repository is public and engine-only.** Never commit game/world
   projects, story content, private design notes, personal paths or private
   assets here. Real game worlds live in external folders configured by
   `BFE_WORLDS_DIR`. Never hardcode a personal absolute path in committed
   engine files.
3. **Use reusable modules; keep entry files thin.** Put shared models/helpers
   under `beal/` or `examples/lib/` and keep game/world-specific wiring in the
   world folder. Treat `main.beal` (and project entry files) as a thin
   wiring/manifest/startup layer, not a dumping ground: split substantial
   features into focused files by responsibility (state/model, rendering,
   input/editing, persistence) and list them in load order in `manifest.beal`.
   Reuse or extend existing modules before creating new ones; only keep code
   in `main.beal` when it is genuinely entry-point wiring or a tiny
   self-contained example.
4. **Ask before destructive or ambiguous changes.** Preserve user work and
   existing local changes. Prefer best practices and explain tradeoffs when a
   decision affects architecture, licensing or public release.
5. **Do not modify RedFountainEngine or external world projects as part of BFE work.**
   They are reference sibling projects; read/copy selectively with provenance.
6. **Numeric editor controls: number field by default; slider for percentages
   and bounded ranges.** When the user asks for a number in an editor or
   inspector, default to a direct numeric text field that the user clicks and
   types into. Never implement `+`/`-` stepper buttons. When the value is a
   percentage, normalized ratio, or bounded range (for example 0–100%, 0–1,
   -1..+1, or 0–360 degrees), default to a slider/scrubber with the real
   minimum, maximum, step and a visible numeric value; allow direct numeric
   entry where practical. Honor an explicit user request for a specific
   control type. Bind the control directly to the authoritative BEAL
   variable/entity field and clamp/normalize through its normal helper; reuse
   existing widgets such as `examples/lib/editable-field.beal`,
   `examples/lib/text-ui.beal` and `beal/runtime/ui.beal` where they fit.
7. **Treat BEAL like a Lisp image with live reload.** `.beal` files are
   interactive image code, not batch-only source. Prefer editing watched files
   in a running game — saving triggers in-place reload while persistent state
   stays alive — and use the engine's reload hooks for incremental checks.
   Rebuild/relaunch the engine only when native C/platform/compiler runtime
   code or host wiring changes, not for ordinary `.beal` edits. Never restart,
   rebuild or kill-and-relaunch the engine merely to apply a `.beal` change;
   that destroys the Lisp-image workflow and persistent state.
8. **Edit BEAL variables and structured records directly, not text blobs.**
   In editors, debug panels and UI, bind each control or field to the actual
   variable/entity field/structured record (direct numeric fields or sliders,
   toggles, selectors, individual list rows). Do not replace structured editing
   with a packed text mini-language that is parsed on Apply — e.g.
   `mood:player:calm_excited:0.03;trait:player:kiki:nasty_nice:0.05;...` or a
   combined `effects` string standing in for real fields. Text is for genuine
   free-form content or explicit import/export formats, not the editing
   representation of live state. Modify the authoritative fields directly
   through their normal helpers so dependent state stays consistent.
9. **File-based tools default to BEAL.** Converters, parsers, generators,
   editors, importers, data transforms and other file-based tools should be
   written in BEAL (`file-read`, `string-byte-*`, `read-data-file`,
   `write-data`, `file-write`, etc.) rather than adding Python or another
   language implementation, unless the user explicitly approves another
   language or it is genuinely build/CI/repository-only plumbing (CMake,
   shell/Python CI scripts, etc.) that is not part of the engine workflow.
   Python remains acceptable for tests, reference/parity checks or justified
   build/packaging plumbing.

## Lisp-style live workflow

- The interactive host watches the manifest, its listed project files and the
  engine bootstrap files. Saving a `.beal` change reloads the project/bootstrap
  in place; do not restart, rebuild or relaunch the engine for `.beal`-only
  edits, and avoid launching competing game instances just to test a reloadable
  change. Saving the watched file is the normal apply step.
- For newly inserted BEAL code, use Blue Stone Forge as a pre-flight smoke check
  when practical before touching the live watched file: stage the change in a
  temporary BEAL file or a temporary copy of the project, run
  `./build/linux-headless-release/bin/bluestone --project <dir>` and/or
  `./build/linux-headless-release/bin/bluestone --asm --project <dir> <out.s>`
  (or `--elf --project <dir> <out>` when the native target supports that code),
  then apply the complete edit to the watched file atomically in one
  save/rename. Keep the staging context and manifest load order matching the
  project. This compile smoke check is not a substitute for BEAL runtime tests,
  and a standalone native compile may report expected unsupported host bindings
  for engine/world APIs; in that case rely on the live reload and headless BEAL
  tests rather than restarting the engine.
- Use the F1 global command overlay, project reload hooks and headless tests for
  expression-level iteration. Top-level forms are re-evaluated on reload, so
  keep reloadable top-level code idempotent and put one-shot side effects behind
  persistent guards or inside `update`/`render` callbacks.
- `define-persistent` bindings and entities survive reloads and their
  initializers do not re-run; ordinary `define` and other top-level forms do.
  Use `define-persistent` for live session state and long-lived runtime
  resources that must survive an in-place reload — for example state entities
  (`(define-persistent editor-state (entity-create "editor-state"))`),
  selection/focus/open-panel state, object pools, loaded-resource registries
  and runtime caches. Keep the persistent initializer focused on creating the
  container or empty state; guard one-shot setup with a separate persistent
  flag (e.g. `(define-persistent foo-init (begin ... #t))`) or inside
  `update`/`render`. Do not use `define-persistent` for function definitions
  or pure constants/derived values that should pick up edits on reload — use
  ordinary `define` for those. Persistent state is live memory only; write
  durable game progress through the vessel save API rather than assuming
  `define-persistent` survives a process restart.
- Keep fast checks callable from tests and the global command overlay
  (`try-eval`, headless BEAL tests). Rebuild the native engine with CMake or
  `./build.sh` (and Blue Stone Forge when compiler/host code changes) only after
  changing compiler/runtime/host code; keep BEAL behavior in `.beal` and C
  limited to thin platform/render/OS primitives.

## Build and test pipeline

CMake is the canonical public build pipeline (`CMakePresets.json` provides
Linux/macOS/Windows/headless presets). `./build.sh test` remains a convenient
local wrapper and runs the full test suite.

```sh
cmake --preset linux-debug
cmake --build --preset linux-debug --parallel
ctest --test-dir build/linux-debug --output-on-failure
./build/linux-debug/game
```

Other presets: `linux-release`, `linux-headless` (no SDL),
`linux-headless-release` (no SDL, Release; convenient for Blue Stone Forge),
`macos-debug`, `macos-release`, `windows-msvc`. SDL3 and SDL3_ttf are
resolved with CMake FetchContent at pinned versions when not found locally.

On Linux x86-64 the game executable runs the in-process native BEAL runtime
(`bluestone-runtime-native`, built from `beal/runtime/runtime_native.beal` with
Blue Stone Forge). The C engine layer owns platform services and host bindings;
all evaluation/project loading/runtime behavior lives in `.beal` files under
`beal/runtime/` and `compiler/bluestoneforge/`.

Blue Stone Forge (the BEAL compiler) lives in `compiler/bluestoneforge/`.
On Linux x86-64 CMake bootstraps it with a REAL stage-0 compiler
(`BFE_STAGE0_REDSTONE`; default: the checked-in `seed/redstone` and
`seed/bluestone-stage0`) followed by a double BEAL self-host fixed point
(`tools/bootstrap_beal_compiler.sh`); build and smoke-test it with:

```sh
cmake --build --preset linux-headless-release --target bluestone --parallel
sh test/bluestone_cli_test.sh build/linux-headless-release/bin/bluestone
sh test/bluestone_parity_test.sh build/linux-headless-release/game build/linux-headless-release/bin/bluestone
```

Set `-DBFE_BUILD_BLUESTONE=ON` to add `BlueStoneCliTest` and
`BlueStoneParityTest` to CTest. Keep compiler-facing BEAL semantics in
sync with `BEAL_REFERENCE.md` and `docs/BEAL.md`.

Before adding a dependency, tell the user what will be downloaded, why, the
exact version/commit, license and build impact, and wait for approval. Keep
third-party license files and `THIRD_PARTY_NOTICES.md` synchronized.

## Performance, profiling and FPS stress testing

Performance is an engine feature: preserve or improve startup time, steady-state
frame rate, frame pacing, input latency and allocations when changing runtime,
renderer, compiler, BEAL libraries or project-loading code. Optimize based on
measurements, not guesses.

### Measure before and after

- Use a **Release** build for performance measurements. Distinguish real GPU
  runs from CPU software fallback (`SDL_VIDEODRIVER=dummy`) and headless runs;
  CPU fallback is useful for logic/load/GC stress but is not a GPU FPS result.
- Use the engine profiler: set `BFE_PROFILE_LOG` and run either a headless
  deterministic session (`--headless --ticks N`) or an interactive/offscreen
  GPU session, then close normally so the `phase=shutdown` sample is written.
- Inspect `phase=project` load/reload times, update/render counts,
  `update_ms`/`render_ms` and max values, `render_beal_ms`,
  `update_ge_16ms`/`render_ge_16ms` and `_ge_50ms` missed-frame counters,
  `input_to_present_ms`, `update_allocated`/`render_allocated`,
  `gc_ms`/`gc_max_ms` and GC pause buckets, and heap live/used/allocated/
  collection counts. Do not treat profiler overhead (`phase=profiler`) as game
  frame cost.
- For hotspots the profiler does not identify, use a sampling profiler against
  the Release binary (for example `gdb` interrupts with disassembly/backtrace)
  while the workload is running; confirm the instruction/function is actually
  hot before editing it.
- Record a baseline on the same machine/build/device and rerun the identical
  workload after each optimization. Report before/after numbers and keep the
  comparison honest (same resolution, scene, frame cap, driver and warmup).

### FPS stress tests

- Test representative stress scenarios, not just small demos: cold project
  load and first rendered frame, dense static scenes/buildings, many dynamic
  entities/bullets/particles, projectile-heavy combat, large UI/SVG icon sets,
  cutscene/editor workloads, and save/reload. Use external heavy worlds for
  stress testing; never commit their content or hardcode their names/paths in
  the engine.
- For sustained FPS, skip initial warmup/asset loading, then measure 30-60
  seconds of active gameplay or headless ticks. Track average FPS, worst frame
  time, missed 16.7 ms (60 FPS) and 50 ms frames, GC pauses and input-to-present
  latency. Target 60 FPS on desktop when feasible; document platform/device
  targets and thermal/emulator limitations for Android/Windows.
- Treat loading/startup separately from steady-state FPS: heavy first-frame
  asset setup (GLB/SVG/texture/model loading) must be bounded and should not
  appear as per-frame stalls. Validate both interactive and headless paths when
  startup/loading changes.
- Test on the GPU/offscreen path for renderer changes and on real devices for
  Android; `dummy` SDL hides GPU work and can make software rasterization look
  like an engine hang.

### Baseline game optimization checklist

Every game/world should follow these baseline habits; use the referenced
mechanisms on demand instead of inventing a new engine facility in each game:

- **Follow the BEAL hot-path practices in [BEAL_PRACTICES.md](BEAL_PRACTICES.md).**
  Avoid allocation churn in BEAL code: no `append` accumulation in loops, no
  per-frame formatted string keys, pool hot objects (`examples/lib/object-pool.beal`),
  reuse particle buffers, hoist per-call loop closures, and render static 3D
  scenery through batch caches/native draw plans. Measure with F6 /
  `BFE_PROFILE_LOG` before and after.
- **Measure with the profiler.** Use the visual profiler
  (`beal/runtime/visual_profiler.beal`, F6) and `BFE_PROFILE_LOG` samples on a
  Release build to check update/render time, frame spikes, allocations, GC
  pauses and heap growth. Record the same workload before and after changes.
- **Pool hot objects and iterate active sets.** Use
  `examples/lib/object-pool.beal` (`pool-create`, `pool-acquire`/`pool-release`,
  `pool-each`, `pool-active-items`, `pool-clear`, handles/generations) for
  bullets, particles, pickups and enemies; reuse buffers/persistent state and
  avoid per-frame list/string/closure/wrapper allocations in update/render.
- **Use spatial queries for dense collections.** Use
  `examples/lib/spatial-grid.beal` for dynamic or evenly distributed 2D
  points/small circles (`spatial-grid-insert`/`update`/`remove`, `query-*` and
  `each-*` helpers), `examples/lib/quadtree.beal` for static or uneven 2D AABB
  worlds (`quadtree-insert`/`update`/`remove`, `query-rect`/`each-rect`), and
  `camera2d-visible-rect` from `examples/lib/camera2d.beal` for view queries.
  In 3D use draw-distance and occlusion/frustum culling
  (`renderer3d-set-draw-distance`, `renderer3d-set-occlusion-culling`, see
  `docs/RENDERER_3D.md`). Choose grid vs quadtree/BVH from profiling and
  workload shape; do not mandate quadtrees everywhere or rebuild spatial
  structures every frame.
- **Use the 3D gameplay libraries on demand.** Build movement and queries on
  `examples/lib/collision3d.beal` (AABB/sphere/capsule/ray/sweep primitives),
  `examples/lib/spatial-grid3d.beal` (dynamic 3D hash) and
  `examples/lib/octree3d.beal` (static/uneven 3D AABBs),
  `examples/lib/character-controller3d.beal` for kinematic first/third-person
  movement, `examples/lib/raycast3d.beal` for picking/line-of-sight and
  `examples/lib/trigger3d.beal` for volumes/events. Keep per-world gameplay
  policy in BEAL and avoid per-frame all-world collision scans.
- **Use the engine rendering and resource paths.** Immediate-mode 2D calls
  already batch in C, text uses glyph atlases, and loaded textures are
  deduplicated/cached; do not add per-game batching or texture caches. Prefer
  `renderer-draw-*` and the fixed-arity hot-path bindings
  (`renderer-draw-rect-filled`, `renderer-draw-line-fixed`, etc.), group
  same-texture draws where draw order allows it, and load textures/fonts/models
  once and reuse handles.
- **Cache static/derived data and skip irrelevant work.** Precompute transforms,
  bounds, image regions, collision shapes and reusable strings at setup; keep
  hot lookups in local bindings/direct fields; skip offscreen, hidden, inactive
  or zero-alpha objects. Run non-urgent logic at a slower/event-driven tick rate
  when frame accuracy is not needed, and avoid O(n^2) scans on hot paths.
- **No per-frame I/O, diagnostics, asset loads or forced GC.** Never put file
  reads/writes, logging/`printf`-style host calls, parser work, synchronous
  asset reloads or `(gc-collect)` in per-frame update/render paths. Enable
  forced-GC diagnostics only for profiling (`BFE_PROFILE_FORCE_GC=1`).
- **Protect quality and validate.** Do not hide slowness by reducing entity
  counts, resolution, frame caps or visual quality. Benchmark the identical
  workload and add a regression test for a fragile fixed hotspot; keep reusable
  spatial/pooling helpers under `beal/` or `examples/lib/` rather than copying
  them into worlds.

### Optimization rules and known lessons

- Fix general engine/runtime causes instead of game-specific hacks: remove
  linear scans/O(n^2) list appends/string concatenation from hot/startup paths,
  use hash/index lookups for interned symbols/large tables, cache parsed
  scenes/SVGs/textures/models/meshes/shaders, batch render work and reuse object
  pools/buffers.
- Keep steady-state update/render allocations near zero and avoid large
  temporary structures per frame. Watch `update_allocated`/`render_allocated`,
  `update_freed`/`render_freed`, `gc_ms`, and pause buckets; never raise GC
  thresholds or disable GC to hide leaks, and never call full GC every frame.
- Avoid per-frame file I/O, synchronous asset reloads, debug logging/printf-style
  host calls, and repeated full-heap/symbol/entity scans in interactive loops.
- For SVG/vector or image work, rasterize assets once at load and cache them;
  avoid per-pixel/per-edge work that scales badly with canvas size or path
  complexity. Verify both fill and stroke paths and keep deterministic output.
- Native C primitives and compiler/runtime helpers may need the optimization
  even when the symptom appears in a BEAL game (for example allocator free-list
  scanning, symbol interning, vector rasterization, evaluator lookup/caching);
  keep BEAL behavior and structured data in BEAL, and keep C limited to
  primitives/platform services.
- Never mask slowness by lowering quality, resolution, entity counts, frame cap
  or default settings without explicit user approval; investigate the actual
  bottleneck. After optimization, rerun tests/CI and the same stress profile,
  and add a regression check or documented benchmark when a fragile hotspot is
  fixed.

## Android build and device workflow

Android packaging is CMake-driven via `cmake/BfeAndroid.cmake`; no Gradle
project is needed. It supports `ANDROID_ABI=x86_64` (emulator) and
`ANDROID_ABI=arm64-v8a` (physical devices/emulators). The host
`build/linux-headless-release/bin/bluestone` must exist first because APK
packaging builds the matching native BEAL runtime image (`--target
aarch64-linux` for arm64-v8a). Set `ANDROID_HOME`/`ANDROID_SDK_ROOT`,
`ANDROID_NDK_HOME`, and `JAVA_HOME` (or `PATH` for the SDK tools/JDK).

```sh
cmake -S . -B build/android-arm64-v8a -G "Unix Makefiles" \
  -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-24 \
  -DANDROID_STL=c++_static -DBFE_WITH_SDL=ON \
  -DBFE_ANDROID_PROJECT=/path/to/world \
  -DBFE_ANDROID_PACKAGE=org.example.world \
  -DBFE_ANDROID_OUTPUT_NAME=bfe-android-world
cmake --build build/android-arm64-v8a --target bfe-android-apk --parallel
```

- `BFE_ANDROID_PROJECT` accepts an external BFW/world directory containing
  `manifest.beal`, a repo-relative `.beal` demo file, or a `.beal` path. Never
  copy external world content into the engine repository; packaging stages it
  into the APK as a build artifact. For repo `.beal` demos, the top-level repo
  folder (e.g. `BEAL demos/`) is staged so sibling assets resolve.
- Use a distinct `BFE_ANDROID_PACKAGE` and `BFE_ANDROID_OUTPUT_NAME` per
  world/demo so APKs do not overwrite the smoke-test app.
- `BFE_ANDROID_RUNTIME_IMAGE` can supply a prebuilt ELF runtime image; CMake
  validates its ELF machine against `ANDROID_ABI`. `BFE_ANDROID_SERIAL`
  selects a device/emulator for `test/android_smoke_test.sh` (default
  `emulator-5554`; `BFE_ANDROID_AVD` defaults to `bfe-api36`).
- Keep `BFE_ANDROID_KEEP_EMULATOR` unset unless debugging; tests start/stop the
  AVD headlessly. For physical devices keep the screen awake/unlocked.
- Android text loads system TrueType fonts
  (`/system/fonts/Roboto-Regular.ttf`, `RobotoStatic-Regular.ttf`,
  `DroidSans.ttf`, `NotoSans-Regular.ttf`). Do not rely on the 8x8 bitmap
  fallback for Android UI.
- **Use larger, phone-readable text.** Making text bigger is the common
  practice on Android: do not reuse desktop font sizes verbatim. Scale UI
  text, labels, HUD text and buttons for phone viewing distance and screen
  density, keep line lengths readable, and verify legibility inside the
  usable/safe rect on the device/emulator.
- **Do not port PC-exclusive controls to Android.** Keyboard keys/key
  prompts, hotkeys, desktop-only shortcuts (for example F1-F6, WASD, mouse
  capture/hover interactions) and PC-only menus are not Android controls.
  Replace them with touch-appropriate controls, visible on-screen buttons or
  gestures, and touch-friendly menus; keep any keyboard/mouse bindings only
  as optional desktop paths rather than Android requirements.
- **Mind the Android screen borders and cutouts — they can clip rendered
  content.** Status/navigation bars, rounded display corners and camera
  cutouts can overlap edge-to-edge content, and the unsafe area changes when
  rotating landscape/portrait. Keep UI, text, HUD elements and touch controls
  inside the usable/safe rect (use the usable-rect/fullscreen APIs) with
  comfortable margin rather than drawing flush to the screen edges; verify
  both landscape orientations on the device/emulator.
- Automated Android checks:
  - `test/android_smoke_test.sh [apk]` checks boot, render, tap/swipe touch
    logging, and screenshot pixels.
  - `test/android_touch_screen_test.sh [apk]` runs the visual touch-controls
    fixture (`test/fixtures/android-touch-controls-world`) and verifies idle,
    active and released control pixels for D-pad/A/B plus drag transitions.
- Android platform/runtime changes stay in C/platform code
  (`anima/src/native_runtime_host.c`, `renderer_2d.c`, `input_manager.c`,
  `cmake/BfeAndroid.cmake`, `android/`); game-world behavior and content stay
  in BEAL/world files. See `docs/ANDROID.md` for full prerequisites, variables
  and current limitations.

## World/project workflow

- **BFW = Blue Fountain World.** A BFW is one self-contained game/world
  project folder stored outside the BlueFountainEngine repository. A typical
  setup keeps many BFW project folders together under a shared worlds folder
  configured by `BFE_WORLDS_DIR`. Each BFW has its own `manifest.beal`, entry
  `main.beal`, project-local sources/assets/tests and save namespace.
- **New games are new external BFW/world projects, not changes to
  BlueFountainEngine.** When the user asks to create or start a new game or
  world, create a new BFW folder with its own `manifest.beal`, entry
  `main.beal`, and project-local files/assets/tests, and register/launch it
  via `BFE_WORLDS_DIR` or `--project DIR`. Do not put game-specific content
  into the engine repository's `anima/`, `beal/`, `examples/`, or other
  engine directories (existing experimental/demo projects live under
  `BEAL demos/`). If the game needs reusable
  behavior, add a genuinely world-agnostic module under `beal/` or
  `examples/lib/` and wire it from the BFW; never leak BFW-specific names,
  paths or assets into the engine.
- Worlds live in external folders configured by `BFE_WORLDS_DIR` (colon list
  on Linux/macOS, semicolon on Windows). Each world folder contains
  `manifest.beal`:

```lisp
(project
  (id "my-game")
  (title "My Game")
  (version "0.1.0")
  (entry "main.beal")
  (files ("lib.beal" "main.beal"))
  (save (schema 1)))
```

- `id` is a safe identifier (`A-Z`, `a-z`, `0-9`, `-`, `_`) used for saves.
- `files` lists project-relative source files in load order.
- Engine files keep engine-root-relative paths, e.g.
  `(load-file "examples/lib/text-ui.beal")`.
- Project-local data and assets resolve relative to the project folder:
  `(project-file "areas.beal")`, `(project-file "assets/hero.png")`.
- Launch a world with `./build/game --project /path/to/world` (a directory or
  `manifest.beal` path), or set `BFE_WORLDS_DIR` and use the launcher.
- Save game state through the native vessel API (`vessel-save`, `vessel-load`,
  `vessel-exists?`, `vessel-delete`, `vessel-path`, `vessel-list`) or the
  `examples/lib/save.beal` wrapper into `.besvsl` files. Never replace vessels
  with plaintext save files. `.besvsl` is a portable keylock against casual
  editing, not DRM.
- ARC console mode (`--cli`/`--arc`) runs a project's `(console-main)` with
  `(console-write ...)` / `(console-read-line ...)`.
- Standalone exports use
  `./build/game --build --project DIR --mode windowed|arc --output FILE`; the
  resulting Linux ELF embeds the BSF runtime image, engine bootstrap sources
  and project in an uncompressed inspectable bundle (`--bundle-list`,
  `--bundle-extract DIR`).
- Settings and keybindings are stored under the platform user-data directory
  (use `(user-data-path "name.beal")`); `BFE_USER_DIR` overrides it for tests.
  `BFE_SAVE_DIR` overrides the vessel save root.

## Borrowing features and dependencies

Research and reuse are encouraged; blind copy-paste is not. Before
implementing a substantial feature:

1. Search engine modules first (`beal/`, `examples/lib/`, `anima/`,
   `beal/runtime/`). If a module fits, reuse or extend it.
2. Treat external game/world content as private unless the user says
   otherwise. Never let one world's hardcoded names/paths become engine
   requirements.
3. Check license compatibility with the MIT engine. GPL, unknown-license or
   private/unlicensed assets are a hard stop requiring explicit user approval.
   Preserve upstream license/NOTICE files and record borrowed features in
   `THIRD_PARTY_NOTICES.md`, `ASSET_PROVENANCE.md` or README/docs.
4. Borrowed application features should remain `.beal` unless they are native
   platform code or an approved third-party library. Don't paste large native
   code or binary dumps into the engine without discussing tradeoffs and
   alternatives.
5. Dependencies use CMake: prefer pinned FetchContent tags/commits or an
   explicitly documented system package. Add tests for borrowed behavior and
   keep cross-platform presets working.

## Format conversion and porting guidance

Converters are an assisted migration tool, not a guarantee of lossless
translation. Data conversions should preserve a documented mapping and have
round-trip tests where the format allows it. Code conversions are best-effort:
inspect calls into engine/library/project-specific functions and ask the user
what ambiguous functions do rather than guessing.

### Godot and Unity assets to BEAL

- Treat the source Godot/Unity project as an external read-only input. Never
  edit it or commit its raw assets/private content into the engine repository;
  convert into the target BFW (or a genuinely world-agnostic helper under
  `beal/` or `examples/lib/`).
- Converted scenes, prefabs, levels, materials, animation and dialogue data
  belong in passive BEAL data files (`.beal`) as structured records, or in
  supported binary asset formats such as `.glb`, PNG and GLSL. Do not dump raw
  `.tscn`, `.tres`, `.godot`/`project.godot`, Unity YAML (`.unity`, `.prefab`,
  `.asset`, `.mat`), `.meta`/GUID dumps or packed text blobs into runtime BEAL.
  Resolve resource/GUID references explicitly and preserve source paths and
  format version metadata in the converted file.
- **Godot:** use the existing `.tscn` -> `bfe-tscn-v1` pipeline first:
  the pure BEAL `tools/tscn_to_beal.beal` + `examples/lib/tscn-convert.beal`
  is the primary converter (no Python required); `tools/tscn_to_beal.py` is
  an optional Python reference/offline CLI kept in parity by
  `test/tscn_convert_parity_test.py`. For CameraAnimation/.dialogue cutscene
  export, the pure BEAL `examples/lib/tscn-cutscene-export.beal` +
  `tools/tscn_cutscene_export.beal` is primary, with
  `tools/tscn_cutscene_export.py` kept only as optional Python
  reference/parity tooling (`test/tscn_cutscene_export_parity_test.py`).
  Also use `examples/lib/tscn.beal` and `examples/lib/tscn-viewer.beal`.
  Convert shaders to GLSL under `beal/runtime/shaders/` or project shader
  files, and export models/textures as `.glb`/PNG as appropriate. If a scene
  depends on Godot-only runtime behavior, ask the user how it should map to
  BEAL instead of guessing.
- **Unity:** Unity scene/prefab/material/animation files are YAML/data plus
  model/texture/shader assets. Parse and convert them with a documented
  converter under `tools/` (or BEAL) into structured BEAL records plus
  `.glb`/PNG/GLSL; map transforms, hierarchy, components, materials and
  references explicitly. Document unsupported components/scripts and ask the
  user about ambiguous behavior. Do not read Unity YAML directly at runtime in
  BEAL.
- Add tests/fixtures for each supported source construct and round-trip where
  possible; keep converter limitations in `README.md`, `BEAL_REFERENCE.md`
  and/or `docs/BEAL.md`.
- **Ask before running Unity or Godot tooling.** Do not launch the Unity or
  Godot editor, headless CLI, build/import/export pipeline, package manager,
  or any script/executable from a Unity/Godot project without explicit user
  permission for that run. Explain the command and why it is needed, then wait
  for approval. Reading and converting source asset files directly with the
  repository's converters does not require running those engines; if a
  conversion needs Godot/Unity itself (import cache, binary export, script
  evaluation, etc.), ask first. Never modify an external Godot/Unity project
  unless the user explicitly asks and permits it.

### Source scripts and web files to BEAL

- **Do not embed source-language interpreters or raw scripts in runtime code.**
  `.gd`, `.cs`, `.py`, `.html`, `.js` (and similar source files) are migration
  inputs, not runtime formats. Do not copy them into BEAL as opaque text blobs
  or try to execute them with an embedded interpreter/browser. Translate their
  behavior into idiomatic BEAL modules using entities/state, `update`/`render`
  callbacks and engine event handlers; keep converter/source metadata out of
  live behavior (document source paths/versions in tooling docs/tests).
- **`.gd` (GDScript) and `.cs` (Unity C#):** map scripts and MonoBehaviour/
  Node classes to BEAL module functions, persistent state/entities and event
  handlers. Translate signals/messages, timers, input, movement, animation and
  UI logic into BEAL equivalents; map Godot/Unity engine APIs to BFE/BEAL
  bindings where they exist. Do not guess at framework semantics (physics,
  lifecycle, script execution order, serialization, coroutines/async); list
  unsupported APIs and ask the user how ambiguous behavior should map.
- **`.py` (Python):** for game/runtime behavior or file-based tools/
  converters, port the logic to BEAL (see rule 9). Do not shell out to Python
  from BEAL or embed Python for runtime behavior. Python remains permitted for
  tests, parity/reference oracles and justified build/CI plumbing; if a Python
  script is only a migration reference, keep it optional and add BEAL parity
  tests where practical.
- **`.html` / `.js` (and `.ts`/web frontends):** convert data/state and
  UI/interaction behavior into BEAL UI models (see `beal/runtime/ui.beal`,
  `examples/lib/text-ui.beal`) and game logic; do not embed a browser, DOM or
  JavaScript engine, and do not treat HTML/JS as runtime assets. Web-only APIs
  and styling that have no BFE equivalent should be documented as unsupported
  and discussed with the user before inventing a replacement.
- **General rules:** convert structured data to passive BEAL records (and
  assets to supported `.glb`/PNG/GLSL formats), not concatenated source text;
  preserve a documented mapping; add tests/fixtures for each supported source
  construct; and ask the user when framework-specific calls or behavior are
  ambiguous. Never modify the external source project unless explicitly asked
  and permitted.

## Public repository hygiene

- Do not commit `HANDOFF.md`, `OPENCODE_HANDOFF.md`, `DEV_DIARY.md`, private
  design notes, personal asset dumps, local worlds, generated saves or logs.
  They are local/ignored.
- Audit for private project names, personal paths and hardcoded world names
  before committing.
- Keep API changes synchronized with `README.md`, `BEAL_REFERENCE.md`,
  `docs/BEAL.md` and this file.
- Keep `LICENSE`, `THIRD_PARTY_NOTICES.md` and `ASSET_PROVENANCE.md` current.
