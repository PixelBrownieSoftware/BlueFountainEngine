#include "vector_raster.h"

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct { float x, y; } VRPoint;
typedef struct {
    float r, g, b, a;
} VRColor;

typedef struct {
    VRPoint *pts;
    int count;
    bool closed;
} VRSubpath;

typedef struct {
    uint8_t *rgba;
    int w, h;
} VRCanvas;

static float vr_segment_distance(float px, float py, VRPoint a, VRPoint b) {
    float dx = b.x - a.x, dy = b.y - a.y;
    float len2 = dx * dx + dy * dy;
    float t = 0.0f;
    if (len2 > 1e-12f) {
        t = ((px - a.x) * dx + (py - a.y) * dy) / len2;
        if (t < 0) t = 0;
        if (t > 1) t = 1;
    }
    float x = a.x + dx * t - px;
    float y = a.y + dy * t - py;
    return sqrtf(x * x + y * y);
}

static void vr_blend_pixel(VRCanvas *canvas, int x, int y, VRColor c,
                           float coverage) {
    if (!canvas->rgba || x < 0 || y < 0 || x >= canvas->w || y >= canvas->h) return;
    if (coverage <= 0.0f) return;
    if (coverage > 1.0f) coverage = 1.0f;
    float sa = c.a * coverage;
    if (sa <= 0.0f) return;
    unsigned char *px = canvas->rgba +
                        ((size_t)y * (size_t)canvas->w + (size_t)x) * 4;
    float da = (float)px[3] / 255.0f;
    float out_a = sa + da * (1.0f - sa);
    if (out_a <= 1e-6f) return;
    float sr = c.r * sa, sg = c.g * sa, sb = c.b * sa;
    float dr = ((float)px[0] / 255.0f) * da;
    float dg = ((float)px[1] / 255.0f) * da;
    float db = ((float)px[2] / 255.0f) * da;
    float rr = (sr + dr * (1.0f - sa)) / out_a;
    float rg = (sg + dg * (1.0f - sa)) / out_a;
    float rb = (sb + db * (1.0f - sa)) / out_a;
    px[0] = (unsigned char)(fminf(1.0f, fmaxf(0.0f, rr)) * 255.0f + 0.5f);
    px[1] = (unsigned char)(fminf(1.0f, fmaxf(0.0f, rg)) * 255.0f + 0.5f);
    px[2] = (unsigned char)(fminf(1.0f, fmaxf(0.0f, rb)) * 255.0f + 0.5f);
    px[3] = (unsigned char)(fminf(1.0f, fmaxf(0.0f, out_a)) * 255.0f + 0.5f);
}

static int vr_compare_float(const void *a, const void *b) {
    float fa = *(const float *)a;
    float fb = *(const float *)b;
    return (fa > fb) - (fa < fb);
}

static void vr_raster_fill(VRCanvas *canvas, const VRSubpath *subs,
                           int sub_count, VRColor color,
                           float scale_x, float scale_y) {
    if (color.a <= 0.0f || sub_count <= 0) return;
    float min_x = 1e9f, min_y = 1e9f, max_x = -1e9f, max_y = -1e9f;
    int max_edges = 0;
    for (int s = 0; s < sub_count; s++) {
        const VRSubpath *sub = &subs[s];
        max_edges += sub->count;
        for (int i = 0; i < sub->count; i++) {
            VRPoint p = sub->pts[i];
            if (p.x < min_x) min_x = p.x;
            if (p.y < min_y) min_y = p.y;
            if (p.x > max_x) max_x = p.x;
            if (p.y > max_y) max_y = p.y;
        }
    }
    if (max_x < min_x || max_edges <= 0) return;
    int x0 = (int)floorf(min_x * scale_x) - 1;
    int y0 = (int)floorf(min_y * scale_y) - 1;
    int x1 = (int)ceilf(max_x * scale_x) + 1;
    int y1 = (int)ceilf(max_y * scale_y) + 1;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > canvas->w) x1 = canvas->w;
    if (y1 > canvas->h) y1 = canvas->h;
    if (x0 >= x1 || y0 >= y1) return;
    float *crossings = malloc((size_t)max_edges * sizeof(float));
    float *row_coverage = calloc((size_t)canvas->w, sizeof(float));
    if (!crossings || !row_coverage) {
        free(crossings);
        free(row_coverage);
        return;
    }
    static const float sub_offsets[4] = { 0.25f, 0.75f, 0.25f, 0.75f };
    for (int y = y0; y < y1; y++) {
        memset(row_coverage + (size_t)x0, 0,
               (size_t)(x1 - x0) * sizeof(float));
        for (int sy_index = 0; sy_index < 2; sy_index++) {
            float sy = ((float)y + sub_offsets[sy_index * 2 + 1]) / scale_y;
            int crossing_count = 0;
            for (int s = 0; s < sub_count; s++) {
                const VRSubpath *sub = &subs[s];
                if (sub->count < 3) continue;
                for (int i = 0; i < sub->count; i++) {
                    VRPoint a = sub->pts[i];
                    VRPoint b = sub->pts[(i + 1) % sub->count];
                    if ((a.y > sy) == (b.y > sy)) continue;
                    float x = a.x + (sy - a.y) * (b.x - a.x) / (b.y - a.y);
                    crossings[crossing_count++] = x;
                }
            }
            if (crossing_count < 2) continue;
            qsort(crossings, (size_t)crossing_count, sizeof(float),
                  vr_compare_float);
            for (int k = 0; k + 1 < crossing_count; k += 2) {
                float lo = crossings[k] * scale_x;
                float hi = crossings[k + 1] * scale_x;
                if (hi <= lo) continue;
                for (int sx_index = 0; sx_index < 2; sx_index++) {
                    float offset = sub_offsets[sx_index * 2];
                    int xs = (int)ceilf(lo - offset);
                    int xe = (int)ceilf(hi - offset) - 1;
                    if (xs < x0) xs = x0;
                    if (xe >= x1) xe = x1 - 1;
                    for (int x = xs; x <= xe; x++)
                        row_coverage[x] += 0.25f;
                }
            }
        }
        for (int x = x0; x < x1; x++) {
            if (row_coverage[x] > 0.0f)
                vr_blend_pixel(canvas, x, y, color, row_coverage[x]);
        }
    }
    free(crossings);
    free(row_coverage);
}

static void vr_raster_stroke(VRCanvas *canvas, const VRSubpath *subs,
                             int sub_count, float width, VRColor color,
                             float scale_x, float scale_y) {
    if (color.a <= 0.0f || width <= 0.0f || sub_count <= 0) return;
    float radius_x = width * 0.5f * scale_x;
    float radius_y = width * 0.5f * scale_y;
    float *coverage = calloc((size_t)canvas->w * (size_t)canvas->h,
                             sizeof(float));
    if (!coverage) return;
    static const float sub_offsets[4][2] = {
        {0.25f, 0.25f}, {0.75f, 0.25f},
        {0.25f, 0.75f}, {0.75f, 0.75f}
    };
    for (int s = 0; s < sub_count; s++) {
        const VRSubpath *sub = &subs[s];
        if (sub->count <= 0) continue;
        int seg_count = sub->closed ? sub->count : sub->count - 1;
        for (int i = 0; i < seg_count; i++) {
            VRPoint a = sub->pts[i];
            VRPoint b = sub->pts[(i + 1) % sub->count];
            VRPoint pa = { a.x * scale_x, a.y * scale_y };
            VRPoint pb = { b.x * scale_x, b.y * scale_y };
            float r = fmaxf(radius_x, radius_y) + 1.0f;
            int x0 = (int)floorf(fminf(pa.x, pb.x) - r);
            int y0 = (int)floorf(fminf(pa.y, pb.y) - r);
            int x1 = (int)ceilf(fmaxf(pa.x, pb.x) + r);
            int y1 = (int)ceilf(fmaxf(pa.y, pb.y) + r);
            if (x0 < 0) x0 = 0;
            if (y0 < 0) y0 = 0;
            if (x1 > canvas->w) x1 = canvas->w;
            if (y1 > canvas->h) y1 = canvas->h;
            if (x0 >= x1 || y0 >= y1) continue;
            float hw_x = radius_x, hw_y = radius_y;
            for (int y = y0; y < y1; y++) {
                for (int x = x0; x < x1; x++) {
                    float cov = 0.0f;
                    for (int k = 0; k < 4; k++) {
                        float px = (float)x + sub_offsets[k][0];
                        float py = (float)y + sub_offsets[k][1];
                        float dist = vr_segment_distance(px, py, pa, pb);
                        if (dist <= fmaxf(hw_x, hw_y)) cov += 1.0f;
                    }
                    if (cov > 0.0f) {
                        float c = cov * 0.25f;
                        float *dst = &coverage[
                            (size_t)y * (size_t)canvas->w + (size_t)x];
                        if (c > *dst) *dst = c;
                    }
                }
            }
        }
    }
    for (int y = 0; y < canvas->h; y++) {
        for (int x = 0; x < canvas->w; x++) {
            float c = coverage[(size_t)y * (size_t)canvas->w + (size_t)x];
            if (c > 0.0f) vr_blend_pixel(canvas, x, y, color, c);
        }
    }
    free(coverage);
}

static bool vr_next_float(const float *stage, size_t count, size_t *pos,
                          float *out) {
    if (*pos >= count) return false;
    float value = stage[(*pos)++];
    if (!isfinite(value)) return false;
    *out = value;
    return true;
}

static bool vr_next_int(const float *stage, size_t count, size_t *pos,
                        int *out) {
    float value = 0.0f;
    if (!vr_next_float(stage, count, pos, &value)) return false;
    if (value < 0.0f || value > 1000000.0f || value != floorf(value))
        return false;
    *out = (int)value;
    return true;
}

static void vr_free_subpaths(VRSubpath *subs, int count) {
    if (!subs) return;
    for (int i = 0; i < count; i++) free(subs[i].pts);
    free(subs);
}

bool vector_rasterize_rgba(const float *stage, size_t stage_count,
                           int width, int height, float scale_x, float scale_y,
                           uint8_t **pixels) {
    if (!stage || !pixels || width <= 0 || height <= 0 ||
        width > 4096 || height > 4096 ||
        !isfinite(scale_x) || !isfinite(scale_y) ||
        scale_x <= 0.0f || scale_y <= 0.0f)
        return false;
    *pixels = NULL;
    size_t pos = 0;
    int shape_count = 0;
    if (!vr_next_int(stage, stage_count, &pos, &shape_count)) return false;
    VRCanvas canvas;
    canvas.w = width;
    canvas.h = height;
    canvas.rgba = calloc((size_t)width * (size_t)height * 4u, 1);
    if (!canvas.rgba) return false;

    bool ok = true;
    for (int si = 0; si < shape_count && ok; si++) {
        float header[10];
        for (int i = 0; i < 10; i++) {
            if (!vr_next_float(stage, stage_count, &pos, &header[i])) {
                ok = false;
                break;
            }
        }
        if (!ok) break;
        VRColor fill = { header[0], header[1], header[2], header[3] };
        VRColor stroke = { header[4], header[5], header[6], header[7] };
        float stroke_width = header[8];
        if (stroke_width < 0.0f) stroke_width = 0.0f;
        float sub_count_value = header[9];
        if (sub_count_value < 0.0f || sub_count_value > 100000.0f ||
            sub_count_value != floorf(sub_count_value)) {
            ok = false;
            break;
        }
        int sub_count = (int)sub_count_value;
        VRSubpath *subs = NULL;
        if (sub_count > 0) {
            subs = calloc((size_t)sub_count, sizeof(*subs));
            if (!subs) { ok = false; break; }
        }
        for (int s = 0; s < sub_count; s++) {
            int point_count = 0;
            float closed_value = 0.0f;
            if (!vr_next_int(stage, stage_count, &pos, &point_count) ||
                !vr_next_float(stage, stage_count, &pos, &closed_value) ||
                point_count > 1000000 ||
                (size_t)point_count > (stage_count - pos) / 2u) {
                ok = false;
                break;
            }
            subs[s].closed = closed_value != 0.0f;
            subs[s].count = point_count;
            if (point_count > 0) {
                subs[s].pts = malloc((size_t)point_count * sizeof(VRPoint));
                if (!subs[s].pts) { ok = false; break; }
                for (int p = 0; p < point_count; p++) {
                    if (!vr_next_float(stage, stage_count, &pos,
                                       &subs[s].pts[p].x) ||
                        !vr_next_float(stage, stage_count, &pos,
                                       &subs[s].pts[p].y)) {
                        ok = false;
                        break;
                    }
                }
            }
            if (!ok) break;
        }
        if (ok) {
            vr_raster_fill(&canvas, subs, sub_count, fill, scale_x, scale_y);
            if (stroke.a > 0.0f && stroke_width > 0.0f)
                vr_raster_stroke(&canvas, subs, sub_count, stroke_width,
                                 stroke, scale_x, scale_y);
        }
        vr_free_subpaths(subs, sub_count);
    }
    if (ok && pos != stage_count) ok = false;
    if (!ok) {
        free(canvas.rgba);
        return false;
    }
    *pixels = canvas.rgba;
    return true;
}
