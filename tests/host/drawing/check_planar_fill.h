#ifndef MIGA80_TEST_CHECK_PLANAR_FILL_H
#define MIGA80_TEST_CHECK_PLANAR_FILL_H

#include <assert.h>
#include <string.h>
#include "graphics/planar_fill.h"

/* Exercise the native event builder, then model just the four descending
 * exclusive fills. Compare the entire PF2, including untouched margins. */
static void check_planar_fill(struct miga80_planar_fill *fill, const uint8_t *expected)
{
    static uint8_t data[4U * MIGA80_DRAW_PLANE_BYTES];
    uint8_t *planes[4];
    unsigned int p, y, x;
    assert(miga80_planar_fill_words(fill) != 0U);
    assert(fill->first_word < fill->end_word && fill->end_word <= 16U);
    assert(fill->top < fill->bottom && fill->bottom <= 256U);
    memset(data, 0, sizeof(data));
    for (p = 0; p < 4U; ++p) { planes[p] = data + p * MIGA80_DRAW_PLANE_BYTES; }
    miga80_planar_fill_seed(fill, planes);
    for (p = 0; p < 4U; ++p) {
        for (y = fill->top; y < fill->bottom; ++y) {
            unsigned int carry = 0;
            for (x = fill->end_word * 16U; x-- > fill->first_word * 16U; ) {
                uint8_t *byte = planes[p] + y * MIGA80_DRAW_PLANE_STRIDE + x / 8U;
                uint8_t mask = (uint8_t)(0x80U >> (x & 7U));
                carry ^= !!(*byte & mask);
                if (carry) { *byte |= mask; }
                else { *byte &= (uint8_t)~mask; }
            }
        }
    }
    assert(memcmp(data, expected, sizeof(data)) == 0);
}

#endif
