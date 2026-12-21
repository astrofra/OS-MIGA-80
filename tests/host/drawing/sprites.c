#include <assert.h>
#include <stdint.h>
#include <string.h>
#include "graphics/drawing.h"
#include "graphics/sprites.h"

static struct miga80_sprites sprites;
static struct miga80_bob_cache cache;
static struct miga80_draw_surface target;
static uint8_t expected[65536], actual[65536];

/* Model the actual Amiga A/B/C/D addresses, modulos and minterm, including
 * both clipping axes. No sprite sampling code is used for this side. */
static void verify_batch(void)
{
    struct miga80_bob batch[MIGA80_BOB_BATCH];
    unsigned int first = 0U, i, p, x, y;
    for (i = 0; i < sizeof(actual); ++i) { actual[i] = expected[i] = (uint8_t)((i ^ (i >> 8)) & 15U); }
    miga80_sprites_flatten(&sprites, expected);
    while (first < sprites.count) {
        unsigned int count = miga80_bob_batch(&cache, &sprites, first, batch);
        assert(count && count <= MIGA80_BOB_BATCH);
        for (i = 0U; i < count; ++i) {
            const struct miga80_bob *b = &batch[i];
            assert(b->width && b->height && b->width <= b->stride);
            assert(b->x + b->width <= 16 && b->y + b->height <= 256);
            for (y = 0U; y < b->height; ++y) {
                for (x = 0U; x < b->width * 16U; ++x) {
                    const uint16_t *src = b->mask + y * b->stride + x / 16U;
                    const uint16_t bit = (uint16_t)(0x8000U >> (x & 15U));
                    uint8_t *pixel = &actual[(b->y + y) * 256U + b->x * 16U + x];
                    if (!(*src & bit)) { continue; }
                    *pixel = 0U;
                    for (p = 0U; p < 4U; ++p) {
                        if (src[(p+1U) * b->plane_words] & bit) { *pixel |= (uint8_t)(1U << p); }
                    }
                }
            }
        }
        first += count;
    }
    assert(!memcmp(expected, actual, sizeof(actual)));
}

void sprite_tests(void)
{
    unsigned int i, j;
    struct miga80_draw_surface *d = &target;
    d->sprites = &sprites;
    d->pixels = actual;
    miga80_sprites_init(&sprites);
    miga80_draw_select(d, MIGA80_LAYER_OBJECTS);
    assert(d->layer == MIGA80_LAYER_OBJECTS);
    miga80_draw_pset(d, 1, 2, 4);
    miga80_draw_line_start(d, 0, 0, 9);
    miga80_draw_line_end(d, 2, 3);
    assert(!d->pixel_written && actual[513] == 0U);
    miga80_draw_sset(d, UINT32_MAX, 0, 5);
    miga80_draw_sset(d, 128, 0, 1);
    miga80_draw_sset(d, 0, 0, 16);
    assert(!sprites.revision && !miga80_draw_sget(d, 128, 0));
    miga80_draw_spr(d, 0, INT32_MIN, 0);
    miga80_draw_spr(d, 0, 0, INT32_MAX);
    miga80_draw_spr_size(d, 2, 2);
    miga80_draw_spr(d, 15, 0, 0);
    miga80_draw_spr(d, 240, 0, 0);
    assert(!sprites.count);
    miga80_draw_sset(d, 0, 0, 3);
    miga80_draw_spr(d, 0, 0, 0);
    miga80_draw_pal(d, 3, 10);
    miga80_draw_spr_flags(d, 1, 1);
    miga80_draw_spr(d, 0, 0, 0);
    miga80_draw_palt(d, 3, 1);
    miga80_draw_spr(d, 0, 1, 0);
    verify_batch();
    assert(actual[0] == 3 && actual[15*256+15] == 10 && actual[15*256+16] == 15);
    miga80_draw_sset(d, 0, 0, 6);
    verify_batch();
    assert(actual[0] == 6 && actual[15*256+16] == 6);
    miga80_draw_clear(d, 0);
    assert(!sprites.count && miga80_draw_sget(d, 0, 0) == 6);
    miga80_draw_pal(d, 0, 11);
    miga80_draw_palt(d, 0, 0);
    miga80_draw_spr_size(d, 1, 1);
    miga80_draw_spr(d, 255, 0, 0);
    verify_batch();
    assert(actual[0] == 11);
    miga80_draw_flip(d);
    assert(!sprites.count);
    miga80_sprites_init(&sprites);
    for (i = 0; i < 128; ++i) {
        for (j = 0; j < 128; ++j) { miga80_draw_sset(d, i, j, (i + 3*j) & 15); }
    }
    /* Every horizontal shift, all mirrors and four edges, mixed sizes,
     * cache exhaustion within a batch, and reuse on the next frame. */
    for (j = 1U; j <= 16U; ++j) {
        for (i = 0U; i < 16U; ++i) {
            miga80_draw_spr_flags(d, i & 1, i & 2);
            miga80_draw_spr_size(d, j, 17U - j);
            miga80_draw_spr(d, 0, i - 16U, i - 8U);
            miga80_draw_spr(d, 0, i + 240U, 255U - i);
            miga80_draw_spr(d, 0, i + 16U, i * 7U);
        }
        verify_batch();
        miga80_draw_flip(d);
    }
    miga80_draw_spr_size(d, 16U, 16U);
    miga80_draw_spr(d, 0, 15U, 120U);
    miga80_draw_spr(d, 0, -127, -127);
    verify_batch();
    miga80_draw_flip(d);
    miga80_draw_spr_size(d, 1U, 1U);
    for (i = 0; i < MIGA80_OBJECT_LIMIT + 10U; ++i) {
        miga80_draw_spr(d, i, i, i);
    }
    assert(sprites.count == MIGA80_OBJECT_LIMIT);
    verify_batch();
}
