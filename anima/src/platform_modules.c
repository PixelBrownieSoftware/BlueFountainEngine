#include "platform_module.h"
#include "game_context.h"
#include <stdlib.h>
#include <string.h>

/*
 * PLATFORM_MODULES.C
 *
 * Module registry: lists every pluggable platform module. The native runtime
 * host iterates this registry for lifecycle and frame callbacks, and resolves
 * specific backends by name (renderer, renderer3d, sound) for typed host ops.
 */

/* ============================ REGISTRY ============================ */

/* Forward declarations for module interfaces defined in other files. */
extern const PlatformModule *renderer_module_interface(void);
extern const PlatformModule *renderer3d_module_interface(void);
extern const PlatformModule *sound_module_interface(void);

/* Built at runtime because module_interface() are functions, not constants. */
static const PlatformModule *all_modules[16];
static int all_modules_count = 0;
static int registry_initialized = 0;

static void registry_init(void) {
    if (registry_initialized) return;
    all_modules[0] = renderer_module_interface();
    all_modules[1] = renderer3d_module_interface();
    all_modules[2] = sound_module_interface();
    all_modules_count = 3;
    registry_initialized = 1;
}

size_t platform_module_count(void) {
    registry_init();
    return (size_t)all_modules_count;
}

const PlatformModule *platform_module_at(size_t index) {
    registry_init();
    if (index >= (size_t)all_modules_count) return NULL;
    return all_modules[index];
}

void *platform_module_backend_by_name(const struct GameContext *ctx, const char *name) {
    if (!ctx || !name) return NULL;
    for (int i = 0; i < ctx->module_count; i++) {
        if (ctx->modules[i].module && ctx->modules[i].module->name &&
            strcmp(ctx->modules[i].module->name, name) == 0) {
            return ctx->modules[i].backend;
        }
    }
    return NULL;
}
