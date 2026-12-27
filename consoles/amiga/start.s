| The start of the program on a floppy, which has to come first: a stack of its own, and play(the memory for the parts). And what interrupts it.
        .text
        lea     stack_end,%sp
        move.l  %a0,-(%sp)
        jsr     _play
1:      bra.s   1b
        .globl  _on_frame, _on_key
_on_frame:
        movem.l %d0-%d1/%a0-%a1,-(%sp)
        jsr     _frame_begins
        move.w  #0x70,0xDFF09C
        move.w  #0x70,0xDFF09C
        movem.l (%sp)+,%d0-%d1/%a0-%a1
        rte
_on_key:
        movem.l %d0-%d1/%a0-%a1,-(%sp)
        jsr     _key_comes
        move.w  #0x08,0xDFF09C
        move.w  #0x08,0xDFF09C
        movem.l (%sp)+,%d0-%d1/%a0-%a1
        rte
| d0 * d1, for the compiler: the library's asks the system how to do it
        .globl  "@__mulsi3"
"@__mulsi3":
        move.l  %d2,-(%sp)
        move.l  %d0,%d2
        swap    %d2
        mulu.w  %d1,%d2
        move.l  %d1,-(%sp)
        swap    %d1
        mulu.w  %d0,%d1
        add.w   %d1,%d2
        swap    %d2
        clr.w   %d2
        move.l  (%sp)+,%d1
        mulu.w  %d1,%d0
        add.l   %d2,%d0
        move.l  (%sp)+,%d2
        rts
| d0 / d1, the rest in d1
        .globl  "@__udivmodsi4"
"@__udivmodsi4":
        movem.l %d2-%d4,-(%sp)
        cmp.l   #0x10000,%d1
        bcc.s   2f
        move.l  %d0,%d2                 | by 16 bits: the high half first
        clr.w   %d2
        swap    %d2
        divu.w  %d1,%d2
        move.w  %d2,%d3
        swap    %d3
        move.w  %d0,%d2
        divu.w  %d1,%d2
        move.w  %d2,%d3
        move.l  %d3,%d0
        clr.w   %d2
        swap    %d2
        move.l  %d2,%d1
        bra.s   5f
2:      moveq   #0,%d2                  | bit by bit
        moveq   #31,%d4
3:      add.l   %d0,%d0
        addx.l  %d2,%d2
        cmp.l   %d1,%d2
        bcs.s   4f
        sub.l   %d1,%d2
        addq.b  #1,%d0
4:      dbra    %d4,3b
        move.l  %d2,%d1
5:      movem.l (%sp)+,%d2-%d4
        rts
        .bss
        .balign 4
        .space  8192
stack_end:
