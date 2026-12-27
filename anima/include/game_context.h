#ifndef GAME_CONTEXT_H
#define GAME_CONTEXT_H

#include "platform_module.h"
#include "input_manager.h"

/*
 * GAME_CONTEXT.H
 *
 * Shared game state. Owned by anima/src/native_runtime_host.c. Platform
 * modules (renderer, renderer3d, sound, etc.) are stored as opaque backend
 * pointers behind their PlatformModule vtable; the host resolves specific
 * service backends by name for direct host ops.
 */

typedef struct {
    void *backend;                 /* module-specific backend state (or NULL) */
    const PlatformModule *module;  /* vtable for this backend */
} LoadedModule;

typedef struct GameContext {
    InputState input;

    LoadedModule modules[16];
    int module_count;

    char project_id[128];
    int project_save_schema;
} GameContext;

#endif // GAME_CONTEXT_H
