#ifndef MIGA80_GRAPHICS_PLANAR_FILL_H
#define MIGA80_GRAPHICS_PLANAR_FILL_H

#include "graphics/drawing.h"

/* Two events per triangle per scanline fit in the existing 8 KiB mask.
 * The owner reuses it only between blits, never from the Lua worker. */
#define MIGA80_FILL_TRIANGLES 6U
struct miga80_fill_row {
    uint16_t count;
    uint16_t edges[2U * MIGA80_FILL_TRIANGLES]; /* (x << 4) | ink immediately to the right */
};

struct miga80_planar_fill {
    struct miga80_fill_row rows[MIGA80_DRAW_HEIGHT];
    unsigned int count, mask_words;
    unsigned int first_word, end_word, top, bottom; /* half-open */
};

/* The left seed precedes the first covered pixel, except at the screen edge. */
static inline unsigned int miga80_span_first_word(const struct miga80_draw_spans *s)
{
    return (s->min_x ? s->min_x - 1U : 0U) >> 4;
}

static inline unsigned int miga80_span_end_word(const struct miga80_draw_spans *s)
{
    return (s->max_x + 15U) >> 4;
}

void miga80_planar_fill_begin(struct miga80_planar_fill *fill);
/* Returns zero on capacity overflow. Empty triangles consume no space. */
int miga80_planar_fill_add(struct miga80_planar_fill *fill,
    struct miga80_draw_spans *scratch, const struct miga80_draw_triangle *triangle);
/* Zero means the ordered mask path is preferable or the batch is empty. */
unsigned int miga80_planar_fill_words(const struct miga80_planar_fill *fill);
/* Requires cleared planes. Follow with descending exclusive A->D fills. */
void miga80_planar_fill_seed(const struct miga80_planar_fill *fill, uint8_t *const planes[4]);

#endif
