; Pages, lists, and what has to be made again.
SELF = 0
COLOUR = 1
COPY = 2
PART = 3
PARTS = 4

.segment "PAINT"

; --- making the tiles of the picture ----------------------------------------------------------------------------------------
; All tiles that are marked, from the list src, in the picture (src 0) or in the page at $A000 (src 1; also for a list that overflows).
make:   lda #0
        sta c_lo
        lda #COLS
        sta c_hi
@part:  jsr bucket
        bcc :+
        lda c_lo                ; too many at once: half the columns
        clc
        adc c_hi
        lsr
        sta c_hi
        jmp @part
:       use LIST_RAM
        lda c_lo
        sta col
@col:   ldx col
        lda col_dirty,x
        beq @next
        lda #0
        sta col_dirty,x
        sta row
        lda row12,x
        sta tile
@row:   ldx tile
        lda state,x
        lsr
        bcc @skip
        asl
        sta state,x
        ldy row
        lda top_of,y
        sta top
        clc
        adc #8
        sta bottom
        jsr gather
        lda lutq
        bmi @page
        jsr picture_tile
        jmp @skip
@page:  jsr page_tile
        lda #128
        sta lutq
@skip:  inc tile
        inc row
        lda row
        cmp #ROWS
        bne @row
@next:  inc col
        lda col
        cmp c_hi
        bne @col
        cmp #COLS
        beq @over
        sta c_lo
        lda #COLS
        sta c_hi
        jmp @part
@over:  use WORK_RAM
        rts

; The shapes of the list go to the marked columns they touch, c_lo to c_hi. Carry: there are too many.
bucket: ldx c_lo
        lda #255
:       sta chead,x
        inx
        cpx c_hi
        bne :-
        lda #0
        sta nent
        sta t2                  ; which shape
@shape: ldx t2
        lda src
        cmp #1
        beq @room
        cpx count
        beq @done
        jsr fetch_l
        jmp @go
@room:  cpx room_count
        beq @done
        jsr fetch_r
@go:    use LIST_RAM
        jsr shape_in
        use WORK_RAM
        bcs @full
        inc t2
        bne @shape
@done:  clc
@full:  rts

.macro fetch from_b, from_l, from_h, from_c, from_y, from_z
        lda from_b,x
        sta s_bank
        lda from_l,x
        sta s_lo
        lda from_h,x
        sta s_hi
        lda from_c,x
        sta s_col
        lda from_y,x
        sta s_ylo
        lda from_z,x
        sta s_yhi
        rts
.endmacro
fetch_l: fetch Lb, Ll, Lh, Lc, Ly, Lz
fetch_o: fetch Ob, Ol, Oh, Oc, Oy, Oz
fetch_r: fetch Rb, Rl, Rh, Rc, Ry, Rz

; one column of its record: (s_lo),y is at which one it is. Gives a: v0 (2), end: q (2); carry: not on the screen
.macro lines_of skip
        lda (s_lo),y            ; its first line
        iny
        clc
        ora #0
        bpl :+
        adc s_ylo
        sta v0
        lda s_yhi
        adc #255
        jmp :++
:       adc s_ylo
        sta v0
        lda s_yhi
        adc #0
:       sta v1
        lda (s_lo),y
        iny
        clc
        adc v0
        sta q
        lda v1
        adc #0
        sta q+1
        jmi skip                ; ends above
        ora q
        jeq skip
        lda q+1
        bne :+
        lda q
        cmp #96
        bcc :++
:       lda #96
        sta q
:       lda v1
        bmi :+
        bne skip
        lda v0
        cmp #96
        bcs skip
:
.endmacro

shape_in:
        lda s_bank
        data_bank
        ldy #0
        lda (s_lo),y
        jeq @none
        sta r_n
        iny
@column:
        lda (s_lo),y
        iny
        clc
        adc s_col
        cmp c_hi
        jcs @skip3
        cmp c_lo
        jcc @skip3
        sta t0
        tax
        lda col_dirty,x
        jeq @skip3
        lines_of @skip1
        lda (s_lo),y
        iny
        sta m                   ; bank
        lda (s_lo),y
        iny
        sta p
        lda (s_lo),y
        iny
        sta p+1
        lda v1
        beq :+
        lda v0
        bmi :+
        jsr far_above
:       ldx nent
        cpx #254
        bcs @full
        inc nent
        lda m
        sta Eb,x
        lda p
        sta El,x
        lda p+1
        sta Eh,x
        lda v0
        clc
        adc #BIAS
        sta Ey,x
        lda q
        clc
        adc #BIAS
        sta Ez,x
        txa                     ; before all there are: the list goes from the front to the back
        ldx t0
        pha
        lda chead,x
        sta t1
        pla
        sta chead,x
        tax
        lda t1
        sta En,x
@count: dec r_n
        jne @column
@none:  clc
        rts
@skip3: iny
        iny
@skip1: iny
        iny
        iny
        dec r_n
        jne @column
        clc
        rts
@full:  sec
        rts

; Its lines begin more than 128 above the picture: its data is followed until they do not.
far_above:
        tya
        pha
        lda m
        data_bank
@run:   ldy #0
        lda (p),y
        sta hdr
        lsr
        lsr
        lsr
        lsr
        sta len1
        sec
        adc v0
        sta v0
        bcc :+
        inc v1
:       lda hdr
        and #15
        tax
        lda hdr
        and #3
        beq @add
        cpx #8
        bcs @add
        asl
        asl
        asl
        asl
        ora len1
        tay
        lda times,y
@add:   clc
        adc head_size,x
        adc p
        sta p
        bcc :+
        inc p+1
:       lda v1
        cmp #255
        bne @run
        lda v0
        bpl @run
        lda s_bank
        data_bank
        pla
        tay
        rts

; The tiles its shape s_ lies on are marked.
mark:   lda s_bank
        data_bank
        ldy #0
        lda (s_lo),y
        jeq @none
        sta r_n
        iny
@column:
        lda (s_lo),y
        iny
        clc
        adc s_col
        cmp #COLS
        jcs @skip2
        sta t0
        lines_of @skip
        lda v1
        beq :+
        lda #0
        sta v0
:       lda v0
        lsr
        lsr
        lsr
        sta t1                  ; first row
        lda q
        sec
        sbc #1
        lsr
        lsr
        lsr
        sec
        sbc t1
        sta t2                  ; rows - 1
        ldx t0
        lda #1
        sta col_dirty,x
        lda row12,x
        clc
        adc t1
        tax
:       lda state,x
        ora #1
        sta state,x
        inx
        dec t2
        bpl :-
@skip:  iny
        iny
        iny
        dec r_n
        jne @column
@none:  rts
@skip2: iny
        iny
        jmp @skip

mark_all:
        ldx #COLS-1
        lda #1
:       sta col_dirty,x
        dex
        bpl :-
        ldx #TILES
:       lda state-1,x
        ora #1
        sta state-1,x
        dex
        bne :-
        rts

; --- one tile of the picture ----------------------------------------------------------------------------------------------------
picture_tile:
        lda cover
        ora bare
        bne @choose
        lda base
        cmp #COPY
        bcs @page
        ldx base+1
        lda set_lo
        ora bit_lo,x
        sta set_lo
        lda set_hi
        ora bit_hi,x
        sta set_hi
        lda big_lo
        ora bit_lo,x
        sta big_lo
        lda big_hi
        ora bit_hi,x
        sta big_hi
        jmp @choose
@page:  bne @moved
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
        jmp @choose
@moved: jsr moved_colours
@choose:
        lda lit
        beq :+
        lda set_lo
        ora set_hi
        sta set_hi
        lda big_lo
        ora big_hi
        sta big_hi
:       lda set_lo
        cmp last_lo
        bne @choice
        lda set_hi
        cmp last_hi
        bne @choice
        lda big_lo
        cmp last_big
        bne @choice
        lda big_hi
        cmp last_big+1
        jeq @chosen
@choice:
        lda set_lo
        sta last_lo
        lda set_hi
        sta last_hi
        lda big_lo
        sta last_big
        lda big_hi
        sta last_big+1
        lda #0
        sta last_q
        ldx set_lo
        ldy set_hi
        lda W0,x
        clc
        adc X0,y
        ror
        lsr
        ldx big_lo
        ldy big_hi
        clc
        adc W0,x
        clc
        adc X0,y
        sta t0
        ldx set_lo
        ldy set_hi
        lda W1,x
        clc
        adc X1,y
        ror
        lsr
        ldx big_lo
        ldy big_hi
        clc
        adc W1,x
        clc
        adc X1,y
        cmp t0
        bcs :+
        sta t0
        lda #16
        sta last_q
:
        ldx set_lo
        ldy set_hi
        lda W2,x
        clc
        adc X2,y
        ror
        lsr
        ldx big_lo
        ldy big_hi
        clc
        adc W2,x
        clc
        adc X2,y
        cmp t0
        bcs :+
        sta t0
        lda #32
        sta last_q
:
        ldx set_lo
        ldy set_hi
        lda W3,x
        clc
        adc X3,y
        ror
        lsr
        ldx big_lo
        ldy big_hi
        clc
        adc W3,x
        clc
        adc X3,y
        cmp t0
        bcs :+
        sta t0
        lda #48
        sta last_q
:
@chosen:
        lda last_q
        sta lutq
        lda cover
        bne @draw
        lda bare
        beq @based
        lda abank
        pha
        lda #PAGE0
        jsr page_at_a
        ldy tile
        jsr put_back
        pla
        jsr page_at_a
        jmp @draw
@based: lda base
        cmp #COPY
        beq @back
        bcs @part
        lda base+1
        ora lutq
        tay
        ldx V0,y
        .repeat 8, i
        stx P0+i
        .endrepeat
        ldx V1,y
        .repeat 8, i
        stx P1+i
        .endrepeat
        jmp @draw
@part:  jsr moved_back
        jmp @draw
@back:  ldy tile
        jsr put_back
@draw:  jsr draw_tile
; It goes to the screen.
        use WORK_RAM
        ldx qhead
        inx
        cpx #128
        bne :+
        ldx #0
:       stx t0
:       cpx qtail               ; until there is room
        beq :-
        ldx qhead
        .repeat 8, i
        lda P0+i
        sta QT+128*i,x
        lda P1+i
        sta QT+128*(i+8),x
        .endrepeat
        ldy tile
        lda state,y
        eor #128
        sta state,y
        asl                     ; which of the two: carry
        lda #0
        rol
        sta t1
        asl
        asl
        asl
        asl
        sta t2
        tya
        lsr
        lsr
        lsr
        lsr
        ora t2
        sta QHI,x
        tya
        asl
        asl
        asl
        asl
        sta QLO,x
        lda t0
        sta qhead
        lda lutq
        asl
        asl
        ora t1
        sta t1
        ldx row
        lda place,x
        clc
        adc col
        cpx #7
        tay
        lda t1
        bcs @lower
        ldx f1head
        inx
:       cpx f1tail
        beq :-
        dex
        sta F1A,x
        tya
        sta F1,x
        inc f1head
        jmp @sent
@lower: ldx f2head
        inx
:       cpx f2tail
        beq :-
        dex
        sta F2A,x
        tya
        sta F2,x
        inc f2head
@sent:  use LIST_RAM
        rts
place:  .repeat 12, i
        .byte <((i+9)*32+6)
        .endrepeat

; --- a page that is moved up or down, and another behind it --------------------------------------------------------------------------
; for line x (0 to 95) of the picture: the bank in t0, the line of that page in a
moved_line:
        ldy #0
        sty t1
@try:   ldy t1
        txa
        clc
        adc #2
        sec
        sbc base+2,y
        sta t2
        lda #0
        sbc base+3,y
        bne @not
        lda t2
        cmp #100
        bcc @found
@not:   lda base
        cmp #PARTS
        bne @edge
        lda t1
        bne @edge
        lda #3
        sta t1
        bne @try
@edge:  lda base+3,y            ; nothing there: the nearest
        asl
        lda #0
        bcs :+
        beq :++
:       lda #99
:       sta t2
@found: lda base+1,y
        sta t0
        lda t2
        sec
        sbc #2
        bcs :+
        lda #0
:       cmp #96
        bcc :+
        lda #95
:       rts

; line x of the picture in the page base+1,y. Carry clear: a is its line there
line_there:
        txa
        sec
        sbc base+2,y
        sta t2
        lda #0
        sbc base+3,y
        bne :+
        lda t2
        cmp #96
        rts
:       sec
        rts

moved_colours:
        lda #0
        sta moved
        lda top
        sec
        sbc #BIAS
        sta v0
        tax
        ldy #0
        jsr line_there
        bcc @there
        lda base
        cmp #PARTS
        bne @slow
        ldy #3
        jsr line_there
        bcs @slow
@there: cmp #89                 ; its last line too?
        bcs @slow
        pha
        and #7
        sta moved_by
        inc moved
        lda base+1,y
        jsr page_at_a
        pla
        lsr
        lsr
        lsr
        ldx col
        clc
        adc row12,x
        sta moved_at
        tay
        jsr @add
        lda moved_by
        beq :+
        iny
        jmp @add
:       rts
@slow:  lda v0
        clc
        adc #7
        jsr @of
        lda v0
        jsr @of
        lda base+1
        jmp page_at_a
@of:    tax
        jsr moved_line
        lsr
        lsr
        lsr
        ldx col
        clc
        adc row12,x
        tay
        lda t0
        jsr page_at_a
@add:   lda SL,y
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
        rts

moved_back:
        lda moved
        beq @slow
        ldy moved_at
        jsr put_back
        ldx moved_by
        beq @fits
        ldy #0
:       lda P0,x                ; its lower lines go up
        sta W+40,y
        lda P1,x
        sta W+48,y
        iny
        inx
        cpx #8
        bne :-
        ldy moved_at
        iny
        jsr put_back
        ldx #7                  ; and the next one's upper lines are below them
        ldy moved_by
        dey
:       lda P0,y
        sta P0,x
        lda P1,y
        sta P1,x
        dex
        dey
        bpl :-
:       lda W+40,x
        sta P0,x
        lda W+48,x
        sta P1,x
        dex
        bpl :-
@fits:  rts
@slow:
        lda #255
        sta v1                  ; the tile that is in P0 and P1 now
        lda top
        sec
        sbc #BIAS
        sta v0
        lda #0
        sta a_
@line:  lda v0
        clc
        adc a_
        tax
        jsr moved_line
        pha
        lsr
        lsr
        lsr
        ldx col
        clc
        adc row12,x
        cmp v1
        bne @new
        ldx t0
        cpx abank
        beq @have
@new:   sta v1
        tay
        lda t0
        jsr page_at_a
        jsr put_back
@have:  pla
        and #7
        tax
        ldy a_
        lda P0,x
        sta W+40,y
        lda P1,x
        sta W+48,y
        inc a_
        cpy #7
        bne @line
        ldx #7
:       lda W+40,x
        sta P0,x
        lda W+48,x
        sta P1,x
        dex
        bpl :-
        rts

; --- one tile of a page -------------------------------------------------------------------------------------------------------------
page_tile:
        ldx tile
        lda abank               ; for the picture, if that has this page: changed here
        asl
        ora state,x
        sta state,x
        lda cover
        beq @mixed
        lda nops
        cmp #1
        bne @mixed
        ldy tile                ; one colour
        lda Gc
        and #15
        sta C0,y
        sta C1,y
        sta C2,y
        sta C3,y
        tax
        lda bit_lo,x
        sta SL,y
        sta BL,y
        lda bit_hi,x
        sta SH,y
        sta BH,y
        rts
@mixed: lda #64
        sta lutq
        lda #255
        .repeat 16, i
        sta kof+i
        .endrepeat
        lda #0
        sta kn
        lda cover
        bne @new
        ldy tile
        lda C0,y
        jsr colour_in
        ldy tile
        lda C1,y
        jsr colour_in
        ldy tile
        lda C2,y
        jsr colour_in
        ldy tile
        lda C3,y
        jsr colour_in
        ldy tile
        jsr put_back
@new:   ldy nops
@ops:   dey
        bmi @all
        sty o_
        lda Gc,y
        and #31
        cmp #16
        bcc @plain
        bne @op                 ; light: of all there are so far
        ldx #0
@light: stx a_
        lda kcol,x
        cpx kn
        bcc :+
        lda kcol
:       ora #8
        jsr colour_in
        ldx a_
        lda V0,y
        sta LM0+16,x
        lda V1,y
        sta LM1+16,x
        inx
        cpx #4
        bne @light
        ldx #16
        jsr by_exclusive_or
        jmp @op
@plain: jsr colour_in
@op:    ldx o_                  ; one at a time: a colour that is gone makes room for the next
        stx stop_
        jsr draw_op
        ldy o_
        jmp @ops
@all:   ldy tile
        ldx kn
        lda kcol
:       cpx #4
        beq :+
        sta kcol,x
        inx
        bne :-
:       lda kcol
        sta C0,y
        lda kcol+1
        sta C1,y
        lda kcol+2
        sta C2,y
        lda kcol+3
        sta C3,y
        .repeat 8, i
        lda P0+i
        and P1+i
        sta M3+256*i,y
        eor P0+i
        sta M1+256*i,y
        lda P0+i
        eor #255
        and P1+i
        sta M2+256*i,y
        .endrepeat
        ; which of them there are, and which fill much of it
        lda #0
        sta BL,y
        sta BH,y
        sta SL,y
        sta SH,y
        lda #64
        sta t0
        lda kn
        cmp #2
        jcc @first
        lda #0
        .repeat 8, i
        ldx M1+$800*0+256*i,y
        clc
        adc pixels,x
        .endrepeat
        ldx kcol+1+0
        jsr @much
        lda kn
        cmp #3
        jcc @first
        lda #0
        .repeat 8, i
        ldx M1+$800*1+256*i,y
        clc
        adc pixels,x
        .endrepeat
        ldx kcol+1+1
        jsr @much
        lda kn
        cmp #4
        jcc @first
        lda #0
        .repeat 8, i
        ldx M1+$800*2+256*i,y
        clc
        adc pixels,x
        .endrepeat
        ldx kcol+1+2
        jsr @much
@first:
        lda t0
        ldx kcol
@much:  sta t1
        lda t0
        sec
        sbc t1
        sta t0
        lda t1
        beq :+
        lda SL,y
        ora bit_lo,x
        sta SL,y
        lda SH,y
        ora bit_hi,x
        sta SH,y
        lda t1
        cmp #7
        bcc :+
        lda BL,y
        ora bit_lo,x
        sta BL,y
        lda BH,y
        ora bit_hi,x
        sta BH,y
:       rts

; what 0, 1, 2 and 3 become (LM0 and LM1 from x on): as what 0 becomes, and what the first plane, the second and both change of that
by_exclusive_or:
        jsr :+
        inx                     ; (LM1 is behind LM0)
        rts
:       .repeat 2, k
        lda LM0+20*k,x
        eor LM0+20*k+1,x
        eor LM0+20*k+2,x
        eor LM0+20*k+3,x
        sta LM0+20*k+3,x
        lda LM0+20*k,x
        eor LM0+20*k+1,x
        sta LM0+20*k+1,x
        lda LM0+20*k,x
        eor LM0+20*k+2,x
        sta LM0+20*k+2,x
        .endrepeat
        rts
.assert LM1 = LM0+20, error, "light"

; Colour a becomes one of the tile's four; y: where it is in V0 and V1
colour_in:
        tax
        ora #64
        tay
        lda kof,x
        bpl @is
        lda kn
        cmp #4
        beq @full
        sta kof,x
        stx t0
        tax
        lda t0
        sta kcol,x
        inc kn
        txa
@set:   lsr
        ldx #0
        bcc :+
        dex
:       pha
        txa
        sta V0,y
        pla
        lsr
        lda #0
        bcc :+
        lda #255
:       sta V1,y
@is:    rts
@full:  stx t0
        lda #0                  ; is one of the four no longer to be seen?
        sta W+60
        sta W+61
        sta W+62
        sta W+63
        ldx #7
@seen:  lda P0,x
        ora P1,x
        eor #255
        ora W+60
        sta W+60
        lda P1,x
        eor #255
        and P0,x
        ora W+61
        sta W+61
        lda P0,x
        eor #255
        and P1,x
        ora W+62
        sta W+62
        lda P0,x
        and P1,x
        ora W+63
        sta W+63
        dex
        bpl @seen
        ldx #3
:       lda W+60,x
        beq @gone
        dex
        bpl :-
        bmi @like
@gone:  stx t1
        lda kcol,x
        tax
        lda #255
        sta kof,x
        ldx t1
        lda t0
        sta kcol,x
        tax
        lda t1
        sta kof,x
        jmp @set
@like:                          ; the one of the four that looks the same, in one of the sets
        lda #0
        sta t1
@set_:  lda t1
        ora t0
        tax
        lda V0,x
        sta v0
        lda V1,x
        sta v1
        ldx #3
@try:   lda kcol,x
        ora t1
        sty t2
        tay
        lda V0,y
        eor v0
        bne :+
        lda V1,y
        eor v1
:       php
        ldy t2
        plp
        beq @found
        dex
        bpl @try
        lda t1
        clc
        adc #16
        sta t1
        cmp #64
        bne @set_
        ldx #0
@found: txa
        ldx t0
        sta kof,x
        jmp @set

; What was written down for a page is drawn.
settle: lda room_count
        beq @none
        lda src
        pha
        ldx #0
:       stx a_
        jsr fetch_r
        jsr mark
        ldx a_
        inx
        cpx room_count
        bne :-
        lda #1
        sta src
        lda room_page
        jsr page_at_a
        lda #128
        sta lutq
        jsr make
        lda #0
        sta room_count
        sta lutq
        pla
        sta src
@none:  rts

; The list is full: it becomes a page, and that what is under the rest.
spill:  ldx #0
        cpx room_count
        beq :+
        jsr settle
:       lda base
        cmp #COPY
        bcs @page
        lda #SPILL
        jsr page_at_a
        lda base+1
        jsr one_colour
        inc version+SPILL
        jmp @under
@page:  lda base+1
        cmp #SPILL
        beq @under
        ldx #SPILL
        jsr whole_page
        inc version+SPILL
@under: lda #SPILL
        jsr page_at_a
        ldx #0
:       stx a_
        jsr fetch_l
        jsr mark
        ldx a_
        inx
        cpx count
        bne :-
        lda #0
        sta src
        lda #128
        sta lutq
        jsr make
        lda #0
        sta lutq
        sta count
        ldx #8
:       sta base,x
        dex
        bpl :-
        lda #COPY
        sta base
        lda #SPILL
        sta base+1
        rts

; the page at $A000 gets colour a
one_colour:
        tax
        ldy #TILES
:       sta C0-1,y
        sta C1-1,y
        sta C2-1,y
        sta C3-1,y
        dey
        bne :-
        lda bit_hi,x
        pha
        lda bit_lo,x
        ldy #TILES
:       sta SL-1,y
        sta BL-1,y
        dey
        bne :-
        pla
        ldy #TILES
:       sta SH-1,y
        sta BH-1,y
        dey
        bne :-
        rts

; from bank a to bank x
whole_page:
        jsr page_at_a
        stx rbank
        stx $5113
        ldy #0
        sty p
        sty q
        lda #$A0
        sta p+1
        lda #$60
        sta q+1
        ldx #$20
:       lda (p),y
        sta (q),y
        iny
        bne :-
        inc p+1
        inc q+1
        dex
        bne :-
        use WORK_RAM
        rts

; --- the picture as it is written down ---------------------------------------------------------------------------------------------------
finish: lda room_count
        beq @settled
        lda room_page
        cmp #PAGE0              ; shapes can show page 0 through themselves
        beq @do
        lda base
        cmp #COPY
        bcc @settled
@do:    jsr settle
@settled:
        lda #0
        sta base+7
        sta base+8
        lda base
        cmp #COPY
        bcc :+
        ldx base+1
        lda version,x
        sta base+7
        lda base
        cmp #PARTS
        bne :+
        ldx base+4
        lda version,x
        sta base+8
:       lda #0
        sta whole
        sta first_new
        sta src
        lda new_colours
        beq :+
        lda lut_next
        cmp lut_now
        beq :+
        jsr set_lut
        inc whole
:       ldx #8
:       lda base,x
        cmp held_base,x
        beq :+
        sta held_base,x
        inc whole
:       dex
        bpl :--
        lda whole
        bne @all
        lda base
        cmp #COPY
        bcc @compare
        bne @moves
        lda base+1              ; tiles of the page that changed
        asl
        sta t0
        eor #255
        sta t1
        ldx #COLS-1
@column:
        lda row12,x
        clc
        adc #ROWS-1
        tay
        lda #ROWS
        sta t2
@tile:  lda state,y
        and t0
        beq :+
        lda state,y
        and t1
        ora #1
        sta state,y
        lda #1
        sta col_dirty,x
:       dey
        dec t2
        bne @tile
        dex
        bpl @column
        jmp @compare
@moves: lda base+1
        ora base+4
        asl
        sta t0
        ldx #TILES
:       lda state-1,x
        and t0
        bne @all
        dex
        bne :-
        jmp @compare
@all:   jsr mark_all
        lda base                ; those pages are all seen now
        cmp #COPY
        bcc @make
        lda base+1
        ora base+4
        asl
        eor #255
        sta t0
        ldx #TILES
:       lda state-1,x
        and t0
        sta state-1,x
        dex
        bne :-
        jmp @make
@compare:
        jsr compare
@make:  lda #255
        sta last_lo             ; nothing chosen yet (no tile has all)
        sta last_hi
        lda base
        cmp #COPY
        bcc :+
        lda base+1
        jsr page_at_a
:       lda #0
        sta lutq
        jsr make
        ; the list is kept to be compared with
        ldx first_new
        jmp @enter
:       lda Lb,x
        sta Ob,x
        lda Ll,x
        sta Ol,x
        lda Lh,x
        sta Oh,x
        lda Lc,x
        sta Oc,x
        lda Ly,x
        sta Oy,x
        lda Lz,x
        sta Oz,x
        inx
@enter: cpx count
        bcc :-
        lda count
        sta held
        ldx cleared             ; what is only drawn on and on becomes a page
        bne @no_page
        cmp #20
        bcc @no_page
        jsr spill
        lda #0
        sta held
        lda version+SPILL
        sta base+7
        ldx #TILES              ; the picture is what the page is
:       lda state-1,x
        and #255-2*SPILL
        sta state-1,x
        dex
        bne :-
        ldx #8
@keep:  lda base,x
        sta held_base,x
        dex
        bpl @keep
@no_page:
        lda #0
        sta cleared
        rts

; Where this list and the last one differ, the tiles are marked.
compare:
        ldx #0
        ldy #0
@prefix:
        cpx count
        beq @apart
        cpx held
        beq @apart
        lda Ll,x
        cmp Ol,x
        bne @apart
        lda Ly,x
        cmp Oy,x
        bne @apart
        lda Lc,x
        cmp Oc,x
        bne @apart
        lda Lh,x
        cmp Oh,x
        bne @apart
        lda Lb,x
        cmp Ob,x
        bne @apart
        lda Lz,x
        cmp Oz,x
        bne @apart
        inx
        bne @prefix
@apart: stx first_new
        stx a_                  ; in this one
        stx b_                  ; in the last
@next:  ldx a_
        cpx count
        beq @rest
        ldy b_
@seek:  cpy held
        beq @gone
        lda Ll,x
@quick: cmp Ol,y
        beq @maybe
        iny
        cpy held
        bne @quick
@gone:  jsr fetch_l             ; it is new
        jsr mark
        inc a_
        bne @next
@maybe: lda Ly,x
        cmp Oy,y
        bne @no
        lda Lc,x
        cmp Oc,y
        bne @no
        lda Lh,x
        cmp Oh,y
        bne @no
        lda Lb,x
        cmp Ob,y
        bne @no
        lda Lz,x
        cmp Oz,y
        beq @same
@no:    iny
        bne @seek
@same:  sty off_
        jsr old_ones
        inc b_
        inc a_
        bne @next
@rest:  lda held
        sta off_
old_ones:                       ; the last one's from b_ to off_ are no longer there
        ldx b_
        cpx off_
        beq :+
        jsr fetch_o
        jsr mark
        inc b_
        jmp old_ones
:       rts

; --- a scene's sets of colours --------------------------------------------------------------------------------------------------------------
set_lut:
        lda lut_next
        sta lut_now
        lda lut_bank
        data_bank
        lda lut_at
        sta p
        lda lut_at+1
        sta p+1
        use LIST_RAM
        ldy #63
:       lda (p),y
        sta W,y
        dey
        bpl :-
        ldx #0
@v:     txa
        and #15
        tay
        lda W,y
        lsr
        sta W,y
        lda #0
        bcc :+
        lda #255
:       sta V0,x
        lda W,y
        lsr
        sta W,y
        lda #0
        bcc :+
        lda #255
:       sta V1,x
        inx
        cpx #64
        bne @v
        ldx #15                 ; in the light: a byte for each of a set's four, two bits
:       ldy #0
        lda W+48,x
        and #1
        beq :+
        dey
:       tya
        sta LM0,x
        ldy #0
        lda W+48,x
        and #2
        beq :+
        dey
:       tya
        sta LM1,x
        dex
        bpl :---
        ldx #12
:       jsr by_exclusive_or
        txa
        sec
        sbc #5
        tax
        bpl :-
        ; how bad: 8 tables, each with the sums for all sets of eight colours
        lda #0
        sta t2
@table: lda t2                  ; 0 to 3: the lower colours in each of the four sets; 4 to 7: the upper
        clc
        adc #>W0
        sta p+1
        sta q+1
        ldy #0
        sty p
        tya
        sta (p),y
        lda #1
        sta q
        lda t2
        and #4
        asl
        sta t0
        lda t2
        and #2
        lsr                     ; carry clear
        beq :+
        lda #16
:       adc #16
        ora t0
        sta t0                  ; where the weights are
@bit:   ldx t0
        lda t2
        lsr
        lda W,x
        bcs :+
        lsr
        lsr
        lsr
        lsr
:       and #15
        sta t1
        ldy #0
:       lda (p),y
        clc
        adc t1
        sta (q),y
        iny
        cpy q
        bne :-
        inc t0
        asl q
        bcc @bit
        inc t2
        lda t2
        cmp #8
        bne @table
        use WORK_RAM
        rts
.assert <W0 = 0, error, "tables"
