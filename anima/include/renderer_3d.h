#ifndef RENDERER_3D_H
#define RENDERER_3D_H

#include <stdbool.h>
#include <stdint.h>
#include "renderer_2d.h"

/* Minimal 3D renderer backend layered on the existing SDL_Renderer (CPU
 * triangle fallback) plus an OpenGL ES 3 GPU path. C owns model/shader/texture
 * resources, geometry upload, skinning, and draw submission; BEAL owns
 * primitive meshes, shader-mode names, animation selection and game policy.
 * See docs/RENDERER_3D.md for scope. */

typedef struct Renderer3D Renderer3D;

Renderer3D *renderer_3d_create(void);
void renderer_3d_destroy(Renderer3D **r);
bool renderer_3d_init(Renderer3D *r, Renderer2D *target);
void renderer_3d_shutdown(Renderer3D *r);

int renderer_3d_load_model(Renderer3D *r, const char *path);
void renderer_3d_free_model(Renderer3D *r, int model_id);
bool renderer_3d_model_bounds(Renderer3D *r, int model_id, float bounds[6]);
/* Create a procedural triangle mesh from interleaved vertices (position3,
 * normal3, uv2 = 8 floats each) and uint32 triangle indices. The returned
 * model id works with the model draw bindings and renderer_3d_free_model. */
int renderer_3d_create_mesh(Renderer3D *r,
                            const float *vertices, uint32_t vertex_count,
                            const uint32_t *indices, uint32_t index_count);

/* Restrict 3D output to a rectangle in renderer coordinates (top-left origin).
 * Pass 0 0 0 0 to restore full-window output. */
void renderer_3d_set_viewport(Renderer3D *r, int x, int y, int width, int height);

/* Start a 3D frame / set the camera. Angles are radians, fov in degrees. */
void renderer_3d_begin(Renderer3D *r,
                       const float eye[3], const float target[3], const float up[3],
                       float fov_deg, float near_z, float far_z);
void renderer_3d_set_light(Renderer3D *r, const float dir[3], const float color[3]);
void renderer_3d_set_ambient(Renderer3D *r, const float color[3]);

/* Backend material-mode selector for subsequent draw calls (BEAL maps
 * shader names to these backend modes):
 *   0 default - lit textured/colored material
 *   1 unlit   - forced unlit material
 *   2 hit-fx  - unshaded texture with mix(tex, 1-tex, invert) (hit flash)
 *   3 scroll  - lit material with UV offset (scrolling texture shader)
 * A loaded custom shader is selected by name and resets the mode to default. */
void renderer_3d_set_shader_mode(Renderer3D *r, int mode);
bool renderer_3d_set_custom_shader(Renderer3D *r, const char *name);
void renderer_3d_set_shader_invert(Renderer3D *r, float strength);
void renderer_3d_set_shader_scroll(Renderer3D *r, float u, float v);
/* Programmable GLES3 shader assets: compile/register a named vertex+fragment
 * shader pair from GLSL ES 3.00 source files. Loading an existing name reloads
 * it. Returns false with diagnostics logged if reading/compiling fails. */
bool renderer_3d_load_shader(Renderer3D *r, const char *name,
                             const char *vert_path, const char *frag_path);
bool renderer_3d_reload_shaders(Renderer3D *r);
bool renderer_3d_has_shader(Renderer3D *r, const char *name);
/* Register external GLSL sources for a built-in backend program before GPU
 * initialization. Slots: 0 main/standard, 1 sky, 2 shadow. */
bool renderer_3d_set_builtin_shader_source(Renderer3D *r, int slot,
                                           const char *vertex_source,
                                           const char *fragment_source);
/* Set a numeric/vector/matrix uniform on a custom shader. values is 1,2,3,4,
 * 9 (mat3) or 16 (mat4) floats; integer/bool uniforms use the first value. */
bool renderer_3d_set_shader_uniform(Renderer3D *r, const char *shader_name,
                                    const char *uniform_name,
                                    const float *values, int count);
void renderer_3d_set_clear_color(Renderer3D *r, float red, float green, float blue, float alpha);
/* Procedural sky background (Godot ProceduralSkyMaterial-style vertical gradient). */
void renderer_3d_set_sky(Renderer3D *r,
                         const float top[3], const float horizon[3],
                         const float ground_horizon[3], const float ground_bottom[3],
                         float sky_curve, float ground_curve, float energy);
void renderer_3d_clear_sky(Renderer3D *r);
/* Distance fog rendered in the GLSL fragment shader. Fog blends fragments
 * toward color between start and end (world units from the camera). */
void renderer_3d_set_fog(Renderer3D *r, const float color[3],
                         float start, float end);
void renderer_3d_clear_fog(Renderer3D *r);
/* Cull instances beyond distance from the camera (<= 0 disables culling). */
void renderer_3d_set_draw_distance(Renderer3D *r, float distance);
/* Ignore glTF KHR_materials_unlit when loading models (converted Godot scene
 * GLBs exported from lit StandardMaterial3D resources may carry the flag). */
void renderer_3d_set_ignore_unlit(Renderer3D *r, bool ignore);
/* Directional shadow map toggles. range <= 0 auto-fits to camera distance. */
void renderer_3d_set_shadows(Renderer3D *r, bool enabled);
void renderer_3d_set_shadow_range(Renderer3D *r, float radius);
/* Conservative GPU occlusion culling for opaque static batch caches. Enabled
 * by default when GLES3 occlusion queries are available and the pass covers
 * the full window; falls back to frustum-only culling otherwise. chunk_size is
 * the XZ grid cell size in world units (default 16, clamped 1..512);
 * query_cap is the maximum queries issued per frame (default 128, 0 disables). */
void renderer_3d_set_occlusion_culling(Renderer3D *r, bool enabled);
void renderer_3d_set_occlusion_chunk_size(Renderer3D *r, float size);
void renderer_3d_set_occlusion_query_cap(Renderer3D *r, int cap);
/* Visibility diagnostics for the last GPU 3D frame. Counts are reset at each
 * renderer_3d_begin and are intended for profiler/debug overlays and tests. */
typedef enum {
    R3D_VISIBILITY_MAIN_COMMANDS = 0,
    R3D_VISIBILITY_SHADOW_COMMANDS = 1,
    R3D_VISIBILITY_OCCLUSION_QUERIES = 2,
    R3D_VISIBILITY_CHUNKS_OCCLUDED = 3,
    R3D_VISIBILITY_CHUNKS_SKIPPED = 4,
    R3D_VISIBILITY_SHADOW_CHUNKS = 5,
    R3D_VISIBILITY_STAT_COUNT = 6
} R3DVisibilityStat;
int renderer_3d_get_visibility_stat(Renderer3D *r, int stat);

/* Skeletal animation backend: BEAL resolves clip names/indices and loop time,
 * then selects the backend clip index (-1 = bind pose) and samples at time. */
int renderer_3d_model_animation_count(Renderer3D *r, int model_id);
const char *renderer_3d_model_animation_name(Renderer3D *r, int model_id, int index);
float renderer_3d_model_animation_duration(Renderer3D *r, int model_id, int index);
bool renderer_3d_set_model_animation_index(Renderer3D *r, int model_id,
                                           int index, float time);
bool renderer_3d_set_model_animation(Renderer3D *r, int model_id,
                                     const char *name, float time);

void renderer_3d_draw_model(Renderer3D *r, int model_id,
                            const float pos[3], const float rot_deg[3],
                            const float scale[3], const float tint[4]);
bool renderer_3d_draw_model_textured(Renderer3D *r, int model_id, int texture_id,
                                     const float pos[3], const float rot_deg[3],
                                     const float scale[3], const float tint[4],
                                     bool force_triplanar);
/* Draw many instances of one model from flat 13-number records
 * (x y z sx sy sz yaw pitch roll r g b a). Uses GPU instancing when available. */
void renderer_3d_draw_model_batch(Renderer3D *r, int model_id,
                                  const float *records, int count);
/* Same as above, translating every record by offset (x y z). */
void renderer_3d_draw_model_batch_offset(Renderer3D *r, int model_id,
                                         const float *records, int count,
                                         const float offset[3]);
/* Textured model batch (BEAL primitive textured batches use force_triplanar). */
bool renderer_3d_draw_model_textured_batch(Renderer3D *r, int model_id,
                                            int texture_id,
                                            const float *records, int count,
                                            const float offset[3],
                                            bool force_triplanar);
/* Static/dirty-tracked instance batches. BEAL owns the policy: create a cache,
 * call update only when the scene records change, then draw it each frame.
 * The backend precomputes the instance matrices and uploads them to the GPU
 * once per update, reusing them for both the shadow and main passes. */
int renderer_3d_batch_cache_create(Renderer3D *r);
bool renderer_3d_batch_cache_update(Renderer3D *r, int cache_id, int model_id,
                                    const float *records, int count,
                                    const float offset[3]);
bool renderer_3d_batch_cache_draw(Renderer3D *r, int cache_id, int texture_id,
                                  bool force_triplanar);
bool renderer_3d_batch_cache_draw_offset(Renderer3D *r, int cache_id,
                                         int texture_id, bool force_triplanar,
                                         const float offset[3]);
/* True when drawing this cache/texture pair takes the opaque path (matching
 * the GPU command classification for draw-plan ordering). */
bool renderer_3d_batch_cache_opaque(Renderer3D *r, int cache_id,
                                    int texture_id);
bool renderer_3d_batch_cache_free(Renderer3D *r, int cache_id);
int renderer_3d_draw_plan_create(Renderer3D *r, const int *entries,
                                 int entry_count);
bool renderer_3d_draw_plan_draw(Renderer3D *r, int plan_id,
                                const float offset[3]);
bool renderer_3d_draw_plan_free(Renderer3D *r, int plan_id);

/* Runtime PNG texture cache for textured model draws (renderer3d-load-texture). */
int renderer_3d_load_texture(Renderer3D *r, const char *path);
void renderer_3d_free_texture(Renderer3D *r, int texture_id);
void renderer_3d_end(Renderer3D *r);

#endif /* RENDERER_3D_H */
