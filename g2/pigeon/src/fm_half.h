/* fm_half.h - IQ16 at 15.36 MS/s -> FM phase step (int8, 128 = pi) at 7.68 MS/s, NEON.
 * Each output is the angle between two neighbouring averaged sample pairs. Only the angle is used, so
 * the radio's in-place gain step (x512 seen) does not matter, also when it lands mid-buffer. */
#ifndef FM_HALF_H
#define FM_HALF_H
#include <arm_neon.h>

typedef struct { float i, q; } fm_prev_t;

/* n = input complex samples, a multiple of 16. Writes n/2 bytes. Two groups of 4 run side by side because
 * the Cortex-A7 is in-order: one group alone mostly waits for its own results. */
#define FM2(op) op(0) op(1)
static void fm_half(const short *iq, signed char *out, unsigned n, fm_prev_t *pv)
{
    float32x4_t li = vdupq_n_f32(pv->i), lq = vdupq_n_f32(pv->q);
    const float32x4_t c0 = vdupq_n_f32(40.43f), c1 = vdupq_n_f32(8.40f), k64 = vdupq_n_f32(64.0f), k128 = vdupq_n_f32(128.0f);
    const uint32x4_t sgn = vdupq_n_u32(0x80000000u);
    for (unsigned k = 0; k < n; k += 16, iq += 32, out += 8) {
        int16x8x2_t v0 = vld2q_s16(iq), v1 = vld2q_s16(iq + 16);
        __builtin_prefetch(iq + 96);
        float32x4_t i0 = vcvtq_f32_s32(vpaddlq_s16(v0.val[0])), i1 = vcvtq_f32_s32(vpaddlq_s16(v1.val[0]));
        float32x4_t q0 = vcvtq_f32_s32(vpaddlq_s16(v0.val[1])), q1 = vcvtq_f32_s32(vpaddlq_s16(v1.val[1]));
        float32x4_t a0 = vextq_f32(li, i0, 3), a1 = vextq_f32(i0, i1, 3), b0 = vextq_f32(lq, q0, 3), b1 = vextq_f32(q0, q1, 3);
        li = i1; lq = q1;
#define S1(g) float32x4_t re##g = vmulq_f32(i##g, a##g), im##g = vmulq_f32(q##g, a##g);
        FM2(S1)
#define S2(g) re##g = vmlaq_f32(re##g, q##g, b##g); im##g = vmlsq_f32(im##g, i##g, b##g);
        FM2(S2)
#define S3(g) float32x4_t ax##g = vabsq_f32(re##g), ay##g = vabsq_f32(im##g);
        FM2(S3)
#define S4(g) float32x4_t mx##g = vmaxq_f32(ax##g, ay##g), mn##g = vminq_f32(ax##g, ay##g); uint32x4_t sw##g = vcgtq_f32(ay##g, ax##g);
        FM2(S4)
#define S5(g) float32x4_t r##g = vmulq_f32(mn##g, vrecpeq_f32(mx##g));      /* 0/0 gives NaN, which converts to 0 */
        FM2(S5)
#define S6(g) float32x4_t p##g = vmlsq_f32(c0, c1, r##g);
        FM2(S6)
#define S7(g) p##g = vmulq_f32(p##g, r##g);
        FM2(S7)
#define S8(g) p##g = vbslq_f32(sw##g, vsubq_f32(k64, p##g), p##g);
        FM2(S8)
#define S9(g) p##g = vbslq_f32(vcltq_f32(re##g, vdupq_n_f32(0.0f)), vsubq_f32(k128, p##g), p##g);
        FM2(S9)
#define S10(g) p##g = vbslq_f32(sgn, im##g, p##g);                          /* sign of im */
        FM2(S10)
        /* four fractional bits through the narrowing, then a rounding shift */
        int16x4_t n0 = vqmovn_s32(vcvtq_n_s32_f32(p0, 4)), n1 = vqmovn_s32(vcvtq_n_s32_f32(p1, 4));
        vst1_s8(out, vqrshrn_n_s16(vcombine_s16(n0, n1), 4));
    }
    pv->i = vgetq_lane_f32(li, 3); pv->q = vgetq_lane_f32(lq, 3);
}
/* The same result in 16-bit integers, 8 outputs at a time: about half the instructions, none of them floating point (the float
 * version takes 764 us of the 1500 us a half lasts on the Pigeon's single Cortex-A7, measured 2026-12-21).
 * Every sample pair is scaled up by itself until its larger part fills 15 bits (only the angle counts), so any gain works.
 * Checked against atan2 in tools/fm_half_test.c. n: a multiple of 16. */
typedef struct { short i, q; } fm_prev16_t;
static void fm_half16(const short *iq, signed char *out, unsigned n, fm_prev16_t *pv)
{
    int16x8_t li = vdupq_n_s16(pv->i), lq = vdupq_n_s16(pv->q);
    const int16x8_t z = vdupq_n_s16(0);
    for (unsigned k = 0; k < n; k += 16, iq += 32, out += 8) {
        int16x8x4_t v = vld4q_s16(iq);                                         /* I even, Q even, I odd, Q odd */
        int16x8_t s = vminq_s16(vminq_s16(vclsq_s16(v.val[0]), vclsq_s16(v.val[1])), vminq_s16(vclsq_s16(v.val[2]), vclsq_s16(v.val[3])));
        int16x8_t i = vhaddq_s16(vshlq_s16(v.val[0], s), vshlq_s16(v.val[2], s)), q = vhaddq_s16(vshlq_s16(v.val[1], s), vshlq_s16(v.val[3], s));   /* scaled first: the halving costs weak samples nothing */
        s = vminq_s16(vclsq_s16(i), vclsq_s16(q)); i = vshlq_s16(i, s); q = vshlq_s16(q, s);
        int16x8_t a = vextq_s16(li, i, 7), b = vextq_s16(lq, q, 7); li = i; lq = q;
        int16x8_t re = vhaddq_s16(vqrdmulhq_s16(i, a), vqrdmulhq_s16(q, b)), im = vhsubq_s16(vqrdmulhq_s16(q, a), vqrdmulhq_s16(i, b));
        int16x8_t ax = vqabsq_s16(re), ay = vqabsq_s16(im), mx = vmaxq_s16(ax, ay), mn = vminq_s16(ax, ay);
        int16x8_t c = vclsq_s16(mx), x = vshlq_s16(mx, c); mn = vshlq_s16(mn, c);   /* x: 0.5..1 with 15 fractional bits */
        int16x8_t h = vsubq_s16(vdupq_n_s16(23872), vshrq_n_s16(x, 1));         /* 1/(2x), 14 bits: first guess 1.457 - x */
        h = vshlq_n_s16(vqrdmulhq_s16(h, vshlq_n_s16(vsubq_s16(vdupq_n_s16(16384), vqrdmulhq_s16(x, h)), 1)), 1);   /* one Newton step */
        int16x8_t r = vqshlq_n_s16(vqrdmulhq_s16(mn, h), 2);                    /* min/max, 15 bits */
        int16x8_t p = vqrdmulhq_s16(r, vsubq_s16(vdupq_n_s16(5175), vqrdmulhq_s16(r, vdupq_n_s16(1075))));   /* r (40.43 - 8.40 r), 7 bits */
        p = vbslq_s16(vcgtq_s16(ay, ax), vsubq_s16(vdupq_n_s16(64 * 128), p), p);
        p = vbslq_s16(vcltq_s16(re, z), vsubq_s16(vdupq_n_s16(16384), p), p);
        p = vbslq_s16(vcltq_s16(im, z), vnegq_s16(p), p);
        vst1_s8(out, vqrshrn_n_s16(p, 7));
    }
    pv->i = vgetq_lane_s16(li, 7); pv->q = vgetq_lane_s16(lq, 7);
}
/* fm_half16 with the radio's centre gap filled in. For the Pigeon's samples, 13 bits (+-4095): the pair sums are taken as they are.
 * The radio takes slow parts out of I and Q: a high pass with its corner near 0.16 MHz (the level falls to 0.67 where the carrier rests at
 * 0 MHz, docs/G2-FINDINGS.md 2026-12-22 evening). Where the picture holds one grey the carrier stands still, and if that grey lies on 0 MHz
 * it fades to nothing within a few pixels and only noise is left: speckles along one brightness. Here the slow part is put back, up to 3
 * times (a shelf: corner FF 0.2 MHz down to a third of it; more gain drifted on one capture). It is taken from sums of 4 pair sums and held
 * over them, in the middle between the value before and after: 0.46 % jumps against 0.41 with a value per sample and 0.80 without
 * (second receiver near the transmitter, quiet gain step). Checked against tools/hole_ref.py with tools/fm_pick_test.c. */
typedef struct { int32_t a[2]; } fm_fill_t;                    /* the slow part of I and Q, 8 fractional bits */
#define FF_D ((int32_t)(0.799046 * 2147483648.0))               /* what is left of it after 4 pair sums */
#define FF_K ((int32_t)(0.100477 * 2147483648.0))               /* what a sum of 4 adds */
static void fm_half16f(const short *iq, signed char *out, unsigned n, fm_prev16_t *pv, fm_fill_t *ff)
{
    int16x8_t li = vdupq_n_s16(pv->i), lq = vdupq_n_s16(pv->q); int32x2_t acc = vld1_s32(ff->a);
    const int16x8_t z = vdupq_n_s16(0); const int32x2_t kd = vdup_n_s32(FF_D), kk = vdup_n_s32(FF_K);
    for (unsigned k = 0; k < n; k += 16, iq += 32, out += 8) {
        int16x8x4_t v = vld4q_s16(iq);                                         /* I even, Q even, I odd, Q odd */
        int16x8_t i = vqaddq_s16(v.val[0], v.val[2]), q = vqaddq_s16(v.val[1], v.val[3]);
        const int32x4_t pi = vpaddlq_s16(i), pq = vpaddlq_s16(q);
        const int32x2x2_t u = vzip_s32(vpadd_s32(vget_low_s32(pi), vget_high_s32(pi)), vpadd_s32(vget_low_s32(pq), vget_high_s32(pq)));   /* sums of 4: {I, Q} first, {I, Q} second */
        const int32x2_t a1 = vadd_s32(vqrdmulh_s32(acc, kd), vqrdmulh_s32(vshl_n_s32(u.val[0], 8), kk));
        const int32x2_t a2 = vadd_s32(vqrdmulh_s32(a1, kd), vqrdmulh_s32(vshl_n_s32(u.val[1], 8), kk));
        const int16x4_t c = vqrshrn_n_s32(vcombine_s32(vhadd_s32(acc, a1), vhadd_s32(a1, a2)), 8); acc = a2;
        i = vqaddq_s16(i, vcombine_s16(vdup_lane_s16(c, 0), vdup_lane_s16(c, 2))); q = vqaddq_s16(q, vcombine_s16(vdup_lane_s16(c, 1), vdup_lane_s16(c, 3)));
        int16x8_t s = vminq_s16(vclsq_s16(i), vclsq_s16(q)); i = vshlq_s16(i, s); q = vshlq_s16(q, s);
        int16x8_t a = vextq_s16(li, i, 7), b = vextq_s16(lq, q, 7); li = i; lq = q;
        int16x8_t re = vhaddq_s16(vqrdmulhq_s16(i, a), vqrdmulhq_s16(q, b)), im = vhsubq_s16(vqrdmulhq_s16(q, a), vqrdmulhq_s16(i, b));
        int16x8_t ax = vqabsq_s16(re), ay = vqabsq_s16(im), mx = vmaxq_s16(ax, ay), mn = vminq_s16(ax, ay);
        int16x8_t cl = vclsq_s16(mx), x = vshlq_s16(mx, cl); mn = vshlq_s16(mn, cl);
        int16x8_t h = vsubq_s16(vdupq_n_s16(23872), vshrq_n_s16(x, 1));
        h = vshlq_n_s16(vqrdmulhq_s16(h, vshlq_n_s16(vsubq_s16(vdupq_n_s16(16384), vqrdmulhq_s16(x, h)), 1)), 1);
        int16x8_t r = vqshlq_n_s16(vqrdmulhq_s16(mn, h), 2);
        int16x8_t p = vqrdmulhq_s16(r, vsubq_s16(vdupq_n_s16(5175), vqrdmulhq_s16(r, vdupq_n_s16(1075))));
        p = vbslq_s16(vcgtq_s16(ay, ax), vsubq_s16(vdupq_n_s16(64 * 128), p), p);
        p = vbslq_s16(vcltq_s16(re, z), vsubq_s16(vdupq_n_s16(16384), p), p);
        p = vbslq_s16(vcltq_s16(im, z), vnegq_s16(p), p);
        vst1_s8(out, vqrshrn_n_s16(p, 7));
    }
    pv->i = vgetq_lane_s16(li, 7); pv->q = vgetq_lane_s16(lq, 7); vst1_s32(ff->a, acc);
}
/* fm_half16w - half-rate steps without the +-3.84 MHz limit, and the radio's high pass really undone. For 13-bit samples (+-4095).
 * Out: int8, 64 = pi, so +-7.68 MHz, the same span and step as the G3's samples at the full rate.
 * 1. As on the G3 the angle is taken between ALL neighbouring samples, at the full rate; only then the rate is halved, with weights 1 2 1. The
 *    forms before averaged two samples first and took the angle of the means. That bends: coloured dashes on hard edges, where the step passes
 *    half a turn, and wide waves (about 1 MHz) on everything near white, where the carrier is 3..4 MHz out. The same raw samples taken the G3's
 *    way showed neither (2026-12-24, second drone, ceiling tuned to where white lies). Noise of a weak signal: the same as with the means.
 * 2. The radio's high pass is first order at 157 kHz (fitted on 2026-12-24 by making the carrier's strength constant: 160 kHz on 3 of 3 raw
 *    bursts, either receiver). Its inverse is the signal plus its integral. The integral leaks at 20 kHz, or offsets would pile up. Held over
 *    four pairs, as in fm_half16f, it drew stripes (1.92 MHz) on every flat wall. */
typedef struct { short oi, oq, ai, aq, s2, sh, drops, sc, bare; } fm_wide_t;       /* the last sample, filled; the integral; the last step (16384 = pi); the shift; how often the radio's scale changed; that scale, bits; bare: the hole at the centre is left as it is */
#define FW_K  3889          /* 2 pi (157 - 20 kHz) / the integral's rate, Q15, and 1 / (1 - half of it) on top: that takes half of the newest step out again */
#define FW_FILL(u, acc, v) \
    int16x8_t v = vqrdmulhq_s16(u, kk);                                         /* running sums, the leak inside the eight included */ \
    v = vaddq_s16(v, vqrdmulhq_lane_s16(vextq_s16(z, v, 7), dd, 0)); \
    v = vaddq_s16(v, vqrdmulhq_lane_s16(vextq_s16(z, v, 6), dd, 1)); \
    v = vaddq_s16(v, vqrdmulhq_lane_s16(vextq_s16(z, v, 4), dd, 2)); \
    v = vqaddq_s16(v, vqrdmulhq_lane_s16(lk, acc, 3)); acc = vget_high_s16(v)
/* p: the angle from (br, bi) to (cr, ci), 16384 = pi. fm_half16's arithmetic */
#define FW_ANG(p, cr, ci_, br, bi) int16x8_t p; { \
    const int16x8_t re = vhaddq_s16(vqrdmulhq_s16(cr, br), vqrdmulhq_s16(ci_, bi)), im = vhsubq_s16(vqrdmulhq_s16(ci_, br), vqrdmulhq_s16(cr, bi)); \
    const int16x8_t ax = vabsq_s16(re), ay = vabsq_s16(im); int16x8_t x = vmaxq_s16(ax, ay), mn = vminq_s16(ax, ay); \
    const int16x8_t cl = vclsq_s16(x); x = vshlq_s16(x, cl); mn = vshlq_s16(mn, cl); \
    int16x8_t h = vsubq_s16(k23872, vshrq_n_s16(x, 1)); \
    h = vshlq_n_s16(vqrdmulhq_s16(h, vshlq_n_s16(vsubq_s16(k16384, vqrdmulhq_s16(x, h)), 1)), 1); \
    const int16x8_t r = vqshlq_n_s16(vqrdmulhq_s16(mn, h), 2); \
    p = vqrdmulhq_s16(r, vsubq_s16(k5175, vqrdmulhq_s16(r, k1075))); \
    p = vbslq_s16(vcgtq_s16(ay, ax), vsubq_s16(k8192, p), p); \
    p = vbslq_s16(vcltq_s16(re, z), vsubq_s16(k16384, p), p); \
    const int16x8_t sg = vshrq_n_s16(im, 15); p = vsubq_s16(veorq_s16(p, sg), sg); }
/* the shift for these samples: their largest part to 13..14 bits (one more is left for the fill), looked up in one of 8 groups */
static inline int fw_shift(const short *iq, unsigned n)
{
    int16x8_t m = vdupq_n_s16(1); for (unsigned k = 0; k < 2 * n; k += 64) m = vmaxq_s16(m, vqabsq_s16(vld1q_s16(iq + k)));
    int16x4_t t = vmax_s16(vget_low_s16(m), vget_high_s16(m)); t = vpmax_s16(t, t); t = vpmax_s16(t, t); const int s = vget_lane_s16(vcls_s16(t), 0) - 1; return s > 0 ? s : 0;
}
/* n: a multiple of 16, with sh the shift for all of it and dv how far the state moves with it.
 * w->bare: the high pass is not undone. Undoing it raises the noise next to the centre up to 7.8 x, and that noise beats with the carrier: with the
 * picture tuned beside the centre (fm_centre.h, fc_low) a fine ripple at the carrier's distance, 3.5 MHz on whites. The carrier then only passes the centre
 * in the sync edges, so there is nothing to undo. Raw, the door recordings of 2026-12-24 (blank at +450 kHz): texture on a white wall 3.3 filled, 2.1 to 2.6 bare,
 * and 10 to 20 % less at every strength down to 4.5 dB, sync the same. On the channel it must stay filled (bare: coloured contours where the picture crosses). */
static void fm_wide16(const short *iq, signed char *out, unsigned n, fm_wide_t *w, int sh, int by)
{
    static const short lkt[8] = { 32236, 31713, 31199, 30692, 30194, 29704, 29222, 28748 };      /* the leak at 20 kHz, Q15 */
    const int16x8_t dv = vdupq_n_s16((short)by), up = vdupq_n_s16((short)sh); w->sh = (short)sh;
    int16x8_t oi = vqshlq_s16(vdupq_n_s16(w->oi), dv), oq = vqshlq_s16(vdupq_n_s16(w->oq), dv), ls = vdupq_n_s16(w->s2);
    int16x4_t ai = vqshl_s16(vdup_n_s16(w->ai), vget_low_s16(dv)), aq = vqshl_s16(vdup_n_s16(w->aq), vget_low_s16(dv));
    const int16x8_t z = vdupq_n_s16(0), lk = vld1q_s16(lkt), kk = vdupq_n_s16(w->bare ? 0 : FW_K); const int16x4_t dd = { 32236, 31713, 30692, 0 };
    const int16x8_t k23872 = vdupq_n_s16(23872), k16384 = vdupq_n_s16(16384), k5175 = vdupq_n_s16(5175), k1075 = vdupq_n_s16(1075), k8192 = vdupq_n_s16(8192);
    for (unsigned k = 0; k < n; k += 16, iq += 32, out += 8) {
        int16x8x4_t v = vld4q_s16(iq);                                         /* I even, Q even, I odd, Q odd */
        int16x8_t e0 = vqshlq_s16(v.val[0], up), e1 = vqshlq_s16(v.val[1], up), o0 = vqshlq_s16(v.val[2], up), o1 = vqshlq_s16(v.val[3], up);
        const int16x8_t mi = vhaddq_s16(e0, o0), mq = vhaddq_s16(e1, o1);
        FW_FILL(mi, ai, ci); FW_FILL(mq, aq, cq);
        e0 = vqaddq_s16(e0, ci); e1 = vqaddq_s16(e1, cq); o0 = vqaddq_s16(o0, ci); o1 = vqaddq_s16(o1, cq);
        const int16x8_t pi = vextq_s16(oi, o0, 7), pq = vextq_s16(oq, o1, 7); oi = o0; oq = o1;
        FW_ANG(s1, e0, e1, pi, pq);                                             /* from the odd sample before to the even one */
        FW_ANG(s2, o0, o1, e0, e1);                                             /* and on to the odd one */
        const int16x8_t b = vextq_s16(ls, s2, 7); ls = s2;
        vst1_s8(out, vqrshrn_n_s16(vhaddq_s16(s1, vhaddq_s16(b, s2)), 7));
    }
    w->oi = vgetq_lane_s16(oi, 7); w->oq = vgetq_lane_s16(oq, 7); w->s2 = vgetq_lane_s16(ls, 7);
    w->ai = vget_lane_s16(ai, 3); w->aq = vget_lane_s16(aq, 3);
}
/* The radio's own scaling of samples k..k+15: 4..8 when all are multiples of 16..256, else 0; -1: all zero, says nothing */
static inline int fw_scale(const short *iq, unsigned k)
{
    int16x8_t m = vld1q_s16(iq + 2 * k); for (int j = 8; j < 32; j += 8) m = vorrq_s16(m, vld1q_s16(iq + 2 * k + j));
    int16x4_t t = vorr_s16(vget_low_s16(m), vget_high_s16(m)); const unsigned long long q = vget_lane_u64(vreinterpret_u64_s16(t), 0);
    unsigned o = (unsigned)(q | q >> 32); o |= o >> 16; o &= 0xffffu; if (!o) return -1; if (o & 15u) return 0;
    int f = 4; while (f < 8 && !(o >> f & 1u)) f++; return f;
}
/* n: a multiple of 960, in pieces of 62 us, each with its own shift.
 * The radio multiplies whole stretches of samples by 16, 32 or 256 (raw, 2026-12-24: in them every sample is a multiple of that, and the signal in those
 * units is as before). A stretch ends on the first sample of a 0.5 ms slot (eight pieces) and starts there or on a later multiple of 16. The signal
 * itself does not jump, so neither may the state: until 0.5.20 it was scaled along, a dash at each jump. */
static void fm_half16w(const short *iq, signed char *out, unsigned n, fm_wide_t *w)
{
    for (; n; n -= 960u, iq += 1920, out += 480) {
        int a = fw_scale(iq, 0), b = fw_scale(iq, 944); if (a < 0) a = w->sc; if (b < 0) b = a;
        unsigned at = 0; if (!a != !b) { while (at < 944u && !fw_scale(iq, at) == !a) at += 16; } else b = a;      /* the scale changes inside this piece */
        for (int k = at ? 0 : 1; k < 2; k++) {
            const unsigned o = k ? at : 0, m = k ? 960u - at : at; const int sc = k ? b : a, sh = fw_shift(iq + 2 * o, m);
            const int by = w->sh ? sh + sc - w->sh - w->sc : 0; if (sc != w->sc) w->drops++;
            w->sc = (short)sc; fm_wide16(iq + 2 * o, out + o / 2, m, w, sh, by);
        }
    }
}
#endif
