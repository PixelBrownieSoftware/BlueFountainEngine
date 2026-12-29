#define _POSIX_C_SOURCE 200809L
#include "renderer_3d_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "platform_compat.h"
#include <stddef.h>
#include <math.h>

#ifdef BFE_HAVE_SDL3
#include <SDL3/SDL.h>

typedef unsigned int GLenum;
typedef unsigned int GLuint;
typedef unsigned int GLbitfield;
typedef int GLint;
typedef int GLsizei;
typedef unsigned char GLboolean;
typedef float GLfloat;
typedef char GLchar;
typedef ptrdiff_t GLsizeiptr;
typedef ptrdiff_t GLintptr;

#define GL_ARRAY_BUFFER 0x8892
#define GL_ELEMENT_ARRAY_BUFFER 0x8893
#define GL_ARRAY_BUFFER_BINDING 0x8894
#define GL_ELEMENT_ARRAY_BUFFER_BINDING 0x8895
#define GL_STATIC_DRAW 0x88E4
#define GL_DYNAMIC_DRAW 0x88E8
#define GL_FALSE 0
#define GL_TRUE 1
#define GL_FLOAT 0x1406
#define GL_UNSIGNED_BYTE 0x1401
#define GL_UNSIGNED_INT 0x1405
#define GL_TRIANGLES 0x0004
#define GL_TEXTURE_2D 0x0DE1
#define GL_TEXTURE0 0x84C0
#define GL_TEXTURE1 0x84C1
#define GL_TEXTURE2 0x84C2
#define GL_RGBA 0x1908
#define GL_RGBA8 0x8058
#define GL_RGBA32F 0x8814
#define GL_TEXTURE_MIN_FILTER 0x2801
#define GL_TEXTURE_MAG_FILTER 0x2800
#define GL_TEXTURE_WRAP_S 0x2802
#define GL_TEXTURE_WRAP_T 0x2803
#define GL_LINEAR 0x2601
#define GL_NEAREST 0x2600
#define GL_CLAMP_TO_EDGE 0x812F
#define GL_REPEAT 0x2901
#define GL_UNPACK_ALIGNMENT 0x0CF5
#define GL_PACK_ALIGNMENT 0x0D05
#define GL_FRAMEBUFFER 0x8D40
#define GL_READ_FRAMEBUFFER 0x8CA8
#define GL_DRAW_FRAMEBUFFER 0x8CA9
#define GL_FRAMEBUFFER_BINDING 0x8CA6
#define GL_COLOR_ATTACHMENT0 0x8CE0
#define GL_DEPTH_ATTACHMENT 0x8D00
#define GL_RENDERBUFFER 0x8D41
#define GL_DEPTH_COMPONENT 0x1902
#define GL_DEPTH_COMPONENT24 0x81A6
#define GL_LESS 0x0201
#define GL_NONE 0
#define GL_FRAMEBUFFER_COMPLETE 0x8CD5
#define GL_VIEWPORT 0x0BA2
#define GL_CURRENT_PROGRAM 0x8B8D
#define GL_VERTEX_ARRAY_BINDING 0x85B5
#define GL_ACTIVE_TEXTURE 0x84E0
#define GL_TEXTURE_BINDING_2D 0x8069
#define GL_BLEND 0x0BE2
#define GL_DEPTH_TEST 0x0B71
#define GL_CULL_FACE 0x0B44
#define GL_SCISSOR_TEST 0x0C11
#define GL_COLOR_BUFFER_BIT 0x4000
#define GL_DEPTH_BUFFER_BIT 0x0100
#define GL_LEQUAL 0x0203
#define GL_BACK 0x0405
#define GL_CCW 0x0901
#define GL_SRC_ALPHA 0x0302
#define GL_ONE_MINUS_SRC_ALPHA 0x0303
#define GL_BLEND_SRC_RGB 0x80C9
#define GL_BLEND_DST_RGB 0x80C8
#define GL_BLEND_SRC_ALPHA 0x80CB
#define GL_BLEND_DST_ALPHA 0x80CA
#define GL_DEPTH_FUNC 0x0B74
#define GL_DEPTH_WRITEMASK 0x0B72
#define GL_COLOR_CLEAR_VALUE 0x0C22
#define GL_COMPILE_STATUS 0x8B81
#define GL_LINK_STATUS 0x8B82
#define GL_INFO_LOG_LENGTH 0x8B84
#define GL_VERSION 0x1F02
#define GL_FRAGMENT_SHADER 0x8B30
#define GL_VERTEX_SHADER 0x8B31
#define GL_ACTIVE_UNIFORMS 0x8B86
#define GL_ACTIVE_UNIFORM_MAX_LENGTH 0x8B87
#define GL_EXTENSIONS 0x1F03
#define GL_ANY_SAMPLES_PASSED_CONSERVATIVE 0x8D6A
#define GL_QUERY_RESULT 0x8866
#define GL_QUERY_RESULT_AVAILABLE 0x8867

typedef const unsigned char *(*PFN_glGetString)(GLenum);
typedef void (*PFN_glGetIntegerv)(GLenum, GLint *);
typedef void (*PFN_glGetFloatv)(GLenum, GLfloat *);
typedef GLboolean (*PFN_glIsEnabled)(GLenum);
typedef void (*PFN_glEnable)(GLenum);
typedef void (*PFN_glDisable)(GLenum);
typedef void (*PFN_glBlendFunc)(GLenum, GLenum);
typedef void (*PFN_glBlendFuncSeparate)(GLenum, GLenum, GLenum, GLenum);
typedef void (*PFN_glDepthFunc)(GLenum);
typedef void (*PFN_glDepthMask)(GLboolean);
typedef void (*PFN_glCullFace)(GLenum);
typedef void (*PFN_glFrontFace)(GLenum);
typedef void (*PFN_glViewport)(GLint, GLint, GLsizei, GLsizei);
typedef void (*PFN_glClearColor)(GLfloat, GLfloat, GLfloat, GLfloat);
typedef void (*PFN_glClear)(GLbitfield);
typedef void (*PFN_glGenTextures)(GLsizei, GLuint *);
typedef void (*PFN_glDeleteTextures)(GLsizei, const GLuint *);
typedef void (*PFN_glBindTexture)(GLenum, GLuint);
typedef void (*PFN_glActiveTexture)(GLenum);
typedef void (*PFN_glTexImage2D)(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *);
typedef void (*PFN_glTexSubImage2D)(GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void *);
typedef void (*PFN_glTexParameteri)(GLenum, GLenum, GLint);
typedef void (*PFN_glPixelStorei)(GLenum, GLint);
typedef void (*PFN_glGenFramebuffers)(GLsizei, GLuint *);
typedef void (*PFN_glDeleteFramebuffers)(GLsizei, const GLuint *);
typedef void (*PFN_glBindFramebuffer)(GLenum, GLuint);
typedef void (*PFN_glFramebufferTexture2D)(GLenum, GLenum, GLenum, GLuint, GLint);
typedef void (*PFN_glGenRenderbuffers)(GLsizei, GLuint *);
typedef void (*PFN_glDeleteRenderbuffers)(GLsizei, const GLuint *);
typedef void (*PFN_glBindRenderbuffer)(GLenum, GLuint);
typedef void (*PFN_glRenderbufferStorage)(GLenum, GLenum, GLsizei, GLsizei);
typedef void (*PFN_glFramebufferRenderbuffer)(GLenum, GLenum, GLenum, GLuint);
typedef GLenum (*PFN_glCheckFramebufferStatus)(GLenum);
typedef void (*PFN_glBlitFramebuffer)(GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum);
typedef GLuint (*PFN_glCreateShader)(GLenum);
typedef void (*PFN_glShaderSource)(GLuint, GLsizei, const GLchar *const *, const GLint *);
typedef void (*PFN_glCompileShader)(GLuint);
typedef void (*PFN_glGetShaderiv)(GLuint, GLenum, GLint *);
typedef void (*PFN_glGetShaderInfoLog)(GLuint, GLsizei, GLsizei *, GLchar *);
typedef void (*PFN_glDeleteShader)(GLuint);
typedef GLuint (*PFN_glCreateProgram)(void);
typedef void (*PFN_glAttachShader)(GLuint, GLuint);
typedef void (*PFN_glBindAttribLocation)(GLuint, GLuint, const GLchar *);
typedef void (*PFN_glLinkProgram)(GLuint);
typedef void (*PFN_glGetProgramiv)(GLuint, GLenum, GLint *);
typedef void (*PFN_glGetProgramInfoLog)(GLuint, GLsizei, GLsizei *, GLchar *);
typedef void (*PFN_glDeleteProgram)(GLuint);
typedef void (*PFN_glUseProgram)(GLuint);
typedef GLint (*PFN_glGetUniformLocation)(GLuint, const GLchar *);
typedef void (*PFN_glGetActiveUniform)(GLuint, GLuint, GLsizei, GLsizei *, GLint *, GLenum *, GLchar *);
typedef void (*PFN_glUniformMatrix3fv)(GLint, GLsizei, GLboolean, const GLfloat *);
typedef void (*PFN_glUniform1i)(GLint, GLint);
typedef void (*PFN_glUniform1f)(GLint, GLfloat);
typedef void (*PFN_glUniform2f)(GLint, GLfloat, GLfloat);
typedef void (*PFN_glUniform3f)(GLint, GLfloat, GLfloat, GLfloat);
typedef void (*PFN_glUniform4f)(GLint, GLfloat, GLfloat, GLfloat, GLfloat);
typedef void (*PFN_glUniformMatrix4fv)(GLint, GLsizei, GLboolean, const GLfloat *);
typedef void (*PFN_glGenBuffers)(GLsizei, GLuint *);
typedef void (*PFN_glDeleteBuffers)(GLsizei, const GLuint *);
typedef void (*PFN_glBindBuffer)(GLenum, GLuint);
typedef void (*PFN_glBufferData)(GLenum, GLsizeiptr, const void *, GLenum);
typedef void (*PFN_glBufferSubData)(GLenum, GLintptr, GLsizeiptr, const void *);
typedef void (*PFN_glGenVertexArrays)(GLsizei, GLuint *);
typedef void (*PFN_glDeleteVertexArrays)(GLsizei, const GLuint *);
typedef void (*PFN_glBindVertexArray)(GLuint);
typedef void (*PFN_glEnableVertexAttribArray)(GLuint);
typedef void (*PFN_glVertexAttribPointer)(GLuint, GLint, GLenum, GLboolean, GLsizei, const void *);
typedef void (*PFN_glDrawElements)(GLenum, GLsizei, GLenum, const void *);
typedef void (*PFN_glDrawArrays)(GLenum, GLint, GLsizei);
typedef void (*PFN_glVertexAttribDivisor)(GLuint, GLuint);
typedef void (*PFN_glDrawElementsInstanced)(GLenum, GLsizei, GLenum, const void *, GLsizei);
typedef void (*PFN_glDrawBuffers)(GLsizei, const GLenum *);
typedef void (*PFN_glColorMask)(GLboolean, GLboolean, GLboolean, GLboolean);
typedef void (*PFN_glGenQueries)(GLsizei, GLuint *);
typedef void (*PFN_glDeleteQueries)(GLsizei, const GLuint *);
typedef void (*PFN_glBeginQuery)(GLenum, GLuint);
typedef void (*PFN_glEndQuery)(GLenum);
typedef void (*PFN_glGetQueryObjectuiv)(GLuint, GLenum, GLuint *);

static struct {
    bool ready;
    GLuint program;
    PFN_glGetString GetString;
    PFN_glGetIntegerv GetIntegerv;
    PFN_glGetFloatv GetFloatv;
    PFN_glIsEnabled IsEnabled;
    PFN_glEnable Enable;
    PFN_glDisable Disable;
    PFN_glBlendFunc BlendFunc;
    PFN_glBlendFuncSeparate BlendFuncSeparate;
    PFN_glDepthFunc DepthFunc;
    PFN_glDepthMask DepthMask;
    PFN_glCullFace CullFace;
    PFN_glFrontFace FrontFace;
    PFN_glViewport Viewport;
    PFN_glClearColor ClearColor;
    PFN_glClear Clear;
    PFN_glGenTextures GenTextures;
    PFN_glDeleteTextures DeleteTextures;
    PFN_glBindTexture BindTexture;
    PFN_glActiveTexture ActiveTexture;
    PFN_glTexImage2D TexImage2D;
    PFN_glTexSubImage2D TexSubImage2D;
    PFN_glTexParameteri TexParameteri;
    PFN_glPixelStorei PixelStorei;
    PFN_glGenFramebuffers GenFramebuffers;
    PFN_glDeleteFramebuffers DeleteFramebuffers;
    PFN_glBindFramebuffer BindFramebuffer;
    PFN_glFramebufferTexture2D FramebufferTexture2D;
    PFN_glGenRenderbuffers GenRenderbuffers;
    PFN_glDeleteRenderbuffers DeleteRenderbuffers;
    PFN_glBindRenderbuffer BindRenderbuffer;
    PFN_glRenderbufferStorage RenderbufferStorage;
    PFN_glFramebufferRenderbuffer FramebufferRenderbuffer;
    PFN_glCheckFramebufferStatus CheckFramebufferStatus;
    PFN_glBlitFramebuffer BlitFramebuffer;
    PFN_glCreateShader CreateShader;
    PFN_glShaderSource ShaderSource;
    PFN_glCompileShader CompileShader;
    PFN_glGetShaderiv GetShaderiv;
    PFN_glGetShaderInfoLog GetShaderInfoLog;
    PFN_glDeleteShader DeleteShader;
    PFN_glCreateProgram CreateProgram;
    PFN_glAttachShader AttachShader;
    PFN_glBindAttribLocation BindAttribLocation;
    PFN_glLinkProgram LinkProgram;
    PFN_glGetProgramiv GetProgramiv;
    PFN_glGetProgramInfoLog GetProgramInfoLog;
    PFN_glDeleteProgram DeleteProgram;
    PFN_glUseProgram UseProgram;
    PFN_glGetUniformLocation GetUniformLocation;
    PFN_glGetActiveUniform GetActiveUniform;
    PFN_glUniformMatrix3fv UniformMatrix3fv;
    PFN_glUniform1i Uniform1i;
    PFN_glUniform1f Uniform1f;
    PFN_glUniform2f Uniform2f;
    PFN_glUniform3f Uniform3f;
    PFN_glUniform4f Uniform4f;
    PFN_glUniformMatrix4fv UniformMatrix4fv;
    PFN_glGenBuffers GenBuffers;
    PFN_glDeleteBuffers DeleteBuffers;
    PFN_glBindBuffer BindBuffer;
    PFN_glBufferData BufferData;
    PFN_glBufferSubData BufferSubData;
    PFN_glGenVertexArrays GenVertexArrays;
    PFN_glDeleteVertexArrays DeleteVertexArrays;
    PFN_glBindVertexArray BindVertexArray;
    PFN_glEnableVertexAttribArray EnableVertexAttribArray;
    PFN_glVertexAttribPointer VertexAttribPointer;
    PFN_glDrawElements DrawElements;
    PFN_glDrawArrays DrawArrays;
    PFN_glVertexAttribDivisor VertexAttribDivisor;
    PFN_glDrawElementsInstanced DrawElementsInstanced;
    PFN_glDrawBuffers DrawBuffers;
    PFN_glColorMask ColorMask;
    PFN_glGenQueries GenQueries;
    PFN_glDeleteQueries DeleteQueries;
    PFN_glBeginQuery BeginQuery;
    PFN_glEndQuery EndQuery;
    PFN_glGetQueryObjectuiv GetQueryObjectuiv;

    R3DUniformLocs u;
    R3DUniformLocs *cur_u;
    GLuint cur_program;
    GLuint cached_program;
    bool cached_program_valid;
    int cached_active_texture;
    GLuint cached_tex[3];
    int cached_cull;
    int ucache_instanced, ucache_skinned, ucache_has_texture;
    int ucache_unlit, ucache_triplanar, ucache_shader_mode;
    float ucache_invert, ucache_scroll_u, ucache_scroll_v;
    float ucache_color[4];
    float ucache_light_dir[3], ucache_light_color[3], ucache_ambient[3];
    const R3DSkin *joint_owner_skin;
    unsigned long long frame_serial;
    GLuint sky_program;
    GLuint sky_vao;
    GLint su_right, su_up, su_forward, su_tan, su_aspect;
    GLint su_top, su_horizon, su_ground_horizon, su_ground_bottom;
    GLint su_curve, su_ground_curve, su_energy;
    GLuint shadow_program;
    GLuint default_instance_vbo;
    GLuint shadow_fbo;
    GLuint shadow_tex;
    GLint sh_light_vp;
    GLint sh_offset;
    Mat4 shadow_vp;
    int shadow_size;
    bool occlusion_supported;
    GLuint query_vao;
    GLuint query_vbo;
    GLuint query_ibo;
    GLuint query_instance_vbo;
} g;

typedef struct {
    GLint viewport[4];
    GLint fbo;
    GLint program;
    GLint vao;
    GLint array_buffer;
    GLint element_buffer;
    GLint active_texture;
    GLint tex0;
    GLint tex1;
    GLint blend_src_rgb, blend_dst_rgb, blend_src_a, blend_dst_a;
    GLint depth_func, depth_mask;
    GLint unpack_alignment;
    GLfloat clear_color[4];
    GLboolean blend, depth_test, cull_face, scissor;
} GpuSaved;

static GpuSaved g_saved;

#define LOAD_PROC(field, name) do { \
    g.field = (PFN_##name)SDL_GL_GetProcAddress(#name); \
    if (!g.field) { fprintf(stderr, "[RENDERER3D] Missing GL function: %s\n", #name); return false; } \
} while (0)

static bool load_procs(void) {
    LOAD_PROC(GetString, glGetString);
    LOAD_PROC(GetIntegerv, glGetIntegerv);
    LOAD_PROC(GetFloatv, glGetFloatv);
    LOAD_PROC(IsEnabled, glIsEnabled);
    LOAD_PROC(Enable, glEnable);
    LOAD_PROC(Disable, glDisable);
    LOAD_PROC(BlendFunc, glBlendFunc);
    LOAD_PROC(BlendFuncSeparate, glBlendFuncSeparate);
    LOAD_PROC(DepthFunc, glDepthFunc);
    LOAD_PROC(DepthMask, glDepthMask);
    LOAD_PROC(CullFace, glCullFace);
    LOAD_PROC(FrontFace, glFrontFace);
    LOAD_PROC(Viewport, glViewport);
    LOAD_PROC(ClearColor, glClearColor);
    LOAD_PROC(Clear, glClear);
    LOAD_PROC(GenTextures, glGenTextures);
    LOAD_PROC(DeleteTextures, glDeleteTextures);
    LOAD_PROC(BindTexture, glBindTexture);
    LOAD_PROC(ActiveTexture, glActiveTexture);
    LOAD_PROC(TexImage2D, glTexImage2D);
    LOAD_PROC(TexSubImage2D, glTexSubImage2D);
    LOAD_PROC(TexParameteri, glTexParameteri);
    LOAD_PROC(PixelStorei, glPixelStorei);
    LOAD_PROC(GenFramebuffers, glGenFramebuffers);
    LOAD_PROC(DeleteFramebuffers, glDeleteFramebuffers);
    LOAD_PROC(BindFramebuffer, glBindFramebuffer);
    LOAD_PROC(FramebufferTexture2D, glFramebufferTexture2D);
    LOAD_PROC(GenRenderbuffers, glGenRenderbuffers);
    LOAD_PROC(DeleteRenderbuffers, glDeleteRenderbuffers);
    LOAD_PROC(BindRenderbuffer, glBindRenderbuffer);
    LOAD_PROC(RenderbufferStorage, glRenderbufferStorage);
    LOAD_PROC(FramebufferRenderbuffer, glFramebufferRenderbuffer);
    LOAD_PROC(CheckFramebufferStatus, glCheckFramebufferStatus);
    LOAD_PROC(BlitFramebuffer, glBlitFramebuffer);
    LOAD_PROC(CreateShader, glCreateShader);
    LOAD_PROC(ShaderSource, glShaderSource);
    LOAD_PROC(CompileShader, glCompileShader);
    LOAD_PROC(GetShaderiv, glGetShaderiv);
    LOAD_PROC(GetShaderInfoLog, glGetShaderInfoLog);
    LOAD_PROC(DeleteShader, glDeleteShader);
    LOAD_PROC(CreateProgram, glCreateProgram);
    LOAD_PROC(AttachShader, glAttachShader);
    LOAD_PROC(BindAttribLocation, glBindAttribLocation);
    LOAD_PROC(LinkProgram, glLinkProgram);
    LOAD_PROC(GetProgramiv, glGetProgramiv);
    LOAD_PROC(GetProgramInfoLog, glGetProgramInfoLog);
    LOAD_PROC(DeleteProgram, glDeleteProgram);
    LOAD_PROC(UseProgram, glUseProgram);
    LOAD_PROC(GetUniformLocation, glGetUniformLocation);
    LOAD_PROC(GetActiveUniform, glGetActiveUniform);
    LOAD_PROC(UniformMatrix3fv, glUniformMatrix3fv);
    LOAD_PROC(Uniform1i, glUniform1i);
    LOAD_PROC(Uniform1f, glUniform1f);
    LOAD_PROC(Uniform2f, glUniform2f);
    LOAD_PROC(Uniform3f, glUniform3f);
    LOAD_PROC(Uniform4f, glUniform4f);
    LOAD_PROC(UniformMatrix4fv, glUniformMatrix4fv);
    LOAD_PROC(GenBuffers, glGenBuffers);
    LOAD_PROC(DeleteBuffers, glDeleteBuffers);
    LOAD_PROC(BindBuffer, glBindBuffer);
    LOAD_PROC(BufferData, glBufferData);
    LOAD_PROC(BufferSubData, glBufferSubData);
    LOAD_PROC(GenVertexArrays, glGenVertexArrays);
    LOAD_PROC(DeleteVertexArrays, glDeleteVertexArrays);
    LOAD_PROC(BindVertexArray, glBindVertexArray);
    LOAD_PROC(EnableVertexAttribArray, glEnableVertexAttribArray);
    LOAD_PROC(VertexAttribPointer, glVertexAttribPointer);
    LOAD_PROC(DrawElements, glDrawElements);
    LOAD_PROC(DrawArrays, glDrawArrays);
    LOAD_PROC(VertexAttribDivisor, glVertexAttribDivisor);
    LOAD_PROC(DrawElementsInstanced, glDrawElementsInstanced);
    LOAD_PROC(DrawBuffers, glDrawBuffers);
    LOAD_PROC(ColorMask, glColorMask);
    return true;
}

static bool load_occlusion_procs(void) {
    g.GenQueries = (PFN_glGenQueries)SDL_GL_GetProcAddress("glGenQueries");
    g.DeleteQueries = (PFN_glDeleteQueries)SDL_GL_GetProcAddress("glDeleteQueries");
    g.BeginQuery = (PFN_glBeginQuery)SDL_GL_GetProcAddress("glBeginQuery");
    g.EndQuery = (PFN_glEndQuery)SDL_GL_GetProcAddress("glEndQuery");
    g.GetQueryObjectuiv = (PFN_glGetQueryObjectuiv)SDL_GL_GetProcAddress("glGetQueryObjectuiv");
    return g.GenQueries && g.DeleteQueries && g.BeginQuery && g.EndQuery &&
           g.GetQueryObjectuiv;
}

static void gpu_reset_uniform_cache(void) {
    const float invalid = -1.0e30f;
    g.ucache_instanced = -1;
    g.ucache_skinned = -1;
    g.ucache_has_texture = -1;
    g.ucache_unlit = -1;
    g.ucache_triplanar = -1;
    g.ucache_shader_mode = -1;
    g.ucache_invert = invalid;
    g.ucache_scroll_u = invalid;
    g.ucache_scroll_v = invalid;
    for (int i = 0; i < 4; i++) g.ucache_color[i] = invalid;
    for (int i = 0; i < 3; i++) {
        g.ucache_light_dir[i] = invalid;
        g.ucache_light_color[i] = invalid;
        g.ucache_ambient[i] = invalid;
    }
}

static void gpu_cache_invalidate(void) {
    g.cached_program_valid = false;
    g.cached_program = 0;
    g.cached_active_texture = -1;
    for (int i = 0; i < 3; i++) g.cached_tex[i] = 0xFFFFFFFFu;
    g.cached_cull = -1;
    g.joint_owner_skin = NULL;
    gpu_reset_uniform_cache();
}

static void gpu_use_program(GLuint program) {
    if (!g.cached_program_valid || g.cached_program != program) {
        g.UseProgram(program);
        g.cached_program_valid = true;
        g.cached_program = program;
        gpu_reset_uniform_cache();
    }
}

static void gpu_active_texture(GLenum unit) {
    int value = (int)unit;
    if (g.cached_active_texture != value) {
        g.ActiveTexture(unit);
        g.cached_active_texture = value;
    }
}

static void gpu_bind_texture(GLenum unit, GLuint tex) {
    int index = (int)(unit - GL_TEXTURE0);
    gpu_active_texture(unit);
    if (index >= 0 && index < 3) {
        if (g.cached_tex[index] != tex) {
            g.BindTexture(GL_TEXTURE_2D, tex);
            g.cached_tex[index] = tex;
        }
    } else {
        g.BindTexture(GL_TEXTURE_2D, tex);
    }
}

static void gpu_set_cull(int enabled) {
    if (g.cached_cull == enabled) return;
    if (enabled) g.Enable(GL_CULL_FACE);
    else g.Disable(GL_CULL_FACE);
    g.cached_cull = enabled;
}

static void gpu_uniform1i_cached(int *cache, int loc, int value) {
    if (*cache == value) return;
    g.Uniform1i(loc, value);
    *cache = value;
}

static void gpu_uniform1f_cached(float *cache, int loc, float value) {
    if (*cache == value) return;
    g.Uniform1f(loc, value);
    *cache = value;
}

static void gpu_uniform2f_cached(float *cache_a, float *cache_b, int loc,
                                 float a, float b) {
    if (*cache_a == a && *cache_b == b) return;
    g.Uniform2f(loc, a, b);
    *cache_a = a;
    *cache_b = b;
}

static void gpu_uniform3f_cached(float cache[3], int loc, const float value[3]) {
    if (cache[0] == value[0] && cache[1] == value[1] && cache[2] == value[2])
        return;
    g.Uniform3f(loc, value[0], value[1], value[2]);
    cache[0] = value[0];
    cache[1] = value[1];
    cache[2] = value[2];
}

static void gpu_uniform4f_cached(float cache[4], int loc,
                                 float a, float b, float c, float d) {
    if (cache[0] == a && cache[1] == b && cache[2] == c && cache[3] == d)
        return;
    g.Uniform4f(loc, a, b, c, d);
    cache[0] = a;
    cache[1] = b;
    cache[2] = c;
    cache[3] = d;
}

static void gpu_save(GpuSaved *s) {
    g.GetIntegerv(GL_VIEWPORT, s->viewport);
    g.GetIntegerv(GL_FRAMEBUFFER_BINDING, &s->fbo);
    g.GetIntegerv(GL_CURRENT_PROGRAM, &s->program);
    g.GetIntegerv(GL_VERTEX_ARRAY_BINDING, &s->vao);
    g.GetIntegerv(GL_ARRAY_BUFFER_BINDING, &s->array_buffer);
    g.GetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &s->element_buffer);
    g.GetIntegerv(GL_ACTIVE_TEXTURE, &s->active_texture);
    g.ActiveTexture(GL_TEXTURE0);
    g.GetIntegerv(GL_TEXTURE_BINDING_2D, &s->tex0);
    g.ActiveTexture(GL_TEXTURE1);
    g.GetIntegerv(GL_TEXTURE_BINDING_2D, &s->tex1);
    g.ActiveTexture((GLenum)s->active_texture);
    g.GetIntegerv(GL_BLEND_SRC_RGB, &s->blend_src_rgb);
    g.GetIntegerv(GL_BLEND_DST_RGB, &s->blend_dst_rgb);
    g.GetIntegerv(GL_BLEND_SRC_ALPHA, &s->blend_src_a);
    g.GetIntegerv(GL_BLEND_DST_ALPHA, &s->blend_dst_a);
    g.GetIntegerv(GL_DEPTH_FUNC, &s->depth_func);
    g.GetIntegerv(GL_DEPTH_WRITEMASK, &s->depth_mask);
    g.GetIntegerv(GL_UNPACK_ALIGNMENT, &s->unpack_alignment);
    g.GetFloatv(GL_COLOR_CLEAR_VALUE, s->clear_color);
    s->blend = g.IsEnabled(GL_BLEND);
    s->depth_test = g.IsEnabled(GL_DEPTH_TEST);
    s->cull_face = g.IsEnabled(GL_CULL_FACE);
    s->scissor = g.IsEnabled(GL_SCISSOR_TEST);
}

static void gpu_restore(const GpuSaved *s) {
    g.BindFramebuffer(GL_FRAMEBUFFER, (GLuint)s->fbo);
    g.Viewport(s->viewport[0], s->viewport[1], s->viewport[2], s->viewport[3]);
    g.UseProgram((GLuint)s->program);
    g.BindVertexArray((GLuint)s->vao);
    g.BindBuffer(GL_ARRAY_BUFFER, (GLuint)s->array_buffer);
    g.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, (GLuint)s->element_buffer);
    g.ActiveTexture(GL_TEXTURE0);
    g.BindTexture(GL_TEXTURE_2D, (GLuint)s->tex0);
    g.ActiveTexture(GL_TEXTURE1);
    g.BindTexture(GL_TEXTURE_2D, (GLuint)s->tex1);
    g.ActiveTexture((GLenum)s->active_texture);
    g.BlendFuncSeparate((GLenum)s->blend_src_rgb, (GLenum)s->blend_dst_rgb,
                        (GLenum)s->blend_src_a, (GLenum)s->blend_dst_a);
    g.DepthFunc((GLenum)s->depth_func);
    g.DepthMask((GLboolean)s->depth_mask);
    g.PixelStorei(GL_UNPACK_ALIGNMENT, s->unpack_alignment);
    g.ClearColor(s->clear_color[0], s->clear_color[1], s->clear_color[2], s->clear_color[3]);
    if (s->blend) g.Enable(GL_BLEND); else g.Disable(GL_BLEND);
    if (s->depth_test) g.Enable(GL_DEPTH_TEST); else g.Disable(GL_DEPTH_TEST);
    if (s->cull_face) g.Enable(GL_CULL_FACE); else g.Disable(GL_CULL_FACE);
    if (s->scissor) g.Enable(GL_SCISSOR_TEST); else g.Disable(GL_SCISSOR_TEST);
    gpu_cache_invalidate();
}

static GLuint compile_shader(GLenum type, const char *source) {
    GLuint shader = g.CreateShader(type);
    if (!shader) return 0;
    g.ShaderSource(shader, 1, &source, NULL);
    g.CompileShader(shader);
    GLint ok = 0;
    g.GetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024];
        GLsizei len = 0;
        g.GetShaderInfoLog(shader, sizeof(log) - 1, &len, log);
        log[len < (GLsizei)sizeof(log) ? len : (GLsizei)sizeof(log) - 1] = '\0';
        fprintf(stderr, "[RENDERER3D] Shader compile failed: %s\n", log);
        g.DeleteShader(shader);
        return 0;
    }
    return shader;
}

static GLint find_uniform(GLuint prog, const char *name) {
    return g.GetUniformLocation ? g.GetUniformLocation(prog, name) : -1;
}

static R3DUniformKind uniform_kind_from_gl(GLenum type) {
    switch (type) {
        case 0x1404: return R3D_UNIFORM_INT;      /* GL_INT */
        case 0x8B56: return R3D_UNIFORM_INT;      /* GL_BOOL */
        case 0x1406: return R3D_UNIFORM_FLOAT;    /* GL_FLOAT */
        case 0x8B50: return R3D_UNIFORM_VEC2;     /* GL_FLOAT_VEC2 */
        case 0x8B51: return R3D_UNIFORM_VEC3;     /* GL_FLOAT_VEC3 */
        case 0x8B52: return R3D_UNIFORM_VEC4;     /* GL_FLOAT_VEC4 */
        case 0x8B5B: return R3D_UNIFORM_MAT3;     /* GL_FLOAT_MAT3 */
        case 0x8B5C: return R3D_UNIFORM_MAT4;     /* GL_FLOAT_MAT4 */
        default: return R3D_UNIFORM_FLOAT;
    }
}

static int uniform_component_count(R3DUniformKind kind) {
    switch (kind) {
        case R3D_UNIFORM_VEC2: return 2;
        case R3D_UNIFORM_VEC3: return 3;
        case R3D_UNIFORM_VEC4: return 4;
        case R3D_UNIFORM_MAT3: return 9;
        case R3D_UNIFORM_MAT4: return 16;
        default: return 1;
    }
}

static bool is_standard_uniform_name(const char *name) {
    static const char *names[] = {
        "u_model", "u_viewproj", "u_skinned", "u_joints", "u_texture",
        "u_has_texture", "u_color", "u_shader_mode", "u_invert", "u_uv_scroll",
        "u_unlit", "u_ambient", "u_light_dir", "u_light_color", "u_instanced",
        "u_offset", "u_triplanar", "u_shadow_map", "u_shadows_enabled", "u_light_vp",
        "u_shadow_texel", "u_cam_pos", "u_fog_color", "u_fog_range",
        "u_fog_enabled", NULL
    };
    for (int i = 0; names[i]; i++)
        if (strcmp(name, names[i]) == 0) return true;
    return false;
}

bool r3d_gpu_compile_shader(R3DShader *shader) {
    if (!shader || !shader->vert_source || !shader->frag_source) return false;
    if (!g.ready) return false;
    GLuint vs = compile_shader(GL_VERTEX_SHADER, shader->vert_source);
    GLuint fs = compile_shader(GL_FRAGMENT_SHADER, shader->frag_source);
    if (!vs || !fs) {
        if (vs) g.DeleteShader(vs);
        if (fs) g.DeleteShader(fs);
        return false;
    }
    GLuint prog = g.CreateProgram();
    if (!prog) { g.DeleteShader(vs); g.DeleteShader(fs); return false; }
    g.AttachShader(prog, vs);
    g.AttachShader(prog, fs);
    g.BindAttribLocation(prog, 0, "a_pos");
    g.BindAttribLocation(prog, 1, "a_normal");
    g.BindAttribLocation(prog, 2, "a_uv");
    g.BindAttribLocation(prog, 3, "a_joints");
    g.BindAttribLocation(prog, 4, "a_weights");
    g.BindAttribLocation(prog, 5, "a_inst0");
    g.BindAttribLocation(prog, 6, "a_inst1");
    g.BindAttribLocation(prog, 7, "a_inst2");
    g.BindAttribLocation(prog, 8, "a_inst3");
    g.BindAttribLocation(prog, 9, "a_tint");
    g.LinkProgram(prog);
    g.DeleteShader(vs);
    g.DeleteShader(fs);
    GLint ok = 0;
    g.GetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[1024];
        GLsizei len = 0;
        g.GetProgramInfoLog(prog, sizeof(log) - 1, &len, log);
        log[len < (GLsizei)sizeof(log) ? len : (GLsizei)sizeof(log) - 1] = '\0';
        fprintf(stderr, "[RENDERER3D] Custom shader '%s' link failed: %s\n",
                shader->name ? shader->name : "?", log);
        g.DeleteProgram(prog);
        return false;
    }
    /* Preserve user-set uniform values across reloads before replacing
     * reflection data. */
    char *old_names[R3D_MAX_SHADER_UNIFORMS];
    R3DUniformKind old_kinds[R3D_MAX_SHADER_UNIFORMS];
    float old_values[R3D_MAX_SHADER_UNIFORMS][16];
    int old_count = shader->uniform_count;
    if (old_count > R3D_MAX_SHADER_UNIFORMS) old_count = R3D_MAX_SHADER_UNIFORMS;
    for (int i = 0; i < old_count; i++) {
        old_names[i] = shader->uniforms[i].name ? bfe_strdup(shader->uniforms[i].name) : NULL;
        old_kinds[i] = shader->uniforms[i].kind;
        memcpy(old_values[i], shader->uniforms[i].values, sizeof(old_values[i]));
        free(shader->uniforms[i].name);
        shader->uniforms[i].name = NULL;
    }
    shader->uniform_count = 0;
    if (shader->gpu_program) g.DeleteProgram(shader->gpu_program);
    shader->gpu_program = prog;
    shader->loc.model = find_uniform(prog, "u_model");
    shader->loc.viewproj = find_uniform(prog, "u_viewproj");
    shader->loc.skinned = find_uniform(prog, "u_skinned");
    shader->loc.joints = find_uniform(prog, "u_joints");
    shader->loc.texture = find_uniform(prog, "u_texture");
    shader->loc.has_texture = find_uniform(prog, "u_has_texture");
    shader->loc.color = find_uniform(prog, "u_color");
    shader->loc.shader_mode = find_uniform(prog, "u_shader_mode");
    shader->loc.invert = find_uniform(prog, "u_invert");
    shader->loc.uv_scroll = find_uniform(prog, "u_uv_scroll");
    shader->loc.unlit = find_uniform(prog, "u_unlit");
    shader->loc.ambient = find_uniform(prog, "u_ambient");
    shader->loc.light_dir = find_uniform(prog, "u_light_dir");
    shader->loc.light_color = find_uniform(prog, "u_light_color");
    shader->loc.instanced = find_uniform(prog, "u_instanced");
    shader->loc.offset = find_uniform(prog, "u_offset");
    shader->loc.triplanar = find_uniform(prog, "u_triplanar");
    shader->loc.shadow_map = find_uniform(prog, "u_shadow_map");
    shader->loc.shadows_enabled = find_uniform(prog, "u_shadows_enabled");
    shader->loc.light_vp = find_uniform(prog, "u_light_vp");
    shader->loc.shadow_texel = find_uniform(prog, "u_shadow_texel");
    shader->loc.cam_pos = find_uniform(prog, "u_cam_pos");
    shader->loc.fog_color = find_uniform(prog, "u_fog_color");
    shader->loc.fog_range = find_uniform(prog, "u_fog_range");
    shader->loc.fog_enabled = find_uniform(prog, "u_fog_enabled");
    GLint active = 0, max_name = 128;
    g.GetProgramiv(prog, GL_ACTIVE_UNIFORMS, &active);
    g.GetProgramiv(prog, GL_ACTIVE_UNIFORM_MAX_LENGTH, &max_name);
    if (max_name < 1 || max_name > 512) max_name = 512;
    char name[512];
    for (GLint i = 0; i < active && shader->uniform_count < R3D_MAX_SHADER_UNIFORMS; i++) {
        GLsizei len = 0, size = 0;
        GLenum type = 0;
        name[0] = '\0';
        g.GetActiveUniform(prog, (GLuint)i, max_name, &len, &size, &type, name);
        if (len <= 0 || size > 1) continue;
        int bracket = 0;
        for (int k = 0; name[k]; k++) if (name[k] == '[') { bracket = 1; break; }
        if (bracket) continue;
        if (is_standard_uniform_name(name)) continue;
        GLint loc = find_uniform(prog, name);
        if (loc < 0) continue;
        R3DShaderUniform *u = &shader->uniforms[shader->uniform_count++];
        memset(u, 0, sizeof(*u));
        size_t nlen = strlen(name);
        u->name = malloc(nlen + 1);
        if (!u->name) { shader->uniform_count--; break; }
        memcpy(u->name, name, nlen + 1);
        u->kind = uniform_kind_from_gl(type);
        u->location = loc;
        u->value_count = uniform_component_count(u->kind);
        for (int old = 0; old < old_count; old++) {
            if (old_names[old] && strcmp(old_names[old], name) == 0) {
                u->kind = old_kinds[old];
                u->value_count = uniform_component_count(u->kind);
                memcpy(u->values, old_values[old], sizeof(u->values));
                break;
            }
        }
    }
    for (int i = 0; i < old_count; i++) free(old_names[i]);
    shader->frame_serial = 0;
    return true;
}

void r3d_gpu_free_shader(R3DShader *shader) {
    if (!shader || !shader->gpu_program) return;
    if (g.ready) g.DeleteProgram(shader->gpu_program);
    shader->gpu_program = 0;
}

bool r3d_gpu_reload_shader(R3DShader *shader) {
    return r3d_gpu_compile_shader(shader);
}

static bool create_program(Renderer3D *r) {
    const char *vertex_source = r ? r->builtin_shader_sources[0][0] : NULL;
    const char *fragment_source = r ? r->builtin_shader_sources[0][1] : NULL;
    if (!vertex_source || !fragment_source) {
        fprintf(stderr, "[RENDERER3D] Built-in main shader sources not registered\n");
        return false;
    }
    GLuint vs = compile_shader(GL_VERTEX_SHADER, vertex_source);
    GLuint fs = compile_shader(GL_FRAGMENT_SHADER, fragment_source);
    if (!vs || !fs) return false;
    GLuint prog = g.CreateProgram();
    g.AttachShader(prog, vs);
    g.AttachShader(prog, fs);
    g.BindAttribLocation(prog, 0, "a_pos");
    g.BindAttribLocation(prog, 1, "a_normal");
    g.BindAttribLocation(prog, 2, "a_uv");
    g.BindAttribLocation(prog, 3, "a_joints");
    g.BindAttribLocation(prog, 4, "a_weights");
    g.BindAttribLocation(prog, 5, "a_inst0");
    g.BindAttribLocation(prog, 6, "a_inst1");
    g.BindAttribLocation(prog, 7, "a_inst2");
    g.BindAttribLocation(prog, 8, "a_inst3");
    g.BindAttribLocation(prog, 9, "a_tint");
    g.LinkProgram(prog);
    g.DeleteShader(vs);
    g.DeleteShader(fs);
    GLint ok = 0;
    g.GetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[1024];
        GLsizei len = 0;
        g.GetProgramInfoLog(prog, sizeof(log) - 1, &len, log);
        log[len < (GLsizei)sizeof(log) ? len : (GLsizei)sizeof(log) - 1] = '\0';
        fprintf(stderr, "[RENDERER3D] Program link failed: %s\n", log);
        g.DeleteProgram(prog);
        return false;
    }
    g.cur_u->model = g.GetUniformLocation(prog, "u_model");
    g.cur_u->viewproj = g.GetUniformLocation(prog, "u_viewproj");
    g.cur_u->skinned = g.GetUniformLocation(prog, "u_skinned");
    g.cur_u->joints = g.GetUniformLocation(prog, "u_joints");
    g.cur_u->texture = g.GetUniformLocation(prog, "u_texture");
    g.cur_u->has_texture = g.GetUniformLocation(prog, "u_has_texture");
    g.cur_u->color = g.GetUniformLocation(prog, "u_color");
    g.cur_u->shader_mode = g.GetUniformLocation(prog, "u_shader_mode");
    g.cur_u->invert = g.GetUniformLocation(prog, "u_invert");
    g.cur_u->uv_scroll = g.GetUniformLocation(prog, "u_uv_scroll");
    g.cur_u->unlit = g.GetUniformLocation(prog, "u_unlit");
    g.cur_u->ambient = g.GetUniformLocation(prog, "u_ambient");
    g.cur_u->light_dir = g.GetUniformLocation(prog, "u_light_dir");
    g.cur_u->light_color = g.GetUniformLocation(prog, "u_light_color");
    g.cur_u->instanced = g.GetUniformLocation(prog, "u_instanced");
    g.cur_u->offset = g.GetUniformLocation(prog, "u_offset");
    g.cur_u->triplanar = g.GetUniformLocation(prog, "u_triplanar");
    g.cur_u->shadow_map = g.GetUniformLocation(prog, "u_shadow_map");
    g.cur_u->shadows_enabled = g.GetUniformLocation(prog, "u_shadows_enabled");
    g.cur_u->light_vp = g.GetUniformLocation(prog, "u_light_vp");
    g.cur_u->shadow_texel = g.GetUniformLocation(prog, "u_shadow_texel");
    g.cur_u->cam_pos = g.GetUniformLocation(prog, "u_cam_pos");
    g.cur_u->fog_color = g.GetUniformLocation(prog, "u_fog_color");
    g.cur_u->fog_range = g.GetUniformLocation(prog, "u_fog_range");
    g.cur_u->fog_enabled = g.GetUniformLocation(prog, "u_fog_enabled");
    g.program = prog;
    g.cur_program = prog;
    g.cur_u = &g.u;
    return true;
}

static bool create_sky_program(Renderer3D *r) {
    const char *vertex_source = r ? r->builtin_shader_sources[1][0] : NULL;
    const char *fragment_source = r ? r->builtin_shader_sources[1][1] : NULL;
    if (!vertex_source || !fragment_source) {
        fprintf(stderr, "[RENDERER3D] Built-in sky shader sources not registered\n");
        return false;
    }
    GLuint vs = compile_shader(GL_VERTEX_SHADER, vertex_source);
    GLuint fs = compile_shader(GL_FRAGMENT_SHADER, fragment_source);
    if (!vs || !fs) return false;
    GLuint prog = g.CreateProgram();
    g.AttachShader(prog, vs);
    g.AttachShader(prog, fs);
    g.LinkProgram(prog);
    g.DeleteShader(vs);
    g.DeleteShader(fs);
    GLint ok = 0;
    g.GetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[1024];
        GLsizei len = 0;
        g.GetProgramInfoLog(prog, sizeof(log) - 1, &len, log);
        log[len < (GLsizei)sizeof(log) ? len : (GLsizei)sizeof(log) - 1] = '\0';
        fprintf(stderr, "[RENDERER3D] Sky program link failed: %s\n", log);
        g.DeleteProgram(prog);
        return false;
    }
    g.su_right = g.GetUniformLocation(prog, "u_cam_right");
    g.su_up = g.GetUniformLocation(prog, "u_cam_up");
    g.su_forward = g.GetUniformLocation(prog, "u_cam_forward");
    g.su_tan = g.GetUniformLocation(prog, "u_tan_half_fov");
    g.su_aspect = g.GetUniformLocation(prog, "u_aspect");
    g.su_top = g.GetUniformLocation(prog, "u_sky_top");
    g.su_horizon = g.GetUniformLocation(prog, "u_sky_horizon");
    g.su_ground_horizon = g.GetUniformLocation(prog, "u_sky_ground_horizon");
    g.su_ground_bottom = g.GetUniformLocation(prog, "u_sky_ground_bottom");
    g.su_curve = g.GetUniformLocation(prog, "u_sky_curve");
    g.su_ground_curve = g.GetUniformLocation(prog, "u_sky_ground_curve");
    g.su_energy = g.GetUniformLocation(prog, "u_sky_energy");
    g.sky_program = prog;
    return true;
}

static bool create_shadow_program(Renderer3D *r) {
    const char *vertex_source = r ? r->builtin_shader_sources[2][0] : NULL;
    const char *fragment_source = r ? r->builtin_shader_sources[2][1] : NULL;
    if (!vertex_source || !fragment_source) {
        fprintf(stderr, "[RENDERER3D] Built-in shadow shader sources not registered\n");
        return false;
    }
    GLuint vs = compile_shader(GL_VERTEX_SHADER, vertex_source);
    GLuint fs = compile_shader(GL_FRAGMENT_SHADER, fragment_source);
    if (!vs || !fs) return false;
    GLuint prog = g.CreateProgram();
    g.AttachShader(prog, vs);
    g.AttachShader(prog, fs);
    g.BindAttribLocation(prog, 0, "a_pos");
    g.BindAttribLocation(prog, 5, "a_inst0");
    g.BindAttribLocation(prog, 6, "a_inst1");
    g.BindAttribLocation(prog, 7, "a_inst2");
    g.BindAttribLocation(prog, 8, "a_inst3");
    g.LinkProgram(prog);
    g.DeleteShader(vs);
    g.DeleteShader(fs);
    GLint ok = 0;
    g.GetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[1024];
        GLsizei len = 0;
        g.GetProgramInfoLog(prog, sizeof(log) - 1, &len, log);
        log[len < (GLsizei)sizeof(log) ? len : (GLsizei)sizeof(log) - 1] = '\0';
        fprintf(stderr, "[RENDERER3D] Shadow program link failed: %s\n", log);
        g.DeleteProgram(prog);
        return false;
    }
    g.sh_light_vp = g.GetUniformLocation(prog, "u_light_vp");
    g.sh_offset = g.GetUniformLocation(prog, "u_offset");
    g.shadow_program = prog;
    return true;
}

void r3d_gpu_delete_texture(unsigned int texture) {
    if (!texture || !g.ready) return;
    GpuSaved saved;
    gpu_save(&saved);
    g.DeleteTextures(1, &texture);
    gpu_restore(&saved);
}

static void ensure_joint_texture(Renderer3D *r) {
    if (r->gpu_joint_tex) return;
    GLuint tex = 0;
    g.GenTextures(1, &tex);
    g.ActiveTexture(GL_TEXTURE0 + 1);
    g.BindTexture(GL_TEXTURE_2D, tex);
    float zeros[16] = {0};
    g.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, 4, 1, 0, GL_RGBA, GL_FLOAT, zeros);
    g.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    g.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    g.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    g.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    r->gpu_joint_tex = tex;
    r->gpu_joint_capacity = 1;
}

bool r3d_gpu_init(Renderer3D *r) {
    if (!r) return false;
    if (!SDL_GL_GetCurrentContext()) return false;
    PFN_glGetString get_string = (PFN_glGetString)SDL_GL_GetProcAddress("glGetString");
    if (!get_string) return false;
    const char *version = (const char *)get_string(GL_VERSION);
    if (!version || !strstr(version, "OpenGL ES 3")) return false;
    const char *extensions = (const char *)get_string(GL_EXTENSIONS);
    if (!load_procs()) return false;
    g.cur_u = &g.u;
    g.cur_program = 0;
    if (!create_program(r)) return false;
    if (!create_sky_program(r)) return false;
    if (!create_shadow_program(r)) return false;
    g.ready = true;
    GpuSaved saved;
    gpu_save(&saved);
    ensure_joint_texture(r);
    if (!g.default_instance_vbo) {
        static const float initial_instance[20] = {
            1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1, 1,1,1,1
        };
        g.GenBuffers(1, &g.default_instance_vbo);
        g.BindBuffer(GL_ARRAY_BUFFER, g.default_instance_vbo);
        g.BufferData(GL_ARRAY_BUFFER, sizeof(initial_instance),
                     initial_instance, GL_STATIC_DRAW);
    }
    g.occlusion_supported = false;
    if (extensions &&
        (strstr(extensions, "GL_EXT_occlusion_query_boolean") ||
         strstr(extensions, "GL_ARB_occlusion_query2")) &&
        load_occlusion_procs()) {
        static const float cube_vertices[8 * 3] = {
            -1, -1, -1,  1, -1, -1,  1, 1, -1,  -1, 1, -1,
            -1, -1,  1,  1, -1,  1,  1, 1,  1,  -1, 1,  1
        };
        static const uint32_t cube_indices[36] = {
            0,1,2, 0,2,3, 4,6,5, 4,7,6,
            0,4,5, 0,5,1, 3,2,6, 3,6,7,
            0,3,7, 0,7,4, 1,5,6, 1,6,2
        };
        GLuint prev_vao = 0, prev_array = 0, prev_element = 0;
        g.GetIntegerv(GL_VERTEX_ARRAY_BINDING, (GLint *)&prev_vao);
        g.GetIntegerv(GL_ARRAY_BUFFER_BINDING, (GLint *)&prev_array);
        g.GetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, (GLint *)&prev_element);
        g.GenVertexArrays(1, &g.query_vao);
        g.BindVertexArray(g.query_vao);
        g.GenBuffers(1, &g.query_vbo);
        g.BindBuffer(GL_ARRAY_BUFFER, g.query_vbo);
        g.BufferData(GL_ARRAY_BUFFER, sizeof(cube_vertices),
                     cube_vertices, GL_STATIC_DRAW);
        g.EnableVertexAttribArray(0);
        g.VertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float),
                              (const void *)0);
        g.GenBuffers(1, &g.query_ibo);
        g.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, g.query_ibo);
        g.BufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(cube_indices),
                     cube_indices, GL_STATIC_DRAW);
        g.GenBuffers(1, &g.query_instance_vbo);
        g.BindBuffer(GL_ARRAY_BUFFER, g.query_instance_vbo);
        static const float zero_instance[16] = {0};
        g.BufferData(GL_ARRAY_BUFFER, sizeof(zero_instance),
                     zero_instance, GL_DYNAMIC_DRAW);
        for (int a = 0; a < 4; a++) {
            g.EnableVertexAttribArray((GLuint)(5 + a));
            g.VertexAttribPointer((GLuint)(5 + a), 4, GL_FLOAT, GL_FALSE,
                                  16 * sizeof(float),
                                  (const void *)((size_t)a * 4 * sizeof(float)));
            g.VertexAttribDivisor((GLuint)(5 + a), 1);
        }
        g.BindVertexArray(prev_vao);
        g.BindBuffer(GL_ARRAY_BUFFER, prev_array);
        g.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, prev_element);
        g.occlusion_supported = true;
    }
    g.GenVertexArrays(1, &g.sky_vao);
    gpu_restore(&saved);
    r->gpu_occlusion_supported = g.occlusion_supported;
    r->gpu_fbo_count = 0;
    r->gpu_fbo_active = -1;
    r->gpu_fbo_serial = 0;
    g.frame_serial = 0;
    gpu_cache_invalidate();
    r->gpu_program = 0; /* program is kept in global g.program */
    return true;
}

static void destroy_fbo_entry(R3DFboEntry *entry) {
    if (!entry) return;
    if (entry->fbo) { g.DeleteFramebuffers(1, &entry->fbo); entry->fbo = 0; }
    if (entry->color_tex) { g.DeleteTextures(1, &entry->color_tex); entry->color_tex = 0; }
    if (entry->depth_rb) { g.DeleteRenderbuffers(1, &entry->depth_rb); entry->depth_rb = 0; }
    entry->width = entry->height = 0;
    entry->last_used = 0;
}

static void destroy_all_fbos(Renderer3D *r) {
    if (!r) return;
    for (int i = 0; i < r->gpu_fbo_count; i++)
        destroy_fbo_entry(&r->gpu_fbos[i]);
    r->gpu_fbo_count = 0;
    r->gpu_fbo_active = -1;
}

static R3DFboEntry *active_fbo(Renderer3D *r) {
    if (!r || r->gpu_fbo_active < 0 || r->gpu_fbo_active >= r->gpu_fbo_count)
        return NULL;
    return &r->gpu_fbos[r->gpu_fbo_active];
}

void r3d_gpu_shutdown(Renderer3D *r) {
    if (!r || !g.ready) return;
    GpuSaved saved;
    gpu_save(&saved);
    destroy_all_fbos(r);
    if (r->gpu_frame_instance_vbo) {
        g.DeleteBuffers(1, &r->gpu_frame_instance_vbo);
        r->gpu_frame_instance_vbo = 0;
        r->gpu_frame_instance_capacity = 0;
    }
    if (r->gpu_shadow_instance_vbo) {
        g.DeleteBuffers(1, &r->gpu_shadow_instance_vbo);
        r->gpu_shadow_instance_vbo = 0;
        r->gpu_shadow_instance_capacity = 0;
    }
    if (g.default_instance_vbo) {
        g.DeleteBuffers(1, &g.default_instance_vbo);
        g.default_instance_vbo = 0;
    }
    if (g.query_vao) { g.DeleteVertexArrays(1, &g.query_vao); g.query_vao = 0; }
    if (g.query_vbo) { g.DeleteBuffers(1, &g.query_vbo); g.query_vbo = 0; }
    if (g.query_ibo) { g.DeleteBuffers(1, &g.query_ibo); g.query_ibo = 0; }
    if (g.query_instance_vbo) { g.DeleteBuffers(1, &g.query_instance_vbo); g.query_instance_vbo = 0; }
    g.occlusion_supported = false;
    r->gpu_occlusion_supported = false;
    if (r->gpu_joint_tex) { g.DeleteTextures(1, &r->gpu_joint_tex); r->gpu_joint_tex = 0; }
    if (g.sky_vao) { g.DeleteVertexArrays(1, &g.sky_vao); g.sky_vao = 0; }
    if (g.sky_program) { g.DeleteProgram(g.sky_program); g.sky_program = 0; }
    if (g.shadow_fbo) { g.DeleteFramebuffers(1, &g.shadow_fbo); g.shadow_fbo = 0; }
    if (g.shadow_tex) { g.DeleteTextures(1, &g.shadow_tex); g.shadow_tex = 0; }
    if (g.shadow_program) { g.DeleteProgram(g.shadow_program); g.shadow_program = 0; }
    g.shadow_size = 0;
    if (g.program) { g.DeleteProgram(g.program); g.program = 0; }
    for (int i = 0; i < r->shader_count; i++) {
        if (r->shaders[i].gpu_program) {
            g.DeleteProgram(r->shaders[i].gpu_program);
            r->shaders[i].gpu_program = 0;
        }
    }
    g.cur_u = &g.u;
    g.cur_program = 0;
    gpu_restore(&saved);
    r->gpu_available = false;
    g.ready = false;
}

bool r3d_gpu_upload_instances(Renderer3D *r, unsigned int *vbo, int *capacity,
                              const float *data, int float_count) {
    (void)r;
    if (!vbo || !capacity || !g.ready || !data || float_count <= 0) return false;
    if (*vbo == 0) {
        g.GenBuffers(1, vbo);
        if (*vbo == 0) return false;
    }
    g.BindBuffer(GL_ARRAY_BUFFER, *vbo);
    if (float_count > *capacity) {
        int next = *capacity > 0 ? *capacity : 512;
        while (next < float_count) next *= 2;
        g.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)next * sizeof(float)),
                     NULL, GL_DYNAMIC_DRAW);
        *capacity = next;
    }
    g.BufferSubData(GL_ARRAY_BUFFER, (GLintptr)0,
                    (GLsizeiptr)((size_t)float_count * sizeof(float)), data);
    return true;
}

void r3d_gpu_delete_buffer(unsigned int buffer) {
    if (!g.ready || !buffer) return;
    GpuSaved saved;
    gpu_save(&saved);
    GLuint b = (GLuint)buffer;
    g.DeleteBuffers(1, &b);
    gpu_restore(&saved);
}

void r3d_gpu_delete_query(unsigned int query) {
    if (!g.ready || !query || !g.occlusion_supported || !g.DeleteQueries)
        return;
    GLuint q = (GLuint)query;
    g.DeleteQueries(1, &q);
}

static bool create_fbo_entry(R3DFboEntry *entry, int w, int h) {
    if (!entry) return false;
    memset(entry, 0, sizeof(*entry));
    GLuint fbo = 0, color = 0, depth = 0;
    g.GenFramebuffers(1, &fbo);
    g.GenTextures(1, &color);
    g.ActiveTexture(GL_TEXTURE0);
    g.BindTexture(GL_TEXTURE_2D, color);
    g.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    g.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    g.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    g.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    g.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    g.GenRenderbuffers(1, &depth);
    g.BindRenderbuffer(GL_RENDERBUFFER, depth);
    g.RenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, w, h);
    g.BindFramebuffer(GL_FRAMEBUFFER, fbo);
    g.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color, 0);
    g.FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);
    if (g.CheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        fprintf(stderr, "[RENDERER3D] FBO incomplete\n");
        g.DeleteFramebuffers(1, &fbo);
        g.DeleteTextures(1, &color);
        g.DeleteRenderbuffers(1, &depth);
        return false;
    }
    entry->fbo = fbo;
    entry->color_tex = color;
    entry->depth_rb = depth;
    entry->width = w;
    entry->height = h;
    return true;
}

static bool ensure_fbo(Renderer3D *r) {
    int w = r->width > 0 ? r->width : 1280;
    int h = r->height > 0 ? r->height : 720;
    r->gpu_fbo_serial++;
    for (int i = 0; i < r->gpu_fbo_count; i++) {
        R3DFboEntry *entry = &r->gpu_fbos[i];
        if (entry->fbo && entry->width == w && entry->height == h) {
            entry->last_used = r->gpu_fbo_serial;
            r->gpu_fbo_active = i;
            return true;
        }
    }
    int slot = -1;
    if (r->gpu_fbo_count < R3D_MAX_FBO_CACHE) {
        slot = r->gpu_fbo_count;
        if (!create_fbo_entry(&r->gpu_fbos[slot], w, h)) return false;
        r->gpu_fbo_count++;
    } else {
        slot = 0;
        for (int i = 1; i < r->gpu_fbo_count; i++) {
            if (r->gpu_fbos[i].last_used < r->gpu_fbos[slot].last_used)
                slot = i;
        }
        destroy_fbo_entry(&r->gpu_fbos[slot]);
        if (!create_fbo_entry(&r->gpu_fbos[slot], w, h)) return false;
    }
    r->gpu_fbos[slot].last_used = r->gpu_fbo_serial;
    r->gpu_fbo_active = slot;
    return true;
}

unsigned int r3d_gpu_create_texture(const uint8_t *pixels, int w, int h) {
    if (!g.ready || !pixels || w <= 0 || h <= 0) return 0;
    GpuSaved saved;
    gpu_save(&saved);
    GLuint tex = 0;
    g.GenTextures(1, &tex);
    g.ActiveTexture(GL_TEXTURE0);
    g.BindTexture(GL_TEXTURE_2D, tex);
    g.PixelStorei(GL_UNPACK_ALIGNMENT, 1);
    g.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    g.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    g.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    g.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    g.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    gpu_restore(&saved);
    return tex;
}

bool r3d_gpu_upload_primitive(Renderer3D *r, R3DPrimitive *p) {
    if (!r || !p || !g.ready) return false;
    if (p->gl_vao) return true;
    GpuSaved saved;
    gpu_save(&saved);
    size_t vcount = p->vertex_count;
    float *data = calloc(vcount * 16, sizeof(float));
    if (!data) { gpu_restore(&saved); return false; }
    for (size_t i = 0; i < vcount; i++) {
        float *v = data + i * 16;
        v[0] = p->positions ? p->positions[i*3] : 0;
        v[1] = p->positions ? p->positions[i*3+1] : 0;
        v[2] = p->positions ? p->positions[i*3+2] : 0;
        v[3] = p->normals ? p->normals[i*3] : 0;
        v[4] = p->normals ? p->normals[i*3+1] : 1;
        v[5] = p->normals ? p->normals[i*3+2] : 0;
        v[6] = p->uvs ? p->uvs[i*2] : 0;
        v[7] = p->uvs ? p->uvs[i*2+1] : 0;
        v[8] = p->joints ? (float)p->joints[i*4+0] : 0;
        v[9] = p->joints ? (float)p->joints[i*4+1] : 0;
        v[10] = p->joints ? (float)p->joints[i*4+2] : 0;
        v[11] = p->joints ? (float)p->joints[i*4+3] : 0;
        v[12] = p->weights ? p->weights[i*4+0] : 0;
        v[13] = p->weights ? p->weights[i*4+1] : 0;
        v[14] = p->weights ? p->weights[i*4+2] : 0;
        v[15] = p->weights ? p->weights[i*4+3] : 0;
    }
    GLuint vao = 0, vbo = 0, ibo = 0;
    g.GenVertexArrays(1, &vao);
    g.GenBuffers(1, &vbo);
    g.GenBuffers(1, &ibo);
    g.BindVertexArray(vao);
    g.BindBuffer(GL_ARRAY_BUFFER, vbo);
    g.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(vcount * 16 * sizeof(float)), data, GL_STATIC_DRAW);
    free(data);
    g.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo);
    g.BufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(p->index_count * sizeof(uint32_t)),
                 p->indices, GL_STATIC_DRAW);
    GLsizei stride = 16 * sizeof(float);
    g.EnableVertexAttribArray(0);
    g.VertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, (const void *)0);
    g.EnableVertexAttribArray(1);
    g.VertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, (const void *)(3 * sizeof(float)));
    g.EnableVertexAttribArray(2);
    g.VertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, stride, (const void *)(6 * sizeof(float)));
    g.EnableVertexAttribArray(3);
    g.VertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, stride, (const void *)(8 * sizeof(float)));
    g.EnableVertexAttribArray(4);
    g.VertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, stride, (const void *)(12 * sizeof(float)));
    /* Instanced attributes point at a shared frame/static instance stream.
     * The default buffer keeps non-instanced draws valid until a command
     * rebinds the attribute pointers for its slice. */
    g.BindBuffer(GL_ARRAY_BUFFER, g.default_instance_vbo);
    for (int a = 0; a < 4; a++) {
        g.EnableVertexAttribArray((GLuint)(5 + a));
        g.VertexAttribPointer((GLuint)(5 + a), 4, GL_FLOAT, GL_FALSE,
                              20 * sizeof(float),
                              (const void *)((size_t)a * 4 * sizeof(float)));
        g.VertexAttribDivisor((GLuint)(5 + a), 1);
    }
    g.EnableVertexAttribArray(9);
    g.VertexAttribPointer(9, 4, GL_FLOAT, GL_FALSE, 20 * sizeof(float),
                          (const void *)(16 * sizeof(float)));
    g.VertexAttribDivisor(9, 1);
    p->gl_vao = vao;
    p->gl_vbo = vbo;
    p->gl_ibo = ibo;
    gpu_restore(&saved);
    return true;
}

void r3d_gpu_free_primitive(Renderer3D *r, R3DPrimitive *p) {
    if (!p || !g.ready) return;
    GpuSaved saved;
    gpu_save(&saved);
    if (p->gl_vao) g.DeleteVertexArrays(1, &p->gl_vao);
    if (p->gl_vbo) g.DeleteBuffers(1, &p->gl_vbo);
    if (p->gl_ibo) g.DeleteBuffers(1, &p->gl_ibo);
    if (p->gl_texture) g.DeleteTextures(1, &p->gl_texture);
    p->gl_vao = p->gl_vbo = p->gl_ibo = p->gl_texture = 0;
    (void)r;
    gpu_restore(&saved);
}

static void r3d_gpu_draw_sky(Renderer3D *r) {
    if (!r || !r->sky_enabled || !g.sky_program || !g.sky_vao) return;
    g.UseProgram(g.sky_program);
    g.Disable(GL_DEPTH_TEST);
    g.DepthMask(GL_FALSE);
    g.Disable(GL_BLEND);
    g.Disable(GL_CULL_FACE);
    float rx = r->view.m[0], ry = r->view.m[4], rz = r->view.m[8];
    float ux = r->view.m[1], uy = r->view.m[5], uz = r->view.m[9];
    float fx = -r->view.m[2], fy = -r->view.m[6], fz = -r->view.m[10];
    float tan_half = tanf(r->fov_rad * 0.5f);
    float aspect = (float)r->width / (float)(r->height > 0 ? r->height : 1);
    g.Uniform3f(g.su_right, rx, ry, rz);
    g.Uniform3f(g.su_up, ux, uy, uz);
    g.Uniform3f(g.su_forward, fx, fy, fz);
    g.Uniform1f(g.su_tan, tan_half);
    g.Uniform1f(g.su_aspect, aspect);
    g.Uniform3f(g.su_top, r->sky_top[0], r->sky_top[1], r->sky_top[2]);
    g.Uniform3f(g.su_horizon, r->sky_horizon[0], r->sky_horizon[1], r->sky_horizon[2]);
    g.Uniform3f(g.su_ground_horizon, r->sky_ground_horizon[0], r->sky_ground_horizon[1], r->sky_ground_horizon[2]);
    g.Uniform3f(g.su_ground_bottom, r->sky_ground_bottom[0], r->sky_ground_bottom[1], r->sky_ground_bottom[2]);
    g.Uniform1f(g.su_curve, r->sky_curve);
    g.Uniform1f(g.su_ground_curve, r->sky_ground_curve);
    g.Uniform1f(g.su_energy, r->sky_energy);
    g.BindVertexArray(g.sky_vao);
    g.DrawArrays(GL_TRIANGLES, 0, 3);
    g.DepthMask(GL_TRUE);
    g.Enable(GL_DEPTH_TEST);
    g.DepthFunc(GL_LEQUAL);
    g.Enable(GL_BLEND);
    g.BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

static void set_fog_uniforms(const Renderer3D *r) {
    g.Uniform3f(g.cur_u->cam_pos, r->cam_eye[0], r->cam_eye[1], r->cam_eye[2]);
    g.Uniform3f(g.cur_u->fog_color, r->fog_color[0], r->fog_color[1], r->fog_color[2]);
    g.Uniform2f(g.cur_u->fog_range, r->fog_start, r->fog_end);
    g.Uniform1i(g.cur_u->fog_enabled, r->fog_enabled ? 1 : 0);
}

static void poll_occlusion_queries(Renderer3D *r) {
    if (!r || !g.ready || !r->gpu_occlusion_supported ||
        !g.GetQueryObjectuiv)
        return;
    for (int ci = 0; ci < r->batch_cache_count; ci++) {
        R3DBatchCache *cache = &r->batch_caches[ci];
        if (!cache->active || cache->chunk_count <= 0) continue;
        for (int k = 0; k < cache->chunk_count; k++) {
            R3DBatchChunk *chunk = &cache->chunks[k];
            if (!chunk->gl_query || !chunk->query_pending) continue;
            GLuint available = 0;
            g.GetQueryObjectuiv(chunk->gl_query, GL_QUERY_RESULT_AVAILABLE,
                                &available);
            if (!available) continue;
            GLuint samples = 0;
            g.GetQueryObjectuiv(chunk->gl_query, GL_QUERY_RESULT, &samples);
            chunk->occluded = (samples == 0);
            chunk->result_frame = chunk->query_frame;
            chunk->query_pending = false;
        }
    }
}

void r3d_gpu_begin(Renderer3D *r) {
    if (!r || !g.ready) return;
    if (r->gpu_occlusion_supported)
        poll_occlusion_queries(r);
    g.frame_serial++;
    if (r->gpu_occlusion_supported) {
        if (!r->occlusion_culling || r->occlusion_query_cap <= 0) {
            for (int ci = 0; ci < r->batch_cache_count; ci++) {
                R3DBatchCache *cache = &r->batch_caches[ci];
                if (!cache->active || cache->chunk_count <= 0) continue;
                for (int k = 0; k < cache->chunk_count; k++)
                    cache->chunks[k].occluded = false;
            }
        } else {
            for (int ci = 0; ci < r->batch_cache_count; ci++) {
                R3DBatchCache *cache = &r->batch_caches[ci];
                if (!cache->active || cache->chunk_count <= 0) continue;
                for (int k = 0; k < cache->chunk_count; k++) {
                    R3DBatchChunk *chunk = &cache->chunks[k];
                    if (chunk->occluded &&
                        chunk->result_frame < (int)g.frame_serial - 1)
                        chunk->occluded = false;
                }
            }
        }
    }
    renderer_2d_flush(r->target);
    gpu_save(&g_saved);
    gpu_cache_invalidate();
    if (!ensure_fbo(r)) {
        gpu_restore(&g_saved);
        return;
    }
    R3DFboEntry *fbo = active_fbo(r);
    if (!fbo) {
        gpu_restore(&g_saved);
        return;
    }
    g.BindFramebuffer(GL_FRAMEBUFFER, fbo->fbo);
    g.Viewport(0, 0, fbo->width, fbo->height);
    g.Disable(GL_SCISSOR_TEST);
    g.Disable(GL_CULL_FACE);
    g.Enable(GL_DEPTH_TEST);
    g.DepthFunc(GL_LEQUAL);
    g.DepthMask(GL_TRUE);
    g.Enable(GL_BLEND);
    g.BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    g.ClearColor(r->clear_color[0], r->clear_color[1], r->clear_color[2], r->clear_color[3]);
    g.Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    r3d_gpu_draw_sky(r);
    gpu_cache_invalidate();
    g.cached_cull = 0;
    g.CullFace(GL_BACK);
    g.FrontFace(GL_CCW);
    g.cur_u = &g.u;
    g.cur_program = g.program;
    gpu_use_program(g.program);
    Mat4 vp = mat4_mul(r->proj, r->view);
    g.UniformMatrix4fv(g.cur_u->viewproj, 1, GL_FALSE, vp.m);
    g.Uniform1i(g.cur_u->texture, 0);
    g.Uniform1i(g.cur_u->joints, 1);
    g.Uniform1i(g.cur_u->instanced, 0);
    g.Uniform1i(g.cur_u->triplanar, 0);
    g.Uniform1i(g.cur_u->shadow_map, 2);
    g.Uniform1i(g.cur_u->shadows_enabled, 0);
    g.Uniform1f(g.cur_u->shadow_texel, 1.0f / 2048.0f);
    Mat4 no_shadow; mat4_identity(&no_shadow);
    g.UniformMatrix4fv(g.cur_u->light_vp, 1, GL_FALSE, no_shadow.m);
    g.Uniform3f(g.cur_u->light_dir, r->light_dir[0], r->light_dir[1], r->light_dir[2]);
    g.Uniform3f(g.cur_u->light_color, r->light_color[0], r->light_color[1], r->light_color[2]);
    g.Uniform3f(g.cur_u->ambient, r->ambient[0], r->ambient[1], r->ambient[2]);
    set_fog_uniforms(r);
    r->gpu_active = true;
}

static void upload_skin_texture(Renderer3D *r, const R3DSkin *skin) {
    if (!skin || skin->joint_count <= 0) return;
    if (g.joint_owner_skin == skin) return;
    int count = skin->joint_count;
    gpu_bind_texture(GL_TEXTURE1, r->gpu_joint_tex);
    if (count > r->gpu_joint_capacity) {
        g.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, 4, count, 0, GL_RGBA, GL_FLOAT, NULL);
        g.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        g.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        g.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        g.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        r->gpu_joint_capacity = count;
    }
    int needed = count * 16;
    if (needed > r->gpu_skin_scratch_capacity) {
        float *grown = realloc(r->gpu_skin_scratch,
                               (size_t)needed * sizeof(float));
        if (!grown) return;
        r->gpu_skin_scratch = grown;
        r->gpu_skin_scratch_capacity = needed;
    }
    float *buf = r->gpu_skin_scratch;
    for (int j = 0; j < count; j++) {
        for (int c = 0; c < 4; c++) {
            for (int row = 0; row < 4; row++) {
                buf[(size_t)(j * 4 + c) * 4 + (size_t)row] =
                    skin->pose[j].m[c * 4 + row];
            }
        }
    }
    g.PixelStorei(GL_UNPACK_ALIGNMENT, 1);
    g.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 4, count, GL_RGBA, GL_FLOAT, buf);
    g.joint_owner_skin = skin;
}

static void set_standard_frame_uniforms(Renderer3D *r, const R3DShader *sh) {
    (void)sh;
    Mat4 vp = mat4_mul(r->proj, r->view);
    g.UniformMatrix4fv(g.cur_u->viewproj, 1, GL_FALSE, vp.m);
    g.Uniform1i(g.cur_u->texture, 0);
    g.Uniform1i(g.cur_u->joints, 1);
    g.Uniform1i(g.cur_u->instanced, 0);
    g.Uniform1i(g.cur_u->triplanar, 0);
    g.Uniform1i(g.cur_u->shadow_map, 2);
    g.Uniform1i(g.cur_u->shadows_enabled, 0);
    g.Uniform1f(g.cur_u->shadow_texel, 1.0f / (float)(g.shadow_size > 0 ? g.shadow_size : 2048));
    Mat4 no_shadow; mat4_identity(&no_shadow);
    g.UniformMatrix4fv(g.cur_u->light_vp, 1, GL_FALSE, no_shadow.m);
    g.Uniform3f(g.cur_u->light_dir, r->light_dir[0], r->light_dir[1], r->light_dir[2]);
    g.Uniform3f(g.cur_u->light_color, r->light_color[0], r->light_color[1], r->light_color[2]);
    g.Uniform3f(g.cur_u->ambient, r->ambient[0], r->ambient[1], r->ambient[2]);
    g.Uniform3f(g.cur_u->cam_pos, r->cam_eye[0], r->cam_eye[1], r->cam_eye[2]);
    g.Uniform3f(g.cur_u->fog_color, r->fog_color[0], r->fog_color[1], r->fog_color[2]);
    g.Uniform2f(g.cur_u->fog_range, r->fog_start, r->fog_end);
    g.Uniform1i(g.cur_u->fog_enabled, r->fog_enabled ? 1 : 0);
}

static void apply_custom_uniforms(const R3DShader *sh) {
    if (!sh) return;
    for (int i = 0; i < sh->uniform_count; i++) {
        const R3DShaderUniform *u = &sh->uniforms[i];
        if (u->location < 0) continue;
        switch (u->kind) {
            case R3D_UNIFORM_INT: g.Uniform1i(u->location, (GLint)u->values[0]); break;
            case R3D_UNIFORM_FLOAT: g.Uniform1f(u->location, u->values[0]); break;
            case R3D_UNIFORM_VEC2: g.Uniform2f(u->location, u->values[0], u->values[1]); break;
            case R3D_UNIFORM_VEC3: g.Uniform3f(u->location, u->values[0], u->values[1], u->values[2]); break;
            case R3D_UNIFORM_VEC4: g.Uniform4f(u->location, u->values[0], u->values[1], u->values[2], u->values[3]); break;
            case R3D_UNIFORM_MAT3: g.UniformMatrix3fv(u->location, 1, GL_FALSE, u->values); break;
            case R3D_UNIFORM_MAT4: g.UniformMatrix4fv(u->location, 1, GL_FALSE, u->values); break;
            default: break;
        }
    }
}

void r3d_gpu_draw_model(Renderer3D *r, const R3DModel *model, const Mat4 *model_m,
                        const float tint[4]) {
    if (!r || !model || !g.ready || !r->gpu_active) return;
    R3DShader *custom = NULL;
    if (r->custom_shader_id > 0 && r->custom_shader_id <= r->shader_count &&
        r->shaders[r->custom_shader_id - 1].gpu_program)
        custom = &r->shaders[r->custom_shader_id - 1];
    if (custom) { g.cur_u = &custom->loc; g.cur_program = custom->gpu_program; }
    else { g.cur_u = &g.u; g.cur_program = g.program; }
    gpu_use_program(g.cur_program);
    if (custom && custom->frame_serial != g.frame_serial) {
        set_standard_frame_uniforms(r, custom);
        apply_custom_uniforms(custom);
        custom->frame_serial = g.frame_serial;
    }
    g.UniformMatrix4fv(g.cur_u->model, 1, GL_FALSE, model_m->m);
    gpu_uniform1i_cached(&g.ucache_instanced, g.cur_u->instanced, 0);
    gpu_uniform1i_cached(&g.ucache_shader_mode, g.cur_u->shader_mode, (int)r->shader_mode);
    gpu_uniform1f_cached(&g.ucache_invert, g.cur_u->invert, r->shader_invert);
    gpu_uniform2f_cached(&g.ucache_scroll_u, &g.ucache_scroll_v,
                         g.cur_u->uv_scroll, r->shader_scroll_u, r->shader_scroll_v);
    gpu_uniform3f_cached(g.ucache_light_dir, g.cur_u->light_dir, r->light_dir);
    gpu_uniform3f_cached(g.ucache_light_color, g.cur_u->light_color, r->light_color);
    gpu_uniform3f_cached(g.ucache_ambient, g.cur_u->ambient, r->ambient);
    for (int pi = 0; pi < model->prim_count; pi++) {
        const R3DPrimitive *prim = &model->prims[pi];
        if (!prim->gl_vao) continue;
        int skinned = prim->skin_index >= 0 && prim->skin_index < model->skin_count &&
                      prim->joints && prim->weights &&
                      model->skins[prim->skin_index].joint_count > 0;
        if (skinned) upload_skin_texture(r, &model->skins[prim->skin_index]);
        if (prim->gl_texture) {
            gpu_bind_texture(GL_TEXTURE0, prim->gl_texture);
            gpu_uniform1i_cached(&g.ucache_has_texture, g.cur_u->has_texture, 1);
        } else {
            gpu_bind_texture(GL_TEXTURE0, 0);
            gpu_uniform1i_cached(&g.ucache_has_texture, g.cur_u->has_texture, 0);
        }
        gpu_uniform1i_cached(&g.ucache_skinned, g.cur_u->skinned, skinned ? 1 : 0);
        gpu_uniform4f_cached(g.ucache_color, g.cur_u->color,
                             prim->color[0] * tint[0], prim->color[1] * tint[1],
                             prim->color[2] * tint[2], prim->color[3] * tint[3]);
        gpu_uniform1i_cached(&g.ucache_unlit, g.cur_u->unlit, prim->unlit);
        gpu_uniform1i_cached(&g.ucache_triplanar, g.cur_u->triplanar, prim->triplanar);
        gpu_set_cull(prim->double_sided ? 0 : 1);
        g.BindVertexArray(prim->gl_vao);
        g.DrawElements(GL_TRIANGLES, (GLsizei)prim->index_count, GL_UNSIGNED_INT, (const void *)0);
    }
}

static void bind_instance_attributes(int float_offset) {
    GLsizei stride = 20 * (GLsizei)sizeof(float);
    for (int a = 0; a < 4; a++) {
        g.VertexAttribPointer((GLuint)(5 + a), 4, GL_FLOAT, GL_FALSE, stride,
            (const void *)(uintptr_t)((size_t)(float_offset + a * 4) * sizeof(float)));
    }
    g.VertexAttribPointer(9, 4, GL_FLOAT, GL_FALSE, stride,
        (const void *)(uintptr_t)((size_t)(float_offset + 16) * sizeof(float)));
}

void r3d_gpu_draw_model_instanced(Renderer3D *r, const R3DModel *model,
                                  unsigned int instance_vbo, int instance_offset,
                                  int count, unsigned int gl_texture_override,
                                  int force_triplanar, const float offset[3]) {
    if (!r || !model || !g.ready || !r->gpu_active ||
        !instance_vbo || count <= 0)
        return;
    R3DShader *custom = NULL;
    if (r->custom_shader_id > 0 && r->custom_shader_id <= r->shader_count &&
        r->shaders[r->custom_shader_id - 1].gpu_program)
        custom = &r->shaders[r->custom_shader_id - 1];
    if (custom) { g.cur_u = &custom->loc; g.cur_program = custom->gpu_program; }
    else { g.cur_u = &g.u; g.cur_program = g.program; }
    gpu_use_program(g.cur_program);
    if (custom && custom->frame_serial != g.frame_serial) {
        set_standard_frame_uniforms(r, custom);
        apply_custom_uniforms(custom);
        custom->frame_serial = g.frame_serial;
    }
    gpu_uniform1i_cached(&g.ucache_instanced, g.cur_u->instanced, 1);
    gpu_uniform1i_cached(&g.ucache_shader_mode, g.cur_u->shader_mode, (int)r->shader_mode);
    gpu_uniform1f_cached(&g.ucache_invert, g.cur_u->invert, r->shader_invert);
    gpu_uniform2f_cached(&g.ucache_scroll_u, &g.ucache_scroll_v,
                         g.cur_u->uv_scroll, r->shader_scroll_u, r->shader_scroll_v);
    gpu_uniform3f_cached(g.ucache_light_dir, g.cur_u->light_dir, r->light_dir);
    gpu_uniform3f_cached(g.ucache_light_color, g.cur_u->light_color, r->light_color);
    gpu_uniform3f_cached(g.ucache_ambient, g.cur_u->ambient, r->ambient);
    g.Uniform3f(g.cur_u->offset,
                offset ? offset[0] : 0.0f,
                offset ? offset[1] : 0.0f,
                offset ? offset[2] : 0.0f);
    g.BindBuffer(GL_ARRAY_BUFFER, instance_vbo);
    for (int pi = 0; pi < model->prim_count; pi++) {
        const R3DPrimitive *prim = &model->prims[pi];
        if (!prim->gl_vao) continue;
        int skinned = prim->skin_index >= 0 && prim->skin_index < model->skin_count &&
                      prim->joints && prim->weights &&
                      model->skins[prim->skin_index].joint_count > 0;
        if (skinned) upload_skin_texture(r, &model->skins[prim->skin_index]);
        unsigned int bound_tex = gl_texture_override ? gl_texture_override : prim->gl_texture;
        gpu_bind_texture(GL_TEXTURE0, bound_tex);
        gpu_uniform1i_cached(&g.ucache_has_texture, g.cur_u->has_texture,
                             bound_tex ? 1 : 0);
        gpu_uniform1i_cached(&g.ucache_skinned, g.cur_u->skinned, skinned ? 1 : 0);
        gpu_uniform4f_cached(g.ucache_color, g.cur_u->color,
                             prim->color[0], prim->color[1],
                             prim->color[2], prim->color[3]);
        gpu_uniform1i_cached(&g.ucache_unlit, g.cur_u->unlit, prim->unlit);
        gpu_uniform1i_cached(&g.ucache_triplanar, g.cur_u->triplanar,
                             force_triplanar ? 1 : prim->triplanar);
        gpu_set_cull(prim->double_sided ? 0 : 1);
        g.BindVertexArray(prim->gl_vao);
        bind_instance_attributes(instance_offset);
        g.DrawElementsInstanced(GL_TRIANGLES, (GLsizei)prim->index_count,
                                GL_UNSIGNED_INT, (const void *)0, (GLsizei)count);
    }
}

static bool ensure_shadow_map(Renderer3D *r, int size) {
    if (!g.ready || size <= 0 || size > 4096) return false;
    if (g.shadow_fbo && g.shadow_size == size) return true;
    GpuSaved saved;
    gpu_save(&saved);
    if (g.shadow_fbo) { g.DeleteFramebuffers(1, &g.shadow_fbo); g.shadow_fbo = 0; }
    if (g.shadow_tex) { g.DeleteTextures(1, &g.shadow_tex); g.shadow_tex = 0; }
    g.shadow_size = 0;
    GLuint tex = 0, fbo = 0;
    g.GenTextures(1, &tex);
    g.ActiveTexture(GL_TEXTURE0);
    g.BindTexture(GL_TEXTURE_2D, tex);
    g.TexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, size, size, 0,
                 GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, NULL);
    g.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    g.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    g.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    g.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    g.GenFramebuffers(1, &fbo);
    g.BindFramebuffer(GL_FRAMEBUFFER, fbo);
    g.FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, tex, 0);
    GLenum none = GL_NONE;
    g.DrawBuffers(1, &none);
    bool ok = g.CheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    if (!ok) {
        fprintf(stderr, "[RENDERER3D] Shadow FBO incomplete\n");
        g.DeleteFramebuffers(1, &fbo);
        g.DeleteTextures(1, &tex);
        fbo = 0; tex = 0;
    } else {
        g.shadow_fbo = fbo;
        g.shadow_tex = tex;
        g.shadow_size = size;
    }
    gpu_restore(&saved);
    (void)r;
    return ok;
}

bool r3d_gpu_shadow_begin(Renderer3D *r, const Mat4 *light_vp, int size) {
    if (!r || !g.ready || !r->gpu_active || !light_vp) return false;
    if (!ensure_shadow_map(r, size)) return false;
    g.shadow_vp = *light_vp;
    g.BindFramebuffer(GL_FRAMEBUFFER, g.shadow_fbo);
    g.Viewport(0, 0, size, size);
    g.Disable(GL_SCISSOR_TEST);
    g.Disable(GL_BLEND);
    gpu_set_cull(0);
    g.Enable(GL_DEPTH_TEST);
    g.DepthFunc(GL_LESS);
    g.DepthMask(GL_TRUE);
    g.Clear(GL_DEPTH_BUFFER_BIT);
    gpu_use_program(g.shadow_program);
    g.UniformMatrix4fv(g.sh_light_vp, 1, GL_FALSE, light_vp->m);
    return true;
}

void r3d_gpu_shadow_draw_model(Renderer3D *r, const R3DModel *model,
                               unsigned int instance_vbo, int instance_offset,
                               int count, const float offset[3]) {
    if (!r || !model || !g.ready || !g.shadow_program || count <= 0 || !instance_vbo)
        return;
    g.Uniform3f(g.sh_offset,
                offset ? offset[0] : 0.0f,
                offset ? offset[1] : 0.0f,
                offset ? offset[2] : 0.0f);
    g.BindBuffer(GL_ARRAY_BUFFER, instance_vbo);
    for (int pi = 0; pi < model->prim_count; pi++) {
        const R3DPrimitive *prim = &model->prims[pi];
        if (!prim->gl_vao) continue;
        g.BindVertexArray(prim->gl_vao);
        bind_instance_attributes(instance_offset);
        g.DrawElementsInstanced(GL_TRIANGLES, (GLsizei)prim->index_count,
                                GL_UNSIGNED_INT, (const void *)0, (GLsizei)count);
    }
}

void r3d_gpu_shadow_end(Renderer3D *r) {
    if (!r || !g.ready) return;
    R3DFboEntry *fbo = active_fbo(r);
    if (!fbo) return;
    g.BindFramebuffer(GL_FRAMEBUFFER, fbo->fbo);
    g.Viewport(0, 0, fbo->width, fbo->height);
    g.Disable(GL_SCISSOR_TEST);
    gpu_set_cull(0);
    g.Enable(GL_DEPTH_TEST);
    g.DepthFunc(GL_LEQUAL);
    g.DepthMask(GL_TRUE);
    g.Enable(GL_BLEND);
    g.BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    g.cur_u = &g.u;
    g.cur_program = g.program;
    gpu_use_program(g.program);
    Mat4 vp = mat4_mul(r->proj, r->view);
    g.UniformMatrix4fv(g.cur_u->viewproj, 1, GL_FALSE, vp.m);
    g.UniformMatrix4fv(g.cur_u->light_vp, 1, GL_FALSE, g.shadow_vp.m);
    g.UniformMatrix4fv(g.cur_u->model, 1, GL_FALSE, g.shadow_vp.m); /* overwritten for instanced */
    g.Uniform1i(g.cur_u->instanced, 1);
    g.Uniform1i(g.cur_u->shadows_enabled, 1);
    g.Uniform1f(g.cur_u->shadow_texel, 1.0f / (float)g.shadow_size);
    g.Uniform1i(g.cur_u->texture, 0);
    g.Uniform1i(g.cur_u->joints, 1);
    g.Uniform1i(g.cur_u->shadow_map, 2);
    gpu_bind_texture(GL_TEXTURE2, g.shadow_tex);
    g.Uniform3f(g.cur_u->light_dir, r->light_dir[0], r->light_dir[1], r->light_dir[2]);
    g.Uniform3f(g.cur_u->light_color, r->light_color[0], r->light_color[1], r->light_color[2]);
    g.Uniform3f(g.cur_u->ambient, r->ambient[0], r->ambient[1], r->ambient[2]);
    set_fog_uniforms(r);
}

static int r3d_occlusion_candidate_cmp(const void *pa, const void *pb) {
    const R3DOcclusionCandidate *a = (const R3DOcclusionCandidate *)pa;
    const R3DOcclusionCandidate *b = (const R3DOcclusionCandidate *)pb;
    if (a->last_query_frame != b->last_query_frame)
        return a->last_query_frame < b->last_query_frame ? -1 : 1;
    if (a->importance != b->importance)
        return a->importance > b->importance ? -1 : 1;
    if (a->cache_index != b->cache_index)
        return a->cache_index < b->cache_index ? -1 : 1;
    if (a->chunk_index != b->chunk_index)
        return a->chunk_index < b->chunk_index ? -1 : 1;
    return 0;
}

static int r3d_gpu_issue_occlusion_pass(Renderer3D *r, int total,
                                        int want_occluded, int limit,
                                        int issued) {
    for (int i = 0; i < total && issued < limit; i++) {
        R3DOcclusionCandidate *candidate = &r->occlusion_candidates[i];
        if (candidate->cache_index < 0 ||
            candidate->cache_index >= r->batch_cache_count)
            continue;
        R3DBatchCache *cache = &r->batch_caches[candidate->cache_index];
        if (!cache->active || candidate->chunk_index < 0 ||
            candidate->chunk_index >= cache->chunk_count)
            continue;
        R3DBatchChunk *chunk = &cache->chunks[candidate->chunk_index];
        if (chunk->query_pending) continue;
        if ((want_occluded != 0) != (chunk->occluded != 0)) continue;
        if (!chunk->gl_query) {
            GLuint query = 0;
            g.GenQueries(1, &query);
            if (!query) continue;
            chunk->gl_query = query;
        }
        Mat4 box = mat4_mul(
            mat4_translation(chunk->center[0], chunk->center[1],
                             chunk->center[2]),
            mat4_scale(chunk->half[0], chunk->half[1], chunk->half[2]));
        g.BufferData(GL_ARRAY_BUFFER, 16 * sizeof(float), box.m,
                     GL_DYNAMIC_DRAW);
        g.BeginQuery(GL_ANY_SAMPLES_PASSED_CONSERVATIVE, chunk->gl_query);
        g.DrawElementsInstanced(GL_TRIANGLES, 36, GL_UNSIGNED_INT,
                                (const void *)0, 1);
        g.EndQuery(GL_ANY_SAMPLES_PASSED_CONSERVATIVE);
        chunk->query_pending = true;
        chunk->query_frame = (int)g.frame_serial;
        issued++;
    }
    return issued;
}

void r3d_gpu_issue_occlusion_queries(Renderer3D *r) {
    if (!r || !g.ready || !r->gpu_active || !r->occlusion_frame_active ||
        !r->gpu_occlusion_supported)
        return;
    if (!g.query_vao || !g.query_instance_vbo || !g.shadow_program ||
        !g.GenQueries || !g.BeginQuery || !g.EndQuery)
        return;
    int cap = r->occlusion_query_cap;
    if (cap <= 0) return;
    int issued = r->occlusion_queries_issued;
    if (issued >= cap) return;
    int total = r->occlusion_candidate_count;
    if (total <= 0) return;
    gpu_use_program(g.shadow_program);
    g.Uniform3f(g.sh_offset, 0.0f, 0.0f, 0.0f);
    Mat4 vp = mat4_mul(r->proj, r->view);
    g.UniformMatrix4fv(g.sh_light_vp, 1, GL_FALSE, vp.m);
    g.Enable(GL_DEPTH_TEST);
    g.DepthFunc(GL_LEQUAL);
    g.DepthMask(GL_FALSE);
    g.ColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    gpu_set_cull(0);
    g.BindVertexArray(g.query_vao);
    g.BindBuffer(GL_ARRAY_BUFFER, g.query_instance_vbo);
    qsort(r->occlusion_candidates, (size_t)total,
          sizeof(R3DOcclusionCandidate), r3d_occlusion_candidate_cmp);
    /* Fair scheduling: oldest query first, then larger projected chunks.
     * Keep a quarter of the budget for visible candidates when both classes
     * are present so newly exposed/occluded geometry is not starved. */
    int visible_reserve = cap >= 8 ? cap / 4 : 0;
    int occluded_limit = cap - visible_reserve;
    issued = r3d_gpu_issue_occlusion_pass(r, total, 1, occluded_limit,
                                          issued);
    issued = r3d_gpu_issue_occlusion_pass(r, total, 0, cap, issued);
    if (issued < cap)
        issued = r3d_gpu_issue_occlusion_pass(r, total, 1, cap, issued);
    // Never leave an occluded chunk hidden forever when the query budget is
    // exhausted: fall back to visible until it gets a query slot.
    for (int i = 0; i < total; i++) {
        R3DOcclusionCandidate *candidate = &r->occlusion_candidates[i];
        if (candidate->cache_index < 0 ||
            candidate->cache_index >= r->batch_cache_count)
            continue;
        R3DBatchCache *cache = &r->batch_caches[candidate->cache_index];
        if (!cache->active || candidate->chunk_index < 0 ||
            candidate->chunk_index >= cache->chunk_count)
            continue;
        R3DBatchChunk *chunk = &cache->chunks[candidate->chunk_index];
        if (chunk->occluded && !chunk->query_pending)
            chunk->occluded = false;
    }
    g.ColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    g.DepthMask(GL_TRUE);
    gpu_cache_invalidate();
    r->occlusion_queries_issued = issued;
}

void r3d_gpu_end(Renderer3D *r) {
    if (!r || !g.ready || !r->gpu_active) return;
    R3DFboEntry *fbo = active_fbo(r);
    if (!fbo) {
        gpu_restore(&g_saved);
        r->gpu_active = false;
        return;
    }
    g.BindFramebuffer(GL_READ_FRAMEBUFFER, fbo->fbo);
    g.BindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)g_saved.fbo);
    g.Disable(GL_DEPTH_TEST);
    g.Disable(GL_BLEND);
    g.Disable(GL_SCISSOR_TEST);
    g.Disable(GL_CULL_FACE);
    int dx0 = g_saved.viewport[0] + r->view_x;
    int dy0 = g_saved.viewport[1] + (r->full_height - r->view_y - r->height);
    g.BlitFramebuffer(0, 0, fbo->width, fbo->height,
                      dx0, dy0, dx0 + r->width, dy0 + r->height,
                      GL_COLOR_BUFFER_BIT, GL_NEAREST);
    gpu_restore(&g_saved);
    r->gpu_active = false;
}

#else /* BFE_HAVE_SDL3 */

bool r3d_gpu_init(Renderer3D *r) { (void)r; return false; }
void r3d_gpu_shutdown(Renderer3D *r) { (void)r; }
bool r3d_gpu_upload_instances(Renderer3D *r, unsigned int *vbo, int *capacity,
                              const float *data, int float_count) {
    (void)r; (void)vbo; (void)capacity; (void)data; (void)float_count;
    return false;
}
void r3d_gpu_delete_buffer(unsigned int buffer) { (void)buffer; }
void r3d_gpu_delete_query(unsigned int query) { (void)query; }
bool r3d_gpu_compile_shader(R3DShader *shader) { (void)shader; return false; }
void r3d_gpu_free_shader(R3DShader *shader) { (void)shader; }
bool r3d_gpu_reload_shader(R3DShader *shader) { (void)shader; return false; }
unsigned int r3d_gpu_create_texture(const uint8_t *pixels, int w, int h) {
    (void)pixels; (void)w; (void)h; return 0;
}
void r3d_gpu_delete_texture(unsigned int texture) { (void)texture; }
bool r3d_gpu_upload_primitive(Renderer3D *r, R3DPrimitive *p) {
    (void)r; (void)p; return false;
}
void r3d_gpu_free_primitive(Renderer3D *r, R3DPrimitive *p) { (void)r; (void)p; }
void r3d_gpu_begin(Renderer3D *r) { (void)r; }
void r3d_gpu_draw_model(Renderer3D *r, const R3DModel *model, const Mat4 *model_m,
                        const float tint[4]) {
    (void)r; (void)model; (void)model_m; (void)tint;
}
void r3d_gpu_draw_model_instanced(Renderer3D *r, const R3DModel *model,
                                  unsigned int instance_vbo, int instance_offset,
                                  int count, unsigned int gl_texture_override,
                                  int force_triplanar, const float offset[3]) {
    (void)r; (void)model; (void)instance_vbo; (void)instance_offset; (void)count;
    (void)gl_texture_override; (void)force_triplanar; (void)offset;
}
bool r3d_gpu_shadow_begin(Renderer3D *r, const Mat4 *light_vp, int size) {
    (void)r; (void)light_vp; (void)size; return false;
}
void r3d_gpu_shadow_draw_model(Renderer3D *r, const R3DModel *model,
                               unsigned int instance_vbo, int instance_offset,
                               int count, const float offset[3]) {
    (void)r; (void)model; (void)instance_vbo; (void)instance_offset; (void)count;
    (void)offset;
}
void r3d_gpu_shadow_end(Renderer3D *r) { (void)r; }
void r3d_gpu_issue_occlusion_queries(Renderer3D *r) { (void)r; }
void r3d_gpu_end(Renderer3D *r) { (void)r; }

#endif
