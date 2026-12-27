| The cartridge's head, what has to be set before C, and the interrupt at the end of the picture.
        .section .head,"ax"
        .global _start
        .org    0x400
        .long   0x04040404, 0x802000, 0, 0      | how the cartridge is read, and where it starts
        .org    0x2000
_start: move.w  #0x2700,%sr
        move.l  #0x00070007,0xF1A10C            | the byte orders: big
        move.l  #0x00070007,0xF0210C
        move.w  #0x1861,0xF00000                | the cartridge: 32 bits wide, and its speed
        move.w  #0x35CC,0xF00002                | the refresh of the memory
        lea     0x1FFFF0,%sp
        lea     __data_from,%a0
        lea     __data_start,%a1
        move.l  #__data_end,%d0
1:      cmp.l   %a1,%d0
        ble.s   2f
        move.l  (%a0)+,(%a1)+
        bra.s   1b
2:      lea     __bss_start,%a1
        move.l  #__bss_end,%d0
3:      cmp.l   %a1,%d0
        ble.s   4f
        clr.l   (%a1)+
        bra.s   3b
4:      move.l  #vertical,0x100
        jsr     main
5:      bra.s   5b
vertical:
        movem.l %d0-%d1/%a0-%a1,-(%sp)
        jsr     frame
        move.w  #0x101,0xF000E0
        move.w  #0,0xF000E2
        movem.l (%sp)+,%d0-%d1/%a0-%a1
        rte
