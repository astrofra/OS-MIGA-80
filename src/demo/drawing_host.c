#define __USE_NEW_TIMEVAL__
#include <devices/timer.h>
#include <exec/memory.h>
#include <exec/tasks.h>
#include <graphics/gfx.h>
#include <graphics/copper.h>
#include <graphics/gfxbase.h>
#include <graphics/view.h>
#include <hardware/blit.h>
#include <hardware/custom.h>
#include <hardware/dmabits.h>
#include <intuition/screens.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/timer.h>

#include "demo/drawing_host.h"
#include "graphics/planar_fill.h"
#include "graphics/mesh3.h"
#include "graphics/sprites.h"
#include "demo/animation.h"
#include "compiler/frontend/frontend.h"
#include "graphics/c2p4_reference.h"
#include "graphics/color_response_data.h"
#include "font4x8_data.h"
#include "ui/palette.h"

#define DRAW_BATCH_SIZE 16U
extern struct Device *TimerBase; /* held by the animation owner */
static volatile struct Custom *const draw_custom =
    (volatile struct Custom *)0xdff000UL;

enum draw_kind { DRAW_LINE, DRAW_PIXEL, DRAW_CLEAR, DRAW_TRIANGLE, DRAW_MESH };

struct draw_command {
    struct miga80_draw_line line;
    struct miga80_draw_triangle triangle;
    enum draw_kind kind;
};

struct pf1_buffer {
    unsigned int left, top, right, bottom; /* half-open, x measured in words */
    int stale;
};

/* Relative to the two alternating animation bitmaps. Both start cleared. */
enum pf2_back_state { PF2_SYNCED, PF2_MODIFIED, PF2_STALE };

struct miga80_host_drawing {
    struct miga80_draw_surface surface;
    struct Task *owner;
    UBYTE *storage;
    UBYTE *triangle_mask;
    BYTE request_bit;
    volatile ULONG pending;
    ULONG count;
    struct draw_command commands[DRAW_BATCH_SIZE];
    ULONG lines, frames, elapsed;
    ULONG triangles;
    struct miga80_animation *animation;
    enum miga80_c2p_backend backend;
    struct miga80_c2p_stats c2p;
    struct miga80_object_stats objects;
    struct miga80_mesh3 *scene;
    volatile int awaiting_display;
    int early_request, submitted_objects;
#ifdef MIGA80_OBJECT_BENCH
    int overlap;
#endif
    struct miga80_video_stats video;
    struct miga80_bob_cache *cache;
    struct miga80_bob batch[MIGA80_BOB_BATCH];
    struct pf1_buffer pf1[2];
    int pixel_present;
    struct Screen *screen;
    const struct miga80_ast_function *ast;
    ULONG response;
    enum pf2_back_state pf2;
    struct miga80_draw_text text;
    ULONG palette[2U + 32U * 3U];
};

/* Only the owner touches PF2 state, with no DMA in flight and after both
 * buffer replies. A PF1-only flip still needs the latest PLANAR artwork. */
static void sync_planar_back(struct miga80_host_drawing *drawing)
{
    struct BitMap *front;
    unsigned int plane;
    if (drawing->pf2 != PF2_STALE) { return; }
    front = miga80_animation_front(drawing->animation);
    for (plane = 0U; plane < 4U; ++plane) {
        CopyMem(front->Planes[plane * 2U + 1U], drawing->surface.planes[plane],
                MIGA80_DRAW_PLANE_BYTES);
    }
    ++drawing->video.pf2_copies;
    drawing->pf2 = PF2_SYNCED;
}

static void begin_planar_write(struct miga80_host_drawing *drawing, int full_clear)
{
    if (drawing->pf2 == PF2_STALE) {
        if (full_clear) {
            ++drawing->video.pf2_discards;
        } else {
            sync_planar_back(drawing);
        }
    }
    drawing->pf2 = PF2_MODIFIED;
}

static ULONG expand_byte(ULONG value)
{
    return (value & 0xffU) * 0x01010101UL;
}

static void publish_color_response(struct miga80_host_drawing *drawing,
                                   ULONG response)
{
    ULONG index;

    if (drawing->screen == NULL || response >= MIGA80_RESPONSE_COUNT) {
        return;
    }
    if (drawing->animation && drawing->video.mesh_batches && !drawing->video.mesh_before_palette) {
        drawing->video.mesh_before_palette = drawing->video.mesh_batches;
        drawing->video.mesh_palette_q16 = miga80_animation_time(drawing->animation);
    }
    drawing->palette[0] = 32UL << 16;
    for (index = 0U; index < 32U; ++index) {
        const uint32_t rgb = miga80_color_response_rgb24[response][index & 15U];
        drawing->palette[1U + index * 3U] = expand_byte(rgb >> 16);
        drawing->palette[2U + index * 3U] = expand_byte(rgb >> 8);
        drawing->palette[3U + index * 3U] = expand_byte(rgb);
    }
    drawing->palette[1U + 32U * 3U] = 0U;
    LoadRGB32(&drawing->screen->ViewPort, drawing->palette);
    drawing->response = response;
}

static void restore_editor_palette(struct miga80_host_drawing *drawing)
{
    ULONG index;

    if (drawing->screen == NULL) { return; }
    drawing->palette[0] = 32UL << 16;
    for (index = 0U; index < 32U; ++index) {
        const uint16_t rgb12 = miga80_workbench_sunset_rgb12[index & 15U];
        drawing->palette[1U + index * 3U] =
            ((ULONG)(rgb12 >> 8) & 0x0fU) * 0x11111111UL;
        drawing->palette[2U + index * 3U] =
            ((ULONG)(rgb12 >> 4) & 0x0fU) * 0x11111111UL;
        drawing->palette[3U + index * 3U] =
            ((ULONG)rgb12 & 0x0fU) * 0x11111111UL;
    }
    drawing->palette[1U + 32U * 3U] = 0U;
    LoadRGB32(&drawing->screen->ViewPort, drawing->palette);
}

static const uint8_t *runtime_glyph(unsigned char character)
{
    if (character < MIGA80_FONT4X8_FIRST ||
        character > MIGA80_FONT4X8_LAST) {
        character = (unsigned char)'?';
    }
    return miga80_font4x8_ascii[character - MIGA80_FONT4X8_FIRST];
}

static void draw_runtime_text(struct miga80_host_drawing *drawing,
                              const struct miga80_draw_text *text)
{
    const struct miga80_pool_entry *entry;
    const unsigned char *bytes;
    int32_t pen_x = text->x;
    int32_t pen_y = text->y;
    const int32_t origin_x = text->x;
    unsigned int index;

    if (drawing->ast == NULL || text->resource >= drawing->ast->pool.entry_count ||
        text->color >= 16U) {
        return;
    }
    entry = &drawing->ast->pool.entries[text->resource];
    bytes = miga80_pool_entry_bytes(&drawing->ast->pool, text->resource);
    if (entry->type != MIGA80_TYPE_STRING || bytes == NULL) {
        return;
    }
    for (index = 0U; index < entry->length; ++index) {
        const uint8_t *glyph;
        unsigned int gy;

        if (bytes[index] == (unsigned char)'\n') {
            pen_x = origin_x;
            pen_y += MIGA80_FONT4X8_HEIGHT;
            continue;
        }
        glyph = runtime_glyph(bytes[index]);
        for (gy = 0U; gy < MIGA80_FONT4X8_HEIGHT; ++gy) {
            unsigned int gx;
            for (gx = 0U; gx < MIGA80_FONT4X8_WIDTH; ++gx) {
                const int32_t x = pen_x + (int32_t)gx;
                const int32_t y = pen_y + (int32_t)gy;
                const uint8_t mask = (uint8_t)(1U <<
                    (MIGA80_FONT4X8_WIDTH - 1U - gx));
                if ((glyph[gy] & mask) == 0U || x < 0 || y < 0 ||
                    x >= (int32_t)MIGA80_DRAW_WIDTH ||
                    y >= (int32_t)MIGA80_DRAW_HEIGHT) {
                    continue;
                }
                if (text->layer == MIGA80_LAYER_PIXEL) {
                    drawing->surface.pixels[(ULONG)y * MIGA80_DRAW_WIDTH +
                                            (ULONG)x] = (UBYTE)text->color;
                    drawing->surface.pixel_written = 1U;
                } else {
                    if (drawing->pf2 != PF2_MODIFIED) {
                        begin_planar_write(drawing, 0);
                    }
                    miga80_draw_planar_pset(&drawing->surface, (uint32_t)x,
                                            (uint32_t)y, text->color);
                }
            }
        }
        pen_x += MIGA80_FONT4X8_WIDTH;
    }
}

const char *miga80_c2p_backend_name(enum miga80_c2p_backend backend)
{
    return backend == MIGA80_C2P_KALMS ? "kalms" :
           backend == MIGA80_C2P_REFERENCE ? "reference" : "mask32";
}

void miga80_host_drawing_backend(struct miga80_host_drawing *drawing,
    enum miga80_c2p_backend backend) { drawing->backend = backend; }

void miga80_host_drawing_c2p_stats(struct miga80_host_drawing *drawing,
    struct miga80_c2p_stats *stats) { *stats = drawing->c2p; }

static enum Miga80C2P4Status convert_pixel(struct miga80_host_drawing *drawing,
    uint8_t *planes[4], ULONG stride)
{
    /* The runtime's pset/line/cls and UI writes all produce colors 0..15. */
    if (drawing->backend == MIGA80_C2P_KALMS) {
        return miga80_c2p4_kalms_color4(drawing->surface.pixels,
            256U, 256U, 256U, planes, stride);
    }
    if (drawing->backend == MIGA80_C2P_REFERENCE) {
        return miga80_c2p4_reference_byte4(drawing->surface.pixels,
            256U, 256U, 256U, planes, stride);
    }
    return miga80_c2p4_mask32_m68k_byte4(drawing->surface.pixels,
        256U, 256U, 256U, planes, stride);
}

static void wait_blitter(void)
{
    /* Read before testing BBUSY, including the early Agnus workaround. */
    (void)draw_custom->dmaconr;
    while ((draw_custom->dmaconr & DMAF_BLTDONE) != 0U) { }
    (void)draw_custom->dmaconr;
}

static void draw_hardware_line(struct miga80_host_drawing *drawing,
                               const struct miga80_draw_line *line)
{
    const LONG delta_x = line->x1 - line->x0;
    const LONG dx = delta_x < 0 ? -delta_x : delta_x;
    const LONG dy = line->y1 - line->y0;
    const LONG major = dx >= dy ? dx : dy;
    const LONG minor = dx >= dy ? dy : dx;
    const LONG error = 4 * minor - 2 * major;
    /* Clipping canonicalizes endpoints top-to-bottom: only lower octants.
     * SUD selects an X major axis; AUL/SUL select negative X accordingly. */
    const UWORD octant = dx >= dy
        ? (UWORD)(SUD | (delta_x < 0 ? AUL : 0U))
        : (UWORD)(delta_x < 0 ? SUL : 0U);
    const UWORD control = (UWORD)(LINEMODE | octant |
                                  (error < 0 ? SIGNFLAG : 0U));
    const ULONG offset = (ULONG)line->y0 * MIGA80_DRAW_PLANE_STRIDE +
                         ((ULONG)line->x0 >> 4) * 2U;
    unsigned int plane;

    for (plane = 0U; plane < 4U; ++plane) {
        APTR start = drawing->surface.planes[plane] + offset;
        wait_blitter();
        /* D = A.B + ~A.C: overwrite just the line, including color zero.
         * B is a constant texture, with no B DMA. A holds the line error. */
        draw_custom->bltcon0 = (UWORD)(((ULONG)line->x0 & 15U) << 12) |
                              SRCA | SRCC | DEST | 0xcaU;
        draw_custom->bltcon1 = control;
        draw_custom->bltafwm = 0xffffU;
        draw_custom->bltalwm = 0xffffU;
        draw_custom->bltamod = (UWORD)(4 * (minor - major));
        draw_custom->bltbmod = (UWORD)(4 * minor);
        draw_custom->bltcmod = MIGA80_DRAW_PLANE_STRIDE;
        draw_custom->bltdmod = MIGA80_DRAW_PLANE_STRIDE;
        draw_custom->bltapt = (APTR)error;
        draw_custom->bltcpt = start;
        draw_custom->bltdpt = start;
        draw_custom->bltadat = 0x8000U;
        draw_custom->bltbdat = (line->color & (1U << plane)) != 0U ? 0xffffU : 0U;
        draw_custom->bltsize = (UWORD)(((major + 1) << 6) | 2U);
    }
    ++drawing->lines;
}

static void clear_plane(UBYTE *plane, ULONG set)
{
    wait_blitter();
    draw_custom->bltcon0 = DEST | (set ? 0xffU : 0U);
    draw_custom->bltcon1 = 0U;
    draw_custom->bltafwm = draw_custom->bltalwm = 0xffffU;
    draw_custom->bltdmod = 0U;
    draw_custom->bltdpt = plane;
    draw_custom->bltsize = (256U << 6) | 16U;
}

static void clear_hardware(struct miga80_host_drawing *drawing, ULONG color)
{
    unsigned int plane;
    for (plane = 0U; plane < 4U; ++plane) {
        clear_plane(drawing->surface.planes[plane], color & (1U << plane));
    }
}

static void fill_plane(UBYTE *end, UWORD modulo, UWORD size)
{
    wait_blitter();
    draw_custom->bltcon0 = SRCA | DEST | A_TO_D;
    draw_custom->bltcon1 = BLITREVERSE | FILL_XOR;
    draw_custom->bltafwm = draw_custom->bltalwm = 0xffffU;
    draw_custom->bltamod = draw_custom->bltdmod = modulo;
    draw_custom->bltapt = draw_custom->bltdpt = end;
    draw_custom->bltsize = size;
}

static void fill_bounds(uint8_t *const planes[4], unsigned int first_word,
                        unsigned int end_word, unsigned int top, unsigned int bottom)
{
    unsigned int plane, width, end;
    UWORD size, modulo;
    width = end_word - first_word;
    end = (bottom - 1U) * MIGA80_DRAW_PLANE_STRIDE + (end_word - 1U) * 2U;
    size = (UWORD)(((bottom - top) << 6) | width);
    modulo = (UWORD)(MIGA80_DRAW_PLANE_STRIDE - 2U * width);
    for (plane = 0U; plane < 4U; ++plane) {
        fill_plane(planes[plane] + end, modulo, size);
    }
}

/* The worker has resolved the colors. Only the owner sees the DMA bitmap. */
static void draw_mesh(struct miga80_host_drawing *drawing)
{
    const struct miga80_mesh3 *s = drawing->scene;
    clear_hardware(drawing, 0U);
    wait_blitter();
    miga80_mesh3_seed(s, drawing->surface.planes);
    fill_bounds(drawing->surface.planes, s->first_word, s->end_word, s->top, s->bottom);
    drawing->triangles += s->batch_triangles;
    ++drawing->video.mesh_batches;
}

/* Consume a full zero clear followed only by triangles. The four PF2
 * clears can run while the CPU prepares events in the idle mask. Return
 * the first command left for the ordinary ordered renderer. */
static ULONG draw_planar_fill(struct miga80_host_drawing *drawing)
{
    struct miga80_planar_fill *fill = (struct miga80_planar_fill *)drawing->triangle_mask;
    struct EClockVal start, ready, seeded, done;
    unsigned int i, plane, area;
    if (drawing->count < 3U || drawing->count > MIGA80_FILL_TRIANGLES + 1U ||
        drawing->commands[0].kind != DRAW_CLEAR || drawing->commands[0].line.color != 0U) {
        return 0U;
    }
    for (i = 1U; i < drawing->count; ++i) {
        if (drawing->commands[i].kind != DRAW_TRIANGLE) { return 0U; }
    }
    if (drawing->animation) { drawing->video.xor_hz = ReadEClock(&start); }
    miga80_planar_fill_begin(fill);
    for (i = 1U, plane = 0U; i < drawing->count || plane < 4U; ++i) {
        if (plane < 4U) { clear_plane(drawing->surface.planes[plane++], 0U); }
        if (i < drawing->count) {
            /* The command count above bounds the number of nonempty triangles. */
            (void)miga80_planar_fill_add(fill, &drawing->surface.spans,
                                         &drawing->commands[i].triangle);
        }
    }
    area = miga80_planar_fill_words(fill);
    if (!area) { return 1U; } /* Clear already issued. Reuse scratch as a mask. */
    wait_blitter();
    if (drawing->animation) { (void)ReadEClock(&ready); }
    miga80_planar_fill_seed(fill, drawing->surface.planes);
    if (drawing->animation) { (void)ReadEClock(&seeded); }
    fill_bounds(drawing->surface.planes, fill->first_word, fill->end_word, fill->top, fill->bottom);
    if (drawing->animation) {
        /* Time the last word as well as setup. Each interval is much shorter
         * than a low-word E-clock wrap. Preparation overlaps the four clears. */
        wait_blitter();
        (void)ReadEClock(&done);
        drawing->video.xor_prepare_ticks += ready.ev_lo - start.ev_lo;
        drawing->video.xor_seed_ticks += seeded.ev_lo - ready.ev_lo;
        drawing->video.xor_fill_ticks += done.ev_lo - seeded.ev_lo;
    }
    drawing->triangles += fill->count;
    ++drawing->video.xor_batches;
    drawing->video.xor_words += area;
    drawing->video.xor_mask_words += fill->mask_words;
    return drawing->count;
}

static void draw_hardware_triangle(struct miga80_host_drawing *drawing,
    const struct miga80_draw_triangle *triangle)
{
    struct miga80_draw_spans *s = &drawing->surface.spans;
    ULONG left_word, words, offset, end, y, plane;
    UWORD size, modulo;
    if (!miga80_draw_triangle_spans(s, triangle)) { return; }
    /* The exclusive fill retains the right boundary and removes the left:
     * seed at left-1 and right-1 to produce exactly [left,right). At x=0,
     * the left seed lies outside the display; carry simply runs off that row. */
    left_word = miga80_span_first_word(s);
    words = miga80_span_end_word(s) - left_word;
    offset = s->top * 32U + left_word * 2U;
    end = (s->bottom - 1U) * 32U + (left_word + words - 1U) * 2U;
    size = (UWORD)(((s->bottom - s->top) << 6) | words);
    modulo = (UWORD)(32U - words * 2U);
    wait_blitter();
    draw_custom->bltcon0 = DEST;
    draw_custom->bltcon1 = 0U;
    draw_custom->bltdmod = modulo;
    draw_custom->bltdpt = drawing->triangle_mask + offset;
    draw_custom->bltsize = size;
    wait_blitter();
    for (y = s->top; y < s->bottom; ++y) {
        ULONG x;
        if (s->left[y] >= s->right[y]) { continue; }
        x = (ULONG)s->right[y] - 1U;
        drawing->triangle_mask[y * 32U + (x >> 3)] |= (UBYTE)(0x80U >> (x & 7U));
        if (s->left[y] != 0) {
            x = (ULONG)s->left[y] - 1U;
            drawing->triangle_mask[y * 32U + (x >> 3)] |= (UBYTE)(0x80U >> (x & 7U));
        }
    }
    fill_plane(drawing->triangle_mask + end, modulo, size);
    for (plane = 0U; plane < 4U; ++plane) {
        wait_blitter();
        /* Color overwrite: D=A|C for a set color bit, D=~A&C otherwise. */
        draw_custom->bltcon0 = SRCA | SRCC | DEST |
            ((triangle->color & (1U << plane)) != 0U ? 0xfaU : 0x0aU);
        draw_custom->bltcon1 = 0U;
        draw_custom->bltamod = draw_custom->bltcmod = draw_custom->bltdmod = modulo;
        draw_custom->bltapt = drawing->triangle_mask + offset;
        draw_custom->bltcpt = draw_custom->bltdpt = drawing->surface.planes[plane] + offset;
        draw_custom->bltsize = size;
    }
    ++drawing->triangles;
    drawing->video.masked_words += words * (s->bottom - s->top);
}

/* FMODE is write-only. Inspect the active merged Copper program on the
 * first confirmed animation frame, before Intuition can replace the list. */
static void sample_display(struct miga80_video_stats *stats)
{
    const struct cprlist *list;
    ULONG i;
    Forbid();
    list = GfxBase->ActiView != NULL ? GfxBase->ActiView->LOFCprList : NULL;
    if (list != NULL && list->start != NULL && list->start == GfxBase->LOFlist &&
        list->MaxCount > 0 && list->MaxCount <= 4096) {
        for (i = 0U; i < (ULONG)list->MaxCount; ++i) {
            UWORD reg = list->start[2U*i], value = list->start[2U*i+1U];
            if (reg == 0xffffU && value == 0xfffeU) { break; }
            if (reg == 0x1fcU) { stats->fmode = value; }
            if (reg == 0x092U) { stats->ddf_start = value; }
            if (reg == 0x094U) { stats->ddf_stop = value; }
        }
    }
    Permit();
}

/* Acquire ownership before suppressing task switches. Interrupts stay live
 * for the tracker, input and graphics.library. Sample enables, not BBUSY. */
static UWORD begin_blits(struct miga80_host_drawing *drawing)
{
    struct miga80_video_stats *stats = &drawing->video;
    UWORD saved, enabled;
    OwnBlitter();
    WaitBlit();
    Forbid();
    saved = draw_custom->dmaconr;
    draw_custom->dmacon = DMAF_SETCLR | DMAF_BLITTER | DMAF_BLITHOG;
    enabled = draw_custom->dmaconr & (DMAF_ALL | DMAF_MASTER | DMAF_BLITHOG);
    stats->dma_always &= enabled;
    stats->dma_seen |= enabled;
    stats->intena_always &= draw_custom->intenar;
    ++stats->batches;
    return saved;
}

static void end_blits(UWORD saved)
{
    wait_blitter();
    draw_custom->dmacon = (UWORD)((DMAF_BLITTER | DMAF_BLITHOG) & ~saved);
    DisownBlitter();
    Permit();
}

static void drain_display(struct miga80_host_drawing *drawing);

void miga80_host_drawing_flush(struct miga80_host_drawing *drawing)
{
    ULONG index;
    UWORD saved_dma;

    if (drawing->count == 0U) {
        return;
    }
    /* Successful worker exit can leave both a submitted frame and trailing
     * PLANAR commands. Finish the swap before touching the back buffer. */
    drain_display(drawing);
    begin_planar_write(drawing, drawing->commands[0].kind == DRAW_CLEAR ||
                       drawing->commands[0].kind == DRAW_MESH);
    saved_dma = begin_blits(drawing);
    for (index = draw_planar_fill(drawing); index < drawing->count; ++index) {
        const struct draw_command *command = &drawing->commands[index];
        if (command->kind == DRAW_MESH) {
            draw_mesh(drawing);
        } else if (command->kind == DRAW_TRIANGLE) {
            draw_hardware_triangle(drawing, &command->triangle);
        } else if (command->kind == DRAW_CLEAR) {
            clear_hardware(drawing, command->line.color);
        } else if (command->kind == DRAW_PIXEL) {
            wait_blitter();
            miga80_draw_planar_pset(&drawing->surface,
                (uint32_t)command->line.x0, (uint32_t)command->line.y0,
                command->line.color);
        } else {
            draw_hardware_line(drawing, &command->line);
        }
    }
    drawing->count = 0U;
    end_blits(saved_dma);
}

static void command_ready(struct miga80_host_drawing *drawing)
{
    ++drawing->count;
    if (drawing->count == DRAW_BATCH_SIZE) {
        if (FindTask(NULL) == drawing->owner) { /* NOSUPERVISOR */
            miga80_host_drawing_flush(drawing);
        } else {
            drawing->pending = 1U;
            Signal(drawing->owner, 1UL << drawing->request_bit);
            /* The owner clears pending after draining the whole batch.
             * This worker owns no lock, signal, I/O or DMA. */
            while (drawing->pending != 0U) { }
        }
    }
}

static void submit_command(struct miga80_host_drawing *drawing,
    const struct miga80_draw_line *line, enum draw_kind kind)
{
    struct draw_command *command = &drawing->commands[drawing->count];
    command->line = *line;
    command->kind = kind;
    command_ready(drawing);
}

static void submit_triangle(void *owner, const struct miga80_draw_triangle *triangle)
{
    struct miga80_host_drawing *drawing = owner;
    struct draw_command *command = &drawing->commands[drawing->count];
    command->triangle = *triangle;
    command->kind = DRAW_TRIANGLE;
    command_ready(drawing);
}

static void submit_line(void *owner, const struct miga80_draw_line *line)
{
    struct miga80_host_drawing *drawing = owner;
    submit_command(drawing, line, DRAW_LINE);
}

static void submit_pixel(void *owner, uint32_t x, uint32_t y, uint32_t color)
{
    struct miga80_host_drawing *drawing = owner;
    const struct miga80_draw_line line = {(int32_t)x, (int32_t)y, 0, 0, color};
    submit_command(drawing, &line, DRAW_PIXEL);
}

static void set_back_planes(struct miga80_host_drawing *drawing)
{
    struct BitMap *bitmap = miga80_animation_back(drawing->animation);
    unsigned int plane;
    for (plane = 0U; plane < 4U; ++plane) {
        drawing->surface.planes[plane] = bitmap->Planes[plane * 2U + 1U];
    }
}

/* PF1 is shared by the chunky image and the transient objects. A back
 * buffer only needs to lose the objects drawn into that same buffer two
 * flips ago. PF2, including its palette and mountains, is never touched. */
static UWORD begin_objects(struct miga80_host_drawing *drawing)
{
    const UWORD saved = begin_blits(drawing);
    draw_custom->bltcon1 = 0U;
    draw_custom->bltafwm = draw_custom->bltalwm = 0xffffU;
    return saved;
}

static void erase_objects(struct miga80_host_drawing *drawing, struct BitMap *bitmap,
                          const struct pf1_buffer *back)
{
    const unsigned int width = back->right - back->left;
    const unsigned int height = back->bottom - back->top;
    const ULONG offset = back->top * 32U + back->left * 2U;
    unsigned int plane;
    UWORD saved = begin_objects(drawing);
    draw_custom->bltcon0 = DEST;
    draw_custom->bltdmod = (UWORD)(32U - 2U * width);
    for (plane = 0U; plane < 4U; ++plane) {
        wait_blitter();
        draw_custom->bltdpt = bitmap->Planes[2U * plane] + offset;
        draw_custom->bltsize = (UWORD)((height << 6) | width);
    }
    end_blits(saved);
}

static void draw_objects(struct miga80_host_drawing *drawing, struct BitMap *bitmap,
                         struct pf1_buffer *back)
{
    const struct miga80_sprites *sprites = drawing->surface.sprites;
    unsigned int first = 0U;
    back->left = 16U;
    back->top = 256U;
    back->right = back->bottom = 0U;
    if (sprites == NULL || !sprites->count) { return; }
    while (first < sprites->count) {
        unsigned int i, plane;
        /* Prepare outside the critical section. No worker allocations or DMA. */
        const unsigned int count = miga80_bob_batch(drawing->cache, sprites, first,
                                                     drawing->batch);
        const UWORD saved = begin_objects(drawing);
        draw_custom->bltcon0 = SRCA | SRCB | SRCC | DEST | 0xcaU;
        for (i = 0U; i < count; ++i) {
            const struct miga80_bob *b = &drawing->batch[i];
            const ULONG offset = b->y * 32U + b->x * 2U;
            if (b->x < back->left) { back->left = b->x; }
            if (b->y < back->top) { back->top = b->y; }
            if (b->x + b->width > back->right) { back->right = b->x + b->width; }
            if (b->y + b->height > back->bottom) { back->bottom = b->y + b->height; }
            wait_blitter();
            draw_custom->bltamod = draw_custom->bltbmod = (UWORD)(2U * (b->stride - b->width));
            draw_custom->bltcmod = draw_custom->bltdmod = (UWORD)(32U - 2U * b->width);
            for (plane = 0U; plane < 4U; ++plane) {
                if (plane != 0U) { wait_blitter(); }
                draw_custom->bltapt = b->mask;
                draw_custom->bltbpt = b->mask + (plane + 1U) * b->plane_words;
                draw_custom->bltcpt = draw_custom->bltdpt = bitmap->Planes[2U * plane] + offset;
                draw_custom->bltsize = (UWORD)((b->height << 6) | b->width);
            }
        }
        end_blits(saved);
        first += count;
    }
    drawing->objects.count += first;
    ++drawing->objects.frames;
}

static void confirm_frame(struct miga80_host_drawing *drawing)
{
    if (miga80_animation_frames(drawing->animation) == 1U) { sample_display(&drawing->video); }
    /* With early release the worker can already be building the next list. */
    if (drawing->submitted_objects) {
        drawing->objects.last_q16 = miga80_animation_time(drawing->animation);
        if (drawing->objects.frames == 1U) {
            drawing->objects.first_q16 = drawing->objects.last_q16;
        }
#ifdef MIGA80_OBJECT_BENCH
        ++drawing->objects.confirmed;
#endif
    }
    set_back_planes(drawing);
    /* A full clear can replace the old image without ever reading it. */
    if (drawing->pf2 == PF2_MODIFIED) { drawing->pf2 = PF2_STALE; }
}

#ifdef MIGA80_OBJECT_BENCH
void miga80_host_object_benchmark(struct miga80_host_drawing *d,
    APTR code, APTR stack, int overlap)
{
    struct BitMap *back = miga80_animation_back(d->animation);
    const ULONG mask = MEMF_CHIP | MEMF_FAST;
    d->overlap = overlap;
    d->objects.code_mem = TypeOfMem(code) & mask;
    d->objects.stack_mem = TypeOfMem(stack) & mask;
    d->objects.sheet_mem = TypeOfMem(d->surface.sprites) & mask;
    d->objects.cache_mem = TypeOfMem(d->cache->data) & mask;
    d->objects.bitmap_mem = TypeOfMem(back->Planes[0]) & mask;
}

#endif

static int poll_display(struct miga80_host_drawing *drawing)
{
    if (!drawing->awaiting_display) { return 1; }
    if (!miga80_animation_poll(drawing->animation)) { return 0; }
    confirm_frame(drawing);
    drawing->awaiting_display = 0;
    return 1;
}

static void drain_display(struct miga80_host_drawing *drawing)
{
    while (!poll_display(drawing)) { Wait(miga80_animation_signals(drawing->animation)); }
}

static int service_drawing(void *data, ULONG signals)
{
    struct miga80_host_drawing *drawing = data;
    (void)signals;
    /* Preserve a new request across partial replies. No commands, clears
     * or pointer swaps can run until both SafeMessage and DispMessage. */
    if (!poll_display(drawing)) { return 1; }
    if (drawing->pending == 1U) {
        miga80_host_drawing_flush(drawing);
        drawing->pending = 0U;
    } else if (drawing->pending == 2U) {
        uint8_t *front[4];
        unsigned int plane;
        struct BitMap *bitmap = miga80_animation_back(drawing->animation);
        struct pf1_buffer *back = &drawing->pf1[miga80_animation_frames(drawing->animation) & 1U];
        miga80_host_drawing_flush(drawing);
        sync_planar_back(drawing);
        if (drawing->surface.pixel_written) {
            drawing->pixel_present = drawing->surface.pixel_written != MIGA80_PIXEL_CLEARED;
            drawing->pf1[0].stale = drawing->pf1[1].stale = 1;
            drawing->surface.pixel_written = 0U;
        }
        if (drawing->pixel_present && (back->stale || back->right != 0U)) {
            struct EClockVal start, end;
            ULONG ticks;
            enum Miga80C2P4Status status;
            for (plane = 0U; plane < 4U; ++plane) { front[plane] = bitmap->Planes[plane * 2U]; }
            drawing->c2p.frequency = ReadEClock(&start);
            status = convert_pixel(drawing, front, bitmap->BytesPerRow);
            (void)ReadEClock(&end);
            /* A single bounded full-frame conversion is below one 32-bit wrap. */
            ticks = end.ev_lo - start.ev_lo;
            if (status != MIGA80_C2P4_OK) { return 0; }
            if (drawing->c2p.calls == 0U || ticks < drawing->c2p.minimum) {
                drawing->c2p.minimum = ticks;
            }
            if (ticks > drawing->c2p.maximum) { drawing->c2p.maximum = ticks; }
            drawing->c2p.ticks += ticks;
            ++drawing->c2p.calls;
            if (drawing->surface.sprites != NULL && drawing->surface.sprites->count) {
                ++drawing->objects.conversions;
            }
        } else if (!drawing->pixel_present && (back->stale || back->right != 0U)) {
            if (back->stale) {
                back->left = back->top = 0U;
                back->right = 16U;
                back->bottom = 256U;
            }
            erase_objects(drawing, bitmap, back);
        }
        back->stale = 0;
        draw_objects(drawing, bitmap, back);
        drawing->submitted_objects = drawing->surface.sprites != NULL && drawing->surface.sprites->count;
        if (!miga80_animation_request(drawing->animation)) { return 0; }
        /* Start the clock on a confirmed frame. From the second flip3 on,
         * release CPU scratch only. All DMA writes have completed, and
         * poll_display still guards both bitmap pointers. */
        if (drawing->early_request && miga80_animation_frames(drawing->animation)) {
            ++drawing->video.mesh_early;
            drawing->awaiting_display = 1;
            drawing->pending = 0U;
            return 1;
        }
#ifdef MIGA80_OBJECT_BENCH
        /* Keep the OBJECTS timing experiment separate from flip3. */
        if (drawing->overlap && drawing->surface.layer == MIGA80_LAYER_OBJECTS &&
            drawing->surface.sprites != NULL && drawing->surface.sprites->count &&
            drawing->objects.frames > 1U && drawing->pf2 == PF2_SYNCED &&
            !drawing->pixel_present) {
            ++drawing->objects.early;
            drawing->awaiting_display = 1;
            drawing->pending = 0U;
            return 1;
        }
#endif
        drawing->pending = 3U;
    } else if (drawing->pending == 4U) {
        miga80_host_drawing_flush(drawing);
        publish_color_response(drawing, drawing->response);
        drawing->pending = 0U;
    } else if (drawing->pending == 5U) {
        miga80_host_drawing_flush(drawing);
        draw_runtime_text(drawing, &drawing->text);
        drawing->pending = 0U;
    }
    if (drawing->pending == 3U && miga80_animation_poll(drawing->animation)) {
        confirm_frame(drawing);
        drawing->pending = 0U;
    }
    return 1;
}

static void submit_clear(void *owner, uint32_t color)
{
    struct miga80_host_drawing *drawing = owner;
    const struct miga80_draw_line line = {0, 0, 0, 0, color};
    submit_command(drawing, &line, DRAW_CLEAR);
}

static void submit_flip(void *owner)
{
    struct miga80_host_drawing *drawing = owner;
    if (drawing->animation == NULL) { return; }
    drawing->pending = 2U;
    if (FindTask(NULL) == drawing->owner) {
        if (!service_drawing(drawing, 0U)) { drawing->pending = 0U; return; }
        while (drawing->pending != 0U) {
            Wait(miga80_animation_signals(drawing->animation));
            (void)service_drawing(drawing, 0U);
        }
    } else {
        Signal(drawing->owner, 1UL << drawing->request_bit);
        while (drawing->pending != 0U) { }
    }
}

static uint32_t read_time(void *owner)
{
    struct miga80_host_drawing *drawing = owner;
    return drawing->animation != NULL ? miga80_animation_time(drawing->animation) : 0U;
}

static void submit_owner_request(struct miga80_host_drawing *drawing,
                                 ULONG pending)
{
    drawing->pending = pending;
    if (FindTask(NULL) == drawing->owner) {
        (void)service_drawing(drawing, 0U);
    } else {
        Signal(drawing->owner, 1UL << drawing->request_bit);
        while (drawing->pending != 0U) { }
    }
}

static void submit_color_response(void *owner, uint32_t response)
{
    struct miga80_host_drawing *drawing = owner;
    if (response >= MIGA80_RESPONSE_COUNT) { return; }
    drawing->response = response;
    submit_owner_request(drawing, 4U);
}

static void submit_text(void *owner, const struct miga80_draw_text *text)
{
    struct miga80_host_drawing *drawing = owner;
    drawing->text = *text;
    submit_owner_request(drawing, 5U);
}

int miga80_host_drawing_scene3(struct miga80_host_drawing *drawing)
{
    drawing->scene = AllocMem(sizeof(*drawing->scene), MEMF_PUBLIC);
    if (!drawing->scene) { return 0; }
    drawing->video.mesh_mem = TypeOfMem(drawing->scene) & (MEMF_CHIP | MEMF_FAST);
    miga80_mesh3_init(drawing->scene);
    return 1;
}

/* Entry points from drawing_bridge.S run on the generated program's stack. */
void miga80_draw_view3(struct miga80_draw_surface *surface, int32_t focal, int32_t near_z, int32_t far_z)
{
    struct miga80_host_drawing *d = surface->owner;
    miga80_mesh3_view(d->scene, focal, near_z, far_z);
}

void miga80_draw_pos3(struct miga80_draw_surface *surface, int32_t x, int32_t y, int32_t z)
{
    struct miga80_host_drawing *d = surface->owner;
    miga80_mesh3_pos(d->scene, x, y, z);
}

void miga80_draw_rot3(struct miga80_draw_surface *surface, int32_t x, int32_t y, int32_t z)
{
    struct miga80_host_drawing *d = surface->owner;
    miga80_mesh3_rot(d->scene, x, y, z);
}

void miga80_draw_light3(struct miga80_draw_surface *surface, int32_t x, int32_t y, int32_t z)
{
    struct miga80_host_drawing *d = surface->owner;
    miga80_mesh3_light(d->scene, x, y, z);
}

void miga80_draw_draw3(struct miga80_draw_surface *surface, uint32_t id, uint32_t mode)
{
    struct miga80_host_drawing *d = surface->owner;
    enum miga80_mesh3_batch batch = MIGA80_MESH_ORDERED;
    if (d->count == 1U) {
        if (d->commands[0].kind == DRAW_CLEAR && d->commands[0].line.color == 0U) {
            batch = MIGA80_MESH_BEGIN;
            if (d->awaiting_display) { ++d->video.mesh_ahead; }
        } else if (d->commands[0].kind == DRAW_MESH) {
            batch = MIGA80_MESH_APPEND;
        }
    }
    if (miga80_mesh3_draw(d->scene, surface, id, mode, batch)) {
        d->commands[0].kind = DRAW_MESH;
    }
    ++d->video.mesh_draws;
    d->video.mesh_vertices += d->scene->vertex_count;
}

void miga80_draw_flip3(struct miga80_draw_surface *surface)
{
    struct miga80_host_drawing *d = surface->owner;
    d->early_request = d->scene != NULL && FindTask(NULL) != d->owner;
    miga80_draw_flip(surface);
    d->early_request = 0;
}

int miga80_host_drawing_sprites(struct miga80_host_drawing *drawing, int animated)
{
    drawing->surface.sprites = AllocMem(sizeof(*drawing->surface.sprites), MEMF_PUBLIC);
    if (drawing->surface.sprites == NULL) { return 0; }
    miga80_sprites_init(drawing->surface.sprites);
    if (animated) {
        drawing->cache = AllocMem(sizeof(*drawing->cache), MEMF_CHIP | MEMF_CLEAR);
        if (drawing->cache == NULL) { return 0; }
    }
    return 1;
}

void miga80_host_video_stats(struct miga80_host_drawing *drawing,
    struct miga80_video_stats *stats) { *stats = drawing->video; }

void miga80_host_object_stats(struct miga80_host_drawing *drawing,
    struct miga80_object_stats *stats) { *stats = drawing->objects; }

int miga80_host_drawing_animate(struct miga80_host_drawing *drawing,
    struct Screen *screen, struct miga80_supervisor_events *events)
{
    drawing->animation = miga80_animation_create(screen);
    if (drawing->animation == NULL) { return 0; }
    events->signals |= miga80_animation_signals(drawing->animation);
    set_back_planes(drawing);
    return 1;
}

void miga80_host_drawing_finish(struct miga80_host_drawing *drawing, int keep_frame)
{
    unsigned int plane;
    drain_display(drawing);
    if (keep_frame && drawing->surface.sprites != NULL && drawing->surface.sprites->count) {
        miga80_sprites_flatten(drawing->surface.sprites, drawing->surface.pixels);
        drawing->surface.sprites->count = 0U;
        drawing->surface.pixel_written = 1U;
    }
    if (drawing->animation == NULL) { return; }
    while (!miga80_animation_poll(drawing->animation)) {
        Wait(miga80_animation_signals(drawing->animation));
    }
    drawing->frames = miga80_animation_frames(drawing->animation);
    drawing->elapsed = miga80_animation_time(drawing->animation);
    if (keep_frame && drawing->frames && !drawing->surface.pixel_written) {
        const struct pf1_buffer *last = &drawing->pf1[(drawing->frames - 1U) & 1U];
        if (last->right != 0U) {
            unsigned int x, y;
            /* Keep exactly the last published BOBs when restoring the editor. */
            for (plane = 0U; plane < 4U; ++plane) {
                drawing->surface.planes[plane] =
                    miga80_animation_front(drawing->animation)->Planes[2U * plane];
            }
            for (y = last->top; y < last->bottom; ++y) {
                for (x = last->left * 16U; x < last->right * 16U; ++x) {
                    drawing->surface.pixels[y * 256U + x] =
                        miga80_draw_planar_pixel(&drawing->surface, x, y);
                }
            }
        }
    }
    for (plane = 0U; plane < 4U; ++plane) {
        UBYTE *destination = drawing->storage + plane * MIGA80_DRAW_PLANE_BYTES;
        if (drawing->frames != 0U) {
            CopyMem(miga80_animation_front(drawing->animation)->Planes[plane * 2U + 1U],
                    destination, MIGA80_DRAW_PLANE_BYTES);
        }
        drawing->surface.planes[plane] = destination;
    }
    miga80_animation_destroy(drawing->animation);
    drawing->animation = NULL;
    drawing->pending = 0U;
}
ULONG miga80_host_drawing_frames(struct miga80_host_drawing *drawing) { return drawing->frames; }
ULONG miga80_host_drawing_elapsed(struct miga80_host_drawing *drawing) { return drawing->elapsed; }

struct miga80_host_drawing *miga80_host_drawing_create(
    uint8_t *pixels, struct miga80_drawing_context *context,
    struct miga80_supervisor_events *events, struct Screen *screen,
    const struct miga80_ast_function *ast)
{
    struct miga80_host_drawing *drawing =
        AllocMem(sizeof(*drawing), MEMF_PUBLIC | MEMF_CLEAR);
    unsigned int plane;

    if (drawing == NULL) {
        return NULL;
    }
    drawing->video.fmode = drawing->video.ddf_start = drawing->video.ddf_stop = 0xffffU;
    drawing->video.dma_always = drawing->video.intena_always = 0xffffU;
    drawing->backend = MIGA80_C2P_DEFAULT;
    drawing->screen = screen;
    drawing->ast = ast;
    drawing->request_bit = AllocSignal(-1);
    drawing->owner = FindTask(NULL);
    drawing->storage = AllocMem(4U * MIGA80_DRAW_PLANE_BYTES,
                                MEMF_CHIP | MEMF_PUBLIC | MEMF_CLEAR);
    drawing->triangle_mask = AllocMem(MIGA80_DRAW_PLANE_BYTES, MEMF_CHIP | MEMF_CLEAR);
    if (drawing->request_bit < 0 || drawing->storage == NULL || drawing->triangle_mask == NULL) {
        miga80_host_drawing_destroy(drawing);
        return NULL;
    }
    drawing->surface.layer = MIGA80_LAYER_PIXEL;
    drawing->surface.pixels = pixels;
    drawing->surface.planar_line = submit_line;
    drawing->surface.planar_pset = submit_pixel;
    drawing->surface.planar_tri = submit_triangle;
    drawing->surface.owner = drawing;
    drawing->surface.clear = submit_clear;
    drawing->surface.flip = submit_flip;
    drawing->surface.time = read_time;
    drawing->surface.color_response = submit_color_response;
    drawing->surface.text = submit_text;
    for (plane = 0U; plane < 4U; ++plane) {
        drawing->surface.planes[plane] =
            drawing->storage + plane * MIGA80_DRAW_PLANE_BYTES;
    }
    context->drawing_state = (uint32_t)(uintptr_t)&drawing->surface;
    events->signals = 1UL << drawing->request_bit;
    events->service = service_drawing;
    events->data = drawing;
    return drawing;
}

int miga80_host_drawing_publish(struct miga80_host_drawing *drawing,
                                struct BitMap *destination)
{
    uint8_t *front[4];
    unsigned int plane;

    if (destination == NULL || destination->Depth != 8U) {
        return 0;
    }
    for (plane = 0U; plane < 4U; ++plane) {
        unsigned int row;
        front[plane] = destination->Planes[plane * 2U];
        if (front[plane] == NULL || destination->Planes[plane * 2U + 1U] == NULL) {
            return 0;
        }
        for (row = 0U; row < MIGA80_DRAW_HEIGHT; ++row) {
            CopyMem(drawing->surface.planes[plane] + row * MIGA80_DRAW_PLANE_STRIDE,
                    destination->Planes[plane * 2U + 1U] + row * destination->BytesPerRow,
                    MIGA80_DRAW_PLANE_STRIDE);
        }
    }
    return convert_pixel(drawing, front, destination->BytesPerRow) == MIGA80_C2P4_OK;
}

struct miga80_draw_surface *miga80_host_drawing_surface(
    struct miga80_host_drawing *drawing)
{
    return &drawing->surface;
}

ULONG miga80_host_drawing_lines(struct miga80_host_drawing *drawing)
{
    return drawing->lines;
}

ULONG miga80_host_drawing_triangles(struct miga80_host_drawing *drawing)
{
    return drawing->triangles;
}

void miga80_host_drawing_destroy(struct miga80_host_drawing *drawing)
{
    WaitBlit();
    miga80_host_drawing_finish(drawing, 0);
    restore_editor_palette(drawing);
    drawing->pending = 0U;
    if (drawing->request_bit >= 0) {
        (void)SetSignal(0U, 1UL << drawing->request_bit);
        FreeSignal(drawing->request_bit);
    }
    if (drawing->storage != NULL) {
        FreeMem(drawing->storage, 4U * MIGA80_DRAW_PLANE_BYTES);
    }
    if (drawing->triangle_mask != NULL) {
        FreeMem(drawing->triangle_mask, MIGA80_DRAW_PLANE_BYTES);
    }
    if (drawing->scene != NULL) { FreeMem(drawing->scene, sizeof(*drawing->scene)); }
    if (drawing->cache != NULL) { FreeMem(drawing->cache, sizeof(*drawing->cache)); }
    if (drawing->surface.sprites != NULL) {
        FreeMem(drawing->surface.sprites, sizeof(*drawing->surface.sprites));
    }
    FreeMem(drawing, sizeof(*drawing));
}
