@ XNU loader for GT-S7262: runs from RECOVERY, copies mach_kernel into place and enters it.
    .syntax unified
    .arm
    .section .head, "ax"
    .globl _start, enter_kernel, flush_l1
_start:
    mov     r12, sp                 @ same first word as the kernel
    b       entry
    .balign 32
vec_table:
    b       v0
    b       v1
    b       v2
    b       v3
    b       v4
    b       v0
    b       v6
    b       v6
v0: mov     r3, #0
    b       fatal_vec
v1: mov     r3, #1
    b       fatal_vec
v2: mov     r3, #2
    b       fatal_vec
v3: mov     r3, #3
    b       fatal_vec
v4: mov     r3, #4
    b       fatal_vec
v6: mov     r3, #6
fatal_vec:
    mov     r1, lr
    mov     r0, r3
    cpsid   if, #0x13
    ldr     sp, =stack_top
    b       fatal
entry:
    cpsid   if
    ldr     r12, =entry_words       @ how the hypervisor handed over: first its context (sp), then the processor's state
    str     sp, [r12]
    str     lr, [r12, #4]
    mrs     r0, cpsr
    str     r0, [r12, #8]
    mrs     r0, spsr
    str     r0, [r12, #12]
    .macro  KEEP at, op1, crn, crm, op2
    mrc     p15, \op1, r0, \crn, \crm, \op2
    str     r0, [r12, #\at]
    .endm
    KEEP    16, 0, c1, c0, 0        @ SCTLR
    KEEP    20, 0, c1, c0, 1        @ ACTLR
    KEEP    24, 0, c1, c0, 2        @ CPACR
    KEEP    28, 0, c2, c0, 0        @ TTBR0
    KEEP    32, 0, c2, c0, 1        @ TTBR1
    KEEP    36, 0, c2, c0, 2        @ TTBCR
    KEEP    40, 0, c3, c0, 0        @ DACR
    KEEP    44, 0, c13, c0, 1       @ CONTEXTIDR
    KEEP    48, 0, c12, c0, 0       @ VBAR
    KEEP    52, 0, c10, c2, 0       @ PRRR
    KEEP    56, 0, c10, c2, 1       @ NMRR
    KEEP    60, 0, c13, c0, 2       @ thread registers
    KEEP    64, 0, c13, c0, 3
    KEEP    68, 0, c13, c0, 4
    ldr     r0, =vec_table
    mcr     p15, 0, r0, c12, c0, 0
    mrc     p15, 0, r0, c1, c0, 0
    bic     r0, r0, #0x2000
    mcr     p15, 0, r0, c1, c0, 0
    isb
    ldr     sp, =stack_top
    bl      cmain
1:  b       1b

@ Clean and invalidate the whole L1 data cache by set and way. Uses r0-r7, no memory.
    .macro  L1_FLUSH
    dmb
    mov     r0, #0
    mcr     p15, 2, r0, c0, c0, 0   @ CSSELR: L1 data
    isb
    mrc     p15, 1, r1, c0, c0, 0   @ CCSIDR
    and     r2, r1, #7
    add     r2, r2, #4              @ log2(line size)
    ubfx    r3, r1, #3, #10         @ ways - 1
    ubfx    r4, r1, #13, #15        @ sets - 1
    clz     r5, r3                  @ way shift
11: mov     r6, r4
12: lsl     r7, r3, r5
    orr     r7, r7, r6, lsl r2
    mcr     p15, 0, r7, c7, c14, 2
    subs    r6, r6, #1
    bpl     12b
    subs    r3, r3, #1
    bpl     11b
    dsb
    isb
    .endm

flush_l1:
    push    {r4-r7, lr}
    L1_FLUSH
    pop     {r4-r7, pc}

@ enter_kernel(boot_args VA, entry VA, L1 table PA, vector VA)
@ Leaves the MMU on, data cache off. This code is mapped at the same address in both tables.
enter_kernel:
    mov     r8, r0
    mov     r9, r1
    mov     r10, r2
    mov     r11, r3
    mrc     p15, 0, r0, c1, c0, 0
    bic     r0, r0, #4              @ data cache off, then push out what it held
    mcr     p15, 0, r0, c1, c0, 0
    dsb
    isb
    L1_FLUSH
    orr     r0, r10, #0x18          @ same walk attributes as the kernel uses
    mcr     p15, 0, r0, c2, c0, 0
    mcr     p15, 0, r0, c2, c0, 1
    mov     r0, #0
    mcr     p15, 0, r0, c2, c0, 2
    isb
    mov     r0, #0
    mcr     p15, 0, r0, c8, c7, 0
    mcr     p15, 0, r0, c7, c5, 0
    mcr     p15, 0, r0, c7, c5, 6
    dsb
    isb
    mov     r0, #1                  @ domain 0 client
    mcr     p15, 0, r0, c3, c0, 0
    mcr     p15, 0, r11, c12, c0, 0 @ kernel exception vectors
    isb
    mov     r0, r8
    bx      r9
    .ltorg

    .section .rodata.blob, "a"
    @ KERNEL_ID only makes the compiler cache notice a new kernel.bin
    .word   KERNEL_ID
    .balign 4096
    .globl  blob
blob:
    .incbin "kernel.bin"
    .balign 4096
    .globl  rootfs
rootfs:
    .incbin "rootfs.bin"
    .balign 4
    .bss
    .globl  entry_words
    .balign 8
entry_words:
    .space  0x80
    .space  0x4000
stack_top:
