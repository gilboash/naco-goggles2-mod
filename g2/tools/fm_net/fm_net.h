/* fm_net.h - a small network that undoes what the radio does to the FM steps: the overloaded gain step (I and Q cut off square in front of the
 * channel filter) and the gap at the radio's centre. In: int8 steps at 7.68 MS/s as they come, before any turn. Out: the same, corrected.
 * Half-precision NEON (ARMv8.2 fp16, the goggles' Cortex-A55). License: MIT.
 * It runs on as one stream; the answer lags by FN_DELAY steps.
 * Blocks of S steps, C values a block; L layers: a look at the blocks d before and after, value by value, then all values mixed. */
#ifndef FM_NET_H
#define FM_NET_H
#include <arm_neon.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#ifndef FN_T
#define FN_T 48                                       /* blocks worked on at a time: small, so that everything stays in the first cache; a multiple of 8 */
#endif
#define FN_DELAY (FN_REACH * FN_S)                    /* steps the answer comes later than the input */
typedef float16_t f16;
typedef struct { f16 lut[3][256]; int ready; int8_t old[FN_DELAY + FN_T * FN_S]; f16 h[FN_L + 1][(8 + FN_T) * FN_C] __attribute__((aligned(16))), t[FN_T * FN_C] __attribute__((aligned(16))), in[FN_T * 3 * FN_S] __attribute__((aligned(16))), y[FN_T * FN_S]; } fn_t;
/* o[t][.] = b + x[t][.] W, t = 0..n-1 (n a multiple of 8), W[in][out]; ni, no multiples of 8; relu; add: onto o */
static inline __attribute__((always_inline)) void fn_mix(const f16 *x, int xs, int ni, const f16 *W, const f16 *b, int no, f16 *o, int os, int n, int relu, int add)
{
    const float16x8_t z = vdupq_n_f16(0);
    for (int t = 0; t < n; t += 8) for (int g = 0; g < no; g += 8) {
        float16x8_t a0 = vld1q_f16(b + g), a1 = a0, a2 = a0, a3 = a0, a4 = a0, a5 = a0, a6 = a0, a7 = a0; const f16 *w = W + g;
        for (int c = 0; c < ni; c += 8) {
            const f16 *p = x + t * xs + c; const float16x8_t x0 = vld1q_f16(p), x1 = vld1q_f16(p + xs), x2 = vld1q_f16(p + 2 * xs), x3 = vld1q_f16(p + 3 * xs), x4 = vld1q_f16(p + 4 * xs), x5 = vld1q_f16(p + 5 * xs), x6 = vld1q_f16(p + 6 * xs), x7 = vld1q_f16(p + 7 * xs);
#define FN_1(k) { const float16x8_t v = vld1q_f16(w); w += no; a0 = vfmaq_laneq_f16(a0, v, x0, k); a1 = vfmaq_laneq_f16(a1, v, x1, k); a2 = vfmaq_laneq_f16(a2, v, x2, k); a3 = vfmaq_laneq_f16(a3, v, x3, k); \
                  a4 = vfmaq_laneq_f16(a4, v, x4, k); a5 = vfmaq_laneq_f16(a5, v, x5, k); a6 = vfmaq_laneq_f16(a6, v, x6, k); a7 = vfmaq_laneq_f16(a7, v, x7, k); }
            FN_1(0) FN_1(1) FN_1(2) FN_1(3) FN_1(4) FN_1(5) FN_1(6) FN_1(7)
        }
        f16 *q = o + t * os + g;
#define FN_2(k) { float16x8_t v = a##k; if (relu) v = vmaxq_f16(v, z); if (add) v = vaddq_f16(v, vld1q_f16(q + k * os)); vst1q_f16(q + k * os, v); }
        FN_2(0) FN_2(1) FN_2(2) FN_2(3) FN_2(4) FN_2(5) FN_2(6) FN_2(7)
    }
}
/* n steps on, n a multiple of FN_T * FN_S; o may be s. h[l]: what layer l gets, 2 d blocks of the past in front */
static void fn_run(fn_t *f, const int8_t *s, int8_t *o, int n)
{
    if (!f->ready) { for (int i = 0; i < 256; i++) { const float v = (float)(int8_t)i / 128; f->lut[0][i] = v; f->lut[1][i] = sinf(3.14159265f * v); f->lut[2][i] = cosf(3.14159265f * v); } f->ready = 1; }
    for (int k = 0; k < n; k += FN_T * FN_S, s += FN_T * FN_S, o += FN_T * FN_S) {
        for (int t = 0; t < FN_T; t++) for (int j = 0; j < 3; j++) { f16 *q = f->in + (3 * t + j) * FN_S; const f16 *u = f->lut[j]; const uint8_t *v = (const uint8_t *)s + t * FN_S; for (int i = 0; i < FN_S; i++) q[i] = u[v[i]]; }
        memcpy(f->old + FN_DELAY, s, FN_T * FN_S);
        fn_mix(f->in, 3 * FN_S, 3 * FN_S, fn_wi, fn_bi, FN_C, f->h[0] + 2 * fn_dil[0] * FN_C, FN_C, FN_T, 1, 0);
        for (int l = 0; l < FN_L; l++) {
            const int d = fn_dil[l] * FN_C; f16 *const h = f->h[l] + d, *const next = f->h[l + 1] + (l + 1 < FN_L ? 2 * fn_dil[l + 1] * FN_C : 0); const f16 *w = fn_wd + 3 * FN_C * l, *bd = fn_bd + FN_C * l;
            for (int t = 0; t < FN_T; t += 2) for (int c = 0; c < FN_C; c += 8) {
                const f16 *p = h + t * FN_C + c; const float16x8_t b0 = vld1q_f16(bd + c), w0 = vld1q_f16(w + c), w1 = vld1q_f16(w + FN_C + c), w2 = vld1q_f16(w + 2 * FN_C + c), p0 = vld1q_f16(p), p1 = vld1q_f16(p + FN_C);
                float16x8_t a = vfmaq_f16(b0, vld1q_f16(p - d), w0), e = vfmaq_f16(b0, vld1q_f16(p - d + FN_C), w0), g = vmulq_f16(p0, w1), i = vmulq_f16(p1, w1);
                a = vfmaq_f16(a, vld1q_f16(p + d), w2); e = vfmaq_f16(e, vld1q_f16(p + d + FN_C), w2); vst1q_f16(next + t * FN_C + c, p0); vst1q_f16(next + (t + 1) * FN_C + c, p1);
                vst1q_f16(f->t + t * FN_C + c, vaddq_f16(a, g)); vst1q_f16(f->t + (t + 1) * FN_C + c, vaddq_f16(e, i));
            }
            fn_mix(f->t, FN_C, FN_C, fn_wm + FN_C * FN_C * l, fn_bm + FN_C * l, FN_C, next, FN_C, FN_T, 1, 1);
            memmove(f->h[l], f->h[l] + FN_T * FN_C, (size_t)(2 * d) * sizeof(f16));
        }
        fn_mix(f->h[FN_L], FN_C, FN_C, fn_wo, fn_bo, FN_S, f->y, FN_S, FN_T, 0, 0);
        for (int i = 0; i < FN_T * FN_S; i += 8) { const int16x8_t v = vcvtnq_s16_f16(vmulq_n_f16(vld1q_f16(f->y + i), 128)); vst1_s8(o + i, vadd_s8(vld1_s8(f->old + i), vmovn_s16(v))); }   /* wraps by itself */
        memmove(f->old, f->old + FN_T * FN_S, FN_DELAY);
    }
}
#endif
