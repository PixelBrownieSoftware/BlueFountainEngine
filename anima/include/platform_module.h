#ifndef PLATFORM_MODULE_H
#define PLATFORM_MODULE_H

#include <stdbool.h>
#include <stddef.h>

struct GameContext;

typedef struct PlatformModule PlatformModule;

/*
 * PLATFORM_MODULE.H
 *
 * Vtable interface for pluggable platform modules (renderer, renderer3d,
 * sound, physics, networking, etc.). The native runtime host iterates the
 * registry for module lifecycle and frame callbacks, and resolves specific
 * service backends by module name for direct typed host ops.
 *
 * Each module (renderer, sound, etc.) implements this vtable and is listed in
 * platform_modules.c. Config (engine.beal) selects which modules are active.
 */

struct PlatformModule {
    const char *name;          /* e.g. "renderer", "renderer3d", "sound" */

    /* Allocate backend state. Returns NULL if the module cannot be created
     * (e.g. SDL3 not compiled in). */
    void *(*create)(void);

    /* Free backend state. */
    void (*destroy)(void **backend);

    /* Initialize the backend (open SDL device, etc.). Return false on
     * failure; the host treats platform init as failed. */
    bool (*init)(void *backend, struct GameContext *ctx);

    /* Shut down the backend. */
    void (*shutdown)(void *backend, struct GameContext *ctx);

    /* Prepare a frame before BEAL render runs (begin frame, clear). Optional. */
    void (*frame_begin)(void *backend);

    /* Draw module-owned content between frame_begin and frame_end. Optional. */
    void (*render)(void *backend);

    /* Finish a frame after BEAL render runs (end frame, present). Optional. */
    void (*frame_end)(void *backend);
};

/* Registry: returns the module at index, and total count. */
const PlatformModule *platform_module_at(size_t index);
size_t platform_module_count(void);

/* Look up a loaded backend by module name. Returns NULL if not loaded. */
void *platform_module_backend_by_name(const struct GameContext *ctx, const char *name);

#endif // PLATFORM_MODULE_H
