; Beyond the Fissure for the Super Nintendo with an SA-1 in the cartridge, a second and faster processor of the same kind.
;
; The SA-1 runs the game's bytecode and draws, as our engine for the Mega Drive does (../megadrive/main.c), in the
; cartridge's memory. The console's own processor copies finished pictures to the screen, reads the controller and keeps
; the sound going. A picture is 224x160, two pixels in a byte, 128 bytes from a line to the next.
;
; What both processors see, at $3000 (and at 0 for the SA-1), is written with its name below.
;
; With PLAIN it is for a cartridge without that chip: the console's processor does all of it. The pages are in the
; console's own memory, as tiles. What the interrupt needs is in a first page of its own, and it feeds the sound.
.p816
.a16
.i16

.macro a8
        sep     #$20
        .a8
.endmacro
.macro a16
        rep     #$20
        .a16
.endmacro

.if .defined(PLAIN)
BOTH    = $1640
BANK_A  = $7F                   ; page 0, and the two that take turns on the screen
BANK_B  = $7E                   ; page 2, and the lists
LAST_AT = $A000                 ; in bank A
LISTS   = $7E2000
STACK   = $15FF
IRQ_D   = $1800
PITCH   = $04                   ; high byte: 8000 samples a second
.else
BOTH    = $3640
BANK_A  = $40
BANK_B  = $41
LAST_AT = 0
LISTS   = $418000
STACK   = $07FF
IRQ_D   = 0
PITCH   = $08                   ; 16000
.endif
PAGE    = $5000
H       = 160
W       = 224
STRIDE  = 128
; LISTS: what is still to be drawn, 16 bytes each, 2048 * 2 bytes a page
MOST_TODO = 255

; --- shared ----------------------------------------------------------------------------------------------------------
clock   = BOTH+$00                 ; pictures of the console's since the start
request = BOTH+$02                 ; 1: a picture is waiting for the screen
rbank   = BOTH+$04
raddr   = BOTH+$06
rpal    = BOTH+$08                 ; its colours: address, bank; bank 0 for as they are
rpalb   = BOTH+$0A
joy     = BOTH+$0C
tapped  = BOTH+$0E                 ; pressed since the game last looked
qw      = BOTH+$10                 ; sounds asked for: 8 entries of sound, voice and volume
qr      = BOTH+$12
stats   = BOTH+$14                 ; for the tests: pictures shown, left out, latest, ticks
queue   = BOTH+$20

; --- the SA-1's own ---------------------------------------------------------------------------------------------------
        .zeropage
code:   .res 4
shapes: .res 4
actors: .res 4
palettes: .res 4
p:      .res 4                  ; shapes are read from here
kxp:    .res 4
kyp:    .res 4
t:      .res 2
t2:     .res 2
u:      .res 2
part_next: .res 2
stopped: .res 2
pal_next: .res 2
colours: .res 4
front:  .res 2                  ; pages by number * 2
drawp:  .res 2
due:    .res 2
late:   .res 2
left_out: .res 2
ti:     .res 2
pc_:    .res 2
csp:    .res 2
op:     .res 2
ca:     .res 2
cb:     .res 2
cto:    .res 2
cfrom:  .res 2
at:     .res 2
ax_:    .res 2
ay_:    .res 2
az:     .res 2
abank:  .res 4
cn:     .res 2
da_:    .res 2
db_:    .res 2
fp:     .res 2
fleft:  .res 2
fptr:   .res 2
cnt:    .res 8                  ; by page: things to draw,
base:   .res 8                  ; and what comes before them: 0 nothing, 2 a fill, 4 a copy
from:   .res 8
fill:   .res 8
pa:     .res 8                  ; where pages are. The fourth is the one last shown
pb:     .res 8
dst:    .res 2
rows:   .res 2
sx:     .res 2
sy:     .res 2
zoom:   .res 2
colour: .res 2
kind:   .res 2
sleft:  .res 2
next_:  .res 2                  ; not `at`: an instruction that adds a shape may first have others drawn
n_:     .res 2
half:   .res 2
bw:     .res 2
bh:     .res 2
c:      .res 2
beyond: .res 2
li:     .res 2
ri:     .res 2
eleft:  .res 2
yat:    .res 2
h_:     .res 2
af:     .res 2
ai:     .res 2
bf:     .res 2
bi:     .res 2
daf:    .res 2
dai:    .res 2
dbf:    .res 2
dbi:    .res 2
inv:    .res 2
row:    .res 2
x1:     .res 2
x2:     .res 2
ml:     .res 2
mr:     .res 2
wl:     .res 2
wd:     .res 2
key:    .res 2
before: .res 2
shift:  .res 2
ry:     .res 2
c23:    .res 2
wr:     .res 2
k1:     .res 2
k2:     .res 2
.if .defined(PLAIN)
lat:    .res 2                  ; a page's list, and its end
lend:   .res 2
bidn:   .res 2
.endif
.if .defined(BTF_REPLAY)
rat:    .res 2
rused:  .res 2
.endif
zend:
cx_     = $00F8                 ; corners: x and y, 4 bytes each. Up to 52: to $1C7
cy_     = $00FA
calls   = $01C8                 ; 28 deep
var     = $0200
task    = $0400
task_next = $0480
off     = $0500
off_next = $0580

.if .defined(PLAIN)
.assert zend <= $F0, lderror, "the first page is full"
.else
.assert zend <= $F8, lderror, "the SA-1's first page is full"
.endif

        .code
.if .not .defined(PLAIN)
        .import __RAMCODE_SIZE__, __RAMCODE_LOAD__, __RAMCODE_RUN__
.endif
; =====================================================================================================================
; The SA-1
; =====================================================================================================================
sa1:    sei
        clc
        xce
        rep     #$38
        ldx     #STACK
        txs
        lda     #0
        tcd
        phk
        plb
.if .not .defined(PLAIN)
        a8
        lda     #$80
        sta     $2227
        lda     #$FF
        sta     $222A
        stz     $2225
        stz     $2209
        stz     $220A
        stz     $2250
        lda     #$B1            ; it turns pictures into tiles while they are copied
        sta     $2230
        a16
.endif
        ldx     #$05FE
:       stz     a:0,x
        dex
        dex
        bpl     :-
        ldx     #0
        txa
:       sta     f:BANK_A*$10000,x
        inx
        inx
        bne     :-
        ldx     #$2000
:       sta     f:BANK_B*$10000,x
        inx
        inx
        bne     :-
        lda     #PAGE
        sta     pa+2
        lda     #2*PAGE
        sta     pa+4
        lda     #LAST_AT
        sta     pa+6
        lda     #BANK_A
        sta     pb
        sta     pb+2
        sta     pb+4
.if .defined(PLAIN)
        sta     pb+6
        lda     #BANK_B
        sta     pb+4
        jsr     redraw_start
.else
        lda     #BANK_B
        sta     pb+6
.endif
        lda     #$81
        sta     var+$54*2
        lda     #$10
        sta     var+$BC*2
        lda     #$80
        sta     var+$C6*2
        lda     #4000
        sta     var+$F2*2
        lda     #33
        sta     var+$DC*2
        lda     #$FF
        sta     pal_next
        lda     #2
        sta     front
        sta     drawp
        lda     #16001
        sta     part_next
        jsr     now
        sta     due
.if .defined(PLAIN)
        cli
.endif

mainloop:
        lda     part_next
        beq     :+
        jsr     start_part
        stz     part_next
:
.if .defined(PLAIN)
        lda     changed
        beq     @same
        stz     changed
        ldy     #0
        ldx     #0
@t:     lda     off_next,x
        sta     off,x
        lda     task_next,x
        cmp     #$FFFF
        beq     @n
        cmp     #$FFFE
        bne     :+
        lda     #$FFFF
:       sta     task,x
        lda     #$FFFF
        sta     task_next,x
@n:     lda     off,x
        bne     :+
        lda     task,x
        cmp     #$FFFF
        beq     :+
        txa
        sta     RUN,y
        iny
        iny
:       inx
        inx
        cpx     #128
        bne     @t
        lda     #$FFFF
        sta     RUN,y
@same:
.else
       ldx     #126
@t:     lda     off_next,x
        sta     off,x
        lda     task_next,x
        cmp     #$FFFF
        beq     @n
        cmp     #$FFFE
        bne     :+
        lda     #$FFFF
:       sta     task,x
        lda     #$FFFF
        sta     task_next,x
@n:     dex
        dex
        bpl     @t
.endif
        inc     stats+6
        jsr     keys
        ldx     #0
        lda     key
        bit     #8
        beq     :+
        dex
        bra     @ud
:       bit     #4
        beq     @ud
        inx
@ud:    stx     var+$FB*2
        stx     var+$E5*2
        ldx     #0
        bit     #1
        beq     :+
        inx
        bra     @lr
:       bit     #2
        beq     @lr
        dex
@lr:    stx     var+$FC*2
        and     #15
        sta     var+$FD*2
        ldx     #0
        ldy     key
        cpy     #16
        bcc     :+
        ora     #$80
        inx
:       sta     var+$FE*2
        stx     var+$FA*2
.if .defined(PLAIN)
        stz     runp
@r:     ldx     runp
        lda     RUN,x
        bmi     @all
        inx
        inx
        stx     runp
        sta     ti
        tax
        lda     task,x
        cmp     #$FFFF
        beq     @r
        tay
        stz     csp
        jsr     next
        phk
        plb
        ldx     ti
        sta     task,x
        lda     stopped
        beq     @r
        jmp     halt
@all:   jmp     mainloop
.else
        ldx     #0
@r:     stx     ti
        lda     off,x
        bne     @skip
        lda     task,x
        cmp     #$FFFF
        beq     @skip
        tay
        stz     csp
        jsr     next
        ldx     ti
        sta     task,x
        lda     stopped
        bne     halt
@skip:  ldx     ti
        inx
        inx
        cpx     #128
        bne     @r
        jmp     mainloop
.endif

halt:   lda     #5
        sta     left_out
        lda     #$FE
        jsr     show
:       bra     :-

now:    lda     clock           ; in 300ths of a second
        asl     a
        asl     a
        clc
        adc     clock
        rts

start_part:
        pha
        jsr     quiet
        pla
        sec
        sbc     #16000
        cmp     #9
        bne     :+
        dec     a
:       asl     a
        asl     a
        asl     a
        asl     a
        tax
        .repeat 2, i
        lda     f:parts+i*2,x
        sta     palettes+i*2
        lda     f:parts+4+i*2,x
        sta     code+i*2
        lda     f:parts+8+i*2,x
        sta     shapes+i*2
        lda     f:parts+12+i*2,x
        sta     actors+i*2
        .endrepeat
        lda     #20
        sta     var+$E4*2
        ldx     #126
:       lda     #$FFFF
        sta     task,x
        sta     task_next,x
        stz     off,x
        stz     off_next,x
        dex
        dex
        bpl     :-
.if .defined(PLAIN)
        lda     code            ; the script's first instruction
        sta     task
        stz     code
        lda     #1
        sta     changed
.else
        stz     task
.endif
        rts

keys:                           ; right, left, down, up, action
.if .defined(BTF_REPLAY)
        stz     key
        ldx     rat
@again: lda     f:replay,x
        beq     @end
        cmp     rused
        bne     :+
        stz     rused
        inx
        inx
        inx
        inx
        stx     rat
        bra     @again
:       inc     rused
        lda     f:replay+2,x
        sta     key
@end:   rts
.else
        lda     tapped
        stz     tapped
        ora     joy
        sta     t
        lda     before
        eor     #$FFFF
        and     t
        bit     #$1000
        beq     @go
        lda     #0              ; pause: the sound stands still too
        jsr     pitch
@wait:  lda     t
        sta     before
        lda     clock
:       cmp     clock
        beq     :-
        lda     joy
        sta     t
        lda     before
        eor     #$FFFF
        and     t
        bit     #$1000
        beq     @wait
        lda     #PITCH*256
        jsr     pitch
        jsr     now
        sta     due
        stz     tapped
@go:    lda     t
        sta     before
        ldx     #0
        bit     #$0100
        beq     :+
        inx
        bra     @v
:       bit     #$0200
        beq     @v
        ldx     #2
@v:     stx     key
        bit     #$0400
        beq     :+
        tax
        lda     #4
        tsb     key
        txa
:       bit     #$08C0          ; up, A, X
        beq     :+
        tax
        lda     #8
        tsb     key
        txa
:       bit     #$C000          ; B, Y
        beq     :+
        lda     #16
        tsb     key
:       rts
.endif

; --- sounds are asked for --------------------------------------------------------------------------------------------
pitch:  sta     t2
        lda     #$FFFD
        bra     ask
quiet:  lda     #$FFFF
ask:    pha                     ; A: which; t2: voice, and volume above it
:       lda     qw
        clc
        adc     #4
        and     #28
        cmp     qr
        beq     :-
        ldx     qw
        sta     u
        pla
        sta     queue,x
        lda     t2
        sta     queue+2,x
        lda     u
        sta     qw
        rts

; --- the bytecode ----------------------------------------------------------------------------------------------------
.macro  byte                    ; the next byte
        lda     [code],y
        iny
        and     #$FF
.endmacro
.macro  bytex                   ; and as the place of a variable, in X
        byte
        asl     a
        tax
.endmacro
.macro  word
        lda     [code],y
        iny
        iny
        xba
.endmacro

.if .not .defined(PLAIN)
next:   lda     [code],y
        iny
        bit     #$80
        beq     :+
        jmp     draw_short
:       bit     #$40
        beq     :+
        jmp     draw_long
:       and     #$FF
        cmp     #$1B
        bcs     bad
        asl     a
        tax
        jmp     (ops,x)
bad:    lda     #1
        sta     stopped
op11:   lda     #$FFFF
        rts
op06:   tya
        rts
op00:   bytex
        word
        sta     var,x
        bra     next
op01:   bytex
        phx
        bytex
        lda     var,x
        plx
        sta     var,x
        bra     next
op02:   bytex
        phx
        bytex
        lda     var,x
        plx
        clc
        adc     var,x
        sta     var,x
        bra     next
op03:   bytex
        word
        clc
        adc     var,x
        sta     var,x
        jmp     next
op04:   word
        pha
        ldx     csp
        tya
        sta     calls,x
        inx
        inx
        stx     csp
        ply
        jmp     next
op05:   ldx     csp
        dex
        dex
        stx     csp
        ldy     calls,x
        jmp     next
op07:   word
        tay
        jmp     next
.endif
op08:   bytex
        word
        sta     task_next,x
.if .defined(PLAIN)
        sta     changed         ; an address, or $FFFE: not 0
.endif
        jmp     next
.if .not .defined(PLAIN)
op09:   bytex
        dec     var,x
        beq     :+
        word
        tay
        jmp     next
:       iny
        iny
        jmp     next
op0a:   byte
        sta     op
        bytex
        lda     var,x
        sta     cb
        lda     op
        bit     #$80
        beq     :+
        bytex
        lda     var,x
        bra     @got
:       bit     #$40
        beq     :+
        word
        bra     @got
:       byte
@got:   sta     ca
        word
        sta     t
        lda     op
        and     #7
        asl     a
        tax
        cpx     #12
        bcs     @no
        lda     cb
        jmp     (@how,x)
@how:   .addr   @eq, @ne, @gt, @ge, @lt, @le
@eq:    cmp     ca
        beq     @yes
        jmp     next
@ne:    cmp     ca
        bne     @yes
        jmp     next
@gt:    cmp     ca
        beq     @no
@ge:    sec
        sbc     ca
        bvc     :+
        eor     #$8000
:       bpl     @yes
@no:    jmp     next
@le:    cmp     ca
        beq     @yes
@lt:    sec
        sbc     ca
        bvc     :+
        eor     #$8000
:       bpl     @no
@yes:   ldy     t
        jmp     next
.endif
op0b:   byte
        sta     pal_next
        iny
        jmp     next
op0c:   byte
        sta     ca
.if .defined(PLAIN)
        lda     #1
        sta     changed
.endif
        byte
        and     #63
        sta     cb
        byte
        sta     t
@l:     lda     cb
        cmp     ca
        bcc     @end
        lda     ca
        inc     ca
        asl     a
        tax
        lda     t
        cmp     #2
        beq     @stop
        bcs     @l
        sta     off_next,x
        bra     @l
@stop:  lda     #$FFFE
        sta     task_next,x
        bra     @l
@end:   jmp     next
op0d:   byte
        jsr     page
        stx     drawp
        jmp     next
op0e:   byte
        jsr     page
        byte
        and     #15
        sty     pc_
        stx     cto
        asl     a
.if .not .defined(PLAIN)
        tax
        lda     f:full,x
.endif
        pha
        ldx     cto
        jsr     changing
        ldx     cto
        pla
        sta     fill,x
        lda     #2
        sta     base,x
        stz     cnt,x
        ldy     pc_
        jmp     next
op0f:   byte
        sta     cfrom
        byte
        jsr     page
        stx     cto
        sty     pc_
        lda     cfrom
        cmp     #$FE
        bcs     @whole
        and     #$BF
        bit     #$80
        bne     @scroll
@whole: jsr     page
@dup:   ldy     cto
        jsr     duplicate
@done:  ldy     pc_
        jmp     next
.if .defined(PLAIN)
@scroll:
        and     #3              ; it is done when the page is needed, like everything else
        jsr     page
        stx     cfrom
        cpx     cto
        beq     @done
        lda     var+$F9*2
        bmi     @up
        cmp     #200
        bcs     @done
        asl     a
        tax
        lda     f:ky+2048,x
        bra     @by
@up:    eor     #$FFFF
        inc     a
        cmp     #200
        bcs     @done
        asl     a
        tax
        lda     f:ky+2048,x
        eor     #$FFFF
        inc     a
@by:    ldx     cfrom
        cmp     #0
        beq     @dup
        sta     cn
        lda     HELD            ; two pages may share the target, a part of it each. Then nothing of what it was is left,
        beq     @first          ; and pictures that are left out need none of this
        dec     a
        cmp     cto
        bne     @other
        lda     cn
        eor     HFILL
        bpl     @other
        lda     cn
        sec
        sbc     HFILL
        bpl     :+
        eor     #$FFFF
        inc     a
:       cmp     #H+1
        bcs     @other
        stz     HELD
        lda     cn
        pha
        ldx     HFROM
        ldy     cto
        jsr     duplicate
        ldx     cfrom
        ldy     cto
        jsr     duplicate
        ldx     cto
        lda     #8
        sta     base,x
        lda     HFROM
        sta     from,x
        lda     HFILL
        sta     fill,x
        lda     cfrom
        sta     FROM2,x
        pla
        sta     FILL2,x
        jmp     @done
@other: lda     cn
        pha
        jsr     let_go
        pla
        sta     cn
@first: lda     cto
        inc     a
        sta     HELD
        lda     cfrom
        sta     HFROM
        lda     cn
        sta     HFILL
        jmp     @done
.else
@scroll:
        and     #3
        jsr     page
        stx     cfrom
        cpx     cto
        beq     @done
        lda     var+$F9*2
        bmi     @up
        cmp     #200
        bcs     @done
        asl     a
        tax
        lda     f:ky+2048,x
        ldx     cfrom
        cmp     #0
        beq     @dup
        jsr     @both
        sta     t
        lda     #H
        sec
        sbc     t
        sta     rows
        ldx     cto
        lda     t
        jsr     lines
        clc
        adc     pa,x
        tay
        ldx     cfrom
        lda     pa,x
        bra     @move
@up:    eor     #$FFFF
        inc     a
        cmp     #200
        bcs     @done
        asl     a
        tax
        lda     f:ky+2048,x
        ldx     cfrom
        cmp     #0
        beq     @dup
        jsr     @both
        sta     t
        lda     #H
        sec
        sbc     t
        sta     rows
        ldx     cto
        ldy     pa,x
        ldx     cfrom
        lda     t
        jsr     lines
        clc
        adc     pa,x
@move:  pha
        lda     pb,x
        sta     t
        ldx     cto
        lda     pb,x
        plx
        jsr     copy_rows
        jmp     @done
@both:  sta     shift
        pha
        ldx     cto
        jsr     changing
        ldx     cfrom
        jsr     finish
        ldx     cto
        jsr     finish
        pla
        rts
.endif
op10:   byte
        sty     pc_
        jsr     show
        ldy     pc_
        jmp     next
.if .not .defined(PLAIN)
op12:
op1a:   tya
        clc
        adc     #5
        tay
        jmp     next
op13:   bytex
        phx
        bytex
        lda     var,x
        sta     t
        plx
        lda     var,x
        sec
        sbc     t
        sta     var,x
        jmp     next
op14:   bytex
        word
        and     var,x
        sta     var,x
        jmp     next
op15:   bytex
        word
        ora     var,x
        sta     var,x
        jmp     next
op16:   bytex
        word
        and     #15
        beq     @no
        sta     t
        lda     var,x
:       asl     a
        dec     t
        bne     :-
        sta     var,x
@no:    jmp     next
op17:   bytex
        word
        and     #15
        beq     @no
        sta     t
        lda     var,x
:       lsr     a
        dec     t
        bne     :-
        sta     var,x
@no:    jmp     next
.endif
op18:   byte                    ; the high byte of the number is 0
        byte
        xba
        sta     t
        byte
        ora     t
        sta     ca              ; number and note, as in the table
        byte
        xba
        sta     t2
        byte
        and     #3
        ora     t2
        sta     t2
        sty     pc_
        bit     #$FF00
        beq     @found          ; volume 0: any will do
        ldx     #0
@l:     lda     f:sound_keys,x
        cmp     ca
        beq     @found
        inx
        inx
        cpx     #SOUNDS*2
        bne     @l
        lda     t2              ; not there: only silence for the voice
        and     #$FF
        sta     t2
@found: txa
        jsr     ask
        ldy     pc_
        jmp     next
op19:   word
        cmp     #0
        beq     @quiet
        cmp     #16000
        bcc     @no
        sta     part_next
@no:    jmp     next
@quiet: jsr     quiet
        jmp     next
.if .not .defined(PLAIN)
ops:    .addr   op00, op01, op02, op03, op04, op05, op06, op07, op08, op09, op0a, op0b, op0c, op0d, op0e, op0f
        .addr   op10, op11, op12, op13, op14, op15, op16, op17, op18, op19, op1a

.endif
page:   cmp     #$FF            ; A as the game says it, to X. 1 and 2 are the same here
        beq     @1
        cmp     #$FE
        beq     @f
        and     #3
        beq     @0
        cmp     #3
        beq     @3
@1:     ldx     #2
        rts
@f:     ldx     front
        rts
@0:     ldx     #0
        rts
@3:     ldx     #4
        rts

.if .not .defined(PLAIN)
draw_short:
        and     #$FF
        xba
        sta     t
        byte
        ora     t
        asl     a
        sta     at
        byte
        sta     ax_
        byte
        sta     ay_
        cmp     #200
        bcc     :+
        sbc     #199
        clc
        adc     ax_
        sta     ax_
        lda     #199
        sta     ay_
:       lda     #64
        sta     az
        ldx     shapes
        lda     shapes+2
add_:   stx     abank
        sta     abank+2
        sty     pc_
        ldx     drawp
        jsr     changing
        ldx     drawp
        lda     cnt,x
        cmp     #MOST_TODO
        bne     :+
        jsr     finish
        ldx     drawp
:       lda     cnt,x
        inc     cnt,x
        asl     a
        asl     a
        asl     a
        asl     a
        sta     t
        txa
        xba
        asl     a
        asl     a
        asl     a
        clc
        adc     t
        tax
        lda     at
        sta     f:LISTS,x
        lda     abank
        sta     f:LISTS+2,x
        lda     abank+2
        sta     f:LISTS+4,x
        lda     ax_
        sta     f:LISTS+6,x
        lda     ay_
        sta     f:LISTS+8,x
        lda     az
        sta     f:LISTS+10,x
        ldy     pc_
        jmp     next

draw_long:
        and     #$FF
        sta     op
        word
        asl     a
        sta     at
        lda     op
        bit     #$20
        bne     @small
        bit     #$10
        bne     :+
        word
        bra     @x
:       bytex
        lda     var,x
        bra     @x
@small: and     #$10            ; 256 more
        asl     a
        asl     a
        asl     a
        asl     a
        sta     t
        byte
        ora     t
@x:     sta     ax_
        lda     op
        bit     #8
        bne     @small2
        bit     #4
        bne     :+
        word
        bra     @y
:       bytex
        lda     var,x
        bra     @y
@small2:
        byte
@y:     sta     ay_
        lda     #64
        sta     az
        lda     op
        and     #3
        beq     @plain
        cmp     #2
        beq     @z
        bcs     @actor
        bytex
        lda     var,x
        bra     :+
@z:     byte
:       sta     az
@plain: ldx     shapes
        lda     shapes+2
        jmp     add_
@actor: ldx     actors
        lda     actors+2
        jmp     add_

.endif

; --- drawing later, or not at all: see the Mega Drive's ----------------------------------------------------------------
changing:                       ; page X is about to change: whoever still has to read it as it is does so now
.if .defined(PLAIN)
        lda     HELD
        beq     :+
        jsr     let_go
:
.endif
        stx     cn
        ldx     #0
@l:     cpx     cn
        beq     @n
        lda     base,x
        cmp     #4              ; or 6, a scrolled one
        bcc     @b
        lda     from,x
        cmp     cn
        beq     @f
.if .defined(PLAIN)
        lda     base,x
        cmp     #8
        bne     @b
        lda     FROM2,x
        cmp     cn
        beq     @f
.endif
@b:     lda     cn
        bne     @n
        lda     cnt,x
        beq     @n
@f:     phx
        lda     cn
        pha
        jsr     finish
        pla
        sta     cn
        plx
@n:     inx
        inx
        cpx     #6
        bne     @l
        rts

duplicate:                      ; page X to page Y
.if .defined(PLAIN)
        lda     HELD
        beq     :+
        jsr     let_go
:
.endif
        stx     da_
        sty     db_
        cpx     db_
        beq     @no
        ldx     db_
        jsr     changing
        ldx     da_
        lda     base,x
        ora     cnt,x
        beq     :+
        jsr     finish
:       ldx     db_
        stz     cnt,x
        lda     #4
        sta     base,x
        lda     da_
        sta     from,x
@no:    rts

.if .not .defined(PLAIN)
finish: cpx     #0              ; do what is to be done to page X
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
@go:    stx     fp
        lda     base,x
        beq     @shapes
        stz     base,x
        ldy     #H
        sty     rows
        cmp     #2
        bne     @copy
        lda     fill,x
        sta     c
        ldy     pa,x
        lda     pb,x
        jsr     fill_rows
        bra     @shapes
@copy:  ldy     pa,x
        lda     pb,x
        pha
        lda     from,x
        tax
        lda     pb,x
        sta     t
        lda     pa,x
        tax
        pla
        jsr     copy_rows
@shapes:
        ldx     fp
        lda     cnt,x
        beq     @none
        sta     fleft
        lda     pa,x
        sta     dst
        phb
        a8
        lda     pb,x
        pha
        plb
        a16
        txa
        xba
        asl     a
        asl     a
        asl     a
        sta     fptr
@l:     ldx     fptr
        lda     f:LISTS+2,x
        sta     p
        lda     f:LISTS+4,x
        sta     p+2
        lda     f:LISTS+6,x
        sta     sx
        lda     f:LISTS+8,x
        sta     sy
        lda     f:LISTS+10,x
        sta     zoom
        lda     f:LISTS,x
        tay
        txa
        clc
        adc     #16
        sta     fptr
        lda     #$FF
        sta     colour
        jsr     shape
        dec     fleft
        bne     @l
        plb
        ldx     fp
        stz     cnt,x
@none:  rts

.endif

; --- the screen --------------------------------------------------------------------------------------------------------
show:   cmp     #$FE
        beq     :+
        jsr     page
        stx     front
:       stz     var+$F7*2
        lda     var+$FF*2
        asl     a
        clc
        adc     var+$FF*2
        asl     a
        clc
        adc     due
        sta     due
        lda     pal_next
        cmp     #$FF
        beq     :+
        and     #31
        asl     a
        asl     a
        asl     a
        asl     a
        asl     a
        clc
        adc     palettes
        sta     colours
        lda     palettes+2
        adc     #0
        sta     colours+2
        lda     #$FF
        sta     pal_next
:       jsr     now
        sec
        sbc     due
        sta     late
        bmi     @draw
        cmp     stats+4
        bcc     :+
        sta     stats+4
:       cmp     #7              ; 300ths of a second: later than this, a picture is left out
        bcc     @draw
        lda     left_out
        cmp     #5              ; but no more than so many in a row
        bcs     @draw
        inc     left_out
        inc     stats+2
        rts
@draw:  stz     left_out
        ldx     front
        jsr     finish
        lda     late
        bmi     :+
        cmp     #101
        bcc     :+
        jsr     now             ; too far behind to catch up: do not try
        sta     due
:       ldx     #6
        jsr     changing
:       lda     request         ; the picture before this one is on its way to the screen
        bne     :-
        ldx     front
        cpx     #2
        bne     @other
        ldx     pa+2            ; the page and the one last shown change places
        lda     pa+6
        sta     pa+2
        stx     pa+6
        ldx     pb+2
        lda     pb+6
        sta     pb+2
        stx     pb+6
.if .defined(PLAIN)
        .repeat 3, i
        ldx     OL+2+i*8
        lda     OL+6+i*8
        sta     OL+2+i*8
        stx     OL+6+i*8
        .endrepeat
.endif
        lda     #4
        sta     base+2
        lda     #6
        sta     from+2
        stz     cnt+2
        bra     @wait
@other: ldy     #H
        sty     rows
        lda     pb,x
        sta     t
        lda     pa,x
        tax
        ldy     pa+6
        lda     pb+6
        jsr     copy_rows
.if .defined(PLAIN)
        lda     #$FFFF          ; the pages and the screen are not in step any more
        sta     OB+2
        sta     OB+6
        jsr     all_rows
        jsr     owe
.endif
@wait:
.if .defined(PLAIN)
        jsr     hand_over
@wait_:
.endif
        jsr     now
        sec
.if .defined(PLAIN)
        sbc     due
        bmi     @wait_
.else
        sbc     due
        bmi     @wait
.endif
        lda     pa+6
        sta     raddr
        lda     pb+6
        sta     rbank
        lda     colours
        sta     rpal
        lda     colours+2
        sta     rpalb
        inc     stats
        lda     #1
        sta     request
        rts

; --- drawing -------------------------------------------------------------------------------------------------------------
.if .defined(PLAIN)
        .include "plain.s"
        .include "redraw.s"
        .include "script.s"
.else
lines:  xba                     ; A * 128
        lsr     a
        rts

fill_rows:                      ; rows from Y in bank A, with c
        phb
        a8
        pha
        plb
        a16
@r:     lda     c
        .repeat W/4, i
        sta     a:i*2,y
        .endrepeat
        tya
        clc
        adc     #STRIDE
        tay
        dec     rows
        beq     :+
        jmp     @r
:       plb
        rts

copy_rows:                      ; rows from X in bank t to Y in bank A
        phb
        a8
        pha
        plb
        a16
        lda     t
        cmp     #$40
        beq     @r40
        jmp     @r41
        .repeat 2, k
        .if k = 0
@r40:
        .else
@r41:
        .endif
        .repeat W/4, i
        lda     f:$400000+k*$10000+i*2,x
        sta     a:i*2,y
        .endrepeat
        txa
        clc
        adc     #STRIDE
        tax
        tya
        clc
        adc     #STRIDE
        tay
        dec     rows
        beq     :+
        .if k = 0
        jmp     @r40
        .else
        jmp     @r41
        .endif
:       plb
        rts
        .endrepeat

.endif

.macro  scaled                  ; A times zoom / 64
        ldx     zoom
        cpx     #64
        beq     *+5
        jsr     multiply
.endmacro
.if .not .defined(PLAIN)
multiply:                       ; A * zoom / 64
        sta     f:$002251
        lda     zoom
        sta     f:$002253
        nop
        nop
        lda     f:$002307
        asl     a
        asl     a
        sta     t2
        lda     f:$002306
        and     #$C0
        asl     a
        asl     a
        xba
        ora     t2
        rts

.endif

.macro  sbyte                   ; the next byte of a shape
        lda     [p],y
        iny
        and     #$FF
.endmacro

shape:  sbyte                   ; the shape at Y, at sx and sy, with zoom and colour
        cmp     #$C0
        bcc     @group
        sta     kind
        lda     colour
        bit     #$80
        beq     :+
        lda     kind
        and     #$3F
:       sta     kind
        jmp     polygon
@group: and     #$3F
        cmp     #2
        beq     :+
        rts
:       sbyte
        scaled
        eor     #$FFFF
        sec
        adc     sx
        sta     sx
        sbyte
        scaled
        eor     #$FFFF
        sec
        adc     sy
        sta     sy
        sbyte
        sta     sleft
@l:     lda     [p],y
        iny
        iny
        xba
        sta     next_
        lda     sx
        pha
        lda     sy
        pha
        lda     sleft
        pha
        sbyte
        scaled
        clc
        adc     sx
        sta     sx
        sbyte
        scaled
        clc
        adc     sy
        sta     sy
        lda     #$FF
        sta     colour
        lda     next_
        bpl     :+
        lda     [p],y
        iny
        iny
        and     #$7F
        sta     colour
:       phy
        lda     next_
        asl     a
        tay
        jsr     shape
        ply
        pla
        sta     sleft
        pla
        sta     sy
        pla
        sta     sx
        dec     sleft
        bpl     @l
        rts

out:    rts
polygon:
        sbyte
        scaled
        sta     bw
        sbyte
        scaled
        sta     bh
        sbyte
        sta     n_
        cmp     #4
        bcc     out
        cmp     #51
        bcs     out
        lda     bw
        lsr     a
        sta     t
        lda     sx
        sec
        sbc     t
        bmi     :+
        cmp     #320
        bcs     out
:       sta     t
        clc
        adc     bw
        bmi     out
        lda     t
        asl     a
        clc
        adc     #.loword(kx)+2048
        sta     kxp
        lda     bh
        lsr     a
        sta     t
        lda     sy
        sec
        sbc     t
        bmi     :+
        cmp     #200
        bcs     out
:       sta     t
        clc
        adc     bh
        bmi     out
        lda     t
        asl     a
        clc
        adc     #.loword(ky)+2048
        sta     kyp
        lda     #^kx
        sta     kxp+2
        sta     kyp+2
        lda     kind
        and     #15
        asl     a
        tax
        lda     f:full,x
        sta     c
.if .defined(PLAIN)
        lda     f:full23,x
        sta     c23
.endif
        lda     bw
        bne     @poly
        lda     bh
        cmp     #1
        bne     @poly
        lda     n_
        cmp     #4
        bne     @poly
        lda     [kxp]
        sta     x1
        sta     x2
        lda     [kyp]
        jmp     line

@poly:  stz     beyond
        lda     n_
        lsr     a
        sta     half
        sta     t
        ldx     #0
        lda     zoom
        cmp     #64
        bne     @zoomed
@a:     lda     [p],y
        iny
        iny
        phy
        sta     u
        and     #$FF
        asl     a
        tay
        lda     [kxp],y
        sta     cx_,x
        tsb     beyond          ; the sign is all that counts
        lda     #W-1
        sec
        sbc     cx_,x
        tsb     beyond
        lda     u+1
        and     #$FF
        asl     a
        tay
        lda     [kyp],y
        sta     cy_,x
        ply
        inx
        inx
        inx
        inx
        dec     t
        bne     @a
        lda     half            ; the other side has its corners on the same lines
        sta     t
@b:     lda     [p],y
        iny
        iny
        phy
        and     #$FF
        asl     a
        tay
        lda     [kxp],y
        sta     cx_,x
        tsb     beyond
        lda     #W-1
        sec
        sbc     cx_,x
        tsb     beyond
        ply
        inx
        inx
        inx
        inx
        dec     t
        bne     @b
        bra     @corners
@zoomed:
        lda     [p],y
        iny
        iny
        phy
        sta     u
        and     #$FF
        jsr     multiply
        asl     a
        tay
        lda     [kxp],y
        sta     cx_,x
        tsb     beyond
        lda     #W-1
        sec
        sbc     cx_,x
        tsb     beyond
        lda     u+1
        and     #$FF
        jsr     multiply
        asl     a
        tay
        lda     [kyp],y
        sta     cy_,x
        ply
        inx
        inx
        inx
        inx
        dec     t
        bne     @zoomed
        lda     half
        sta     t
@d:     lda     [p],y
        iny
        iny
        phy
        and     #$FF
        jsr     multiply
        asl     a
        tay
        lda     [kxp],y
        sta     cx_,x
        tsb     beyond
        lda     #W-1
        sec
        sbc     cx_,x
        tsb     beyond
        ply
        inx
        inx
        inx
        inx
        dec     t
        bne     @d
@corners:                       ; X is 4 behind the last
        dex
        dex
        dex
        dex
        stx     li
        stz     ri
        lda     half
        dec     a
        sta     eleft
        asl     a
        asl     a
        tax
        lda     cy_
        sta     yat
        cmp     cy_,x
        beq     @flat
        jmp     edges
@flat:  ldx     li              ; too low to have a line of its own left at this size: give it one
        lda     cx_,x
        sta     x1
        sta     x2
@m:     lda     cx_,x
        sec
        sbc     x1
        bpl     :+
        lda     cx_,x
        sta     x1
:       lda     x2
        sec
        sbc     cx_,x
        bpl     :+
        lda     cx_,x
        sta     x2
:       dex
        dex
        dex
        dex
        bpl     @m
        lda     yat

line:   cmp     #H              ; one line at A, from x1 to x2
        bcc     *+5
        jmp     none
.if .defined(PLAIN)
        jsr     row_at
.else
        jsr     lines
        clc
        adc     dst
        sta     row
.endif
span_clip:
        lda     x1
        bpl     :+
        stz     x1
:       lda     x2
        bmi     none
        cmp     #W
        bcc     :+
        lda     #W-1
        sta     x2
:       cmp     x1
        bmi     none
.if .defined(PLAIN)
        jmp     span_any
none:   rts
.else
        asl     a               ; the line from x1 to x2 in row
        tax
        lda     f:keep_right,x
        sta     mr
        lda     f:word_of,x
        sta     wd
        lda     x1
        asl     a
        tax
        lda     f:keep_left,x
        sta     ml
        lda     f:word_of,x
        sta     wl
        clc
        adc     row
        tay
        lda     wd
        sec
        sbc     wl
        sta     wd              ; bytes from the first word to the last
        lda     kind
        cmp     #16
        beq     light
        bcs     through
        ldx     wd
        beq     @same
        lda     a:0,y
        eor     c
        and     ml
        eor     c
        sta     a:0,y
@l:     iny
        iny
        dex
        dex
        beq     @end
        lda     c
        sta     a:0,y
        bra     @l
@same:  lda     ml
        ora     mr
        sta     mr
@end:   lda     a:0,y
        eor     c
        and     mr
        eor     c
        sta     a:0,y
none:   rts

light:  ldx     wd              ; colour 16 lightens what is there
        bne     @l
        lda     ml
        ora     mr
        sta     mr
        bra     @end
@l:     lda     ml
        eor     #$FFFF
        and     #$8888
        ora     a:0,y
        sta     a:0,y
        stz     ml
        iny
        iny
        dex
        dex
        bne     @l
@end:   lda     mr
        eor     #$FFFF
        and     #$8888
        ora     a:0,y
        sta     a:0,y
        rts

through:                        ; 17 and more show the background, page 0, through
        tya
        sec
        sbc     dst
        tax
        lda     wd
        bne     @l
        lda     ml
        ora     mr
        sta     mr
        bra     @end
@l:     lda     f:$400000,x
        eor     a:0,y
        and     ml
        eor     f:$400000,x
        sta     a:0,y
        stz     ml
        inx
        inx
        iny
        iny
        dec     wd
        dec     wd
        bne     @l
@end:   lda     f:$400000,x
        eor     a:0,y
        and     mr
        eor     f:$400000,x
        sta     a:0,y
        rts

.endif

edges:  ldx     ri              ; from one corner to the next, on both sides
        lda     cy_+4,x
        sec
        sbc     cy_,x
        bmi     @flat
        bne     :+
@flat:  jmp     edge_done
:       sta     h_
        lda     cx_,x
        sta     bi
        lda     cx_+4,x
        sec
        sbc     cx_,x
        sta     dbi
        ldx     li
        lda     cx_,x
        sta     ai
        lda     cx_-4,x
        sec
        sbc     cx_,x
        sta     dai
        lda     #$7FFF
        sta     af
        inc     a
        sta     bf
        lda     h_
        cmp     #1
        bne     @slope
        stz     dai
        stz     daf
        stz     dbi
        stz     dbf
        bra     @sloped
@slope:
.if .defined(PLAIN)
        jsr     slopes
.else
        asl     a
        tax
        lda     f:inverse,x
        sta     f:$002251
        sta     inv
        lda     dai
        sta     f:$002253
        nop
        nop
        lda     f:$002306
        asl     a
        sta     daf
        lda     f:$002308
        rol     a
        sta     dai
        lda     inv
        sta     f:$002251
        lda     dbi
        sta     f:$002253
        nop
        nop
        lda     f:$002306
        asl     a
        sta     dbf
        lda     f:$002308
        rol     a
        sta     dbi
.endif
@sloped:
        lda     yat
        bpl     @below
@above: lda     af              ; the lines above the picture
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
        inc     yat
        dec     h_
        bne     *+5
        jmp     @flat
        lda     yat
        bmi     @above
@below: cmp     #H
        bcc     :+
        rts
:       clc
        adc     h_
        cmp     #H+1
        bcc     :+
        lda     #H
        sec
        sbc     yat
        sta     h_
:       lda     yat
.if .defined(PLAIN)
        jsr     row_at
.else
        jsr     lines
        clc
        adc     dst
        sta     row
.endif
        lda     yat
        clc
        adc     h_
        sta     yat
        lda     kind
        cmp     #16
        bcs     @odd
        lda     beyond
        bmi     :+
        jmp     inside
:
@odd:   lda     ai
        sta     x1
        lda     bi
        sta     x2
        jsr     span_clip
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
.if .defined(PLAIN)
        jsr     row_next
.else
        lda     row
        clc
        adc     #STRIDE
        sta     row
.endif
        dec     h_
        bne     @odd
edge_done:  lda     li
        sec
        sbc     #4
        sta     li
        lda     ri
        clc
        adc     #4
        sta     ri
        dec     eleft
        beq     :+
        lda     yat
        bmi     :++
        cmp     #H
        bcc     :++
:       rts
:       jmp     edges

.if .not .defined(PLAIN)
inside: lda     bi              ; one colour, and nothing beyond the picture's sides: this is where the time goes
        cmp     ai
        bpl     *+5
        jmp     in_no
        asl     a
        tax
        lda     f:keep_right,x
        sta     mr
        lda     f:word_of,x
        sta     wd
        lda     ai
        asl     a
        tax
        lda     f:keep_left,x
        sta     ml
        lda     f:word_of,x
        sta     wl
        clc
        adc     row
        tay
        lda     wd
        sec
        sbc     wl
        beq     in_same
        sta     wd
        tax
        lda     a:0,y
        eor     c
        and     ml
        eor     c
        sta     a:0,y
        lda     c
        jmp     (chain,x)
in_same:  lda     ml
        ora     mr
        sta     mr
        jmp     in_end
        .repeat W/4-2, i
        .ident(.sprintf("fill%d", W/4-2-i)):
        sta     a:2*(W/4-2-i),y
        .endrepeat
fill0:  tya
        clc
        adc     wd
        tay
in_end:   lda     a:0,y
        eor     c
        and     mr
        eor     c
        sta     a:0,y
in_no:    lda     row
        clc
        adc     #STRIDE
        sta     row
        dec     h_
        beq     in_done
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
in_done:  jmp     edge_done
chain:  .addr   0
        .repeat W/4-1, i
        .addr   .ident(.sprintf("fill%d", i))
        .endrepeat

.endif

        .rodata
full:   .repeat 16, i
        .if .defined(PLAIN)
        .word   (i & 1) * $FF + ((i >> 1) & 1) * $FF00
        .else
        .word   i * $1111
        .endif
        .endrepeat
.if .defined(PLAIN)
full23: .repeat 16, i
        .word   ((i >> 2) & 1) * $FF + ((i >> 3) & 1) * $FF00
        .endrepeat
row_at_:
        .repeat H/8, i
        .word   i * W * 4
        .endrepeat
row_of: .repeat H, i
        .word   (i / 8) * W * 4 + (i & 7) * 2
        .endrepeat
.endif
        .include "data.inc"

; =====================================================================================================================
; The console's own processor
; =====================================================================================================================
; its first page
src     = $10                   ; a sound is read from here
v2      = $14                   ; voice * 2
bufat   = $16
pieces  = $18
seq     = $1A
events  = $1C
last    = $1E
want    = $20
vol     = $22
bit_    = $24
small   = $26                   ; 3 bytes
phase   = $2A
hidden  = $2C
tmp     = $2E
busy    = $50
tmp2    = $52
vact    = $30                   ; by voice: playing, where it goes on, the half to fill next
vptr    = $38
vbank   = $40
vhalf   = $48
PART    = 80*STRIDE             ; half a picture
BUDGET  = 896*12                ; bytes that go to the screen at a time, and a row more at most
PICTURE_END = 194               ; the line after the picture

        .code
        .a8
        .i16
reset:  sei
        clc
        xce
.if .defined(PLAIN)
        jml     $800000 + :+    ; where the cartridge is read faster
:
.endif
        rep     #$38
        .a16
        ldx     #$1FFF
        txs
        lda     #0
        tcd
        phk
        plb
        a8
        lda     #$80
        sta     $2100
        stz     $4200
        stz     $420B
        stz     $420C
        lda     #1
        sta     $420D
        ldx     #$2101
:       stz     a:0,x
        stz     a:0,x
        inx
        cpx     #$2134
        bne     :-
.if .not .defined(PLAIN)
        ; the SA-1's cartridge
        lda     #$20
        sta     $2200
        stz     $2201
        lda     #$A0
        sta     $2202
        stz     $2220
        lda     #1
        sta     $2221
        inc     a
        sta     $2222
        inc     a
        sta     $2223
        stz     $2224
        lda     #$80
        sta     $2226
        stz     $2228
        lda     #$FF
        sta     $2229
.endif
        a16
.if .defined(PLAIN)
        ldx     #$1FF0
.else
        ldx     #$1FFE - $1000
.endif
:       stz     a:0,x
        dex
        dex
        bpl     :-
        ldx     #$3E
:       stz     a:clock,x
        dex
        dex
        bpl     :-
.if .not .defined(PLAIN)
        ldx     #(__RAMCODE_SIZE__ + 1) & $FFFE
:       lda     f:__RAMCODE_LOAD__,x
        sta     a:__RAMCODE_RUN__,x
        dex
        dex
        bpl     :-
.endif
        ; the screen
        a8
        lda     #$80
        sta     $2115
        ldx     #0
        stx     $2116
        a16
:       stz     $2118
        inx
        bpl     :-
.if .defined(PLAIN)
BLACK   = 560
.else
BLACK   = 640
.endif
        ldy     #BLACK*16       ; black, for around the picture, after each of the two pictures
        jsr     black
        ldy     #$3000 + BLACK*16
        jsr     black
        ldx     #$5C00
        stx     $2116
        ldx     #0
@map:   txa
        and     #31
        sec
        sbc     #2
        cmp     #28
        bcs     @around
        sta     tmp
        txa
        sec
        sbc     #4*32
        cmp     #20*32
        bcs     @around
.if .defined(PLAIN)
        and     #$FFE0          ; 28 tiles in a row
        lsr     a
        lsr     a
        lsr     a
        sta     tmp2
        asl     a
        asl     a
        asl     a
        sec
        sbc     tmp2
        clc
        adc     tmp
.else
        and     #$FFE0
        ora     tmp
.endif
        bra     :+
@around:
        lda     #$0400 + BLACK
:       sta     $2118
        inx
        cpx     #1024
        bne     @map
        a8
        stz     $2121
        ldx     #512
:       stz     $2122
        dex
        bne     :-
        lda     #1
        sta     $2105
        lda     #$5C
        sta     $2107
        lda     #$FF
        sta     $210E
        sta     $210E
        lda     #1
        sta     $212C
.if .defined(PLAIN)
        a16
        lda     #IRQ_D
        tcd
        a8
        jsr     sound_start
        lda     #PICTURE_END
        sta     $4209
        stz     $420A
        lda     $4211
        lda     #$21
        sta     $4200
        jmp     sa1
.else
        jsr     sound_start
        a16
        lda     #sa1
        sta     $2203
        a8
        stz     $2200           ; go
        lda     #PICTURE_END
        sta     $4209
        stz     $420A
        lda     #$21
        sta     $4200
        cli
        jmp     serve
.endif
        .a16
black:  sty     $2116
        lda     #$00FF
        ldx     #8
:       sta     $2118
        dex
        bne     :-
        rts
        .a8

sound_start:                    ; hands the sound processor its program, as its own first program wants it
        ldx     #$BBAA
:       cpx     $2140
        bne     :-
        ldx     #$0200
        stx     $2142
        lda     #1
        sta     $2141
        lda     #$CC
        sta     $2140
:       cmp     $2140
        bne     :-
        ldx     #0
@l:     lda     f:driver,x
        sta     $2141
        txa
        sta     $2140
:       cmp     $2140
        bne     :-
        inx
        cpx     #driver_end-driver
        bne     @l
        ldy     #$0200
        sty     $2142
        stz     $2141
        txa
        inc     a
        bne     :+
        inc     a
:       sta     $2140
:       cmp     $2140
        bne     :-
        stz     $2140
:       lda     $2140
        bne     :-
        stz     seq
        ldx     #0
@r:     lda     f:settings,x
        cmp     #$FF
        beq     @dir
        xba
        lda     f:settings+1,x
        xba
        phx
        jsr     chip
        plx
        inx
        inx
        bra     @r
@dir:   ldx     #0              ; where the voices' first halves are
@d:     txa
        asl     a
        sta     tmp
        asl     a
        clc
        adc     tmp
        clc
        adc     #$08
        sta     small+1
        stz     small
        stz     small+2
        stx     v2
        phx
        lda     v2
        asl     a
        asl     a
        sta     bufat
        lda     #4
        sta     bufat+1
        jsr     send_small
        plx
        inx
        cpx     #4
        bne     @d
        rts

        .rodata
settings:                       ; the sound chip's registers
        .byte   $6C,$20, $0C,$7F, $1C,$7F, $2C,0, $3C,0, $4C,0, $5C,$FF, $2D,0, $3D,0, $4D,0, $5D,$04
        .repeat 4, i
        .byte   i*16,0, i*16+1,0, i*16+2,0, i*16+3,PITCH, i*16+4,i, i*16+5,0, i*16+7,$7F
        .endrepeat
        .byte   $5C,0, $FF
driver: .incbin "spc.bin"
driver_end:

; --- in the console's own memory, to leave the cartridge to the SA-1 ------------------------------------------------------
.if .not .defined(PLAIN)
        .segment "RAMCODE"
.endif
        .a8
        .i16
kick:   inc     seq
        lda     seq
        sta     $2140
:       cmp     $2140
        bne     :-
        rts
chip:   sta     $2142           ; register A, and what to put there in B
        xba
        sta     $2143
        stz     $2141
        bra     kick
send_small:
        ldx     #IRQ_D + small
        stx     src
        stz     src+2
        lda     #3
        bra     send
send_piece:
        lda     #252
send:   sta     $2141           ; A bytes from s to bufat
        sta     tmp
        stz     tmp+1
        ldx     bufat
        stx     $2142
        jsr     kick
        ldy     #0
@l:     lda     [src],y
        sta     $2141
        iny
        lda     [src],y
        sta     $2142
        iny
        lda     [src],y
        sta     $2143
        iny
        inc     seq
        lda     seq
        sta     $2140
:       cmp     $2140
        bne     :-
        cpy     tmp
        bne     @l
        rts

refill: ldx     v2              ; the next chunk of the voice's sound, to the half that is not playing. Carry: there was one
        lda     vact,x
        bne     :+
        clc
        rts
:       a16
        lda     vptr,x
        sta     src
        lda     vbank,x
        sta     src+2
@again: lda     [src]
        and     #$FF
        beq     @end
        cmp     #$FF
        bne     @some
        ldy     #1
        lda     [src],y
        sta     tmp
        ldy     #3
        lda     [src],y
        and     #$FF
        sta     src+2
        lda     tmp
        sta     src
        bra     @again
@end:   ldx     v2
        stz     vact,x
        a8
        clc
        rts
        .a16
@some:  sta     pieces
        lda     v2              ; $800 + voice * $600
        asl     a
        clc
        adc     v2
        adc     #8
        xba
        clc
        adc     vhalf,x
        sta     bufat
        lda     #1
@on:    clc
        adc     src
        sta     src
        lda     src+2
        adc     #0
        sta     src+2
        lda     pieces
        beq     @full
        dec     pieces
        a8
        jsr     send_piece
        a16
        lda     bufat
        clc
        adc     #252
        sta     bufat
        lda     #252
        bra     @on
@full:  ldx     v2
        lda     src
        sta     vptr,x
        lda     src+2
        sta     vbank,x
        a8
        sec
        rts

follow: lda     v2              ; when the half that plays ends, on to the one just filled; and that one is next to be filled after it
        asl     a
        clc
        adc     v2
        adc     #8
        sta     small           ; high byte of the first half
        stz     small+1
        ldx     v2
        clc
        adc     vhalf+1,x
        sta     small+2
        lda     v2
        asl     a
        clc
        adc     #1
        sta     bufat
        lda     #4
        sta     bufat+1
        jsr     send_small
        ldx     v2
        lda     vhalf+1,x
        eor     #3
        sta     vhalf+1,x
        rts

serve:  ldx     qr
        cpx     qw
        bne     @asked
@port:  lda     $2141
        cmp     $2141
        bne     @port
        eor     last
        and     #15
.if .defined(PLAIN)
        bne     :+
        rts
:
.else
        beq     serve
.endif
        sta     events
        lda     #1
        sta     bit_
        ldx     #0
@v:     stx     v2
        lda     events
        and     bit_
        beq     @n
        lda     last
        eor     bit_
        sta     last
        jsr     refill
        bcc     @n
        jsr     follow
@n:     asl     bit_
        ldx     v2
        inx
        inx
        cpx     #8
        bne     @v
        bra     serve

@asked: a16
        lda     queue,x
        sta     want
        lda     queue+2,x
        sta     vol             ; the voice, and the volume above it
        txa
        clc
        adc     #4
        and     #28
        sta     qr
        lda     want
        cmp     #$FFFF
        beq     @silence
        cmp     #$FFFD
        beq     @pitch
        lda     vol
        and     #3
        tax
        asl     a
        sta     v2
        a8
        lda     f:bits,x
        sta     bit_
        jsr     stop
        lda     vol+1
        bne     @play
        jmp     serve
        .a16
@silence:
        ldx     #6
@s:     stx     v2
        txa
        lsr     a
        tax
        a8
        lda     f:bits,x
        sta     bit_
        jsr     stop
        ldx     v2
        dex
        dex
        a16
        bpl     @s
        a8
        jmp     serve
        .a16
@pitch: a8
        ldx     #$03
@p:     lda     vol+1
        xba
        txa
        phx
        jsr     chip
        plx
        a16
        txa
        clc
        adc     #$10
        tax
        a8
        cpx     #$43
        bne     @p
        jmp     serve

@play:  cmp     #64
        bcc     :+
        lda     #63
:       sta     vol+1
        lsr     a
        clc
        adc     vol+1
        sta     vol+1           ; 0 to 94
        a16
        lda     want            ; twice its place in the table
        asl     a
        tay
        ldx     v2
        phx
        tyx
        lda     f:sound_at,x
        tay
        lda     f:sound_at+2,x
        plx
        sta     vbank,x
        sty     vptr,x
        stz     vhalf,x
.if .defined(PLAIN)
        ldx     want
        lda     f:sound_pitch,x
        sta     want
        lda     v2
        asl     a
        asl     a
        asl     a
        ora     #2
        a8
        pha
        lda     want
        xba
        lda     1,s
        jsr     chip
        lda     want+1
        xba
        pla
        inc     a
        jsr     chip
        ldx     v2
.endif
        a8
        lda     #1
        sta     vact,x
        jsr     refill
        lda     #0
        xba
        lda     #$5C
        jsr     chip            ; no voice is being let go
        lda     vol+1
        xba
        lda     v2
        asl     a
        asl     a
        asl     a
        pha
        jsr     chip
        lda     vol+1
        xba
        pla
        inc     a
        jsr     chip
        lda     bit_
        xba
        lda     #$4C
        jsr     chip            ; play
        lda     #0
        xba
        lda     #$2C
        jsr     chip            ; these two only take the time it needs for that
        lda     #0
        xba
        lda     #$3C
        jsr     chip
        lda     $2141
        eor     last
        and     bit_
        eor     last
        sta     last
        ldx     v2
        lda     #3
        sta     vhalf+1,x
        jsr     refill
        bcc     :+
        jsr     follow
:       jmp     serve

stop:   ldx     v2              ; voice v2 / 2, its bit in bit_
        stz     vact,x
        lda     #0
        xba
        lda     v2
        asl     a
        asl     a
        asl     a
        pha
        jsr     chip
        lda     #0
        xba
        pla
        inc     a
        jsr     chip
        lda     bit_
        xba
        lda     #$5C
        jmp     chip

irq:
.if .defined(PLAIN)
        jml     $800000 + irq_
irq_:
.endif
        rep     #$30            ; below the picture: from here to its next first line the screen can be written to
        .a16
        pha
        phx
        phy
        phb
        phd
        lda     #IRQ_D
        tcd
        phk
        plb
        a8
        lda     $4211
        bmi     :+
        jmp     @out
:       a16
        inc     clock
        lda     $4218
        sta     joy
        ora     tapped
        sta     tapped
        a8
        lda     request
        bne     *+5
        jmp     @out
.if .defined(PLAIN)
        lda     #$80
        sta     $2100
        ldx     #$1801
        stx     $4300
        lda     #BANK_A
        sta     $4304
        a16
        stz     phase
@up:    ldx     UPN
        cpx     UPE
        beq     @sent
        lda     phase
        cmp     #BUDGET         ; the rest with the next picture of the console's
        bcs     @more
        adc     a:UPS+4,x
        sta     phase
        lda     a:UPS+4,x
        sta     $4305
        lda     a:UPS,x
        sta     $4302
        lda     a:UPS+2,x
        sta     $2116
        txa
        adc     #6
        sta     UPN
        a8
        lda     #1
        sta     $420B
        a16
        bra     @up
@more:  a8
        jmp     @on
@sent:  a8
.else
        lda     #$80
        sta     $2100
        lda     #$15            ; 16 colours, 32 tiles wide
        sta     $2231
        ldx     raddr
        lda     phase
        beq     :+
        a16
        txa
        clc
        adc     #80*STRIDE
        tax
        a8
:       stx     $2232
        stx     $4302
        lda     rbank
        sta     $2234
        sta     $4304
        ldx     #$0600
        stx     $2235           ; it begins
:       lda     $2300
        and     #$20
        beq     :-
        ldx     #0
        lda     hidden
        beq     :+
        ldx     #$3000
:       lda     phase
        beq     :+
        a16
        txa
        clc
        adc     #PART/2
        tax
        a8
:       stx     $2116
        ldx     #$1801
        stx     $4300
        ldx     #PART
        stx     $4305
        lda     #1
        sta     $420B
        lda     #$95
        sta     $2231
        lda     #$20
        sta     $2202
        lda     phase
        eor     #1
        sta     phase
        bne     @on
.endif
        lda     hidden          ; both halves are there
        beq     :+
        lda     #3
:       sta     $210B
        lda     hidden
        eor     #1
        sta     hidden
        lda     rpalb
        beq     :+
        sta     $4304
        ldx     rpal
        stx     $4302
        ldx     #$2200
        stx     $4300
        ldx     #32
        stx     $4305
        stz     $2121
        lda     #1
        sta     $420B
:       a16
        stz     request
        a8
@on:    lda     #$0F
        sta     $2100
@out:
.if .defined(PLAIN)
        a8
        lda     busy            ; the sound: it may take longer than a picture, which goes on in between
        bne     @was
        inc     busy
        cli
        jsr     serve
        sei
        stz     busy
@was:
.endif
        rep     #$30
        .a16
        pld
        plb
        ply
        plx
        pla
nothing: rti

        .rodata
bits:   .byte   1, 2, 4, 8

        .segment "HEADER"
        .byte   "BT", "BTFE", 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
        .byte   "BEYOND THE FISSURE   "
.if .defined(PLAIN)
        .byte   $31, $00, $0C, $00, $01, $33, $00
.else
        .byte   $23, $34, $0C, $07, $01, $33, $00
.endif
        .word   $FFFF, 0
        .word   0, 0, none, none, none, none, 0, irq
        .word   0, 0, none, 0, none, none, reset, none
