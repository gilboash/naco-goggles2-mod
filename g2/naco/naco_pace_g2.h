/* naco_pace_g2.h - the panel at the camera's field rate, each row scanned out just after it was drawn.
 *
 * DJI runs this panel at 100.08 Hz (237.6 MHz, 2135 x 1112): 59.94 fields a second were shown for 2, 2, 1, ... refreshes, so motion was
 * uneven. The G3 has the same pixel clock and solved it: everything from "vsync times" on is goggles/view/naco_view.c, unchanged but for
 * where g_xb starts (this panel: 2034 and 2015 us, measured 2026-12-24; from 0 the first two moves of a run landed 2 ms late). Different here:
 * the timing record is read from the panel first and only the totals and the vertical sync's place are changed (libduml_hal.so of
 * 81.97 hands all 13 words to the driver as they come). In force until timing_restore(), or a restart. License: MIT. */
#define CLK_KHZ 237600u
#define H_NTSC 3465u
#define V_NTSC 1144u
#define H_PAL 4017u
#define V_PAL 1183u
#define MODE_OWN 1000u            /* what the mode reads as once a timing of our own is set (G3) */
#define MODE_DEFAULT 2011u        /* this panel's own mode (read on 2026-12-21) */
static uint32_t g_H0 = H_NTSC, g_V0 = V_NTSC; static int g_vpal;
static int (*h_wait)(void *), (*h_tget)(void *, uint32_t *), (*h_tset)(void *, uint32_t *), (*h_tdget)(void *, uint32_t *), (*h_tdset)(void *, uint32_t *);
static struct { uint32_t own[64], mode0, H, V; int ok, timing_ours; } T;
#define D_H T.H
#define D_V T.V

/* the calls and the panel's own timing; 0 = it is what is expected and may be changed */
static int timing_open(void *lib)
{
#define S(v, n) if (!(*(void **)&v = dlsym(lib, n))) { LOG("missing %s", n); return -1; }
    S(h_wait, "duss_hal_display_wait_sync_signal") S(h_tget, "duss_hal_display_timing_get") S(h_tset, "duss_hal_display_timing_set")
    S(h_tdget, "duss_hal_display_timing_detail_get") S(h_tdset, "duss_hal_display_timing_detail_set")
#undef S
    uint32_t m[64] = { 0 }, *t = T.own;
    if (h_tget(D.disp, m) || h_tdget(D.disp, t)) { LOG("panel timing not readable"); return -1; }
    T.mode0 = m[0] == MODE_OWN || !m[0] ? MODE_DEFAULT : m[0];
    LOG("panel: mode %u; %u kHz, %u %u %u %u, %u, %u %u %u %u, %u %u %u", m[0], t[0], t[1], t[2], t[3], t[4], t[5], t[6], t[7], t[8], t[9], t[10], t[11], t[12]);
    if (t[0] != CLK_KHZ || t[1] != 1920 || t[6] != 1080 || t[2] < 1920 || t[3] <= t[2] || t[4] < t[3] || t[7] < 1080 || t[8] <= t[7] || t[9] < t[8]) { LOG("panel timing is not as expected: left alone"); return -1; }
    T.ok = 1; return 0;
}
static int timing(uint32_t h, uint32_t v)
{
    if (!T.ok || h < H_NTSC - 60 || h > H_PAL + 60 || v < V_NTSC - 20 || v > V_PAL + 80) return -1;
    uint32_t t[64]; memcpy(t, T.own, sizeof t);
    t[4] = h; t[7] = v - 16; t[8] = v - 14; t[9] = v;            /* vertical sync 16 rows before the end, as DJI's own and the G3's */
    if (h_tdset(D.disp, t)) return -1;
    T.H = h; T.V = v; T.timing_ours = 1; return 0;
}
static void timing_restore(void)
{
    if (!T.timing_ours) return;
    uint32_t m[64] = { T.mode0 }; int r = h_tset(D.disp, m); T.timing_ours = 0; LOG("panel back to mode %u: %d", T.mode0, r);
}

/* ---- vsync times ---- */
#define VN 256
static volatile long g_vt[VN]; static volatile uint32_t g_vn;
static uint32_t g_vlast;   /* vsync number of the last timing change (the frame times before it differ) */     /* g_vt[k % VN]: time of vsync k */
static void *vsync_thread(void *x)
{
    (void)x;
    struct sched_param sp = { .sched_priority = 20 }; pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp);
    while (!g_stop) { if (h_wait(D.disp)) { usleep(5000); continue; } g_vt[(g_vn + 1) % VN] = us_now(); __sync_synchronize(); g_vn++; }
    return 0;
}

/* True time of vsync number `at`, from vsyncs lo..hi (all at frame time per): a wake-up is only ever late, so the earliest of them,
 * each moved to `at` by whole frames, is the best estimate (thread wake-up jitter is up to ~0.9 ms here). */
static double vs_fit(uint32_t at, uint32_t lo, uint32_t hi, double per)
{
    if (hi - lo >= VN - 8) lo = hi - (VN - 8);
    double best = 1e300;
    for (uint32_t k = lo; k != hi + 1; k++) { double t = (double)g_vt[k % VN] + ((double)at - (double)k) * per; if (t < best) best = t; }
    return best;
}

/* ---- pacing ----
 * slack of a band = when the scan reaches its first row - when it was ready. Kept per field as the smallest of its bands; the
 * controller wants the low end of the last fields at PACE_SLACK_US. */
static int PACE_SLACK_US = 3500;   /* --slack N. Was 2000: the low end landed 1.1-1.7 ms lower than aimed (548, 350, 611, 821, 858 us), below PACE_LOW_US, so
                                     nearly every move was followed by a second one, two more blinks (0.5.30, 2026-12-25) */
#define PACE_LOW_US 1000          /* below this (or above PACE_HIGH_US), correct. Was 300: at 0.1-0.5 ms some 3 bands in 5 s came late */
#define PACE_HIGH_US 9000          /* was 5000, then 7000: the low end wanders some ms on its own, every move costs two blinks, and early does no
                                     harm: 0.5.30 moved in flight at 7277 us with no band late. Must stay below the 0.6 of a frame in low_end */
#define LINE_NS(h) ((double)(h) * 1e6 / CLK_KHZ)     /* one panel line, ns */
static int g_pace = 1;
static struct { int st; long t_live, t_next; int n; double s[64]; int tries; double rate_ppm; double s0; long ts0; long tlast; double mlast; } P;

static long g_tc[3];             /* when the last three corrections were made */
/* The picture is back after there was none: the transmitter was switched off and on, so its pictures now start at another moment and
 * the lock has to be found again at once. 2026-12-25, 0.5.22: three corrections had been made at the start, the drone was restarted twice,
 * and the limit of three a minute held the next one back for 14 s; 1470 of 1640 bands in 5 s reached the panel late (the user: "completely
 * blurry on movement"). */
static void pace_fresh(void) { g_tc[0] = g_tc[1] = g_tc[2] = 0; P.n = 0; P.ts0 = 0; P.tries = 0; P.t_next = 0; }

static double frame_us(void) { return (double)D_H * D_V * 1e3 / CLK_KHZ; }

/* the slack of a band ready at time tr whose first output row is r: the next scan of r after tr */
static double slack(long tr, int r)
{
    uint32_t n = g_vn; double f = frame_us();
    double tv = n > g_vlast + 16 ? vs_fit(n, n - 15, n, f) : (double)g_vt[n % VN];
    double s = (tv + (16.0 + r) * LINE_NS(D_H) / 1000.0) - (double)tr;
    while (s < 0) s += f;
    while (s >= f) s -= f;
    return s;
}

/* The low end of a field's slacks. A slack is only known up to a whole frame: a band that just missed its scan reads as nearly a frame early.
 * Until 0.5.25 the smallest was taken as it came (most bands late and one in time read "a little low"); until 0.5.29 every band above 0.6 of a
 * frame counted as late, so bands that were merely 10.2 ms early read as -6.5 ms, and the "correction" made them late: three moves, three
 * blinks in 4 s (2026-12-25, late 0 in the 5 s before). Now the bands are taken round their own middle, and only the low end is judged. */
typedef struct { double mid, low; int set, n; } low_t;
static low_t g_low;
static void low_band(low_t *t, double sl)
{
    const double f = frame_us(); if (!t->set) { t->mid = sl; t->set = 1; t->n = 0; }
    double d = sl - t->mid; if (d > f / 2) d -= f; else if (d < -f / 2) d += f;
    if (!t->n || t->mid + d < t->low) t->low = t->mid + d;
    t->n++; t->mid += 0.05 * d;                 /* wrapped in low_end, between fields */
}
static double low_end(low_t *t)
{
    const double f = frame_us(); double l = t->low; while (l < 0) l += f; while (l >= f) l -= f;
    while (t->mid < 0) t->mid += f; while (t->mid >= f) t->mid -= f;
    return l > 0.6 * f ? l - f : l;
}

/* Move the phase by d us (later scans) with two timing changes, closed on the vsyncs themselves: the first one lengthens every frame by
 * PACE_DV lines; once it shows (a long frame: the change itself costs ~7.5 ms, measured), the second one is sent right after the vsync
 * whose prediction lands nearest: it applies at the next vsync, and that frame is again ~7.5 ms longer (taken as the first's). Each
 * change shows as one long frame (a blink). Blocks for up to ~0.5 s. Returns the predicted error, us. */
#define PACE_DV 60
static int g_moves;   /* phase moves so far: the typical slack starts again after one */
static uint32_t g_wantH = H_NTSC, g_wantV = V_NTSC;   /* the rate to take with the next phase move (drift correction) */
static double g_xb = 2020;   /* how much longer the long frame of the second change is than that of the first, learned */
static double shift_phase(double d, double x_unused)
{
    (void)x_unused;
    const double P0 = frame_us(), PA = (double)D_H * (D_V + PACE_DV) * 1e3 / CLK_KHZ;
    const uint32_t v0 = D_V;
    uint32_t k = g_vn; while (g_vn == k && !g_stop) usleep(300);
    k = g_vn; const double Tref = vs_fit(k, k > g_vlast + 16 ? k - 15 : g_vlast + 1, k, P0);
    if (timing(D_H, v0 + PACE_DV)) return 1e9;
    uint32_t kl = 0;                                   /* the long frame ends at vsync kl */
    for (uint32_t w = 0; w < 6 && !g_stop; w++) {
        uint32_t c = g_vn; while (g_vn == c && !g_stop) usleep(300);
        double fr = (double)(g_vt[g_vn % VN] - g_vt[(g_vn - 1) % VN]);
        if (fr > P0 + 3000.0) { kl = g_vn; break; }
    }
    if (!kl) { timing(D_H, v0); g_vlast = g_vn; LOG("phase: no long frame seen"); return 1e9; }
    const double tpre = vs_fit(kl - 1, k, kl - 1, P0);  /* the vsync before the long frame */
    double err = 0, X = 0;
    for (int f = 0; f < 45 && !g_stop; f++) {
        uint32_t c = g_vn; while (g_vn == c && !g_stop) usleep(300);
        c = g_vn; if (c < kl + 3) continue;            /* a few frames at the new length first, for the fit */
        const double tj = vs_fit(c, kl, c, PA);
        X = vs_fit(kl, kl, c, PA) - tpre - PA;         /* the first change's extra time */
        /* sent now: applies at the next vsync (tj + PA); that frame lasts P0 + the second change's extra time */
        double t2 = tj + PA + P0 + X + g_xb;
        double r = fmod(t2 - Tref - d, P0); if (r < 0) r += P0; if (r > P0 / 2) r -= P0;
        if (fabs(r) <= 0.5 * (PA - P0) + 1.0 || f == 44) { err = r; break; }
    }
    timing(g_wantH, g_wantV);   /* back, at the corrected rate if the drift asked for one */
    uint32_t kb = g_vn;
    /* the second change's own long frame, for the next time */
    uint32_t kl2 = 0;
    for (uint32_t w = 0; w < 4 && !g_stop; w++) {
        uint32_t c = g_vn; while (g_vn == c && !g_stop) usleep(300);
        double fr = (double)(g_vt[g_vn % VN] - g_vt[(g_vn - 1) % VN]);
        if (fr > P0 + 3000.0) { kl2 = g_vn; break; }
    }
    double XB = 0;
    if (kl2) {
        /* (runs in the mover thread: the picture is drawn meanwhile) */
        uint32_t c = kl2; while (g_vn < kl2 + 8 && !g_stop) usleep(1000); c = g_vn;
        XB = vs_fit(kl2, kl2, c, P0) - vs_fit(kl2 - 1, kl + 1, kl2 - 1, PA) - P0;
        g_xb += 0.5 * ((XB - X) - g_xb);
    }
    (void)kb;
    g_vlast = g_vn;
    g_moves++;
    LOG("phase: moved by %.0f us (first change %.0f us, second %.0f us, predicted error %.0f us)", d, X, XB, err);
    return err;
}

/* Phase moves run in their own thread: a move watches 50-60 vsyncs, and while the main loop did that no band was drawn, so the
 * picture stopped for 0.3-0.65 s and a burst of late bands followed (measured 2026-12-13: these were the hiccups in flight). */
static volatile int g_moving; static volatile double g_move_d; static pthread_mutex_t g_mv_mx = PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t g_mv_cv = PTHREAD_COND_INITIALIZER;
static void *mover_thread(void *x)
{
    (void)x;
    for (;;) {
        pthread_mutex_lock(&g_mv_mx);
        while (!g_moving && !g_stop) pthread_cond_wait(&g_mv_cv, &g_mv_mx);
        pthread_mutex_unlock(&g_mv_mx);
        if (g_stop) break;
        shift_phase(g_move_d, 0);
        __sync_synchronize(); g_moving = 0;
    }
    return 0;
}
static void move_start(double d) { pthread_mutex_lock(&g_mv_mx); g_move_d = d; g_moving = 1; pthread_cond_signal(&g_mv_cv); pthread_mutex_unlock(&g_mv_mx); }

/* the vertical (and horizontal) totals nearest to a frame time of f_us */
static void match_rate(double f_us)
{
    uint32_t bh = D_H, bv = D_V; double best = 1e9;
    for (uint32_t h = g_H0 - 45; h <= g_H0 + 45; h++) {
        uint32_t v = (uint32_t)(f_us * CLK_KHZ / 1e3 / h + 0.5);
        if (v < g_V0 - 16 || v > g_V0 + 16) continue;
        double e = fabs((double)h * v * 1e3 / CLK_KHZ - f_us);
        if (e < best) { best = e; bh = h; bv = v; }
    }
    if (bh != g_wantH || bv != g_wantV) { g_wantH = bh; g_wantV = bv; LOG("rate: %u x %u = %.4f Hz (asked %.4f), with the next phase move", bh, bv, CLK_KHZ * 1e3 / ((double)bh * bv), 1e6 / f_us); }
}

static void pace_field(double min_slack, long now)
{
    if (!g_pace) return;
    if (g_moving) { P.tlast = now; return; }   /* the timing is changing: nothing measured meanwhile */
    /* A gap in the fields (picture lost, the daemon stalled or restarted) moves the slack by milliseconds at once: that is not a
       drift. Before these guards, one such jump was read as ~270 ppm, the panel was set to 59.956 Hz and bands came late a frame
       (64-106 in 5 s, a shaking picture) until NACO was restarted. Start the drift measurement and the slack history again. */
    if (P.tlast && now - P.tlast > 3 * (long)frame_us()) { P.n = 0; P.ts0 = 0; LOG("pace: gap of %ld ms: drift measured again", (now - P.tlast) / 1000); }
    P.tlast = now;
    if (P.n < 64) P.s[P.n++] = min_slack; else { memmove(P.s, P.s + 1, 63 * sizeof P.s[0]); P.s[63] = min_slack; }
    if (P.n < 30 || now < P.t_next) return;
    double v[64]; int n = P.n; memcpy(v, P.s, n * sizeof v[0]);
    for (int i = 1; i < n; i++) { double x = v[i]; int j = i - 1; while (j >= 0 && v[j] > x) { v[j + 1] = v[j]; j--; } v[j + 1] = x; }
    double lo = v[n / 10], med = v[n / 2];
    /* drift: the median against time, between corrections. A jump of the median between two looks (one a field) is a step, not
       a drift: measured again from there. */
    if (P.ts0 && fabs(med - P.mlast) > 800) { LOG("pace: slack stepped %.0f us: drift measured again", med - P.mlast); P.ts0 = 0; }
    P.mlast = med;
    if (!P.ts0) { P.ts0 = now; P.s0 = med; }
    else if (now - P.ts0 > 20000000L) {
        double dslack_per_s = (med - P.s0) / ((now - P.ts0) / 1e6), ppm = dslack_per_s;   /* us per s = ppm */
        /* two crystal clocks are within tens of ppm: more is a step that slipped through; a correction is at most 40 ppm at a time */
        if (fabs(ppm) > 120) { LOG("drift %.1f ppm: not a drift, ignored", ppm); P.ts0 = now; P.s0 = med; goto steer; }
        if (dslack_per_s > 40) dslack_per_s = 40; else if (dslack_per_s < -40) dslack_per_s = -40;
        /* slack grows when the panel is slow (its scans come later each frame): shorten the frame by that much */
        double f = frame_us() * (1.0 - dslack_per_s / 1e6);
        LOG("drift %.1f us/s (%.1f ppm): rate corrected", dslack_per_s, ppm);
        match_rate(f);
        P.ts0 = now; P.s0 = med;
    }
steer:
    if (lo >= PACE_LOW_US && lo <= PACE_HIGH_US) return;
    /* never more than 3 corrections a minute: each blinks twice */
    long *const tc = g_tc; int recent = 0; for (int i = 0; i < 3; i++) recent += tc[i] && now - tc[i] < 60000000L;
    /* bands reaching the panel late tear the picture in movement: that is corrected at once, up to 8 times a minute; the limit of 3 is for trimming */
    static long te[8]; int urgent = 0; for (int i = 0; i < 8; i++) urgent += te[i] && now - te[i] < 60000000L;
    if (lo < 0 && urgent < 8) { memmove(te, te + 1, 7 * sizeof te[0]); te[7] = now; LOG("slack: low %.0f us, bands are late: corrected past the limit", lo); }
    else if (recent >= 3) { if (!P.tries) LOG("slack: low %.0f us, but 3 corrections in a minute: holding", lo); P.tries = 1; return; }
    P.tries = 0; memmove(tc, tc + 1, 2 * sizeof g_tc[0]); tc[2] = now;
    LOG("slack: low %.0f us, median %.0f: steering to %d", lo, med, PACE_SLACK_US);
    move_start(PACE_SLACK_US - lo);
    P.n = 0; P.ts0 = 0; P.t_next = now + 1500000L;
}
