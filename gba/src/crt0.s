@ GBA start-up: the cartridge header, stacks, copying code and data into IWRAM and EWRAM,
@ zeroing .bss, running static constructors, then main(). The one interrupt, the vertical
@ blank's for the sound (sound_gba.cpp), runs on the IRQ stack set here.
    .section .crt0, "ax"
    .arm
    .global _start
_start:
    b       start
    .fill   188, 1, 0          @ logo, title, codes, checksum: filled by gbafix / gbaheader.py

start:
    mov     r0, #0x12          @ IRQ mode
    msr     cpsr_c, r0
    ldr     sp, =0x03007FA0
    mov     r0, #0x1F          @ System mode
    msr     cpsr_c, r0
    ldr     sp, =0x03007F00

    ldr     r0, =__iwram_lma
    ldr     r1, =__iwram_start
    ldr     r2, =__iwram_end
    bl      copy
    ldr     r0, =__ewram_lma
    ldr     r1, =__ewram_start
    ldr     r2, =__ewram_end
    bl      copy
    ldr     r1, =__bss_start
    ldr     r2, =__bss_end
    bl      zero
    ldr     r1, =__ewram_bss_start
    ldr     r2, =__ewram_bss_end
    bl      zero

    ldr     r4, =__init_array_start   @ static constructors
    ldr     r5, =__init_array_end
1:  cmp     r4, r5
    bhs     2f
    ldr     r0, [r4], #4
    mov     lr, pc
    bx      r0
    b       1b
2:
    ldr     r0, =main
    mov     lr, pc
    bx      r0
    b       .

copy:
    cmp     r1, r2
    ldrlt   r3, [r0], #4
    strlt   r3, [r1], #4
    blt     copy
    bx      lr

zero:
    mov     r0, #0
1:  cmp     r1, r2
    strlt   r0, [r1], #4
    blt     1b
    bx      lr
    .pool

@ void gba_call_on_stack(void (*fn)(), void * stack_top): calls fn with sp at stack_top, then
@ puts the stack back. For code whose stack wants more than IWRAM's few KB.
    .text
    .arm
    .align  2
    .global gba_call_on_stack
    .type   gba_call_on_stack, %function
gba_call_on_stack:
    stmfd   sp!, {r4, lr}
    mov     r4, sp
    mov     sp, r1
    mov     lr, pc
    bx      r0
    mov     sp, r4
    ldmfd   sp!, {r4, lr}
    bx      lr
    .size   gba_call_on_stack, . - gba_call_on_stack
