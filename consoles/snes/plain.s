; Drawing without the SA-1: pages are tiles in the console's memory, 28 in a row, 32 bytes each. A line's 8 pixels in a
; tile are two words, 16 bytes apart: the colour's bits 0 and 1, and its bits 2 and 3.

row_at: asl     a               ; line A of the page being drawn, to row
        sta     ry
        tax
        lda     f:row_of,x
        clc
        adc     dst
        sta     row
        rts
row_next:
        ldx     ry
        inx
        inx
        stx     ry
        lda     f:row_of,x
        clc
        adc     dst
        sta     row
        rts

fill_rows:                      ; the page at Y in bank A, filled with colour c / 2
        phb
        a8
        pha
        plb
        a16
        lda     #W*H/2/256      ; 256 bytes at a time
        sta     rows
        ldx     c
        lda     f:full,x
        sta     c
        lda     f:full23,x
        sta     c23
@r:     lda     c
        .repeat 8, i
        .repeat 8, k
        sta     a:i*32+k*2,y
        .endrepeat
        .endrepeat
        lda     c23
        .repeat 8, i
        .repeat 8, k
        sta     a:i*32+k*2+16,y
        .endrepeat
        .endrepeat
        tya
        clc
        adc     #256
        tay
        dec     rows
        beq     :+
        jmp     @r
:       plb
        rts

copy_rows:                      ; the page at X in bank t to Y in bank A
        phb
        a8
        pha
        plb
        a16
        cmp     t
        php
        lda     #W*H/2/128
        sta     rows
        plp
        bne     :+
        jmp     @near
:       lda     t
        cmp     #BANK_A
        bne     :+
        jmp     @from_a
:       jmp     @from_b
.macro  copying again, prefix
        .repeat 64, i
        .if prefix = 0
        lda     a:i*2,x
        .else
        lda     f:prefix*$10000+i*2,x
        .endif
        sta     a:i*2,y
        .endrepeat
        txa
        clc
        adc     #128
        tax
        tya
        clc
        adc     #128
        tay
        dec     rows
        beq     *+5
        jmp     again
        plb
        rts
.endmacro
@near:  copying @near, 0
@from_a: copying @from_a, BANK_A
@from_b: copying @from_b, BANK_B

; The screen's processor multiplies 16 by 8 bits at once, with signs, when it has no use for that itself.
multiply:                       ; A * zoom / 64
        sta     t2
        phx
        a8
        lda     zoom
        sta     f:$00211B
        lda     zoom+1
        sta     f:$00211B
        lda     t2
        sta     f:$00211C
        a16
        lda     f:$002135       ; the upper 16 of 24 bits
        ldx     t2
        cpx     #128
        bcc     :+
        clc                     ; it took it for 256 less
        adc     zoom
:       asl     a
        asl     a
        sta     t2
        lda     f:$002134
        and     #$C0
        asl     a
        asl     a
        xba
        ora     t2
        plx
        rts

slopes: asl     a               ; dai and dbi over h_, in 65536ths. A: h_
        tax
        lda     f:inverse,x
        sta     inv
        a8
        sta     f:$00211B
        xba
        sta     f:$00211B
        a16
        lda     dai
        jsr     @one
        lda     t2
        sta     daf
        lda     t
        sta     dai
        lda     dbi
        jsr     @one
        lda     t2
        sta     dbf
        lda     t
        sta     dbi
        rts
@one:   stz     t2              ; A * inv * 2 to t and t2
        stz     t
@big:   cmp     #128
        bcc     @last
        cmp     #$FF80
        bcs     @last
        cmp     #0
        bmi     @neg
        sbc     #127
        pha
        lda     #127
        bra     @part
@neg:   clc
        adc     #127
        pha
        lda     #$FF81
@part:  jsr     @last_
        pla
        bra     @big
@last:  jsr     @last_
        asl     t2
        rol     t
        rts
@last_: a8
        sta     f:$00211C
        a16
        lda     f:$002134
        clc
        adc     t2
        sta     t2
        lda     f:$002136
        and     #$FF
        bit     #$80
        beq     :+
        ora     #$FF00
:       adc     t
        sta     t
        rts

.macro  mixed at_, colour_, keep_ ; the word's colour, but what is there where keep says
        lda     a:at_,y
        eor     colour_
        and     keep_
        eor     colour_
        sta     a:at_,y
.endmacro

ends:                           ; A: x2, asl'd. Y: the left end's address, wd: tiles * 2 to the right end's, wr its address
        tax
        lda     f:keep_right,x
        sta     mr
        lda     f:word_of,x
        sta     wd
        lda     f:tile_of,x
        clc
        adc     row
        sta     wr
        lda     x1
        asl     a
        tax
        lda     f:keep_left,x
        sta     ml
        lda     f:tile_of,x
        clc
        adc     row
        tay
        lda     wd
        sec
        sbc     f:word_of,x
        sta     wd
        rts

span_any:                       ; the line from x1 to A in row, any colour
        asl     a
        jsr     ends
        lda     kind
        cmp     #16
        beq     light
        bcs     through
        ldx     wd
        beq     @same
        mixed   0, c, ml
        mixed   16, c23, ml
@l:     tya
        clc
        adc     #32
        tay
        dex
        dex
        beq     @end
        lda     c
        sta     a:0,y
        lda     c23
        sta     a:16,y
        bra     @l
@same:  lda     ml
        ora     mr
        sta     mr
@end:   mixed   0, c, mr
        mixed   16, c23, mr
        rts

light:  ldx     wd              ; colour 16 sets bit 3
@l:     lda     ml
        cpx     #0
        bne     :+
        ora     mr
:       eor     #$FFFF
        and     #$FF00
        ora     a:16,y
        sta     a:16,y
        stz     ml
        tya
        clc
        adc     #32
        tay
        dex
        dex
        bpl     @l
        rts

through:                        ; 17 and more show the background, page 0, through
        tya
        sec
        sbc     dst
        tax
        lda     wd
        bne     @wide
        lda     ml
        ora     mr
        sta     mr
        bra     @end
@wide:  lda     f:BANK_A*$10000,x
        eor     a:0,y
        and     ml
        eor     f:BANK_A*$10000,x
        sta     a:0,y
        lda     f:BANK_A*$10000+16,x
        eor     a:16,y
        and     ml
        eor     f:BANK_A*$10000+16,x
        sta     a:16,y
        bra     @on
@l:     lda     f:BANK_A*$10000,x
        sta     a:0,y
        lda     f:BANK_A*$10000+16,x
        sta     a:16,y
@on:    txa
        clc
        adc     #32
        tax
        tya
        clc
        adc     #32
        tay
        dec     wd
        dec     wd
        bne     @l
@end:   lda     f:BANK_A*$10000,x
        eor     a:0,y
        and     mr
        eor     f:BANK_A*$10000,x
        sta     a:0,y
        lda     f:BANK_A*$10000+16,x
        eor     a:16,y
        and     mr
        eor     f:BANK_A*$10000+16,x
        sta     a:16,y
        rts

inside: lda     bi              ; one colour, and nothing beyond the picture's sides: this is where the time goes
        cmp     ai
        bpl     :+
        jmp     in_no
:       asl     a
        tax
        lda     f:keep_right,x
        sta     mr
        lda     f:tile_of,x
        clc
        adc     row
        sta     wr
        lda     f:word_of,x
        sta     wd
        lda     ai
        asl     a
        tax
        lda     f:keep_left,x
        sta     ml
        lda     f:tile_of,x
        clc
        adc     row
        tay
        lda     wd
        sec
        sbc     f:word_of,x
        beq     in_same
        sta     wd
        lda     ml
        beq     in_whole
        mixed   0, c, ml
        mixed   16, c23, ml
        ldx     wd
        lda     c
        jmp     (chain01,x)
in_whole:
        lda     c23
        sta     a:16,y
        ldx     wd
        lda     c
        sta     a:0,y
        jmp     (chain01,x)
in_same:
        lda     ml
        ora     mr
        sta     mr
        jmp     in_end
        .repeat W/8-2, i
        .ident(.sprintf("fa%d", W/8-2-i)):
        sta     a:32*(W/8-2-i),y
        .endrepeat
fa0:    lda     c23
        jmp     (chain23,x)
        .repeat W/8-2, i
        .ident(.sprintf("fb%d", W/8-2-i)):
        sta     a:16+32*(W/8-2-i),y
        .endrepeat
fb0:    ldy     wr
in_end: lda     mr
        beq     in_whole2
        mixed   0, c, mr
        mixed   16, c23, mr
in_no:  dec     h_
        beq     in_done
        ldx     ry
        inx
        inx
        stx     ry
        lda     f:row_of,x
        clc
        adc     dst
        sta     row
        lda     af
        clc
        adc     daf
        sta     af
        lda     ai
        adc     dai
        sta     ai
        lda     bf
        clc
        adc     dbf
        sta     bf
        lda     bi
        adc     dbi
        sta     bi
        jmp     inside
in_whole2:
        lda     c
        sta     a:0,y
        lda     c23
        sta     a:16,y
        bra     in_no
in_done:
        jmp     edge_done
chain01: .addr  0
        .repeat W/8-1, i
        .addr   .ident(.sprintf("fa%d", i))
        .endrepeat
chain23: .addr  0
        .repeat W/8-1, i
        .addr   .ident(.sprintf("fb%d", i))
        .endrepeat
