#ifndef MIGA80_DEMO_DRAWING_HOST_H
#define MIGA80_DEMO_DRAWING_HOST_H

#include "demo/supervisor.h"
#include "graphics/drawing.h"

struct BitMap;
struct Screen;
struct miga80_ast_function;
struct miga80_host_drawing;
enum miga80_c2p_backend {
    MIGA80_C2P_MASK32, MIGA80_C2P_KALMS, MIGA80_C2P_REFERENCE,
    MIGA80_C2P_DEFAULT = MIGA80_C2P_KALMS
};
struct miga80_video_stats {
    ULONG batches;
    ULONG mesh_draws, mesh_vertices, mesh_batches, mesh_early, mesh_ahead, mesh_mem;
    ULONG mesh_before_palette, mesh_palette_q16;
    ULONG pf2_copies, pf2_discards;
    ULONG xor_batches, xor_words, xor_mask_words, masked_words;
    ULONG xor_hz, xor_prepare_ticks, xor_seed_ticks, xor_fill_ticks;
    UWORD fmode, ddf_start, ddf_stop;
    UWORD dma_always, dma_seen, intena_always;
};
void miga80_host_video_stats(struct miga80_host_drawing *drawing,
    struct miga80_video_stats *stats);
struct miga80_object_stats {
    ULONG frames, count, conversions, first_q16, last_q16;
#ifdef MIGA80_OBJECT_BENCH
    ULONG early, confirmed, code_mem, stack_mem, sheet_mem, cache_mem, bitmap_mem;
#endif
};
#ifdef MIGA80_OBJECT_BENCH
void miga80_host_object_benchmark(struct miga80_host_drawing *drawing,
    APTR code, APTR stack, int overlap);
#endif
int miga80_host_drawing_scene3(struct miga80_host_drawing *drawing);
int miga80_host_drawing_sprites(struct miga80_host_drawing *drawing, int animated);
void miga80_host_object_stats(struct miga80_host_drawing *drawing,
    struct miga80_object_stats *stats);
struct miga80_c2p_stats {
    uint64_t ticks;
    ULONG calls, frequency, minimum, maximum;
};
const char *miga80_c2p_backend_name(enum miga80_c2p_backend backend);
void miga80_host_drawing_backend(struct miga80_host_drawing *drawing,
    enum miga80_c2p_backend backend);
void miga80_host_drawing_c2p_stats(struct miga80_host_drawing *drawing,
    struct miga80_c2p_stats *stats);
struct miga80_host_drawing *miga80_host_drawing_create(
    uint8_t *pixels, struct miga80_drawing_context *context,
    struct miga80_supervisor_events *events, struct Screen *screen,
    const struct miga80_ast_function *ast);
int miga80_host_drawing_animate(struct miga80_host_drawing *drawing,
    struct Screen *screen, struct miga80_supervisor_events *events);
void miga80_host_drawing_finish(struct miga80_host_drawing *drawing, int keep_frame);
ULONG miga80_host_drawing_frames(struct miga80_host_drawing *drawing);
ULONG miga80_host_drawing_elapsed(struct miga80_host_drawing *drawing);
/* Owner only, after successful worker completion; discard on stop/fault. */
void miga80_host_drawing_flush(struct miga80_host_drawing *drawing);
int miga80_host_drawing_publish(struct miga80_host_drawing *drawing,
                                struct BitMap *destination);
struct miga80_draw_surface *miga80_host_drawing_surface(
    struct miga80_host_drawing *drawing);
ULONG miga80_host_drawing_lines(struct miga80_host_drawing *drawing);
ULONG miga80_host_drawing_triangles(struct miga80_host_drawing *drawing);
/* Owner only, after removing/joining the generated worker. */
void miga80_host_drawing_destroy(struct miga80_host_drawing *drawing);

#endif
