#include "graphics/mesh3.h"
#include "graphics/fill_row.h"
#include "graphics/planar_fill.h"
#include "compiler/abi/abi.h"

#define LENGTH(a) (sizeof(a) / sizeof((a)[0]))
/* One unit = 128. Quads wind clockwise as seen from their visible side.
 * A nonzero signed axis selects a rotated unit normal for the cube ramp. */
struct point3 { int16_t x, y, z; };
struct quad { uint8_t vertex[4], ink; int8_t axis; };
struct edge3 { uint8_t a, b; };
struct mesh {
    const struct point3 *points;
    const struct quad *faces;
    const struct edge3 *edges;
    unsigned int point_count, face_count, edge_count;
};

#define RING(n) {n,n+1}, {n+1,n+2}, {n+2,n+3}, {n+3,n}
#define BOX_EDGES(n) RING(n), RING(n+4), {n,n+4}, {n+1,n+5}, {n+2,n+6}, {n+3,n+7}
static const struct point3 cube_points[] = {
    {-128,128,-128}, {128,128,-128}, {128,-128,-128}, {-128,-128,-128},
    {-128,128,128},  {128,128,128},  {128,-128,128},  {-128,-128,128}
};
static const struct quad cube_faces[] = {
    {{0,1,2,3},0,-3}, {{5,4,7,6},0,3}, {{4,0,3,7},0,-1},
    {{1,5,6,2},0,1},  {{4,5,1,0},0,2}, {{3,2,6,7},0,-2}
};
static const struct edge3 cube_edges[] = { BOX_EDGES(0) };

/* Open room, ceiling emitter, two rotated blocks, floor shadows and
 * warm/cool bounce accents. The shadows are authored flat geometry.
 * The room is in painter order for the small orbit in cornell.lua. */
static const struct point3 room_points[] = {
    {-128,128,-128}, {128,128,-128}, {128,-128,-128}, {-128,-128,-128},
    {-128,128,128},  {128,128,128},  {128,-128,128},  {-128,-128,128},
    {-33,128,-34}, {33,128,-34}, {33,128,32}, {-33,128,32},
    {19,27,-37}, {92,27,-14}, {92,-128,-14}, {19,-128,-37},
    {-4,27,36}, {69,27,59}, {69,-128,59}, {-4,-128,36},
    {-101,-52,-57}, {-30,-52,-82}, {-30,-128,-82}, {-101,-128,-57},
    {-76,-52,14}, {-5,-52,-11}, {-5,-128,-11}, {-76,-128,14},
    {128,-128,93}, {128,-128,-28}, {47,-128,-55}, {0,-128,-31},
    {-128,-128,6}, {-128,-128,-73}, {-49,-128,-100}, {-24,-128,-80},
    {-128,128,-44}, {-128,-128,-44}, {128,128,-44}, {128,-128,-44},
    {-87,128,128}, {87,128,128}, {104,-128,128}, {-104,-128,128}
};
static const struct quad room_faces[] = {
    {{4,5,6,7},11,0}, {{40,41,42,43},12,0},       /* back */
    {{0,1,5,4},8,0}, {{8,9,10,11},15,0},          /* ceiling */
    {{7,6,2,3},11,0},                               /* floor */
    {{0,4,7,3},3,0}, {{0,36,37,3},2,0},
    {{5,1,2,6},6,0}, {{38,1,2,39},5,0},
    {{19,28,29,30},8,0}, {{19,30,15,31},7,0},      /* tall shadow */
    {{32,27,35,33},8,0}, {{33,35,34,33},8,0},
    {{16,12,15,19},9,0}, {{13,17,18,14},10,0},
    {{12,13,14,15},13,0}, {{17,16,19,18},8,0}, {{16,17,13,12},14,0},
    {{24,20,23,27},4,0}, {{21,25,26,22},9,0},
    {{20,21,22,23},12,0}, {{25,24,27,26},8,0}, {{24,25,21,20},14,0}
};
static const struct edge3 room_edges[] = {
    BOX_EDGES(0), RING(8), BOX_EDGES(12), BOX_EDGES(20)
};
/* After Hours. The links share one pivot-relative mesh. The broad LED
 * bar, teal castings and brass square pivots stay in their own materials
 * while the orange cube uses a camera-space light supplied by Lua. */
static const struct point3 desk_points[] = {
    {-555,-240,320}, {555,-240,320}, {350,-240,-235}, {-350,-240,-235},
    {-410,-205,-56}, {-254,-205,-56}, {-254,-240,-56}, {-410,-240,-56},
    {-410,-205,56}, {-254,-205,56}, {-254,-240,56}, {-410,-240,56},
    {-408,-225,-57}, {-256,-225,-57}, {-256,-234,-57}, {-408,-234,-57}
};
static const struct quad desk_faces[] = {
    {{0,1,2,3},1,0}, {{8,9,5,4},12,0}, {{5,9,10,6},11,0},
    {{4,5,6,7},11,0}, {{12,13,14,15},13,0}
};
static const struct edge3 desk_edges[] = { RING(0), BOX_EDGES(4) };

/* A small floor light and a contact shadow ride beneath the cube.
 * Three strips share the same vertices along the sides of each octagon. */
static const struct point3 pool_points[] = {
    {-154,-240,183}, {154,-240,183}, {252,-240,69}, {252,-240,-62},
    {147,-240,-173}, {-147,-240,-173}, {-252,-240,-62}, {-252,-240,69},
    {-106,-240,125}, {151,-240,125}, {198,-240,52}, {198,-240,-31},
    {132,-240,-110}, {-99,-240,-110}, {-130,-240,-35}, {-130,-240,52}
};
static const struct quad pool_faces[] = {
    {{0,1,2,7},10,0}, {{7,2,3,6},10,0}, {{6,3,4,5},10,0},
    {{8,9,10,15},1,0}, {{15,10,11,14},1,0}, {{14,11,12,13},1,0}
};
#define OCTAGON(n) {n,n+1}, {n+1,n+2}, {n+2,n+3}, {n+3,n+4}, {n+4,n+5}, {n+5,n+6}, {n+6,n+7}, {n+7,n}
static const struct edge3 pool_edges[] = { OCTAGON(0), OCTAGON(8) };

static const struct point3 link_points[] = {
    {-17,288,0}, {17,288,0}, {17,0,0}, {-17,0,0},
    {4,288,0}, {4,0,0}, {-23,23,-3}, {23,23,-3}, {23,-23,-3}, {-23,-23,-3},
    {-10,10,-4}, {10,10,-4}, {10,-10,-4}, {-10,-10,-4}
};
static const struct quad link_faces[] = {
    {{0,1,2,3},11,0}, {{4,1,2,5},12,0}, {{6,7,8,9},13,0}, {{10,11,12,13},11,0}
};
static const struct edge3 link_edges[] = { RING(0), RING(6), RING(10) };

static const struct point3 lamp_points[] = {
    {-86,11,0}, {86,11,0}, {103,-32,0}, {-103,-32,0},
    {-103,-32,0}, {103,-32,0}, {93,-45,0}, {-93,-45,0},
    {-22,28,-1}, {22,28,-1}, {22,-16,-1}, {-22,-16,-1},
    {-10,16,-2}, {10,16,-2}, {10,-4,-2}, {-10,-4,-2},
    {-93,-11,0}, {93,-11,0}, {-80,-45,0}, {80,-45,0}, {70,-56,0}, {-70,-56,0}
};
static const struct quad lamp_faces[] = {
    {{0,1,2,3},12,0}, {{16,17,2,3},11,0}, {{4,5,6,7},14,0},
    {{18,19,20,21},15,0}, {{8,9,10,11},13,0}, {{12,13,14,15},11,0}
};
static const struct edge3 lamp_edges[] = {
    RING(0), {5,6}, {6,7}, {7,4}, RING(8), RING(12), RING(18)
};

#define MESH(p,f,e) { p, f, e, LENGTH(p), LENGTH(f), LENGTH(e) }
static const struct mesh meshes[] = {
    [MIGA80_MESH_CUBE - 1] = MESH(cube_points, cube_faces, cube_edges),
    [MIGA80_MESH_CORNELL - 1] = MESH(room_points, room_faces, room_edges),
    [MIGA80_MESH_DESK - 1] = MESH(desk_points, desk_faces, desk_edges),
    [MIGA80_MESH_POOL - 1] = MESH(pool_points, pool_faces, pool_edges),
    [MIGA80_MESH_LINK - 1] = MESH(link_points, link_faces, link_edges),
    [MIGA80_MESH_LAMP - 1] = MESH(lamp_points, lamp_faces, lamp_edges)
};

static int32_t clamp(int32_t value, int32_t low, int32_t high)
{
    return value < low ? low : value > high ? high : value;
}

void miga80_mesh3_view(struct miga80_mesh3 *s, int32_t focal, int32_t near_z, int32_t far_z)
{
    if (focal < 65536 || focal > 1024 * 65536 || near_z < 1024 ||
        (far_z >> 6) <= (near_z >> 6)) { return; }
    s->focal = focal >> 12;
    s->near_z = near_z >> 6;
    s->far_z = far_z >> 6;
}

void miga80_mesh3_pos(struct miga80_mesh3 *s, int32_t x, int32_t y, int32_t z)
{
    s->position[0] = clamp(x >> 6, -65536, 65536);
    s->position[1] = clamp(y >> 6, -65536, 65536);
    s->position[2] = clamp(z >> 6, -65536, 65536);
}

void miga80_mesh3_rot(struct miga80_mesh3 *s, int32_t x, int32_t y, int32_t z)
{
    s->rotation[0] = x; s->rotation[1] = y; s->rotation[2] = z;
}

void miga80_mesh3_light(struct miga80_mesh3 *s, int32_t x, int32_t y, int32_t z)
{
    s->light[0] = clamp(x >> 2, -16384, 16384);
    s->light[1] = clamp(y >> 2, -16384, 16384);
    s->light[2] = clamp(z >> 2, -16384, 16384);
}

void miga80_mesh3_init(struct miga80_mesh3 *s)
{
    miga80_mesh3_view(s, 410 * 65536, 65536, 32 * 65536);
    miga80_mesh3_pos(s, 0, 0, 6 * 65536);
    miga80_mesh3_rot(s, 0, 0, 0);
    miga80_mesh3_light(s, -13107, 13107, -45875);
}

static int32_t mul(int32_t a, int32_t b) { return (a * b) >> 14; }

static void matrix(struct miga80_mesh3 *s)
{
    int32_t sx = miga80_fix_sin(s->rotation[0]) >> 2, cx = miga80_fix_cos(s->rotation[0]) >> 2;
    int32_t sy = miga80_fix_sin(s->rotation[1]) >> 2, cy = miga80_fix_cos(s->rotation[1]) >> 2;
    int32_t sz = miga80_fix_sin(s->rotation[2]) >> 2, cz = miga80_fix_cos(s->rotation[2]) >> 2;
    int32_t a = mul(sx, sy), b = mul(sx, cy);
    int32_t (*m)[3] = s->matrix;
    m[0][0] = mul(cz,cy) - mul(sz,a); m[0][1] = -mul(sz,cx); m[0][2] = mul(cz,sy) + mul(sz,b);
    m[1][0] = mul(sz,cy) + mul(cz,a); m[1][1] = mul(cz,cx);  m[1][2] = mul(sz,sy) - mul(cz,b);
    m[2][0] = -mul(cx,sy);            m[2][1] = sx;          m[2][2] = mul(cx,cy);
}

static unsigned int shade(const struct miga80_mesh3 *s, const struct quad *q)
{
    int32_t axis, dot;
    if (!q->axis) { return q->ink; }
    axis = (q->axis < 0 ? -q->axis : q->axis) - 1;
    dot = mul(s->matrix[0][axis], s->light[0]) + mul(s->matrix[1][axis], s->light[1]) +
          mul(s->matrix[2][axis], s->light[2]);
    return 2U + (unsigned int)(clamp(3277 + (q->axis < 0 ? -dot : dot) - 1, 0, 16383) >> 11);
}

static int32_t component(const int32_t row[3], const struct point3 *p)
{
    return (row[0] * p->x + row[1] * p->y + row[2] * p->z) >> 11;
}

static void project(const struct miga80_mesh3 *s, struct miga80_vertex3 *p)
{
    /* At most 71 units times 1024 pixels. Saturate extreme projections
     * before handing them to the signed screen-space edge walkers. */
    int32_t d = p->z * 16;
    int32_t x = p->x * s->focal, y = p->y * s->focal;
    p->u = (int16_t)clamp(128 + (x + (x < 0 ? -d/2 : d/2)) / d, -16384, 16383);
    p->v = (int16_t)clamp(128 - (y + (y < 0 ? -d/2 : d/2)) / d, -16384, 16383);
}

static void transform(struct miga80_mesh3 *s, const struct mesh *mesh)
{
    unsigned int i;
    matrix(s);
    for (i = 0; i < mesh->point_count; ++i) {
        const struct point3 *p = mesh->points + i;
        struct miga80_vertex3 *v = s->vertices + i;
        v->x = component(s->matrix[0], p) + s->position[0];
        v->y = component(s->matrix[1], p) + s->position[1];
        v->z = component(s->matrix[2], p) + s->position[2];
        if (v->z >= s->near_z && v->z <= s->far_z) { project(s, v); }
        else { v->u = v->v = 0; }
    }
    s->vertex_count = mesh->point_count;
}

/* Always interpolate from the shallower endpoint, even for the adjacent
 * face with reversed winding. Edge differences are below ten units. */
static struct miga80_vertex3 cut(const struct miga80_mesh3 *s,
    const struct miga80_vertex3 *a, const struct miga80_vertex3 *b, int32_t z)
{
    struct miga80_vertex3 p;
    if (a->z > b->z) { const struct miga80_vertex3 *tmp = a; a = b; b = tmp; }
    p.x = a->x + (b->x - a->x) * (z - a->z) / (b->z - a->z);
    p.y = a->y + (b->y - a->y) * (z - a->z) / (b->z - a->z);
    p.z = z;
    project(s, &p);
    return p;
}

static unsigned int clip(const struct miga80_mesh3 *s, const struct miga80_vertex3 *in,
    unsigned int count, struct miga80_vertex3 *out, int32_t z, int near_plane)
{
    const struct miga80_vertex3 *a = in + count - 1U;
    unsigned int i, n = 0;
    for (i = 0; i < count; ++i) {
        const struct miga80_vertex3 *b = in + i;
        if ((a->z < z && b->z > z) || (a->z > z && b->z < z)) {
            if (n == 6U) { return 0; }
            out[n++] = cut(s, a, b, z);
        }
        if (near_plane ? b->z >= z : b->z <= z) {
            if (n == 6U) { return 0; }
            out[n++] = *b;
        }
        a = b;
    }
    return n;
}

static void face(struct miga80_mesh3 *s, const struct quad *q)
{
    unsigned int i, n = 4U, color = shade(s, q), start = s->triangle_count;
    struct miga80_vertex3 *p = s->clip[0];
    int near_clip = 0, far_clip = 0;
    for (i = 0; i < 4U; ++i) {
        p[i] = s->vertices[q->vertex[i]];
        near_clip |= p[i].z < s->near_z;
        far_clip |= p[i].z > s->far_z;
    }
    if (near_clip) {
        n = clip(s, p, n, s->clip[1], s->near_z, 1);
        p = s->clip[1];
        if (n < 3U) { return; }
    }
    if (far_clip) {
        struct miga80_vertex3 *out = s->clip[!near_clip];
        n = clip(s, p, n, out, s->far_z, 0);
        p = out;
    }
    for (i = 2; i < n; ++i) {
        const struct miga80_vertex3 *a = p, *b = p + i - 1U, *c = p + i;
        if ((b->u - a->u) * (c->v - a->v) <= (c->u - a->u) * (b->v - a->v)) { continue; }
        s->quad_start[s->triangle_count] = 0;
        s->triangles[s->triangle_count++] = (struct miga80_draw_triangle){
            a->u, a->v, b->u, b->v, c->u, c->v, color };
    }
    if (n == 4U && s->triangle_count == start + 2U) { s->quad_start[start] = 1; }
}

static void wire(const struct miga80_mesh3 *s, const struct mesh *mesh,
                 struct miga80_draw_surface *surface)
{
    unsigned int i;
    for (i = 0; i < mesh->edge_count; ++i) {
        const struct edge3 *edge = &mesh->edges[i];
        struct miga80_vertex3 a = s->vertices[edge->a], b = s->vertices[edge->b];
        if (a.z > b.z) { struct miga80_vertex3 tmp = a; a = b; b = tmp; }
        if (b.z < s->near_z || a.z > s->far_z) { continue; }
        if (b.z > s->far_z) { b = cut(s, &a, &b, s->far_z); }
        if (a.z < s->near_z) { a = cut(s, &a, &b, s->near_z); }
        miga80_draw_line_start(surface, (uint32_t)a.u, (uint32_t)a.v, 15U);
        miga80_draw_line_end(surface, (uint32_t)b.u, (uint32_t)b.v);
    }
}

static int resolve(struct miga80_mesh3 *s, enum miga80_mesh3_batch batch)
{
    unsigned int y, i;
    struct miga80_draw_spans *spans = &s->spans;
    if (batch == MIGA80_MESH_BEGIN) {
        for (y = 0; y < 256; ++y) { s->rows[y].count = 0; }
        s->first_word = 16U; s->top = 256U;
        s->end_word = s->bottom = s->batch_triangles = s->max_events = 0U;
    } else if (s->max_events + 2U * s->triangle_count > LENGTH(s->rows[0].edges)) {
        /* Reserve before modifying an earlier instance's rows. A failed
         * append uses ordered triangles after that complete batch. */
        return 0;
    }
    for (i = 0; i < s->triangle_count; ++i) {
        unsigned int first, end;
        const struct miga80_draw_triangle *t = s->triangles + i;
        int quad = s->quad_start[i] ? miga80_draw_quad_spans(spans, t, t+1) : -1;
        if (quad >= 0) {
            ++i;
            if (!quad) { continue; }
        } else if (!miga80_draw_triangle_spans(spans, t)) { continue; }
        first = miga80_span_first_word(spans);
        end = miga80_span_end_word(spans);
        if (first < s->first_word) { s->first_word = first; }
        if (end > s->end_word) { s->end_word = end; }
        if (spans->top < s->top) { s->top = spans->top; }
        if (spans->bottom > s->bottom) { s->bottom = spans->bottom; }
        for (y = spans->top; y < spans->bottom; ++y) {
            struct miga80_mesh3_row *row = s->rows + y;
            if (spans->left[y] >= spans->right[y]) { continue; }
            if (row->count > LENGTH(row->edges) - 2U) { return 0; }
            miga80_paint_span(row->edges, &row->count, spans->left[y], spans->right[y], t->color);
            if (row->count > s->max_events) { s->max_events = row->count; }
        }
    }
    s->batch_triangles += s->triangle_count;
    return s->top < s->bottom && s->first_word < s->end_word;
}

int miga80_mesh3_draw(struct miga80_mesh3 *s, struct miga80_draw_surface *surface,
                      uint32_t id, uint32_t mode, enum miga80_mesh3_batch batch)
{
    const struct mesh *mesh;
    unsigned int i;
    s->vertex_count = s->triangle_count = 0U;
    if (surface->layer != MIGA80_LAYER_PLANAR || !id || id > LENGTH(meshes) ||
        mode > MIGA80_MESH_WIRE) { return 0; }
    mesh = &meshes[id - 1U];
    if (mesh->point_count > LENGTH(s->vertices) || mesh->face_count > LENGTH(s->triangles) / 4U) {
        return 0;
    }
    transform(s, mesh);
    if (mode == MIGA80_MESH_WIRE) { wire(s, mesh, surface); return 0; }
    for (i = 0; i < mesh->face_count; ++i) { face(s, mesh->faces + i); }
    if (batch != MIGA80_MESH_ORDERED && resolve(s, batch)) { return 1; }
    /* Preserve preceding artwork and command order for mixed batches. */
    for (i = 0; i < s->triangle_count; ++i) { miga80_draw_triangle(surface, s->triangles + i); }
    return 0;
}

void miga80_mesh3_seed(const struct miga80_mesh3 *s, uint8_t *const planes[4])
{
    unsigned int y;
    for (y = s->top; y < s->bottom; ++y) {
        const struct miga80_mesh3_row *row = s->rows + y;
        miga80_seed_row(row->edges, row->count, y, planes);
    }
}
