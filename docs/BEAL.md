# BEAL — Blue Energy Auxiliary LISP

BEAL is BlueFountainEngine's Lisp scripting language: **REAL's Lisp core
tailored for this engine**. It runs on the embedded Blue Stone Forge native
runtime (RVM compiler/VM); the language and its project file format are
**BEAL** (`.beal`).

BEAL follows Lisp's "language that writes itself" model:

- Code and data share the same S-expression representation (homoiconicity).
- Macros (`defmacro` / `define-macro`), `quasiquote`/`unquote`/`splice`,
  `gensym`, `eval`, `load-string`, `catch`/`throw`, `define-module`, and
  `define-syntax` let BEAL extend itself at runtime without changing C.
- The C host stays small: it exposes platform/engine services through typed
  host ops; there is no C BEAL evaluator, value heap or binding-registration
  environment. BEAL libraries and macros implement the rest.

## Files

- `beal/core.beal` — self-hosted BEAL macros and engine-oriented helpers:
  `when`, `unless`, `case`, `do`, `let-values`, `let-destructure`, `assert`,
  `assert-equal`, `guard`, `restart-case`, plus `defstate`, `defentity`,
  `dotimes`.
- `beal/prelude.beal` — list/function helpers (`caar`, `cadr`, `list?`,
  `compose`, `for-each`, `member`, `assoc`, `foldl`, `foldr`, `abs`, `min`,
  `max`, `clamp`, `mod`, ...).
- `examples/lib/buildings3d.beal` — stackable buildings in BEAL
  (`building3d-draw-stack`, `building3d-bounds`, presets,
  `building3d-set-asset-dir` with primitive fallback when assets are absent).
- `examples/lib/math3d.beal`, `examples/lib/camera3d.beal` — vectors,
  projection, screen rays and ray/AABB picking helpers.
- `examples/lib/level3d-file.beal` — `bfe-level3d-v1` 3D map format.
- `examples/lib/tscn.beal` — `bfe-tscn-v1` converted Godot scene format
  helpers; `examples/lib/tscn-convert.beal` — pure BEAL `.tscn` parser and
  converter (entry `tools/tscn_to_beal.beal`); `examples/lib/tscn-viewer.beal`
  — batched textured 3D viewer for those scenes that draws `CSGBox3D` and
  extruded `CSGPolygon3D` shapes with nearest-filtered meter-scale textures,
  resolves `.tscn`/`.glb` objects and material textures via a configurable
  Godot `res://` root, parses `WorldEnvironment` sky resources for a
  procedural sky/ambient background, projects directional shadows, and
  toggles lighting with `L`.
  `tools/tscn_to_beal.py` remains an optional Python reference/CLI converter,
  parity-tested against the BEAL converter by
  `test/tscn_convert_parity_test.py`.
- `examples/lib/tscn-cutscene-export.beal` — pure BEAL Godot
  CameraAnimation/.dialogue -> `bfe-cutscene-v1` exporter (entry
  `cse-export-cutscene`; CLI `tools/tscn_cutscene_export.beal` with
  `BFE_CUTSCENE_*` environment options); `tools/tscn_cutscene_export.py`
  remains an optional Python reference/parity tool.
- `examples/lib/phantom-camera.beal` — Phantom-Camera-style 3D virtual camera
  manager (priorities, follow/damping/limits/shake/eased transitions).
- `examples/lib/speech-bubble.beal` — reference-style chamfered speech bubbles
  with tails, wrapped text and typewriter reveal.
- `examples/lib/cutscene.beal` + `examples/lib/cutscene-playback.beal` —
  `bfe-cutscene-v1` data format, evaluation, actor animation and Phantom
  Camera/speech bubble playback.
- `examples/lib/object-pool.beal` — lightweight reusable entity pool
  (`pool-create`, `pool-acquire`, `pool-release`, `pool-clear`, `pool-each`,
  `pool-acquire-handle` / `pool-release-handle`). Preallocates BEAL entities,
  uses intrusive free and active lists (no per-acquire cons allocation,
  O(active) `pool-each`/`pool-active-items`), batches growth on larger pools,
  and supports `"grow"` / `"reject"` policies with optional max capacity,
  generation guards, reset/release hooks and stats.
  `BEAL demos/game/object_pool_demo.beal` recycles a bullet fountain through it.
- `examples/lib/spatial-grid.beal` — reusable uniform spatial grid/spatial hash
  for dynamic 2D points and small circles (`spatial-grid-insert`,
  `spatial-grid-update`, `spatial-grid-remove`, `spatial-grid-query-rect` /
  `-circle` / `-point` / `-neighbors` and allocation-free `each-*` callback
  variants). `examples/lib/quadtree.beal` — reusable 2D AABB quadtree for static
  or uneven worlds (`quadtree-insert`, `quadtree-update`, `quadtree-remove`,
  `quadtree-query-rect`, `quadtree-each-rect`). Pair with
  `camera2d-visible-rect` in `examples/lib/camera2d.beal` for on-demand
  viewport culling and proximity queries; choose the structure from profiling.
- `examples/lib/collision3d.beal` — 3D collision primitives (AABB, sphere,
  vertical capsule, ray casts, swept AABB, penetration/resolution and entity
  shape helpers). `examples/lib/spatial-grid3d.beal` and
  `examples/lib/octree3d.beal` provide dynamic 3D spatial hashing and static
  AABB octree queries. `examples/lib/character-controller3d.beal` adds a
  kinematic vertical-capsule controller (gravity, jump, sliding and floor/wall/
  ceiling response against AABB lists, octrees or grids).
  `examples/lib/raycast3d.beal` and `examples/lib/trigger3d.beal` cover world/
  entity/camera ray hits, line-of-sight and enter/stay/exit trigger volumes.
- `examples/lib/bullet-hell.beal` — reusable data-driven bullet-hell runtime
  for boss fights: `("bullet-hell-pattern-v1" id name loop? steps)` patterns
  with `wait`, `move` (X and Z may each be a fixed number, a `(min max)`
  random range, or `"unchanged"` to hold that axis), `face`/`face-target`,
  `shoot`, `ring`, `spiral`,
  `scatter`, `box`/`box-clear` and `repeat` steps, pooled enemy/player bullets,
  arena bounds, lifetime/falling bullets, graze + hit callbacks, empty/cancel/
  loop/stop runners and flat 13-number bullet draw records for the 3D renderer.
  The graze callback fires once per bullet; hit callbacks return true to
  consume the bullet. Its update loop walks the pool active list directly and
  reads bullet/player fields inline in hot paths to avoid per-field wrapper
  calls; bullet hitboxes support circle or box shapes with offsets.
  Unit-tested in `test/beal_bullet_hell.beal`.
- `examples/lib/input-actions.beal` — keyboard/mouse/gamepad action binding
  descriptors (`ia-key`, `ia-mouse`, `ia-gamepad`, `ia-axis`), matching,
  conflict detection, labels and descriptor editing. `examples/config/keybindings.beal`
  defines multi-source engine actions (`engine-action-pressed?`,
  `-held?`, `-released?`, `-value`, `engine-action-set-bindings`,
  `engine-bindings-save` / `-load` / `-reset`, `engine-bindings-conflict`),
  adds D-pad/stick bindings, and auto-loads
  `(user-data-path "keybindings.beal")` (`BFE_USER_DIR` override for tests).
  Default actions include F2 Options, F6 Visual profiler and Q/E tab switching.
- `beal/runtime/visual_profiler.beal` — enableable rolling 30-frame visual
  profiler overlay (F6 / gamepad right-stick, `BFE_VISUAL_PROFILER=1`,
  `(rendering (debug-overlay #t))`, or `visual-profiler-set-enabled`). Shows
  FPS/frame/missed thresholds, work vs idle, GC time/collections, heap and
  per-frame allocations, a top-load callout and stage bars for update, project
  render, engine UI, render modules, present, overlay, input/poll and GC. The
  disabled path is a flag check with no clock/heap sampling or drawing;
  long-running log profiling can also use `beal/runtime/profile.beal` logging via
  `BFE_PROFILE_LOG`.
- `examples/lib/options-menu.beal` — reusable Video/Audio/Controls options
  menu with persisted settings (`(user-data-path "options.beal")`), safe
  platform application, keyboard/mouse/controller navigation, audio sliders
  and binding capture/replace/delete/reset. Opened globally with F2; settings
  apply at startup. `BEAL demos/game/options_demo.beal` showcases it.
- Project manifests / external worlds: `manifest.beal` under folders listed
  in `BFE_WORLDS_DIR`, selected in the launcher's F3 worlds folder browser
  (saved as `(user-data-path "worlds.beal")`), or passed to `--project`;
  worlds can contain `tests/*.beal` and passive `.beal` data files.
  `(project-file ...)` resolves project-local files, `(project-id)` identifies
  the save namespace, `(engine-run-project-test manifest test)` runs isolated
  project tests with structured results, and `(engine-world-project-entries-in
  dirs)` scans explicit roots. BEAL owns manifest parsing/validation,
  path-traversal rejection, atomic multi-file reload and watch registration;
  C exposes only the file/mtime primitives. BEAL also owns the blue launcher
  workbench, folder browser, actions, tests and passive data editor
  (`examples/lib/world_workbench.beal`, `data_editor.beal`, `source.beal`,
  `beal/runtime/{links,zones,themes}.beal`).
- Encrypted `.besvsl` vessels: Monocypher XChaCha20-Poly1305 + BLAKE2b
  authenticated saves with project-id/schema binding, atomic writes and
  platform user-data storage (`BFE_SAVE_DIR` override); bindings
  `vessel-save`, `vessel-load`, `vessel-exists?`, `vessel-delete`,
  `vessel-path`, `vessel-list`; helper `examples/lib/save.beal`. Settings and
  keybindings use `(user-data-path "name.beal")` (`BFE_USER_DIR` override).
- Standalone export (`beal/runtime/export_native.beal`): BEAL owns project
  path handling, manifest metadata, single-file manifest synthesis, file
  collection policy, runtime/host discovery and `bundle.beal` metadata; C
  provides only the binary bundle writer and platform/process primitives.
- Blue Stone Forge compiler: `compiler/bluestoneforge/*.beal` (entry
  `bluestone.beal`) compiles BEAL sources and `manifest.beal` projects to
  native assembly/ELF/PE and `.bfep` payload bundles. `tools/bootstrap_beal_compiler.sh`
  bootstraps it via a REAL stage-0 compiler and a double BEAL self-host fixed
  point; CMake target `bluestone` builds the standalone Linux x86-64 driver
  and `test/bluestone_cli_test.sh` / `test/bluestone_parity_test.sh` verify it.
  The Windows x86-64 host uses a prebuilt PE runtime image staged from
  `seed/bluestone-runtime-native-win64.exe` (CMake target
  `bluestone-runtime-native-win64` on Linux cross-builds a fresh one); see
  `docs/WINDOWS.md`.
- Public-release docs: `LICENSE`, `AGENTS.md`/`CLAUDE.md`,
  `THIRD_PARTY_NOTICES.md`, `ASSET_PROVENANCE.md`, `BEAL_REFERENCE.md`,
  CMake presets and CTest fixtures.
- Colour picker gradients come from `renderer-gradient-atlas` (procedural C
  texture), not an image asset.
- The 2D renderer batches immediate-mode quads in C (`SDL_RenderGeometry`),
  deduplicates loaded textures by path/stat/palette with refcounted handles,
  and caches TrueType ASCII glyphs in per-font atlases (including combined
  outline+fill atlases). Game code keeps using `renderer-draw-*`; no manual
  batch begin/end is required, and draw order is preserved by flushing on
  texture/state changes.
- Pure BEAL procedural assets: `examples/lib/png-write.beal` encodes RGBA8 PNGs
  via `file-write-bytes`, `examples/lib/texgen.beal` evaluates texture operator
  recipes (noise, cells, gradients, colorize, blur, twirl, distortion,
  colour/contrast/saturate, blends), and `examples/lib/meshgen.beal` builds
  meshes from primitives + modifiers (subdivide, twist/taper, displace, array,
  merge, transforms) and writes textured `.glb` files for the existing
  renderer3d loader. `BEAL demos/game/procgen_demo.beal` shows the full recipe
  -> asset -> render loop; `test/beal_procgen.beal` covers deterministic
  output. Projects can build their own operator-stack editor on the same
  recipes.
- `blue_fountain_pull.beal` loads core + prelude for every project.

Scripts, configs, look data and level data use the `.beal` extension. The
level-editor data file (`BEAL demos/levels/demo.beal`) is stored as BEAL data and read
with `read-data-file` / written with `write-data`.

## Host contract

BEAL apps implement `(update dt)` and optionally `(render)` plus optional
input event callbacks (`on-key-pressed`, `on-mouse-move`,
`on-mouse-button-pressed`, `on-mouse-button-released`, `on-mouse-wheel`,
`on-touch-down`, `on-touch-move`, `on-touch-up`, `on-touch-cancel`,
`on-text-input`, ...). `--headless` runs the same simulation path.

## Engine-tailored builtins available to BEAL

- simulation/loop: `random-u32`, `simulation-time-us`, `simulation-step-us`,
  `engine-set-tick-rate`, `request-quit`
- entities/state: `entity-create`, `entity-get`, `entity-set`,
  `define-persistent`
- files/levels: `file-read`, `file-write`, `file-write-bytes`, `file-chmod`,
  `mkdir`, `file-exists?`, `file-mtime`, `file-directory?`, `file-delete`,
  `dir-list`, `getenv`, `read-data-file`, `write-data`
- input/events: `key-held?`, `key-pressed?`, `key-released?`,
  `mouse-button-*`, `mouse-pos`, `mouse-delta-x`, `mouse-delta-y`,
  `mouse-clear-delta`, `mouse-capture!`, `touch-count`, `touch-active?`, `touch-x`,
  `touch-y`, `touch-pos`, `touch-pressure`, `input-events`, gamepad queries (including
  D-pad buttons and axis pressed/released edge queries); deadzones, edge
  thresholds and trigger normalization are applied in BEAL from
  `engine-config` `(input ...)`
- rendering: `renderer-*` (window mode, vsync, display usable rect, window
  centering, project font via `renderer-set-font` / `renderer-reset-font`
  / `renderer-push-default-font` / `renderer-pop-font`), `measure-text`,
  SVG loading/parsing and shape flattening (`beal/runtime/svg.beal`; C keeps
  only the generic polygon rasterizer),
  `renderer3d-*` (including
  `renderer3d-set-viewport`, skeleton animation and shader modes;
  `renderer3d-visibility-stats` exposes per-frame main/shadow command,
  occlusion-query and chunk counts, also shown in the F6 visual profiler;
  primitive mesh geometry/aliases, built-in GLSL sources in
  `beal/runtime/shaders/`, shader-mode names and render-setting clamps live in
  BEAL; animation clip lookup/loop wrapping calls the renderer3d binding)
- audio: `sound-*` (software mixer with 64 voices, looping, pitch, panning,
  3D listener/attenuation, fades, master and `"sfx"`/`"music"` bus gains)
- UI libraries written in BEAL: `examples/lib/text-ui.beal`,
  `beal/runtime/ui.beal`, `examples/lib/editable-field.beal`,
  `examples/lib/colour-picker.beal`

## First BEAL app: `BEAL demos/level-editor/main.beal`

Edits `BEAL demos/levels/demo.beal` (`bfe-level-v1`):

```
("bfe-level-v1" name (world-w world-h) (spawn-x spawn-y) platforms goals)
```

`platforms` and `goals` are lists of `(x y w h)` rectangles.
`examples/lib/level-file.beal` validates/reads/writes the format and
`examples/lib/camera2d.beal` provides camera helpers.

Editor controls:
- `1` Select, `2` Platform (click-drag), `3` Spawn, `4` Goal, `5` Erase
- WASD / arrows pan camera; mouse wheel zooms at pointer; middle/right drag pans
- Left click/drag acts with the active tool; Delete removes the selected platform
- `S` saves, `L` loads, `R` resets camera; path field: click to focus, Enter loads
- `F1` opens the global command overlay

The platformer (`BEAL demos/game/platformer_demo.beal`) reads the same level file
and live-reloads `BEAL demos/character-look.beal` when the character editor saves it.

## Hammer-style 3D editor: `BEAL demos/level-editor3d/main.beal`

Edits `BEAL demos/levels/demo3d.beal` (`bfe-level3d-v1`):

```
("bfe-level3d-v1" name (spawn-x spawn-y spawn-z) objects)
("block"    x y z sx sy sz yaw)
("building" x y z preset yaw floors scale)
```

`BEAL demos/level-editor3d/main.beal` renders three orthographic grid viewports
(top/front/side) plus a live 3D viewport into a Hammer-style chrome with menu
bar/dropdowns, toolbar, tool strip, New Objects palette, Object Properties,
and status bar.

Controls:
- `1` Select, `2` Block, `3` Building, `4` Spawn, `5` Erase
- Left click acts in 3D/top/ortho views; right drag orbits 3D camera; wheel
  zooms the hovered view; middle/right drag pans ortho views
- Arrows nudge selected object; `Q`/`E` rotate; `Z`/`X` raise/lower;
  `9`/`0` change building floors; Delete removes selected
- `WASD` pans camera target, `R`/`F` target up/down, Home resets camera
- `S` saves, `L` reloads the current map, `G` toggles grid snap, `U` toggles
  unlit/lit shading (defaults to unlit), F1 opens global commands
- `View` menu or toolbar `Top`/`Front`/`Side`/`3D`/`All` buttons show/hide
  viewports; remaining viewports reflow to fill the view area (e.g. hiding the
  orthographic views fills the area with the 3D viewport)
- `O`, `File -> Open Map...`, or the toolbar `Open` button opens the map file
  browser: type a folder/map path in the location field or navigate with
  Up/Down/Enter/click, `~` expands home, `Esc` cancels. Opening a valid
  `bfe-level3d-v1` `.beal` map switches the editor to that path.
- `Open Map...` also loads `bfe-tscn-v1` converted Godot scenes; visible
  nodes become editable proxy objects, and moving/rotating/deleting them
  updates the 3D scene viewer live (saving writes the node transforms back to
  the scene file). Scene mode fits the orthographic views and camera to the
  scene bounds and disables project runtime transform overrides while editing.
- Projects supply building/model assets through their own external folders
  (configured with `building3d-set-asset-dir` or project files).

## Cutscene timeline editor: `BEAL demos/cutscene-editor/main.beal`

Edits `BEAL demos/cutscenes/demo.beal` (`bfe-cutscene-v1`):

```
("bfe-cutscene-v1" name duration actors camera speech actor-track)
actors      (("Mira" "model.glb" x y z yaw scale [animation]) ...)
camera      ((start duration name yaw pitch distance tx ty tz fov transition follow [tween]) ...)
speech      ((start duration speaker text u v tail-ratio [bubble-u bubble-v]) ...)
actor-track ((actor-id time x y z yaw [animation [visible]]) ...)
```

Camera `tween` is `("tween" end-yaw end-pitch end-distance
end-tx end-ty end-tz end-fov ease)` and interpolates the shot from its start
state to the end state over `duration` (`ease`: `smooth` default, `linear`,
`in`, `out`). Actor and actor-key animation names are optional strings; a key
animation holds until another key overrides it, and playback applies the
model's skeletal animation at the current cutscene time.

`u`/`v` are the normalized tail anchor; the optional `bubble-u`/`bubble-v`
fields store the normalized bubble-box center so the bubble can sit
independently from its tail anchor. The optional `sockets` field is an
ordered typed word-socket list (inspired by SWAT's `Sentence.WordSocket`):
`(("text" "words" 0) ("wait" "" 0.5) ("shake" "words" 2.0))`. Text sockets
are plain text, `wait` pauses typewriter reveal for its seconds value, and
`shake` renders its characters with a jitter amplitude in pixels. Existing
7/9-field events remain valid plain-text events.

Controls:
- `Space` play/pause, `S` save, `L` reload, `O`/`W` or **File -> Open...**
  open the cutscene/world browser (the toolbar `Open` button does the same),
  `C` toggle camera move mode, `Delete` remove selected event,
  `Left`/`Right` nudge event time, `Home` seek 0, `Tab` cycle active actor
- Timeline: Camera and Speech lanes plus one lane per cutscene actor (each
  actor's keys are edited/dragged on its own lane); click event to select;
  drag event blocks to move them; drag the left edge of a camera/speech clip
  to trim its start (keeping the end fixed) or the right edge to extend/shrink
  its duration, like a video editor; click/drag ruler or empty track to scrub
  the playhead. The layer list has a vertical scrollbar (mouse wheel over the
  timeline also scrolls) and a **New Layer** button opening a chooser for
  Actor Layer (character), Camera Shot, Speech Event, and Actor Key.
  Timeline zoom: `Ctrl`+wheel zooms around the mouse pointer, `Z`/`X` zoom
  around the playhead, `Shift`+wheel pans the zoomed view, and `0` resets to
  fit. Ruler ticks and event hit boxes follow the visible time window.
- Clips: toolbar **Copy**, **Paste**, **Delete**, and **New Clip** buttons
  (`Ctrl+C`/`Ctrl+V`, `Delete`/`Backspace`) operate on the selected timeline
  clip. Selected camera/speech clips show edge handles; dragging an edge
  snaps and resizes the clip with a minimum duration of 0.1s (and edge hits
  take priority when clips overlap). Pasting inserts a copy at the current
  playhead time and selects it;
  actor-key copies preserve actor and animation, speech copies preserve text
  and sockets, and camera copies preserve tween/follow data. **New Clip**
  opens a chooser for Camera Clip, Speech Clip, or Actor Key Clip at the
  playhead.
- Inspector: click a numeric field to type directly (Backspace/Delete edit
  digits, Esc/Enter finishes and normalizes); click the speech Text field to
  type. Degree fields display degrees and store radians in the cutscene data.
- Speech bubbles in the preview: select a speech event to see its orange
  bubble outline and cyan anchor gizmo. Drag the bubble box to move the bubble
  center, or drag the anchor crosshair to move only the tail anchor; both
  update the event's structured fields live (and ignore camera orbit while
  grabbing a bubble/anchor handle).
- Speech word-sockets: selected speech events get a **Speech sockets** list in
  the Inspector with `Add Text` / `Add Wait` / `Add Shake` / `Remove`
  buttons. Click a socket row to select it; edit text sockets with the socket
  text field, and edit wait seconds / shake amplitude directly in the numeric
  field. Sockets are structured records (not inline markup), so waits and
  shaky text run in playback and the editor preview.
- Camera tweening: selected camera shots get **Add Tween** / **Remove Tween**,
  **Edit: Start/End**, and **Ease** controls in the Inspector. Adding a tween
  copies the current shot state as the end state; camera move mode then edits
  whichever state is selected (`Edit: End` seeks near the shot end so the
  preview shows it), and the preview draws the camera tween path with start
  and end markers.
- Actor gizmos: selecting an actor key shows a 3D transform gizmo in the
  preview — red/green/blue axis handles move the key's X/Y/Z position and the
  yellow ring/yaw pointer follows the model's projected facing direction so
  ring drags rotate in the same visual direction as the handle. The
  selected/active actor's key path is drawn as a blue polyline with key
  points. The Inspector has an **Animation** dropdown listing the selected
  actor model's skeletal animation names (plus `none`); choosing one updates
  the selected key. The dropdown supports click and Up/Down/Enter/Esc
  navigation.
- Characters: the Inspector has **Add Character** / **Change Model** (and the
  no-selection inspector has **Add Character...**) which open a picker of
  `.glb` models discovered in the loaded world and configured worlds'
  `assets/models/characters` folders. The picker shows a live 3D preview of
  the highlighted model. Adding creates a cutscene actor record at the origin;
  changing swaps the selected actor's model while preserving its keys and
  animation, and the preview updates immediately.
- Freecam mode (`G` or `Freecam` toolbar button): toggles a preview-only
  camera independent of cutscene camera shots and actor data. It copies the
  active shot camera on entry (and focuses on the selected actor key when one
  is selected), then `W`/`A`/`S`/`D` + `R`/`F` pans, dragging rotates
  (`V` orbit/look), and the wheel zooms. Moving the freecam or editing actor
  gizmos there never changes cutscene camera shots.
- Camera move mode (`C` or `Cam` toolbar button): `W`/`A`/`S`/`D` moves the
  active/selected camera shot target (Shift faster), `R`/`F` moves target
  up/down, dragging in the preview rotates yaw/pitch, and the mouse wheel
  adjusts distance. `V` toggles rotation mode: **orbit** rotates around the
  target (target fixed, eye swings around it) vs **look** rotates the camera
  itself in place (eye fixed, look target swings). Changes update the shot
  data live; right/middle drag also rotates in preview.
- Toolbar: New/Open/Save, Play/Pause, Stop, Loop, Add Shot, Add Speech,
  Add Actor Key, Actor cycle, World (opens the world browser), No World, Cam
- Runtime cutscenes set the player `finished` state at the end when not
  looping (`cutscene-player-finished?` / `cutscene-player-acknowledge-end`);
  `cutscene_demo` and interactive world cutscenes hold on “press
  Space/Enter to continue” instead of jumping straight back into playback.
- World preview: the `World` browser starts in the configured worlds folder
  (`worlds.beal` or `BFE_WORLDS_DIR`) and can load a world folder,
  `manifest.beal`, `bfe-level3d-v1` map (blocks/buildings, with a
  project-local `assets/models/buildings` folder resolved relative to the
  world root), `bfe-tscn-v1` converted scene (`CSGBox3D`/`CSGPolygon3D`/
  model/sky batches, rendered with the cutscene camera), or a `bfe-cutscene-v1`
  file. Loading a world folder/manifest also loads its first
  `cutscenes/*.beal` when present; relative actor model paths resolve against
  the loaded world root. Structural actor instances
  (`stages/actors/actor_*.tscn` or `Actor*` nodes) are resolved/drawn as actors
  or proxy markers and listed in `(ce-world-actors)`; folder selection
  auto-detects `scenes/*.beal` then `levels/*.beal`. `tscn-viewer` can resolve
  actor models when the Godot `res://` root is available
  (`BFE_GODOT_RES_ROOT`, the world's `scene_editor.beal`, or a matching world
  root). Loading a scene also runs the world's `project_objects.beal` and
  `scene_editor.beal` hooks with its project root exposed as
  `scene-project-root`, matching the map editor so converted scenes keep their
  textured building/prop resolvers. `No World` returns to the
  default preview stage. The pure BEAL
  `examples/lib/tscn-cutscene-export.beal` (CLI
  `tools/tscn_cutscene_export.beal`; optional Python reference
  `tools/tscn_cutscene_export.py`) converts a Godot scene's `CameraAnimation`
  AnimationPlayer plus its `.dialogue` file into a `bfe-cutscene-v1` timeline
  (camera shots/tweens using Godot key transitions and resolved PhantomCamera
  follow/look-at poses, actor-track keys, speech events with
  `[wait=]`/`*shake*` sockets, and dialogue beats such as `move_to_name`,
  `walk_chara_name`, `turn_to_name`, `set_cam_fov_name`).
  Pass `BFE_CUTSCENE_INCLUDE_UNREFERENCED=1` (or `--include-unreferenced` on
  the Python reference) to also append AnimationPlayer clips the
  dialogue never plays.
- `BEAL demos/game/cutscene_demo.beal` plays the same cutscene data at runtime.
