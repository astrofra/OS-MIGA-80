; Position-independent prefix for the unmodified amitools DOS boot code.
; Kickstart has already initialized Intuition when it calls the floppy.
; No DOS calls, resident code, signal allocation or custom Copper list.
        include "intuition/screens.i"
        include "lvo/exec_lib.i"
        include "lvo/intuition_lib.i"

        movem.l d0-d1/a0-a2/a6,-(sp)
        lea     intuition(pc),a1
        moveq   #39,d0
        jsr     _LVOOpenLibrary(a6)
        tst.l   d0
        beq.s   resume
        movea.l d0,a6
        lea     screen_name(pc),a0
        lea     name_ptr(pc),a1
        move.l  a0,(a1)
        lea     black(pc),a0
        lea     palette_ptr(pc),a1
        move.l  a0,(a1)
        suba.l  a0,a0
        lea     tags(pc),a1
        jsr     _LVOOpenScreenTagList(a6)
        tst.l   d0
        beq.s   close_lib
        movea.l d0,a2
        move.l  a2,sc_UserData(a2)  ; ownership marker, no boot-block pointer
        movea.l a2,a0
        moveq   #0,d0
        jsr     _LVOPubScreenStatus(a6)
        btst    #0,d0
        bne.s   close_lib
        movea.l a2,a0
        jsr     _LVOCloseScreen(a6)
close_lib:
        movea.l a6,a1
        movea.l 20(sp),a6
        jsr     _LVOCloseLibrary(a6)
resume:
        movem.l (sp)+,d0-d1/a0-a2/a6
        bra.w   dos_boot

intuition:   dc.b "intuition.library",0
screen_name: dc.b "MIGA80.Boot",0
        even
tags:   dc.l    SA_Width,320,SA_Height,256,SA_Depth,1
        dc.l    SA_Quiet,1,SA_ShowTitle,0,SA_Draggable,0,SA_Exclusive,1
        dc.l    SA_ColorMapEntries,32,SA_FullPalette,1
        dc.l    SA_PubName
name_ptr:    dc.l 0
        dc.l    SA_Colors32
palette_ptr: dc.l 0
        dc.l    TAG_DONE,0
black:  dc.l    32<<16
        dcb.l   32*3+1,0
dos_boot:
