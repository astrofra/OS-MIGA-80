#include "graphics/drawing.h"
#include <string.h>

struct point { int32_t x, y; };

/* Sorted endpoints. Write one side directly, so no row initialization or
 * per-pixel min/max reads are needed. At y = y0 + k the boundary is
 * x0 + floor((dx * (2*k + 1) + dy - 1) / (2*dy)). This is exactly
 * ceil(x(y + 1/2) - 1/2), including ties and negative slopes. */
static void edge(int16_t *side, struct point a, struct point b)
{
    int32_t dx, dy, first, last, denominator, x, remainder, step, extra, y;
    if (a.y == b.y || b.y <= 0 || a.y >= 256) { return; }
    dx = b.x - a.x; dy = b.y - a.y;
    first = a.y < 0 ? 0 : a.y; last = b.y > 256 ? 256 : b.y;
    denominator = 2 * dy;
    if (a.y >= 0) {
        /* No top clipping. A native 32-bit divide yields both results. */
        int32_t numerator = dx + dy - 1;
        x = a.x + numerator / denominator;
        remainder = numerator % denominator;
    } else {
        /* Only the skip to the first visible row can overflow 32 bits. */
        int64_t numerator = (int64_t)dx * (1 - 2 * a.y) + dy - 1;
        int32_t quotient = (int32_t)(numerator / denominator);
        x = a.x + quotient;
        remainder = (int32_t)(numerator - (int64_t)quotient * denominator);
    }
    if (remainder < 0) { --x; remainder += denominator; }
    step = dx / dy; extra = 2 * (dx % dy);
    if (extra < 0) { --step; extra += denominator; }
    for (y = first; y < last; ++y) {
        side[y] = (int16_t)(x < 0 ? 0 : x > 256 ? 256 : x);
        x += step; remainder += extra;
        if (remainder >= denominator) { remainder -= denominator; ++x; }
    }
}

/* The mesh kernel has already checked the winding of both triangles and
 * restricted their components to [-16384,16383]. Check the two remaining
 * corners after rounding. Walk only the exterior edges of a convex quad. */
int miga80_draw_quad_spans(struct miga80_draw_spans *spans,
    const struct miga80_draw_triangle *t, const struct miga80_draw_triangle *next)
{
    struct point p[4] = {{t->x0,t->y0}, {t->x1,t->y1}, {t->x2,t->y2}, {next->x2,next->y2}};
    int32_t left = 256, right = 0, top = 256, bottom = 0;
    unsigned int i;
    for (i = 0; i < 4U; ++i) {
        struct point a = p[i], b = p[(i+1U)&3U];
        if (i & 1U) {
            struct point c = p[(i+2U)&3U];
            if ((b.x-a.x)*(c.y-a.y) < (b.y-a.y)*(c.x-a.x)) { return -1; }
        }
        if (a.x < left) { left = a.x; }
        if (a.x > right) { right = a.x; }
        if (a.y < top) { top = a.y; }
        if (a.y > bottom) { bottom = a.y; }
        if (a.y < b.y) { edge(spans->right, a, b); }
        else if (a.y > b.y) { edge(spans->left, b, a); }
    }
    if (left >= right || top >= bottom || right <= 0 || left >= 256 ||
        bottom <= 0 || top >= 256) { return 0; }
    spans->min_x = (uint16_t)(left < 0 ? 0 : left);
    spans->max_x = (uint16_t)(right > 256 ? 256 : right);
    spans->top = (uint16_t)(top < 0 ? 0 : top);
    spans->bottom = (uint16_t)(bottom > 256 ? 256 : bottom);
    return 1;
}

int miga80_draw_triangle_spans(struct miga80_draw_spans *spans,
    const struct miga80_draw_triangle *t)
{
    struct point a = {t->x0, t->y0}, b = {t->x1, t->y1}, c = {t->x2, t->y2}, tmp;
    int16_t *long_side, *short_side;
    int64_t area;
    int32_t y, last;
    /* A bounded signed-16 coordinate domain keeps all setup arithmetic safe. */
    if (t->color > 15U || t->x0 < -32768 || t->x0 > 32767 ||
        t->y0 < -32768 || t->y0 > 32767 || t->x1 < -32768 || t->x1 > 32767 ||
        t->y1 < -32768 || t->y1 > 32767 || t->x2 < -32768 || t->x2 > 32767 ||
        t->y2 < -32768 || t->y2 > 32767) { return 0; }
    if (a.y > b.y) { tmp = a; a = b; b = tmp; }
    if (b.y > c.y) { tmp = b; b = c; c = tmp; }
    if (a.y > b.y) { tmp = a; a = b; b = tmp; }
    if (c.y <= 0 || a.y >= 256) { return 0; }
    area = (int64_t)(b.x - a.x) * (c.y - a.y) - (int64_t)(c.x - a.x) * (b.y - a.y);
    if (!area) { return 0; }
    long_side = area > 0 ? spans->left : spans->right;
    short_side = area > 0 ? spans->right : spans->left;
    edge(long_side, a, c);
    edge(short_side, a, b);
    edge(short_side, b, c);

    spans->top = 256U; spans->bottom = 0U;
    spans->min_x = 256U; spans->max_x = 0U;
    last = c.y > 256 ? 256 : c.y;
    for (y = a.y < 0 ? 0 : a.y; y < last; ++y) {
        int16_t left = spans->left[y], right = spans->right[y];
        if (left < right) {
            if (spans->top == 256U) { spans->top = (uint16_t)y; }
            spans->bottom = (uint16_t)(y + 1);
            if (left < spans->min_x) { spans->min_x = (uint16_t)left; }
            if (right > spans->max_x) { spans->max_x = (uint16_t)right; }
        } else { spans->left[y] = spans->right[y] = 0; }
    }
    return spans->top < spans->bottom;
}

#ifdef __m68k__
extern void miga80_draw_chunky_spans_m68k(uint8_t *pixels,
    const int16_t *left, const int16_t *right, uint32_t rows, uint32_t color);
#endif

void miga80_draw_triangle(struct miga80_draw_surface *surface,
    const struct miga80_draw_triangle *triangle)
{
    struct miga80_draw_spans *spans = &surface->spans;
    unsigned int y;
    if (surface->layer == MIGA80_LAYER_OBJECTS) { return; }
    if (surface->layer == MIGA80_LAYER_PLANAR && surface->planar_tri != NULL) {
        surface->planar_tri(surface->owner, triangle);
        return;
    }
    if (!miga80_draw_triangle_spans(spans, triangle)) { return; }
    if (surface->layer == MIGA80_LAYER_PIXEL) {
        surface->pixel_written = 1U;
#ifdef __m68k__
        miga80_draw_chunky_spans_m68k(surface->pixels + spans->top * 256U,
            spans->left + spans->top, spans->right + spans->top,
            spans->bottom - spans->top, triangle->color);
#else
        for (y = spans->top; y < spans->bottom; ++y) {
            memset(surface->pixels + y * 256U + spans->left[y],
                (int)triangle->color, (size_t)(spans->right[y] - spans->left[y]));
        }
#endif
    } else {
        for (y = spans->top; y < spans->bottom; ++y) {
            unsigned int x;
            for (x = (unsigned int)spans->left[y]; x < (unsigned int)spans->right[y]; ++x) {
                miga80_draw_planar_pset(surface, x, y, triangle->color);
            }
        }
    }
}

void miga80_draw_tri_middle(struct miga80_draw_surface *surface, uint32_t x, uint32_t y)
{
    surface->tri_x1 = (int32_t)x; surface->tri_y1 = (int32_t)y;
}

void miga80_draw_tri_end(struct miga80_draw_surface *surface, uint32_t x, uint32_t y)
{
    const struct miga80_draw_triangle triangle = {
        surface->line_x0, surface->line_y0, surface->tri_x1, surface->tri_y1,
        (int32_t)x, (int32_t)y, surface->line_color
    };
    miga80_draw_triangle(surface, &triangle);
}
