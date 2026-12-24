@ Puts the CPU in the state the phone hands over: SVC, MMU and caches on, RAM at PA+0x40000000.
    .syntax unified
    .arm
    .globl _start
_start:
    cpsid   if, #0x13
    ldr     r0, =0x80404000
    mov     r1, #0
    add     r2, r0, #0x4000
1:  str     r1, [r0], #4
    cmp     r0, r2
    bne     1b
    ldr     r0, =0x80404000
    ldr     r1, =0x8000040E
    add     r2, r0, #0x3000         @ VA 0xC0000000
    add     r3, r0, #0x2000         @ VA 0x80000000, for this stub
    mov     r4, #512
2:  str     r1, [r2], #4
    str     r1, [r3], #4
    add     r1, r1, #0x100000
    subs    r4, r4, #1
    bne     2b
    mvn     r1, #0
    mcr     p15, 0, r1, c3, c0, 0
    orr     r0, r0, #0x4A
    mcr     p15, 0, r0, c2, c0, 0
    mcr     p15, 0, r0, c2, c0, 1
    mov     r1, #0
    mcr     p15, 0, r1, c2, c0, 2
    mcr     p15, 0, r1, c8, c7, 0
    mcr     p15, 0, r1, c7, c5, 0
    dsb
    isb
    mrc     p15, 0, r1, c1, c0, 0
    ldr     r2, =0x1805
    orr     r1, r1, r2
    mcr     p15, 0, r1, c1, c0, 0
    isb
    ldr     sp, =0xC0452D00
    ldr     pc, =0xC4508000
