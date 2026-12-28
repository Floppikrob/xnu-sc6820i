
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
extern void convert(const uint8_t *, uint32_t, const uint8_t *, uint32_t, uint8_t *, uint32_t, uint32_t, uint32_t, uint32_t);
extern const float table[7][12];
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
static int cl(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }
/* as iOS does it */
static __attribute__((noinline)) void old(const uint8_t *y, uint32_t yr, const uint8_t *c, uint32_t cr, uint8_t *d, uint32_t dr, uint32_t w, uint32_t h, uint32_t k)
{
    static short T[9][256]; int i, j, o[3]; uint32_t x, v; const float *t = table[k];
    for (i = 0; i < 9; i++) for (j = 0; j < 256; j++) T[i][j] = (int) (j * t[i] + .5f);
    for (i = 0; i < 3; i++) o[i] = (int) (t[9 + i] * 255.f + .5f);
    for (v = 0; v < h; v++) for (x = 0; x < w; x++) { int Y = y[v * yr + x], b = c[v / 2 * cr + (x & ~1u)], r = c[v / 2 * cr + (x | 1)];
        for (i = 0; i < 3; i++) d[v * dr + x * 4 + 2 - i] = cl(T[i * 3][Y] + T[i * 3 + 1][b] + T[i * 3 + 2][r] + o[i]); d[v * dr + x * 4 + 3] = 255; }
}
int main(void)
{
    static uint8_t y[704 * 481], c[704 * 241], a[704 * 4 * 481], b[704 * 4 * 481]; uint32_t i, k, m, z, w, h; double t0, t1, t2;
    for (i = 0; i < sizeof y; i++) y[i] = rand(); for (i = 0; i < sizeof c; i++) c[i] = rand();
    for (k = 0; k < 7; k++) for (z = 0; z < 4; z++) { long sum = 0; w = z == 1 ? 638 : z == 2 ? 162 : 640; h = z == 3 ? 121 : 480;
        memset(a, 0x55, sizeof a); memset(b, 0x55, sizeof b); old(y, 704, c, 704, a, 2816, w, h, k); convert(y, 704, c, 704, b, 2816, w, h, k);
        for (m = i = 0; i < sizeof a; i++) { uint32_t e = abs(a[i] - b[i]); sum += e; if (e > m) m = e; }
        printf("kind %u, %ux%u: furthest %u, sum %ld\n", k, w, h, m, sum); }
    t0 = now(); for (i = 0; i < 30; i++) old(y, 704, c, 704, a, 2816, 640, 480, 1);
    t1 = now(); for (i = 0; i < 30; i++) convert(y, 704, c, 704, b, 2816, 640, 480, 1);
    t2 = now(); printf("640x480: %.2f ms -> %.2f ms\n", (t1 - t0) / 30, (t2 - t1) / 30); return 0;
}