; The script machine: what the compiled scripts call for their variables, and their tasks. The same as in the second engine (consoles/nes2/machine.s).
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

load:   cpx #0                  ; a: low, x: high
        bne :+
        cmp #0
        jeq quiet
:       cpx #>16000
        bcc @none
        sec
        sbc #<16000
        sta part_next
@none:  rts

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


; --- with one or two numbers behind the call: a variable, a value ----------------------------------------------------------------------------------
.macro in_line n                ; x: the variable; t0, a: the value; m: where to go on
        pla
        sta m
        pla
        sta m+1
        ldy #1
        lda (m),y
        tax
.if n = 2
        iny
        lda (m),y
        sta t0
.endif
        lda m
        clc
        adc #n+1
        sta m
        bcc :+
        inc m+1
:
.if n = 2
        lda t0
.endif
.endmacro
in_0:   in_line 1
        lda #0
        sta VLO,x
        sta VHI,x
        jmp (m)
in_byte: in_line 2
        sta VLO,x
        lda #0
        sta VHI,x
        jmp (m)
in_var: in_line 2
        tay
        lda VLO,y
        sta VLO,x
        lda VHI,y
        sta VHI,x
        jmp (m)
in_add: in_line 2
        clc
        adc VLO,x
        sta VLO,x
        bcc :+
        inc VHI,x
:       jmp (m)
if_0:   in_line 1               ; z: it is
        lda VLO,x
        ora VHI,x
        jmp (m)
if_is:  in_line 2
        eor VLO,x
        ora VHI,x
        jmp (m)
if_less: in_line 2              ; n: the variable is less
        lda VLO,x
        cmp t0
        lda VHI,x
        sbc #0
        bvc :+
        eor #$80
        jmp (m)
:       tax                     ; (the flags again)
        jmp (m)
if_over: in_line 2              ; n: the variable is more
        cmp VLO,x
        lda #0
        sbc VHI,x
        bvc :+
        eor #$80
        jmp (m)
:       tax
        jmp (m)
