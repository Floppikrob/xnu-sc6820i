/* The renderer's way from light and colour (4:2:0) to dots, in place of its own that looks every dot up in tables. */
#include <arm_neon.h>
#include <stdint.h>
#define ROUND 5
static inline __attribute__((always_inline)) void line(const uint8_t *y, uint8_t *d, int16x8x2_t r, int16x8x2_t g, int16x8x2_t b, uint8x8_t k)
{
    /* light in 32nds: k is in 128ths */
    uint8x16_t l = vld1q_u8(y);
    int16x8_t p = vreinterpretq_s16_u16(vshrq_n_u16(vmull_u8(vget_low_u8(l), k), 2)), q = vreinterpretq_s16_u16(vshrq_n_u16(vmull_u8(vget_high_u8(l), k), 2));
    uint8x8x4_t o;

    o.val[3] = vdup_n_u8(255);
    o.val[0] = vqrshrun_n_s16(vaddq_s16(p, b.val[0]), ROUND);
    o.val[1] = vqrshrun_n_s16(vaddq_s16(p, g.val[0]), ROUND);
    o.val[2] = vqrshrun_n_s16(vaddq_s16(p, r.val[0]), ROUND);
    vst4_u8(d, o);
    o.val[0] = vqrshrun_n_s16(vaddq_s16(q, b.val[1]), ROUND);
    o.val[1] = vqrshrun_n_s16(vaddq_s16(q, g.val[1]), ROUND);
    o.val[2] = vqrshrun_n_s16(vaddq_s16(q, r.val[1]), ROUND);
    vst4_u8(d + 32, o);
}

__attribute__((section(".text.first"))) void convert(const uint8_t *y, uint32_t yrow, const uint8_t *c, uint32_t crow, uint8_t *d, uint32_t drow, uint32_t w, uint32_t h, uint32_t kind)
{
    extern const float table[7][12] __attribute__((visibility("hidden")));
    uint32_t i, x, v;
    int16_t k[8], o[3];
    uint8x8_t ky;

    if (kind > 6 || w < 16)
        return;
    for (i = 0; i < 3; i++) {
        const float *t = table[kind];

        /* colour is multiplied as colour * 128 * k * 2 / 65536: k = 8192 is one in 32nds */
        k[i] = (int16_t) (t[i * 3 + 1] * 8192.0f + (t[i * 3 + 1] < 0 ? -0.5f : 0.5f));
        k[4 + i] = (int16_t) (t[i * 3 + 2] * 8192.0f + (t[i * 3 + 2] < 0 ? -0.5f : 0.5f));
        o[i] = (int16_t) (t[9 + i] * (255.0f * 32));
    }
    ky = vdup_n_u8((uint8_t) (table[kind][0] * 128.0f + 0.5f));
    {
        const int16x4_t kb = vld1_s16(k), kr = vld1_s16(k + 4);
        const int16x8_t or_ = vdupq_n_s16(o[0]), og = vdupq_n_s16(o[1]), ob = vdupq_n_s16(o[2]);

        for (v = 0; v < h; v += 2) {
            const uint32_t ymore = v + 1 < h ? yrow : 0, dmore = v + 1 < h ? drow : 0;
            const uint8_t *yy = y + v * yrow, *cc = c + v / 2 * crow;
            uint8_t *dd = d + v * drow;

            for (x = 0; x < w; x += 16) {
                uint32_t at = x + 16 <= w ? x : w - 16 & ~1u;
                uint8x8x2_t two;
                int16x8_t cb, cr, r, g, b;
                int16x8x2_t r2, g2, b2;

                __builtin_prefetch(yy + at + 96);
                __builtin_prefetch(yy + at + ymore + 96);
                __builtin_prefetch(cc + at + 96);
                two = vld2_u8(cc + at);
                cb = vreinterpretq_s16_u16(vshll_n_u8(two.val[0], 7));
                cr = vreinterpretq_s16_u16(vshll_n_u8(two.val[1], 7));
                r = vaddq_s16(vaddq_s16(vqdmulhq_lane_s16(cb, kb, 0), vqdmulhq_lane_s16(cr, kr, 0)), or_);
                g = vaddq_s16(vaddq_s16(vqdmulhq_lane_s16(cb, kb, 1), vqdmulhq_lane_s16(cr, kr, 1)), og);
                b = vaddq_s16(vaddq_s16(vqdmulhq_lane_s16(cb, kb, 2), vqdmulhq_lane_s16(cr, kr, 2)), ob);
                r2 = vzipq_s16(r, r);
                g2 = vzipq_s16(g, g);
                b2 = vzipq_s16(b, b);
                line(yy + at, dd + at * 4, r2, g2, b2, ky);
                line(yy + at + ymore, dd + at * 4 + dmore, r2, g2, b2, ky);
            }
        }
    }
}
