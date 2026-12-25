/* Where the video transmitter sits against the tuned frequency, measured from the demodulated (FM) samples. Diagnosis only:
 * nothing here retunes the radio. License: MIT.
 *
 * The FM output is the instantaneous frequency, 127 = pi rad/sample = 7.68 MHz at 15.36 MS/s, so 1 step = 60.47 kHz. Over a
 * second of video the 2nd percentile is the sync tip and the 98th the brightest picture, so [lo, hi] is the band the transmitter
 * swings over. The receive filter (bandwidth code 4) is flat to about +-4.6 MHz: once lo or hi comes close to that edge, sync or
 * white is cut off. Measured 2026-12-12 on our drone (R1): lo -3.0, hi +0.9, mean -0.5 MHz, all through flight 2. In a simulation on
 * the real I/Q, the loss stays under 0.5 dB until lo passes about -4.3 MHz or hi about +4.3 MHz, and grows fast after that.
 * Noise alone gives lo/hi of about -+6.9 MHz, so a swing wider than 6.5 MHz is not taken as a transmitter. */
#ifndef LIVE_OFFSET_H
#define LIVE_OFFSET_H
#include <stdint.h>

#define LO_KHZ_STEP   60472          /* Hz per FM step: 7680000 / 127 */
#define LO_EDGE_KHZ   4300           /* warn when sync tip or white is closer than this to the tuned frequency's edge */
#define LO_SWING_MAX  6500           /* a wider swing is noise, not a transmitter */

typedef struct { int32_t mean_khz, lo_khz, hi_khz; uint32_t n; } live_off_t;

static int32_t lo_khz(int32_t steps) { return (int32_t)(((int64_t)steps * LO_KHZ_STEP) / 1000); }

/* n samples from p; a histogram, so the cost is one add per sample. */
static void live_offset(const int8_t *p, uint32_t n, live_off_t *o)
{
    uint32_t h[256]; int64_t sum = 0;
    for (int k = 0; k < 256; k++) h[k] = 0;
    for (uint32_t i = 0; i < n; i++) { int8_t v = p[i]; h[(uint8_t)(v + 128)]++; sum += v; }
    o->n = n; o->mean_khz = o->lo_khz = o->hi_khz = 0;
    if (!n) return;
    uint32_t a = n / 50u, b = n - n / 50u, c = 0; int lo = -128, hi = 127, got = 0;
    for (int k = 0; k < 256; k++) {
        c += h[k];
        if (!got && c > a) { lo = k - 128; got = 1; }
        if (c >= b) { hi = k - 128; break; }
    }
    o->mean_khz = (int32_t)((sum * LO_KHZ_STEP) / ((int64_t)n * 1000));
    o->lo_khz = lo_khz(lo); o->hi_khz = lo_khz(hi);
}

/* 1 = a transmitter is there and its sync tip or white is near the filter edge: it is likely off its labelled frequency. */
static int live_offset_warn(const live_off_t *o)
{
    if (o->n < 10000u || o->hi_khz - o->lo_khz > LO_SWING_MAX) return 0;
    return o->lo_khz < -LO_EDGE_KHZ || o->hi_khz > LO_EDGE_KHZ;
}
#endif
