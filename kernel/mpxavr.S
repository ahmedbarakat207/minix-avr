#include <avr/io.h>

.section .bootloader.reset,"ax",@progbits
.global avr_boot_reset
.type avr_boot_reset, @function

avr_boot_reset:
    jmp     0

.size avr_boot_reset, .-avr_boot_reset

.section .text
.global avr_switch
.type avr_switch, @function

avr_switch:
    mov     r18, r24
    or      r18, r25
    breq    .Lrestore

    in      r18, _SFR_IO_ADDR(SREG)
    cli
    push    r18
    push    r2
    push    r3
    push    r4
    push    r5
    push    r6
    push    r7
    push    r8
    push    r9
    push    r10
    push    r11
    push    r12
    push    r13
    push    r14
    push    r15
    push    r16
    push    r17
    push    r28
    push    r29

    in      r26, _SFR_IO_ADDR(SPL)
    in      r27, _SFR_IO_ADDR(SPH)
    movw    r30, r24
    st      Z+, r26
    st      Z, r27

.Lrestore:
    cli
    out     _SFR_IO_ADDR(SPL), r22
    out     _SFR_IO_ADDR(SPH), r23
    pop     r29
    pop     r28
    pop     r17
    pop     r16
    pop     r15
    pop     r14
    pop     r13
    pop     r12
    pop     r11
    pop     r10
    pop     r9
    pop     r8
    pop     r7
    pop     r6
    pop     r5
    pop     r4
    pop     r3
    pop     r2
    pop     r18
    out     _SFR_IO_ADDR(SREG), r18
    clr     r1
    ret
