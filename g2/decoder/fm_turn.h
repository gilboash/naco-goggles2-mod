/* fm_turn.h - keeps the video inside the range of the half-rate FM samples. Pure logic. License: MIT.
 *
 * At 7.68 MS/s a phase step holds +-3.84 MHz (int8, 128 = pi, 30 kHz a step); the video needs about 5.3 MHz of that (sync tip to
 * white, R8 VTX, 2026-12-21). A transmitter 1 MHz off its label pushes one end past the edge, where it comes back in at the other:
 * sync tips turn into white and the picture is gone, or whites into black speckles. The value is only turned, not lost: adding a
 * constant (mod 256) turns it back, as long as the video fits the circle.
 * The constant comes from the histogram, by finding the sync tip: whatever the camera sees, the signal rests there for 7 % of the
 * time, in a narrow heap with an empty step (about 1 MHz) above it and the whole picture above that. It is turned to FT_SYNC, where it
 * sat in all recordings that decode well. (Until 2026-12-21 the widest empty stretch was taken for the edge. A bright scene
 * fills that one, the gap between sync tip and black won, and the picture came out dark, inverted and torn.)
 * The turn changes the picture's level, so it moves only when the heap has moved by FT_MOVE and says so FT_AGREE times in a row. */
#ifndef FM_TURN_H
#define FM_TURN_H
#include <stdint.h>
#include <string.h>
#ifndef FT_SYNC
#define FT_SYNC   (-104)       /* where the sync tip belongs, steps: -3.12 MHz. It was -95 until 2026-12-22: right for a 5.3 MHz signal,
                                  but the R6 transmitter's is 7.6 MHz (fm_unwrap.h) and every step lower keeps a step more of white inside.
                                  Three 8 s captures, damaged pixels in whites: -95 12 %, -104 5 %, -112 3 %; but at -112 the weak one
                                  (first receiver alone) loses sync in 2 % of its bands, at -104 in none more than before */
#endif
#define FT_MOVE   10           /* 0.3 MHz */
#define FT_AGREE  3
#define FT_NEAR   40           /* 1.2 MHz: a heap this close to the tip in use is the tip, whatever else looks like one. A dark scene's black
                                  level, come round the circle, scored higher than the real tip for 0.2 s, the turn went there and sync was
                                  gone for 2 s (live 2026-12-23, jump-1.bin); the tip itself wanders 0.6 MHz with the scene's brightness */
#define FT_FAR    10           /* looks in a row (0.5 s) before the turn goes to a heap farther away than that */
#define FT_RECS   32           /* records (1.5 ms each) in one look: 48 ms, three fields */
typedef struct { uint32_t h[256]; int recs, turn, cand, agree, ok, centre, blank, locked; } ft_t;   /* ok: the last look saw a sync tip; centre: middle of the video, steps, before the turn;
                                                                                         blank: the blank level (where the colour burst rides), steps, before the turn */

static int ft_wrap(int v) { return ((v + 128) & 255) - 128; }
/* one record of n raw samples. Returns 1 when t->turn has changed. */
static int ft_feed(ft_t *t, const int8_t *s, uint32_t n)
{
    for (uint32_t i = 0; i < n; i += 7) t->h[(uint8_t)(s[i] + 128)]++;
    if (++t->recs < FT_RECS) return 0;
    uint32_t c[256 * 3 + 1]; c[0] = 0;                    /* running sum, three times round */
    for (int i = 0; i < 256 * 3; i++) c[i + 1] = c[i] + t->h[i & 255];
    const int tot = (int)c[256], cur = ft_wrap(FT_SYNC - t->turn); int best = 0, at = -1, bestn = 0, atn = -1;
    for (int i = 0; i < 256; i++) {                       /* a heap at step i? s: in it, g: the gap above, k: black, v: all of the picture */
#define FT_M(a, b) ((int)(c[256 + i + (b)] - c[256 + i + (a)]))
        const int s1 = FT_M(-8, 8), g = FT_M(14, 30), k = FT_M(34, 90), v = FT_M(30, 170);
#undef FT_M
        if (s1 * 25 <= tot || s1 * 9 >= tot || g * 50 >= tot || g * 4 >= s1 || k * 20 <= tot) continue;
        int d = s1 - tot / 15; if (d < 0) d = -d;
        const int sc = v - 3 * g - 3 * d; if (sc > best) { best = sc; at = i; }
        const int off = ft_wrap(i - 128 - cur); if (t->locked && off >= -FT_NEAR && off <= FT_NEAR && sc > bestn) { bestn = sc; atn = i; }
    }
    if (atn >= 0 && bestn > tot / 4 && bestn * 2 >= best) { at = atn; best = tot; }      /* the tip in use is still there, and no other heap is twice as good (a wrong first lock must not hold) */
    t->ok = at >= 0 && best > tot / 2;                    /* noise alone has no such heap */
    int pos = 0;
    if (t->ok) { int64_t m = 0, n = 0; for (int w = -12; w <= 12; w++) { const int64_t x = t->h[(at + w) & 255]; m += w * x; n += x; } pos = at - 128 + (int)(m / (n ? n : 1)); }
    if (t->ok) {                                          /* blank: the first heap above the gap. 44 steps above the tip with a tired battery in the
                                                             transmitter, 72 with a fresh one (R6, 2026-12-22); it holds the porches, 8 % of the time */
        uint32_t x[80]; int bw = -1;                      /* sums of 7 steps, 26..105 above the tip */
        for (int w = 0; w < 80; w++) { x[w] = 0; for (int k = -3; k <= 3; k++) x[w] += t->h[(pos + 128 + 26 + w + k) & 255]; }
        for (int w = 5; w < 72 && bw < 0; w++) {          /* the first one that holds 2.5 % and has nothing higher within 5 steps */
            if (x[w] * 40u < (uint32_t)tot) continue;
            int top = 1; for (int k = -5; k <= 5; k++) if (x[w + k] > x[w]) top = 0;
            if (top) bw = w + 26;
        }
        if (bw < 0) bw = 60;
        t->blank = ft_wrap(pos + bw);
    }
    memset(t->h, 0, sizeof t->h); t->recs = 0;
    if (!t->ok) { t->agree = 0; return 0; }
    int want = ft_wrap(FT_SYNC - pos); t->centre = ft_wrap(pos + 95);      /* as measured with the tip at -95: fm_centre.h aims by it */
    if (t->agree && (ft_wrap(want - t->cand) > FT_MOVE || ft_wrap(want - t->cand) < -FT_MOVE)) t->agree = 0;
    t->cand = want; t->agree++;
    int d = ft_wrap(want - t->turn); if (d < 0) d = -d;
    if (t->agree < (t->locked && d > FT_NEAR ? FT_FAR : FT_AGREE) || d < FT_MOVE) return 0;
    t->turn = want; t->agree = 0; t->locked = 1; return 1;
}
#endif
