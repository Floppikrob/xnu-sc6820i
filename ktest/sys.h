/* System calls for the test programs: no libraries. */
typedef unsigned int u32;
typedef unsigned char u8;
typedef unsigned short u16;
static u32 sys_r1, lost_call, lost_reg, lost_value;
/* Every call goes through here: r7-r11 hold known values during it and must come back unchanged. */
struct call { u32 n, a[7], r0, r1, flags, kept[5]; };
void svc_(struct call *c);
__asm__(".text\n.arm\n.align 2\n_svc_:\n push {r4-r11, lr}\n push {r0, r1}\n"
        " mov r7, #0x77\n mov r8, #0x88\n mov r9, #0x99\n mov r10, #0xaa\n mov r11, #0xbb\n"
        " ldr r12, [r0]\n ldr r1, [r0, #8]\n ldr r2, [r0, #12]\n ldr r3, [r0, #16]\n ldr r4, [r0, #20]\n ldr r5, [r0, #24]\n ldr r6, [r0, #28]\n ldr r0, [r0, #4]\n"
        " svc #0x80\n mrs r12, cpsr\n ldr lr, [sp]\n str r0, [lr, #32]\n str r1, [lr, #36]\n str r12, [lr, #40]\n"
        " add lr, lr, #44\n stmia lr, {r7-r11}\n pop {r0, r1}\n pop {r4-r11, pc}\n");
static int call_(int n, u32 a, u32 b, u32 c, u32 d, u32 e, u32 f, u32 g, int mach)
{
    static const u8 want[5] = { 0x77, 0x88, 0x99, 0xaa, 0xbb };
    struct call k; int i;
    k.n = (u32)n; k.a[0] = a; k.a[1] = b; k.a[2] = c; k.a[3] = d; k.a[4] = e; k.a[5] = f; k.a[6] = g;
    __asm__ volatile("" : : "r"(&k) : "memory"); svc_(&k); __asm__ volatile("" : : "r"(&k) : "memory");
    for (i = 0; i < 5; i++) if (k.kept[i] != want[i] && !lost_reg) lost_call = (u32)n, lost_reg = 7u + (u32)i, lost_value = k.kept[i];
    if (mach) return (int)k.r0;           /* Mach traps answer in r0 and leave the carry flag alone */
    sys_r1 = k.r1;
    return k.flags >> 29 & 1 ? -(int)k.r0 : (int)k.r0;
}
static int sys(int n, u32 a, u32 b, u32 c, u32 d, u32 e, u32 f, u32 g) { return call_(n, a, b, c, d, e, f, g, 0); }
static u32 trap(int n, u32 a, u32 b, u32 c, u32 d, u32 e) { return (u32)call_(n, a, b, c, d, e, 0, 0, 1); }
#define S0(n) sys(n, 0, 0, 0, 0, 0, 0, 0)
#define S1(n, a) sys(n, (u32)(a), 0, 0, 0, 0, 0, 0)
#define S2(n, a, b) sys(n, (u32)(a), (u32)(b), 0, 0, 0, 0, 0)
#define S3(n, a, b, c) sys(n, (u32)(a), (u32)(b), (u32)(c), 0, 0, 0, 0)
#define S4(n, a, b, c, d) sys(n, (u32)(a), (u32)(b), (u32)(c), (u32)(d), 0, 0, 0)
static void puts_(const char *s) { u32 n = 0; while (s[n]) n++; S3(4, 1, s, n); }
static void hex(u32 v)
{
    char b[9]; int i;
    for (i = 7; i >= 0; i--, v >>= 4) b[i] = "0123456789abcdef"[v & 15];
    b[8] = 0; puts_(b);
}
/* fork: 0 in the child */
static int fork_(void) { int r = S0(2); return r >= 0 && sys_r1 ? 0 : r; }
static int wait_(int pid, int *status) { return S4(7, pid, status, 0, 0); }
static void exit_(int c) { S1(1, c); for (;;) ; }
static void *mmap_(u32 at, u32 n, int prot, int flags, int fd, u32 off) { return (void *)sys(197, at, n, (u32)prot, (u32)flags, (u32)fd, off, 0); }
static void sleep_ms(int ms) { int tv[2] = { ms / 1000, ms % 1000 * 1000 }; sys(93, 0, 0, 0, 0, (u32)tv, 0, 0); }
static int same(const u8 *a, const u8 *b, u32 n) { while (n && *a == *b) a++, b++, n--; return !n; }
__attribute__((used)) void *memset(void *to, int c, unsigned long n) { volatile u8 *p = to; while (n--) *p++ = (u8)c; return to; }
__attribute__((used)) void *memcpy(void *to, const void *from, unsigned long n) { volatile u8 *p = to; const u8 *q = from; while (n--) *p++ = *q++; return to; }
