typedef unsigned int u32; typedef unsigned char u8;
#include "font.h"
#define R(a) (*(volatile u32 *)(a))
#define CP(name, a, b, c, d) static inline u32 name(void){u32 v;__asm__ volatile("mrc p15," #a ",%0," #b "," #c "," #d:"=r"(v));return v;}
CP(midr,0,c0,c0,0) CP(sctlr,0,c1,c0,0) CP(ttbr0,0,c2,c0,0) CP(ttbr1,0,c2,c0,1) CP(ttbcr,0,c2,c0,2)
CP(dacr,0,c3,c0,0) CP(dfsr,0,c5,c0,0) CP(ifsr,0,c5,c0,1) CP(dfar,0,c6,c0,0) CP(ctr,0,c0,c0,1) CP(clidr,1,c0,c0,1)
extern int safe_read(u32 addr, u32 *out);
#define FB 0x90000000u
#define DISPC 0x21000000u
#define ADI 0x42000000u
#define SYSCNT 0x47003000u
#define IO_ATTR 0x2412u
#define WDT_SECONDS 60u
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
static void dec(u32 v){
    static const u32 p10[] = {100000,10000,1000,100,10,1};
    for (u32 i = 0; i < 6; i++){ u32 d = 0; while (v >= p10[i] && d < 9){ v -= p10[i]; d++; } putc_((char)('0' + d)); }
}
static void reg(const char *n, u32 v){ puts_(n); putc_(' '); hex(v); }
static void probe(const char *n, u32 a){ u32 v; puts_(n); putc_(' '); if (safe_read(a, &v)) puts_("--FAULT-"); else hex(v); }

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
    map(DISPC); map(FB); map(FB + 0x100000);
    for (u32 i = 0; i < 480 * 800; i++) ((volatile u32 *)FB)[i] = 0x000020;
    __asm__ volatile("dsb");
    R(DISPC + 0x20) &= ~1u;
    R(DISPC + 0x44) = FB; R(DISPC + 0x48) = 0x032001E0; R(DISPC + 0x4C) = 480;
    R(DISPC + 0x50) = 0; R(DISPC + 0x54) = 0xFF; R(DISPC + 0x40) = 0x0035;   /* no R/B swap: stage 3 showed yellow as cyan */
    R(DISPC + 0x80) |= 0x20; __asm__ volatile("dsb");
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

#define GICC 0x10400100u
#define GICD 0x10401000u
#define TMR  0x41000020u                             /* gptimer 1: load, value, ctl, int */
#define TMR_IRQ 39u
static volatile u32 ticks, irqs, fiqs, spurious, others, last_other;
void irq_handler(u32 is_fiq){
    u32 ack = R(GICC + 0x0C), id = ack & 0x3FF;
    if (is_fiq) fiqs++; else irqs++;
    if (id >= 1020){ spurious++; return; }
    if (id == TMR_IRQ){ R(TMR + 0xC) |= 8; __asm__ volatile("dsb"); ticks++; }
    else { others++; last_other = id; R(GICD + 0x180 + (id >> 5) * 4) = 1u << (id & 31); }
    R(GICC + 0x10) = ack; __asm__ volatile("dsb");
}
static void line(const char *n, u32 v){ puts_(n); hex(v); putc_('\n'); }
void cmain(u32 ctx){
    (void)ctx;
    map(ADI); arm_wdt(WDT_SECONDS); screen();
    ink = 0x40FF40; puts_("GT-S7262 STAGE 4: IRQ\n"); ink = 0xFFFFFF;
    ink = 0xFF4040; puts_("RED "); ink = 0x4040FF; puts_("BLUE "); ink = 0xFFFF40; puts_("YELLOW\n"); ink = 0xFFFFFF;
    map(GICC); map(TMR); map(SYSCNT);
    line("GICD CTRL ", R(GICD)); line("GICD TYPE ", R(GICD + 4)); line("GICD GRP1 ", R(GICD + 0x84));
    line("GICD ENA0 ", R(GICD + 0x100)); line("GICD ENA1 ", R(GICD + 0x104));
    line("GICC CTRL ", R(GICC)); line("GICC PMR  ", R(GICC + 4));
    line("TMR CTL   ", R(TMR + 8)); line("TMR INT   ", R(TMR + 0xC));

    for (u32 i = 0; i < 3; i++) R(GICD + 0x180 + i * 4) = 0xFFFFFFFF;   /* everything off */
    R(TMR + 8) = 0;
    for (u32 i = 0; i < 0x100000 && (R(TMR + 0xC) & 0x10); i++) ;
    R(TMR) = 327; R(TMR + 0xC) = 9;                  /* 32768 / 327 = about 100 per second; clear, enable */
    R(GICD + 0x400 + 36) = 0x80808080; R(GICD + 0x800 + 36) = 0x01010101;
    R(GICD) |= 3; R(GICC + 4) = 0xF0; R(GICC) |= 7;
    R(GICD + 0x100 + 4) = 1u << (TMR_IRQ - 32);
    R(TMR + 8) = 0xC0;                               /* periodic, run */
    __asm__ volatile("dsb\n isb\n cpsie if");
    u32 t0 = R(SYSCNT + 0xC), row = cy + 1;
    for (;;){
        u32 s = 0, d = R(SYSCNT + 0xC) - t0;
        while (d >= 1000 && s < 9999){ d -= 1000; s++; }
        cx = 0; cy = row; ink = 0x40FF40;
        puts_("SECONDS   "); dec(s); putc_('\n'); puts_("TICKS     "); dec(ticks); putc_('\n'); ink = 0xFFFFFF;
        puts_("IRQ       "); dec(irqs); putc_('\n'); puts_("FIQ       "); dec(fiqs); putc_('\n');
        puts_("SPURIOUS  "); dec(spurious); putc_('\n'); puts_("OTHER     "); dec(others); putc_('\n');
        line("LAST ID   ", last_other); line("TMR VALUE ", R(TMR + 4)); line("TMR INT   ", R(TMR + 0xC));
        line("PENDING1  ", R(GICD + 0x204));
        for (volatile u32 i = 0; i < 0x80000; i++) ;
    }
}
