"""The assembly part of the engine: asm.py OUT_FILE. Loops that differ only by colour are written out here.

Memory: 4000 a bank of the cartridge (2000 chooses), A000 page 3 or page 0 (4000 chooses 0 or 1), C000 the engine's, D000 the picture's first
or last 10 columns (bank 1, 2), products (3) or the list for the pages (4).
"""
import sys

TOP = """; written by consoles/gbc/asm.py
        .module start
        .globl  _main, _bank1, _pick, _where, _skip, _left, _part_at, _tick, _zoom_now, _picked, _list, _count, _draw, _add_slow, _painted, _on_page, _span, _col_at, _pic_at
        .globl  _add, _arg, _tasks, _page, _fill, _copy, _show, _play, _load, _off, _off_next, _next_bank, _task_bank
        .globl  _scene_bank, _scene_at, _t_src, _t_attr, _t_vram, _t_left, _t_pic, _t_last, _flip, _new_colours
; high memory
h_sp    = 0xFF80
h_src   = 0xFF82
h_buf   = 0xFF84
h_set   = 0xFF85
h_attr  = 0xFF86
h_vram  = 0xFF88
h_left  = 0xFF8A
h_dst   = 0xFF8B
h_old   = 0xFF8E
h_pic   = 0xFF8F
h_last  = 0xFF90
h_n     = 0xFF91
h_low   = 0xFF92                        ; the border's colour at line 21
h_page  = 0xFF94                        ; drawing on: 0 the picture, 1 page 3, 2 page 0
h_t     = 0xFF95                        ; 4 bytes
; C400
hist    = 0xC400                        ; 16, then 8 sums
buffers = 0xC420                        ; two of 16
attrs   = 0xC440
half    = 0xC720                        ; a tile of the last row, whose lower half is not in the picture
colours = 0xC740

        .area   _HEADER (ABS)
        .org    0x40
        jp      vblank
        .org    0x48
        jp      lines_
        .org    0x100
        nop
        jp      start
        .org    0x150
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
_sp_was:   .ds 2
p_bank: .ds 1
p_col:  .ds 1
p_n:    .ds 1
p_c:    .ds 1
p_y:    .ds 2
p_r:    .ds 2
        .area   _CODE

start:  di
        ld      sp, #0xCFFE
        cp      #0x11
1$:     jr      nz, 1$                  ; only for the Game Boy Color
        xor     a
        ldh     (0xFF), a
        ldh     (0x26), a
2$:     ldh     a, (0x44)
        cp      #145
        jr      nz, 2$
        xor     a
        ldh     (0x40), a
        ld      a, #0x30
        ldh     (0x00), a
        ld      a, #1
        ldh     (0x4D), a
        stop
        ld      a, #0x0A
        ld      (0x0000), a             ; the cartridge's memory is there
        ld      a, #1
        ld      (_bank1), a
        ld      (0x2000), a
        xor     a
        ld      (0x3000), a
        ld      (0x4000), a
        ld      hl, #0xC000
        ld      bc, #0x0FE0
3$:     xor     a
        ld      (hl+), a
        dec     bc
        ld      a, b
        or      c
        jr      nz, 3$
        ld      hl, #0xFF80
        ld      b, #0x40
4$:     ld      (hl+), a
        dec     b
        jr      nz, 4$
        ld      c, #4                   ; the banks at D000
5$:     ld      a, c
        ldh     (0x70), a
        ld      hl, #0xD000
6$:     xor     a
        ld      (hl+), a
        ld      a, h
        cp      #0xE0
        jr      nz, 6$
        dec     c
        jr      nz, 5$
        inc     c
7$:     ld      a, c                    ; and the pages
        ld      (0x4000), a
        ld      hl, #0xA000
8$:     xor     a
        ld      (hl+), a
        ld      a, h
        cp      #0xC0
        jr      nz, 8$
        dec     c
        bit     7, c
        jr      z, 7$
        ld      a, #0x20
        ldh     (h_buf), a
        ld      a, #1
        ld      (_bank1), a
        jp      _main

; --- the script's side -------------------------------------------------------------------------------------------

; void run(void): one task, from _part_at (bank, address) on. It ends in pause or end.
_run::  ld      (_sp_was), sp
        ld      a, (_part_at)
        ld      (_bank1), a
        ld      (0x2000), a
        ld      hl, #_part_at + 1
        ld      a, (hl+)
        ld      h, (hl)
        ld      l, a
        jp      (hl)
pause:: pop     hl
        ld      a, l
        ld      (_part_at + 1), a
        ld      a, h
        ld      (_part_at + 2), a
        ld      a, (_bank1)
        ld      (_part_at), a
        jr      out_
end::   xor     a
        ld      (_part_at), a
out_:   ld      hl, #_sp_was
        ld      a, (hl+)
        ld      h, (hl)
        ld      l, a
        ld      sp, hl
        ret

far_jump::
        pop     hl
        ld      a, (hl+)
        ld      e, a
        ld      a, (hl+)
        ld      d, a
        ld      a, (hl)
        ld      (_bank1), a
        ld      (0x2000), a
        ld      h, d
        ld      l, e
        jp      (hl)
far_call::
        pop     hl
        ld      a, (hl+)
        ld      e, a
        ld      a, (hl+)
        ld      d, a
        ld      c, (hl)
        ld      a, (_bank1)
        push    af
        ld      hl, #far_back
        push    hl
        ld      a, c
        ld      (_bank1), a
        ld      (0x2000), a
        ld      h, d
        ld      l, e
        jp      (hl)
far_back:
        pop     af
        ld      (_bank1), a
        ld      (0x2000), a
        ret

; carry if hl < de, with their signs
less::  ld      a, h
        xor     #0x80
        ld      h, a
        ld      a, d
        xor     #0x80
        ld      d, a
        ld      a, l
        sub     e
        ld      a, h
        sbc     a, d
        ret

; a shape whose place never changes: its record is a:hl
put::   ld      d, h
        ld      e, l
        ld      hl, #_pick
        ld      (hl+), a
        ld      a, e
        ld      (hl+), a
        ld      a, d
        ld      (hl+), a
        xor     a
        ld      (hl+), a
        ld      (hl+), a
        ld      (hl), a
        ld      a, (_bank1)
        push    af
        call    _add
        pop     af
        ld      (_bank1), a
        ld      (0x2000), a
        ret

; a shape that moves: a:bc its table, hl x, de y
move::  ld      (_pick), a
        sra     d
        rr      e
        ld      a, e
        ld      (_pick + 4), a          ; y / 2
        ld      a, d
        ld      (_pick + 5), a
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
        ret     nz
        ld      h, #0xFF
1$:     ld      a, e
        xor     h                       ; on the same side as the rest of the number says
        rla
        ret     c
        ld      a, e
        ld      (_pick + 3), a
        ld      a, (_bank1)
        push    af
        ld      a, (_pick)
        ld      (_bank1), a             ; first: the interrupt puts back what it says
        ld      (0x2000), a
        ld      h, b
        ld      l, c
        ld      a, (hl+)
        ld      c, a
        ld      a, (hl+)
        ld      b, a
        ld      a, (_pick + 4)
        add     a, (hl)
        ld      (_pick + 4), a
        inc     hl
        ld      a, (_pick + 5)
        adc     a, (hl)
        ld      (_pick + 5), a
        inc     hl
        ld      a, d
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
4$:     ld      a, l
        ld      (_pick + 1), a
        ld      a, h
        ld      (_pick + 2), a
        ld      a, (hl)
        or      a
        call    nz, _add                ; nothing to see: not kept
        pop     af
        ld      (_bank1), a
        ld      (0x2000), a
        ret

; a shape that changes its size: a:bc the list of its tables, .db how many; .dw size; .db bank; .dw address
zoom::  push    hl
        push    de
        ld      l, a
        ld      a, (_bank1)
        push    af
        ld      a, l
        ld      (_bank1), a
        ld      (0x2000), a
        ld      h, b
        ld      l, c
        ld      a, (hl+)
        ld      b, a
1$:     ld      a, (hl+)
        ld      e, a
        ld      a, (hl+)
        ld      d, a
        dec     b
        jr      z, 2$
        ld      a, (_zoom_now)          ; the first one at least as large
        ld      c, a
        ld      a, e
        sub     c
        ld      a, (_zoom_now + 1)
        ld      c, a
        ld      a, d
        sbc     a, c
        jr      nc, 2$
        inc     hl
        inc     hl
        inc     hl
        jr      1$
2$:     ld      a, (hl+)
        ld      e, a
        ld      a, (hl+)
        ld      c, a
        ld      b, (hl)
        pop     af
        ld      (_bank1), a
        ld      (0x2000), a
        ld      a, e
        pop     de
        pop     hl
        jp      move

"""


def c_call(name, load):
    """What the script calls in C: the operands, then the bank back."""
    return f"""{name}::
{load}        ld      a, (_bank1)
        push    af
        call    _{name}
        pop     af
        ld      (_bank1), a
        ld      (0x2000), a
        ret
"""


def one(c):
    """n lines of one colour, only some of the pixels. hl: which, de: where to, b: lines"""
    s = f"one{c}: ld      a, (hl+)\n        ld      c, a\n"
    for p in range(4): s += "        ld      a, (de)\n        or      c\n" + ("" if c >> p & 1 else "        xor     c\n") + "        ld      (de), a\n        inc     de\n"
    return s + f"        dec     b\n        jr      nz, one{c}\n        jp      next_piece\n"


FOUR = "        ld      a, (hl+)\n        ld      (de), a\n        inc     de\n" * 4
MASKED = "        ld      a, (de)\n        or      c\n        xor     c\n        or      (hl)\n        ld      (de), a\n        inc     hl\n        inc     de\n" * 4
COLUMN = """
; --- a column of a shape ------------------------------------------------------------------------------------------
; _picked: bank, address of its data; _where: its first line that is to be drawn; _skip: lines of the data before that; _left: lines to draw.
_column::
        ld      a, (_picked)
        ld      (_bank1), a
        ld      (0x2000), a
        ld      hl, #_where
        ld      a, (hl+)
        ld      e, a
        ld      d, (hl)
        ld      hl, #_picked + 1
        ld      a, (hl+)
        ld      h, (hl)
        ld      l, a
piece:  ld      a, (hl+)
        ld      c, a                    ; kind and colour
        ld      a, (hl+)
        ld      b, a                    ; lines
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
        cpl
        inc     a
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
        push    hl
        ld      a, c
        and     #0xF0
        swap    a
        add     a, a
        ld      hl, #kinds
        add     a, l
        ld      l, a
        adc     a, h
        sub     l
        ld      h, a
        ld      a, (hl+)
        ld      h, (hl)
        ld      l, a
        jp      (hl)                    ; each begins with pop hl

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

nothing: ld     l, b
        ld      h, #0
        add     hl, hl
        add     hl, hl
        add     hl, de
        ld      d, h
        ld      e, l
        pop     hl
        jr      next_piece

solid:  ld      h, d                    ; the data stays on the stack
        ld      l, e
        ld      a, c
        rrca
        ld      c, a
        sbc     a, a
        ld      e, a
        rrc     c
        sbc     a, a
        ld      d, a
        rrc     c
        sbc     a, a
        rrc     c
        ld      c, a
        sbc     a, a
        push    af
1$:     ld      a, e
        ld      (hl+), a
        ld      a, d
        ld      (hl+), a
        ld      a, c
        ld      (hl+), a
        pop     af
        push    af
        ld      (hl+), a
        dec     b
        jr      nz, 1$
        pop     af
        ld      d, h
        ld      e, l
        pop     hl
        jr      next_piece

full:   pop     hl
1$:
""" + FOUR + """        dec     b
        jr      nz, 1$
        jr      next_piece

mixed:  pop     hl
1$:     ld      a, (hl+)
        ld      c, a
""" + MASKED + """        dec     b
        jr      nz, 1$
        jp      next_piece

light:  pop     hl
        inc     de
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
        dec     b
        jr      nz, 1$
        dec     de
        dec     de
        dec     de
        jp      next_piece

; b lines that show page 0, the pixels in the data
through: pop    hl
1$:     ld      a, (hl+)
        ld      c, a
        push    hl
        call    line_through
        pop     hl
        dec     b
        jr      nz, 1$
        jp      next_piece
; one line at de, the pixels c. Page 0 is 4000 bytes in for the picture's second half, and else as far as the line is in its own page
line_through:
        ld      h, d
        ld      l, e
        ldh     a, (h_page)
        or      a
        jr      nz, 2$
        ld      a, h
        sub     #0x30
        ld      h, a
        ldh     a, (0x70)
        and     #3
        cp      #2
        jr      nz, 2$
        push    de
        ld      de, #4000
        add     hl, de
        pop     de
2$:     ld      a, #1
        ld      (0x4000), a
        ld      a, (hl+)
        ldh     (h_t), a
        ld      a, (hl+)
        ldh     (h_t + 1), a
        ld      a, (hl+)
        ldh     (h_t + 2), a
        ld      a, (hl)
        ldh     (h_t + 3), a
        ldh     a, (h_page)
        cp      #1
        jr      nz, 3$
        xor     a
        ld      (0x4000), a
3$:     ld      hl, #h_t
""" + "        ld      a, (de)\n        xor     (hl)\n        or      c\n        xor     c\n        xor     (hl)\n        ld      (de), a\n        inc     hl\n        inc     de\n" * 4 + """        ret

all:    pop     hl
1$:     ld      a, (hl+)
        ld      c, a
""" + MASKED + """        dec     de
        ld      a, (de)
        or      (hl)
        ld      (de), a
        inc     hl
        dec     de
        dec     de
        dec     de
        ld      a, (hl+)
        ld      c, a
        push    hl
        call    line_through
        pop     hl
        dec     b
        jr      nz, 1$
        jp      next_piece

some:   ld      a, c
        and     #15
        add     a, a
        ld      hl, #ones
        add     a, l
        ld      l, a
        adc     a, h
        sub     l
        ld      h, a
        ld      a, (hl+)
        ld      h, (hl)
        ld      l, a
        push    hl
        ld      hl, #2                  ; the data's place is under that
        add     hl, sp
        ld      a, (hl+)
        ld      h, (hl)
        ld      l, a
        ret
ones:   .dw     """ + ", ".join(f"one_{c}" for c in range(16)) + "\n" + "".join(f"one_{c}: inc     sp\n        inc     sp\n" + one(c) for c in range(16)) + """
; --- moving much ----------------------------------------------------------------------------------------------------
; void lines(void): copies _left lines from _picked + 1 to _where
_lines:: ld     hl, #_where
        ld      a, (hl+)
        ld      e, a
        ld      d, (hl)
        ld      a, (_left)
        ld      b, a
        ld      hl, #_picked + 1
        ld      a, (hl+)
        ld      h, (hl)
        ld      l, a
1$:
""" + FOUR + """        dec     b
        jr      nz, 1$
        ret
; void even(void): fills them with the colour _skip
_even:: ld      hl, #_where
        ld      a, (hl+)
        ld      e, a
        ld      d, (hl)
        ld      a, (_left)
        ld      b, a
        ld      a, (_skip)
        ld      c, a
        xor     a
        ld      (_left), a
        push    hl
        jp      solid

; void paint_it(void): the shape at _painted, on the picture or, if _on_page is 1 or 2, page 3 or 0, between lo and hi of each column
_paint_it::
        ld      a, (_on_page)
        ldh     (h_page), a
        ld      hl, #_painted
        ld      a, (hl+)
        ld      h, (hl)
        ld      l, a
        ld      a, (hl+)
        ld      (p_bank), a
        ld      (_bank1), a
        ld      (0x2000), a
        ld      a, (hl+)
        ld      e, a
        ld      a, (hl+)
        ld      d, a
        ld      a, (hl+)
        ld      (p_col), a
        ld      a, (hl+)
        ld      (p_y), a
        ld      a, (hl)
        ld      (p_y + 1), a
        ld      h, d
        ld      l, e
        ld      a, (hl+)
        ld      (p_n), a
p_loop: ld      a, l
        ld      (p_r), a
        ld      a, h
        ld      (p_r + 1), a
        ld      a, (p_col)
        add     a, (hl)
        cp      #20
        jp      nc, p_next
        ld      (p_c), a
        ld      d, h
        ld      e, l
        ld      hl, #_span
        add     a, l
        ld      l, a
        jr      nc, 5$
        inc     h
5$:     ld      b, (hl)                 ; b: first line wanted
        ld      a, #20
        add     a, l
        ld      l, a
        jr      nc, 6$
        inc     h
6$:     ld      a, (hl)                 ; hi
        ld      h, d
        ld      l, e
        cp      b
        jp      c, p_next
        ld      c, a
        inc     c                       ; c: behind the last
        inc     hl
        ld      a, (hl+)
        push    hl
        ld      e, a
        rla
        sbc     a, a
        ld      d, a
        ld      hl, #p_y
        ld      a, (hl+)
        ld      h, (hl)
        ld      l, a
        add     hl, de
        ld      d, h
        ld      e, l                    ; de: where it begins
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
        ld      a, (hl+)
        ld      (_picked), a
        ld      a, (hl+)
        ld      (_picked + 1), a
        ld      a, (hl)
        ld      (_picked + 2), a
        ldh     a, (h_page)
        or      a
        ld      hl, #_col_at
        jr      nz, 3$
        ld      hl, #_pic_at
        ld      a, (p_c)
        cp      #10
        ld      a, #1
        jr      c, 4$
        inc     a
4$:     ldh     (0x70), a
3$:     ld      a, (p_c)
        add     a, a
        add     a, l
        ld      l, a
        jr      nc, 7$
        inc     h
7$:     ld      a, (hl+)
        ld      d, (hl)
        ld      e, a
        ld      l, b
        ld      h, #0
        add     hl, hl
        add     hl, hl
        add     hl, de
        ld      a, l
        ld      (_where), a
        ld      a, h
        ld      (_where + 1), a
        call    _column
        ld      a, (p_bank)
        ld      (_bank1), a
        ld      (0x2000), a
p_next: ld      hl, #p_n
        dec     (hl)
        ret     z
        ld      hl, #p_r
        ld      a, (hl+)
        ld      h, (hl)
        ld      l, a
        ld      de, #7
        add     hl, de
        jp      p_loop

; void mark(void): the lines of the shape at _painted are taken into lo and hi of their columns
_mark_it::
        ld      hl, #_painted
        ld      a, (hl+)
        ld      h, (hl)
        ld      l, a
        ld      a, (hl+)
        ld      (_bank1), a
        ld      (0x2000), a
        ld      a, (hl+)
        ld      e, a
        ld      a, (hl+)
        ld      d, a
        ld      a, (hl+)
        ld      (p_col), a
        ld      a, (hl+)
        ld      (p_y), a
        ld      a, (hl)
        ld      (p_y + 1), a
        ld      h, d
        ld      l, e
        ld      a, (hl+)
        ld      (p_n), a
m_loop: ld      a, (p_col)
        add     a, (hl)
        inc     hl
        cp      #20
        ld      c, a
        ld      a, #6
        jr      nc, m_next
        ld      a, (hl+)
        ld      e, a
        rla
        sbc     a, a
        ld      d, a
        ld      a, (p_y)
        add     a, e
        ld      e, a
        ld      a, (p_y + 1)
        adc     a, d
        jr      z, 1$
        inc     a
        ld      a, #5
        jr      nz, m_next
        ld      a, e                    ; it begins above the picture
        add     a, (hl)
        jr      c, 5$
4$:     ld      a, #5
        jr      m_next
5$:     jr      z, 4$
        ld      b, #0
        jr      2$
1$:     ld      a, e
        cp      #100
        jr      nc, 4$
        ld      b, a
        add     a, (hl)
        jr      c, 3$
2$:     dec     a
        cp      #100
        jr      c, 6$
3$:     ld      a, #99
6$:     ld      d, a                    ; b to d
        push    hl
        ld      hl, #_span
        ld      a, c
        add     a, l
        ld      l, a
        jr      nc, 7$
        inc     h
7$:     ld      a, b
        cp      (hl)
        jr      nc, 8$
        ld      (hl), b
8$:     ld      a, #20
        add     a, l
        ld      l, a
        jr      nc, 9$
        inc     h
9$:     ld      a, (hl)
        cp      d
        jr      nc, 10$
        ld      (hl), d
10$:    pop     hl
        ld      a, #5
m_next: add     a, l
        ld      l, a
        jr      nc, 11$
        inc     h
11$:    ld      a, (p_n)
        dec     a
        ld      (p_n), a
        jr      nz, m_loop
        ret

; --- lists -------------------------------------------------------------------------------------------------------------
; u8 seek(void): how far from _where on the shape at _picked + 1 is found, among _left of them; _left if it is not
_seek:: ld      a, (_left)
        or      a
        ret     z
        ld      b, a
        ld      c, #0
        ld      hl, #_picked + 1
        ld      a, (hl+)
        ld      d, (hl)
        ld      e, a
        inc     de                      ; the address first: it tells most apart
        ld      hl, #_where
        ld      a, (hl+)
        ld      h, (hl)
        ld      l, a
        inc     hl
1$:     push    de
        push    hl
""" + "        ld      a, (de)\n        cp      (hl)\n        jr      nz, 2$\n        inc     hl\n        inc     de\n" * 4 + """        ld      a, (de)
        cp      (hl)
        jr      nz, 2$
        pop     hl
        pop     de
        push    hl
        dec     hl
        dec     de
        ld      a, (de)
        inc     de
        cp      (hl)
        pop     hl
        jr      nz, 3$
        ld      a, c
        ret
2$:     pop     hl
        pop     de
3$:     ld      a, #6
        add     a, l
        ld      l, a
        jr      nc, 4$
        inc     h
4$:     inc     c
        dec     b
        jr      nz, 1$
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
        ld      de, #_pick
""" + "        ld      a, (de)\n        ld      (hl+), a\n        inc     de\n" * 6 + """        ret

; --- tasks ---------------------------------------------------------------------------------------------------------------
; void step(void): what was asked for in the last tick begins now
_step:: ld      hl, #_off_next
        ld      de, #_off
        ld      b, #64
5$:     ld      a, (hl+)
        ld      (de), a
        inc     e
        dec     b
        jr      nz, 5$
        ld      hl, #_next_bank
        ld      b, #64
1$:     ld      a, (hl)
        or      a
        jr      nz, 3$
2$:     inc     l
        dec     b
        jr      nz, 1$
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
        ld      a, (hl+)                ; _next_at
        ld      e, a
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
        ld      a, (hl+)
        ld      (_part_at + 1), a
        ld      a, (hl)
        ld      (_part_at + 2), a
        call    _run
        pop     hl
        ld      a, (_part_at + 1)
        ld      (hl+), a
        ld      a, (_part_at + 2)
        ld      (hl), a
        pop     hl
        ld      a, (_part_at)
        ld      (hl), a
        jr      2$

; --- tiles --------------------------------------------------------------------------------------------------------------
; void tiles(void): _t_left tiles of a column, from _t_src in the picture (bank _t_pic), get 4 colours each (reduce.py) and go to the video memory:
; to the place of the two each has that is not on the screen. Those of the last row (_t_last) are kept in our own memory, at _t_vram.
_tiles::
        ld      a, (_scene_bank)
        ld      (_bank1), a
        ld      (0x2000), a
        ld      hl, #_t_src
        ld      a, (hl+)
        ldh     (h_src), a
        ld      a, (hl)
        ldh     (h_src + 1), a
        ld      hl, #_t_attr
        ld      a, (hl+)
        ldh     (h_attr), a
        ld      a, (hl)
        ldh     (h_attr + 1), a
        ld      hl, #_t_vram
        ld      a, (hl+)
        ldh     (h_vram), a
        ld      a, (hl)
        ldh     (h_vram + 1), a
        ld      a, (_t_left)
        ldh     (h_left), a
        ld      a, (_t_last)
        ldh     (h_last), a
        ld      a, (_t_pic)
        ldh     (h_pic), a
        ldh     (0x70), a
t_loop: ldh     a, (h_attr)
        ld      l, a
        ldh     a, (h_attr + 1)
        ld      h, a
        ld      a, (hl)
        ldh     (h_old), a
        and     #7
        ldh     (h_set), a
        ldh     a, (h_last)
        or      a
        jr      nz, t_low
        ld      a, #0xC4
        ldh     (h_dst + 1), a
        ldh     a, (h_buf)
        ldh     (h_dst), a
        call    convert
        ldh     a, (h_attr)
        ld      l, a
        ldh     a, (h_attr + 1)
        ld      h, a
        ldh     a, (h_set)
        ld      c, a
        ldh     a, (h_old)
        and     #0x18
        xor     #8
        ld      b, a
        or      c
        ld      (hl), a
1$:     ldh     a, (0x55)               ; the one before is over
        rla
        jr      nc, 1$
        ld      a, b
        rrca
        rrca
        rrca
        ldh     (0x4F), a
        ld      a, #0xC4
        ldh     (0x51), a
        ldh     a, (h_buf)
        ldh     (0x52), a
        xor     #0x10
        ldh     (h_buf), a
        ldh     a, (h_vram + 1)
        ldh     (0x53), a
        ldh     a, (h_vram)
        ldh     (0x54), a
        add     a, #16
        ldh     (h_vram), a
        jr      nc, 2$
        ldh     a, (h_vram + 1)
        inc     a
        ldh     (h_vram + 1), a
2$:     ldh     a, (0x44)
        cp      #144
        jr      c, 3$
        cp      #153
        jr      nc, 3$
        xor     a                       ; between two pictures: at once
        jr      4$
3$:     ld      a, #0x80                ; else when the line is over
4$:     ldh     (0x55), a
        ldh     a, (h_src)
        add     a, #32
        ldh     (h_src), a
        jr      nc, 5$
        ldh     a, (h_src + 1)
        inc     a
        ldh     (h_src + 1), a
5$:     ldh     a, (h_attr)
        add     a, #32
        ldh     (h_attr), a
        jr      nc, 6$
        ldh     a, (h_attr + 1)
        inc     a
        ldh     (h_attr + 1), a
6$:     ldh     a, (h_left)
        dec     a
        ldh     (h_left), a
        jp      nz, t_loop
        ret
; one of the last row: its 4 lines twice, or colours that are not there would count
t_low:  ldh     a, (h_src)
        ld      l, a
        ldh     a, (h_src + 1)
        ld      h, a
        ld      de, #half
        ld      b, #16
1$:     ld      a, (hl+)
        ld      (de), a
        set     4, e
        ld      (de), a
        res     4, e
        inc     e
        dec     b
        jr      nz, 1$
        ld      a, #<half
        ldh     (h_src), a
        ld      a, #>half
        ldh     (h_src + 1), a
        ldh     a, (h_vram)
        ldh     (h_dst), a
        ldh     a, (h_vram + 1)
        ldh     (h_dst + 1), a
        call    convert
        ldh     a, (h_attr)
        ld      l, a
        ldh     a, (h_attr + 1)
        ld      h, a
        ldh     a, (h_set)
        ld      c, a
        ldh     a, (h_old)
        and     #0x18
        or      c
        ld      (hl), a
        ret

; the tile at h_src to h_dst, in the set h_set if that will do, or the one that is best
convert: ldh    a, (h_set)
        call    fit
        ret     z
        ; It does not. If the set was chosen for this place before, it is kept as long as no pixel is far off: programs 16 to 23
        ldh     a, (h_old)
        bit     4, a
        jr      z, 1$
        ldh     a, (h_set)
        add     a, #16
        call    fit
        ret     z
1$:     ldh     a, (h_old)
        or      #0x10
        ldh     (h_old), a
        ; how many pixels there are of each colour, in every second line. What fits altogether costs nothing then
        ld      hl, #hist
        xor     a
        ld      (hl+), a
        ld      (hl+), a
        ld      (hl+), a
        ld      (hl+), a
        ld      (hl+), a
        ld      (hl+), a
        ld      (hl+), a
        ld      (hl+), a
        ld      (hl+), a
        ld      (hl+), a
        ld      (hl+), a
        ld      (hl+), a
        ld      (hl+), a
        ld      (hl+), a
        ld      (hl+), a
        ld      (hl+), a
        ld      (hl+), a
        ld      (hl+), a
        ld      (hl+), a
        ld      (hl+), a
        ld      (hl+), a
        ld      (hl+), a
        ld      (hl+), a
        ld      (hl+), a
        ldh     a, (h_src)
        ldh     (h_t), a
        ldh     a, (h_src + 1)
        ldh     (h_t + 1), a
        ld      a, #4
        ldh     (h_n), a
4$:     ldh     a, (h_t)
        ld      l, a
        ldh     a, (h_t + 1)
        ld      h, a
        ld      a, (hl+)
        ld      e, a
        ld      a, (hl+)
        ld      d, a
        ld      a, (hl+)
        ld      c, a
        ld      a, (hl+)
        ld      b, a
        inc     hl
        inc     hl
        inc     hl
        inc     hl
        ld      a, l
        ldh     (h_t), a
        ld      a, h
        ldh     (h_t + 1), a
        ld      h, #>hist
""" + "        xor     a\n        rl      b\n        rla\n        rl      c\n        rla\n        rl      d\n        rla\n        rl      e\n        rla\n        ld      l, a\n        inc     (hl)\n" * 8 + """        ldh     a, (h_n)
        dec     a
        ldh     (h_n), a
        jp      nz, 4$
        ; what each set would cost: for every colour that is there, its number times how far the set's nearest is (products in bank 3)
        ld      a, #3
        ldh     (0x70), a
        ld      hl, #_scene_at
        ld      a, (hl+)
        ld      h, (hl)
        ld      l, a
        ld      de, #48
        add     hl, de
        ld      d, h
        ld      e, l                    ; the scene's table: 8 sets for each colour
        xor     a
5$:     ldh     (h_n), a
        ld      l, a
        ld      h, #>hist
        ld      a, (hl)
        or      a
        jr      nz, 6$
        ld      a, #8
        add     a, e
        ld      e, a
        jr      nc, 9$
        inc     d
        jr      9$
6$:     inc     a
        srl     a
        cp      #16
        jr      c, 7$
        ld      a, #15
7$:     add     a, #0xD0
        ld      h, a
        ld      bc, #hist + 16
8$:     ld      a, (de)
        inc     de
        ld      l, a
        ld      a, (bc)
        add     a, (hl)
        jr      nc, 20$
        ld      a, #255
20$:    ld      (bc), a
        inc     c
        ld      a, (de)
        inc     de
        ld      l, a
        ld      a, (bc)
        add     a, (hl)
        jr      nc, 21$
        ld      a, #255
21$:    ld      (bc), a
        inc     c
        ld      a, (de)
        inc     de
        ld      l, a
        ld      a, (bc)
        add     a, (hl)
        jr      nc, 22$
        ld      a, #255
22$:    ld      (bc), a
        inc     c
        ld      a, (de)
        inc     de
        ld      l, a
        ld      a, (bc)
        add     a, (hl)
        jr      nc, 23$
        ld      a, #255
23$:    ld      (bc), a
        inc     c
        ld      a, (de)
        inc     de
        ld      l, a
        ld      a, (bc)
        add     a, (hl)
        jr      nc, 24$
        ld      a, #255
24$:    ld      (bc), a
        inc     c
        ld      a, (de)
        inc     de
        ld      l, a
        ld      a, (bc)
        add     a, (hl)
        jr      nc, 25$
        ld      a, #255
25$:    ld      (bc), a
        inc     c
        ld      a, (de)
        inc     de
        ld      l, a
        ld      a, (bc)
        add     a, (hl)
        jr      nc, 26$
        ld      a, #255
26$:    ld      (bc), a
        inc     c
        ld      a, (de)
        inc     de
        ld      l, a
        ld      a, (bc)
        add     a, (hl)
        jr      nc, 27$
        ld      a, #255
27$:    ld      (bc), a
        inc     c
9$:     ldh     a, (h_n)
        inc     a
        cp      #16
        jr      nz, 5$
        ldh     a, (h_pic)
        ldh     (0x70), a
        ld      hl, #hist + 16
        ld      a, (hl+)
        ld      b, a                    ; the least
        ld      c, #0
11$:    ld      a, (hl)
        cp      b
        jr      nc, 12$
        ld      b, a
        ld      a, l
        and     #7
        ld      c, a
12$:    inc     l
        ld      a, l
        cp      #<hist + 24
        jr      nz, 11$
        ld      h, #>hist               ; hardly better than the one it has: it keeps that
        ldh     a, (h_set)
        add     a, #<hist + 16
        ld      l, a
        ld      a, b
        srl     a
        srl     a
        srl     a
        add     a, b
        jr      c, make
        cp      (hl)
        jr      nc, make
        ld      a, c
        ldh     (h_set), a
make:   ldh     a, (h_set)
        add     a, #8
; into program a of the scene. z: it came to its end
fit:    add     a, a
        ld      c, a
        ld      b, #0
        ld      hl, #_scene_at
        ld      a, (hl+)
        ld      h, (hl)
        ld      l, a
        add     hl, bc
        ld      a, (hl+)
        ld      b, (hl)
        ld      c, a
        ldh     a, (h_dst)
        ld      e, a
        ldh     a, (h_dst + 1)
        ld      d, a
        ldh     a, (h_src)
        ld      l, a
        ldh     a, (h_src + 1)
        ld      h, a
        di
        ld      (0xFF80), sp
        ld      sp, hl                  ; the tile is taken from the stack: 4 planes in 6 cycles
        ld      h, b
        ld      l, c
        jp      (hl)
fits::  ldh     a, (h_sp)
        ld      l, a
        ldh     a, (h_sp + 1)
        ld      h, a
        ld      sp, hl
        ei
        xor     a
        ret
fails:: ldh     a, (h_sp)
        ld      l, a
        ldh     a, (h_sp + 1)
        ld      h, a
        ld      sp, hl
        ei
        xor     a
        inc     a
        ret

; --- interrupts ----------------------------------------------------------------------------------------------------------
; The border is colour 0 of set 0: black, but for the lines of the picture. That is changed while nothing is drawn, behind line 21 and line 121.
lines_: push    af
        push    hl
        ldh     a, (0x45)
        cp      #100
        jr      nc, 5$
1$:     ldh     a, (0x44)
        cp      #21
        jr      c, 1$
        ld      hl, #0xFF69
2$:     ldh     a, (0x41)
        and     #3
        jr      nz, 2$
        ld      a, #0x80
        ldh     (0x68), a
        ldh     a, (h_low)
        ld      (hl), a
        ldh     a, (h_low + 1)
        ld      (hl), a
        ld      a, #120
        jr      9$
5$:     ldh     a, (0x44)
        cp      #121
        jr      c, 5$
        ld      hl, #0xFF69
6$:     ldh     a, (0x41)
        and     #3
        jr      nz, 6$
        ld      a, #0x80
        ldh     (0x68), a
        xor     a
        ld      (hl), a
        ld      (hl), a
        ld      a, #20
9$:     ldh     (0x45), a
        pop     hl
        pop     af
        reti

; Sixty times a second: the picture that is ready is shown, all at once
vblank: push    af
        push    bc
        push    de
        push    hl
        ld      a, (_flip)
        or      a
        jr      z, 9$
        ld      a, #1
        ldh     (0x4F), a
        ld      a, #>attrs              ; which set and which place, for all tiles
        ldh     (0x51), a
        ld      a, #<attrs
        ldh     (0x52), a
        ld      a, #0x98
        ldh     (0x53), a
        xor     a
        ldh     (0x54), a
        ld      a, #25
        ldh     (0x55), a
        ld      a, #0xC6                ; the last row: columns 10 to 19, C680, in the second bank
        ldh     (0x51), a
        ld      a, #0x80
        ldh     (0x52), a
        ld      a, #0x8F
        ldh     (0x53), a
        xor     a
        ldh     (0x54), a
        ld      a, #9
        ldh     (0x55), a
        xor     a
        ldh     (0x4F), a
        ld      a, #0xC5
        ldh     (0x51), a
        ld      a, #0xE0
        ldh     (0x52), a
        ld      a, #0x8F
        ldh     (0x53), a
        xor     a
        ldh     (0x54), a
        ld      a, #9
        ldh     (0x55), a
        ld      a, (_new_colours)
        or      a
        jr      z, 8$
        xor     a
        ld      (_new_colours), a
        ld      a, #0x82                ; all but the first
        ldh     (0x68), a
        ld      hl, #colours
        ld      a, (hl+)
        ldh     (h_low), a
        ld      a, (hl+)
        ldh     (h_low + 1), a
        ld      c, #0x69
        ld      b, #31
7$:     ld      a, (hl+)
        ldh     (c), a
        ld      a, (hl+)
        ldh     (c), a
        dec     b
        jr      nz, 7$
8$:     xor     a
        ld      (_flip), a
9$:     call    _tick                   ; it may read another bank
        ld      a, (_bank1)
        ld      (0x2000), a
        pop     hl
        pop     de
        pop     bc
        pop     af
        reti
"""
if __name__ == "__main__":
    de = "        ld      a, l\n        ld      (_arg), a\n        ld      a, h\n        ld      (_arg + 1), a\n"
    one_ = "        ld      (_arg), a\n"
    calls = c_call("tasks", "        ld      (_arg + 2), a\n" + de) + c_call("page", one_) + c_call("fill", de) + c_call("copy", de) + c_call("show", one_) \
        + c_call("play", de + "        ld      a, e\n        ld      (_arg + 2), a\n        ld      a, d\n        ld      (_arg + 3), a\n") + c_call("load", de)
    open(sys.argv[1], "w").write(TOP + calls + COLUMN)
