| ready_columns(shape, columns, to, from there to the background, how many): puts a shape made by ready.py on a page.
| Each step in its data ends with the next one's place in the code below, so there is nothing to compare or count.
        .text
        .align 2
        .global ready_columns
ready_columns:
        movem.l d2-d7/a2-a5,-(sp)
        movem.l 44(sp),a3-a5            | the shape, where its columns are, the first line of the first column on the page
        movem.l 56(sp),d5-d6
        lea     ready_code(pc),a2
        subq.w  #1,d6
        bra.s   2f
1:      lea     640(a5),a5
        dbra    d6,2f
        movem.l (sp)+,d2-d7/a2-a5
        rts
2:      move.w  (a4)+,d0
        beq.s   1b
        lea     (a3,d0.w),a1
        move.l  a5,a0
        move.w  (a1)+,d0
        jmp     (a2,d0.w)

ready_code:                             | end of the column
        lea     640(a5),a5
        dbra    d6,2b
        movem.l (sp)+,d2-d7/a2-a5
        rts
        adda.w  (a1)+,a0                | skip
        move.w  (a1)+,d0
        jmp     (a2,d0.w)
        move.l  (a1)+,d7                | a colour
        move.w  (a1)+,d0
        jmp     (a2,d0.w)
        move.l  (a1)+,d2                | what to keep, and what to put to it
        move.l  (a1)+,d3
        move.w  (a1)+,d0
        jmp     (a2,d0.w)
        .include "ready.inc"
