@ fixed16's divide for the GBA, plugged into hop through HOP_FIXED16_DIV_RAW (fixed16_gba.h).
@
@ int32_t gba_div16(int32_t a, int32_t b): a * 2^16 / b, truncated toward zero, its low 32 bits
@ kept, and b == 0 saturating: hop's fixed16::div_raw, bit for bit. GCC does that division
@ through libgcc's general 64-by-64 routine; the ARM7 has no divide instruction, but the
@ dividend has only 48 bits and the quotient almost always fits in 32, so 32 steps of
@ shift-and-subtract, unrolled in IWRAM, give it in about 180 cycles. A quotient that doesn't
@ fit (|a| / 2^16 >= |b|) goes to gba_div16_slow, hop's formula in C.

    .section .iwram, "ax", %progbits
    .arm
    .align  2
    .global gba_div16
    .type   gba_div16, %function
gba_div16:
    cmp     r1, #0
    beq     .Lby_zero
    str     r4, [sp, #-4]!
    eor     r12, r0, r1             @ the quotient's sign, in bit 31
    movs    r2, r0                  @ |a|
    rsbmi   r2, r2, #0
    movs    r3, r1                  @ |b|
    rsbmi   r3, r3, #0
    mov     r4, r2, lsr #16         @ |a| * 2^16 as the pair r4:r2
    mov     r2, r2, lsl #16
    cmp     r4, r3
    bhs     .Lwide                  @ the quotient needs more than 32 bits
    @ Each step shifts the pair left a bit, and subtracts |b| from the high word where it
    @ fits (or where the shift carried out of it), shifting a quotient bit into r2.
    .rept   32
    adds    r2, r2, r2
    adcs    r4, r4, r4
    cmpcc   r4, r3
    subcs   r4, r4, r3
    orrcs   r2, r2, #1
    .endr
    cmp     r12, #0
    rsbmi   r2, r2, #0
    mov     r0, r2
    ldr     r4, [sp], #4
    bx      lr
.Lwide:
    ldr     r4, [sp], #4
    ldr     r12, =gba_div16_slow
    bx      r12
.Lby_zero:
    cmp     r0, #0
    mvnge   r0, #0x80000000         @ INT32_MAX
    movlt   r0, #0x80000000         @ INT32_MIN
    bx      lr
    .pool
    .size   gba_div16, . - gba_div16

@ int32_t gba_mul16(int32_t a, int32_t b): a * b / 2^16, rounded toward -infinity: the middle 32
@ bits of the 64-bit product, as hop's fixed16::mul_raw. For Thumb code, which has no smull.
    .section .iwram, "ax", %progbits
    .arm
    .align  2
    .global gba_mul16
    .type   gba_mul16, %function
gba_mul16:
    smull   r2, r3, r0, r1
    mov     r0, r2, lsr #16
    orr     r0, r0, r3, lsl #16
    bx      lr
    .size   gba_mul16, . - gba_mul16

@ int64_t gba_smull(int32_t a, int32_t b): the whole signed product, for hop's fused sums.
    .global gba_smull
    .type   gba_smull, %function
gba_smull:
    smull   r2, r1, r0, r1
    mov     r0, r2
    bx      lr
    .size   gba_smull, . - gba_smull
