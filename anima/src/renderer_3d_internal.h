#ifndef RENDERER_3D_INTERNAL_H
#define RENDERER_3D_INTERNAL_H

#include "renderer_3d.h"
#include "renderer_2d.h"
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <math.h>

/* Internal shared types for the 3D model loader / animation / GPU backend. */

typedef struct {
    float m[16]; /* column-major 4x4 */
} Mat4;

static inline void mat4_identity(Mat4 *m) {
    memset(m, 0, sizeof(*m));
    m->m[0] = m->m[5] = m->m[10] = m->m[15] = 1.0f;
}

static inline Mat4 mat4_mul(Mat4 a, Mat4 b) {
    Mat4 out;
    for (int c = 0; c < 4; c++) {
        for (int r = 0; r < 4; r++) {
            float sum = 0;
            for (int k = 0; k < 4; k++)
                sum += a.m[k * 4 + r] * b.m[c * 4 + k];
            out.m[c * 4 + r] = sum;
        }
    }
    return out;
}

static inline Mat4 mat4_translation(float x, float y, float z) {
    Mat4 m; mat4_identity(&m);
    m.m[12] = x; m.m[13] = y; m.m[14] = z;
    return m;
}

static inline Mat4 mat4_scale(float x, float y, float z) {
    Mat4 m; memset(&m, 0, sizeof(m));
    m.m[0] = x; m.m[5] = y; m.m[10] = z; m.m[15] = 1.0f;
    return m;
}

static inline Mat4 mat4_rotation_xyz(float rx, float ry, float rz) {
    float cx = cosf(rx), sx = sinf(rx);
    float cy = cosf(ry), sy = sinf(ry);
    float cz = cosf(rz), sz = sinf(rz);
    Mat4 X, Y, Z;
    mat4_identity(&X); mat4_identity(&Y); mat4_identity(&Z);
    X.m[5] = cx; X.m[6] = sx; X.m[9] = -sx; X.m[10] = cx;
    Y.m[0] = cy; Y.m[2] = -sy; Y.m[8] = sy; Y.m[10] = cy;
    Z.m[0] = cz; Z.m[1] = sz; Z.m[4] = -sz; Z.m[5] = cz;
    return mat4_mul(Y, mat4_mul(X, Z));
}

static inline Mat4 mat4_quat(float x, float y, float z, float w) {
    Mat4 m; mat4_identity(&m);
    float xx = x*x, yy = y*y, zz = z*z;
    float xy = x*y, xz = x*z, yz = y*z;
    float wx = w*x, wy = w*y, wz = w*z;
    m.m[0] = 1 - 2*(yy + zz); m.m[1] = 2*(xy + wz); m.m[2] = 2*(xz - wy);
    m.m[4] = 2*(xy - wz);     m.m[5] = 1 - 2*(xx + zz); m.m[6] = 2*(yz + wx);
    m.m[8] = 2*(xz + wy);     m.m[9] = 2*(yz - wx); m.m[10] = 1 - 2*(xx + yy);
    return m;
}

static inline void mat4_point(const Mat4 *m, const float in[3], float out[3]) {
    float x = in[0], y = in[1], z = in[2];
    out[0] = m->m[0]*x + m->m[4]*y + m->m[8]*z + m->m[12];
    out[1] = m->m[1]*x + m->m[5]*y + m->m[9]*z + m->m[13];
    out[2] = m->m[2]*x + m->m[6]*y + m->m[10]*z + m->m[14];
}

static inline bool mat4_normal3(const Mat4 *m, const float in[3], float out[3]) {
    float a00 = m->m[0], a01 = m->m[4], a02 = m->m[8];
    float a10 = m->m[1], a11 = m->m[5], a12 = m->m[9];
    float a20 = m->m[2], a21 = m->m[6], a22 = m->m[10];
    float c00 = a11*a22 - a12*a21;
    float c01 = -(a10*a22 - a12*a20);
    float c02 = a10*a21 - a11*a20;
    float c10 = -(a01*a22 - a02*a21);
    float c11 = a00*a22 - a02*a20;
    float c12 = -(a00*a21 - a01*a20);
    float c20 = a01*a12 - a02*a11;
    float c21 = -(a00*a12 - a02*a10);
    float c22 = a00*a11 - a01*a10;
    float det = a00*c00 + a01*c01 + a02*c02;
    if (fabsf(det) < 1e-20f) return false;
    float invdet = 1.0f / det;
    float nx = in[0], ny = in[1], nz = in[2];
    out[0] = (c00*nx + c01*ny + c02*nz) * invdet;
    out[1] = (c10*nx + c11*ny + c12*nz) * invdet;
    out[2] = (c20*nx + c21*ny + c22*nz) * invdet;
    float len = sqrtf(out[0]*out[0] + out[1]*out[1] + out[2]*out[2]);
    if (len > 1e-20f) { out[0] /= len; out[1] /= len; out[2] /= len; }
    return true;
}

static inline Mat4 mat4_look_at_m(const float eye[3], const float target[3], const float up[3]) {
    float f[3] = { target[0]-eye[0], target[1]-eye[1], target[2]-eye[2] };
    float fl = sqrtf(f[0]*f[0] + f[1]*f[1] + f[2]*f[2]);
    if (fl < 1e-20f) { f[0] = 0; f[1] = 0; f[2] = -1; }
    else { f[0]/=fl; f[1]/=fl; f[2]/=fl; }
    float s[3] = { f[1]*up[2]-f[2]*up[1], f[2]*up[0]-f[0]*up[2], f[0]*up[1]-f[1]*up[0] };
    float sl = sqrtf(s[0]*s[0] + s[1]*s[1] + s[2]*s[2]);
    if (sl < 1e-20f) { s[0]=1; s[1]=0; s[2]=0; }
    else { s[0]/=sl; s[1]/=sl; s[2]/=sl; }
    float u[3] = { s[1]*f[2]-s[2]*f[1], s[2]*f[0]-s[0]*f[2], s[0]*f[1]-s[1]*f[0] };
    Mat4 m; mat4_identity(&m);
    m.m[0] = s[0]; m.m[4] = s[1]; m.m[8] = s[2];
    m.m[1] = u[0]; m.m[5] = u[1]; m.m[9] = u[2];
    m.m[2] = -f[0]; m.m[6] = -f[1]; m.m[10] = -f[2];
    m.m[12] = -(s[0]*eye[0] + s[1]*eye[1] + s[2]*eye[2]);
    m.m[13] = -(u[0]*eye[0] + u[1]*eye[1] + u[2]*eye[2]);
    m.m[14] = (f[0]*eye[0] + f[1]*eye[1] + f[2]*eye[2]);
    return m;
}

static inline Mat4 mat4_ortho_m(float left, float right, float bottom, float top,
                                float near_z, float far_z) {
    Mat4 m; memset(&m, 0, sizeof(m));
    m.m[0] = 2.0f / (right - left);
    m.m[5] = 2.0f / (top - bottom);
    m.m[10] = -2.0f / (far_z - near_z);
    m.m[12] = -(right + left) / (right - left);
    m.m[13] = -(top + bottom) / (top - bottom);
    m.m[14] = -(far_z + near_z) / (far_z - near_z);
    m.m[15] = 1.0f;
    return m;
}

static inline Mat4 mat4_perspective(float fov_rad, float aspect, float near_z, float far_z) {
    Mat4 m; memset(&m, 0, sizeof(m));
    float f = 1.0f / tanf(fov_rad * 0.5f);
    m.m[0] = f / aspect;
    m.m[5] = f;
    m.m[10] = (far_z + near_z) / (near_z - far_z);
    m.m[11] = -1.0f;
    m.m[14] = (2.0f * far_z * near_z) / (near_z - far_z);
    return m;
}

typedef struct {
    float t[3];
    float r[4];
    float s[3];
} R3DTransform;

typedef struct {
    int parent;
    R3DTransform bind;
    R3DTransform current;
} R3DNode;

typedef struct {
    int joint_count;
    int *joint_nodes;
    Mat4 *inverse_bind;
    Mat4 *pose; /* joint matrices updated during animation evaluation */
} R3DSkin;

typedef struct {
    int target_node;
    int path; /* 0 translation, 1 rotation, 2 scale */
    int interpolation; /* 0 step, 1 linear */
    size_t key_count;
    int comps;
    float *times;
    float *values;
} R3DAnimChannel;

typedef struct {
    char *name;
    int channel_count;
    R3DAnimChannel *channels;
    float duration;
} R3DAnimation;

typedef struct {
    char *path;
    Renderer2DTexture texture;
    unsigned int gl_texture;
    int has_alpha;
} R3DTexture;

typedef struct {
    float *positions;
    float *normals;
    float *uvs;
    uint16_t *joints;
    float *weights;
    uint32_t vertex_count;
    uint32_t *indices;
    uint32_t index_count;
    float color[4];
    Renderer2DTexture texture;
    Renderer2DTexture inverted_texture;
    int skin_index; /* -1 if unskinned */
    int unlit;
    int double_sided;
    int triplanar; /* sample texture in world-space triplanar coordinates */
    unsigned int gl_texture;
    int texture_has_alpha;
    unsigned int gl_vao;
    unsigned int gl_vbo;
    unsigned int gl_ibo;
} R3DPrimitive;

typedef struct {
    R3DPrimitive *prims;
    int prim_count;
    float bounds[6];
    R3DNode *nodes;
    int node_count;
    R3DSkin *skins;
    int skin_count;
    R3DAnimation *animations;
    int animation_count;
    int active_animation;
    float animation_time;
    Mat4 *node_world;
    float cull_radius;
} R3DModel;

typedef struct {
    float pos[3];
    float normal[3];
    float uv[2];
    float color[4];
} R3DClipVertex;

typedef struct {
    R3DClipVertex v[3];
    float depth;
    Renderer2DTexture texture;
} R3DTri;

#define R3D_MAX_FBO_CACHE 6

typedef struct {
    unsigned int fbo;
    unsigned int color_tex;
    unsigned int depth_rb;
    int width, height;
    unsigned long long last_used;
} R3DFboEntry;

typedef struct {
    int start;
    int count;
    float center[3];
    float half[3];
    float radius;
    unsigned int gl_query;
    bool query_pending;
    bool occluded;
    int query_frame;
    int result_frame;
} R3DBatchChunk;

typedef struct {
    int cache_index;
    int chunk_index;
    int last_query_frame;
    float importance;
} R3DOcclusionCandidate;

typedef struct {
    int cache_id;
    int texture_id;
    int force_triplanar;
} R3DDrawPlanEntry;

typedef struct {
    bool active;
    R3DDrawPlanEntry *entries;
    int count;
} R3DDrawPlan;

typedef struct {
    bool active;
    int model_id; /* 1-based Renderer3D model id */
    int count;
    int record_capacity;
    float *records; /* raw 13-float records for CPU fallback */
    float *matrices; /* precomputed 20-float instance records for GPU draws */
    float *cull_radii;
    float offset[3];
    unsigned int gl_vbo;
    int gl_capacity; /* floats */
    bool gpu_dirty;
    int tints_opaque;
    int opaque_geometry;
    R3DBatchChunk *chunks;
    int chunk_count;
    int chunk_capacity;
} R3DBatchCache;

typedef enum {
    R3D_SHADER_DEFAULT = 0,
    R3D_SHADER_UNLIT,
    R3D_SHADER_HIT_FX,
    R3D_SHADER_SCROLL
} R3DShaderMode;

typedef struct {
    int model, viewproj, skinned, joints, texture;
    int has_texture, color, shader_mode, invert, uv_scroll;
    int unlit, ambient, light_dir, light_color, instanced, offset;
    int triplanar;
    int shadow_map, shadows_enabled, light_vp, shadow_texel;
    int cam_pos, fog_color, fog_range, fog_enabled;
} R3DUniformLocs;

typedef enum {
    R3D_UNIFORM_FLOAT = 1,
    R3D_UNIFORM_INT,
    R3D_UNIFORM_VEC2,
    R3D_UNIFORM_VEC3,
    R3D_UNIFORM_VEC4,
    R3D_UNIFORM_MAT3,
    R3D_UNIFORM_MAT4
} R3DUniformKind;

#define R3D_MAX_SHADERS 24
#define R3D_MAX_SHADER_UNIFORMS 32

typedef struct {
    char *name;
    R3DUniformKind kind;
    int location;
    int value_count;
    float values[16];
} R3DShaderUniform;

typedef struct {
    char *name;
    char *vert_path;
    char *frag_path;
    char *vert_source;
    char *frag_source;
    unsigned int gpu_program;
    R3DUniformLocs loc;
    int uniform_count;
    R3DShaderUniform uniforms[R3D_MAX_SHADER_UNIFORMS];
    unsigned long long frame_serial;
} R3DShader;

typedef struct {
    int model_index;
    int texture_id; /* -1 none, else 1-based runtime texture override */
    int force_triplanar;
    int instance_offset; /* float offset into frame instances or static cache */
    int instance_count;
    int batch_cache; /* 0 = frame_instances, else 1-based static batch cache id */
    /* Per-draw shader state, captured when the draw is queued. The GPU path
     * flushes the whole queue at renderer3d-end, so it must restore each
     * command's mode rather than reading whatever the last set-shader call
     * left behind. */
    R3DShaderMode shader_mode;
    int custom_shader_id; /* 0 = built-in, else 1-based R3DShader id */
    float shader_invert;
    float scroll_u;
    float scroll_v;
    float offset[3];
} R3DDrawCommand;

struct Renderer3D {
    Renderer2D *target;
    bool active;
    bool ignore_glb_unlit;
    bool shadows_enabled;
    float shadow_range;
    int shadow_map_size;
    Mat4 shadow_light_vp;
    float shadow_frustum_planes[6][4];
    bool shadow_setup_dirty;
    bool shadow_setup_active;
    float cam_eye[3];
    float cam_target[3];
    int width, height;
    int full_width, full_height;
    int view_x, view_y;
    int viewport_x, viewport_y, viewport_w, viewport_h;
    Mat4 view;
    Mat4 proj;
    float frustum_planes[6][4];
    float near_z, far_z;
    float fov_rad;
    float light_dir[3];
    float light_color[3];
    float ambient[3];
    R3DShaderMode shader_mode;
    int custom_shader_id;
    R3DShader shaders[R3D_MAX_SHADERS];
    int shader_count;
    float shader_invert;
    float shader_scroll_u;
    float shader_scroll_v;
    float clear_color[4];
    bool sky_enabled;
    float sky_top[3];
    float sky_horizon[3];
    float sky_ground_horizon[3];
    float sky_ground_bottom[3];
    float sky_curve;
    float sky_ground_curve;
    float sky_energy;
    bool fog_enabled;
    float fog_color[3];
    float fog_start;
    float fog_end;
    float draw_distance;
    R3DModel *models;
    int model_count;
    int model_capacity;
    R3DTexture *textures;
    int texture_count;
    int texture_capacity;
    R3DTri *tris;
    int tri_count;
    int tri_capacity;
    Renderer2DVertex *batch_verts;
    int *batch_indices;
    int batch_vert_cap;
    int batch_index_cap;

    /* GPU backend state (see renderer_3d_gpu.c) */
    bool gpu_available;
    bool gpu_active;
    R3DFboEntry gpu_fbos[R3D_MAX_FBO_CACHE];
    int gpu_fbo_count;
    int gpu_fbo_active;
    unsigned long long gpu_fbo_serial;
    bool gpu_occlusion_supported;
    bool occlusion_culling;
    float occlusion_chunk_size;
    int occlusion_query_cap;
    bool occlusion_frame_active;
    int occlusion_queries_issued;
    R3DOcclusionCandidate *occlusion_candidates;
    int occlusion_candidate_count;
    int occlusion_candidate_capacity;
    int vis_main_commands;
    int vis_shadow_commands;
    int vis_chunks_occluded;
    int vis_chunks_skipped;
    int vis_shadow_chunks;
    unsigned int gpu_program;
    unsigned int gpu_joint_tex;
    int gpu_joint_capacity;
    float *gpu_skin_scratch;
    int gpu_skin_scratch_capacity;
    unsigned int gpu_frame_instance_vbo;
    int gpu_frame_instance_capacity; /* floats */
    unsigned int gpu_shadow_instance_vbo;
    int gpu_shadow_instance_capacity; /* floats */
    R3DBatchCache *batch_caches;
    int batch_cache_count;
    int batch_cache_capacity;
    R3DDrawPlan *draw_plans;
    int draw_plan_count;
    int draw_plan_capacity;
    /* BEAL-supplied built-in GLSL sources: [slot][0=vertex,1=fragment].
     * Slots: 0 main/standard, 1 sky, 2 shadow. */
    char *builtin_shader_sources[3][2];
    R3DDrawCommand *draw_commands;
    int draw_command_count;
    int draw_command_cap;
    R3DDrawCommand *flush_commands;
    int flush_command_capacity;
    float *flush_instances;
    int flush_instance_capacity;
    R3DDrawCommand *shadow_commands;
    int shadow_command_count;
    int shadow_command_cap;
    float *shadow_instances;
    int shadow_instance_count;
    int shadow_instance_cap;
    R3DDrawCommand *shadow_flush_commands;
    int shadow_flush_command_capacity;
    float *shadow_flush_instances;
    int shadow_flush_instance_capacity;
    float *frame_instances;
    int frame_instance_count;
    int frame_instance_cap;
    int gpu_uniforms;
    /* saved GL state */
    int saved_viewport[4];
    unsigned int saved_fbo;
    unsigned int saved_program;
    unsigned int saved_vao;
    unsigned int saved_array_buffer;
    unsigned int saved_element_buffer;
    unsigned int saved_active_texture;
    unsigned int saved_tex0;
    unsigned int saved_tex1;
    int saved_blend;
    int saved_depth_test;
    int saved_cull_face;
    int saved_scissor;
};

/* GPU backend functions (renderer_3d_gpu.c) */
bool r3d_gpu_init(Renderer3D *r);
void r3d_gpu_shutdown(Renderer3D *r);
bool r3d_gpu_compile_shader(R3DShader *shader);
void r3d_gpu_free_shader(R3DShader *shader);
bool r3d_gpu_reload_shader(R3DShader *shader);
bool r3d_gpu_upload_primitive(Renderer3D *r, R3DPrimitive *p);
void r3d_gpu_free_primitive(Renderer3D *r, R3DPrimitive *p);
unsigned int r3d_gpu_create_texture(const uint8_t *pixels, int w, int h);
void r3d_gpu_delete_texture(unsigned int texture);
void r3d_gpu_begin(Renderer3D *r);
void r3d_gpu_end(Renderer3D *r);
bool r3d_gpu_upload_instances(Renderer3D *r, unsigned int *vbo, int *capacity,
                              const float *data, int float_count);
void r3d_gpu_delete_buffer(unsigned int buffer);
void r3d_gpu_draw_model(Renderer3D *r, const R3DModel *model, const Mat4 *model_m,
                        const float tint[4]);
void r3d_gpu_draw_model_instanced(Renderer3D *r, const R3DModel *model,
                                  unsigned int instance_vbo, int instance_offset,
                                  int count, unsigned int gl_texture_override,
                                  int force_triplanar, const float offset[3]);
bool r3d_gpu_shadow_begin(Renderer3D *r, const Mat4 *light_vp, int size);
void r3d_gpu_shadow_draw_model(Renderer3D *r, const R3DModel *model,
                               unsigned int instance_vbo, int instance_offset,
                               int count, const float offset[3]);
void r3d_gpu_shadow_end(Renderer3D *r);
void r3d_gpu_issue_occlusion_queries(Renderer3D *r);
void r3d_gpu_delete_query(unsigned int query);

/* Animation / skin pose evaluation (renderer_3d.c). */
void r3d_model_evaluate_pose(R3DModel *model, float time);
void r3d_model_reset_pose(R3DModel *model);

#endif /* RENDERER_3D_INTERNAL_H */
