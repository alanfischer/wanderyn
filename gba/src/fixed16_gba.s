@ fixed16's divide for the GBA, plugged into hop through HOP_FIXED16_DIV_RAW (fixed16_gba.h).
@
@ int32_t gba_div16(int32_t a, int32_t b): a * 2^16 / b, truncated toward zero, its low 32 bits
@ kept, and b == 0 saturating: hop's fixed16::div_raw, bit for bit. GCC does that division
@ through libgcc's general 64-by-64 routine, and the ARM7 has no divide instruction.
@
@ This divides by multiplying by a reciprocal, in about 110 cycles:
@   1. Normalise: shift |b| up until its top bit is set, to d, and the dividend |a| * 2^16
@      by as much, to U (64 bits). The quotient U / d is the one wanted.
@   2. The reciprocal V = 2^64 / d - 2^32, from a 256-entry table and two Newton steps, kept
@      under the true value (by at most 4: checked for every d).
@   3. The estimate q = (U >> 32) * (2^32 + V) / 2^32 is then a few under the quotient, never
@      over; add d back while the remainder U - q d is still d or more (at most 3 times in
@      400 million random trials).
@ A quotient that doesn't fit 32 bits (|a| / 2^16 >= |b|) goes to gba_div16_slow, hop's formula
@ in C, and a power-of-two d is a shift.
@
@ Each routine has its own section, so a ROM that doesn't call one doesn't spend IWRAM on it.

    .section .iwram.gba_div16, "ax", %progbits
    .arm
    .align  2
    .global gba_div16
    .type   gba_div16, %function
gba_div16:
    cmp     r1, #0
    beq     .Lby_zero
    stmfd   sp!, {r4-r6}
    eor     r12, r0, r1             @ the quotient's sign, in bit 31
    movs    r2, r0                  @ |a|
    rsbmi   r2, r2, #0
    movs    r3, r1                  @ |b|
    rsbmi   r3, r3, #0
    mov     r4, r2, lsr #16         @ |a| * 2^16 as the pair r4:r5
    cmp     r4, r3
    bhs     .Lwide                  @ the quotient needs more than 32 bits
    mov     r5, r2, lsl #16
    @ 1. Normalise |b| into d (r3), counting the shift in r6, and shift U (r4:r5) by as much.
    mov     r6, #0
    cmp     r3, #0x10000
    movlo   r3, r3, lsl #16
    addlo   r6, r6, #16
    cmp     r3, #0x1000000
    movlo   r3, r3, lsl #8
    addlo   r6, r6, #8
    cmp     r3, #0x10000000
    movlo   r3, r3, lsl #4
    addlo   r6, r6, #4
    cmp     r3, #0x40000000
    movlo   r3, r3, lsl #2
    addlo   r6, r6, #2
    cmp     r3, #0x80000000
    movlo   r3, r3, lsl #1
    addlo   r6, r6, #1
    rsb     r2, r6, #32
    mov     r4, r4, lsl r6
    orr     r4, r4, r5, lsr r2      @ a register shift by 32 (no shift at all) gives 0
    mov     r5, r5, lsl r6
    cmp     r3, #0x80000000
    beq     .Lpower_of_two
    @ 2. The reciprocal V (r6): the table's 16 bits for d's next 8, then two Newton steps,
    @ each V += E + V E / 2^32 with E = 2^32 - (d + d V / 2^32), the error of x y = 1.
    ldr     r2, =gba_div16_table
    mov     r6, r3, lsl #1
    mov     r6, r6, lsr #24
    add     r2, r2, r6, lsl #1
    ldrh    r6, [r2]
    mov     r6, r6, lsl #16
    .rept   2
    umull   r1, r2, r3, r6
    add     r2, r2, r3
    rsb     r2, r2, #0              @ E, small: the multiplier, which ends the multiply early
    umull   r1, r0, r6, r2
    add     r6, r6, r2
    add     r6, r6, r0
    .endr
    subs    r6, r6, #2              @ the steps' truncations can leave it a unit over
    movcc   r6, #0
    @ 3. The estimate q (r0), the remainder U - q d (r4:r5), and the fix-up.
    umull   r1, r0, r4, r6
    add     r0, r0, r4
    umull   r1, r2, r3, r0
    subs    r5, r5, r1
    sbc     r4, r4, r2
1:  cmp     r4, #0
    cmpeq   r5, r3
    blo     .Lsign
    subs    r5, r5, r3
    sbc     r4, r4, #0
    add     r0, r0, #1
    b       1b
.Lpower_of_two:
    mov     r0, r4, lsl #1          @ U / 2^31
    orr     r0, r0, r5, lsr #31
.Lsign:
    cmp     r12, #0
    rsbmi   r0, r0, #0
    ldmfd   sp!, {r4-r6}
    bx      lr
.Lwide:
    ldmfd   sp!, {r4-r6}
    ldr     r12, =gba_div16_slow
    bx      r12
.Lby_zero:
    cmp     r0, #0
    mvnge   r0, #0x80000000         @ INT32_MAX
    movlt   r0, #0x80000000         @ INT32_MIN
    bx      lr
    .pool
    .size   gba_div16, . - gba_div16

@ The reciprocals' first 16 bits: entry i is 2^16 (512 / (257 + i) - 1), truncated, which is under
@ 2^16 (1 / x - 1) for every x = d / 2^32 whose bits after the top one start with i.
    .section .rodata
    .align  1
    .type   gba_div16_table, %object
gba_div16_table:
    .hword  65025, 64519, 64017, 63519, 63025, 62534, 62047, 61564
    .hword  61084, 60608, 60136, 59667, 59201, 58739, 58281, 57825
    .hword  57374, 56925, 56480, 56038, 55599, 55163, 54730, 54301
    .hword  53874, 53451, 53030, 52613, 52198, 51787, 51378, 50972
    .hword  50569, 50168, 49771, 49376, 48984, 48594, 48207, 47823
    .hword  47441, 47062, 46686, 46312, 45940, 45571, 45204, 44840
    .hword  44478, 44119, 43761, 43406, 43054, 42704, 42356, 42010
    .hword  41666, 41325, 40986, 40648, 40313, 39981, 39650, 39321
    .hword  38994, 38670, 38347, 38027, 37708, 37391, 37076, 36764
    .hword  36453, 36144, 35836, 35531, 35228, 34926, 34626, 34328
    .hword  34032, 33737, 33444, 33153, 32864, 32576, 32290, 32005
    .hword  31723, 31442, 31162, 30884, 30608, 30333, 30060, 29789
    .hword  29519, 29250, 28983, 28718, 28454, 28191, 27930, 27670
    .hword  27412, 27155, 26900, 26646, 26393, 26142, 25892, 25644
    .hword  25397, 25151, 24907, 24664, 24422, 24181, 23942, 23704
    .hword  23467, 23232, 22998, 22765, 22533, 22302, 22073, 21845
    .hword  21618, 21392, 21167, 20944, 20722, 20501, 20280, 20062
    .hword  19844, 19627, 19411, 19197, 18983, 18771, 18560, 18350
    .hword  18140, 17932, 17725, 17519, 17314, 17110, 16907, 16705
    .hword  16504, 16304, 16104, 15906, 15709, 15513, 15318, 15123
    .hword  14930, 14737, 14546, 14355, 14165, 13976, 13788, 13601
    .hword  13415, 13230, 13045, 12862, 12679, 12497, 12316, 12136
    .hword  11956, 11778, 11600, 11423, 11247, 11072, 10897, 10724
    .hword  10551, 10379, 10207, 10037, 9867, 9698, 9529, 9362
    .hword  9195, 9029, 8864, 8699, 8535, 8372, 8210, 8048
    .hword  7887, 7726, 7567, 7408, 7250, 7092, 6935, 6779
    .hword  6624, 6469, 6315, 6161, 6008, 5856, 5704, 5553
    .hword  5403, 5253, 5104, 4956, 4808, 4661, 4515, 4369
    .hword  4223, 4079, 3934, 3791, 3648, 3506, 3364, 3223
    .hword  3082, 2942, 2802, 2664, 2525, 2387, 2250, 2114
    .hword  1977, 1842, 1707, 1572, 1438, 1305, 1172, 1040
    .hword  908, 777, 646, 516, 386, 257, 128, 0
    .size   gba_div16_table, . - gba_div16_table

@ int32_t gba_mul16(int32_t a, int32_t b): a * b / 2^16, rounded toward -infinity: the middle 32
@ bits of the 64-bit product, as hop's fixed16::mul_raw. For Thumb code, which has no smull.
    .section .iwram.gba_mul16, "ax", %progbits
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
    .section .iwram.gba_smull, "ax", %progbits
    .arm
    .align  2
    .global gba_smull
    .type   gba_smull, %function
gba_smull:
    smull   r2, r1, r0, r1
    mov     r0, r2
    bx      lr
    .size   gba_smull, . - gba_smull

@ int32_t gba_sqrt16(int32_t raw): floor(sqrt(raw * 2^16)), 0 for raw <= 0, for hop's
@ HOP_FIXED16_SQRT_RAW: fixed16_sqrt_floor (fixed16_sqrt.h), bit for bit, in about 90 cycles.
@ hop's own takes two divides. The root is digit by digit, in two phases:
@   1. The top 16 bits are the root of raw itself, by Wilco Dijkstra's three instructions a
@      bit: r1 holds the root so far interleaved with the trial bit, so that r1 rotated by
@      2n is the trial subtrahend at step n, and r0 is left as the remainder raw - root^2.
@   2. The 8 bits from the zero pairs of the * 2^16: the remainder shifts up two bits, and
@      the trial is 4 root + 1. The remainder alternates between r0 and r2, under 2^27.
    .section .iwram.gba_sqrt16, "ax", %progbits
    .arm
    .align  2
    .global gba_sqrt16
    .type   gba_sqrt16, %function
gba_sqrt16:
    cmp     r0, #0
    movle   r0, #0
    bxle    lr
    mov     r1, #0x40000000
    mov     r2, #0xC0000000
    cmp     r0, r1                  @ step 0 (a rotation by 0 isn't encodable)
    subhs   r0, r0, r1
    adc     r1, r2, r1, lsl #1
    .irp    n, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15
    cmp     r0, r1, ror #(2 * \n)
    subhs   r0, r0, r1, ror #(2 * \n)
    adc     r1, r2, r1, lsl #1
    .endr
    bic     r1, r1, #0xFF000000     @ the 16 root bits
    bic     r1, r1, #0x00FF0000
    mov     r12, #1
    .rept   4
    add     r3, r12, r1, lsl #2     @ trial 4 root + 1
    rsbs    r2, r3, r0, lsl #2      @ 4 rem - trial; carry set if it fits
    movcc   r2, r0, lsl #2
    adc     r1, r1, r1              @ root = 2 root + that bit
    add     r3, r12, r1, lsl #2
    rsbs    r0, r3, r2, lsl #2
    movcc   r0, r2, lsl #2
    adc     r1, r1, r1
    .endr
    mov     r0, r1
    bx      lr
    .size   gba_sqrt16, . - gba_sqrt16
