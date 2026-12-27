| The first two sectors of disk 1, which the ROM reads and starts. They read the program, find 512 KB beside the first 512 KB,
| and then take the whole machine: from there on nothing of the ROM is used. floppy.py fills in the numbers at `sizes`.
        .text
        .ascii  "DOS\0"
        .long   0, 880
        move.l  %a1,%a5                 | the request for the disk drive
        lea     sizes(%pc),%a4
        move.l  322(%a6),%a0            | what memory there is
1:      move.l  (%a0),%d0
        beq.s   bad
        move.l  20(%a0),%d6
        addq.l  #7,%d6
        and.w   #0xFFF8,%d6
        cmp.l   #0x80000,%d6            | the first 512 KB are for pictures and sounds
        bcc.s   2f
        move.l  #0x80000,%d6
2:      move.l  24(%a0),%d1
        sub.l   %d6,%d1
        bcs.s   3f
        move.l  4(%a4),%d2
        add.l   16(%a4),%d2
        cmp.l   %d2,%d1
        bcc.s   4f
3:      move.l  %d0,%a0
        bra.s   1b
4:      move.l  (%a4),%d0               | bytes on the disk
        moveq   #2,%d1                  | to memory the drive can reach
        jsr     -198(%a6)
        move.l  %d0,%a2
        tst.l   %d0
        beq.s   bad
        move.l  %a5,%a1
        move.w  #2,28(%a1)              | read
        move.l  (%a4),36(%a1)
        move.l  %a2,40(%a1)
        move.l  #1536,44(%a1)
        jsr     -456(%a6)
        tst.l   %d0
        bne.s   bad
        lea     super(%pc),%a5
        jsr     -30(%a6)
bad:    move.w  #0xF00,0xDFF180         | red: no memory, or the disk cannot be read
        bra.s   bad
super:  move.w  #0x2700,%sr
        lea     0xDFF000,%a0
        move.w  #0x7FFF,0x9A(%a0)
        move.w  #0x7FFF,0x96(%a0)
        move.w  #0x7FFF,0x9C(%a0)
        move.w  #0,0x180(%a0)
        movem.l 4(%a4),%d3-%d5/%d7      | bytes in memory, long words of program, places with an address, bytes before it
        lea     last(%pc),%a0
        lea     0x100.w,%a1
        moveq   #(sizes-last)/4-1,%d0
1:      move.l  (%a0)+,(%a1)+
        dbra    %d0,1b
        jmp     0x100.w
        .balign 4
last:   lea     0x1000.w,%a1            | from here on at 0x100: first the program goes to the bottom, out of the way of itself
        move.l  %d4,%d0
        add.l   %d5,%d0
1:      move.l  (%a2)+,(%a1)+
        subq.l  #1,%d0
        bne.s   1b
        move.l  %d6,%a3
        add.l   %d7,%a3
        lea     0x1000.w,%a0
        move.l  %a3,%a1
        move.l  %d4,%d0
2:      move.l  (%a0)+,(%a1)+
        subq.l  #1,%d0
        bne.s   2b
        lsr.l   #2,%d3
        sub.l   %d4,%d3
3:      clr.l   (%a1)+
        subq.l  #1,%d3
        bne.s   3b
        move.l  %a3,%d1
4:      move.l  (%a0)+,%a1
        add.l   %d1,(%a3,%a1.l)
        subq.l  #1,%d5
        bne.s   4b
        move.l  %d6,%a0
        jmp     (%a3)
        .balign 4
sizes:  .long   0, 0, 0, 0, 0
