#ifndef MIGA80_GRAPHICS_MESH3_H
#define MIGA80_GRAPHICS_MESH3_H

#include "graphics/drawing.h"

/* State and scratch live in CPU memory. No DMA address enters this module.
 * Positions use 10 fractional bits, matrix coefficients use 14. */
struct miga80_vertex3 { int32_t x, y, z; int16_t u, v; };
struct miga80_mesh3_row { uint16_t count, edges[24]; };
struct miga80_mesh3 {
    int32_t focal, near_z, far_z;
    int32_t position[3], rotation[3], light[3], matrix[3][3];
    struct miga80_vertex3 vertices[48], clip[2][6];
    struct miga80_draw_triangle triangles[4 * 24];
    struct miga80_draw_spans spans;
    struct miga80_mesh3_row rows[MIGA80_DRAW_HEIGHT];
    unsigned int first_word, end_word, top, bottom;
    unsigned int vertex_count, triangle_count;
};

void miga80_mesh3_init(struct miga80_mesh3 *s);
void miga80_mesh3_view(struct miga80_mesh3 *s, int32_t focal, int32_t near_z, int32_t far_z);
void miga80_mesh3_pos(struct miga80_mesh3 *s, int32_t x, int32_t y, int32_t z);
void miga80_mesh3_rot(struct miga80_mesh3 *s, int32_t x, int32_t y, int32_t z);
void miga80_mesh3_light(struct miga80_mesh3 *s, int32_t x, int32_t y, int32_t z);
/* A true result replaces the caller's pending PLANAR cls(0) with a resolved
 * batch. Otherwise ordinary ordered primitives have already been submitted. */
int miga80_mesh3_draw(struct miga80_mesh3 *s, struct miga80_draw_surface *surface,
                      uint32_t id, uint32_t mode, int zero_clear);
void miga80_mesh3_seed(const struct miga80_mesh3 *s, uint8_t *const planes[4]);

#endif
