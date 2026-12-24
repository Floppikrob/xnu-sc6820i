/*
 * First user program for XNU on the GT-S7262. It is installed as /sbin/launchd,
 * uses no libraries, and checks the basics: system calls, console output,
 * reading a file, sysctl, and sleeping.
 */
typedef unsigned int u32;

static int sys(int n, u32 a, u32 b, u32 c, u32 d, u32 e, u32 f)
{
    register u32 r0 __asm__("r0") = a, r1 __asm__("r1") = b, r2 __asm__("r2") = c, r3 __asm__("r3") = d;
    register u32 r4 __asm__("r4") = e, r5 __asm__("r5") = f, r12 __asm__("r12") = (u32)n;
    /* carry set means r0 holds an errno: return it negated */
    __asm__ volatile("svc #0x80\n rsbcs r0, r0, #0" : "+r"(r0), "+r"(r1), "+r"(r12)
                     : "r"(r2), "r"(r3), "r"(r4), "r"(r5) : "cc", "memory");
    return (int)r0;
}
#define SYS_read    3
#define SYS_write   4
#define SYS_open    5
#define SYS_close   6
#define SYS_getpid  20
#define SYS_select  93
#define SYS_sysctl  202

static int console;
static void puts_(const char *s)
{
    u32 n = 0;
    while (s[n])
        n++;
    sys(SYS_write, (u32)console, (u32)s, n, 0, 0, 0);
}
static void num(int v)
{
    char b[12];
    int i = 11;
    u32 x = v < 0 ? -(u32)v : (u32)v;

    b[i] = 0;
    do {
        b[--i] = (char)('0' + x % 10);
        x /= 10;
    } while (x);
    if (v < 0)
        b[--i] = '-';
    puts_(b + i);
}
static void show_sysctl(const char *label, int top, int item)
{
    static char buf[256];
    int mib[2] = { top, item };
    u32 len = sizeof buf - 1;
    int r = sys(SYS_sysctl, (u32)mib, 2, (u32)buf, (u32)&len, 0, 0);

    puts_(label);
    if (r < 0) {
        puts_("error ");
        num(-r);
    } else {
        buf[len] = 0;
        puts_(buf);
    }
    puts_("\n");
}

__attribute__((used)) void start_c(void)
{
    static char buf[512];
    int fd, n, t;

    console = sys(SYS_open, (u32)"/dev/console", 2, 0, 0, 0, 0);
    if (console < 0)        /* no way to print: stop where the kernel reports it */
        *(volatile int *)4 = console;

    puts_("\n*** FIRST PROGRAM IS RUNNING ON GT-S7262 ***\n");
    puts_("pid: "); num(sys(SYS_getpid, 0, 0, 0, 0, 0, 0)); puts_("\n");
    show_sysctl("system: ", 1, 1);
    show_sysctl("release: ", 1, 2);
    show_sysctl("machine: ", 6, 1);

    fd = sys(SYS_open, (u32)"/etc/motd", 0, 0, 0, 0, 0);
    if (fd < 0) {
        puts_("/etc/motd: error "); num(-fd); puts_("\n");
    } else {
        n = sys(SYS_read, (u32)fd, (u32)buf, sizeof buf - 1, 0, 0, 0);
        if (n >= 0) {
            buf[n] = 0;
            puts_("/etc/motd: "); puts_(buf);
        } else {
            puts_("read error "); num(-n); puts_("\n");
        }
        sys(SYS_close, (u32)fd, 0, 0, 0, 0, 0);
    }

    for (t = 5;; t += 5) {
        int tv[2] = { 5, 0 };
        n = sys(SYS_select, 0, 0, 0, 0, (u32)tv, 0);
        if (n < 0) {
            puts_("select error "); num(-n); puts_("\n");
            for (;;) ;
        }
        puts_("running for "); num(t); puts_(" s\n");
    }
}

__asm__(".text\n.arm\n.align 2\n.globl _start\n_start:\n bic sp, sp, #7\n mov r7, #0\n bl _start_c\n b .\n");
