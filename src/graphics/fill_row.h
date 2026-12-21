#ifndef MIGA80_GRAPHICS_FILL_ROW_H
#define MIGA80_GRAPHICS_FILL_ROW_H

#include "graphics/drawing.h"
#include <string.h>

/* The caller reserves room for two additional events before painting. */
/* Paint [left,right) over an already resolved row. Keep its outside inks
 * and replace every covered edge with at most two new transitions. Equal
 * inks join automatically, including both halves of a flat-shaded face. */
static inline void miga80_paint_span(uint16_t *edges, uint16_t *count,
    unsigned int left, unsigned int right, unsigned int ink)
{
    uint16_t *first = edges, *end = first + *count, *tail, *dest;
    unsigned int before = 0, after;
    left <<= 4;
    right <<= 4;
    /* A new row or the second half of a face often needs only one store. */
    if (first == end) {
        if (ink) {
            first[0] = (uint16_t)(left | ink);
            first[1] = (uint16_t)right;
            *count = 2;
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
    *count = (uint16_t)((dest - edges) + (end - tail));
    if (before != ink) { *first++ = (uint16_t)(left | ink); }
    if (ink != after) { *first = (uint16_t)(right | after); }
}

static inline void miga80_seed_row(const uint16_t *edge, unsigned int count,
    unsigned int y, uint8_t *const planes[4])
{
    const uint16_t *end = edge + count;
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

#endif
