/* fm_dot.h - repairs samples knocked out where the carrier crosses the radio's centre. Pure logic. License: MIT.
 *
 * The radio takes slow parts out of I and Q, so where the picture's brightness puts the carrier on 0 MHz the signal fades and noise
 * decides the step. In the raw steps (g2-tune-20261222, three tunings) 5-6 % of the flat samples within 0.36 MHz of 0 are off by more than
 * 1 MHz, against 0.3-0.5 % at 0.9-1.6 MHz. In the picture: dashes along one brightness (the sky in DJI_0915, first flight).
 * From raw I/Q (g2-burst-20261224 and others): 57 % of the knocked samples stand alone in the quiet gain steps and 77 % in the loud one;
 * the rest come in runs, mostly of two.
 * The rule: the four samples 2 and 4 places either side lie at nearly the same angle of the colour carrier (3.58 MHz at 7.68 MS/s). Where
 * they agree, their middle is near 0 and the sample is far from it, the sample becomes that middle. The samples right next to it are not
 * asked, so a run of two is repaired as well. All four must agree (FD_ALL), or fine detail is taken for a knock: with only the middle two
 * asked the flat areas gained more but the whole picture lost (pair 2657: specks 2.19 -> 2.49 %).
 * 0.5.11 had a rule for lone samples only (neighbours one and two places away): flat areas at the spot 2.02 -> 0.65 % there, -> 0.34 % with this one.
 * Works on the raw steps, before the turn: only there does 0 mean the radio's centre. But after fm_wave.h, which adds the steps up to the
 * carrier's phase: repaired before it, the picture got worse. */
#ifndef FM_DOT_H
#define FM_DOT_H
#include <arm_neon.h>
#include <stdint.h>
#ifndef FD_LEVEL
#define FD_LEVEL 12        /* the middle lies this close to the centre: 0.36 MHz */
#define FD_AGREE 16        /* the middle two of the four agree this well */
#define FD_ALL   30        /* and all four this well */
#define FD_KNOCK 24        /* and the sample is off by more than this: 0.72 MHz */
#endif
static int fd_one(const int8_t *s, int8_t *o)
{
    const int a = s[-4], b = s[-2], c = s[2], d = s[4], l1 = a < b ? a : b, h1 = a < b ? b : a, l2 = c < d ? c : d, h2 = c < d ? d : c;
    const int lo = l1 < l2 ? l1 : l2, hi = h1 > h2 ? h1 : h2, m1 = l1 < l2 ? l2 : l1, m2 = h1 > h2 ? h2 : h1, p = (m1 + m2) >> 1;
    int x = s[0] - p, g = m1 - m2; if (x < 0) x = -x; if (g < 0) g = -g;
    if (hi - lo > FD_ALL || g > FD_AGREE || p > FD_LEVEL || p < -FD_LEVEL || x <= FD_KNOCK) { *o = s[0]; return 0; }
    *o = (int8_t)p; return 1;
}
/* n: a multiple of 16. The first and last four samples of a record are passed on as they are. Returns how many were repaired. */
static uint32_t fd_run(const int8_t *s, int8_t *o, unsigned n)
{
    uint32_t k = 0; unsigned i = 4;
    for (unsigned j = 0; j < 4; j++) { o[j] = s[j]; o[n - 1 - j] = s[n - 1 - j]; }
    for (; i + 20 <= n; i += 16) {
        const int8x16_t a = vld1q_s8(s + i - 4), b = vld1q_s8(s + i - 2), x = vld1q_s8(s + i), c = vld1q_s8(s + i + 2), d = vld1q_s8(s + i + 4);
        const int8x16_t l1 = vminq_s8(a, b), h1 = vmaxq_s8(a, b), l2 = vminq_s8(c, d), h2 = vmaxq_s8(c, d);
        const int8x16_t lo = vminq_s8(l1, l2), hi = vmaxq_s8(h1, h2), m1 = vmaxq_s8(l1, l2), m2 = vminq_s8(h1, h2), p = vhaddq_s8(m1, m2);
        uint8x16_t q = vcgtq_u8(vreinterpretq_u8_s8(vabdq_s8(x, p)), vdupq_n_u8(FD_KNOCK));       /* the differences as unsigned: up to 255 */
        if (vmaxvq_u8(q)) {
            q = vandq_u8(q, vcleq_u8(vreinterpretq_u8_s8(vabdq_s8(hi, lo)), vdupq_n_u8(FD_ALL)));
            q = vandq_u8(q, vcleq_u8(vreinterpretq_u8_s8(vabdq_s8(m1, m2)), vdupq_n_u8(FD_AGREE)));
            q = vandq_u8(q, vandq_u8(vcleq_s8(p, vdupq_n_s8(FD_LEVEL)), vcgeq_s8(p, vdupq_n_s8(-FD_LEVEL))));
            k += vaddvq_u8(vshrq_n_u8(q, 7));
        }
        vst1q_s8(o + i, vbslq_s8(q, p, x));
    }
    for (; i + 4 < n; i++) k += (uint32_t)fd_one(s + i, o + i);
    return k;
}
#endif
