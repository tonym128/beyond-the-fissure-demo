; The machine: what the script calls, tasks, the interrupts, the sending of tiles, sound, keys.
.segment "CODE"

; --- what the script calls ---------------------------------------------------------------------------------------------------------
; What they need lies behind the call: args takes the return address, back_after puts it back behind n of them.
args:   pla                     ; (the caller's own, first)
        sta m
        pla
        sta m+1
        pla
        sta p
        pla
        sta p+1
        ldy #1
        lda m+1
        pha
        lda m
        pha
        rts
.macro back_after n
        lda p
        clc
        adc #n
        tax
        lda p+1
        adc #0
        pha
        txa
        pha
.endmacro

put_all:                        ; a shape that hides all there was
        lda draw
        bne put_at
        sta count
        ldx #6
:       sta base,x
        dex
        bpl :-
        lda #COLOUR
        sta base
        sta cleared
put_at: jsr args
        lda (p),y
        sta s_bank
        iny
        lda (p),y
        sta s_lo
        iny
        lda (p),y
        sta s_hi
        back_after 3
        ldx s_bank
        lda s_lo
        ldy s_hi
        jmp put

.macro from_var to
        lda (p),y
        iny
        tax
        lda VLO,x
        sta to
        lda VHI,x
        sta to+1
.endmacro
.macro from_here to
        lda (p),y
        iny
        sta to
        lda (p),y
        iny
        sta to+1
.endmacro
.macro and_shape n
        lda (p),y
        sta s_bank
        iny
        lda (p),y
        sta s_lo
        iny
        lda (p),y
        sta s_hi
        back_after n
        jmp drawn_
.endmacro
draw_vv: jsr args
        from_var at_x
        from_var at_y
        and_shape 5
draw_vi: jsr args
        from_var at_x
        from_here at_y
        and_shape 6
draw_iv: jsr args
        from_here at_x
        from_var at_y
        and_shape 6
draw_ii: jsr args
        from_here at_x
        from_here at_y
        and_shape 7
drawn_: lda s_lo
        ldy s_hi
        ldx s_bank
        bmi :+
        pha
        txa
        ora #128
        tax
        pla
        jmp zoom
:       jmp move

zoom_var:
        lda VLO,x
        sta zoom_now
        lda VHI,x
        sta zoom_now+1
        rts
zoom_is:
        sta zoom_now
        stx zoom_now+1
        rts
set_0:  lda #0
set_byte:
        ldy #0
set_word:
        sta VLO,x
        tya
        sta VHI,x
        rts
set_var:
        lda VLO,y
        sta VLO,x
        lda VHI,y
        sta VHI,x
        rts
add_1:  inc VLO,x
        bne :+
        inc VHI,x
:       rts
sub_1:
down:   lda VLO,x               ; and is it 0 now?
        bne :+
        dec VHI,x
:       dec VLO,x
        lda VLO,x
        ora VHI,x
        rts
add_byte:
        ldy #0
add_word:
        clc
        adc VLO,x
        sta VLO,x
        tya
        adc VHI,x
        sta VHI,x
        rts
sub_byte:
        ldy #255
        bne add_word
add_var:
        clc
        lda VLO,x
        adc VLO,y
        sta VLO,x
        lda VHI,x
        adc VHI,y
        sta VHI,x
        rts
sub_var:
        sec
        lda VLO,x
        sbc VLO,y
        sta VLO,x
        lda VHI,x
        sbc VHI,y
        sta VHI,x
        rts
and_byte:
        ldy #0
and_word:
        and VLO,x
        sta VLO,x
        tya
        and VHI,x
        sta VHI,x
        rts
or_word:
        ora VLO,x
        sta VLO,x
        tya
        ora VHI,x
        sta VHI,x
        rts
shift_left:
        asl VLO,x
        rol VHI,x
        dey
        bne shift_left
        rts
shift_right:
        lsr VHI,x
        ror VLO,x
        dey
        bne shift_right
        rts
task_at:
        stx t0
        cpx last_task
        bcc :+
        stx last_task
:       jsr args
        ldx t0
        lda (p),y
        sta next_lo,x
        iny
        lda (p),y
        sta next_hi,x
        iny
        lda (p),y
        sta next_bank,x
        back_after 3
        rts

; x: bank, a and y: address
put:    stx s_bank
        sta s_lo
        sty s_hi
        lda #0
        sta s_col
        sta s_ylo
        sta s_yhi
        jmp add

zoom:   sta p
        sty p+1
        txa
        data_bank
        ldy #0
        lda (p),y
        tax                     ; sizes, from the smallest on, each up to where the next one is nearer
        iny
@size:  dex
        beq @it
        lda zoom_now
        cmp (p),y
        iny
        lda zoom_now+1
        sbc (p),y
        bvc :+
        eor #128
:       bmi @it_
        iny
        iny
        iny
        iny
        bne @size
@it_:   dey
@it:    iny
        iny
        lda (p),y
        tax
        iny
        lda (p),y
        pha
        iny
        lda (p),y
        tay
        pla

; its table: how much further down (2), the size of a record, for each of the eight ways which one, the records
move:   sta p
        sty p+1
        stx s_bank
        txa
        data_bank
        lda at_x+1              ; far away?
        clc
        adc #4
        cmp #8
        bcs @no
        lda at_x+1
        cmp #128
        ror
        sta t1
        lda at_x
        ror
        sta t0
        and #7
        clc
        adc #3
        tay
        lda (p),y
        tax                     ; which record
        lda t1
        .repeat 3
        lsr
        ror t0
        .endrepeat
        lda t0
        sta s_col
        ldy #0
        lda at_y+1
        cmp #128
        ror
        sta t1
        lda at_y
        ror
        sec
        sbc #2
        sta t0
        bcs :+
        dec t1
:       clc
        lda (p),y
        adc t0
        sta s_ylo
        iny
        lda (p),y
        adc t1
        sta s_yhi
        ; the record is at p + 11 + which * size
        lda p
        clc
        adc #11
        sta s_lo
        lda p+1
        adc #0
        sta s_hi
        iny
@times: dex
        bmi add
        lda s_lo
        clc
        adc (p),y
        sta s_lo
        bcc @times
        inc s_hi
        bne @times
@no:    rts

add:    lda draw
        beq @picture
        cmp room_page
        beq :+
        jsr settle_back
        lda draw
        sta room_page
:       lda room_count
        cmp #STILL
        bne :+
        jsr settle_back
        lda draw
        sta room_page
:       ldx room_count
        inc room_count
        lda s_bank
        sta Rb,x
        lda s_lo
        sta Rl,x
        lda s_hi
        sta Rh,x
        lda s_col
        sta Rc,x
        lda s_ylo
        sta Ry,x
        lda s_yhi
        sta Rz,x
        rts
@picture:
        ldx count
        cpx #MOST
        bne :+
        ldx #5
@keep:  lda s_bank,x
        pha
        dex
        bpl @keep
        jsr spill
        ldx #0
@back:  pla
        sta s_bank,x
        inx
        cpx #6
        bne @back
        jsr script_back
        inc spills
        ldx count
:       inc count
        lda s_bank
        sta Lb,x
        lda s_lo
        sta Ll,x
        lda s_hi
        sta Lh,x
        lda s_col
        sta Lc,x
        lda s_ylo
        sta Ly,x
        lda s_yhi
        sta Lz,x
        rts

settle_back:
        lda room_count
        bne :+
        rts
:       ldx #5
:       lda s_bank,x
        pha
        dex
        bpl :-
        jsr settle
        ldx #0
:       pla
        sta s_bank,x
        inx
        cpx #6
        bne :-
script_back:
        lda sbank
        sta $5115
        rts

; a page's number, as the scripts have it, becomes 0 for the picture or the bank of a page
bank_of:
        cmp #$FE
        bcs @picture
        and #3
        tax
        lda banks,x
        rts
@picture:
        lda #0
        rts
banks:  .byte PAGE0, 0, 0, PAGE3

page:   jsr bank_of
        sta draw
        rts

fill:   stx t2                  ; a: page, x: colour
        jsr bank_of
        tay
        bne @page
        ldx #6
        lda #0
        sta count
:       sta base,x
        dex
        bpl :-
        lda #COLOUR
        sta base
        sta cleared
        lda t2
        sta base+1
        rts
@page:  cmp room_page           ; what was to be drawn on it is no longer to be seen
        bne @other
        lda #0
        sta room_count
@other: tya
        tax
        inc version,x
        tya
        jsr page_at_a
        lda t2
        jsr one_colour
        jmp script_back

copy:   stx t2                  ; a: from, x: to
        ldy #0
        sty v0                  ; how far down
        sty v1
        cmp #$FE
        bcs @from
        cmp #$80
        bcc @from
        pha                     ; moved by variable F9: not if it is more than 199 either way
        lda VHI+$F9
        cmp #128
        ror
        sta v1
        lda VLO+$F9
        ror
        sta v0
        lda v1
        beq @down
        cmp #255
        bne @never
        lda v0
        cmp #256-99
        bcs @moves
@never: pla
        rts
@down:  lda v0
        cmp #100
        bcs @never
@moves: pla
        and #3
@from:  jsr bank_of
        sta t0
        lda t2
        jsr bank_of
        tax
        bne @page
        lda t0
        beq @none               ; the picture to itself
        lda v0
        beq @plain
        lda added
        beq @plain
        lda count
        bne @plain
        lda base                ; the second one of this picture: a page that is moved has another behind it
        cmp #PARTS
        bne :+
        lda base+4
        sta base+1
        lda base+5
        sta base+2
        lda base+6
        sta base+3
:       lda #PARTS
        sta base
        lda t0
        sta base+4
        lda v0
        sta base+5
        lda v1
        sta base+6
@none:  rts
@plain: lda #1
        sta added
        sta cleared
        lda t0
        sta base+1
        lda v0
        sta base+2
        lda v1
        sta base+3
        lda #0
        sta base+4
        sta base+5
        sta base+6
        sta count
        lda #COPY
        ldx v0
        beq :+
        lda #PART
:       sta base
        rts
@page:  lda t0                  ; the game has none of these
        beq @none
        cpx t0
        beq @none
        stx t2
        jsr settle_back
        ldx t2
        inc version,x
        lda t0
        jsr whole_page
        jmp script_back

tasks:  cmp #2                  ; x to y: a
        beq @stop
        bcs @none
:       sta off_next,x
        inx
        sty t0
        cpx t0
        bcc :-
        beq :-
@none:  rts
@stop:  lda #255
:       sta next_bank,x
        inx
        sty t0
        cpx t0
        bcc :-
        beq :-
        rts

; --- a picture is to be seen ---------------------------------------------------------------------------------------------------------------------
show:   sta t2
        lda #0
        sta VLO+$F7
        sta VHI+$F7
        sta added
        ldx next_palette
        cpx #255
        beq @no_colours
        txa
        and #31
        tax
        lda pal_bank
        data_bank
        lda pal_at
        sta p
        lda pal_at+1
        sta p+1
@find:  dex
        bmi @found
        lda p
        clc
        adc #17
        sta p
        bcc @find
        inc p+1
        bne @find
@found: ldy #16
:       lda (p),y
        sta PALS,y              ; the next ones; colours and which sets
        dey
        bpl :-
        ldx #3
:       lda PALS+13,x
        sta lut_next,x
        dex
        bpl :-
        lda #255
        sta next_palette
        sta new_colours
@no_colours:
        lda t2
        jsr bank_of
        cmp #0
        beq :+
        lda t2
        ldx #255
        jsr copy
:       lda VLO+$FF             ; a tick of the game is 6/5 sixtieths
        asl
        sta t0
        asl
        adc t0
        clc
        adc fifths
:       cmp #5
        bcc :+
        sbc #5
        inc due
        bne :-
        inc due+1
        bne :-
:       sta fifths
        jsr lateness
        bmi @make
        bne @late
        cmp #LATE+1
        bcc @make
@late:  lda left_out
        cmp #LEAVE
        bcs @make
        inc left_out
        rts
@make:  lda #0
        sta left_out
:       lda mhead               ; not more than two ahead
        sec
        sbc mtail
        and #3
        cmp #2
        bcs :-
        jsr finish
        jsr script_back
        jsr lateness
        bmi @sent
        bne :+
        cmp #30
        bcc @sent
:       clc                     ; too far behind to catch up
        adc due
        sta due
        txa
        adc due+1
        sta due+1
@sent:  ; full slots of ten
        ldx f1head
        ldy f1start
        jsr rest_of_ten
@f1:    dec t0
        bmi @f2_
        ldx f1head
:       txa
        clc
        adc #1
        cmp f1tail
        beq :-
        lda F1-1,x
        cpx #0
        bne :+
        lda F1+255
:       sta F1,x
        lda F1A-1,x
        cpx #0
        bne :+
        lda F1A+255
:       sta F1A,x
        inc f1head
        jmp @f1
@f2_:   ldx f2head
        ldy f2start
        jsr rest_of_ten
@f2:    dec t0
        bmi @mark
        ldx f2head
:       txa
        clc
        adc #1
        cmp f2tail
        beq :-
        lda F2-1,x
        cpx #0
        bne :+
        lda F2+255
:       sta F2,x
        lda F2A-1,x
        cpx #0
        bne :+
        lda F2A+255
:       sta F2A,x
        inc f2head
        jmp @f2
@mark:  ldx mhead
        lda qhead
        sta mk_q,x
        lda f1head
        sta mk_1,x
        sta f1start
        lda f2head
        sta mk_2,x
        sta f2start
        lda due
        sta mk_dlo,x
        lda due+1
        sta mk_dhi,x
        lda new_colours
        sta mk_pal,x
        beq :+
        jsr colours_out
:       lda #0
        sta new_colours
        ldx mhead
        inx
        txa
        and #3
        sta mhead
        rts

; the colours as they are sent, for mark x
colours_out:
        txa
        asl
        asl
        asl
        asl
        tay
        ldx #0
@one:   txa
        and #3
        bne @three
        lda #$0F
        cpx #0
        bne @is
        lda PALS                ; what all share
        bne @is
@three: stx t0                  ; 1 + 3 * set + which - 1
        txa
        lsr
        lsr
        sta t1
        txa
        sec
        sbc t1
        tax
        lda PALS,x
        ldx t0
@is:    sta PALETTES,y
        iny
        inx
        cpx #16
        bne @one
        rts

; t0: how many are missing until x - y can be divided by ten
rest_of_ten:
        sty t0
        txa
        sec
        sbc t0
:       cmp #10
        bcc :+
        sbc #10
        bcs :-
:       sta t0
        lda #0
        ldx t0
        beq :+
        lda #10
        sec
        sbc t0
:       sta t0
        rts

lateness:                       ; clock - due, in a and x
        lda clock+1
        ldx clock
        cpx clock               ; (the interrupt may be in between)
        bne lateness
        cmp clock+1
        bne lateness
        tay
        txa
        sec
        sbc due
        sta t0
        tya
        sbc due+1
        tax
        php
        lda t0
        plp
        rts

; --- tasks -------------------------------------------------------------------------------------------------------------------------------------------
load:   cpx #0                  ; a: low, x: high
        bne :+
        cmp #0
        beq quiet
:       cpx #>16000
        bcc @none
        sec
        sbc #<16000
        sta part_next
@none:  rts

quiet:  ldx #3
        lda #0
:       sta v_bank,x
        dex
        bpl :-
        rts

far_jump:
        pla
        sta p
        pla
        sta p+1
        ldy #1
        lda (p),y
        sta q
        iny
        lda (p),y
        sta q+1
        iny
        lda (p),y
        sta sbank
        sta $5115
        jmp (q)
far_call:
        pla
        sta p
        pla
        sta p+1
        lda sbank
        pha
        lda #>(far_back-1)
        pha
        lda #<(far_back-1)
        pha
        ldy #1
        lda (p),y
        sta q
        iny
        lda (p),y
        sta q+1
        iny
        lda (p),y
        sta sbank
        sta $5115
        jmp (q)
far_back:
        pla
        sta sbank
        sta $5115
        rts

pause:  ldx cur
        pla
        clc
        adc #1
        sta task_lo,x
        pla
        adc #0
        sta task_hi,x
        lda sbank
        sta task_bank,x
        bne task_over
end:    ldx cur
        lda #0
        sta task_bank,x
task_over:
        ldx sp_save
        txs
        ldx cur
        jmp next_task

run_all:
        tsx
        stx sp_save
        ldx #0
        beq first_task
next_task:
        cpx last_task
        beq run_done
        inx
first_task:
        lda task_bank,x
        beq next_task
        lda off,x
        bne next_task
        stx cur
        lda task_bank,x
        sta sbank
        sta $5115
        lda task_lo,x
        sta q
        lda task_hi,x
        sta q+1
        jmp (q)
run_done:  rts

step:   ldx last_task
@one:   lda off_next,x
        sta off,x
        lda next_bank,x
        beq @next
        cmp #255
        bne :+
        lda #0
:       sta task_bank,x
        lda next_lo,x
        sta task_lo,x
        lda next_hi,x
        sta task_hi,x
        lda #0
        sta next_bank,x
@next:  dex
        bpl @one
        rts

start_part:
        sta part_now
        pha
        jsr quiet
        pla
        cmp #9
        bne :+
        lda #8
:       tay
        lda part_pal_bank,y
        sta pal_bank
        lda part_pal_lo,y
        sta pal_at
        lda part_pal_hi,y
        sta pal_at+1
        lda #20
        sta VLO+$E4
        lda #0
        sta VHI+$E4
        ldx #63
:       sta task_bank,x
        sta next_bank,x
        sta off,x
        sta off_next,x
        dex
        bpl :-
        sta last_task
        lda part_bank,y
        sta task_bank
        lda part_lo,y
        sta task_lo
        lda part_hi,y
        sta task_hi
        rts

; --- keys ----------------------------------------------------------------------------------------------------------------------------------------------
; right 1, left 2, down 4, up 8, action 16
keys:
.ifdef REPLAY
        lda #REPLAY_BANK
        data_bank
        ldy #0
        lda (rp),y              ; how often
        cmp rused
        bne @again
        iny
        lda (rp),y
        cmp rused+1
        bne @again
        lda rp
        clc
        adc #4
        sta rp
        bcc :+
        inc rp+1
:       lda #0
        sta rused
        sta rused+1
@again: ldy #0
        lda (rp),y
        iny
        ora (rp),y
        beq @over
        inc rused
        bne :+
        inc rused+1
:       iny
        lda (rp),y
        rts
@over:  lda #1
        sta run_over
        lda #0
        rts
.else
        lda pad
        and #$10                ; start: until it is let go and pressed again
        beq @go
        lda #1
        sta paused
:       lda pad
        and #$10
        bne :-
:       lda pad
        and #$10
        beq :-
:       lda pad
        and #$10
        bne :-
        sta paused
        sta tapped
        sei
        lda clock
        sta due
        lda clock+1
        sta due+1
        cli
@go:    sei
        lda pad
        ora tapped
        ldx #0
        stx tapped
        cli
        ; a 80 b 40 select 20 start 10 up 8 down 4 left 2 right 1
        tay
        and #$0F
        sta t0
        tya
        bpl :+                  ; a jumps
        lda t0
        ora #8
        sta t0
:       tya
        and #$40                ; b acts
        beq :+
        lda t0
        ora #16
        sta t0
:       lda t0
        rts
.endif

start:  sei
        cld
        ldx #0
        stx $2000
        stx $2001
        stx $4010
        stx $4015
        lda #$40
        sta $4017
        ldx #255
        txs
        lda #3
        sta $5100
        lda #0
        sta $5101
        sta $5105
        sta $5130
        sta $5200
        ldx #11
:       sta $5120,x
        dex
        bpl :-
        lda #2
        sta $5102
        sta $5104
        lda #1
        sta $5103
        lda #$FE
        sta $5116
        bit $2002
:       bit $2002
        bpl :-
        lda #0
        tax
:       sta $00,x
        sta $0200,x
        sta $0300,x
        sta $0400,x
        sta $0500,x
        sta $0600,x
        sta $0700,x
        inx
        bne :-
        ; the cartridge's memory
        ldy #4
@bank:  sty $5113
        lda #$60
        sta p+1
        lda #0
        sta p
        ldx #$20
        sty t0
        tay
:       sta (p),y
        iny
        bne :-
        inc p+1
        dex
        bne :-
        ldy t0
        dey
        bpl @bank
        use WORK_RAM
:       bit $2002
        bpl :-
        ; all tiles: colour 0; the last one of each half: colour 3, black in the fourth set
        lda #0
        sta $2006
        sta $2006
        tay
        ldx #32
:       sta $2007
        iny
        bne :-
        dex
        bne :-
        ldy #$0F
@black: sty $2006
        lda #$F0
        sta $2006
        ldx #16
        lda #255
:       sta $2007
        dex
        bne :-
        tya
        clc
        adc #16
        tay
        cpy #$2F
        bne @black
        lda #$20
        sta $2006
        lda #0
        sta $2006
        ldx #4
        ldy #0
        lda #255
:       sta $2007
        iny
        bne :-
        dex
        bne :-
        ldx #0
        lda #$C0
:       sta $5C00,x
        sta $5D00,x
        sta $5E00,x
        sta $5F00,x
        inx
        bne :-
        ; the picture's
        lda #0
        sta tile
@col:   ldx col
        lda row12,x
        clc
        adc row
        pha
        ldx row
        lda place,x
        clc
        adc col
        tay
        lda #$21
        cpx #7
        bcc :+
        lda #$22
:       sta $2006
        sty $2006
        pla
        sta $2007
        lda #0
        cpx #7
        bcs :+
        sta $5D00,y
        bcc :++
:       sta $5E00,y
:       inc row
        lda row
        cmp #ROWS
        bne @col
        lda #0
        sta row
        inc col
        lda col
        cmp #COLS
        bne @col
        lda #$3F
        sta $2006
        lda #0
        sta $2006
        ldx #32
        lda #$0F
:       sta $2007
        dex
        bne :-
        sta shared
        ; sound
        lda #$0F
        sta $4015
        lda #3
        sta $5015
        lda #8
        sta $4001
        sta $4005
        lda #255
        ldx #3
:       sta v_top,x
        dex
        bpl :-
        lda #$30
        sta $4000
        sta $4004
        sta $400C
        sta $5000
        sta $5004
        lda #0
        sta $400F
        ; the game
        lda #$81
        sta VLO+$54
        lda #$10
        sta VLO+$BC
        lda #$80
        sta VLO+$C6
        lda #<4000
        sta VLO+$F2
        lda #>4000
        sta VHI+$F2
        lda #33
        sta VLO+$DC
        lda #255
        sta next_palette
        sta held_base
        sta lut_now
        lda #COLOUR
        sta base
        lda #1
        sta part_next
        lda #0
        jsr set_job
        .ifdef REPLAY
        lda #<REPLAY_AT
        sta rp
        lda #>REPLAY_AT
        sta rp+1
        .endif
        lda #IRQ_LINE
        sta $5203
        lda #1
        sta off_now
        lda #$80
        sta $5204
        sta $2000
        cli

forever:
        lda part_next
        beq :+
        jsr start_part
        lda #0
        sta part_next
:       jsr step
        jsr keys
        sta t0
        ldx #0
        ldy #0
        and #8
        beq :+
        ldx #255
        ldy #255
        bne :++
:       lda t0
        and #4
        beq :+
        ldx #1
:       stx VLO+$FB
        sty VHI+$FB
        stx VLO+$E5
        sty VHI+$E5
        ldx #0
        ldy #0
        lda t0
        lsr
        bcc :+
        ldx #1
        bne :++
:       lsr
        bcc :+
        ldx #255
        ldy #255
:       stx VLO+$FC
        sty VHI+$FC
        ldx #0
        stx VHI+$FD
        stx VHI+$FA
        stx VHI+$FE
        lda t0
        and #15
        sta VLO+$FD
        tay
        lda t0
        and #16
        beq :+
        tya
        ora #$80
        tay
        inx
:       stx VLO+$FA
        sty VLO+$FE
        inc ticks
        bne :+
        inc ticks+1
:       jsr run_all
        jmp forever

; --- sending -------------------------------------------------------------------------------------------------------------------------------------------
; One slot of SLOT cycles does one thing, whatever it is, so that the picture can be turned on again at the right place.
SLOT = 176
IRQ_LINE = 168
IRQ_LINE_LATE = IRQ_LINE - 64
LONG = 54                       ; slots from the start of the vertical blank to line 63
LONG_FROM = 40                  ; tiles for which that is worth it
SHORT = 9

.macro wait n                   ; n cycles, x is lost if it is many
        .if (n) = 0
        .elseif (n) = 2
        nop
        .elseif (n) = 3
        bit i0
        .elseif (n) = 4
        nop
        nop
        .elseif (n) < 12
        .if (n) & 1
        bit i0
        .repeat ((n)-3)/2
        nop
        .endrepeat
        .else
        .repeat (n)/2
        nop
        .endrepeat
        .endif
        .else
        ldx #((n)-6)/5
        dex
        bne *-1
        wait_rest ((n) - 1 - 5*(((n)-6)/5))
        .endif
.endmacro
.macro wait_rest r              ; 1 + 5k are gone; 5 to 9 are left
        .if (r) & 1
        bit i0
        .repeat ((r)-3)/2
        nop
        .endrepeat
        .else
        .repeat (r)/2
        nop
        .endrepeat
        .endif
.endmacro

.align 256
send_slot:
        dec budget              ; 5
        bmi send_over           ; 2
        jmp (job)               ; 5
send_over:
        rts

j_tile: ldx qtail               ; 3
        cpx qend                ; 3
        beq decide              ; 2, 3
        lda QHI,x
        sta $2006
        lda QLO,x
        sta $2006
        .repeat 16, i
        lda QT+128*i,x
        sta $2007
        .endrepeat
        inx
        txa
        and #127
        sta qtail
        jmp send_slot

decide: ; 21 are gone
        ldy mtail               ; 3
        cpy mhead               ; 3
        bne @mark               ; 3, 2
        lda qhead               ; 3  a tile may have come
        cmp qtail               ; 3
        beq @idle               ; 3, 2
        sta qend                ; 3
        wait 176-21-8-6-2-3-3
        jmp send_slot
@mark:  lda mk_q,y              ; 4
        cmp qtail               ; 3
        beq @due                ; 3, 2
        sta qend                ; 3
        wait 176-21-9-7-2-3-3
        jmp send_slot
@due:   lda clock               ; 3
        sec                     ; 2
        sbc mk_dlo,y            ; 4
        lda clock+1             ; 3
        sbc mk_dhi,y            ; 4
        bmi @early              ; 3, 2
        lda vb                  ; 3  new colours are not sent while lines are drawn: the next time then
        cmp #0                  ; 2
        beq :+                  ; 2
        lda mk_pal,y            ; 4
        bne @later              ; 2, 3
:       lda mk_1,y              ; 4
        sta f1end               ; 3
        lda mk_2,y              ; 4
        sta f2end               ; 3
        lda #1                  ; 2
        jsr set_job             ; 6 + 26
        wait 176-21-9-10-18-13-14-33-3+5
        jmp send_slot
@idle:  lda vb                  ; nothing to do: it can be over, or time must go by
        beq @leave
        bmi @leave
        wait 176-21-17-7-3
        jmp send_slot
@later: lda vb
        bmi @leave
        wait 176-21-9-10-18-14-3-10
        jmp send_slot
@early: lda vb
        beq @leave
        bmi @leave
        wait 176-21-9-10-19-7-3
        jmp send_slot
@leave: rts

set_job:
        sta jobn                ; 3
        tax                     ; 2
        lda jobs_lo,x           ; 4
        sta job                 ; 3
        lda jobs_hi,x           ; 4
        sta job+1               ; 3
        rts                     ; 6  = 25
jobs_lo: .lobytes j_tile, j_f1, j_f2, j_colours, j_end
jobs_hi: .hibytes j_tile, j_f1, j_f2, j_colours, j_end

j_f1:   ldx f1tail              ; 3
        cpx f1end               ; 3
        beq :+                  ; 2, 3
        .repeat 10
        ldy F1,x
        lda F1A,x
        sta $5D00,y
        inx
        .endrepeat
        stx f1tail              ; 3
        jmp send_slot           ; 3
:       lda #2                  ; 2
        jsr set_job             ; 31
        wait 176-21-2-31-3
        jmp send_slot
j_f2:   ldx f2tail
        cpx f2end
        beq :+
        .repeat 10
        ldy F2,x
        lda F2A,x
        sta $5E00,y
        inx
        .endrepeat
        stx f2tail
        jmp send_slot
:       lda #3
        jsr set_job
        wait 176-21-2-31-3-1
        jmp send_slot

j_colours:                      ; 12 are gone
        ldy mtail               ; 3
        lda mk_pal,y            ; 4
        beq @none               ; 2, 3
        lda vb                  ; 3  not while the picture tube would show it
        beq @leave              ; 2
        tya                     ; 2
        asl
        asl
        asl
        asl                     ; 8
        tax                     ; 2
        lda PALETTES,x          ; 4
        sta shared              ; 3
        lda #$3F                ; 2
        sta $2006               ; 4
        lda #$01                ; 2
        sta $2006               ; 4
        .repeat 3, i
        lda PALETTES+1+i,x
        sta $2007
        .endrepeat              ; 24
        lda #$0F                ; 2
        sta $2007               ; 4
        .repeat 3, i
        lda PALETTES+5+i,x
        sta $2007
        .endrepeat              ; 24
        jmp @more               ; 3
@leave: rts
@none:  lda #4
        jsr set_job
        wait 176-12-15-33-3+5
        jmp send_slot
@more:  lda #4                  ; 2
        jsr set_job             ; 31
        wait 176-12-9-2-8-2-7-12-24-6-24-5-33-3+0
        jmp send_slot

j_end:                          ; 12 are gone; x: the mark
        ldy mtail               ; 3
        lda mk_pal,y            ; 4
        beq @none               ; 2, 3
        tya                     ; 2
        asl
        asl
        asl
        asl                     ; 8
        tax                     ; 2
        lda #$3F                ; 2
        sta $2006               ; 4
        lda #$09                ; 2
        sta $2006               ; 4
        .repeat 3, i
        lda PALETTES+9+i,x
        sta $2007
        .endrepeat              ; 24
        lda #$0F                ; 2
        sta $2007               ; 4
        .repeat 3, i
        lda PALETTES+13+i,x
        sta $2007
        .endrepeat              ; 24
        jmp @go                 ; 3
@none:  wait 81-3
@go:    lda #0                  ; 2
        jsr set_job             ; 31
        iny                     ; 2
        tya                     ; 2
        and #3                  ; 2
        inc shown               ; 5
        sta mtail               ; 3
        wait 176-12-9-12-12-24-6-24-3-33-14-3+2
        jmp send_slot

; the picture's last line is over
irq:    pha
        txa
        pha
        tya
        pha
        lda $5204
        lda #WORK_RAM
        sta $5113
        ; is there anything to do?
        lda qtail
        cmp qhead
        bne @do
        lda mtail
        cmp mhead
        beq @none
        tay
        lda clock
        sec
        sbc mk_dlo,y
        lda clock+1
        sbc mk_dhi,y
        bpl @do_
@none:  lda rbank
        sta $5113
        pla
        tay
        pla
        tax
        pla
        rti
@do_:   ldx #2
        bne @wait
@do:    nop
        ldx #7
@wait:  dex
        bne @wait
        lda #$3F                ; between two lines
        ldy #$0F
        stx $2001
        sta $2006
        stx $2006
        sty $2007
        stx $2006
        stx $2006
        lda #2
        sta $5104
        lda #1
        sta off_now
        tsx
        stx sp_irq
        lda #0
        sta vb
        lda #127
        sta budget
        sta busy
        jsr send_slot
        lda #0
        sta busy
        jmp @none

nmi:    pha
        txa
        pha
        tya
        pha
        lda busy
        beq :+
        ldx sp_irq              ; it was in the middle of sending: what it had begun is begun again
        txs
        jmp :++
:       wait 7
:       lda #0
        sta busy
        sta $2001
        inc clock
        bne :+
        inc clock+1
:       lda #2
        sta $5104
        lda #WORK_RAM
        sta $5113
        bit $2002
        lda #$3F                ; 24 cycles: black while nothing is drawn
        sta $2006
        ldx #0
        stx $2006
        lda #$0F
        sta $2007
        stx $2006
        stx $2006
        lda jobn
        jsr set_job
        lda jobn
        beq :+
        cmp #3
        bcc @changing
:       lda qhead
        sec
        sbc qtail
        and #127
        cmp #LONG_FROM
        jcs @long
        ; a few at most, before the first line
        lda #128
        sta vb
        lda #SHORT
        sta budget
        jsr send_slot
        lda jobn
        bne @still              ; it must be finished: there is no time for that, so it is made
        lda #$3F
        sta $2006
        lda #0
        sta $2006
        lda shared
        sta $2007
        lda #$20
        sta $2006
        lda #0
        sta $2006
        sta $2005
        sta $2005
        lda #IRQ_LINE
        jne @on
@still: lda #1
        sta vb
        lda #LONG-SHORT-1
        jne @more
@changing:                      ; tiles are changing places: the colours are set first, as long as nothing is drawn. One slot
        ldy mtail               ; 3
        lda mk_pal,y            ; 4
        beq @same               ; 2, 3
        tya                     ; 2
        asl
        asl
        asl
        asl                     ; 8
        tax                     ; 2
        lda PALETTES,x          ; 4
        sta shared              ; 3
        lda #$3F                ; 2
        sta $2006               ; 4
        lda #$01                ; 2
        sta $2006               ; 4
        .repeat 15, i
        lda PALETTES+1+i,x
        sta $2007
        .endrepeat              ; 120
        lda #0                  ; 2
        sta mk_pal,y            ; 5
        jmp @set                ; 3
@same:  wait 160
@set:   lda #1
        sta vb
        lda #LONG-1
        bne @more
@long:  lda #1
        sta vb
        lda #LONG
@more:  sta budget
        jsr send_slot
        wait TUNE
        lda #$3F
        sta $2006
        lda #0
        sta $2006
        lda shared
        ldx #$01                ; row 8 (with $21 it would be its third line)
        ldy #$00
        sta $2007
        stx $2006
        sty $2006
        lda #$0A
        sta $2001
        lda #IRQ_LINE_LATE
@on:    sta $5203
        lda #$0A
        sta $2001
        lda #1
        sta $5104
        lda #0
        sta off_now
        lda #$80
        sta $5204
        jsr sing
        lda rbank
        sta $5113
        lda dbank
        sta $5114
        ; the keys
        ldx #1
        stx $4016
        dex
        stx $4016
        ldx #8
:       lda $4016
        and #3
        cmp #1
        rol i0
        dex
        bne :-
        lda i0
        tax
        ora tapped
        sta tapped
        stx pad
        pla
        tay
        pla
        tax
        pla
        rti

; --- sound ----------------------------------------------------------------------------------------------------------------------------------------------
play:   stx t0                  ; a: which, x: channel, y: how loud
        tax
        lda sound_lo,x
        sta p
        lda sound_hi,x
        sta p+1
        lda sound_bank,x
        sta t1
        lda sound_long,x
        beq @new
        cpy #0
        beq @new
        ldx t0
        lda v_bank,x            ; the same music again: it goes on
        beq @new
        cmp t1
        bne @new
        lda v_slo,x
        cmp p
        bne @new
        lda v_shi,x
        cmp p+1
        beq @on
@new:   ldx t0
        lda #0
        sta v_bank,x
@on:    lda ticks
        sta v_from,x
        lda ticks+1
        sta v_from1,x
        tya
        beq @none
        cpy #64
        bcc :+
        lda #63
:       asl
        asl
        and #$F0
        sta v_vol,x
        lda v_bank,x
        bne @none
        lda p
        sta v_lo,x
        sta v_slo,x
        lda p+1
        sta v_hi,x
        sta v_shi,x
        lda t1
        sta v_bank,x
@none:  rts

; 60 times a second. i0: the noise's pitch, i1: the second byte, i2: the loudest noise
sing:   lda #0
        sta i2
        sta i0
        tax
@voice: lda paused
        bne @silent
        lda v_bank,x
        beq @silent
        sta $5114
        lda v_lo,x
        sta sp_
        lda v_hi,x
        sta sp_+1
        ldy #1
        lda (sp_),y
        bpl @plays
        asl
        bmi @again
        asl
        bpl @ends
        lda ticks               ; music: again, until 390 ticks after it was started
        sec
        sbc v_from,x
        tay
        lda ticks+1
        sbc v_from1,x
        beq @again
        cmp #1
        bne @ends
        cpy #<390
        bcc @again
@ends:  lda #0
        sta v_bank,x
@silent:
        lda #$30
        ldy regs,x
        cpx #2
        bcs :+
        sta $4000,y
        jcc @next
:       sta $5000,y
        jcs @next
@again: lda v_slo,x
        sta v_lo,x
        sta sp_
        lda v_shi,x
        sta v_hi,x
        sta sp_+1
        lda (sp_),y
@plays: sta i1
        iny
        lda (sp_),y
        pha
        and #15
        ora v_vol,x
        tay
        lda softer,y
        cmp i2
        bcc :+
        sta i2
        lda i1
        lsr
        lsr
        lsr
        and #15
        sta i0
:       pla
        lsr
        lsr
        lsr
        lsr
        ora v_vol,x
        tay
        lda softer,y
        ora #$B0
        sta i3
        ldy #0
        lda (sp_),y
        ldy regs,x
        cpx #2
        bcs @mmc5
        sta $4002,y
        lda i3
        sta $4000,y
        lda i1
        and #7
        cmp v_top,x
        beq @on
        sta v_top,x
        sta $4003,y
        bcc @on
        bcs @on
@mmc5:  sta $5002,y
        lda i3
        sta $5000,y
        lda i1
        and #7
        cmp v_top,x
        beq @on
        sta v_top,x
        sta $5003,y
@on:    lda v_lo,x
        clc
        adc #3
        sta v_lo,x
        bcc @next
        inc v_hi,x
@next:  inx
        cpx #4
        jne @voice
        lda i2
        ora #$30
        sta $400C
        lda i0
        sta $400E
        rts
regs:   .byte 0, 4, 0, 4
softer: .repeat 16, v
        .repeat 16, l
        .byte (l*(v+1)+8)/16
        .endrepeat
        .endrepeat

.include "data.inc"
.segment "VECTORS"
        .addr nmi, start, irq
