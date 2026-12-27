typedef unsigned int u32; typedef unsigned char u8;
#include "font.h"
#define R(a) (*(volatile u32 *)(a))
#define CP(name, a, b, c, d) static inline u32 name(void){u32 v;__asm__ volatile("mrc p15," #a ",%0," #b "," #c "," #d:"=r"(v));return v;}
CP(ttbr0,0,c2,c0,0) CP(dfsr,0,c5,c0,0) CP(ifsr,0,c5,c0,1) CP(dfar,0,c6,c0,0)
#define FB 0x9F000000u
#define DISPC 0x21000000u
#define ADI 0x42000000u
#define SYSCNT 0x47003000u
#define IO_ATTR 0x2412u
#define WDT_SECONDS 60u
#include "kernel.h"
static u32 cx, cy, ink = 0xFFFFFF, screen_up;

static volatile u32 *l1(void){ return (volatile u32 *)((ttbr0() & ~0x3FFFu) + 0x40000000u); }
static void map(u32 pa){
    volatile u32 *e = l1() + (pa >> 20);
    *e = (pa & 0xFFF00000u) | IO_ATTR;
    __asm__ volatile("mcr p15,0,%0,c7,c10,1\n dsb\n mcr p15,0,%1,c8,c7,0\n dsb\n isb"::"r"(e),"r"(0):"memory");
}
static void putc_(char ch){
    if (ch == '\n' || cx >= 30){ cx = 0; cy++; if (ch == '\n') return; }
    if (cy >= 25) return;
    for (u32 y = 0; y < 32; y++){
        u8 bits = font[(u8)ch * 16u + (y >> 1)];
        volatile u32 *p = (volatile u32 *)FB + (cy * 32 + y) * 480 + cx * 16;
        for (u32 x = 0; x < 16; x++) p[x] = (bits & (0x80u >> (x >> 1))) ? ink : 0x000020u;
    }
    cx++;
}
static void puts_(const char *s){ while (*s) putc_(*s++); }
static void hex(u32 v){ for (int i = 28; i >= 0; i -= 4) putc_("0123456789ABCDEF"[(v >> i) & 15]); }
static void reg(const char *n, u32 v){ puts_(n); putc_(' '); hex(v); }

static void adi_wr(u32 off, u32 v){
    R(ADI + off) = v; __asm__ volatile("dsb");
    for (u32 i = 0; i < 0x100000 && !(R(ADI + 0x2C) & 0x400); i++) ;
}
static u32 adi_rd(u32 off){
    u32 v = 0; R(ADI + 0x24) = ADI + off; __asm__ volatile("dsb");
    for (u32 i = 0; i < 0x100000 && ((v = R(ADI + 0x28)) & 0x80000000u); i++) ;
    return v & 0xFFFF;
}
static void arm_wdt(u32 seconds){                   /* 32768 Hz, so the high half counts 2 s units */
    adi_wr(0x600, adi_rd(0x600) | 0x504);
    adi_wr(0x688, 0x40);                            /* next boot: normal */
    adi_wr(0x60, 0xE551); adi_wr(0x48, 0);
    adi_wr(0x44, seconds >> 1); adi_wr(0x40, 0);
    for (volatile u32 i = 0; i < 0x100000; i++) ;
    adi_wr(0x48, 0xA); adi_wr(0x60, 0x1AAE);
}
static void screen(void){
#ifndef SIM
    map(DISPC);
#endif
    map(FB); map(FB + 0x100000);
    for (u32 i = 0; i < 480 * 800; i++) ((volatile u32 *)FB)[i] = 0x000020;
    __asm__ volatile("dsb");
#ifndef SIM
    R(DISPC + 0x20) &= ~1u;
    R(DISPC + 0x44) = FB; R(DISPC + 0x48) = 0x032001E0; R(DISPC + 0x4C) = 480;
    R(DISPC + 0x50) = 0; R(DISPC + 0x54) = 0xFF; R(DISPC + 0x40) = 0x0035;   /* no R/B swap: stage 3 showed yellow as cyan */
    R(DISPC + 0x80) |= 0x20; __asm__ volatile("dsb");
#endif
    screen_up = 1;
}
void fatal(u32 kind, u32 lr){
    static u32 again; if (again++) for (;;) ;
    if (!screen_up) screen();
    static const char *const n[] = {"RESET","UNDEF","SVC","PREFETCH ABORT","DATA ABORT","?","IRQ/FIQ"};
    ink = 0xFF4040; puts_("\n** "); puts_(n[kind]); puts_(" **\n");
    reg("LR  ", lr); putc_('\n'); reg("DFSR", dfsr()); putc_('\n'); reg("DFAR", dfar()); putc_('\n'); reg("IFSR", ifsr());
    for (;;) ;
}


#define PHYS   0x86000000u      /* kernel's physical base: 1 MB aligned, clear of this loader and its image */
#define VIRT   0x80000000u
#define MEMSZ  0x19000000u      /* up to the framebuffer at 0x9F000000 */
#define P2L(pa) ((pa) + 0x40000000u)    /* physical to the address it has right now */
#define V2P(va) ((va) - VIRT + PHYS)
#define P2V(pa) ((pa) - PHYS + VIRT)
#define PL310  0x10800000u
#define GICD   0x10401000u
#define RAM_ATTR 0x40Eu         /* what the kernel's own start code uses */
extern const u8 blob[];
extern const u32 rootfs[];      /* see build.py for the layout */
extern void flush_l1(void);
extern void enter_kernel(u32 args, u32 entry, u32 l1pa, u32 vbar) __attribute__((noreturn));

static void copy(u32 to, const u8 *from, u32 n){
    volatile u32 *d = (volatile u32 *)to; const u32 *s = (const u32 *)from;
    for (u32 i = 0; i < (n + 3) / 4; i++) d[i] = s[i];
}
static void zero(u32 to, u32 n){ volatile u32 *d = (volatile u32 *)to; for (u32 i = 0; i < (n + 3) / 4; i++) d[i] = 0; }
static u32 sum(const u32 *p, u32 n){ u32 a = 0; for (u32 i = 0; i < n / 4; i++) a = ((a << 1) | (a >> 31)) ^ p[i]; return a; }

#ifndef SIM
/*
 * The hypervisor and the modem's system stay as they are in the memory below ours. What is about to be lost is
 * written down for our kernel's sc6820i_modem.c: the state at our entry, and the interrupts as they were shared out.
 */
#define NOTE   0x85F00000u
extern const u32 entry_words[];
static void note(void){
    volatile u32 *n = (volatile u32 *)P2L(NOTE); u32 i;
    zero(P2L(NOTE), 0x1000);
    for (i = 0; i < 18; i++) n[1 + i] = entry_words[i];
    n[20] = R(GICD); n[21] = R(GICD + 4); n[22] = R(0x10400100); n[23] = R(0x10400104); n[24] = R(0x10400108);
    for (i = 0; i < 4; i++){ n[28 + i] = R(GICD + 0x100 + i * 4); n[32 + i] = R(GICD + 0x200 + i * 4); n[36 + i] = R(GICD + 0x300 + i * 4); }
    for (i = 0; i < 32; i++) n[40 + i] = R(GICD + 0x400 + i * 4);
    for (i = 0; i < 32; i++) n[72 + i] = R(GICD + 0x800 + i * 4);
    n[0] = 0x31584C56;
}
#endif

#ifdef SIM                      /* QEMU: only memory exists, no SC6820i devices */
#define map(pa) ((void)(pa))
#define arm_wdt(s) ((void)0)
static void wait_ms(u32 n){ (void)n; }
#else
static void wait_ms(u32 n){ map(SYSCNT); u32 t = R(SYSCNT + 0xC); while (R(SYSCNT + 0xC) - t < n) ; }
#endif

/* Flattened device tree: node = {properties, children}, property = name[32], length, value */
static u32 dt;
static void w32(u32 v){ *(volatile u32 *)dt = v; dt += 4; }
static void node(u32 props, u32 kids){ w32(props); w32(kids); }
static void prop(const char *name, const char *val){
    u32 n = 0; while (val[n]) n++;
    n++;
    zero(dt, 32); for (u32 i = 0; name[i]; i++) ((volatile u8 *)dt)[i] = (u8)name[i];
    dt += 32; w32(n);
    zero(dt, (n + 3) & ~3u); for (u32 i = 0; i < n; i++) ((volatile u8 *)dt)[i] = (u8)val[i];
    dt += (n + 3) & ~3u;
}
static void propn(const char *name, const u8 *val, u32 n){     /* n is a multiple of 4 */
    zero(dt, 32); for (u32 i = 0; name[i]; i++) ((volatile u8 *)dt)[i] = (u8)name[i];
    dt += 32; w32(n);
    for (u32 i = 0; i < n; i++) ((volatile u8 *)dt)[i] = val[i];
    dt += n;
}
static void prop2(const char *name, u32 a, u32 b){
    zero(dt, 32); for (u32 i = 0; name[i]; i++) ((volatile u8 *)dt)[i] = (u8)name[i];
    dt += 32; w32(8); w32(a); w32(b);
}
static void l2_off(void){
    map(PL310);
    reg("L2 CTRL ", R(PL310 + 0x100)); putc_('\n');
    if (!(R(PL310 + 0x100) & 1)) return;
    u32 ways = (R(PL310 + 0x104) & 0x10000) ? 0xFFFF : 0xFF;
    R(PL310 + 0x7FC) = ways;                        /* clean and invalidate everything */
    while (R(PL310 + 0x7FC) & ways) ;
    R(PL310 + 0x730) = 0; __asm__ volatile("dsb");
    R(PL310 + 0x100) = 0; __asm__ volatile("dsb");
    reg("L2 AFTER", R(PL310 + 0x100)); putc_('\n');
}
void cmain(void){
    map(ADI); arm_wdt(WDT_SECONDS); screen();
    ink = 0x40FF40; puts_("XNU LOADER GT-S7262\n"); ink = 0xFFFFFF;

    for (u32 i = 0; i < NSEG; i++){
        u32 to = P2L(V2P(seg[i].va));
        copy(to, blob + seg[i].off, seg[i].fsize);
        zero(to + ((seg[i].fsize + 3) & ~3u), seg[i].vsize - ((seg[i].fsize + 3) & ~3u));
        if (sum((const u32 *)to, seg[i].fsize & ~3u) != sum((const u32 *)(blob + seg[i].off), seg[i].fsize & ~3u)){
            ink = 0xFF4040; puts_("COPY MISMATCH\n"); for (;;) ;
        }
        puts_("SEG "); hex(seg[i].va); putc_(' '); hex(seg[i].vsize); putc_('\n');
    }
    *(volatile u32 *)P2L(V2P(SECTION_OFFSET)) = 0;  /* physBase maps to virtBase exactly */

    u32 args = P2L(V2P(KERNEL_END)), tree = args + 0x1000; dt = tree;
    zero(args, 0x4000);
    node(4, 3);
    prop("name", "device-tree"); prop("compatible", "GT-S7262"); prop("model", "GT-S7262"); prop("device_type", "bootrom");
    u32 rd = (V2P(KERNEL_END) + 0x4000 + 4095) & ~4095u, rdlen = rootfs[0] << 12;
    static const u8 one[4] = {1, 0, 0, 0};
    node(3, 1); prop("name", "chosen"); prop("firmware-version", "sc6820i-loader"); propn("display-scale", one, 4);
    node(2, 0); prop("name", "memory-map"); prop2("RAMDisk", rd, rdlen);
    node(1, 1); prop("name", "cpus");
    node(3, 0); prop("name", "cpu0"); prop("device_type", "cpu"); prop("state", "running");
    /* iOS tells the models apart by this number; without it it picks the fonts of another iPhone. This one: iPhone2,1 */
    static const u8 id[20] = {0x87,0x84,0xae,0x8d,0x70,0x66,0xb0,0xf0,0x13,0x6b,0xe9,0x1d,0xcf,0xe6,0x32,0xa4,0x36,0xff,0xd6,0xfb};
    node(2, 0); prop("name", "product"); propn("product-id", id, 20);
    u32 dtlen = dt - tree, top = (rd + rdlen + 0x3FFF) & ~0x3FFFu;
    zero(P2L(rd), rdlen);
    const u8 *pages = (const u8 *)(rootfs + 2 + rootfs[1]);
    for (u32 i = 0; i < rootfs[1]; i++) copy(P2L(rd) + (rootfs[2 + i] << 12), pages + (i << 12), 4096);
    reg("RAMDISK ", rd); putc_(' '); hex(rdlen); putc_('\n');

    volatile u32 *a = (volatile u32 *)args;
    a[0] = 1u | (2u << 16); a[1] = VIRT; a[2] = PHYS; a[3] = MEMSZ; a[4] = top;
    a[5] = FB; a[6] = 1; a[7] = 480 * 4; a[8] = 480; a[9] = 800; a[10] = 32;
    a[11] = 0; a[12] = P2V(tree - 0x40000000u); a[13] = dtlen;
#ifdef SIM
    static const char cmd[] = "-v debug=0x8 rd=ios0 launchctl_enforce_codesign=0 qemu=1";
#else
    static const char cmd[] = "-v debug=0x8 rd=ios0 launchctl_enforce_codesign=0";
#endif
    for (u32 i = 0; i < sizeof cmd; i++) ((volatile u8 *)&a[14])[i] = (u8)cmd[i];

    u32 t = P2L(top); zero(t, 0x4000); volatile u32 *e = (volatile u32 *)t;
    for (u32 i = 0; i < (MEMSZ >> 20); i++) e[(VIRT >> 20) + i] = (PHYS + (i << 20)) | RAM_ATTR;
    e[FB >> 20] = FB | IO_ATTR; e[(FB >> 20) + 1] = (FB + 0x100000) | IO_ATTR;
    for (u32 i = 0; i < 16; i++) e[0xC45 + i] = (0x84500000u + (i << 20)) | RAM_ATTR;   /* this code */

#ifdef SIM
    /* A phone's RAM is full of leftovers when the kernel starts: so is this one. */
    for (u32 p = P2L(top) + 0x4000, end = P2L(PHYS + MEMSZ), x = 0x9E3779B9; p < end; p += 4){
        x ^= x << 13; x ^= x >> 17; x ^= x << 5; *(volatile u32 *)p = x;
    }
    puts_("RAM FILLED\n");
#endif
#ifndef SIM
    map(0x10400000); map(0x41000000); note();
    for (u32 i = 0; i < 3; i++) R(GICD + 0x180 + i * 4) = 0xFFFFFFFF;
    R(0x4100002C) = 8; R(0x41000028) = 0;
#endif
    reg("ARGS    ", args); putc_('\n'); reg("TOP     ", top); putc_('\n'); reg("ENTRY   ", ENTRY); putc_('\n');
    flush_l1();
#ifndef SIM
    l2_off();
#endif
    ink = 0x40FF40; puts_("STARTING XNU\n");
    wait_ms(4000);                                  /* leave time to read this */
    for (u32 i = 0; i < 480 * 800; i++) ((volatile u32 *)FB)[i] = 0;
    enter_kernel(P2V(args - 0x40000000u), ENTRY, top, VECTORS);
}
