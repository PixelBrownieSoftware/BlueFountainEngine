#include "platform_module.h"
#include "renderer_2d.h"
#include "game_context.h"
#include <stdlib.h>
#include <string.h>

/*
 * PLATFORM_MODULE_RENDERER.C
 *
 * Wraps the 2D renderer as a pluggable PlatformModule for lifecycle and frame
 * callbacks. The native runtime host also calls renderer_2d_* directly for
 * typed host ops such as drawing, fonts, cursor and window controls.
 */

static void *renderer_create(void) {
    return renderer_2d_create();
}

static void renderer_destroy(void **backend) {
    if (backend && *backend) {
        Renderer2D *r = *backend;
        renderer_2d_destroy(&r);
        *backend = NULL;
    }
}

static bool renderer_init(void *backend, struct GameContext *ctx) {
    (void)ctx;
    /* Window options are resolved in BEAL and applied by nh-op-platform-init. */
    return backend != NULL;
}

static void renderer_shutdown(void *backend, struct GameContext *ctx) {
    (void)ctx;
    Renderer2D *r = backend;
    if (r) renderer_2d_shutdown(r);
}

static void renderer_frame_begin(void *backend) {
    Renderer2D *r = backend;
    if (!r) return;
    renderer_2d_begin_frame(r);
    renderer_2d_clear(r, 20, 24, 32, 255);
}

static void renderer_frame_end(void *backend) {
    Renderer2D *r = backend;
    if (!r) return;
    renderer_2d_end_frame(r);
    renderer_2d_present(r);
}

static const PlatformModule renderer_module = {
    .name = "renderer",
    .create = renderer_create,
    .destroy = renderer_destroy,
    .init = renderer_init,
    .shutdown = renderer_shutdown,
    .frame_begin = renderer_frame_begin,
    .frame_end = renderer_frame_end,
};

const PlatformModule *renderer_module_interface(void) {
    return &renderer_module;
}
