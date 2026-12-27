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

#define SYS_lseek   199

static unsigned char sector[4096];
/* Reads a sector-aligned piece of a disk into sector[]. */
static int disk_read(const char *path, u32 offset, u32 length)
{
    int r, fd = sys(SYS_open, (u32)path, 0, 0, 0, 0, 0);

    if (fd < 0)
        return fd;
    /* the 64-bit offset takes two registers */
    r = sys(SYS_lseek, (u32)fd, offset, 0, 0, 0, 0);
    if (r >= 0)
        r = sys(SYS_read, (u32)fd, (u32)sector, length, 0, 0, 0);
    sys(SYS_close, (u32)fd, 0, 0, 0, 0, 0);
    return r;
}
static void storage_test(void)
{
    static const char *const names[] = { "/dev/remmc0p8", "/dev/remmc0p9", "/dev/remmc0p12" };
    int i, r = disk_read("/dev/remmc0", 512, 512);

    puts_("eMMC: ");
    if (r < 0) {
        puts_("error "); num(-r); puts_("\n");
        return;
    }
    puts_(sector[0] == 'E' && sector[1] == 'F' && sector[2] == 'I' ? "partition table ok\n" : "WRONG DATA\n");
    /* Android's ext4 volumes carry the magic number ef53 at byte 1080. */
    for (i = 0; i < 3; i++) {
        r = disk_read(names[i], 1024, 512);
        puts_(names[i]);
        if (r < 0) {
            puts_(" error "); num(-r); puts_("\n");
        } else
            puts_(sector[56] == 0x53 && sector[57] == 0xEF ? " ext4 ok\n" : " not ext4\n");
    }
    r = sys(SYS_open, (u32)"/dev/remmc0", 2, 0, 0, 0, 0);
    puts_(r < 0 ? "writing is refused: ok\n" : "WARNING: opened for writing\n");
}

/* ---- graphics ---- */
#include "sc6820i_ui.h"
#define FONT_ROW(c, y) font[(c) * 16 + (y)]
#define FONT_BIT(x) (0x80 >> (x))
typedef unsigned char u8;
#include "../loader/font.h"
#include "ui.c"

#define SYS_reboot          55
#define SYS_ioctl           54
#define SYS_gettimeofday    116

/* The compiler may ask for these; there is no library. */
__attribute__((used)) void *memset(void *to, int c, unsigned long n)
{
    volatile unsigned char *p = to;
    while (n--)
        *p++ = (unsigned char) c;
    return to;
}
__attribute__((used)) void *memcpy(void *to, const void *from, unsigned long n)
{
    volatile unsigned char *p = to;
    const unsigned char *q = from;
    while (n--)
        *p++ = *q++;
    return to;
}

static int fb, touch;

static u32 millis(void)
{
    static int first = -1;
    int tv[2] = { 0, 0 };
    /* any address will do: this call answers in r0 (seconds) and r1 (microseconds) */
    register u32 r0 __asm__("r0") = (u32)tv, r1 __asm__("r1") = 0, r12 __asm__("r12") = SYS_gettimeofday;

    __asm__ volatile("svc #0x80" : "+r"(r0), "+r"(r1), "+r"(r12) : : "cc", "memory");
    if (first < 0)
        first = (int)r0;
    return (r0 - (u32)first) * 1000 + udiv(r1, 1000, 0);
}
static int host_text(int what, char *to, int size)
{
    static const int name[4][2] = { { 1, 1 }, { 1, 2 }, { 6, 1 }, { 6, 5 } };   /* kern.ostype, osrelease, hw.machine, physmem */
    int mib[2] = { name[what][0], name[what][1] };
    u32 value = 0, n = what == 3 ? 4 : (u32)size - 1;

    if (sys(SYS_sysctl, (u32)mib, 2, what == 3 ? (u32)&value : (u32)to, (u32)&n, 0, 0) < 0)
        return -1;
    if (what == 3)
        put(put_num(to, value >> 20, 1), " MB");
    else
        to[n] = 0;
    return 0;
}
static int host_disk(u32 *to)
{
    int i, r = disk_read("/dev/remmc0", 1024, 4096);

    for (i = 0; r == 4096 && i < 1024; i++)
        to[i] = ((u32 *)(void *)sector)[i];
    return r;
}
static void host_restart(void) { sys(SYS_reboot, 0, 0, 0, 0, 0, 0); }
static void host_blit(int x, int y, int w, int h)
{
    struct sc_fb_blit b = { (u32)(px + y * W + x), W, (u32)x, (u32)y, (u32)w, (u32)h };

    sys(SYS_ioctl, (u32)fb, FBIOBLIT, (u32)&b, 0, 0, 0);
}
static void host_flip(void) { sys(SYS_ioctl, (u32)fb, FBIOFLIP, (u32)&late_flips, 0, 0, 0); }

/* 1: something to read */
static int wait_touch(u32 ms)
{
    u32 set = 1u << touch, rest;
    int tv[2];

    tv[0] = (int)udiv(ms, 1000, &rest);
    tv[1] = (int)(rest * 1000);
    return sys(SYS_select, (u32)touch + 1, (u32)&set, 0, 0, (u32)tv, 0) > 0;
}
/* Shows the kernel's text until the screen is touched. */
static void host_show_log(void)
{
    struct sc_touch_event e;

    sys(SYS_close, (u32)fb, 0, 0, 0, 0, 0);
    do
        if (sys(SYS_read, (u32)touch, (u32)&e, sizeof e, 0, 0, 0) != sizeof e)
            break;
    while (e.kind != TOUCH_UP && e.kind != TOUCH_KEY_UP);
    fb = sys(SYS_open, (u32)"/dev/fb0", 2, 0, 0, 0, 0);
}
static void ui_run(void)
{
    static struct sc_touch_event e[16];
    int i, n;

    touch = sys(SYS_open, (u32)"/dev/touch0", 0, 0, 0, 0, 0);
    fb = sys(SYS_open, (u32)"/dev/fb0", 2, 0, 0, 0, 0);
    if (touch < 0 || fb < 0) {
        puts_("graphics: touch "); num(touch); puts_(" screen "); num(fb); puts_("\n");
        if (fb >= 0)
            sys(SYS_close, (u32)fb, 0, 0, 0, 0, 0);
        return;
    }
    now_ms = millis();
    go(HOME);
    for (;;) {
        u32 wait = ui_tick(millis());

        present();
        while (wait_touch(wait)) {
            n = sys(SYS_read, (u32)touch, (u32)e, sizeof e, 0, 0, 0);
            if (n <= 0)
                break;
            for (i = 0; i < n / (int)sizeof e[0]; i++)
                ui_event(e[i].kind, e[i].id, e[i].x, e[i].y);
            wait = 0;
        }
    }
}

/* ---- programs listed in /etc/starplus.run ---- */
#define SYS_fork     2
#define SYS_mount    167
#define SYS_wait4    7
#define SYS_execve   59
#define SYS_dup2     90
#define SYS_kill     37
#define SYS_exit     1

static int fork_(void)
{
    register u32 r0 __asm__("r0") = 0, r1 __asm__("r1") = 0, r12 __asm__("r12") = SYS_fork;

    __asm__ volatile("svc #0x80\n rsbcs r0, r0, #0" : "+r"(r0), "+r"(r1), "+r"(r12) : : "cc", "memory");
    return (int)r0 >= 0 && r1 ? 0 : (int)r0;    /* r1 is 1 in the child */
}
/* One line: NAME=value words for the environment, then the program and its arguments. */
static int alive = -1;

/* Waits in small steps and keeps the watchdog away. */
static void rest(int ms)
{
    u32 from = millis();

    do {
        int tv[2] = { 0, 50000 };

        sys(SYS_select, 0, 0, 0, 0, (u32)tv, 0);
        if (alive >= 0)
            sys(SYS_ioctl, (u32)alive, FBIOALIVE, 0, 0, 0, 0);
    } while (millis() - from < (u32)ms);
}

static void run_line(char *s)
{
    char *arg[16], *env[16];
    int na = 0, ne = 0, pid, r = 0, st = 0;
    u32 from;

    puts_("\n$ "); puts_(s); puts_("\n");
    while (*s) {
        char *w = s;
        int eq = 0;

        while (*s && *s != ' ') {
            if (*s == '=')
                eq = 1;
            s++;
        }
        if (*s)
            *s++ = 0;
        if (!*w)
            continue;
        if (eq && !na) {
            if (ne < 15)
                env[ne++] = w;
        } else if (na < 15)
            arg[na++] = w;
    }
    arg[na] = env[ne] = 0;
    if (!na)
        return;
    pid = fork_();
    if (!pid) {
        r = sys(SYS_execve, (u32)arg[0], (u32)arg, (u32)env, 0, 0, 0);
        puts_("cannot start: error "); num(-r); puts_("\n");
        sys(SYS_exit, 127, 0, 0, 0, 0, 0);
    }
    if (pid < 0) {
        puts_("fork: error "); num(-pid); puts_("\n");
        return;
    }
    for (from = millis(); millis() - from < 25000;) {
        r = sys(SYS_wait4, (u32)pid, (u32)&st, 1, 0, 0, 0);      /* 1: do not wait */
        if (r)
            break;
        rest(50);
    }
    if (!r) {
        puts_("[still running after 25 s, stopped]\n");
        sys(SYS_kill, (u32)pid, 9, 0, 0, 0, 0);
        return;
    }
    if (r < 0) {
        puts_("[wait: error "); num(-r);
    } else if (st & 127) {
        puts_("[ended by signal "); num(st & 127);
    } else {
        puts_("[ended with code "); num(st >> 8 & 255);
    }
    puts_("]\n");
}
/* Changes on a volume that is already in use: services that were left out at first, and the time zone. */
#define SYS_unlink   10
#define SYS_symlink  57
#define SYS_readlink 58
#define SYS_rename   128
#define JOBS "/System/Library/LaunchDaemons"
static void set_up(void)
{
    static const char *const job[] = { "mediaserverd", "assetsd", "calaccessd", "mediaremoted", "vibrationmanagerd", "wifid" };
    static const char zone[] = "/private/var/db/timezone/localtime", old[] = "/usr/share/zoneinfo/US/Pacific";
    char from[96], to[96];
    const char *s;
    int i, n, k;

    for (i = 0; i < (int)(sizeof job / sizeof job[0]); i++) {
        const char *part[4] = { JOBS, ".apple/com.apple.", job[i], ".plist" }, *into[4] = { JOBS, "/com.apple.", job[i], ".plist" };

        for (n = k = 0; k < 4; k++)
            for (s = part[k]; *s; s++)
                from[n++] = *s;
        from[n] = 0;
        for (n = k = 0; k < 4; k++)
            for (s = into[k]; *s; s++)
                to[n++] = *s;
        to[n] = 0;
        n = sys(SYS_rename, (u32)from, (u32)to, 0, 0, 0, 0);
        if (n >= 0) {
            puts_("now started: "); puts_(job[i]); puts_("\n");
        }
    }
    n = sys(SYS_readlink, (u32)zone, (u32)to, sizeof to, 0, 0, 0);
    if (n != (int)sizeof old - 1)
        return;
    for (i = 0; i < n; i++)
        if (to[i] != old[i])
            return;
    sys(SYS_unlink, (u32)zone, 0, 0, 0, 0, 0);
    sys(SYS_symlink, (u32)"/usr/share/zoneinfo/Europe/Kiev", (u32)zone, 0, 0, 0, 0);
}

/*
 * Files that travel behind this program in its own file, put there by tools/pack.py: they are laid out in the volume
 * once. The last 16 bytes of the file say where the pack begins and give its number.
 */
#define SYS_chmod    15
#define SYS_chown    16
#define SYS_mkdir    136
#define SYS_sync     36
enum { PACK_END, PACK_FOLDER, PACK_FILE, PACK_LINK, PACK_REMOVE };
static int read_all(int fd, void *to, u32 n)
{
    char *p = to;
    int r;

    for (; n; p += r, n -= (u32)r)
        if ((r = sys(SYS_read, (u32)fd, (u32)p, n, 0, 0, 0)) <= 0)
            return 0;
    return 1;
}
static int unpack(int fd)
{
    static char path[1024], target[1024];
    static u32 piece[16384];
    u32 h[6], left, n;                              /* kind, mode, owner, group, length, length of the path */
    int out, r, files = 0, bad = 0;

    while (read_all(fd, h, sizeof h) && h[0] != PACK_END) {
        if (h[0] > PACK_REMOVE || h[5] >= sizeof path || !read_all(fd, path, (h[5] + 3) & ~3u))
            return -1;
        path[h[5]] = 0;
        if (alive >= 0)
            sys(SYS_ioctl, (u32)alive, FBIOALIVE, 0, 0, 0, 0);
        r = 0;
        if (h[0] == PACK_FOLDER) {
            if (sys(SYS_mkdir, (u32)path, h[1] & 0777, 0, 0, 0, 0) >= 0) {
                r = sys(SYS_chown, (u32)path, h[2], h[3], 0, 0, 0);
                sys(SYS_chmod, (u32)path, h[1], 0, 0, 0, 0);
            }
        } else if (h[0] == PACK_REMOVE) {
            sys(SYS_unlink, (u32)path, 0, 0, 0, 0, 0);
        } else if (h[0] == PACK_LINK) {
            if (h[4] >= sizeof target || !read_all(fd, target, (h[4] + 3) & ~3u))
                return -1;
            target[h[4]] = 0;
            sys(SYS_unlink, (u32)path, 0, 0, 0, 0, 0);
            r = sys(SYS_symlink, (u32)target, (u32)path, 0, 0, 0, 0);
        } else {
            sys(SYS_unlink, (u32)path, 0, 0, 0, 0, 0);
            r = out = sys(SYS_open, (u32)path, 0x601, 0600, 0, 0, 0);       /* write, make, empty */
            for (left = (h[4] + 3) & ~3u; left; left -= n, h[4] -= h[4] < n ? h[4] : n) {
                n = left < sizeof piece ? left : sizeof piece;
                if (!read_all(fd, piece, n))
                    return -1;
                if (r >= 0 && h[4]) {
                    u32 want = h[4] < n ? h[4] : n;

                    r = sys(SYS_write, (u32)out, (u32)piece, want, 0, 0, 0);
                    r = r >= 0 && (u32)r != want ? -28 : r;
                }
            }
            if (out >= 0) {
                sys(SYS_close, (u32)out, 0, 0, 0, 0, 0);
                sys(SYS_chown, (u32)path, h[2], h[3], 0, 0, 0);
                sys(SYS_chmod, (u32)path, h[1], 0, 0, 0, 0);                /* last: the owner's change takes the s bits */
            }
        }
        if (r < 0 && bad++ < 10) {
            puts_("pack: "); puts_(path); puts_(" error "); num(-r); puts_("\n");
        }
        files++;
    }
    puts_("pack: "); num(files); puts_(" entries, "); num(bad); puts_(" bad\n");
    return bad ? -1 : 0;
}
/*
 * The second volume, /dev/ios1, becomes /private/var. The first time it takes over what the first volume has there;
 * that copy stays, hidden under the new one. Until everything has been copied the old folder remains in use.
 */
#define SYS_unmount      159
#define SYS_utimes       138
#define SYS_lstat64      340
#define SYS_getdirent64  344
static char copy_from[1024], copy_to[1024];
static int copied, copy_bad;

static void copy_failed(int r)
{
    if (copy_bad++ < 10) {
        puts_("data: "); puts_(copy_from); puts_(" error "); num(-r); puts_("\n");
    }
}

static int copy_name(char *path, int at, const char *name)
{
    int n = 0;

    while (name[n])
        n++;
    if (at + 1 + n >= 1024)
        return -1;
    path[at++] = '/';
    while (*name)
        path[at++] = *name++;
    path[at] = 0;
    return at;
}

/* Copies what copy_from names, a folder with all that is in it. a and b are the lengths of both paths. */
static void copy_tree(int a, int b)
{
    static char target[1024];
    static u32 piece[16384];
    u32 st[40], when[4], buf[1024];                 /* mode at 4, owner at 16, group at 20, read and changed at 28 and 36 */
    int r, in, out, n, k;
    u32 kind;

    if ((r = sys(SYS_lstat64, (u32)copy_from, (u32)st, 0, 0, 0, 0)) < 0) {
        copy_failed(r);
        return;
    }
    if (alive >= 0)
        sys(SYS_ioctl, (u32)alive, FBIOALIVE, 0, 0, 0, 0);
    kind = st[1] & 0170000;
    if (kind == 0120000) {
        n = sys(SYS_readlink, (u32)copy_from, (u32)target, sizeof target - 1, 0, 0, 0);
        if (n < 0) {
            copy_failed(n);
            return;
        }
        target[n] = 0;
        sys(SYS_unlink, (u32)copy_to, 0, 0, 0, 0, 0);
        if ((r = sys(SYS_symlink, (u32)target, (u32)copy_to, 0, 0, 0, 0)) < 0)
            copy_failed(r);
        copied++;
        return;
    }
    if (kind != 0040000 && kind != 0100000)         /* sockets and the like are made anew by their owners */
        return;
    if ((in = sys(SYS_open, (u32)copy_from, 0, 0, 0, 0, 0)) < 0) {
        copy_failed(in);
        return;
    }
    if (kind == 0040000) {
        long long base = 0;

        r = sys(SYS_mkdir, (u32)copy_to, 0700, 0, 0, 0, 0);
        if (r < 0 && r != -17)                      /* 17: it is there */
            copy_failed(r);
        while ((n = sys(SYS_getdirent64, (u32)in, (u32)buf, sizeof buf, (u32)&base, 0, 0)) > 0)
            for (k = 0; k < n; ) {
                unsigned char *e = (unsigned char *)buf + k;    /* length of the entry at 16, name at 21 */
                char *name = (char *)e + 21;
                int c, d;

                k += e[16] | e[17] << 8;
                if (!(e[16] | e[17]))
                    break;
                if (name[0] == '.' && (!name[1] || (name[1] == '.' && !name[2])))
                    continue;
                c = copy_name(copy_from, a, name);
                d = copy_name(copy_to, b, name);
                if (c > 0 && d > 0)
                    copy_tree(c, d);
                else
                    copy_failed(-63);
                copy_from[a] = copy_to[b] = 0;
            }
        if (n < 0)
            copy_failed(n);
    } else {
        sys(SYS_unlink, (u32)copy_to, 0, 0, 0, 0, 0);
        if ((out = sys(SYS_open, (u32)copy_to, 0x601, 0600, 0, 0, 0)) < 0) {
            copy_failed(out);
        } else {
            while ((n = sys(SYS_read, (u32)in, (u32)piece, sizeof piece, 0, 0, 0)) > 0) {
                r = sys(SYS_write, (u32)out, (u32)piece, (u32)n, 0, 0, 0);
                if (r != n) {
                    copy_failed(r < 0 ? r : -28);
                    break;
                }
                if (alive >= 0)
                    sys(SYS_ioctl, (u32)alive, FBIOALIVE, 0, 0, 0, 0);
            }
            if (n < 0)
                copy_failed(n);
            sys(SYS_close, (u32)out, 0, 0, 0, 0, 0);
        }
    }
    sys(SYS_close, (u32)in, 0, 0, 0, 0, 0);
    if ((r = sys(SYS_chown, (u32)copy_to, st[4], st[5], 0, 0, 0)) < 0 || (r = sys(SYS_chmod, (u32)copy_to, st[1] & 07777, 0, 0, 0, 0)) < 0)
        copy_failed(r);
    when[0] = st[7]; when[1] = 0; when[2] = st[9]; when[3] = 0;
    sys(SYS_utimes, (u32)copy_to, (u32)when, 0, 0, 0, 0);
    copied++;
}

static void data_volume(void)
{
    static const char old[] = "/private/var", new[] = "/private/newvar", mark[] = "/private/newvar/.starplus", done[] = "/private/var/.starplus";
    static char fsck[] = "/sbin/fsck_hfs -y /dev/rios1";
    static u32 hfs[16];
    u32 from = millis();
    int r, i, fresh = 0, fd = sys(SYS_open, (u32)"/dev/rios1", 0, 0, 0, 0, 0);

    if (fd < 0)
        return;
    sys(SYS_close, (u32)fd, 0, 0, 0, 0, 0);
    run_line(fsck);
    hfs[0] = (u32)"/dev/ios1";
    sys(SYS_mkdir, (u32)new, 0755, 0, 0, 0, 0);
    if ((r = sys(SYS_mount, (u32)"hfs", (u32)new, 0, (u32)hfs, 0, 0)) < 0) {
        puts_("data: cannot be mounted: error "); num(-r); puts_("\n");
        return;
    }
    fd = sys(SYS_open, (u32)mark, 0, 0, 0, 0, 0);
    if (fd < 0) {
        for (i = 0; (copy_from[i] = old[i]); i++) ;
        for (i = 0; (copy_to[i] = new[i]); i++) ;
        copy_tree(sizeof old - 1, sizeof new - 1);
        puts_("data: "); num(copied); puts_(" things copied, "); num(copy_bad); puts_(" bad, "); num((int)(millis() - from)); puts_(" ms\n");
        fresh = !copy_bad;
    } else
        sys(SYS_close, (u32)fd, 0, 0, 0, 0, 0);
    if ((r = sys(SYS_unmount, (u32)new, 0, 0, 0, 0, 0)) < 0) {
        puts_("data: cannot be unmounted: error "); num(-r); puts_("\n");
        return;
    }
    if (fd < 0 && !fresh) {
        puts_("DATA VOLUME NOT USED\n");
        return;
    }
    if ((r = sys(SYS_mount, (u32)"hfs", (u32)old, 0, (u32)hfs, 0, 0)) < 0) {
        puts_("data: not mounted: error "); num(-r); puts_("\n");
        return;
    }
    if (fresh) {                                    /* only now: everything written has reached the disk without an error */
        fd = sys(SYS_open, (u32)done, 0x601, 0644, 0, 0, 0);
        if (fd >= 0)
            sys(SYS_close, (u32)fd, 0, 0, 0, 0, 0);
        sys(SYS_sync, 0, 0, 0, 0, 0, 0);
    }
    puts_("DATA VOLUME IN USE after "); num((int)(millis() - from)); puts_(" ms\n");
}

static void unpack_once(void)
{
    static char mark[] = "/private/var/db/starplus.pack";
    u32 end[4], had = 0, from;
    int size, r, fd = sys(SYS_open, (u32)"/sbin/launchd", 0, 0, 0, 0, 0);

    if (fd < 0)
        return;
    size = sys(SYS_lseek, (u32)fd, 0, 0, 2, 0, 0);
    if (size > 16 && sys(SYS_lseek, (u32)fd, (u32)size - 16, 0, 0, 0, 0) >= 0 && read_all(fd, end, sizeof end)
        && end[0] == 0x52415453 && end[1] == 0x4B434150 && end[2] < (u32)size) {       /* STARPACK */
        r = sys(SYS_open, (u32)mark, 0, 0, 0, 0, 0);
        if (r >= 0) {
            read_all(r, &had, 4);
            sys(SYS_close, (u32)r, 0, 0, 0, 0, 0);
        }
        if (had == end[3]) {
            puts_("pack: already laid out\n");
        } else {
            from = millis();
            sys(SYS_lseek, (u32)fd, end[2], 0, 0, 0, 0);
            if (!unpack(fd)) {
                sys(SYS_sync, 0, 0, 0, 0, 0, 0);
                r = sys(SYS_open, (u32)mark, 0x601, 0644, 0, 0, 0);
                if (r >= 0) {
                    sys(SYS_write, (u32)r, (u32)&end[3], 4, 0, 0, 0);
                    sys(SYS_close, (u32)r, 0, 0, 0, 0, 0);
                }
                puts_("PACK LAID OUT in "); num((int)(millis() - from)); puts_(" ms\n");
            } else
                puts_("PACK FAILED\n");
        }
    }
    sys(SYS_close, (u32)fd, 0, 0, 0, 0, 0);
}

/* Another program takes this one's place, with the volume writable. A child stays and keeps the loader's
   watchdog away, and restarts the phone in the proper way should nobody else do so. */
static void hand_over(char *path)
{
    static char *arg[2], *env[1];
    static u32 hfs[16];
    int i, r;

    arg[0] = path;
    puts_("\n*** "); puts_(path); puts_(" becomes process "); num(sys(SYS_getpid, 0, 0, 0, 0, 0, 0)); puts_(" ***\n");
    hfs[1] = hfs[2] = hfs[4] = 0xFFFFFFFFu;         /* owner, group and encoding stay as they are */
    hfs[3] = 0xFFFF;
    /* Repairs the volume when it was not closed properly, and lets the kernel read it anew. */
    {
        static char fsck[] = "/sbin/fsck_hfs -y /dev/rios0";

        run_line(fsck);
        r = sys(SYS_mount, (u32)"hfs", (u32)"/", 0x10000 | 0x40000 | 1, (u32)hfs, 0, 0);
        if (r < 0) {
            puts_("reading it anew: error "); num(-r); puts_("\n");
        }
    }
    r = sys(SYS_mount, (u32)"hfs", (u32)"/", 0x10000, (u32)hfs, 0, 0);
    if (r < 0) {
        puts_("the volume stays read-only: error "); num(-r); puts_("\n");
    }
    set_up();
    data_volume();
    unpack_once();
    if (!fork_()) {
        for (i = 3; i < 32; i++)
            if (i != alive)
                sys(SYS_close, (u32)i, 0, 0, 0, 0, 0);
        rest(3 * 3600 * 1000);                      /* the kernel ends a run much earlier, see kern.stay; this is only for a kernel that forgets */
        host_restart();
        sys(SYS_exit, 0, 0, 0, 0, 0, 0);
    }
    for (i = 3; i < 32; i++)
        sys(SYS_close, (u32)i, 0, 0, 0, 0, 0);
    r = sys(SYS_execve, (u32)path, (u32)arg, (u32)env, 0, 0, 0);
    puts_("cannot start: error "); num(-r); puts_("\n");
}

/* The same program as a service of launchd: reads its own list and then shows the graphics. */
static const char *list_name = "/etc/starplus.run";
static void run_list(void)
{
    static char list[2048];
    int i, from = 0, n, fd = sys(SYS_open, (u32)list_name, 0, 0, 0, 0, 0);

    if (fd < 0)
        return;
    n = sys(SYS_read, (u32)fd, (u32)list, sizeof list - 1, 0, 0, 0);
    sys(SYS_close, (u32)fd, 0, 0, 0, 0, 0);
    for (i = 0; i < 3; i++)
        if (i != console)
            sys(SYS_dup2, (u32)console, (u32)i, 0, 0, 0, 0);
    /* only now: dup2 would close it when it is 1 or 2 */
    alive = sys(SYS_open, (u32)"/dev/alive", 2, 0, 0, 0, 0);
    for (i = 0; i < n; i++)
        if (list[i] == '\n') {
            list[i] = 0;
            if (list[from] == '@') {            /* @20: time to read the screen */
                int s = 0, k;

                for (k = from + 1; list[k]; k++)
                    s = s * 10 + list[k] - '0';
                puts_("\nnext in "); num(s); puts_(" s\n");
                rest(s * 1000);
            } else if (list[from] == '=')          /* =/sbin/launchd.apple: becomes process 1 */
                hand_over(list + from + 1);
            else if (list[from] && list[from] != '#')
                run_line(list + from);
            from = i + 1;
        }
    if (alive >= 0)
        sys(SYS_close, (u32)alive, 0, 0, 0, 0, 0);
}

__attribute__((used)) void start_c(void)
{
    static char buf[512];
    int fd, n, t;

    console = sys(SYS_open, (u32)"/dev/console", 2, 0, 0, 0, 0);
    if (console < 0)        /* no way to print: stop where the kernel reports it */
        *(volatile int *)4 = console;

    if (sys(SYS_getpid, 0, 0, 0, 0, 0, 0) != 1) {
        puts_("\n*** THE STAR PLUS SERVICE IS RUNNING, pid "); num(sys(SYS_getpid, 0, 0, 0, 0, 0, 0)); puts_(" ***\n");
        list_name = "/etc/starplus.service";
        run_list();
        ui_run();
        sys(SYS_exit, 1, 0, 0, 0, 0, 0);
    }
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

    storage_test();
    run_list();
    puts_("clock: "); num((int)millis()); puts_(" ms\ngraphics start in 5 s\n");
    {
        int tv[2] = { 5, 0 };
        sys(SYS_select, 0, 0, 0, 0, (u32)tv, 0);
    }
    puts_("clock: "); num((int)millis()); puts_(" ms\n");
    ui_run();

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
