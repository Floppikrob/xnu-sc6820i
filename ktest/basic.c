/* Checks what iOS programs need from the kernel. Prints one line for each check. */
#include "sys.h"
static int bad;
static void check(const char *what, int ok) { puts_(ok ? "  ok     " : "  FAILED "); puts_(what); puts_("\n"); if (!ok) bad++; }
static void check_r(const char *what, int r, int ok) { check(what, ok); if (!ok) { puts_("         result "); hex((u32)r); puts_("\n"); } }

/* ---- signals ---- */
static volatile int got_sig, got_style, info_sig, uctx_ok;
struct uctx { int onstack; u32 mask; u32 sp, size, flags; u32 link, mcsize, mctx; };
void handler_c(void (*fn)(int), int style, int sig, int *info, struct uctx *u);
/* What libSystem's _sigtramp gets: r0-r3 and one word on the stack. One entry in ARM code, one in Thumb. */
__asm__(".text\n.arm\n.align 2\n.globl _tramp_arm\n_tramp_arm:\n ldr r12, [sp]\n sub sp, sp, #8\n str r12, [sp]\n bl _handler_c\n b .\n"
        ".thumb\n.thumb_func _tramp_thumb\n.globl _tramp_thumb\n.align 2\n_tramp_thumb:\n ldr r4, [sp]\n sub sp, #8\n str r4, [sp]\n blx _handler_c\n b .\n.arm\n");
extern void tramp_arm(void), tramp_thumb(void);
static u32 skip;
__attribute__((used)) void handler_c(void (*fn)(int), int style, int sig, int *info, struct uctx *u)
{
    u32 *m = (u32 *)u->mctx;            /* exception state (3 words), then r0-r12, sp, lr, pc, cpsr */
    __asm__ volatile("vmov.i8 q4, #0x55\n vmov.i8 q5, #0x55" : : : "d8", "d9", "d10", "d11");
    got_sig = sig; got_style = style; info_sig = info[0];
    uctx_ok = u->mcsize == (3 + 17 + 65) * 4;
    m[3 + 15] += skip;                  /* step over the bad instruction */
    (void)fn;
    S2(184, u, style);
    check("sigreturn must not come back", 0);
    exit_(9);
}
static void catch_(int sig, void (*tramp)(void), int flags)
{
    u32 sa[4] = { (u32)handler_c, (u32)tramp, 0, (u32)flags };
    int r = S3(46, sig, sa, 0);
    if (r) check_r("sigaction", r, 0);
}
static void signals(void)
{
    u32 keep = 0x12345678; int tv[2] = { 5, 0 }, pid, r;
    skip = 0; catch_(30, tramp_arm, 0x40);
    S2(37, S0(20), 30);
    check("signal, ARM entry", got_sig == 30 && info_sig == 30 && uctx_ok);
    got_sig = 0; catch_(31, tramp_thumb, 0x40);
    __asm__ volatile("vdup.32 q4, %0" : : "r"(keep) : "d8", "d9");
    S2(37, S0(20), 31);
    __asm__ volatile("vmov %0, s17" : "=r"(r) : : );
    check("signal, Thumb entry", got_sig == 31);
    check_r("signal keeps NEON registers", r, (u32)r == keep);
    got_sig = 0; skip = 4; catch_(11, tramp_arm, 0x40); catch_(10, tramp_arm, 0x40);
    __asm__ volatile("mov r3, #16\n ldr r3, [r3]" : : : "r3", "memory");
    check("bad address gives a signal", got_sig == 11 || got_sig == 10);
    got_sig = 0; catch_(4, tramp_arm, 0x40);
    __asm__ volatile(".long 0xe7f000f0" : : : "memory");
    check("bad instruction gives a signal", got_sig == 4);
    /* A system call that a signal interrupts: EINTR, or the call is made again with SA_RESTART. */
    skip = 0; got_sig = 0; catch_(30, tramp_arm, 0x40);
    if (!(pid = fork_())) { sleep_ms(200); S2(37, S0(39), 30); exit_(0); }
    r = sys(93, 0, 0, 0, 0, (u32)tv, 0, 0);
    check_r("signal interrupts select", r, r == -4 && got_sig == 30);
    wait_(pid, 0);
    { int fd[2], s; char c = 0;
      fd[0] = S0(42); fd[1] = (int)sys_r1;
      got_sig = 0; catch_(30, tramp_thumb, 0x42);
      if (!(pid = fork_())) { sleep_ms(200); S2(37, S0(39), 30); sleep_ms(200); S3(4, fd[1], "x", 1); exit_(0); }
      r = S3(3, fd[0], &c, 1);
      check_r("read starts again after a signal", r, r == 1 && c == 'x' && got_sig == 30);
      wait_(pid, &s); S1(6, fd[0]); S1(6, fd[1]); }
}
/* ---- processes ---- */
static void processes(void)
{
    static int shared = 7; int pid, st = 0, r;
    pid = fork_();
    if (!pid) { shared = 8; exit_(shared + S0(39) - S0(39)); }
    r = wait_(pid, &st);
    check_r("fork, exit, wait", st, pid > 0 && r == pid && st == 8 << 8 && shared == 7);
    pid = fork_();
    if (!pid) { const char *av[] = { "/test/basic", "child", 0 }, *ev[] = { "X=1", 0 }; S3(59, av[0], av, ev); exit_(1); }
    wait_(pid, &st); check_r("execve with arguments", st, st == 42 << 8);
    pid = fork_();
    if (!pid) { *(volatile int *)16 = 1; exit_(0); }
    wait_(pid, &st); check_r("a crash ends only that program", st, (st & 127) == 11 || (st & 127) == 10);
    r = S3(59, "/no/such", 0, 0); check_r("errors have the right number", r, r == -2);
}
static void neon(void)
{
    int pid[3], i, k, st, all = 1;
    for (i = 0; i < 3; i++)
        if (!(pid[i] = fork_())) {
            u32 v = 0x1111u * (u32)(i + 1), w;
            __asm__ volatile("vdup.32 q8, %0\n vdup.32 q1, %0" : : "r"(v) : "d16", "d17", "d2", "d3");
            for (k = 0; k < 20; k++) {
                sleep_ms(5);
                __asm__ volatile("vadd.i32 q9, q8, q1\n vmov.32 %0, d19[1]" : "=r"(w) : : "d18", "d19");
                if (w != v * 2) exit_(1);
            }
            exit_(0);
        }
    for (i = 0; i < 3; i++) { wait_(pid[i], &st); all &= !st; }
    check("NEON registers of three programs stay apart", all);
}
/* ---- memory ---- */
static void memory(void)
{
    static u8 b[4096]; u8 *p, *q; int fd, r, i, ok = 1; u32 port, at = 0;
    p = mmap_(0, 0x20000, 3, 0x1002, -1, 0);
    check_r("mmap", (int)p, (u32)p < 0xFFFFF000u && !p[0x1FFFF]);
    for (i = 0; i < 0x20000; i += 4096) p[i] = (u8)(i >> 12);
    for (i = 0; i < 0x20000; i += 4096) ok &= p[i] == (u8)(i >> 12);
    check("mmap memory keeps data", ok);
    r = S3(74, p, 4096, 1); got_sig = 0; skip = 4; catch_(10, tramp_arm, 0x40); catch_(11, tramp_arm, 0x40);
    __asm__ volatile("str r0, [%0]" : : "r"(p) : "memory");
    check_r("mprotect stops writing", r, !r && got_sig);
    check("munmap", !S2(73, p, 0x20000));
    fd = S3(5, "/test/big", 0, 0); r = S3(3, fd, b, 4096);
    q = mmap_(0, 0x100000, 1, 2, fd, 0);
    check_r("mmap of a file", (int)q, r == 4096 && (u32)q < 0xFFFFF000u && same(q, b, 4096));
    for (i = 0, ok = 1; i < 0x100000; i += 4096) ok &= *(u32 *)(q + i) == (u32)i * 2654435761u;
    check("1 MB of the file is right", ok);
    S1(6, fd);
    /* code written by the program itself */
    p = mmap_(0, 4096, 3, 0x1002, -1, 0);
    ((u32 *)p)[0] = 0xe3a0002a; ((u32 *)p)[1] = 0xe12fff1e;
    S3(74, p, 4096, 5);
    { register u32 r0 __asm__("r0") = (u32)p, r1 __asm__("r1") = 4096, r3 __asm__("r3") = 0, r12 __asm__("r12") = 0x80000000;
      __asm__ volatile("svc #0x80" : "+r"(r0), "+r"(r1), "+r"(r3), "+r"(r12) : : "r2", "lr", "cc", "memory"); }
    check("running code made in memory", ((int (*)(void))p)() == 42);
    port = trap(-28, 0, 0, 0, 0, 0); check_r("task port", (int)port, port != 0 && port < 0x10000000);
    { static u32 a64[2]; r = (int)trap(-10, port, (u32)a64, 0x3000, 0, 1); at = a64[0]; }
    check_r("mach_vm_allocate", r, !r && at && !*(u8 *)at && !*(u8 *)(at + 0x2fff));
    { u32 t0 = trap(-3, 0, 0, 0, 0, 0), t1; sleep_ms(20); t1 = trap(-3, 0, 0, 0, 0, 0) - t0;
      check_r("the clock call moves with time", (int)t1, t1 >= 19000000u && t1 < 500000000u); }
    check_r("the shared page of the kernel", *(volatile int *)0xFFFF1020,
            *(volatile u16 *)0xFFFF101E == 3 && (*(volatile u32 *)0xFFFF1020 >> 16 & 255) == 1 && *(volatile u8 *)0xFFFF1034 == 1
            && *(volatile u8 *)0xFFFF1036 == 1 && *(volatile u32 *)0xFFFF1038 >= 0x8000000);
    r = (int)trap(-12, port, at, 0, 0x3000, 0); check_r("mach_vm_deallocate", r, !r);
    at = trap(-26, 0, 0, 0, 0, 0); check_r("reply port", (int)at, at != 0);
    { static struct { u32 bits, size, remote, local, reserved, id; u32 pad[20]; } m;
      m.bits = 0x1513; m.size = 24; m.remote = port; m.local = at; m.id = 3404;       /* task_info? any call the kernel answers */
      __asm__ volatile("" : : : "memory");
      r = call_(-31, (u32)&m, 3, 24, 104, at, 0, 0, 1);
      __asm__ volatile("" : : : "memory");
      check_r("mach_msg to the kernel and back", r, !r && m.id == 3504); }
}
/* ---- threads ---- */
static volatile u32 t_self, t_port, t_func, t_arg, t_flags, t_ran, t_cthread, w_ran, w_flags, w_block, w_sleeps;
/* Mach messages that wake a kernel queue, the way libdispatch and libxpc listen on ports. */
struct kev64 { u32 ident, ident_hi; short filter; u16 flags; u32 fflags; u32 data[2], udata[2], ext[4]; };
static u32 kq_task, kq_fd;
static int kq_send(u32 port, u32 id)
{
    struct { u32 bits, size, remote, local, reserved, id; } m;
    m.bits = 0x14; m.size = 24; m.remote = port; m.local = 0; m.reserved = 0; m.id = id;     /* make a send right */
    __asm__ volatile("" : : "r"(&m) : "memory");
    return call_(-31, (u32)&m, 0x11, 24, 0, 0, 1000, 0, 1);
}
/* Returns the message number, or 0xdead when nothing came in time; with rcv the kernel puts the message into buf. */
static u32 kq_wait(int ms, u32 set, u32 flags, u32 rcv)
{
    static struct kev64 in, out; static u32 buf[64], ts[2], m[64]; int r;
    memset(&in, 0, sizeof in); memset(&out, 0, sizeof out); memset(buf, 0, sizeof buf);
    in.ident = set; in.filter = -8; in.flags = (u16)flags; in.fflags = rcv ? 6 : 0; in.ext[0] = (u32)buf; in.ext[2] = sizeof buf;
    ts[0] = (u32)ms / 1000; ts[1] = (u32)ms % 1000 * 1000000;
    __asm__ volatile("" : : : "memory");
    r = sys(369, kq_fd, (u32)&in, flags ? 1 : 0, (u32)&out, 1, 0, (u32)ts);
    __asm__ volatile("" : : : "memory");
    if (r != 1) return r ? (u32)r : 0xdead;
    if (out.flags & 0x4000) return 0xe0000000u | out.data[0];
    if (rcv) return out.fflags ? out.fflags : buf[5];
    r = call_(-31, (u32)m, 0x102, 0, sizeof m, out.data[0], 100, 0, 1);
    __asm__ volatile("" : : : "memory");
    return r ? (u32)r : m[5];
}
__attribute__((used)) void thread_c(u32 self, u32 port, u32 func, u32 arg, u32 size, u32 flags)
{
    u32 id;
    (void)size;
    if (func == 0x7777) { sleep_ms(300); kq_send(arg, 0x77); S4(361, 0, 0, port, 0); }
    { register u32 r0 __asm__("r0") = 0xABCD1230, r3 __asm__("r3") = 2, r12 __asm__("r12") = 0x80000000;
      __asm__ volatile("svc #0x80" : "+r"(r0), "+r"(r3), "+r"(r12) : : "r1", "r2", "lr", "cc", "memory"); }
    sleep_ms(20);
    __asm__ volatile("mrc p15, 0, %0, c13, c0, 3" : "=r"(id));
    t_cthread = id; t_self = self; t_port = port; t_func = func; t_arg = arg; t_flags = flags; t_ran = 1;
    S4(361, 0, 0, port, 0);
    for (;;) ;
}
__attribute__((used)) void work_c(u32 self, u32 port, u32 stack, u32 zero, u32 flags)
{
    (void)self; (void)port; (void)stack; (void)zero;
    w_flags = flags; w_ran++;
    if (w_block && w_ran == w_block) { w_sleeps = 1; sleep_ms(3000); w_sleeps = 0; }   /* the kernel must start another one meanwhile */
    S4(368, 4, 0, 0, 0);                /* WQOPS_THREAD_RETURN */
    for (;;) ;
}
__asm__(".text\n.thumb\n.align 2\n.thumb_func _thread_entry\n.globl _thread_entry\n_thread_entry:\n push {r4, r5}\n blx _thread_c\n b .\n"
        ".align 2\n.thumb_func _work_entry\n.globl _work_entry\n_work_entry:\n push {r4, r5}\n blx _work_c\n b .\n.arm\n");
extern void thread_entry(void), work_entry(void);
static void threads(void)
{
    static u32 conc[4]; static u8 stack[16384]; int r, i;
    r = sys(366, (u32)thread_entry, (u32)work_entry, 4096, 0, (u32)conc, 32, 0);
    check_r("bsdthread_register", r, r >= 0);
    r = sys(360, 0x1234, 0x5678, 65536, 0, 0, 0, 0);
    check_r("bsdthread_create", r, r > 0 || (u32)r > 0xFFFFF000u ? r > 0 : 1);
    for (i = 0; i < 100 && !t_ran; i++) sleep_ms(10);
    check("the thread runs with its arguments", t_ran && t_self == (u32)r && t_func == 0x1234 && t_arg == 0x5678 && t_port);
    check_r("the thread's own register is kept", (int)t_cthread, (t_cthread & ~3u) == 0xABCD1230);
    t_ran = 0;
    r = sys(360, 1, 2, (u32)(stack + 12288), (u32)(stack + 12288), 0x01000000, 0, 0);
    for (i = 0; i < 100 && !t_ran; i++) sleep_ms(10);
    check_r("a thread on its own stack", r, t_ran && t_self == (u32)(stack + 12288));
    r = S0(367); check_r("workq_open", r, r >= 0);
    r = S4(368, 0x20, 0, 1, 0);        /* WQOPS_QUEUE_REQTHREADS: one thread */
    for (i = 0; i < 100 && !w_ran; i++) sleep_ms(10);
    check_r("a work queue thread runs", r, w_ran >= 1);
    sleep_ms(50); w_block = w_ran + 1; r = S4(368, 0x20, 0, 1, 0);
    for (i = 0; i < 100 && !w_sleeps; i++) sleep_ms(10);
    sleep_ms(20); r = S4(368, 0x20, 0, 1, 0);
    for (i = 0; i < 100 && w_ran == w_block; i++) sleep_ms(10);
    check_r("a second one while the first sleeps", (int)(w_ran - w_block), w_ran > w_block && w_sleeps);
    for (i = 0; i < 400 && w_sleeps; i++) sleep_ms(10);
    sleep_ms(50); w_block = w_ran + 1; r = S4(368, 0x20, 0, 2, 0);
    for (i = 0; i < 100 && w_ran < w_block + 1; i++) sleep_ms(10);
    check_r("two asked for at once, the first sleeps", (int)(w_ran - w_block), w_ran > w_block && w_sleeps);
    for (i = 0; i < 400 && w_sleeps; i++) sleep_ms(10);
    w_block = 0;
}
static void ports(void)
{
    static u32 stack2[2048]; static u32 set, port[3]; u32 r; int i, mode;
    for (mode = 0; mode < 2; mode++) {
        puts_(mode ? "messages taken by the kernel queue itself\n" : "messages announced by the kernel queue\n");
        kq_task = trap(-28, 0, 0, 0, 0, 0); kq_fd = (u32)S0(362);
        r = trap(-16, kq_task, 3, (u32)&set, 0, 0); __asm__ volatile("" : : : "memory"); check_r("a port set", (int)r, !r && set);
        for (i = 0; i < 3; i++) { r = trap(-16, kq_task, 1, (u32)&port[i], 0, 0); __asm__ volatile("" : : : "memory"); check_r("a port", (int)r, !r && port[i]); }
        { static struct { u32 h[6], ndr[2], name, flavor, count, room[16]; } a;      /* mach_port_set_attributes(port, 4, nothing), as libxpc does */
          u32 reply = trap(-26, 0, 0, 0, 0, 0);
          memset(&a, 0, sizeof a); a.h[0] = 0x1513; a.h[1] = 44; a.h[2] = kq_task; a.h[3] = reply; a.h[5] = 3218; a.ndr[1] = 1; a.name = port[0]; a.flavor = 4;
          __asm__ volatile("" : : : "memory");
          r = (u32)call_(-31, (u32)&a, 3, 44, sizeof a, reply, 0, 0, 1);
          __asm__ volatile("" : : : "memory");
          check_r("libxpc may mark its port", (int)a.name, !r && a.h[5] == 3318 && !a.name); }
        r = kq_wait(10, set, 0x85, (u32)mode); check_r("empty set, add and enable", (int)r, r == 0xdead);
        r = trap(-22, kq_task, port[0], set, 0, 0); check_r("port into the set", (int)r, !r);
        r = (u32)kq_send(port[0], 0x11); check_r("send", (int)r, !r);
        r = kq_wait(1000, set, 0, (u32)mode); check_r("a waiting message is seen", (int)r, r == 0x11);
        kq_send(port[0], 0x22);
        r = kq_wait(1000, set, 0x84, (u32)mode); check_r("sent while switched off, seen after enabling", (int)r, r == 0x22);
        kq_send(port[1], 0x33); trap(-22, kq_task, port[1], set, 0, 0);
        r = kq_wait(1000, set, 0x84, (u32)mode); check_r("queued before the port joined", (int)r, r == 0x33);
        trap(-22, kq_task, port[2], set, 0, 0);
        sys(360, 0x7777, port[2], (u32)(stack2 + 2000), (u32)(stack2 + 2000), 0x01000000, 0, 0);
        r = kq_wait(2000, set, 0x84, (u32)mode); check_r("a sleeping thread is woken", (int)r, r == 0x77);
        sleep_ms(50);
        sys(360, 0x7777, port[0], (u32)(stack2 + 2000), (u32)(stack2 + 2000), 0x01000000, 0, 0);
        r = kq_wait(100, set, 0x84, (u32)mode); check_r("nothing yet", (int)r, r == 0xdead);
        r = kq_wait(2000, set, 0, (u32)mode); check_r("woken the second time", (int)r, r == 0x77);
        sleep_ms(50);
        S1(6, kq_fd);
    }
}
/* ---- the shared cache of libraries, moved by a random distance as dyld does it ---- */
#define SLIDE 0x5000u
static struct { u32 version, toc_offset, toc_count, entry_offset, entry_count, entry_size; u16 toc[64]; u8 entry[2][128]; } slide_info;
static void shared_cache(void)
{
    struct { u32 at[2], size[2], off[2]; int max, init; } map[3] = {
        { { 0x30000000 + SLIDE, 0 }, { 0x80000, 0 }, { 0, 0 }, 5, 5 },
        { { 0x30080000 + SLIDE, 0 }, { 0x40000, 0 }, { 0x80000, 0 }, 0x23, 0x23 },      /* data: pointers get the distance added */
        { { 0x300C0000 + SLIDE, 0 }, { 0x1000, 0 }, { 0x100000, 0 }, 1, 1 } };          /* the file ends inside this page */
    u32 base[2] = { 0, 0 }, lo = 0x30000000 + SLIDE, rw = 0x30080000 + SLIDE; int r, fd, i, ok = 1, pid, st;
    r = S1(294, base); check_r("no shared cache at first", r, r == -12 || r == -22);
    slide_info.version = 1; slide_info.toc_offset = 24; slide_info.toc_count = 64; slide_info.entry_offset = 24 + 128;
    slide_info.entry_count = 2; slide_info.entry_size = 128;
    for (i = 0; i < 64; i++) slide_info.toc[i] = i & 1;
    slide_info.entry[1][0] = 1; slide_info.entry[1][127] = 0x80;          /* odd pages: first and last word */
    fd = S3(5, "/test/big", 0, 0);
    r = sys(438, (u32)fd, 3, (u32)map, SLIDE, (u32)&slide_info, sizeof slide_info, 0); check_r("mapping the shared cache", r, r == 0);
    if (r) return;
    r = S1(294, base); check_r("the shared cache is found", r, r == 0 && base[0] == lo);
    for (i = 0; i < 0x80000; i += 4096) ok &= *(volatile u32 *)(lo + i) == (u32)i * 2654435761u;
    check("its code is right", ok);
    for (i = 0, ok = 1; i < 0x40000; i += 4096) {
        u32 add = (i >> 12 & 1) ? SLIDE : 0, v = (u32)(0x80000 + i), fill = (v >> 12 & 255) * 0x01010101u;
        ok &= *(volatile u32 *)(rw + i) == v * 2654435761u + add && *(volatile u32 *)(rw + i + 4) == fill && *(volatile u32 *)(rw + i + 4092) == fill + add;
    }
    check("pointers in its data are moved", ok);
    check("the file's last piece", *(volatile u32 *)(0x300C0000 + SLIDE) == 0x5A5A5A5A && !*(volatile u32 *)(0x300C0000 + SLIDE + 4092));
    *(volatile u32 *)rw = 5;
    pid = fork_();
    if (!pid) {
        int again = sys(438, (u32)fd, 3, (u32)map, SLIDE, (u32)&slide_info, sizeof slide_info, 0);
        *(volatile u32 *)rw = 6; exit_(again || *(volatile u32 *)(lo + 0x1000) != 4096u * 2654435761u);
    }
    wait_(pid, &st); check_r("a child sees it, its changes stay private", st, !st && *(volatile u32 *)rw == 5);
}
__attribute__((used)) void start_c(u32 *sp)
{
    if (sp[0] == 2 && *(char *)sp[2] == 'c') exit_(*(char *)sp[4] == 'X' ? 42 : 43);
    puts_("kernel checks\n");
    processes(); signals(); neon(); memory(); threads(); ports(); shared_cache();
    check_r("registers survive every call", (int)lost_call, !lost_reg);
    if (lost_reg) { puts_("         register "); hex(lost_reg); puts_(" became "); hex(lost_value); puts_("\n"); }
    puts_(bad ? "SOME CHECKS FAILED\n" : "ALL CHECKS PASSED\n");
    exit_(bad);
}
__asm__(".text\n.arm\n.align 2\n.globl _start\n_start:\n mov r0, sp\n sub sp, sp, #16\n bic sp, sp, #7\n mov r7, #0\n bl _start_c\n b .\n");
