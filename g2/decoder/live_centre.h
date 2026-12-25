/* Auto-centre: after a channel is picked, find where the video transmitter really is and tune there. Pure logic, no radio
 * access: the daemon does what it asks for (a coarse scan or a retune) with the same commands a channel pick already sends.
 * License: MIT.
 *
 * Transmitters are often a few MHz off their label (OpenDJI PR #40: R2 5695 sat at 5688-5690, ~20 dB). Our filter is flat to about
 * +-4.6 MHz and the picture swings over about 4 MHz of it (sync tip to white), so 1.5 MHz toward the sync side already costs
 * picture and 3 MHz kills it (simulated on our recorded I/Q, 2026-12-12).
 *
 * Two stages, both only around a channel pick, never once the picture has settled:
 *  0. no picture, but the FM mean is more than AC_FINE_KHZ off (a transmitter 2-5 MHz off, close enough to pull it but with its
 *     sync cut by the filter; its level hardly drops, so the scan below misses it): retune by the mean, checked as in 2.
 *  1. coarse: no picture 1.5 s after the pick -> scan nominal +-AC_SPAN MHz in 1 MHz steps (level only) and move to the middle of the
 *     strongest plateau, if it is clearly stronger than the nominal. Repeated every AC_RESCAN_MS while this pick has never had a picture
 *     (the drone may be switched on later), and when a picture found during the calibration goes away for AC_BACK_MS.
 *  2. fine: once the picture has been there for AC_SETTLE_MS, AC_NMEAS measurements of the swing (live_offset.h). If its middle is more
 *     than AC_FINE_KHZ off, or an edge is near the filter edge, retune once by that much. The sign of the FM output against the radio
 *     frequency is not known for sure, so the result is checked: if it got worse, or the picture did not come back, the other direction
 *     is tried, then the start point is restored. At most 3 retunes per pick. The sign found is kept for the next picks.
 * After that it only watches: one measurement a second while there is a picture. If AC_WATCH_N in a row all say clearly (AC_WATCH_MARGIN
 * past the thresholds above, each a clean swing) that the transmitter sits off-centre, one quiet step (no "calibrating" on screen),
 * checked as in 2 and undone at once if it did not help; at most every AC_REFIX_MS. Seen 2026-12-13: a scan made while the VTX was
 * powering up moved to +1 MHz, the fine stage measured 0.3 s after the picture came (gain still clipping) and passed it, and it then sat
 * with the sync tip at -4.7 MHz (20% of bands without sync) until the channel was picked again.
 * Only after AC_REARM_MS without any picture does it start over (stage 1). */
#ifndef LIVE_CENTRE_H
#define LIVE_CENTRE_H
#include <stdint.h>
#include "live_offset.h"

#define AC_SPAN        8             /* coarse scan: nominal +-8 MHz */
#define AC_NSTEP       (2 * AC_SPAN + 1)
#define AC_WAIT_MS     1500u         /* no picture this long after a pick: coarse scan */
#define AC_RESCAN_MS   15000u        /* and again this often, while this pick never had a picture */
#define AC_SETTLE_MS   1000u         /* picture this long before the fine measurement (300 ms measured while the gain still clipped) */
#define AC_NMEAS       4             /* fine: measurements (one per main-loop pass, ~100 ms apart) */
#define AC_SKIP_MS     300u          /* after a retune: samples this young may still be from before it */
#ifndef AC_FINE_KHZ                  /* the only change from the Goggles 3 file: fm_centre.h sets its own */
#define AC_FINE_KHZ    1500          /* fine: retune when the swing's middle is further off than this */
#endif
#define AC_EDGE_KHZ    4000          /* ... or an edge is past this */
#define AC_BACK_MS     3000u         /* after a fine retune: picture must be back within this */
#define AC_MAX_TRIM    10            /* MHz, either way */
#define AC_GIVEUP_MS   10000u        /* calibrating longer than this after a pick: stop, so the wait message never sticks */
#define AC_REARM_MS    10000u        /* done, then no picture this long (drone off or swapped): start over as after a pick */
#define AC_WATCH_MS    1000u         /* done, with a picture: one measurement this often */
#ifndef AC_WATCH_N                   /* (also set by fm_centre.h) */
#define AC_WATCH_N     5             /* ... and a correction only when this many in a row all agree */
#endif
#ifndef AC_ROUNDS                    /* (also) fine steps in one calibration */
#define AC_ROUNDS      2
#endif
#ifndef AC_STEP                      /* (also) the step in MHz for a middle that is m kHz off */
#define AC_STEP(m)     (((m) + ((m) < 0 ? -500 : 500)) / 1000)
#endif
#define AC_WATCH_MARGIN 300          /* kHz past AC_FINE_KHZ / AC_EDGE_KHZ: no correction for a transmitter just at the line */
#define AC_REFIX_MS    30000u        /* at most one correction this often */
#define AC_WATCH_SPREAD 400          /* kHz: the AC_WATCH_N swings' edges agree this well (a real offset: ~120 kHz; noise: MHz) */
#define AC_GAIN_KHZ    300           /* the watch's step is kept only when the middle came this much closer */

enum { AC_OFF, AC_WAITPIC, AC_SETTLE, AC_MEASURE, AC_CHECK, AC_DONE };
enum { AC_NONE, AC_SCAN, AC_TUNE };  /* what the daemon must do after ac_tick */

typedef struct {
    int on, st, sign, tries, nopic, rounds;   /* rounds: fine retunes that helped, this calibration */   /* nopic: the retune being checked was made without a picture */
    int32_t trim, trim0, step, mid0;  /* MHz, MHz, MHz, kHz */
    uint32_t t_pick, t_mark, t_scan, t_live, t_busy;   /* t_busy: start of this calibration, for AC_GIVEUP_MS */
    uint32_t t_move, t_mean;   /* t_move: when a move without a picture was made (it must bring one in AC_BACK_MS, else back to nominal); t_mean: last mean-based try */
    int32_t mid[AC_NMEAS], lo[AC_NMEAS], hi[AC_NMEAS]; int n;
    int quiet, wdue, wn; uint32_t t_watch, t_refix; int32_t wmid, wlo0, wlo1, whi0, whi1;   /* the watch while done (quiet: its correction is being checked) */
} ac_t;

/* sign +1: FM output and radio frequency go the same way. Measured 2026-12-12, drone on R1 (VTX at 5657.5): tuned to 5654 the FM mean
 * read +3.4 MHz, and tuning up brought the picture. (The level scan's plateau, label -1..+4, had suggested a mirror: it does not.) */
static void ac_init(ac_t *a) { a->on = 1; a->sign = 1; a->st = AC_OFF; a->trim = 0; }

/* a channel was picked (or the scan picked one): start over from the nominal frequency */
static void ac_pick(ac_t *a, uint32_t now)
{
    a->trim = a->trim0 = a->step = 0; a->tries = 0; a->n = 0; a->nopic = 0; a->rounds = 0;
    a->t_pick = a->t_mark = a->t_live = a->t_busy = now; a->t_scan = 0; a->t_move = a->t_mean = 0; a->st = a->on ? AC_WAITPIC : AC_OFF;
    a->quiet = a->wdue = a->wn = 0; a->t_watch = now; a->t_refix = 0;
}

static int32_t ac_med(int32_t *v, int n)
{
    for (int i = 1; i < n; i++) { int32_t x = v[i]; int j = i - 1; while (j >= 0 && v[j] > x) { v[j + 1] = v[j]; j--; } v[j + 1] = x; }
    return v[n / 2];
}

/* Coarse scan result: rms[i] is the level at nominal + (i - AC_SPAN) MHz (0 = no reading). Returns the trim in MHz to move to,
 * 0 when nothing is clearly stronger than the nominal (+3 dB). *found: 0 when no transmitter was seen at all (nothing usable read,
 * or all within ~6 dB of the floor): then the scan says nothing about where to be. */
static int32_t ac_coarse(const uint32_t *raw, int *found)
{
    *found = 0;
    /* a transmitter is a plateau several MHz wide; the radio also shows single-step spikes 10x the floor with nothing on air (seen
       2026-12-12 at label -4, +1 and +5). The lowest of each step and its two neighbours keeps a plateau and drops a spike. */
    uint32_t rms[AC_NSTEP];
    for (int i = 0; i < AC_NSTEP; i++) {
        uint32_t v = raw[i];
        if (i > 0 && raw[i - 1] < v) v = raw[i - 1];
        if (i < AC_NSTEP - 1 && raw[i + 1] < v) v = raw[i + 1];
        rms[i] = v;
    }
    uint32_t mx = 0, mn = 0xffffffffu; int im = AC_SPAN;
    for (int i = 0; i < AC_NSTEP; i++) { if (rms[i] > mx) { mx = rms[i]; im = i; } if (rms[i] && rms[i] < mn) mn = rms[i]; }
    uint32_t c = rms[AC_SPAN];
    if (!mx || !c) return 0;
    if ((uint64_t)mx < (uint64_t)mn * 2u + 400u) return 0;                    /* not a transmitter: within ~6 dB of the floor (the channel
                                                                                  search's rule; noise alone moved it 2 MHz on 2026-12-12) */
    *found = 1;
    if ((uint64_t)mx * 10u < (uint64_t)c * 14u) return 0;                     /* under +3 dB over the nominal: the nominal */
    int l = im, r = im;                                                         /* the plateau: neighbours within 1 dB of the best */
    while (l > 0 && (uint64_t)rms[l - 1] * 10u >= (uint64_t)mx * 9u) l--;
    while (r < AC_NSTEP - 1 && (uint64_t)rms[r + 1] * 10u >= (uint64_t)mx * 9u) r++;
    return (int32_t)((l + r) / 2) - AC_SPAN;
}

static int32_t ac_clamp(int32_t t) { return t > AC_MAX_TRIM ? AC_MAX_TRIM : t < -AC_MAX_TRIM ? -AC_MAX_TRIM : t; }

/* Called once per main-loop pass (~100 ms). live: a picture is seen now. o: this pass's measurement, or 0 when the daemon did not take
 * one (it takes one only when ac_wants_meas says so). Returns AC_NONE, AC_SCAN (scan, then call ac_scanned) or AC_TUNE (tune to
 * nominal + a->trim). */
static int ac_wants_meas(const ac_t *a) { return a->st == AC_WAITPIC || a->st == AC_MEASURE || a->st == AC_CHECK || (a->st == AC_DONE && a->wdue); }

/* retune by mid (kHz, where the transmitter is) in the direction the sign says, and check the result */
static int ac_go(ac_t *a, uint32_t now, int32_t mid)
{
    int32_t s = AC_STEP(mid);                                              /* MHz, rounded */
    if (!s) s = mid < 0 ? -1 : 1;
    a->mid0 = mid; a->step = s; a->trim0 = a->trim; a->n = 0;
    a->trim = ac_clamp(a->trim + a->sign * s);
    if (a->trim == a->trim0) return AC_NONE;                                 /* at the limit already */
    a->tries = 1; a->st = AC_CHECK; a->t_mark = now;
    return AC_TUNE;
}

static int ac_tick(ac_t *a, uint32_t now, int live, const live_off_t *o)
{
    if (live) a->t_live = now;
    if (a->st == AC_DONE || a->st == AC_WAITPIC) a->quiet = 0;
    if ((a->st == AC_SETTLE || a->st == AC_MEASURE || a->st == AC_CHECK) && now - a->t_busy >= AC_GIVEUP_MS) { a->st = AC_DONE; a->nopic = 0; return AC_NONE; }
    switch (a->st) {
    case AC_WAITPIC:
        if (live) { a->st = AC_SETTLE; a->t_mark = a->t_busy = now; a->n = 0; a->rounds = 0; a->t_move = 0; return AC_NONE; }
        /* A move made without a picture is a guess (a scan plateau may be another transmitter or a spur; the VTX may be switched on
           later, at its label). Seen 2026-12-12: the scan moved to +7 MHz, the VTX came on at its label and was outside the filter, and
           the mean-based tries chased noise (+9, +5, +7) for 15 s. A guess that has brought no picture in AC_BACK_MS goes back. */
        if (a->t_move && a->trim != 0 && now - a->t_move >= AC_BACK_MS) { a->trim = 0; a->t_move = 0; a->n = 0; a->nopic = 0; a->t_scan = now ? now : 1u; return AC_TUNE; }
        /* no picture, but a transmitter near enough to pull the FM mean (noise alone averages ~0): it says where and how far */
        if (o && o->n >= 10000u && now - a->t_pick >= AC_SKIP_MS && a->trim == 0 && (!a->t_mean || now - a->t_mean >= AC_BACK_MS * 2u)) {
            a->mid[a->n] = o->mean_khz;
            if (++a->n >= AC_NMEAS) {
                int32_t m = ac_med(a->mid, a->n); a->n = 0;
                if (m <= -AC_FINE_KHZ || m >= AC_FINE_KHZ) { a->nopic = 1; a->t_busy = now; a->t_mean = now ? now : 1u; int r = ac_go(a, now, m); if (r != AC_NONE) { a->t_move = now; return r; } a->st = AC_WAITPIC; }
            }
        }
        if (now - a->t_pick >= AC_WAIT_MS && (!a->t_scan || now - a->t_scan >= AC_RESCAN_MS)) { a->t_scan = now ? now : 1u; return AC_SCAN; }
        return AC_NONE;
    case AC_SETTLE:
        if (!live) {                                                           /* settles only on a steady picture */
            a->t_mark = now;
            if (now - a->t_live >= AC_BACK_MS) { a->st = AC_WAITPIC; a->t_pick = now - AC_WAIT_MS; }   /* it went away: look again */
            return AC_NONE;
        }
        if (now - a->t_mark >= AC_SETTLE_MS) { a->st = AC_MEASURE; a->n = 0; }
        return AC_NONE;
    case AC_MEASURE:
    case AC_CHECK: {
        if (a->st == AC_CHECK && !live) {
            if (now - a->t_mark < AC_BACK_MS) return AC_NONE;
            goto lost;                                                         /* the picture did not come back */
        }
        if (!live) { a->st = AC_SETTLE; a->t_mark = now; return AC_NONE; }
        if (a->st == AC_CHECK && now - a->t_mark < AC_SKIP_MS) return AC_NONE;
        if (!o || o->n < 10000u) return AC_NONE;
        if (o->hi_khz - o->lo_khz > LO_SWING_MAX) {                            /* sync seen but the swing is cut or noisy (VTX ~4 MHz off,
                                                                                  2026-12-12): the mean still says where; edges unknown */
            a->mid[a->n] = o->mean_khz; a->lo[a->n] = a->hi[a->n] = 0;   /* (also a weak, noisy picture: then the mean is ~0 and nothing moves) */
        } else { a->mid[a->n] = (o->lo_khz + o->hi_khz) / 2; a->lo[a->n] = o->lo_khz; a->hi[a->n] = o->hi_khz; }
        if (++a->n < AC_NMEAS) return AC_NONE;
        int32_t mid = ac_med(a->mid, a->n), lo = ac_med(a->lo, a->n), hi = ac_med(a->hi, a->n);
        a->n = 0;
        if (a->st == AC_MEASURE) {
            if (mid > -AC_FINE_KHZ && mid < AC_FINE_KHZ && lo > -AC_EDGE_KHZ && hi < AC_EDGE_KHZ) { a->st = AC_DONE; return AC_NONE; }
            a->nopic = 0;
            int r = ac_go(a, now, mid); if (r == AC_NONE) a->st = AC_DONE;
            return r;
        }
        /* AC_CHECK: did it get better? Made without a picture: a picture now is better; measure it as after a pick */
        if (a->nopic) { a->nopic = 0; a->tries = 0; a->st = AC_SETTLE; a->t_mark = now; return AC_NONE; }
        int32_t m0 = a->mid0 < 0 ? -a->mid0 : a->mid0, m1 = mid < 0 ? -mid : mid;
        if (a->quiet ? m1 + AC_GAIN_KHZ <= m0 : m1 < m0) {                  /* yes: keep it, and the sign was right (the watch's step: clearly) */
            /* still well off (seen: 5662 -> 5659 for a VTX at 5657.5)? one more step from here */
            if (++a->rounds < AC_ROUNDS && (mid <= -AC_FINE_KHZ || mid >= AC_FINE_KHZ || lo < -AC_EDGE_KHZ || hi > AC_EDGE_KHZ)) {
                int r = ac_go(a, now, mid); if (r != AC_NONE) return r;
            }
            a->st = AC_DONE; return AC_NONE;
        }
    lost:
        if (a->quiet) { a->trim = a->trim0; a->st = AC_DONE; a->tries = 3; a->quiet = 0; a->t_watch = now; return AC_TUNE; }   /* the watch's step did not help: back */
        if (a->nopic) { a->trim = a->trim0; a->st = AC_DONE; a->tries = 3; a->nopic = 0; a->t_move = 0; return AC_TUNE; }   /* a try without a picture that brought none: straight back */
        if (a->tries == 1) {                                                   /* other direction: the sign is the other way */
            a->sign = -a->sign; a->trim = ac_clamp(a->trim0 + a->sign * a->step); a->tries = 2; a->t_mark = now; a->n = 0;
            return AC_TUNE;
        }
        a->trim = a->trim0; a->st = AC_DONE; a->tries = 3; a->sign = -a->sign; a->nopic = 0;  /* neither helped: back to the start, sign as before */
        return AC_TUNE;
    }
    case AC_DONE:
        if (live) {
            a->t_live = now;
            if (!a->wdue) { if (now - a->t_watch >= AC_WATCH_MS) a->wdue = 1; return AC_NONE; }     /* a measurement is taken next pass */
            if (!o || o->n < 10000u) return AC_NONE;
            a->wdue = 0; a->t_watch = now;
            const int32_t F = AC_FINE_KHZ + AC_WATCH_MARGIN, E = AC_EDGE_KHZ + AC_WATCH_MARGIN, m = (o->lo_khz + o->hi_khz) / 2;
            int off = o->hi_khz - o->lo_khz <= LO_SWING_MAX && (m <= -F || m >= F || o->lo_khz < -E || o->hi_khz > E);
            /* each one must be a clean swing that is off, the same way as the last: noise or a weak picture rarely gives five */
            if (!off || (a->wn && (m < 0) != (a->wmid < 0))) { a->wn = 0; return AC_NONE; }
            if (!a->wn) { a->wlo0 = a->wlo1 = o->lo_khz; a->whi0 = a->whi1 = o->hi_khz; }
            if (o->lo_khz < a->wlo0) a->wlo0 = o->lo_khz; if (o->lo_khz > a->wlo1) a->wlo1 = o->lo_khz;
            if (o->hi_khz < a->whi0) a->whi0 = o->hi_khz; if (o->hi_khz > a->whi1) a->whi1 = o->hi_khz;
            if (a->wlo1 - a->wlo0 > AC_WATCH_SPREAD || a->whi1 - a->whi0 > AC_WATCH_SPREAD) { a->wn = 0; return AC_NONE; }   /* not steady: noise */
            a->wmid = a->wn ? (a->wmid * a->wn + m) / (a->wn + 1) : m;
            if (++a->wn < AC_WATCH_N) return AC_NONE;
            a->wn = 0;
            if (a->t_refix && now - a->t_refix < AC_REFIX_MS) return AC_NONE;
            a->t_refix = now ? now : 1u; a->quiet = 1; a->nopic = 0; a->rounds = 1; a->t_busy = now;   /* rounds 1: one step, no second */
            { int r = ac_go(a, now, a->wmid); if (r != AC_NONE) return r; }
            a->st = AC_DONE; a->quiet = 0; return AC_NONE;
        }
        a->wn = 0; a->wdue = 0;
        if (now - a->t_live >= AC_REARM_MS) {                                   /* the next transmitter may sit elsewhere: look again */
            a->st = AC_WAITPIC; a->n = 0; a->tries = 0; a->t_pick = now - AC_WAIT_MS; a->t_scan = 0;
        }
        return AC_NONE;
    default:
        return AC_NONE;
    }
}

/* 1 while the pilot should wait: from the pick until the first look (or the first scan, when there is no picture), and while the
 * picture is being measured and corrected. Shown on screen as "calibrating". */
static int ac_busy(const ac_t *a)
{
    if (a->quiet) return 0;                                                    /* the watch's correction: no message */
    return a->st == AC_SETTLE || a->st == AC_MEASURE || a->st == AC_CHECK || (a->st == AC_WAITPIC && !a->t_scan);
}

/* the daemon scanned: rms as in ac_coarse. Returns AC_TUNE if it should move, else AC_NONE. A scan that saw no transmitter leaves the
 * tuning alone: seen 2026-12-13, between two flights (drone off, 10 s without a picture, so the search started again) the scan heard
 * only noise and moved from the -1 MHz measured on the VTX's picture back to the label. */
static int ac_scanned(ac_t *a, const uint32_t *rms, uint32_t now)
{
    int found; int32_t t = ac_clamp(ac_coarse(rms, &found));
    if (!found || t == a->trim) return AC_NONE;
    a->trim = t; a->t_move = t ? (now ? now : 1u) : 0; return AC_TUNE;
}
#endif
