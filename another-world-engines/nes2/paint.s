; Making tiles. All that is here runs with LIST_RAM at $6000, unless it says so.
.segment "PAINT"

; --- what is on the tile -------------------------------------------------------------------------------------------------
; The shapes of column col that touch the lines from top to bottom, as a list of fills and masks, and the colours in it.
; From the front to the back, up to what fills the whole tile: what lies behind that is not looked at.
gather:
        lda #0
        sta nops
        sta cover
        sta lit
        sta bare
        sta set_lo
        sta set_hi
        sta big_lo
        sta big_hi
        ldx col
        ldy chead,x
        jmp @enter
@next:  ldx ent
        ldy En,x
@enter: cpy #255
        bne :+
        rts
:       sty ent
        lda Ez,y
        cmp top
        beq @next
        bcc @next
        sta yend
        lda Ey,y
        cmp bottom
        bcs @next
        sta y_
        lda Eb,y
        data_bank
        lda El,y
        sta p
        lda Eh,y
        sta p+1
@run:   ldy #0
        lda (p),y
        sta hdr
        lsr
        lsr
        lsr
        lsr
        sta len1
        sec
        adc y_
        sta ye
        cmp top
        beq @past
        bcs @here
@past:  jmp @advance
@here:  lda hdr
        and #7
        bne :+
        jmp @done               ; nothing in these lines
:
        ; lines a_ to b_ of the tile, and off_ lines of the run come before it
        lda y_
        sec
        sbc top
        bcs :+
        eor #255
        adc #1
        sta off_
        lda #0
        sta a_
        beq @a
:       sta a_
        lda #0
        sta off_
@a:     lda ye
        sec
        sbc top
        cmp #8
        bcc :+
        lda #8
:       sta b_
        ldy #0
        lda hdr
        and #4
        beq @masks
        iny
@masks: lda hdr
        and #3
        bne :+
        jmp @fill
:       sta nm
        ; where the first mask is: after the colours
        sty t0
        sec
        adc t0
        adc p
        sta m
        lda p+1
        adc #0
        sta m+1
        lda hdr
        and #8
        bne @alike
        lda off_                ; so that a line of the tile is the index
        sec
        sbc a_
        clc
        bpl :+
        dec m+1
:       adc m
        sta m
        bcc :+
        inc m+1
:
@mask:  iny
        ldx nops
        lda #1
        sta Gk,x
        jsr @one
        lda m
        sec
        adc len1
        sta m
        bcc :+
        inc m+1
:       dec nm
        bne @mask
        jmp @fill
@alike: iny
        ldx nops
        lda #2
        sta Gk,x
        jsr @one
        inc m
        bne :+
        inc m+1
:       dec nm
        bne @alike
@fill:  lda hdr
        and #4
        beq @filled
        ldx nops
        lda #0
        sta Gk,x
        lda a_
        sta Ga,x
        lda b_
        sta Ge,x
        ldy #1
        lda (p),y
        sta Gc,x
        cpx #126
        beq :+
        inc nops
:       tax
        lda set_lo
        ora bit_lo,x
        sta set_lo
        lda set_hi
        ora bit_hi,x
        sta set_hi
        lda big_lo
        ora much_lo,x
        sta big_lo
        lda big_hi
        ora much_hi,x
        sta big_hi
        lda b_
        sec
        sbc a_
        cmp #8
        bne @filled
        sta cover               ; nothing behind it is seen
        rts
@filled:
        jmp @done
@one:   lda a_
        sta Ga,x
        lda b_
        sta Ge,x
        lda m
        sta Gl,x
        lda m+1
        sta Gh,x
        lda dbank
        sta Gb,x
        lda (p),y
        sta Gc,x
        cpx #126
        beq :+
        inc nops
:       tax
        and #16
        bne @light
        lda set_lo
        ora bit_lo,x
        sta set_lo
        lda set_hi
        ora bit_hi,x
        sta set_hi
        lda big_lo
        ora much_lo,x
        sta big_lo
        lda big_hi
        ora much_hi,x
        sta big_hi
        rts
@light: cpx #16
        bne @through
        sta lit
        rts
@through:
        jsr with_page0          ; its colours
        lda hdr                 ; all of the tile? Then page 0 is all there is behind what is before it
        and #8
        beq @some
        lda a_
        bne @some
        lda b_
        cmp #8
        bne @some
        sty t1
        ldy #0
        lda (m),y
        ldy t1
        cmp #255
        bne @some
        lda lutq
        bmi @some
        dec nops
        inc bare
        pla
        pla
@some:  rts
@done:  lda ye
        cmp bottom
        bcc @advance
        bne @keep
@advance:
        lda hdr
        and #15
        tax
        lda head_size,x
        sta t0
        lda hdr
        and #3
        beq @add
        cpx #8
        bcs @few
        asl
        asl
        asl
        asl
        ora len1
        tax
        lda times,x
        bne @more
@few:   and #3
@more:  clc
        adc t0
        sta t0
@add:   lda p
        clc
        adc t0
        sta p
        bcc :+
        inc p+1
:       lda ye
        sta y_
        cmp yend
        bcs @keep
        cmp bottom
        bcs @keep
        jmp @run
@keep:  ldx ent
        lda y_
        sta Ey,x
        lda p
        sta El,x
        lda p+1
        sta Eh,x
        jmp @next

; the colours of page 0 behind this tile are among those that are seen
with_page0:
        tya
        pha
        lda abank
        pha
        lda #PAGE0
        sta $5115
        ldy tile
        lda SL,y
        ora set_lo
        sta set_lo
        lda SH,y
        ora set_hi
        sta set_hi
        lda BL,y
        ora big_lo
        sta big_lo
        lda BH,y
        ora big_hi
        sta big_hi
        pla
        sta $5115
        pla
        tay
        rts

; --- drawing it -------------------------------------------------------------------------------------------------------------
draw_tile:
        ldx nops
        bne :+
        rts
:
        dex
        stx o_
        lda #0
        sta stop_
        sta have_0
draw_op:
        lda Gc,x
        and #31
        cmp #16
        bcc :+
        jmp special
:       ora lutq
        tay
        lda V0,y
        sta v0
        lda V1,y
        sta v1
        lda Ge,x
        sta b_
        ldy Gk,x
        jeq @fill
        dey
        jne @alike
        lda Gb,x
        data_bank
        lda Gl,x
        sta m
        lda Gh,x
        sta m+1
        ldy Ga,x
        bit v0
        bpl @zero
        bit v1
        bpl @one_zero
@l3:    lda (m),y               ; both are set
        tax
        ora P0,y
        sta P0,y
        txa
        ora P1,y
        sta P1,y
        iny
        cpy b_
        bne @l3
        jmp draw_next
@one_zero:
@l1:    lda (m),y
        tax
        ora P0,y
        sta P0,y
        txa
        eor #255
        and P1,y
        sta P1,y
        iny
        cpy b_
        bne @l1
        jmp draw_next
@zero:  bit v1
        bpl @l0
@l2:    lda (m),y
        tax
        ora P1,y
        sta P1,y
        txa
        eor #255
        and P0,y
        sta P0,y
        iny
        cpy b_
        bne @l2
        jmp draw_next
@l0:    lda (m),y
        eor #255
        tax
        and P0,y
        sta P0,y
        txa
        and P1,y
        sta P1,y
        iny
        cpy b_
        bne @l0
        jmp draw_next
@fill:  lda Ga,x
        tax
        bne @some
        lda b_
        cmp #8
        bne @some
        lda v0
        .repeat 8, i
        sta P0+i
        .endrepeat
        lda v1
        .repeat 8, i
        sta P1+i
        .endrepeat
        jmp draw_next
@some:  lda v0
        sta P0,x
        lda v1
        sta P1,x
        inx
        cpx b_
        bne @some
        jmp draw_next
@alike: lda Gb,x
        data_bank
        lda Gl,x
        sta m
        lda Gh,x
        sta m+1
        lda Ga,x
        tax
        ldy #0
        lda (m),y
        sta t0
        and v0                  ; what is set
        sta t1
        lda t0
        and v1
        sta t2
        lda t0                  ; what stays
        eor #255
        sta t0
@l4:    lda P0,x
        and t0
        ora t1
        sta P0,x
        lda P1,x
        and t0
        ora t2
        sta P1,x
        inx
        cpx b_
        bne @l4
draw_next:
        ldx o_
        cpx stop_
        beq :+
        dex
        stx o_
        jmp draw_op
:       rts

; light (16) and what shows page 0 (17); x: which
special:
        beq :+
        jmp through
:       jsr mask_of
        lda lutq
        lsr
        lsr
        tay                     ; the set * 4
@line:  lda W,x
        beq @skip
        lda P0,x
        and P1,x
        sta t1
        and LM0+3,y
        eor LM0,y
        sta v0
        lda P0,x
        and LM0+1,y
        eor v0
        sta v0
        lda P1,x
        and LM0+2,y
        eor v0
        eor P0,x
        and W,x
        eor P0,x
        pha
        lda t1
        and LM1+3,y
        eor LM1,y
        sta v0
        lda P0,x
        and LM1+1,y
        eor v0
        sta v0
        lda P1,x
        and LM1+2,y
        eor v0
        eor P1,x
        and W,x
        eor P1,x
        sta P1,x
        pla
        sta P0,x
@skip:  inx
        cpx b_
        bne @line
        jmp draw_next

; the masks of this piece, by line, in W; x: its first line
mask_of:
        ldx o_
        lda Ge,x
        sta b_
        lda Gb,x
        data_bank
        lda Gl,x
        sta m
        lda Gh,x
        sta m+1
        ldy Ga,x
        lda Gk,x
        cmp #1
        bne @alike
:       lda (m),y
        sta W,y
        iny
        cpy b_
        bne :-
        ldy Ga,x
        tya
        tax
        rts
@alike: tya
        pha
        tax
        ldy #0
        lda (m),y
:       sta W,x
        inx
        cpx b_
        bne :-
        pla
        tax
        rts

; Page 0 is drawn into W+24 (first plane) and W+32, and shows where the mask is.
through:
        lda lutq
        cmp #64
        bne :+
        jmp draw_next           ; on a page: nothing
:       lda have_0              ; it is drawn once for a tile: W+8 (first plane) and W+16
        bne @have
        inc have_0
        ldx #7
:       lda P0,x
        sta W+24,x
        lda P1,x
        sta W+32,x
        dex
        bpl :-
        lda abank
        pha
        lda #PAGE0
        jsr page_at_a
        ldy tile
        jsr put_back
        pla
        jsr page_at_a
        ldx #7
:       lda P0,x
        sta W+8,x
        lda P1,x
        sta W+16,x
        lda W+24,x
        sta P0,x
        lda W+32,x
        sta P1,x
        dex
        bpl :-
@have:  jsr mask_of
@line:  lda P0,x                ; either, where they differ and the mask is
        eor W+8,x
        and W,x
        eor P0,x
        sta P0,x
        lda P1,x
        eor W+16,x
        and W,x
        eor P1,x
        sta P1,x
        inx
        cpx b_
        bne @line
        jmp draw_next

page_at_a:
        sta abank
        sta $5115
        rts

; --- what a page has there --------------------------------------------------------------------------------------------------
; tile y of the page at $A000, in the set of colours lutq
.macro back plane, V
        .local lp, code
        lda C0,y
        ora lutq
        tax
        lda V,x
        sta t0
        lda C1,y
        ora lutq
        tax
        lda V,x
        eor t0
        and #1
        sta t1
        lda C2,y
        ora lutq
        tax
        lda V,x
        eor t0
        and #2
        ora t1
        sta t1
        lda C3,y
        ora lutq
        tax
        lda V,x
        eor t0
        and #4
        ora t1
        tax
        lda plane+0,x
        sta m
        lda plane+8,x
        sta m+1
        lda t0
        jmp (m)
.endmacro

.macro back_code dst, code, done
        .repeat 8, i
        .if code > 0 && i > 0
        lda t0
        .endif
        .if code & 1
        eor M1+256*i,y
        .endif
        .if code & 2
        eor M2+256*i,y
        .endif
        .if code & 4
        eor M3+256*i,y
        .endif
        sta dst+i
        .endrepeat
        jmp done
.endmacro

put_back:
        back table0, V0
b00:    back_code P0, 0, second
b01:    back_code P0, 1, second
b02:    back_code P0, 2, second
b03:    back_code P0, 3, second
b04:    back_code P0, 4, second
b05:    back_code P0, 5, second
b06:    back_code P0, 6, second
b07:    back_code P0, 7, second
second: back table1, V1
b10:    back_code P1, 0, over
b11:    back_code P1, 1, over
b12:    back_code P1, 2, over
b13:    back_code P1, 3, over
b14:    back_code P1, 4, over
b15:    back_code P1, 5, over
b16:    back_code P1, 6, over
b17:    back_code P1, 7, over
over:   rts
table0: .lobytes b00, b01, b02, b03, b04, b05, b06, b07
        .hibytes b00, b01, b02, b03, b04, b05, b06, b07
table1: .lobytes b10, b11, b12, b13, b14, b15, b16, b17
        .hibytes b10, b11, b12, b13, b14, b15, b16, b17

pixels: .repeat 256, i
        .byte (i&1)+((i>>1)&1)+((i>>2)&1)+((i>>3)&1)+((i>>4)&1)+((i>>5)&1)+((i>>6)&1)+((i>>7)&1)
        .endrepeat
; by colour; from 32 on those that fill much
bit_lo: .byte 1,2,4,8,16,32,64,128,0,0,0,0,0,0,0,0
        .res 16, 0
        .byte 1,2,4,8,16,32,64,128,0,0,0,0,0,0,0,0
bit_hi: .byte 0,0,0,0,0,0,0,0,1,2,4,8,16,32,64,128
        .res 16, 0
        .byte 0,0,0,0,0,0,0,0,1,2,4,8,16,32,64,128
much_lo: .res 32, 0
        .byte 1,2,4,8,16,32,64,128,0,0,0,0,0,0,0,0
much_hi: .res 32, 0
        .byte 0,0,0,0,0,0,0,0,1,2,4,8,16,32,64,128
; of a run: its first byte and its colours
head_size: .byte 1,2,3,4,2,3,4,5,1,2,3,4,2,3,4,5
times:  .repeat 4, k
        .repeat 16, l
        .byte k*(l+1)
        .endrepeat
        .endrepeat
row12:  .repeat 20, i
        .byte i*12
        .endrepeat
top_of: .repeat 12, i
        .byte BIAS+8*i
        .endrepeat
