/* System calls for the test programs: no libraries. */
typedef unsigned int u32;
typedef unsigned char u8;
typedef unsigned short u16;
static u32 sys_r1;
static int sys(int n, u32 a, u32 b, u32 c, u32 d, u32 e, u32 f, u32 g)
{
    register u32 r0 __asm__("r0") = a, r1 __asm__("r1") = b, r2 __asm__("r2") = c, r3 __asm__("r3") = d;
    register u32 r4 __asm__("r4") = e, r5 __asm__("r5") = f, r6 __asm__("r6") = g, r12 __asm__("r12") = (u32)n;
    __asm__ volatile("svc #0x80\n rsbcs r0, r0, #0" : "+r"(r0), "+r"(r1), "+r"(r12), "+r"(r2), "+r"(r3)
                     : "r"(r4), "r"(r5), "r"(r6) : "cc", "memory", "lr");
    sys_r1 = r1;
    return (int)r0;
}
/* Mach traps answer in r0 and leave the carry flag alone. */
static u32 trap(int n, u32 a, u32 b, u32 c, u32 d, u32 e)
{
    register u32 r0 __asm__("r0") = a, r1 __asm__("r1") = b, r2 __asm__("r2") = c, r3 __asm__("r3") = d;
    register u32 r4 __asm__("r4") = e, r12 __asm__("r12") = (u32)n;
    __asm__ volatile("svc #0x80" : "+r"(r0), "+r"(r1), "+r"(r12), "+r"(r2), "+r"(r3), "+r"(r4) : : "cc", "memory", "lr", "r5", "r6");
    return r0;
}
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
static void sleep_ms(int ms) { int tv[2] = { 0, ms * 1000 }; sys(93, 0, 0, 0, 0, (u32)tv, 0, 0); }
static int same(const u8 *a, const u8 *b, u32 n) { while (n && *a == *b) a++, b++, n--; return !n; }
__attribute__((used)) void *memset(void *to, int c, unsigned long n) { volatile u8 *p = to; while (n--) *p++ = (u8)c; return to; }
__attribute__((used)) void *memcpy(void *to, const void *from, unsigned long n) { volatile u8 *p = to; const u8 *q = from; while (n--) *p++ = *q++; return to; }
