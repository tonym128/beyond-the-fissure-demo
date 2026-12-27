"""The assembly part of the engine: asm.py OUT_FILE. Loops that differ only by colour are written out here."""
import sys

VARS = 0xC000
TOP = """; written by consoles/sms/asm.py
        .module start
        .globl  _main, _bank1, _pick, _where, _skip, _left, _part_at, _tick, _zoom_now, _picked, _line, _list, _count, _draw, _add_slow, _painted, _page_at, _span, _col_at
        .area   _HEADER (ABS)
        .org    0
        di
        im      1
        ld      sp, #0xDFF0
        jp      start
        .org    0x38
        jp      interrupt
        .org    0x66
        push    af
        ld      a, #1
        ld      (_paused), a
        pop     af
        retn

        .area   _HOME
        .area   _CODE
        .area   _INITIALIZER
        .area   _GSINIT
        .area   _GSFINAL
        .area   _DATA
        .area   _INITIALIZED
        .area   _BSEG
        .area   _BSS
        .area   _HEAP

        .area   _DATA
_paused::  .ds 1
_sp_was:   .ds 2
_all_mask: .ds 1
p_bank: .ds 1
p_col:  .ds 1
p_n:    .ds 1
p_c:    .ds 1
p_y:    .ds 2
p_r:    .ds 2
        .area   _CODE

; what a page is made of: 1 page 0 and 3 are in the cartridge's memory, 16 KB each way: bank 0 has page 3 and the picture, bank 1 page 0
start:  xor     a
        ld      hl, #0xC000
        ld      de, #0xC001
        ld      bc, #0x1FEF
        ld      (hl), a
        ldir
        ld      a, #8
        ld      (0xFFFC), a
        xor     a
        ld      (0xFFFD), a
        inc     a
        ld      (0xFFFE), a
        ld      (_bank1), a
        jp      _main

; --- the script's side -------------------------------------------------------------------------------------------

; void run(void): one task, from _part_at (bank, address) on. It ends in pause or end.
_run::  push    ix
        ld      (_sp_was), sp
        ld      a, (_part_at)
        ld      (_bank1), a
        ld      (0xFFFE), a
        ld      hl, (_part_at + 1)
        jp      (hl)
pause:: pop     hl
        ld      (_part_at + 1), hl
        ld      a, (_bank1)
        ld      (_part_at), a
        jr      out_
end::   xor     a
        ld      (_part_at), a
out_:   ld      sp, (_sp_was)
        pop     ix
        ret

far_jump::
        pop     hl
        ld      e, (hl)
        inc     hl
        ld      d, (hl)
        inc     hl
        ld      a, (hl)
        ld      (_bank1), a
        ld      (0xFFFE), a
        ex      de, hl
        jp      (hl)
far_call::
        pop     hl
        ld      e, (hl)
        inc     hl
        ld      d, (hl)
        inc     hl
        ld      c, (hl)
        ld      a, (_bank1)
        push    af
        ld      a, c
        ld      (_bank1), a
        ld      (0xFFFE), a
        ld      hl, #far_back
        push    hl
        ex      de, hl
        jp      (hl)
far_back:
        pop     af
        ld      (_bank1), a
        ld      (0xFFFE), a
        ret

; carry if hl < de, with their signs
less::  ld      a, h
        xor     #0x80
        ld      h, a
        ld      a, d
        xor     #0x80
        ld      d, a
        or      a
        sbc     hl, de
        ret

; a shape whose place never changes: its record is a:hl
put::   ld      (_pick), a
        ld      (_pick + 1), hl
        xor     a
        ld      (_pick + 3), a
        ld      h, a
        ld      l, a
        ld      (_pick + 4), hl
kept:   ld      a, (_bank1)
        push    af
        call    _add
        pop     af
        ld      (_bank1), a
        ld      (0xFFFE), a
        ret

; a shape that moves: a:bc its table, hl x, de y
move::  ld      (_pick), a
        push    af
        ex      de, hl
        sra     h
        rr      l
        ld      (_pick + 4), hl         ; y / 2
        ex      de, hl
        sra     h
        rr      l                       ; x / 2: the lowest 3 bits are how it lies, the rest is the column
        ld      a, l
        and     #7
        ld      d, a
        ld      a, l
        sra     h
        rra
        sra     h
        rra
        sra     h
        rra
        ld      e, a                    ; the column, if it is one that can be
        ld      a, h
        or      a
        jr      z, 1$
        inc     a
        jr      z, 5$
        pop     af
        ret
5$:     ld      h, #0xFF
1$:     ld      a, e
        xor     h                       ; on the same side as the rest of the number says
        rla
        jr      nc, 6$
        pop     af
        ret
6$:     ld      a, e
        ld      (_pick + 3), a
        pop     af
        ld      e, a
        ld      a, (_bank1)
        push    af
        ld      a, e
        ld      (_bank1), a             ; first: the interrupt puts back what it says
        ld      (0xFFFE), a
        ld      a, d
        ld      h, b
        ld      l, c
        ld      c, (hl)
        inc     hl
        ld      b, (hl)
        inc     hl
        ld      e, (hl)
        inc     hl
        ld      d, (hl)
        inc     hl
        push    hl
        ld      hl, (_pick + 4)
        add     hl, de
        ld      (_pick + 4), hl
        pop     hl
        rrca
        jr      nc, 2$
        add     hl, bc
2$:     sla     c
        rl      b
        rrca
        jr      nc, 3$
        add     hl, bc
3$:     sla     c
        rl      b
        rrca
        jr      nc, 4$
        add     hl, bc
4$:     ld      (_pick + 1), hl
        ld      a, (hl)
        or      a
        call    nz, _add                ; nothing to see: not kept
        pop     af
        ld      (_bank1), a
        ld      (0xFFFE), a
        ret

; a shape that changes its size: a:bc the list of its tables, .db how many; .dw size; .db bank; .dw address
zoom::  push    hl
        push    de
        ld      l, a
        ld      a, (_bank1)
        push    af
        ld      a, l
        ld      (_bank1), a
        ld      (0xFFFE), a
        ld      h, b
        ld      l, c
        ld      b, (hl)
        inc     hl
1$:     ld      e, (hl)
        inc     hl
        ld      d, (hl)
        inc     hl
        dec     b
        jr      z, 2$
        push    hl
        ld      hl, (_zoom_now)
        ex      de, hl
        or      a
        sbc     hl, de                  ; the first one at least as large
        pop     hl
        jr      nc, 2$
        inc     hl
        inc     hl
        inc     hl
        jr      1$
2$:     ld      a, (hl)
        inc     hl
        ld      c, (hl)
        inc     hl
        ld      b, (hl)
        ld      l, a
        pop     af
        ld      (_bank1), a
        ld      (0xFFFE), a
        ld      a, l
        pop     de
        pop     hl
        jp      move

"""
# what the script calls in C: the operands, then the bank back
def c_call(name, load):
    return f"""{name}::
{load}        ld      a, (_bank1)
        push    af
        call    _{name}
        pop     af
        ld      (_bank1), a
        ld      (0xFFFE), a
        ret
"""
def one(c):
    """n lines of one colour, only some of the pixels. hl: which, de: where to, b: lines"""
    s = f"one{c}: ld      c, (hl)\n        inc     hl\n"
    for p in range(4): s += "        ld      a, (de)\n        or      c\n" + ("" if c >> p & 1 else "        xor     c\n") + "        ld      (de), a\n        inc     de\n"
    return s + f"        djnz    one{c}\n        jp      next_piece\n"

COLUMN = """
; --- a column of a shape ------------------------------------------------------------------------------------------
; void column(void): _picked: bank, address of its data; _where: its first line that is to be drawn; _skip: lines of the data
; before that; _left: lines to draw.
_column::
        ld      a, (_picked)
        ld      (_bank1), a
        ld      (0xFFFE), a
        ld      hl, (_picked + 1)
        ld      de, (_where)
piece:  ld      a, (hl)
        inc     hl
        ld      c, a                    ; kind and colour
        ld      b, (hl)                 ; lines
        inc     hl
        ld      a, (_skip)
        or      a
        jr      z, draws
        cp      b
        jr      c, partly
        sub     b
        ld      (_skip), a
        call    over
        jr      piece
partly: push    bc
        ld      b, a
        call    over
        pop     bc
        ld      a, (_skip)
        neg
        add     a, b
        ld      b, a
        xor     a
        ld      (_skip), a
draws:  ld      a, (_left)
        sub     b
        jr      nc, 1$
        add     a, b
        ld      b, a
        xor     a
1$:     ld      (_left), a
        ld      a, c
        and     #0xF0
        rrca
        rrca
        rrca
        push    hl
        ld      hl, #kinds
        add     a, l
        ld      l, a
        adc     a, h
        sub     l
        ld      h, a
        ld      a, (hl)
        inc     hl
        ld      h, (hl)
        ld      l, a
        ex      (sp), hl
        ret                             ; to it, with hl as it was

next_piece:
        ld      a, (_left)
        or      a
        jr      nz, piece
        ret
kinds:  .dw     nothing, solid, some, full, mixed, light, through, all

; hl over b lines of the kind in c
over:   ld      a, c
        and     #0xF0
        cp      #0x20
        ret     c
        push    de
        ld      e, b
        ld      d, #0
        add     hl, de
        cp      #0x30
        jr      z, 3$
        cp      #0x40
        jr      z, 4$
        cp      #0x70
        jr      nz, 1$
        add     hl, de
        add     hl, de
4$:     add     hl, de
3$:     add     hl, de
        add     hl, de
        add     hl, de
1$:     pop     de
        ret

nothing: ld     a, b
        add     a, a
        ld      c, a
        ld      b, #0
        rl      b
        sla     c
        rl      b
        ex      de, hl
        add     hl, bc
        ex      de, hl
        jr      next_piece

solid:  push    hl
        ex      de, hl
        ld      a, c
        rrca
        sbc     a, a
        ld      e, a
        ld      a, c
        rrca
        rrca
        sbc     a, a
        ld      d, a
        bit     3, c
        ld      a, c
        ld      c, #0
        jr      z, 1$
        dec     c
1$:     and     #4
        jr      z, 2$
        ld      a, #0xFF
2$:     ld      (hl), e
        inc     hl
        ld      (hl), d
        inc     hl
        ld      (hl), a
        inc     hl
        ld      (hl), c
        inc     hl
        djnz    2$
        ex      de, hl
        pop     hl
        jr      next_piece

full:   ld      c, #0xFF
        ldi
        ldi
        ldi
        ldi
        djnz    full
        jr      next_piece

mixed:  ld      c, (hl)
        inc     hl
""" + "        ld      a, (de)\n        or      c\n        xor     c\n        or      (hl)\n        ld      (de), a\n        inc     hl\n        inc     de\n" * 4 + """        djnz    mixed
        jp      next_piece

light:  inc     de
        inc     de
        inc     de
1$:     ld      a, (de)
        or      (hl)
        ld      (de), a
        inc     hl
        inc     de
        inc     de
        inc     de
        inc     de
        djnz    1$
        dec     de
        dec     de
        dec     de
        jp      next_piece

; b lines that show page 0, the pixels in the data. It lies as far from the start of its page as the line at de from that of the picture.
through: push   hl
        push    de
        push    bc
        ld      h, d
        ld      l, e
        ld      a, d
        cp      #0x9F
        jr      c, 1$                   ; drawn on page 3 itself
        ld      hl, #-8000
        add     hl, de
1$:     ld      de, #_line              ; first to our own memory: page 0 and the picture are never there at the same time
        ld      a, #12
        ld      (0xFFFC), a
2$:     ld      c, #0xFF
        ldi
        ldi
        ldi
        ldi
        djnz    2$
        ld      a, #8
        ld      (0xFFFC), a
        pop     bc
        pop     de
        pop     hl
        ld      iy, #_line
3$:     ld      c, (hl)
        inc     hl
        inc     c
        jr      z, 5$
        dec     c
        ld      a, (de)
        xor     0 (iy)
        or      c
        xor     c
        xor     0 (iy)
        ld      (de), a
        inc     de
        ld      a, (de)
        xor     1 (iy)
        or      c
        xor     c
        xor     1 (iy)
        ld      (de), a
        inc     de
        ld      a, (de)
        xor     2 (iy)
        or      c
        xor     c
        xor     2 (iy)
        ld      (de), a
        inc     de
        ld      a, (de)
        xor     3 (iy)
        or      c
        xor     c
        xor     3 (iy)
        ld      (de), a
        inc     de
4$:     ld      a, c
        ld      c, #4
        push    bc
        ld      b, #0
        add     iy, bc
        pop     bc
        djnz    3$
        jp      next_piece
5$:     dec     c                       ; all 8 pixels
        ld      a, 0 (iy)
        ld      (de), a
        inc     de
        ld      a, 1 (iy)
        ld      (de), a
        inc     de
        ld      a, 2 (iy)
        ld      (de), a
        inc     de
        ld      a, 3 (iy)
        ld      (de), a
        inc     de
        jr      4$

all:    ld      c, (hl)
        inc     hl
""" + "        ld      a, (de)\n        or      c\n        xor     c\n        or      (hl)\n        ld      (de), a\n        inc     hl\n        inc     de\n" * 4 + """        dec     de
        ld      a, (de)
        or      (hl)
        ld      (de), a
        inc     hl
        dec     de
        dec     de
        dec     de
        ld      c, (hl)
        inc     hl
        push    bc                      ; seldom: a line at a time
        push    hl
        ld      hl, #_all_mask
        ld      (hl), c
        ld      b, #1
        ld      a, (_left)
        push    af
        xor     a
        ld      (_left), a
        call    through
        pop     af
        ld      (_left), a
        pop     hl
        pop     bc
        djnz    all
        jp      next_piece

some:   ld      a, c
        and     #15
        add     a, a
        push    hl
        ld      hl, #ones
        add     a, l
        ld      l, a
        adc     a, h
        sub     l
        ld      h, a
        ld      a, (hl)
        inc     hl
        ld      h, (hl)
        ld      l, a
        ex      (sp), hl
        ret
ones:   .dw     """ + ", ".join(f"one{c}" for c in range(16)) + "\n" + "".join(map(one, range(16))) + """
; --- moving much ----------------------------------------------------------------------------------------------------
; void lines(void): copies _left lines from _picked + 1 to _where
_lines:: ld     hl, (_picked + 1)
        ld      de, (_where)
        ld      a, (_left)
        ld      b, a
1$:     ld      c, #0xFF
        ldi
        ldi
        ldi
        ldi
        djnz    1$
        ret
; void even(void): fills them with the colour _skip
_even:: ld      de, (_where)
        ld      a, (_left)
        ld      b, a
        ld      a, (_skip)
        ld      c, a
        xor     a
        ld      (_left), a
        jp      solid

; void paint_it(void): the shape at _painted, on the page at _page_at, between lo and hi of each column
_paint_it::
        ld      hl, (_painted)
        ld      a, (hl)
        ld      (p_bank), a
        ld      (_bank1), a
        ld      (0xFFFE), a
        inc     hl
        ld      e, (hl)
        inc     hl
        ld      d, (hl)
        inc     hl
        ld      a, (hl)
        ld      (p_col), a
        inc     hl
        ld      a, (hl)
        inc     hl
        ld      h, (hl)
        ld      l, a
        ld      (p_y), hl
        ex      de, hl
        ld      a, (hl)
        inc     hl
        ld      (p_n), a
p_loop: ld      (p_r), hl
        ld      a, (p_col)
        add     a, (hl)
        cp      #20
        jp      nc, p_next
        ld      (p_c), a
        ld      e, a
        ld      d, #0
        ex      de, hl
        ld      bc, #_span + 20         ; hi
        add     hl, bc
        ld      a, (hl)
        ld      bc, #-20
        add     hl, bc
        ld      b, (hl)                 ; b: first line wanted
        ex      de, hl
        cp      b
        jp      c, p_next
        ld      c, a
        inc     c                       ; c: behind the last
        inc     hl
        ld      e, (hl)
        inc     hl
        push    hl
        ld      a, e
        rla
        sbc     a, a
        ld      d, a
        ld      hl, (p_y)
        add     hl, de
        ex      de, hl                  ; de: where it begins
        pop     hl
        ld      a, d
        or      a
        jr      z, p_below
        inc     a
        jp      nz, p_next
        ld      a, e                    ; above the picture
        add     a, (hl)
        jp      nc, p_next
        cp      b
        jp      z, p_next
        jp      c, p_next
        cp      c
        jr      nc, 1$
        ld      c, a
1$:     ld      a, b
        sub     e
        jr      p_skips
p_below: ld     a, e
        cp      c
        jp      nc, p_next
        add     a, (hl)
        jr      c, 2$
        cp      b
        jp      z, p_next
        jp      c, p_next
        cp      c
        jr      nc, 2$
        ld      c, a
2$:     ld      a, b
        sub     e
        jr      nc, p_skips
        ld      b, e
        xor     a
p_skips: ld     (_skip), a
        ld      a, c
        sub     b
        ld      (_left), a
        inc     hl
        ld      a, (hl)
        ld      (_picked), a
        inc     hl
        ld      e, (hl)
        inc     hl
        ld      d, (hl)
        ld      (_picked + 1), de
        ld      a, (p_c)
        add     a, a
        ld      e, a
        ld      d, #0
        ld      hl, #_col_at
        add     hl, de
        ld      e, (hl)
        inc     hl
        ld      d, (hl)
        ld      l, b
        ld      h, #0
        add     hl, hl
        add     hl, hl
        add     hl, de
        ld      de, (_page_at)
        add     hl, de
        ld      (_where), hl
        call    _column
        ld      a, (p_bank)
        ld      (_bank1), a
        ld      (0xFFFE), a
p_next: ld      hl, #p_n
        dec     (hl)
        ret     z
        ld      hl, (p_r)
        ld      de, #7
        add     hl, de
        jp      p_loop

; --- lists -------------------------------------------------------------------------------------------------------------
; u8 seek(void): how far from _where on the shape at _picked + 1 is found, among _left of them; _left if it is not
_seek:: ld      a, (_left)
        or      a
        ret     z
        ld      b, a
        ld      c, #0
        ld      hl, (_where)
1$:     ld      de, (_picked + 1)
        push    hl
        inc     hl
        inc     de
        ld      a, (de)                 ; the address first: it tells most apart
        cp      (hl)
        jr      nz, 2$
        inc     hl
        inc     de
        ld      a, (de)
        cp      (hl)
        jr      nz, 2$
        inc     hl
        inc     de
        ld      a, (de)
        cp      (hl)
        jr      nz, 2$
        inc     hl
        inc     de
        ld      a, (de)
        cp      (hl)
        jr      nz, 2$
        inc     hl
        inc     de
        ld      a, (de)
        cp      (hl)
        jr      nz, 2$
        pop     hl
        push    hl
        ld      de, (_picked + 1)
        ld      a, (de)
        cp      (hl)
        jr      nz, 2$
        pop     hl
        ld      a, c
        ret
2$:     pop     hl
        ld      de, #6
        add     hl, de
        inc     c
        djnz    1$
        ld      a, c
        ret

; pick is added to the page that is drawn on
_add::  ld      a, (_draw)
        dec     a
        jp      nz, _add_slow
        ld      a, (_count)
        cp      #124
        jp      z, _add_slow
        ld      l, a
        inc     a
        ld      (_count), a
        ld      h, #0
        ld      d, h
        ld      e, l
        add     hl, hl
        add     hl, de
        add     hl, hl
        ld      de, #_list
        add     hl, de
        ex      de, hl
        ld      hl, #_pick
        ldi
        ldi
        ldi
        ldi
        ldi
        ldi
        ret

; --- tasks ---------------------------------------------------------------------------------------------------------------
; void step(void): what was asked for in the last tick begins now
_step:: ld      hl, #_off_next
        ld      de, #_off
        ld      bc, #64
        ldir
        ld      hl, #_next_bank
        ld      b, #64
1$:     ld      a, (hl)
        or      a
        jr      nz, 3$
2$:     inc     l
        djnz    1$
        ret
3$:     ld      (hl), #0
        ld      c, a
        inc     a
        jr      nz, 4$
        ld      c, a                    ; 255: it ends
4$:     push    hl
        ld      a, l
        add     a, #0xC0                ; _task_bank
        ld      e, a
        ld      d, h
        ld      a, c
        ld      (de), a
        inc     h
        sla     l
        ld      e, (hl)                 ; _next_at
        inc     l
        ld      d, (hl)
        ld      a, l
        add     a, #0x7F
        ld      l, a
        ld      (hl), e                 ; _task_at
        inc     l
        ld      (hl), d
        pop     hl
        jr      2$

; void run_all(void): every task that is not off, in their order
_run_all::
        ld      hl, #_task_bank
1$:     ld      a, (hl)
        or      a
        jr      nz, 3$
2$:     inc     l
        jr      nz, 1$
        ret
3$:     ld      c, a
        res     7, l                    ; _off
        ld      a, (hl)
        set     7, l
        or      a
        jr      nz, 2$
        push    hl
        ld      a, c
        ld      (_part_at), a
        ld      a, l
        add     a, a
        ld      l, a
        inc     h
        push    hl
        ld      e, (hl)
        inc     l
        ld      d, (hl)
        ld      (_part_at + 1), de
        call    _run
        pop     hl
        ld      de, (_part_at + 1)
        ld      (hl), e
        inc     l
        ld      (hl), d
        pop     hl
        ld      a, (_part_at)
        ld      (hl), a
        jr      2$

; void send(void): _left tiles from _picked + 1 to the video memory at _where
_send:: ld      hl, (_where)
        ld      a, l
        di
        out     (0xBF), a
        ld      a, h
        or      #0x40
        out     (0xBF), a
        ei
        ld      hl, (_picked + 1)
        ld      a, (_left)
        ld      c, #0xBE
1$:     ld      b, #32
2$:     outi
        jp      nz, 2$
        dec     a
        jr      nz, 1$
        ret

; the same while nothing is on the screen: the video memory takes a byte in 16 cycles then
_send_fast::
        ld      hl, (_where)
        ld      a, l
        di
        out     (0xBF), a
        ld      a, h
        or      #0x40
        out     (0xBF), a
        ei
        ld      hl, (_picked + 1)
        ld      a, (_left)
        ld      c, #0xBE
1$:
"""+"        outi\n" * 32+"""        dec     a
        jp      nz, 1$
        ret

; --- sixty times a second -----------------------------------------------------------------------------------------------
interrupt::
        push    af
        in      a, (0xBF)
        ;PROFILE
        push    bc
        push    de
        push    hl
        push    ix
        push    iy
        call    _tick                   ; it may read another bank
        ld      a, (_bank1)
        ld      (0xFFFE), a
        pop     iy
        pop     ix
        pop     hl
        pop     de
        pop     bc
        pop     af
        ei
        reti
"""
PROFILE = """        rla
        jr      c, 9$
        push    hl                      ; between two pictures: only where the program was, for whoever looks (0xD800, 0xD8FF the next place)
        push    de
        ld      hl, #6
        add     hl, sp
        ld      e, (hl)
        inc     hl
        ld      d, (hl)
        ld      hl, #0xD8FF
        inc     (hl)
        inc     (hl)
        ld      l, (hl)
        res     7, l
        ld      (hl), e
        inc     l
        ld      (hl), d
        pop     de
        pop     hl
        pop     af
        ei
        reti
9$:
"""
if __name__ == "__main__":
    a = "        ld      "
    calls = c_call("tasks", f"{a}(_arg + 2), a\n{a}(_arg), hl\n") + c_call("page", f"{a}(_arg), a\n") + c_call("fill", f"{a}(_arg), hl\n") + c_call("copy", f"{a}(_arg), hl\n") \
        + c_call("show", f"{a}(_arg), a\n") + c_call("play", f"{a}(_arg), hl\n{a}(_arg + 2), de\n") + c_call("load", f"{a}(_arg), hl\n")
    open(sys.argv[1], "w").write((TOP + "        .globl  _add, _arg, _tasks, _page, _fill, _copy, _show, _play, _load, _off, _off_next, _next_bank, _task_bank\n" + calls + COLUMN).replace("        ;PROFILE\n", PROFILE if "profile" in sys.argv else ""))
