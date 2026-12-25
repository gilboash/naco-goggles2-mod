/* fm_unwrap.h - takes the half-rate FM samples off their circle, and makes two half steps of each. License: MIT.
 *
 * The samples lie on a circle (fm_turn.h) and the picture does not always fit: colour on a bright wall goes past white, noise goes
 * below the sync tip, and such a sample came back in at the other end, as red and blue patches in whites or as a false sync. The
 * video cannot jump half the circle from one sample to the next, so each sample is taken as the value nearest to the one before
 * (u, up to FU_LIM past either end; halved for the output it still fits the byte). After FU_RUN samples in a row outside the plain
 * range, or past the limit, it starts again from the plain value, so a wrong start or a noise spike cannot stay.
 * 2026-12-22 night: the circle is too small for a whole video signal. Sync tip to blank is 72 steps on the R6 transmitter (three
 * captures), so 100 IRE white lies 259 steps above the sync tip, more than the circle's 256: a lamp or the OSD's white comes back in
 * AT the sync tip. With the old rule (out for 12 samples: start again) every white area wider than 12 samples turned black from there
 * on (black blobs in lamps, OSD letters hollow on a bright wall, DJI_0896), and a line lost its timing to the false sync. So now:
 *  - above the range a sample may stay as long as the white lasts (FU_LONG, a line), up to FU_HI;
 *  - but it must have come there from the picture: one of the three samples before at sync level means a slipped turn at the sync
 *    tip (the only place a slip lands up there), and it starts again at once.
 * Tried and worse on the same captures: letting a sample past FU_HI or FU_LIM stay for FU_RUN samples (damaged pixels 2.1 -> 4.1 %).
 * Output: 2 n half steps, the first of each pair interpolated (as g2_live's up2 did before 2026-12-22). */
#ifndef FM_UNWRAP_H
#define FM_UNWRAP_H
#include <arm_neon.h>
#include <stdint.h>
#include "fm_turn.h"
#define FU_RUN 12          /* samples in a row outside the plain range before it starts again */
#ifndef FU_LIM
#define FU_LIM 28          /* how far outside a sample may be: 0.84 MHz. Colour on white needs about that. It was 64 until 2026-12-22: then a
                              noise spike that slipped a whole turn near the sync tip still counted as "inside", stayed for 32 samples
                              and drew a black or white dash of up to 50 pixels (dash pixels per picture on the bright still recording:
                              129 without unwrapping, 369 at 64, 158 at 28, with the same gain in sync) */
#endif
#ifndef FU_HI
#define FU_HI   48         /* above the range: 100 IRE lies at 155 with the sync tip at -104, this is 108 IRE. 64: fewer black whites, but 1 % of the bands lose sync */
#endif
#define FU_LONG 480        /* samples a white area may last: more than a line's picture */
#define FU_SYNC_TOP (FT_SYNC + 30)   /* below this: sync level (blank lies 72 above the tip) */
#ifndef FU_PEAKN
#define FU_PEAKN 1         /* samples in a row that may pass FU_HI, up to FU_TOP: the peak of the colour carrier on a bright surface. Without it the
                              sample started again from the plain value, a turn lower: black. Pair 2658 (white near the top): dark specks in bright
                              areas 5.16 -> 4.53 %, bands with sync 2542 -> 2550 of 2607; 2 or 3 in a row, or FU_TOP 127: no further gain */
#endif
#ifndef FU_TOP
#define FU_TOP 100
#endif
typedef struct { int u, out, fresh, pk; uint32_t overs; int8_t raw; uint32_t slow; int h[3], hv; uint32_t ups; } fu_t;   /* fresh: start from the plain value (set it after a hole or a new turn); slow: blocks done one by one */

static inline void fu_one(fu_t *t, int8_t s, int8_t tn, int8_t *o)
{
    const int pu = t->u; int u = pu + (int8_t)(s - t->raw); t->raw = s;
    const int *h = t->h, lo3 = h[0] < h[1] ? (h[0] < h[2] ? h[0] : h[2]) : (h[1] < h[2] ? h[1] : h[2]);
    if (u > 127) {                                        /* white past the top */
        if (t->out <= 0) { t->out = 0; t->ups++; }
        const int sy = pu <= 127 && lo3 < FU_SYNC_TOP; int over = u > 127 + FU_HI;
        if (over && !sy) { t->overs++; if (u <= 127 + FU_TOP && t->pk < FU_PEAKN) { t->pk++; over = 0; } } else if (!over) t->pk = 0;
        if (over || ++t->out > FU_LONG || sy) { u = (int8_t)(s + tn); t->out = 0; t->pk = 0; }
    } else if (u < -128) {                                /* noise below the sync tip */
        if (t->out > 0) t->out = 0;
        if (u < -128 - FU_LIM || --t->out < -FU_RUN) { u = (int8_t)(s + tn); t->out = 0; }
    } else { t->out = 0; t->pk = 0; }
    t->h[0] = h[1]; t->h[1] = h[2]; t->h[2] = u;
    o[0] = (int8_t)(((pu + u + 1) >> 1) >> 1); o[1] = (int8_t)(u >> 1); t->u = u;
}
/* the plain way, one sample at a time: the reference */
static void fu_ref(fu_t *t, const int8_t *s, int8_t *o, unsigned n, int8_t tn)
{
    if (t->fresh && n) { t->u = (int8_t)(s[0] + tn); t->raw = s[0]; t->out = 0; t->fresh = 0; t->h[0] = t->h[1] = t->h[2] = t->u; t->hv = 1; }
    for (unsigned i = 0; i < n; i++) fu_one(t, s[i], tn, o + 2 * i);
}
/* the same, 16 at a time where none of the 16 leaves the plain range (nearly always). n: a multiple of 16 */
static void fu_run(fu_t *t, const int8_t *s, int8_t *o, unsigned n, int8_t tn)
{
    if (t->fresh && n) { t->u = (int8_t)(s[0] + tn); t->raw = s[0]; t->out = 0; t->fresh = 0; t->hv = 0; }
    const int16x8_t z = vdupq_n_s16(0);
    for (unsigned i = 0; i < n; i += 16) {
        if (!t->out && (unsigned)(t->u + 128) <= 255u) {
            const int8x16_t v = vld1q_s8(s + i), d = vsubq_s8(v, vextq_s8(vdupq_n_s8(t->raw), v, 15));
            int16x8_t lo = vmovl_s8(vget_low_s8(d)), hi = vmovl_s8(vget_high_s8(d));      /* running sums of the steps */
            lo = vaddq_s16(lo, vextq_s16(z, lo, 7)); lo = vaddq_s16(lo, vextq_s16(z, lo, 6)); lo = vaddq_s16(lo, vextq_s16(z, lo, 4));
            hi = vaddq_s16(hi, vextq_s16(z, hi, 7)); hi = vaddq_s16(hi, vextq_s16(z, hi, 6)); hi = vaddq_s16(hi, vextq_s16(z, hi, 4));
            lo = vaddq_s16(lo, vdupq_n_s16((int16_t)t->u)); hi = vaddq_s16(hi, vdupq_n_s16(vgetq_lane_s16(lo, 7)));
            const int8x16_t c = vcombine_s8(vqmovn_s16(lo), vqmovn_s16(hi));
            const uint16x8_t ok = vandq_u16(vceqq_s16(vmovl_s8(vget_low_s8(c)), lo), vceqq_s16(vmovl_s8(vget_high_s8(c)), hi));
            if (vminvq_u16(ok)) {
                const int8x16_t q = vextq_s8(vdupq_n_s8((int8_t)t->u), c, 15);
                int8x16x2_t r = {{ vshrq_n_s8(vrhaddq_s8(q, c), 1), vshrq_n_s8(c, 1) }};
                vst2q_s8(o + 2 * i, r); t->u = vgetq_lane_s16(hi, 7); t->raw = s[i + 15]; t->hv = 0; t->pk = 0; continue;
            }
        }
        if (!t->hv) {                    /* the three samples before: plain ones, the block before was inside the range */
            for (int j = 0; j < 3; j++) t->h[j] = i >= 3 ? (int8_t)(s[i - 3 + (unsigned)j] + tn) : t->u;
            t->hv = 1;
        }
        t->slow++; for (unsigned k = i; k < i + 16; k++) fu_one(t, s[k], tn, o + 2 * k);
    }
}
#endif
