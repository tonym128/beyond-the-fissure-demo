; The sound processor's program: four voices, mixed for every sample that goes out.
; A voice is 8 long words at voices: where it reads, the end, bytes to go back there (0: it stops), the fraction,
; the step (16.16; 0: silent), the volume (0-64).
        .dsp
        .org    $F1B000
D_FLAGS .equ    $F1A100
L_I2S   .equ    $F1A148
R_I2S   .equ    $F1A14C

        movei   #start,r0               ; the interrupt vectors are 16 bytes each
        jump    t,(r0)
        nop
        nop
        nop
        nop
        nop
        movei   #sample,r27             ; F1B010: a sample is wanted
        jump    t,(r27)
        nop
        nop
        nop
        nop
        .org    $F1B050
start:  movei   #D_FLAGS,r1             ; this runs in the second set of registers, the interrupt in the first
        movei   #$4020,r0               ; second set, sample interrupts on
        movei   #$F1CFF0,r2
        moveta  r2,r31                  ; the interrupt's stack
        store   r0,(r1)
        nop
        nop
wait:   jr      t,wait
        nop

sample: movei   #D_FLAGS,r30
        load    (r30),r29
        movei   #voices,r14
        moveq   #0,r10                  ; the sum
        moveq   #4,r11
        movei   #next,r12
        movei   #$FFFF,r13
voice:  load    (r14+4),r4              ; the step
        cmpq    #0,r4
        jump    eq,(r12)
        nop
        load    (r14),r1
        load    (r14+1),r2
        load    (r14+3),r3
        load    (r14+5),r5
        loadb   (r1),r6
        shlq    #24,r6
        sharq   #24,r6
        imult   r5,r6
        add     r6,r10
        add     r4,r3
        move    r3,r7
        shrq    #16,r7
        and     r13,r3
        add     r7,r1
        cmp     r2,r1                   ; r1 - r2
        jr      mi,going
        nop
        load    (r14+2),r7
        cmpq    #0,r7
        jr      ne,again
        nop
        moveq   #0,r4
        store   r4,(r14+4)
again:  sub     r7,r1
going:  store   r1,(r14)
        store   r3,(r14+3)
next:   addqt   #32,r14
        subq    #1,r11
        movei   #voice,r7
        jump    ne,(r7)
        nop
        movei   #L_I2S,r7
        store   r10,(r7)
        addq    #4,r7
        store   r10,(r7)
        bclr    #3,r29                  ; and back
        bset    #10,r29
        load    (r31),r28
        addq    #2,r28
        addq    #4,r31
        jump    t,(r28)
        store   r29,(r30)
        .long
        .org    $F1B200
voices: .dcb.l  32,0
