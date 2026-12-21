#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "compiler/ir/ir.h"
#include "graphics/color_response_data.h"
#include "graphics/mesh3.h"
#include "font4x8_data.h"

static struct miga80_mesh3 scene;
static struct miga80_draw_surface screen, reference;
static struct miga80_ast_function ast;
static struct miga80_ir_function ir;
static uint8_t pixels[65536], planes[4][8192], expected[4][8192];
static unsigned int frame, response, lines, pending;
static const char *output;
static unsigned int fps = 4U;

/* Model the four descending exclusive fills and compare the result with a
 * separate rendering of the same Lua draw calls through ordered CPU triangles. */
static void fill(void)
{
    unsigned int p, x, y;
    assert(scene.top < scene.bottom && scene.bottom <= 256U);
    assert(scene.first_word < scene.end_word && scene.end_word <= 16U);
    miga80_mesh3_seed(&scene, screen.planes);
    for (p = 0; p < 4U; ++p) {
        for (y = scene.top; y < scene.bottom; ++y) {
            unsigned int carry = 0;
            for (x = scene.end_word * 16U; x-- > scene.first_word * 16U; ) {
                uint8_t *byte = planes[p] + y * 32U + x / 8U;
                uint8_t mask = (uint8_t)(0x80U >> (x & 7U));
                carry ^= !!(*byte & mask);
                if (carry) { *byte |= mask; }
                else { *byte &= (uint8_t)~mask; }
            }
        }
    }
    assert(!memcmp(planes, expected, sizeof(planes)));
}

static void preview(void)
{
    char path[512];
    FILE *file;
    unsigned int x, y;
    snprintf(path, sizeof(path), "%s/frame-%03u.ppm", output, frame);
    file = fopen(path, "wb");
    assert(file);
    fprintf(file, "P6\n256 256\n255\n");
    for (y = 0; y < 256; ++y) {
        for (x = 0; x < 256; ++x) {
            uint8_t pixel = pixels[y * 256U + x];
            uint8_t ink = pixel ? pixel : miga80_draw_planar_pixel(&screen, x, y);
            uint32_t rgb = miga80_color_response_rgb24[response][ink];
            fputc((int)(rgb >> 16), file);
            fputc((int)((rgb >> 8) & 255U), file);
            fputc((int)(rgb & 255U), file);
        }
    }
    assert(!fclose(file));
}

static int layer(void *data, uint32_t value)
{
    miga80_draw_select(data, value);
    return 1;
}

static int cls(void *data, uint32_t color)
{
    if (screen.layer == MIGA80_LAYER_PLANAR) {
        assert(!pending && !color);
        miga80_draw_clear(&reference, color);
    }
    miga80_draw_clear(data, color);
    return 1;
}

static int line(void *data, uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t ink)
{
    assert(screen.layer == MIGA80_LAYER_PIXEL);
    miga80_draw_line_start(data, a, b, ink);
    miga80_draw_line_end(data, c, d);
    return 1;
}

static int print(void *data, uint32_t resource, uint32_t x, uint32_t y, uint32_t ink)
{
    unsigned int i, u, v;
    const uint8_t *text = miga80_pool_entry_bytes(&ast.pool, resource);
    assert(screen.layer == MIGA80_LAYER_PIXEL && text && ink < 16U);
    for (i = 0; i < ast.pool.entries[resource].length; ++i) {
        const uint8_t *glyph = miga80_font4x8_ascii[text[i] - MIGA80_FONT4X8_FIRST];
        for (v = 0; v < 8; ++v) {
            for (u = 0; u < 4; ++u) {
                if (glyph[v] & (8U >> u)) { miga80_draw_pset(data, x + 4*i + u, y + v, ink); }
            }
        }
    }
    return 1;
}

static int select_palette(void *data, uint32_t value)
{
    (void)data;
    assert(value < MIGA80_RESPONSE_COUNT);
    response = value;
    return 1;
}

static int play(void *data, uint32_t id)
{
    (void)data;
    return id < ast.pool.entry_count;
}

static int stop(void *data) { (void)data; return 1; }
static uint32_t clock_time(void *data) { (void)data; return frame * 65536U / fps; }

static int service(void *data, enum miga80_ir_opcode op, const uint32_t *a)
{
    static struct miga80_mesh3 control;
    switch (op) {
    case MIGA80_IR_CALL_VIEW3: miga80_mesh3_view(&scene, a[0], a[1], a[2]); break;
    case MIGA80_IR_CALL_POS3: miga80_mesh3_pos(&scene, a[0], a[1], a[2]); break;
    case MIGA80_IR_CALL_ROT3: miga80_mesh3_rot(&scene, a[0], a[1], a[2]); break;
    case MIGA80_IR_CALL_LIGHT3: miga80_mesh3_light(&scene, a[0], a[1], a[2]); break;
    case MIGA80_IR_CALL_DRAW3:
        control = scene;
        assert(!miga80_mesh3_draw(&control, &reference, a[0], a[1], MIGA80_MESH_ORDERED));
        assert(miga80_mesh3_draw(&scene, data, a[0], a[1],
                                  pending ? MIGA80_MESH_APPEND : MIGA80_MESH_BEGIN));
        pending = 1;
        break;
    case MIGA80_IR_CALL_FLIP3:
        assert(pending);
        fill();
        if (output && (fps == 10U || !(frame % 5U))) { preview(); }
        pending = 0;
        ++frame;
        break;
    default: return 0;
    }
    return 1;
}

static void count_line(void *data, const struct miga80_draw_line *l)
{
    (void)data;
    assert(l->x0 >= 0 && l->x0 < 256 && l->x1 >= 0 && l->x1 < 256);
    assert(l->y0 >= 0 && l->y0 < 256 && l->y1 >= 0 && l->y1 < 256);
    ++lines;
}

static void cube_tests(void)
{
    unsigned int i;
    miga80_mesh3_init(&scene);
    screen.planar_line = count_line;
    assert(!miga80_mesh3_draw(&scene, &screen, MIGA80_MESH_CUBE, MIGA80_MESH_WIRE, MIGA80_MESH_ORDERED));
    assert(lines == 12 && scene.vertex_count == 8);
    screen.planar_line = NULL;
    miga80_mesh3_light(&scene, 0, 0, -65536);
    assert(miga80_mesh3_draw(&scene, &screen, MIGA80_MESH_CUBE, MIGA80_MESH_FLAT, MIGA80_MESH_BEGIN));
    assert(scene.triangle_count == 2 && scene.triangles[0].color == 9);
    miga80_mesh3_light(&scene, 0, 0, 65536);
    assert(miga80_mesh3_draw(&scene, &screen, MIGA80_MESH_CUBE, MIGA80_MESH_FLAT, MIGA80_MESH_BEGIN));
    assert(scene.triangles[0].color == 2);
    assert(!miga80_mesh3_draw(&scene, &screen, 255, MIGA80_MESH_FLAT, MIGA80_MESH_BEGIN));
    assert(!miga80_mesh3_draw(&scene, &screen, MIGA80_MESH_CUBE, 255, MIGA80_MESH_BEGIN));
    miga80_draw_select(&screen, MIGA80_LAYER_PIXEL);
    assert(!miga80_mesh3_draw(&scene, &screen, MIGA80_MESH_CUBE, MIGA80_MESH_FLAT, MIGA80_MESH_BEGIN));
    miga80_draw_select(&screen, MIGA80_LAYER_PLANAR);
    miga80_mesh3_view(&scene, 0, 0, 0);
    assert(scene.near_z == 1024);
    miga80_mesh3_pos(&scene, 0, 0, -3*65536);
    assert(!miga80_mesh3_draw(&scene, &screen, MIGA80_MESH_CUBE, MIGA80_MESH_FLAT, MIGA80_MESH_BEGIN) && scene.triangle_count == 0);
    /* Offscreen quads must never encode a zero-width hardware fill. */
    miga80_mesh3_pos(&scene, -8*65536, 0, 5*65536);
    assert(!miga80_mesh3_draw(&scene, &screen, MIGA80_MESH_CUBE, MIGA80_MESH_FLAT, MIGA80_MESH_BEGIN));
    /* Force the append reservation to fail. The worker must leave the
     * previous mesh intact while emitting the new one as ordered triangles. */
    miga80_mesh3_pos(&scene, 0, 0, 6*65536);
    miga80_draw_clear(&screen, 0);
    miga80_draw_clear(&reference, 0);
    assert(miga80_mesh3_draw(&scene, &screen, MIGA80_MESH_CUBE, MIGA80_MESH_FLAT, MIGA80_MESH_BEGIN));
    assert(!miga80_mesh3_draw(&scene, &reference, MIGA80_MESH_CUBE, MIGA80_MESH_FLAT, MIGA80_MESH_ORDERED));
    scene.max_events = 40U;
    miga80_mesh3_pos(&scene, 65536, 0, 6*65536);
    assert(!miga80_mesh3_draw(&scene, &screen, MIGA80_MESH_CUBE, MIGA80_MESH_FLAT, MIGA80_MESH_APPEND));
    assert(miga80_draw_planar_pixel(&screen, 250, 128) == 2);
    miga80_draw_clear(&screen, 0);
    fill();
    miga80_mesh3_pos(&scene, 0, 0, 3*65536);
    for (i = 0; i < 80; ++i) {
        int ok;
        miga80_draw_clear(&screen, 0);
        miga80_draw_clear(&reference, 0);
        miga80_mesh3_rot(&scene, i*3157, i*937, i*5001);
        miga80_mesh3_view(&scene, 180*65536, 65536 + 1300*i, 3*65536);
        ok = miga80_mesh3_draw(&scene, &screen, MIGA80_MESH_CUBE, MIGA80_MESH_FLAT, MIGA80_MESH_BEGIN);
        assert(!miga80_mesh3_draw(&scene, &reference, MIGA80_MESH_CUBE, MIGA80_MESH_FLAT, MIGA80_MESH_ORDERED));
        if (ok) { fill(); }
        else { assert(!memcmp(planes, expected, sizeof(planes))); }
    }
}

int main(int argc, char **argv)
{
    struct miga80_diagnostic diagnostic;
    struct miga80_ir_runtime runtime = {
        .context = &screen, .cls = cls, .layer = layer, .line = line,
        .color_response = select_palette, .print = print, .time = clock_time,
        .music_play = play, .music_stop = stop, .flip = stop, .scene3 = service
    };
    char source[16385];
    size_t size;
    unsigned int i;
    uint32_t result;
    FILE *file;
    assert(argc >= 2 && argc <= 4);
    output = argc >= 3 ? argv[2] : NULL;
    if (argc == 4) { assert(!strcmp(argv[3], "--preview")); fps = 10U; }
    for (i = 0; i < 4U; ++i) {
        screen.planes[i] = planes[i];
        reference.planes[i] = expected[i];
    }
    screen.pixels = pixels;
    screen.layer = reference.layer = MIGA80_LAYER_PLANAR;
    cube_tests();
    miga80_mesh3_init(&scene);
    file = fopen(argv[1], "rb");
    assert(file);
    size = fread(source, 1, sizeof(source), file);
    assert(size < sizeof(source) && !fclose(file));
    source[size] = '\0';
    assert(miga80_parse_function(source, size, &ast, &diagnostic));
    assert(miga80_lower_function(&ast, &ir, &diagnostic));
    assert(miga80_evaluate_ir_with_runtime(&ir, NULL, 0, &result, &runtime, &diagnostic));
    assert(frame == 40U * fps && !pending);
    printf("PASS  %u Lua frames, ordered/XOR equality, clipping, lighting and 12 wire edges\n", frame);
    return 0;
}
