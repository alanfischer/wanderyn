@ The renderer's perspective span, in ARM: draw_span in render.cpp, bit for bit. render.cpp
@ keeps the C version for the PC build, and for the rare span this one hands back.
@
@ int span_arm(active_face & F, int y, int x0, int x1): 0 once the span is drawn; 1, before
@ drawing anything, if a texture coordinate needs the general 64-bit shift (sh - extra under
@ 32: never seen on the test maps, where it is 32 to 41). The C version then draws it.
@
@ Three passes, each in registers:
@   1. 1/q at every segment boundary: recip() exactly (table, interpolation, shift), kept as
@      (r, 61 - n) pairs on the stack.
@   2. u and v there: (p * r) >> (sh - extra), as tex_coord(), over the pairs in place.
@   3. The pixels, segment by segment: the step from the boundaries, then a jump into an
@      unrolled 16-pixel body (a segment is at most 16 pixels).
@ Boundary k is at x0 + 16 k, and the last at x1. Values step by wrapping adds, as lin() and
@ draw_span do, so the last is the value at x0 plus n one-pixel steps.
@
@ active_face, as render.cpp lays it out (static_asserts there keep these in step):
    .equ F_QA, 36           @ qa, qb, qc; ua, ub, uc; va, vb, vc
    .equ F_UA, 48
    .equ F_VA, 60
    .equ F_USHIFT, 72
    .equ F_VSHIFT, 76
    .equ F_TEX, 80
    .equ F_CMAP, 84
@ span_globals, in render.cpp: recip_tab, inv_len, &fb
    .equ G_RECIP, 0
    .equ G_INVLEN, 4
    .equ G_FB, 8
@ The stack frame, below the saved registers:
    .equ S_BUF, 0           @ int32_t[2 * 10]: (r, sh), then (u, v), per boundary
    .equ S_PUL, 80          @ Pu, Pv at x1
    .equ S_PVL, 84
    .equ S_N, 88
    .equ S_NSEG, 92
    .equ S_SIZE, 96

    .section .iwram.span_arm, "ax", %progbits
    .arm
    .align 2
    .global span_arm
    .type span_arm, %function
span_arm:
    push    {r4-r11, lr}
    sub     sp, sp, #S_SIZE
    mov     lr, r0                  @ lr = F, through passes 1 and 2
    sub     r4, r3, r2              @ n = x1 - x0
    add     r5, r4, #15
    mov     r5, r5, asr #4          @ nseg
    str     r4, [sp, #S_N]
    str     r5, [sp, #S_NSEG]
    @ Pu, Pv at x0 and x1, for pass 2: P = a x0 + b y + c; at x1, P + a n
    add     r6, lr, #F_UA
    ldmia   r6, {r6, r7, r8}        @ ua, ub, uc
    mla     r8, r6, r2, r8
    mla     r8, r7, r1, r8
    str     r8, [sp, #S_BUF]        @ (Pu at x0, until pass 1 overwrites it: read first)
    mla     r8, r6, r4, r8
    str     r8, [sp, #S_PUL]
    add     r6, lr, #F_VA
    ldmia   r6, {r6, r7, r8}        @ va, vb, vc
    mla     r8, r6, r2, r8
    mla     r8, r7, r1, r8
    str     r8, [sp, #S_BUF + 4]    @ (Pv at x0)
    mla     r8, r6, r4, r8
    str     r8, [sp, #S_PVL]
    @ q at x0 and x1
    add     r6, lr, #F_QA
    ldmia   r6, {r6, r7, r8}        @ qa, qb, qc
    mla     r0, r6, r2, r8
    mla     r0, r7, r1, r0
    mla     r12, r6, r4, r0
    @ dst = fb + 120 y + x0, kept in r9 over pass 1, then on the stack
    ldr     r9, =span_globals
    ldr     r10, [r9, #G_FB]
    ldr     r10, [r10]
    rsb     r11, r1, r1, lsl #4     @ 15 y
    add     r11, r2, r11, lsl #3    @ 120 y + x0
    add     r10, r10, r11, lsl #1
    ldr     r4, [r9, #G_RECIP]
    ldr     r11, [r9, #G_INVLEN]
    ldr     r9, [sp, #S_BUF]        @ Pu, Pv at x0, out of the buffer before pass 1
    ldr     r7, [sp, #S_BUF + 4]
    push    {r7, r9, r10, r11}      @ Pv0, Pu0, dst, inv_len: popped after pass 1
    mov     r1, r6, lsl #4          @ qa per segment
    mov     r2, r5
    add     r3, sp, #16 + S_BUF
    sub     r4, r4, #1024           @ recip_tab - 256 entries

@ --- pass 1: r and 61 - n at each boundary ------------------------------------------------
@ r0 q, r1 qa << 4, r2 boundaries left, r3 out, r4 recip_tab - 256, r5 x, r6 n, r7 a, r8 b,
@ r9 f, r10 lo, r11 hi, r12 q at x1
1:
    cmp     r2, #0
    moveq   r0, r12                 @ the last boundary: q at x1
    @ x = q > 0 ? q : 1, normalised into [2^30, 2^31) by n: norm_shift()
    cmp     r0, #1
    movlt   r5, #1
    movge   r5, r0
    mov     r6, #0
    cmp     r5, #0x8000
    movlo   r5, r5, lsl #16
    movlo   r6, #16
    cmp     r5, #0x800000
    movlo   r5, r5, lsl #8
    addlo   r6, r6, #8
    cmp     r5, #0x8000000
    movlo   r5, r5, lsl #4
    addlo   r6, r6, #4
    cmp     r5, #0x20000000
    movlo   r5, r5, lsl #2
    addlo   r6, r6, #2
    cmp     r5, #0x40000000
    movlo   r5, r5, lsl #1
    addlo   r6, r6, #1
    @ recip_norm(): a, b = recip_tab[i], [i + 1], i = (x >> 22) - 256; f = (x >> 8) & 0x3FFF
    mov     r7, r5, lsr #22
    add     r7, r4, r7, lsl #2
    ldmia   r7, {r7, r8}
    mov     r9, r5, lsl #10
    mov     r9, r9, lsr #18
    sub     r8, r7, r8
    umull   r10, r11, r8, r9
    mov     r10, r10, lsr #14
    orr     r10, r10, r11, lsl #18
    sub     r7, r7, r10             @ r = a - ((a - b) f >> 14)
    rsb     r8, r6, #61             @ sh = 61 - n
    stmia   r3!, {r7, r8}
    add     r0, r0, r1
    subs    r2, r2, #1
    bge     1b

@ --- pass 2: u, v over the pairs, in place ------------------------------------------------
@ r0 Pu, r1 Pv, r2 ua << 4, r3 va << 4, r4 boundaries left, r5 ptr, r6 ushift + 32,
@ r7 vshift + 32, r8 r, r9 sh, r10 lo / u, r11 hi / v, r12 scratch
    pop     {r1, r12}               @ Pv, Pu at x0 (dst, inv_len stay pushed)
    mov     r0, r12
    ldr     r2, [lr, #F_UA]
    mov     r2, r2, lsl #4
    ldr     r3, [lr, #F_VA]
    mov     r3, r3, lsl #4
    ldr     r4, [sp, #8 + S_NSEG]
    add     r5, sp, #8 + S_BUF
    ldr     r6, [lr, #F_USHIFT]
    add     r6, r6, #32
    ldr     r7, [lr, #F_VSHIFT]
    add     r7, r7, #32
2:
    cmp     r4, #0
    ldreq   r0, [sp, #8 + S_PUL]    @ the last boundary: Pu, Pv at x1
    ldreq   r1, [sp, #8 + S_PVL]
    ldmia   r5, {r8, r9}
    smull   r10, r11, r0, r8
    subs    r12, r9, r6             @ sh - extra - 32
    bmi     9f
    mov     r10, r11, asr r12       @ u: the high word, shifted
    smull   r12, r11, r1, r8
    subs    r8, r9, r7
    bmi     9f
    mov     r11, r11, asr r8        @ v
    stmia   r5!, {r10, r11}
    add     r0, r0, r2
    add     r1, r1, r3
    subs    r4, r4, #1
    bge     2b

@ --- pass 3: pixels ---------------------------------------------------------------------
@ r0 uv, r1 duv, r2 tex, r3 colour map, r4 texel row mask, r5 dst, r6 scratch,
@ r7 segments left, r8 buffer, r9 pixels left, r10-r12 and lr scratch; inv_len at [sp, #4]
    ldr     r2, [lr, #F_TEX]
    ldr     r3, [lr, #F_CMAP]
    ldr     r5, [sp]                @ dst
    ldr     r7, [sp, #8 + S_NSEG]
    ldr     r9, [sp, #8 + S_N]
    add     r8, sp, #8 + S_BUF
    mov     r4, #0xFC0
3:
    ldmia   r8!, {r10, r11}         @ u0, v0
    ldmia   r8, {r12, lr}           @ u1, v1
    sub     r12, r12, r10           @ du, dv over the segment
    sub     lr, lr, r11
    @ uv = pack_uv(u0, v0): (u0 >> 6) << 16 | (v0 >> 6) & 0xFFFF
    mov     r10, r10, asr #6
    mov     r11, r11, lsl #10
    mov     r11, r11, lsr #16
    orr     r0, r11, r10, lsl #16
    cmp     r9, #16
    blt     4f
    @ a whole segment: du >> 4, dv >> 4
    mov     r12, r12, asr #4
    mov     lr, lr, asr #4
    mov     r6, #16
    b       5f
4:  @ the last, short segment: d * inv_len[left] >> 16
    ldr     r6, [sp, #4]
    ldr     r6, [r6, r9, lsl #2]
    smull   r10, r11, r12, r6
    mov     r12, r10, lsr #16
    orr     r12, r12, r11, lsl #16
    smull   r10, r11, lr, r6
    mov     lr, r10, lsr #16
    orr     lr, lr, r11, lsl #16
    mov     r6, r9
5:  @ duv = pack_step(du, dv): (du >> 6) << 16 + (dv >> 6)
    mov     r12, r12, asr #6
    mov     lr, lr, asr #6
    add     r1, lr, r12, lsl #16
    sub     r9, r9, r6
    @ jump into the body at pixel 16 - len: 7 instructions (28 bytes) each
    rsb     r6, r6, #16
    rsb     r6, r6, r6, lsl #3
    add     pc, pc, r6, lsl #2
    nop
    .rept 16
    and     r6, r4, r0, lsr #4
    orr     r6, r6, r0, lsr #26
    ldrb    r6, [r2, r6]
    ldrb    r6, [r3, r6]
    add     r6, r6, r6, lsl #8
    strh    r6, [r5], #2
    add     r0, r0, r1
    .endr
    subs    r7, r7, #1
    bne     3b
    mov     r0, #0
    add     sp, sp, #8 + S_SIZE
    pop     {r4-r11, lr}
    bx      lr

9:  @ a shift under 32: the C version draws this span
    mov     r0, #1
    add     sp, sp, #8 + S_SIZE
    pop     {r4-r11, lr}
    bx      lr
    .ltorg
    .size span_arm, . - span_arm
