#define _POSIX_C_SOURCE 200809L
#include "renderer_3d.h"
#include "renderer_2d.h"
#include "renderer_3d_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "platform_compat.h"
#include <ctype.h>
#include <limits.h>
#include <math.h>
#ifdef BFE_HAVE_SDL3
#include "stb_image.h"
#endif

static float model_bounds_cull_radius(const float b[6]) {
    float max_d2 = 0.0f;
    for (int ix = 0; ix < 2; ix++)
        for (int iy = 0; iy < 2; iy++)
            for (int iz = 0; iz < 2; iz++) {
                float x = b[ix ? 3 : 0];
                float y = b[iy ? 4 : 1];
                float z = b[iz ? 5 : 2];
                float d2 = x*x + y*y + z*z;
                if (d2 > max_d2) max_d2 = d2;
            }
    return sqrtf(max_d2);
}

/* ============================================================================
 * Minimal JSON DOM parser (only for glTF JSON chunks)
 * ========================================================================== */

typedef enum { JS_NULL, JS_BOOL, JS_NUM, JS_STR, JS_ARR, JS_OBJ } JsType;

typedef struct JsVal JsVal;
struct JsVal {
    JsType type;
    bool boolean;
    double number;
    char *str;
    JsVal **items;
    char **keys;
    int count;
};

typedef struct {
    const char *s;
    size_t len;
    size_t pos;
    bool error;
} JsParser;

static void js_skip_ws(JsParser *p) {
    while (p->pos < p->len) {
        char c = p->s[p->pos];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') p->pos++;
        else break;
    }
}

static JsVal *js_new(JsType type) {
    JsVal *v = calloc(1, sizeof(*v));
    if (v) v->type = type;
    return v;
}

static void js_free(JsVal *v) {
    if (!v) return;
    free(v->str);
    if (v->items) {
        for (int i = 0; i < v->count; i++) js_free(v->items[i]);
        free(v->items);
    }
    if (v->keys) {
        for (int i = 0; i < v->count; i++) free(v->keys[i]);
        free(v->keys);
    }
    free(v);
}

static JsVal *js_parse_value(JsParser *p);

static char *js_parse_string_raw(JsParser *p) {
    if (p->pos >= p->len || p->s[p->pos] != '"') { p->error = true; return NULL; }
    p->pos++;
    size_t cap = 32, n = 0;
    char *out = malloc(cap);
    if (!out) { p->error = true; return NULL; }
    while (p->pos < p->len) {
        unsigned char c = (unsigned char)p->s[p->pos++];
        if (c == '"') { out[n] = '\0'; return out; }
        if (c == '\\') {
            if (p->pos >= p->len) break;
            char e = p->s[p->pos++];
            if (e == 'n') c = '\n';
            else if (e == 'r') c = '\r';
            else if (e == 't') c = '\t';
            else if (e == 'b') c = '\b';
            else if (e == 'f') c = '\f';
            else if (e == 'u') {
                unsigned cp = 0;
                for (int i = 0; i < 4 && p->pos < p->len; i++) {
                    char h = p->s[p->pos++];
                    cp <<= 4;
                    if (h >= '0' && h <= '9') cp |= (unsigned)(h - '0');
                    else if (h >= 'a' && h <= 'f') cp |= (unsigned)(h - 'a' + 10);
                    else if (h >= 'A' && h <= 'F') cp |= (unsigned)(h - 'A' + 10);
                    else { p->error = true; free(out); return NULL; }
                }
                c = cp < 0x80 ? (unsigned char)cp : '?';
            } else c = (unsigned char)e;
        }
        if (n + 2 > cap) {
            cap *= 2;
            char *next = realloc(out, cap);
            if (!next) { free(out); p->error = true; return NULL; }
            out = next;
        }
        out[n++] = (char)c;
    }
    free(out);
    p->error = true;
    return NULL;
}

static JsVal *js_parse_array(JsParser *p) {
    JsVal *arr = js_new(JS_ARR);
    if (!arr) { p->error = true; return NULL; }
    p->pos++;
    js_skip_ws(p);
    if (p->pos < p->len && p->s[p->pos] == ']') { p->pos++; return arr; }
    while (p->pos < p->len) {
        JsVal *item = js_parse_value(p);
        if (!item) { js_free(arr); return NULL; }
        JsVal **next = realloc(arr->items, (size_t)(arr->count + 1) * sizeof(*next));
        if (!next) { js_free(item); js_free(arr); p->error = true; return NULL; }
        arr->items = next;
        arr->items[arr->count++] = item;
        js_skip_ws(p);
        if (p->pos < p->len && p->s[p->pos] == ',') { p->pos++; js_skip_ws(p); continue; }
        if (p->pos < p->len && p->s[p->pos] == ']') { p->pos++; return arr; }
        break;
    }
    p->error = true;
    js_free(arr);
    return NULL;
}

static JsVal *js_parse_object(JsParser *p) {
    JsVal *obj = js_new(JS_OBJ);
    if (!obj) { p->error = true; return NULL; }
    p->pos++;
    js_skip_ws(p);
    if (p->pos < p->len && p->s[p->pos] == '}') { p->pos++; return obj; }
    while (p->pos < p->len) {
        js_skip_ws(p);
        char *key = js_parse_string_raw(p);
        if (!key) break;
        js_skip_ws(p);
        if (p->pos >= p->len || p->s[p->pos] != ':') { free(key); break; }
        p->pos++;
        JsVal *val = js_parse_value(p);
        if (!val) { free(key); break; }
        JsVal **next_items = realloc(obj->items, (size_t)(obj->count + 1) * sizeof(*next_items));
        char **next_keys = realloc(obj->keys, (size_t)(obj->count + 1) * sizeof(*next_keys));
        if (!next_items || !next_keys) {
            free(key); js_free(val);
            if (next_items) obj->items = next_items;
            if (next_keys) obj->keys = next_keys;
            break;
        }
        obj->items = next_items;
        obj->keys = next_keys;
        obj->keys[obj->count] = key;
        obj->items[obj->count] = val;
        obj->count++;
        js_skip_ws(p);
        if (p->pos < p->len && p->s[p->pos] == ',') { p->pos++; continue; }
        if (p->pos < p->len && p->s[p->pos] == '}') { p->pos++; return obj; }
        break;
    }
    p->error = true;
    js_free(obj);
    return NULL;
}

static JsVal *js_parse_value(JsParser *p) {
    js_skip_ws(p);
    if (p->pos >= p->len) { p->error = true; return NULL; }
    char c = p->s[p->pos];
    if (c == '{') return js_parse_object(p);
    if (c == '[') return js_parse_array(p);
    if (c == '"') {
        char *str = js_parse_string_raw(p);
        if (!str) return NULL;
        JsVal *v = js_new(JS_STR);
        if (!v) { free(str); p->error = true; return NULL; }
        v->str = str;
        return v;
    }
    if (c == 't' && p->pos + 4 <= p->len && strncmp(p->s + p->pos, "true", 4) == 0) {
        p->pos += 4; JsVal *v = js_new(JS_BOOL); if (v) v->boolean = true; return v;
    }
    if (c == 'f' && p->pos + 5 <= p->len && strncmp(p->s + p->pos, "false", 5) == 0) {
        p->pos += 5; JsVal *v = js_new(JS_BOOL); if (v) v->boolean = false; return v;
    }
    if (c == 'n' && p->pos + 4 <= p->len && strncmp(p->s + p->pos, "null", 4) == 0) {
        p->pos += 4; return js_new(JS_NULL);
    }
    if (c == '-' || isdigit((unsigned char)c)) {
        char *end = NULL;
        double n = strtod(p->s + p->pos, &end);
        if (!end || end == p->s + p->pos) { p->error = true; return NULL; }
        p->pos = (size_t)(end - p->s);
        JsVal *v = js_new(JS_NUM);
        if (v) v->number = n;
        return v;
    }
    p->error = true;
    return NULL;
}

static const JsVal *js_get(const JsVal *obj, const char *key) {
    if (!obj || obj->type != JS_OBJ) return NULL;
    for (int i = 0; i < obj->count; i++)
        if (obj->keys[i] && strcmp(obj->keys[i], key) == 0) return obj->items[i];
    return NULL;
}

static const JsVal *js_at(const JsVal *arr, int index) {
    if (!arr || arr->type != JS_ARR || index < 0 || index >= arr->count) return NULL;
    return arr->items[index];
}

static double js_num(const JsVal *v, double fallback) {
    return (v && v->type == JS_NUM) ? v->number : fallback;
}

static int js_size(const JsVal *arr) {
    return (arr && arr->type == JS_ARR) ? arr->count : 0;
}

/* ============================================================================
 * Primitive mesh builders
 * ========================================================================== */

static bool prim_alloc(R3DPrimitive *p, uint32_t vc, uint32_t ic) {
    memset(p, 0, sizeof(*p));
    p->positions = calloc((size_t)vc * 3, sizeof(float));
    p->normals = calloc((size_t)vc * 3, sizeof(float));
    p->uvs = calloc((size_t)vc * 2, sizeof(float));
    p->indices = malloc((size_t)ic * sizeof(uint32_t));
    if (!p->positions || !p->normals || !p->uvs || !p->indices) return false;
    p->vertex_count = vc;
    p->index_count = ic;
    p->color[0] = p->color[1] = p->color[2] = p->color[3] = 1.0f;
    p->texture = RENDERER2D_TEXTURE_INVALID;
    p->inverted_texture = RENDERER2D_TEXTURE_INVALID;
    p->skin_index = -1;
    p->double_sided = 1;
    return true;
}

static void prim_free(R3DPrimitive *p) {
    if (!p) return;
    free(p->positions); free(p->normals); free(p->uvs); free(p->indices);
    free(p->joints); free(p->weights);
    memset(p, 0, sizeof(*p));
}

static void model_free(Renderer3D *r, R3DModel *m) {
    if (!m) return;
    for (int i = 0; i < m->prim_count; i++) {
        if (r && r->gpu_available) r3d_gpu_free_primitive(r, &m->prims[i]);
        if (r && r->target && m->prims[i].texture != RENDERER2D_TEXTURE_INVALID)
            renderer_2d_free_texture(r->target, m->prims[i].texture);
        if (r && r->target && m->prims[i].inverted_texture != RENDERER2D_TEXTURE_INVALID)
            renderer_2d_free_texture(r->target, m->prims[i].inverted_texture);
        prim_free(&m->prims[i]);
    }
    free(m->prims);
    for (int i = 0; i < m->skin_count; i++) {
        free(m->skins[i].joint_nodes);
        free(m->skins[i].inverse_bind);
        free(m->skins[i].pose);
    }
    free(m->skins);
    for (int i = 0; i < m->animation_count; i++) {
        free(m->animations[i].name);
        for (int c = 0; c < m->animations[i].channel_count; c++) {
            free(m->animations[i].channels[c].times);
            free(m->animations[i].channels[c].values);
        }
        free(m->animations[i].channels);
    }
    free(m->animations);
    free(m->nodes);
    free(m->node_world);
    memset(m, 0, sizeof(*m));
}

/* ============================================================================
 * GLB / glTF static mesh loader
 * ========================================================================== */

typedef struct {
    const JsVal *root;
    const uint8_t *bin;
    size_t bin_size;
    Renderer3D *r3d;
} GltfLoad;

static const uint8_t *gltf_buffer_view_data(const GltfLoad *g, int bv_index, size_t *out_len) {
    const JsVal *bvs = js_get(g->root, "bufferViews");
    const JsVal *bv = js_at(bvs, bv_index);
    if (!bv) return NULL;
    int buffer = (int)js_num(js_get(bv, "buffer"), 0);
    if (buffer != 0) return NULL;
    size_t offset = (size_t)js_num(js_get(bv, "byteOffset"), 0);
    size_t length = (size_t)js_num(js_get(bv, "byteLength"), 0);
    if (offset > g->bin_size || length > g->bin_size - offset) return NULL;
    if (out_len) *out_len = length;
    return g->bin + offset;
}

typedef struct {
    int component_type;
    int components;
    size_t count;
    size_t stride;
    const uint8_t *data;
} GltfAccessor;

static bool gltf_accessor_info(const GltfLoad *g, int accessor_index, GltfAccessor *out) {
    const JsVal *accessors = js_get(g->root, "accessors");
    const JsVal *acc = js_at(accessors, accessor_index);
    if (!acc) return false;
    const JsVal *bv_name = js_get(acc, "bufferView");
    if (!bv_name) return false;
    int bv_index = (int)js_num(bv_name, -1);
    size_t bv_len = 0;
    const uint8_t *bv_data = gltf_buffer_view_data(g, bv_index, &bv_len);
    if (!bv_data) return false;
    const JsVal *bvs = js_get(g->root, "bufferViews");
    const JsVal *bv = js_at(bvs, bv_index);
    size_t stride = (size_t)js_num(js_get(bv, "byteStride"), 0);
    const JsVal *type_v = js_get(acc, "type");
    const char *type = (type_v && type_v->type == JS_STR) ? type_v->str : "";
    int comps = 0;
    if (strcmp(type, "SCALAR") == 0) comps = 1;
    else if (strcmp(type, "VEC2") == 0) comps = 2;
    else if (strcmp(type, "VEC3") == 0) comps = 3;
    else if (strcmp(type, "VEC4") == 0) comps = 4;
    else if (strcmp(type, "MAT4") == 0) comps = 16;
    else return false;
    int ctype = (int)js_num(js_get(acc, "componentType"), 0);
    int csize = (ctype == 5120 || ctype == 5121) ? 1 :
                (ctype == 5122 || ctype == 5123) ? 2 :
                (ctype == 5125 || ctype == 5126) ? 4 : 0;
    if (!csize) return false;
    size_t count = (size_t)js_num(js_get(acc, "count"), 0);
    size_t offset = (size_t)js_num(js_get(acc, "byteOffset"), 0);
    if (stride == 0) stride = (size_t)csize * (size_t)comps;
    if (offset > bv_len || count == 0) return false;
    if (stride * (count - 1) + (size_t)csize * (size_t)comps > bv_len - offset)
        return false;
    out->component_type = ctype;
    out->components = comps;
    out->count = count;
    out->stride = stride;
    out->data = bv_data + offset;
    return true;
}

static double gltf_read_component(const uint8_t *p, int ctype, bool normalized) {
    switch (ctype) {
        case 5120: { int8_t v; memcpy(&v, p, 1); return normalized ? (v < 0 ? v / 128.0 : v / 127.0) : v; }
        case 5121: { uint8_t v = *p; return normalized ? v / 255.0 : v; }
        case 5122: { int16_t v; memcpy(&v, p, 2); return normalized ? (v < 0 ? v / 32768.0 : v / 32767.0) : v; }
        case 5123: { uint16_t v; memcpy(&v, p, 2); return normalized ? v / 65535.0 : v; }
        case 5125: { uint32_t v; memcpy(&v, p, 4); return (double)v; }
        case 5126: { float v; memcpy(&v, p, 4); return (double)v; }
        default: return 0.0;
    }
}

static bool gltf_read_floats(const GltfLoad *g, int accessor_index, float **out,
                             size_t *out_count, int want_comps) {
    GltfAccessor a;
    if (!gltf_accessor_info(g, accessor_index, &a)) return false;
    if (a.components < want_comps) return false;
    const JsVal *accessors = js_get(g->root, "accessors");
    const JsVal *acc = js_at(accessors, accessor_index);
    const JsVal *norm = js_get(acc, "normalized");
    bool normalized = norm && norm->type == JS_BOOL && norm->boolean;
    int csize = (a.component_type == 5120 || a.component_type == 5121) ? 1 :
                (a.component_type == 5122 || a.component_type == 5123) ? 2 : 4;
    int comps = a.components;
    float *data = malloc(a.count * (size_t)want_comps * sizeof(float));
    if (!data) return false;
    for (size_t i = 0; i < a.count; i++) {
        const uint8_t *base = a.data + i * a.stride;
        for (int c = 0; c < want_comps; c++) {
            data[i * (size_t)want_comps + (size_t)c] =
                (float)gltf_read_component(base + (size_t)c * (size_t)csize,
                                           a.component_type, normalized);
        }
    }
    (void)comps;
    *out = data;
    *out_count = a.count;
    return true;
}

static bool gltf_read_indices(const GltfLoad *g, int accessor_index, uint32_t **out,
                              size_t *out_count) {
    GltfAccessor a;
    if (!gltf_accessor_info(g, accessor_index, &a)) return false;
    if (a.components != 1) return false;
    int csize = (a.component_type == 5121) ? 1 :
                (a.component_type == 5123) ? 2 :
                (a.component_type == 5125) ? 4 : 0;
    if (!csize) return false;
    uint32_t *indices = malloc(a.count * sizeof(uint32_t));
    if (!indices) return false;
    for (size_t i = 0; i < a.count; i++) {
        const uint8_t *p = a.data + i * a.stride;
        if (csize == 1) indices[i] = *p;
        else if (csize == 2) { uint16_t v; memcpy(&v, p, 2); indices[i] = v; }
        else { uint32_t v; memcpy(&v, p, 4); indices[i] = v; }
    }
    *out = indices;
    *out_count = a.count;
    return true;
}

static void mat4_decompose(const Mat4 *m, R3DTransform *out) {
    out->t[0] = m->m[12]; out->t[1] = m->m[13]; out->t[2] = m->m[14];
    float sx = sqrtf(m->m[0]*m->m[0] + m->m[1]*m->m[1] + m->m[2]*m->m[2]);
    float sy = sqrtf(m->m[4]*m->m[4] + m->m[5]*m->m[5] + m->m[6]*m->m[6]);
    float sz = sqrtf(m->m[8]*m->m[8] + m->m[9]*m->m[9] + m->m[10]*m->m[10]);
    out->s[0] = sx > 1e-20f ? sx : 1.0f;
    out->s[1] = sy > 1e-20f ? sy : 1.0f;
    out->s[2] = sz > 1e-20f ? sz : 1.0f;
    float r00 = m->m[0]/out->s[0], r10 = m->m[1]/out->s[0], r20 = m->m[2]/out->s[0];
    float r01 = m->m[4]/out->s[1], r11 = m->m[5]/out->s[1], r21 = m->m[6]/out->s[1];
    float r02 = m->m[8]/out->s[2], r12 = m->m[9]/out->s[2], r22 = m->m[10]/out->s[2];
    float trace = r00 + r11 + r22;
    if (trace > 0.0f) {
        float s = sqrtf(trace + 1.0f) * 2.0f;
        out->r[3] = 0.25f * s;
        out->r[0] = (r21 - r12) / s;
        out->r[1] = (r02 - r20) / s;
        out->r[2] = (r10 - r01) / s;
    } else if (r00 > r11 && r00 > r22) {
        float s = sqrtf(1.0f + r00 - r11 - r22) * 2.0f;
        out->r[3] = (r21 - r12) / s;
        out->r[0] = 0.25f * s;
        out->r[1] = (r01 + r10) / s;
        out->r[2] = (r02 + r20) / s;
    } else if (r11 > r22) {
        float s = sqrtf(1.0f + r11 - r00 - r22) * 2.0f;
        out->r[3] = (r02 - r20) / s;
        out->r[0] = (r01 + r10) / s;
        out->r[1] = 0.25f * s;
        out->r[2] = (r12 + r21) / s;
    } else {
        float s = sqrtf(1.0f + r22 - r00 - r11) * 2.0f;
        out->r[3] = (r10 - r01) / s;
        out->r[0] = (r02 + r20) / s;
        out->r[1] = (r12 + r21) / s;
        out->r[2] = 0.25f * s;
    }
}

static void gltf_parse_node(const JsVal *node, R3DNode *out) {
    memset(out, 0, sizeof(*out));
    out->parent = -1;
    out->bind.t[0] = out->bind.t[1] = out->bind.t[2] = 0;
    out->bind.r[0] = out->bind.r[1] = out->bind.r[2] = 0;
    out->bind.r[3] = 1;
    out->bind.s[0] = out->bind.s[1] = out->bind.s[2] = 1;
    const JsVal *matrix = js_get(node, "matrix");
    if (matrix && matrix->type == JS_ARR && js_size(matrix) == 16) {
        Mat4 m;
        for (int i = 0; i < 16; i++) m.m[i] = (float)js_num(js_at(matrix, i), 0);
        mat4_decompose(&m, &out->bind);
    } else {
        const JsVal *t = js_get(node, "translation");
        const JsVal *r = js_get(node, "rotation");
        const JsVal *s = js_get(node, "scale");
        for (int i = 0; i < 3; i++) out->bind.t[i] = (float)js_num(js_at(t, i), 0);
        for (int i = 0; i < 3; i++) out->bind.s[i] = (float)js_num(js_at(s, i), 1);
        for (int i = 0; i < 4; i++) out->bind.r[i] = (float)js_num(js_at(r, i), i == 3 ? 1 : 0);
    }
    out->current = out->bind;
}

static Mat4 gltf_transform_matrix(const R3DTransform *t) {
    Mat4 T = mat4_translation(t->t[0], t->t[1], t->t[2]);
    Mat4 R = mat4_quat(t->r[0], t->r[1], t->r[2], t->r[3]);
    Mat4 S = mat4_scale(t->s[0], t->s[1], t->s[2]);
    return mat4_mul(T, mat4_mul(R, S));
}

static void model_grow_bounds(R3DModel *m, const float p[3], bool first) {
    if (first) {
        m->bounds[0] = m->bounds[3] = p[0];
        m->bounds[1] = m->bounds[4] = p[1];
        m->bounds[2] = m->bounds[5] = p[2];
    } else {
        if (p[0] < m->bounds[0]) m->bounds[0] = p[0];
        if (p[1] < m->bounds[1]) m->bounds[1] = p[1];
        if (p[2] < m->bounds[2]) m->bounds[2] = p[2];
        if (p[0] > m->bounds[3]) m->bounds[3] = p[0];
        if (p[1] > m->bounds[4]) m->bounds[4] = p[1];
        if (p[2] > m->bounds[5]) m->bounds[5] = p[2];
    }
}

static bool gltf_read_accessor_floats(const GltfLoad *g, int accessor_index,
                                      float **out, size_t *out_count, int *out_comps) {
    GltfAccessor a;
    if (!gltf_accessor_info(g, accessor_index, &a)) return false;
    if (!gltf_read_floats(g, accessor_index, out, out_count, a.components)) return false;
    if (out_comps) *out_comps = a.components;
    return true;
}

static bool gltf_add_mesh_prim(GltfLoad *g, R3DModel *model, const JsVal *prim,
                               const Mat4 *world, int skin_index, bool *bounds_init) {
    const JsVal *attrs = js_get(prim, "attributes");
    const JsVal *pos_acc_v = js_get(attrs, "POSITION");
    if (!pos_acc_v || pos_acc_v->type != JS_NUM) return true;
    const JsVal *mode = js_get(prim, "mode");
    if (mode && (int)js_num(mode, 4) != 4) return true;

    float *positions = NULL, *normals = NULL, *uvs = NULL;
    size_t vc = 0, nc = 0, uc = 0;
    if (!gltf_read_floats(g, (int)pos_acc_v->number, &positions, &vc, 3)) return false;
    const JsVal *norm_acc = js_get(attrs, "NORMAL");
    if (norm_acc && norm_acc->type == JS_NUM) {
        if (!gltf_read_floats(g, (int)norm_acc->number, &normals, &nc, 3)) {
            free(normals); normals = NULL; nc = 0;
        }
        if (nc != vc) { free(normals); normals = NULL; nc = 0; }
    }
    const JsVal *uv_acc = js_get(attrs, "TEXCOORD_0");
    if (uv_acc && uv_acc->type == JS_NUM) {
        if (!gltf_read_floats(g, (int)uv_acc->number, &uvs, &uc, 2)) {
            free(uvs); uvs = NULL; uc = 0;
        }
        if (uc != vc) { free(uvs); uvs = NULL; uc = 0; }
    }
    uint32_t *indices = NULL;
    size_t ic = 0;
    const JsVal *idx_acc = js_get(prim, "indices");
    if (idx_acc && idx_acc->type == JS_NUM) {
        if (!gltf_read_indices(g, (int)idx_acc->number, &indices, &ic)) {
            free(positions); free(normals); free(uvs); return false;
        }
    } else {
        ic = vc;
        indices = malloc(ic * sizeof(uint32_t));
        if (!indices) { free(positions); free(normals); free(uvs); return false; }
        for (size_t i = 0; i < ic; i++) indices[i] = (uint32_t)i;
    }
    ic -= ic % 3;
    if (ic == 0) { free(positions); free(normals); free(uvs); free(indices); return true; }
    for (size_t i = 0; i < ic; i++) {
        if (indices[i] >= vc) {
            free(positions); free(normals); free(uvs); free(indices);
            return false;
        }
    }

    uint16_t *joints = NULL;
    float *weights = NULL;
    if (skin_index >= 0) {
        const JsVal *j_acc = js_get(attrs, "JOINTS_0");
        const JsVal *w_acc = js_get(attrs, "WEIGHTS_0");
        if (j_acc && j_acc->type == JS_NUM && w_acc && w_acc->type == JS_NUM) {
            float *jf = NULL, *wf = NULL;
            size_t jc = 0, wc = 0;
            if (gltf_read_floats(g, (int)j_acc->number, &jf, &jc, 4) &&
                gltf_read_floats(g, (int)w_acc->number, &wf, &wc, 4) &&
                jc == vc && wc == vc) {
                joints = malloc(vc * 4 * sizeof(uint16_t));
                weights = malloc(vc * 4 * sizeof(float));
                if (joints && weights) {
                    for (size_t i = 0; i < vc * 4; i++) {
                        float j = jf[i];
                        joints[i] = (uint16_t)(j > 0 ? j + 0.5f : 0);
                        weights[i] = wf[i];
                    }
                } else {
                    free(joints); joints = NULL;
                    free(weights); weights = NULL;
                }
            }
            free(jf); free(wf);
        }
    }

    if (skin_index < 0) {
        for (size_t i = 0; i < vc; i++) {
            float p[3] = { positions[i*3], positions[i*3+1], positions[i*3+2] };
            float out[3];
            mat4_point(world, p, out);
            if (isfinite(out[0]) && isfinite(out[1]) && isfinite(out[2])) {
                memcpy(&positions[i*3], out, 3 * sizeof(float));
                model_grow_bounds(model, out, !*bounds_init);
                *bounds_init = true;
            }
            if (normals) {
                float n[3] = { normals[i*3], normals[i*3+1], normals[i*3+2] };
                float nout[3] = {0, 1, 0};
                if (mat4_normal3(world, n, nout)) memcpy(&normals[i*3], nout, 3 * sizeof(float));
                else { normals[i*3]=0; normals[i*3+1]=1; normals[i*3+2]=0; }
            }
        }
    } else {
        /* Skinned vertices stay in bind space; joint matrices transform them. */
        for (size_t i = 0; i < vc; i++) {
            float p[3] = { positions[i*3], positions[i*3+1], positions[i*3+2] };
            if (isfinite(p[0]) && isfinite(p[1]) && isfinite(p[2])) {
                model_grow_bounds(model, p, !*bounds_init);
                *bounds_init = true;
            }
        }
    }

    R3DPrimitive *next = realloc(model->prims, (size_t)(model->prim_count + 1) * sizeof(*next));
    if (!next) { free(positions); free(normals); free(uvs); free(indices); free(joints); free(weights); return false; }
    model->prims = next;
    R3DPrimitive *dst = &model->prims[model->prim_count++];
    memset(dst, 0, sizeof(*dst));
    dst->positions = positions;
    dst->normals = normals;
    dst->uvs = uvs;
    dst->joints = joints;
    dst->weights = weights;
    dst->vertex_count = (uint32_t)vc;
    dst->indices = indices;
    dst->index_count = (uint32_t)ic;
    dst->color[0] = dst->color[1] = dst->color[2] = dst->color[3] = 1.0f;
    dst->texture = RENDERER2D_TEXTURE_INVALID;
    dst->inverted_texture = RENDERER2D_TEXTURE_INVALID;
    dst->skin_index = skin_index;
    dst->unlit = 0;
    dst->double_sided = 0;
    dst->triplanar = (uvs == NULL) ? 1 : 0;

    const JsVal *mat_index_v = js_get(prim, "material");
    if (mat_index_v && mat_index_v->type == JS_NUM) {
        const JsVal *materials = js_get(g->root, "materials");
        const JsVal *mat = js_at(materials, (int)mat_index_v->number);
        const JsVal *unlit = js_get(js_get(mat, "extensions"), "KHR_materials_unlit");
        if (unlit && !g->r3d->ignore_glb_unlit) dst->unlit = 1;
        const JsVal *ds = js_get(mat, "doubleSided");
        if (ds && ds->type == JS_BOOL && ds->boolean) dst->double_sided = 1;
        const JsVal *pbr = js_get(mat, "pbrMetallicRoughness");
        const JsVal *base = js_get(pbr, "baseColorFactor");
        if (base && base->type == JS_ARR) {
            for (int i = 0; i < 4; i++) dst->color[i] = (float)js_num(js_at(base, i), 1);
        }
        const JsVal *tex_info = js_get(pbr, "baseColorTexture");
        const JsVal *tex_index_v = js_get(tex_info, "index");
        if (tex_index_v && tex_index_v->type == JS_NUM) {
            const JsVal *textures = js_get(g->root, "textures");
            const JsVal *tex = js_at(textures, (int)tex_index_v->number);
            const JsVal *source_v = js_get(tex, "source");
            if (source_v && source_v->type == JS_NUM) {
                const JsVal *images = js_get(g->root, "images");
                const JsVal *img = js_at(images, (int)source_v->number);
                const JsVal *img_bv = js_get(img, "bufferView");
                if (img_bv && img_bv->type == JS_NUM) {
                    size_t len = 0;
                    const uint8_t *bytes = gltf_buffer_view_data(g, (int)img_bv->number, &len);
#ifdef BFE_HAVE_SDL3
                    if (bytes && len > 0 && len <= (size_t)INT_MAX) {
                        int w = 0, h = 0, comp = 0;
                        unsigned char *pixels = stbi_load_from_memory(bytes, (int)len, &w, &h, &comp, 4);
                        if (pixels) {
                            int has_alpha = 0;
                            size_t pixel_count = (size_t)w * (size_t)h;
                            for (size_t pi = 0; pi < pixel_count; pi++) {
                                if (pixels[pi * 4 + 3] < 255) { has_alpha = 1; break; }
                            }
                            dst->texture_has_alpha = has_alpha;
                            if (g->r3d->gpu_available) {
                                /* GPU path samples the GL texture in the shader;
                                 * do not waste SDL 2D texture slots on CPU fallback
                                 * copies/inverted variants. */
                                dst->gl_texture = r3d_gpu_create_texture(pixels, w, h);
                            } else {
                                dst->texture = renderer_2d_create_texture_rgba(g->r3d->target, pixels, w, h);
                                uint8_t *inverted = malloc((size_t)w * (size_t)h * 4);
                                if (inverted) {
                                    for (size_t pi = 0; pi < (size_t)w * (size_t)h; pi++) {
                                        inverted[pi*4+0] = (uint8_t)(255 - pixels[pi*4+0]);
                                        inverted[pi*4+1] = (uint8_t)(255 - pixels[pi*4+1]);
                                        inverted[pi*4+2] = (uint8_t)(255 - pixels[pi*4+2]);
                                        inverted[pi*4+3] = pixels[pi*4+3];
                                    }
                                    dst->inverted_texture = renderer_2d_create_texture_rgba(g->r3d->target, inverted, w, h);
                                    free(inverted);
                                }
                            }
                            stbi_image_free(pixels);
                        }
                    }
#else
                    (void)bytes; (void)len;
#endif
                }
            }
        }
    }
    if (g->r3d->gpu_available && !r3d_gpu_upload_primitive(g->r3d, dst)) {
        fprintf(stderr, "[RENDERER3D] GPU upload failed for model primitive\n");
    }
    return true;
}

static bool gltf_parse_skins(GltfLoad *g, R3DModel *model) {
    const JsVal *skins = js_get(g->root, "skins");
    int count = js_size(skins);
    if (count <= 0) return true;
    model->skins = calloc((size_t)count, sizeof(R3DSkin));
    if (!model->skins) return false;
    model->skin_count = count;
    for (int i = 0; i < count; i++) {
        const JsVal *skin = js_at(skins, i);
        const JsVal *joints = js_get(skin, "joints");
        int jc = js_size(joints);
        R3DSkin *dst = &model->skins[i];
        dst->joint_count = jc;
        dst->joint_nodes = calloc((size_t)(jc > 0 ? jc : 1), sizeof(int));
        dst->inverse_bind = calloc((size_t)(jc > 0 ? jc : 1), sizeof(Mat4));
        dst->pose = calloc((size_t)(jc > 0 ? jc : 1), sizeof(Mat4));
        if (!dst->joint_nodes || !dst->inverse_bind || !dst->pose) return false;
        for (int j = 0; j < jc; j++) {
            const JsVal *jn = js_at(joints, j);
            dst->joint_nodes[j] = jn && jn->type == JS_NUM ? (int)jn->number : 0;
            mat4_identity(&dst->inverse_bind[j]);
            mat4_identity(&dst->pose[j]);
        }
        const JsVal *ibm_v = js_get(skin, "inverseBindMatrices");
        if (ibm_v && ibm_v->type == JS_NUM) {
            float *ibm = NULL;
            size_t icount = 0;
            int comps = 0;
            if (gltf_read_accessor_floats(g, (int)ibm_v->number, &ibm, &icount, &comps) &&
                comps == 16 && (int)icount >= jc) {
                for (int j = 0; j < jc; j++)
                    memcpy(dst->inverse_bind[j].m, &ibm[(size_t)j * 16], 16 * sizeof(float));
            }
            free(ibm);
        }
    }
    return true;
}

static int gltf_interp_code(const JsVal *sampler) {
    const JsVal *interp = js_get(sampler, "interpolation");
    if (interp && interp->type == JS_STR && strcmp(interp->str, "LINEAR") == 0) return 1;
    return 0; /* STEP and unsupported cubic fallback to step */
}

static bool gltf_parse_animations(GltfLoad *g, R3DModel *model) {
    const JsVal *anims = js_get(g->root, "animations");
    int count = js_size(anims);
    if (count <= 0) return true;
    model->animations = calloc((size_t)count, sizeof(R3DAnimation));
    if (!model->animations) return false;
    model->animation_count = count;
    for (int i = 0; i < count; i++) {
        const JsVal *anim = js_at(anims, i);
        R3DAnimation *dst = &model->animations[i];
        const JsVal *name = js_get(anim, "name");
        const char *nstr = (name && name->type == JS_STR) ? name->str : "animation";
        size_t nlen = strlen(nstr);
        dst->name = malloc(nlen + 1);
        if (dst->name) memcpy(dst->name, nstr, nlen + 1);
        const JsVal *channels = js_get(anim, "channels");
        const JsVal *samplers = js_get(anim, "samplers");
        int cc = js_size(channels);
        dst->channels = calloc((size_t)(cc > 0 ? cc : 1), sizeof(R3DAnimChannel));
        if (!dst->channels) return false;
        dst->channel_count = 0;
        for (int c = 0; c < cc; c++) {
            const JsVal *ch = js_at(channels, c);
            const JsVal *target = js_get(ch, "target");
            const JsVal *node_v = js_get(target, "node");
            const JsVal *path_v = js_get(target, "path");
            if (!node_v || node_v->type != JS_NUM || !path_v || path_v->type != JS_STR) continue;
            int path = -1;
            if (strcmp(path_v->str, "translation") == 0) path = 0;
            else if (strcmp(path_v->str, "rotation") == 0) path = 1;
            else if (strcmp(path_v->str, "scale") == 0) path = 2;
            if (path < 0) continue;
            const JsVal *sampler_v = js_get(ch, "sampler");
            if (!sampler_v || sampler_v->type != JS_NUM) continue;
            const JsVal *sampler = js_at(samplers, (int)sampler_v->number);
            const JsVal *input_v = js_get(sampler, "input");
            const JsVal *output_v = js_get(sampler, "output");
            if (!input_v || input_v->type != JS_NUM || !output_v || output_v->type != JS_NUM)
                continue;
            float *times = NULL, *values = NULL;
            size_t tcount = 0, vcount = 0;
            int vcomps = 0;
            if (!gltf_read_accessor_floats(g, (int)input_v->number, &times, &tcount, NULL))
                continue;
            if (!gltf_read_accessor_floats(g, (int)output_v->number, &values, &vcount, &vcomps)) {
                free(times);
                continue;
            }
            R3DAnimChannel *cd = &dst->channels[dst->channel_count++];
            memset(cd, 0, sizeof(*cd));
            cd->target_node = (int)node_v->number;
            cd->path = path;
            cd->interpolation = gltf_interp_code(sampler);
            cd->key_count = tcount;
            cd->comps = vcomps;
            cd->times = times;
            cd->values = values;
            if (tcount > 0 && times[tcount - 1] > dst->duration) dst->duration = times[tcount - 1];
            if (vcount < tcount) {
                /* gltf_read_accessor_floats reports element count, not float count. */
                cd->key_count = vcount;
            }
        }
    }
    return true;
}

static bool gltf_add_node(GltfLoad *g, R3DModel *model, const JsVal *nodes,
                          int node_index, const Mat4 *parent, bool *visited,
                          bool *bounds_init) {
    const JsVal *node = js_at(nodes, node_index);
    if (!node || visited[node_index]) return true;
    visited[node_index] = true;
    Mat4 local = gltf_transform_matrix(&model->nodes[node_index].bind);
    Mat4 world = mat4_mul(*parent, local);
    int skin_index = -1;
    const JsVal *skin_v = js_get(node, "skin");
    if (skin_v && skin_v->type == JS_NUM) skin_index = (int)skin_v->number;
    const JsVal *mesh_v = js_get(node, "mesh");
    if (mesh_v && mesh_v->type == JS_NUM) {
        const JsVal *meshes = js_get(g->root, "meshes");
        const JsVal *mesh = js_at(meshes, (int)mesh_v->number);
        const JsVal *prims = js_get(mesh, "primitives");
        for (int i = 0; i < js_size(prims); i++) {
            if (!gltf_add_mesh_prim(g, model, js_at(prims, i), &world, skin_index, bounds_init))
                return false;
        }
    }
    const JsVal *children = js_get(node, "children");
    for (int i = 0; i < js_size(children); i++) {
        const JsVal *child = js_at(children, i);
        if (child && child->type == JS_NUM &&
            !gltf_add_node(g, model, nodes, (int)child->number, &world, visited, bounds_init))
            return false;
    }
    return true;
}


static void model_drop_duplicate_unskinned(Renderer3D *r3d, R3DModel *model) {
    for (int i = 0; i < model->prim_count; ) {
        R3DPrimitive *p = &model->prims[i];
        if (p->skin_index >= 0) { i++; continue; }
        int duplicate = -1;
        for (int j = 0; j < model->prim_count; j++) {
            if (j == i) continue;
            R3DPrimitive *q = &model->prims[j];
            if (q->skin_index >= 0 &&
                q->vertex_count == p->vertex_count &&
                q->index_count == p->index_count) {
                duplicate = j;
                break;
            }
        }
        if (duplicate < 0) { i++; continue; }
        if (r3d->gpu_available) r3d_gpu_free_primitive(r3d, p);
        if (r3d->target) {
            if (p->texture != RENDERER2D_TEXTURE_INVALID) renderer_2d_free_texture(r3d->target, p->texture);
            if (p->inverted_texture != RENDERER2D_TEXTURE_INVALID) renderer_2d_free_texture(r3d->target, p->inverted_texture);
        }
        prim_free(p);
        for (int k = i; k + 1 < model->prim_count; k++) model->prims[k] = model->prims[k + 1];
        model->prim_count--;
        memset(&model->prims[model->prim_count], 0, sizeof(R3DPrimitive));
    }
}

static uint32_t read_u32_le(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static bool load_glb_file(Renderer3D *r3d, const char *path, R3DModel *model) {
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "[RENDERER3D] Cannot open model: %s\n", path); return false; }
    fseek(f, 0, SEEK_END);
    long size_long = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size_long < 20) { fclose(f); return false; }
    size_t size = (size_t)size_long;
    uint8_t *bytes = malloc(size);
    if (!bytes) { fclose(f); return false; }
    bool read_ok = fread(bytes, 1, size, f) == size;
    fclose(f);
    if (!read_ok) { free(bytes); return false; }
    if (read_u32_le(bytes) != 0x46546C67u || read_u32_le(bytes + 4) != 2) {
        fprintf(stderr, "[RENDERER3D] %s is not a glTF 2.0 binary\n", path);
        free(bytes); return false;
    }
    const uint8_t *json_chunk = NULL, *bin_chunk = NULL;
    size_t json_len = 0, bin_len = 0;
    size_t pos = 12;
    while (pos + 8 <= size) {
        uint32_t clen = read_u32_le(bytes + pos);
        uint32_t ctype = read_u32_le(bytes + pos + 4);
        pos += 8;
        if (clen > size - pos) break;
        if (ctype == 0x4E4F534Au) { json_chunk = bytes + pos; json_len = clen; }
        else if (ctype == 0x004E4942u) { bin_chunk = bytes + pos; bin_len = clen; }
        pos += clen;
        pos = (pos + 3) & ~(size_t)3;
    }
    if (!json_chunk || !bin_chunk) {
        fprintf(stderr, "[RENDERER3D] %s missing JSON/BIN chunks (only .glb is supported)\n", path);
        free(bytes); return false;
    }
    char *json_copy = malloc(json_len + 1);
    if (!json_copy) { free(bytes); return false; }
    memcpy(json_copy, json_chunk, json_len);
    json_copy[json_len] = '\0';
    JsParser parser = { json_copy, json_len, 0, false };
    JsVal *root = js_parse_value(&parser);
    free(json_copy);
    if (!root || parser.error || root->type != JS_OBJ) {
        fprintf(stderr, "[RENDERER3D] Malformed JSON in %s\n", path);
        js_free(root); free(bytes); return false;
    }
    GltfLoad g = { root, bin_chunk, bin_len, r3d };
    memset(model, 0, sizeof(*model));
    model->active_animation = -1;
    const JsVal *nodes = js_get(root, "nodes");
    int node_count = js_size(nodes);
    if (node_count > 0) {
        model->nodes = calloc((size_t)node_count, sizeof(R3DNode));
        model->node_world = calloc((size_t)node_count, sizeof(Mat4));
        if (!model->nodes || !model->node_world) {
            free(model->nodes); free(model->node_world); js_free(root); free(bytes); return false;
        }
        model->node_count = node_count;
        for (int i = 0; i < node_count; i++) gltf_parse_node(js_at(nodes, i), &model->nodes[i]);
        for (int i = 0; i < node_count; i++) {
            const JsVal *ch = js_get(js_at(nodes, i), "children");
            for (int c = 0; c < js_size(ch); c++) {
                const JsVal *ci = js_at(ch, c);
                if (ci && ci->type == JS_NUM && ci->number >= 0 && ci->number < node_count)
                    model->nodes[(int)ci->number].parent = i;
            }
            mat4_identity(&model->node_world[i]);
        }
    }
    if (!gltf_parse_skins(&g, model) || !gltf_parse_animations(&g, model)) {
        model_free(r3d, model); js_free(root); free(bytes); return false;
    }
    bool *visited = calloc((size_t)(node_count > 0 ? node_count : 1), sizeof(bool));
    bool *is_child = calloc((size_t)(node_count > 0 ? node_count : 1), sizeof(bool));
    if (!visited || !is_child) {
        free(visited); free(is_child); js_free(root); free(bytes); return false;
    }
    for (int i = 0; i < node_count; i++) {
        const JsVal *ch = js_get(js_at(nodes, i), "children");
        for (int c = 0; c < js_size(ch); c++) {
            const JsVal *ci = js_at(ch, c);
            if (ci && ci->type == JS_NUM && ci->number >= 0 && ci->number < node_count)
                is_child[(int)ci->number] = true;
        }
    }
    Mat4 identity; mat4_identity(&identity);
    bool bounds_init = false;
    bool ok = true;
    const JsVal *scenes = js_get(root, "scenes");
    const JsVal *scene_index_v = js_get(root, "scene");
    const JsVal *scene = js_at(scenes, scene_index_v ? (int)js_num(scene_index_v, 0) : 0);
    const JsVal *scene_nodes = js_get(scene, "nodes");
    if (scene_nodes && js_size(scene_nodes) > 0) {
        for (int i = 0; i < js_size(scene_nodes) && ok; i++) {
            const JsVal *ni = js_at(scene_nodes, i);
            if (ni && ni->type == JS_NUM)
                ok = gltf_add_node(&g, model, nodes, (int)ni->number, &identity, visited, &bounds_init);
        }
    } else {
        for (int i = 0; i < node_count && ok; i++) {
            if (!is_child[i])
                ok = gltf_add_node(&g, model, nodes, i, &identity, visited, &bounds_init);
        }
    }
    free(visited); free(is_child);
    js_free(root);
    free(bytes);
    if (!ok || model->prim_count == 0) {
        fprintf(stderr, "[RENDERER3D] Failed to load model: %s\n", path);
        model_free(r3d, model);
        return false;
    }
    model_drop_duplicate_unskinned(r3d, model);
    if (!bounds_init) memset(model->bounds, 0, sizeof(model->bounds));
    printf("[RENDERER3D] Loaded %s (%d primitives)\n", path, model->prim_count);
    return true;
}

/* ============================================================================
 * Animation / skin pose evaluation
 * ========================================================================== */

static float quat_dot(const float a[4], const float b[4]) {
    return a[0]*b[0] + a[1]*b[1] + a[2]*b[2] + a[3]*b[3];
}

static void quat_slerp(const float a[4], const float b[4], float t, float out[4]) {
    float bx = b[0], by = b[1], bz = b[2], bw = b[3];
    float d = quat_dot(a, b);
    if (d < 0) { d = -d; bx = -bx; by = -by; bz = -bz; bw = -bw; }
    if (d > 0.9995f) {
        out[0] = a[0] + (bx - a[0]) * t;
        out[1] = a[1] + (by - a[1]) * t;
        out[2] = a[2] + (bz - a[2]) * t;
        out[3] = a[3] + (bw - a[3]) * t;
    } else {
        float theta = acosf(d);
        float s = sinf(theta);
        float w1 = sinf((1.0f - t) * theta) / s;
        float w2 = sinf(t * theta) / s;
        out[0] = a[0] * w1 + bx * w2;
        out[1] = a[1] * w1 + by * w2;
        out[2] = a[2] * w1 + bz * w2;
        out[3] = a[3] * w1 + bw * w2;
    }
    float len = sqrtf(out[0]*out[0] + out[1]*out[1] + out[2]*out[2] + out[3]*out[3]);
    if (len > 1e-20f) { out[0]/=len; out[1]/=len; out[2]/=len; out[3]/=len; }
}

static void gltf_sample_channel(const R3DAnimChannel *ch, float time, R3DTransform *target) {
    if (!ch || ch->key_count == 0 || !ch->times || !ch->values) return;
    size_t i0 = 0, i1 = 0;
    float f = 0;
    if (time <= ch->times[0]) { i0 = i1 = 0; f = 0; }
    else if (time >= ch->times[ch->key_count - 1]) {
        i0 = i1 = ch->key_count - 1; f = 0;
    } else {
        size_t lo = 0, hi = ch->key_count - 1;
        while (lo + 1 < hi) {
            size_t mid = (lo + hi) / 2;
            if (ch->times[mid] <= time) lo = mid; else hi = mid;
        }
        i0 = lo; i1 = hi;
        float span = ch->times[i1] - ch->times[i0];
        f = span > 1e-20f ? (time - ch->times[i0]) / span : 0;
    }
    if (ch->interpolation == 0) i1 = i0, f = 0;
    float a[4] = {0,0,0,0}, b[4] = {0,0,0,0};
    int comps = ch->comps;
    for (int c = 0; c < comps && c < 4; c++) {
        a[c] = ch->values[i0 * (size_t)comps + (size_t)c];
        b[c] = ch->values[i1 * (size_t)comps + (size_t)c];
    }
    if (ch->path == 0) {
        for (int c = 0; c < 3; c++) target->t[c] = a[c] + (b[c] - a[c]) * f;
    } else if (ch->path == 2) {
        for (int c = 0; c < 3; c++) target->s[c] = a[c] + (b[c] - a[c]) * f;
    } else if (ch->path == 1) {
        if (comps == 4) {
            quat_slerp(a, b, f, target->r);
        }
    }
}

static void r3d_compute_node_world(R3DModel *m, int index, int depth) {
    if (index < 0 || index >= m->node_count || depth > m->node_count) {
        return;
    }
    if (m->nodes[index].parent >= 0)
        r3d_compute_node_world(m, m->nodes[index].parent, depth + 1);
    Mat4 local = gltf_transform_matrix(&m->nodes[index].current);
    if (m->nodes[index].parent >= 0)
        m->node_world[index] = mat4_mul(m->node_world[m->nodes[index].parent], local);
    else
        m->node_world[index] = local;
}

void r3d_model_reset_pose(R3DModel *m) {
    if (!m) return;
    for (int i = 0; i < m->node_count; i++) m->nodes[i].current = m->nodes[i].bind;
}

void r3d_model_evaluate_pose(R3DModel *m, float time) {
    if (!m || m->node_count == 0) return;
    r3d_model_reset_pose(m);
    if (m->active_animation >= 0 && m->active_animation < m->animation_count) {
        const R3DAnimation *anim = &m->animations[m->active_animation];
        for (int c = 0; c < anim->channel_count; c++) {
            const R3DAnimChannel *ch = &anim->channels[c];
            if (ch->target_node < 0 || ch->target_node >= m->node_count) continue;
            gltf_sample_channel(ch, time, &m->nodes[ch->target_node].current);
        }
    }
    for (int i = 0; i < m->node_count; i++)
        r3d_compute_node_world(m, i, 0);
    for (int si = 0; si < m->skin_count; si++) {
        R3DSkin *skin = &m->skins[si];
        for (int j = 0; j < skin->joint_count; j++) {
            int node = skin->joint_nodes[j];
            if (node >= 0 && node < m->node_count)
                skin->pose[j] = mat4_mul(m->node_world[node], skin->inverse_bind[j]);
            else
                mat4_identity(&skin->pose[j]);
        }
    }
}

/* ============================================================================
 * Public API
 * ========================================================================== */

Renderer3D *renderer_3d_create(void) {
    Renderer3D *r = calloc(1, sizeof(*r));
    if (!r) return NULL;
    r->ambient[0] = 0.28f; r->ambient[1] = 0.30f; r->ambient[2] = 0.36f;
    r->light_dir[0] = -0.45f; r->light_dir[1] = 0.80f; r->light_dir[2] = 0.40f;
    r->light_color[0] = 0.90f; r->light_color[1] = 0.86f; r->light_color[2] = 0.78f;
    r->clear_color[0] = 0.05f; r->clear_color[1] = 0.06f; r->clear_color[2] = 0.10f; r->clear_color[3] = 1.0f;
    r->sky_enabled = false;
    r->sky_top[0] = 0.25f; r->sky_top[1] = 0.13f; r->sky_top[2] = 0.43f;
    r->sky_horizon[0] = 0.59f; r->sky_horizon[1] = 0.36f; r->sky_horizon[2] = 0.15f;
    r->sky_ground_horizon[0] = 0.67f; r->sky_ground_horizon[1] = 0.60f; r->sky_ground_horizon[2] = 0.19f;
    r->sky_ground_bottom[0] = 0.13f; r->sky_ground_bottom[1] = 0.19f; r->sky_ground_bottom[2] = 0.35f;
    r->sky_curve = 0.15f;
    r->sky_ground_curve = 0.15f;
    r->sky_energy = 1.0f;
    r->fog_enabled = false;
    r->fog_color[0] = 0.5f; r->fog_color[1] = 0.5f; r->fog_color[2] = 0.55f;
    r->fog_start = 0.0f;
    r->fog_end = 0.0f;
    r->draw_distance = 0.0f;
    r->shadows_enabled = true;
    r->shadow_range = 0.0f;
    r->shadow_map_size = 2048;
    r->shadow_setup_dirty = true;
    r->shadow_setup_active = false;
    r->occlusion_culling = true;
    r->occlusion_chunk_size = 16.0f;
    r->occlusion_query_cap = 128;
    r->shader_mode = R3D_SHADER_DEFAULT;
    float len = sqrtf(r->light_dir[0]*r->light_dir[0] + r->light_dir[1]*r->light_dir[1] + r->light_dir[2]*r->light_dir[2]);
    if (len > 1e-20f) { r->light_dir[0]/=len; r->light_dir[1]/=len; r->light_dir[2]/=len; }
    return r;
}

void renderer_3d_shutdown(Renderer3D *r) {
    if (!r) return;
    for (int i = 0; i < r->model_count; i++) model_free(r, &r->models[i]);
    free(r->models); r->models = NULL; r->model_count = r->model_capacity = 0;
    for (int i = 0; i < r->texture_count; i++) {
        if (r->textures[i].gl_texture) r3d_gpu_delete_texture(r->textures[i].gl_texture);
        if (r->target && r->textures[i].texture != RENDERER2D_TEXTURE_INVALID)
            renderer_2d_free_texture(r->target, r->textures[i].texture);
        free(r->textures[i].path);
    }
    free(r->textures); r->textures = NULL; r->texture_count = r->texture_capacity = 0;
    for (int i = 0; i < r->batch_cache_count; i++) {
        R3DBatchCache *cache = &r->batch_caches[i];
        if (!cache->active) continue;
        for (int ci = 0; ci < cache->chunk_count; ci++) {
            if (cache->chunks[ci].gl_query)
                r3d_gpu_delete_query(cache->chunks[ci].gl_query);
        }
        free(cache->chunks);
        cache->chunks = NULL;
        cache->chunk_count = cache->chunk_capacity = 0;
        if (cache->gl_vbo) r3d_gpu_delete_buffer(cache->gl_vbo);
        free(cache->records);
        free(cache->matrices);
        free(cache->cull_radii);
        memset(cache, 0, sizeof(*cache));
    }
    for (int i = 0; i < r->draw_plan_count; i++) {
        free(r->draw_plans[i].entries);
        memset(&r->draw_plans[i], 0, sizeof(r->draw_plans[i]));
    }
    free(r->draw_plans);
    r->draw_plans = NULL;
    r->draw_plan_count = r->draw_plan_capacity = 0;
    free(r->batch_caches);
    free(r->occlusion_candidates);
    r->occlusion_candidates = NULL;
    r->occlusion_candidate_count = r->occlusion_candidate_capacity = 0;
    r->batch_caches = NULL;
    r->batch_cache_count = r->batch_cache_capacity = 0;
    if (r->gpu_available) r3d_gpu_shutdown(r);
    for (int i = 0; i < r->shader_count; i++) {
        R3DShader *sh = &r->shaders[i];
        for (int u = 0; u < sh->uniform_count; u++) free(sh->uniforms[u].name);
        free(sh->name); free(sh->vert_path); free(sh->frag_path);
        free(sh->vert_source); free(sh->frag_source);
        memset(sh, 0, sizeof(*sh));
    }
    r->shader_count = 0;
    r->custom_shader_id = 0;
    for (int s = 0; s < 3; s++) {
        free(r->builtin_shader_sources[s][0]);
        free(r->builtin_shader_sources[s][1]);
        r->builtin_shader_sources[s][0] = NULL;
        r->builtin_shader_sources[s][1] = NULL;
    }
    free(r->tris); r->tris = NULL; r->tri_count = r->tri_capacity = 0;
    free(r->batch_verts); r->batch_verts = NULL; r->batch_vert_cap = 0;
    free(r->batch_indices); r->batch_indices = NULL; r->batch_index_cap = 0;
    free(r->gpu_skin_scratch); r->gpu_skin_scratch = NULL;
    r->gpu_skin_scratch_capacity = 0;
    free(r->draw_commands); r->draw_commands = NULL; r->draw_command_count = r->draw_command_cap = 0;
    free(r->flush_commands); r->flush_commands = NULL; r->flush_command_capacity = 0;
    free(r->flush_instances); r->flush_instances = NULL; r->flush_instance_capacity = 0;
    free(r->shadow_commands); r->shadow_commands = NULL; r->shadow_command_count = r->shadow_command_cap = 0;
    free(r->shadow_instances); r->shadow_instances = NULL; r->shadow_instance_count = r->shadow_instance_cap = 0;
    free(r->shadow_flush_commands); r->shadow_flush_commands = NULL; r->shadow_flush_command_capacity = 0;
    free(r->shadow_flush_instances); r->shadow_flush_instances = NULL; r->shadow_flush_instance_capacity = 0;
    free(r->frame_instances); r->frame_instances = NULL; r->frame_instance_count = r->frame_instance_cap = 0;
    r->target = NULL;
    r->active = false;
}

void renderer_3d_destroy(Renderer3D **r) {
    if (!r || !*r) return;
    renderer_3d_shutdown(*r);
    free(*r);
    *r = NULL;
}

bool renderer_3d_init(Renderer3D *r, Renderer2D *target) {
    if (!r || !target) return false;
    r->target = target;
    int w = 0, h = 0;
    renderer_2d_size(target, &w, &h);
    r->width = w > 0 ? w : 1280;
    r->height = h > 0 ? h : 720;
    r->gpu_available = r3d_gpu_init(r);
    if (r->gpu_available) {
        printf("[RENDERER3D] GPU backend: OpenGL ES 3\n");
    } else {
        printf("[RENDERER3D] GPU backend unavailable; using CPU triangle fallback\n");
    }
    return true;
}

int renderer_3d_load_model(Renderer3D *r, const char *path) {
    if (!r || !r->target || !path) return 0;
    R3DModel model;
    if (!load_glb_file(r, path, &model)) return 0;
    model.cull_radius = model_bounds_cull_radius(model.bounds);
    if (r->model_count >= r->model_capacity) {
        int next_cap = r->model_capacity ? r->model_capacity * 2 : 8;
        R3DModel *next = realloc(r->models, (size_t)next_cap * sizeof(*next));
        if (!next) { model_free(r, &model); return 0; }
        r->models = next;
        r->model_capacity = next_cap;
    }
    r->models[r->model_count] = model;
    r->model_count++;
    return r->model_count;
}

void renderer_3d_free_model(Renderer3D *r, int model_id) {
    if (!r || model_id < 1 || model_id > r->model_count) return;
    model_free(r, &r->models[model_id - 1]);
}

int renderer_3d_create_mesh(Renderer3D *r,
                            const float *vertices, uint32_t vertex_count,
                            const uint32_t *indices, uint32_t index_count) {
    if (!r || !r->target || !vertices || vertex_count == 0 ||
        !indices || index_count == 0 || (index_count % 3) != 0)
        return 0;
    for (uint32_t i = 0; i < index_count; i++) {
        if (indices[i] >= vertex_count) return 0;
    }
    R3DModel model;
    memset(&model, 0, sizeof(model));
    model.active_animation = -1;
    model.prims = calloc(1, sizeof(R3DPrimitive));
    if (!model.prims) return 0;
    model.prim_count = 1;
    R3DPrimitive *p = &model.prims[0];
    if (!prim_alloc(p, vertex_count, index_count)) {
        prim_free(p);
        free(model.prims);
        return 0;
    }
    p->double_sided = 1;
    bool bounds_init = false;
    for (uint32_t i = 0; i < vertex_count; i++) {
        const float *src = &vertices[(size_t)i * 8];
        p->positions[i * 3 + 0] = src[0];
        p->positions[i * 3 + 1] = src[1];
        p->positions[i * 3 + 2] = src[2];
        p->normals[i * 3 + 0] = src[3];
        p->normals[i * 3 + 1] = src[4];
        p->normals[i * 3 + 2] = src[5];
        p->uvs[i * 2 + 0] = src[6];
        p->uvs[i * 2 + 1] = src[7];
        for (int c = 0; c < 3; c++) {
            if (!bounds_init || src[c] < model.bounds[c]) model.bounds[c] = src[c];
            if (!bounds_init || src[c] > model.bounds[3 + c]) model.bounds[3 + c] = src[c];
        }
        bounds_init = true;
    }
    memcpy(p->indices, indices, (size_t)index_count * sizeof(uint32_t));
    model.cull_radius = model_bounds_cull_radius(model.bounds);
    if (r->gpu_available && !r3d_gpu_upload_primitive(r, p)) {
        prim_free(p);
        free(model.prims);
        return 0;
    }
    if (r->model_count >= r->model_capacity) {
        int next_cap = r->model_capacity ? r->model_capacity * 2 : 8;
        R3DModel *next = realloc(r->models, (size_t)next_cap * sizeof(*next));
        if (!next) {
            if (r->gpu_available) r3d_gpu_free_primitive(r, p);
            prim_free(p);
            free(model.prims);
            return 0;
        }
        r->models = next;
        r->model_capacity = next_cap;
    }
    r->models[r->model_count] = model;
    r->model_count++;
    return r->model_count;
}

int renderer_3d_load_texture(Renderer3D *r, const char *path) {
    if (!r || !r->target || !path || !*path) return 0;
    for (int i = 0; i < r->texture_count; i++) {
        if (r->textures[i].path && strcmp(r->textures[i].path, path) == 0)
            return i + 1;
    }
#ifdef BFE_HAVE_SDL3
    int w = 0, h = 0, comp = 0;
    unsigned char *pixels = stbi_load(path, &w, &h, &comp, 4);
    if (!pixels || w <= 0 || h <= 0) {
        if (pixels) stbi_image_free(pixels);
        fprintf(stderr, "[RENDERER3D] Cannot load texture: %s\n", path);
        return 0;
    }
    if (r->texture_count >= r->texture_capacity) {
        int next_cap = r->texture_capacity ? r->texture_capacity * 2 : 8;
        R3DTexture *next = realloc(r->textures, (size_t)next_cap * sizeof(*next));
        if (!next) { stbi_image_free(pixels); return 0; }
        r->textures = next;
        r->texture_capacity = next_cap;
    }
    R3DTexture *dst = &r->textures[r->texture_count];
    memset(dst, 0, sizeof(*dst));
    dst->path = malloc(strlen(path) + 1);
    if (!dst->path) { stbi_image_free(pixels); return 0; }
    strcpy(dst->path, path);
    {
        int has_alpha = 0;
        size_t pixel_count = (size_t)w * (size_t)h;
        for (size_t pi = 0; pi < pixel_count; pi++) {
            if (pixels[pi * 4 + 3] < 255) { has_alpha = 1; break; }
        }
        dst->has_alpha = has_alpha;
    }
    if (r->gpu_available)
        dst->gl_texture = r3d_gpu_create_texture(pixels, w, h);
    else
        dst->texture = renderer_2d_create_texture_rgba(r->target, pixels, w, h);
    stbi_image_free(pixels);
    if (dst->texture == RENDERER2D_TEXTURE_INVALID && !dst->gl_texture) {
        free(dst->path);
        return 0;
    }
    r->texture_count++;
    return r->texture_count;
#else
    return 0;
#endif
}

void renderer_3d_free_texture(Renderer3D *r, int texture_id) {
    if (!r || texture_id < 1 || texture_id > r->texture_count) return;
    R3DTexture *tex = &r->textures[texture_id - 1];
    if (tex->gl_texture) r3d_gpu_delete_texture(tex->gl_texture);
    if (r->target && tex->texture != RENDERER2D_TEXTURE_INVALID)
        renderer_2d_free_texture(r->target, tex->texture);
    free(tex->path);
    for (int i = texture_id - 1; i + 1 < r->texture_count; i++)
        r->textures[i] = r->textures[i + 1];
    r->texture_count--;
    memset(&r->textures[r->texture_count], 0, sizeof(R3DTexture));
}

bool renderer_3d_model_bounds(Renderer3D *r, int model_id, float bounds[6]) {
    if (!r || !bounds || model_id < 1 || model_id > r->model_count) return false;
    memcpy(bounds, r->models[model_id - 1].bounds, 6 * sizeof(float));
    return true;
}

static void renderer_3d_extract_planes(const Mat4 *vp, float planes[6][4]) {
    const float *m = vp->m;
    float rows[4][4];
    for (int row = 0; row < 4; row++)
        for (int col = 0; col < 4; col++)
            rows[row][col] = m[col * 4 + row];
    for (int plane = 0; plane < 6; plane++) {
        float a, b, c, d;
        if (plane == 0) {
            a = rows[3][0] + rows[0][0]; b = rows[3][1] + rows[0][1];
            c = rows[3][2] + rows[0][2]; d = rows[3][3] + rows[0][3];
        } else if (plane == 1) {
            a = rows[3][0] - rows[0][0]; b = rows[3][1] - rows[0][1];
            c = rows[3][2] - rows[0][2]; d = rows[3][3] - rows[0][3];
        } else if (plane == 2) {
            a = rows[3][0] + rows[1][0]; b = rows[3][1] + rows[1][1];
            c = rows[3][2] + rows[1][2]; d = rows[3][3] + rows[1][3];
        } else if (plane == 3) {
            a = rows[3][0] - rows[1][0]; b = rows[3][1] - rows[1][1];
            c = rows[3][2] - rows[1][2]; d = rows[3][3] - rows[1][3];
        } else if (plane == 4) {
            a = rows[3][0] + rows[2][0]; b = rows[3][1] + rows[2][1];
            c = rows[3][2] + rows[2][2]; d = rows[3][3] + rows[2][3];
        } else {
            a = rows[3][0] - rows[2][0]; b = rows[3][1] - rows[2][1];
            c = rows[3][2] - rows[2][2]; d = rows[3][3] - rows[2][3];
        }
        float len = sqrtf(a*a + b*b + c*c);
        if (len > 1e-20f) {
            planes[plane][0] = a / len;
            planes[plane][1] = b / len;
            planes[plane][2] = c / len;
            planes[plane][3] = d / len;
        } else {
            planes[plane][0] = 0.0f;
            planes[plane][1] = 0.0f;
            planes[plane][2] = 0.0f;
            planes[plane][3] = 0.0f;
        }
    }
}

static void renderer_3d_update_frustum(Renderer3D *r) {
    if (!r) return;
    Mat4 vp = mat4_mul(r->proj, r->view);
    renderer_3d_extract_planes(&vp, r->frustum_planes);
}

static void renderer_3d_ensure_shadow_setup(Renderer3D *r) {
    if (!r || !r->shadow_setup_dirty) return;
    r->shadow_setup_dirty = false;
    r->shadow_setup_active = false;
    if (!r->shadows_enabled || r->shadow_map_size <= 0) return;
    float dist = 0.0f;
    for (int i = 0; i < 3; i++) {
        float d = r->cam_eye[i] - r->cam_target[i];
        dist += d * d;
    }
    dist = sqrtf(dist);
    float radius = r->shadow_range > 0.0f ? r->shadow_range : dist * 0.85f;
    if (radius < 25.0f) radius = 25.0f;
    if (radius > 320.0f) radius = 320.0f;
    const float *center = r->cam_target;
    float ldir[3] = { r->light_dir[0], r->light_dir[1], r->light_dir[2] };
    float llen = sqrtf(ldir[0]*ldir[0] + ldir[1]*ldir[1] + ldir[2]*ldir[2]);
    if (llen < 1e-6f) {
        ldir[0] = 0.45f; ldir[1] = 0.82f; ldir[2] = 0.36f; llen = 1.0f;
    }
    ldir[0] /= llen; ldir[1] /= llen; ldir[2] /= llen;
    float up[3] = { 0.0f, 1.0f, 0.0f };
    if (fabsf(ldir[1]) > 0.98f) { up[0] = 1.0f; up[1] = 0.0f; }
    float light_eye[3] = {
        center[0] + ldir[0] * (radius * 2.0f + 50.0f),
        center[1] + ldir[1] * (radius * 2.0f + 50.0f),
        center[2] + ldir[2] * (radius * 2.0f + 50.0f)
    };
    Mat4 light_view = mat4_look_at_m(light_eye, center, up);
    Mat4 light_proj = mat4_ortho_m(-radius, radius, -radius, radius,
                                   1.0f, radius * 4.0f + 200.0f);
    r->shadow_light_vp = mat4_mul(light_proj, light_view);
    renderer_3d_extract_planes(&r->shadow_light_vp, r->shadow_frustum_planes);
    r->shadow_setup_active = true;
}

void renderer_3d_set_viewport(Renderer3D *r, int x, int y, int width, int height) {
    if (!r) return;
    r->viewport_x = x;
    r->viewport_y = y;
    r->viewport_w = width;
    r->viewport_h = height;
}

void renderer_3d_begin(Renderer3D *r,
                       const float eye[3], const float target[3], const float up[3],
                       float fov_deg, float near_z, float far_z) {
    if (!r) return;
    r->active = true;
    r->tri_count = 0;
    int w = 0, h = 0;
    if (r->target) renderer_2d_size(r->target, &w, &h);
    r->full_width = w > 0 ? w : 1280;
    r->full_height = h > 0 ? h : 720;
    if (r->viewport_w > 0 && r->viewport_h > 0) {
        r->width = r->viewport_w;
        r->height = r->viewport_h;
        r->view_x = r->viewport_x;
        r->view_y = r->viewport_y;
    } else {
        r->width = r->full_width;
        r->height = r->full_height;
        r->view_x = 0;
        r->view_y = 0;
    }
    r->fov_rad = fov_deg * 3.14159265358979323846f / 180.0f;
    r->near_z = near_z;
    r->far_z = far_z;
    r->view = mat4_look_at_m(eye, target, up);
    for (int i = 0; i < 3; i++) {
        r->cam_eye[i] = eye ? eye[i] : 0.0f;
        r->cam_target[i] = target ? target[i] : 0.0f;
    }
    r->draw_command_count = 0;
    r->frame_instance_count = 0;
    r->shadow_command_count = 0;
    r->shadow_instance_count = 0;
    r->shadow_setup_dirty = true;
    r->occlusion_frame_active = r->occlusion_culling &&
        r->occlusion_query_cap > 0 &&
        r->gpu_occlusion_supported && r->gpu_available &&
        r->view_x == 0 && r->view_y == 0 &&
        r->width == r->full_width && r->height == r->full_height;
    r->occlusion_candidate_count = 0;
    r->occlusion_queries_issued = 0;
    r->vis_main_commands = 0;
    r->vis_shadow_commands = 0;
    r->vis_chunks_occluded = 0;
    r->vis_chunks_skipped = 0;
    r->vis_shadow_chunks = 0;
    float aspect = (float)r->width / (float)(r->height > 0 ? r->height : 1);
    r->proj = mat4_perspective(r->fov_rad, aspect, r->near_z, r->far_z);
    renderer_3d_update_frustum(r);
    if (r->gpu_available) r3d_gpu_begin(r);
}

void renderer_3d_set_light(Renderer3D *r, const float dir[3], const float color[3]) {
    if (!r || !dir || !color) return;
    float len = sqrtf(dir[0]*dir[0] + dir[1]*dir[1] + dir[2]*dir[2]);
    if (len > 1e-20f) {
        r->light_dir[0] = dir[0]/len; r->light_dir[1] = dir[1]/len; r->light_dir[2] = dir[2]/len;
    }
    for (int i = 0; i < 3; i++) r->light_color[i] = color[i];
    r->shadow_setup_dirty = true;
}

void renderer_3d_set_ambient(Renderer3D *r, const float color[3]) {
    if (!r || !color) return;
    for (int i = 0; i < 3; i++) r->ambient[i] = color[i];
}

static int find_shader_index(Renderer3D *r, const char *name) {
    if (!r || !name) return -1;
    for (int i = 0; i < r->shader_count; i++)
        if (r->shaders[i].name && strcmp(r->shaders[i].name, name) == 0)
            return i;
    return -1;
}

static char *read_shader_file(const char *path) {
    if (!path) return NULL;
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    long size = ftell(f);
    if (size < 0 || size > 4 * 1024 * 1024) { fclose(f); return NULL; }
    rewind(f);
    char *buf = malloc((size_t)size + 1);
    if (!buf) { fclose(f); return NULL; }
    size_t got = fread(buf, 1, (size_t)size, f);
    fclose(f);
    buf[got] = '\0';
    return buf;
}

static R3DUniformKind shader_uniform_kind_from_count(int count) {
    switch (count) {
        case 2: return R3D_UNIFORM_VEC2;
        case 3: return R3D_UNIFORM_VEC3;
        case 4: return R3D_UNIFORM_VEC4;
        case 9: return R3D_UNIFORM_MAT3;
        case 16: return R3D_UNIFORM_MAT4;
        default: return R3D_UNIFORM_FLOAT;
    }
}

static int shader_uniform_expected_count(R3DUniformKind kind) {
    switch (kind) {
        case R3D_UNIFORM_VEC2: return 2;
        case R3D_UNIFORM_VEC3: return 3;
        case R3D_UNIFORM_VEC4: return 4;
        case R3D_UNIFORM_MAT3: return 9;
        case R3D_UNIFORM_MAT4: return 16;
        default: return 1;
    }
}

bool renderer_3d_load_shader(Renderer3D *r, const char *name,
                             const char *vert_path, const char *frag_path) {
    if (!r || !name || !*name || !vert_path || !frag_path) return false;
    char *vs = read_shader_file(vert_path);
    char *fs = read_shader_file(frag_path);
    if (!vs || !fs) {
        fprintf(stderr, "[RENDERER3D] Shader '%s' source load failed (%s, %s)\n",
                name, vert_path, frag_path);
        free(vs); free(fs);
        return false;
    }
    int idx = find_shader_index(r, name);
    if (idx < 0) {
        if (r->shader_count >= R3D_MAX_SHADERS) {
            fprintf(stderr, "[RENDERER3D] Shader limit (%d) reached\n", R3D_MAX_SHADERS);
            free(vs); free(fs);
            return false;
        }
        idx = r->shader_count;
        R3DShader *sh = &r->shaders[idx];
        memset(sh, 0, sizeof(*sh));
        sh->name = bfe_strdup(name);
        sh->vert_path = bfe_strdup(vert_path);
        sh->frag_path = bfe_strdup(frag_path);
        sh->vert_source = vs;
        sh->frag_source = fs;
        if (!sh->name || !sh->vert_path || !sh->frag_path) {
            free(sh->name); free(sh->vert_path); free(sh->frag_path);
            free(sh->vert_source); free(sh->frag_source);
            memset(sh, 0, sizeof(*sh));
            return false;
        }
        if (r->gpu_available) {
            if (!r3d_gpu_compile_shader(sh)) {
                free(sh->name); free(sh->vert_path); free(sh->frag_path);
                free(sh->vert_source); free(sh->frag_source);
                memset(sh, 0, sizeof(*sh));
                return false;
            }
        }
        r->shader_count++;
        return true;
    }
    R3DShader *sh = &r->shaders[idx];
    char *old_vs = sh->vert_source, *old_fs = sh->frag_source;
    char *old_vp = sh->vert_path, *old_fp = sh->frag_path;
    sh->vert_source = vs; sh->frag_source = fs;
    sh->vert_path = bfe_strdup(vert_path); sh->frag_path = bfe_strdup(frag_path);
    if (r->gpu_available && !r3d_gpu_compile_shader(sh)) {
        sh->vert_source = old_vs; sh->frag_source = old_fs;
        free(sh->vert_path); free(sh->frag_path);
        sh->vert_path = old_vp; sh->frag_path = old_fp;
        free(vs); free(fs);
        return false;
    }
    free(old_vs); free(old_fs); free(old_vp); free(old_fp);
    return true;
}

bool renderer_3d_reload_shaders(Renderer3D *r) {
    if (!r) return false;
    bool ok = true;
    for (int i = 0; i < r->shader_count; i++) {
        R3DShader *sh = &r->shaders[i];
        if (!sh->vert_path || !sh->frag_path) continue;
        char *vs = read_shader_file(sh->vert_path);
        char *fs = read_shader_file(sh->frag_path);
        if (!vs || !fs) { free(vs); free(fs); ok = false; continue; }
        char *old_vs = sh->vert_source, *old_fs = sh->frag_source;
        sh->vert_source = vs; sh->frag_source = fs;
        if (r->gpu_available && !r3d_gpu_compile_shader(sh)) {
            sh->vert_source = old_vs; sh->frag_source = old_fs;
            free(vs); free(fs); ok = false; continue;
        }
        free(old_vs); free(old_fs);
    }
    return ok;
}

bool renderer_3d_has_shader(Renderer3D *r, const char *name) {
    return find_shader_index(r, name) >= 0;
}

bool renderer_3d_set_builtin_shader_source(Renderer3D *r, int slot,
                                           const char *vertex_source,
                                           const char *fragment_source) {
    if (!r || slot < 0 || slot >= 3 || !vertex_source || !fragment_source)
        return false;
    char *vs = bfe_strdup(vertex_source);
    char *fs = bfe_strdup(fragment_source);
    if (!vs || !fs) {
        free(vs);
        free(fs);
        return false;
    }
    free(r->builtin_shader_sources[slot][0]);
    free(r->builtin_shader_sources[slot][1]);
    r->builtin_shader_sources[slot][0] = vs;
    r->builtin_shader_sources[slot][1] = fs;
    return true;
}

bool renderer_3d_set_shader_uniform(Renderer3D *r, const char *shader_name,
                                    const char *uniform_name,
                                    const float *values, int count) {
    if (!r || !shader_name || !uniform_name || !values) return false;
    int idx = find_shader_index(r, shader_name);
    if (idx < 0) return false;
    R3DShader *sh = &r->shaders[idx];
    R3DShaderUniform *u = NULL;
    for (int i = 0; i < sh->uniform_count; i++) {
        if (sh->uniforms[i].name && strcmp(sh->uniforms[i].name, uniform_name) == 0) {
            u = &sh->uniforms[i];
            break;
        }
    }
    if (u) {
        int expected = shader_uniform_expected_count(u->kind);
        if (u->kind != R3D_UNIFORM_INT && count != expected) return false;
        memset(u->values, 0, sizeof(u->values));
        int n = count < 16 ? count : 16;
        for (int i = 0; i < n; i++) u->values[i] = values[i];
        return true;
    }
    if (r->gpu_available && sh->gpu_program) {
        /* GPU compile succeeded: unknown active uniform means a typo or a
         * uniform optimized out by the driver. */
        return false;
    }
    if (sh->uniform_count >= R3D_MAX_SHADER_UNIFORMS) return false;
    if (count < 1 || count > 16) return false;
    u = &sh->uniforms[sh->uniform_count++];
    memset(u, 0, sizeof(*u));
    u->name = bfe_strdup(uniform_name);
    if (!u->name) { sh->uniform_count--; return false; }
    u->kind = shader_uniform_kind_from_count(count);
    u->value_count = count;
    u->location = -1;
    for (int i = 0; i < count; i++) u->values[i] = values[i];
    return true;
}

void renderer_3d_set_shader_mode(Renderer3D *r, int mode) {
    if (!r || mode < 0 || mode > R3D_SHADER_SCROLL) return;
    r->shader_mode = (R3DShaderMode)mode;
    r->custom_shader_id = 0;
}

bool renderer_3d_set_custom_shader(Renderer3D *r, const char *name) {
    if (!r || !name) return false;
    int idx = find_shader_index(r, name);
    if (idx < 0) return false;
    r->shader_mode = R3D_SHADER_DEFAULT;
    r->custom_shader_id = idx + 1;
    return true;
}

void renderer_3d_set_shader_invert(Renderer3D *r, float strength) {
    if (r) r->shader_invert = strength;
}

void renderer_3d_set_shader_scroll(Renderer3D *r, float u, float v) {
    if (!r) return;
    r->shader_scroll_u = u;
    r->shader_scroll_v = v;
}

void renderer_3d_set_clear_color(Renderer3D *r, float red, float green, float blue, float alpha) {
    if (!r) return;
    r->clear_color[0] = red; r->clear_color[1] = green;
    r->clear_color[2] = blue; r->clear_color[3] = alpha;
}

void renderer_3d_set_sky(Renderer3D *r,
                         const float top[3], const float horizon[3],
                         const float ground_horizon[3], const float ground_bottom[3],
                         float sky_curve, float ground_curve, float energy) {
    if (!r) return;
    r->sky_enabled = true;
    for (int i = 0; i < 3; i++) {
        r->sky_top[i] = top ? top[i] : 0.0f;
        r->sky_horizon[i] = horizon ? horizon[i] : 0.0f;
        r->sky_ground_horizon[i] = ground_horizon ? ground_horizon[i] : 0.0f;
        r->sky_ground_bottom[i] = ground_bottom ? ground_bottom[i] : 0.0f;
    }
    r->sky_curve = sky_curve;
    r->sky_ground_curve = ground_curve;
    r->sky_energy = energy;
}

void renderer_3d_clear_sky(Renderer3D *r) {
    if (r) r->sky_enabled = false;
}

void renderer_3d_set_fog(Renderer3D *r, const float color[3],
                         float start, float end) {
    if (!r) return;
    r->fog_enabled = true;
    for (int i = 0; i < 3; i++)
        r->fog_color[i] = color ? color[i] : 0.5f;
    r->fog_start = start;
    r->fog_end = end;
}

void renderer_3d_clear_fog(Renderer3D *r) {
    if (r) r->fog_enabled = false;
}

void renderer_3d_set_draw_distance(Renderer3D *r, float distance) {
    if (r) r->draw_distance = distance;
}

void renderer_3d_set_ignore_unlit(Renderer3D *r, bool ignore) {
    if (r) r->ignore_glb_unlit = ignore;
    /* Note: affects subsequently loaded models. */
}

void renderer_3d_set_shadows(Renderer3D *r, bool enabled) {
    if (!r) return;
    r->shadows_enabled = enabled;
    r->shadow_setup_dirty = true;
}

void renderer_3d_set_shadow_range(Renderer3D *r, float radius) {
    if (!r) return;
    r->shadow_range = radius;
    r->shadow_setup_dirty = true;
}

static void clear_cache_chunks(Renderer3D *r, R3DBatchCache *cache);
static bool build_cache_chunks(Renderer3D *r, R3DBatchCache *cache);
static void occlusion_drop_cache_candidates(Renderer3D *r, int cache_index);

static void occlusion_clear_all_chunk_state(Renderer3D *r) {
    if (!r || !r->batch_caches) return;
    for (int ci = 0; ci < r->batch_cache_count; ci++) {
        R3DBatchCache *cache = &r->batch_caches[ci];
        if (!cache->active || cache->chunk_count <= 0) continue;
        for (int k = 0; k < cache->chunk_count; k++)
            cache->chunks[k].occluded = false;
    }
}

void renderer_3d_set_occlusion_culling(Renderer3D *r, bool enabled) {
    if (!r) return;
    r->occlusion_culling = enabled;
    if (!enabled) occlusion_clear_all_chunk_state(r);
}

void renderer_3d_set_occlusion_chunk_size(Renderer3D *r, float size) {
    if (!r) return;
    if (!(size > 0.0f)) size = 16.0f;
    if (size < 1.0f) size = 1.0f;
    if (size > 512.0f) size = 512.0f;
    if (r->occlusion_chunk_size == size) return;
    r->occlusion_chunk_size = size;
    if (!r->batch_caches) return;
    for (int ci = 0; ci < r->batch_cache_count; ci++) {
        R3DBatchCache *cache = &r->batch_caches[ci];
        if (!cache->active || cache->count <= 0) continue;
        if (!cache->opaque_geometry || !cache->tints_opaque) continue;
        occlusion_drop_cache_candidates(r, ci);
        if (!build_cache_chunks(r, cache))
            clear_cache_chunks(r, cache);
    }
}

void renderer_3d_set_occlusion_query_cap(Renderer3D *r, int cap) {
    if (!r) return;
    if (cap < 0) cap = 0;
    if (cap > 1024) cap = 1024;
    if (r->occlusion_query_cap == cap) return;
    r->occlusion_query_cap = cap;
    if (cap == 0) occlusion_clear_all_chunk_state(r);
}

int renderer_3d_get_visibility_stat(Renderer3D *r, int stat) {
    if (!r) return 0;
    switch (stat) {
        case R3D_VISIBILITY_MAIN_COMMANDS: return r->vis_main_commands;
        case R3D_VISIBILITY_SHADOW_COMMANDS: return r->vis_shadow_commands;
        case R3D_VISIBILITY_OCCLUSION_QUERIES:
            return r->occlusion_queries_issued;
        case R3D_VISIBILITY_CHUNKS_OCCLUDED: return r->vis_chunks_occluded;
        case R3D_VISIBILITY_CHUNKS_SKIPPED: return r->vis_chunks_skipped;
        case R3D_VISIBILITY_SHADOW_CHUNKS: return r->vis_shadow_chunks;
        default: return 0;
    }
}

int renderer_3d_model_animation_count(Renderer3D *r, int model_id) {
    if (!r || model_id < 1 || model_id > r->model_count) return 0;
    return r->models[model_id - 1].animation_count;
}

const char *renderer_3d_model_animation_name(Renderer3D *r, int model_id, int index) {
    if (!r || model_id < 1 || model_id > r->model_count) return NULL;
    R3DModel *m = &r->models[model_id - 1];
    if (index < 0 || index >= m->animation_count) return NULL;
    return m->animations[index].name;
}

float renderer_3d_model_animation_duration(Renderer3D *r, int model_id, int index) {
    if (!r || model_id < 1 || model_id > r->model_count) return 0.0f;
    R3DModel *m = &r->models[model_id - 1];
    if (index < 0 || index >= m->animation_count) return 0.0f;
    return m->animations[index].duration;
}

bool renderer_3d_set_model_animation_index(Renderer3D *r, int model_id,
                                           int index, float time) {
    if (!r || model_id < 1 || model_id > r->model_count) return false;
    R3DModel *m = &r->models[model_id - 1];
    if (index < -1 || index >= m->animation_count) return false;
    m->animation_time = time;
    m->active_animation = index;
    if (index < 0) r3d_model_reset_pose(m);
    return true;
}

bool renderer_3d_set_model_animation(Renderer3D *r, int model_id,
                                     const char *name, float time) {
    if (!r || model_id < 1 || model_id > r->model_count) return false;
    R3DModel *m = &r->models[model_id - 1];
    if (!name || !*name)
        return renderer_3d_set_model_animation_index(r, model_id, -1, 0.0f);
    int index = -1;
    for (int i = 0; i < m->animation_count; i++) {
        if (m->animations[i].name &&
            strcmp(m->animations[i].name, name) == 0) {
            index = i;
            break;
        }
    }
    if (index < 0) {
        char *end = NULL;
        long numeric = strtol(name, &end, 10);
        if (end && end != name && *end == '\0' &&
            numeric >= 0 && numeric < m->animation_count)
            index = (int)numeric;
    }
    if (index < 0) return false;
    float duration = m->animations[index].duration;
    float wrapped = time;
    if (duration > 0.000001f) {
        wrapped = time - duration * floorf(time / duration);
        if (wrapped < 0.0f) wrapped += duration;
    }
    return renderer_3d_set_model_animation_index(r, model_id, index, wrapped);
}

static bool tri_reserve(Renderer3D *r, int extra) {
    if (r->tri_count + extra <= r->tri_capacity) return true;
    int next_cap = r->tri_capacity ? r->tri_capacity * 2 : 4096;
    while (next_cap < r->tri_count + extra) next_cap *= 2;
    R3DTri *next = realloc(r->tris, (size_t)next_cap * sizeof(*next));
    if (!next) return false;
    r->tris = next;
    r->tri_capacity = next_cap;
    return true;
}

static void r3d_emit_tri(Renderer3D *r, const R3DClipVertex a, const R3DClipVertex b,
                         const R3DClipVertex c, Renderer2DTexture texture) {
    if (!tri_reserve(r, 1)) return;
    R3DTri *t = &r->tris[r->tri_count++];
    t->v[0] = a; t->v[1] = b; t->v[2] = c;
    t->depth = (a.pos[2] + b.pos[2] + c.pos[2]) / 3.0f;
    t->texture = texture;
}

static R3DClipVertex clip_lerp(const R3DClipVertex *a, const R3DClipVertex *b, float t) {
    R3DClipVertex out;
    for (int i = 0; i < 3; i++) out.pos[i] = a->pos[i] + (b->pos[i] - a->pos[i]) * t;
    for (int i = 0; i < 3; i++) out.normal[i] = a->normal[i] + (b->normal[i] - a->normal[i]) * t;
    for (int i = 0; i < 2; i++) out.uv[i] = a->uv[i] + (b->uv[i] - a->uv[i]) * t;
    for (int i = 0; i < 4; i++) out.color[i] = a->color[i] + (b->color[i] - a->color[i]) * t;
    return out;
}

static void r3d_submit_triangle(Renderer3D *r, R3DClipVertex v0, R3DClipVertex v1,
                                R3DClipVertex v2, Renderer2DTexture texture) {
    float near_z = r->near_z;
    R3DClipVertex in[4];
    int count = 0;
    R3DClipVertex input[3] = { v0, v1, v2 };
    for (int i = 0; i < 3; i++) {
        R3DClipVertex *a = &input[i];
        R3DClipVertex *b = &input[(i + 1) % 3];
        bool a_in = -a->pos[2] >= near_z;
        bool b_in = -b->pos[2] >= near_z;
        if (a_in) in[count++] = *a;
        if (a_in != b_in) {
            float da = -a->pos[2] - near_z;
            float db = -b->pos[2] - near_z;
            float denom = da - db;
            float t = fabsf(denom) > 1e-20f ? da / denom : 0;
            if (count < 4) in[count++] = clip_lerp(a, b, t);
        }
    }
    if (count < 3) return;
    r3d_emit_tri(r, in[0], in[1], in[2], texture);
    if (count == 4) r3d_emit_tri(r, in[0], in[2], in[3], texture);
}

static Mat4 mat4_rotation_from_degrees(const float rot_deg[3]) {
    const float deg2rad = 3.14159265358979323846f / 180.0f;
    return mat4_rotation_xyz(rot_deg[1] * deg2rad, rot_deg[0] * deg2rad, rot_deg[2] * deg2rad);
}

static Mat4 model_matrix_from_record(const float pos[3], const float rot_deg[3],
                                     const float scale[3]) {
    Mat4 T = mat4_translation(pos[0], pos[1], pos[2]);
    Mat4 R = mat4_rotation_from_degrees(rot_deg);
    Mat4 S = mat4_scale(scale[0], scale[1], scale[2]);
    return mat4_mul(T, mat4_mul(R, S));
}

static float model_cull_radius(const R3DModel *model) {
    return model ? model->cull_radius : 0.0f;
}

static bool within_draw_distance(const Renderer3D *r,
                                 float x, float y, float z, float margin) {
    if (!r || r->draw_distance <= 0.0f) return true;
    float dx = x - r->cam_eye[0];
    float dy = y - r->cam_eye[1];
    float dz = z - r->cam_eye[2];
    float limit = r->draw_distance + margin;
    return dx*dx + dy*dy + dz*dz <= limit * limit;
}

static bool within_view_frustum(const Renderer3D *r,
                                float x, float y, float z, float radius) {
    if (!r) return true;
    for (int p = 0; p < 6; p++) {
        const float *plane = r->frustum_planes[p];
        float distance = plane[0] * x + plane[1] * y + plane[2] * z + plane[3];
        if (distance < -radius) return false;
    }
    return true;
}

static bool within_cull_volume(const Renderer3D *r,
                               float x, float y, float z, float radius) {
    return within_draw_distance(r, x, y, z, radius) &&
           within_view_frustum(r, x, y, z, radius);
}

static bool within_shadow_frustum(const Renderer3D *r,
                                  float x, float y, float z, float radius) {
    if (!r || !r->shadow_setup_active) return false;
    for (int p = 0; p < 6; p++) {
        const float *plane = r->shadow_frustum_planes[p];
        float distance = plane[0] * x + plane[1] * y + plane[2] * z + plane[3];
        if (distance < -radius) return false;
    }
    return true;
}

static bool within_shadow_volume(const Renderer3D *r,
                                 float x, float y, float z, float radius) {
    return r && r->shadow_setup_active &&
           within_draw_distance(r, x, y, z, radius) &&
           within_shadow_frustum(r, x, y, z, radius);
}

static int frame_reserve_instances(Renderer3D *r, int count) {
    if (count <= 0) return -1;
    int needed = r->frame_instance_count + count * 20;
    if (needed > r->frame_instance_cap) {
        int next_cap = r->frame_instance_cap ? r->frame_instance_cap : 256;
        while (next_cap < needed) next_cap *= 2;
        float *next = realloc(r->frame_instances,
                              (size_t)next_cap * sizeof(float));
        if (!next) return -1;
        r->frame_instances = next;
        r->frame_instance_cap = next_cap;
    }
    int offset = r->frame_instance_count;
    r->frame_instance_count = needed;
    return offset;
}

static int shadow_reserve_instances(Renderer3D *r, int count) {
    if (count <= 0) return -1;
    int needed = r->shadow_instance_count + count * 20;
    if (needed > r->shadow_instance_cap) {
        int next_cap = r->shadow_instance_cap ? r->shadow_instance_cap : 256;
        while (next_cap < needed) next_cap *= 2;
        float *next = realloc(r->shadow_instances,
                              (size_t)next_cap * sizeof(float));
        if (!next) return -1;
        r->shadow_instances = next;
        r->shadow_instance_cap = next_cap;
    }
    int offset = r->shadow_instance_count;
    r->shadow_instance_count = needed;
    return offset;
}

static bool frame_push_command(Renderer3D *r, int model_index,
                               int texture_id, int force_triplanar,
                               int instance_offset, int instance_count,
                               int batch_cache, const float offset[3]) {
    if (r->draw_command_count >= r->draw_command_cap) {
        int next_cap = r->draw_command_cap ? r->draw_command_cap * 2 : 64;
        R3DDrawCommand *next = realloc(r->draw_commands,
                                       (size_t)next_cap * sizeof(*next));
        if (!next) return false;
        r->draw_commands = next;
        r->draw_command_cap = next_cap;
    }
    R3DDrawCommand *c = &r->draw_commands[r->draw_command_count++];
    c->model_index = model_index;
    c->texture_id = texture_id;
    c->force_triplanar = force_triplanar;
    c->instance_offset = instance_offset;
    c->instance_count = instance_count;
    c->batch_cache = batch_cache;
    c->shader_mode = r->shader_mode;
    c->custom_shader_id = r->custom_shader_id;
    c->shader_invert = r->shader_invert;
    c->scroll_u = r->shader_scroll_u;
    c->scroll_v = r->shader_scroll_v;
    c->offset[0] = offset ? offset[0] : 0.0f;
    c->offset[1] = offset ? offset[1] : 0.0f;
    c->offset[2] = offset ? offset[2] : 0.0f;
    return true;
}

static bool shadow_push_command(Renderer3D *r, int model_index,
                                int texture_id, int force_triplanar,
                                int instance_offset, int instance_count,
                                int batch_cache, const float offset[3]) {
    if (r->shadow_command_count >= r->shadow_command_cap) {
        int next_cap = r->shadow_command_cap ? r->shadow_command_cap * 2 : 64;
        R3DDrawCommand *next = realloc(r->shadow_commands,
                                       (size_t)next_cap * sizeof(*next));
        if (!next) return false;
        r->shadow_commands = next;
        r->shadow_command_cap = next_cap;
    }
    R3DDrawCommand *c = &r->shadow_commands[r->shadow_command_count++];
    memset(c, 0, sizeof(*c));
    c->model_index = model_index;
    c->texture_id = texture_id;
    c->force_triplanar = force_triplanar;
    c->instance_offset = instance_offset;
    c->instance_count = instance_count;
    c->batch_cache = batch_cache;
    c->shader_mode = r->shader_mode;
    c->custom_shader_id = r->custom_shader_id;
    c->shader_invert = r->shader_invert;
    c->scroll_u = r->shader_scroll_u;
    c->scroll_v = r->shader_scroll_v;
    c->offset[0] = offset ? offset[0] : 0.0f;
    c->offset[1] = offset ? offset[1] : 0.0f;
    c->offset[2] = offset ? offset[2] : 0.0f;
    return true;
}

static void frame_queue_single(Renderer3D *r, int model_index,
                               int texture_id, int force_triplanar,
                               const Mat4 *model_m, const float tint[4]) {
    const R3DModel *model = &r->models[model_index];
    float sx = sqrtf(model_m->m[0]*model_m->m[0] + model_m->m[1]*model_m->m[1] + model_m->m[2]*model_m->m[2]);
    float sy = sqrtf(model_m->m[4]*model_m->m[4] + model_m->m[5]*model_m->m[5] + model_m->m[6]*model_m->m[6]);
    float sz = sqrtf(model_m->m[8]*model_m->m[8] + model_m->m[9]*model_m->m[9] + model_m->m[10]*model_m->m[10]);
    float max_scale = sx > sy ? sx : sy;
    if (sz > max_scale) max_scale = sz;
    float radius = model_cull_radius(model) * max_scale;
    bool main_visible = within_cull_volume(r, model_m->m[12], model_m->m[13],
                                           model_m->m[14], radius);
    renderer_3d_ensure_shadow_setup(r);
    bool shadow_visible = within_shadow_volume(r, model_m->m[12],
                                               model_m->m[13],
                                               model_m->m[14], radius);
    if (!main_visible && !shadow_visible) return;
    if (main_visible) {
        int offset = frame_reserve_instances(r, 1);
        if (offset >= 0) {
            float *dst = &r->frame_instances[offset];
            memcpy(dst, model_m->m, 16 * sizeof(float));
            for (int i = 0; i < 4; i++) dst[16 + i] = tint ? tint[i] : 1.0f;
            if (!frame_push_command(r, model_index, texture_id,
                                    force_triplanar, offset, 1, 0, NULL))
                r->frame_instance_count = offset;
        }
    }
    if (shadow_visible) {
        int offset = shadow_reserve_instances(r, 1);
        if (offset >= 0) {
            float *dst = &r->shadow_instances[offset];
            memcpy(dst, model_m->m, 16 * sizeof(float));
            for (int i = 0; i < 4; i++) dst[16 + i] = tint ? tint[i] : 1.0f;
            if (!shadow_push_command(r, model_index, texture_id,
                                     force_triplanar, offset, 1, 0, NULL))
                r->shadow_instance_count = offset;
        }
    }
}

static void frame_queue_batch(Renderer3D *r, int model_index,
                              int texture_id, int force_triplanar,
                              const float *records, int count,
                              const float tx[3]) {
    int offset = frame_reserve_instances(r, count);
    renderer_3d_ensure_shadow_setup(r);
    int shadow_offset = r->shadow_setup_active
        ? shadow_reserve_instances(r, count) : -1;
    if (offset < 0 && shadow_offset < 0) return;
    const R3DModel *model = &r->models[model_index];
    float base_radius = model_cull_radius(model);
    float ox = tx ? tx[0] : 0.0f;
    float oy = tx ? tx[1] : 0.0f;
    float oz = tx ? tx[2] : 0.0f;
    int written = 0;
    int shadow_written = 0;
    for (int i = 0; i < count; i++) {
        const float *v = &records[(size_t)i * 13];
        float px = v[0] + ox, py = v[1] + oy, pz = v[2] + oz;
        float sx = fabsf(v[3]), sy = fabsf(v[4]), sz = fabsf(v[5]);
        float max_scale = sx > sy ? sx : sy;
        if (sz > max_scale) max_scale = sz;
        float radius = base_radius * max_scale;
        bool main_visible = within_cull_volume(r, px, py, pz, radius);
        bool shadow_visible = within_shadow_volume(r, px, py, pz, radius);
        if (!main_visible && !shadow_visible) continue;
        float pos[3] = { px, py, pz };
        float scale[3] = { v[3], v[4], v[5] };
        float rot[3] = { v[6], v[7], v[8] };
        Mat4 model_m = model_matrix_from_record(pos, rot, scale);
        if (main_visible && offset >= 0) {
            float *dst = &r->frame_instances[offset + (size_t)written * 20];
            memcpy(dst, model_m.m, 16 * sizeof(float));
            dst[16] = v[9]; dst[17] = v[10]; dst[18] = v[11]; dst[19] = v[12];
            written++;
        }
        if (shadow_visible && shadow_offset >= 0) {
            float *dst = &r->shadow_instances[shadow_offset + (size_t)shadow_written * 20];
            memcpy(dst, model_m.m, 16 * sizeof(float));
            dst[16] = v[9]; dst[17] = v[10]; dst[18] = v[11]; dst[19] = v[12];
            shadow_written++;
        }
    }
    if (offset >= 0) {
        if (written > 0) {
            r->frame_instance_count = offset + written * 20;
            if (!frame_push_command(r, model_index, texture_id,
                                    force_triplanar, offset, written, 0, NULL))
                r->frame_instance_count = offset;
        } else {
            r->frame_instance_count = offset;
        }
    }
    if (shadow_offset >= 0) {
        if (shadow_written > 0) {
            r->shadow_instance_count = shadow_offset + shadow_written * 20;
            if (!shadow_push_command(r, model_index, texture_id,
                                     force_triplanar, shadow_offset,
                                     shadow_written, 0, NULL))
                r->shadow_instance_count = shadow_offset;
        } else {
            r->shadow_instance_count = shadow_offset;
        }
    }
}

static void draw_model_instance(Renderer3D *r, R3DModel *model,
                                const float pos[3], const float rot_deg[3],
                                const float scale[3], const float tint[4]) {
    if (!r || !r->active || !model || model->prim_count == 0) return;
    float sx = fabsf(scale[0]), sy = fabsf(scale[1]), sz = fabsf(scale[2]);
    float max_scale = sx > sy ? sx : sy;
    if (sz > max_scale) max_scale = sz;
    if (!within_cull_volume(r, pos[0], pos[1], pos[2],
                            model_cull_radius(model) * max_scale))
        return;
    Mat4 T = mat4_translation(pos[0], pos[1], pos[2]);
    Mat4 R = mat4_rotation_from_degrees(rot_deg);
    Mat4 S = mat4_scale(scale[0], scale[1], scale[2]);
    Mat4 model_m = mat4_mul(T, mat4_mul(R, S));
    if (r->gpu_available && r->gpu_active) {
        r3d_gpu_draw_model(r, model, &model_m, tint);
        return;
    }
    R3DShaderMode shader_mode = r->shader_mode;
    float shader_invert = r->shader_invert;

    for (int pi = 0; pi < model->prim_count; pi++) {
        const R3DPrimitive *prim = &model->prims[pi];
        for (uint32_t i = 0; i + 2 < prim->index_count; i += 3) {
            uint32_t ia = prim->indices[i], ib = prim->indices[i+1], ic = prim->indices[i+2];
            if (ia >= prim->vertex_count || ib >= prim->vertex_count || ic >= prim->vertex_count)
                continue;
            uint32_t idx[3] = { ia, ib, ic };
            R3DClipVertex v[3];
            float face_normal[3] = {0, 1, 0};
            bool have_face_normal = false;
            /* Compute a face normal in world space for meshes without normals. */
            if (!prim->normals) {
                float p0[3] = {prim->positions[ia*3], prim->positions[ia*3+1], prim->positions[ia*3+2]};
                float p1[3] = {prim->positions[ib*3], prim->positions[ib*3+1], prim->positions[ib*3+2]};
                float p2[3] = {prim->positions[ic*3], prim->positions[ic*3+1], prim->positions[ic*3+2]};
                float w0[3], w1[3], w2[3];
                mat4_point(&model_m, p0, w0);
                mat4_point(&model_m, p1, w1);
                mat4_point(&model_m, p2, w2);
                float e1[3] = {w1[0]-w0[0], w1[1]-w0[1], w1[2]-w0[2]};
                float e2[3] = {w2[0]-w0[0], w2[1]-w0[1], w2[2]-w0[2]};
                face_normal[0] = e1[1]*e2[2] - e1[2]*e2[1];
                face_normal[1] = e1[2]*e2[0] - e1[0]*e2[2];
                face_normal[2] = e1[0]*e2[1] - e1[1]*e2[0];
                float nl = sqrtf(face_normal[0]*face_normal[0] + face_normal[1]*face_normal[1] + face_normal[2]*face_normal[2]);
                if (nl > 1e-20f) {
                    face_normal[0]/=nl; face_normal[1]/=nl; face_normal[2]/=nl;
                    have_face_normal = true;
                }
            }
            for (int k = 0; k < 3; k++) {
                uint32_t vi = idx[k];
                float p[3] = { prim->positions[vi*3], prim->positions[vi*3+1], prim->positions[vi*3+2] };
                float wp[3], vp[3];
                mat4_point(&model_m, p, wp);
                mat4_point(&r->view, wp, vp);
                v[k].pos[0] = vp[0]; v[k].pos[1] = vp[1]; v[k].pos[2] = vp[2];
                float n[3] = {0, 1, 0};
                if (prim->normals) {
                    float ln[3] = { prim->normals[vi*3], prim->normals[vi*3+1], prim->normals[vi*3+2] };
                    float wn[3] = {0, 1, 0};
                    if (mat4_normal3(&model_m, ln, wn)) {
                        n[0]=wn[0]; n[1]=wn[1]; n[2]=wn[2];
                    }
                } else if (have_face_normal) {
                    n[0]=face_normal[0]; n[1]=face_normal[1]; n[2]=face_normal[2];
                }
                v[k].normal[0] = n[0]; v[k].normal[1] = n[1]; v[k].normal[2] = n[2];
                if (prim->triplanar) {
                    float an[3] = { fabsf(n[0]), fabsf(n[1]), fabsf(n[2]) };
                    if (an[1] >= an[0] && an[1] >= an[2]) {
                        v[k].uv[0] = wp[0]; v[k].uv[1] = wp[2];
                    } else if (an[0] >= an[2]) {
                        v[k].uv[0] = wp[2]; v[k].uv[1] = wp[1];
                    } else {
                        v[k].uv[0] = wp[0]; v[k].uv[1] = wp[1];
                    }
                } else if (prim->uvs) {
                    v[k].uv[0] = prim->uvs[vi*2]; v[k].uv[1] = prim->uvs[vi*2+1];
                } else {
                    v[k].uv[0] = 0; v[k].uv[1] = 0;
                }
                if (shader_mode == R3D_SHADER_SCROLL) {
                    v[k].uv[0] += r->shader_scroll_u;
                    v[k].uv[1] += r->shader_scroll_v;
                }
                if (shader_mode == R3D_SHADER_HIT_FX) {
                    /* Godot bullets/hit_fx.gdshader: unshaded texture mixed
                     * between original and inverted RGB by invert_strength.
                     * Textured primitives flip to the prebuilt inverted
                     * texture; untextured primitives invert base color. */
                    for (int c = 0; c < 3; c++) {
                        float base = prim->color[c] * tint[c];
                        if (base > 1.0f) base = 1.0f;
                        if (prim->texture == RENDERER2D_TEXTURE_INVALID) {
                            float inv = 1.0f - base;
                            base = base + (inv - base) * shader_invert;
                        }
                        v[k].color[c] = base;
                    }
                } else if (shader_mode == R3D_SHADER_UNLIT || prim->unlit) {
                    for (int c = 0; c < 3; c++) {
                        float base = prim->color[c] * tint[c];
                        v[k].color[c] = base > 1.0f ? 1.0f : base;
                    }
                } else {
                    float ndl = n[0]*r->light_dir[0] + n[1]*r->light_dir[1] + n[2]*r->light_dir[2];
                    if (ndl < 0) ndl = 0;
                    for (int c = 0; c < 3; c++) {
                        float shade = r->ambient[c] + r->light_color[c] * ndl;
                        v[k].color[c] = prim->color[c] * tint[c] * shade;
                        if (v[k].color[c] > 1.0f) v[k].color[c] = 1.0f;
                    }
                }
                v[k].color[3] = prim->color[3] * tint[3];
            }
            Renderer2DTexture tri_texture = prim->texture;
            if (shader_mode == R3D_SHADER_HIT_FX &&
                prim->inverted_texture != RENDERER2D_TEXTURE_INVALID &&
                shader_invert >= 0.5f)
                tri_texture = prim->inverted_texture;
            r3d_submit_triangle(r, v[0], v[1], v[2], tri_texture);
        }
    }
}

void renderer_3d_draw_model(Renderer3D *r, int model_id,
                            const float pos[3], const float rot_deg[3],
                            const float scale[3], const float tint[4]) {
    if (!r || model_id < 1 || model_id > r->model_count) return;
    R3DModel *model = &r->models[model_id - 1];
    Mat4 model_m = model_matrix_from_record(pos, rot_deg, scale);
    float sx = sqrtf(model_m.m[0]*model_m.m[0] + model_m.m[1]*model_m.m[1] + model_m.m[2]*model_m.m[2]);
    float sy = sqrtf(model_m.m[4]*model_m.m[4] + model_m.m[5]*model_m.m[5] + model_m.m[6]*model_m.m[6]);
    float sz = sqrtf(model_m.m[8]*model_m.m[8] + model_m.m[9]*model_m.m[9] + model_m.m[10]*model_m.m[10]);
    float max_scale = sx > sy ? sx : sy;
    if (sz > max_scale) max_scale = sz;
    float radius = model_cull_radius(model) * max_scale;
    renderer_3d_ensure_shadow_setup(r);
    bool main_visible = within_cull_volume(r, model_m.m[12], model_m.m[13],
                                           model_m.m[14], radius);
    bool shadow_visible = within_shadow_volume(r, model_m.m[12],
                                               model_m.m[13],
                                               model_m.m[14], radius);
    if (!main_visible && !shadow_visible) return;
    if (model->node_count > 0) {
        if (model->active_animation >= 0)
            r3d_model_evaluate_pose(model, model->animation_time);
        else if (model->skin_count > 0)
            r3d_model_evaluate_pose(model, 0);
    }
    if (r->gpu_available && r->gpu_active) {
        frame_queue_single(r, model_id - 1, 0, 0, &model_m, tint);
        return;
    }
    draw_model_instance(r, model, pos, rot_deg, scale, tint);
}
bool renderer_3d_draw_model_textured(Renderer3D *r, int model_id, int texture_id,
                                     const float pos[3], const float rot_deg[3],
                                     const float scale[3], const float tint[4],
                                     bool force_triplanar) {
    if (!r || model_id < 1 || model_id > r->model_count ||
        texture_id < 1 || texture_id > r->texture_count)
        return false;
    R3DModel *model = &r->models[model_id - 1];
    if (model->prim_count <= 0) return false;
    Mat4 model_m = model_matrix_from_record(pos, rot_deg, scale);
    float sx = sqrtf(model_m.m[0]*model_m.m[0] + model_m.m[1]*model_m.m[1] + model_m.m[2]*model_m.m[2]);
    float sy = sqrtf(model_m.m[4]*model_m.m[4] + model_m.m[5]*model_m.m[5] + model_m.m[6]*model_m.m[6]);
    float sz = sqrtf(model_m.m[8]*model_m.m[8] + model_m.m[9]*model_m.m[9] + model_m.m[10]*model_m.m[10]);
    float max_scale = sx > sy ? sx : sy;
    if (sz > max_scale) max_scale = sz;
    float radius = model_cull_radius(model) * max_scale;
    renderer_3d_ensure_shadow_setup(r);
    bool main_visible = within_cull_volume(r, model_m.m[12], model_m.m[13],
                                           model_m.m[14], radius);
    bool shadow_visible = within_shadow_volume(r, model_m.m[12],
                                               model_m.m[13],
                                               model_m.m[14], radius);
    if (!main_visible && !shadow_visible) return true;
    if (model->node_count > 0) {
        if (model->active_animation >= 0)
            r3d_model_evaluate_pose(model, model->animation_time);
        else if (model->skin_count > 0)
            r3d_model_evaluate_pose(model, 0);
    }
    if (r->gpu_available && r->gpu_active) {
        frame_queue_single(r, model_id - 1, texture_id,
                           force_triplanar ? 1 : 0, &model_m, tint);
        return true;
    }
    R3DTexture *tex = &r->textures[texture_id - 1];
    R3DModel temp = *model;
    R3DPrimitive single;
    R3DPrimitive *prims = NULL;
    if (model->prim_count == 1) {
        single = model->prims[0];
        single.texture = tex->texture;
        single.inverted_texture = RENDERER2D_TEXTURE_INVALID;
        single.gl_texture = tex->gl_texture;
        if (force_triplanar) single.triplanar = 1;
        temp.prims = &single;
    } else {
        prims = malloc((size_t)model->prim_count * sizeof(*prims));
        if (!prims) return false;
        memcpy(prims, model->prims, (size_t)model->prim_count * sizeof(*prims));
        for (int i = 0; i < model->prim_count; i++) {
            prims[i].texture = tex->texture;
            prims[i].inverted_texture = RENDERER2D_TEXTURE_INVALID;
            prims[i].gl_texture = tex->gl_texture;
            if (force_triplanar) prims[i].triplanar = 1;
        }
        temp.prims = prims;
    }
    draw_model_instance(r, &temp, pos, rot_deg, scale, tint);
    free(prims);
    return true;
}

static bool draw_model_batch_translated(Renderer3D *r, int model_id,
                                        int texture_id,
                                        const float *records, int count,
                                        const float offset[3],
                                        bool force_triplanar) {
    if (!r || model_id < 1 || model_id > r->model_count ||
        !records || count <= 0)
        return false;
    if (texture_id > 0 && (texture_id < 1 || texture_id > r->texture_count))
        return false;
    R3DModel *model = &r->models[model_id - 1];
    if (model->node_count > 0) {
        if (model->active_animation >= 0)
            r3d_model_evaluate_pose(model, model->animation_time);
        else if (model->skin_count > 0)
            r3d_model_evaluate_pose(model, 0);
    }
    if (r->gpu_available && r->gpu_active) {
        frame_queue_batch(r, model_id - 1, texture_id > 0 ? texture_id : 0,
                          force_triplanar ? 1 : 0, records, count, offset);
        return true;
    }
    float ox = offset ? offset[0] : 0.0f;
    float oy = offset ? offset[1] : 0.0f;
    float oz = offset ? offset[2] : 0.0f;
    for (int i = 0; i < count; i++) {
        const float *v = &records[(size_t)i * 13];
        float pos[3] = { v[0] + ox, v[1] + oy, v[2] + oz };
        float scale[3] = { v[3], v[4], v[5] };
        float rot[3] = { v[6], v[7], v[8] };
        float tint[4] = { v[9], v[10], v[11], v[12] };
        if (texture_id > 0) {
            if (!renderer_3d_draw_model_textured(r, model_id, texture_id,
                    pos, rot, scale, tint, force_triplanar))
                return false;
        } else {
            draw_model_instance(r, model, pos, rot, scale, tint);
        }
    }
    return true;
}

void renderer_3d_draw_model_batch(Renderer3D *r, int model_id,
                                  const float *records, int count) {
    (void)draw_model_batch_translated(r, model_id, 0, records, count, NULL, false);
}

void renderer_3d_draw_model_batch_offset(Renderer3D *r, int model_id,
                                         const float *records, int count,
                                         const float offset[3]) {
    (void)draw_model_batch_translated(r, model_id, 0, records, count, offset, false);
}

bool renderer_3d_draw_model_textured_batch(Renderer3D *r, int model_id,
                                            int texture_id,
                                            const float *records, int count,
                                            const float offset[3],
                                            bool force_triplanar) {
    if (!r || texture_id < 1 || texture_id > r->texture_count) return false;
    return draw_model_batch_translated(r, model_id, texture_id, records, count,
                                       offset, force_triplanar);
}

int renderer_3d_batch_cache_create(Renderer3D *r) {
    if (!r) return 0;
    int index = -1;
    for (int i = 0; i < r->batch_cache_count; i++) {
        if (!r->batch_caches[i].active) { index = i; break; }
    }
    if (index < 0) {
        if (r->batch_cache_count >= r->batch_cache_capacity) {
            int next_cap = r->batch_cache_capacity ? r->batch_cache_capacity * 2 : 8;
            R3DBatchCache *next = realloc(r->batch_caches,
                                          (size_t)next_cap * sizeof(*next));
            if (!next) return 0;
            memset(next + r->batch_cache_capacity, 0,
                   (size_t)(next_cap - r->batch_cache_capacity) * sizeof(*next));
            r->batch_caches = next;
            r->batch_cache_capacity = next_cap;
        }
        index = r->batch_cache_count++;
    }
    R3DBatchCache *cache = &r->batch_caches[index];
    memset(cache, 0, sizeof(*cache));
    cache->active = true;
    return index + 1;
}

typedef struct {
    uint64_t key;
    long long cx;
    long long cz;
    int index;
} R3DChunkSortItem;

static uint64_t r3d_spread_bits(uint32_t value) {
    uint64_t x = (uint64_t)value;
    x = (x | (x << 16)) & 0x0000FFFF0000FFFFULL;
    x = (x | (x << 8))  & 0x00FF00FF00FF00FFULL;
    x = (x | (x << 4))  & 0x0F0F0F0F0F0F0F0FULL;
    x = (x | (x << 2))  & 0x3333333333333333ULL;
    x = (x | (x << 1))  & 0x5555555555555555ULL;
    return x;
}

static uint64_t r3d_morton2d(uint32_t x, uint32_t z) {
    return r3d_spread_bits(x) | (r3d_spread_bits(z) << 1);
}

static int r3d_chunk_sort_cmp(const void *pa, const void *pb) {
    const R3DChunkSortItem *a = (const R3DChunkSortItem *)pa;
    const R3DChunkSortItem *b = (const R3DChunkSortItem *)pb;
    if (a->key != b->key) return a->key < b->key ? -1 : 1;
    return a->index < b->index ? -1 : (a->index > b->index ? 1 : 0);
}

static void clear_cache_chunks(Renderer3D *r, R3DBatchCache *cache) {
    if (!r || !cache) return;
    for (int i = 0; i < cache->chunk_count; i++) {
        if (cache->chunks[i].gl_query)
            r3d_gpu_delete_query(cache->chunks[i].gl_query);
    }
    free(cache->chunks);
    cache->chunks = NULL;
    cache->chunk_count = 0;
    cache->chunk_capacity = 0;
}

static bool append_cache_chunk(Renderer3D *r, R3DBatchCache *cache,
                               int start, int count) {
    if (!r || !cache || count <= 0) return false;
    if (cache->chunk_count >= cache->chunk_capacity) {
        int next_cap = cache->chunk_capacity ? cache->chunk_capacity * 2 : 16;
        R3DBatchChunk *next = realloc(cache->chunks,
                                      (size_t)next_cap * sizeof(*next));
        if (!next) return false;
        cache->chunks = next;
        cache->chunk_capacity = next_cap;
    }
    R3DBatchChunk *chunk = &cache->chunks[cache->chunk_count++];
    memset(chunk, 0, sizeof(*chunk));
    chunk->start = start;
    chunk->count = count;
    float min_x = 0, min_y = 0, min_z = 0;
    float max_x = 0, max_y = 0, max_z = 0;
    for (int k = 0; k < count; k++) {
        const float *m = &cache->matrices[(size_t)(start + k) * 20];
        float radius = cache->cull_radii[start + k];
        float x0 = m[12] - radius, x1 = m[12] + radius;
        float y0 = m[13] - radius, y1 = m[13] + radius;
        float z0 = m[14] - radius, z1 = m[14] + radius;
        if (k == 0) {
            min_x = x0; max_x = x1;
            min_y = y0; max_y = y1;
            min_z = z0; max_z = z1;
        } else {
            if (x0 < min_x) min_x = x0;
            if (x1 > max_x) max_x = x1;
            if (y0 < min_y) min_y = y0;
            if (y1 > max_y) max_y = y1;
            if (z0 < min_z) min_z = z0;
            if (z1 > max_z) max_z = z1;
        }
    }
    chunk->center[0] = (min_x + max_x) * 0.5f;
    chunk->center[1] = (min_y + max_y) * 0.5f;
    chunk->center[2] = (min_z + max_z) * 0.5f;
    chunk->half[0] = (max_x - min_x) * 0.5f;
    chunk->half[1] = (max_y - min_y) * 0.5f;
    chunk->half[2] = (max_z - min_z) * 0.5f;
    if (chunk->half[0] < 0.01f) chunk->half[0] = 0.01f;
    if (chunk->half[1] < 0.01f) chunk->half[1] = 0.01f;
    if (chunk->half[2] < 0.01f) chunk->half[2] = 0.01f;
    chunk->radius = sqrtf(chunk->half[0] * chunk->half[0] +
                          chunk->half[1] * chunk->half[1] +
                          chunk->half[2] * chunk->half[2]);
    return true;
}

static bool build_cache_chunks(Renderer3D *r, R3DBatchCache *cache) {
    if (!r || !cache || cache->count <= 0) return false;
    clear_cache_chunks(r, cache);
    float chunk_size = r->occlusion_chunk_size > 0.1f
        ? r->occlusion_chunk_size : 16.0f;
    int count = cache->count;
    R3DChunkSortItem *items = malloc((size_t)count * sizeof(*items));
    if (!items) return false;
    long long min_cx = 0, min_cz = 0;
    for (int i = 0; i < count; i++) {
        const float *m = &cache->matrices[(size_t)i * 20];
        long long cx = (long long)floorf(m[12] / chunk_size);
        long long cz = (long long)floorf(m[14] / chunk_size);
        items[i].cx = cx;
        items[i].cz = cz;
        items[i].index = i;
        if (i == 0 || cx < min_cx) min_cx = cx;
        if (i == 0 || cz < min_cz) min_cz = cz;
    }
    for (int i = 0; i < count; i++) {
        long long dx = items[i].cx - min_cx;
        long long dz = items[i].cz - min_cz;
        uint32_t ux = dx > 0xFFFFFFFFLL ? 0xFFFFFFFFu : (uint32_t)dx;
        uint32_t uz = dz > 0xFFFFFFFFLL ? 0xFFFFFFFFu : (uint32_t)dz;
        items[i].key = r3d_morton2d(ux, uz);
    }
    qsort(items, (size_t)count, sizeof(*items), r3d_chunk_sort_cmp);
    float *ordered_matrices = malloc((size_t)count * 20 * sizeof(float));
    float *ordered_radii = malloc((size_t)count * sizeof(float));
    if (!ordered_matrices || !ordered_radii) {
        free(items);
        free(ordered_matrices);
        free(ordered_radii);
        return false;
    }
    for (int i = 0; i < count; i++) {
        int src = items[i].index;
        memcpy(&ordered_matrices[(size_t)i * 20],
               &cache->matrices[(size_t)src * 20], 20 * sizeof(float));
        ordered_radii[i] = cache->cull_radii[src];
    }
    memcpy(cache->matrices, ordered_matrices,
           (size_t)count * 20 * sizeof(float));
    memcpy(cache->cull_radii, ordered_radii,
           (size_t)count * sizeof(float));
    free(ordered_matrices);
    free(ordered_radii);

    /* Count spatial grid cells first. Small/sparse batches keep one chunk per
     * grid cell so occluders and occludees in neighboring cells stay separate.
     * Large sparse batches merge Morton-consecutive cells toward ~128
     * instances per chunk so the per-frame query budget covers them. */
    int cell_count = 0;
    int position = 0;
    while (position < count) {
        long long cx = items[position].cx;
        long long cz = items[position].cz;
        position++;
        while (position < count &&
               items[position].cx == cx && items[position].cz == cz)
            position++;
        cell_count++;
    }
    const int cell_chunk_limit = 256;
    const int merge_target = 128;
    if (cell_count <= cell_chunk_limit) {
        position = 0;
        while (position < count) {
            long long cx = items[position].cx;
            long long cz = items[position].cz;
            int start = position;
            while (position < count &&
                   items[position].cx == cx && items[position].cz == cz)
                position++;
            if (!append_cache_chunk(r, cache, start, position - start)) {
                free(items);
                clear_cache_chunks(r, cache);
                return false;
            }
        }
    } else {
        int group_start = -1;
        position = 0;
        while (position < count) {
            long long cx = items[position].cx;
            long long cz = items[position].cz;
            int start = position;
            while (position < count &&
                   items[position].cx == cx && items[position].cz == cz)
                position++;
            int end = position;
            if (group_start < 0) {
                group_start = start;
            } else if (end - group_start > merge_target) {
                if (!append_cache_chunk(r, cache, group_start,
                                        start - group_start)) {
                    free(items);
                    clear_cache_chunks(r, cache);
                    return false;
                }
                group_start = start;
            }
        }
        if (group_start >= 0 &&
            !append_cache_chunk(r, cache, group_start, count - group_start)) {
            free(items);
            clear_cache_chunks(r, cache);
            return false;
        }
    }
    free(items);
    return true;
}

static void occlusion_candidate_push(Renderer3D *r, int cache_index,
                                     int chunk_index) {
    if (!r) return;
    if (r->occlusion_candidate_count >= r->occlusion_candidate_capacity) {
        int next_cap = r->occlusion_candidate_capacity
            ? r->occlusion_candidate_capacity * 2 : 64;
        R3DOcclusionCandidate *next = realloc(r->occlusion_candidates,
            (size_t)next_cap * sizeof(*next));
        if (!next) return;
        r->occlusion_candidates = next;
        r->occlusion_candidate_capacity = next_cap;
    }
    R3DOcclusionCandidate *c =
        &r->occlusion_candidates[r->occlusion_candidate_count++];
    c->cache_index = cache_index;
    c->chunk_index = chunk_index;
    c->last_query_frame = 0;
    c->importance = 0.0f;
    if (cache_index >= 0 && cache_index < r->batch_cache_count) {
        const R3DBatchCache *cache = &r->batch_caches[cache_index];
        if (cache->active && chunk_index >= 0 &&
            chunk_index < cache->chunk_count) {
            const R3DBatchChunk *chunk = &cache->chunks[chunk_index];
            c->last_query_frame = chunk->query_frame;
            float dx = chunk->center[0] - r->cam_eye[0];
            float dy = chunk->center[1] - r->cam_eye[1];
            float dz = chunk->center[2] - r->cam_eye[2];
            float dist = sqrtf(dx*dx + dy*dy + dz*dz);
            c->importance = chunk->radius /
                (dist + chunk->radius + 0.001f);
        }
    }
}

static void occlusion_drop_cache_candidates(Renderer3D *r, int cache_index) {
    if (!r || r->occlusion_candidate_count <= 0) return;
    int write = 0;
    for (int i = 0; i < r->occlusion_candidate_count; i++) {
        if (r->occlusion_candidates[i].cache_index == cache_index) continue;
        if (write != i)
            r->occlusion_candidates[write] = r->occlusion_candidates[i];
        write++;
    }
    r->occlusion_candidate_count = write;
}

static void occlusion_fallback_visible(Renderer3D *r) {
    if (!r) return;
    for (int i = 0; i < r->occlusion_candidate_count; i++) {
        const R3DOcclusionCandidate *candidate = &r->occlusion_candidates[i];
        if (candidate->cache_index < 0 ||
            candidate->cache_index >= r->batch_cache_count)
            continue;
        R3DBatchCache *cache = &r->batch_caches[candidate->cache_index];
        if (!cache->active || candidate->chunk_index < 0 ||
            candidate->chunk_index >= cache->chunk_count)
            continue;
        cache->chunks[candidate->chunk_index].occluded = false;
    }
}

bool renderer_3d_batch_cache_update(Renderer3D *r, int cache_id, int model_id,
                                    const float *records, int count,
                                    const float offset[3]) {
    if (!r || cache_id < 1 || cache_id > r->batch_cache_count ||
        model_id < 1 || model_id > r->model_count ||
        !records || count <= 0)
        return false;
    R3DBatchCache *cache = &r->batch_caches[cache_id - 1];
    if (!cache->active) return false;
    R3DModel *model = &r->models[model_id - 1];
    if (count > cache->record_capacity) {
        float *new_records = malloc((size_t)count * 13 * sizeof(float));
        float *new_matrices = malloc((size_t)count * 20 * sizeof(float));
        float *new_radii = malloc((size_t)count * sizeof(float));
        if (!new_records || !new_matrices || !new_radii) {
            free(new_records); free(new_matrices); free(new_radii);
            return false;
        }
        free(cache->records);
        free(cache->matrices);
        free(cache->cull_radii);
        cache->records = new_records;
        cache->matrices = new_matrices;
        cache->cull_radii = new_radii;
        cache->record_capacity = count;
    }
    memcpy(cache->records, records, (size_t)count * 13 * sizeof(float));
    cache->model_id = model_id;
    cache->count = count;
    cache->offset[0] = offset ? offset[0] : 0.0f;
    cache->offset[1] = offset ? offset[1] : 0.0f;
    cache->offset[2] = offset ? offset[2] : 0.0f;
    float base_radius = model_cull_radius(model);
    int tints_opaque = 1;
    int opaque_geometry = 1;
    for (int pi = 0; pi < model->prim_count; pi++) {
        const R3DPrimitive *prim = &model->prims[pi];
        if (prim->color[3] < 0.9999f) opaque_geometry = 0;
        if (prim->gl_texture && prim->texture_has_alpha) opaque_geometry = 0;
    }
    for (int i = 0; i < count; i++) {
        const float *v = &records[(size_t)i * 13];
        if (v[12] < 0.9999f) tints_opaque = 0;
        float pos[3] = { v[0] + cache->offset[0], v[1] + cache->offset[1],
                         v[2] + cache->offset[2] };
        float scale[3] = { v[3], v[4], v[5] };
        float rot[3] = { v[6], v[7], v[8] };
        float sx = fabsf(scale[0]), sy = fabsf(scale[1]), sz = fabsf(scale[2]);
        float max_scale = sx > sy ? sx : sy;
        if (sz > max_scale) max_scale = sz;
        cache->cull_radii[i] = base_radius * max_scale;
        Mat4 model_m = model_matrix_from_record(pos, rot, scale);
        float *dst = &cache->matrices[(size_t)i * 20];
        memcpy(dst, model_m.m, 16 * sizeof(float));
        dst[16] = v[9]; dst[17] = v[10]; dst[18] = v[11]; dst[19] = v[12];
    }
    cache->tints_opaque = tints_opaque;
    cache->opaque_geometry = opaque_geometry;
    occlusion_drop_cache_candidates(r, cache_id - 1);
    clear_cache_chunks(r, cache);
    if (opaque_geometry && tints_opaque)
        build_cache_chunks(r, cache);
    cache->gpu_dirty = true;
    return true;
}

static void cache_queue_shadow_commands(Renderer3D *r, R3DBatchCache *cache,
                                        int cache_id, int model_index,
                                        int texture_id, int force_triplanar) {
    renderer_3d_ensure_shadow_setup(r);
    if (!r->shadow_setup_active) return;
    if (cache->chunk_count > 0 && cache->opaque_geometry &&
        cache->tints_opaque) {
        for (int ci = 0; ci < cache->chunk_count; ci++) {
            R3DBatchChunk *chunk = &cache->chunks[ci];
            if (!within_shadow_volume(r, chunk->center[0], chunk->center[1],
                                      chunk->center[2], chunk->radius))
                continue;
            if (shadow_push_command(r, model_index, texture_id,
                                    force_triplanar, chunk->start * 20,
                                    chunk->count, cache_id, NULL))
                r->vis_shadow_chunks++;
        }
        return;
    }
    int visible = 0;
    for (int i = 0; i < cache->count; i++) {
        const float *m = &cache->matrices[(size_t)i * 20];
        if (within_shadow_volume(r, m[12], m[13], m[14],
                                 cache->cull_radii[i]))
            visible++;
    }
    if (visible <= 0) return;
    if (visible < cache->count) {
        int offset = shadow_reserve_instances(r, visible);
        if (offset < 0) return;
        int written = 0;
        for (int i = 0; i < cache->count; i++) {
            const float *m = &cache->matrices[(size_t)i * 20];
            if (!within_shadow_volume(r, m[12], m[13], m[14],
                                      cache->cull_radii[i]))
                continue;
            memcpy(&r->shadow_instances[offset + (size_t)written * 20],
                   m, 20 * sizeof(float));
            written++;
        }
        r->shadow_instance_count = offset + written * 20;
        if (!shadow_push_command(r, model_index, texture_id, force_triplanar,
                                 offset, written, 0, NULL))
            r->shadow_instance_count = offset;
    } else {
        shadow_push_command(r, model_index, texture_id, force_triplanar,
                            0, cache->count, cache_id, NULL);
    }
}

bool renderer_3d_batch_cache_opaque(Renderer3D *r, int cache_id,
                                    int texture_id) {
    if (!r || cache_id < 1 || cache_id > r->batch_cache_count)
        return false;
    if (texture_id < 0 || (texture_id > 0 && texture_id > r->texture_count))
        return false;
    if (r->custom_shader_id > 0) return false;
    const R3DBatchCache *cache = &r->batch_caches[cache_id - 1];
    if (!cache->active || !cache->opaque_geometry || !cache->tints_opaque)
        return false;
    if (texture_id > 0 && r->textures[texture_id - 1].has_alpha)
        return false;
    return true;
}

bool renderer_3d_batch_cache_draw(Renderer3D *r, int cache_id, int texture_id,
                                  bool force_triplanar) {
    if (!r || !r->active || cache_id < 1 || cache_id > r->batch_cache_count)
        return false;
    if (texture_id < 0 || (texture_id > 0 && texture_id > r->texture_count))
        return false;
    R3DBatchCache *cache = &r->batch_caches[cache_id - 1];
    if (!cache->active || cache->model_id < 1 || cache->model_id > r->model_count ||
        cache->count <= 0)
        return false;
    R3DModel *model = &r->models[cache->model_id - 1];
    if (model->prim_count <= 0) return false;
    if (model->node_count > 0) {
        if (model->active_animation >= 0)
            r3d_model_evaluate_pose(model, model->animation_time);
        else if (model->skin_count > 0)
            r3d_model_evaluate_pose(model, 0);
    }
    if (!(r->gpu_available && r->gpu_active)) {
        return draw_model_batch_translated(r, cache->model_id, texture_id,
                                           cache->records, cache->count,
                                           cache->offset, force_triplanar);
    }
    cache_queue_shadow_commands(r, cache, cache_id, cache->model_id - 1,
                                texture_id > 0 ? texture_id : 0,
                                force_triplanar ? 1 : 0);
    int override_alpha = texture_id > 0 &&
        r->textures[texture_id - 1].has_alpha;
    if (r->occlusion_frame_active && cache->chunk_count > 0 &&
        cache->opaque_geometry && cache->tints_opaque && !override_alpha &&
        r->custom_shader_id == 0) {
        for (int ci = 0; ci < cache->chunk_count; ci++) {
            R3DBatchChunk *chunk = &cache->chunks[ci];
            if (!within_cull_volume(r, chunk->center[0], chunk->center[1],
                                    chunk->center[2], chunk->radius))
                continue;
            if (chunk->occluded) {
                r->vis_chunks_skipped++;
            } else {
                if (!frame_push_command(r, cache->model_id - 1,
                                        texture_id > 0 ? texture_id : 0,
                                        force_triplanar ? 1 : 0,
                                        chunk->start * 20, chunk->count,
                                        cache_id, NULL))
                    return false;
            }
            occlusion_candidate_push(r, cache_id - 1, ci);
        }
        return true;
    }
    {
        int visible = 0;
        for (int i = 0; i < cache->count; i++) {
            const float *m = &cache->matrices[(size_t)i * 20];
            if (within_cull_volume(r, m[12], m[13], m[14], cache->cull_radii[i]))
                visible++;
        }
        if (visible <= 0) return true;
        if (visible < cache->count) {
            int offset = frame_reserve_instances(r, visible);
            if (offset < 0) return false;
            int written = 0;
            for (int i = 0; i < cache->count; i++) {
                const float *m = &cache->matrices[(size_t)i * 20];
                if (!within_cull_volume(r, m[12], m[13], m[14], cache->cull_radii[i]))
                    continue;
                memcpy(&r->frame_instances[offset + (size_t)written * 20],
                       m, 20 * sizeof(float));
                written++;
            }
            r->frame_instance_count = offset + written * 20;
            if (!frame_push_command(r, cache->model_id - 1,
                                    texture_id > 0 ? texture_id : 0,
                                    force_triplanar ? 1 : 0,
                                    offset, written, 0, NULL)) {
                r->frame_instance_count = offset;
                return false;
            }
            return true;
        }
    }
    return frame_push_command(r, cache->model_id - 1,
                              texture_id > 0 ? texture_id : 0,
                              force_triplanar ? 1 : 0,
                              0, cache->count, cache_id, NULL);
}

bool renderer_3d_batch_cache_draw_offset(Renderer3D *r, int cache_id,
                                         int texture_id, bool force_triplanar,
                                         const float offset[3]) {
    if (!r || !r->active || cache_id < 1 || cache_id > r->batch_cache_count)
        return false;
    if (!offset || (offset[0] == 0.0f && offset[1] == 0.0f &&
                    offset[2] == 0.0f))
        return renderer_3d_batch_cache_draw(r, cache_id, texture_id,
                                            force_triplanar);
    if (texture_id < 0 || (texture_id > 0 && texture_id > r->texture_count))
        return false;
    R3DBatchCache *cache = &r->batch_caches[cache_id - 1];
    if (!cache->active || cache->model_id < 1 ||
        cache->model_id > r->model_count || cache->count <= 0)
        return false;
    R3DModel *model = &r->models[cache->model_id - 1];
    if (model->prim_count <= 0) return false;
    if (model->node_count > 0) {
        if (model->active_animation >= 0)
            r3d_model_evaluate_pose(model, model->animation_time);
        else if (model->skin_count > 0)
            r3d_model_evaluate_pose(model, 0);
    }
    if (!(r->gpu_available && r->gpu_active)) {
        return draw_model_batch_translated(r, cache->model_id, texture_id,
                                           cache->records, cache->count,
                                           offset, force_triplanar);
    }
    renderer_3d_ensure_shadow_setup(r);
    if (r->shadow_setup_active) {
        shadow_push_command(r, cache->model_id - 1,
                            texture_id > 0 ? texture_id : 0,
                            force_triplanar ? 1 : 0, 0, cache->count,
                            cache_id, offset);
    }
    return frame_push_command(r, cache->model_id - 1,
                              texture_id > 0 ? texture_id : 0,
                              force_triplanar ? 1 : 0, 0, cache->count,
                              cache_id, offset);
}

int renderer_3d_draw_plan_create(Renderer3D *r, const int *entries,
                                 int entry_count) {
    if (!r || !entries || entry_count <= 0) return 0;
    int index = -1;
    for (int i = 0; i < r->draw_plan_count; i++) {
        if (!r->draw_plans[i].active) { index = i; break; }
    }
    if (index < 0) {
        if (r->draw_plan_count >= r->draw_plan_capacity) {
            int next_cap = r->draw_plan_capacity ? r->draw_plan_capacity * 2 : 8;
            R3DDrawPlan *next = realloc(r->draw_plans,
                                        (size_t)next_cap * sizeof(*next));
            if (!next) return 0;
            memset(next + r->draw_plan_capacity, 0,
                   (size_t)(next_cap - r->draw_plan_capacity) * sizeof(*next));
            r->draw_plans = next;
            r->draw_plan_capacity = next_cap;
        }
        index = r->draw_plan_count++;
    }
    R3DDrawPlan *plan = &r->draw_plans[index];
    plan->entries = calloc((size_t)entry_count, sizeof(*plan->entries));
    if (!plan->entries) return 0;
    for (int i = 0; i < entry_count; i++) {
        plan->entries[i].cache_id = entries[i * 3];
        plan->entries[i].texture_id = entries[i * 3 + 1];
        plan->entries[i].force_triplanar = entries[i * 3 + 2] != 0;
    }
    plan->count = entry_count;
    plan->active = true;
    return index + 1;
}

bool renderer_3d_draw_plan_draw(Renderer3D *r, int plan_id,
                                const float offset[3]) {
    if (!r || plan_id < 1 || plan_id > r->draw_plan_count) return false;
    R3DDrawPlan *plan = &r->draw_plans[plan_id - 1];
    if (!plan->active || plan->count <= 0) return false;
    bool ok = true;
    for (int i = 0; i < plan->count; i++) {
        const R3DDrawPlanEntry *e = &plan->entries[i];
        if (e->cache_id <= 0) continue;
        if (!renderer_3d_batch_cache_draw_offset(r, e->cache_id,
                e->texture_id, e->force_triplanar != 0, offset))
            ok = false;
    }
    return ok;
}

bool renderer_3d_draw_plan_free(Renderer3D *r, int plan_id) {
    if (!r || plan_id < 1 || plan_id > r->draw_plan_count) return false;
    R3DDrawPlan *plan = &r->draw_plans[plan_id - 1];
    if (!plan->active) return false;
    free(plan->entries);
    memset(plan, 0, sizeof(*plan));
    return true;
}

bool renderer_3d_batch_cache_free(Renderer3D *r, int cache_id) {
    if (!r || cache_id < 1 || cache_id > r->batch_cache_count) return false;
    R3DBatchCache *cache = &r->batch_caches[cache_id - 1];
    if (!cache->active) return false;
    occlusion_drop_cache_candidates(r, cache_id - 1);
    clear_cache_chunks(r, cache);
    if (cache->gl_vbo) r3d_gpu_delete_buffer(cache->gl_vbo);
    free(cache->records);
    free(cache->matrices);
    free(cache->cull_radii);
    memset(cache, 0, sizeof(*cache));
    return true;
}

static int tri_compare_depth(const void *a, const void *b) {
    float da = ((const R3DTri *)a)->depth;
    float db = ((const R3DTri *)b)->depth;
    return (da < db) ? -1 : (da > db) ? 1 : 0;
}

static bool batch_reserve(Renderer3D *r, int verts, int indices) {
    if (verts > r->batch_vert_cap) {
        int next = r->batch_vert_cap ? r->batch_vert_cap * 2 : 4096;
        while (next < verts) next *= 2;
        Renderer2DVertex *pv = realloc(r->batch_verts, (size_t)next * sizeof(*pv));
        if (!pv) return false;
        r->batch_verts = pv;
        r->batch_vert_cap = next;
    }
    if (indices > r->batch_index_cap) {
        int next = r->batch_index_cap ? r->batch_index_cap * 2 : 4096;
        while (next < indices) next *= 2;
        int *pi = realloc(r->batch_indices, (size_t)next * sizeof(*pi));
        if (!pi) return false;
        r->batch_indices = pi;
        r->batch_index_cap = next;
    }
    return true;
}

static uint8_t clamp_byte(float v) {
    if (v <= 0) return 0;
    if (v >= 1) return 255;
    return (uint8_t)(v * 255.0f + 0.5f);
}

static bool flush_commands_reserve(Renderer3D *r, int count) {
    if (count <= r->flush_command_capacity) return true;
    int next = r->flush_command_capacity ? r->flush_command_capacity : 64;
    while (next < count) next *= 2;
    R3DDrawCommand *next_commands = realloc(r->flush_commands,
                                           (size_t)next * sizeof(*next_commands));
    if (!next_commands) return false;
    r->flush_commands = next_commands;
    r->flush_command_capacity = next;
    return true;
}

static bool flush_instances_reserve(Renderer3D *r, int float_count) {
    if (float_count <= 0 || float_count <= r->flush_instance_capacity) return true;
    int next = r->flush_instance_capacity ? r->flush_instance_capacity : 512;
    while (next < float_count) next *= 2;
    float *next_instances = realloc(r->flush_instances,
                                    (size_t)next * sizeof(float));
    if (!next_instances) return false;
    r->flush_instances = next_instances;
    r->flush_instance_capacity = next;
    return true;
}

static bool command_model_opaque(const Renderer3D *r, const R3DDrawCommand *c) {
    if (!r || !c || c->model_index < 0 || c->model_index >= r->model_count)
        return false;
    if (c->custom_shader_id > 0) return false;
    const R3DModel *model = &r->models[c->model_index];
    for (int pi = 0; pi < model->prim_count; pi++) {
        const R3DPrimitive *prim = &model->prims[pi];
        if (prim->color[3] < 0.9999f) return false;
        if (c->texture_id > 0) {
            if (c->texture_id > r->texture_count) return false;
            if (r->textures[c->texture_id - 1].has_alpha) return false;
        } else if (prim->gl_texture && prim->texture_has_alpha) {
            return false;
        }
    }
    return true;
}

static bool command_is_opaque(const Renderer3D *r, const R3DDrawCommand *c) {
    if (!command_model_opaque(r, c)) return false;
    if (c->instance_count <= 0) return false;
    if (c->batch_cache > 0) {
        if (c->batch_cache > r->batch_cache_count) return false;
        const R3DBatchCache *cache = &r->batch_caches[c->batch_cache - 1];
        if (!cache->active || !cache->tints_opaque) return false;
        return true;
    }
    for (int i = 0; i < c->instance_count; i++) {
        int alpha_index = c->instance_offset + i * 20 + 19;
        if (alpha_index < 0 || alpha_index >= r->frame_instance_count)
            return false;
        if (r->frame_instances[alpha_index] < 0.9999f) return false;
    }
    return true;
}

static int command_compare_key(const R3DDrawCommand *a,
                               const R3DDrawCommand *b) {
#define R3D_CMP_INT(field) do {     if (a->field != b->field) return a->field < b->field ? -1 : 1; } while (0)
#define R3D_CMP_FLOAT(field) do {     if (a->field != b->field) return a->field < b->field ? -1 : 1; } while (0)
    R3D_CMP_INT(custom_shader_id);
    R3D_CMP_INT(shader_mode);
    R3D_CMP_FLOAT(shader_invert);
    R3D_CMP_FLOAT(scroll_u);
    R3D_CMP_FLOAT(scroll_v);
    R3D_CMP_INT(model_index);
    R3D_CMP_INT(texture_id);
    R3D_CMP_INT(force_triplanar);
    R3D_CMP_INT(batch_cache);
    R3D_CMP_FLOAT(offset[0]);
    R3D_CMP_FLOAT(offset[1]);
    R3D_CMP_FLOAT(offset[2]);
#undef R3D_CMP_INT
#undef R3D_CMP_FLOAT
    return 0;
}

static int command_qsort_compare(const void *pa, const void *pb) {
    const R3DDrawCommand *a = (const R3DDrawCommand *)pa;
    const R3DDrawCommand *b = (const R3DDrawCommand *)pb;
    int cmp = command_compare_key(a, b);
    if (cmp != 0) return cmp;
    if (a->batch_cache > 0 && b->batch_cache > 0 &&
        a->instance_offset != b->instance_offset)
        return a->instance_offset < b->instance_offset ? -1 : 1;
    return 0;
}

static bool command_merge_batch_cache(R3DDrawCommand *previous,
                                      const R3DDrawCommand *cmd) {
    if (!previous || !cmd || cmd->batch_cache <= 0 ||
        previous->batch_cache != cmd->batch_cache)
        return false;
    if (command_compare_key(previous, cmd) != 0) return false;
    if (previous->instance_offset + previous->instance_count * 20 !=
        cmd->instance_offset)
        return false;
    previous->instance_count += cmd->instance_count;
    return true;
}

static int renderer_3d_build_flush_commands(Renderer3D *r,
                                            int *out_instance_count) {
    *out_instance_count = 0;
    int original_count = r->draw_command_count;
    if (original_count <= 0) return 0;
    if (!flush_commands_reserve(r, original_count)) return 0;
    if (r->frame_instance_count > 0 &&
        !flush_instances_reserve(r, r->frame_instance_count))
        return 0;
    int out_count = 0;
    int out_instances = 0;
    int i = 0;
    while (i < original_count) {
        if (command_is_opaque(r, &r->draw_commands[i])) {
            int start = i;
            while (i < original_count &&
                   command_is_opaque(r, &r->draw_commands[i]))
                i++;
            int run_len = i - start;
            memcpy(&r->flush_commands[out_count], &r->draw_commands[start],
                   (size_t)run_len * sizeof(R3DDrawCommand));
            qsort(&r->flush_commands[out_count], (size_t)run_len,
                  sizeof(R3DDrawCommand), command_qsort_compare);
            int run_end = out_count + run_len;
            int write_index = out_count;
            for (int k = out_count; k < run_end; k++) {
                R3DDrawCommand cmd = r->flush_commands[k];
                if (cmd.batch_cache == 0) {
                    int floats = cmd.instance_count * 20;
                    if (out_instances + floats > r->frame_instance_count)
                        continue;
                    memcpy(&r->flush_instances[out_instances],
                           &r->frame_instances[cmd.instance_offset],
                           (size_t)floats * sizeof(float));
                    cmd.instance_offset = out_instances;
                    out_instances += floats;
                    if (write_index > out_count) {
                        R3DDrawCommand *previous =
                            &r->flush_commands[write_index - 1];
                        if (previous->batch_cache == 0 &&
                            command_compare_key(previous, &cmd) == 0 &&
                            previous->instance_offset +
                                previous->instance_count * 20 ==
                                cmd.instance_offset) {
                            previous->instance_count += cmd.instance_count;
                            continue;
                        }
                    }
                } else if (write_index > out_count &&
                           command_merge_batch_cache(
                               &r->flush_commands[write_index - 1], &cmd)) {
                    continue;
                }
                r->flush_commands[write_index++] = cmd;
            }
            out_count = write_index;
        } else {
            R3DDrawCommand cmd = r->draw_commands[i++];
            if (cmd.batch_cache == 0) {
                int floats = cmd.instance_count * 20;
                if (out_instances + floats > r->frame_instance_count)
                    continue;
                memcpy(&r->flush_instances[out_instances],
                       &r->frame_instances[cmd.instance_offset],
                       (size_t)floats * sizeof(float));
                cmd.instance_offset = out_instances;
                out_instances += floats;
            }
            r->flush_commands[out_count++] = cmd;
        }
    }
    *out_instance_count = out_instances;
    return out_count;
}

static bool shadow_flush_commands_reserve(Renderer3D *r, int count) {
    if (count <= r->shadow_flush_command_capacity) return true;
    int next = r->shadow_flush_command_capacity
        ? r->shadow_flush_command_capacity : 64;
    while (next < count) next *= 2;
    R3DDrawCommand *next_commands = realloc(r->shadow_flush_commands,
        (size_t)next * sizeof(*next_commands));
    if (!next_commands) return false;
    r->shadow_flush_commands = next_commands;
    r->shadow_flush_command_capacity = next;
    return true;
}

static bool shadow_flush_instances_reserve(Renderer3D *r, int float_count) {
    if (float_count <= 0 ||
        float_count <= r->shadow_flush_instance_capacity)
        return true;
    int next = r->shadow_flush_instance_capacity
        ? r->shadow_flush_instance_capacity : 512;
    while (next < float_count) next *= 2;
    float *next_instances = realloc(r->shadow_flush_instances,
                                    (size_t)next * sizeof(float));
    if (!next_instances) return false;
    r->shadow_flush_instances = next_instances;
    r->shadow_flush_instance_capacity = next;
    return true;
}

static int renderer_3d_build_shadow_flush_commands(Renderer3D *r,
                                                    int *out_instance_count) {
    *out_instance_count = 0;
    int original_count = r->shadow_command_count;
    if (original_count <= 0) return 0;
    if (!shadow_flush_commands_reserve(r, original_count)) return 0;
    if (r->shadow_instance_count > 0 &&
        !shadow_flush_instances_reserve(r, r->shadow_instance_count))
        return 0;
    memcpy(r->shadow_flush_commands, r->shadow_commands,
           (size_t)original_count * sizeof(R3DDrawCommand));
    qsort(r->shadow_flush_commands, (size_t)original_count,
          sizeof(R3DDrawCommand), command_qsort_compare);
    int out_count = 0;
    int out_instances = 0;
    for (int k = 0; k < original_count; k++) {
        R3DDrawCommand cmd = r->shadow_flush_commands[k];
        if (cmd.batch_cache == 0) {
            int floats = cmd.instance_count * 20;
            if (floats <= 0 ||
                out_instances + floats > r->shadow_instance_count)
                continue;
            memcpy(&r->shadow_flush_instances[out_instances],
                   &r->shadow_instances[cmd.instance_offset],
                   (size_t)floats * sizeof(float));
            cmd.instance_offset = out_instances;
            out_instances += floats;
            if (out_count > 0) {
                R3DDrawCommand *previous =
                    &r->shadow_flush_commands[out_count - 1];
                if (previous->batch_cache == 0 &&
                    command_compare_key(previous, &cmd) == 0 &&
                    previous->instance_offset +
                        previous->instance_count * 20 == cmd.instance_offset) {
                    previous->instance_count += cmd.instance_count;
                    continue;
                }
            }
        } else if (out_count > 0 &&
                   command_merge_batch_cache(
                       &r->shadow_flush_commands[out_count - 1], &cmd)) {
            continue;
        }
        r->shadow_flush_commands[out_count++] = cmd;
    }
    *out_instance_count = out_instances;
    return out_count;
}

static bool command_instance_source(Renderer3D *r, const R3DDrawCommand *c,
                                    unsigned int *vbo, int *offset) {
    if (c->batch_cache > 0) {
        if (c->batch_cache > r->batch_cache_count) return false;
        const R3DBatchCache *cache = &r->batch_caches[c->batch_cache - 1];
        if (!cache->active || cache->gl_vbo == 0 || cache->count <= 0)
            return false;
        *vbo = cache->gl_vbo;
        *offset = c->instance_offset;
        return true;
    }
    if (r->gpu_frame_instance_vbo == 0) return false;
    *vbo = r->gpu_frame_instance_vbo;
    *offset = c->instance_offset;
    return true;
}

static void renderer_3d_gpu_run_commands(Renderer3D *r) {
    int flush_instance_count = 0;
    int command_count = renderer_3d_build_flush_commands(r, &flush_instance_count);
    r->vis_main_commands = command_count;
    int occluded_chunks = 0;
    for (int ci = 0; ci < r->batch_cache_count; ci++) {
        const R3DBatchCache *cache = &r->batch_caches[ci];
        if (!cache->active || cache->chunk_count <= 0) continue;
        for (int k = 0; k < cache->chunk_count; k++)
            if (cache->chunks[k].occluded) occluded_chunks++;
    }
    r->vis_chunks_occluded = occluded_chunks;
    const R3DDrawCommand *commands = r->flush_commands;
    if (flush_instance_count > 0) {
        r3d_gpu_upload_instances(r, &r->gpu_frame_instance_vbo,
                                 &r->gpu_frame_instance_capacity,
                                 r->flush_instances, flush_instance_count);
    }
    for (int ci = 0; ci < r->batch_cache_count; ci++) {
        R3DBatchCache *cache = &r->batch_caches[ci];
        if (!cache->active || !cache->gpu_dirty || cache->count <= 0) continue;
        if (r3d_gpu_upload_instances(r, &cache->gl_vbo, &cache->gl_capacity,
                                     cache->matrices, cache->count * 20))
            cache->gpu_dirty = false;
    }
    int shadow_flush_instances = 0;
    int shadow_count = renderer_3d_build_shadow_flush_commands(
        r, &shadow_flush_instances);
    r->vis_shadow_commands = shadow_count;
    if (shadow_flush_instances > 0) {
        r3d_gpu_upload_instances(r, &r->gpu_shadow_instance_vbo,
                                 &r->gpu_shadow_instance_capacity,
                                 r->shadow_flush_instances,
                                 shadow_flush_instances);
    }
    renderer_3d_ensure_shadow_setup(r);
    if (r->shadow_setup_active && shadow_count > 0) {
        if (r3d_gpu_shadow_begin(r, &r->shadow_light_vp, r->shadow_map_size)) {
            for (int i = 0; i < shadow_count; i++) {
                const R3DDrawCommand *c = &r->shadow_flush_commands[i];
                R3DModel *model = &r->models[c->model_index];
                unsigned int vbo = 0;
                int offset = 0;
                if (c->batch_cache > 0) {
                    if (c->batch_cache > r->batch_cache_count) continue;
                    const R3DBatchCache *cache =
                        &r->batch_caches[c->batch_cache - 1];
                    if (!cache->active || cache->gl_vbo == 0 ||
                        cache->count <= 0)
                        continue;
                    vbo = cache->gl_vbo;
                    offset = c->instance_offset;
                } else {
                    if (r->gpu_shadow_instance_vbo == 0) continue;
                    vbo = r->gpu_shadow_instance_vbo;
                    offset = c->instance_offset;
                }
                r3d_gpu_shadow_draw_model(r, model, vbo, offset,
                                          c->instance_count, c->offset);
            }
            r3d_gpu_shadow_end(r);
        }
    }
    int first_nonopaque = command_count;
    for (int i = 0; i < command_count; i++) {
        if (!command_is_opaque(r, &commands[i])) {
            first_nonopaque = i;
            break;
        }
    }
    /* Query depth is clean immediately after the opaque prefix, before the
     * first non-opaque draw. Later draws can only add occluders, so chunks
     * hidden by the prefix remain hidden for the final frame. */
    int query_after = first_nonopaque - 1;
    bool query_safe = query_after >= 0;
    bool query_done = false;
    R3DShaderMode saved_mode = r->shader_mode;
    int saved_custom = r->custom_shader_id;
    float saved_invert = r->shader_invert;
    float saved_scroll_u = r->shader_scroll_u;
    float saved_scroll_v = r->shader_scroll_v;
    for (int i = 0; i < command_count; i++) {
        const R3DDrawCommand *c = &commands[i];
        R3DModel *model = &r->models[c->model_index];
        unsigned int gl_tex = 0;
        if (c->texture_id > 0 && c->texture_id <= r->texture_count)
            gl_tex = r->textures[c->texture_id - 1].gl_texture;
        r->shader_mode = c->shader_mode;
        r->custom_shader_id = c->custom_shader_id;
        r->shader_invert = c->shader_invert;
        r->shader_scroll_u = c->scroll_u;
        r->shader_scroll_v = c->scroll_v;
        unsigned int vbo = 0;
        int offset = 0;
        if (command_instance_source(r, c, &vbo, &offset))
            r3d_gpu_draw_model_instanced(r, model, vbo, offset, c->instance_count,
                gl_tex, c->force_triplanar, c->offset);
        if (r->occlusion_frame_active && query_safe && i == query_after) {
            r3d_gpu_issue_occlusion_queries(r);
            query_done = true;
        }
    }
    r->shader_mode = saved_mode;
    r->custom_shader_id = saved_custom;
    r->shader_invert = saved_invert;
    r->shader_scroll_u = saved_scroll_u;
    r->shader_scroll_v = saved_scroll_v;
    if (r->occlusion_frame_active) {
        if (!query_safe)
            occlusion_fallback_visible(r);
        else if (!query_done)
            r3d_gpu_issue_occlusion_queries(r);
    }
}

void renderer_3d_end(Renderer3D *r) {
    if (!r) return;
    if (r->gpu_available && r->gpu_active) {
        renderer_3d_gpu_run_commands(r);
        r3d_gpu_end(r);
        r->draw_command_count = 0;
        r->frame_instance_count = 0;
        r->active = false;
        return;
    }
    if (!r->active || !r->target || r->tri_count == 0) {
        r->active = false;
        return;
    }
    qsort(r->tris, (size_t)r->tri_count, sizeof(R3DTri), tri_compare_depth);
    float f = 1.0f / tanf(r->fov_rad * 0.5f);
    float aspect = (float)r->width / (float)(r->height > 0 ? r->height : 1);
    int run_vert_count = 0, run_index_count = 0;
    Renderer2DTexture run_texture = RENDERER2D_TEXTURE_INVALID;
    bool run_active = false;
    for (int i = 0; i < r->tri_count; i++) {
        const R3DTri *tri = &r->tris[i];
        if (run_active && tri->texture != run_texture) {
            renderer_2d_draw_triangles(r->target, run_texture, r->batch_verts,
                                       run_vert_count, r->batch_indices, run_index_count);
            run_vert_count = 0;
            run_index_count = 0;
        }
        run_active = true;
        run_texture = tri->texture;
        if (!batch_reserve(r, run_vert_count + 3, run_index_count + 3)) continue;
        for (int k = 0; k < 3; k++) {
            const R3DClipVertex *cv = &tri->v[k];
            float inv_z = 1.0f / (-cv->pos[2]);
            float ndc_x = (f / aspect) * cv->pos[0] * inv_z;
            float ndc_y = f * cv->pos[1] * inv_z;
            Renderer2DVertex *dv = &r->batch_verts[run_vert_count + k];
            dv->x = (float)r->view_x + (ndc_x * 0.5f + 0.5f) * (float)r->width;
            dv->y = (float)r->view_y + (1.0f - (ndc_y * 0.5f + 0.5f)) * (float)r->height;
            dv->u = cv->uv[0]; dv->v = cv->uv[1];
            dv->r = clamp_byte(cv->color[0]);
            dv->g = clamp_byte(cv->color[1]);
            dv->b = clamp_byte(cv->color[2]);
            dv->a = clamp_byte(cv->color[3]);
            r->batch_indices[run_index_count + k] = run_vert_count + k;
        }
        run_vert_count += 3;
        run_index_count += 3;
    }
    if (run_active && run_index_count > 0) {
        renderer_2d_draw_triangles(r->target, run_texture, r->batch_verts,
                                   run_vert_count, r->batch_indices, run_index_count);
    }
    r->active = false;
}
