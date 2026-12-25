/* fm_pick.h - which of the two receivers to take, decided for every half (1.5 ms, about 24 lines).
 * There is no time to read both buffers (629 us each, 1010 us with the conversion, of 1500). So the first piece of a half is
 * converted from both, and the rougher of the two results is the noisier: the same moment of the same picture, so what the
 * picture shows cancels out. Only the angle is compared, so the receivers' different gains do not matter. */
#ifndef FM_PICK_H
#define FM_PICK_H
#include <arm_neon.h>
typedef struct { int cur; unsigned r[2], changes, half[2]; } fm_pick_t;      /* cur: 0 first receiver, 1 second */
/* Mean of |2 b - a - c| over three samples in a row, x16. A step that wraps past half a turn counts as what it is, a jump. n: a multiple of 16. */
static unsigned fm_rough(const signed char *p, unsigned n)
{
    uint32x4_t s = vdupq_n_u32(0); unsigned c = 0;
    for (unsigned k = 0; k + 32 <= n; k += 16, c += 16) {
        int8x16_t a = vld1q_s8(p + k), b = vld1q_s8(p + k + 1), d = vld1q_s8(p + k + 2);
        int16x8_t l = vsubq_s16(vshll_n_s8(vget_low_s8(b), 1), vaddl_s8(vget_low_s8(a), vget_low_s8(d)));
        int16x8_t h = vsubq_s16(vshll_n_s8(vget_high_s8(b), 1), vaddl_s8(vget_high_s8(a), vget_high_s8(d)));
        s = vaddq_u32(s, vaddq_u32(vpaddlq_u16(vreinterpretq_u16_s16(vabsq_s16(l))), vpaddlq_u16(vreinterpretq_u16_s16(vabsq_s16(h)))));
    }
    uint64x2_t t = vpaddlq_u32(s); unsigned v = (unsigned)(vgetq_lane_u64(t, 0) + vgetq_lane_u64(t, 1));
    return c ? (v << 4) / c : 0;                                             /* 5760 * 508 * 16 fits 32 bits */
}
/* The figures are averaged over about FP_AVG halves, and a change needs a clear gain (1/FP_GAIN less rough): every change costs a
 * step in the signal, equal receivers must not swap all the time. r0, r1: this half's figures. */
#ifndef FP_AVG
#define FP_AVG 4u
#endif
#ifndef FP_GAIN
#define FP_GAIN 8u
#endif
static int fm_pick(fm_pick_t *s, unsigned r0, unsigned r1)
{
    const unsigned r[2] = { r0, r1 };
    for (int k = 0; k < 2; k++) s->r[k] = s->r[k] ? s->r[k] - s->r[k] / FP_AVG + r[k] : r[k] * FP_AVG;
    const unsigned mine = s->r[s->cur], other = s->r[!s->cur];
    if (other + other / FP_GAIN < mine) { s->cur = !s->cur; s->changes++; }
    s->half[s->cur]++; return s->cur;
}
#endif
