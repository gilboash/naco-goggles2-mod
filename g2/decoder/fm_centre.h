/* fm_centre.h - the Goggles 2 side of the auto-centre (live_centre.h, as on the Goggles 3: copied unchanged). License: MIT.
 *
 * The G3 measures the swing's two ends in full-rate samples. Here the samples are half rate and turned (fm_turn.h), so the measure is
 * the middle of the video on the circle, ft.centre, and the ends are that +-FC_HALF_KHZ.
 * R8 recordings at seven tunings (2026-12-21, VTX about on its label): bands with sync 85 % at centre +2.7 MHz, 99 % at +1.8, 98 % at
 * +0.9, 97 % at -0.2, 99 % at -1.2, 14 % at about -2.2. The good stretch is -1.2..+1.8, so the aim is its middle, FC_AIM_KHZ.
 * With live_centre.h's limits (middle 1.5 MHz off, or an end past 4.0) a retune was asked for outside about -1.05..+1.65 MHz.
 * 2026-12-22 night, R6: that was judged by sync alone, and colour is lost long before. Three captures 1 MHz apart, the same minute:
 * centre +0.75 MHz (where the live runs sat: +0.9, no retune): no colour in 33 of 120 fields, in the rhythm of the radio's gain steps;
 * -0.27 MHz: none, bands with sync 2608/2615; -1.23 MHz: none, but 2583/2607. The clean live run of 18:48 sat at -0.33. So the aim is
 * -0.3 MHz, and a retune (1 MHz steps) is asked for from 0.6 MHz off: after it the transmitter is within 0.5. */
#ifndef FM_CENTRE_H
#define FM_CENTRE_H
#include "fm_turn.h"
#define AC_FINE_KHZ  600
/* 2026-12-23, after the first flight: every retune in every kept log, 12 starts: one step up was right each time. Three went two steps up and
 * lost the picture for 3 to 14 s, all on a first reading taken 0.4 s after the signal came (the VTX had just been switched on): blank read
 * -330, -60 and +30 kHz where it was about -1000 a moment later. So: a reading is the median of 2 s (fc_look), and one step at a time unless
 * it is far off. The watch wants 15 s of the same answer, so that a bright or dark scene, which moves blank by 0.9 MHz, does not retune in flight. */
#define AC_WATCH_N   15
#define AC_ROUNDS    3
#define AC_STEP(m)   ((m) > -2500 && (m) < 2500 ? ((m) < 0 ? -1 : 1) : ((m) + ((m) < 0 ? -500 : 500)) / 1000)
#include "live_centre.h"
#define FC_AIM_KHZ   (-300)
#define FC_HALF_KHZ  2650
/* 2026-12-23: the aim is not the middle of the video but where BLANK lies, because the colour burst rides on it. In the radio's overloaded gain
 * step (a third of the time) the phase wobbles at 4 x the carrier frequency (fm_wave.h), for carriers within 1.9 MHz of the centre. With blank at
 * 0.75..1.18 MHz either side, that wobble falls on the colour carrier (3.58 MHz, or 4.1 = 7.68 - 3.58), the burst is spoilt and the decoder drops
 * colour for that third. All recordings fit: blank at -0.78 (33 of 120 fields without colour), -0.81 (17 and 30 % of the pictures), about -0.7
 * (30 %); at -1.78, -1.88 and -2.78 none. The middle of the video says nothing about this: blank moves 0.9 MHz against it with the transmitter's
 * battery. So blank is aimed at FC_BLANK_KHZ, in the middle of the free stretch 1.2..2.6; steps are 1 MHz, so it ends within 0.5 of it. */
#define FC_BLANK_KHZ (-1900)
/* 2026-12-24, gain held (naco-gain): no overloaded step, so no wobble and nothing for blank to avoid; what counts again is that the swing fits,
 * the sync tip first. Live, E6, a fresh battery in the transmitter (tip to blank 2.1 MHz, so tip to white 7.35 of the 7.68 there are): blank read
 * -1110, the rule above stepped 1 MHz down, the tip went 0.4 MHz past the edge and 7-12 % of the bands lost sync for a minute (strips of the
 * picture at the wrong height). fc_tip: aim by the tip again, ft.centre at FC_AIM_KHZ as before 2026-12-23: the tip then lies 0.1..1.3 MHz inside
 * the edge. A swing that wide passes the other edge with its whites; fm_unwrap.h brings those back, a lost tip nothing does. */
/* 2026-12-24, wide samples (+-7.68 MHz, sender modes ..w): fc_low, the picture beside the radio's centre, as the VRX does it. The radio has a hole
 * there (first-order high pass, 157 kHz). Undoing it leaves a small error at each crossing, which beats with the carrier: waves to the right of
 * wherever the picture passes that brightness. Raw, R6: blank at -1650, the hole at 48 IRE, 22 % of the time within 160 kHz of it, waves on
 * walls and ceiling with either receiver; E6 tuned low: blank at +650, the hole at -12 IRE, 0.2 %, no waves. So blank is aimed at
 * FC_LOW_KHZ and the hole lies between black and the sync tip. Starts FC_LOW_MHZ below the label instead of stepping there. */
/* 2026-12-24 evening, R6 at nf 2655, a drone at the door: blank at +450, tip at -1040, the hole at -12 IRE, 2.2 % of the time near it, no waves on the
 * white wall; whites reach +3.5 MHz. The tip lies 1.5 MHz below blank, so the hole is midway at blank = +750; steps are 1 MHz: 250..1250. */
#define FC_LOW_KHZ   750
#define FC_LOW_MHZ   (-2)
/* 2026-12-25, the hole filled again (levw): the picture need not lie beside it, it must fit the band. E6, a drone 1.4 MHz higher than the other: blank read
 * 270 or 870 by turns, the tip lay at -1050 and whites, 6.2 MHz above it, past the band's edge at 4750: speckles in every light, pink walls. The other
 * drone, tip at -2500: clean. fc_fit: aim by the tip itself, at FC_TIP_KHZ; steps are 1 MHz, so it ends at -3400..-2200 and white at 2800..4000. */
#define FC_TIP_KHZ   (-2800)
#define FC_FIT_MHZ   (-1)
static int fc_tip, fc_low, fc_fit;
#define FC_LOOKS     20           /* one look per main-loop pass, 100 ms */
#define FC_NEED      14           /* so many of them must have seen the video */
#define FC_SPREAD    600          /* kHz: the middle 80 % of the looks lie this close together */
typedef struct { int32_t v[FC_LOOKS]; uint8_t ok[FC_LOOKS]; int i, n, valid, step; int32_t med, before; } fc_t;
static void fc_reset(fc_t *f) { f->i = f->n = f->valid = 0; }
/* one look: call every pass. f->valid, f->med: the median of the last 2 s, in kHz */
static void fc_look(fc_t *f, const ft_t *t)
{
    f->v[f->i] = (fc_fit ? ft_wrap(FT_SYNC - t->turn) : fc_tip && !fc_low ? t->centre : t->blank) * 30; f->ok[f->i] = t->ok != 0; f->i = (f->i + 1) % FC_LOOKS; if (f->n < FC_LOOKS) f->n++;
    int32_t s[FC_LOOKS]; int k = 0; f->valid = 0;
    if (f->n < FC_LOOKS) return;
    for (int a = 0; a < FC_LOOKS; a++) if (f->ok[a]) { int b = k++; while (b > 0 && s[b - 1] > f->v[a]) { s[b] = s[b - 1]; b--; } s[b] = f->v[a]; }
    if (k < FC_NEED || s[k - 1 - k / 10] - s[k / 10] > FC_SPREAD) return;
    f->med = s[k / 2]; f->valid = 1;
}
/* A retune by step MHz was sent. The radio answers "ok" to the message, not to the move: in the bad start of 2026-12-23 14:29 blank read the same
 * before and after a step of 2 MHz back. */
static void fc_sent(fc_t *f, int step) { f->step = f->valid ? step : 0; f->before = f->med; fc_reset(f); }
/* 1 once, when the first valid reading after it shows that nothing moved: send it again */
static int fc_missed(fc_t *f)
{
    if (!f->step || !f->valid) return 0;
    int32_t d = f->med - f->before; f->step = 0; return d > -400 && d < 400;
}
/* the measurement for ac_tick, or 0 when there is no steady one now */
static const live_off_t *fc_meas(const fc_t *f, live_off_t *o)
{
    if (!f->valid) return 0;
    int32_t mid = f->med - (fc_fit ? FC_TIP_KHZ : fc_low ? FC_LOW_KHZ : fc_tip ? FC_AIM_KHZ : FC_BLANK_KHZ);
    o->n = 20000u; o->mean_khz = mid; o->lo_khz = mid - FC_HALF_KHZ; o->hi_khz = mid + FC_HALF_KHZ; return o;
}
#endif
