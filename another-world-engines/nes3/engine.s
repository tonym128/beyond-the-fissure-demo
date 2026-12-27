; Beyond the Fissure for the NES, third version. MMC5, 1 MB of program, 1 MB of tiles, 32 KB of memory in the cartridge, 16 of them used.
;
; The game's scripts run as programs of the 6502. What they draw is not drawn: it is looked up. Every picture that can come of it was made into tiles
; when the cartridge was built (pictures.py). The engine keeps what the picture should be (TL, TX) and what is on the screen (SL, SX); cells that
; differ are queued and sent, some each sixtieth of a second, while no lines are drawn; their banks and colours in the black lines above the picture.
; The hero and small things are sprites, moved 60 times a second between the 25 places a second that the scripts give them; so is the camera.
.setcpu "6502"
.macpack longbranch
ROWS_ROOM = 25
ROWS_FILM = 20
VLO = $0200
VHI = $0300
OAM = $0400
TL = $6000                      ; 25 rows of 40: what is wanted
TX = $6400
DD = $6800                      ; 128: the hero is behind it
QA = $6C00                      ; what is to be sent, 8 pages round and round: runs of address (high, low; high 0: go on in the next page), how many, tiles
QB = $7400                      ; at the same places: what goes with the tiles
task_bank = $7C00
task_lo = $7C40
task_hi = $7C80
off = $7CC0
next_bank = $7D00
next_lo = $7D40
next_hi = $7D80
off_next = $7DC0
MOSTP = 80
n_lo = $7E00                    ; pictures wanted, and those that are there
n_hi = $7E50
a_lo = $7EA0
a_hi = $7EF0
MOSTS = 20
ns_id = $7F40                   ; sprites wanted
ns_hi = $7F54
ns_x = $7F68
ns_xh = $7F7C
ns_y = $7F90
ns_yh = $7FA4
ns_f = $7FB8

.macro data_bank
        sta dbank
        sta $5114
.endmacro
.segment "ZEROPAGE"
p:      .res 2
q:      .res 2
m:      .res 2
d1:     .res 2
d2:     .res 2
tl:     .res 2
tx_:    .res 2
dd_:    .res 2
t0:     .res 1
t1:     .res 1
t2:     .res 1
t3:     .res 1
sbank:  .res 1
dbank:  .res 1
sp_save: .res 1
cur:    .res 1
part_now: .res 1
; drawing
at_x:   .res 2
at_y:   .res 2
zoom_now: .res 2
hv:     .res 1
flag:   .res 1
site:   .res 2
other:  .res 2
hl:     .res 1
hh:     .res 1
draw:   .res 1                  ; the page it is drawn on: 0, 1 (the picture), 3
pst_lo: .res 4                  ; by page: what stands still on it, and all that was drawn since
pst_hi: .res 4
pal_lo_: .res 4
pal_hi_: .res 4
np:     .res 1
nsn:    .res 1
lay_on: .res 2
; the scene
sc_lo:  .res 1                  ; the hash it was looked up for
sc_hi:  .res 1
sc_part: .res 1
sc:     .res 3                  ; its record: bank, address
sc_pic: .res 2                  ; a piece on its background
shown_sc: .res 3
mode:   .res 1                  ; 0 film, 1 room, 255 not known
quarter: .res 1
shown_mode: .res 1
na:     .res 1
film:   .res 2                  ; which of a film's pictures is there; $FFFF: none
want:   .res 2
; the queue
qh:     .res 2                  ; read by the interrupt
qt:     .res 2                  ; written by the game
qs:     .res 2                  ; where the interrupt began
lock:   .res 1                  ; the game is working with the window: the camera waits
f0_:    .res 1
f1_:    .res 1
f2_:    .res 1
n_:     .res 1
gen:    .res 1                  ; twice the mark of the cells that are done
where_: .res 1
hint:   .res 1
sent_n: .res 1
qp:     .res 2
qp2:    .res 2
; time
clock:  .res 2
due:    .res 2
ticks:  .res 2
shown:  .res 2
frame:  .res 1
; what the interrupt does
is_off: .res 1
turn_on: .res 1
i0:     .res 1
i1:     .res 1
i2:     .res 1
i3:     .res 1
i4:     .res 1
i5:     .res 1
iq:     .res 2
is_:    .res 2
sp_:    .res 3
cam:    .res 1                  ; 0 to 64
wcol:   .res 1                  ; the column at the left edge
job:    .res 1                  ; 255: none, or the column that comes in
jobat:  .res 1
pal_new: .res 1
pal_ptr: .res 3
now_pal: .res 1
hero_x: .res 2                  ; where he is shown, where he goes and came from
hero_y: .res 1
to_x:   .res 2
to_y:   .res 1
from_x: .res 2
from_y: .res 1
csn:    .res 1
slots:  .res 1
slot_new: .res 1
lit:    .res 1
lx:     .res 2
ly:     .res 1
lz:     .res 1
nlit:   .res 1
nlx:    .res 2
nly:    .res 1
nlz:    .res 1
pad:    .res 1
tapped: .res 1
rp:     .res 2
rused:  .res 2
run_over: .res 1
misses: .res 2
i_c:    .res 1
q2:     .res 1
bt:     .res 32                 ; a run of cells: tiles, and what goes with them
bx:     .res 32
pen_r:  .res 1
pen_c:  .res 1
pen_b:  .res 1
lrec:   .res 10                 ; a layer in the scene's record
left_c: .res 1
shown_pic: .res 2
s_dbank: .res 1
at_f:   .res 2
sm_:    .res 2
padn:   .res 1
.exportzp cam, shown, ticks, part_now, clock, run_over, misses, film, mode, shown_mode, hero_x, sc_lo, sc_hi, qh, qt

.segment "BSS"                  ; $0700
cs_id:  .res MOSTS
cs_hi:  .res MOSTS
cs_x:   .res MOSTS
cs_xh:  .res MOSTS
cs_y:   .res MOSTS
cs_yh:  .res MOSTS
cs_f:   .res MOSTS
slot_lo: .res 8
slot_hi: .res 8
c_lo:   .res 5
c_hi:   .res 5
c_from_lo: .res 5
c_from_hi: .res 5
c_left: .res 5
c_long: .res 5
c_note: .res 5
c_ins:  .res 5
c_age:  .res 5
song:   .res 1
speed:  .res 1
tick:   .res 1
f_lo:   .res 2
f_hi:   .res 2
f_bank: .res 2
o_vol:  .res 5
o_lo:   .res 5
o_hi:   .res 5
o_top:  .res 5
fx_vol: .res 1
fx_lo:  .res 1
fx_hi:  .res 1
fx_top: .res 1
next_palette: .res 1

.segment "SPARE"                ; the ends of the pages of maps: 24 bytes each
lay_lo: .res 16
span0_a: .res 8
.segment "SPARE2"
lay_hi: .res 16
.segment "SPARE3"
feat_x: .res 16
.segment "LOW"
left_out: .res 1
fifths: .res 1
sung:   .res 1
frame_was: .res 1
redo_n: .res 2
redo:   .res 1                  ; a column to be done again when these many bytes have been sent; 255: none
part_next: .res 1
paused: .res 1
step_:  .res 1
h_rec:  .res 3
h_tile: .res 1
h_end:  .res 1                  ; behind the hero's sprites
o_end:  .res 1                  ; behind all of them
oam_new: .res 1
oam_cam: .res 1
oam_x:  .res 1
oam_y:  .res 1
hero_i: .res 1                  ; which one is the hero; 255: none
hero_on: .res 1
last_task: .res 1
a_f:    .res MOSTP              ; it is there no more
kept_:  .res 64
n_mid:  .res 1
loading: .res 1                 ; another scene is made ready behind the picture. 1: that stays as it is; 2: the sprites' table is being written; 4: change over
l_row:  .res 1                  ; the next row of it to be sent to the page that is not seen
page_:  .res 1                  ; the page that is seen: 0 or $55
on_mode: .res 1                 ; what is seen now
on_quarter: .res 1
on_cam: .res 1
no_send: .res 1
over_:  .res 1
other_work: .res 1
busy:   .res 1
ahead:  .res 1                  ; how far the camera looks ahead in this room, chosen by camera.py; or 0
lead:   .res 1                  ; where it looks now: 0 to the left, 2*ahead to the right
lead_to: .res 1                 ; the side it looks to: 1 is left, as he faces
lead_n: .res 1                  ; for how long he has faced the other way
mid:    .res 1
choice: .res 1
feat_y: .res 16
feat_s: .res 16
.segment "SPAN0"
span0:  .res 25                 ; the light on the screen: first column of each row, and the one after the last
span1:  .res 25

.export put_at, draw_vv, draw_vi, draw_iv, draw_ii, zoom_var, zoom_is, in_0, in_byte, in_var, in_add, if_0, if_is, if_less, if_over, set_word, add_1, sub_1, down, add_byte, add_word, sub_byte, add_var, sub_var, and_byte, and_word, or_word, shift_left, shift_right, task_at
.export next_palette, off_next, far_jump, far_call, pause, end, tasks, page, fill, copy, show, play, load, next_lo, next_hi, next_bank
.exportzp t0

.segment "TABLES"
.include "data.inc"
row_lo: .repeat 25, i
        .byte <(i*40)
        .endrepeat
row_hi: .repeat 25, i
        .byte >(i*40)
        .endrepeat
nt_lo:  .repeat 30, i
        .byte <(i*32)
        .endrepeat
nt_hi:  .repeat 30, i
        .byte $20 + >(i*32)
        .endrepeat

.segment "CODE"
.include "vm.s"

; --- drawing: what the script calls. Behind the call: x and y, flags, the place's number ------------------------------------------------
.macro from_var to
        lda (p),y
        iny
        tax
        lda VLO,x
        sta to
        lda VHI,x
        sta to+1
.endmacro
.macro from_byte to
        lda (p),y
        sta to
        iny
        lda (p),y
        sta to+1
        iny
.endmacro
draw_vv: jsr args
        from_var at_x
        from_var at_y
        lda #3
        bne drawn
draw_vi: jsr args
        from_var at_x
        from_byte at_y
        lda #1
        bne drawn
draw_iv: jsr args
        from_byte at_x
        from_var at_y
        lda #2
        bne drawn
draw_ii: jsr args
        from_byte at_x
        from_byte at_y
        lda #0
        beq drawn
put_at: jsr args
        lda #0
drawn:  ora hv
        sta hv
        ldx #0
:       lda (p),y
        sta flag,x
        iny
        inx
        cpx #3
        bne :-
        dey
        tya
        clc
        adc p
        tax
        lda p+1
        adc #0
        pha
        txa
        pha
        jsr note_down
        lda #0
        sta hv
        rts
zoom_var:
        lda VLO,x
        sta zoom_now
        lda VHI,x
        sta zoom_now+1
        lda #4
        sta hv
        rts
zoom_is: rts

.macro mixb
        eor hl
        tax
        lda crc_lo,x
        eor hh
        sta hl
        lda crc_hi,x
        sta hh
.endmacro
mix:    lda site
        mixb
        lda site+1
        mixb
        lda hv
        beq @done
        lsr
        bcc :+
        lda at_x
        mixb
        lda at_x+1
        mixb
:       lda hv
        and #2
        beq :+
        lda at_y
        mixb
        lda at_y+1
        mixb
:       lda hv
        and #4
        beq @done
        lda zoom_now
        mixb
        lda zoom_now+1
        mixb
@done:  rts

nothing_on:                     ; x: page. Nothing drawn since
        lda #$FF
        sta pal_lo_,x
        sta pal_hi_,x
        cpx #1
        bne :+
        lda #0
        sta np
        sta nsn
        sta n_mid
        sta lay_on
        sta lay_on+1
        sta nlit
:       rts

note_down:
        ldx draw
        bit flag                ; 64: it hides all that was there
        bvc :+
        lda #0
        sta pst_lo,x
        sta pst_hi,x
        jsr nothing_on
        cpx #1
        bne :+
        jsr scene_of
        ldx #1
:       cpx #1
        beq @picture
        lda pst_lo,x
        sta hl
        lda pst_hi,x
        sta hh
        jsr mix
        ldx draw
        lda hl
        sta pst_lo,x
        lda hh
        sta pst_hi,x
        rts
@picture:
        lda mode
        cmp #1
        beq @room
        lda pal_lo_+1
        sta hl
        lda pal_hi_+1
        sta hh
        jsr mix
        lda hl
        sta pal_lo_+1
        lda hh
        sta pal_hi_+1
        rts
@room:  lda flag
        bpl :+
        sta n_mid               ; words over the whole width: the camera goes to the middle
:       and #31
        cmp #16
        jcc layer
        cmp #21
        jeq stamp
        cmp #18
        jeq small
        cmp #17
        jeq sprite
        cmp #19
        beq light
        rts
light:  lda #1
        sta nlit
        lda at_x
        sta nlx
        lda at_x+1
        sta nlx+1
        lda at_y
        sta nly
        lda zoom_now
        sta nlz
        rts
thing:  lda sc_things           ; what this scene has for the place: x low, a high. A table of tables of 16
        data_bank
        lda site
        and #$0F
        asl
        sta t0
        lda site+1
        sta q+1
        lda site
        lsr q+1
        ror
        lsr q+1
        ror
        lsr q+1
        ror
        lsr q+1
        ror
        clc
        adc sc_things+1
        sta q
        lda q+1
        adc sc_things+2
        sta q+1
        ldy #0
        lda (q),y
        beq @none
        sta q+1                 ; x 32
        lda #0
        lsr q+1
        ror
        lsr q+1
        ror
        lsr q+1
        ror
        ora t0
        clc
        adc sc_things+1
        sta q
        lda q+1
        adc sc_things+2
        sta q+1
        lda (q),y
        tax
        iny
        lda (q),y
        rts
@none:  tax
        rts
stamp:  jsr thing
        sta t0
        txa
        ora t0
        beq @none
        ldy np
        cpy #MOSTP
        bcs @none
        txa
        sta n_lo,y
        lda t0
        sta n_hi,y
        inc np
@none:  rts
layer:  tax
        lda #0
        cpx #8
        rol
        tay                     ; which half
        lda bits,x
        and lay_on,y
        bne @on
        lda bits,x
        ora lay_on,y
        sta lay_on,y
        lda #$FF
        sta lay_lo,x
        sta lay_hi,x
        ldy np
        cpy #MOSTP
        bcs @none2
        txa
        sta n_lo,y
        lda #$80
        sta n_hi,y
        inc np
@on:    lda lay_lo,x
        sta hl
        lda lay_hi,x
        sta hh
        stx t3
        jsr mix
        ldx t3
        lda hl
        sta lay_lo,x
        lda hh
        sta lay_hi,x
        lda flag
        and #32
        beq @none2
        clc                     ; where it is
        lda at_x
        adc #128
        sta t0
        lda at_x+1
        adc #0
        lsr
        ror t0
        lda t0
        sta feat_x,x
        lda at_y
        clc
        adc #28
        sta feat_y,x
        lda site
        sta feat_s,x
@none2: rts
bits:   .byte 1, 2, 4, 8, 16, 32, 64, 128, 1, 2, 4, 8, 16, 32, 64, 128
small:  jsr thing
        sta other+1
        stx other
        lda #0
        beq add_sprite
sprite: jsr thing
        sta other+1
        stx other
        lda #1
add_sprite:
        sta t0
        lda other
        ora other+1
        beq @no
        ldx nsn
        cpx #MOSTS
        bcs @no
        lda other
        sta ns_id,x
        lda other+1
        sta ns_hi,x
        lda at_x
        sta ns_x,x
        lda at_x+1
        sta ns_xh,x
        lda at_y
        sta ns_y,x
        lda at_y+1
        sta ns_yh,x
        lda t0
        sta ns_f,x
        inc nsn
@no:    rts

; --- pages ------------------------------------------------------------------------------------------------------------------------------
page_of:                        ; a: the game's page; 0, 1, 3
        cmp #3
        beq @same
        cmp #1
        beq @same
        cmp #2
        beq @pic
        cmp #$FE
        bcs @pic
        lda #0
@same:  rts
@pic:   lda #1
        rts
page:   jsr page_of
        sta draw
        rts
fill:   stx t1                  ; a: page, x: colour
        jsr page_of
        tax
        lda t1
        and #15
        sta pst_lo,x
        lda #0
        sta pst_hi,x
        jsr nothing_on
        cpx #1
        jeq scene_of
        rts
copy:   stx t1                  ; a: from, x: to
        sta t0
        cmp #$FE
        bcs @plain
        and #$BF
        bpl @plain2
        and #3
        jsr page_of
        sta t0
        lda t1
        jsr page_of
        cmp t0
        beq @no
        tax
        ldy t0
        jsr @over
        cpx #1
        bne @no
        ; moved up or down
        lda pal_lo_+1
        sta hl
        lda pal_hi_+1
        sta hh
        lda VLO+$F9
        mixb
        lda VHI+$F9
        mixb
        lda hl
        sta pal_lo_+1
        lda hh
        sta pal_hi_+1
@no:    rts
@plain2: sta t0
@plain: lda t0
        jsr page_of
        sta t0
        lda t1
        jsr page_of
        cmp t0
        beq @no
        tax
        ldy t0
@over:  jsr nothing_on
        lda pst_lo,y
        sta pst_lo,x
        lda pst_hi,y
        sta pst_hi,x
        lda pal_lo_,y
        sta pal_lo_,x
        lda pal_hi_,y
        sta pal_hi_,x
        cpx #1
        bne @no
        jsr scene_of
        ldx #1
        rts

; Which scene it is, by what stands still
scene_of:
        lda pst_lo+1
        cmp sc_lo
        bne @look
        lda pst_hi+1
        cmp sc_hi
        bne @look
        lda part_now
        cmp sc_part
        bne @look
        rts
@look:  lda pst_lo+1
        sta sc_lo
        lda pst_hi+1
        sta sc_hi
        ldy part_now
        sty sc_part
        cpy #9
        bne :+
        ldy #8
:       lda part_scenes_bank,y
        data_bank
        lda part_scenes_lo,y
        sta q
        lda part_scenes_hi,y
        sta q+1
        ldy #0
        lda (q),y
        tax
        inc q
        bne @one
        inc q+1
@one:   lda (q),y               ; y is 0
        cmp sc_lo
        bne @next
        iny
        lda (q),y
        dey
        cmp sc_hi
        beq @found
@next:  lda q
        clc
        adc #7
        sta q
        bcc :+
        inc q+1
:       dex
        bne @one
        lda #255
        sta mode
        rts
@found: ldy #2
:       lda (q),y
        sta sc-2,y              ; the record, and the piece that lies behind it in memory
        iny
        cpy #7
        bne :-
        lda sc
        data_bank
        ldy #0
:       lda (sc+1),y
        sta head,y
        iny
        cpy #18
        bne :-
        lda head
        sta mode
        rts
.segment "LOW"
head:   .res 2                  ; mode, quarter
sc_base: .res 3                  ; the third is how far the camera looks ahead
sc_pal: .res 3
sc_things:                      ; a room's
sc_n:   .res 2                  ; a film's: how many keys
        .res 1
sc_mask:                        ; a room's
        .res 3
sc_light: .res 1
sc_layers: .res 1
        .res 4
.segment "CODE"

; --- a picture is to be seen --------------------------------------------------------------------------------------------------------------
show:   ldx #0
        stx VLO+$F7
        stx VHI+$F7
        jsr page_of
        cmp #1
        beq :+
        ldx #1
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
        inc shown
        bne :+
        inc shown+1
:       jsr lateness
        bmi @wait
        bne @late
        cmp #4
        bcc @go
@late:  lda left_out            ; too late: this one is left out
        cmp #4
        bcs @reset
        inc left_out
        rts
@reset: sei                     ; and too far behind to catch up
        lda clock
        sta due
        lda clock+1
        sta due+1
        cli
@go:    lda #0
        sta left_out
        jmp commit
@wait:  jsr lateness
        bmi @wait
        jmp @go
lateness:
        sei
        lda clock
        ldx clock+1
        cli
        sec
        sbc due
        sta t0
        txa
        sbc due+1
        php
        tax
        lda t0
        plp
        rts                     ; a: low; n and z of the high half

commit: lda mode
        cmp #255
        bne :+
        rts
:       lda sc                  ; another scene?
        cmp shown_sc
        bne @new
        lda sc+1
        cmp shown_sc+1
        bne @new
        lda sc+2
        cmp shown_sc+2
        beq @same
@new:   jsr begin_scene
        jsr colours
        jsr resolve
        jsr compose
        jsr sprites_over
        jmp finish_scene
@same:  jsr colours
        jsr sprites_over
        jsr resolve
        jmp compose

colours:
        lda next_palette
        cmp #255
        beq :+
        and #31
        sta now_pal
        lda #255
        sta next_palette
        jmp @set
:       lda pal_new
        bne @set
        rts
@set:   lda sc_pal              ; its number, in the scene's list
        data_bank
        lda sc_pal+1
        sta q
        lda sc_pal+2
        sta q+1
        lda now_pal
        asl
        tay
        lda (q),y
        sta q2
        iny
        lda (q),y
        sta q+1
        lda q2                  ; x 24
        asl
        rol q+1
        asl
        rol q+1
        asl
        rol q+1
        sta q
        ldx q+1
        asl
        rol q+1
        clc
        adc q
        sta q
        txa
        adc q+1
        ora #$80
        sei
        sta pal_ptr+2
        lda q
        sta pal_ptr+1
        lda #COLOURS
        sta pal_ptr
        lda #1
        sta pal_new
        cli
        rts

; the sprites that are wanted become those that are shown; the light too
sprites_over:
        lda n_mid
        sta mid
        lda #0
        sta t0
        ldx nsn
        lda #1                  ; (the interrupt leaves the sprites as they are meanwhile)
        sta busy
        stx csn
        dex
        bmi @none
:       lda ns_id,x
        sta cs_id,x
        lda ns_hi,x
        sta cs_hi,x
        lda ns_x,x
        sta cs_x,x
        lda ns_xh,x
        sta cs_xh,x
        lda ns_y,x
        sta cs_y,x
        lda ns_yh,x
        sta cs_yh,x
        lda ns_f,x
        sta cs_f,x
        beq :+
        stx t1
        inc t0
:       dex
        bpl :--
@none:  lda #1
        sta oam_new
        lda #255
        sta hero_i
        lda t0
        bne :+
        sta hero_on
        lsr busy
        jmp @light
:       lda t1
        sta hero_i
        ldx t1                  ; the hero: from where he is seen to where he should be
        ldy hero_on
        lda cs_x,x
        sta to_x
        lda cs_xh,x
        sta to_x+1
        lda cs_y,x
        sta to_y
        lda #0
        sta step_
        lda #1
        sta hero_on
        cpy #0
        beq @snap
        sec                     ; a jump of the picture?
        lda to_x
        sbc hero_x
        tay
        lda to_x+1
        sbc hero_x+1
        beq :+
        cmp #255
        bne @snap
        cpy #256-24
        bcs @near
        bcc @snap
:       cpy #24
        bcs @snap
@near:  lda hero_x
        sta from_x
        lda hero_x+1
        sta from_x+1
        lda hero_y
        sta from_y
        lsr busy
        jmp @light
@snap:  lda to_x
        sta hero_x
        sta from_x
        lda to_x+1
        sta hero_x+1
        sta from_x+1
        lda to_y
        sta hero_y
        sta from_y
        lda #3
        sta step_
        lsr busy
@light: lda nlit
        bne :+
        lda lit
        bne @dark
        rts
@dark:  lda #0
        sta nlz
:       jmp shine

; The light: rows from span0 to span1; what comes in or goes out is sent again
shine:  lda nlit
        sta lit
        lda nlz                 ; its table
        clc
        adc #2
        lsr
        lsr
        cmp #17
        bcc :+
        lda #16
:       sta t0                  ; x 24
        asl
        adc t0
        sta t0
        lda #0
        sta q+1
        lda t0
        asl
        rol q+1
        asl
        rol q+1
        asl
        rol q+1
        clc
        adc #<light_wide
        sta q
        lda q+1
        adc #>light_wide
        sta q+1
        ldx #0
@row:   txa                     ; how far from its middle
        asl
        asl
        asl
        clc
        adc #4
        sec
        sbc nly
        bcs :+
        eor #255
        adc #1
:       lsr
        lsr
        tay
        lda #0
        cpy #24
        bcs @has
        lda (q),y
@has:   ldy nlit
        bne :+
        lda #0
:       cmp #4
        bcs :+
        lda #0
        sta t1
        sta t2
        beq @compare
:       sta t3
        lda nlx                 ; first column, and the one after the last
        sec
        sbc t3
        sta t0
        lda nlx+1
        sbc #0
        bmi @zero
        lsr
        lda t0
        ror
        lsr
        lsr
        jmp :+
@zero:  lda #0
:       sta t1
        clc
        lda nlx
        adc t3
        sta t0
        lda nlx+1
        adc #0
        lsr
        lda t0
        ror
        lsr
        lsr
        cmp #40
        bcc :+
        lda #40
:       sta t2
@compare:
        lda span0,x
        sta t3
        lda span1,x
        pha
        lda t1
        sei
        sta span0,x
        lda t2
        sta span1,x
        cli
        ; what differs: from the smaller first to the larger first, and the same for the ends
        ldy t1
        lda t3
        jsr between
        pla
        ldy t2
        jsr between
        inx
        cpx #25
        jne @row
        rts
between: sty t0                 ; the cells of row x from the smaller of a and t0 to the larger, without that, are sent
        cmp t0
        beq @no
        bcc :+
        ldy t0
        sta t0
        tya
:       sta f0_
        lda t0
        sta f1_
        stx t2
        lda #0
        sta m
        jsr run_at
        jsr send_run
        ldx t2
@no:    rts

; Cells f0_ to f1_ (without that) of the run at row t2, column m, are to be sent as the map has them. tl, tx_: the run
send_run:
        lda no_send
        bne @no
        lda f1_
        sta f2_
        lda #1
        sta lock
        lda shown_mode
        beq @last
        lda m                   ; the window: columns wcol + 1 to wcol + 32
        clc
        adc f1_
        sec
        sbc wcol
        bcc @out
        cmp #2
        bcc @out                ; all left of it
        cmp #34
        bcc :+
        lda wcol                ; it goes on to the right of it
        adc #32                 ; (c is set)
        sec
        sbc m
        bcc @out
        sta f2_
:       lda m
        clc
        adc f0_
        cmp wcol
        beq :+
        bcs :++
:       lda wcol
        sec
        sbc m
        clc
        adc #1
        sta f0_
:       lda f0_
        cmp f2_
        bcs @out
        ; the screen's columns begin again at 32
        lda m
        clc
        adc f0_
        cmp #32
        bcs @last
        lda m
        clc
        adc f2_
        cmp #33
        bcc @last
        lda f2_
        pha
        lda #32
        sbc m                   ; (c is set)
        sta f2_
        pha
        jsr put_run
        pla
        sta f0_
        pla
        sta f2_
@last:  jsr put_run
@out:   lda #0
        sta lock
@no:    rts

put_run: sei                    ; f0_ to f2_. Is there room?
        lda qh
        sec
        sbc qt
        tax
        lda qh+1
        sbc qt+1
        cli
        and #7
        bne :+
        cpx #0
        beq :+                  ; (empty)
        cpx #90
        bcc put_run
:       lda f2_
        sec
        sbc f0_
        sta n_
        clc
        adc #3
        clc
        adc qt
        bcc @fits
        lda #0                  ; the next page
        tay
        sta (qt),y
        lda qt+1
        clc
        adc #1
        cmp #>QB
        bne :+
        lda #>QA
:       sei
        sta qt+1
        sty qt
        cli
        jmp put_run
@fits:  pha                     ; its new end
        lda shown_mode
        bne :+
        lda #2
        .byte $2C
:       lda #0
        clc
        adc t2
        tax
        ldy #0
        lda nt_hi+3,x
        sta (qt),y
        lda m
        clc
        adc f0_
        and #31
        ora nt_lo+3,x
        iny
        sta (qt),y
        lda n_
        iny
        sta (qt),y
        lda qt                  ; so that one index does for all
        clc
        adc #3
        sec
        sbc f0_
        sta qp
        sta qp2
        lda qt+1
        sbc #0
        sta qp+1
        clc
        adc #>(QB-QA)
        sta qp2+1
        ldy f0_
:       lda (tl),y
        sta (qp),y
        lda (tx_),y
        sta (qp2),y
        iny
        cpy f2_
        bne :-
        lda lit
        beq @dark
        ldx t2
        ldy f0_
:       tya
        clc
        adc m
        cmp span0,x
        bcc @not
        cmp span1,x
        bcs @not
        lda (qp2),y
        ora #$80
        sta (qp2),y
@not:   iny
        cpy f2_
        bne :-
@dark:  pla
        sta qt
        rts

; --- what is to be seen, as numbers of pictures -------------------------------------------------------------------------------------------
resolve:
        lda mode
        bne @room
        jmp resolve_film
@room:  ldx #0
@one:   cpx np
        bcs @done
        lda n_hi,x
        bpl @next
        stx t3
        lda n_lo,x
        jsr find_layer
        ldx t3
        lda q
        sta n_lo,x
        lda q+1
        sta n_hi,x
@next:  inx
        bne @one
@done:  rts

find_layer:                     ; a: which layer; q: its picture
        sta t0
        tax
        lda lay_lo,x
        sta hl
        lda lay_hi,x
        sta hh
        lda sc
        data_bank
        lda sc+1                ; its entry in the scene's record, 10 bytes each from the 16th on
        clc
        adc #16
        sta p
        lda sc+2
        adc #0
        sta p+1
        ldx sc_layers
        beq @nothing
@find:  ldy #0
        lda (p),y
        cmp t0
        beq @got
        lda p
        clc
        adc #10
        sta p
        bcc :+
        inc p+1
:       dex
        bne @find
@nothing:
        lda #0
        sta q
        sta q+1
        rts
@got:   ldy #1
:       lda (p),y
        sta lrec-1,y
        iny
        cpy #10
        bne :-
        lda lrec+2
        data_bank
        jsr search
        bcc :+
        rts
:       inc misses              ; not seen before: the one that is nearest
        bne :+
        inc misses+1
:       ldx t0
        lda feat_x,x
        sta hl
        lda feat_y,x
        sta hh
        lda feat_s,x
        sta t1
        lda lrec+6
        data_bank
        lda lrec+7
        sta p
        lda lrec+8
        sta p+1
        lda #255
        sta t2
        ldx lrec+5
@near:  ldy #0
        lda (p),y
        sec
        sbc hl
        bcs :+
        eor #255
        adc #1
:       sta t0
        iny
        lda (p),y
        sec
        sbc hh
        bcs :+
        eor #255
        adc #1
:       lsr
        clc
        adc t0
        bcs @far
        iny
        pha
        lda (p),y
        cmp t1
        beq :+
        pla
        clc
        adc #3
        bcs @far
        pha
:       pla
        cmp t2
        bcs @far
        sta t2
        iny
        lda (p),y
        sta q
        iny
        lda (p),y
        sta q+1
@far:   lda p
        clc
        adc #5
        sta p
        bcc :+
        inc p+1
:       dex
        bne @near
        rts

search:                         ; hl, hh in lrec: how many (2), bank, address (2); entries of 4 bytes in order. c: found, q is what lies there
        lda #0
        sta d1
        sta d1+1
        lda lrec
        sta d2
        lda lrec+1
        sta d2+1
@half:  lda d1
        cmp d2
        bne :+
        lda d1+1
        cmp d2+1
        beq @no
:       clc
        lda d1
        adc d2
        sta q
        lda d1+1
        adc d2+1
        lsr
        sta q+1
        sta m+1
        ror q
        lda q
        sta m
        asl q
        rol q+1
        asl q
        rol q+1
        clc
        lda q
        adc lrec+3
        sta q
        lda q+1
        adc lrec+4
        sta q+1
        ldy #1
        lda (q),y
        cmp hh
        bne :+
        dey
        lda (q),y
        cmp hl
        beq @yes
:       bcs @lower
        lda m                   ; behind it
        adc #1
        sta d1
        lda m+1
        adc #0
        sta d1+1
        jmp @half
@lower: lda m
        sta d2
        lda m+1
        sta d2+1
        jmp @half
@no:    clc
        rts
@yes:   ldy #2
        lda (q),y
        tax
        iny
        lda (q),y
        sta q+1
        stx q
        sec
        rts

resolve_film:
        lda pal_lo_+1
        sta hl
        lda pal_hi_+1
        sta hh
        ldx #4
:       lda sc_n,x
        sta lrec,x
        dex
        bpl :-
        lda lrec+2
        data_bank
        jsr search
        bcs :+
        inc misses
        bne :++
        inc misses+1
        jmp :++
:       lda q
        sta want
        lda q+1
        sta want+1
        rts
:       lda film                ; as it is
        sta want
        lda film+1
        sta want+1
        rts

; --- the pictures become cells --------------------------------------------------------------------------------------------------------------
compose:
        lda mode
        jeq compose_film
        ; the same as before?
        lda np
        cmp na
        bne @change
        tax
        beq @still
:       dex
        lda n_lo,x
        cmp a_lo,x
        bne @change
        lda n_hi,x
        cmp a_hi,x
        bne @change
        txa
        bne :-
@still: lda sc_pic
        cmp shown_pic
        bne @change
        lda sc_pic+1
        cmp shown_pic+1
        bne @change
        rts
@change:
        lda no_send
        bne :+
        lda np                  ; very many pieces: every other time will do
        clc
        adc na
        cmp #76
        bcc @few
        lda left_c
        bne @few
        inc left_c
        rts
@few:   jsr waiting             ; much is waiting to be sent: later
        bcc :+
        lda left_c
        cmp #3
        bcs :+
        inc left_c
        rts
:       lda #0
        sta left_c
        sta where_
        jsr next_gen
        ; where something changes: eighths of the picture
        ldx np                  ; what is wanted, by the low six bits
        ldy #0
        jsr sieve
        lda np                  ; (both lists are in the same order: look first beside the last one that was found)
        sta hint
        ldx na                  ; what is there no more
        beq @news
@old:   dex
        ldy hint
        beq :+
        dey
        lda a_lo,x
        cmp n_lo,y
        bne :+
        lda a_hi,x
        cmp n_hi,y
        bne :+
        sty hint
        lda #0
        sta a_f,x
        txa
        bne @old
        beq @news
:       lda a_lo,x
        and #63
        tay
        lda kept_,y
        beq @gone
        lda a_lo,x
        ldy np
        beq @gone
@seek:  dey
        bmi @gone
        cmp n_lo,y
        bne @seek
        lda a_hi,x
        cmp n_hi,y
        beq @keep
        lda a_lo,x
        jmp @seek
@keep:  sty hint
        jmp @kept
@gone:  lda #1
        .byte $2C
@kept:  lda #0
        sta a_f,x
        beq :+
        lda a_lo,x
        ldy a_hi,x
        jsr whereabouts
:       txa
        bne @old
@news:  ldx na
        ldy #1
        jsr sieve
        lda na
        sta hint
        ldx np
        beq @piece
@new:   dex
        ldy hint
        beq :+
        dey
        lda n_lo,x
        cmp a_lo,y
        bne :+
        lda n_hi,x
        cmp a_hi,y
        bne :+
        sty hint
        txa
        bne @new
        beq @piece
:       lda n_lo,x
        and #63
        tay
        lda kept_,y
        beq @fresh
        lda n_lo,x
        ldy na
        beq @fresh
@seek2: dey
        bmi @fresh
        cmp a_lo,y
        bne @seek2
        lda n_hi,x
        cmp a_hi,y
        beq @same_
        lda n_lo,x
        jmp @seek2
@same_: sty hint
        jmp @known
@fresh: lda n_lo,x
        ldy n_hi,x
        jsr whereabouts
@known: txa
        bne @new
@piece: lda sc_pic              ; the piece on the background
        cmp shown_pic
        bne :+
        lda sc_pic+1
        cmp shown_pic+1
        beq @from_top
:       lda sc_pic
        ldy sc_pic+1
        jsr whereabouts
        lda shown_pic
        ldy shown_pic+1
        jsr whereabouts
        ; from the last to the first: the uppermost gets a cell, the others leave it
@from_top:
        ldx np
        beq @under
@put:   dex
        stx t3
        lda n_hi,x
        tay
        lda n_lo,x
        jsr mask_of_picture
        and where_
        beq :+
        ldx t3
        lda n_lo,x
        pha
        lda n_hi,x
        tax
        pla
        jsr there
:       ldx t3
        bne @put
@under: lda sc_pic
        ldx sc_pic+1
        jsr there
        ; and where nothing is now, the background is seen
        ldx na
        beq @last
@off:   dex
        stx t3
        lda a_f,x
        beq :+
        lda a_lo,x
        pha
        lda a_hi,x
        tax
        pla
        jsr away
:       ldx t3
        bne @off
@last:  lda shown_pic
        cmp sc_pic
        bne :+
        lda shown_pic+1
        cmp sc_pic+1
        beq :++
:       lda shown_pic
        ldx shown_pic+1
        jsr away
:       lda sc_pic
        sta shown_pic
        lda sc_pic+1
        sta shown_pic+1
        ldx np
        stx na
        beq :++
:       dex
        lda n_lo,x
        sta a_lo,x
        lda n_hi,x
        sta a_hi,x
        txa
        bne :-
:       rts
sieve:                          ; x: how many, y: 0 of those that are wanted, 1 of those that are there
        sty hint
        ldy #63
        lda #0
:       sta kept_,y
        dey
        bpl :-
:       dex
        bmi @done
        lda n_lo,x
        ldy hint
        beq :+
        lda a_lo,x
:       and #63
        tay
        lda #1
        sta kept_,y
        bne :--
@done:  rts
whereabouts:                    ; picture a, y; x stays
        jsr mask_of_picture
        ora where_
        sta where_
        rts
mask_of_picture:                ; a, y: which eighths of the picture it touches. x stays
        sta p
        tya
        lsr
        lsr
        lsr
        clc
        adc #PICTURES
        data_bank
        tya
        and #7
        sta p+1
        asl p
        rol p+1
        asl p
        rol p+1
        lda p+1
        ora #$80
        sta p+1
        ldy #3
        lda (p),y
        rts
next_gen:                       ; a new mark for cells that are done
        lda gen
        clc
        adc #2
        sta gen
        bne @ok
        lda #2
        sta gen
        ldx #0
:       lda DD,x
        and #$80
        sta DD,x
        lda DD+$100,x
        and #$80
        sta DD+$100,x
        lda DD+$200,x
        and #$80
        sta DD+$200,x
        lda DD+$300-24,x
        and #$80
        sta DD+$300-24,x
        inx
        bne :-
@ok:    rts

waiting:                        ; c: much is waiting to be sent
        sei
        lda qt
        sec
        sbc qh
        tax
        lda qt+1
        sbc qh+1
        cli
        and #7
        cmp #1
        bcs :+
        cpx #150
:       rts

find_picture:                   ; a: low, x: high; to p, and its bank
        sta p
        txa
        lsr
        lsr
        lsr
        clc
        adc #PICTURES
        data_bank
        txa
        and #7
        sta p+1
        asl p
        rol p+1
        asl p
        rol p+1
        lda p+1
        ora #$80
        sta p+1
        ldy #0
        lda (p),y
        pha
        iny
        lda (p),y
        tax
        iny
        lda (p),y
        sta p+1
        stx p
        pla
        data_bank
        rts

; A picture's next run of cells: t2, m: row and column, t0: how many, bt, bx: what they are. c: there are no more
first_run:
        lda #0
        sta pen_r
        sta pen_c
next_run:
        ldy #0
        lda (p),y
        iny
        tax
        and #31
        sta t0
        txa
        lsr
        lsr
        lsr
        lsr
        lsr
        cmp #6
        bcc @cells
        beq @bank
        ldx t0                  ; the pen goes on
        beq @to
        txa
        clc
        adc pen_c
        cmp #40
        bcc :+
        sbc #40
        inc pen_r
:       sta pen_c
        jmp @again
@to:    lda (p),y
        iny
        sta pen_r
        lda (p),y
        iny
        sta pen_c
@again: jsr @past
        jmp next_run
@bank:  lda t0
        bne @end
        lda (p),y
        iny
        sta pen_b
        bne @again
        beq @again
@end:   sec
        rts
@past:  tya
        clc
        adc p
        sta p
        bcc :+
        inc p+1
:       rts
@cells: inc t0
        ldx #0
        cmp #4
        bcs @sets
        cmp #1
        beq @alike
        cmp #2
        beq @follow
        sta d1                  ; 0, 3: their tiles
:       lda (p),y
        iny
        sta bt,x
        inx
        cpx t0
        bne :-
        ldx #0
        lda d1
        bne @one
:       lda (p),y
        iny
        sta bx,x
        inx
        cpx t0
        bne :-
        beq @done
@one:   lda (p),y               ; the same goes with all
        iny
:       sta bx,x
        inx
        cpx t0
        bne :-
@done:  jsr @past
        lda pen_r
        sta t2
        lda pen_c
        sta m
        clc
        adc t0
        cmp #40
        bcc :+
        lda #0
        inc pen_r
:       sta pen_c
        clc
        rts
@alike: lda (p),y
        iny
:       sta bt,x
        inx
        cpx t0
        bne :-
        ldx #0
        beq @one
@follow: lda (p),y
        iny
        clc
:       sta bt,x
        adc #1                  ; (within one bank)
        inx
        cpx t0
        bne :-
        ldx #0
        beq @one
@sets:  bne @sfollow
:       lda (p),y
        iny
        sta bt,x
        inx
        cpx t0
        bne :-
        beq @colours
@sfollow:
        lda (p),y
        iny
        clc
:       sta bt,x
        adc #1
        inx
        cpx t0
        bne :-
@colours:
        ldx #0
@four:  lda (p),y
        iny
        sta d1
@cell:  lda #0
        lsr d1
        ror
        lsr d1
        ror
        ora pen_b
        sta bx,x
        inx
        cpx t0
        beq @done
        txa
        and #3
        bne @cell
        beq @four

run_at: ldx t2                  ; tl, tx_, dd_: where the run goes
        lda m
        clc
        adc row_lo,x
        sta tl
        sta tx_
        sta dd_
        lda row_hi,x
        adc #>TL
        sta tl+1
        adc #>(TX-TL)
        sta tx_+1
        adc #>(DD-TX)
        sta dd_+1
        rts

there:  tay                     ; picture a, x is put into the map
        bne :+
        cpx #0
        beq @none
:       jsr find_picture
        jsr first_run
        bcs @none
@run:   jsr run_at
        ldy #0
        lda #255
        sta f0_
@cell:  lda (dd_),y             ; something above it is there already?
        asl
        cmp gen
        beq @done
        lda gen                 ; (c: more than the mark was, so not the bit: again)
        lsr
        sta d1
        lda (dd_),y
        and #$80
        ora d1
        sta (dd_),y
        lda bt,y
        cmp (tl),y
        bne @other
        lda bx,y
        cmp (tx_),y
        bne @other
@done:  iny
        cpy t0
        bne @cell
        lda f0_
        bmi :+
        jsr send_run
:       jsr next_run
        bcc @run
@none:  rts
@other: lda bt,y
        sta (tl),y
        lda bx,y
        sta (tx_),y
        iny
        sty f1_
        dey
        lda f0_
        bpl @done
        sty f0_
        jmp @done

away:   tay                     ; what is behind picture a, x comes back
        bne :+
        cpx #0
        beq @none
:       jsr find_picture
        lda dbank
        sta s_dbank
        jsr first_run
        bcs @none
@run:   jsr run_at
        jsr base_at
        jsr put_back
        lda s_dbank
        data_bank
        jsr next_run
        bcc @run
@none:  rts
put_back:                       ; t0 cells of the background
        ldy #0
        lda #255
        sta f0_
@cell:  lda (dd_),y
        asl
        cmp gen
        beq @done
        lda (d1),y
        cmp (tl),y
        bne @other
        lda (d2),y
        cmp (tx_),y
        bne @other
@done:  iny
        cpy t0
        bne @cell
        lda f0_
        bmi :+
        jmp send_run
:       rts
@other: lda (d1),y
        sta (tl),y
        lda (d2),y
        sta (tx_),y
        iny
        sty f1_
        dey
        lda f0_
        bpl @done
        sty f0_
        jmp @done
GROUND = 1                      ; the cartridge's memory from $8000 on: the scene's background, laid out as TL and TX
base_at: lda tl                 ; d1 and d2: there
        sta d1
        sta d2
        lda tl+1
        clc
        adc #$80->TL
        sta d1+1
        adc #>(TX-TL)
        sta d2+1
        lda #GROUND
        data_bank
        rts

; A film: from the picture that is there to the one that is wanted, or from the last that is whole
compose_film:
        lda want
        cmp film
        bne :+
        lda want+1
        cmp film+1
        beq @no
:       lda no_send
        bne :+
        jsr waiting
        bcc :+
        lda left_c
        cmp #4
        bcs :+
        inc left_c
@no:    rts
:       lda #0
        sta left_c
        ; back from the wanted one to a whole one, or to the one behind that which is there
        lda want
        sta at_f
        lda want+1
        sta at_f+1
@back:  jsr film_entry
        bmi @whole
        lda at_f
        bne :+
        dec at_f+1
:       dec at_f
        lda at_f
        cmp film
        bne @back
        lda at_f+1
        cmp film+1
        bne @back
        beq @forward
@whole: lda no_send             ; all of it: made ready behind the picture, too
        bne :+
        jsr hold
        lda #1
        sta over_
:       jsr film_base
        jmp @this
@forward:
        inc at_f
        bne @this
        inc at_f+1
@this:  jsr film_entry
        and #$7F
        pha
        jsr next_gen
        pla
        tax
        lda q
        jsr there
        lda at_f
        cmp want
        bne @forward
        lda at_f+1
        cmp want+1
        bne @forward
        lda want
        sta film
        lda want+1
        sta film+1
        lda over_
        beq @no_
        lda #0
        sta over_
        jmp finish_scene
@no_:   rts
film_entry:                     ; its number in q, a: the high half, 128: it is whole
        lda sc_n+7
        data_bank
        lda at_f
        asl
        sta q
        lda at_f+1
        rol
        sta q+1
        clc
        lda q
        adc sc_n+8
        sta q
        lda q+1
        adc sc_n+9
        sta q+1
        ldy #0
        lda (q),y
        tax
        iny
        lda (q),y
        stx q
        tay
        rts

film_base:                      ; the map becomes the background; only what differs is queued
        jsr next_gen
        ldx #0
        stx m
@row:   stx t2
        jsr run_at
        jsr base_at
        lda #32
        sta t0
        jsr put_back
        ldx t2
        inx
        cpx #ROWS_FILM
        bne @row
        rts

; --- another scene: it is made ready behind the picture that is seen, and takes its place in one go -----------------------------------------------------
SWAP = $8800                    ; (in GROUND's bank)
hold:                           ; the picture stays as it is from here on
        sei
        lda #255
        sta l_row
        lda cam
        sta on_cam
        lda #1
        sta loading
        sta no_send
        cli
:       lda job                 ; what is on its way still goes there
        bpl :-
        sei
        lda qh
        eor qt
        sta t0
        lda qh+1
        eor qt+1
        cli
        ora t0
        bne :-
        rts
begin_scene:
        jsr hold
        ldx #2
:       lda sc,x
        sta shown_sc,x
        dex
        bpl :-
        lda mode
        sta shown_mode
        lda sc_base+2
        sta ahead
        lda head+1
        sta quarter
        lda #0
        sta na
        sta left_c
        sta shown_pic
        sta shown_pic+1
        sta hero_on
        sta lit
        sta csn
        ldx #49
:       sta span0,x
        dex
        bpl :-
        lda #255
        sta film
        sta film+1
        sta job
        lda #1
        sta pal_new
        jsr empty_queue
        lda #0                  ; the marks
        tax
:       sta DD,x
        sta DD+$100,x
        sta DD+$200,x
        sta DD+$300-24,x
        inx
        bne :-
        lda #$FF                ; the background, all of it
:       sta TX,x
        sta TX+$100,x
        sta TX+$200,x
        sta TX+$300-24,x
        inx
        bne :-
        jsr next_gen
        lda sc_base
        ldx sc_base+1
        jsr there
        jsr empty_queue
        lda #GROUND             ; and as it is without anything on it
        data_bank
        ldx #0
        ldy #0
:       lda TL,x
        sta $8000,x
        lda TL+$100,x
        sta $8100,x
        lda TL+$200,x
        sta $8200,x
        lda TL+$300-24,x
        sta $8300-24,x
        lda TX,x
        sta $8400,x
        lda TX+$100,x
        sta $8500,x
        lda TX+$200,x
        sta $8600,x
        lda TX+$300-24,x
        sta $8700-24,x
        lda #0
        sta DD,x
        sta DD+$100,x
        sta DD+$200,x
        sta DD+$300-24,x
        inx
        bne :-
        lda mode
        bne @room
        sta cam
        sta wcol
        rts
@room:  lda sc_mask             ; what the hero is behind, a bit for each cell
        beq @nomask
        data_bank
        lda sc_mask+1
        sta d1
        lda sc_mask+2
        sta d1+1
        lda #<DD
        sta tl
        lda #>DD
        sta tl+1
@eight: lda (d1),y              ; y is 0
        inc d1
        bne :+
        inc d1+1
:       ldy #0
        ldx #8
:       lsr
        pha
        lda #0
        ror
        sta (tl),y
        pla
        iny
        dex
        bne :-
        ldy #0
        lda tl
        clc
        adc #8
        sta tl
        bcc :+
        inc tl+1
:       lda tl+1
        cmp #>(DD+1000)
        bne @eight
        lda tl
        cmp #<(DD+1000)
        bne @eight
@nomask:
        lda ahead               ; the camera is there at once
        asl
        ldy VLO+4
        sty lead_to
        beq :+
        lda #0
:       sta lead
        tax
        lda ahead
        clc
        adc #128
        sta i0
        lda #0
        sta lead_n
        lda VHI
        bmi @left
        txa
        clc
        adc VLO
        tax
        lda VHI
        adc #0
        tay
        txa
        sec
        sbc i0
        tax
        tya
        sbc #0
        bmi @left
        bne @right
        txa
        cmp #64
        bcc @cam
@right: lda #64
        bne @cam
@left:  lda #0
@cam:   sta cam
        lsr
        lsr
        lsr
        sta wcol
        rts
empty_queue:
        lda #<QA
        sta qh
        sta qt
        lda #>QA
        sta qh+1
        sta qt+1
        lda #255
        sta redo
        rts

finish_scene:
        lda #0                  ; the interrupt sends the tiles
        sta l_row
        lda #GROUND             ; meanwhile: what goes with them, as the screen has it
        data_bank
        lda #<SWAP
        sta m
        lda #>SWAP
        sta m+1
        lda #0
        sta t2
@row:   lda #>(TX-TL)
        jsr row_of
        bcs @none
        lda shown_mode
        beq @rest
        ldy #32                 ; the columns begin again behind wcol
        ldx #0
:       lda (tx_),y
        cpy #40
        bcc :+
        lda #0
:       sty t0
        sta t1
        txa
        tay
        lda t1
        sta (m),y
        ldy t0
        iny
        inx
        cpx wcol
        bcc :--
        beq :--
        txa
        tay
        bne @rest2
@rest:  ldy #0
@rest2:
:       lda (tx_),y
        sta (m),y
        iny
        cpy #32
        bne :-
        beq @next
@none:  ldy #31
        lda #0
:       sta (m),y
        dey
        bpl :-
@next:  lda m
        clc
        adc #32
        sta m
        bcc :+
        inc m+1
:       inc t2
        lda t2
        cmp #25
        bne @row
        jsr empty_queue
:       lda l_row
        cmp #25
        bcc :-
        lda #2
        sta loading
        lda #1
        sta oam_new
        jsr make_oam
        lda #4
        sta loading
:       lda loading
        bne :-
        sta no_send
        rts
row_of:                         ; tx_: the row of the map that is in row t2 of the picture, a: how much further on its page is. c: none
        sta tx_+1
        ldx t2
        lda shown_mode
        bne :+
        dex
        dex
        cpx #ROWS_FILM
        bcs @no
:       lda row_lo,x
        sta tx_
        lda row_hi,x
        clc
        adc #>TL
        adc tx_+1
        sta tx_+1
        clc
@no:    rts

; In the interrupt: some rows of the coming picture's tiles, to the page that is not seen
send_rows:
        lda page_
        eor #$55
        sta $5105
        lda shown_mode          ; (a room's rows take longer)
        lsr
        lda on_mode
        rol
        tax
        lda some_rows,x
        sta i5
@r:     ldx l_row
        cpx #25
        bcs @end
        lda nt_hi+3,x
        sta $2006
        lda nt_lo+3,x
        sta $2006
        lda shown_mode
        bne :+
        dex
        dex
        cpx #ROWS_FILM
        bcs @zero
:       lda row_lo,x
        sta iq
        lda row_hi,x
        clc
        adc #>TL
        sta iq+1
        lda shown_mode
        bne @room
        tay
:       .repeat 4
        lda (iq),y
        sta $2007
        iny
        .endrepeat
        cpy #32
        bne :-
        beq @next
@room:  ldy #32
        ldx wcol
:       lda (iq),y
        cpy #40
        bcc :+
        lda #0
:       sta $2007
        iny
        dex
        bpl :--
        ldy wcol
        iny
:       lda (iq),y
        sta $2007
        iny
        cpy #32
        bne :-
        beq @next
@zero:  lda #0
        ldx #16
:       sta $2007
        sta $2007
        dex
        bne :-
@next:  inc l_row
        dec i5
        jne @r
@end:   lda page_
        sta $5105
        rts
some_rows: .byte 10, 7, 5, 4        ; film to film, film to room, room to film, room to room

; --- the interrupts --------------------------------------------------------------------------------------------------------------------------
nmi:    pha
        txa
        pha
        tya
        pha
        inc frame
        inc clock
        bne :+
        inc clock+1
:       lda is_off
        beq @on
        lda turn_on             ; nothing is drawn: only the sound
        beq @quiet
        lda #0
        sta turn_on
        sta is_off
        jsr make_oam
        lda frame
        sta frame_was
        dec frame_was
        jsr blank
        jmp @out
@quiet: jsr sing
        lda dbank
        sta $5114
@on:    jsr read_pad
@out:   pla
        tay
        pla
        tax
        pla
        rti

irq:    pha
        bit $5204
        lda #0                  ; the last line of the picture is drawn
        sta $2001
        txa
        pha
        tya
        pha
        lda frame
        sta frame_was
        jsr blank
        pla
        tay
        pla
        tax
        pla
        rti

blank:  lda loading
        bne :+
        lda shown_mode
        sta on_mode
        lda quarter
        sta on_quarter
:       bit $2002               ; everything that is sent while nothing is drawn, and what can only be sent while something is
        lda qh
        sta qs
        tay
        lda qh+1
        sta qs+1
        sta iq+1
        lda #0
        sta iq
        ldx on_mode
        lda most,x
        ldx job
        bmi :+
        sec
        sbc #60                 ; a column takes as long as so many bytes
:       ldx loading             ; (what is new is for the coming picture)
        bne :++
        ldx pal_new
        beq :+
        sec
        sbc #28
:       ldx slot_new
        beq :+
        sec
        sbc #12
:       sta i5
@run:   cpy qt
        bne :+
        lda iq+1
        cmp qt+1
        beq @sent
:       lda i5
        cmp #35
        bcc @sent
        lda (iq),y
        beq @page
        sta $2006
        iny
        lda (iq),y
        sta $2006
        iny
        lda (iq),y
        tax
        lda i5
        clc
        sbc (iq),y
        sbc #1
        sta i5
        iny
:       lda (iq),y
        sta $2007
        iny
        dex
        bne :-
        beq @run
@page:  tay
        lda iq+1
        clc
        adc #1
        cmp #>QB
        bne :+
        lda #>QA
:       sta iq+1
        bne @run
@sent:  sty qh
        lda iq+1
        sta qh+1
        tya                     ; (a page's end that was left out counts too)
        sec
        sbc qs
        sta sent_n
@cells: lda slot_new            ; (is there a column, or other tiles for the sprites?)
        ldx job
        bmi :+
        ora #1
:       sta other_work
        cpx #0
        bmi @nojob
        lda #$84
        sta $2000
        lda #$20                ; from row 3 down
        sta $2006
        lda jobat
        ora #$60
        sta $2006
        lda #>TL
        jsr column
        lda #$80
        sta $2000
@nojob: lda loading
        beq @sprites
        inc other_work
        lsr
        beq @rows               ; 1
        lsr
        beq @slots              ; 2
        lda page_               ; 4: change over
        eor #$55
        sta page_
        sta $5105
        lda shown_mode
        sta on_mode
        lda quarter
        sta on_quarter
        lda #2                  ; (what goes with the tiles can be written now)
        sta $5104
        lda #GROUND
        sta $5114
        ldx #31                 ; the first four rows, the others when the picture has begun
:       .repeat 4, i
        lda SWAP+i*32,x
        sta $5C60+i*32,x
        .endrepeat
        dex
        bpl :-
        lda #1
        sta $5104
        bne @sprites
@rows:  jsr send_rows
@sprites:
        lda #0
        sta $2003
        lda #>OAM
        sta $4014
        lda loading
        lsr
        bcs @slots
        ldx slot_new
        beq @slots
        ldx #7
:       lda slot_hi,x
        sta $5130
        lda slot_lo,x
        sta $5120,x
        dex
        bpl :-
        inx
        stx slot_new
@slots: lda on_quarter
        sta $5130
        lda #0
        sta $512B
        ldx #0
        stx sung
        lda pal_new             ; is there time for the sound now?
        ora other_work
        bne @wait
        ldx on_mode
        lda i5
        cmp enough,x
        bcc @wait
        lda frame
        cmp frame_was
        bne @wait
        inc sung                ; there is time for it now
        jsr sing
@wait:  lda frame               ; not before the picture is over
        cmp frame_was
        beq @wait
        lda loading
        beq :+
        cmp #4
        bne @nopal
:       lda pal_new
        beq @nopal
        jsr send_colours
@nopal: bit $2002
        lda #$A0
        sta $2000
        lda loading
        and #3
        bne :+
        lda cam
        sta on_cam
:       lda on_cam
        sta $2005
        lda #0
        sta $2005
        lda #0
        sta $5204
        ldx on_mode
        lda line_of,x
        sta $5203
        lda #$80
        sta $5204
        lda mask_of,x
        sta $2001
:       bit $5204               ; until lines are drawn
        bvc :-
        lda loading
        cmp #4
        bne @noswap
        lda #GROUND             ; the rest of the new picture's banks and colours: ahead of the beam
        sta $5114
        ldx #0
:       .repeat 7, i
        lda SWAP+128+i*96,x
        sta $5C60+128+i*96,x
        .endrepeat
        inx
        cpx #96
        bne :-
        lda #0
        sta loading
        beq @ex_done
@noswap:
        lda qs+1                ; the banks and colours of what was sent
        sta iq+1
        clc
        adc #>(QB-QA)
        sta is_+1
        lda #0
        sta iq
        sta is_
        ldy qs
@ex:    cpy qh
        bne :+
        lda iq+1
        cmp qh+1
        beq @ex_done
:       lda (iq),y
        beq @ex_page
        clc
        adc #$3C
        sta sp_+1
        iny
        lda (iq),y
        sta i0
        iny
        lda (iq),y
        tax
        iny
        sty i1
        lda i0
        sec
        sbc i1
        sta sp_
        bcs :+
        dec sp_+1
:       lda (is_),y
        sta (sp_),y
        iny
        dex
        bne :-
        beq @ex
@ex_page:
        tay
        lda iq+1
        clc
        adc #1
        cmp #>QB
        bne :+
        lda #>QA
:       sta iq+1
        clc
        adc #>(QB-QA)
        sta is_+1
        bne @ex
@ex_done:
        ldx job
        bmi :+
        jsr column_ex
        lda #255
        sta job
:       lda sung
        bne :+
        jsr sing
:       lda busy
        ora loading
        bne :+
        jsr hero_moves
        jsr camera
        jsr make_oam
:        lda dbank
        sta $5114
        rts
enough: .byte 90, 105
most:   .byte 220, 140          ; bytes: what fits in the black lines, and is done before the picture begins
line_of: .byte 200, 224
mask_of: .byte $1E, $18

column: sta iq+1                ; column x of the map, 25 cells
        stx iq
        stx i5
        ldx #0
@one:   ldy row_lo,x
        lda row_hi,x
        clc
        adc #>TL
        sta iq+1
        lda (iq),y
        sta $2007
        inx
        cpx #25
        bne @one
        rts
column_ex:
        stx iq                  ; (x: which)
        ldx #0
@one:   ldy row_lo,x
        lda row_hi,x
        clc
        adc #>TX
        sta iq+1
        lda (iq),y
        pha
        lda nt_lo+3,x
        ora jobat
        sta is_
        lda nt_hi+3,x
        clc
        adc #$3C
        sta is_+1
        lda job
        cmp span0,x
        bcc :+
        cmp span1,x
        bcs :+
        pla
        ora #$80
        pha
:       pla
        ldy #0
        sta (is_),y
        inx
        cpx #25
        bne @one
        rts

send_colours:                   ; 24 bytes: three for each of eight sets
        lda pal_ptr
        sta $5114
        lda pal_ptr+1
        sta sp_
        lda pal_ptr+2
        sta sp_+1
        lda #$3F
        sta $2006
        ldy #0
        sty $2006
        ldx #8
@set:   lda #$0F
        sta $2007
        lda (sp_),y
        sta $2007
        iny
        lda (sp_),y
        sta $2007
        iny
        lda (sp_),y
        sta $2007
        iny
        dex
        bne @set
        lda #0
        sta pal_new
        rts

; Between two places the hero goes in three steps
hero_moves:
        lda step_
        cmp #3
        bcs @there
        inc step_
        lda step_
        cmp #3
        bcs @end
        sec
        lda to_x
        sbc from_x              ; less than 24 dots
        jsr part_of
        ldx #0
        cmp #0
        bpl :+
        dex
:       clc
        adc from_x
        sta hero_x
        txa
        adc from_x+1
        sta hero_x+1
        sec
        lda to_y
        sbc from_y
        jsr part_of
        clc
        adc from_y
        sta hero_y
        rts
@end:   lda to_x
        sta hero_x
        lda to_x+1
        sta hero_x+1
        lda to_y
        sta hero_y
@there: rts
part_of:                        ; three or six eighths of a, with its sign
        cmp #0
        bpl @plus
        eor #255
        clc
        adc #1
        jsr @plus
        eor #255
        clc
        adc #1
        rts
@plus:  sta i0
        asl
        adc i0                  ; x 3: he may fall 80 at once
        bcs @far
        ldx step_
        cpx #1
        bne :+
        lsr
:       lsr
        lsr
        rts
@far:   lda i0
        rts

camera: lda shown_mode
        beq @none
        lda job
        bpl @none
        lda redo                ; what was queued before the last column came in may have been sent over it
        bmi @go
        lda redo_n
        sec
        sbc sent_n
        sta redo_n
        bcs @none
        dec redo_n+1
        bpl @none
        lda redo
        sta job
        and #31
        sta jobat
        lda #255
        sta redo
@none:  rts
@go:    lda lock
        bne @none
        lda mid
        beq :+
        lda #32
        jne @to
:        lda hero_on
        jeq @no
        lda VLO+4               ; in some rooms it looks ahead. A short turn does not count
        cmp lead_to
        beq @same
        inc lead_n
        ldx lead_n
        cpx #24
        bcc @ahead
        sta lead_to
@same:  lda #0
        sta lead_n
@ahead: ldx lead
        lda lead_to
        bne @look_l
        txa
        lsr
        cmp ahead
        beq @looked
        inx
        inx
        bne @looked
@look_l:
        cpx #0
        beq @looked
        dex
        dex
@looked:
        stx lead
        clc                     ; it follows when he is more than 12 dots from where he should be
        lda hero_x
        adc lead
        sta i0
        lda hero_x+1
        adc #0
        sta i1
        lda i0
        sec
        sbc #128
        sta i0
        bcs :+
        dec i1
:       lda i0
        sec
        sbc ahead
        sta i0
        lda i1
        sbc #0
        sta i1
        lda i0
        sec
        sbc #12
        tax
        lda i1
        sbc #0
        bmi @low
        bne @right
        cpx cam
        bcc @low
        beq @no_
        txa
        cmp #64
        bcc @to
@right: lda #64
        bne @to
@low:   lda i0
        clc
        adc #12
        tax
        lda i1
        adc #0
        bmi @left
        bne @no_
        cpx cam
        bcs @no_
        txa
        jmp @to
@no_:   rts
@left:  lda #0
@to:    sec                     ; not more than 3 dots
        sbc cam
        jeq @no
        bcc @back
        cmp #4
        bcc :+
        lda #3
:       clc
        adc cam
        sta cam
        lsr
        lsr
        lsr
        cmp wcol
        beq @no
        sta wcol
        adc #31                 ; (c is set: + 32)
        bne @column
@back:  cmp #256-3
        bcs :+
        lda #256-3
:       clc
        adc cam
        sta cam
        lsr
        lsr
        lsr
        cmp wcol
        beq @no
        sta wcol
        clc
        adc #1
@column:
        cmp #40
        bcs @no
        sta job
        sta redo
        and #31
        sta jobat
        lda qt                  ; how much is waiting
        sec
        sbc qh
        sta redo_n
        lda qt+1
        sbc qh+1
        and #7
        sta redo_n+1
        ora redo_n
        bne @no
        lda #255                ; nothing
        sta redo
@no:    rts

; The sprites, for the next picture. The hero's are first and are placed anew each time; the others only when the game has shown a picture: between
; those they just go along with the camera. What is not seen stays in the table, below the screen.
make_oam:
        lda shown_mode
        bne @room
        lda o_end
        beq :+
        jsr hide_all
:       rts
@room:  lda oam_new
        bne @all
        lda cam                 ; how far the camera went
        sec
        sbc oam_cam
        bne @moved
        lda hero_x
        cmp oam_x
        bne @hero
        lda hero_y
        cmp oam_y
        bne @hero
        rts
@moved: sta i0
        ldx h_end
        cpx o_end
        beq @hero
:       lda OAM+3,x
        sec
        sbc i0
        sta OAM+3,x
        ror                     ; over an edge? c clear and the camera goes right, or the other way round
        eor i0
        bmi @stay
        lda #255
        sta OAM,x
@stay:  inx
        inx
        inx
        inx
        cpx o_end
        bne :-
@hero:  ldx h_end
        beq @kept
        jsr place_hero
@kept:  jmp @noted
@all:   lda #0
        sta oam_new
        sta slots
        sta i5                  ; how far in the table
        sta h_end
        ldx hero_i
        bmi @others
        jsr find_sprite
        bcs @others
        ldx #2
:       lda sp_,x
        sta h_rec,x
        dex
        bpl :-
        lda i2
        sta h_tile
        jsr place_hero
        stx h_end
        stx i5
@others:
        ldx csn
@one:   dex
        bmi @end
        cpx hero_i
        beq @one
        stx i4
        jsr place_other
        ldx i4
        jmp @one
@end:   lda o_end
        ldx i5
        stx o_end
        sta i0
        cpx i0
        bcs @noted
        lda #255
:       sta OAM,x
        inx
        inx
        inx
        inx
        cpx i0
        bne :-
@noted: lda cam
        sta oam_cam
        lda hero_x
        sta oam_x
        lda hero_y
        sta oam_y
        rts
hide_all:
        lda #255
        ldx #0
:       sta OAM,x
        inx
        inx
        inx
        inx
        bne :-
        stx o_end
        stx h_end
        rts

find_sprite:                    ; x: which; sp_, sp_+2 its bank, i2 its first tile. c: there is no room for its tiles
        lda cs_id,x             ; its record: 8 bytes
        sta sp_
        lda cs_hi,x
        asl sp_
        rol
        asl sp_
        rol
        asl sp_
        rol
        sta sp_+1
        clc
        lda sp_
        adc #<SPRITES_AT
        sta sp_
        lda sp_+1
        adc #>SPRITES_AT
        sta sp_+1
        lda #SPRITES_BANK
        sta $5114
        ldy #5                  ; its page of tiles: is it there already?
        lda (sp_),y
        sta i1
        dey
        lda (sp_),y
        ldx slots
@slot:  dex
        bmi @fresh
        cmp slot_lo,x
        bne @slot
        beq @has
@fresh: ldx slots
        cpx #8
        bcs @none
        inc slots
        cmp slot_lo,x
        bne :+
        pha
        lda i1
        cmp slot_hi,x
        beq :++
        pla
:       sta slot_lo,x
        pha
        lda i1
        sta slot_hi,x
        inc slot_new
:       pla
@has:   lda slot_tile,x
        sta i2
        ldy #2
        lda (sp_),y
        pha
        dey
        lda (sp_),y
        pha
        dey
        lda (sp_),y
        sta sp_+2
        pla
        sta sp_
        pla
        sta sp_+1
        clc
@none:  rts

place_hero:                     ; from the table's beginning; x: behind it
        ldx #2
:       lda h_rec,x
        sta sp_,x
        dex
        bpl :-
        lda sp_+2
        sta $5114
        lda hero_y
        clc
        adc #23
        sta i3
        sec
        lda hero_x
        sbc cam
        sta iq
        lda hero_x+1
        sbc #0
        sta iq+1
        lda cam
        clc
        adc #4
        sta i4
        ldy #0
        ldx #0
        lda (sp_),y
        sta i0
        beq @no
        iny
@piece: lda (sp_),y             ; down
        clc
        adc i3
        sta OAM,x
        iny
        lda (sp_),y
        clc
        adc h_tile
        sta OAM+1,x
        iny
        lda (sp_),y
        sta OAM+2,x
        iny
        lda (sp_),y             ; right: 16 bits
        iny
        clc
        cmp #$80                ; (iny changed the flags)
        bcs @minus
        adc iq
        sta OAM+3,x
        lda iq+1
        adc #0
        bne @drop
        beq @seen
@minus: clc
        adc iq
        sta OAM+3,x
        lda iq+1
        adc #255
        bne @drop
@seen:  lda sc_mask
        beq @next
        lda OAM,x               ; is something in front of its middle?
        sec
        sbc #15
        bcc @next
        lsr
        lsr
        lsr
        cmp #25
        bcs @next
        sty i1
        tay
        lda OAM+3,x
        clc
        adc i4
        ror
        lsr
        lsr
        clc
        adc row_lo,y
        sta sm_
        lda row_hi,y
        adc #>DD
        sta sm_+1
        ldy #0
        lda (sm_),y
        php
        ldy i1
        plp
        bpl @next
@drop:  lda #255
        sta OAM,x
@next:  inx
        inx
        inx
        inx
        dec i0
        bne @piece
@no:    rts

place_other:                    ; x: which; from i5 on
        jsr find_sprite
        bcs @no
        ldx i4
        lda cs_yh,x
        beq :+
        cmp #255
        bne @no
        lda cs_y,x
        bpl @no
:       lda cs_y,x
        clc
        adc #23
        sta i3
        sec
        lda cs_x,x
        sbc cam
        sta iq
        lda cs_xh,x
        sbc #0
        sta iq+1
        lda sp_+2
        sta $5114
        ldy #0
        lda (sp_),y
        sta i0                  ; pieces
        beq @no
        ldx i5
        iny
@piece: lda (sp_),y
        clc
        adc i3
        sta OAM,x
        iny
        lda (sp_),y
        clc
        adc i2
        sta OAM+1,x
        iny
        lda (sp_),y
        sta OAM+2,x
        iny
        lda (sp_),y
        iny
        clc
        cmp #$80                ; (iny changed the flags)
        bcs @minus
        adc iq
        sta OAM+3,x
        lda iq+1
        adc #0
        bne @drop
        beq @seen
@minus: clc
        adc iq
        sta OAM+3,x
        lda iq+1
        adc #255
        bne @drop
@seen:  inx
        inx
        inx
        inx
        cpx #252
        bcs @full
@drop:  dec i0
        bne @piece
@full:  stx i5
@no:    rts
slot_tile: .byte 0, 64, 128, 192, 1, 65, 129, 193

.include "sound.s"

; --- keys: right 1, left 2, down 4, up 8, action 16 ----------------------------------------------------------------------------------------------
read_pad:
        ldx #1
        stx $4016
        dex
        stx $4016
        ldx #8
:       lda $4016
        and #3
        cmp #1
        rol padn
        dex
        bne :-
        lda padn
        sta pad
        ora tapped
        sta tapped
        rts
keys:
.ifdef REPLAY
        lda #REPLAY_BANK
        data_bank
        ldy #0
        lda (rp),y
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
        lda pad                 ; start: until it is let go and pressed again
        and #$10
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
@go:    lda pad
        ora tapped
        ldx #0
        stx tapped
        tay                     ; a 80 b 40 select 20 start 10 up 8 down 4 left 2 right 1
        and #$0F
        sta t0
        tya
        bpl :+
        lda t0
        ora #8
        sta t0
:       tya
        and #$40
        beq :+
        lda t0
        ora #16
        sta t0
:       lda t0
        rts
.endif

quiet:  lda #255
        sta song
        lda #0
        sta f_bank
        sta f_bank+1
        rts

start_part:
        sta part_now
        jsr quiet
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
        lda #20
        sta VLO+$E4
        ldy part_now
        cpy #9
        bne :+
        dey
:       lda part_bank,y
        sta task_bank
        lda part_lo,y
        sta task_lo
        lda part_hi,y
        sta task_hi
        lda #255
        sta sc_part
        sta mode
        rts

.ifndef REPLAY
; --- the start screen: the title, and what to do. The stage that was reached stays in the cartridge when it is switched off ------------------------------
SAVE_BANK = 2                   ; the cartridge's memory
SAVE = $8000                    ; "BTF3", the part, and that turned round
save:                           ; a: the part that begins. It stays in a
        cmp #2
        bcc @no
        cmp #LAST_STAGE+1
        bcs @no
        pha
        lda #SAVE_BANK
        data_bank
        ldx #3
:       lda mark_,x
        sta SAVE,x
        dex
        bpl :-
        pla
        sta SAVE+4
        eor #255
        sta SAVE+5
        eor #255
@no:    rts
mark_:  .byte "BTF3"
saved:                          ; a: the part that was reached; 0: none
        lda #SAVE_BANK
        data_bank
        ldx #3
:       lda SAVE,x
        cmp mark_,x
        bne @none
        dex
        bpl :-
        lda SAVE+4
        eor #255
        cmp SAVE+5
        bne @none
        eor #255
        cmp #2
        bcc @none
        cmp #LAST_STAGE+1
        bcc @some
@none:  lda #0
@some:  rts
start_screen:                   ; a: the part to begin with
        jsr quiet
        lda #START_SONG
        jsr play_song
        jsr saved
        beq :+
        lda #2                  ; to go on is what one wants, most of the time
        ldx part_now
        beq :+
        lda #1                  ; but not after the ending
:       sta choice
@show:  jsr show_start
:       lda pad                 ; what is still held from before does not count
        bne :-
        sta tapped
@wait:  lda clock
:       cmp clock
        beq :-
        lda tapped
        and #$D0                ; start, a, b
        bne @go
        lda choice
        beq @wait
        lda tapped
        and #$2C                ; up, down, select
        beq @wait
        lda choice
        eor #3
        sta choice
        bne @show
@go:    lda pad                 ; let go first
        bne @go
        sta tapped
        jsr quiet
        sei
        lda clock
        sta due
        lda clock+1
        sta due+1
        cli
        lda choice
        cmp #2
        bne @new
        jmp saved
@new:   lda #1
        rts
show_start:                     ; a scene like others, that no script asks for
        ldx choice
        lda start_bank,x
        sta sc
        data_bank
        lda start_lo,x
        sta sc+1
        lda start_hi,x
        sta sc+2
        ldy #0
        sty nsn
        sty np
        sty n_mid
        sty now_pal
        sty nlit
:       lda (sc+1),y
        sta head,y
        iny
        cpy #18
        bne :-
        lda head
        sta mode
        jsr begin_scene
        jsr colours
        jsr sprites_over
        jmp finish_scene
.endif

start:  sei
        cld
        ldx #0
        stx $2000
        stx $2001
        stx $4010
        lda #$40
        sta $4017
        ldx #255
        txs
        lda #3
        sta $5100
        sta $5101
        lda #0
        sta $5105
        sta $5113
        sta $5130
        sta $5200
        sta $5204
        lda #2
        sta $5102
        sta $5104
        lda #1
        sta $5103
        lda #$FE
        sta $5116
        lda #$FF
        sta $5117
        lda #$80
        sta $5114
        sta $5115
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
        sta p
        ldy #$60
        sty p+1
        ldx #$20
        tay
:       sta (p),y
        iny
        bne :-
        inc p+1
        dex
        bne :-
:       bit $2002
        bpl :-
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
        sta next_palette
        sta shown_sc
        sta job
        sta $4008
        lda #0
        sta $400B
        sta $5205
        sta $5206
.ifndef FIRST_PART
FIRST_PART = 1
.endif
        lda #1
        sta is_off
        lda #FIRST_PART
        sta part_next
        lda #$80
        sta dbank
        lda #<REPLAY_AT
        sta rp
        lda #>REPLAY_AT
        sta rp+1
        lda #255                ; no sprite is seen
        ldx #0
:       sta OAM,x
        inx
        bne :-
        jsr empty_queue
        lda #$04                ; both pages empty
        sta $5105
        lda #$20
        sta $2006
        lda #0
        sta $2006
        tax
        ldy #8
:       sta $2007
        inx
        bne :-
        dey
        bne :-
:       sta $5C00,x
        sta $5D00,x
        sta $5E00,x
        sta $5F00,x
        inx
        bne :-
        sta $5105
        lda #$3F
        sta $2006
        stx $2006
        ldy #32
        lda #$0F
:       sta $2007
        dey
        bne :-
        lda #1
        sta $5104
        sta turn_on
        lda #255
        sta l_row
        ; what the game starts with
        lda #$81
        sta VLO+$54
        lda #16
        sta VLO+$BC
        lda #128
        sta VLO+$C6
        lda #<4000
        sta VLO+$F2
        lda #>4000
        sta VHI+$F2
        lda #33
        sta VLO+$DC
        lda #$80
        sta $2000
        cli

forever:
        lda part_next
        beq @step
.ifndef REPLAY
        cmp #1                  ; the prologue: from the start, or after the ending
        bne :+
        jsr start_screen
:       jsr save
.endif
        cmp #8                  ; the ending wants to know that one comes from the last stage: otherwise it goes to the prologue
        bne :+
        ldx #1
        stx VLO+$E0
        dex
        stx VHI+$E0
:       jsr start_part
        lda #0
        sta part_next
@step:  jsr step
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

.segment "VECTORS"
        .addr nmi, start, irq
