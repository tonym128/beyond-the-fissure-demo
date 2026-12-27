; Without the SA-1: pictures out of shapes that were drawn when the cartridge was made (ready.py), and only where the
; picture is not the same as what the page already holds.
;
; A page's list has 16 bytes for each shape: its record's address (4), x, y and zoom; then, as soon as it is known,
; first and last column (2 bytes), first and last row (2 bytes) in tiles, and the record's kind.
; The two pages that take turns on the screen remember the list they were made from. A row of tiles is dirty from one
; column to another: there, and only there, it gets its background again and all shapes in the list, in order.
VER     = $0600                 ; by page: a number for what is on pages 0 and 2
LP      = $0608                 ; its list, from LISTS on
OL      = $0610                 ; for page 1 and the one last shown: the list each was made from,
ON      = $0618                 ; its end,
OB      = $0620                 ; and its background: VER, or $8000 and a colour, or $FFFF: not known
VERN    = $0628
KO      = $062A
KEND    = $062C
AGAIN   = $062E
LO      = $0630                 ; first and last dirty column by row
HI      = $0650
ULO     = $0670                 ; and what of it the screen does not have yet
UHI     = $0690
CLO     = $06B0                 ; the same as addresses in the page
CHI     = $06E0
UPE     = $0710                 ; for the interrupt: end of the list, and the list: address, in video memory, size
UPN     = $0712
UPS     = $0714
HELD    = $0792                 ; a scrolled copy waits to see if another comes: 0, or the page it goes to and 1,
HELDTO  = $0798
HFROM   = $0794                 ; the page it is of,
HFILL   = $0796                 ; by how many lines
FROM2   = $0830                 ; base 8: the second of the two
FILL2   = $0838
ALIST   = .loword(LISTS)

; Only polygon() and what it calls use these at the same time:
rp      = kxp                   ; a record
px      = af                    ; where it is
py      = ai
pw      = bf
yy      = bi
lines_  = daf
how     = dai
oxx     = dbf
xx      = dbi                   ; 3 bytes are read
rn      = bw
lcol     = bh
rcol     = n_
d_      = half
e_      = beyond
clo     = li
chi     = ri
nexty   = eleft
sp_     = yat
ty      = h_
tyend   = inv
r0      = sleft
r1      = next_
ysave   = k1
masks   = $F0                   ; 16 bytes. The second half is the corners' of a polygon
tcols     = k2
trows     = shift

redraw_start:
        lda     #$1000
        sta     LP+2
        asl     a
        sta     LP+4
        lda     #$3000
        sta     OL+2
        lda     #$4000
        sta     OL+6
        lda     #$FFFF
        sta     OB+2
        sta     OB+6
        stz     UPE
        stz     HELD
        lda     #$8000          ; channel 1: from the cartridge to a page
        sta     f:$004310
        jsr     all_rows
        jsr     owe
        rts

let_go: phx                     ; the scrolled copy came alone
        phy
        ldx     HELD
        dex
        stx     HELDTO
        stz     HELD
        jsr     finish
        lda     HFILL
        pha
        ldx     HFROM
        ldy     HELDTO
        jsr     duplicate
        ldx     HELDTO
        lda     #6
        sta     base,x
        pla
        sta     fill,x
        ply
        plx
        rts

finish: lda     HELD
        beq     :+
        jsr     let_go
:       cpx     #0              ; do what is to be done to page X
        beq     @go
        lda     cnt,x
        beq     @go
        lda     base            ; shapes may show page 0 through themselves
        ora     cnt
        beq     @go
        phx
        ldx     #0
        jsr     finish
        plx
@go:    lda     base,x
        ora     cnt,x
        bne     :+
        rts
:       stx     fp
        lda     pa,x
        sta     dst
        lda     a:LP,x
        sta     lat
        lda     cnt,x
        asl     a
        asl     a
        asl     a
        asl     a
        adc     lat
        sta     lend
        cpx     #2
        beq     @work
        lda     VERN
        inc     a
        and     #$7FFF
        sta     VERN
        sta     a:VER,x
        bra     @all
@work:  ldy     #$FFFF
        lda     base+2
        beq     @known
        cmp     #6
        bcs     @known
        cmp     #2
        bne     :+
        lda     fill+2
        ora     #$8000
        tay
        bra     @known
:       ldx     from+2
        cpx     #6
        beq     @known
        ldy     a:VER,x
@known: sty     bidn
        cpy     #$FFFF
        beq     @all
        cpy     OB+2
        bne     @all
        jsr     compare
        bra     @lay
@all:   jsr     all_rows
        phb
        pea     $7E7E
        plb
        plb
        ldx     lat
:       cpx     lend
        beq     :+
        jsr     measure
        txa
        clc
        adc     #16
        tax
        bra     :-
:       plb
@lay:   jsr     lay
        jsr     draw_list
        ldx     fp
        stz     base,x
        stz     cnt,x
        cpx     #2
        bne     :+
        lda     bidn
        sta     OB+2
        lda     lend
        sta     ON+2
        lda     OL+2
        pha
        lda     LP+2
        sta     OL+2
        pla
        sta     LP+2
        jsr     owe
:       rts

all_rows:
        ldx     #18
:       stz     a:LO,x
        lda     #(W/8-1)*$101
        sta     a:HI,x
        dex
        dex
        bpl     :-
        rts

owe:    a8                      ; what is dirty has to go to the screen too
        ldx     #19
@l:     lda     a:LO,x
        cmp     a:ULO,x
        bcs     :+
        sta     a:ULO,x
:       lda     a:HI,x
        cmp     a:UHI,x
        bcc     :+
        sta     a:UHI,x
:       dex
        bpl     @l
        a16
        rts

; --- what is not as it was ---------------------------------------------------------------------------------------------
compare:
        ldx     #18
:       lda     #$FFFF
        sta     a:LO,x
        stz     a:HI,x
        dex
        dex
        bpl     :-
        lda     OL+2
        sta     KO
        lda     ON+2
        sta     KEND
        phb
        pea     $7E7E
        plb
        plb
        ldx     lat
@i:     cpx     lend
        bne     :+
        jmp     @rest
:       ldy     KO
        lda     #8              ; how far ahead to look for it
        sta     r0
@s:     cpy     KEND
        beq     @new
        lda     a:ALIST,x
        cmp     a:ALIST,y
        bne     @nx
        lda     a:ALIST+4,x
        cmp     a:ALIST+4,y
        bne     @nx
        lda     a:ALIST+6,x
        cmp     a:ALIST+6,y
        bne     @nx
        lda     a:ALIST+8,x
        cmp     a:ALIST+8,y
        bne     @nx
        lda     a:ALIST+2,x
        cmp     a:ALIST+2,y
        beq     @same
@nx:    tya
        clc
        adc     #16
        tay
        dec     r0
        bne     @s
@new:   jsr     measure
        jsr     mark
        bra     @on
@same:  lda     a:ALIST+10,y
        sta     a:ALIST+10,x
        lda     a:ALIST+12,y
        sta     a:ALIST+12,x
        lda     a:ALIST+14,y
        sta     a:ALIST+14,x
        phx
        tya
        clc
        adc     #16
        sta     r1
@gone:  ldx     KO              ; those before it are not there any more
        txa
        clc
        adc     #16
        sta     KO
        cmp     r1
        beq     :+
        jsr     mark
        bra     @gone
:       plx
@on:    txa
        clc
        adc     #16
        tax
        jmp     @i
@rest:  ldx     KO
        cpx     KEND
        beq     @live
        jsr     mark
        txa
        clc
        adc     #16
        sta     KO
        bra     @rest
@live:  stz     AGAIN           ; those that are drawn while playing are drawn whole, so all of them has to be dirty
        ldx     lat
@t:     cpx     lend
        beq     @t2
        lda     a:ALIST+14,x
        cmp     #4
        bne     :+
        jsr     touches
        bcc     :+
        jsr     mark
:       txa
        clc
        adc     #16
        tax
        bra     @t
@t2:    lda     AGAIN
        bne     @live
        plb
        rts

mark:   lda     a:ALIST+12,x    ; the shape at X, its columns and rows, is dirty
        sta     trows
        and     #$FF
        sta     t
        lda     trows+1
        and     #$FF
        cmp     t
        bcc     @none
        sta     t2
        lda     a:ALIST+10,x
        sta     tcols
        phx
        ldx     t
        a8
@r:     lda     tcols
        cmp     a:LO,x
        bcs     :+
        sta     a:LO,x
        inc     AGAIN
:       lda     a:HI,x
        cmp     tcols+1
        bcs     :+
        lda     tcols+1
        sta     a:HI,x
        inc     AGAIN
:       inx
        cpx     t2
        bcc     @r
        beq     @r
        a16
        lda     AGAIN
        and     #$FF
        sta     AGAIN
        plx
@none:  rts

touches:                        ; carry: something of the shape at X is dirty
        lda     a:ALIST+12,x
        sta     trows
        and     #$FF
        sta     t
        lda     trows+1
        and     #$FF
        cmp     t
        bcc     @none
        sta     t2
        lda     a:ALIST+10,x
        sta     tcols
        phx
        ldx     t
        a8
@r:     lda     a:HI,x
        cmp     tcols
        bcc     @n
        lda     tcols+1
        cmp     a:LO,x
        bcs     @yes
@n:     inx
        cpx     t2
        bcc     @r
        beq     @r
        a16
        plx
        clc
@none:  rts
        .a8
@yes:   a16
        plx
        sec
        rts

to_kx:  clc                     ; A as a pixel's place; carry: far away
        adc     #1024
        cmp     #3072
        bcs     :+
        asl     a
        phx
        tax
        lda     f:kx,x
        plx
        clc
:       rts
to_ky:  clc
        adc     #1024
        cmp     #3072
        bcs     :+
        asl     a
        phx
        tax
        lda     f:ky,x
        plx
        clc
:       rts

measure:                        ; the shape at X in the list: which tiles, and what kind
        lda     a:ALIST,x
        sta     rp
        lda     a:ALIST+2,x
        sta     rp+2
        lda     [rp]
        sta     a:ALIST+14,x
        beq     @fixed
        cmp     #4
        beq     @live
        lda     a:ALIST+4,x
        jsr     to_kx
        bcs     @away
        ldy     #2
        adc     [rp],y
        sta     px
        ldy     #4
        clc
        adc     [rp],y
        sta     pw
        lda     a:ALIST+6,x
        jsr     to_ky
        bcs     @away
        ldy     #6
        adc     [rp],y
        sta     py
        ldy     #8
        clc
        adc     [rp],y
        dec     a
        sta     yy
        jmp     @box
@fixed: ldy     #2
        lda     [rp],y
        sta     a:ALIST+10,x
        ldy     #4
        lda     [rp],y
        sta     a:ALIST+12,x
        rts
@away:  lda     #$00FF
        sta     a:ALIST+12,x
        rts
@live:  lda     a:ALIST+8,x
        sta     zoom
        ldy     #2
        lda     [rp],y
        jsr     grown
        sec
        sbc     r0
        clc
        adc     a:ALIST+4,x
        jsr     to_kx
        bcs     @wide
        sta     px
        ldy     #6
        lda     [rp],y
        jsr     grown
        clc
        adc     r0
        clc
        adc     a:ALIST+4,x
        jsr     to_kx
        bcs     @wide
        sta     pw
        bra     :+
@wide:  stz     px              ; too far to tell: all of the width
        lda     #W-1
        sta     pw
:       ldy     #4
        lda     [rp],y
        jsr     grown
        sec
        sbc     r0
        clc
        adc     a:ALIST+6,x
        jsr     to_ky
        bcs     @high
        sta     py
        ldy     #8
        lda     [rp],y
        jsr     grown
        clc
        adc     r0
        clc
        adc     a:ALIST+6,x
        jsr     to_ky
        bcs     @high
        sta     yy
        bra     @box
@high:  stz     py
        lda     #H-1
        sta     yy
@box:   lda     pw              ; px to pw, py to yy, in tiles
        bmi     @away
        cmp     #W
        bcc     :+
        lda     #W-1
        sta     pw
:       lda     px
        bpl     :+
        lda     #0
:       cmp     pw
        beq     :+
        bcc     *+5
        jmp     @away
:       lsr     a
        lsr     a
        lsr     a
        sta     px
        lda     pw
        and     #$F8
        xba
        lsr     a
        lsr     a
        lsr     a
        ora     px
        sta     a:ALIST+10,x
        lda     yy
        bpl     *+5
        jmp     @away
        cmp     #H
        bcc     :+
        lda     #H-1
        sta     yy
:       lda     py
        bpl     :+
        lda     #0
:       cmp     yy
        beq     :+
        bcs     @away_
:       lsr     a
        lsr     a
        lsr     a
        sta     py
        lda     yy
        and     #$F8
        xba
        lsr     a
        lsr     a
        lsr     a
        ora     py
        sta     a:ALIST+12,x
        rts
@away_: jmp     @away

grown:  ldy     #2              ; A * zoom / 64, and in r0 how wrong that may be
        sty     r0
        ldy     zoom
        cpy     #64
        beq     @ret
        cmp     #0
        bpl     @up
        eor     #$FFFF
        inc     a
        jsr     @up
        eor     #$FFFF
        inc     a
@ret:   rts
@up:    ldy     #0
:       cmp     #256
        bcc     :+
        lsr     a
        iny
        asl     r0
        bra     :-
:       pha
        lda     zoom            ; half of a unit lost, that much larger
        lsr     a
        lsr     a
        lsr     a
        lsr     a
        lsr     a
        clc
        adc     #2
        sta     r0
        pla
        jsr     multiply
:       cpy     #0
        beq     @ret
        asl     a
        asl     r0
        dey
        bra     :-

; --- the background, where it is dirty -----------------------------------------------------------------------------------
.macro  tiles_from prefix
        .local  t1, t9
t1:     .repeat 16, i
        .if prefix = 0
        lda     a:i*2,x
        .else
        lda     f:prefix*$10000+i*2,x
        .endif
        sta     a:i*2,y
        .endrepeat
        txa
        clc
        adc     #32
        tax
        tya
        clc
        adc     #32
        tay
        dec     wd
        beq     t9
        jmp     t1
t9:
.endmacro

lay:    phb
        ldx     fp
        stz     how             ; 0: nothing, 2: fill, 4: copy from this bank, 6: from bank A, 8: from bank B
        lda     base,x
        beq     lay_set
        cmp     #2
        bne     lay_copy
        sta     how
        ldy     fill,x
        tyx
        lda     f:full,x
        sta     c
        lda     f:full23,x
        sta     c23
        bra     lay_set
lay_copy:
        cmp     #6
        bcc     :+
        ldy     from,x
        lda     fill,x
        jsr     scrolled
        ldx     fp
        lda     base,x
        cmp     #8
        bne     lay_set
        lda     f:$7E0000+FROM2,x
        tay
        lda     f:$7E0000+FILL2,x
        jsr     scrolled
        bra     lay_set
:
  ldy     from,x
        lda     pb,x
        tyx
        cmp     pb,x
        bne     :+
        lda     #4
        bra     :++
:       lda     pb,x
        cmp     #BANK_A
        beq     :+
        lda     #8
        bra     :++
:       lda     #6
:       sta     how
        lda     pa,x
        sta     r1              ; the page it comes from
lay_set:   ldx     fp
        a8
        lda     pb,x
        pha
        plb
        a16
        ldx     #0
lay_row:   stx     ty
        lda     f:$7E0000+HI,x
        and     #$FF
        sta     e_
        lda     f:$7E0000+LO,x
        and     #$FF
        sta     t
        txa
        asl     a
        tax
        lda     e_
        sec
        sbc     t
        bcs     :+
        lda     #$FFFF
        sta     f:$7E0000+CLO,x
        jmp     lay_n
:       inc     a
        sta     wd              ; tiles
        lda     f:row_at_,x
        sta     t2
        lda     t
        asl     a
        asl     a
        asl     a
        asl     a
        asl     a
        clc
        adc     t2
        sta     f:$7E0000+CLO,x
        sta     d_
        lda     e_
        asl     a
        asl     a
        asl     a
        asl     a
        asl     a
        adc     t2
        sta     f:$7E0000+CHI,x
        lda     d_
        clc
        adc     dst
        tay
        ldx     how
        jmp     (lay_how,x)
lay_how:   .addr   lay_n, lay_fill, lay_near, lay_a, lay_b
lay_fill:  lda     c
        .repeat 8, i
        sta     a:i*2,y
        .endrepeat
        lda     c23
        .repeat 8, i
        sta     a:16+i*2,y
        .endrepeat
        tya
        clc
        adc     #32
        tay
        dec     wd
        bne     lay_fill
        jmp     lay_n
lay_near:  lda     d_
        clc
        adc     r1
        tax
        tiles_from 0
        jmp     lay_n
lay_a:     lda     d_
        clc
        adc     r1
        tax
        tiles_from BANK_A
        jmp     lay_n
lay_b:     lda     d_
        clc
        adc     r1
        tax
        tiles_from BANK_B
lay_n:     ldx     ty
        inx
        cpx     #H/8
        beq     :+
        jmp     lay_row
:       plb
        rts

scrolled:                       ; page Y, moved down by A lines; the rest stays as it is: another page may have gone there
        sta     px
        a8
        lda     pb,x
        pha
        plb
        a16
        tyx
        lda     pa,x
        sta     r1
        lda     pb,x
        ldx     fp
        cmp     pb,x
        beq     :+
        lda     #2
        bra     :++
:       lda     #0
:       sta     e_
        stz     yy
@r:     lda     yy
        sec
        sbc     px
        cmp     #H
        bcc     :+
        jmp     @n
:       asl     a
        tax
        lda     f:row_of,x
        clc
        adc     r1
        pha
        lda     yy
        asl     a
        tax
        lda     f:row_of,x
        adc     dst
        tay
        lda     e_
        beq     *+5
        jmp     @far
        plx
        .repeat W/8, i
        lda     a:i*32,x
        sta     a:i*32,y
        lda     a:i*32+16,x
        sta     a:i*32+16,y
        .endrepeat
@n:     lda     yy
        inc     a
        sta     yy
        cmp     #H
        beq     :+
        jmp     @r
:       rts
@far:   ldx     r1              ; between the two banks
        cpx     #PAGE*2         ; page 2 is the only one in the other bank
        bne     *+5
        jmp     @from_b
        plx
        .repeat W/8, i
        lda     f:BANK_A*$10000+i*32,x
        sta     a:i*32,y
        lda     f:BANK_A*$10000+i*32+16,x
        sta     a:i*32+16,y
        .endrepeat
        jmp     @n
@from_b:
        plx
        .repeat W/8, i
        lda     f:BANK_B*$10000+i*32,x
        sta     a:i*32,y
        lda     f:BANK_B*$10000+i*32+16,x
        sta     a:i*32+16,y
        .endrepeat
        jmp     @n

; --- the shapes ----------------------------------------------------------------------------------------------------------
draw_list:
        phb
        ldx     lat
@l:     cpx     lend
        bne     *+5
        jmp     @done
        stx     fptr
        pea     $7E7E
        plb
        plb
        jsr     touches
        bcs     *+5
        jmp     @n
        lda     a:ALIST,x
        sta     rp
        lda     a:ALIST+2,x
        sta     rp+2
        lda     a:ALIST+4,x
        sta     sx
        lda     a:ALIST+6,x
        sta     sy
        lda     a:ALIST+8,x
        sta     zoom
        lda     a:ALIST+14,x
        bne     *+5
        jmp     @fixed
        ldx     fp
        a8
        lda     pb,x
        pha
        plb
        a16
        cmp     #0
        ldx     fptr
        lda     f:LISTS+14,x
        cmp     #4
        bne     @moves
        ldy     #10             ; polygon by polygon
        lda     [rp],y
        sta     p
        ldy     #12
        lda     [rp],y
        sta     p+2
        ldy     #14
        lda     [rp],y
        tay
        lda     #$FF
        sta     colour
        jsr     shape
        jmp     @n
@moves: tay
        lda     sx
        jsr     to_kx
        sta     sx
        lda     sy
        jsr     to_ky
        sta     sy
        cpy     #6
        beq     *+5
        jmp     @lines
        asl     a               ; is there one for how it lies on the tiles?
        asl     a
        asl     a
        and     #$38
        sta     t
        lda     sx
        and     #7
        ora     t
        adc     #14             ; carry is clear
        tay
        lda     [rp],y
        and     #$FF
        beq     @not
        asl     a
        asl     a
        adc     #74
        sta     u
        tay
        lda     [rp],y
        sta     t
        iny
        iny
        lda     [rp],y
        sta     t+2             ; t2
        ldy     #4
        lda     [t],y
        jsr     signed
        sta     ty
        lda     sy
        jsr     eighth
        clc
        adc     ty
        cmp     #.loword(-12)   ; so far up that places go below 0 too often: seldom
        bmi     @not
        sta     ty
        ldy     #2
        lda     [t],y
        jsr     signed
        sta     pw
        lda     sx
        jsr     eighth
        clc
        adc     pw
        asl     a
        asl     a
        asl     a
        asl     a
        asl     a
        sta     pw
        lda     ty              ; * 896
        xba
        and     #$FF00
        lsr     a
        sta     u
        asl     a
        asl     a
        asl     a
        sec
        sbc     u
        clc
        adc     pw
        sta     pw
        lda     t
        sta     rp
        lda     t+2
        sta     rp+2
        bra     @tiles
@not:   ldy     #10
        lda     [rp],y
        tax
        ldy     #12
        lda     [rp],y
        sta     rp+2
        stx     rp
@lines: jsr     placed
        jsr     moves
        bra     @n
@fixed: ldy     #4
        lda     [rp],y
        and     #$FF
        sta     ty
        stz     pw
        stz     sx
        stz     sy
@tiles: lda     pw              ; where its places are from
        clc
        adc     dst
        sta     yy
        ldx     fp
        lda     pb,x
        cmp     #BANK_A
        bne     :+
        jsr     fixed_a
        bra     @n
:       jsr     fixed_b
@n:     lda     fptr
        clc
        adc     #16
        tax
        jmp     @l
@done:  plb
        rts

signed: and     #$FF            ; the low byte of A
        eor     #$80
        sec
        sbc     #$80
        rts
eighth: cmp     #$8000
        ror     a
        cmp     #$8000
        ror     a
        cmp     #$8000
        ror     a
        rts
placed: ldy     #2              ; the first x and y of the lines at rp
        lda     [rp],y
        clc
        adc     sx
        sta     px
        ldy     #6
        lda     [rp],y
        clc
        adc     sy
        sta     py
        rts

see_through:                    ; lines of a tile show page 0 where the entry at Y says. X: 38 and up, 2 more for each line
        .repeat 8, i
        lda     a:6+i*2,y
        sta     masks+i*2
        .endrepeat
        lda     f:see_from-38,x
        sta     t
        phb
        ldx     fp
        a8
        lda     pb,x
        pha
        plb
        a16
        ldy     d_
        lda     d_
        sec
        sbc     dst
        tax
        jmp     (t)
see_from:
        .repeat 8, i
        .addr   .ident(.sprintf("see%d", i))
        .endrepeat
        .repeat 8, k
        .ident(.sprintf("see%d", 7-k)):
        lda     f:BANK_A*$10000+(7-k)*2,x
        eor     a:0+(7-k)*2,y
        and     masks+(7-k)*2
        eor     f:BANK_A*$10000+(7-k)*2,x
        sta     a:0+(7-k)*2,y
        lda     f:BANK_A*$10000+16+(7-k)*2,x
        eor     a:16+(7-k)*2,y
        and     masks+(7-k)*2
        eor     f:BANK_A*$10000+16+(7-k)*2,x
        sta     a:16+(7-k)*2,y
        .endrepeat
        plb
        rts

.macro  fixed_shape bank
        .local  row, entry, in, before, skip, done, nr, handlers, whole, w1, w2, off, out, thru, lite, soft, plain, pn, before_whole
        a8
        lda     rp+2
        pha
        plb
        sta     f:$004314
        lda     #bank
        sta     f:$002183
        a16
        ldy     rp
        a8
        lda     a:5,y           ; rows after the first
        sec
        sbc     a:4,y
        sta     tyend
        stz     tyend+1
        a16
        tya
        clc
        adc     #8
        sta     sp_
        bra     row
off:    bmi     nr
out:    rts
nr:     inc     sp_
        inc     sp_
        inc     ty
        dec     tyend
        bmi     out
row:    lda     ty
        cmp     #H/8
        bcs     off
        asl     a
        tax
        lda     f:$7E0000+CLO,x
        cmp     #$FFFF
        beq     nr
        sec
        sbc     pw
        bpl     :+
        lda     #0
:       sta     clo
        lda     f:$7E0000+CHI,x
        sec
        sbc     pw
        bmi     nr
        sta     chi
        ldy     sp_
        lda     a:0,y
        tay
entry:  lda     a:0,y           ; where
        cmp     chi
        beq     in
        bcs     nr              ; beyond the dirty part, or the end
in:     cmp     clo
        bcc     before
        adc     yy             ; carry is set
        dec     a
        sta     d_
        tya
        clc
        adc     a:4,y
        sta     nexty
        ldx     a:2,y
        jmp     (handlers,x)
before: ldx     a:2,y
        beq     before_whole
        cpx     #70
        bne     skip
        jmp     plain
before_whole:
        adc     a:4,y           ; whole tiles from there on may go into it. Carry is clear
        sbc     #5
        cmp     clo
        beq     skip
        bcc     skip
        lda     a:0,y
        clc
        adc     yy
        sta     d_
        tya
        clc
        adc     a:4,y
        sta     nexty
        jmp     whole
skip:   tya
        clc
        adc     a:4,y
        tay
        bra     entry
whole:  lda     a:0,y
        cmp     clo
        bcs     w1
        lda     clo
w1:     sta     r0              ; from here
        lda     a:0,y
        clc
        adc     a:4,y
        sec
        sbc     #6
        sta     r1              ; to there
        lda     chi
        clc
        adc     #32
        cmp     r1
        bcs     w2
        sta     r1
w2:     lda     r0
        clc
        adc     yy
        sta     f:$002181
        lda     r0
        sec
        sbc     a:0,y
        sta     r0              ; so much of it is left out
        tya
        clc
        adc     #6
        adc     r0
        sta     f:$004312
        lda     r1
        sec
        sbc     r0
        sbc     a:0,y
        sta     f:$004315
        a8
        lda     #2
        sta     f:$00420B
        a16
        ldy     nexty
        jmp     entry
handlers:
        .addr   whole
        .repeat 8, i
        .addr   .ident(.sprintf("mj%d_%d", bank, i))
        .endrepeat
        .repeat 8, i
        .addr   .ident(.sprintf("oj%d_%d", bank, i))
        .endrepeat
        .addr   thru, lite
        .repeat 8
        .addr   soft
        .endrepeat
        .repeat 8, i
        .addr   .ident(.sprintf("lj%d_%d", bank, i))
        .endrepeat
        .addr   plain
        .repeat 8, i
        .addr   .ident(.sprintf("nj%d_%d", bank, i))
        .endrepeat
        .repeat 8, i
        .ident(.sprintf("nj%d_%d", bank, i)):
        ldx     a:6,y
        lda     f:full,x
        sta     c
        lda     f:full23,x
        sta     c23
        ldx     d_
        .if i < 7
        jmp     .ident(.sprintf("nk%d_%d", bank, i))
        .endif
        .endrepeat
        .repeat 8, k
        .ident(.sprintf("nk%d_%d", bank, 7-k)):
        lda     f:bank*$10000+(7-k)*2,x
        eor     c
        and     a:8+(7-k)*2,y
        eor     c
        sta     f:bank*$10000+(7-k)*2,x
        lda     f:bank*$10000+16+(7-k)*2,x
        eor     c23
        and     a:8+(7-k)*2,y
        eor     c23
        sta     f:bank*$10000+16+(7-k)*2,x
        .endrepeat
        ldy     nexty
        jmp     entry
plain:  lda     a:0,y           ; tiles of one colour
        clc
        adc     a:8,y
        sta     r1
        lda     a:0,y
        cmp     clo
        bcs     :+
        lda     clo
:       sta     r0
        cmp     r1
        bcs     pn              ; it ends before
        lda     chi
        clc
        adc     #32
        cmp     r1
        bcs     :+
        sta     r1
:       lda     r0
        clc
        adc     yy
        sta     f:$002181
        lda     a:6,y
        clc
        adc     #.loword(plain_tiles)
        sta     f:$004312
        lda     r1
        sec
        sbc     r0
        sta     f:$004315
        a8
        lda     #^plain_tiles
        sta     f:$004314
        lda     #2
        sta     f:$00420B
        lda     rp+2
        sta     f:$004314
        a16
pn:     tya
        clc
        adc     #10
        tay
        jmp     entry
soft:   jsr     see_through
        ldy     nexty
        jmp     entry
        .repeat 8, i
        .ident(.sprintf("lj%d_%d", bank, i)):
        ldx     d_
        .if i < 7
        jmp     .ident(.sprintf("lk%d_%d", bank, i))
        .endif
        .endrepeat
        .repeat 8, k
        .ident(.sprintf("lk%d_%d", bank, 7-k)):
        lda     f:bank*$10000+16+(7-k)*2,x
        ora     a:6+(7-k)*2,y
        sta     f:bank*$10000+16+(7-k)*2,x
        .endrepeat
        ldy     nexty
        jmp     entry
thru:   lda     d_              ; page 0 shows
        sec
        sbc     dst
        tax
        ldy     d_
        phb
        lda     #31
        mvn     #BANK_A, #bank
        plb
        ldy     nexty
        jmp     entry
lite:   ldx     d_              ; bit 3 of all its colours
        .repeat 8, i
        lda     f:bank*$10000+16+i*2,x
        ora     #$FF00
        sta     f:bank*$10000+16+i*2,x
        .endrepeat
        ldy     nexty
        jmp     entry
        .repeat 8, i
        .ident(.sprintf("mj%d_%d", bank, i)):
        ldx     d_
        .if i < 7
        jmp     .ident(.sprintf("mk%d_%d", bank, i))
        .endif
        .endrepeat
        .repeat 8, k            ; lines of a tile, from the last to the first
        .ident(.sprintf("mk%d_%d", bank, 7-k)):
        lda     f:bank*$10000+(7-k)*2,x
        and     a:6+(7-k)*6,y
        ora     a:8+(7-k)*6,y
        sta     f:bank*$10000+(7-k)*2,x
        lda     f:bank*$10000+16+(7-k)*2,x
        and     a:6+(7-k)*6,y
        ora     a:10+(7-k)*6,y
        sta     f:bank*$10000+16+(7-k)*2,x
        .endrepeat
        ldy     nexty
        jmp     entry
        .repeat 8, i
        .ident(.sprintf("oj%d_%d", bank, i)):
        ldx     d_
        .if i < 7
        jmp     .ident(.sprintf("ok%d_%d", bank, i))
        .endif
        .endrepeat
        .repeat 8, k
        .ident(.sprintf("ok%d_%d", bank, 7-k)):
        lda     a:6+(7-k)*4,y
        sta     f:bank*$10000+(7-k)*2,x
        lda     a:8+(7-k)*4,y
        sta     f:bank*$10000+16+(7-k)*2,x
        .endrepeat
        ldy     nexty
        jmp     entry
.endmacro
fixed_a: fixed_shape BANK_A
fixed_b: fixed_shape BANK_B

; The lines of the record at rp, from px and py on.
moves:  ldy     #4
        lda     px
        clc
        adc     [rp],y
        sta     pw
        ldy     #8
        lda     [rp],y
        sta     lines_
        ldy     #10
        lda     py
        bpl     @first
@up:    jsr     @pass           ; above the picture
        dec     lines_
        bne     *+5
        jmp     @ret
        inc     py
        bmi     @up
@first: lda     py
        sta     yy
@strip: lda     yy              ; eight lines in a row of tiles
        cmp     #H
        bcc     *+5
        jmp     @ret
        asl     a
        tax
        lda     f:row_of,x
        clc
        adc     dst
        sta     row
        lda     yy
        lsr     a
        lsr     a
        lsr     a
        tax
        lda     f:$7E0000+HI,x
        and     #$FF
        asl     a
        asl     a
        asl     a
        ora     #7
        sta     rcol
        lda     f:$7E0000+LO,x
        and     #$FF
        asl     a
        asl     a
        asl     a
        sta     lcol
        cmp     rcol
        bcs     @none
        ldx     #2              ; which of them: all, part or none of the shape
        lda     px
        bmi     :+
        cmp     lcol
        bcc     :+
        lda     pw
        cmp     rcol
        beq     @whole
        bcc     @whole
:       lda     px
        bmi     :+
        cmp     rcol
        beq     :+
        bcs     @none
:       lda     pw
        bmi     @none
        cmp     lcol
        bcs     @which
@none:  ldx     #4
        bra     @which
@whole: ldx     #0
        lda     px
        xba
        ora     px
        sta     oxx
@which: stx     how
@line:  ldx     how
        cpx     #4
        beq     @no
        lda     [rp],y
        iny
        and     #$FF
        beq     @next
        sta     rn
        jmp     (@runs,x)
@no:    jsr     @pass
@next:  dec     lines_
        beq     @ret
        inc     row
        inc     row
        inc     yy
        lda     yy
        and     #7
        bne     @line
        jmp     @strip
@ret:   rts
@pass:  lda     [rp],y          ; over a line
        iny
        and     #$FF
        sta     t
        asl     a
        adc     t
        sty     t
        adc     t
        tay
        rts
@runs:  .addr   @run, @part

@part:  lda     [rp],y          ; a run that has to be cut
        iny
        iny
        sta     xx
        and     #$FF
        clc
        adc     px
        bmi     :+
        cmp     lcol
        bcs     :++
:       lda     lcol
:       sta     x1
        lda     xx+1
        and     #$FF
        clc
        adc     px
        bmi     @cut
        cmp     rcol
        bcc     :+
        lda     rcol
:       cmp     x1
        bcc     @cut
        xba
        ora     x1
        bra     @have
@cut:   iny
        dec     rn
        bne     @part
        jmp     @next

@run:   lda     [rp],y
        iny
        iny
        clc
        adc     oxx
@have:  sta     xx
        and     #$FF
        asl     a
        tax
        lda     f:keep_left,x
        sta     ml
        lda     f:tile_of,x
        adc     row
        sta     d_
        lda     xx+1
        and     #$FF
        asl     a
        tax
        lda     f:keep_right,x
        sta     mr
        lda     f:tile_of,x
        adc     row
        sta     e_
        lda     [rp],y
        iny
        and     #$FF
        asl     a
        tax
        cpx     #32
        bcs     @odd
        lda     f:full,x
        sta     c
        lda     f:full23,x
        sta     c23
        ldx     d_
        cpx     e_
        bne     @more
        lda     ml
        ora     mr
        sta     mr
@last:  lda     a:0,x
        eor     c
        and     mr
        eor     c
        sta     a:0,x
        lda     a:16,x
        eor     c23
        and     mr
        eor     c23
        sta     a:16,x
        dec     rn
        beq     :+
        ldx     how
        jmp     (@runs,x)
:       jmp     @next
@more:  lda     a:0,x
        eor     c
        and     ml
        eor     c
        sta     a:0,x
        lda     a:16,x
        eor     c23
        and     ml
        eor     c23
        sta     a:16,x
@fill:  txa
        clc
        adc     #32
        tax
        cpx     e_
        beq     @last
        lda     c
        sta     a:0,x
        lda     c23
        sta     a:16,x
        bra     @fill
@odd:   txa
        lsr     a
        sta     kind
        sty     ysave
        lda     xx
        and     #$FF
        sta     x1
        lda     xx+1
        and     #$FF
        jsr     span_any
        ldy     ysave
        dec     rn
        beq     :+
        ldx     how
        jmp     (@runs,x)
:       jmp     @next

; --- to the screen -------------------------------------------------------------------------------------------------------
hand_over:                      ; the page last shown: what of it the interrupt has to send
        lda     a:IRQ_D+hidden
        and     #$FF
        beq     :+
        lda     #$3000
:       sta     t2
        ldy     #0
        ldx     #0
@r:     lda     a:UHI,x
        and     #$FF
        sta     t
        lda     a:ULO,x
        and     #$FF
        cmp     t
        beq     :+
        bcs     @n
:       sta     u
        phx
        txa
        asl     a
        tax
        lda     u
        asl     a
        asl     a
        asl     a
        asl     a
        asl     a
        clc
        adc     f:row_at_,x
        tax
        adc     pa+6
        sta     UPS,y
        txa
        lsr     a
        adc     t2
        sta     UPS+2,y
        lda     t
        sec
        sbc     u
        inc     a
        asl     a
        asl     a
        asl     a
        asl     a
        asl     a
        sta     UPS+4,y
        tya
        clc
        adc     #6
        tay
        plx
@n:     inx
        cpx     #H/8
        bne     @r
        sty     UPE
        stz     UPN
        ldx     #18
:       lda     #$FFFF
        sta     a:ULO,x
        stz     a:UHI,x
        dex
        dex
        bpl     :-
        rts
