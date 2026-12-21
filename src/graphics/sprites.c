#include <string.h>
#include "graphics/drawing.h"
#include "graphics/sprites.h"

void miga80_sprites_init(struct miga80_sprites *s)
{
    unsigned int i;
    memset(s, 0, sizeof(*s));
    s->map[0] = 0x80U;
    for (i = 1U; i < 16U; ++i) { s->map[i] = (uint8_t)i; }
    s->width = s->height = 1U;
}

uint32_t miga80_draw_sget(struct miga80_draw_surface *d, uint32_t x, uint32_t y)
{
    if (x >= MIGA80_SHEET_SIZE || y >= MIGA80_SHEET_SIZE) { return 0U; }
    return d->sprites->sheet[y * MIGA80_SHEET_SIZE + x];
}

void miga80_draw_sset(struct miga80_draw_surface *d, uint32_t x, uint32_t y, uint32_t color)
{
    struct miga80_sprites *s = d->sprites;
    uint8_t *pixel;
    if (x >= MIGA80_SHEET_SIZE || y >= MIGA80_SHEET_SIZE || color >= 16U) { return; }
    pixel = &s->sheet[y * MIGA80_SHEET_SIZE + x];
    if (*pixel != color) {
        *pixel = (uint8_t)color;
        ++s->revision;
    }
}

void miga80_draw_pal(struct miga80_draw_surface *d, uint32_t from, uint32_t to)
{
    if (from < 16U && to < 16U) {
        d->sprites->map[from] = (uint8_t)((d->sprites->map[from] & 0x80U) | to);
    }
}

void miga80_draw_palt(struct miga80_draw_surface *d, uint32_t color, uint32_t transparent)
{
    if (color < 16U) {
        d->sprites->map[color] = (uint8_t)((d->sprites->map[color] & 15U) |
                                          (transparent ? 0x80U : 0U));
    }
}

void miga80_draw_spr_flags(struct miga80_draw_surface *d, uint32_t flip_x, uint32_t flip_y)
{
    d->sprites->flags = (uint8_t)((flip_x ? 1U : 0U) | (flip_y ? 2U : 0U));
}

void miga80_draw_spr_size(struct miga80_draw_surface *d, uint32_t width, uint32_t height)
{
    d->sprites->width = (uint8_t)width;
    d->sprites->height = (uint8_t)height;
}

void miga80_draw_spr(struct miga80_draw_surface *d, uint32_t tile, uint32_t x, uint32_t y)
{
    struct miga80_sprites *s = d->sprites;
    struct miga80_object *object;
    /* Reject before adding extents or narrowing signed coordinates. */
    if (s->count == MIGA80_OBJECT_LIMIT || tile > 255U || !s->width || !s->height ||
        (tile & 15U) + s->width > 16U || (tile >> 4) + s->height > 16U ||
        (int32_t)x <= -8 * (int)s->width || (int32_t)y <= -8 * (int)s->height ||
        (int32_t)x >= 256 || (int32_t)y >= 256) { return; }
    object = &s->list[s->count];
    object->x = (int16_t)x;
    object->y = (int16_t)y;
    object->key.tile = (uint8_t)tile;
    object->key.width = (uint8_t)(8U * s->width);
    object->key.height = (uint8_t)(8U * s->height);
    object->key.flags = s->flags;
    object->key.shift = (uint8_t)(x & 15U);
    memcpy(object->key.map, s->map, sizeof(s->map));
    ++s->count;
}

static uint8_t sample(const struct miga80_sprites *s, const struct miga80_sprite_key *key,
                      unsigned int x, unsigned int y)
{
    if (key->flags & 1U) { x = key->width - 1U - x; }
    if (key->flags & 2U) { y = key->height - 1U - y; }
    x += (key->tile & 15U) * 8U;
    y += (key->tile >> 4) * 8U;
    return key->map[s->sheet[y * MIGA80_SHEET_SIZE + x]];
}

/* Only used when returning a static drawing to the editor. */
void miga80_sprites_flatten(const struct miga80_sprites *s, uint8_t *pixels)
{
    unsigned int i, x, y;
    for (i = 0U; i < s->count; ++i) {
        const struct miga80_object *object = &s->list[i];
        for (y = 0U; y < object->key.height; ++y) {
            const int py = object->y + (int)y;
            if (py < 0 || py >= 256) { continue; }
            for (x = 0U; x < object->key.width; ++x) {
                const int px = object->x + (int)x;
                uint8_t ink = sample(s, &object->key, x, y);
                if (px >= 0 && px < 256 && ink < 16U) { pixels[py * 256 + px] = ink; }
            }
        }
    }
}

static void prepare(uint16_t *data, const struct miga80_sprites *s,
                    const struct miga80_sprite_key *key, unsigned int stride)
{
    const unsigned int plane_words = stride * key->height;
    unsigned int x, y;
    memset(data, 0, 5U * plane_words * sizeof(*data));
    for (y = 0U; y < key->height; ++y) {
        for (x = 0U; x < key->width; ++x) {
            unsigned int ink = sample(s, key, x, y);
            unsigned int bit = key->shift + x;
            unsigned int index = y * stride + (bit >> 4);
            uint16_t mask = (uint16_t)(0x8000U >> (bit & 15U));
            if (ink >= 16U) { continue; }
            data[index] |= mask;
            if (ink & 1U) { data[index + plane_words] |= mask; }
            if (ink & 2U) { data[index + 2U * plane_words] |= mask; }
            if (ink & 4U) { data[index + 3U * plane_words] |= mask; }
            if (ink & 8U) { data[index + 4U * plane_words] |= mask; }
        }
    }
}

unsigned int miga80_bob_batch(struct miga80_bob_cache *cache,
    const struct miga80_sprites *s, unsigned int first, struct miga80_bob *batch)
{
    unsigned int count = 0U;
    if (s->revision != cache->revision) {
        cache->revision = s->revision;
        cache->used = cache->count = 0U;
    }
    while (first < s->count && count < MIGA80_BOB_BATCH) {
        const struct miga80_object *object = &s->list[first];
        const struct miga80_sprite_key *key = &object->key;
        const unsigned int stride = (key->shift + key->width + 15U) >> 4;
        const unsigned int plane_words = key->height * stride;
        const unsigned int left = object->x < 0 ? (15 - object->x) / 16 : 0;
        const unsigned int top = object->y < 0 ? -object->y : 0;
        struct miga80_bob *bob = &batch[count];
        unsigned int i;
        for (i = 0U; i < cache->count; ++i) {
            if (key->shift == cache->keys[i].shift &&
                memcmp(&cache->keys[i], key, sizeof(*key)) == 0) { break; }
        }
        if (i == cache->count) {
            if (i == MIGA80_BOB_VARIANTS || cache->used + 5U * plane_words > MIGA80_BOB_WORDS) {
                if (count != 0U) { break; }
                /* Every valid rectangle fits in an empty arena. */
                cache->used = cache->count = i = 0U;
            }
            cache->keys[i] = *key;
            cache->offsets[i] = (uint16_t)cache->used;
            prepare(cache->data + cache->used, s, key, stride);
            cache->used += 5U * plane_words;
            ++cache->count;
        }
        bob->stride = (uint16_t)stride;
        bob->plane_words = (uint16_t)plane_words;
        bob->mask = cache->data + cache->offsets[i] + top * stride + left;
        bob->x = object->x < 0 ? 0U : (uint16_t)(object->x / 16);
        bob->y = object->y < 0 ? 0U : (uint16_t)object->y;
        bob->width = (uint16_t)(stride - left);
        bob->height = (uint16_t)(key->height - top);
        if (bob->x + bob->width > 16) { bob->width = (uint16_t)(16 - bob->x); }
        if (bob->y + bob->height > 256) { bob->height = (uint16_t)(256 - bob->y); }
        ++first;
        ++count;
    }
    return count;
}
