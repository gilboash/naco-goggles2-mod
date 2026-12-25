/* centre_test.c - the auto-centre glue (decoder/fm_centre.h + live_centre.h) against a simulated transmitter.
 * cc -O2 -o centre_test centre_test.c && ./centre_test. License: MIT.
 * The transmitter is given by where BLANK lies at the label's tuning, kHz (the kept logs: -950..-1440). A picture while blank is within
 * -2.75..+0.3 MHz of the radio's centre (sync 99 % at both ends of what was seen: -2430, 0; none at -3000). */
#include <stdio.h>
#include <stdlib.h>
#include "../decoder/fm_centre.h"
typedef struct { const char *name; int blank, on, early, early_ms, drop, at, drift, scene, half; int lo, hi, max_tunes, max_dark; } tc_t;
/* on: ms when the transmitter comes on; early: what blank reads too high in its first early_ms; drop: which retune the radio ignores (0 none);
 * drift from ms at on; scene: blank swings by this much either way every half ms (camera turning; the first swing may cost one needless resend); max_dark: ms without a picture after the first one */
static int run(const tc_t *c, int *tunes, int *dark)
{
    ac_t a; ft_t t = { 0 }; fc_t f = { 0 }; ac_init(&a); ac_pick(&a, 1000); *tunes = 0; *dark = 0;
    uint32_t back = 0, good = 0; int real = 0, sent = 0, seen = 0;
    for (uint32_t ms = 1000; ms < 91000; ms += 100) {
        const int on = ms >= (uint32_t)c->on + 1000;
        int b = c->blank - real * 1000 + (rand() % 121 - 60) + (c->at && ms > (uint32_t)c->at ? c->drift : 0);
        if (c->scene) b += (ms / (uint32_t)c->half) & 1 ? c->scene : -c->scene;
        const int vis = on && b > -2750 && b < 300 && ms >= back;                 /* before the reading error: that is in the reading, not on the air */
        if (on && ms < (uint32_t)c->on + 1000 + (uint32_t)c->early_ms) b += c->early;
        t.ok = on && ms >= back && b > -3300 && b < 1500; t.blank = b / 30;
        good = vis ? good + 100 : 0; const int pic = good >= 2000; seen |= pic; if (seen && !vis) *dark += 100;     /* g2_live: two seconds in sync */
        fc_look(&f, &t);
        if (fc_missed(&f)) { real = a.trim; sent++; (*tunes)++; back = ms + 600; fc_reset(&f); a.t_mark = ms; a.n = 0; }
        live_off_t o; const live_off_t *po = ac_wants_meas(&a) ? fc_meas(&f, &o) : 0; const int was = a.trim;
        if (ac_tick(&a, ms, pic, po) == AC_TUNE) { (*tunes)++; if (++sent != c->drop) real = a.trim; back = ms + 600; fc_sent(&f, a.trim - was); }
    }
    return real;
}
int main(void)
{
    static const tc_t T[] = {
        /* name                              blank  on     early ems   drop at     drift  scene  half   lo hi tunes dark */
        { "usual start",                     -1200, 0,     0,    0,    0,   0,     0,     0,     0,     1, 1, 1, 700 },
        { "flight 14:29: VTX on at 11 s",    -1050, 11000, 720,  1500, 0,   0,     0,     0,     0,     1, 1, 1, 700 },
        { "range walk: read -60",            -950,  9000,  890,  1500, 0,   0,     0,     0,     0,     1, 1, 1, 700 },
        { "11:20: read +30",                 -1200, 1000,  1230, 1500, 0,   0,     0,     0,     0,     1, 1, 1, 700 },
        { "slow settling, 3 s",              -1050, 5000,  900,  3000, 0,   0,     0,     0,     0,     1, 1, 1, 700 },
        { "the radio ignores the retune",    -1050, 2000,  0,    0,    1,   0,     0,     0,     0,     1, 1, 2, 1400 },
        { "on the spot already",             -1900, 0,     0,    0,    0,   0,     0,     0,     0,     0, 0, 0, 0 },
        { "one too low",                     -2700, 0,     0,    0,    0,   0,     0,     0,     0,    -1,-1, 1, 1500 },
        { "two off",                          100,  0,     0,    0,    0,   0,     0,     0,     0,     2, 2, 2, 1400 },
        { "drifts 1.4 MHz while warming up",   -1200, 0,     0,    0,    0,   30000, 1400,  0,     0,     2, 2, 2, 1400 },
        { "flying: scene moves blank, fast",  -1200, 0,     0,    0,    0,   0,     0,     450,   2000,  0, 1, 2, 1400 },
        { "flying: scene moves blank, slow",  -1200, 0,     0,    0,    0,   0,     0,     450,   9000,  0, 1, 2, 1400 },
        { "nothing on the air",              -1200, 999999,0,    0,    0,   0,     0,     0,     0,     0, 0, 0, 0 },
    };
    int bad = 0;
    for (unsigned i = 0; i < sizeof T / sizeof *T; i++) for (int k = 0; k < 50; k++) {
        int n, d; srand((unsigned)k + 1u); int tr = run(&T[i], &n, &d), ok = tr >= T[i].lo && tr <= T[i].hi && n <= T[i].max_tunes && d <= T[i].max_dark;
        if (!k || !ok) printf("%s %-32s trim %+d MHz after %d retunes, dark %d ms (seed %d)\n", ok ? "ok " : "BAD", T[i].name, tr, n, d, k + 1);
        if (!ok) { bad++; break; }
    }
    printf("%d bad\n", bad); return bad != 0;
}
