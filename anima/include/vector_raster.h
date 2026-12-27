#ifndef VECTOR_RASTER_H
#define VECTOR_RASTER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * Generic CPU polygon/path rasterizer primitive.
 *
 * Vector format parsing (SVG XML, path commands, transforms, colors, output
 * sizing) lives in BEAL. This C primitive only rasterizes a flat float stage
 * program into RGBA8 pixels:
 *
 *   stage[0] = shape count
 *   per shape:
 *     fill r g b a, stroke r g b a, stroke_width, subpath_count
 *     per subpath:
 *       point_count, closed (0/1), then point_count * 2 floats (x y)
 *
 * The returned buffer is allocated with calloc() and must be freed with
 * free().
 */
bool vector_rasterize_rgba(const float *stage, size_t stage_count,
                           int width, int height, float scale_x, float scale_y,
                           uint8_t **pixels);

#endif /* VECTOR_RASTER_H */
