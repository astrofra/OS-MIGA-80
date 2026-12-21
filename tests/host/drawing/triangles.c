#include <assert.h>
#include <stdint.h>
#include <string.h>
#include "graphics/drawing.h"
#include "check_planar_fill.h"

static void planar_fill_tests(void)
{
    static const struct miga80_draw_triangle cases[] = {
        {-12, -9, 300, 0, 0, 300, 3}, {256, 256, 256, -8, -8, 256, 5},
        {16, 0, 255, 17, 16, 256, 15}, {1, 200, 201, 88, 247, -11, 0},
        {0, 0, 0, 256, 1, 256, 9}, {255, 0, 256, 0, 256, 256, 12}
    };
    static const struct miga80_draw_triangle sparse[] = {
        {0, 0, 5, 0, 0, 5, 3}, {250, 250, 256, 250, 256, 256, 4}
    };
    static const struct miga80_draw_triangle empty[] = {
        {0, 0, 128, 128, 256, 256, 5}, {99, 99, 98, 99, 100, 0, 16},
        {-32769, 0, 99, 0, 0, 99, 5}, {-100, 0, -10, 0, -10, 256, 9}
    };
    static struct miga80_planar_fill fill;
    static struct miga80_draw_surface reference;
    static uint8_t planes[4U * MIGA80_DRAW_PLANE_BYTES];
    uint32_t random = 1200U;
    unsigned int i, j, trial, checked = 0;
    reference.layer = MIGA80_LAYER_PLANAR;
    for (i = 0; i < 4U; ++i) { reference.planes[i] = planes + i * MIGA80_DRAW_PLANE_BYTES; }
    miga80_planar_fill_begin(&fill);
    for (i = 0; i < sizeof(empty) / sizeof(empty[0]); ++i) {
        assert(miga80_planar_fill_add(&fill, &reference.spans, empty + i));
    }
    assert(fill.count == 0U && !miga80_planar_fill_words(&fill));
    for (i = 0; i < 2U; ++i) {
        assert(miga80_planar_fill_add(&fill, &reference.spans, sparse + i));
        assert(!miga80_planar_fill_words(&fill));
    }
    for (trial = 0; trial < 101U; ++trial) {
        memset(planes, 0, sizeof(planes));
        miga80_planar_fill_begin(&fill);
        for (i = 0; i < MIGA80_FILL_TRIANGLES; ++i) {
            int32_t v[6];
            struct miga80_draw_triangle t;
            for (j = 0; j < 6U; ++j) {
                random = random * 1664525U + 1013904223U;
                v[j] = (int32_t)(random >> 16) % 416 - 80;
            }
            t = (struct miga80_draw_triangle){v[0],v[1],v[2],v[3],v[4],v[5],(random >> 8) & 15U};
            if (!trial) { t = cases[i]; }
            if (trial == 1U) { t = cases[0]; t.color = i == 5U ? 0U : 7U; }
            miga80_draw_triangle(&reference, &t);
            assert(miga80_planar_fill_add(&fill, &reference.spans, &t));
        }
        if (!trial) {
            assert(fill.count == MIGA80_FILL_TRIANGLES);
            assert(!miga80_planar_fill_add(&fill, &reference.spans, cases));
        }
        if (miga80_planar_fill_words(&fill)) {
            check_planar_fill(&fill, planes);
            ++checked;
        }
    }
    assert(checked >= 95U);
}

static int64_t orient(int32_t ax, int32_t ay, int32_t bx, int32_t by,
    int32_t px, int32_t py)
{
    return (int64_t)(bx-ax)*(py-ay) - (int64_t)(by-ay)*(px-ax);
}

void triangle_tests(void)
{
    static struct miga80_draw_surface surface;
    static uint8_t guarded[65536+32];
    static uint8_t reference[65536];
    uint32_t random = 68020U;
    unsigned int trial, x, y, i;
    planar_fill_tests();
    surface.pixels = guarded+16; surface.layer = MIGA80_LAYER_PIXEL;
    for (trial = 0; trial < 150U; ++trial) {
        int32_t v[6];
        int64_t area;
        struct miga80_draw_triangle t;
        for (i = 0; i < 6U; ++i) {
            random = random * 1664525U + 1013904223U;
            v[i] = (int32_t)(random >> 16) % 640 - 192;
        }
        if (trial == 0U) { v[0]=0;v[1]=0;v[2]=256;v[3]=0;v[4]=0;v[5]=256; }
        if (trial == 1U) { v[0]=0;v[1]=0;v[2]=0;v[3]=256;v[4]=1;v[5]=256; }
        if (trial == 2U) { v[0]=-32768;v[1]=-32768;v[2]=32767;v[3]=-32768;v[4]=32767;v[5]=32767; }
        if (trial == 3U) { v[0]=10;v[1]=10;v[2]=20;v[3]=20;v[4]=30;v[5]=30; }
        area = orient(v[0],v[1],v[2],v[3],v[4],v[5]);
        if (area < 0) {
            int32_t tmp=v[2];v[2]=v[4];v[4]=tmp;
            tmp=v[3];v[3]=v[5];v[5]=tmp;
        }
        memset(reference, 3, sizeof(reference));
        for (y=0;y<256U;++y) { for (x=0;x<256U;++x) {
            int inside = area != 0;
            for (i=0;i<3U;++i) {
                unsigned int j=(i+1U)%3U;
                int32_t dx=v[j*2]-v[i*2], dy=v[j*2+1]-v[i*2+1];
                int64_t e=(int64_t)dx*((int32_t)y*2+1-v[i*2+1]*2) -
                    (int64_t)dy*((int32_t)x*2+1-v[i*2]*2);
                if (e<0 || (e==0 && !(dy<0 || (dy==0 && dx>0)))) { inside=0; }
            }
            if (inside) { reference[y*256+x]=(uint8_t)(trial%16U); }
        } }
        t=(struct miga80_draw_triangle){v[0],v[1],v[2],v[3],v[4],v[5],trial%16U};
        for (i=0;i<2U;++i) {
            int32_t tmp;
            memset(guarded, 0xa5, sizeof(guarded));
            memset(surface.pixels, 3, 65536U);
            miga80_draw_triangle(&surface, &t);
            assert(memcmp(surface.pixels,reference,65536U)==0);
            for (x=0;x<16U;++x) { assert(guarded[x]==0xa5 && guarded[65552U+x]==0xa5); }
            tmp=t.x1;t.x1=t.x2;t.x2=tmp;tmp=t.y1;t.y1=t.y2;t.y2=tmp;
        }
    }
}
