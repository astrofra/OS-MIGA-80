#include "graphics/planar_fill.h"
#include "graphics/fill_row.h"

typedef char fill_fits_triangle_mask[
    sizeof(struct miga80_planar_fill) <= MIGA80_DRAW_PLANE_BYTES ? 1 : -1];

void miga80_planar_fill_begin(struct miga80_planar_fill *fill)
{
    struct miga80_fill_row *row = fill->rows;
    unsigned int y;
    for (y = 0; y < MIGA80_DRAW_HEIGHT; ++y) { row[y].count = 0; }
    fill->count = fill->mask_words = fill->bottom = fill->end_word = 0;
    fill->top = MIGA80_DRAW_HEIGHT;
    fill->first_word = MIGA80_DRAW_PLANE_STRIDE / 2U;
}

int miga80_planar_fill_add(struct miga80_planar_fill *fill,
    struct miga80_draw_spans *s, const struct miga80_draw_triangle *triangle)
{
    unsigned int first, end, y;
    struct miga80_fill_row *row;
    if (!miga80_draw_triangle_spans(s, triangle)) { return 1; }
    if (fill->count == MIGA80_FILL_TRIANGLES) { return 0; }
    first = miga80_span_first_word(s);
    end = miga80_span_end_word(s);
    fill->mask_words += (end - first) * (s->bottom - s->top);
    if (first < fill->first_word) { fill->first_word = first; }
    if (end > fill->end_word) { fill->end_word = end; }
    if (s->top < fill->top) { fill->top = s->top; }
    if (s->bottom > fill->bottom) { fill->bottom = s->bottom; }

    ++fill->count;
    row = fill->rows + s->top;
    for (y = s->top; y < s->bottom; ++y, ++row) {
        unsigned int left = s->left[y], right = s->right[y];
        if (left < right) { miga80_paint_span(row->edges, &row->count, left, right, triangle->color); }
    }
    return 1;
}

unsigned int miga80_planar_fill_words(const struct miga80_planar_fill *fill)
{
    unsigned int words;
    if (fill->count < 2U) { return 0; }
    words = (fill->end_word - fill->first_word) * (fill->bottom - fill->top);
    /* Four AD fills vs. one D clear, one AD fill and four ACD composites
     * per mask. Do not fill a large gap between sparse triangles. */
    return words * 8U < fill->mask_words * 15U ? words : 0U;
}

void miga80_planar_fill_seed(const struct miga80_planar_fill *fill, uint8_t *const planes[4])
{
    unsigned int y;
    for (y = fill->top; y < fill->bottom; ++y) {
        const struct miga80_fill_row *row = &fill->rows[y];
        miga80_seed_row(row->edges, row->count, y, planes);
    }
}
