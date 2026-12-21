/* Isolate drawing and conversion with the normal AGA display DMA active.
 * All coordinates are in bounds. No animation, Lua, music or flip in timings. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <devices/timer.h>
#include <exec/memory.h>
#include <graphics/gfxbase.h>
#include <graphics/modeid.h>
#include <hardware/blit.h>
#include <hardware/custom.h>
#include <hardware/dmabits.h>
#include <intuition/intuition.h>
#include <intuition/intuitionbase.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <proto/timer.h>
#include "graphics/c2p4_reference.h"
#include "graphics/drawing.h"

struct GfxBase *GfxBase;
struct IntuitionBase *IntuitionBase;
struct Device *TimerBase;
extern void orbys_stamp(uint8_t *center);

enum { BALLS = 27, REPEATS = 12, SIDE = 15, PIXELS = 65536, PLANE = 8192 };
struct bob {
    ULONG mask[SIDE], bits[4][SIDE];
};
struct storage {
    struct bob shift[16];
    uint8_t chunky[PIXELS], reference[PIXELS];
    uint8_t planar[4][PLANE], expected[4][PLANE];
};
static struct storage *data;
static struct miga80_draw_surface surface;
static volatile struct Custom *const hw = (volatile struct Custom *)0xdff000UL;

/* All sixteen bit alignments, touching edges and overlapping neighbours.
 * Each two-word blit fits within a scanline, including the last row. */
static const UBYTE positions[BALLS][2] = {
    {7,7}, {246,248}, {41,84}, {54,90}, {67,96}, {80,102}, {93,108},
    {106,114}, {119,120}, {132,126}, {145,132}, {158,138}, {171,144},
    {184,150}, {197,156}, {210,162}, {223,168}, {236,174}, {82,104},
    {107,97}, {121,118}, {133,117}, {194,153}, {154,125}, {87,71},
    {147,116}, {92,117}
};

static void draw_lines(int x, int y)
{
    int j;
    unsigned int k = 9;
    for (j = -7; j <= 7; ++j) {
        const int half = 7 - j*j/9;
        if (k > 2) { --k; }
        miga80_draw_line_start(&surface, x-half, y+j, k);
        miga80_draw_line_end(&surface, x+half, y+j);
    }
    miga80_draw_line_start(&surface, x-4, y-4, 9);
    miga80_draw_line_end(&surface, x+1, y-4);
    miga80_draw_line_start(&surface, x-3, y+5, 7);
    miga80_draw_line_end(&surface, x+4, y+5);
}

static void prepare(void)
{
    unsigned int x, y, b, p;
    surface.layer = MIGA80_LAYER_PIXEL;
    surface.pixels = data->chunky;
    draw_lines(7, 7);
    for (y = 0; y < SIDE; ++y) {
        for (x = 0; x < SIDE; ++x) {
            unsigned int color = data->chunky[y*256+x];
            if (color == 0) { continue; }
            for (b = 0; b < 16; ++b) {
                ULONG bit = 0x80000000UL >> (x+b);
                data->shift[b].mask[y] |= bit;
                for (p = 0; p < 4; ++p) {
                    if (color & (1U << p)) { data->shift[b].bits[p][y] |= bit; }
                }
            }
        }
    }
}

static void wait_blitter(void)
{
    (void)hw->dmaconr;
    while ((hw->dmaconr & DMAF_BLTDONE) != 0U) { }
    (void)hw->dmaconr;
}

static void masked_blits(void)
{
    unsigned int i, p;
    UWORD saved;
    OwnBlitter();
    WaitBlit();
    saved = hw->dmaconr;
    hw->dmacon = DMAF_SETCLR | DMAF_BLITTER | DMAF_BLITHOG;
    /* A selects the sprite (B) or the untouched destination (C). */
    hw->bltcon0 = SRCA | SRCB | SRCC | DEST | 0xcaU;
    hw->bltcon1 = 0;
    hw->bltafwm = hw->bltalwm = 0xffffU;
    hw->bltamod = hw->bltbmod = 0;
    hw->bltcmod = hw->bltdmod = 32 - 4;
    for (i = 0; i < BALLS; ++i) {
        unsigned int x = positions[i][0]-7, y = positions[i][1]-7;
        unsigned int offset = y*32 + (x >> 4)*2;
        struct bob *bob = &data->shift[x & 15];
        for (p = 0; p < 4; ++p) {
            wait_blitter();
            hw->bltapt = bob->mask;
            hw->bltbpt = bob->bits[p];
            hw->bltcpt = hw->bltdpt = data->planar[p] + offset;
            hw->bltsize = (SIDE << 6) | 2;
        }
    }
    wait_blitter();
    hw->dmacon = (DMAF_BLITTER | DMAF_BLITHOG) & ~saved;
    DisownBlitter();
}

static int convert(uint8_t *chunky, uint8_t planes[4][PLANE])
{
    uint8_t *output[4] = {planes[0], planes[1], planes[2], planes[3]};
    return miga80_c2p4_kalms_color4(chunky, 256, 256, 256, output, 32) == MIGA80_C2P4_OK;
}

static int measure(void)
{
    struct EClockVal start, end;
    ULONG hz, lines, stamps, blits, c2p, window;
    uint8_t *region[4];
    unsigned int n, i;
    prepare();
    /* A non-zero, nonuniform backdrop exposes overwritten transparent pixels. */
    for (i = 0; i < PIXELS; ++i) { data->chunky[i] = (i ^ (i >> 8)) & 15; }
    memcpy(data->reference, data->chunky, PIXELS);
    if (!convert(data->chunky, data->planar)) { return 0; }
    surface.pixels = data->reference;
    hz = ReadEClock(&start);
    for (n = 0; n < REPEATS; ++n) {
        for (i = 0; i < BALLS; ++i) { draw_lines(positions[i][0], positions[i][1]); }
    }
    ReadEClock(&end);
    lines = end.ev_lo - start.ev_lo;
    ReadEClock(&start);
    for (n = 0; n < REPEATS; ++n) {
        for (i = 0; i < BALLS; ++i) {
            orbys_stamp(data->chunky + 256*positions[i][1] + positions[i][0]);
        }
    }
    ReadEClock(&end);
    stamps = end.ev_lo - start.ev_lo;
    if (memcmp(data->chunky, data->reference, PIXELS)) {
        puts("failure=chunky_mismatch"); return 0;
    }
    ReadEClock(&start);
    for (n = 0; n < REPEATS; ++n) {
        if (!convert(data->reference, data->expected)) { return 0; }
    }
    ReadEClock(&end);
    c2p = end.ev_lo - start.ev_lo;
    ReadEClock(&start);
    for (n = 0; n < REPEATS; ++n) { masked_blits(); }
    ReadEClock(&end);
    blits = end.ev_lo - start.ev_lo;
    if (memcmp(data->planar, data->expected, sizeof(data->planar))) {
        puts("failure=planar_mismatch"); return 0;
    }
    /* A separate converter-only trial. The 128 x 128 window is an example,
     * not the bounding box of the edge/overlap fixture above. */
    memset(data->planar, 0x5a, sizeof(data->planar));
    for (i = 0; i < 4; ++i) { region[i] = data->planar[i] + 64*32 + 8; }
    ReadEClock(&start);
    for (n = 0; n < REPEATS; ++n) {
        if (miga80_c2p4_kalms_color4(data->reference + 64*256 + 64,
                128, 128, 256, region, 32) != MIGA80_C2P4_OK) { return 0; }
    }
    ReadEClock(&end);
    window = end.ev_lo - start.ev_lo;
    for (i = 0; i < 4; ++i) {
        for (n = 0; n < PLANE; ++n) {
            unsigned int x = n % 32, y = n / 32;
            int inside = x >= 8 && x < 24 && y >= 64 && y < 192;
            if (data->planar[i][n] != (inside ? data->expected[i][n] : 0x5a)) {
                puts("failure=window_mismatch"); return 0;
            }
        }
    }
    printf("balls=%d\nrepeats=%d\neclock_hz=%lu\nlines_ticks=%lu\n"
           "stamp_ticks=%lu\nblitter_ticks=%lu\nc2p_ticks=%lu\n"
           "window_ticks=%lu\nshifted_bytes=%lu\nchunky_match=pass\n"
           "planar_match=pass\nwindow_match=pass\n",
           BALLS, REPEATS, hz, lines, stamps, blits, c2p, window, (ULONG)sizeof(data->shift));
    return hz && lines && stamps && blits && c2p && window;
}

int main(void)
{
    struct timerequest timer = {0};
    struct Screen *screen = NULL;
    int success = 0;
    GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 39);
    IntuitionBase = (struct IntuitionBase *)OpenLibrary("intuition.library", 39);
    if (GfxBase && IntuitionBase && OpenDevice(TIMERNAME, UNIT_ECLOCK,
            (struct IORequest *)&timer, 0) == 0) {
        TimerBase = timer.tr_node.io_Device;
        SetChipRev(SETCHIPREV_BEST);
        screen = OpenScreenTags(NULL, SA_DisplayID, PAL_MONITOR_ID | LORESDPF_KEY,
            SA_Width, 256, SA_Height, 256, SA_Depth, 8, SA_Type, CUSTOMSCREEN,
            SA_Quiet, TRUE, SA_ShowTitle, FALSE, SA_Interleaved, FALSE, TAG_DONE);
        data = AllocMem(sizeof(*data), MEMF_CHIP | MEMF_CLEAR);
        if (!screen) { puts("failure=screen"); }
        else if (!data) { puts("failure=chip_ram"); }
        else { success = measure(); }
        if (data) { FreeMem(data, sizeof(*data)); }
        if (screen && !CloseScreen(screen)) { success = 0; }
        CloseDevice((struct IORequest *)&timer);
    }
    if (IntuitionBase) { CloseLibrary((struct Library *)IntuitionBase); }
    if (GfxBase) { CloseLibrary((struct Library *)GfxBase); }
    printf("result=%s\n", success ? "pass" : "fail");
    return success ? 0 : 20;
}
