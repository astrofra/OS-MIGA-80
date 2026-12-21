#ifndef MIGA80_GRAPHICS_SPRITES_H
#define MIGA80_GRAPHICS_SPRITES_H

#include <stdint.h>

#define MIGA80_SHEET_SIZE 128U
#define MIGA80_OBJECT_LIMIT 128U
#define MIGA80_BOB_BATCH 16U
#define MIGA80_BOB_VARIANTS 64U
/* A mask and four planes, including the spill word at shift 15. */
#define MIGA80_BOB_WORDS (5U * 128U * 9U)

struct miga80_draw_surface;

struct miga80_sprite_key {
    uint8_t tile, width, height, flags, shift;
    uint8_t map[16]; /* bit 7 means transparent, low nibble is PF1 ink */
};
struct miga80_object {
    struct miga80_sprite_key key;
    int16_t x, y;
};
struct miga80_sprites {
    uint8_t sheet[MIGA80_SHEET_SIZE * MIGA80_SHEET_SIZE];
    uint8_t map[16], width, height, flags;
    uint32_t revision;
    unsigned int count;
    struct miga80_object list[MIGA80_OBJECT_LIMIT];
};

struct miga80_bob_cache {
    uint32_t revision;
    unsigned int used, count;
    struct miga80_sprite_key keys[MIGA80_BOB_VARIANTS];
    uint16_t offsets[MIGA80_BOB_VARIANTS];
    uint16_t data[MIGA80_BOB_WORDS];
};

/* Source starts on the clipped mask. Successive planes are plane_words
 * apart. All coordinates and strides except y/height are in 16-bit words. */
struct miga80_bob {
    uint16_t *mask;
    uint16_t stride, plane_words, x, y, width, height;
};

void miga80_sprites_init(struct miga80_sprites *sprites);
uint32_t miga80_draw_sget(struct miga80_draw_surface *, uint32_t x, uint32_t y);
void miga80_draw_sset(struct miga80_draw_surface *, uint32_t x, uint32_t y, uint32_t color);
void miga80_draw_pal(struct miga80_draw_surface *, uint32_t from, uint32_t to);
void miga80_draw_palt(struct miga80_draw_surface *, uint32_t color, uint32_t transparent);
void miga80_draw_spr_flags(struct miga80_draw_surface *, uint32_t flip_x, uint32_t flip_y);
void miga80_draw_spr_size(struct miga80_draw_surface *, uint32_t width, uint32_t height);
void miga80_draw_spr(struct miga80_draw_surface *, uint32_t tile, uint32_t x, uint32_t y);

/* Returned pointers remain valid through this batch. Finish DMA before
 * calling again, as the following batch may reuse the cache. */
unsigned int miga80_bob_batch(struct miga80_bob_cache *cache,
    const struct miga80_sprites *sprites, unsigned int first,
    struct miga80_bob *batch);
void miga80_sprites_flatten(const struct miga80_sprites *sprites, uint8_t *pixels);

#endif
