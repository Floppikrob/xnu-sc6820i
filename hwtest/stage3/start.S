    .syntax unified
    .arm
    .section .head, "ax"
    .globl _start, safe_read
_start:
    mov     r12, sp                 @ os_ctx from the nanokernel; same first word as the kernel
    b       entry
    .balign 32
vectors:
    mov     r3, #0
    b       fatal_vec
    .balign 32
vec_table:                          @ 0xC4508040
    b       v_reset
    b       v_undef
    b       v_svc
    b       v_pabt
    b       v_dabt
    b       v_reset
    b       v_irq
    b       v_irq
v_reset: mov r3, #0
    b       fatal_vec
v_undef: mov r3, #1
    b       fatal_vec
v_svc:  mov r3, #2
    b       fatal_vec
v_pabt: mov r3, #3
    b       fatal_vec
v_irq:  mov r3, #6
    b       fatal_vec
v_dabt:
    sub     r3, lr, #8
    ldr     r12, =probe_insn
    cmp     r3, r12
    ldreq   lr, =probe_fail
    movseq  pc, lr                  @ expected fault inside safe_read
    mov     r3, #4
fatal_vec:
    mov     r1, lr
    mov     r0, r3
    cpsid   if, #0x13
    ldr     sp, =stack_top
    b       fatal
entry:
    cpsid   if
    ldr     r0, =vec_table
    mcr     p15, 0, r0, c12, c0, 0
    mrc     p15, 0, r0, c1, c0, 0
    bic     r0, r0, #0x2000
    mcr     p15, 0, r0, c1, c0, 0
    isb
    ldr     sp, =stack_top
    mov     r0, r12
    bl      cmain
1:  b       1b
@ int safe_read(u32 addr, u32 *out): 0 = ok, 1 = fault
safe_read:
probe_insn:
    ldr     r2, [r0]
    dsb
    str     r2, [r1]
    mov     r0, #0
    bx      lr
probe_fail:
    mov     r0, #1
    bx      lr
    .ltorg
    .bss
    .balign 8
    .space  0x4000
stack_top:
