#ifndef RENDERER_2D_H
#define RENDERER_2D_H

#include <stdbool.h>
#include <stdint.h>

/*
 * RENDERER_2D.H
 *
 * Minimal pluggable 2D renderer backend.
 *
 * C owns the graphics API (SDL3). BEAL owns what to draw and when — including
 * the camera. Camera transforms (translation, rotation, zoom) are pure math
 * and belong in BEAL, not C. C only draws at screen-space coordinates.
 *
 * A texture handle is an opaque uint32 returned by renderer_2d_load_texture.
 * BEAL stores handles in entities or define-persistent state.
 *
 * When no backend is available (headless mode, or SDL3 not installed), the
 * stub backend is used and drawing/query calls return false or nil.
 */

typedef struct Renderer2D Renderer2D;
typedef uint32_t Renderer2DTexture;

#define RENDERER2D_TEXTURE_INVALID 0

/* Create a backend. Returns NULL if none is available. */
Renderer2D *renderer_2d_create(void);
void renderer_2d_destroy(Renderer2D **r);

/* Initialize window + graphics context. */
bool renderer_2d_init(Renderer2D *r, int width, int height, const char *title);

/* Shutdown graphics context + window. */
void renderer_2d_shutdown(Renderer2D *r);

/* Frame lifecycle. */
bool renderer_2d_begin_frame(Renderer2D *r);
bool renderer_2d_end_frame(Renderer2D *r);
bool renderer_2d_present(Renderer2D *r);

/* Clear the screen. */
bool renderer_2d_clear(Renderer2D *r, uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha);

/* Texture management. */
Renderer2DTexture renderer_2d_load_texture(Renderer2D *r, const char *path);
typedef struct {
    uint8_t from[3];
    uint8_t to[3];
} Renderer2DColorSwap;
Renderer2DTexture renderer_2d_load_palette_texture(Renderer2D *r, const char *path,
                                                   const Renderer2DColorSwap *swaps,
                                                   unsigned int count);
/* Upload an already-decoded RGBA8 pixel buffer (e.g. from a BEAL vector
 * rasterizer). Applies optional palette swaps without taking ownership. */
Renderer2DTexture renderer_2d_load_rgba_texture(Renderer2D *r, uint8_t *pixels,
                                                int width, int height,
                                                const Renderer2DColorSwap *swaps,
                                                unsigned int count);
Renderer2DTexture renderer_2d_create_texture_rgba(Renderer2D *r, const uint8_t *pixels,
                                                  int width, int height);
void renderer_2d_free_texture(Renderer2D *r, Renderer2DTexture texture);

/* Textured/colored triangle submission used by the minimal 3D renderer.
 * Vertices are in screen-space pixels; texture is optional (0 = vertex color). */
typedef struct {
    float x, y;
    float u, v;
    uint8_t r, g, b, a;
} Renderer2DVertex;

bool renderer_2d_draw_triangles(Renderer2D *r, Renderer2DTexture texture,
                                const Renderer2DVertex *vertices, int vertex_count,
                                const int *indices, int index_count);

/* Load a TrueType/OpenType font file and make it the active UI font.
 * Returns false if the renderer is unavailable or the font cannot be opened;
 * the previous font remains active on failure. */
bool renderer_2d_set_font(Renderer2D *r, const char *path);

/* Restore the startup/default UI font (system font or BFE_GAME_FONT), dropping
 * any project-loaded font. Returns false only if the renderer is unavailable. */
bool renderer_2d_reset_font(Renderer2D *r);

/* Temporarily select the default UI font for engine menus/overlays while
 * keeping the project font alive; pair push with pop to restore it. */
bool renderer_2d_push_default_font(Renderer2D *r);
bool renderer_2d_pop_font(Renderer2D *r);

/* Font texture (embedded 8x8 bitmap font, uploaded at first use). */
Renderer2DTexture renderer_2d_font_texture(Renderer2D *r);

/* Procedural 256x259 HSV/colour-picker gradient atlas (no image file). */
Renderer2DTexture renderer_2d_gradient_atlas(Renderer2D *r);

/* Draw text using the embedded font.
 * src is in pixels of the font texture; dst in screen-space. */
bool renderer_2d_draw_text(Renderer2D *r, Renderer2DTexture font,
                           const char *text,
                           float x, float y,
                           uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha,
                           float scale);

/* Draw text with a cached stroked outline in one call (TrueType backend uses
 * two cached quads: outline+fill; bitmap fallback offsets the fill). */
bool renderer_2d_draw_text_outlined(Renderer2D *r, Renderer2DTexture font,
                                    const char *text,
                                    float x, float y,
                                    uint8_t red, uint8_t green, uint8_t blue,
                                    uint8_t alpha,
                                    uint8_t outline_red, uint8_t outline_green,
                                    uint8_t outline_blue, uint8_t outline_alpha,
                                    float outline_px, float scale);

/* Measure the pixel width/height of text at the given scale. */
bool renderer_2d_measure_text(Renderer2D *r, const char *text, float scale,
                              float *width, float *height);

/* Mouse position (screen-space). Returns false if no backend. */
bool renderer_2d_mouse_pos(Renderer2D *r, int *mx, int *my);

/* System cursor shapes for interactive editing affordances. */
typedef enum {
    RENDERER2D_CURSOR_DEFAULT = 0,
    RENDERER2D_CURSOR_EW_RESIZE,
    RENDERER2D_CURSOR_NS_RESIZE,
    RENDERER2D_CURSOR_NWSE_RESIZE,
    RENDERER2D_CURSOR_NESW_RESIZE,
    RENDERER2D_CURSOR_MOVE,
    RENDERER2D_CURSOR_COUNT
} Renderer2DCursor;

/* Set the active system cursor. Returns false without a backend. */
bool renderer_2d_set_cursor(Renderer2D *r, Renderer2DCursor cursor);

/* Enable/disable relative mouse capture (pointer lock) for first-person look. */
bool renderer_2d_set_mouse_capture(Renderer2D *r, bool capture);

/* Draw a texture at screen-space coordinates.
 * rotation is in radians. scale defaults to 1.0. No tint, no source rect. */
bool renderer_2d_draw_texture(Renderer2D *r, Renderer2DTexture texture,
                              float x, float y, float w, float h,
                              float rotation, float scale_x, float scale_y);
/* Rotation is in radians clockwise around the centre of the destination rectangle. */
bool renderer_2d_draw_texture_region_rotated(Renderer2D *r, Renderer2DTexture texture,
                                             float sx, float sy, float sw, float sh,
                                             float x, float y, float w, float h,
                                             bool flip_x, bool flip_y, float rotation);
bool renderer_2d_image_pixel(const char *path, int x, int y, uint8_t rgba[4]);
bool renderer_2d_image_size(const char *path, int *width, int *height);

/* Draw a filled or outline rectangle at screen-space coordinates. */
bool renderer_2d_draw_rect(Renderer2D *r, float x, float y, float w, float h,
                           uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha,
                           bool filled);

/* C-side batched 2D command buffer. Begin queues commands, flush submits
 * them grouped by texture (colored quads via SDL_RenderGeometry). */
bool renderer_2d_batch_begin(Renderer2D *r);
bool renderer_2d_batch_rect(Renderer2D *r, float x, float y, float w, float h,
                            uint8_t red, uint8_t green, uint8_t blue,
                            uint8_t alpha, bool filled);
bool renderer_2d_batch_line(Renderer2D *r, float x1, float y1, float x2, float y2,
                            uint8_t red, uint8_t green, uint8_t blue,
                            uint8_t alpha, float thickness);
bool renderer_2d_batch_text(Renderer2D *r, Renderer2DTexture font,
                            const char *text, float x, float y,
                            uint8_t red, uint8_t green, uint8_t blue,
                            uint8_t alpha, float scale);
bool renderer_2d_batch_texture(Renderer2D *r, Renderer2DTexture texture,
                               float x, float y, float w, float h,
                               float rotation, float scale_x, float scale_y);
bool renderer_2d_batch_texture_region(Renderer2D *r, Renderer2DTexture texture,
                                      float sx, float sy, float sw, float sh,
                                      float x, float y, float w, float h,
                                      bool flip_x, bool flip_y, float rotation);
bool renderer_2d_batch_flush(Renderer2D *r);

/* Draw a straight line at screen-space coordinates. Thickness is in pixels. */
bool renderer_2d_draw_line(Renderer2D *r, float x1, float y1, float x2, float y2,
                           float thickness,
                           uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha);

/* Get the logical window size. */
void renderer_2d_size(Renderer2D *r, int *width, int *height);

/* Resize an initialized interactive window; false without an SDL backend. */
bool renderer_2d_set_size(Renderer2D *r, int width, int height);

/* Window display controls. */
typedef enum {
    RENDERER2D_WINDOW_WINDOWED = 0,
    RENDERER2D_WINDOW_FULLSCREEN,
    RENDERER2D_WINDOW_BORDERLESS,
    RENDERER2D_WINDOW_BORDERLESS_FULLSCREEN,
    RENDERER2D_WINDOW_MODE_COUNT
} Renderer2DWindowMode;

bool renderer_2d_set_window_mode(Renderer2D *r, Renderer2DWindowMode mode);
Renderer2DWindowMode renderer_2d_window_mode(Renderer2D *r);
bool renderer_2d_set_vsync(Renderer2D *r, bool enabled);
bool renderer_2d_vsync(Renderer2D *r);
/* Enable/disable SDL text-input events for the active window. */
bool renderer_2d_set_text_input(Renderer2D *r, bool enabled);
/* Usable desktop rectangle (x y w h) of the window's current display. */
bool renderer_2d_display_usable_bounds(Renderer2D *r, int bounds[4]);
bool renderer_2d_center_window(Renderer2D *r);

/* Flush queued SDL renderer commands (used before raw GL interop). */
void renderer_2d_flush(Renderer2D *r);

#endif // RENDERER_2D_H
