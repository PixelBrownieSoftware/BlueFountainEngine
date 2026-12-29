# BlueFountainEngine — BEAL Reference

BEAL means **Blue Energy Auxiliary LISP**. It is BlueFountainEngine's Lisp
language: REAL's Lisp core tailored to BFE and executed by the embedded Blue
Stone Forge native runtime (`beal/runtime/`, compiled to a native ELF or PE image). Scripts, configs, manifests, saves data and structured
data use the `.beal` extension.

- C owns the platform metal (window/GL, SDL input/audio, file/OS primitives,
  vector rasterization and vessel containers).
- BEAL owns runtime behavior, UI/game policy, project navigation, tools and
  data. The engine bootstrap (`blue_fountain_pull.beal`) loads
  `beal/core.beal` and `beal/prelude.beal` for every project.
- Code and data are S-expressions. Macros, quasiquote and runtime
  `load-string`/`eval` allow BEAL to extend itself without C changes.

## Running

```sh
# Desktop interactive (launcher by default)
./build/game
./build/game "BEAL demos/game/options_demo.beal"

# Headless deterministic ticks
./build/game --headless --ticks 1 test/beal_core.beal
./build/game --headless --step-us 16667 --ticks 3 "BEAL demos/game/object_pool_demo.beal"

# External world/project manifest
./build/game --project /path/to/world
./build/game --project /path/to/world tests/test.beal
./build/game --headless --ticks 1 --project test/fixtures/project-world

# ARC console mode (Arbiter Reden Command; --arc is an alias)
./build/game --cli --project /path/to/world
printf 'Ada\n' | ./build/game --arc /path/to/world/main.beal

# Standalone project export (embedded runtime + engine sources + project)
./build/linux-headless-release/game --build --project /path/to/world \
    --mode arc --output dist/world-arc
./build/game --build --project /path/to/world \
    --mode windowed --output dist/world
./dist/world-arc --bundle-list
./dist/world-arc --bundle-extract /tmp/world-src

# Windows x86-64 build/run (MSVC preset; runtime image staged from seed/)
> cmake --preset windows-msvc
> cmake --build --preset windows-msvc --config Release
> .\build\windows-msvc\Release\game.exe --headless --ticks 1 --project test\fixtures\project-world
> .\build\windows-msvc\Release\game.exe --build --project C:\path\to\world --mode arc --output dist\world-arc.exe
```

ARC/console projects implement `(console-main)` and use `(console-write text)`
(raw stdout, flushed) and `(console-read-line [prompt])` (one stdin line with
CR/LF stripped, `nil` on EOF). Console mode skips rendering/watching, writes
engine diagnostics to stderr and exits nonzero if `console-main` is missing or
errors.

Interactive projects implement `(update dt)` and optionally `(render)` plus
input callbacks (`on-key-pressed`, `on-mouse-move`,
`on-mouse-button-pressed`, `on-touch-down`, `on-touch-move`, `on-touch-up`,
`on-touch-cancel`, `on-gamepad-button-pressed`, etc.; defaults live in
`examples/lib/events.beal`). `dt` is the fixed simulation step in seconds.
Headless mode runs `update(dt)` once per tick and does not call `render`.
`random-u32`, `simulation-time-us` and `simulation-step-us` support
deterministic headless runs. `(engine-set-tick-rate hz)` changes the
interactive simulation rate (1..240 Hz).

## Blue Stone Forge compiler

Blue Stone Forge (`compiler/bluestoneforge/*.beal`, native driver `bluestone`)
compiles BEAL sources and `manifest.beal` projects to native assembly/ELF/PE or
Blue Stone Forge `.bfep` payload bundles. Build it on Linux x86-64 with
`cmake --build --preset linux-headless-release --target bluestone` and run
`./build/linux-headless-release/bin/bluestone --help`. The Windows x86-64
engine host uses a prebuilt PE runtime image staged from
`seed/bluestone-runtime-native-win64.exe` (see `docs/WINDOWS.md`). Compilation auto-loads
`beal/core.beal` and `beal/prelude.beal` from the engine root when present;
top-level `load-file` and `require` forms resolve relative to the source or
project root, including `(project-file "...")` forms and top-level
`(if (file-exists? ...) (load-file ...) ...)` guards at compile time. At
runtime a nested `load-file` evaluates into the active transaction so loaded
definitions remain visible to the rest of the program. See README for CLI
modes and packaging.

## Worlds and manifests

External worlds live in folders configured through the blue launcher
workbench's worlds folder setting, saved per user as
`(user-data-path "worlds.beal")` (`BFE_USER_DIR` overrides the base), or fall
back to `BFE_WORLDS_DIR` (colon-separated on Linux/macOS, semicolon on
Windows). Each folder contains `manifest.beal`:

```lisp
(project
  (id "my-world")              ; A-Z a-z 0-9 - _ only, max 127 chars
  (title "My World")
  (version "0.1.0")
  (entry "main.beal")
  (files ("lib.beal" "main.beal"))
  (save (schema 1)))
```

- `id` identifies the project for saves and `(project-id)`.
- `files` lists project-relative `.beal` files in load order.
- Engine files use engine-root-relative paths, e.g.
  `(load-file "examples/lib/text-ui.beal")`.
- Project-local files/assets use `(project-file "relative/path")`.
  Paths must be relative; absolute paths, drive prefixes and `.`/`..` segments
  are rejected.
- Launch with `--project DIR|manifest.beal` or through the launcher workbench.
  Press F3 (or click the Worlds folder bar) to browse and choose a worlds
  folder; F4 toggles built-in examples, F5 refreshes worlds, Tab cycles
  worlds/actions/tests, and Enter runs the focused action.
- Worlds may contain `tests/*.beal` headless tests and passive `.beal` data
  files (a leading `("tag" ...)` data expression). The workbench actions
  launch the world, run a selected test through `engine-run-project-test`, and
  open passive data in the structural data editor.
- The manifest and listed files are watched; changes reload the project in
  place. A failed interactive load or reload shows an on-screen error panel
  (F1 still opens Commands/launcher) instead of a blank frame; headless runs
  fail the project with a nonzero exit.

Project bindings:

| Form | Result |
|------|--------|
| `(project-file "rel/path")` | Absolute path under the active project root |
| `(project-id)` | Active project id string, or `nil` for legacy single-file projects |
| `(engine-world-project-entries)` | List of `(id title manifest-path)` sorted by title/id |
| `(engine-world-project-entries-in dirs)` | Same, scanning the given directory/directories |
| `(engine-run-project-test manifest test-path)` | Run a project test with project context; returns `(ok payload kind file line column)` |
| `(engine-user-config-path "name" [create])` | Alias for `(user-data-path "name")` |
| `(engine-current-project)` | Current game file or manifest path |
| `(launch-project path)` | Switch to a `.beal` file or project manifest/directory |

Launching a `.beal` entry file directly resolves `(project-file ...)` against
its containing folder (repo-relative engine paths still resolve from the
engine root). Interactive load, update and render failures display the error
panel and pause the failed project until another project is loaded.

## Godot scene conversion (`.tscn`)

The primary converter is pure BEAL (`examples/lib/tscn-convert.beal`, entry
`tools/tscn_to_beal.beal`). It converts Godot text scenes into one passive
BEAL data expression (`bfe-tscn-v1`), readable with `read-data-file` and
`examples/lib/tscn.beal`, and runs with the engine binary with no Python
dependency:

```sh
BFE_TSCN_INPUT=scene.tscn BFE_TSCN_OUTPUT=scene.beal \
  ./build/game --headless --ticks 1 tools/tscn_to_beal.beal

# Turn a scene into a complete runnable BFE project (manifest/main/viewer/test).
BFE_TSCN_INPUT=scene.tscn BFE_TSCN_PROJECT=/path/to/world \
  BFE_TSCN_PROJECT_ID=my-scene BFE_TSCN_PROJECT_TITLE="My Scene" \
  BFE_TSCN_SOURCE="res://path/to/scene.tscn" \
  BFE_TSCN_RES_ROOT=/path/to/godot/project \
  ./build/game --headless --ticks 1 tools/tscn_to_beal.beal
```

BEAL converter entry points: `tscn-convert-text`, `tscn-convert-file`,
`tscn-convert-write`, `tscn-convert-project`. `tools/tscn_to_beal.py` remains
an optional Python reference/offline CLI and is parity-tested against the
BEAL converter (`test/tscn_convert_parity_test.py`):

```sh
python3 tools/tscn_to_beal.py scene.tscn scene.beal \
  --source-path "res://path/to/scene.tscn"
# Omit the output path to write scene.beal next to scene.tscn, or use - for stdout.

python3 tools/tscn_to_beal.py scene.tscn --project /path/to/world \
  --project-title "My Converted Scene" --source-path "res://path/to/scene.tscn"
```

### Godot CameraAnimation + `.dialogue` cutscene export

`examples/lib/tscn-cutscene-export.beal` (CLI entry
`tools/tscn_cutscene_export.beal`) ports the CameraAnimation/dialogue to
`bfe-cutscene-v1` exporter to pure BEAL (no Python required):

```sh
BFE_CUTSCENE_SCENE=scene.tscn \
BFE_CUTSCENE_RES_ROOT=/path/to/godot/project \
BFE_CUTSCENE_DIALOGUE=scene.dialogue \
BFE_CUTSCENE_TITLE="My Cutscene" \
BFE_CUTSCENE_OUTPUT=cutscene.beal \
  ./build/game --headless --ticks 1 tools/tscn_cutscene_export.beal

# Optional: append AnimationPlayer clips never referenced by the dialogue.
BFE_CUTSCENE_SCENE=scene.tscn BFE_CUTSCENE_INCLUDE_UNREFERENCED=1 \
BFE_CUTSCENE_OUTPUT=cutscene-all.beal \
  ./build/game --headless --ticks 1 tools/tscn_cutscene_export.beal
```

Environment options: `BFE_CUTSCENE_SCENE` (required), `BFE_CUTSCENE_OUTPUT`
(required), `BFE_CUTSCENE_RES_ROOT`, `BFE_CUTSCENE_DIALOGUE`,
`BFE_CUTSCENE_TITLE`, `BFE_CUTSCENE_INCLUDE_UNREFERENCED`.
`tools/tscn_cutscene_export.py` remains an optional Python reference/offline
tool and is parity-tested against the BEAL exporter by
`test/tscn_cutscene_export_parity_test.py`. Entry points in BEAL:
`cse-export-cutscene` and the `cse-*` helpers in the library.

The document preserves `gd_scene`, `ext_resource`, `sub_resource`, `node`,
`connection` and `editable` sections in order. Resources, nodes and editable
records are field alists `(("name" "...") ("type" "...") ("properties" ...))`.
Godot variant values become tagged BEAL lists: `("transform3d" ...)`,
`("vector3" ...)`, `("node-path" "...")`, `("ext-resource" "id")`,
`("sub-resource" "id")`, `("array" ...)`, `("typed-array" "Type" ...)`,
`("dict" ("pair" key value) ...)` and `("string-name" "Name")`. Strings longer
than the BEAL reader buffer become `("long-string" "chunk" ...)` and are joined
by `tscn-value-string`. The data format is intentionally generic;
game-specific mapping (for example into a BFE level format) remains
project/BEAL policy. `examples/lib/tscn-viewer.beal` is a batched 3D viewer
for converted scenes: it draws `CSGBox3D` boxes (using StandardMaterial3D
`albedo_texture` PNGs when reachable from both `.tres` materials and inline
`sub_resource` materials, with `albedo_color` tints, nearest-filtered with
Godot-style triplanar meter tiling), triangulates and extrudes `CSGPolygon3D`
shapes into
procedural textured meshes, resolves `.glb` and `.glb`-backed `.tscn` instance
objects automatically (including their embedded textures), and falls back to
proxy boxes for unresolved scripted objects. It also parses the scene
`WorldEnvironment` sky resource into a procedural sky gradient and sky-lit
ambient mode; `L` cycles lighting (`sky` original ambient -> `lit` sun ->
`unlit`). Lit modes use projected directional shadows, and
`(tscn-viewer-set-ignore-unlit #t)` makes exported-unlit GLB materials
(storefronts, rubble, props) participate in shading. Set the Godot project
root with `(tscn-viewer-set-res-root path)`
(or converter `--res-root` / `BFE_TSCN_RES_ROOT`), override scripted/custom
instances with `(tscn-viewer-set-instance-resolver fn)` where a resolver
returns `(model-path x y z sx sy sz yaw pitch roll r g b a)` entries
(yaw/pitch/roll in degrees), and optionally use
`(tscn-viewer-set-ignore-unlit #t)` for GLB export unlit-flag artifacts.
Hidden `visible = false` nodes (including inherited parent visibility) are
skipped, `CSGSphere3D` primitives render with material textures/colours and
their full non-uniform transform scale/rotation, and
`(tscn-viewer-set-visibility-filter fn)` can force per-node visibility where
`fn` is called as `(fn data node path)` returning `#t`, `#f` or `nil` for the
scene default. `(tscn-viewer-set-backdrop-drawer fn)` runs `fn` inside the
active 3D pass before scene batches, for distant skybox backdrops, and
`(tscn-viewer-set-transform-resolver fn)` can return a replacement
Transform3D from `(fn data node path transform)` for specific nodes.
CSGBox3D and CSGPolygon3D nodes honour their full transform rotation and
scale. Nodes driven by `infinite_scroll.gd` (and rows arranged by
`set_row_thingy.gd`) are automatically split into per-block batches and
animated by `tscn-viewer-update`, wrapping each block at `reset_x`/`start_x`
with its scene `scroll_speed`; static and moving geometry stay GPU-instanced
via `renderer3d-draw-model-batch-offset` / `renderer3d-draw-primitive-batch-offset`
/ `renderer3d-draw-primitive-textured-batch-offset`.
Generated projects also load an optional project-local
`project_objects.beal` resolver and smoke test. `test/beal_tscn.beal`,
`test/beal_tscn_polygon.beal`, `test/tscn_to_beal_test.py`,
`test/tscn_convert_parity_test.py`, `test/beal_tscn_cutscene_export.beal`,
`test/tscn_cutscene_export_parity_test.py` and the headless project checks
cover the fixtures in `test/fixtures/tscn/`.

## Saves: `.besvsl` vessels

Saves use encrypted, authenticated binary **Blue Energy Soul Vessels**
(`.besvsl`). C implements the container; BEAL decides slot names and payload
data.

```lisp
(vessel-save "slot" (write-to-string save-data)) ; #t / #f
(vessel-load "slot")                             ; string or nil
(vessel-exists? "slot")
(vessel-delete "slot")
(vessel-path "slot")
(vessel-directory)                               ; validated project save dir
(vessel-list)
```

`examples/lib/save.beal` wraps these with data conversion:

```lisp
(load-file "examples/lib/save.beal")
(save-game "slot" (list "score" 42))
(load-game "slot")
(save-exists? "slot")
(delete-save "slot")
(list-saves)
```

Format: `BESVSL1` magic, version, manifest save schema, project id, salt,
nonce, ciphertext length, and XChaCha20-Poly1305 ciphertext/tag (Monocypher)
with BLAKE2b key derivation from obfuscated application key material and the
project id. The header is authenticated. Tampering, corruption, wrong project
id or wrong schema fail cleanly. Writes are atomic (`*.tmp` + rename) with
owner-only permissions where supported.

This is a portable keylock against casual editing, not DRM: the key exists in
the public binary and memory editing is always possible. There is no OS
keychain dependency. A project id from a manifest is required.

Default save root: platform user-data folder
`BlueFountainVessels/<project-id>/<slot>.besvsl` via `SDL_GetPrefPath`, with
XDG/HOME/APPDATA fallbacks for headless builds. `BFE_SAVE_DIR` overrides the
base folder for tests or portable saves.

Settings and keybindings use the same platform user-data convention through
`(user-data-path "name.beal")`; `BFE_USER_DIR` overrides the base directory.
Defaults: `options.beal` and `keybindings.beal`.

## Language core

Special forms and core builtins available in BEAL:

- Binding/scope: `define`, `define-persistent`, `set!`, `let`, `let*`,
  `letrec`, `letrec*`, `lambda`, `begin`, `if`, `cond`, `and`, `or`.
- Functions: `define` (including `&optional`, defaults and `&rest`),
  `apply`, `values`, `call-with-values`.
- Lists: `cons`, `car`, `cdr`, `caar`... helpers in prelude, `list`, `length`,
  `reverse`, `append`, `nth`, `map`, `filter`, `member`, `assoc`.
- Equality/types: `equal?`, `eq?`, `null?`, `pair?`, `number?`, `integer?`,
  `string?`, `symbol?`, `callable?`, `macro?`, `special-form?`.
- Data/eval: `quote`, `quasiquote`/`unquote`/`splice`, `eval`,
  `try-eval`, `try-eval-global`, `read-data`, `read-all`, `write-data`,
  `write-to-string`, `macroexpand`, `gensym`.
- Macros/modules: `defmacro`/`define-macro`, `define-syntax` (`syntax-rules`),
  `define-module` with exports/re-export aliases.
- Conditions/restarts: `catch`, `catch-result`, `throw`, `error`,
  `restart-case`, `invoke-restart`.
- Bitwise/math: `floor`, `sqrt`, `sin`, `cos`, `tan`, `atan2`, `pow`,
  `bit-and`, `bit-or`, `bit-xor`, `bit-not`, `bit-shl`, `bit-shr` (0..62).
- Runtime/compiler diagnostics: `gc-collect`, `gc-count`, `heap-live`,
  `heap-used`, `heap-allocated`, `symbol-count`.
- Strings/UTF-8: `string-append`, `string-split-lines`,
  `string-byte-length`, `string-byte-take`, `string-byte-drop`,
  `string-byte-code`, `string-byte-slice`, `string->number`, `string->symbol`,
  `string-utf8-length`, `string-utf8-codepoints`,
  `string-utf8-first-char`, `string-utf8-rest`, `string-utf8-take`,
  `string-utf8-drop`, `string-utf8-pop`.
- Source tools: `source-forms`, `source-spans`, `value-location`.

`beal/core.beal` macros/helpers: `when`, `unless`, `case`, `do`,
`let-values`, `let-destructure`, `assert`, `assert-equal`, `guard`,
`restart-case`, `defstate`, `defentity`, `dotimes`.

`beal/prelude.beal`: `caar`/`cadr`/`cdar`/`cddr`/`caddr`, `list?`,
`identity`, `compose`, `for-each`, `member`, `assoc`, `foldl`, `foldr`,
`abs`, `min`, `max`, `clamp`, `mod`.

## Engine bindings

### State / entities

- `(entity-create "name")`
- `(entity-get entity "key")` / `(entity-set entity "key" value)`
- `(define-persistent name expr)` — initialize once and preserve across reloads

### Files / data

- `file-read`, `file-read-lines`, `file-write`, `file-write-bytes`,
  `file-chmod`, `mkdir`, `file-delete`, `file-exists?`, `file-mtime`,
  `file-directory?`, `dir-list`, `getenv`
- `read-data-file`, `write-data`, `write-to-string`
- `load-file`, `require` (`require` loads a path once per process)
- `user-data-path`

### Input / events

- Keyboard: `key-held?`, `key-pressed?`, `key-released?`, `key-repeated?`,
  `input-text`, `input-text-mode`
- Mouse: `mouse-button-held?`, `mouse-button-pressed?`,
  `mouse-button-released?`, `mouse-pos`, `mouse-x`, `mouse-y`,
  `mouse-wheel-y`, relative deltas `mouse-delta-x`, `mouse-delta-y`,
  `mouse-clear-delta`, and `mouse-capture!` (true locks the pointer into
  SDL relative mouse mode for first-person look; false releases it).
  Mouse coordinates and mouse event callback arguments use the same renderer
  canvas space as `renderer-size` and drawing, including after window
  resize/fullscreen changes and on HiDPI displays.
- Touch (up to 8 finger slots, `TOUCH-MAX` in `examples/lib/input.beal`):
  `touch-count`, `touch-active?`, `touch-x`, `touch-y`, `touch-pos`,
  `touch-pressure`. Slots are 0..7 and are implicitly allocated on down and
  released on up/cancel; inactive slots report `#f` from `touch-active?` and 0
  for position/pressure. Touch coordinates use the same renderer canvas space
  as mouse coordinates. Callbacks receive `(slot x y)` and event records are
  `("touch-down" slot x y)`, `("touch-move" slot x y)`,
  `("touch-up" slot x y)`, `("touch-cancel" slot x y)`.
- Gamepad (4 pads): `gamepad-connected?`, `gamepad-button-held?`,
  `gamepad-button-pressed?`, `gamepad-button-released?`, `gamepad-axis`,
  `gamepad-axis-pressed?`, `gamepad-axis-released?`,
  `gamepad-trigger-active?`, `gamepad-trigger-value`
- Event queue: `input-events` (normalized event records dispatched by the
  bootstrap to `on-*` handlers)
- Clipboard: `clipboard-get-text`, `clipboard-set-text`

`examples/lib/input.beal` defines `KEY-*`, `MOUSE-*`, `GAMEPAD-*` and axis
constants. `examples/lib/input-actions.beal` implements multi-source action
bindings `(key)`, `(mouse)`, `(gamepad)`, `(axis axis dir threshold)`.
`examples/config/keybindings.beal` defines `engine-keybindings` and:

- `engine-action-pressed?`, `engine-action-held?`, `engine-action-released?`,
  `engine-action-value`
- `engine-action-bindings`, `engine-action-describe`,
  `engine-action-set-bindings`, `engine-action-add-binding`
- `engine-bindings-conflict`, `engine-bindings-save`, `engine-bindings-load`,
  `engine-bindings-reset`

### Rendering

2D (`renderer-*`): `renderer-available?`, `renderer-init`,
`renderer-shutdown`, `renderer-begin-frame`, `renderer-end-frame`,
`renderer-present`, `renderer-size`, `renderer-set-size`, `renderer-clear`,
`renderer-load-texture`, `renderer-load-palette-texture`,
`renderer-gradient-atlas`, `renderer-free-texture`, `renderer-draw-texture`,
`renderer-draw-texture-region`, `renderer-draw-rect`, `renderer-draw-triangle`,
`renderer-draw-line`, `renderer-draw-text`, `renderer-draw-batch`,
`renderer-set-font`,
`renderer-reset-font`, `renderer-push-default-font`, `renderer-pop-font`,
`renderer-mouse-pos`, `renderer-set-cursor`, `renderer-image-size`, `renderer-image-pixel`,
`renderer-window-mode`,
`renderer-set-window-mode`, `renderer-set-vsync`, `renderer-vsync?`,
`renderer-display-usable-rect`, `renderer-center-window`, `measure-text`.

Fixed-arity 2D hot-path bindings avoid optional/rest argument setup:
`renderer-draw-rect-filled`, `renderer-draw-rect-outline`,
`renderer-draw-line-fixed`, `renderer-draw-texture-fixed`,
`renderer-draw-texture-region-fixed`, `measure-text-fixed`. Existing
`renderer-draw-*`/`measure-text` wrappers remain compatible. All immediate-mode
`renderer-draw-*` primitives automatically accumulate geometry in the C
renderer and flush consecutive same-texture runs through
`SDL_RenderGeometry`, preserving draw order without game-side Begin/End calls.
`renderer-draw-text-outlined` is a single call; TrueType rendering uses
per-font ASCII glyph atlases (combined outline+fill for outlined text) and
falls back to hash-cached whole-string textures for non-ASCII text.
`renderer-load-texture` / `renderer-load-palette-texture` share a texture by
path, file version and palette while its refcount is held. The explicit
`renderer-batch-begin`, `renderer-batch-rect`, `renderer-batch-line`,
`renderer-batch-text`, `renderer-batch-texture`,
`renderer-batch-texture-region` and `renderer-batch-flush` command buffer API
remains available; `renderer-draw-batch` uses it for the existing command list
format.
`renderer-set-font` loads a project-local `.ttf`/`.otf` font for project text
(SDL3_ttf builds; returns false in headless/no-TTF builds). Switching to a
different project restores the startup/default font automatically, so project
fonts never leak into the launcher/menu; reloading the same project keeps its
font. `(renderer-reset-font)` explicitly restores the default font, and
`(renderer-push-default-font)` / `(renderer-pop-font)` temporarily draw with
the default font (used by the global F1/F2 engine overlays) while preserving
the project font.
`renderer-load-texture` and `renderer-image-size` accept raster images
(PNG/BMP/JPEG/etc. via stb_image) and simple `.svg` UI icons parsed in BEAL
(paths, circles, rects; fills/strokes/opacity; matrix/translate/scale
transforms) through the generic C vector rasterizer primitive.

3D (`renderer3d-*`): `renderer3d-load-model`, `renderer3d-free-model`,
`renderer3d-model-bounds`, `renderer3d-model-animations`,
`renderer3d-set-model-animation`, `renderer3d-set-viewport`,
`renderer3d-begin`, `renderer3d-end`, `renderer3d-set-clear`,
`renderer3d-set-light`, `renderer3d-set-ambient`, `renderer3d-set-shader`,
`renderer3d-set-shader-invert`, `renderer3d-set-shader-scroll`,
`renderer3d-load-shader`, `renderer3d-reload-shaders`,
`renderer3d-shader-loaded?`, `renderer3d-set-shader-uniform`,
`renderer3d-set-sky`, `renderer3d-clear-sky`, `renderer3d-set-fog`,
`renderer3d-clear-fog`, `renderer3d-set-draw-distance`,
`renderer3d-set-ignore-unlit`, `renderer3d-set-shadows`,
`renderer3d-set-shadow-range`, `renderer3d-set-occlusion-culling`,
`renderer3d-set-occlusion-chunk-size`, `renderer3d-set-occlusion-query-cap`,
`renderer3d-visibility-stats`, `renderer3d-visibility-stat`,
`renderer3d-draw-model`,
`renderer3d-draw-model-textured`, `renderer3d-create-mesh`,
`renderer3d-draw-primitive`, `renderer3d-draw-model-batch`,
`renderer3d-draw-model-batch-offset`, `renderer3d-draw-primitive-batch`,
`renderer3d-draw-primitive-batch-offset`, `renderer3d-load-texture`,
`renderer3d-free-texture`, `renderer3d-draw-primitive-textured`,
`renderer3d-draw-primitive-textured-batch`,
`renderer3d-draw-primitive-textured-batch-offset`.
Static batch caches upload transformed instance data to the GPU once per
update: `renderer3d-create-batch-cache`, `renderer3d-update-batch-cache`,
`renderer3d-create-primitive-batch-cache`,
`renderer3d-update-primitive-batch-cache`, `renderer3d-draw-batch-cache`,
`renderer3d-draw-batch-cache-offset`, `renderer3d-free-batch-cache`.
`(renderer3d-batch-cache-opaque? cache-id texture-id)` reports whether that
cache/texture draw takes the opaque fast path (used by `tscn-viewer` to put
opaque plan entries before alpha batches so the opaque prefix covers all
occluders). `renderer3d-create-draw-plan`, `renderer3d-draw-plan` and
`renderer3d-free-draw-plan` store an ordered native list of batch-cache draws
(optional per-draw `dx dy dz` shader translation). Call update only when the
scene records change and draw the cache or plan each frame inside
`renderer3d-begin`/`renderer3d-end`.
Opaque static caches are chunked spatially and conservatively occlusion-culled
on the GPU when supported: `(renderer3d-set-occlusion-culling #t|#f)` toggles
the stage (default on), `(renderer3d-set-occlusion-chunk-size size)` sets the
XZ grid size (default 16 world units), and
`(renderer3d-set-occlusion-query-cap cap)` caps queries per frame (default 128,
`0` disables; candidates are scheduled fairly with least-recently-queried and
larger projected chunks first, reserving a quarter of the budget for visible
candidates when both classes exist). Occluded chunks still cast shadows;
transparent/custom-shader caches and sub-viewport passes fall back to
frustum-only culling.
`(renderer3d-visibility-stats)` returns the last GPU frame's counters as
`(main-commands shadow-commands occlusion-queries chunks-occluded
chunks-skipped shadow-cache-chunks)` (zeros when inactive/unavailable), and
`(renderer3d-visibility-stat index)` returns one counter; the F6 visual
profiler overlay shows these diagnostics.

Custom GLSL shaders: `(renderer3d-load-shader name vert-path frag-path)`
loads/compiles a GLSL ES 3.00 pair using the standard `a_*` attribute and
`u_*` uniform contract (see `examples/shaders/standard.vert` and
`examples/shaders/glow.frag`, and `docs/RENDERER_3D.md`);
`(renderer3d-set-shader-uniform shader-name uniform-name values...)` sets
float/int/vec2/vec3/vec4/mat3/mat4 uniforms; `(renderer3d-set-shader name)`
selects it; `(renderer3d-reload-shaders)` recompiles loaded shader files in
place and `(renderer3d-shader-loaded? name)` queries registration.

### Console (ARC) bindings

- `(console-write text)` -> bool — raw stdout text, flushed immediately.
- `(console-read-line)` / `(console-read-line prompt)` -> string | nil —
  writes the optional prompt, reads one stdin line (CR/LF stripped), returns
  `nil` on EOF.

### Audio (`sound-*`)

Formats loaded by `sound-load`: `.wav`, `.ogg` (Vorbis), `.mp3`. Decoded audio
is converted to stereo float PCM and mixed by BFE's SDL3 software mixer
(64 overlapping voices per backend, resampling/pitch, panning, 3D attenuation,
pauses, fades and SFX/music buses).

- `sound-available?`, `sound-init`, `sound-shutdown`, `sound-sample-rate`
- `sound-load`, `sound-free`, `sound-play`, `sound-stop`, `sound-stop-all`
- `sound-play-voice` → voice id | nil (same `volume` 0..128 / `loops` args)
- `sound-voice-stop id`, `sound-voice-pause id bool`,
  `sound-voice-active? id`
- `sound-voice-set-volume id gain-0..1`, `sound-voice-set-pitch id ratio`,
  `sound-voice-set-pan id pan--1..1`
- `sound-voice-set-position id x y z`,
  `sound-voice-set-spatial id x y z min-distance max-distance rolloff`
- `sound-voice-fade id target-gain-0..1 seconds`
- `sound-active-voices` → active voice count
- `sound-set-listener x y z fx fy fz` — 3D listener position/forward vector
- `sound-set-master-volume`, `sound-master-volume`
- `sound-set-channel-volume` (`"sfx"` / `"music"`), `sound-channel-volume`
- `sound-set-handle-channel`, `sound-handle-channel`

`volume` in `sound-play` / `sound-play-voice` is 0..128; `loops` is -1 for
infinite or repeat count (0 = once). Master, channel, voice-volume and fade
gains are 0..1. Pyramid: `sound-play-voice` + `sound-voice-set-spatial` /
`sound-voice-set-position` for positional sounds, updating the listener from
your camera each tick.

### Math / utility

`sin`, `cos`, `tan`, `atan2`, `sqrt`, `pow`, `floor`, `write-to-string`,
`random-u32`.

## Reusable BEAL libraries

| File | Purpose |
|------|---------|
| `beal/runtime/ui.beal` | Immutable UI models: menus, fields, dropdowns, sliders, checkboxes, focus/selection helpers |
| `beal/runtime/inverse_parser.beal` | Contextual inverse-parser helper |
| `examples/lib/text-ui.beal` | Text measurement/wrapping, labels, buttons, widgets, menu drawing/hit tests, scrollbars |
| `examples/lib/editable-field.beal` | Single-line editable field model/gestures |
| `examples/lib/colour-picker.beal` | HSV colour picker using procedural gradient atlas |
| `examples/lib/input.beal` | Key/mouse/gamepad constants |
| `examples/lib/input-actions.beal` | Multi-source binding model/matching/labels |
| `examples/lib/camera2d.beal`, `camera3d.beal`, `math3d.beal` | Camera and 3D math helpers (including `camera2d-visible-rect`) |
| `examples/lib/level-file.beal`, `level3d-file.beal` | 2D/3D level formats |
| `examples/lib/tscn.beal` | `bfe-tscn-v1` converted Godot scene accessors and validation |
| `examples/lib/tscn-convert.beal` | Pure BEAL `.tscn` parser/converter and project generator |
| `examples/lib/tscn-viewer.beal` | Batched textured 3D viewer for converted `bfe-tscn-v1` scenes with CSGPolygon3D extrusion and `.tscn`/`.glb` object resolution |
| `examples/lib/tscn-cutscene-export.beal` | Pure BEAL Godot CameraAnimation + `.dialogue` -> `bfe-cutscene-v1` exporter (CLI `tools/tscn_cutscene_export.beal`; optional Python parity reference `tools/tscn_cutscene_export.py`) |
| `examples/lib/png-write.beal` | Pure BEAL RGBA8 PNG encoder (stored deflate blocks, CRC32/Adler-32) writing via `file-write-bytes` |
| `examples/lib/texgen.beal` | Procedural texture recipes: gradient/radial/solid, periodic value-noise fbm, cellular noise, colorize, add/multiply/blend/tint/invert, contrast/brightness, saturate, twirl, map-driven distortion, wrapped box blur, `tex-write-png` |
| `examples/lib/meshgen.beal` | Procedural mesh recipes: box/grid/cylinder/sphere primitives, merge/array, map/translate/scale/rotate, twist/taper, progressive bend, sinusoidal displacement, linear subdivision, smooth normals, GLB serializer with optional embedded PNG texture |
| `examples/lib/procgen-presets.beal` | Example stone texture and pillar/orb/floor mesh recipes built from `texgen` + `meshgen` |
| `examples/lib/buildings3d.beal` | Stackable building presets/drawing (`building3d-set-asset-dir`, primitive fallback) |
| `examples/lib/phantom-camera.beal` | Priority 3D virtual camera manager |
| `examples/lib/speech-bubble.beal` | Chamfered speech bubbles with wrapping/typewriter |
| `examples/lib/cutscene.beal`, `cutscene-playback.beal` | `bfe-cutscene-v1` format/runtime |
| `examples/lib/object-pool.beal` | Preallocated entity pool, intrusive free list, policies, generations, hooks/stats |
| `examples/lib/spatial-grid.beal` | Uniform spatial grid/hash for dynamic 2D points/circles, exact queries, callback iterations and active-list helpers |
| `examples/lib/quadtree.beal` | 2D AABB quadtree for static/uneven worlds with insert/update/remove, rect queries and callbacks |
| `examples/lib/collision3d.beal` | 3D collision primitives: AABB/sphere/capsule overlap and penetration, rays, swept AABB, entity shape helpers |
| `examples/lib/spatial-grid3d.beal` | Uniform 3D spatial hash for dynamic spheres/points with AABB/sphere/segment/ray queries and callbacks |
| `examples/lib/octree3d.beal` | 3D AABB octree for static/uneven worlds with insert/update/remove, AABB and ray queries |
| `examples/lib/character-controller3d.beal` | Kinematic vertical-capsule character controller: gravity, jump, walls/floors/ceilings, look, list/octree/grid worlds |
| `examples/lib/raycast3d.beal` | 3D raycasting against AABB lists, entities, octrees and grids with hit normals, LOS and camera rays |
| `examples/lib/trigger3d.beal` | 3D AABB/sphere trigger volumes with enter/stay/exit state and callbacks |
| `examples/lib/bullet-hell.beal` | Data-driven bullet-hell runtime: attack patterns (shoot/ring/spiral/scatter/repeat/wait/move/box), pooled bullets, grazing/collision callbacks and flat 3D draw records |
| `examples/lib/world_workbench.beal` | Worlds config (`worlds.beal`), manifest/test/passive-data discovery, declarative actions, structured test runner bridge |
| `examples/lib/data_editor.beal` | Structural passive-data editor with validation and source-span preserving saves |
| `examples/lib/source.beal` | Source-preserving span/tree helpers |
| `examples/lib/options-menu.beal` | Video/Audio/Controls options menu with persistence and global F2 wiring |
| `examples/lib/save.beal` | `.besvsl` vessel save wrappers |
| `beal/runtime/visual_profiler.beal` | Rolling frame/stage/GC/alloc visual profiler overlay (F6 toggle, env/config/BEAL APIs) |
| `beal/runtime/links.beal`, `zones.beal`, `themes.beal` | Passive-data schema helpers used by the data editor |

`examples/lib/global_command.beal` provides the F1 global command overlay and
F2 options overlay, and polls the F6 `"visual-profiler"` action to toggle the
overlay. While a command/options overlay is open it owns input and the
project's `update`/`render` callbacks are paused. `examples/config/projects.beal`
lists built-in examples and discovers external worlds through
`(engine-world-project-entries)`.

The visual profiler APIs (`visual-profiler-toggle`,
`visual-profiler-set-enabled`, `visual-profiler-enabled?`) live in BEAL. It
starts disabled unless `BFE_VISUAL_PROFILER` is enabled, `(rendering
(debug-overlay #t))` is set in `examples/config/engine.beal`, or BEAL enables
it. The overlay reports top-load callouts and bars for update, render BEAL/UI/modules/present/overlay,
input/poll and GC, plus FPS, missed-frame counts, heap and per-frame allocations.

## Engine configuration

`examples/config/engine.beal` is passive S-expression data, loaded once at
startup as `engine-config`:

- `modules` — platform modules to load (`renderer`, `renderer3d`, `sound`).
- `window` — `title`, `width`, `height`, `fullscreen`, `vsync`, `frame-cap`.
- `input` — `deadzone-stick`, `deadzone-trigger`.
- `rendering` — `api` and `debug-overlay` (default `#f`; `#t` starts the visual
  profiler enabled).
- `assets`, `logging` — configuration data available to BEAL.

## Tests

- `./build.sh test` — local wrapper for all tests.
- `cmake --preset linux-debug && cmake --build --preset linux-debug && ctest --test-dir build/linux-debug --output-on-failure`
- `test/test_headless.sh` runs C and BEAL headless integration tests.
- Project manifest and vessel fixtures live under `test/fixtures/`.
