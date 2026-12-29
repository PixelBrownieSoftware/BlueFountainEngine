# BlueFountainEngine

BlueFountainEngine (BFE) is an independent, real-time engine focused
on real-time loops, graphics, audio, and eventual 3D support. It is a sibling
project to RedFountainEngine (RFE), not a fork: the engines are independent and
may borrow selected code, patterns, or documentation with provenance noted.

BEAL (Blue Energy Auxiliary LISP) is BlueFountainEngine's Lisp scripting
language — REAL's Lisp core tailored for BFE. Project scripts/data files use
the `.beal` extension. The default native runtime embeds the Blue Stone Forge
RVM compiler/VM and evaluates the BEAL bootstrap in-process. The C layer owns
only platform/engine services and exposes them through typed host ops; it
contains no BEAL evaluator, value heap or interpreter. BEAL extends itself
through Lisp macros in `beal/core.beal` and `beal/prelude.beal`.

## Current state

- Local git repository on `main`; standalone build and headless tests pass in
  both stub (no SDL3) and SDL3/SDL3_ttf configurations.
- RFE-only material (old C editor, retired tests, duplicate phase/status docs,
  and bundled fonts) has been pruned. `beal/runtime/inverse_parser.beal` is
  kept as a library (used by the character editor and available for debug).
- Branding, paths, bootstrap name (`blue_fountain_pull.beal`), and
  `BFE_HAVE_SDL3` / `BFE_HAVE_TTF` build macros have been separated from RFE.
- **Native BEAL runtime (default):** `build/game` runs the in-process
  `bluestone-runtime-native` image on Linux x86-64 (ELF64) and Windows x86-64
  (PE32+). Headless launches compile
  the project with the embedded Blue Stone Forge compiler to RVM bytecode and
  execute it with the compiled RVM VM; interactive launches use the embedded
  BEAL runtime evaluator for live reload. The bootstrap, project loading, host
  bindings, vessel saves, and headless update loop are all owned by `.beal`
  runtime files under `beal/runtime/` plus `compiler/bluestoneforge/`.
- **Programmable GLSL shaders:** `renderer3d-load-shader`,
  `renderer3d-set-shader-uniform`, `renderer3d-reload-shaders` and
  `renderer3d-shader-loaded?` load/compile `.vert`/`.frag` GLSL ES 3.00 assets
  at runtime using the standard attribute/uniform contract, reflect custom
  uniforms, preserve values across live reload, log compile errors, and keep a
  CPU/headless metadata fallback. Reference templates live in
  `examples/shaders/`; details are in `docs/RENDERER_3D.md`.
- **Arbiter Reden Command (ARC / `--cli` / `--arc`):** terminal mode that loads
  a project/file normally and calls its top-level `(console-main)` once, with
  `(console-write text)` and `(console-read-line [prompt])` host primitives.
  Engine diagnostics go to stderr so stdout belongs to the project.
- **Standalone project exports:** `./build/game --build --project DIR --mode
  windowed|arc --output FILE` embeds the current host, Blue Stone Forge
  runtime image, engine bootstrap sources and project folder into one
  executable (Linux ELF64 or Windows PE32+). The bundle is uncompressed and inspectable (`--bundle-list`,
  `--bundle-extract DIR`); it unpacks to a cache folder at launch (override
  with `BFE_BUNDLE_DIR`) so BEAL sources and assets stay editable/readable.
- **Real-time loop:** interactive runs poll input and render every frame,
  accumulate wall-clock time into fixed simulation steps (60 Hz default,
  configurable via `engine-config` `window` `frame-cap` and
  `engine-set-tick-rate`), and call project `update(dt)` in seconds plus
  `render` every frame. `--headless` uses the same simulation step and passes
  the same `dt` to `update(dt)`.
- **Input events:** SDL events are queued and dispatched to optional project
  callbacks (`on-key-pressed`, `on-mouse-move`, `on-mouse-button-pressed`,
  `on-touch-down`, `on-touch-move`, `on-touch-up`, `on-touch-cancel`,
  `on-text-input`, etc.; see `examples/lib/events.beal`). Text input, key
  repeat, mouse wheel, window resize, basic multi-touch (up to 8 finger
  slots), and gamepad events are supported.
- **Character editor + platformer placeholder:** the BEAL character/sprite-kit
  editor restored from RFE lives in `BEAL demos/character-editor/main.beal`. It reads and
  writes `character-look-v3`, legacy `v2`, and linked `character-model-v1`
  files (`BEAL demos/character-look.beal` is the default look). The renderer now supports
  palette-swapped texture loading, texture-region drawing/flips, image pixel
  and size queries, and cursors. `BEAL demos/game/platformer_demo.beal` loads
  `BEAL demos/character-look.beal` through `examples/lib/character-look.beal`, loads
  `BEAL demos/levels/demo.beal`, follows the player with `examples/lib/camera2d.beal`,
  and **live-reloads the look** (and level) whenever the files change on disk.
- **BEAL + level editor:** `BEAL demos/level-editor/main.beal` is the first BEAL app —
  a real-time level editor for the platformer format (`bfe-level-v1`) with
  pan/zoom camera, platform/goal/spawn tools, drag/move/erase, and save/load.
  BEAL is the Lisp layer on the embedded native runtime (self-hosted macros/prelude); see
  `docs/BEAL.md`. A shared `examples/lib/level-file.beal`
  defines the level format and `examples/lib/camera2d.beal` defines the camera.
- **3D renderer (`renderer3d`):** glTF 2.0 `.glb` loading (node hierarchy,
  skins, skeletal animations, normals/UVs, embedded textures, `unlit` /
  `doubleSided` materials, bounds) plus BEAL-built `cube`/`plane`/`pyramid`/
  `sphere` primitive meshes. A real OpenGL ES 3 GPU backend (via SDL3's `opengles2`
  context) renders to an FBO with depth testing, GPU skinning, compiled
  shaders, and state save/restore + blit into the SDL_Renderer frame; a CPU
  fallback exists when GLES3 is unavailable. `examples/lib/camera3d.beal` is
  an orbit camera helper and `BEAL demos/game/renderer3d_demo.beal` renders
  built-in primitives with the ported `hit_fx` invert flash shader. External
  world projects can add their own `.glb` model/character showcases; mouse drag
  orbits and the wheel zooms. `renderer3d-set-viewport` can render into a
  sub-rectangle so multiple views/UI panels can share the window. Design,
  shader review, and limitations are in `docs/RENDERER_3D.md`.
- **Stackable buildings (BEAL):** `examples/lib/buildings3d.beal` implements
  a storefront/base mesh plus repeated upper-floor mesh stacker in BEAL, with
  9 presets for shop, residential, tall and ruined variants. Projects point the
  stacker at their own extracted `.glb` pieces with
  `building3d-set-asset-dir`; missing models fall back to primitive blocks.
- **Hammer-style 3D level editor (BEAL):** `BEAL demos/level-editor3d/main.beal` is a
  Source Hammer-inspired 3D map editor: menu bar/dropdowns, toolbar, left tool
  strip, four viewports (top/front/side orthographic wireframes + live 3D
  camera), right-side "New Objects" palette and "Object Properties" panels,
  and a status bar. It places blocks and stackable buildings, picks/selects
  with 3D rays, drags/nudges/rotates/deletes objects, toggles unlit/lit
  shading (`U`, default unlit), and shows/hides individual viewports
  (Toolbar / View menu; remaining views reflow), and edits
  `BEAL demos/levels/demo3d.beal` (`bfe-level3d-v1`). `File -> Open Map...`, the toolbar
  Open button, or `O` opens an in-editor location browser with an editable
  path field, directory navigation and `.beal` map selection so any map file
  location can be opened directly, including `bfe-tscn-v1` converted scenes
  (edits update the 3D preview live and save back to the scene transforms). Libraries: `examples/lib/math3d.beal`,
  `examples/lib/level3d-file.beal`, `examples/lib/editable-field.beal`, plus
  extended `examples/lib/camera3d.beal` projection/ray helpers. Renderer3D
  exposes batch draw calls (`renderer3d-draw-primitive-batch`,
  `renderer3d-draw-model-batch`, GPU-instanced model batches and their
  `-offset` translated variants) plus dirty-tracked static batch caches,
  shader-offset cache draws (`renderer3d-draw-batch-cache-offset`) and native
  draw plans (`renderer3d-create-draw-plan`/`renderer3d-draw-plan`/
  `renderer3d-free-draw-plan`) with chunked, conservative GPU occlusion
  culling, independent shadow culling and F6/profiler visibility diagnostics
  for cached static and animated scenes without per-frame BEAL argument/GC
  churn.
- **Phantom-Camera-style virtual cameras (BEAL):**
  `examples/lib/phantom-camera.beal` provides 3D virtual cameras with
  priorities, follow targets + offsets, damping, limits, shake, and eased
  transitions between active cameras (`phantom-manager-*`,
  `phantom-camera-*`, `phantom-state-begin`). `BEAL demos/game/phantom_camera_demo.beal`
  demonstrates a damped follow camera limited to a region, a wide priority
  camera with transition blending, and shake.
- **Speech bubbles (BEAL):** `examples/lib/speech-bubble.beal` draws the
  reference-style light grey chamfered box with dark outline, pointed tail
  (top/bottom/left/right, ratio and skew), dark text, wrapped lines and
  typewriter `reveal`. `BEAL demos/game/speech_bubble_demo.beal` showcases the
  style; cutscene playback uses the same library.
- **Cutscene timeline editor (BEAL):** `BEAL demos/cutscene-editor/main.beal` edits
  `BEAL demos/cutscenes/demo.beal` (`bfe-cutscene-v1`): 3D preview, Inspector with
  directly editable numeric/speech fields, camera move mode (`C`: WASD/RF
  move, drag rotate, `V` orbit/look rotation mode, wheel zoom), and a
  timeline with Camera / Speech / per-actor
  lanes (scrollable with a New Layer chooser and timeline zoom via
  `Ctrl`+wheel, `Z`/`X`, `0` to fit, `Shift`+wheel to pan), playhead scrubbing,
  event dragging, clip-edge trimming/extending (drag the left or right edge of
  a camera/speech clip like a video editor), clip copy/paste/delete and New Clip
  chooser, playback/loop controls,
  structured speech word-sockets
  (text, wait, shaky text), camera shot tweening/path preview, freecam mode
  independent of shot/actor data, actor position/rotation gizmos with
  projected-yaw pointer and key paths, an animation dropdown, a character
  model add/change picker with 3D model preview, and save/load. Camera shots use
  Phantom-Camera-style transitions/follow, actors interpolate actor-track
  keys, and active speech events render as speech bubbles. A World file
  browser loads `bfe-level3d-v1` maps or `bfe-tscn-v1` converted scenes
  (including actor instances, project-local `project_objects.beal` resolvers,
  and `scene_editor.beal` viewer config) into the 3D preview.
  `BEAL demos/game/cutscene_demo.beal` plays the same cutscene data at runtime.
  Libraries: `examples/lib/cutscene.beal` (format/evaluation/drawing) and
  `examples/lib/cutscene-playback.beal` (player tied to Phantom Camera).
- **Object pool library (BEAL):** `examples/lib/object-pool.beal` provides a
  lightweight reusable entity pool with preallocation, intrusive free/active
  lists (O(active) iteration), batched growth for large pools,
  `"grow"`/`"reject"` policies, optional max capacity, generation-handle stale
  release protection, reset/release hooks, clear/iteration helpers and stats.
  `BEAL demos/game/object_pool_demo.beal` shows a pooled bullet fountain.
- **Spatial indexing libraries (BEAL):** `examples/lib/spatial-grid.beal`
  provides a zero-allocation-per-move uniform spatial grid/spatial hash for
  dynamic 2D points/circles (`spatial-grid-insert/update/remove`, rect/circle/
  point/neighbor queries and callback variants), and `examples/lib/quadtree.beal`
  provides a 2D AABB quadtree for static or uneven worlds
  (`quadtree-insert/update/remove`, rect queries/callbacks).
  `examples/lib/camera2d.beal` adds `camera2d-visible-rect` for viewport
  queries/culling. For 3D gameplay, `examples/lib/collision3d.beal`,
  `examples/lib/spatial-grid3d.beal`, `examples/lib/octree3d.beal`,
  `examples/lib/character-controller3d.beal`, `examples/lib/raycast3d.beal`
  and `examples/lib/trigger3d.beal` provide reusable collision primitives,
  dynamic/static spatial queries, a kinematic character controller, ray/LOS
  queries and trigger volumes.
- **Bullet-hell runtime (BEAL):** `examples/lib/bullet-hell.beal` provides
  data-driven attack patterns (`wait`, `move`, `face`, `face-target`, `shoot`,
  `ring`, `spiral`, `scatter`, `box`, `repeat`, whole-pattern loops), pooled
  enemy/player bullets, arena/lifetime/falling-bullet updates, graze and hit
  callbacks, cancel/stop runners, and flat batch draw records for boss fights.
- **Multi-source bindings + controller support (BEAL/C):** `input-actions.beal`
  and `examples/config/keybindings.beal` bind keyboard, mouse, gamepad buttons
  and analog stick/trigger axes to one action with pressed/held/released/value
  queries, conflict detection, labels and save/load/reset. C input exposes raw
  button/axis state plus previous axes; BEAL applies `engine.beal` deadzones,
  axis edge thresholds and trigger normalization.
- **Options menu (BEAL + platform C):** `examples/lib/options-menu.beal` is a
  reusable Video/Audio/Controls menu (F2 globally, `options_demo.beal`), with
  persisted settings, window modes/resolution/vsync, master/music/SFX volume,
  keyboard/mouse/controller binding capture, and live apply. Renderer/audio C
  APIs now cover window modes, usable display bounds, centering, vsync, stream
  volume/looping, per-handle channel assignment and SFX/music/master gains.
- **External worlds + project manifests (C + BEAL):** folders with
  `manifest.beal` (id/title/version/entry/files/save schema) are discovered
  through the launcher worlds folder setting (`worlds.beal` under user data),
  `BFE_WORLDS_DIR`, or `--project DIR|manifest.beal`; `(project-file
  "relative/path")` resolves project-local data and `(project-id)` identifies
  the active world. Manifest/files reload atomically and path traversal is
  rejected. The blue launcher world workbench exposes worlds, `tests/*.beal`
  test runner (`engine-run-project-test`), passive-data discovery and the
  structural data editor, with F3 folder browsing and F4 examples; legacy
  single-file `.beal` projects still work.
- **Godot `.tscn` conversion (pure BEAL, optional Python reference):**
  `examples/lib/tscn-convert.beal` and `tools/tscn_to_beal.beal` parse Godot
  text scenes into a single passive BEAL data expression (`bfe-tscn-v1`)
  preserving gd_scene/ext_resource/sub_resource/node/connection/editable
  sections and Godot variant values (transforms, vectors, typed/packed arrays,
  dictionaries, NodePath and resource references). Run conversion with the
  engine binary, no Python dependency;
  `examples/lib/tscn.beal` validates, reads/writes and queries converted
  scenes; `tools/tscn_to_beal.py` remains an optional Python reference/offline
  CLI and is parity-tested against the BEAL converter;
  `examples/lib/tscn-viewer.beal` renders converted scenes in a batched
  orbit-camera 3D viewer, resolves referenced `.glb`/`.tscn` objects and
  textures, draws CSG boxes and extruded CSG polygons via runtime textures and
  procedural meshes, uses nearest-filtered meter-scale/triplanar textures,
  implements the scene's `WorldEnvironment` procedural sky/ambient,
  directional shadow mapping, a lighting toggle (`L`), and supports
  project-local scripted object resolvers. `--project DIR` / `BFE_TSCN_PROJECT=DIR` turns a
  `.tscn` into a complete runnable BFE world project (`manifest.beal`,
  `main.beal`, `scenes/<name>.beal`, `tests/smoke.beal`) with optional
  `--res-root` / `BFE_TSCN_RES_ROOT` and project-local
  `project_objects.beal` resolver.
  `examples/lib/tscn-cutscene-export.beal` with CLI entry
  `tools/tscn_cutscene_export.beal` exports a scene's `CameraAnimation`
  AnimationPlayer clips and `.dialogue` cutscene beats to a `bfe-cutscene-v1`
  timeline (keyframe/eased camera shots including PhantomCamera follow/look-at
  poses, actor-track keys, speech events with wait/shake sockets, and the
  dialogue's move/walk/turn/FOV actions); world projects can store generated
  area timelines in `cutscenes/*.beal`. `tools/tscn_cutscene_export.py` remains
  an optional Python reference/parity tool.
  `test/fixtures/tscn/sample.tscn` covers the format.
- **Encrypted `.besvsl` vessel saves (C + BEAL):** Monocypher
  XChaCha20-Poly1305 + BLAKE2b save containers with project-id/schema binding,
  authenticated headers, atomic owner-only writes, platform user-data storage
  and `BFE_SAVE_DIR` override; bindings (`vessel-save`/`load`/`exists?`/
  `delete`/`path`/`list`) plus `examples/lib/save.beal`. Settings and
  bindings persist under `(user-data-path ...)` / `BFE_USER_DIR`.
- **Blue Stone Forge BEAL compiler (BEAL-in-BEAL):** `compiler/bluestoneforge/`
  is a self-hosted BEAL compiler adapted from the sibling RedFountainEngine
  Red Stone Forge pipeline. It compiles `.beal` sources and `manifest.beal`
  projects to assembly, native Linux ELF64 / Windows PE32+ executables, or
  Blue Stone Forge payload envelopes (`.bfep`) with the matching platform
  host. A native `bluestone` driver is bootstrapped by compiling it through a
  REAL stage-0 compiler, then having the resulting BEAL compiler compile
  itself twice to a byte-identical fixed point.
- **Public release foundations:** MIT `LICENSE`, `AGENTS.md`/`CLAUDE.md`,
  `THIRD_PARTY_NOTICES.md` (stb_image, stb_vorbis, dr_mp3, Monocypher),
  `ASSET_PROVENANCE.md`, CMake presets with pinned SDL3/SDL3_ttf
  FetchContent, CTest coverage, and `BEAL_REFERENCE.md`.

## Layout

```
anima/             C backend: main loop, I/O, input/events, renderer, sound, platform modules, project/vessel/user-data
compiler/          Blue Stone Forge BEAL compiler sources (`bluestoneforge/*.beal`)
beal/              BEAL core macros/prelude and native runtime bootstrap/host loop (`beal/runtime/`)
examples/          BEAL bootstrapper, blue world-workbench launcher, config, shaders, UI/text/camera/options/pool helpers
examples/lib/      Reusable BEAL libraries (text UI, world workbench, data editor, source spans, cameras, save, etc.)
examples/assets/   Assets used by UI helpers and reference test models (.glb)
BEAL demos/        Experimental/demo BEAL projects, editors and shared demo data
BEAL demos/game/   Runnable BEAL game/UI/3D/input demos
BEAL demos/character-editor/  Restored BEAL character/sprite-kit editor and sprite assets
BEAL demos/level-editor/      First BEAL app: bfe-level-v1 level editor (main.beal)
BEAL demos/level-editor3d/    Hammer-style BEAL 3D level editor (main.beal)
BEAL demos/cutscene-editor/   BEAL cutscene timeline editor (main.beal)
BEAL demos/cutscenes/         Cutscene data (demo.beal, bfe-cutscene-v1)
BEAL demos/levels/            Platformer level files (demo.beal) and 3D map (demo3d.beal)
BEAL demos/character-look.beal Default character look data
android/           Android SDLActivity/Java/manifest templates and bootstrap shim
cmake/             CMake helpers (platform-host metadata, Android APK packaging)
third_party/       Vendored third-party libraries (Monocypher)
docs/              SOUND.md, RENDERER.md, RENDERER_3D.md, BEAL.md, PLATFORM_MODULES.md, WINDOWS.md, ANDROID.md
tools/             Non-runtime helpers: bootstrap/seed verification, GLB extraction, TSCN -> BEAL conversion
seed/              Checked-in checksummed Red Stone Forge / stage-0 Blue Stone Forge bootstrap seed
test/              C unit tests, headless integration tests, fixtures and audio test assets
build.sh           Convenience local build wrapper
CMakeLists.txt     Canonical CMake build
CMakePresets.json  Linux/macOS/Windows/headless presets
LICENSE            MIT license for engine source
AGENTS.md          Contributor/agent/public-release rules
ASSET_PROVENANCE.md Asset licensing audit/provenance
THIRD_PARTY_NOTICES.md Third-party licenses
BEAL_REFERENCE.md  BEAL language, bindings, world/manifest and save reference
blue_fountain_pull.beal  Engine bootstrapper
```

## Blue Stone Forge (BEAL compiler)

Blue Stone Forge (`bluestoneforge`, prefix `bsfrg`) is the BEAL-in-BEAL
compiler. Its source lives in `compiler/bluestoneforge/*.beal`; the canonical
entry point is `compiler/bluestoneforge/bluestone.beal`. On Linux x86-64 CMake
bootstraps it through a REAL stage-0 compiler (`redstone`) and a double BEAL
self-host fixed point into a freestanding native executable:

```sh
cmake --build --preset linux-headless-release --target bluestone --parallel
```

By default CMake uses the checked-in `seed/redstone` and
`seed/bluestone-stage0` (verified against `seed/SHA256SUMS` and
`seed/source.sha256`); `BFE_STAGE0_REDSTONE` overrides the stage-0 compiler
for local development. The helper `tools/bootstrap_beal_compiler.sh` uses the
verified stage-0 seed when the compiler sources match, runs stage-0 -> stage-1
-> stage-2, and verifies that stage-1/stage-2 assembly and ELF are identical.
The output is `build/linux-headless-release/bin/bluestone`. It has no C/libc
runtime dependency beyond Linux syscalls. On Linux x86-64 CMake also builds
the matching headless grey-box host at
`build/linux-headless-release/bin/platform-host` with metadata at
`build/linux-headless-release/platform-host.meta.beal` (`--host-info` reports
`id=blue-fountain-platform-host`, ABI and capabilities):

```sh
# Pipeline summary: prints OK, IR form count, heap-used and symbol-count.
./build/linux-headless-release/bin/bluestone program.beal

# Emit Intel-syntax x86-64 assembly text.
./build/linux-headless-release/bin/bluestone --asm program.beal program.s

# Compile + assemble + write a Linux x86-64 ELF64 executable.
./build/linux-headless-release/bin/bluestone --elf program.beal program

# Select a target explicitly (unknown/planned targets fail with TARGETERR;
# x86_64-linux, aarch64-linux and riscv64-linux are ready native backends).
./build/linux-headless-release/bin/bluestone --elf --target x86_64-linux program.beal program
./build/linux-headless-release/bin/bluestone --elf --target aarch64-linux program.beal program-a64
./build/linux-headless-release/bin/bluestone --elf --target riscv64-linux program.beal program-rv
./build/linux-headless-release/bin/bluestone --elf --target x86_64-windows-win64 program.beal program.exe

# Compile a manifest project (manifest.beal, project-file root resolution and
# top-level load-file / require forms, including project-file guards, are
# handled at compile time).
./build/linux-headless-release/bin/bluestone --elf --project /path/to/world world-bin
./build/linux-headless-release/bin/bluestone --asm --project /path/to/world world.s
./build/linux-headless-release/bin/bluestone --project /path/to/world

# Assemble existing assembly text into an ELF64 executable.
./build/linux-headless-release/bin/bluestone --assemble program.s program

# Compile into a runnable bundle: the payload is wrapped as BFEP and the
# matching prebuilt platform host is copied beside it as platform-host.
./build/linux-headless-release/bin/bluestone --elf --backend headless \
    program.beal bundle-headless/
./build/linux-headless-release/bin/bluestone --elf --backend win32 \
    --target x86_64-windows-win64 --host /path/to/platform-host.exe \
    program.beal bundle-win64/

# Wrap a payload in the versioned BFEP envelope, inspect it, or hash a file.
./build/linux-headless-release/bin/bluestone --wrap-payload x86_64-linux program program.bfep
./build/linux-headless-release/bin/bluestone --inspect-payload program.bfep
./build/linux-headless-release/bin/bluestone --sha256 program

# Package a payload envelope with its matching platform host and manifest.beal.
./build/linux-headless-release/bin/bluestone --package x86_64-linux \
    build/linux-headless-release/bin/platform-host 0.1.0 program bundle/
```

Single-file and project compilations automatically load the shared BEAL
bootstrap (`beal/core.beal`, `beal/prelude.beal`) from the engine root when
present, so macros such as `when`, `case`, `dotimes`, `let-destructure` and
prelude helpers (`foldl`, `cadr`, ...) compile into standalone programs.
RXC has no default cap on top-level global/value bindings; embedders can pass
an explicit numeric limit to `rxc-set-max-globals` (`nil` clears it), and
exceeding a configured limit reports the current count, the offending binding
and its source file/location.
Payload envelopes are integrity-checked
(`BFEP` header with format version, host ABI range, target triple, capability
bits, SHA-256 checksums), not signed; `--inspect-payload` reports them and
tampering fails cleanly in the host. The headless host executes freestanding
compiler-generated payloads and handles process exit codes; engine
renderer/audio/input host services are not yet part of this host.

Blue Stone Forge inherits the Red Stone Forge native runtime policy: fixnums
and IEEE-754 floats, closures, tail calls, pairs/lists/strings/UTF-8, file I/O
and `write-data`/`read-data-file`, conditions (`catch-result`/`throw`),
compile-time procedural and `syntax-rules` macros, and explicit mark-sweep GC
safepoints (`gc-collect`, `heap-live`, ...). The native GC mark worklist
traverses list cars before deferred cdrs, skips leaf objects (strings, symbols,
floats) on the worklist, and reserves an 8 MiB worklist so large projects/lists
do not grow mark-stack depth with list length. The headless compiled launch
catches RXC/RVASM/read errors and falls back to the interpreter path. Standalone
freestanding BSF
payloads do not include engine renderer/audio/input bindings; engine projects
run through the embedded `bluestone-runtime-native` image using `./build/game`
or a standalone `--build` export, which bridges those host services.

Tests:

```sh
cmake --build --preset linux-headless-release --target bluestone-test --parallel
cmake --build --preset linux-headless-release --target bluestone-parity --parallel
# Or enable compiler CTest entries at configure time:
cmake --preset linux-headless-release -DBFE_BUILD_BLUESTONE=ON
cmake --build --preset linux-headless-release --parallel
ctest --test-dir build/linux-headless-release -R 'BlueStone' --output-on-failure
```

## Performance logging

To profile a desktop or headless session, set `BFE_PROFILE_LOG` before starting
the engine or choosing a project:

```sh
BFE_PROFILE_LOG=performance.log ./build/game
BFE_PROFILE_LOG=performance.log ./build/game --headless --ticks 300 "BEAL demos/cutscene-editor/main.beal"
```

The engine appends to the log; each session starts with a `phase=session`
marker. Unset the variable to disable logging. Close the game normally (Escape
or `request-quit`) to write the final `phase=shutdown` sample. Samples include:

- input event counts (mouse/keyboard/other and cumulative input overflows),
  update and render counts and timings, calls >= 16 ms / >= 50 ms,
  `render_beal_ms` (time in the BEAL `render` + `engine-command-render`
  hooks), and `input_to_present_ms`
- BSF runtime heap/GC metrics (`heap_used`, `heap_live`, `heap_allocated` bytes,
  `gc_collections`, `gc_collections_interval`, `symbols`), real host-loop GC
  timing/counts (`real_gc_*`), and allocations and frees during updates/renders.
  Per-type live-object census fields are not available from the native runtime,
  so the log reports `live_census=unavailable` and heap bytes rather than fake
  object counts
- Forced GC after every update is an explicit diagnostic opt-in:
  `BFE_PROFILE_FORCE_GC=1`. It is off by default so profile runs do not distort
  frame cadence; when enabled, `force_gc=1`, `update_gc_ms`, and `forced_gc_*`
  fields report the added pauses separately from real GC
- `phase=project` markers for project loads/reloads (anonymous `project=N`,
  load time, live counts before/after)
- `phase=profiler` overhead records for sample and project-marker collection

Profiler policy, counters, formatting and log records live in BEAL
(`beal/runtime/profile.beal`). C only provides the monotonic clock probe, BSF
heap/GC probes, a wall-clock/pid session id and the secure append sink for the
log and private project map.

Project paths are written only to a private `performance.log.projects.log`
map (mode `0600`, owned by the user), never to the main performance log.
`test/performance_log_test.sh` covers the log format, privacy, invalid paths,
project switches and interactive dummy-driver sessions.

## Visual profiler

For an in-game overlay, toggle the visual profiler with **F6** (or the gamepad
right-stick click, action `"visual-profiler"`). It can also start enabled with
`BFE_VISUAL_PROFILER=1` (`0`/`false`/`off` force it off), or with
`(rendering (api "opengl") (debug-overlay #t))` in
`examples/config/engine.beal` (the default is `#f`). BEAL projects can call
`visual-profiler-toggle`, `visual-profiler-set-enabled` and
`visual-profiler-enabled?` directly.

The overlay samples a rolling 30-frame window and shows FPS, average/maximum
frame time, missed-frame counts at the 16.7 ms and 50 ms thresholds, work vs
idle time, GC average/max time and collection count, heap live/used, update and
render allocations per frame, and a `TOP LOAD` callout. Per-stage bars break
down update, project render, engine UI/overlay render, render modules, frame
end/present, the profiler overlay itself, input/poll and GC. Work is update +
render + input + GC; wait/pacing sleeps are reported as idle.

The overlay, formatting, windowing and policy live in
`beal/runtime/visual_profiler.beal` and need no dedicated C code. When
disabled, the host loop only checks the enabled flag and does not sample
clocks/heap or draw anything. On Android an intent string extra `bfe_visual_profiler` (for example
`1` or `0`) is forwarded to `BFE_VISUAL_PROFILER`; see `docs/ANDROID.md`.
`test/beal_visual_profiler.beal` covers rolling timings, top-load selection,
overlay output, disabled no-op behavior and missed-frame thresholds.

Hot-path 2D work also has fixed-arity bindings (`renderer-draw-rect-filled`,
`renderer-draw-rect-outline`, `renderer-draw-line-fixed`,
`renderer-draw-texture-fixed`, `renderer-draw-texture-region-fixed`,
`measure-text-fixed`), the `renderer-draw-triangle` primitive and a one-call
`renderer-draw-text-outlined` primitive.
The C renderer automatically queues immediate-mode `renderer-draw-*` quads
(rects, lines, textures, text) and flushes consecutive same-texture runs
through `SDL_RenderGeometry`, preserving draw order without game-side
batching; the explicit `renderer-batch-begin/rect/line/text/texture/texture-region/flush`
command queue (`renderer-draw-batch`) remains compatible. TrueType text uses
per-font ASCII glyph atlases (including a combined outline+fill atlas) with
cached advances/kerning, while `renderer-load-texture` and
`renderer-load-palette-texture` deduplicate loaded images by path, file stat
and palette with refcounted handles so repeated loads share one GPU texture.
`examples/lib/bullet-hell.beal` avoids wrapper calls in its bullet update
loop. `BFE_PROFILE_LOG` forced-GC diagnostics are opt-in via
`BFE_PROFILE_FORCE_GC=1`.

## Building

CMake 3.21+ is the canonical build pipeline. SDL3 3.2+ and SDL3_ttf 3.2+ are
resolved from the local system when present, otherwise fetched at pinned
versions with CMake FetchContent. Set `BFE_WITH_SDL=OFF` (or use the
`linux-headless` preset) to build without SDL; renderer and audio backends
compile as stubs and the engine still runs headless.

```sh
cmake --preset linux-debug
cmake --build --preset linux-debug --parallel
ctest --test-dir build/linux-debug --output-on-failure
./build/linux-debug/game
```

Other presets: `linux-release`, `linux-headless`, `linux-headless-release`,
`macos-debug`, `macos-release`, `windows-msvc`. Set `-DBFE_BUILD_BLUESTONE=ON`
to include the native Blue Stone Forge compiler in the build/test graph
(`--target bluestone` works without enabling the option).

Windows x86-64 (MSVC; SDL3/SDL3_ttf are fetched with CMake FetchContent when
not installed):

```powershell
cmake --preset windows-msvc
cmake --build --preset windows-msvc --config Release
.\build\windows-msvc\Release\game.exe --headless --ticks 1 test\beal_tscn_convert.beal
```

The Windows build stages the prebuilt PE runtime image from
`seed/bluestone-runtime-native-win64.exe` to
`build/windows-msvc/bin/bluestone-runtime-native.exe`; override it with
`-DBFE_WINDOWS_RUNTIME_IMAGE=<path>` or build a fresh one on Linux x86-64 with
`cmake --build --preset linux-headless-release --target bluestone-runtime-native-win64`.
The Windows host loader maps the PE runtime image with base relocations, calls
it with the Win64 host ABI, and supports the same `--headless`, `--cli`,
`--project`, vessel-save, and `--build` bundle-export modes. See
`docs/WINDOWS.md` for Windows-specific notes and current limitations.

Android smoke APK for x86_64 emulators and arm64-v8a devices (requires an
Android SDK with build-tools, a JDK, and Android NDK r28+; no Gradle project
needed):

```sh
cmake --build --preset linux-headless-release --target bluestone-runtime-native --parallel
cmake -S . -B build/android-x86_64 -G "Unix Makefiles" \
  -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=x86_64 -DANDROID_PLATFORM=android-24 -DANDROID_STL=c++_static \
  -DBFE_WITH_SDL=ON
cmake --build build/android-x86_64 --target bfe-android-apk --parallel
sh test/android_smoke_test.sh build/android-x86_64/android/bfe-android-smoke.apk

# arm64-v8a physical device or emulator
cmake -S . -B build/android-arm64-v8a -G "Unix Makefiles" \
  -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-24 -DANDROID_STL=c++_static \
  -DBFE_WITH_SDL=ON
cmake --build build/android-arm64-v8a --target bfe-android-apk --parallel
BFE_ANDROID_SERIAL=<adb-serial> sh test/android_smoke_test.sh \
  build/android-arm64-v8a/android/bfe-android-smoke.apk
```

The Android target bundles SDL3, a matching x86_64 or AArch64 (`--target
aarch64-linux`) native BEAL runtime image, engine BEAL libraries, and
`test/fixtures/android-smoke-world` into an SDLActivity APK. The APK build
validates any supplied `BFE_ANDROID_RUNTIME_IMAGE` against the selected
`ANDROID_ABI`. `test/android_smoke_test.sh` boots the `bfe-api36` AVD
headlessly for x86_64 or uses `BFE_ANDROID_SERIAL` for an online device, installs
the APK, checks project/render bootstrap, injects tap/swipe touch input, verifies
BEAL touch callbacks/queries, and validates the rendered framebuffer. See
`docs/ANDROID.md` for prerequisites, variables (`BFE_ANDROID_RUNTIME_IMAGE`,
`BFE_ANDROID_PROJECT`, `BFE_ANDROID_PACKAGE`, `BFE_ANDROID_OUTPUT_NAME`,
`BFE_ANDROID_SERIAL`, `BFE_ANDROID_AVD`), bundling a demo such as
`BEAL demos/game/platformer_demo.beal`, the on-screen touch-controls test
(`test/android_touch_screen_test.sh`), supported ABIs, and limitations.

Fresh-checkout bootstrap: the Blue Stone Forge compiler builds from the
checked-in checksummed seed in `seed/` (`redstone` and
`bluestone-stage0`). CMake verifies the seed checksums/source digest and
self-hosts the BEAL compiler through its stage-1/stage-2 fixed point; it does
not require a sibling RedFountainEngine checkout. `bluestone-runtime-native`
is built automatically as a dependency of `game` on Linux x86-64 (and staged
from the checked-in Win64 seed on Windows), and `./build.sh` also bootstraps
from `seed/` when no existing `bluestone` is found. Verify seed provenance
explicitly with:

```sh
sh tools/verify_bootstrap_seed.sh seed          # re-runs redstone -> stage-0 byte-identical check
sh test/bootstrap_seed_test.sh                  # fast checksum + source digest check
BFE_VERIFY_SEED=1 sh tools/bootstrap_beal_compiler.sh seed/redstone /tmp/bfe-verify
```

If you intentionally change `compiler/bluestoneforge/*.beal`, run
`tools/update_bootstrap_seed.sh` to refresh `seed/bluestone-stage0` and its
checksums, and rebuild `seed/bluestone-runtime-native-win64.exe` with the
`bluestone-runtime-native-win64` CMake target (or the commands in
`seed/README.md`) before refreshing `seed/SHA256SUMS`. See `seed/README.md` for the exact chain of custody: Red Stone
Forge is the REAL stage-0 compiler seed, and the BEAL compiler then reproduces
itself to a fixed point without C code.

`build.sh` remains a convenience wrapper for local development and
auto-detects SDL3 in standard system paths and local prefixes
(`~/.local/opt/*/SDL3`). If SDL3 is installed elsewhere, point
`BFE_SDL3_PREFIX` at it or set `PKG_CONFIG_PATH` so `pkg-config` can find
`sdl3` and `sdl3-ttf`. `./run_game.sh` rebuilds before launching so a stale
stub build is not used; set `BFE_NO_BUILD=1` to skip that rebuild.

```sh
./build.sh test      # build everything and run all tests
./build.sh debug     # debug build + tests
./build.sh release   # optimized build
./build.sh clean
```

## Running

```sh
./run_game.sh                          # opens the SDL launcher
./build/game "BEAL demos/game/platformer_demo.beal"
./build/game "BEAL demos/character-editor/main.beal"
./build/game "BEAL demos/level-editor/main.beal"
./build/game "BEAL demos/game/renderer3d_demo.beal"
./build/game "BEAL demos/level-editor3d/main.beal"
./build/game "BEAL demos/game/phantom_camera_demo.beal"
./build/game "BEAL demos/game/speech_bubble_demo.beal"
./build/game "BEAL demos/cutscene-editor/main.beal"
./build/game "BEAL demos/game/cutscene_demo.beal"
./build/game "BEAL demos/game/realtime_demo.beal"
./build/game --headless --ticks 1 test/beal_global_command.beal
./build/game --project /path/to/world
BFE_WORLDS_DIR=/path/to/worlds ./build/game
```

Project scripts define `(update dt)` and optionally `(render)`, plus optional
input event callbacks. Headless options are
`--headless [--ticks N | --duration-us N] [--step-us N] [--seed N]`.
Project worlds are external folders containing `manifest.beal`; save game
state with `.besvsl` vessels (`vessel-*` or `examples/lib/save.beal`). See
`BEAL_REFERENCE.md` and `AGENTS.md` for the manifest/save contract.

### ARC console mode

`--cli` (alias `--arc`) loads the project and runs its `(console-main)` once:

```sh
./build/game --cli --project /path/to/world
printf 'Ada\n' | ./build/game --arc /path/to/world/main.beal
```

```lisp
(define (console-main)
  (console-write "What is your name? ")
  (let ((name (console-read-line)))
    (if (null? name)
        #t
        (console-write (string-append "Hello, " name "!\n")))))
```

`console-write` writes raw stdout text flushed immediately; `console-read-line`
takes an optional prompt string, strips CR/LF and returns `nil` on EOF. ARC
skips SDL/file-watching, sends engine diagnostics to stderr, rejects
`--headless`/simulation options, and exits nonzero when `console-main` is
missing or raises an error. It is line-oriented (no ANSI/TUI/raw mode).

### Standalone project exports

Build a single executable that runs a project without the engine checkout:

```sh
# Headless/ARC console executable (only libc/libm dependencies)
./build/linux-headless-release/game --build --project /path/to/world \
    --mode arc --output dist/my-world-arc

# Windowed executable (base host selected from the windowed build)
./build/game --build --project /path/to/world \
    --mode windowed --output dist/my-world

# Inspect or unpack an exported build (sources/assets stay uncompressed text)
./dist/my-world-arc --bundle-list
./dist/my-world-arc --bundle-extract /tmp/my-world-src
```

Export policy (project/runtime/host discovery, manifest metadata, single-file
manifest synthesis, file collection, `bundle.beal` metadata and output naming)
lives in BEAL (`beal/runtime/export_native.beal`); C keeps the binary bundle
container writer and platform process primitives. The exporter reuses the
current runtime image when it is newer than the BEAL runtime/compiler sources;
otherwise it locates Blue Stone Forge (`--bsf path`, `BFE_BLUESTONE`, or
`build/linux-headless-release/bin/bluestone` / Windows `bluestone.exe` paths)
and compiles `beal/runtime/runtime_native.beal` into the embedded runtime image
(with `--target x86_64-windows-win64` on Windows; `--runtime-image path`
always reuses a specific prebuilt image). `--host path` overrides the base host
executable; `--output` accepts a file or directory. At launch the embedded
bundle is extracted to
`$XDG_CACHE_HOME/bluefountain-engine/bundles/<hash>` (or `%LOCALAPPDATA%` /
`%TEMP%` on Windows, `$BFE_BUNDLE_DIR`/`--bundle-extract`) and the project runs
with the engine bootstrap, libraries, shaders and project assets in place.
Embedded project files are plain `.beal`/GLSL/assets and `bundle.beal`
describes the build. ARC exports from a headless host are fully standalone on
both Linux x86-64 (ELF64) and Windows x86-64 (PE32+); windowed exports embed
the project/runtime/engine but still link the SDL3/SDL3_ttf libraries of the
host build. On Windows use an explicit `.exe` output path such as
`--output dist\world-arc.exe`.

## Audio / renderer notes

- `anima/include/sound.h`, `anima/src/sound.c`, and
  `anima/src/platform_module_sound.c` expose the SDL3 software audio mixer (WAV, Ogg Vorbis and MP3 decoding via vendored
  `stb_vorbis` + `dr_mp3`, 64 voices, looping, pitch, panning, 3D listener
  attenuation, fades and SFX/music buses through `sound-*`; see
  `THIRD_PARTY_NOTICES.md`).
- `docs/SOUND.md`, `docs/RENDERER.md`, and `docs/PLATFORM_MODULES.md` describe
  the backend interfaces and module registry.
- `BEAL_REFERENCE.md` is the standalone language/API/world/save reference.

## Assets and licenses

Engine source is MIT licensed (`LICENSE`). Vendored libraries and their
licenses are listed in `THIRD_PARTY_NOTICES.md` (stb_image, stb_vorbis,
dr_mp3, Monocypher; build-time SDL3/SDL3_ttf are zlib-licensed). Model/art asset provenance and public-release audit items
are listed in `ASSET_PROVENANCE.md`; the BlueFountain logo and
`BEAL demos/character-editor` sprite sheets are original works of the project author and
are licensed under the MIT License alongside the source. Borrowed compiler
material from RedFountainEngine is MIT-licensed with the upstream notice in
`LICENSES/RedFountainEngine-MIT.txt`. Synthetic audio test tones under
`test/assets/audio/` are public domain/CC0.
