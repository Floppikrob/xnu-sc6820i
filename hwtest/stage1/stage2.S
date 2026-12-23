@ Test 2: proves execution independently of the screen by arming the watchdog.
@ Reboot after ~10 s = method A worked, ~24 s = method B worked, never = code not running.
_start:
    mov     r12, sp                     @ same first word as the original kernel
    b       main
    nop
    nop
    nop
    nop
    nop
    nop
vectors:                                @ 0xC4508020, 32-byte aligned
    b       fault
    b       fault
    b       fault
    b       fault
    b       fault
    b       fault
    b       fault
    b       fault
fault:                                  @ any exception: continue at the address in r11
    mov     lr, r11
    movs    pc, lr
main:
    cpsid   if
    movw    r0, #0x8020
    movt    r0, #0xC450
    mcr     p15, 0, r0, c12, c0, 0      @ VBAR = our vectors
    mrc     p15, 0, r0, c1, c0, 0
    bic     r0, r0, #0x2000             @ low vectors, so VBAR is used
    mcr     p15, 0, r0, c1, c0, 0
    isb
    @ method A: watchdog through the mapping the nanokernel describes
    adr     r11, method_b
    movw    r7, #0x0000
    movt    r7, #0xF240
    mov     r8, #0x5                    @ 0x50000 / 32768 Hz = 10 s
    bl      arm_wdt
    b       display
method_b:                               @ watchdog through our own mapping
    adr     r11, display
    movw    r4, #0x0000
    movt    r4, #0x4200
    bl      map
    mov     r7, r4
    mov     r8, #0xC                    @ 24 s
    bl      arm_wdt
display:
    adr     r11, spin
    movw    r4, #0x0000
    movt    r4, #0x2100
    bl      map
    ldr     r0, [r4, #0x20]
    bic     r0, r0, #1
    str     r0, [r4, #0x20]
    ldr     r0, [r4, #0x40]
    bic     r0, r0, #1
    str     r0, [r4, #0x40]
    mov     r5, #0x00FF0000
loop:
    str     r5, [r4, #0x3C]
    ldr     r0, [r4, #0x80]
    orr     r0, r0, #0x20
    str     r0, [r4, #0x80]
    dsb
    mov     r6, #0x10000000
wait:
    subs    r6, r6, #1
    bne     wait
    lsrs    r5, r5, #8
    moveq   r5, #0x00FF0000
    b       loop
spin:
    b       spin

map:                                    @ map the 1 MB at r4 one to one
    mrc     p15, 0, r0, c2, c0, 0
    lsr     r0, r0, #14
    lsl     r0, r0, #14
    add     r0, r0, #0x40000000
    movw    r1, #0x2412                 @ same attributes the nanokernel uses for I/O
    orr     r1, r1, r4
    add     r2, r0, r4, lsr #18
    str     r1, [r2]
    mcr     p15, 0, r2, c7, c10, 1
    dsb
    mov     r3, #0
    mcr     p15, 0, r3, c8, c7, 0
    dsb
    isb
    bx      lr

arm_wdt:                                @ r7 = ADI base, r8 = load value, high half
    mov     r10, lr
    movw    r0, #0x0600                 @ ANA_AGEN, read through the ADI command port
    movt    r0, #0x4200
    str     r0, [r7, #0x24]
    dsb
    mov     r6, #0x100000
rdwait:
    ldr     r9, [r7, #0x28]
    tst     r9, #0x80000000
    beq     rddone
    subs    r6, r6, #1
    bne     rdwait
rddone:
    uxth    r9, r9
    movw    r0, #0x0504                 @ watchdog, RTC arch and RTC watchdog clocks
    orr     r1, r9, r0
    mov     r0, #0x600
    bl      adi
    mov     r0, #0x688                  @ ANA_RST_STATUS = normal boot next time
    mov     r1, #0x40
    bl      adi
    mov     r0, #0x60                   @ WDG_LOCK
    movw    r1, #0xE551
    bl      adi
    mov     r0, #0x48                   @ WDG_CTRL = stopped
    mov     r1, #0
    bl      adi
    mov     r0, #0x44                   @ WDG_LOAD_HIGH
    mov     r1, r8
    bl      adi
    mov     r0, #0x40                   @ WDG_LOAD_LOW
    mov     r1, #0
    bl      adi
    mov     r6, #0x400000               @ let the load settle
settle:
    subs    r6, r6, #1
    bne     settle
    mov     r0, #0x48                   @ count enable + reset enable
    mov     r1, #0xA
    bl      adi
    mov     r0, #0x60
    movw    r1, #0x1AAE
    bl      adi
    bx      r10

adi:                                    @ write r1 to ADI register offset r0, wait for FIFO
    str     r1, [r7, r0]
    dsb
    mov     r6, #0x100000
fifo:
    ldr     r2, [r7, #0x2C]
    tst     r2, #0x400
    bxne    lr
    subs    r6, r6, #1
    bne     fifo
    bx      lr
