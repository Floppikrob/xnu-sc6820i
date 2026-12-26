/* What launchd needs: Mach ports in a kqueue, the bootstrap port, audit sessions, spawning with attributes. */
#include "sys.h"
static int bad;
static void check_r(const char *what, int r, int ok) { puts_(ok ? "  ok     " : "  FAILED "); puts_(what); puts_("\n"); if (!ok) { bad++; puts_("         result "); hex((u32)r); puts_("\n"); } }
struct kev { u32 ident; short filter; u16 flags; u32 fflags; int data; u32 udata; };
static int kev(int kq, const struct kev *in, struct kev *out, int sec) { int t[2] = { sec, 0 }; return sys(363, (u32)kq, (u32)in, in ? 1 : 0, (u32)out, out ? 1 : 0, (u32)t, 0); }
static u32 task(void) { return trap(-28, 0, 0, 0, 0, 0); }
static u32 msg_(void *m, u32 opt, u32 send, u32 recv, u32 port, u32 ms) { return (u32)call_(-31, (u32)m, opt, send, recv, port, ms, 0, 1); }
static u32 new_port(u32 right) { u32 n = 0, r = trap(-16, task(), right, (u32)&n, 0, 0); return r ? 0 : n; }
static u32 send_id(u32 port, int id) { u32 m[6] = { 19, 24, port, 0, 0, (u32)id }; return msg_(m, 1, 24, 0, 0, 0); }
static u32 take_id(u32 port, u32 ms) { u32 m[32]; u32 r = msg_(m, 0x102, 0, sizeof m, port, ms); return r ? r : m[5]; }
/* task_set_special_port and task_get_special_port, 4: the bootstrap port */
static u32 set_bootstrap(u32 port)
{
    u32 reply = trap(-26, 0, 0, 0, 0, 0), r;
    u32 m[32] = { 0x80000000u | 0x1513, 52, task(), reply, 0, 3410, 1, port, 0, 19u << 16, 0, 1, 4 };
    r = msg_(m, 3, 52, sizeof m, reply, 0); return r ? r : m[8];
}
static u32 get_bootstrap(void)
{
    u32 reply = trap(-26, 0, 0, 0, 0, 0);
    u32 m[32] = { 0x1513, 36, task(), reply, 0, 3409, 0, 1, 4 };
    if (msg_(m, 3, 36, sizeof m, reply, 0) || !(m[0] >> 31)) return 0;
    return m[7];
}
/* Laid out the way iOS 6's libSystem does it: 72 bytes. */
struct attr { u16 flags, pad; u32 sigdef, sigmask, pgroup, bin[4], pcontrol, apptype, cpu[4], ports; u16 jflags, pad2; int prio, high; };
struct action { u32 type, mask, port, behavior, flavor, which; };
struct actions { int alloc, count; struct action a[2]; };
static int spawn(int *pid, u16 flags, struct actions *acts)
{
    static struct attr at; static u32 d[6]; static char *av[] = { "/test/basic", "child", 0 }, *ev[] = { "X=1", 0 };
    at.flags = flags | 4 | 8; at.sigdef = 0xFFFFFFFFu; at.apptype = 0; at.cpu[0] = 0xfe; at.jflags = 0; at.prio = -100; at.high = -1;
    d[0] = sizeof at; d[1] = (u32)&at; d[2] = d[3] = 0; d[4] = acts ? 8 + 24 * (u32)acts->count : 0; d[5] = (u32)acts;
    return sys(244, (u32)pid, (u32)av[0], (u32)d, (u32)av, (u32)ev, 0, 0);
}
static int remount(int flags)
{
    static u32 args[16]; int i;
    for (i = 0; i < 16; i++) args[i] = 0;
    args[1] = args[2] = 0xFFFFFFFFu; args[3] = 0xFFFF; args[4] = 0xFFFFFFFFu;
    return S4(167, "hfs", "/", 0x10000 | flags, args);
}
static void ports(int kq)
{
    struct kev e = { 0, -8, 1, 0, 0, 77 }, o; u32 set = new_port(3), p = new_port(1), r; int pid, st;
    check_r("a port set and a port", (int)p, set && p);
    r = trap(-21, task(), p, p, 20, 0); check_r("a send right", (int)r, r == 0);
    r = trap(-20, task(), p, set, 0, 0); check_r("the port joins the set", (int)r, r == 0);
    e.ident = set; r = (u32)kev(kq, &e, 0, 0); check_r("kqueue watches the set", (int)r, r == 0);
    r = (u32)kev(kq, 0, &o, 0); check_r("nothing there yet", (int)r, r == 0);
    r = send_id(p, 1001); check_r("a message is sent", (int)r, r == 0);
    r = (u32)kev(kq, 0, &o, 3); check_r("kqueue reports it", (int)r, r == 1 && o.ident == set && o.filter == -8 && o.udata == 77);
    check_r("and names the port", o.data, (u32)o.data == p);
    r = take_id(set, 1000); check_r("the message is taken from the set", (int)r, r == 1001);
    r = set_bootstrap(p); check_r("the bootstrap port is set", (int)r, r == 0);
    if (!(pid = fork_())) { u32 b = get_bootstrap(); exit_(b ? (int)(send_id(b, 1002) & 127) : 99); }
    r = take_id(set, 3000); wait_(pid, &st);
    check_r("a child talks to its parent through it", (int)r, r == 1002 && !st);
    r = set_bootstrap(0); check_r("the bootstrap port is cleared", (int)r, r == 0);
}
static void children(int kq)
{
    struct kev e = { 0, -5, 1, 0x80000000u | 0x40000000u | 0x20000000u, 0, 5 }, o; int pid, st = 0, r; u32 rec[3] = { 0, 0, 0 }, info[40]; int pids[64];
    if (!(pid = fork_())) { sleep_ms(200); exit_(7); }
    e.ident = (u32)pid; r = kev(kq, &e, 0, 0); check_r("kqueue watches a child", r, r == 0);
    r = sys(336, 2, (u32)pid, 3, 0, 0, (u32)info, 136); check_r("information about it", r, r == 136 && info[3] == (u32)pid && info[4] == (u32)S0(20));
    r = sys(336, 1, 1, 0, 0, 0, (u32)pids, sizeof pids); check_r("a list of all processes", r, r >= 12);
    r = sys(440, 2, (u32)pid, 0, (u32)rec, 12, 0, 0); check_r("a memory priority", r, r == 0);
    r = sys(440, 2, (u32)pid, 0, (u32)rec, 8, 0, 0); check_r("a bad one is refused", r, r == -22);
    r = kev(kq, 0, &o, 3); check_r("its end is reported", r, r == 1 && o.ident == (u32)pid && o.fflags >> 31);
    wait_(pid, &st); check_r("its code", st, st == 7 << 8);
}
static void sessions(void)
{
    static u32 ai[12]; struct actions a; u32 port, p = new_port(1); int r, pid = 0, st = 0;
    r = S2(357, ai, 48); check_r("getaudit_addr", r, r == 0);
    ai[4] = 4; ai[9] = 0xFFFFFFFFu; ai[10] = ai[11] = 0;         /* a new session: the default one cannot be joined */
    r = S2(358, ai, 48); check_r("setaudit_addr gives a new session", r, r == 0 && ai[9] != 0xFFFFFFFFu && ai[9]);
    port = (u32)S0(428); check_r("audit_session_self", (int)port, (int)port > 0);
    r = S1(429, port); check_r("audit_session_join", r, r >= 0);
    r = spawn(&pid, 0, 0); check_r("posix_spawn with attributes", r, r == 0 && pid > 1);
    if (!r) { wait_(pid, &st); check_r("it ran", st, st == 42 << 8); }
    trap(-21, task(), p, p, 20, 0);
    a.alloc = a.count = 2; memset(a.a, 0, sizeof a.a); a.a[0].type = 2; a.a[0].port = port; a.a[1].type = 3; a.a[1].port = p;
    pid = 0; r = spawn(&pid, 0, &a); check_r("posix_spawn into a session", r, r == 0 && pid > 1);
    if (!r) { wait_(pid, &st); check_r("it ran", st, st == 42 << 8); }
    if (!(pid = fork_())) { r = spawn(0, 0x40, 0); exit_(-r); }
    wait_(pid, &st); check_r("fork, then posix_spawn in place", st, st == 42 << 8);
    if (!(pid = fork_())) { r = spawn(&st, 0x40 | 0x80, 0); exit_(-r); }
    sleep_ms(300); r = S4(7, pid, &st, 1, 0); check_r("a program that starts suspended waits", r, r == 0);
    S2(37, pid, 19); r = wait_(pid, &st); check_r("and goes on when told", st, r == pid && st == 42 << 8);
}
static void sockets(int kq)
{
    static struct { u8 len, family; char path[104]; } sa = { 106, 1, "/tmp/launchd-test" };
    struct kev e = { 0, -1, 1, 0, 0, 9 }, o; int s, r, fd, c, pid, st; u32 port = 0; char b[8];
    r = remount(0); check_r("the volume is writable", r, r == 0);
    s = S3(97, 1, 1, 0); check_r("a local socket", s, s >= 0);
    r = S3(104, s, &sa, 106); check_r("bind", r, r == 0);
    r = S2(106, s, 128); check_r("listen", r, r == 0);
    e.ident = (u32)s; r = kev(kq, &e, 0, 0); check_r("kqueue watches it", r, r == 0);
    if (!(pid = fork_())) { c = S3(97, 1, 1, 0); r = S3(98, c, &sa, 106); S3(4, c, "hello", 5); exit_(r ? 1 : 0); }
    r = kev(kq, 0, &o, 3); check_r("a caller is reported", r, r == 1 && o.ident == (u32)s);
    c = S3(30, s, 0, 0); check_r("accept", c, c >= 0);
    r = S3(3, c, b, 8); check_r("its words", r, r == 5 && same((u8 *)b, (const u8 *)"hello", 5)); wait_(pid, &st);
    r = S2(430, s, &port); check_r("a file as a port", r, r == 0 && port);
    fd = S1(431, port); check_r("and back", fd, fd > s);
    S1(6, s); S1(6, c); S1(6, fd); r = S1(10, sa.path); check_r("unlink", r, r == 0);
    r = remount(1); check_r("the volume is read-only again", r, r == 0);
}
/* All a program gets must be usable, also when it asks for the last addresses. */
static void memory(void)
{
    u32 at, i;
    for (i = 0; i < 6; i++) {
        at = (u32)sys(197, 0x3FF00000u + (i << 18), 0x40000, 3, 0x1002, (u32)-1, 0, 0);
        if ((int)at < 0 && (int)at > -200) break;
        if (at + 0x40000 > 0x40000000u) { bad++; puts_("  FAILED memory past the end "); hex(at); puts_("\n"); return; }
        *(volatile u32 *)at = i; *(volatile u32 *)(at + 0x3FFFC) = i;
    }
    puts_("  ok     memory near the end\n");
}
/* The sandbox answers iOS programs need: confinement is accepted, a check says "not forbidden", other policies are unknown. */
static void sandbox(void)
{
    u32 answer[2] = { 7, 7 }, ask[14] = { 0 }; int a, b, c;
    ask[0] = (u32)answer; ask[2] = 1;
    a = (int)sys(381, (u32)"Sandbox", 1, (u32)ask, 0, 0, 0, 0);
    b = (int)sys(381, (u32)"Sandbox", 2, (u32)ask, 0, 0, 0, 0);
    c = (int)sys(381, (u32)"NoSuchThing", 1, (u32)ask, 0, 0, 0, 0);
    check_r("sandbox", b, a == 0 && b == 0 && !answer[0] && !answer[1] && c != 0);
    ask[0] = 0x3FFFF000u; b = (int)sys(381, (u32)"Sandbox", 2, (u32)ask, 0, 0, 0, 0);
    check_r("sandbox, bad address", b, b != 0);
}
/* Files with a guard, as sqlite opens them on iOS 6. */
static void guarded(void)
{
    u32 guard[2] = { 0x53544152, 1 }, none[2] = { 0, 0 }; int fd, r, w;
    fd = (int)sys(441, (u32)"/dev/null", (u32)guard, 15, 0x1000002, 0600, 0, 0);
    check_r("guarded open", fd, fd >= 0);
    w = (int)sys(4, (u32)fd, (u32)"x", 1, 0, 0, 0, 0);
    r = (int)sys(442, (u32)fd, (u32)guard, 0, 0, 0, 0, 0);
    check_r("guarded close", r, w == 1 && r == 0);
    r = (int)sys(4, (u32)fd, (u32)"x", 1, 0, 0, 0, 0); check_r("closed for good", r, r != 1);
    r = (int)sys(441, (u32)"/dev/null", (u32)none, 15, 0x1000002, 0600, 0, 0); check_r("no guard", r, r < 0 || r > 100);
    r = (int)sys(441, (u32)"/dev/null", (u32)guard, 15, 2, 0600, 0, 0); check_r("no close on exec", r, r < 0 || r > 100);
}
/* A message for the system log: its text is out of line and must show up in the kernel's log. */
static void syslog_text(void)
{
    static const char text[] = "[Sender ktest] [Message THE TEXT ARRIVED]";
    u32 port = new_port(1), r, m[13] = { 0 };
    m[0] = 0x80000014; m[1] = 52; m[2] = port; m[5] = 118; m[6] = 1; m[7] = (u32)text; m[8] = sizeof(text); m[9] = 0x01000100;
    r = msg_(m, 1, 52, 0, 0, 0); check_r("syslog text", (int)r, r == 0);
}
/* The drivers for pictures and the screen, called the way Apple's libraries do it. */
static u32 io_msg[1200];
static u32 io_send(u32 size, u32 to, u32 id, u32 complex)
{
    u32 reply = trap(-26, 0, 0, 0, 0, 0), r;
    io_msg[0] = 0x1513 | complex << 31; io_msg[1] = size; io_msg[2] = to; io_msg[3] = reply; io_msg[4] = 0; io_msg[5] = id;
    r = msg_(io_msg, 3, size, sizeof io_msg, reply, 0); return r;
}
static u32 io_service(const char *match)
{
    u32 master, n = 0, r;
    if (io_send(24, trap(-29, 0, 0, 0, 0, 0), 205, 0)) return 0;
    master = io_msg[7];
    while (match[n]) n++;
    n++; io_msg[6] = 0; io_msg[7] = 1; io_msg[8] = 0; io_msg[9] = n; memcpy(io_msg + 10, match, n);
    r = io_send(40 + ((n + 3) & ~3u), master, 2873, 0);
    return r || !(io_msg[0] >> 31) ? 0 : io_msg[7];
}
static u32 io_open(u32 service, u32 type)
{
    io_msg[6] = 2; io_msg[7] = task(); io_msg[8] = 0; io_msg[9] = 19u << 16;
    io_msg[10] = 0; io_msg[11] = 0; io_msg[12] = 1u << 24 | 1u << 8;
    io_msg[13] = 0; io_msg[14] = 1; io_msg[15] = type; io_msg[16] = 0; io_msg[17] = 1; io_msg[18] = 0;
    if (io_send(76, service, 2862, 1) || !(io_msg[0] >> 31)) return 0;
    return io_msg[7];
}
static u32 io_call(u32 to, u32 sel, const u32 *in, u32 nin, const void *data, u32 size, u32 *out, u32 nout, void *back, u32 room)
{
    u32 k = 8, i, r, n;
    io_msg[6] = 0; io_msg[7] = 1; io_msg[k++] = sel; io_msg[k++] = nin;
    for (i = 0; i < nin; i++) { io_msg[k++] = in[i]; io_msg[k++] = 0; }
    io_msg[k++] = size; memcpy(io_msg + k, data, size); k += (size + 3) / 4;
    for (i = 0; i < 4; i++) io_msg[k++] = 0;
    io_msg[k++] = room; io_msg[k++] = nout;
    for (i = 0; i < 4; i++) io_msg[k++] = 0;
    if ((r = io_send(k * 4, to, 2865, 0)) || (r = io_msg[8])) return r;
    n = io_msg[9]; if (n > room) return 1;
    memcpy(back, io_msg + 10, n); k = 10 + (n + 3) / 4;
    for (i = 0; i < io_msg[k] && i < nout; i++) out[i] = io_msg[k + 1 + 2 * i];
    return 0;
}
static void screen(void)
{
    static const char what[] = "<dict><key>IOSurfaceWidth</key><integer size=\"32\">0x140</integer><key>IOSurfaceHeight</key><integer size=\"32\">0x1e0</integer>"
        "<key>IOSurfaceBytesPerElement</key><integer size=\"32\">0x4</integer><key>IOSurfacePixelFormat</key><integer size=\"32\">0x42475241</integer></dict>";
    static const char value[] = "\0\0\0\0<array><string>hello</string><string>TestKey</string></array>";
    static u32 a[338], b[338], c[338], swap[54]; char text[256]; u32 v[4], x, y, r, id, root, conn, pass, lcd, fb, port; volatile u32 *p;
    root = io_service("<dict><key>IONameMatch</key><string>IOCoreSurfaceRoot</string></dict>");
    conn = root ? io_open(root, 0) : 0; check_r("surface service", (int)root, root && conn);
    r = io_call(conn, 0, 0, 0, what, sizeof what, 0, 0, a, sizeof a); id = a[4];
    check_r("surface made", (int)r, r == 0 && a[6] == 320 && a[7] == 480 && a[8] == 1280 && a[0] && a[2] && id);
    if (r) return;
    p = (volatile u32 *)a[0];
    for (y = 0; y < 480; y++) for (x = 0; x < 320; x++)
        p[y * 320 + x] = 0xFF000000 | (x * 255 / 319) << 16 | (y * 255 / 479) << 8 | ((x / 20 + y / 20) & 1 ? 0xC0 : 0x20);
    r = io_call(conn, 6, &id, 1, 0, 0, 0, 0, b, sizeof b); check_r("surface found again", (int)r, r == 0 && b[0] == a[0] && b[4] == id);
    pass = io_open(root, id); r = pass ? io_call(pass, 0, 0, 0, 0, 0, 0, 0, c, sizeof c) : 1; check_r("surface passed on", (int)r, r == 0 && c[4] == id);
    v[0] = id; v[1] = 0; v[2] = 0; r = io_call(conn, 3, 0, 0, v, 12, 0, 0, b, 4); check_r("surface changed", (int)b[0], r == 0 && b[0] == 1 && ((volatile u32 *)a[2])[2] == 1);
    memcpy(text, value, sizeof value); memcpy(text, &id, 4); r = io_call(conn, 11, 0, 0, text, sizeof value, 0, 0, b, 0);
    check_r("surface value set", (int)r, r == 0 && ((volatile u32 *)a[2])[5] > 0);
    memcpy(text + 4, "TestKey", 8); r = io_call(conn, 12, 0, 0, text, 12, 0, 0, b, 256); check_r("surface value read", (int)r, r == 0 && same((u8 *)b, (const u8 *)"<string", 7));
    r = io_call(conn, 6, (u32[]){ 400 }, 1, 0, 0, 0, 0, c, sizeof c); check_r("no such surface", (int)r, r != 0);
    lcd = io_service("<dict><key>IOProviderClass</key><string>IOMobileFramebuffer</string></dict>");
    fb = lcd ? io_open(lcd, 0) : 0; check_r("screen service", (int)lcd, lcd && fb);
    r = io_call(fb, 8, 0, 0, 0, 0, v, 2, c, 0); check_r("screen size", (int)r, r == 0 && v[0] == 320 && v[1] == 480);
    r = io_call(fb, 3, (u32[]){ 0 }, 1, 0, 0, v, 1, c, 0); check_r("screen picture", (int)r, r == 0 && v[0] && v[0] != id);
    r = io_call(fb, 4, 0, 0, 0, 0, v, 1, c, 0); check_r("swap begun", (int)r, r == 0 && v[0]);
    swap[0] = v[0]; swap[1] = id; swap[6] = swap[36] = 320; swap[7] = swap[37] = 480; swap[46] = swap[47] = 1;
    r = io_call(fb, 5, 0, 0, swap, 216, 0, 0, c, 0); check_r("swap shown", (int)r, r == 0);
    /* the refresh signal */
    port = new_port(1);
    { u32 m[12] = { 0x80001413, 48, fb, 0, 0, 2867, 1, port, 0, 20u << 16, 0, 1 }, reply = trap(-26, 0, 0, 0, 0, 0);
      u32 k[20]; memcpy(k, m, 48); k[0] = 0x80001513; k[1] = 60; k[3] = reply; k[12] = 0; k[13] = 0; k[14] = 0; r = msg_(k, 3, 60, sizeof k, reply, 0); if (!r) r = k[8]; }
    check_r("signal port", (int)r, r == 0);
    r = io_call(fb, 9, (u32[]){ 0x1234, 0x5678 }, 2, 0, 0, 0, 0, c, 0); x = take_id(port, 500); y = take_id(port, 500);
    check_r("refresh signal", (int)x, r == 0 && x == 53 && y == 53);
    r = io_call(fb, 9, (u32[]){ 0, 0 }, 2, 0, 0, 0, 0, c, 0); check_r("signal off", (int)r, r == 0);
    for (x = 0; x < 3; x++) r = io_call(conn, 1, &id, 1, 0, 0, 0, 0, c, 0);
    y = io_call(conn, 1, &id, 1, 0, 0, 0, 0, c, 0); check_r("surface released", (int)r, r == 0 && y != 0);
}
/* A call with eleven words of arguments, passed as Apple's library does: seven in registers, the rest behind them on the stack. */
int svc_long(int n, const u32 *a);
__asm__(".text\n.arm\n.align 2\n_svc_long:\n push {r4-r8, lr}\n mov r8, #0x55\n sub sp, sp, #48\n mov r12, r0\n mov lr, r1\n"
        " add r4, lr, #28\n ldm r4, {r0-r3}\n add r4, sp, #28\n stm r4, {r0-r3}\n ldm lr, {r0-r6}\n svc #0x80\n"
        " rsbcs r0, r0, #0\n add sp, sp, #48\n pop {r4-r8, pc}\n");
static void long_calls(void)
{
    /* The two calls of the drawing library (see unix_syscall()). There is no Mali here: a shape is to be refused, and both have to come back. */
    int shape = sys(8, 0, 0, 0, 0, 0, 0, 0); check_r("a shape is left to the processor", shape, shape == 0);
    sys(11, 0, 0, 0, 0, 0, 0, 0); check_r("finishing the shapes comes back", 0, 1);
    static u32 cv[8]; u32 t0[2], t1[2]; int r, ms;
    /* cv, waiters, woken (flag 1: none in the kernel), signals, mutex, its two words, flags, seconds (two words), nanoseconds */
    u32 wait[11] = { (u32)cv, 0x100, 1, 0, 0, 0, 0, 0, 0, 0, 200000000 }, signal[11] = { (u32)cv, 0x100, 1, 0, 0, 0, 0, 0, 0, 0, 0 };
    t0[0] = (u32)S1(116, 1); t0[1] = sys_r1; r = svc_long(305, wait); t1[0] = (u32)S1(116, 1); t1[1] = sys_r1;   /* the time comes in r0 and r1 */ ms = (int)(t1[0] - t0[0]) * 1000 + ((int)t1[1] - (int)t0[1]) / 1000;
    check_r("wait ends by its time limit", r, r < 0 && (-r & 0xff) == 60); check_r("after 200 ms", ms, ms >= 190 && ms < 2000);
    r = svc_long(304, signal); check_r("signal before the wait", r, r == 2);
    wait[8] = 5; r = svc_long(305, wait); check_r("wait finds the signal", r, r == 0x101);
}
/* What a program is entitled to: this one is signed with a list of its own, process 1 has none. */
static void entitled(void)
{
    static char text[4096]; u32 service, conn, pid = (u32)S0(20), one = 1, r, i, found = 0;
    service = io_service("<dict><key>IOProviderClass</key><string>AppleMobileFileIntegrity</string></dict>");
    conn = service ? io_open(service, 0) : 0; check_r("entitlement service", (int)service, service && conn);
    r = io_call(conn, 0, &pid, 1, 0, 0, 0, 0, text, sizeof text);
    for (i = 0; i + 16 < sizeof text; i++) if (same((u8 *)text + i, (const u8 *)"starplus.test", 13)) found = 1;
    check_r("own entitlements", (int)r, r == 0 && found);
    memset(text, 0, sizeof text); r = io_call(conn, 0, &one, 1, 0, 0, 0, 0, text, sizeof text); check_r("no entitlements", (int)r, r == 0 && !text[0]);
    pid = 9999; r = io_call(conn, 0, &pid, 1, 0, 0, 0, 0, text, sizeof text); check_r("no such process", (int)r, r != 0);
}
__attribute__((used)) void start_c(void)
{
    int kq, r, id[2] = { 0, 0 };
    puts_("launchd checks\n");
    kq = S0(362); check_r("kqueue", kq, kq >= 0);
    ports(kq); children(kq); sessions(); sockets(kq); memory(); sandbox(); guarded(); syslog_text(); screen(); entitled(); long_calls();
    r = S1(50, "root"); check_r("setlogin", r, r == 0 || r == -1); (void)id;
    puts_(bad ? "SOME LAUNCHD CHECKS FAILED\n" : "ALL LAUNCHD CHECKS PASSED\n");
    exit_(bad);
}
__asm__(".text\n.arm\n.align 2\n.globl _start\n_start:\n sub sp, sp, #16\n bic sp, sp, #7\n mov r7, #0\n bl _start_c\n b .\n");
