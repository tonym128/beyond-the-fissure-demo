; The graphics processor's program: the lines between two edges, cut to the picture, each handed to the blitter.
; The 68000 writes pieces of shapes into a ring of 60, 8 long words each: the first line << 16 | how many, the left and right
; edge (16.16), what each changes by a line, the blitter's order, the colour. head: where it writes next; tail: what is next here.
        .gpu
        .org    $F03000
RING    .equ    $F03800
RINGEND .equ    $F03F80
B_CMD   .equ    $F02238

        movei   #RING,r14
        movei   #head,r20
        movei   #tail,r21
        movei   #B_CMD,r22
        movei   #$F0223C,r23            ; the count
        movei   #$F0220C,r24            ; where to, and where from
        movei   #$F02230,r25
        movei   #$F02268,r26            ; the pattern, and the source
        movei   #$F02240,r27
        movei   #320,r18
        movei   #line,r16
        movei   #skip,r17
        movei   #$10000,r19
        movei   #RINGEND,r28
idle:   load    (r20),r0
        cmp     r0,r14
        jr      eq,idle
        nop
        load    (r14),r1
        load    (r14+1),r2
        load    (r14+2),r3
        load    (r14+3),r4
        load    (r14+4),r5
        load    (r14+5),r6
        load    (r14+6),r7
        move    r1,r8
        shlq    #16,r8
        shrq    #16,r8                  ; how many
        shrq    #16,r1
        shlq    #16,r1                  ; the line, << 16
wait:   load    (r22),r0                ; the last one has its colour still
        btst    #0,r0
        jr      eq,wait
        nop
        store   r7,(r26)
        addq    #4,r26
        store   r7,(r27)
        addq    #4,r27
        store   r7,(r26)
        subq    #4,r26
        store   r7,(r27)
        subq    #4,r27
line:   move    r2,r9
        sharq   #16,r9
        move    r3,r10
        sharq   #16,r10
        cmpq    #0,r9
        jr      pl,left
        nop
        moveq   #0,r9
left:   cmp     r18,r10                 ; r10 - 320
        jr      mi,right
        nop
        move    r18,r10
        subq    #1,r10
right:  sub     r9,r10                  ; nothing of it on the picture: less than 0
        jump    mi,(r17)
        nop
        addq    #1,r10
        or      r19,r10
        or      r1,r9
busy:   load    (r22),r0
        btst    #0,r0
        jr      eq,busy
        nop
        store   r9,(r24)
        store   r9,(r25)
        store   r10,(r23)
        store   r6,(r22)
skip:   add     r4,r2
        add     r5,r3
        subq    #1,r8
        jump    ne,(r16)
        add     r19,r1
        addqt   #32,r14
        cmp     r28,r14
        jr      ne,done
        nop
        movei   #RING,r14
done:   store   r14,(r21)
        movei   #idle,r0
        jump    t,(r0)
        nop
        .long
        .org    $F037F0
head:   .dc.l   RING
tail:   .dc.l   RING
        .dc.l   0,0
