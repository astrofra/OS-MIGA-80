#include "graphics/planar_fill.h"
#include <string.h>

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

/* Paint [left,right) over an already resolved row. Keep its outside inks
 * and replace every covered edge with at most two new transitions. Equal
 * inks join automatically, including both halves of a flat-shaded face. */
static void paint_span(struct miga80_fill_row *row, unsigned int left,
                       unsigned int right, unsigned int ink)
{
    uint16_t *first = row->edges, *end = first + row->count, *tail, *dest;
    unsigned int before = 0, after;
    left <<= 4;
    right <<= 4;
    /* A new row or the second half of a face often needs only one store. */
    if (first == end) {
        if (ink) {
            first[0] = (uint16_t)(left | ink);
            first[1] = (uint16_t)right;
            row->count = 2;
        }
        return;
    }
    if (first[0] == (right | ink)) {
        first[0] = (uint16_t)(left | ink);
        return;
    }
    if (end[-1] == left && (end[-2] & 15U) == ink) {
        end[-1] = (uint16_t)right;
        return;
    }
    while (first < end && *first < left) { before = *first++ & 15U; }
    tail = first;
    after = before;
    while (tail < end && *tail < right + 16U) { after = *tail++ & 15U; }
    dest = first + (before != ink) + (ink != after);
    if (dest != tail && tail < end) {
        memmove(dest, tail, (size_t)(end - tail) * sizeof(*tail));
    }
    row->count = (uint16_t)((dest - row->edges) + (end - tail));
    if (before != ink) { *first++ = (uint16_t)(left | ink); }
    if (ink != after) { *first = (uint16_t)(right | after); }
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
        if (left < right) { paint_span(row, left, right, triangle->color); }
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
        const uint16_t *edge = row->edges, *end = edge + row->count;
        unsigned int previous = 0;
        while (edge < end) {
            unsigned int value = *edge++;
            unsigned int x = value >> 4;
            unsigned int change = (previous ^ value) & 15U;
            previous = value;
            if (x != 0U) {
                unsigned int offset = y * MIGA80_DRAW_PLANE_STRIDE + ((x - 1U) >> 3);
                uint8_t bit = (uint8_t)(0x80U >> ((x - 1U) & 7U));
                if (change & 1U) { planes[0][offset] |= bit; }
                if (change & 2U) { planes[1][offset] |= bit; }
                if (change & 4U) { planes[2][offset] |= bit; }
                if (change & 8U) { planes[3][offset] |= bit; }
            }
        }
    }
}
