/* fm_level.h - which receiver, decided for every piece the sender converts (2880 samples, 187 us), from FL_S raw samples of each. License: MIT.
 * FM has a constant envelope, so what the envelope varies by is noise or another transmitter: q = mean(P)^2 / var(P), P = I^2 + Q^2. Raw, the door
 * recordings weakened with the radio's own noise (2026-12-24), 32 samples: q 125 at 30 dB, 24 at 18, 8 at 12, 2.8 at 6, 1.2 on noise alone.
 * First try, 0.5.21: by strength alone (the stronger of the two, the second receiver's noise counted 2.2 x). In the user's kitchen that held the first
 * receiver for 70 % of the time while its lines read -80 and the second's -60: strength says nothing of what else comes in.
 * The radio's sample buffers are slow to read, about 0.4 us for every 64 bytes however few of them are used (on the radio: 32 samples of each
 * receiver read in place cost 190 us a half). So the caller copies FL_S samples of each out first. */
#ifndef FM_LEVEL_H
#define FM_LEVEL_H
#include "fm_half.h"
#define FL_S 16u       /* 16 every piece did as well as 32 in the fade model, and 32 cost 11 us a half more on the radio, which doubled the halves lost */
#ifndef FL_GAIN
#define FL_GAIN 2.0f   /* change when the other's figure is this many times better (3 dB): a change costs a step in the signal */
#endif
#ifndef FL_CAP
#define FL_CAP 40.0f   /* above this (about 21 dB) both are clean and the figure only shows the picture's own ripple: no reason to change */
#endif
typedef struct { float s[2]; unsigned p[2]; } fl_t;      /* the figures, smoothed over two pieces; the strengths, for the log */
static inline float fl_q(const short *iq, unsigned *pw)
{
    int16x8_t m = vdupq_n_s16(1), o = vdupq_n_s16(0); for (unsigned k = 0; k < 2u * FL_S; k += 8) { const int16x8_t v = vld1q_s16(iq + k); m = vmaxq_s16(m, vqabsq_s16(v)); o = vorrq_s16(o, v); }
    int16x4_t t = vmax_s16(vget_low_s16(m), vget_high_s16(m)); t = vpmax_s16(t, t); t = vpmax_s16(t, t); const int top = vget_lane_s16(t, 0);
    int sh = 0; while ((top >> sh) > 127) sh++;                              /* to 7 bits: the sums below then fit 32 bits */
    unsigned a = 0, b = 0; for (unsigned k = 0; k < 2u * FL_S; k += 2) { const int x = iq[k] >> sh, y = iq[k + 1] >> sh; const unsigned p = (unsigned)(x * x + y * y); a += p; b += p * p >> 4; }
    int16x4_t u = vorr_s16(vget_low_s16(o), vget_high_s16(o)); const unsigned long long w = vget_lane_u64(vreinterpret_u64_s16(u), 0); unsigned z = (unsigned)(w | w >> 32); z |= z >> 16;
    int sc = 0; while (sc < 8 && !(z >> sc & 1u)) sc++;                      /* the radio's own scaling, any power of two */
    *pw = sh >= sc ? (a / FL_S) << 2 * (sh - sc) : (a / FL_S) >> 2 * (sc - sh);
    const float mean2 = (float)a * (float)a, var = (float)FL_S * 16.0f * (float)b - mean2; return var * FL_CAP > mean2 ? mean2 / var : FL_CAP;
}
/* 1: changed. a, b: FL_S samples of the same moment from the first and the second receiver, in ordinary memory */
static inline int fl_pick(fl_t *f, const short *a, const short *b, int *cur)
{
    const float q0 = fl_q(a, &f->p[0]), q1 = fl_q(b, &f->p[1]);
    f->s[0] += 0.5f * (q0 - f->s[0]); f->s[1] += 0.5f * (q1 - f->s[1]);
    if (f->s[!*cur] > f->s[*cur] * FL_GAIN) { *cur = !*cur; return 1; } return 0;
}
#endif
