#include "platform_module.h"
#include "renderer_2d.h"
#include "renderer_3d.h"
#include "game_context.h"

/* Platform module adapter for the minimal 3D renderer ("renderer3d").
 * All BEAL-facing 3D commands are direct host ops in native_runtime_host.c. */

static void *renderer3d_create(void) {
    return renderer_3d_create();
}

static void renderer3d_destroy(void **backend) {
    if (backend && *backend) renderer_3d_destroy((Renderer3D **)backend);
}

static bool renderer3d_init(void *backend, struct GameContext *ctx) {
    Renderer3D *r = backend;
    if (!r) return false;
    Renderer2D *target = (Renderer2D *)platform_module_backend_by_name(ctx, "renderer");
    if (!target) return false;
    return renderer_3d_init(r, target);
}

static void renderer3d_shutdown(void *backend, struct GameContext *ctx) {
    (void)ctx;
    Renderer3D *r = backend;
    if (r) renderer_3d_shutdown(r);
}

static const PlatformModule renderer3d_module = {
    .name = "renderer3d",
    .create = renderer3d_create,
    .destroy = renderer3d_destroy,
    .init = renderer3d_init,
    .shutdown = renderer3d_shutdown,
};

const PlatformModule *renderer3d_module_interface(void) {
    return &renderer3d_module;
}
