/* fm_wave.h - takes out the wave pattern that the radio's overloaded gain step puts into the picture. License: MIT.
 *
 * For about a third of DJI's gain cycle (0.5 s) a stage in front of the radio's filter is overdriven and cuts I and Q off square. That adds
 * copies at -3 and +5 times the carrier, and the phase swings by up to 0.37 radian four times per turn: a fine wave at 4 x the carrier
 * frequency that follows the brightness, and false colour where it falls on 3.58 MHz (docs/G2-FINDINGS.md, 2026-12-22 evening).
 * Undoing it from the bent phase itself is ambiguous (the bend is steeper than the phase), so the phase is first smoothed over 9 samples, where
 * the wave averages out; how strong the wave is at each carrier frequency was measured (fw_amp, fw_ang). The strength is found again for
 * every stretch of 64 samples, so a clean signal is left alone. The steps are only added up here, from any start: the angle found with the
 * strength takes care of that. About a third of the cost of a plain loop; checked against one with tools/fm_wave_test.c. In: int8 steps at 7.68 MS/s as they come from the radio, BEFORE any turn: 0 must be the radio's own centre. */
#ifndef FM_WAVE_H
#define FM_WAVE_H
#include <arm_neon.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#define FW_B 64
#define FW_MAX 11520
typedef struct { int8_t cs[64], ready; uint32_t blocks, on; } fw_t;       /* on: stretches that were corrected */
/* by carrier frequency, 128 steps of 60 kHz: size (32/65536 turn) and angle (1/256 turn) */
static const uint8_t fw_amp[128] = {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,2,7,11,15,23,34,46,57,66,73,81,89,96,103,110,117,117,110,104,101,90,70,52,35,25,18,11,4,1,0,
    1,1,6,15,23,32,42,56,72,89,99,103,109,116,115,107,100,92,84,75,67,58,49,39,29,20,14,10,6,2,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0};
static const uint8_t fw_ang[128] = {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,177,177,177,177,180,183,184,185,187,191,194,197,199,200,202,203,206,210,215,221,225,228,234,245,255,255,254,253,238,206,
    154,141,134,133,133,133,141,151,157,161,165,170,175,179,182,183,184,186,188,190,193,196,199,202,206,214,221,221,221,221,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0};
static const int16_t fw_h[4] = {1099,178,-67,-23};      /* the smoothing, taps 1..4 either side, 4096 = 1 */
/* s -> o, n samples in a row (a multiple of FW_B, at most FW_MAX); s and o may be the same. Angles in int16: 65536 = one turn, so they wrap by
 * themselves. */
static void fw_run(fw_t *t, const int8_t *s, int8_t *o, int n)
{
    static int8_t in[FW_MAX + 32]; static int16_t eb[FW_MAX + 32], c[FW_MAX], q[FW_MAX];       /* one thread only */
    if (!t->ready) { for (int i = 0; i < 64; i++) t->cs[i] = (int8_t)lrintf(127.0f * cosf(((float)i + 0.5f) * (2.0f * 3.14159265f / 64.0f))); t->ready = 1; }
    if (n > FW_MAX || n < 2 * FW_B) { memmove(o, s, (size_t)n); return; }
    int8_t *const x = in + 16; int16_t *const e = eb + 16; memcpy(x, s, (size_t)n);
    /* e: the phase less the smoothed phase, from the steps alone: u[i+1] + u[i-1] - 2 u[i] = s[i+1] - s[i], and so on */
    for (int i = 0; i < n; i += 8) {
#define FW_L(k) vmovl_s8(vld1_s8(x + i + (k)))
        const int16x8_t m3 = FW_L(-3), m2 = FW_L(-2), m1 = FW_L(-1), z = FW_L(0), p1 = FW_L(1), p2 = FW_L(2), p3 = FW_L(3), p4 = FW_L(4);
        const int16x8_t d1 = vsubq_s16(p1, z), d2 = vaddq_s16(d1, vsubq_s16(p2, m1)), d3 = vaddq_s16(d2, vsubq_s16(p3, m2)), d4 = vaddq_s16(d3, vsubq_s16(p4, m3));
        int16x8_t v = vqrdmulhq_n_s16(vshlq_n_s16(d1, 7), (int16_t)(fw_h[0] * 16)); v = vqaddq_s16(v, vqrdmulhq_n_s16(vshlq_n_s16(d2, 6), (int16_t)(fw_h[1] * 32)));
        v = vqaddq_s16(v, vqrdmulhq_n_s16(vqshlq_n_s16(d3, 5), (int16_t)(fw_h[2] * 64))); v = vqaddq_s16(v, vqrdmulhq_n_s16(vqshlq_n_s16(d4, 5), (int16_t)(fw_h[3] * 64)));
        vst1q_s16(e + i, vqnegq_s16(v));
    }
    for (int i = 0; i < 4; i++) e[i] = e[n - 1 - i] = 0;
    const int nb = n / FW_B; float si[FW_MAX / FW_B], sq[FW_MAX / FW_B], sc[FW_MAX / FW_B];
    const uint8x16x4_t a0 = vld1q_u8_x4(fw_amp), a1 = vld1q_u8_x4(fw_amp + 64), g0 = vld1q_u8_x4(fw_ang), g1 = vld1q_u8_x4(fw_ang + 64); const int8x16x4_t cs = vld1q_s8_x4(t->cs);
    const int8x16_t zero = vdupq_n_s8(0); const int16x8_t far = vdupq_n_s16(12500); uint8_t cum = 0;
    for (int b = 0; b < nb; b++) {
        int32x4_t X = vdupq_n_s32(0), Y = X; uint32x4_t Z = vdupq_n_u32(0);
        for (int i = b * FW_B; i < (b + 1) * FW_B; i += 16) {
            const int8x16_t v = vld1q_s8(x + i), w = vld1q_s8(x + i + 1);
            int8x16_t r = vaddq_s8(v, vextq_s8(zero, v, 15)); r = vaddq_s8(r, vextq_s8(zero, r, 14)); r = vaddq_s8(r, vextq_s8(zero, r, 12)); r = vaddq_s8(r, vextq_s8(zero, r, 8));
            r = vaddq_s8(r, vdupq_n_s8((int8_t)cum)); cum = (uint8_t)vgetq_lane_s8(r, 15);         /* the phase, 256 = one turn */
            const int16x8_t e0 = vld1q_s16(e + i), e1 = vld1q_s16(e + i + 8);
            const int16x8_t f0 = vqsubq_s16(vqshlq_n_s16(vaddl_s8(vget_low_s8(v), vget_low_s8(w)), 7), vhsubq_s16(vld1q_s16(e + i + 1), vld1q_s16(e + i - 1)));
            const int16x8_t f1 = vqsubq_s16(vqshlq_n_s16(vaddl_high_s8(v, w), 7), vhsubq_s16(vld1q_s16(e + i + 9), vld1q_s16(e + i + 7)));
            const uint8x16_t k = vaddq_u8(vreinterpretq_u8_s8(vcombine_s8(vshrn_n_s16(vshrq_n_s16(f0, 1), 8), vshrn_n_s16(vshrq_n_s16(f1, 1), 8))), vdupq_n_u8(64));   /* 0..127 */
            const uint8x16_t k1 = vsubq_u8(k, vdupq_n_u8(64)), A = vqtbx4q_u8(vqtbl4q_u8(a0, k), a1, k1), an = vqtbx4q_u8(vqtbl4q_u8(g0, k), g1, k1);
            const int16x8_t q0 = vsubq_s16(vshll_n_s8(vget_low_s8(r), 8), e0), q1 = vsubq_s16(vshll_high_n_s8(r, 8), e1);
            const uint8x16_t ph = vaddq_u8(vreinterpretq_u8_s8(vcombine_s8(vshrn_n_s16(q0, 6), vshrn_n_s16(q1, 6))), an);      /* 4 x the smoothed phase */
            const int8x16_t As = vreinterpretq_s8_u8(A), C = vqtbl4q_s8(cs, vshrq_n_u8(ph, 2)), S = vqtbl4q_s8(cs, vshrq_n_u8(vsubq_u8(ph, vdupq_n_u8(64)), 2));
            const int16x8_t c0 = vmull_s8(vget_low_s8(As), vget_low_s8(C)), c1 = vmull_high_s8(As, C), s0 = vmull_s8(vget_low_s8(As), vget_low_s8(S)), s1 = vmull_high_s8(As, S);
            vst1q_s16(c + i, c0); vst1q_s16(c + i + 8, c1); vst1q_s16(q + i, s0); vst1q_s16(q + i + 8, s1);
            const uint16x8_t n0 = vcltq_s16(vqabsq_s16(e0), far), n1 = vcltq_s16(vqabsq_s16(e1), far);     /* a jump says nothing about the wave */
            const int16x8_t h0 = vandq_s16(vshrq_n_s16(e0, 3), vreinterpretq_s16_u16(n0)), h1 = vandq_s16(vshrq_n_s16(e1, 3), vreinterpretq_s16_u16(n1));
            X = vmlal_s16(X, vget_low_s16(h0), vget_low_s16(c0)); X = vmlal_high_s16(X, h0, c0); X = vmlal_s16(X, vget_low_s16(h1), vget_low_s16(c1)); X = vmlal_high_s16(X, h1, c1);
            Y = vmlal_s16(Y, vget_low_s16(h0), vget_low_s16(s0)); Y = vmlal_high_s16(Y, h0, s0); Y = vmlal_s16(Y, vget_low_s16(h1), vget_low_s16(s1)); Y = vmlal_high_s16(Y, h1, s1);
            const uint8x16_t M = vandq_u8(A, vcombine_u8(vmovn_u16(n0), vmovn_u16(n1))); Z = vpadalq_u16(Z, vmull_u8(vget_low_u8(M), vget_low_u8(M))); Z = vpadalq_u16(Z, vmull_high_u8(M, M));
        }
        si[b] = 8.0f * (float)vaddvq_s32(X); sq[b] = 8.0f * (float)vaddvq_s32(Y); sc[b] = (float)vaddvq_u32(Z);
    }
    for (int i = 0; i < 5; i++) c[i] = q[i] = c[n - 1 - i] = q[n - 1 - i] = 0;
    int8x16_t w0 = zero;                                                                /* taken out so far, 256 = one turn */
    for (int b = 0; b < nb; b++) {
        static const float kw[4] = { 1.0f, 0.854f, 0.5f, 0.146f }; float X = 0, Y = 0, Z = 0;
        for (int d = -3; d <= 3; d++) { const int j = b + d; if (j < 0 || j >= nb) continue; const float g = kw[d < 0 ? -d : d]; X += g * si[j]; Y += g * sq[j]; Z += g * sc[j]; }
        /* e = gi c + gq q; c and q are size x 127 x cos/sin, in 32/127 of the unit of e */
        const float den = Z * (127.0f * 127.0f / 2.0f) + 1e8f; float gi = X / den, gq = Y / den; const float m = sqrtf(gi * gi + gq * gq) * (127.0f / 32.0f);
        t->blocks++; if (m < 0.15f) gi = gq = 0; else { t->on++; if (m > 1.4f) { gi *= 1.4f / m; gq *= 1.4f / m; } }
        const int16_t Gi = (int16_t)(gi * 65536.0f), Gq = (int16_t)(gq * 65536.0f);
        for (int i = b * FW_B; i < (b + 1) * FW_B; i += 8) {
            const int16x8_t ci = vld1q_s16(c + i), qi = vld1q_s16(q + i);
            const int32x4_t l = vmlal_n_s16(vmull_n_s16(vget_low_s16(ci), Gi), vget_low_s16(qi), Gq), h = vmlal_high_n_s16(vmull_high_n_s16(ci, Gi), qi, Gq);
            const int8x8_t w = vrshrn_n_s16(vcombine_s16(vshrn_n_s32(l, 16), vshrn_n_s32(h, 16)), 8);
            vst1_s8(o + i, vsub_s8(vld1_s8(x + i), vsub_s8(w, vext_s8(vget_high_s8(w0), w, 7)))); w0 = vcombine_s8(w, w);
        }
    }
}
#endif
