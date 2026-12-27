; --- sound: the chip is told anew 60 times a second. The music has five voices; sounds have the second square wave to themselves and borrow the noise
; and the triangle as long as they last ----------------------------------------------------------------------------------------------------------------
play:   stx t2                  ; a: which of the scripts' sounds, x: channel, y: how loud
        tax
        lda sound_is,x
        cmp #255
        beq @stop
        cpy #0
        beq @stop
        cmp #128
        bcc play_song
        and #127
        tax
        ldy #0
        lda t2
        cmp #2
        bcc :+
        iny                     ; channels 2 and 3 are heard where both want the same voice
:       sei
        lda fx_bank_table,x
        sta f_bank,y
        lda fx_lo_table,x
        sta f_lo,y
        lda fx_hi_table,x
        sta f_hi,y
        cli
        rts
@stop:  lda t2                  ; the first channel has the music
        bne :+
        lda #255
        sta song
        rts
:       cmp #1
        beq :+
        lda #1
        .byte $2C
:       lda #0
        tay
        lda #0
        sta f_bank,y
        rts

play_song:                      ; a; the one that is playing goes on
        cmp song
        beq @same
        sei
        ldx #255
        stx song
        cli
        tax
        lda song_lo,x
        sta q
        lda song_hi,x
        sta q+1
        lda #SOUND_BANK
        data_bank
        txa
        pha
        ldy #0
        lda (q),y
        sta speed
        ldx #0
:       iny
        lda (q),y
        sta c_lo,x
        sta c_from_lo,x
        iny
        lda (q),y
        sta c_hi,x
        sta c_from_hi,x
        lda #1
        sta c_left,x
        lda #$7E
        sta c_note,x
        inx
        cpx #5
        bne :-
        lda #0
        sta tick
        pla
        sta song
@same:  rts

sing:   lda #SOUND_BANK
        sta $5114
        lda song
        bmi @notes
        dec tick
        bpl @notes
        lda speed
        sta tick
        dec tick
        ldx #4
:       dec c_left,x
        bne :+
        jsr event
:       dex
        bpl :--
@notes: ldx #4
@voice: lda #0
        sta o_vol,x
        lda song
        jmi @next
        lda c_note,x
        cmp #$7E
        beq @next
        cpx #4
        beq @drum
        tay
        lda note_lo,y
        sta o_lo,x
        lda note_hi,y
        sta o_hi,x
        jmp @loud
@drum:  sta o_lo,x                      ; the noise's pitch
@loud:  ldy c_ins,x
        lda ins_kind,y
        sta i1
        lda ins_lo,y
        sta sp_
        lda ins_hi,y
        sta sp_+1
        ldy c_age,x
        lda (sp_),y
        cmp #255                        ; the last one stays
        bne :+
        dey
        lda (sp_),y
        jmp @is
:       inc c_age,x
@is:    cmp #0
        beq @next
        sta o_vol,x
        lda i1
        and #$C0
        ora #$30
        ora o_vol,x
        sta o_vol,x
        lda i1                          ; it trembles after a while
        lsr
        bcc @next
        lda c_age,x
        cmp #9
        bcc @next
        lda frame
        lsr
        and #7
        tay
        lda tremble,y
        clc
        adc o_lo,x
        sta o_lo,x
        lda tremble,y
        bmi :+
        bcc @next
        inc o_hi,x
        bne @next
:       bcs @next
        dec o_hi,x
@next:  dex
        jpl @voice
        ; the sounds take what they need
        lda #0
        sta fx_vol
        ldx #0
        jsr effect
        inx
        jsr effect
        ; to the chip
        .macro wave vol, lo, hi, top, r
        .local silent, on
        lda vol
        beq silent
        ldy lo
        sty r+2
        ldy hi
        cpy top
        beq on
        sty top
        sty r+3
        bne on
silent: lda #$30
on:     sta r
        .endmacro
        ; (what is not heard is not sent)
        wave o_vol, o_lo, o_hi, o_top, $4000
        wave fx_vol, fx_lo, fx_hi, fx_top, $4004
        wave o_vol+2, o_lo+2, o_hi+2, o_top+2, $5000
        wave o_vol+3, o_lo+3, o_hi+3, o_top+3, $5004
        lda o_vol+1
        beq :+
        lda o_lo+1
        sta $400A
        lda o_hi+1
        sta $400B
        lda #$FF
        bne :++
:       lda #$80
:       sta $4008
        lda o_vol+4
        bne :+
        lda #0
:       and #15
        ora #$30
        sta $400C
        lda o_lo+4
        sta $400E
        rts
tremble: .byte 0, 1, 2, 1, 0, 255, 254, 255

event:  lda c_lo,x
        sta sp_
        lda c_hi,x
        sta sp_+1
        ldy #0
@read:  lda (sp_),y
        iny
        cmp #$FE
        bcs @end
        cmp #$C0
        bcs @ins
        cmp #$80
        bcs @length
        cmp #$7D                        ; the same goes on
        beq :+
        sta c_note,x
        lda #0
        sta c_age,x
:
        lda c_long,x
        sta c_left,x
@keep:  tya
        clc
        adc sp_
        sta c_lo,x
        lda sp_+1
        adc #0
        sta c_hi,x
        rts
@ins:   and #$1F
        sta c_ins,x
        jmp @read
@length:
        sec
        sbc #$7F
        sta c_long,x
        jmp @read
@end:   bne @over
        dey                             ; $FE: it is over, and stays so
        lda #$7E
        sta c_note,x
        lda #255
        sta c_left,x
        jmp @keep
@over:  lda c_from_lo,x                 ; $FF: from the beginning
        sta sp_
        lda c_from_hi,x
        sta sp_+1
        ldy #0
        beq @read

effect: lda f_bank,x
        beq @none
        sta $5114
        lda f_hi,x
        sta sp_+1
        lda f_lo,x
        sta sp_
        ldy #0
        lda (sp_),y
        bpl :+
        lda #0
        sta f_bank,x
@none:  rts
:       iny
        lsr
        pha
        bcc :+
        lda (sp_),y
        sta fx_vol
        iny
        lda (sp_),y
        sta fx_lo
        iny
        lda (sp_),y
        sta fx_hi
        iny
:       pla
        lsr
        pha
        bcc :+
        lda (sp_),y
        sta o_vol+4
        iny
        lda (sp_),y
        sta o_lo+4
        iny
:       pla
        lsr
        bcc :+
        lda (sp_),y
        sta o_lo+1
        iny
        lda (sp_),y
        sta o_hi+1
        iny
        lda #$FF
        sta o_vol+1
:       tya
        clc
        adc sp_
        sta f_lo,x
        bcc :+
        inc f_hi,x
:       rts

