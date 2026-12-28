@ The ground's two sample loops (ground.cpp: line and line_pairs) in ARM, in IWRAM. They draw
@ the same pixels as the C, which the PC build runs.
@
@ Each takes r0: a ground_line_args (ground.cpp):
@   0 fb, 4 u, 8 v, 12 du, 16 dv, 20 a, 24 b, 28 cmap, 32 grid, 36 ybuf, 40 near, 44 w
@ u, v: the first sample, in cells, Q16; du, dv: a sample's step. The row of height byte h is
@ (a - h b) >> 12. The grid is 512 cells a side, a halfword each: colour | height << 8.
@
@ Registers in the loops: r1 u, r2 v, r3 du, r4 dv, r5 a, r6 b, r7 cmap, r8 grid, r9 the next
@ ybuf byte, r10 the end of ybuf; r0, r11, r12, lr scratch. [sp] holds fb less twice ybuf's
@ address, so a column's pixel is [sp] + 2 r9 less a constant; [sp, #4] near and [sp, #8] w.
@
@ A pixel the BSP drew is drawn over if its cell's near_w byte, less 1, is w or less (put() in ground.cpp).
@ The byte is at near + (its column's ybuf address >> 2) + (its row >> 2) * 32.

    .section .iwram, "ax", %progbits
    .arm
    .align  2

@ One sample of line: the cell, its row, and a branch to draw if it is above the column's top.
.macro SAMPLE draw
    mov     r11, r2, asr #16
    mov     r12, r1, asr #16
    add     r12, r12, r11, lsl #9
    mov     r12, r12, lsl #1
    ldrh    r12, [r8, r12]          @ cell
    ldrb    r11, [r9], #1           @ top
    mov     lr, r12, lsr #8
    mul     lr, r6, lr              @ h b (the height is the multiplier: one cycle)
    sub     lr, r5, lr              @ the row, Q12
    cmp     r11, lr, asr #12
    bgt     \draw
.endm

@ Draw a column from its top up to the sample's row, where the screen is still 0 or farther. In: r11 the
@ top, lr the row (Q12), r12 the cell.
.macro DRAW next
    movs    lr, lr, asr #12
    movmi   lr, #0
    strb    lr, [r9, #-1]           @ the column's new top
    and     r12, r12, #255
    ldrb    r12, [r7, r12]          @ through the colormap
    ldr     r0, [sp]
    orr     r12, r12, r12, lsl #8   @ the pixel pair
    add     r0, r0, r9, lsl #1      @ the column, row 0
    add     r0, r0, r11, lsl #8
    sub     r0, r0, r11, lsl #4     @ + top * 240: the row below the first to draw
    subs    r11, r11, lr            @ rows to draw: none if the top was row 0 already
    ble     \next
1:  ldrh    lr, [r0, #-240]!
    cmp     lr, #0
    bne     3f
    strh    r12, [r0]
2:  subs    r11, r11, #1
    bne     1b
    b       \next
3:  push    {r1, r2}                @ the BSP's
    ldrb    r1, [r9, #-1]           @ the row: the new top + rows left - 1
    add     r1, r1, r11
    sub     r1, r1, #1
    mov     r1, r1, lsr #2
    sub     r2, r9, #1
    mov     r2, r2, lsr #2
    add     r1, r2, r1, lsl #5
    ldr     r2, [sp, #12]
    ldrb    r1, [r2, r1]
    sub     r1, r1, #1              @ 0, always nearer, wraps
    ldr     r2, [sp, #16]
    cmp     r1, r2
    strlsh  r12, [r0]
    pop     {r1, r2}
    b       2b
.endm

    .global ground_line_arm
    .type   ground_line_arm, %function
ground_line_arm:
    push    {r4-r11, lr}
    add     r11, r0, #40
    ldmia   r11, {r11, r12}
    ldmia   r0, {r0-r9}
    add     r10, r9, #120
    sub     r0, r0, r9, lsl #1
    sub     r0, r0, #2              @ ybuf's pointer is one past the column when it draws
    push    {r0, r11, r12}
.Lline:                             @ two columns a pass
    SAMPLE  .Ldraw0
.Lnext0:
    add     r1, r1, r3
    add     r2, r2, r4
    SAMPLE  .Ldraw1
.Lnext1:
    add     r1, r1, r3
    add     r2, r2, r4
    cmp     r9, r10
    bne     .Lline
    add     sp, sp, #12
    pop     {r4-r11, lr}
    bx      lr
.Ldraw0:
.Ldraw1:
    DRAW    .Lback

@ Back to the pass, after the first column of its two or the second: ybuf is word aligned, so the
@ pointer is odd after the first.
.Lback:
    tst     r9, #1
    bne     .Lnext0
    b       .Lnext1
    .size   ground_line_arm, . - ground_line_arm

@ line_pairs: a sample for each pair of columns, drawn a word at a time from the lower of the
@ pair's two tops (ybuf is halfword aligned; one ldrh reads both).
    .global ground_pairs_arm
    .type   ground_pairs_arm, %function
ground_pairs_arm:
    push    {r4-r11, lr}
    add     r11, r0, #40
    ldmia   r11, {r11, r12}
    ldmia   r0, {r0-r9}
    add     r10, r9, #120
    sub     r0, r0, r9, lsl #1
    sub     r0, r0, #4              @ ybuf's pointer is two past the pair when it draws
    sub     sp, sp, #4              @ [sp, #12]: the row the pair draws up to
    push    {r0, r11, r12}
.Lpair:
    mov     r11, r2, asr #16
    mov     r12, r1, asr #16
    add     r12, r12, r11, lsl #9
    mov     r12, r12, lsl #1
    ldrh    r12, [r8, r12]          @ cell
    ldrh    r11, [r9], #2           @ the two tops
    mov     lr, r12, lsr #8
    mul     lr, r6, lr
    sub     lr, r5, lr              @ the row, Q12
    mov     r0, r11, lsr #8
    and     r11, r11, #255
    cmp     r11, r0
    movlt   r11, r0                 @ the lower top
    cmp     r11, lr, asr #12
    bgt     .Lpdraw
.Lpnext:
    add     r1, r1, r3
    add     r2, r2, r4
    cmp     r9, r10
    bne     .Lpair
    add     sp, sp, #16
    pop     {r4-r11, lr}
    bx      lr
.Lpdraw:
    movs    lr, lr, asr #12
    movmi   lr, #0
    str     lr, [sp, #12]
    and     r12, r12, #255
    ldrb    r12, [r7, r12]
    ldr     r0, [sp]
    orr     r12, r12, r12, lsl #8
    orr     r12, r12, r12, lsl #16  @ two pixel pairs
    add     r0, r0, r9, lsl #1
    add     r0, r0, r11, lsl #8
    sub     r0, r0, r11, lsl #4
    subs    r11, r11, lr            @ rows to draw: none if the top was row 0 already
    ble     .Lpnext
1:  ldr     lr, [r0, #-240]!
    cmp     lr, #0
    streq   r12, [r0]
    bne     3f
2:  subs    r11, r11, #1
    bne     1b
    ldr     lr, [sp, #12]           @ each column's top comes up to the row, if it was below it
    ldrb    r0, [r9, #-2]
    cmp     r0, lr
    strgtb  lr, [r9, #-2]
    ldrb    r0, [r9, #-1]
    cmp     r0, lr
    strgtb  lr, [r9, #-1]
    b       .Lpnext
3:  push    {r1, r2, r3}            @ a column drawn, or both
    ldr     r1, [sp, #24]
    add     r1, r1, r11             @ the row + 1
    sub     r3, r1, #1
    mov     r3, r3, lsr #2
    sub     r2, r9, #2
    mov     r2, r2, lsr #2
    add     r2, r2, r3, lsl #5
    ldr     r3, [sp, #16]
    ldrb    r2, [r3, r2]
    sub     r2, r2, #1
    ldr     r3, [sp, #20]
    cmp     r2, r3
    movhi   r1, #255                @ the BSP is nearer: under no column's top
    tst     lr, #0xFF               @ each column, if it is 0 (ls: Z), or the BSP's, the row over
    ldrneb  r2, [r9, #-2]           @ the column's top, and farther
    cmpne   r1, r2
    strlsh  r12, [r0]
    tst     lr, #0xFF0000
    ldrneb  r2, [r9, #-1]
    cmpne   r1, r2
    strlsh  r12, [r0, #2]
    pop     {r1, r2, r3}
    b       2b
    .size   ground_pairs_arm, . - ground_pairs_arm
