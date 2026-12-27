@ The console's interrupt, once a picture. The work is done on the program's own stack: the interrupt's has 160 bytes.
        .section .iwram,"ax",%progbits
        .arm
        .align 2
        .global irq
irq:    mrs     r2,spsr
        stmfd   sp!,{r2,lr}
        msr     cpsr_c,#0x9F
        stmfd   sp!,{r3,lr}
        bl      vblank
        ldmfd   sp!,{r3,lr}
        msr     cpsr_c,#0x92
        ldmfd   sp!,{r2,lr}
        msr     spsr,r2
        bx      lr
