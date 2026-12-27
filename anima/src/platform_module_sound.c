#include "platform_module.h"
#include "sound.h"
#include "game_context.h"
#include <stdlib.h>
#include <string.h>

/*
 * PLATFORM_MODULE_SOUND.C
 *
 * Wraps the audio backend as a pluggable PlatformModule for lifecycle
 * callbacks. The native runtime host also resolves the loaded sound backend
 * by name and calls sound_* directly for typed host ops.
 */

static void *sound_module_create(void) {
    return sound_create();
}

static void sound_module_destroy(void **backend) {
    if (backend && *backend) {
        SoundBackend *s = *backend;
        sound_destroy(&s);
        *backend = NULL;
    }
}

static bool sound_module_init(void *backend, struct GameContext *ctx) {
    SoundBackend *s = backend;
    if (!s) return false;
    (void)ctx;
    return sound_init(s, 44100, 2, 4096);
}

static void sound_module_shutdown(void *backend, struct GameContext *ctx) {
    (void)ctx;
    SoundBackend *s = backend;
    if (s) sound_shutdown(s);
}

static const PlatformModule sound_module = {
    .name = "sound",
    .create = sound_module_create,
    .destroy = sound_module_destroy,
    .init = sound_module_init,
    .shutdown = sound_module_shutdown,
};

const PlatformModule *sound_module_interface(void) {
    return &sound_module;
}
