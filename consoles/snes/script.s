; Without the SA-1: the scripts, as script.py has put them. Y is where the next instruction is, the data bank is the
; script's. The variables are read through their long address.
VARS    = $7E0000 + var
safe    = abank                 ; not 0: nobody is waiting for page drawp to be read before it changes
changed = abank + 2             ; tasks were started, stopped or held
runp    = shapes
RUN     = $07A0                 ; the tasks that run, their numbers * 2, and $FFFF

.macro  go_on n
        ldx     a:n,y
        .if n > 3
        tya
        clc
        adc     #n
        tay
        .else
        .repeat n
        iny
        .endrepeat
        .endif
        jmp     (ops,x)
.endmacro

next:   pei     (code+1)        ; after an instruction that needed the data bank for the engine
        plb
        plb
        go_on   0
raw:    iny                     ; those with their own bytes
        iny
        phk
        plb
        stz     safe
        jmp     (raw_ops,x)

goto:   lda     a:2,y
        tay
        go_on   0
seti:   lda     a:4,y
        ldx     a:2,y
        sta     f:VARS,x
        go_on   6
setv:   ldx     a:4,y
        lda     f:VARS,x
        ldx     a:2,y
        sta     f:VARS,x
        go_on   6
addi:   ldx     a:2,y
        lda     f:VARS,x
        clc
        adc     a:4,y
        sta     f:VARS,x
        go_on   6
addv:   ldx     a:4,y
        lda     f:VARS,x
        ldx     a:2,y
        clc
        adc     f:VARS,x
        sta     f:VARS,x
        go_on   6
subv:   ldx     a:4,y
        lda     f:VARS,x
        eor     #$FFFF
        ldx     a:2,y
        sec
        adc     f:VARS,x
        sta     f:VARS,x
        go_on   6
andi:   ldx     a:2,y
        lda     f:VARS,x
        and     a:4,y
        sta     f:VARS,x
        go_on   6
ori:    ldx     a:2,y
        lda     f:VARS,x
        ora     a:4,y
        sta     f:VARS,x
        go_on   6
shl:    ldx     a:4,y
        beq     sh_no
        stx     t
        ldx     a:2,y
        lda     f:VARS,x
:       asl     a
        dec     t
        bne     :-
        sta     f:VARS,x
sh_no:  go_on   6
shr:    ldx     a:4,y
        beq     sh_no
        stx     t
        ldx     a:2,y
        lda     f:VARS,x
:       lsr     a
        dec     t
        bne     :-
        sta     f:VARS,x
        go_on   6
call:   ldx     csp
        tya
        clc
        adc     #4
        sta     f:$7E0000+calls,x
        inx
        inx
        stx     csp
        lda     a:2,y
        tay
        go_on   0
ret:    ldx     csp
        dex
        dex
        stx     csp
        lda     f:$7E0000+calls,x
        tay
        go_on   0
pause:  iny
        iny
        tya
        rts
end:    lda     #$FFFF
        rts
loop:   ldx     a:2,y
        lda     f:VARS,x
        dec     a
        sta     f:VARS,x
        bne     :+
        go_on   6
:       lda     a:4,y
        tay
        go_on   0

.macro  below_ kind, taken      ; with a sign
        .local  yes
        ldx     a:2,y
        lda     f:VARS,x
        sec
        .if kind
        ldx     a:4,y
        sbc     f:VARS,x
        .else
        sbc     a:4,y
        .endif
        bvc     :+
        eor     #$8000
:       .if taken
        bmi     there
        .else
        bpl     there
        .endif
        go_on   8
.endmacro
.macro  equal_ kind, taken
        ldx     a:2,y
        lda     f:VARS,x
        .if kind
        ldx     a:4,y
        cmp     f:VARS,x
        .else
        cmp     a:4,y
        .endif
        .if taken
        beq     there
        .else
        bne     there
        .endif
        go_on   8
.endmacro
eqi:    equal_  0, 1
eqv:    equal_  1, 1
nei:    equal_  0, 0
nev:    equal_  1, 0
there:  lda     a:6,y
        tay
        go_on   0
gei:    below_  0, 0
gev:    below_  1, 0
lti:    below_  0, 1
ltv:    below_  1, 1

.macro  draw_ xk, yk, zk
        .if xk
        ldx     a:6,y
        lda     f:VARS,x
        .else
        lda     a:6,y
        .endif
        sta     ax_
        .if yk
        ldx     a:8,y
        lda     f:VARS,x
        .else
        lda     a:8,y
        .endif
        sta     ay_
        .if zk
        ldx     a:10,y
        lda     f:VARS,x
        .else
        lda     a:10,y
        .endif
.endmacro
drawvii: draw_  1, 0, 0
        jmp     adding
drawivi: draw_  0, 1, 0
        jmp     adding
drawvvi: draw_  1, 1, 0
        jmp     adding
drawiiv: draw_  0, 0, 1
        jmp     adding
drawviv: draw_  1, 0, 1
        jmp     adding
drawivv: draw_  0, 1, 1
        jmp     adding
drawvvv: draw_  1, 1, 1
        jmp     adding
drawiii: draw_  0, 0, 0
        sta     az
        jsr     add_it
        go_on   12
adding: sta     az
        jsr     add_it
        go_on   14
seek:   lda     a:12,y          ; one with places that are known: which operands are variables
        sta     u
        ldx     a:6,y
        lsr     u
        bcc     :+
        lda     f:VARS,x
        tax
:       stx     ax_
        ldx     a:8,y
        lsr     u
        bcc     :+
        lda     f:VARS,x
        tax
:       stx     ay_
        ldx     a:10,y
        lsr     u
        bcc     :+
        lda     f:VARS,x
        tax
:       stx     az
        jsr     add_it          ; X is where in the list it is
        sty     pc_
        lda     a:2,y
        sta     t
        lda     a:4,y
        sta     t2
        lda     [t]
        sta     u
        ldy     #6
@next:  lda     [t],y
        cmp     ax_
        bne     @n
        iny
        iny
        lda     [t],y
        cmp     ay_
        bne     @n2
        iny
        iny
        lda     [t],y
        cmp     az
        bne     @n4
        iny
        iny
@is:    lda     [t],y
        sta     f:LISTS,x
        iny
        iny
        lda     [t],y
        sta     f:LISTS+2,x
        ldy     pc_
        go_on   14
@n4:    dey
        dey
@n2:    dey
        dey
@n:     tya
        clc
        adc     #10
        tay
        dec     u
        bne     @next
        ldy     #2              ; it is somewhere else
        bra     @is

add_it: lda     safe
        beq     @look
@safe:  ldx     drawp
        lda     cnt,x
        cmp     #MOST_TODO
        beq     @full
        inc     cnt,x
        asl     a
        asl     a
        asl     a
        asl     a
        adc     f:$7E0000+LP,x
        tax
        lda     a:2,y
        sta     f:LISTS,x
        lda     a:4,y
        sta     f:LISTS+2,x
        lda     ax_
        sta     f:LISTS+4,x
        lda     ay_
        sta     f:LISTS+6,x
        lda     az
        sta     f:LISTS+8,x
        rts
@look:  phk
        plb
        sty     pc_
        ldx     drawp
        jsr     changing
        inc     safe
        bra     @back
@full:  phk
        plb
        sty     pc_
        jsr     finish
@back:  ldy     pc_
        pei     (code+1)
        plb
        plb
        bra     @safe

ops:    .repeat $1B
        .addr   raw
        .endrepeat
        .include "script.inc"
raw_ops:
        .addr   bad, bad, bad, bad, bad, bad, bad, bad, op08, bad, bad, op0b, op0c, op0d, op0e, op0f
        .addr   op10, bad, bad, bad, bad, bad, bad, bad, op18, op19, bad
bad:    lda     #1
        sta     stopped
        lda     #$FFFF
        rts
