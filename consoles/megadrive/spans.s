| spans(job): fills the lines between two edges with one colour. This is where the time goes.
| job: left and right edge, 16.16, and what each moves a line; the first line's address; the address after the last; colour
| A long word is 8 pixels, and a line's next 8 are 640 bytes further on.
        .text
        .align 2
        .global spans_inside, spans_clipped

        .macro  loop clip
        movem.l d2-d7/a2-a6,-(sp)
        move.l  48(sp),a0
        move.l  a0,-(sp)
        movem.l (a0),d0-d3/a0/a6
        move.l  (sp),a1
        move.l  24(a1),d7
        lea     left_edge,a1
        lea     right_edge,a3
1:      move.l  d0,d4
        swap    d4
        move.l  d1,d5
        swap    d5
        add.l   d2,d0
        add.l   d3,d1
        .if \clip
        cmp.w   #207,d4
        bgt     8f
        tst.w   d5
        bmi     8f
        tst.w   d4
        bpl.s   2f
        moveq   #0,d4
2:      cmp.w   #207,d5
        ble.s   3f
        move.w  #207,d5
3:
        .endif
        cmp.w   d4,d5
        blt     8f
        lsl.w   #3,d4
        lsl.w   #3,d5
        lea     (a1,d4.w),a2
        lea     (a3,d5.w),a4
        move.w  (a2)+,d4                | column * 640
        lea     (a0,d4.w),a5
        move.w  (a4)+,d5
        sub.w   d4,d5
        beq.w   7f
        move.w  (a4)+,d4                | columns apart, in 4s: the size of one of the moves below
        sub.w   (a2)+,d4
        move.l  (a5),d6                 | the left end: (old ^ colour) & keep ^ colour
        eor.l   d7,d6
        and.l   (a2),d6
        eor.l   d7,d6
        move.l  d6,(a5)
        neg.w   d4
        jmp     5f+4(pc,d4.w)
        .irp    d,15360,14720,14080,13440,12800,12160,11520,10880,10240,9600,8960,8320,7680,7040,6400,5760,5120,4480,3840,3200,2560,1920,1280,640
        move.l  d7,\d(a5)
        .endr
5:      lea     (a5,d5.w),a5
        move.l  (a5),d6                 | and the right end
        eor.l   d7,d6
        and.l   (a4),d6
        eor.l   d7,d6
        move.l  d6,(a5)
        addq.l  #4,a0
        cmpa.l  a6,a0
        bne     1b
        bra.s   9f
7:      move.l  2(a2),d5                | both ends in the same 8 pixels
        or.l    2(a4),d5
        move.l  (a5),d6
        eor.l   d7,d6
        and.l   d5,d6
        eor.l   d7,d6
        move.l  d6,(a5)
8:      addq.l  #4,a0
        cmpa.l  a6,a0
        bne     1b
9:      move.l  (sp)+,a0
        movem.l d0-d1,(a0)
        movem.l (sp)+,d2-d7/a2-a6
        rts
        .endm

spans_inside:
        loop    0
spans_clipped:
        loop    1

        .section .rodata
        .align  2
left_edge:                              | for each x: column * 640, column * 4, the pixels to keep
        .set    x,0
        .rept   208
        .word   (x>>3)*640, (x>>3)*4
        .long   ~(0xFFFFFFFF>>((x&7)*4))&0xFFFFFFFF
        .set    x,x+1
        .endr
right_edge:
        .set    x,0
        .rept   208
        .word   (x>>3)*640, (x>>3)*4
        .long   0x0FFFFFFF>>((x&7)*4)
        .set    x,x+1
        .endr
