; Beyond the Fissure for the NES, built from the ground up. MMC5.
;
; The picture: 256x200, rows 3 to 27 of one nametable that is used as a ring of 32 columns; every tile has its own bank and colours (extended
; attributes). Three bands scroll at their own speeds, set by interrupts at the lines between them. A column that comes in on one side takes the
; place of the one that goes out on the other: the leftmost 8 dots are masked, so there is always one that nobody sees.
; The ceratops is painted into the background: every step is a set of tiles prepared in advance. It goes into a second nametable while the first is
; shown; then one write shows the other. The colours and banks are shared by both: they are changed in the black lines above the picture.
.macpack longbranch
.feature c_comments
WAIT_RIGHT = 112                        ; where on the screen he runs
IRQ1 = 24 + 56 - 1
IRQ2 = 24 + 128 - 1

.segment "ZEROPAGE"
p:      .res 2
q:      .res 2
t0:     .res 1
t1:     .res 1
t2:     .res 1
sp_:    .res 2
i0:     .res 1
i1:     .res 1
i2:     .res 1
i3:     .res 1
ready:  .res 1                          ; the picture's data is complete: NMI may send it
frame:  .res 1
keys:   .res 1
was:    .res 1
fresh:  .res 1                          ; keys that have just gone down
bank:   .res 1                          ; at $8000
cam:    .res 2
band_x: .res 3                          ; scroll of each band; as sent: shown_x
shown_x: .res 3
col:    .res 3                          ; the leftmost column of each band, in its layer
line_:  .res 1
hx:     .res 3                          ; hero: 256ths, dots (2)
hy:     .res 2                          ; 256ths, line
vx:     .res 2
vy:     .res 2
state:  .res 1                          ; 0 on the ground, 1 in the air, 2 dead
left:   .res 1
pose:   .res 1
stride: .res 2                          ; run: how far since the last picture (256ths of a dot), and the picture
since:  .res 1                          ; frames in this state
coyote: .res 1
buffer: .res 1
low:    .res 1                          ; crouching
hidden: .res 1
bstate: .res 1                          ; ceratops
btime:  .res 1
bshow:  .res 1                          ; its picture now, and the one on its way
bnext:  .res 1
bstep:  .res 1                          ; 0 nothing, 1 upper half to be sent, 2 lower half, 3 to be shown
table:  .res 1                          ; which nametable is shown: 0, 1
flip:   .res 1
mode:   .res 1                          ; 0 title, 1 game
page:   .res 1
dark:   .res 1
pals:   .res 1                          ; colours are to be sent
jobs:   .res 3                          ; columns to be sent, one a band
jcol:   .res 3
again_at: .res 1                        ; where he starts again: 0 the beginning, 1 the clearing
shake:  .res 1
.exportzp shown_x, dark, cam, hx, hy, state, bstate, mode, frame, late, bnext, hidden
late:   .res 1

.segment "OAM"
oam:    .res 256
.segment "BSS"
bn:     .res 256                        ; the ceratops's next picture: tiles, and their banks and colours
be:     .res 256
jn:     .res 48
je:     .res 48
; music: melody, bass, two for the chords, drums
c_lo:   .res 5
c_hi:   .res 5
c_from_lo: .res 5                       ; where it begins, to begin again
c_from_hi: .res 5
c_left: .res 5                          ; rows until the next note
c_long: .res 5
c_note: .res 5                          ; $7E: none
c_ins:  .res 5
c_age:  .res 5
song:   .res 1                          ; 255: none
speed:  .res 1
tick:   .res 1
; sounds
f_lo:   .res 2
f_hi:   .res 2                          ; 0: none
; what goes to the chip: loudness (0 none), period
o_vol:  .res 5
o_lo:   .res 5
o_hi:   .res 5
o_top:  .res 5                          ; the period's high bits as last sent: sending them starts the wave anew, which clicks
fx_vol: .res 1                          ; the second square wave, the sounds' own
fx_lo:  .res 1
fx_hi:  .res 1
fx_top: .res 1

; ------------------------------------------------------------------------------------------------------------------------------------
.segment "CODE"
.include "data.inc"
HIS = 0                                 ; whose sound: the creature's is heard where both want the same voice
ITS = 1
.macro sound n, who
        ldx #n
        ldy #who
        jsr play
.endmacro
.macro music n
        lda #n
        jsr play_song
.endmacro

start:  sei
        cld
        ldx #$FF
        txs
        inx
        stx $2000
        stx $2001
        stx $4010
        stx $5204
        lda #$40
        sta $4017
        bit $2002
:       bit $2002
        bpl :-
        lda #0
        tax
:       sta 0,x
        sta $0200,x
        sta $0300,x
        sta $0400,x
        sta $0500,x
        sta $0600,x
        sta $0700,x
        inx
        bne :-
:       bit $2002
        bpl :-
        lda #3
        sta $5100
        sta $5101                       ; sprites' tiles in pieces of 1 KB
        lda #1
        sta $5104
        lda #0
        sta $5105
        sta $5200
        sta $5130
        lda #$9E
        sta $5116
        lda #$9F
        sta $5117
        lda #$80
        sta bank
        sta $5114
        sta $5115
        lda #$0F
        sta $4015
        lda #3
        sta $5015
        lda #8
        sta $4001
        sta $4005
        lda #$30
        sta $4000
        sta $4004
        sta $400C
        sta $5000
        sta $5004
        sta $400F
        ldx #4
        lda #255
:       sta o_top,x
        dex
        bpl :-
        sta fx_top
        sta song
        sta $4008
        lda #0
        sta $400B
        lda #%10100000
        sta $2000
        cli
        jmp title

; --- 60 times a second --------------------------------------------------------------------------------------------------------------
nmi:    pha
        txa
        pha
        tya
        pha
        inc frame
        lda ready
        bne @send
        inc late                        ; the game was too slow: the same picture again
        jmp @scroll
@send:  lda #0
        sta $2003
        lda #>oam
        sta $4014
        lda #1                          ; the hero's page of tiles is in the second 256 KB
        sta $5130
        lda page
        sta $5120
        lda #0
        sta $5130
        lda #BLACK_KB | 3               ; the background's set last: the very first tiles are taken from the set written last
        sta $512B
        lda pals
        beq :+
        jsr send_colours
        jmp @bands
:       lda #%10100100                  ; down
        sta $2000
        lda jobs                        ; a new column goes into both nametables
        ora jobs+1
        ora jobs+2
        beq @halves
        lda #$55
        jsr @columns
        lda #$00
        jsr @columns
@halves:
        lda #$44                        ; both within reach, side by side
        sta $5105
        lda bstep
        cmp #1
        bne :+
        jsr upper
        jmp @bands
:       cmp #2
        bne @bands
        jsr lower
@bands: ldx #2
:       lda band_x,x
        sta shown_x,x
        dex
        bpl :-
@scroll:
        ldy table                       ; from now on the one that is shown is all there is
        lda modes,y
        sta $5105
        bit $2002
        lda #%10100000
        sta $2000
        lda shown_x
        sta $2005
        lda #0
        sta $2005
        sta line_
        lda dark
        cmp #5                          ; 5: nothing is drawn
        bcs @off
        lda #%00011000
        sta $2001
        lda #IRQ1
        sta $5203
        lda #$80
        sta $5204
        lda ready
        beq @sung
:       bit $5204                       ; until lines are drawn: banks and colours can only be written then
        bvc :-
        ldx #2
@ex:    lda jobs,x
        beq :+
        jsr send_ex
:       dex
        bpl @ex
        lda flip
        beq @sung
        jsr beast_ex
@sung:  jsr sing
        lda bank
        sta $5114
        lda ready
        beq :+
        lda #0
        sta ready
        sta flip
        sta jobs
        sta jobs+1
        sta jobs+2
        sta pals
:       pla
        tay
        pla
        tax
        pla
        rti
@off:   lda #0
        sta $2001
        sta $5204
        jmp @sung
@columns:
        sta $5105
        ldx #2
@job:   lda jobs,x
        beq :+
        jsr send_column
:       dex
        bpl @job
        rts
modes:  .byte $00, $55

irq:    pha
        txa
        pha
        bit $5204
        ldx line_
        inx
        stx line_
        lda shown_x,x
        ldx #9                          ; to the end of the line
:       dex
        bne :-
        sta $2005
        lda #0
        sta $2005
        lda #IRQ2
        sta $5203
        pla
        tax
        pla
        rti

; x: band. 9 tiles down (7 for the sky)
.macro send_col b, rows, top
        lda #$20 + (top >> 3)
        sta $2006
        lda jcol+b
        ora #(top & 7) << 5
        sta $2006
        .repeat rows, i
        lda jn+16*b+i
        sta $2007
        .endrepeat
        rts
.endmacro
.macro send_col_ex b, rows, top
        ldy jcol+b
        .repeat rows, i
        lda je+16*b+i
        sta $5C00+32*(top+i),y
        .endrepeat
        rts
.endmacro
send_column:
        cpx #1
        beq @m
        bcs @g
        send_col 0, 7, 3
@m:     send_col 1, 9, 10
@g:     send_col 2, 9, 19
send_ex:
        cpx #1
        beq @m
        bcs @g
        send_col_ex 0, 7, 3
@m:     send_col_ex 1, 9, 10
@g:     send_col_ex 2, 9, 19

send_colours:
        lda #%10100000
        sta $2000
        lda #$3F
        sta $2006
        lda #0
        sta $2006
        lda dark
        cmp #4
        bcs @black
        lsr
        ror
        ror
        ror                             ; x 32
        tax
        ldy #32
        lda mode
        bne @day
:       lda dusk,x
        sta $2007
        inx
        dey
        bne :-
        rts
@day:   lda day,x
        sta $2007
        inx
        dey
        bne @day
        rts
@black: ldy #32
        lda #$0F
:       sta $2007
        dey
        bne :-
        rts

; Half of the ceratops's next picture into the nametable that is not shown
.macro half first, rows
        lda #%10100000
        sta $2000
        lda table
        eor #1
        asl
        asl
        ora #$20
        sta i0
        ldx bnext
        lda beast_col,x
        sta i1
        .repeat rows, r
        lda i0
        ora #(BEAST_ROW+first+r) >> 3
        sta $2006
        lda i1
        ora #((BEAST_ROW+first+r) & 7) << 5
        sta $2006
        .repeat BCOLS, c
        lda bn+(first+r)*BCOLS+c
        sta $2007
        .endrepeat
        .endrepeat
        rts
.endmacro
upper:  half 0, 5
lower:  half 5, 5
beast_ex:
        ldx bshow
        ldy beast_col,x
        .repeat BROWS, r
        .repeat BCOLS, c
        lda be+r*BCOLS+c
        sta $5C00+32*(BEAST_ROW+r)+c,y
        .endrepeat
        .endrepeat
        rts

; --- sound ----------------------------------------------------------------------------------------------------------------------------
play:   lda #0                          ; x: which, y: whose
        sta f_hi,y
        lda fx_lo_table,x
        sta f_lo,y
        lda fx_hi_table,x
        sta f_hi,y
        rts

play_song:                              ; a; the one that is playing goes on
        cmp song
        beq @same
        pha
        lda #255
        sta song
        pla
        tax
        lda song_lo,x
        sta p
        lda song_hi,x
        sta p+1
        lda bank
        pha
        lda #SOUND_BANK
        sta bank
        sta $5114
        txa
        pha
        ldy #0
        lda (p),y
        sta speed
        ldx #0
:       iny
        lda (p),y
        sta c_lo,x
        sta c_from_lo,x
        iny
        lda (p),y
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
        tax
        pla
        sta bank
        sta $5114
        stx song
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

effect: lda f_hi,x
        beq @none
        sta sp_+1
        lda f_lo,x
        sta sp_
        ldy #0
        lda (sp_),y
        bpl :+
        lda #0
        sta f_hi,x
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

; ------------------------------------------------------------------------------------------------------------------------------------
.segment "GAME"
wait:   lda #1                          ; this picture is complete; until it has been sent
        sta ready
:       lda ready
        bne :-
        rts

read_keys:
        lda keys
        sta was
        lda #1
        sta $4016
        sta keys
        lsr
        sta $4016
:       lda $4016
        lsr
        rol keys
        bcc :-
        lda was
        eor #255
        and keys
        sta fresh
        rts
K_A = 128
K_B = 64
K_START = 16
K_UP = 8
K_DOWN = 4
K_LEFT = 2
K_RIGHT = 1

hide_all:
        ldx #0
        lda #255
:       sta oam,x
        inx
        inx
        inx
        inx
        bne :-
        rts

; darker and darker, or lighter and lighter, four frames a step
fade_out:
        lda #1
        bne fade
fade_in:
        lda #255
fade:   sta t2
@more:  lda dark
        clc
        adc t2
        sta dark
        lda #1
        sta pals
        ldx #4
:       txa
        pha
        lda #1
        sta pals
        jsr wait
        pla
        tax
        dex
        bne :-
        lda dark
        beq @done
        cmp #4
        bne @more
@done:  rts

screen_off:
        lda #5
        sta dark
        jsr hide_all
        lda #1
        sta pals
        jsr wait
        jsr wait
        lda #%00100000                  ; no interrupts while tables are written
        sta $2000
        lda #2                          ; the cartridge's memory for banks and colours as plain memory
        sta $5104
        rts
; black everywhere, in both nametables
clear:  lda #$20
        sta $2006
        lda #0
        sta $2006
        ldx #8
        ldy #0
        lda #BLACK_TILE
:       sta $2007
        iny
        bne :-
        dex
        bne :-
        ldx #3                          ; what the cartridge does not know the colours of yet, the first tiles, is black too
:       txa
        ora #BLACK_KB
        sta $5128,x
        dex
        bpl :-
        lda #BLACK_EX
:       sta $5C00,y
        sta $5D00,y
        sta $5E00,y
        sta $5F00,y
        iny
        bne :-
        rts
screen_on:
        lda #1
        sta $5104
        lda #4
        sta dark
        bit $2002
        lda #%10100000
        sta $2000
        rts

; --- title -------------------------------------------------------------------------------------------------------------------------
title:  jsr screen_off
        lda #$44                        ; both can be written now
        sta $5105
        jsr clear
        lda #0
        sta $5105
        sta table
        sta mode
        sta cam
        sta cam+1
        sta band_x
        sta band_x+1
        sta band_x+2
        sta again_at
        lda #TITLE_BANK
        sta $5114
        sta bank
        lda #$20
        sta $2006
        lda #$A0
        sta $2006
        lda #<TITLE
        sta p
        lda #>TITLE
        sta p+1
        lda #<(TITLE+640)
        sta q
        lda #>(TITLE+640)
        sta q+1
        lda #$A0
        sta sp_
        lda #$5C
        sta sp_+1
        ldx #2                          ; 640 = 2 x 256 + 128
        ldy #0
@copy:  lda (p),y
        sta $2007
        lda (q),y
        sta (sp_),y
        iny
        cpx #0
        bne :+
        cpy #128
        beq @there
:       cpy #0
        bne @copy
        inc p+1
        inc q+1
        inc sp_+1
        dex
        bpl @copy
@there: jsr screen_on
        music M_TITLE
        jsr fade_in
:       jsr read_keys
        jsr wait
        lda fresh
        and #K_START | K_A | K_B
        beq :-
        sound S_START, HIS
        jsr fade_out
        lda #0
        sta again_at

; --- the level ----------------------------------------------------------------------------------------------------------------------
begin:  jsr screen_off
        lda #$44
        sta $5105
        jsr clear
        lda #0
        sta $5105
        ldx #vy+1-hx                    ; hero and ceratops
        lda #0
:       sta hx,x
        dex
        bpl :-
        ldx #flip-state
:       sta state,x
        dex
        bpl :-
        sta cam
        sta cam+1
        lda #1
        sta mode
        lda #FLOOR
        sta hy+1
        lda #40
        sta hx+1
        lda again_at
        beq :+
        lda #<(CLEARING+14)
        sta hx+1
        lda #>(CLEARING+14)
        sta hx+2
        lda #>CLEARING
        sta cam+1
:       lda #B_NONE
        sta bshow
        sta bnext
        jsr bands
        ldx #2                          ; all 32 columns of each band
@band:  lda band_col,x
        sta col,x
        lda #32
        sta t2
@col:   lda t2
        clc
        adc col,x                       ; the leftmost one is masked: the one after the last has its place
        jsr fetch
        jsr put_now
        dec t2
        bne @col
        dex
        bpl @band
        jsr copy_table
        jsr screen_on
        ldx #M_PLAIN
        lda again_at
        beq :+
        ldx #M_DANGER
:       txa
        jsr play_song
        jsr hero_draw
        jsr fade_in

loop:   jsr read_keys
        lda fresh
        and #K_START
        beq :+
        jsr pause
:       jsr hero
        jsr camera
        jsr beast
        jsr beast_send
        jsr hero_draw
        jsr wait
        lda state
        cmp #2
        bne :+
        lda since
        cmp #90
        bcc loop
        jsr fade_out
        jmp begin
:       lda hx+2                        ; out of the clearing: the end of what there is
        cmp #>(CLEARING+250)
        bcc loop
        bne :+
        lda hx+1
        cmp #<(CLEARING+250)
        bcc loop
:       music M_SAFE
        jsr hide_all
        ldx #90
:       txa
        pha
        jsr wait
        pla
        tax
        dex
        bne :-
        jsr fade_out
        jmp title

pause:  jsr read_keys
        jsr wait
        lda fresh
        and #K_START
        beq pause
        rts

; --- layers --------------------------------------------------------------------------------------------------------------------------
; band_x and band_col from cam
bands:  lda cam
        sta band_x+2
        lda cam+1
        sta t0
        lda cam
        lsr t0
        ror
        sta band_x+1
        pha
        lda t0                          ; 0 or 1: dots 256 and on
        sta t1
        pla
        lsr t0
        ror
        sta band_x
        ; columns
        lsr
        lsr
        lsr
        sta band_col
        lda band_x+1
        lsr
        lsr
        lsr
        ldy t1
        beq :+
        ora #32
:       sta band_col+1
        lda cam+1
        sta t0
        lda cam
        lsr t0
        ror
        lsr t0
        ror
        lsr
        sta band_col+2
        rts

; a: column of layer x; into jn, je; jcol: where it goes
fetch:  pha
        and #31
        sta jcol,x
        pla
        sta t0
        lda #0
        sta p+1
        lda t0
        asl
        rol p+1
        asl
        rol p+1
        asl
        rol p+1
        asl
        rol p+1
        sta p
        sta q
        lda p+1
        pha
        clc
        lda p
        adc layer_nl,x
        sta p
        lda p+1
        adc layer_nh,x
        sta p+1
        clc
        lda q
        adc layer_el,x
        sta q
        pla
        adc layer_eh,x
        sta q+1
        ldy #0
        txa
        pha
        asl
        asl
        asl
        asl
        tax
:       lda (p),y
        sta jn,x
        lda (q),y
        sta je,x
        inx
        iny
        cpy #9
        bne :-
        pla
        tax
        rts
layer_nl: .byte <LS_N, <LM_N, <LG_N
layer_nh: .byte >LS_N, >LM_N, >LG_N
layer_el: .byte <LS_E, <LM_E, <LG_E
layer_eh: .byte >LS_E, >LM_E, >LG_E

put_now:                                ; while nothing is drawn
        txa
        pha
        lda #%00100100
        sta $2000
        jsr send_column
        pla
        pha
        tax
        jsr send_ex
        pla
        tax
        rts

copy_table:                             ; the second nametable is the same as the first
        lda #$44
        sta $5105
        lda #%00100000
        sta $2000
        lda #0
        sta q
        lda #$20
        sta q+1
@page:  lda q+1
        sta $2006
        lda q
        sta $2006
        lda $2007
        ldy #32
        ldx #0
:       lda $2007
        sta bn,x
        inx
        dey
        bne :-
        lda q+1
        ora #4
        sta $2006
        lda q
        sta $2006
        ldx #0
:       lda bn,x
        sta $2007
        inx
        cpx #32
        bne :-
        lda q
        clc
        adc #32
        sta q
        bcc @page
        inc q+1
        lda q+1
        cmp #$24
        bne @page
        lda #0
        sta $5105
        sta table
        rts

; The camera: ahead of him to the right; into the clearing by itself, and there it stays.
camera: lda cam+1
        cmp #>CLEARING
        bcs @stay
        sec
        lda hx+1
        sbc #<(CLEARING-16)
        lda hx+2
        sbc #>(CLEARING-16)
        bcs @in
        sec
        lda hx+1
        sbc #WAIT_RIGHT
        sta t0
        lda hx+2
        sbc #0
        sta t1
        bcs :+
        lda #0
        sta t0
        sta t1
:       sec                             ; not back again
        lda t0
        sbc cam
        tay
        lda t1
        sbc cam+1
        bcc @stay
        bne @most
        cpy #4
        bcc :+
@most:  ldy #3
:       tya
        jmp @move
@in:    lda #3
@move:  clc
        adc cam
        sta cam
        lda cam+1
        adc #0
        sta cam+1
        cmp #>CLEARING
        bcc @stay
        lda #0
        sta cam
        lda #1
        sta again_at
        music M_DANGER
@stay:  jsr bands
        ldx #2
@band:  lda band_col,x
        cmp col,x
        beq @next
        sta col,x
        clc
        adc #32
        jsr fetch
        lda #1
        sta jobs,x
@next:  dex
        bpl @band
        rts

; --- the hero ------------------------------------------------------------------------------------------------------------------------
RUN = 533                               ; 256ths of a dot, 60 times a second: five dots at 25 a second, as in the game
JUMP = 960
FALL = 45

hero:   inc since
        bne :+
        dec since
:       lda state
        cmp #2
        jeq @dead
        lda fresh
        and #K_A | K_UP
        beq :+
        lda #6                          ; a jump asked for a little too early is not forgotten
        sta buffer
:       lda #0
        sta low
        lda state
        bne @air
        lda #5
        sta coyote
        lda keys
        and #K_DOWN
        beq @speed
        lda hidden                      ; into the grass
        lsr
        bcc :+
        lda was_low
        bne :+
        sound S_RUSTLE, HIS
:       lda #1
        sta low
        sta was_low
        jsr slower
        jsr slower
        jmp @moved
@air:   lda coyote
        beq @speed
        dec coyote
@speed: lda #0
        sta was_low
        lda keys
        and #K_RIGHT
        beq :+
        lda #0
        sta left
        lda #<RUN
        ldx #>RUN
        jsr toward
        jmp @moved
:       lda keys
        and #K_LEFT
        beq :+
        lda #1
        sta left
        lda #<-RUN
        ldx #>-RUN
        jsr toward
        jmp @moved
:       lda state
        bne @moved
        jsr slower
@moved: clc
        lda hx
        adc vx
        sta hx
        lda hx+1
        adc vx+1
        sta hx+1
        lda vx+1
        bpl :+
        dec hx+2
:       bcc :+
        inc hx+2
:       jsr edge
        ; jump
        lda buffer
        beq @fall
        dec buffer
        lda coyote
        beq @fall
        lda low
        bne @fall
        lda #0
        sta buffer
        sta coyote
        sta since
        lda #1
        sta state
        lda #<-JUMP
        sta vy
        lda #>-JUMP
        sta vy+1
        sound S_JUMP, HIS
@fall:  lda state
        beq @floor
        lda keys                        ; let go early: a lower jump
        and #K_A | K_UP
        bne :+
        lda vy+1
        cmp #254
        bcs :+
        cmp #128
        bcc :+
        lda #254
        sta vy+1
:       clc
        lda vy
        adc #FALL
        sta vy
        lda vy+1
        adc #0
        sta vy+1
        clc
        lda hy
        adc vy
        sta hy
        lda hy+1
        adc vy+1
        sta hy+1
        lda vy+1
        bmi @done
        lda hy+1
        cmp #FLOOR
        bcc @done
        cmp #FLOOR+10                   ; past the edge
        bcs @deep
        jsr over_gap
        bne @done
        lda #FLOOR
        sta hy+1
        lda #0
        sta hy
        sta vy
        sta vy+1
        sta state
        sta since
        sound S_LAND, HIS
        rts
@deep:  cmp #196
        bcc @done
        jmp die
@floor: jsr over_gap
        beq @done
        lda #1
        sta state
        lda #0
        sta vy
        sta vy+1
@done:  rts
@dead:  rts

die:    lda state
        cmp #2
        beq :+
        lda #2
        sta state
        lda #0
        sta since
        sound S_SHATTER, HIS
        music M_DEATH
:       rts

edge:   lda hx+2                        ; not out of the picture on the left
        cmp cam+1
        bne :+
        lda hx+1
        sec
        sbc cam
        bcc @stop
        cmp #18
        bcs @fine
@stop:  lda cam
        clc
        adc #18
        sta hx+1
        lda cam+1
        adc #0
        sta hx+2
        lda #0
        sta vx
        sta vx+1
@fine:  rts
:       bcc @stop
        rts

over_gap:                               ; z: there is floor
        lda hx+2
        cmp #2
        bcs :+
        lsr
        lda hx+1
        ror
        tax
        lda gap,x
        rts
:       lda #0
        rts

toward: sta t0                          ; the speed asked for: vx goes there by up to 96
        stx t1
        sec
        lda t0
        sbc vx
        sta t0
        lda t1
        sbc vx+1
        sta t1
        bmi @down
        bne @up96
        lda t0
        cmp #96
        bcc @all
@up96:  lda #96
        sta t0
        lda #0
        sta t1
        beq @all
@down:  cmp #255
        bne @down96
        lda t0
        cmp #256-96
        bcs @all
@down96:
        lda #256-96
        sta t0
        lda #255
        sta t1
@all:   clc
        lda vx
        adc t0
        sta vx
        lda vx+1
        adc t1
        sta vx+1
        rts
slower: lda #0
        ldx #0
        jmp toward

; Which picture, and its sprites
hero_draw:
        lda state
        beq @floor
        cmp #2
        beq @dead
        ldx #F_JUMP                     ; off the ground
        lda since
        cmp #5
        jcc @got
        inx
        lda vy+1
        bmi :+
        inx
        cmp #1
        bcc :+
        inx
:       jmp @got
@dead:  lda since
        lsr
        lsr
        cmp #8
        bcc :+
        jmp hide_all
:       adc #F_SHATTER
        tax
        jmp @got
@floor: lda low
        beq @up
        ldx #F_CROUCH+1
        lda since
        jmp @got
@up:    lda vx
        ora vx+1
        bne @runs
        lda #0
        sta stride+1
        lda since
        cmp #7
        bcs :+
        ldx #F_JUMP+4                   ; just landed
        jmp @got
:       lda frame
        lsr
        lsr
        lsr
        lsr
        and #3
        tax                             ; F_IDLE
        jmp @got
@runs:  lda vx+1                        ; a picture for every five dots
        bpl :+
        eor #255
:       clc
        adc stride
        sta stride
        cmp #5
        bcc @same
        sbc #5
        sta stride
        ldx stride+1
        inx
        cpx #14
        bne :+
        ldx #0
:       stx stride+1
        cpx #0
        beq @step
        cpx #7
        bne @same
@step:  sound S_STEP, HIS
@same:  lda stride+1
        clc
        adc #F_RUN
        tax
@got:   stx pose
        stx page
        lda frame_bank,x
        sta bank
        sta $5114
        lda frame_lo,x
        sta p
        lda frame_hi,x
        sta p+1
        jsr hide_all
        sec                             ; where he is on the screen
        lda hx+1
        sbc cam
        sta t0
        lda #0
        sta t2
        lda hidden                      ; behind the grass
        and #1
        beq :+
        lda #$20
        sta t2
:       lda left
        beq :+
        lda t2
        ora #$40
        sta t2
:       ldy #0
        lda (p),y
        sta t1
        iny
        ldx #0
        lda frame                       ; when more than eight are side by side they take turns
        and #1
        beq @piece
        ldx #128
@piece: lda (p),y
        cmp #256-16                     ; his head is seen above the grass
        lda #0
        ror                             ; 128: a lower piece
        lsr
        lsr
        ora #$DF
        and t2
        sta i_attr
        lda (p),y
        clc
        adc hy+1
        clc
        adc #23
        sta oam,x
        iny
        lda (p),y
        sta oam+1,x
        iny
        lda (p),y
        eor i_attr
        sta oam+2,x
        iny
        lda (p),y
        bit t2
        bvc :+
        eor #255                        ; the other way round
        sec
        sbc #7
:       pha
        clc
        adc t0
        sta oam+3,x
        ror                             ; out of the picture?
        sta i_out
        pla
        eor i_out
        bpl :+
        lda #255
        sta oam,x
:       iny
        inx
        inx
        inx
        inx
        dec t1
        bne @piece
        rts

; --- the ceratops: it comes out of the distance, grazes, looks up; it charges what it sees moving -------------------------------------------
AWAY = 0
COMES = 1
GRAZES = 2
RISES = 3
WATCHES = 4
LOWERS = 5
CHARGES = 6
beast:  lda #0
        sta hidden
        lda cam+1
        cmp #>CLEARING
        bcs :+
        rts
:       lda hx+1                        ; can it see him?
        cmp #32
        bcs :+
        lda #2
        sta hidden
        bne @seen
:
        ldx low
        beq @seen
        tax
        lda hides,x
        beq @seen
        lda #1
        sta hidden
@seen:  inc btime
        ldx bstate
        lda beast_lo,x
        sta p
        lda beast_hi_,x
        sta p+1
        jmp (p)
beast_lo:  .byte <b_away, <b_comes, <b_grazes, <b_rises, <b_watches, <b_lowers, <b_charges
beast_hi_: .byte >b_away, >b_comes, >b_grazes, >b_rises, >b_watches, >b_lowers, >b_charges

b_to:   sta bstate
        lda #0
        sta btime
        rts
b_away: lda btime
        cmp #20
        bcc :+
        sound S_SNORT, ITS
        lda #COMES
        jsr b_to
        lda #B_WALK
        jmp want
:       rts
b_comes:
        lda btime
        cmp #6
        bcc :+
        ldx bnext
        cpx #B_GRAZE-1
        bcs @there
        lda #0
        sta btime
        inx
        txa
        jsr want
        lda bnext
        and #3
        bne :+
        sound S_STOMP, ITS
:       rts
@there: lda #GRAZES
        jmp b_to
b_grazes:
        lda btime
        cmp #62
        bcs :+
        lsr
        lsr
        lsr
        lsr
        and #1
        clc
        adc #B_GRAZE
        jmp want
:       sound S_SNORT, ITS
        lda #RISES
        jsr b_to
        lda #B_RISE
        jmp want
b_rises:
        lda btime
        cmp #26
        bcc :+
        lda #WATCHES
        jmp b_to
:       rts
b_watches:
        lda hidden
        bne :+
        lda state
        cmp #2
        beq :+
        lda #CHARGES
        jsr b_to
        sound S_BELLOW, ITS
        music M_CHARGE
        lda #B_CHARGE
        jmp want
:       lda btime
        cmp #100
        bcs :+
        lsr
        lsr
        lsr
        and #1
        clc
        adc #B_ALERT
        jmp want
:       lda #LOWERS
        jsr b_to
        lda #B_RISE
        jmp want
b_lowers:
        lda btime
        cmp #14
        bcc :+
        lda #GRAZES
        jmp b_to
:       rts
b_charges:
        ldx bnext
        cpx #B_NONE
        bcs @gone
        lda bstep                       ; the last one is not there yet
        bne @bite
        inx
        txa
        jsr want
        lda bnext
        and #3
        bne @bite
        sound S_STOMP, HIS
@bite:  lda bshow                       ; its horns: 52 before its middle
        cmp #B_CHARGE
        bcc @gone
        sec
        sbc #B_CHARGE-1
        asl
        asl
        asl
        sta t0
        lda #BEAST_X-46
        sec
        sbc t0
        bcc :+
        cmp hx+1
        bcs @gone
:       jmp die
@gone:  rts

want:   cmp bnext                       ; a: its next picture
        beq :+
        ldx bstep
        bne :+
        sta bnext
        lda #1
        sta bstep
        lda #0
        sta bload
:       rts

; Its tiles: first to memory, then in two halves to the nametable that is not shown, then that one is shown
beast_send:
        lda bstep
        bne :+
        rts
:       lda bload
        bne @on
        ldx bnext
        lda beast_bank,x
        sta bank
        sta $5114
        lda #0
        sta p
        sta q
        lda beast_hi,x
        sta p+1
        ldy #0
        sty bstep_hold
:       lda (p),y
        sta bn,y
        iny
        cpy #BROWS*BCOLS
        bne :-
        inc p+1
        ldy #0
:       lda (p),y
        sta be,y
        iny
        cpy #BROWS*BCOLS
        bne :-
        inc bload
        rts                             ; bstep is 1: the upper half goes with this picture
@on:    inc bstep
        lda bstep
        cmp #3
        bne :+
        lda table                       ; both halves are there
        eor #1
        sta table
        lda #1
        sta flip
        lda bnext
        sta bshow
        lda #0                          ; the next one can be prepared: this one's colours are sent before
        sta bstep
:       rts

.segment "BSS"
band_col: .res 3
bload:  .res 1
bstep_hold: .res 1
i_out:  .res 1
was_low: .res 1
i_attr: .res 1

.segment "VECTORS"
        .addr nmi, start, irq
