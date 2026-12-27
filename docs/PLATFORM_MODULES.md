# Platform Modules — Architecture

## Design principle

**`main.c` does not hardcode platform modules.** The native runtime host
iterates the `PlatformModule` registry and loads whatever modules
`engine.beal` selects (with renderer/audio modules skipped in headless/ARC
modes). The host may also resolve known service backends by name
(`renderer`, `renderer3d`, `sound`) to back direct typed host ops. Adding a
new module (physics, networking, etc.) requires no changes to `main.c`.

## Files

| File | Purpose |
|------|---------|
| `anima/include/platform_module.h` | Vtable interface + registry functions |
| `anima/src/platform_modules.c` | Module registry |
| `anima/src/platform_module_renderer.c` | Renderer module adapter |
| `anima/src/platform_module_sound.c` | Sound module adapter |
| `anima/include/game_context.h` | `GameContext` with `LoadedModule[16]` array |
| `anima/src/platform_module_renderer3d.c` | 3D renderer module adapter |

## The vtable

```c
struct PlatformModule {
    const char *name;          /* "renderer", "renderer3d", "sound" */

    void *(*create)(void);                              /* allocate backend */
    void (*destroy)(void **backend);                    /* free backend */
    bool (*init)(void *backend, struct GameContext *ctx); /* open device, etc. */
    void (*shutdown)(void *backend, struct GameContext *ctx);
    void (*frame_begin)(void *backend);                 /* optional: begin/clear */
    void (*render)(void *backend);                      /* optional: module-owned draw */
    void (*frame_end)(void *backend);                   /* optional: end/present */
};
```

Each module implements this vtable and is listed in the registry
(`platform_modules.c`). Modules that can't initialize (e.g. SDL3 absent)
return `false` from `init()` and cause platform initialization to fail in the
host.

## How BEAL loads modules

1. BEAL reads `examples/config/engine.beal` (no C config parsing).
2. It walks the `(modules ...)` entry and calls the `load-module` host op
   for each module name; the host `create()`s the backend and records it.
3. BEAL resolves window options and calls `platform-init`, which calls
   `renderer_2d_init` and then each module's `init(backend, ctx)` in order.
4. In the interactive loop, each frame calls each module's `frame_begin()`,
   executes BEAL `render`, calls each module's `render()`, then `frame_end()`.
5. Headless and ARC/CLI modes skip renderer/renderer3d/sound loading.
6. On shutdown, call `shutdown()` then `destroy()` in reverse order.

BEAL calls platform services through typed host ops (`NH_OP_*`); there is no
C BEAL evaluator, value heap or binding-registration environment.

## Config-driven selection

`examples/config/engine.beal` lists active modules:

```lisp
((modules (renderer renderer3d sound))
 (window (title "BlueFountain") (width 1280) (height 720))
 ...)
```

Each module entry can be a bare symbol (`renderer`) or a list with a backend
override (`(renderer "sdl3")`). In headless mode, `renderer` and `sound` are
skipped regardless of config.

## Module lifecycle

| Phase | Who calls | What happens |
|-------|-----------|--------------|
| create | BEAL `load-module` op → host | Allocate backend state |
| init | BEAL `platform-init` op → host | Open SDL device/audio backend |
| frame_begin | host (each frame) | Open/clear frame (renderer only) |
| render | host (each frame) | Module-owned drawing after BEAL `render` |
| frame_end | host (each frame) | End/present frame (renderer only) |
| shutdown | host (reverse order) | Close device, pause audio |
| destroy | host (reverse order) | Free backend memory |

## BEAL access

BEAL never knows which C module provides a service: `beal/runtime/runtime_native.beal`
wraps the typed host ops as `renderer-*`, `renderer3d-*`, `sound-*`, file and
input functions. Policy, validation, channel/mode names and batch replay live
in BEAL; C exposes only platform primitives.

## Adding a new module

1. Create `anima/include/<module>.h` (backend API)
2. Create `anima/src/<module>.c` (backend implementation)
3. Create `anima/src/platform_module_<module>.c` (vtable adapter)
4. Add the module interface to the registry in `platform_modules.c`
5. Rebuild — `main.c` needs no changes (wire any new public host ops in
   `native_runtime_host.c` and BEAL separately)

Physics, networking, and other systems follow this same pattern. They stay in
BEAL unless a hardware bottleneck requires a C module.
