/* Makes the root volume writable, changes files on it, and makes it read-only again.
   sim/check_disk.py then looks at the disk from outside. */
#include "sys.h"
static int bad;
static void check_r(const char *what, int r, int ok) { puts_(ok ? "  ok     " : "  FAILED "); puts_(what); puts_("\n"); if (!ok) { bad++; puts_("         result "); hex((u32)r); puts_("\n"); } }
#define PAGES 75
static u32 page[1024];
static void fill(u32 seed, u32 n) { u32 i; for (i = 0; i < 1024; i++) page[i] = seed ^ (n * 1024 + i) * 2654435761u; }
static int holds(u32 seed, u32 n) { u32 i; for (i = 0; i < 1024; i++) if (page[i] != (seed ^ (n * 1024 + i) * 2654435761u)) return 0; return 1; }
static int remount(int flags)
{
    static u32 args[16]; int i;
    for (i = 0; i < 16; i++) args[i] = 0;
    args[1] = args[2] = 0xFFFFFFFFu; args[3] = 0xFFFF; args[4] = 0xFFFFFFFFu;      /* uid, gid, mask, encoding: leave */
    return S4(167, "hfs", "/", 0x10000 | flags, args);
}
__attribute__((used)) void start_c(void)
{
    int fd, r, i, ok; static char c[8];
    puts_("write checks\n");
    r = S3(5, "/test/new", 0x601, 0644); check_r("read-only at first", r, r == -30);
    r = S3(5, "/dev/emmc0", 1, 0); check_r("the whole disk refuses writing", r, r < 0);
    r = S3(5, "/dev/emmc0p12", 1, 0); check_r("a partition refuses writing", r, r < 0);
    r = remount(0); check_r("the root volume becomes writable", r, r == 0);
    if (r) exit_(1);
    r = fd = S3(5, "/test/new", 0x602, 0644); check_r("a new file", r, r >= 0);
    for (i = 0, ok = 1; i < PAGES; i++) { fill(0x11112222, (u32)i); ok &= S3(4, fd, page, 4096) == 4096; }
    check_r("300 KB written", 0, ok);
    r = S1(95, fd); check_r("fsync", r, r == 0); S1(6, fd);
    r = S2(136, "/test/dir", 0755); check_r("a new folder", r, r == 0);
    r = S2(128, "/test/new", "/test/dir/moved"); check_r("rename", r, r == 0);
    r = fd = S3(5, "/test/old", 2, 0); ok = S3(4, fd, "NEW", 3) == 3; S1(6, fd); check_r("three bytes of an old file", r, r >= 0 && ok);
    r = fd = S3(5, "/test/small", 0x602, 0644);                                     /* pieces of every length and alignment */
    for (i = 1, ok = r >= 0; i <= 61; i++) { u32 k; u8 *p = (u8 *)page + i % 5; for (k = 0; k < (u32)i; k++) p[k] = (u8)(i * 7 + k);
        ok &= S3(4, fd, p, i) == i; for (k = 0; k < (u32)i; k++) ok &= p[k] == (u8)(i * 7 + k); }
    check_r("small pieces written, the program's memory unchanged", r, ok);
    sys(199, (u32)fd, 0, 0, 0, 0, 0, 0);                                            /* lseek to the start */
    for (i = 1, ok = r >= 0; i <= 61; i++) { u32 k; u8 *p = (u8 *)page + i % 3; p[i] = 0xEE; ok &= S3(3, fd, p, i) == i;
        for (k = 0; k < (u32)i; k++) ok &= p[k] == (u8)(i * 7 + k); ok &= p[i] == 0xEE; }
    check_r("small pieces read back", r, ok);
    r = S3(4, fd, 0x10, 100); check_r("writing from a bad address", r, r == -14);
    sys(199, (u32)fd, 0, 0, 0, 0, 0, 0); r = S3(3, fd, 0x10, 100); check_r("reading to a bad address", r, r == -14); S1(6, fd);
    {                                                                               /* a mapped file: read first, then changed; Cydia's list was lost that way */
        enum { MAPPED = 12 }; volatile u32 *m, *own; u32 k, round, sum = 0;
        r = fd = S3(5, "/test/mapped", 0x602, 0644);
        for (i = 0, ok = r >= 0; i < MAPPED; i++) { fill(0x33334444, (u32)i); ok &= S3(4, fd, page, 4096) == 4096; }
        S1(95, fd);
        m = mmap_(0, MAPPED * 4096, 3, 1, fd, 0); own = mmap_(0, 4096, 3, 2, fd, 0);
        check_r("a file is mapped twice", (int)m, ok && (u32)m < 0xFFFFF000u && (u32)own < 0xFFFFF000u);
        for (round = 1; round <= 3; round++) {
            for (k = 0; k < MAPPED * 1024; k++) sum += m[k];
            for (k = 0; k < MAPPED; k++) m[k * 1024 + round] = round * 1000 + k;
            r = S3(65, m, MAPPED * 4096, 0x10); check_r("its changes are sent to the disk", r, r == 0);
        }
        k = own[7]; own[7] = 0x55556666; ok = own[7] == 0x55556666 && k == m[7];
        r = S3(65, m, MAPPED * 4096, 0x12); check_r("and the pages are forgotten", r, r == 0 && sum != 1);
        S2(73, m, MAPPED * 4096); S1(6, fd);
        fd = S3(5, "/test/mapped", 0, 0); S3(92, fd, 48, 1);
        for (i = 0, r = 0; i < MAPPED; i++) {
            if (S3(3, fd, page, 4096) != 4096) r |= 1;
            for (round = 1; round <= 3; round++) { if (page[round] != round * 1000 + (u32)i) r |= 1 << round; page[round] = 0x33334444 ^ ((u32)i * 1024 + round) * 2654435761u; }
            if (!holds(0x33334444, (u32)i)) r |= 16;
        }
        check_r("what was changed in memory is on the disk", r, r == 0); check_r("a private change stays private", 0, ok);
        S1(6, fd); S2(73, own, 4096); S1(10, "/test/mapped");
    }
    r = S1(10, "/test/gone"); check_r("a file is deleted", r, r == 0);
    r = remount(1); check_r("read-only again", r, r == 0);
    r = S3(5, "/test/new", 0x601, 0644); check_r("writing is refused again", r, r == -30);
    fd = S3(5, "/test/dir/moved", 0, 0); S3(92, fd, 48, 1);                         /* F_NOCACHE */
    for (i = 0, ok = fd >= 0; i < PAGES; i++) ok &= S3(3, fd, page, 4096) == 4096 && holds(0x11112222, (u32)i);
    check_r("the file reads back", fd, ok); S1(6, fd);
    fd = S3(5, "/test/old", 0, 0); r = S3(3, fd, c, 7); check_r("the old file reads back", r, r == 7 && same((u8 *)c, (const u8 *)"NEW old", 7));
    puts_(bad ? "SOME WRITE CHECKS FAILED\n" : "ALL WRITE CHECKS PASSED\n");
    exit_(bad);
}
__asm__(".text\n.arm\n.align 2\n.globl _start\n_start:\n bic sp, sp, #7\n mov r7, #0\n bl _start_c\n b .\n");
