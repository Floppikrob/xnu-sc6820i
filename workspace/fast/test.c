/* Runs on the phone: compares with the original code (given in a file) and measures. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
#include <sys/mman.h>
typedef uint32_t u32; typedef int32_t s32;
struct image { uint8_t *base; s32 row, pad[2], maxx, maxy; }; struct walk { struct image *img; u32 pad[7]; s32 x, dx, y, dy; };
typedef void (*samp)(struct walk *, u32, u32 *); typedef void (*comb)(u32 *, u32 *, u32 *, u32); typedef void (*tint)(u32 *, u32 *, u32, u32);
#define F(n) extern void n();
/* The iOS code changes r9, which this program expects to stay. */
static void *volatile real __attribute__((used));
__attribute__((naked)) static void keep9(void)
{ __asm__("push {r4, r9, r10, lr}\n movw r12, #:lower16:real\n movt r12, #:upper16:real\n ldr r12, [r12]\n blx r12\n pop {r4, r9, r10, pc}"); }
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e6 + t.tv_nsec / 1e3; }
static u32 pic[482 * 322], a[1024], b[1024], c1[1024], c2[1024];
static int diff(int n) { int i, k, m = 0; for (i = 0; i < n; i++) for (k = 0; k < 32; k += 8) { int d = abs((int)(a[i] >> k & 255) - (int)(b[i] >> k & 255)); if (d > m) m = d; } return m; }
static u32 pre(void) { u32 al = rand() % 4 ? rand() & 255 : 255, r = 0; int k; for (k = 0; k < 24; k += 8) r |= (rand() & 255) * al / 255 << k; return r | al << 24; }
#define OLD (real = x + at[k] + 1)
#define NEW (real = x + SIZE + at[k] + 1)
int main(int ac, char **av)
{
    setvbuf(stdout, 0, _IONBF, 0);
    FILE *f = fopen(av[1], "rb"); u32 at[7]; int i, k, t, worst;
    enum { SIZE = 0x80000 }; uint8_t *x = mmap(0, 2 * SIZE, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (!f || x == MAP_FAILED || fread(at, 4, 7, f) != 7 || fread(x, 1, 2 * SIZE, f) != 2 * SIZE) return 1;
    __builtin___clear_cache((char *)x, (char *)x + 2 * SIZE);
    for (i = 0; i < 482 * 322; i++) pic[i] = pre();
    static const char *name[] = { "bilinear", "bilinear opaque", "nearest", "nearest opaque", "over", "masked", "tinted" };
    for (k = 0; k < 7; k++) {
        void *old = (void *)keep9; int n; long many = 0; worst = 0;
        for (t = 0; t < 20000; t++) {
            struct image m = { (uint8_t *)pic, 482 * 4, { 0, 0 }, (s32)(((rand() % 480) + 1) << 16) - (rand() & 1), (s32)(((rand() % 320) + 1) << 16) - 1 };
            struct walk w = { &m, { 0 }, (rand() % 500 - 10) << 16 | (rand() & 1 ? rand() & 0xFFFF : 0x8000), rand() % 3 ? (rand() % 0x30000) - 0x8000 : 0x10000,
                              (rand() % 340 - 10) << 16 | (rand() & 1 ? rand() & 0xFFFF : 0x8000), rand() % 4 ? 0 : rand() % 0x20000 - 0x10000 };
            u32 col = rand() ^ rand() << 12; n = rand() % 480; memset(a, 0x55, sizeof a); memset(b, 0x55, sizeof b);
            if (k < 4) { OLD; ((samp)old)(&w, n, a); NEW; ((samp)old)(&w, n, b); }
            else { for (i = 0; i < n; i++) c1[i] = pre(), c2[i] = pre();
                int z; for (z = 0; z < 2; z++) { u32 *o = z ? b : a; if (z) NEW; else OLD; if (k == 6) ((tint)old)(o, c1, col, n); else ((comb)old)(o, c1, c2, n); } }
            i = diff(1024); if (i > worst) worst = i; if (i > 2 && many++ < 3) printf("  %s: %d off, n %d x %x dx %x y %x dy %x max %x %x\n", name[k], i, n, w.x, w.dx, w.y, w.dy, m.maxx, m.maxy);
        }
        printf("%s: largest difference %d, %ld bad", name[k], worst, many);
        for (t = 0; t < (k < 4 ? 3 : 1); t++) {
            struct image m = { (uint8_t *)pic, 482 * 4, { 0, 0 }, (320 << 16) - 1, (320 << 16) - 1 }; double d[2]; int j;
            for (j = 0; j < 2; j++) { void *g = old; if (j) NEW; else OLD; { double s = now();
                for (i = 0; i < 4800; i++) { struct walk w = { &m, { 0 }, 0x8000, t == 1 ? 0xD000 : 0x10000, (i % 318) << 16 | (t == 2 ? 0x8000 : 0xC000), 0 };
                    if (k < 4) ((samp)g)(&w, 320, a); else if (k == 6) ((tint)g)(a, pic + i % 318 * 482, 0xC0FFFFFF, 320); else ((comb)g)(a, pic + i % 318 * 482, pic + i % 300 * 482 + 700, 320); }
                d[j] = (now() - s) / 10; } }
            printf("; %s %.2f -> %.2f ms a screen", k >= 4 ? "" : t == 0 ? "shifted" : t == 1 ? "scaled" : "straight", d[0] / 1000, d[1] / 1000);
        }
        printf("\n");
    }
    return 0;
}
