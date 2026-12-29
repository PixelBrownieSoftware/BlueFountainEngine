#define _POSIX_C_SOURCE 200809L
#include "renderer_2d.h"
#include "file_times.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <errno.h>
#include <sys/stat.h>

#ifdef BFE_HAVE_SDL3
#ifdef _WIN32
typedef struct _stat64 beal_stat_struct;
#define bfe_image_stat(path, st) _stat64((path), (struct _stat64 *)(st))
#else
typedef struct stat beal_stat_struct;
#define bfe_image_stat(path, st) stat((path), (st))
#endif

static bool same_image_version(const beal_stat_struct *a,
                               const beal_stat_struct *b) {
    return a->st_dev == b->st_dev && a->st_ino == b->st_ino &&
           a->st_size == b->st_size &&
           BEAL_STAT_MTIME(a).tv_sec == BEAL_STAT_MTIME(b).tv_sec &&
           BEAL_STAT_MTIME(a).tv_nsec == BEAL_STAT_MTIME(b).tv_nsec &&
           BEAL_STAT_CTIME(a).tv_sec == BEAL_STAT_CTIME(b).tv_sec &&
           BEAL_STAT_CTIME(a).tv_nsec == BEAL_STAT_CTIME(b).tv_nsec;
}
#endif

#ifdef BFE_HAVE_SDL3
#include <SDL3/SDL.h>
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#ifdef BFE_HAVE_TTF
#include <SDL3_ttf/SDL_ttf.h>
#endif
#endif

/*
 * RENDERER_2D.C
 *
 * Minimal pluggable 2D renderer backend.
 *
 * C owns the graphics API (SDL3). BEAL owns the camera — it's just math.
 * When BFE_HAVE_SDL3 is defined, the SDL3 backend is compiled.
 * Otherwise, a stub backend is used so the engine builds headless without SDL3.
 */

/* ============================ EMBEDDED 8x8 BITMAP FONT ============================ */

#ifdef BFE_HAVE_SDL3
#define FONT_FIRST_CHAR 32
#define FONT_LAST_CHAR  126
#define FONT_CHAR_COUNT (FONT_LAST_CHAR - FONT_FIRST_CHAR + 1)
#define FONT_W 8
#define FONT_H 8

/* 8x8 bitmap font for printable ASCII (32-126).
 * Each character is 8 bytes, one byte per row, MSB = leftmost pixel. */
static const unsigned char font_8x8[FONT_CHAR_COUNT][FONT_H] = {
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00}, // 32 space
    {0x00,0x00,0x30,0x30,0x00,0x30,0x30,0x00}, // 33 !
    {0x00,0x36,0x36,0x00,0x00,0x00,0x00,0x00}, // 34 "
    {0x00,0x00,0x6C,0xFE,0x6C,0xFE,0x6C,0x00}, // 35 #
    {0x00,0x18,0x3C,0xE7,0xC3,0xC3,0xE7,0x00}, // 36 $
    {0x00,0x00,0xC3,0xE7,0xFF,0xE7,0xC3,0x00}, // 37 %
    {0x00,0x00,0x7E,0xC3,0xC3,0x7E,0x00,0x00}, // 38 &
    {0x00,0x00,0x30,0x30,0x00,0x00,0x00,0x00}, // 39 '
    {0x00,0x00,0xC0,0xE0,0x70,0x38,0x1C,0x00}, // 40 (
    {0x00,0x00,0x07,0x1E,0x3C,0x78,0xF0,0x00}, // 41 )
    {0x00,0x00,0x66,0x3C,0xFF,0x3C,0x66,0x00}, // 42 *
    {0x00,0x00,0x18,0x18,0x7E,0x18,0x18,0x00}, // 43 +
    {0x00,0x00,0x00,0x00,0x00,0x30,0x30,0x00}, // 44 ,
    {0x00,0x00,0x18,0x18,0x18,0x18,0x00,0x00}, // 45 -
    {0x00,0x00,0x00,0x00,0x00,0x60,0x60,0x00}, // 46 .
    {0x00,0x00,0x06,0x0C,0x18,0x30,0x60,0x00}, // 47 /
    {0x00,0x00,0x7E,0xC3,0xDB,0xDB,0xC3,0x7E}, // 48 0
    {0x00,0x00,0x18,0x38,0x18,0x18,0x18,0x00}, // 49 1
    {0x00,0x00,0x7E,0xC3,0x06,0x3C,0xC0,0x7E}, // 50 2
    {0x00,0x00,0x7E,0xC3,0x06,0x0E,0xC3,0x7E}, // 51 3
    {0x00,0x00,0x0E,0x1E,0x3E,0x6E,0xFE,0x06}, // 52 4
    {0x00,0x00,0xFE,0xC0,0xF8,0x06,0xC3,0x7E}, // 53 5
    {0x00,0x00,0x3C,0x60,0xF0,0xDB,0xC3,0x7E}, // 54 6
    {0x00,0x00,0xFE,0x06,0x0C,0x18,0x30,0x00}, // 55 7
    {0x00,0x00,0x7E,0xC3,0xFE,0xC3,0xC3,0x7E}, // 56 8
    {0x00,0x00,0x7E,0xC3,0xF7,0x03,0xC3,0x7E}, // 57 9
    {0x00,0x00,0x00,0x00,0x66,0x66,0x00,0x00}, // 58 :
    {0x00,0x00,0x00,0x00,0x66,0x66,0x00,0x00}, // 59 ;
    {0x00,0x00,0x18,0x3C,0x66,0xC3,0x00,0x00}, // 60 <
    {0x00,0x00,0x3C,0x3C,0x3C,0x3C,0x00,0x00}, // 61 =
    {0x00,0x00,0x00,0x00,0xC3,0x66,0x3C,0x18}, // 62 >
    {0x00,0x00,0x7E,0xC3,0x06,0x0C,0x18,0x00}, // 63 ?
    {0x00,0x00,0x7E,0xC3,0xDB,0xDB,0xFB,0x7E}, // 64 @
    {0x00,0x00,0x7E,0xC3,0xC3,0xFF,0xC3,0x00}, // 65 A
    {0x00,0x00,0xFE,0xC3,0xFE,0xC3,0xFE,0x00}, // 66 B
    {0x00,0x00,0x3C,0x66,0xC0,0x66,0x3C,0x00}, // 67 C
    {0x00,0x00,0xFC,0x66,0xC3,0x66,0xFC,0x00}, // 68 D
    {0x00,0x00,0xFE,0xC0,0xFC,0xC0,0xFE,0x00}, // 69 E
    {0x00,0x00,0xFE,0xC0,0xFC,0xC0,0xC0,0x00}, // 70 F
    {0x00,0x00,0x3C,0x66,0xC0,0xD6,0x66,0x3C}, // 71 G
    {0x00,0x00,0xC3,0xC3,0xFE,0xC3,0xC3,0x00}, // 72 H
    {0x00,0x00,0x7E,0x18,0x18,0x18,0x7E,0x00}, // 73 I
    {0x00,0x00,0x1C,0x30,0x60,0x60,0xFF,0x00}, // 74 J
    {0x00,0x00,0xC3,0xE7,0xFF,0xDB,0xC3,0x00}, // 75 K
    {0x00,0x00,0xC0,0xC0,0xC0,0xC0,0xFE,0x00}, // 76 L
    {0x00,0x00,0xC3,0xDB,0xFF,0xFF,0xC3,0x00}, // 77 M
    {0x00,0x00,0xC3,0xE7,0xFF,0xC3,0xC3,0x00}, // 78 N
    {0x00,0x00,0x7E,0xC3,0xC3,0xC3,0x7E,0x00}, // 79 O
    {0x00,0x00,0xFE,0xC3,0xFE,0xC0,0xC0,0x00}, // 80 P
    {0x00,0x00,0x7E,0xC3,0xC3,0xDB,0x66,0x7E}, // 81 Q
    {0x00,0x00,0xFE,0xC3,0xFE,0xDB,0xC3,0x00}, // 82 R
    {0x00,0x00,0x7E,0xC0,0x7C,0x03,0xC3,0x7E}, // 83 S
    {0x00,0x00,0xFE,0x18,0x18,0x18,0x18,0x00}, // 84 T
    {0x00,0x00,0xC3,0xC3,0xC3,0xC3,0x7E,0x00}, // 85 U
    {0x00,0x00,0xC3,0xC3,0xC3,0x66,0x3C,0x00}, // 86 V
    {0x00,0x00,0xC3,0xC3,0xDB,0xDB,0x7E,0x00}, // 87 W
    {0x00,0x00,0xC3,0x66,0x3C,0x66,0xC3,0x00}, // 88 X
    {0x00,0x00,0xC3,0x66,0x3C,0x18,0x18,0x00}, // 89 Y
    {0x00,0x00,0xFE,0x86,0x0C,0x30,0xFE,0x00}, // 90 Z
    {0x00,0x00,0x7E,0x66,0x66,0x66,0x7E,0x00}, // 91 [
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00}, // 92 backslash
    {0x00,0x00,0x3C,0x66,0x66,0x66,0x3C,0x00}, // 93 ]
    {0x00,0x00,0x18,0x0C,0x18,0x30,0x18,0x00}, // 94 ^
    {0x00,0x00,0x00,0x00,0x00,0x00,0xFF,0x00}, // 95 _
    {0x00,0x00,0x00,0x00,0x06,0x0C,0x00,0x00}, // 96 `
    {0x00,0x00,0x7C,0xC6,0xFE,0x06,0xFE,0x00}, // 97 a
    {0x00,0x00,0xC0,0xC0,0xFC,0xC6,0xFC,0x00}, // 98 b
    {0x00,0x00,0x00,0x00,0x7C,0xC6,0xC6,0x00}, // 99 c
    {0x00,0x00,0x06,0x06,0xFE,0xC6,0xFE,0x00}, // 100 d
    {0x00,0x00,0x00,0x00,0x7C,0xC0,0x7C,0x00}, // 101 e
    {0x00,0x00,0x1C,0x30,0xFC,0x30,0x30,0x00}, // 102 f
    {0x00,0x00,0x06,0x06,0xFE,0x06,0xFE,0x00}, // 103 g
    {0x00,0x00,0xC0,0xC0,0xFE,0xC6,0xFE,0x00}, // 104 h
    {0x00,0x00,0x18,0x00,0x38,0x18,0x18,0x00}, // 105 i
    {0x00,0x00,0x30,0x00,0x30,0x30,0xFC,0x00}, // 106 j
    {0x00,0x00,0xC0,0xC0,0xD6,0xFE,0xC6,0x00}, // 107 k
    {0x00,0x00,0x18,0x18,0x18,0x18,0x18,0x00}, // 108 l
    {0x00,0x00,0x00,0x00,0xFE,0xC6,0xFE,0x00}, // 109 m
    {0x00,0x00,0x00,0x00,0xFE,0xC6,0xFE,0x00}, // 110 n
    {0x00,0x00,0x00,0x00,0x7C,0xC6,0x7C,0x00}, // 111 o
    {0x00,0x00,0x00,0x00,0xFE,0xC6,0xFE,0x00}, // 112 p
    {0x00,0x00,0x00,0x00,0x7C,0xC6,0x7C,0x00}, // 113 q
    {0x00,0x00,0x00,0x00,0xFE,0xC0,0xC0,0x00}, // 114 r
    {0x00,0x00,0x7C,0xC0,0x7C,0x06,0xC6,0x7C}, // 115 s
    {0x00,0x00,0x18,0x30,0xFC,0x30,0x30,0x00}, // 116 t
    {0x00,0x00,0x00,0x00,0xC6,0xC6,0xFE,0x00}, // 117 u
    {0x00,0x00,0x00,0x00,0xC6,0xC6,0x3C,0x00}, // 118 v
    {0x00,0x00,0x00,0x00,0xC6,0xD6,0x7C,0x00}, // 119 w
    {0x00,0x00,0x00,0x00,0xC6,0x6C,0x38,0x00}, // 120 x
    {0x00,0x00,0x00,0x00,0xC6,0x66,0xFC,0x00}, // 121 y
    {0x00,0x00,0xFE,0x86,0x0C,0x18,0xFE,0x00}, // 122 z
    {0x00,0x00,0x38,0x6C,0x66,0x66,0x38,0x00}, // 123 {
    {0x00,0x00,0x18,0x18,0x18,0x18,0x18,0x00}, // 124 |
    {0x00,0x00,0x1C,0x36,0x66,0x66,0x1C,0x00}, // 125 }
    {0x00,0x00,0x38,0x6C,0x0C,0x18,0x30,0x00}, // 126 ~
};
#endif


#define RENDERER2D_INITIAL_TEXTURES 64
#define RENDERER2D_TEXT_CACHE_SIZE 256
#define RENDERER2D_TEXT_CACHE_BUCKETS 256
#define RENDERER2D_MEASURE_CACHE_SIZE 512
#define RENDERER2D_MEASURE_CACHE_BUCKETS 512

#ifdef BFE_HAVE_SDL3
typedef struct {
    char *text;
    size_t length;
    uint64_t hash;
    SDL_Texture *texture;
    int width;
    int height;
    int outline_px;
    uint64_t last_used;
    void *font;
    uint16_t next;
} RendererTextCacheEntry;
typedef struct {
    char *text;
    size_t length;
    uint64_t hash;
    int width;
    int height;
    uint64_t last_used;
    void *font;
    uint16_t next;
} RendererTextMeasureEntry;

typedef enum {
    R2D_BATCH_RECT = 0,
    R2D_BATCH_LINE,
    R2D_BATCH_TEXT,
    R2D_BATCH_TEXTURE,
    R2D_BATCH_TEXTURE_REGION
} Renderer2DBatchKind;

typedef struct {
    Renderer2DBatchKind kind;
    float x, y, w, h;
    float x2, y2;
    float sx, sy, sw, sh;
    float rotation, scale_x, scale_y, thickness;
    uint8_t r, g, b, a;
    bool filled;
    bool flip_x, flip_y;
    Renderer2DTexture texture_handle;
    SDL_Texture *texture;
} Renderer2DBatchCommand;

typedef struct {
    char *path;
    beal_stat_struct version;
    uint64_t palette_hash;
    unsigned int palette_count;
    uint32_t refs;
    bool cacheable;
} RendererTextureMeta;

#ifdef BFE_HAVE_TTF
#define RENDERER2D_ASCII_FIRST 32
#define RENDERER2D_ASCII_LAST 126
#define RENDERER2D_ASCII_COUNT (RENDERER2D_ASCII_LAST - RENDERER2D_ASCII_FIRST + 1)
#define RENDERER2D_GLYPH_ATLAS_MAX 4
typedef struct {
    int x, y, w, h;
    int advance;
    int layout_w;
} RendererGlyphEntry;
typedef struct {
    TTF_Font *render_font;
    int outline_px;
    SDL_Texture *texture;
    int tex_w, tex_h, line_h;
    RendererGlyphEntry glyphs[RENDERER2D_ASCII_COUNT];
    RendererGlyphEntry fill_glyphs[RENDERER2D_ASCII_COUNT];
    int16_t *kerning;
    bool has_fill;
    bool ready;
} RendererGlyphAtlas;
#endif
#endif

struct Renderer2D {
    bool available;
    int width;
    int height;
    bool vsync_enabled;
    char title[256];
#ifdef BFE_HAVE_SDL3
    SDL_Window *window;
    SDL_Renderer *renderer;
    SDL_Texture **textures;
    RendererTextureMeta *texture_meta;
    uint32_t texture_count;
    uint32_t texture_capacity;
    Renderer2DTexture font_texture;
    SDL_Texture *size_cache_tex;
    float size_cache_w, size_cache_h;
    SDL_Texture *scale_cache_tex;
    SDL_ScaleMode scale_cache_mode;
    SDL_Cursor *cursors[RENDERER2D_CURSOR_COUNT];
    int active_cursor;
#ifdef BFE_HAVE_TTF
    TTF_Font *default_font;
    TTF_Font *font;
    TTF_Font *font_stack[8];
    int font_stack_depth;
    TTF_Font *outline_font;
    TTF_Font *outline_font_source;
    int outline_font_px;
    char default_font_path[512];
    char custom_font_path[512];
    RendererTextCacheEntry text_cache[RENDERER2D_TEXT_CACHE_SIZE];
    uint16_t text_cache_buckets[RENDERER2D_TEXT_CACHE_BUCKETS];
    uint16_t text_cache_count;
    uint16_t text_cache_last;
    uint64_t text_cache_clock;
    RendererTextMeasureEntry measure_cache[RENDERER2D_MEASURE_CACHE_SIZE];
    uint16_t measure_cache_buckets[RENDERER2D_MEASURE_CACHE_BUCKETS];
    uint16_t measure_cache_count;
    uint16_t measure_cache_last;
    uint64_t measure_cache_clock;
    RendererGlyphAtlas glyph_atlases[RENDERER2D_GLYPH_ATLAS_MAX];
    int glyph_atlas_count;
#endif
    Renderer2DBatchCommand *batch_commands;
    size_t batch_command_count;
    size_t batch_command_capacity;
    bool batch_active;
    SDL_Vertex *batch_vertices;
    int batch_vertex_count;
    int batch_vertex_capacity;
    int *batch_indices;
    int batch_index_count;
    int batch_index_capacity;
    SDL_Texture *batch_geom_texture;
#endif
};

#ifdef BFE_HAVE_SDL3
static void sdl_auto_flush(Renderer2D *r);
static bool sdl_batch_flush(Renderer2D *r);
static bool sdl_batch_flush_geometry(Renderer2D *r);
static bool sdl_batch_reserve_vertices(Renderer2D *r, int extra_vertices,
                                       int extra_indices);
static bool sdl_batch_set_texture(Renderer2D *r, SDL_Texture *texture);
static bool sdl_batch_emit_quad(Renderer2D *r, SDL_Texture *texture,
                                float x, float y, float w, float h,
                                float u0, float v0, float u1, float v1,
                                uint8_t red, uint8_t green, uint8_t blue,
                                uint8_t alpha);
static bool sdl_batch_emit_line_quad(Renderer2D *r, float x1, float y1,
                                     float x2, float y2, float thickness,
                                     uint8_t red, uint8_t green, uint8_t blue,
                                     uint8_t alpha);
static bool sdl_texture_size_cached(Renderer2D *r, SDL_Texture *tex,
                                    float *width, float *height);
static bool sdl_set_scale_mode_cached(Renderer2D *r, SDL_Texture *tex,
                                      SDL_ScaleMode mode);
static bool sdl_geom_emit_quad_points(Renderer2D *r, SDL_Texture *texture,
                                      const SDL_FPoint p[4],
                                      float u0, float v0, float u1, float v1,
                                      uint8_t red, uint8_t green, uint8_t blue,
                                      uint8_t alpha);
static bool sdl_draw_texture(Renderer2D *r, Renderer2DTexture texture,
                             float x, float y, float w, float h,
                             float rotation, float scale_x, float scale_y);
static bool sdl_draw_texture_region(Renderer2D *r, Renderer2DTexture texture,
                                    float sx, float sy, float sw, float sh,
                                    float x, float y, float w, float h,
                                    bool flip_x, bool flip_y, float rotation);
#ifdef BFE_HAVE_TTF
static void sdl_glyph_atlases_clear(Renderer2D *r);
static TTF_Font *sdl_outline_font(Renderer2D *r, int outline_px);
static bool sdl_draw_text_atlas(Renderer2D *r, const char *text,
                                float x, float y, uint8_t red, uint8_t green,
                                uint8_t blue, uint8_t alpha, float scale);
static bool sdl_draw_text_outlined_atlas(Renderer2D *r, const char *text,
                                         float x, float y, uint8_t red,
                                         uint8_t green, uint8_t blue,
                                         uint8_t alpha, uint8_t outline_red,
                                         uint8_t outline_green,
                                         uint8_t outline_blue,
                                         uint8_t outline_alpha, int outline_px,
                                         float scale);
#endif
#endif

/* ============================ STUB BACKEND ============================ */

#ifndef BFE_HAVE_SDL3

static Renderer2D *stub_create(void) {
    Renderer2D *r = calloc(1, sizeof(*r));
    if (!r) return NULL;
    r->available = false;
    return r;
}

static void stub_destroy(Renderer2D **r) {
    if (r && *r) { free(*r); *r = NULL; }
}

static bool stub_init(Renderer2D *r, int width, int height, const char *title) {
    (void)r; (void)width; (void)height; (void)title;
    return false;
}

static void stub_shutdown(Renderer2D *r) { (void)r; }

static bool stub_begin_frame(Renderer2D *r) { (void)r; return false; }
static bool stub_end_frame(Renderer2D *r) { (void)r; return false; }
static bool stub_present(Renderer2D *r) { (void)r; return false; }
static bool stub_clear(Renderer2D *r, uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha) {
    (void)r; (void)red; (void)green; (void)blue; (void)alpha;
    return false;
}

static Renderer2DTexture stub_load_texture(Renderer2D *r, const char *path) {
    (void)r; (void)path;
    return RENDERER2D_TEXTURE_INVALID;
}

static void stub_free_texture(Renderer2D *r, Renderer2DTexture texture) {
    (void)r; (void)texture;
}

static Renderer2DTexture stub_create_texture_rgba(Renderer2D *r, const uint8_t *pixels,
                                                  int width, int height) {
    (void)r; (void)pixels; (void)width; (void)height;
    return RENDERER2D_TEXTURE_INVALID;
}

static Renderer2DTexture stub_load_rgba_texture(Renderer2D *r, uint8_t *pixels,
                                                int width, int height,
                                                const Renderer2DColorSwap *swaps,
                                                unsigned int count) {
    (void)r; (void)pixels; (void)width; (void)height;
    (void)swaps; (void)count;
    return RENDERER2D_TEXTURE_INVALID;
}

static bool stub_draw_triangles(Renderer2D *r, Renderer2DTexture texture,
                                const Renderer2DVertex *vertices, int vertex_count,
                                const int *indices, int index_count) {
    (void)r; (void)texture; (void)vertices; (void)vertex_count;
    (void)indices; (void)index_count;
    return false;
}

static bool stub_draw_texture(Renderer2D *r, Renderer2DTexture texture,
                              float x, float y, float w, float h,
                              float rotation, float scale_x, float scale_y) {
    (void)r; (void)texture; (void)x; (void)y; (void)w; (void)h;
    (void)rotation; (void)scale_x; (void)scale_y;
    return false;
}

static bool stub_draw_text_outlined(Renderer2D *r, Renderer2DTexture font,
                                    const char *text, float x, float y,
                                    uint8_t red, uint8_t green, uint8_t blue,
                                    uint8_t alpha,
                                    uint8_t outline_red, uint8_t outline_green,
                                    uint8_t outline_blue, uint8_t outline_alpha,
                                    float outline_px, float scale) {
    (void)r; (void)font; (void)text; (void)x; (void)y;
    (void)red; (void)green; (void)blue; (void)alpha; (void)outline_px;
    (void)outline_red; (void)outline_green; (void)outline_blue;
    (void)outline_alpha; (void)scale;
    return false;
}

static bool stub_batch_begin(Renderer2D *r) { (void)r; return false; }
static bool stub_batch_rect(Renderer2D *r, float x, float y, float w, float h,
                            uint8_t red, uint8_t green, uint8_t blue,
                            uint8_t alpha, bool filled) {
    (void)r; (void)x; (void)y; (void)w; (void)h;
    (void)red; (void)green; (void)blue; (void)alpha; (void)filled;
    return false;
}
static bool stub_batch_line(Renderer2D *r, float x1, float y1, float x2, float y2,
                            uint8_t red, uint8_t green, uint8_t blue,
                            uint8_t alpha, float thickness) {
    (void)r; (void)x1; (void)y1; (void)x2; (void)y2;
    (void)red; (void)green; (void)blue; (void)alpha; (void)thickness;
    return false;
}
static bool stub_batch_text(Renderer2D *r, Renderer2DTexture font,
                            const char *text, float x, float y,
                            uint8_t red, uint8_t green, uint8_t blue,
                            uint8_t alpha, float scale) {
    (void)r; (void)font; (void)text; (void)x; (void)y;
    (void)red; (void)green; (void)blue; (void)alpha; (void)scale;
    return false;
}
static bool stub_batch_texture(Renderer2D *r, Renderer2DTexture texture,
                               float x, float y, float w, float h,
                               float rotation, float scale_x, float scale_y) {
    (void)r; (void)texture; (void)x; (void)y; (void)w; (void)h;
    (void)rotation; (void)scale_x; (void)scale_y;
    return false;
}
static bool stub_batch_texture_region(Renderer2D *r, Renderer2DTexture texture,
                                      float sx, float sy, float sw, float sh,
                                      float x, float y, float w, float h,
                                      bool flip_x, bool flip_y, float rotation) {
    (void)r; (void)texture; (void)sx; (void)sy; (void)sw; (void)sh;
    (void)x; (void)y; (void)w; (void)h; (void)flip_x; (void)flip_y;
    (void)rotation;
    return false;
}
static bool stub_batch_flush(Renderer2D *r) { (void)r; return false; }

static bool stub_draw_rect(Renderer2D *r, float x, float y, float w, float h,
                           uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha,
                           bool filled) {
    (void)r; (void)x; (void)y; (void)w; (void)h;
    (void)red; (void)green; (void)blue; (void)alpha; (void)filled;
    return false;
}

static bool stub_draw_line(Renderer2D *r, float x1, float y1, float x2, float y2,
                           float thickness,
                           uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha) {
    (void)r; (void)x1; (void)y1; (void)x2; (void)y2;
    (void)thickness; (void)red; (void)green; (void)blue; (void)alpha;
    return false;
}

static void stub_size(Renderer2D *r, int *width, int *height) {
    if (width) *width = 0;
    if (height) *height = 0;
    (void)r;
}

static bool stub_set_size(Renderer2D *r, int width, int height) {
    (void)r; (void)width; (void)height;
    return false;
}

static bool stub_set_window_mode(Renderer2D *r, Renderer2DWindowMode mode) {
    (void)r; (void)mode;
    return false;
}

static Renderer2DWindowMode stub_window_mode(Renderer2D *r) {
    (void)r;
    return RENDERER2D_WINDOW_WINDOWED;
}

static bool stub_set_vsync(Renderer2D *r, bool enabled) {
    (void)r; (void)enabled;
    return false;
}

static bool stub_set_text_input(Renderer2D *r, bool enabled) {
    (void)r; (void)enabled;
    return false;
}

static bool stub_vsync(Renderer2D *r) {
    (void)r;
    return false;
}

static bool stub_display_usable_bounds(Renderer2D *r, int bounds[4]) {
    (void)r;
    if (bounds) { bounds[0] = bounds[1] = bounds[2] = bounds[3] = 0; }
    return false;
}

static bool stub_center_window(Renderer2D *r) {
    (void)r;
    return false;
}

static bool stub_set_font(Renderer2D *r, const char *path) {
    (void)r; (void)path;
    return false;
}

static bool stub_reset_font(Renderer2D *r) {
    (void)r;
    return false;
}

static bool stub_push_default_font(Renderer2D *r) {
    (void)r;
    return false;
}

static bool stub_pop_font(Renderer2D *r) {
    (void)r;
    return false;
}

static Renderer2DTexture stub_font_texture(Renderer2D *r) {
    (void)r;
    return RENDERER2D_TEXTURE_INVALID;
}

static bool stub_draw_text(Renderer2D *r, Renderer2DTexture font,
                           const char *text,
                           float x, float y,
                           uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha,
                           float scale) {
    (void)r; (void)font; (void)text; (void)x; (void)y;
    (void)red; (void)green; (void)blue; (void)alpha; (void)scale;
    return false;
}

static bool stub_measure_text(Renderer2D *r, const char *text, float scale,
                              float *width, float *height) {
    (void)r; (void)text; (void)scale;
    if (width) *width = 0;
    if (height) *height = 0;
    return false;
}

static bool stub_mouse_pos(Renderer2D *r, int *mx, int *my) {
    (void)r;
    if (mx) *mx = 0;
    if (my) *my = 0;
    return false;
}

static bool stub_set_cursor(Renderer2D *r, Renderer2DCursor cursor) {
    (void)r; (void)cursor;
    return false;
}

static bool stub_set_mouse_capture(Renderer2D *r, bool capture) {
    (void)r; (void)capture;
    return false;
}

static Renderer2DTexture stub_gradient_atlas(Renderer2D *r) {
    (void)r;
    return RENDERER2D_TEXTURE_INVALID;
}

/* ============================ SDL3 BACKEND ============================ */

#else /* BFE_HAVE_SDL3 */

static struct {
    char *path;
    stbi_uc *pixels;
    int width;
    int height;
    beal_stat_struct file_version;
} image_pixel_cache;

static void clear_image_pixel_cache(void) {
    free(image_pixel_cache.path);
    stbi_image_free(image_pixel_cache.pixels);
    memset(&image_pixel_cache, 0, sizeof(image_pixel_cache));
}

static Renderer2D *sdl_create(void) {
    Renderer2D *r = calloc(1, sizeof(*r));
    if (!r) return NULL;
    r->available = false;
    r->window = NULL;
    r->renderer = NULL;
    r->texture_count = 0;
    r->texture_capacity = 0;
    r->active_cursor = -1;
    return r;
}

static void sdl_shutdown(Renderer2D *r);

static void sdl_destroy(Renderer2D **r) {
    if (!r || !*r) return;
    Renderer2D *self = *r;
    sdl_shutdown(self);
    free(self);
    *r = NULL;
}

/* Load a PNG and set it as the window icon. The file is decoded here (the
 * "metal" image decode); the icon choice stays data in engine.beal. */
static void set_window_icon(Renderer2D *r) {
    const char *candidates[] = {
        "bluenfountaininteractivelogo.png",
        "assets/bluenfountaininteractivelogo.png",
    };
    for (size_t i = 0; i < sizeof(candidates) / sizeof(candidates[0]); i++) {
        int w = 0, h = 0, channels = 0;
        stbi_uc *pixels = stbi_load(candidates[i], &w, &h, &channels, 4);
        if (!pixels) continue;
        SDL_Surface *surface = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_RGBA32);
        if (!surface) {
            stbi_image_free(pixels);
            continue;
        }
        memcpy(surface->pixels, pixels, (size_t)w * (size_t)h * 4);
        stbi_image_free(pixels);
        SDL_SetWindowIcon(r->window, surface);
        SDL_DestroySurface(surface);
        return;
    }
}

static bool sdl_init(Renderer2D *r, int width, int height, const char *title) {
    if (!r) return false;
    if (r->available) return true;

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        fprintf(stderr, "[RENDERER] SDL_Init failed: %s\n", SDL_GetError());
        return false;
    }
    if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
        fprintf(stderr, "[RENDERER] SDL gamepad subsystem unavailable: %s\n",
                SDL_GetError());
    }

    r->window = SDL_CreateWindow(title, width, height, SDL_WINDOW_RESIZABLE);
    if (!r->window) {
        fprintf(stderr, "[RENDERER] SDL_CreateWindow failed: %s\n", SDL_GetError());
        SDL_Quit();
        return false;
    }
    set_window_icon(r);

    r->renderer = SDL_CreateRenderer(r->window, NULL);
    if (!r->renderer) {
        fprintf(stderr, "[RENDERER] SDL_CreateRenderer failed: %s\n", SDL_GetError());
        SDL_DestroyWindow(r->window);
        r->window = NULL;
        SDL_Quit();
        return false;
    }

    /* Desktop uses the real render output as its canvas: renderer-size,
       drawing, and pointer coordinates all operate in the same pixels.
       Resizing/fullscreen then need no fixed logical canvas to stay in sync.
       The web build keeps a fixed logical canvas so browser resizing scales
       the game as a whole. */
#ifdef __EMSCRIPTEN__
    if (!SDL_SetRenderLogicalPresentation(r->renderer, width, height,
                                           SDL_LOGICAL_PRESENTATION_LETTERBOX)) {
        fprintf(stderr, "[RENDERER] Could not set logical size: %s\n", SDL_GetError());
        SDL_DestroyRenderer(r->renderer);
        SDL_DestroyWindow(r->window);
        r->renderer = NULL;
        r->window = NULL;
        SDL_Quit();
        return false;
    }
#endif
    SDL_SetRenderDrawBlendMode(r->renderer, SDL_BLENDMODE_BLEND);

#ifdef BFE_HAVE_TTF
    if (TTF_Init()) {
        const char *selected_font = getenv("BFE_GAME_FONT");
        if (selected_font && *selected_font) {
            r->font = TTF_OpenFont(selected_font, 24);
            if (r->font) {
                snprintf(r->default_font_path, sizeof(r->default_font_path),
                         "%s", selected_font);
            } else {
                fprintf(stderr, "[RENDERER] Cannot open BFE_GAME_FONT '%s': %s; using a fallback font\n",
                        selected_font, SDL_GetError());
            }
        }
        const char *fonts[] = {
#ifdef _WIN32
            "C:/Windows/Fonts/segoeui.ttf",
            "C:/Windows/Fonts/arial.ttf",
            "C:/Windows/Fonts/tahoma.ttf",
#endif
#ifdef __ANDROID__
            "/system/fonts/Roboto-Regular.ttf",
            "/system/fonts/RobotoStatic-Regular.ttf",
            "/system/fonts/DroidSans.ttf",
            "/system/fonts/NotoSans-Regular.ttf",
#endif
            "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
            "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
            "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf",
        };
        for (size_t i = 0; !r->font && i < sizeof(fonts) / sizeof(fonts[0]); i++) {
            r->font = TTF_OpenFont(fonts[i], 24);
            if (r->font) {
                snprintf(r->default_font_path, sizeof(r->default_font_path),
                         "%s", fonts[i]);
                break;
            }
        }
        r->default_font = r->font;
        if (r->font)
            printf("[RENDERER] TrueType text enabled\n");
        else
            fprintf(stderr, "[RENDERER] No font found; text will not render\n");
    }
#endif

    r->width = width;
    r->height = height;
    strncpy(r->title, title, sizeof(r->title) - 1);
    r->title[sizeof(r->title) - 1] = '\0';
    r->available = true;

    printf("[RENDERER] SDL3 2D backend initialized: %dx%d %s\n", width, height, title);
    return true;
}

#ifdef BFE_HAVE_TTF
static void sdl_close_outline_font(Renderer2D *r) {
    if (r->outline_font) {
        TTF_CloseFont(r->outline_font);
        r->outline_font = NULL;
    }
    r->outline_font_source = NULL;
    r->outline_font_px = 0;
}

static void sdl_clear_text_cache(Renderer2D *r) {
    sdl_auto_flush(r);
    sdl_glyph_atlases_clear(r);
    for (size_t i = 0; i < RENDERER2D_TEXT_CACHE_SIZE; i++) {
        if (r->text_cache[i].texture) {
            SDL_DestroyTexture(r->text_cache[i].texture);
            r->text_cache[i].texture = NULL;
        }
        free(r->text_cache[i].text);
        r->text_cache[i].text = NULL;
        r->text_cache[i].font = NULL;
        r->text_cache[i].next = 0;
    }
    for (size_t i = 0; i < RENDERER2D_MEASURE_CACHE_SIZE; i++) {
        free(r->measure_cache[i].text);
        r->measure_cache[i].text = NULL;
        r->measure_cache[i].font = NULL;
        r->measure_cache[i].next = 0;
    }
    memset(r->text_cache_buckets, 0, sizeof(r->text_cache_buckets));
    memset(r->measure_cache_buckets, 0, sizeof(r->measure_cache_buckets));
    r->text_cache_count = 0;
    r->text_cache_last = 0;
    r->measure_cache_count = 0;
    r->measure_cache_last = 0;
    sdl_close_outline_font(r);
}

static bool sdl_set_font(Renderer2D *r, const char *path) {
    if (!r || !r->available || !r->renderer || !path || !*path) return false;
    TTF_Font *font = TTF_OpenFont(path, 24);
    if (!font) {
        fprintf(stderr, "[RENDERER] Cannot open font '%s': %s\n",
                path, SDL_GetError());
        return false;
    }
    sdl_clear_text_cache(r);
    if (r->font && r->font != r->default_font) TTF_CloseFont(r->font);
    r->font = font;
    snprintf(r->custom_font_path, sizeof(r->custom_font_path), "%s", path);
    r->font_stack_depth = 0;
    return true;
}

static bool sdl_reset_font(Renderer2D *r) {
    if (!r || !r->available || !r->renderer) return false;
    bool changed = r->font != r->default_font;
    if (r->font && r->font != r->default_font) TTF_CloseFont(r->font);
    r->font = r->default_font;
    r->font_stack_depth = 0;
    if (changed) sdl_clear_text_cache(r);
    return true;
}

static bool sdl_push_default_font(Renderer2D *r) {
    if (!r || !r->available || !r->renderer) return false;
    if (r->font_stack_depth >= (int)(sizeof(r->font_stack) / sizeof(r->font_stack[0])))
        return false;
    r->font_stack[r->font_stack_depth++] = r->font;
    r->font = r->default_font;
    return true;
}

static bool sdl_pop_font(Renderer2D *r) {
    if (!r || !r->available || !r->renderer || r->font_stack_depth <= 0) return false;
    r->font = r->font_stack[--r->font_stack_depth];
    return true;
}
#endif

static void sdl_shutdown(Renderer2D *r) {
    if (!r) return;
    clear_image_pixel_cache();
#ifdef BFE_HAVE_TTF
    sdl_clear_text_cache(r);
    sdl_close_outline_font(r);
    if (r->font && r->font != r->default_font) TTF_CloseFont(r->font);
    if (r->default_font) TTF_CloseFont(r->default_font);
    r->font = NULL;
    r->default_font = NULL;
    r->font_stack_depth = 0;
    TTF_Quit();
#endif
    for (uint32_t i = 0; i < r->texture_count; i++) {
        if (r->textures && r->textures[i]) {
            SDL_DestroyTexture(r->textures[i]);
            r->textures[i] = NULL;
        }
    }
    if (r->texture_meta) {
        for (uint32_t i = 0; i < r->texture_capacity; i++)
            free(r->texture_meta[i].path);
        free(r->texture_meta);
        r->texture_meta = NULL;
    }
    free(r->textures);
    r->textures = NULL;
    r->texture_count = 0;
    r->texture_capacity = 0;
    r->size_cache_tex = NULL;
    r->size_cache_w = 0;
    r->size_cache_h = 0;
    r->scale_cache_tex = NULL;
    r->scale_cache_mode = SDL_SCALEMODE_INVALID;
    free(r->batch_commands);
    r->batch_commands = NULL;
    r->batch_command_count = 0;
    r->batch_command_capacity = 0;
    r->batch_active = false;
    free(r->batch_vertices);
    r->batch_vertices = NULL;
    r->batch_vertex_count = 0;
    r->batch_vertex_capacity = 0;
    free(r->batch_indices);
    r->batch_indices = NULL;
    r->batch_index_count = 0;
    r->batch_index_capacity = 0;
    r->batch_geom_texture = NULL;
    r->font_texture = RENDERER2D_TEXTURE_INVALID;
    for (int i = 0; i < RENDERER2D_CURSOR_COUNT; i++) {
        if (r->cursors[i]) {
            SDL_DestroyCursor(r->cursors[i]);
            r->cursors[i] = NULL;
        }
    }
    r->active_cursor = -1;
    if (r->renderer) {
        SDL_DestroyRenderer(r->renderer);
        r->renderer = NULL;
    }
    if (r->window) {
        SDL_DestroyWindow(r->window);
        r->window = NULL;
    }
    if (r->available) {
        SDL_Quit();
        r->available = false;
    }
}

static bool sdl_begin_frame(Renderer2D *r) {
    if (!r || !r->available || !r->renderer) return false;
    sdl_auto_flush(r);
    return SDL_RenderClear(r->renderer);
}

static bool sdl_end_frame(Renderer2D *r) {
    if (!r || !r->available || !r->renderer) return false;
    sdl_auto_flush(r);
    return true;
}

static bool sdl_present(Renderer2D *r) {
    if (!r || !r->available || !r->renderer) return false;
    sdl_auto_flush(r);
    return SDL_RenderPresent(r->renderer);
}

static bool sdl_clear(Renderer2D *r, uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha) {
    if (!r || !r->available || !r->renderer) return false;
    sdl_auto_flush(r);
    return SDL_SetRenderDrawColor(r->renderer, red, green, blue, alpha) &&
           SDL_RenderClear(r->renderer);
}

static Renderer2DTexture sdl_store_texture(Renderer2D *r, SDL_Texture *texture) {
    if (!r || !texture) return RENDERER2D_TEXTURE_INVALID;
    uint32_t slot = 0;
    while (slot < r->texture_count && r->textures[slot]) slot++;
    if (slot >= r->texture_capacity) {
        uint32_t next = r->texture_capacity ? r->texture_capacity * 2
                                            : RENDERER2D_INITIAL_TEXTURES;
        SDL_Texture **resized = realloc(r->textures, (size_t)next * sizeof(*resized));
        if (!resized) {
            SDL_DestroyTexture(texture);
            return RENDERER2D_TEXTURE_INVALID;
        }
        RendererTextureMeta *meta_resized =
            realloc(r->texture_meta, (size_t)next * sizeof(*meta_resized));
        if (!meta_resized) {
            r->textures = resized;
            SDL_DestroyTexture(texture);
            return RENDERER2D_TEXTURE_INVALID;
        }
        memset(resized + r->texture_capacity, 0,
               (size_t)(next - r->texture_capacity) * sizeof(*resized));
        memset(meta_resized + r->texture_capacity, 0,
               (size_t)(next - r->texture_capacity) * sizeof(*meta_resized));
        r->textures = resized;
        r->texture_meta = meta_resized;
        r->texture_capacity = next;
    }
    r->textures[slot] = texture;
    r->texture_meta[slot].path = NULL;
    r->texture_meta[slot].refs = 1;
    r->texture_meta[slot].cacheable = false;
    if (slot == r->texture_count) r->texture_count++;
    return slot + 1;
}

static Renderer2DTexture sdl_load_rgba_texture(Renderer2D *r, uint8_t *pixels,
                                               int width, int height,
                                               const Renderer2DColorSwap *swaps,
                                               unsigned int count,
                                               const char *label) {
    if (!r || !r->available || !r->renderer || !pixels ||
        width <= 0 || height <= 0)
        return RENDERER2D_TEXTURE_INVALID;
    if (swaps && count > 0) {
        for (size_t i = 0; i < (size_t)width * (size_t)height; i++) {
            uint8_t *pixel = pixels + i * 4;
            if (!pixel[3]) continue;
            for (unsigned int j = 0; j < count; j++) {
                if (pixel[0] == swaps[j].from[0] &&
                    pixel[1] == swaps[j].from[1] &&
                    pixel[2] == swaps[j].from[2]) {
                    memcpy(pixel, swaps[j].to, 3);
                    break;
                }
            }
        }
    }
    SDL_Texture *texture = SDL_CreateTexture(r->renderer, SDL_PIXELFORMAT_RGBA32,
                                             SDL_TEXTUREACCESS_STATIC, width, height);
    if (!texture) {
        fprintf(stderr, "[RENDERER] SDL_CreateTexture failed for %s: %s\n",
                label ? label : "image", SDL_GetError());
        return RENDERER2D_TEXTURE_INVALID;
    }
    if (!SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND) ||
        !SDL_UpdateTexture(texture, NULL, pixels, width * 4)) {
        fprintf(stderr, "[RENDERER] Could not upload texture %s: %s\n",
                label ? label : "image", SDL_GetError());
        SDL_DestroyTexture(texture);
        return RENDERER2D_TEXTURE_INVALID;
    }
    return sdl_store_texture(r, texture);
}

static uint64_t sdl_palette_hash(const Renderer2DColorSwap *swaps,
                                 unsigned int count) {
    uint64_t hash = UINT64_C(1469598103934665603);
    hash ^= count;
    hash *= UINT64_C(1099511628211);
    for (unsigned int i = 0; i < count; i++) {
        for (int c = 0; c < 3; c++) {
            hash ^= swaps[i].from[c];
            hash *= UINT64_C(1099511628211);
            hash ^= swaps[i].to[c];
            hash *= UINT64_C(1099511628211);
        }
    }
    return hash;
}

static Renderer2DTexture sdl_load_palette_texture(Renderer2D *r, const char *path,
                                                  const Renderer2DColorSwap *swaps,
                                                  unsigned int count) {
    if (!r || !r->available || !r->renderer || !path)
        return RENDERER2D_TEXTURE_INVALID;
    if (!swaps) count = 0;
    beal_stat_struct before;
    bool have_stat = bfe_image_stat(path, &before) == 0;
    uint64_t palette_hash = sdl_palette_hash(swaps, count);
    if (have_stat) {
        for (uint32_t i = 0; i < r->texture_count; i++) {
            RendererTextureMeta *meta = &r->texture_meta[i];
            if (r->textures[i] && meta->cacheable && meta->path &&
                meta->palette_hash == palette_hash &&
                meta->palette_count == count &&
                strcmp(meta->path, path) == 0 &&
                same_image_version(&meta->version, &before)) {
                meta->refs++;
                return i + 1;
            }
        }
    }
    int width = 0, height = 0, channels = 0;
    stbi_uc *pixels = stbi_load(path, &width, &height, &channels, 4);
    if (!pixels) {
        fprintf(stderr, "[RENDERER] stbi_load failed for %s: %s\n",
                path, stbi_failure_reason());
        return RENDERER2D_TEXTURE_INVALID;
    }
    Renderer2DTexture texture = sdl_load_rgba_texture(
        r, pixels, width, height, swaps, count, path);
    stbi_image_free(pixels);
    if (texture != RENDERER2D_TEXTURE_INVALID && have_stat) {
        beal_stat_struct after;
        if (bfe_image_stat(path, &after) == 0 &&
            same_image_version(&before, &after)) {
            uint32_t idx = texture - 1;
            size_t length = strlen(path) + 1;
            char *copy = malloc(length);
            if (copy) {
                memcpy(copy, path, length);
                RendererTextureMeta *meta = &r->texture_meta[idx];
                free(meta->path);
                meta->path = copy;
                meta->version = after;
                meta->palette_hash = palette_hash;
                meta->palette_count = count;
                meta->refs = 1;
                meta->cacheable = true;
            }
        }
    }
    return texture;
}

static void sdl_free_texture(Renderer2D *r, Renderer2DTexture texture) {
    if (!r || texture == RENDERER2D_TEXTURE_INVALID || texture > r->texture_count) return;
    uint32_t idx = texture - 1;
    if (!r->textures[idx]) return;
    RendererTextureMeta *meta = &r->texture_meta[idx];
    if (meta->cacheable && meta->refs > 1) {
        meta->refs--;
        return;
    }
    SDL_Texture *sdl_tex = r->textures[idx];
    sdl_auto_flush(r);
    if (r->size_cache_tex == sdl_tex) r->size_cache_tex = NULL;
    if (r->scale_cache_tex == sdl_tex) r->scale_cache_tex = NULL;
    SDL_DestroyTexture(sdl_tex);
    r->textures[idx] = NULL;
    free(meta->path);
    memset(meta, 0, sizeof(*meta));
    if (r->font_texture == texture) r->font_texture = RENDERER2D_TEXTURE_INVALID;
}

static Renderer2DTexture sdl_create_texture_rgba(Renderer2D *r, const uint8_t *pixels,
                                                 int width, int height) {
    if (!r || !r->available || !r->renderer || !pixels || width <= 0 || height <= 0)
        return RENDERER2D_TEXTURE_INVALID;
    SDL_Texture *texture = SDL_CreateTexture(r->renderer, SDL_PIXELFORMAT_RGBA32,
                                             SDL_TEXTUREACCESS_STATIC, width, height);
    if (!texture) return RENDERER2D_TEXTURE_INVALID;
    if (!SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND) ||
        !SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST) ||
        !SDL_UpdateTexture(texture, NULL, pixels, width * 4)) {
        SDL_DestroyTexture(texture);
        return RENDERER2D_TEXTURE_INVALID;
    }
    return sdl_store_texture(r, texture);
}

static bool sdl_draw_triangles(Renderer2D *r, Renderer2DTexture texture,
                               const Renderer2DVertex *vertices, int vertex_count,
                               const int *indices, int index_count) {
    if (!r || !r->available || !r->renderer || !vertices ||
        vertex_count <= 0 || index_count <= 0 || !indices)
        return false;
    sdl_auto_flush(r);
    SDL_Texture *sdl_tex = NULL;
    if (texture != RENDERER2D_TEXTURE_INVALID) {
        if (texture > r->texture_count || !r->textures[texture - 1]) return false;
        sdl_tex = r->textures[texture - 1];
        SDL_SetTextureScaleMode(sdl_tex, SDL_SCALEMODE_NEAREST);
    }
    SDL_Vertex *sdl_verts = malloc((size_t)vertex_count * sizeof(*sdl_verts));
    if (!sdl_verts) return false;
    for (int i = 0; i < vertex_count; i++) {
        sdl_verts[i].position.x = vertices[i].x;
        sdl_verts[i].position.y = vertices[i].y;
        sdl_verts[i].color.r = vertices[i].r / 255.0f;
        sdl_verts[i].color.g = vertices[i].g / 255.0f;
        sdl_verts[i].color.b = vertices[i].b / 255.0f;
        sdl_verts[i].color.a = vertices[i].a / 255.0f;
        sdl_verts[i].tex_coord.x = vertices[i].u;
        sdl_verts[i].tex_coord.y = vertices[i].v;
    }
    bool ok = SDL_RenderGeometry(r->renderer, sdl_tex, sdl_verts, vertex_count,
                                 indices, index_count);
    free(sdl_verts);
    return ok;
}

static bool sdl_draw_texture(Renderer2D *r, Renderer2DTexture texture,
                             float x, float y, float w, float h,
                             float rotation, float scale_x, float scale_y) {
    if (!r || !r->available || !r->renderer) return false;
    if (texture == RENDERER2D_TEXTURE_INVALID || texture > r->texture_count) return false;
    SDL_Texture *sdl_tex = r->textures[texture - 1];
    if (!sdl_tex) return false;
    float hw = w * scale_x * 0.5f;
    float hh = h * scale_y * 0.5f;
    float c = cosf(rotation), sn = sinf(rotation);
    float lx[4] = {-hw, hw, hw, -hw};
    float ly[4] = {-hh, -hh, hh, hh};
    SDL_FPoint p[4];
    for (int i = 0; i < 4; i++) {
        p[i].x = x + lx[i] * c - ly[i] * sn;
        p[i].y = y + lx[i] * sn + ly[i] * c;
    }
    return sdl_geom_emit_quad_points(r, sdl_tex, p, 0, 0, 1, 1,
                                     255, 255, 255, 255);
}

static bool sdl_draw_texture_region(Renderer2D *r, Renderer2DTexture texture,
                                     float sx, float sy, float sw, float sh,
                                     float x, float y, float w, float h,
                                     bool flip_x, bool flip_y, float rotation) {
    if (!r || !r->available || !r->renderer || texture == 0 ||
        texture > r->texture_count || !r->textures[texture - 1] ||
        sx < 0 || sy < 0 || sw <= 0 || sh <= 0 || w <= 0 || h <= 0 ||
        !isfinite(rotation))
        return false;
    SDL_Texture *tex = r->textures[texture - 1];
    float tw = 0, th = 0;
    if (!sdl_texture_size_cached(r, tex, &tw, &th) ||
        sx + sw > tw || sy + sh > th)
        return false;
    if (!sdl_set_scale_mode_cached(r, tex, SDL_SCALEMODE_NEAREST)) return false;
    float u0 = sx / tw, v0 = sy / th;
    float u1 = (sx + sw) / tw, v1 = (sy + sh) / th;
    if (flip_x) { float t = u0; u0 = u1; u1 = t; }
    if (flip_y) { float t = v0; v0 = v1; v1 = t; }
    SDL_FPoint p[4];
    if (rotation == 0.0f) {
        p[0] = (SDL_FPoint){x, y};
        p[1] = (SDL_FPoint){x + w, y};
        p[2] = (SDL_FPoint){x + w, y + h};
        p[3] = (SDL_FPoint){x, y + h};
    } else {
        float hw = w * 0.5f, hh = h * 0.5f;
        float cx = x + hw, cy = y + hh;
        float c = cosf(rotation), sn = sinf(rotation);
        float lx[4] = {-hw, hw, hw, -hw};
        float ly[4] = {-hh, -hh, hh, hh};
        for (int i = 0; i < 4; i++) {
            p[i].x = cx + lx[i] * c - ly[i] * sn;
            p[i].y = cy + lx[i] * sn + ly[i] * c;
        }
    }
    return sdl_geom_emit_quad_points(r, tex, p, u0, v0, u1, v1,
                                     255, 255, 255, 255);
}

static bool sdl_draw_rect(Renderer2D *r, float x, float y, float w, float h,
                          uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha,
                          bool filled) {
    if (!r || !r->available || !r->renderer) return false;
    if (filled) {
        return sdl_batch_emit_quad(r, NULL, x, y, w, h, 0, 0, 0, 0,
                                   red, green, blue, alpha);
    }
    float t = 1.0f;
    bool ok = true;
    if (!sdl_batch_emit_quad(r, NULL, x, y, w, t, 0, 0, 0, 0,
                             red, green, blue, alpha)) ok = false;
    if (!sdl_batch_emit_quad(r, NULL, x, y + h - t, w, t, 0, 0, 0, 0,
                             red, green, blue, alpha)) ok = false;
    if (!sdl_batch_emit_quad(r, NULL, x, y, t, h, 0, 0, 0, 0,
                             red, green, blue, alpha)) ok = false;
    if (!sdl_batch_emit_quad(r, NULL, x + w - t, y, t, h, 0, 0, 0, 0,
                             red, green, blue, alpha)) ok = false;
    return ok;
}

static bool sdl_draw_line(Renderer2D *r, float x1, float y1, float x2, float y2,
                          float thickness,
                          uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha) {
    if (!r || !r->available || !r->renderer ||
        !isfinite(x1) || !isfinite(y1) || !isfinite(x2) || !isfinite(y2) ||
        !isfinite(thickness) || thickness <= 0.0f)
        return false;
    return sdl_batch_emit_line_quad(r, x1, y1, x2, y2, thickness,
                                    red, green, blue, alpha);
}

static void sdl_size(Renderer2D *r, int *width, int *height) {
    if (!r) { if (width) *width = 0; if (height) *height = 0; return; }
    int w = r->width, h = r->height;
    bool have_size = false;
    if (r->renderer) {
        /* This is the current renderer canvas size: output pixels on desktop,
           or the fixed logical canvas on the web. Using the window size here
           would mismatch draw and mouse coordinates after resize/fullscreen
           (and on HiDPI displays). */
        have_size = SDL_GetCurrentRenderOutputSize(r->renderer, &w, &h);
    }
    if (!have_size && r->window) {
        have_size = SDL_GetWindowSize(r->window, &w, &h);
    }
    if (have_size && w > 0 && h > 0) {
        r->width = w;
        r->height = h;
    }
    if (width) *width = r->width;
    if (height) *height = r->height;
}

static bool sdl_set_size(Renderer2D *r, int width, int height) {
    if (!r || !r->available || !r->window || width <= 0 || height <= 0)
        return false;
#ifdef __EMSCRIPTEN__
    if (!SDL_SetRenderLogicalPresentation(r->renderer, width, height,
                                           SDL_LOGICAL_PRESENTATION_LETTERBOX))
        return false;
    r->width = width;
    r->height = height;
#else
    if (!SDL_SetWindowSize(r->window, width, height)) return false;
    sdl_size(r, NULL, NULL);
#endif
    return true;
}

static bool sdl_set_window_mode(Renderer2D *r, Renderer2DWindowMode mode) {
    if (!r || !r->available || !r->window ||
        mode < RENDERER2D_WINDOW_WINDOWED || mode >= RENDERER2D_WINDOW_MODE_COUNT)
        return false;
#ifdef __EMSCRIPTEN__
    (void)mode;
    return false;
#else
    bool fullscreen = mode == RENDERER2D_WINDOW_FULLSCREEN ||
                      mode == RENDERER2D_WINDOW_BORDERLESS_FULLSCREEN;
    bool bordered = mode == RENDERER2D_WINDOW_WINDOWED ||
                    mode == RENDERER2D_WINDOW_FULLSCREEN;
    if (!fullscreen && !SDL_SetWindowFullscreen(r->window, false)) return false;
    if (!SDL_SetWindowBordered(r->window, bordered)) return false;
    if (fullscreen && !SDL_SetWindowFullscreen(r->window, true)) return false;
    sdl_size(r, NULL, NULL);
    return true;
#endif
}

static Renderer2DWindowMode sdl_window_mode(Renderer2D *r) {
    if (!r || !r->available || !r->window) return RENDERER2D_WINDOW_WINDOWED;
#ifdef __EMSCRIPTEN__
    return RENDERER2D_WINDOW_WINDOWED;
#else
    SDL_WindowFlags flags = SDL_GetWindowFlags(r->window);
    bool fullscreen = (flags & SDL_WINDOW_FULLSCREEN) != 0;
    bool borderless = (flags & SDL_WINDOW_BORDERLESS) != 0;
    if (fullscreen) return borderless ? RENDERER2D_WINDOW_BORDERLESS_FULLSCREEN
                                      : RENDERER2D_WINDOW_FULLSCREEN;
    return borderless ? RENDERER2D_WINDOW_BORDERLESS
                      : RENDERER2D_WINDOW_WINDOWED;
#endif
}

static bool sdl_set_vsync(Renderer2D *r, bool enabled) {
    if (!r || !r->available || !r->renderer) return false;
    if (!SDL_SetRenderVSync(r->renderer, enabled ? 1 : 0)) return false;
    r->vsync_enabled = enabled;
    return true;
}

static bool sdl_vsync(Renderer2D *r) {
    return r && r->available && r->vsync_enabled;
}

static bool sdl_display_usable_bounds(Renderer2D *r, int bounds[4]) {
    if (!bounds) return false;
    bounds[0] = bounds[1] = bounds[2] = bounds[3] = 0;
    if (!r || !r->available || !r->window) return false;
#ifdef __EMSCRIPTEN__
    (void)r;
    return false;
#else
    SDL_DisplayID display = SDL_GetDisplayForWindow(r->window);
    if (!display) return false;
    SDL_Rect rect = {0, 0, 0, 0};
    if (!SDL_GetDisplayUsableBounds(display, &rect)) return false;
    bounds[0] = rect.x;
    bounds[1] = rect.y;
    bounds[2] = rect.w;
    bounds[3] = rect.h;
    return rect.w > 0 && rect.h > 0;
#endif
}

static bool sdl_center_window(Renderer2D *r) {
    if (!r || !r->available || !r->window) return false;
    int bounds[4];
    if (!sdl_display_usable_bounds(r, bounds)) return false;
    int width = 0, height = 0;
    SDL_GetWindowSize(r->window, &width, &height);
    int x = bounds[0] + (bounds[2] - width) / 2;
    int y = bounds[1] + (bounds[3] - height) / 2;
    return SDL_SetWindowPosition(r->window, x, y);
}

static Renderer2DTexture sdl_gradient_atlas(Renderer2D *r) {
    if (!r || !r->available || !r->renderer) return RENDERER2D_TEXTURE_INVALID;
    const int width = 256, height = 259;
    uint8_t *pixels = calloc((size_t)width * (size_t)height, 4);
    if (!pixels) return RENDERER2D_TEXTURE_INVALID;
    for (int x = 0; x < 256; x++) {
        uint8_t *p = pixels + (size_t)x * 4;
        p[0] = p[1] = p[2] = 255;
        p[3] = (uint8_t)(255 - x);
    }
    for (int y = 1; y < 256; y++) {
        uint8_t *p = pixels + ((size_t)y * width + 255) * 4;
        p[0] = p[1] = p[2] = 0;
        p[3] = (uint8_t)y;
    }
    pixels[255 * 4 + 3] = 0;
    for (int y = 1; y < 256; y++) {
        double h = (double)(y - 1) * 6.0 / 254.0;
        int sector = (int)h;
        double f = h - sector;
        double af = 1.0 - f;
        uint8_t *p = pixels + ((size_t)y * width + 254) * 4;
        double r = 0, g = 0, b = 0;
        switch (sector) {
            case 0: r = 1; g = f; b = 0; break;
            case 1: r = af; g = 1; b = 0; break;
            case 2: r = 0; g = 1; b = f; break;
            case 3: r = 0; g = af; b = 1; break;
            case 4: r = f; g = 0; b = 1; break;
            default: r = 1; g = 0; b = af; break;
        }
        p[0] = (uint8_t)(r * 255.0 + 0.5);
        p[1] = (uint8_t)(g * 255.0 + 0.5);
        p[2] = (uint8_t)(b * 255.0 + 0.5);
        p[3] = 255;
    }
    for (int row = 0; row < 3; row++) {
        for (int x = 0; x < 256; x++) {
            uint8_t *p = pixels + ((size_t)(256 + row) * width + x) * 4;
            p[0] = row == 0 ? (uint8_t)x : 0;
            p[1] = row == 1 ? (uint8_t)x : 0;
            p[2] = row == 2 ? (uint8_t)x : 0;
            p[3] = 255;
        }
    }
    SDL_Texture *texture = SDL_CreateTexture(r->renderer, SDL_PIXELFORMAT_RGBA32,
                                             SDL_TEXTUREACCESS_STATIC, width, height);
    if (!texture) {
        free(pixels);
        return RENDERER2D_TEXTURE_INVALID;
    }
    if (!SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND) ||
        !SDL_UpdateTexture(texture, NULL, pixels, width * 4)) {
        SDL_DestroyTexture(texture);
        free(pixels);
        return RENDERER2D_TEXTURE_INVALID;
    }
    free(pixels);
    return sdl_store_texture(r, texture);
}

static Renderer2DTexture sdl_font_texture(Renderer2D *r) {
    if (!r || !r->available || !r->renderer) return RENDERER2D_TEXTURE_INVALID;
#ifdef BFE_HAVE_TTF
    /* TrueType path ignores the bitmap font handle. */
    if (r->font) return 1;
#endif
    if (r->font_texture != RENDERER2D_TEXTURE_INVALID) return r->font_texture;

    int tex_w = FONT_W * FONT_CHAR_COUNT;
    int tex_h = FONT_H;
    Uint32 *pixels = malloc(tex_w * tex_h * sizeof(Uint32));
    if (!pixels) return RENDERER2D_TEXTURE_INVALID;
    memset(pixels, 0, tex_w * tex_h * sizeof(Uint32));

    for (int c = 0; c < FONT_CHAR_COUNT; c++) {
        for (int row = 0; row < FONT_H; row++) {
            unsigned char bits = font_8x8[c][row];
            for (int col = 0; col < FONT_W; col++) {
                if (bits & (0x80 >> col)) {
                    int px = c * FONT_W + col;
                    int py = row;
                    pixels[py * tex_w + px] = 0xFFFFFFFF;
                }
            }
        }
    }

    SDL_Texture *texture = SDL_CreateTexture(r->renderer, SDL_PIXELFORMAT_RGBA32,
                                             SDL_TEXTUREACCESS_STATIC, tex_w, tex_h);
    if (!texture) {
        free(pixels);
        return RENDERER2D_TEXTURE_INVALID;
    }
    if (!SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND) ||
        !SDL_UpdateTexture(texture, NULL, pixels, tex_w * sizeof(Uint32))) {
        fprintf(stderr, "[RENDERER] Could not upload bitmap font: %s\n", SDL_GetError());
        free(pixels);
        SDL_DestroyTexture(texture);
        return RENDERER2D_TEXTURE_INVALID;
    }
    free(pixels);

    r->font_texture = sdl_store_texture(r, texture);
    return r->font_texture;
}

#ifdef BFE_HAVE_TTF
static uint64_t sdl_text_hash(const char *text, size_t length, int outline_px) {
    uint64_t hash = UINT64_C(1469598103934665603);
    for (size_t i = 0; i < length; i++) {
        hash ^= (unsigned char)text[i];
        hash *= UINT64_C(1099511628211);
    }
    hash ^= (uint64_t)(unsigned int)outline_px * UINT64_C(0x9e3779b97f4a7c15);
    return hash;
}

static TTF_Font *sdl_outline_font(Renderer2D *r, int outline_px) {
    const char *path = (r->font == r->default_font)
        ? r->default_font_path : r->custom_font_path;
    if (!path || !*path) return NULL;
    if (r->outline_font && r->outline_font_source == r->font &&
        r->outline_font_px == outline_px) {
        return r->outline_font;
    }
    if (r->outline_font) {
        sdl_auto_flush(r);
        sdl_glyph_atlases_clear(r);
    }
    sdl_close_outline_font(r);
    int size = 24;
    if (r->font) {
        size = (int)(TTF_GetFontSize(r->font) + 0.5f);
        if (size <= 0) size = 24;
    }
    TTF_Font *font = TTF_OpenFont(path, size);
    if (!font) return NULL;
    if (!TTF_SetFontOutline(font, outline_px)) {
        TTF_CloseFont(font);
        return NULL;
    }
    r->outline_font = font;
    r->outline_font_source = r->font;
    r->outline_font_px = outline_px;
    return font;
}


static bool sdl_text_is_ascii(const char *text) {
    for (const unsigned char *p = (const unsigned char *)text; *p; p++) {
        if (*p < RENDERER2D_ASCII_FIRST || *p > RENDERER2D_ASCII_LAST)
            return false;
    }
    return true;
}

static void sdl_glyph_atlas_clear_slot(RendererGlyphAtlas *atlas) {
    if (!atlas) return;
    if (atlas->texture) SDL_DestroyTexture(atlas->texture);
    free(atlas->kerning);
    memset(atlas, 0, sizeof(*atlas));
}

static void sdl_glyph_atlases_clear(Renderer2D *r) {
    if (!r) return;
    if (r->available && r->renderer) sdl_auto_flush(r);
    for (int i = 0; i < r->glyph_atlas_count; i++)
        sdl_glyph_atlas_clear_slot(&r->glyph_atlases[i]);
    r->glyph_atlas_count = 0;
}

static SDL_Surface *sdl_render_glyph_surface(TTF_Font *font, Uint32 ch,
                                              bool *failed) {
    SDL_Color white = {255, 255, 255, 255};
    SDL_Surface *surface = TTF_RenderGlyph_Blended(font, ch, white);
    if (!surface) return NULL;
    SDL_Surface *converted = SDL_ConvertSurface(surface,
                                                 SDL_PIXELFORMAT_RGBA32);
    SDL_DestroySurface(surface);
    if (!converted) {
        *failed = true;
        return NULL;
    }
    bool ink = false;
    for (int y = 0; y < converted->h && !ink; y++) {
        const Uint8 *row = (const Uint8 *)converted->pixels +
                           (size_t)y * converted->pitch;
        for (int x = 0; x < converted->w; x++) {
            if (row[x * 4 + 3]) { ink = true; break; }
        }
    }
    if (!ink) {
        SDL_DestroySurface(converted);
        return NULL;
    }
    return converted;
}

typedef struct {
    int index;
    bool fill;
    int w, h;
    int x, y;
} RendererGlyphCell;

static RendererGlyphAtlas *sdl_glyph_atlas_build(Renderer2D *r,
                                                  TTF_Font *font,
                                                  int outline_px) {
    if (!r || !r->available || !r->renderer || !font) return NULL;
    if (outline_px > 0 && !r->font) return NULL;
    if (r->glyph_atlas_count >= RENDERER2D_GLYPH_ATLAS_MAX) {
        /* Keep memory bounded when many fonts/outline sizes are used. */
        sdl_glyph_atlases_clear(r);
    }
    RendererGlyphAtlas *atlas = &r->glyph_atlases[r->glyph_atlas_count];
    memset(atlas, 0, sizeof(*atlas));

    SDL_Surface *outline_surfaces[RENDERER2D_ASCII_COUNT] = {0};
    SDL_Surface *fill_surfaces[RENDERER2D_ASCII_COUNT] = {0};
    int advances[RENDERER2D_ASCII_COUNT] = {0};
    int layout_widths[RENDERER2D_ASCII_COUNT] = {0};
    bool failed = false;

    for (int i = 0; i < RENDERER2D_ASCII_COUNT && !failed; i++) {
        Uint32 ch = (Uint32)(RENDERER2D_ASCII_FIRST + i);
        int minx = 0, maxx = 0, miny = 0, maxy = 0, advance = 0;
        if (!TTF_GetGlyphMetrics(font, ch, &minx, &maxx, &miny, &maxy,
                                 &advance)) {
            advance = 0;
        }
        advances[i] = advance;
        char tail[4] = {(char)ch, 'W', 'W', 0};
        int tail_w = 0, tail_h = 0;
        if (TTF_GetStringSize(font, tail, 3, &tail_w, &tail_h))
            layout_widths[i] = tail_w;
        outline_surfaces[i] = sdl_render_glyph_surface(font, ch, &failed);
        if (failed) break;
        if (outline_px > 0) {
            fill_surfaces[i] = sdl_render_glyph_surface(r->font, ch, &failed);
        }
    }

    RendererGlyphCell cells[RENDERER2D_ASCII_COUNT * 2];
    int cell_count = 0;
    if (!failed) {
        for (int i = 0; i < RENDERER2D_ASCII_COUNT; i++) {
            if (outline_surfaces[i]) {
                cells[cell_count++] = (RendererGlyphCell){
                    i, false, outline_surfaces[i]->w, outline_surfaces[i]->h, 0, 0
                };
            }
        }
        if (outline_px > 0) {
            for (int i = 0; i < RENDERER2D_ASCII_COUNT; i++) {
                if (fill_surfaces[i]) {
                    cells[cell_count++] = (RendererGlyphCell){
                        i, true, fill_surfaces[i]->w, fill_surfaces[i]->h, 0, 0
                    };
                }
            }
        }
    }

    int atlas_w = 0, atlas_h = 0;
    if (!failed) {
        static const int candidate_widths[] = {256, 512, 1024, 2048};
        for (size_t wi = 0;
             wi < sizeof(candidate_widths) / sizeof(candidate_widths[0]); wi++) {
            int width = candidate_widths[wi];
            int x = 0, y = 0, row_h = 0;
            bool fit = true;
            for (int c = 0; c < cell_count; c++) {
                int cell_w = cells[c].w + 4;
                int cell_h = cells[c].h + 4;
                if (cell_w > width) { fit = false; break; }
                if (x + cell_w > width) {
                    y += row_h;
                    x = 0;
                    row_h = 0;
                }
                if (y + cell_h > 2048) { fit = false; break; }
                cells[c].x = x;
                cells[c].y = y;
                x += cell_w;
                if (cell_h > row_h) row_h = cell_h;
            }
            if (fit) {
                atlas_w = width;
                atlas_h = y + row_h;
                if (atlas_h < 1) atlas_h = 1;
                break;
            }
        }
        if (!atlas_w) failed = true;
    }

    uint8_t *pixels = NULL;
    SDL_Texture *texture = NULL;
    int16_t *kerning = NULL;
    if (!failed) {
        size_t byte_count = (size_t)atlas_w * (size_t)atlas_h * 4;
        pixels = calloc(1, byte_count);
        if (!pixels) failed = true;
    }
    if (!failed) {
        for (int c = 0; c < cell_count; c++) {
            SDL_Surface *surface = cells[c].fill
                ? fill_surfaces[cells[c].index]
                : outline_surfaces[cells[c].index];
            if (!surface) continue;
            int dst_x = cells[c].x + 2;
            int dst_y = cells[c].y + 2;
            for (int row = 0; row < cells[c].h; row++) {
                const Uint8 *src = (const Uint8 *)surface->pixels +
                                   (size_t)row * surface->pitch;
                uint8_t *dst = pixels +
                    ((size_t)(dst_y + row) * (size_t)atlas_w + (size_t)dst_x) * 4;
                memcpy(dst, src, (size_t)cells[c].w * 4);
            }
        }
        texture = SDL_CreateTexture(r->renderer, SDL_PIXELFORMAT_RGBA32,
                                    SDL_TEXTUREACCESS_STATIC,
                                    atlas_w, atlas_h);
        if (!texture ||
            !SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND) ||
            !SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_LINEAR) ||
            !SDL_UpdateTexture(texture, NULL, pixels, atlas_w * 4)) {
            if (texture) SDL_DestroyTexture(texture);
            texture = NULL;
            failed = true;
        }
    }
    free(pixels);
    if (!failed) {
        kerning = calloc((size_t)RENDERER2D_ASCII_COUNT *
                         (size_t)RENDERER2D_ASCII_COUNT, sizeof(int16_t));
        if (!kerning) failed = true;
    }
    if (!failed) {
        for (int i = 0; i < RENDERER2D_ASCII_COUNT *
                            RENDERER2D_ASCII_COUNT; i++) {
            kerning[i] = INT16_MIN;
        }
        atlas->render_font = font;
        atlas->outline_px = outline_px;
        atlas->texture = texture;
        atlas->tex_w = atlas_w;
        atlas->tex_h = atlas_h;
        atlas->line_h = TTF_GetFontHeight(font);
        for (int i = 0; i < RENDERER2D_ASCII_COUNT; i++) {
            atlas->glyphs[i].advance = advances[i];
            atlas->fill_glyphs[i].advance = advances[i];
            atlas->glyphs[i].layout_w = layout_widths[i];
            atlas->fill_glyphs[i].layout_w = layout_widths[i];
        }
        for (int c = 0; c < cell_count; c++) {
            RendererGlyphEntry *entry = cells[c].fill
                ? &atlas->fill_glyphs[cells[c].index]
                : &atlas->glyphs[cells[c].index];
            entry->x = cells[c].x + 2;
            entry->y = cells[c].y + 2;
            entry->w = cells[c].w;
            entry->h = cells[c].h;
        }
        atlas->kerning = kerning;
        atlas->has_fill = outline_px > 0;
        atlas->ready = true;
        r->glyph_atlas_count++;
    } else {
        if (texture) SDL_DestroyTexture(texture);
        free(kerning);
        memset(atlas, 0, sizeof(*atlas));
    }
    for (int i = 0; i < RENDERER2D_ASCII_COUNT; i++) {
        if (outline_surfaces[i]) SDL_DestroySurface(outline_surfaces[i]);
        if (fill_surfaces[i]) SDL_DestroySurface(fill_surfaces[i]);
    }
    return failed ? NULL : atlas;
}

static RendererGlyphAtlas *sdl_glyph_atlas_get(Renderer2D *r,
                                                TTF_Font *font,
                                                int outline_px) {
    if (!r || !font) return NULL;
    for (int i = 0; i < r->glyph_atlas_count; i++) {
        RendererGlyphAtlas *atlas = &r->glyph_atlases[i];
        if (atlas->ready && atlas->render_font == font &&
            atlas->outline_px == outline_px) {
            return atlas;
        }
    }
    return sdl_glyph_atlas_build(r, font, outline_px);
}

static bool sdl_emit_atlas_text(Renderer2D *r, RendererGlyphAtlas *atlas,
                                const RendererGlyphEntry *glyphs,
                                const char *text, float x, float y,
                                uint8_t red, uint8_t green, uint8_t blue,
                                uint8_t alpha, float scale) {
    if (!r || !atlas || !atlas->texture || !text) return false;
    size_t length = strlen(text);
    if (length > (size_t)(INT32_MAX / 6)) return false;
    float pen_x = x;
    int previous = -1;
    SDL_FColor color = {
        red / 255.0f, green / 255.0f, blue / 255.0f, alpha / 255.0f
    };
    bool prepared = false;
    for (const unsigned char *p = (const unsigned char *)text; *p; p++) {
        int index = (int)*p - RENDERER2D_ASCII_FIRST;
        if (index < 0 || index >= RENDERER2D_ASCII_COUNT) return false;
        if (previous >= 0 && atlas->kerning) {
            int16_t pair_kern = atlas->kerning[
                previous * RENDERER2D_ASCII_COUNT + index];
            if (pair_kern == INT16_MIN) {
                char pair[5] = {
                    (char)(RENDERER2D_ASCII_FIRST + previous),
                    (char)(RENDERER2D_ASCII_FIRST + index), 'W', 'W', 0
                };
                int pair_w = 0, pair_h = 0;
                if (TTF_GetStringSize(atlas->render_font, pair, 4,
                                      &pair_w, &pair_h)) {
                    int pen_second = pair_w - glyphs[index].layout_w;
                    int delta = pen_second - glyphs[previous].advance;
                    if (delta < -32767) delta = -32767;
                    if (delta > 32767) delta = 32767;
                    pair_kern = (int16_t)delta;
                } else {
                    pair_kern = 0;
                }
                atlas->kerning[
                    previous * RENDERER2D_ASCII_COUNT + index] = pair_kern;
            }
            pen_x += (float)pair_kern * scale;
        }
        const RendererGlyphEntry *glyph = &glyphs[index];
        if (glyph->w > 0 && glyph->h > 0) {
            if (!prepared) {
                if (!sdl_batch_set_texture(r, atlas->texture)) return false;
                if (!sdl_batch_reserve_vertices(r, (int)(length * 4),
                                                (int)(length * 6))) return false;
                prepared = true;
            }
            int base = r->batch_vertex_count;
            float x0 = pen_x;
            float y0 = y;
            float x1 = pen_x + (float)glyph->w * scale;
            float y1 = y + (float)glyph->h * scale;
            float u0 = (float)glyph->x / (float)atlas->tex_w;
            float v0 = (float)glyph->y / (float)atlas->tex_h;
            float u1 = (float)(glyph->x + glyph->w) / (float)atlas->tex_w;
            float v1 = (float)(glyph->y + glyph->h) / (float)atlas->tex_h;
            SDL_Vertex *v = r->batch_vertices + base;
            v[0] = (SDL_Vertex){{x0, y0}, color, {u0, v0}};
            v[1] = (SDL_Vertex){{x1, y0}, color, {u1, v0}};
            v[2] = (SDL_Vertex){{x1, y1}, color, {u1, v1}};
            v[3] = (SDL_Vertex){{x0, y1}, color, {u0, v1}};
            int *idx = r->batch_indices + r->batch_index_count;
            idx[0] = base; idx[1] = base + 1; idx[2] = base + 2;
            idx[3] = base; idx[4] = base + 2; idx[5] = base + 3;
            r->batch_vertex_count += 4;
            r->batch_index_count += 6;
        }
        pen_x += (float)glyph->advance * scale;
        previous = index;
    }
    return true;
}

static bool sdl_draw_text_atlas(Renderer2D *r, const char *text,
                                float x, float y, uint8_t red, uint8_t green,
                                uint8_t blue, uint8_t alpha, float scale) {
    if (!r || !r->font || !text || !*text) return false;
    if (!sdl_text_is_ascii(text)) return false;
    RendererGlyphAtlas *atlas = sdl_glyph_atlas_get(r, r->font, 0);
    if (!atlas) return false;
    return sdl_emit_atlas_text(r, atlas, atlas->glyphs, text, x, y,
                               red, green, blue, alpha, scale);
}

static bool sdl_draw_text_outlined_atlas(Renderer2D *r, const char *text,
                                         float x, float y, uint8_t red,
                                         uint8_t green, uint8_t blue,
                                         uint8_t alpha, uint8_t outline_red,
                                         uint8_t outline_green,
                                         uint8_t outline_blue,
                                         uint8_t outline_alpha, int outline_px,
                                         float scale) {
    if (!r || !r->font || !text || !*text) return false;
    if (!sdl_text_is_ascii(text)) return false;
    TTF_Font *outline_font = sdl_outline_font(r, outline_px);
    if (!outline_font) return false;
    RendererGlyphAtlas *atlas = sdl_glyph_atlas_get(r, outline_font, outline_px);
    if (!atlas || !atlas->has_fill) return false;
    float offset = (float)outline_px * scale;
    if (!sdl_emit_atlas_text(r, atlas, atlas->glyphs, text,
                             x - offset, y - offset,
                             outline_red, outline_green, outline_blue,
                             outline_alpha, scale)) return false;
    return sdl_emit_atlas_text(r, atlas, atlas->fill_glyphs, text, x, y,
                               red, green, blue, alpha, scale);
}

static void sdl_text_cache_unlink(Renderer2D *r, uint16_t link) {
    if (!link) return;
    RendererTextCacheEntry *entry = &r->text_cache[link - 1];
    unsigned bucket = (unsigned)(entry->hash & (RENDERER2D_TEXT_CACHE_BUCKETS - 1));
    uint16_t current = r->text_cache_buckets[bucket];
    uint16_t prev = 0;
    while (current) {
        if (current == link) {
            if (prev) r->text_cache[prev - 1].next = entry->next;
            else r->text_cache_buckets[bucket] = entry->next;
            entry->next = 0;
            return;
        }
        prev = current;
        current = r->text_cache[current - 1].next;
    }
}

static RendererTextCacheEntry *sdl_text_cache_find(Renderer2D *r,
                                                    const char *text,
                                                    int outline_px) {
    size_t length = strlen(text);
    uint64_t hash = sdl_text_hash(text, length, outline_px);
    void *font_key = (void *)r->font;
    if (r->text_cache_last) {
        RendererTextCacheEntry *entry = &r->text_cache[r->text_cache_last - 1];
        if (entry->text && entry->font == font_key &&
            entry->outline_px == outline_px && entry->hash == hash &&
            entry->length == length &&
            memcmp(entry->text, text, length + 1) == 0) {
            entry->last_used = ++r->text_cache_clock;
            return entry;
        }
    }
    unsigned bucket = (unsigned)(hash & (RENDERER2D_TEXT_CACHE_BUCKETS - 1));
    for (uint16_t link = r->text_cache_buckets[bucket]; link;
         link = r->text_cache[link - 1].next) {
        RendererTextCacheEntry *entry = &r->text_cache[link - 1];
        if (entry->text && entry->font == font_key &&
            entry->outline_px == outline_px && entry->hash == hash &&
            entry->length == length &&
            memcmp(entry->text, text, length + 1) == 0) {
            entry->last_used = ++r->text_cache_clock;
            r->text_cache_last = link;
            return entry;
        }
    }
    return NULL;
}

static RendererTextCacheEntry *sdl_text_cache_get(Renderer2D *r, const char *text,
                                                   int outline_px) {
    size_t length = strlen(text);
    uint64_t hash = sdl_text_hash(text, length, outline_px);
    void *font_key = (void *)r->font;
    RendererTextCacheEntry *existing = sdl_text_cache_find(r, text, outline_px);
    if (existing) return existing;
    unsigned bucket = (unsigned)(hash & (RENDERER2D_TEXT_CACHE_BUCKETS - 1));

    TTF_Font *render_font = r->font;
    if (outline_px > 0) {
        render_font = sdl_outline_font(r, outline_px);
        if (!render_font) return NULL;
    }
    SDL_Color white = {255, 255, 255, 255};
    SDL_Surface *surface = TTF_RenderText_Blended(render_font, text, length, white);
    if (!surface) return NULL;
    SDL_Texture *texture = SDL_CreateTextureFromSurface(r->renderer, surface);
    int width = surface->w, height = surface->h;
    SDL_DestroySurface(surface);
    if (!texture) return NULL;
    char *copy = malloc(length + 1);
    if (!copy) {
        SDL_DestroyTexture(texture);
        return NULL;
    }
    memcpy(copy, text, length + 1);

    uint16_t link;
    RendererTextCacheEntry *slot;
    if (r->text_cache_count < RENDERER2D_TEXT_CACHE_SIZE) {
        link = ++r->text_cache_count;
        slot = &r->text_cache[link - 1];
    } else {
        uint16_t victim = 1;
        uint64_t oldest = r->text_cache[0].last_used;
        for (uint16_t i = 2; i <= RENDERER2D_TEXT_CACHE_SIZE; i++) {
            if (r->text_cache[i - 1].last_used < oldest) {
                oldest = r->text_cache[i - 1].last_used;
                victim = i;
            }
        }
        if (r->text_cache_last == victim) r->text_cache_last = 0;
        sdl_text_cache_unlink(r, victim);
        slot = &r->text_cache[victim - 1];
        if (slot->texture) {
            sdl_auto_flush(r);
            SDL_DestroyTexture(slot->texture);
        }
        free(slot->text);
        link = victim;
    }
    slot->text = copy;
    slot->length = length;
    slot->hash = hash;
    slot->texture = texture;
    slot->width = width;
    slot->height = height;
    slot->outline_px = outline_px;
    slot->last_used = ++r->text_cache_clock;
    slot->font = font_key;
    slot->next = r->text_cache_buckets[bucket];
    r->text_cache_buckets[bucket] = link;
    r->text_cache_last = link;
    SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
    return slot;
}
#endif

static bool sdl_draw_text(Renderer2D *r, Renderer2DTexture font,
                          const char *text,
                          float x, float y,
                          uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha,
                          float scale) {
    if (!r || !r->available || !r->renderer || !text) return false;

#ifdef BFE_HAVE_TTF
    if (r->font && *text) {
        if (sdl_draw_text_atlas(r, text, x, y, red, green, blue, alpha, scale))
            return true;
        /* Non-ASCII text uses the cached whole-string texture path. */
        RendererTextCacheEntry *entry = sdl_text_cache_get(r, text, 0);
        if (!entry) return false;
        sdl_auto_flush(r);
        SDL_SetTextureColorMod(entry->texture, red, green, blue);
        SDL_SetTextureAlphaMod(entry->texture, alpha);
        SDL_FRect dst = {x, y, (float)entry->width * scale,
                         (float)entry->height * scale};
        return SDL_RenderTexture(r->renderer, entry->texture, NULL, &dst);
    }
#endif

    if (font == RENDERER2D_TEXTURE_INVALID || font > r->texture_count) return false;

    SDL_Texture *tex = r->textures[font - 1];
    if (!tex) return false;

    float cx = x;
    float cy = y;
    float sw = FONT_W * scale;
    float sh = FONT_H * scale;
    float inv_w = 1.0f / (float)(FONT_W * FONT_CHAR_COUNT);
    for (const char *p = text; *p; p++) {
        unsigned char ch = (unsigned char)*p;
        if (ch < FONT_FIRST_CHAR || ch > FONT_LAST_CHAR) {
            cx += sw * 0.5f;
            continue;
        }
        int idx = ch - FONT_FIRST_CHAR;
        float u0 = (float)(idx * FONT_W) * inv_w;
        float u1 = (float)((idx + 1) * FONT_W) * inv_w;
        if (!sdl_batch_emit_quad(r, tex, cx, cy, sw, sh,
                                 u0, 0.0f, u1, 1.0f,
                                 red, green, blue, alpha)) return false;
        cx += sw;
    }
    return true;
}

static bool sdl_draw_text_outlined(Renderer2D *r, Renderer2DTexture font,
                                   const char *text,
                                   float x, float y,
                                   uint8_t red, uint8_t green, uint8_t blue,
                                   uint8_t alpha,
                                   uint8_t outline_red, uint8_t outline_green,
                                   uint8_t outline_blue, uint8_t outline_alpha,
                                   float outline_px, float scale) {
    if (!r || !r->available || !r->renderer || !text) return false;
    int px = (int)(outline_px + 0.5f);
    if (px < 1) return sdl_draw_text(r, font, text, x, y, red, green, blue, alpha, scale);
    if (px > 16) px = 16;
#ifdef BFE_HAVE_TTF
    if (r->font && *text) {
        if (sdl_draw_text_outlined_atlas(r, text, x, y,
                red, green, blue, alpha,
                outline_red, outline_green, outline_blue, outline_alpha,
                px, scale))
            return true;
        /* Non-ASCII text uses the cached whole-string texture path. */
        RendererTextCacheEntry *fill = sdl_text_cache_get(r, text, 0);
        if (!fill) return false;
        RendererTextCacheEntry *outline = sdl_text_cache_get(r, text, px);
        if (outline) {
            sdl_auto_flush(r);
            SDL_SetTextureColorMod(outline->texture,
                                   outline_red, outline_green, outline_blue);
            SDL_SetTextureAlphaMod(outline->texture, outline_alpha);
            SDL_FRect odst = {x - (float)px * scale, y - (float)px * scale,
                              (float)outline->width * scale,
                              (float)outline->height * scale};
            if (!SDL_RenderTexture(r->renderer, outline->texture, NULL, &odst))
                return false;
            SDL_SetTextureColorMod(fill->texture, red, green, blue);
            SDL_SetTextureAlphaMod(fill->texture, alpha);
            SDL_FRect fdst = {x, y, (float)fill->width * scale,
                              (float)fill->height * scale};
            return SDL_RenderTexture(r->renderer, fill->texture, NULL, &fdst);
        }
    }
#endif
    /* Bitmap-font fallback: draw eight outline offsets plus the fill. */
    for (int oy = -1; oy <= 1; oy++) {
        for (int ox = -1; ox <= 1; ox++) {
            if (ox == 0 && oy == 0) continue;
            if (!sdl_draw_text(r, font, text,
                               x + (float)ox * px * scale,
                               y + (float)oy * px * scale,
                               outline_red, outline_green, outline_blue,
                               outline_alpha, scale)) return false;
        }
    }
    return sdl_draw_text(r, font, text, x, y, red, green, blue, alpha, scale);
}

#ifdef BFE_HAVE_TTF
static uint64_t sdl_measure_hash(const char *text, size_t length) {
    uint64_t hash = UINT64_C(1469598103934665603);
    for (size_t i = 0; i < length; i++) {
        hash ^= (unsigned char)text[i];
        hash *= UINT64_C(1099511628211);
    }
    return hash;
}
#endif

static bool sdl_measure_text(Renderer2D *r, const char *text, float scale,
                             float *width, float *height) {
    if (!r || !r->available || !r->renderer || !text) return false;
#ifdef BFE_HAVE_TTF
    if (r->font) {
        size_t length = strlen(text);
        uint64_t hash = sdl_measure_hash(text, length);
        void *font_key = (void *)r->font;
        if (r->measure_cache_last) {
            RendererTextMeasureEntry *entry =
                &r->measure_cache[r->measure_cache_last - 1];
            if (entry->text && entry->font == font_key &&
                entry->hash == hash && entry->length == length &&
                memcmp(entry->text, text, length + 1) == 0) {
                entry->last_used = ++r->measure_cache_clock;
                if (width) *width = (float)entry->width * scale;
                if (height) *height = (float)entry->height * scale;
                return true;
            }
        }
        unsigned bucket = (unsigned)(hash & (RENDERER2D_MEASURE_CACHE_BUCKETS - 1));
        for (uint16_t link = r->measure_cache_buckets[bucket]; link;
             link = r->measure_cache[link - 1].next) {
            RendererTextMeasureEntry *entry = &r->measure_cache[link - 1];
            if (entry->text && entry->font == font_key &&
                entry->hash == hash && entry->length == length &&
                memcmp(entry->text, text, length + 1) == 0) {
                entry->last_used = ++r->measure_cache_clock;
                r->measure_cache_last = link;
                if (width) *width = (float)entry->width * scale;
                if (height) *height = (float)entry->height * scale;
                return true;
            }
        }
        int w = 0, h = 0;
        if (!TTF_GetStringSize(r->font, text, 0, &w, &h)) return false;
        uint16_t link;
        RendererTextMeasureEntry *slot;
        if (r->measure_cache_count < RENDERER2D_MEASURE_CACHE_SIZE) {
            link = ++r->measure_cache_count;
            slot = &r->measure_cache[link - 1];
        } else {
            uint16_t victim = 1;
            uint64_t oldest = r->measure_cache[0].last_used;
            for (uint16_t i = 2; i <= RENDERER2D_MEASURE_CACHE_SIZE; i++) {
                if (r->measure_cache[i - 1].last_used < oldest) {
                    oldest = r->measure_cache[i - 1].last_used;
                    victim = i;
                }
            }
            if (r->measure_cache_last == victim) r->measure_cache_last = 0;
            /* unlink victim from its bucket */
            RendererTextMeasureEntry *prev_entry = &r->measure_cache[victim - 1];
            unsigned old_bucket = (unsigned)(prev_entry->hash &
                                             (RENDERER2D_MEASURE_CACHE_BUCKETS - 1));
            uint16_t current = r->measure_cache_buckets[old_bucket];
            uint16_t prev = 0;
            while (current) {
                if (current == victim) {
                    if (prev) r->measure_cache[prev - 1].next = prev_entry->next;
                    else r->measure_cache_buckets[old_bucket] = prev_entry->next;
                    prev_entry->next = 0;
                    break;
                }
                prev = current;
                current = r->measure_cache[current - 1].next;
            }
            slot = prev_entry;
            free(slot->text);
            slot->text = NULL;
            link = victim;
        }
        char *copy = malloc(length + 1);
        if (copy) {
            memcpy(copy, text, length + 1);
            slot->text = copy;
            slot->length = length;
            slot->hash = hash;
            slot->width = w;
            slot->height = h;
            slot->last_used = ++r->measure_cache_clock;
            slot->font = font_key;
            slot->next = r->measure_cache_buckets[bucket];
            r->measure_cache_buckets[bucket] = link;
            r->measure_cache_last = link;
        }
        if (width) *width = (float)w * scale;
        if (height) *height = (float)h * scale;
        return true;
    }
#endif
    if (width) *width = FONT_W * (float)strlen(text) * scale;
    if (height) *height = FONT_H * scale;
    return true;
}

#ifdef BFE_HAVE_SDL3
static bool sdl_texture_size_cached(Renderer2D *r, SDL_Texture *tex,
                                    float *width, float *height) {
    if (!r || !tex) return false;
    if (r->size_cache_tex == tex) {
        if (width) *width = r->size_cache_w;
        if (height) *height = r->size_cache_h;
        return true;
    }
    float w = 0, h = 0;
    if (!SDL_GetTextureSize(tex, &w, &h)) return false;
    r->size_cache_tex = tex;
    r->size_cache_w = w;
    r->size_cache_h = h;
    if (width) *width = w;
    if (height) *height = h;
    return true;
}

static bool sdl_set_scale_mode_cached(Renderer2D *r, SDL_Texture *tex,
                                      SDL_ScaleMode mode) {
    if (r->scale_cache_tex == tex && r->scale_cache_mode == mode) return true;
    if (!SDL_SetTextureScaleMode(tex, mode)) return false;
    r->scale_cache_tex = tex;
    r->scale_cache_mode = mode;
    return true;
}

static bool sdl_batch_reserve_vertices(Renderer2D *r, int extra_vertices,
                                       int extra_indices) {
    if (r->batch_vertex_count + extra_vertices > r->batch_vertex_capacity) {
        int next = r->batch_vertex_capacity ? r->batch_vertex_capacity : 256;
        while (next < r->batch_vertex_count + extra_vertices) next *= 2;
        SDL_Vertex *resized = realloc(r->batch_vertices,
                                      (size_t)next * sizeof(*resized));
        if (!resized) return false;
        r->batch_vertices = resized;
        r->batch_vertex_capacity = next;
    }
    if (r->batch_index_count + extra_indices > r->batch_index_capacity) {
        int next = r->batch_index_capacity ? r->batch_index_capacity : 384;
        while (next < r->batch_index_count + extra_indices) next *= 2;
        int *resized = realloc(r->batch_indices, (size_t)next * sizeof(*resized));
        if (!resized) return false;
        r->batch_indices = resized;
        r->batch_index_capacity = next;
    }
    return true;
}

static bool sdl_batch_flush_geometry(Renderer2D *r) {
    bool ok = true;
    if (r->batch_vertex_count > 0 && r->batch_index_count > 0) {
        ok = SDL_RenderGeometry(r->renderer, r->batch_geom_texture,
                                r->batch_vertices, r->batch_vertex_count,
                                r->batch_indices, r->batch_index_count);
    }
    r->batch_vertex_count = 0;
    r->batch_index_count = 0;
    r->batch_geom_texture = NULL;
    return ok;
}

static bool sdl_batch_set_texture(Renderer2D *r, SDL_Texture *texture) {
    if (r->batch_geom_texture == texture) return true;
    bool ok = sdl_batch_flush_geometry(r);
    r->batch_geom_texture = texture;
    if (texture) {
        if (!SDL_SetTextureColorMod(texture, 255, 255, 255) ||
            !SDL_SetTextureAlphaMod(texture, 255)) return false;
    }
    return ok;
}

static bool sdl_geom_emit_quad_points(Renderer2D *r, SDL_Texture *texture,
                                      const SDL_FPoint p[4],
                                      float u0, float v0, float u1, float v1,
                                      uint8_t red, uint8_t green, uint8_t blue,
                                      uint8_t alpha) {
    if (!sdl_batch_set_texture(r, texture)) return false;
    if (!sdl_batch_reserve_vertices(r, 4, 6)) return false;
    int base = r->batch_vertex_count;
    float cr = red / 255.0f, cg = green / 255.0f, cb = blue / 255.0f,
          ca = alpha / 255.0f;
    SDL_Vertex *v = r->batch_vertices + base;
    v[0] = (SDL_Vertex){p[0], {cr, cg, cb, ca}, {u0, v0}};
    v[1] = (SDL_Vertex){p[1], {cr, cg, cb, ca}, {u1, v0}};
    v[2] = (SDL_Vertex){p[2], {cr, cg, cb, ca}, {u1, v1}};
    v[3] = (SDL_Vertex){p[3], {cr, cg, cb, ca}, {u0, v1}};
    int *idx = r->batch_indices + r->batch_index_count;
    idx[0] = base; idx[1] = base + 1; idx[2] = base + 2;
    idx[3] = base; idx[4] = base + 2; idx[5] = base + 3;
    r->batch_vertex_count += 4;
    r->batch_index_count += 6;
    return true;
}

static bool sdl_batch_emit_quad(Renderer2D *r, SDL_Texture *texture,
                                float x, float y, float w, float h,
                                float u0, float v0, float u1, float v1,
                                uint8_t red, uint8_t green, uint8_t blue,
                                uint8_t alpha) {
    SDL_FPoint p[4] = {{x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}};
    return sdl_geom_emit_quad_points(r, texture, p, u0, v0, u1, v1,
                                     red, green, blue, alpha);
}

static bool sdl_batch_emit_line_quad(Renderer2D *r, float x1, float y1,
                                     float x2, float y2, float thickness,
                                     uint8_t red, uint8_t green, uint8_t blue,
                                     uint8_t alpha) {
    float dx = x2 - x1, dy = y2 - y1;
    float length = sqrtf(dx * dx + dy * dy);
    if (length <= 0.0001f) {
        return sdl_batch_emit_quad(r, NULL, x1 - thickness * 0.5f,
                                   y1 - thickness * 0.5f, thickness, thickness,
                                   0, 0, 0, 0, red, green, blue, alpha);
    }
    float nx = -dy / length * thickness * 0.5f;
    float ny = dx / length * thickness * 0.5f;
    SDL_FPoint p[4] = {
        {x1 + nx, y1 + ny}, {x2 + nx, y2 + ny},
        {x2 - nx, y2 - ny}, {x1 - nx, y1 - ny}
    };
    return sdl_geom_emit_quad_points(r, NULL, p, 0, 0, 0, 0,
                                     red, green, blue, alpha);
}

static bool sdl_batch_push_command(Renderer2D *r, const Renderer2DBatchCommand *cmd) {
    if (!r || !r->available || !r->renderer) return false;
    if (!r->batch_active) r->batch_active = true;
    if (r->batch_command_count >= r->batch_command_capacity) {
        size_t next = r->batch_command_capacity ? r->batch_command_capacity * 2 : 256;
        Renderer2DBatchCommand *resized = realloc(r->batch_commands,
                                                  next * sizeof(*resized));
        if (!resized) return false;
        r->batch_commands = resized;
        r->batch_command_capacity = next;
    }
    r->batch_commands[r->batch_command_count++] = *cmd;
    return true;
}

static bool sdl_batch_begin(Renderer2D *r) {
    if (!r || !r->available || !r->renderer) return false;
    sdl_auto_flush(r);
    r->batch_active = true;
    r->batch_command_count = 0;
    return true;
}

static bool sdl_batch_rect(Renderer2D *r, float x, float y, float w, float h,
                           uint8_t red, uint8_t green, uint8_t blue,
                           uint8_t alpha, bool filled) {
    Renderer2DBatchCommand cmd = {0};
    cmd.kind = R2D_BATCH_RECT;
    cmd.x = x; cmd.y = y; cmd.w = w; cmd.h = h;
    cmd.r = red; cmd.g = green; cmd.b = blue; cmd.a = alpha;
    cmd.filled = filled;
    return sdl_batch_push_command(r, &cmd);
}

static bool sdl_batch_line(Renderer2D *r, float x1, float y1, float x2, float y2,
                           uint8_t red, uint8_t green, uint8_t blue,
                           uint8_t alpha, float thickness) {
    Renderer2DBatchCommand cmd = {0};
    cmd.kind = R2D_BATCH_LINE;
    cmd.x = x1; cmd.y = y1; cmd.x2 = x2; cmd.y2 = y2;
    cmd.thickness = thickness;
    cmd.r = red; cmd.g = green; cmd.b = blue; cmd.a = alpha;
    return sdl_batch_push_command(r, &cmd);
}

static bool sdl_batch_flush(Renderer2D *r);

static bool sdl_batch_text(Renderer2D *r, Renderer2DTexture font,
                           const char *text, float x, float y,
                           uint8_t red, uint8_t green, uint8_t blue,
                           uint8_t alpha, float scale) {
    if (!r || !r->available || !r->renderer || !text) return false;
#ifdef BFE_HAVE_TTF
    if (r->font && *text) {
        RendererTextCacheEntry *entry = sdl_text_cache_find(r, text, 0);
        if (!entry) {
            if (r->batch_active) {
                if (!sdl_batch_flush(r)) return false;
            }
            entry = sdl_text_cache_get(r, text, 0);
        }
        if (!entry) return false;
        Renderer2DBatchCommand cmd = {0};
        cmd.kind = R2D_BATCH_TEXT;
        cmd.x = x; cmd.y = y;
        cmd.w = (float)entry->width * scale;
        cmd.h = (float)entry->height * scale;
        cmd.r = red; cmd.g = green; cmd.b = blue; cmd.a = alpha;
        cmd.texture = entry->texture;
        return sdl_batch_push_command(r, &cmd);
    }
#endif
    (void)font; (void)x; (void)y; (void)red; (void)green; (void)blue;
    (void)alpha; (void)scale;
    return false;
}

static bool sdl_batch_texture(Renderer2D *r, Renderer2DTexture texture,
                              float x, float y, float w, float h,
                              float rotation, float scale_x, float scale_y) {
    if (!r || !r->available || !r->renderer ||
        texture == RENDERER2D_TEXTURE_INVALID || texture > r->texture_count ||
        !r->textures[texture - 1]) return false;
    Renderer2DBatchCommand cmd = {0};
    cmd.kind = R2D_BATCH_TEXTURE;
    cmd.texture_handle = texture;
    cmd.texture = r->textures[texture - 1];
    cmd.x = x; cmd.y = y; cmd.w = w; cmd.h = h;
    cmd.rotation = rotation;
    cmd.scale_x = scale_x; cmd.scale_y = scale_y;
    return sdl_batch_push_command(r, &cmd);
}

static bool sdl_batch_texture_region(Renderer2D *r, Renderer2DTexture texture,
                                     float sx, float sy, float sw, float sh,
                                     float x, float y, float w, float h,
                                     bool flip_x, bool flip_y, float rotation) {
    if (!r || !r->available || !r->renderer || texture == 0 ||
        texture > r->texture_count || !r->textures[texture - 1])
        return false;
    Renderer2DBatchCommand cmd = {0};
    cmd.kind = R2D_BATCH_TEXTURE_REGION;
    cmd.texture_handle = texture;
    cmd.texture = r->textures[texture - 1];
    cmd.sx = sx; cmd.sy = sy; cmd.sw = sw; cmd.sh = sh;
    cmd.x = x; cmd.y = y; cmd.w = w; cmd.h = h;
    cmd.flip_x = flip_x; cmd.flip_y = flip_y; cmd.rotation = rotation;
    return sdl_batch_push_command(r, &cmd);
}

static void sdl_auto_flush(Renderer2D *r) {
    if (!r) return;
    if (r->batch_active) sdl_batch_flush(r);
    if (r->available && r->renderer) sdl_batch_flush_geometry(r);
}

static bool sdl_batch_flush(Renderer2D *r) {
    if (!r || !r->available || !r->renderer) return false;
    bool ok = true;
    for (size_t i = 0; i < r->batch_command_count; i++) {
        Renderer2DBatchCommand *cmd = &r->batch_commands[i];
        if (cmd->kind == R2D_BATCH_RECT) {
            if (cmd->filled) {
                if (!sdl_batch_emit_quad(r, NULL, cmd->x, cmd->y,
                                         cmd->w, cmd->h, 0, 0, 0, 0,
                                         cmd->r, cmd->g, cmd->b, cmd->a))
                    ok = false;
            } else {
                float t = 1.0f;
                if (!sdl_batch_emit_quad(r, NULL, cmd->x, cmd->y,
                                         cmd->w, t, 0, 0, 0, 0,
                                         cmd->r, cmd->g, cmd->b, cmd->a)) ok = false;
                if (!sdl_batch_emit_quad(r, NULL, cmd->x, cmd->y + cmd->h - t,
                                         cmd->w, t, 0, 0, 0, 0,
                                         cmd->r, cmd->g, cmd->b, cmd->a)) ok = false;
                if (!sdl_batch_emit_quad(r, NULL, cmd->x, cmd->y,
                                         t, cmd->h, 0, 0, 0, 0,
                                         cmd->r, cmd->g, cmd->b, cmd->a)) ok = false;
                if (!sdl_batch_emit_quad(r, NULL, cmd->x + cmd->w - t, cmd->y,
                                         t, cmd->h, 0, 0, 0, 0,
                                         cmd->r, cmd->g, cmd->b, cmd->a)) ok = false;
            }
        } else if (cmd->kind == R2D_BATCH_LINE) {
            if (!sdl_batch_emit_line_quad(r, cmd->x, cmd->y, cmd->x2, cmd->y2,
                                          cmd->thickness, cmd->r, cmd->g,
                                          cmd->b, cmd->a)) ok = false;
        } else if (cmd->kind == R2D_BATCH_TEXT) {
            if (!sdl_batch_emit_quad(r, cmd->texture, cmd->x, cmd->y,
                                     cmd->w, cmd->h, 0, 0, 1, 1,
                                     cmd->r, cmd->g, cmd->b, cmd->a)) ok = false;
        } else if (cmd->kind == R2D_BATCH_TEXTURE) {
            if (cmd->rotation != 0.0f) {
                if (!sdl_draw_texture(r, cmd->texture_handle, cmd->x, cmd->y,
                                      cmd->w, cmd->h, cmd->rotation,
                                      cmd->scale_x, cmd->scale_y)) ok = false;
            } else {
                float dw = cmd->w * cmd->scale_x;
                float dh = cmd->h * cmd->scale_y;
                if (!sdl_batch_emit_quad(r, cmd->texture,
                                         cmd->x - dw * 0.5f, cmd->y - dh * 0.5f,
                                         dw, dh, 0, 0, 1, 1,
                                         255, 255, 255, 255)) ok = false;
            }
        } else if (cmd->kind == R2D_BATCH_TEXTURE_REGION) {
            SDL_Texture *tex = cmd->texture;
            float tw = 0, th = 0;
            if (!tex || !sdl_texture_size_cached(r, tex, &tw, &th) ||
                cmd->sx < 0 || cmd->sy < 0 || cmd->sw <= 0 || cmd->sh <= 0 ||
                cmd->w <= 0 || cmd->h <= 0 || cmd->sx + cmd->sw > tw ||
                cmd->sy + cmd->sh > th) {
                ok = false;
            } else if (cmd->rotation != 0.0f) {
                if (!sdl_draw_texture_region(r, cmd->texture_handle,
                                             cmd->sx, cmd->sy, cmd->sw, cmd->sh,
                                             cmd->x, cmd->y, cmd->w, cmd->h,
                                             cmd->flip_x, cmd->flip_y,
                                             cmd->rotation)) ok = false;
            } else {
                float u0 = cmd->sx / tw, v0 = cmd->sy / th;
                float u1 = (cmd->sx + cmd->sw) / tw;
                float v1 = (cmd->sy + cmd->sh) / th;
                if (cmd->flip_x) { float t = u0; u0 = u1; u1 = t; }
                if (cmd->flip_y) { float t = v0; v0 = v1; v1 = t; }
                if (!sdl_set_scale_mode_cached(r, tex, SDL_SCALEMODE_NEAREST)) ok = false;
                if (!sdl_batch_emit_quad(r, tex, cmd->x, cmd->y,
                                         cmd->w, cmd->h, u0, v0, u1, v1,
                                         255, 255, 255, 255)) ok = false;
            }
        }
    }
    if (!sdl_batch_flush_geometry(r)) ok = false;
    r->batch_command_count = 0;
    r->batch_active = false;
    return ok;
}
#endif

static bool sdl_mouse_pos(Renderer2D *r, int *mx, int *my) {
    if (!mx || !my) return false;
#ifdef BFE_HAVE_SDL3
    if (!r || !r->renderer) return false;
    float fx = 0, fy = 0;
    Uint32 buttons = SDL_GetMouseState(&fx, &fy);
    float rx = fx, ry = fy;
    /* Window pointer coordinates (which may be HiDPI points or scaled by a
       logical canvas) must be converted into the renderer canvas space that
       drawing and renderer-size use. Fall back to raw window coordinates if
       SDL cannot convert instead of returning nil and spamming errors. */
    if (SDL_RenderCoordinatesFromWindow(r->renderer, fx, fy, &rx, &ry)) {
        fx = rx;
        fy = ry;
    }
    *mx = (int)fx;
    *my = (int)fy;
    (void)buttons;
    return true;
#else
    *mx = 0; *my = 0;
    return false;
#endif
}

#endif /* BFE_HAVE_SDL3 */

/* ============================ PUBLIC API ============================ */

Renderer2D *renderer_2d_create(void) {
#ifndef BFE_HAVE_SDL3
    return stub_create();
#else
    return sdl_create();
#endif
}

void renderer_2d_destroy(Renderer2D **r) {
#ifndef BFE_HAVE_SDL3
    stub_destroy(r);
#else
    sdl_destroy(r);
#endif
}

bool renderer_2d_init(Renderer2D *r, int width, int height, const char *title) {
#ifndef BFE_HAVE_SDL3
    return stub_init(r, width, height, title);
#else
    return sdl_init(r, width, height, title);
#endif
}

void renderer_2d_shutdown(Renderer2D *r) {
#ifndef BFE_HAVE_SDL3
    stub_shutdown(r);
#else
    sdl_shutdown(r);
#endif
}

bool renderer_2d_begin_frame(Renderer2D *r) {
#ifndef BFE_HAVE_SDL3
    return stub_begin_frame(r);
#else
    return sdl_begin_frame(r);
#endif
}

bool renderer_2d_end_frame(Renderer2D *r) {
#ifndef BFE_HAVE_SDL3
    return stub_end_frame(r);
#else
    return sdl_end_frame(r);
#endif
}

bool renderer_2d_present(Renderer2D *r) {
#ifndef BFE_HAVE_SDL3
    return stub_present(r);
#else
    return sdl_present(r);
#endif
}

bool renderer_2d_clear(Renderer2D *r, uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha) {
#ifndef BFE_HAVE_SDL3
    return stub_clear(r, red, green, blue, alpha);
#else
    return sdl_clear(r, red, green, blue, alpha);
#endif
}

Renderer2DTexture renderer_2d_load_texture(Renderer2D *r, const char *path) {
#ifndef BFE_HAVE_SDL3
    return stub_load_texture(r, path);
#else
    return sdl_load_palette_texture(r, path, NULL, 0);
#endif
}

Renderer2DTexture renderer_2d_load_palette_texture(Renderer2D *r, const char *path,
                                                   const Renderer2DColorSwap *swaps,
                                                   unsigned int count) {
#ifndef BFE_HAVE_SDL3
    (void)swaps; (void)count;
    return stub_load_texture(r, path);
#else
    return sdl_load_palette_texture(r, path, swaps, count);
#endif
}

void renderer_2d_free_texture(Renderer2D *r, Renderer2DTexture texture) {
#ifndef BFE_HAVE_SDL3
    stub_free_texture(r, texture);
#else
    sdl_free_texture(r, texture);
#endif
}

bool renderer_2d_draw_texture(Renderer2D *r, Renderer2DTexture texture,
                              float x, float y, float w, float h,
                              float rotation, float scale_x, float scale_y) {
#ifndef BFE_HAVE_SDL3
    return stub_draw_texture(r, texture, x, y, w, h, rotation, scale_x, scale_y);
#else
    return sdl_draw_texture(r, texture, x, y, w, h, rotation, scale_x, scale_y);
#endif
}

bool renderer_2d_draw_texture_region_rotated(Renderer2D *r, Renderer2DTexture texture,
                                             float sx, float sy, float sw, float sh,
                                             float x, float y, float w, float h,
                                             bool flip_x, bool flip_y, float rotation) {
#ifndef BFE_HAVE_SDL3
    (void)r; (void)texture; (void)sx; (void)sy; (void)sw; (void)sh;
    (void)x; (void)y; (void)w; (void)h; (void)flip_x; (void)flip_y; (void)rotation;
    return false;
#else
    return sdl_draw_texture_region(r, texture, sx, sy, sw, sh, x, y, w, h,
                                   flip_x, flip_y, rotation);
#endif
}

bool renderer_2d_image_pixel(const char *path, int x, int y, uint8_t rgba[4]) {
#ifndef BFE_HAVE_SDL3
    (void)path; (void)x; (void)y; (void)rgba;
    return false;
#else
    if (!path || !rgba) {
        fprintf(stderr, "[RENDERER] Image pixel requires a path and output buffer\n");
        return false;
    }
    beal_stat_struct current;
    if (bfe_image_stat(path, &current) != 0) {
        fprintf(stderr, "[RENDERER] Cannot stat image %s: %s\n", path, strerror(errno));
        clear_image_pixel_cache();
        return false;
    }
    if (!image_pixel_cache.path || strcmp(image_pixel_cache.path, path) != 0 ||
        !same_image_version(&image_pixel_cache.file_version, &current)) {
        clear_image_pixel_cache();
        int width, height, channels;
        stbi_uc *pixels = stbi_load(path, &width, &height, &channels, 4);
        if (!pixels) {
            fprintf(stderr, "[RENDERER] Cannot read image %s: %s\n", path, stbi_failure_reason());
            return false;
        }
        beal_stat_struct after;
        if (bfe_image_stat(path, &after) != 0 ||
            !same_image_version(&current, &after)) {
            fprintf(stderr, "[RENDERER] Image changed while reading: %s\n", path);
            stbi_image_free(pixels);
            return false;
        }
        size_t length = strlen(path) + 1;
        char *copy = malloc(length);
        if (!copy) {
            fprintf(stderr, "[RENDERER] Cannot cache image path: out of memory\n");
            stbi_image_free(pixels);
            return false;
        }
        memcpy(copy, path, length);
        image_pixel_cache.path = copy;
        image_pixel_cache.pixels = pixels;
        image_pixel_cache.width = width;
        image_pixel_cache.height = height;
        image_pixel_cache.file_version = after;
    }
    if (x < 0 || y < 0 || x >= image_pixel_cache.width || y >= image_pixel_cache.height) {
        fprintf(stderr, "[RENDERER] Image pixel out of bounds: %s (%d, %d)\n", path, x, y);
        return false;
    }
    memcpy(rgba, image_pixel_cache.pixels +
                 ((size_t)y * (size_t)image_pixel_cache.width + (size_t)x) * 4, 4);
    return true;
#endif
}

bool renderer_2d_image_size(const char *path, int *width, int *height) {
#ifndef BFE_HAVE_SDL3
    (void)path; (void)width; (void)height;
    return false;
#else
    int channels;
    if (!stbi_info(path, width, height, &channels)) {
        fprintf(stderr, "[RENDERER] Cannot read image %s: %s\n", path, stbi_failure_reason());
        return false;
    }
    return true;
#endif
}

bool renderer_2d_draw_rect(Renderer2D *r, float x, float y, float w, float h,
                           uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha,
                           bool filled) {
#ifndef BFE_HAVE_SDL3
    return stub_draw_rect(r, x, y, w, h, red, green, blue, alpha, filled);
#else
    return sdl_draw_rect(r, x, y, w, h, red, green, blue, alpha, filled);
#endif
}

bool renderer_2d_draw_line(Renderer2D *r, float x1, float y1, float x2, float y2,
                           float thickness,
                           uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha) {
#ifndef BFE_HAVE_SDL3
    return stub_draw_line(r, x1, y1, x2, y2, thickness, red, green, blue, alpha);
#else
    return sdl_draw_line(r, x1, y1, x2, y2, thickness, red, green, blue, alpha);
#endif
}

void renderer_2d_size(Renderer2D *r, int *width, int *height) {
#ifndef BFE_HAVE_SDL3
    stub_size(r, width, height);
#else
    sdl_size(r, width, height);
#endif
}

bool renderer_2d_set_size(Renderer2D *r, int width, int height) {
#ifndef BFE_HAVE_SDL3
    return stub_set_size(r, width, height);
#else
    return sdl_set_size(r, width, height);
#endif
}

bool renderer_2d_set_window_mode(Renderer2D *r, Renderer2DWindowMode mode) {
#ifndef BFE_HAVE_SDL3
    return stub_set_window_mode(r, mode);
#else
    return sdl_set_window_mode(r, mode);
#endif
}

Renderer2DWindowMode renderer_2d_window_mode(Renderer2D *r) {
#ifndef BFE_HAVE_SDL3
    return stub_window_mode(r);
#else
    return sdl_window_mode(r);
#endif
}

#ifdef BFE_HAVE_SDL3
static bool sdl_set_text_input(Renderer2D *r, bool enabled) {
    if (!r || !r->available || !r->window) return false;
#ifdef __EMSCRIPTEN__
    (void)enabled;
    return false;
#else
    if (enabled) return SDL_StartTextInput(r->window);
    SDL_StopTextInput(r->window);
    return true;
#endif
}
#endif

bool renderer_2d_set_text_input(Renderer2D *r, bool enabled) {
#ifndef BFE_HAVE_SDL3
    return stub_set_text_input(r, enabled);
#else
    return sdl_set_text_input(r, enabled);
#endif
}

bool renderer_2d_set_vsync(Renderer2D *r, bool enabled) {
#ifndef BFE_HAVE_SDL3
    return stub_set_vsync(r, enabled);
#else
    return sdl_set_vsync(r, enabled);
#endif
}

bool renderer_2d_vsync(Renderer2D *r) {
#ifndef BFE_HAVE_SDL3
    return stub_vsync(r);
#else
    return sdl_vsync(r);
#endif
}

bool renderer_2d_display_usable_bounds(Renderer2D *r, int bounds[4]) {
#ifndef BFE_HAVE_SDL3
    return stub_display_usable_bounds(r, bounds);
#else
    return sdl_display_usable_bounds(r, bounds);
#endif
}

bool renderer_2d_center_window(Renderer2D *r) {
#ifndef BFE_HAVE_SDL3
    return stub_center_window(r);
#else
    return sdl_center_window(r);
#endif
}

Renderer2DTexture renderer_2d_gradient_atlas(Renderer2D *r) {
#ifndef BFE_HAVE_SDL3
    return stub_gradient_atlas(r);
#else
    return sdl_gradient_atlas(r);
#endif
}

bool renderer_2d_set_font(Renderer2D *r, const char *path) {
#ifndef BFE_HAVE_SDL3
    return stub_set_font(r, path);
#else
#ifdef BFE_HAVE_TTF
    return sdl_set_font(r, path);
#else
    (void)r; (void)path;
    return false;
#endif
#endif
}

bool renderer_2d_reset_font(Renderer2D *r) {
#ifndef BFE_HAVE_SDL3
    return stub_reset_font(r);
#else
#ifdef BFE_HAVE_TTF
    return sdl_reset_font(r);
#else
    (void)r;
    return false;
#endif
#endif
}

bool renderer_2d_push_default_font(Renderer2D *r) {
#ifndef BFE_HAVE_SDL3
    return stub_push_default_font(r);
#else
#ifdef BFE_HAVE_TTF
    return sdl_push_default_font(r);
#else
    (void)r;
    return false;
#endif
#endif
}

bool renderer_2d_pop_font(Renderer2D *r) {
#ifndef BFE_HAVE_SDL3
    return stub_pop_font(r);
#else
#ifdef BFE_HAVE_TTF
    return sdl_pop_font(r);
#else
    (void)r;
    return false;
#endif
#endif
}

Renderer2DTexture renderer_2d_font_texture(Renderer2D *r) {
#ifndef BFE_HAVE_SDL3
    return stub_font_texture(r);
#else
    return sdl_font_texture(r);
#endif
}

bool renderer_2d_draw_text(Renderer2D *r, Renderer2DTexture font,
                           const char *text,
                           float x, float y,
                           uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha,
                           float scale) {
#ifndef BFE_HAVE_SDL3
    return stub_draw_text(r, font, text, x, y, red, green, blue, alpha, scale);
#else
    return sdl_draw_text(r, font, text, x, y, red, green, blue, alpha, scale);
#endif
}

bool renderer_2d_draw_text_outlined(Renderer2D *r, Renderer2DTexture font,
                                    const char *text,
                                    float x, float y,
                                    uint8_t red, uint8_t green, uint8_t blue,
                                    uint8_t alpha,
                                    uint8_t outline_red, uint8_t outline_green,
                                    uint8_t outline_blue, uint8_t outline_alpha,
                                    float outline_px, float scale) {
#ifndef BFE_HAVE_SDL3
    return stub_draw_text_outlined(r, font, text, x, y, red, green, blue, alpha,
                                   outline_red, outline_green, outline_blue,
                                   outline_alpha, outline_px, scale);
#else
    return sdl_draw_text_outlined(r, font, text, x, y, red, green, blue, alpha,
                                  outline_red, outline_green, outline_blue,
                                  outline_alpha, outline_px, scale);
#endif
}

bool renderer_2d_mouse_pos(Renderer2D *r, int *mx, int *my) {
#ifndef BFE_HAVE_SDL3
    return stub_mouse_pos(r, mx, my);
#else
    return sdl_mouse_pos(r, mx, my);
#endif
}

#ifdef BFE_HAVE_SDL3
static bool sdl_set_cursor(Renderer2D *r, Renderer2DCursor cursor) {
    if (!r || !r->available || !r->window ||
        cursor < 0 || cursor >= RENDERER2D_CURSOR_COUNT)
        return false;
    static const SDL_SystemCursor shapes[RENDERER2D_CURSOR_COUNT] = {
        SDL_SYSTEM_CURSOR_DEFAULT,
        SDL_SYSTEM_CURSOR_EW_RESIZE,
        SDL_SYSTEM_CURSOR_NS_RESIZE,
        SDL_SYSTEM_CURSOR_NWSE_RESIZE,
        SDL_SYSTEM_CURSOR_NESW_RESIZE,
        SDL_SYSTEM_CURSOR_MOVE,
    };
    int index = (int)cursor;
    if (!r->cursors[index]) {
        r->cursors[index] = SDL_CreateSystemCursor(shapes[index]);
        if (!r->cursors[index]) return false;
    }
    if (r->active_cursor != index) {
        if (!SDL_SetCursor(r->cursors[index])) return false;
        r->active_cursor = index;
    }
    return true;
}
#endif

bool renderer_2d_set_cursor(Renderer2D *r, Renderer2DCursor cursor) {
#ifndef BFE_HAVE_SDL3
    return stub_set_cursor(r, cursor);
#else
    return sdl_set_cursor(r, cursor);
#endif
}

static bool sdl_set_mouse_capture(Renderer2D *r, bool capture) {
    if (!r || !r->available || !r->window) return false;
    if (capture) {
        int ww = 0, hh = 0, wx = 0, wy = 0;
        SDL_GetWindowSize(r->window, &ww, &hh);
        if (ww < 1) ww = 1;
        if (hh < 1) hh = 1;
        SDL_Rect lock_rect;
        lock_rect.x = ww / 2;
        lock_rect.y = hh / 2;
        lock_rect.w = 1;
        lock_rect.h = 1;
        if (!SDL_SetWindowRelativeMouseMode(r->window, true)) return false;
        SDL_SetWindowMouseGrab(r->window, true);
        /* Confine and park the OS cursor at the window centre; relative mode
         * still feeds raw motion deltas while the pointer stays centred. */
        SDL_SetWindowMouseRect(r->window, &lock_rect);
        SDL_GetWindowPosition(r->window, &wx, &wy);
        SDL_WarpMouseGlobal((float)wx + (float)ww * 0.5f,
                            (float)wy + (float)hh * 0.5f);
        SDL_WarpMouseInWindow(r->window, (float)ww * 0.5f,
                              (float)hh * 0.5f);
    } else {
        SDL_SetWindowMouseRect(r->window, NULL);
        SDL_SetWindowMouseGrab(r->window, false);
        if (!SDL_SetWindowRelativeMouseMode(r->window, false)) return false;
    }
    return true;
}

bool renderer_2d_set_mouse_capture(Renderer2D *r, bool capture) {
#ifndef BFE_HAVE_SDL3
    return stub_set_mouse_capture(r, capture);
#else
    return sdl_set_mouse_capture(r, capture);
#endif
}

bool renderer_2d_measure_text(Renderer2D *r, const char *text, float scale,
                              float *width, float *height) {
#ifndef BFE_HAVE_SDL3
    return stub_measure_text(r, text, scale, width, height);
#else
    return sdl_measure_text(r, text, scale, width, height);
#endif
}

Renderer2DTexture renderer_2d_load_rgba_texture(Renderer2D *r, uint8_t *pixels,
                                                int width, int height,
                                                const Renderer2DColorSwap *swaps,
                                                unsigned int count) {
#ifndef BFE_HAVE_SDL3
    return stub_load_rgba_texture(r, pixels, width, height, swaps, count);
#else
    return sdl_load_rgba_texture(r, pixels, width, height, swaps, count,
                                 "rgba texture");
#endif
}

Renderer2DTexture renderer_2d_create_texture_rgba(Renderer2D *r, const uint8_t *pixels,
                                                  int width, int height) {
#ifndef BFE_HAVE_SDL3
    return stub_create_texture_rgba(r, pixels, width, height);
#else
    return sdl_create_texture_rgba(r, pixels, width, height);
#endif
}

bool renderer_2d_draw_triangles(Renderer2D *r, Renderer2DTexture texture,
                                const Renderer2DVertex *vertices, int vertex_count,
                                const int *indices, int index_count) {
#ifndef BFE_HAVE_SDL3
    return stub_draw_triangles(r, texture, vertices, vertex_count, indices, index_count);
#else
    return sdl_draw_triangles(r, texture, vertices, vertex_count, indices, index_count);
#endif
}

bool renderer_2d_batch_begin(Renderer2D *r) {
#ifndef BFE_HAVE_SDL3
    return stub_batch_begin(r);
#else
    return sdl_batch_begin(r);
#endif
}
bool renderer_2d_batch_rect(Renderer2D *r, float x, float y, float w, float h,
                            uint8_t red, uint8_t green, uint8_t blue,
                            uint8_t alpha, bool filled) {
#ifndef BFE_HAVE_SDL3
    return stub_batch_rect(r, x, y, w, h, red, green, blue, alpha, filled);
#else
    return sdl_batch_rect(r, x, y, w, h, red, green, blue, alpha, filled);
#endif
}
bool renderer_2d_batch_line(Renderer2D *r, float x1, float y1, float x2, float y2,
                            uint8_t red, uint8_t green, uint8_t blue,
                            uint8_t alpha, float thickness) {
#ifndef BFE_HAVE_SDL3
    return stub_batch_line(r, x1, y1, x2, y2, red, green, blue, alpha, thickness);
#else
    return sdl_batch_line(r, x1, y1, x2, y2, red, green, blue, alpha, thickness);
#endif
}
bool renderer_2d_batch_text(Renderer2D *r, Renderer2DTexture font,
                            const char *text, float x, float y,
                            uint8_t red, uint8_t green, uint8_t blue,
                            uint8_t alpha, float scale) {
#ifndef BFE_HAVE_SDL3
    return stub_batch_text(r, font, text, x, y, red, green, blue, alpha, scale);
#else
    return sdl_batch_text(r, font, text, x, y, red, green, blue, alpha, scale);
#endif
}
bool renderer_2d_batch_texture(Renderer2D *r, Renderer2DTexture texture,
                               float x, float y, float w, float h,
                               float rotation, float scale_x, float scale_y) {
#ifndef BFE_HAVE_SDL3
    return stub_batch_texture(r, texture, x, y, w, h, rotation, scale_x, scale_y);
#else
    return sdl_batch_texture(r, texture, x, y, w, h, rotation, scale_x, scale_y);
#endif
}
bool renderer_2d_batch_texture_region(Renderer2D *r, Renderer2DTexture texture,
                                      float sx, float sy, float sw, float sh,
                                      float x, float y, float w, float h,
                                      bool flip_x, bool flip_y, float rotation) {
#ifndef BFE_HAVE_SDL3
    return stub_batch_texture_region(r, texture, sx, sy, sw, sh, x, y, w, h,
                                     flip_x, flip_y, rotation);
#else
    return sdl_batch_texture_region(r, texture, sx, sy, sw, sh, x, y, w, h,
                                    flip_x, flip_y, rotation);
#endif
}
bool renderer_2d_batch_flush(Renderer2D *r) {
#ifndef BFE_HAVE_SDL3
    return stub_batch_flush(r);
#else
    return sdl_batch_flush(r);
#endif
}

void renderer_2d_flush(Renderer2D *r) {
#ifdef BFE_HAVE_SDL3
    if (r && r->available && r->renderer) {
        sdl_auto_flush(r);
        SDL_FlushRenderer(r->renderer);
    }
#else
    (void)r;
#endif
}
