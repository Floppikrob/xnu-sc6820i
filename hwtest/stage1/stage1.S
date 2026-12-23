@ GT-S7262 stage 1: replaces the Linux Image, runs under the VLX nanokernel.
@ Entry (see arch/arm/kernel/head.S): VA 0xC4508000, MMU on, sp = os_ctx.
@ RAM is mapped at VA = PA + 0x40000000. Never returns; pull the battery to exit.
@ Expected result: the screen cycles red -> green -> blue.
    .arm
    .text
    .globl _start
_start:
    cpsid   if

    @ Map the display controller (PA 0x21000000) 1:1 with a 1 MB section.
    mrc     p15, 0, r0, c2, c0, 0       @ TTBR0
    lsr     r0, r0, #14
    lsl     r0, r0, #14
    add     r0, r0, #0x40000000         @ PA -> VA
    movw    r4, #0x0000
    movt    r4, #0x2100                 @ DISPC base
    movw    r1, #0x0C16                 @ section, device, XN, AP=RW, domain 0
    orr     r1, r1, r4
    add     r2, r0, #0x840              @ entry index 0x210 * 4
    str     r1, [r2]
    mcr     p15, 0, r2, c7, c10, 1      @ clean the table line to memory
    dsb
    mrc     p15, 0, r3, c3, c0, 0
    orr     r3, r3, #3                  @ domain 0 = manager
    mcr     p15, 0, r3, c3, c0, 0
    mov     r3, #0
    mcr     p15, 0, r3, c8, c7, 0       @ flush TLB
    dsb
    isb

    @ Turn both layers off so only the background colour is visible.
    ldr     r0, [r4, #0x20]             @ DISPC_IMG_CTRL
    bic     r0, r0, #1
    str     r0, [r4, #0x20]
    ldr     r0, [r4, #0x40]             @ DISPC_OSD_CTRL
    bic     r0, r0, #1
    str     r0, [r4, #0x40]

    mov     r5, #0x00FF0000
loop:
    str     r5, [r4, #0x3C]             @ DISPC_BG_COLOR
    ldr     r0, [r4, #0x80]             @ DISPC_DPI_CTRL
    orr     r0, r0, #0x20               @ latch registers
    str     r0, [r4, #0x80]
    dsb
    mov     r6, #0x10000000
wait:
    subs    r6, r6, #1
    bne     wait
    lsrs    r5, r5, #8
    moveq   r5, #0x00FF0000
    b       loop
