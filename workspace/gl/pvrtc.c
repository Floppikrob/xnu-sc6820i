/* PVRTC: the packed pictures of iPhone programs. The Mali cannot read them, so they are unpacked here. */
#include "gl.h"
extern void *malloc(u32); extern void free(void *);

static u32 place(u32 x, u32 y, u32 w, u32 h)            /* blocks lie in twisted order */
{
    u32 m = w < h ? w : h, r = 0, b = 1, d = 1, rest = w < h ? y : x, n = 0;

    for (; b < m; b <<= 1, d <<= 2, n++) { if (y & b) r |= d; if (x & b) r |= d << 1; }
    return r | (rest >> n) << 2 * n;
}
static void colours(u32 c, int *a, int *b)              /* five bits of each colour, four of alpha */
{
    if (c & 0x8000) { a[0] = c >> 10 & 31; a[1] = c >> 5 & 31; a[2] = (c & 0x1E) | (c >> 4 & 1); a[3] = 15; }
    else { a[0] = (c >> 7 & 0x1E) | (c >> 11 & 1); a[1] = (c >> 3 & 0x1E) | (c >> 7 & 1); a[2] = (c << 1 & 0x1C) | (c >> 2 & 3); a[3] = c >> 11 & 0xE; }
    c >>= 16;
    if (c & 0x8000) { b[0] = c >> 10 & 31; b[1] = c >> 5 & 31; b[2] = c & 31; b[3] = 15; }
    else { b[0] = (c >> 7 & 0x1E) | (c >> 11 & 1); b[1] = (c >> 3 & 0x1E) | (c >> 7 & 1); b[2] = (c << 1 & 0x1E) | (c >> 3 & 1); b[3] = c >> 11 & 0xE; }
}
/* small: 2 bits a dot. Gives red, green, blue, alpha. */
int gl_unpack(const u32 *in, u32 width, u32 height, int small, u8 *out)
{
    static const u8 real[4] = { 0, 3, 5, 8 };
    u32 bs = small ? 8 : 4, W = width < bs * 2 ? bs * 2 : width, H = height < 8 ? 8 : height, bw = W / bs, bh = H / 4, x, y, i, j;
    u8 *val = malloc(W * H), *mode = malloc(bw * bh); int (*col)[2][4] = malloc(bw * bh * sizeof *col);

    if (!val || !mode || !col) { free(val); free(mode); free(col); return 0; }
    for (y = 0; y < bh; y++) for (x = 0; x < bw; x++) {
        const u32 *b = in + 2 * place(x, y, bw, bh); u32 m = b[0], k = b[1] & 1;

        colours(b[1], col[y * bw + x][0], col[y * bw + x][1]);
        if (small && k) {
            if (m & 1) { k = m >> 20 & 1 ? 3 : 2; m = (m & ~(1u << 20)) | (m >> 21 & 1) << 20; }
            m = (m & ~1u) | (m >> 1 & 1);
        }
        mode[y * bw + x] = k;
        for (j = 0; j < 4; j++) for (i = 0; i < bs; i++) {
            u8 *v = val + (y * 4 + j) * W + x * bs + i;

            if (!small) *v = m & 3, m >>= 2;
            else if (!k) *v = m & 1 ? 3 : 0, m >>= 1;
            else if (!((i ^ j) & 1)) *v = m & 3, m >>= 2;
            else *v = 0;
        }
    }
    for (y = 0; y < height; y++) for (x = 0; x < width; x++, out += 4) {
        u32 px = (x + W - bs / 2) & (W - 1), py = (y + H - 2) & (H - 1), bx = px / bs, by = py / 4, bx1 = (bx + 1) % bw, by1 = (by + 1) % bh;
        int fx = px & (bs - 1), fy = py & 3, *P[4][2], c, m, clear = 0, k = mode[y / 4 * bw + x / bs], n = bs;

#define V(X, Y) real[val[((Y) & (H - 1)) * W + ((X) & (W - 1))]]
        for (c = 0; c < 2; c++) {
            P[0][c] = col[by * bw + bx][c]; P[1][c] = col[by * bw + bx1][c]; P[2][c] = col[by1 * bw + bx][c]; P[3][c] = col[by1 * bw + bx1][c];
        }
        if (!small) { m = val[y * W + x]; if (k) { clear = m == 2; m = m == 0 ? 0 : m == 3 ? 8 : 4; } else m = real[m]; }
        else if (!k || !((x ^ y) & 1)) m = V(x, y);
        else if (k == 1) m = (V(x, y - 1) + V(x, y + 1) + V(x - 1, y) + V(x + 1, y) + 2) / 4;
        else if (k == 2) m = (V(x - 1, y) + V(x + 1, y) + 1) / 2;
        else m = (V(x, y - 1) + V(x, y + 1) + 1) / 2;
        for (c = 0; c < 4; c++) {
            int a[2], q;

            for (q = 0; q < 2; q++) {
                int s = (P[0][q][c] * (n - fx) + P[1][q][c] * fx) * (4 - fy) + (P[2][q][c] * (n - fx) + P[3][q][c] * fx) * fy;
                if (small) s = c < 3 ? (s >> 2) + (s >> 7) : (s >> 1) + (s >> 5); else s = c < 3 ? (s >> 1) + (s >> 6) : s + (s >> 4);
                a[q] = s;
            }
            q = (a[0] * (8 - m) + a[1] * m) >> 3; out[c] = q > 255 ? 255 : q;
        }
        if (clear) out[3] = 0;
    }
    free(val); free(mode); free(col);
    return 1;
}
