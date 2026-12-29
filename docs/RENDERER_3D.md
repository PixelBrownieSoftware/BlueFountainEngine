# 3D Renderer — Minimal Design

## Goal

A small, fast-to-iterate 3D path that reuses BFE's existing SDL3 window and
`Renderer2D` present path so UI (BEAL text and 2D overlays) can be drawn
over 3D immediately. The prototype now has a real GPU pipeline plus a CPU
fallback for headless/stub environments.

## Ownership

**C owns only the 3D backend:** `.glb` decoding, model/shader/texture
resources, GPU/CPU draw submission, skinning sampling and the generic
model/mesh API. **BEAL owns content and policy:** built-in primitive mesh
geometry and kind aliases (`beal/runtime/renderer3d_shapes.beal`), shader-mode
name/alias mapping, animation clip selection and loop-time wrapping,
render-setting validation/clamps (`beal/runtime/runtime_native.beal`), and the
built-in GLSL sources under `beal/runtime/shaders/` (loaded by BEAL and passed
to the backend compiler).

## What is implemented (`renderer_3d.c`, `renderer_3d_gpu.c`, BEAL runtime)

- **Static glTF 2.0 binary (`.glb`) loading**
  - Embedded JSON parser + BIN buffer views/accessors.
  - POSITION / NORMAL / TEXCOORD_0 / JOINTS_0 / WEIGHTS_0 attributes,
    uint8/16/32 indices, triangle mode only.
  - Runtime textures use nearest filtering (pixel-art / pixelated look).
    Textured built-in primitives and UV-less textured meshes use world-space
    triplanar 1-unit UV tiling; GLB UVs are used directly when present.
  - Node hierarchy with matrix or TRS (translation/rotation/scale) transforms;
    skinned verts stay in bind space and duplicate unskinned rest meshes are
    dropped when an equivalent skinned mesh exists.
  - Skins with inverse bind matrices and skeletal animations: STEP/LINEAR
    translation/rotation/scale channels, quaternion SLERP for linear keys,
    joint matrices computed per draw; BEAL resolves clip names/indices and
    wraps loop time before asking the backend to sample a pose.
  - PBR `baseColorFactor`, `KHR_materials_unlit`, `doubleSided`, and embedded
    `baseColorTexture` images (PNG/JPEG via `stb_image`).
  - `.gltf` + external `.bin` is not handled yet; only self-contained `.glb`.
- **Built-in primitives**: `cube`/`box`, `plane`/`quad`, `pyramid`, `sphere`,
  built as BEAL-owned procedural meshes via `renderer3d-create-mesh` and
  cached by model id; the C backend contains no hardcoded primitive geometry.
- **Runtime procedural meshes**: create triangle meshes from interleaved
  position/normal/uv vertices + indices (`renderer3d-create-mesh`), draw them
  with `renderer3d-draw-model` or `renderer3d-draw-model-textured`. Used for
  `CSGPolygon3D` extrusion in converted Godot scenes.
- **Real GPU backend (OpenGL ES 3 via SDL3's `opengles2` renderer context)**
  - Compiled GLSL ES 3.00 vertex/fragment shaders (runtime compiled, no
    external shader compiler needed).
  - Offscreen FBO color + depth renderbuffer, hardware depth test, per-pixel
    directional + ambient lighting, alpha discard/blending, backface culling
    for non-double-sided materials.
  - GPU skinning: joint matrices uploaded as a float texture (`RGBA32F`,
    `texelFetch` in the vertex shader), no per-frame CPU vertex transform.
    A persistent CPU scratch buffer packs the matrices without per-upload
    malloc/free, and each skin is uploaded at most once per render pass and
    reused across its primitives and draw commands.
  - Renders into an FBO cache (keyed by viewport size, LRU capped) then blits
    into SDL_Renderer's current framebuffer, saving/restoring GL state around
    the pass so the 2D UI overlay continues to work. Viewports of different
    sizes reuse their cached FBOs instead of recreating them every frame.
    Falls back to the CPU triangle path when no GLES3 context is available
    (stub/dummy SDL drivers).
  - GPU instancing for `renderer3d-draw-model-batch`: flat 13-number records
    are converted to per-instance matrices/tints and drawn with
    `glDrawElementsInstanced`, so converted scenes with thousands of building,
    floor and fence instances use a handful of draw calls per model group.
  - Shared instance stream: all frame commands are packed into one contiguous
    `frame_instances` array and uploaded once per frame into a persistent
    streaming VBO with `glBufferSubData` (capacity grows only when needed).
    Shadow and main passes bind slices of that same buffer through instanced
    attribute offsets instead of re-uploading per primitive and per pass.
  - Static batch cache: `renderer3d-create-batch-cache`,
    `renderer3d-update-batch-cache`, `renderer3d-draw-batch-cache` and
    `renderer3d-free-batch-cache` (plus primitive wrappers) keep precomputed
    instance matrices in a persistent GPU VBO and upload only when BEAL calls
    update after the scene changes. Draw-distance culling is still evaluated
    per frame; fully visible batches use the cached VBO directly and partially
    culled batches copy the visible matrices into the dynamic frame stream.
  - Queued GPU draws capture the active shader mode (`default`/`unlit`/
    `hit-fx`/`scroll`) when submitted, so mixed-mode frames keep per-draw
    shading when the queue flushes.
  - Directional shadow mapping: draw calls are queued per frame, rendered to a
    depth-only shadow map from the directional light's orthographic view, then
    shaded with 4-tap PCF shadowing on the direct light term (ambient remains).
    Shadow range auto-fits to camera distance or can be fixed with
    `renderer3d-set-shadow-range`.
  - GL state and uniform caching: program, unit texture bindings, culling
    state and the hot per-draw uniform values are only changed when they
    differ from the cached state; custom shader frame uniforms upload once per
    program per pass, and caches are invalidated around saved/restored state.
  - View-frustum culling: normalized planes extracted from the camera
    view-projection matrix test each single draw, dynamic batch instance and
    static cache chunk/instance by bounding sphere. Fully off-screen instances
    are skipped before command submission; partially visible static batches
    copy only their visible instances into the dynamic stream. Draw-distance
    culling remains combined with the frustum test.
  - BEAL draw-plan ordering: `examples/lib/tscn-viewer.beal` partitions its
    plan entries through `renderer3d-batch-cache-opaque?` so opaque batches
    draw before alpha/transparent batches (preserving relative order within
    each class). This puts all building/opaque occluders in the clean opaque
    prefix queried by the occlusion stage without changing engine command
    ordering for other callers.
  - Independent shadow caster visibility: the shadow pass builds its own
    caster list from single draws, dynamic batches and static cache chunks
    tested against the light's orthographic shadow frustum (respecting camera
    draw distance), ignoring the main camera frustum and main-camera occlusion.
    Off-screen or occluded objects inside the shadow box still cast shadows;
    shadow instances are compacted into their own streaming VBO and merged
    like opaque draws.
  - Conservative GPU occlusion culling for opaque static batch caches
    (enabled by default when GLES3 occlusion queries are available):
    - Cache instances are partitioned into spatial XZ chunks (default
      cell size 16 world units). Batches occupying up to 256 grid cells keep
      one chunk per cell; larger sparse batches merge Morton-consecutive cells
      toward ~128 instances per chunk so the query budget covers them. Chunk
      AABBs bound the instance spheres and are re-derived when BEAL updates
      the cache or changes the chunk size.
    - Occlusion queries are issued immediately after the opaque prefix of the
      main command list (the last opaque command before the first non-opaque
      draw), while depth contains only opaque geometry. Later opaque draws are
      omitted from that frame's occluder set (conservative: fewer chunks can be
      hidden, never false-hidden). Each visible chunk candidate is tested with
      a `GL_ANY_SAMPLES_PASSED_CONSERVATIVE` query drawing the chunk AABB with
      the depth-only shadow program. Results are polled asynchronously on the
      next frame with `GL_QUERY_RESULT_AVAILABLE`; `GL_QUERY_RESULT` is only
      read once available, never blocking. A query result is used on the
      following frame and stale results are cleared to visible. Query
      candidates are scheduled fairly: previously occluded chunks are
      retested first, each class selects least-recently-queried chunks first
      with larger projected chunks breaking ties, and a quarter of the
      budget is reserved for visible candidates when both classes exist so
      new occluders are not starved. The per-frame query cap defaults to 128
      (0 disables; tuned from 64/128/256 measurements on a heavy converted
      scene where 64/128 matched 256's culled-chunk count at lower query
      cost) and clears occluded state for chunks that miss a slot
      (frustum-only fallback).
    - Contiguous visible chunks from the same static cache are merged back
      into one instanced draw at flush time (in both main and shadow passes),
      so complete or partially occluded caches keep large batches without
      losing per-chunk occlusion/frustum granularity.
    - Occluded chunks skip only the main color draw. The independent shadow
      caster list still includes them whenever they intersect the shadow
      frustum, so shadows do not pop when the visible camera is blocked.
      Transparent/alpha-tinted caches, custom shaders and multi-viewport/
      sub-rect passes are never occlusion-skipped; opaque draws after the
      first non-opaque draw are conservatively omitted as occluders for that
      frame (frustum-only fallback for those draws).
    - `renderer3d-set-occlusion-culling`, `renderer3d-set-occlusion-chunk-size`
      and `renderer3d-set-occlusion-query-cap` tune/disable the stage; BEAL
      still owns static batch cache policy and dirty tracking.
  - Visibility diagnostics: per-frame GPU counters are available through
    `renderer3d-visibility-stats` (main commands, shadow commands, occlusion
    queries issued, chunks occluded, chunks skipped, shadow cache chunks) and
    `renderer3d-visibility-stat index` for tests/tools. The F6 visual profiler
    overlay displays them on its `3D main ... shadow ...` line;
    `test/renderer3d_visibility_probe.sh` runs a GPU regression probe that
    verifies an occluded chunk is skipped while off-camera and occluded chunks
    stay in the shadow caster list.
  - Draw-call merging/sorting: at GPU flush time, maximal runs of opaque
    built-in draws are sorted by shader/model/texture/state key and compatible
    dynamic commands are merged into one instanced draw; dynamic instance data
    is compacted into one frame stream. Potentially transparent draws (alpha
    tints, alpha textures, partial material alpha or custom shaders) are kept
    in original submission order as sorting barriers.
- **Procedural sky background**: `renderer3d-set-sky` renders a full-screen
  Godot `ProceduralSkyMaterial`-style gradient from camera rays (top/horizon
  and ground-horizon/ground-bottom colors, curve and energy multiplier).
  `renderer3d-clear-sky` disables it.
- **Distance fog and draw distance**: the GLSL fragment shader fades fragments
  toward a fog color between `fog_start` and `fog_end` based on camera distance
  (`renderer3d-set-fog r g b start end`, `renderer3d-clear-fog`). Draw distance
  (`renderer3d-set-draw-distance distance`, `0` disables) culls far instances
  during GPU batch submission, accounting for per-model bounds and instance
  scale so large ground/building pieces don't pop at the edge. The CPU fallback
  ignores fog (GLES3 shader path only).
- **Material/shader modes** (`renderer3d-set-shader`):
  - `"default"` — lit or unlit (per GLB `KHR_materials_unlit`) textured/colored
  - `"unlit"` — forced unlit
  - `"hit-fx"` — ported Godot `bullets/hit_fx.gdshader`
  - `"scroll"` — UV-offset scrolling texture
  - any loaded custom shader name (see Programmable GLSL shaders below)
- **Programmable GLSL shaders** (`renderer3d-load-shader`,
  `renderer3d-set-shader-uniform`): `.vert`/`.frag` files in GLSL ES 3.00
  (`#version 300 es`) are read from disk, compiled at runtime, and linked into
  a custom program. Vertex input locations and the standard `u_*` uniform
  contract match the built-in shader (attributes `a_pos`, `a_normal`, `a_uv`,
  `a_joints`, `a_weights`, `a_inst0..3`, `a_tint`; standard uniforms `u_model`,
  `u_viewproj`, `u_light_vp`, `u_skinned`, `u_instanced`, `u_joints`,
  `u_texture`, `u_shadow_map`, `u_shadows_enabled`, `u_shadow_texel`,
  `u_triplanar`, `u_has_texture`, `u_color`, `u_shader_mode`, `u_unlit`,
  `u_invert`, `u_uv_scroll`, `u_ambient`, `u_light_dir`, `u_light_color`,
  `u_cam_pos`, `u_fog_color`, `u_fog_range`, `u_fog_enabled`). Any other active
  uniform is reflected and can be set numerically per shader; values survive
  `renderer3d-reload-shaders`. Compile/link errors are logged to stderr and the
  previous valid program is kept. In headless/no-GLES3 environments shaders are
  accepted and stored (CPU fallback keeps the built-in software shading).
  `examples/shaders/standard.vert` and `examples/shaders/glow.frag` are the
  reference templates.
- **CPU fallback** keeps the previous software projection/near-clip/painter
  sort path using `renderer_2d_draw_triangles`; skinning/animation is GPU-only
  (fallback displays the bind pose).

## API exposed to scripts

- `(renderer3d-load-model path)` -> model id | nil
- `(renderer3d-free-model id)`
- `(renderer3d-model-bounds id)` -> `(minx miny minz maxx maxy maxz)`
- `(renderer3d-set-viewport x y w h)` — restrict 3D output to a sub-rectangle
  (pass `0 0 0 0` for full-window output); used by the 3D editor layout.
- `(renderer3d-begin ex ey ez tx ty tz ux uy uz fov [near far])`
- `(renderer3d-set-light dx dy dz r g b)`
- `(renderer3d-set-ambient r g b)`
- `(renderer3d-create-mesh vertices indices)` -> model id | nil; `vertices` is
  a flat list of 8-number records `(px py pz nx ny nz u v)` and `indices` is a
  flat triangle index list. Free with `renderer3d-free-model`.
- `(renderer3d-draw-model id x y z sx sy sz yaw pitch roll r g b a)`
- `(renderer3d-draw-model-textured id texture-id x y z sx sy sz yaw pitch roll r g b a)`
  — draw a model/procedural mesh with a runtime PNG texture id.
- `(renderer3d-draw-primitive kind x y z sx sy sz yaw pitch roll r g b a)`
- `(renderer3d-draw-model-batch id records)` / `(renderer3d-draw-primitive-batch kind records)`
  — submit a prebuilt flat list of 13-number records (x y z sx sy sz yaw
  pitch roll r g b a repeated) in one call and return the record count.
  Both model and primitive batches (plain and textured) use GPU instancing on
  the GLES3 backend — one instanced draw call per model/kind/texture group
  instead of per-record commands. Use these for cached static scenes: calling
  the per-object bindings hundreds of times per frame allocates huge BEAL
  argument lists and causes GC churn.
- `(renderer3d-draw-model-batch-offset id records dx dy dz)`,
  `(renderer3d-draw-primitive-batch-offset kind records dx dy dz)` and
  `(renderer3d-draw-primitive-textured-batch-offset kind texture-id records dx dy dz)`
  — same batched paths with a per-batch translation offset applied to every
  record (used for animated/infinite-scroll scene blocks).
- Static/dirty-tracked batch cache:
  - `(renderer3d-create-batch-cache model-id records dx dy dz)` -> cache id | nil
  - `(renderer3d-update-batch-cache cache-id model-id records dx dy dz)` -> bool
  - `(renderer3d-create-primitive-batch-cache kind records dx dy dz)` -> cache id | nil
  - `(renderer3d-update-primitive-batch-cache cache-id kind records dx dy dz)` -> bool
  - `(renderer3d-draw-batch-cache cache-id texture-id force-triplanar)` -> bool
  - `(renderer3d-draw-batch-cache-offset cache-id texture-id force-triplanar dx dy dz)`
    -> bool — draw a cached batch translated by `(dx dy dz)` in the vertex
    shader (`u_offset` in the built-in and shadow vertex shaders) without
    rebuilding or re-uploading the cache.
  - `(renderer3d-create-draw-plan entries)` -> plan id | nil — persistent
    ordered native draw plan. `entries` is a flat staged list of
    `cache-id texture-id force-triplanar` triples (the BEAL wrapper stages the
    flat list for the host). A plan is drawn inside
    `renderer3d-begin`/`renderer3d-end` with
    `(renderer3d-draw-plan plan-id dx dy dz)` -> bool, applying the same
    shader translation offset to every entry; release it with
    `(renderer3d-free-draw-plan plan-id)`. Plans avoid per-frame BEAL list
    traversal and host call setup for dense scenes and scrolling groups.
  - `(renderer3d-free-batch-cache cache-id)` -> bool
  - Use the create/update functions when the scene records change, then draw
    the cache each frame inside `renderer3d-begin`/`renderer3d-end`. The
    cache owns the transformed instance data and uploads it to the GPU once
    per update; draw-distance culling still applies per frame.
  - `examples/lib/tscn-viewer.beal` uses static batch caches and native draw
    plans for loaded model, texture, primitive and polygon groups; scene
    populate/replace bumps a generation so existing caches update in place and
    stale groups are swept. Scroll-block groups reuse one cached plan with a
    per-frame shader offset instead of staging records in BEAL.
- `(renderer3d-load-texture path)` -> texture id | nil (PNG via stb_image,
  cached by path), `(renderer3d-free-texture id)`
- `(renderer3d-draw-primitive-textured kind texture-id x y z sx sy sz yaw pitch roll r g b a)`
  and `(renderer3d-draw-primitive-textured-batch kind texture-id records)` —
  textured versions of the primitive draw calls using the runtime PNG cache.
  `renderer3d-draw-primitive-textured-batch-offset` adds `dx dy dz` like the
  other batch-offset variants.
- `(renderer3d-end)`
- Custom shaders:
  - `(renderer3d-load-shader name vert-path frag-path)` -> `#t|#f` — load (or
    reload) a named GLSL ES 3.00 vertex/fragment pair. Saving/reloading the
    shader files and calling `(renderer3d-reload-shaders)` recompiles them in
    place without restarting the game.
  - `(renderer3d-reload-shaders)` -> `#t|#f`
  - `(renderer3d-shader-loaded? name)` -> `#t|#f`
  - `(renderer3d-set-shader-uniform shader-name uniform-name value...)` —
    set a `float`/`int` (1 value), `vec2`/`vec3`/`vec4` (2/3/4 values),
    `mat3` (9 values) or `mat4` (16 values) uniform.
  - Select it for subsequent draws with `(renderer3d-set-shader name)`.
- Shader modes for subsequent draws:
  - `(renderer3d-set-shader "default" | "unlit" | "hit-fx" | "scroll" | <custom-name>)`
  - `(renderer3d-set-shader-invert 0..1)` — Godot `bullets/hit_fx.gdshader`
    mix(tex, 1-tex, invert); GPU shader does the mix per pixel; CPU fallback
    uses a prebuilt inverted texture.
  - `(renderer3d-set-shader-scroll u v)` — UV offset for the
    `stages/locations/scrolling_model.gdshader` style texture scroll.
- `(renderer3d-set-clear r g b a)` — FBO clear color.
- `(renderer3d-set-sky top-r top-g top-b horizon-r horizon-g horizon-b
  ground-horizon-r ground-horizon-g ground-horizon-b ground-bottom-r
  ground-bottom-g ground-bottom-b sky-curve ground-curve energy)` and
  `(renderer3d-clear-sky)` — procedural sky background.
- `(renderer3d-set-ignore-unlit #t|#f)` — ignore `KHR_materials_unlit` on
  subsequently loaded models (for converted scenes whose source GLBs were
  exported with the flag although the Godot materials are lit).
- `(renderer3d-set-shadows #t|#f)` — enable/disable the directional shadow
  map (enabled by default; requires the GLES3 backend).
- `(renderer3d-set-shadow-range radius)` — fix the orthographic shadow coverage
  radius in world units (`0` restores automatic camera-distance fitting).
- `(renderer3d-set-occlusion-culling #t|#f)` — enable/disable conservative
  GPU occlusion culling for opaque static batch caches (enabled by default
  when supported).
- `(renderer3d-set-occlusion-chunk-size size)` — XZ grid chunk size in world
  units for static batch occlusion chunks (default 16, clamped 1..512;
  existing caches rebuild their chunks).
- `(renderer3d-set-occlusion-query-cap cap)` — maximum occlusion queries
  issued per frame (default 128, clamped 0..1024; `0` disables chunk
  occlusion and uses frustum-only culling).
- `(renderer3d-set-fog r g b start end)` / `(renderer3d-clear-fog)` — GLSL
  distance fog blended toward color `(r g b)` between `start` and `end` world
  units from the camera.
- `(renderer3d-set-draw-distance distance)` — cull instances beyond `distance`
  world units (`0` disables culling). Pair with fog end/far plane for a smooth
  Minecraft-style horizon; the tscn viewer exposes helper wrappers
  `tscn-viewer-set-draw-distance`, `tscn-viewer-set-fog`, and
  `tscn-viewer-clear-fog`.
- Animation:
  - `(renderer3d-model-animations id)` -> list of animation names
  - `(renderer3d-set-model-animation id name time)` — set per-model animation
    and pose time in seconds (nil/empty name resets to bind pose). Clip-name
    lookup, numeric-index fallback and loop-time wrapping happen in the C
    renderer binding, so hot playback does not rebuild clip-name lists in
    BEAL every frame.

### Shader feature coverage

- **Built-in modes:** `hit-fx` invert flash, `scroll` UV offset, unlit, and the
  default lit textured/colored material path are implemented in GLSL ES 3.00.
  Built-in and shadow vertex shaders also accept the per-draw translation
  uniform `u_offset` used by batch-cache offset draws and draw plans.
- **Programmable shaders:** custom `.vert`/`.frag` pairs can replace those
  modes for a draw via `renderer3d-load-shader` / `renderer3d-set-shader`; the
  engine reflects arbitrary custom uniforms and supplies the standard
  attribute/uniform contract.
- **Not built-in yet:** post-processing passes, screen-space effects,
  palette-snap, dual-texture masks, and vertex-lag/blade-smear effects can be
  written as custom shaders or added to the renderer when needed.

`examples/lib/camera3d.beal` provides a small orbit camera helper.

## Why this shape

- Reuses SDL's existing renderer/window/font pipeline and UI overlay path, so
  there is no second window/context and zero extra runtime dependencies.
- Raw GLES3 calls interop with SDL_Renderer's context (which is `opengles2` on
  Linux/X11): state is saved/restored around the 3D FBO pass, then the FBO is
  blitted before the 2D UI overlay draws.
- GPU vertex buffers + shader skinning handle characters at 60 Hz; the CPU
  fallback exists only for environments without GLES3.

## Known limitations / next optimization steps

1. **FBO blit round-trip** — 3D is rendered offscreen then blitted; a future
   pass should move 2D UI and 3D into one GPU pipeline / SDL_GPU renderer.
2. **Skinning/animation is GPU-path only** — the CPU fallback shows bind pose.
   Animation weights/morph targets are not supported yet.
3. **LOD and texture deduplication** — draw-distance bounds culling and GPU
   instancing are in place; add LOD and texture deduplication.
4. **No mipmaps/compression** — textures are uploaded RGBA8 with nearest
   filtering for model textures; add mip generation and optional compressed
   formats. Conservative GPU occlusion culling is implemented for opaque
   static batch caches; dynamic batches and skinned/animated instances remain
   frustum-culled only.
5. **Only `.glb`** — support external `.gltf` and compressed meshes (Draco)
   only if models need it.
6. **Remaining Godot shaders** listed above are still candidates for the
   shader/material system.

## Test assets and external worlds

The engine demo `BEAL demos/game/renderer3d_demo.beal` uses built-in primitives
only. External world projects can load their own `.glb` model/character
collections at runtime (with skeletal animations and the `hit-fx` shader
invert pulse) through project-relative asset paths. Note: materials marked
`KHR_materials_unlit` stay unlit, and backface culling hides duplicated
inverted-hull outline primitives when they are present.

## Stackable building assets

`tools/extract_glb_nodes.beal` extracts nodes from a `buildings.glb` asset into
standalone `.glb` pieces for a project asset folder;
`examples/lib/buildings3d.beal` stacks a storefront/base mesh plus repeated
upper-floor meshes in BEAL (projects configure `building3d-set-asset-dir`,
with primitive fallback when assets are absent).
