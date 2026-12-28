/* Faster versions of what the iOS 6 software renderer spends its time on, for a Cortex-A5 with NEON. */
#include <arm_neon.h>
#include <stdint.h>
typedef uint32_t u32; typedef int32_t s32;
struct image { const uint8_t *base; s32 row, pad[2], maxx, maxy; };
struct walk { const struct image *img; u32 pad[7]; s32 x, dx, y, dy; };
#define IN static inline __attribute__((always_inline))
IN s32 clampi(s32 v, s32 m) { if (v < 0) v = 0; return v >= m ? m : v; }
/* a + (b - a) * f / 256, exact in 16 bits */
IN uint8x8_t mix(uint8x8_t a, uint8x8_t b, uint16x8_t f)
{ return vshrn_n_u16(vmlaq_u16(vshll_n_u8(a, 8), vsubl_u8(b, a), f), 8); }
IN uint8x16_t mixq(uint8x16_t a, uint8x16_t b, uint16x8_t f)
{ return vcombine_u8(mix(vget_low_u8(a), vget_low_u8(b), f), mix(vget_high_u8(a), vget_high_u8(b), f)); }
static __attribute__((noinline)) u32 one(const struct image *m, s32 x, s32 y)
{
    s32 y0 = clampi(y, m->maxy), y1 = clampi(y + 0x10000, m->maxy), x0 = clampi(x, m->maxx), x1 = clampi(x + 0x10000, m->maxx);
    const u32 *p = (const u32 *)(m->base + (y0 >> 16) * m->row), *q = (const u32 *)(m->base + (y1 >> 16) * m->row);
    uint32x2_t a = vdup_n_u32(p[x0 >> 16]), b = vdup_n_u32(q[x0 >> 16]);
    a = vld1_lane_u32(p + (x1 >> 16), a, 1); b = vld1_lane_u32(q + (x1 >> 16), b, 1);
    uint8x8_t v = mix(vreinterpret_u8_u32(a), vreinterpret_u8_u32(b), vdupq_n_u16(y0 >> 8 & 255));
    v = mix(v, vreinterpret_u8_u32(vdup_lane_u32(vreinterpret_u32_u8(v), 1)), vdupq_n_u16(x0 >> 8 & 255));
    return vget_lane_u32(vreinterpret_u32_u8(v), 0);
}
static __attribute__((noinline)) void bilinear(const struct walk *s, u32 n, u32 *to, u32 set)
{
    const struct image *m = s->img; s32 x = s->x - 0x8000, y = s->y - 0x8000, dx = s->dx, dy = s->dy, last = m->maxx - 0x10000;
    if (dy) { for (; n; n--, x += dx, y += dy) *to++ = one(m, x, y) | set; return; }
    s32 y0 = clampi(y, m->maxy), y1 = clampi(y + 0x10000, m->maxy);
    const u32 *p = (const u32 *)(m->base + (y0 >> 16) * m->row), *q = (const u32 *)(m->base + (y1 >> 16) * m->row);
    u32 fy = y0 >> 8 & 255; uint16x8_t vy = vdupq_n_u16(fy); uint32x4_t vs = vdupq_n_u32(set);
    while (n) {
        if (x < 0 || x > last) { *to++ = one(m, x, y) | set; x += dx; n--; continue; }
        if (dx == 0x10000) {
            u32 k = (u32)(last - x) / 0x10000 + 1, fx = x >> 8 & 255, i = x >> 16; uint16x8_t vx = vdupq_n_u16(fx);
            if (k > n) k = n;
            n -= k; x += (s32)(k << 16);
            for (; k >= 4; k -= 4, i += 4, to += 4) {
                uint8x16_t a = vreinterpretq_u8_u32(vld1q_u32(p + i));
                __builtin_prefetch(p + i + 32);
                if (fy) a = mixq(a, vreinterpretq_u8_u32(vld1q_u32(q + i)), vy);
                if (fx) {
                    uint8x16_t b = vreinterpretq_u8_u32(vld1q_u32(p + i + 1));
                    if (fy) b = mixq(b, vreinterpretq_u8_u32(vld1q_u32(q + i + 1)), vy);
                    a = mixq(a, b, vx);
                }
                vst1q_u32(to, vorrq_u32(vreinterpretq_u32_u8(a), vs));
            }
            for (; k; k--, i++) *to++ = one(m, (s32)(i << 16 | fx << 8), y) | set;
            continue;
        }
        while (n >= 2) {
            s32 z = x + dx;
            if (x < 0 || x > last || z < 0 || z > last) break;
            uint8x8_t a = vreinterpret_u8_u32(vld1_u32(p + (x >> 16))), b = vreinterpret_u8_u32(vld1_u32(p + (z >> 16)));
            if (fy) {
                a = mix(a, vreinterpret_u8_u32(vld1_u32(q + (x >> 16))), vy);
                b = mix(b, vreinterpret_u8_u32(vld1_u32(q + (z >> 16))), vy);
            }
            uint32x2x2_t t = vtrn_u32(vreinterpret_u32_u8(a), vreinterpret_u32_u8(b));
            uint16x8_t f = vcombine_u16(vdup_n_u16(x >> 8 & 255), vdup_n_u16(z >> 8 & 255));
            vst1_u32(to, vorr_u32(vreinterpret_u32_u8(mix(vreinterpret_u8_u32(t.val[0]), vreinterpret_u8_u32(t.val[1]), f)), vget_low_u32(vs)));
            to += 2; n -= 2; x = z + dx;
        }
        if (n && x >= 0 && x <= last) { *to++ = one(m, x, y) | set; x += dx; n--; }
    }
}
void bilinear_bgra(const struct walk *s, u32 n, u32 *to) { bilinear(s, n, to, 0); }
void bilinear_bgrx(const struct walk *s, u32 n, u32 *to) { bilinear(s, n, to, 0xFF000000); }
static __attribute__((noinline)) void nearest(const struct walk *s, u32 n, u32 *to, u32 set)
{
    const struct image *m = s->img; s32 x = s->x, y = s->y, dx = s->dx, dy = s->dy;
    const u32 *p = (const u32 *)(m->base + (clampi(y, m->maxy) >> 16) * m->row); uint32x4_t vs = vdupq_n_u32(set);
    if (dy) { for (; n; n--, x += dx, y += dy) *to++ = *(const u32 *)(m->base + (clampi(y, m->maxy) >> 16) * m->row + (clampi(x, m->maxx) >> 16) * 4) | set; return; }
    if (dx == 0x10000) {
        for (; n && x < 0; n--, x += dx) *to++ = p[0] | set;
        if (n && x <= m->maxx) {
            u32 k = (u32)(m->maxx - x) / 0x10000 + 1; const u32 *f = p + (x >> 16);
            if (k > n) k = n;
            n -= k; x += (s32)(k << 16);
            for (; k >= 8; k -= 8, f += 8, to += 8) { uint32x4_t a = vld1q_u32(f), b = vld1q_u32(f + 4); __builtin_prefetch(f + 32); vst1q_u32(to, vorrq_u32(a, vs)); vst1q_u32(to + 4, vorrq_u32(b, vs)); }
            for (; k; k--) *to++ = *f++ | set;
        }
    }
    for (; n; n--, x += dx) *to++ = p[clampi(x, m->maxx) >> 16] | set;
}
void nearest_bgra(const struct walk *s, u32 n, u32 *to) { nearest(s, n, to, 0); }
void nearest_bgrx(const struct walk *s, u32 n, u32 *to) { nearest(s, n, to, 0xFF000000); }
IN uint8x8_t scale(uint8x8_t c, uint8x8_t a) { return vshrn_n_u16(vaddw_u8(vmull_u8(c, a), c), 8); }      /* c * (a + 1) / 256 */
/* top over bottom, both with their alpha already in the colours */
void over(u32 *to, const u32 *bottom, const u32 *top, u32 n)
{
    for (; n >= 8; n -= 8, to += 8, bottom += 8, top += 8) {
        uint8x8x4_t t = vld4_u8((const uint8_t *)top), b; int i;
        u32 lo = vget_lane_u32(vreinterpret_u32_u8(t.val[3]), 0), hi = vget_lane_u32(vreinterpret_u32_u8(t.val[3]), 1);
        __builtin_prefetch(top + 32); __builtin_prefetch(bottom + 32);
        if ((lo & hi) != 0xFFFFFFFF) {
            uint8x8_t v = vmvn_u8(t.val[3]);
            b = vld4_u8((const uint8_t *)bottom);
            for (i = 0; i < 4; i++) t.val[i] = vadd_u8(t.val[i], scale(b.val[i], v));
        }
        vst4_u8((uint8_t *)to, t);
    }
    for (; n; n--) {
        uint8x8_t t = vreinterpret_u8_u32(vdup_n_u32(*top++)), b = vreinterpret_u8_u32(vdup_n_u32(*bottom++));
        *to++ = vget_lane_u32(vreinterpret_u32_u8(vadd_u8(t, scale(b, vdup_n_u8(255 - vget_lane_u8(t, 3))))), 0);
    }
}
void masked(u32 *to, const u32 *mask, const u32 *from, u32 n)
{
    for (; n >= 8; n -= 8, to += 8, mask += 8, from += 8) {
        uint8x8x4_t t = vld4_u8((const uint8_t *)from), k = vld4_u8((const uint8_t *)mask); int i;
        __builtin_prefetch(mask + 32); __builtin_prefetch(from + 32);
        for (i = 0; i < 4; i++) t.val[i] = scale(t.val[i], k.val[3]);
        vst4_u8((uint8_t *)to, t);
    }
    for (; n; n--) *to++ = vget_lane_u32(vreinterpret_u32_u8(scale(vreinterpret_u8_u32(vdup_n_u32(*from++)), vdup_n_u8(*mask++ >> 24))), 0);
}
void tinted(u32 *to, const u32 *from, u32 colour, u32 n)
{
    uint8x8_t c = vreinterpret_u8_u32(vdup_n_u32(colour));
    for (; n >= 4; n -= 4, to += 4, from += 4) {
        uint8x16_t t = vreinterpretq_u8_u32(vld1q_u32(from));
        __builtin_prefetch(from + 32);
        vst1q_u32(to, vreinterpretq_u32_u8(vcombine_u8(scale(vget_low_u8(t), c), scale(vget_high_u8(t), c))));
    }
    for (; n; n--) *to++ = vget_lane_u32(vreinterpret_u32_u8(scale(vreinterpret_u8_u32(vdup_n_u32(*from++)), c)), 0);
}
