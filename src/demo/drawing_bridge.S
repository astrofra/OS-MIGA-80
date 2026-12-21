#include "compiler/abi/runtime.h"
        .text
        .even

        /* The C ABI preserves D2-D7/A2-A6, a superset of our runtime ABI.
         * Arguments are transient stack copies; the owner owns all data. */
        .globl _miga80_runtime_draw_pset
_miga80_runtime_draw_pset:
        movea.l MIGA80_ABI_RUNTIME_DRAWING_STATE_OFFSET(%a5),%a0
        cmpi.l  #MIGA80_LAYER_PIXEL,(%a0)
        bne.s   .L_planar_pset
        move.l  #1,4(%a0)
        jmp     _miga80_runtime_pset
.L_planar_pset:
        move.l  %d2,-(%a7)
        move.l  %d1,-(%a7)
        move.l  %d0,-(%a7)
        move.l  %a0,-(%a7)
        jsr     _miga80_draw_pset
        lea     16(%a7),%a7
        rts

        .globl _miga80_runtime_layer
_miga80_runtime_layer:
        move.l  %d0,-(%a7)
        move.l  MIGA80_ABI_RUNTIME_DRAWING_STATE_OFFSET(%a5),-(%a7)
        jsr     _miga80_draw_select
        addq.l  #8,%a7
        rts

        .globl _miga80_runtime_line_start
_miga80_runtime_line_start:
        move.l  %d2,-(%a7)
        move.l  %d1,-(%a7)
        move.l  %d0,-(%a7)
        move.l  MIGA80_ABI_RUNTIME_DRAWING_STATE_OFFSET(%a5),-(%a7)
        jsr     _miga80_draw_line_start
        lea     16(%a7),%a7
        rts

        .globl _miga80_runtime_line_end
_miga80_runtime_line_end:
        move.l  %d1,-(%a7)
        move.l  %d0,-(%a7)
        move.l  MIGA80_ABI_RUNTIME_DRAWING_STATE_OFFSET(%a5),-(%a7)
        jsr     _miga80_draw_line_end
        lea     12(%a7),%a7
        rts

        .globl _miga80_runtime_sin
_miga80_runtime_sin:
        move.l %d0,-(%a7)
        jsr _miga80_fix_sin
        addq.l #4,%a7
        rts

        .globl _miga80_runtime_cos
_miga80_runtime_cos:
        move.l %d0,-(%a7)
        jsr _miga80_fix_cos
        addq.l #4,%a7
        rts

        .globl _miga80_runtime_cls
_miga80_runtime_cls:
        move.l %d0,-(%a7)
        move.l MIGA80_ABI_RUNTIME_DRAWING_STATE_OFFSET(%a5),-(%a7)
        jsr _miga80_draw_clear
        addq.l #8,%a7
        rts

        .globl _miga80_runtime_flip
_miga80_runtime_flip:
        move.l MIGA80_ABI_RUNTIME_DRAWING_STATE_OFFSET(%a5),-(%a7)
        jsr _miga80_draw_flip
        addq.l #4,%a7
        rts

        .globl _miga80_runtime_time
_miga80_runtime_time:
        move.l MIGA80_ABI_RUNTIME_DRAWING_STATE_OFFSET(%a5),-(%a7)
        jsr _miga80_draw_time
        addq.l #4,%a7
        rts

        .globl _miga80_runtime_tri_middle
_miga80_runtime_tri_middle:
        move.l %d1,-(%a7)
        move.l %d0,-(%a7)
        move.l MIGA80_ABI_RUNTIME_DRAWING_STATE_OFFSET(%a5),-(%a7)
        jsr _miga80_draw_tri_middle
        lea 12(%a7),%a7
        rts

        .globl _miga80_runtime_tri_end
_miga80_runtime_tri_end:
        move.l %d1,-(%a7)
        move.l %d0,-(%a7)
        move.l MIGA80_ABI_RUNTIME_DRAWING_STATE_OFFSET(%a5),-(%a7)
        jsr _miga80_draw_tri_end
        lea 12(%a7),%a7
        rts

        .globl _miga80_runtime_color_response
_miga80_runtime_color_response:
        move.l %d0,-(%a7)
        move.l MIGA80_ABI_RUNTIME_DRAWING_STATE_OFFSET(%a5),-(%a7)
        jsr _miga80_draw_color_response
        addq.l #8,%a7
        rts

        .globl _miga80_runtime_print_start
_miga80_runtime_print_start:
        move.l %d2,-(%a7)
        move.l %d1,-(%a7)
        move.l %d0,-(%a7)
        move.l MIGA80_ABI_RUNTIME_DRAWING_STATE_OFFSET(%a5),-(%a7)
        jsr _miga80_draw_print_start
        lea 16(%a7),%a7
        rts

        .globl _miga80_runtime_print_end
_miga80_runtime_print_end:
        move.l %d0,-(%a7)
        move.l MIGA80_ABI_RUNTIME_DRAWING_STATE_OFFSET(%a5),-(%a7)
        jsr _miga80_draw_print_end
        addq.l #8,%a7
        rts

        /* Drawing services take the surface followed by zero, two or three arguments. */
        .macro  drawing_service name, count
        .globl  _miga80_runtime_\name
_miga80_runtime_\name:
        .if     \count == 3
        move.l  %d2,-(%a7)
        .endif
        .if     \count >= 2
        move.l  %d1,-(%a7)
        move.l  %d0,-(%a7)
        .endif
        move.l  MIGA80_ABI_RUNTIME_DRAWING_STATE_OFFSET(%a5),-(%a7)
        jsr     _miga80_draw_\name
        lea     (4+4*\count)(%a7),%a7
        rts
        .endm
        drawing_service sget, 2
        drawing_service sset, 3
        drawing_service pal, 2
        drawing_service palt, 2
        drawing_service spr_flags, 2
        drawing_service spr_size, 2
        drawing_service spr, 3
        drawing_service view3, 3
        drawing_service pos3, 3
        drawing_service rot3, 3
        drawing_service light3, 3
        drawing_service draw3, 2
        drawing_service flip3, 0
