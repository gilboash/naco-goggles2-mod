/* ---- live stream: decode while receiving ----
 * The caller keeps the radio's samples on one time line (missing samples filled in) and calls g3_live_strip every few dozen
 * lines with a window that ends at the newest sample and starts LIVE_CTX lines before the first line not drawn yet. The older
 * lines only feed the line clock, the black level and the colour reference. A line is given out once LIVE_AHEAD lines after it have
 * arrived, so its clock does not hang on one side only. The field position comes from the last V-sync and is carried on
 * from field to field, so a lost V-sync does not stop the picture. Without sync the lines keep running on the old clock and
 * show what the receiver hears: noise, as an analog receiver does, never a frozen picture. */
#include <arm_neon.h>
#define LIVE_AHEAD 4
#define LVH 12
static uint32_t lvh[LVH][S5H], lvh_sum[S5H], lvh_c[LVH], lvh_n; static int lvh_i;   /* sync search: levels over the last LVH strips (about one field) */
static int   lv_lev; static float lv_tip, lv_blk;   /* sync tip and back porch of the strip before, in s5 units */
static float lv_h;                  /* sync height in Hz, smoothed over strips */
static int   lv_edge;               /* the best V-sync place touches the end of the window, so it may be only part of one */
static const int8_t *lv_fm;
static float lv_b[MAXR], lv_sc;     /* per line: black level (Hz); common: IRE per Hz */
static uint8_t lv_ok[MAXR];         /* the line's sync and back porch look right; 0: not drawn, filled from its neighbours */
static float lv_blast; static int lv_blast_on;   /* black level of the last strip with sync */
static float lv_pp[MAXR];           /* strips without sync: back porch of each line where the clock puts it */
int g3_keep_bad = 1;                /* fill lines the radio blanked instead of drawing them */
int g3_fly_color = 1;               /* strips without sync still read the colour burst and measure black on the back porches */
int g3_sync_pct = 45;               /* a strip uses its own line clock when at least this share of its lines has a usable sync */
static float lv_soft;
/* Per-line softening. A strip of lines is softened by its typical noise (lv_soft), but at good signal a burst of noise now and
 * then hits one to four lines: rows of bright dots and dashes on flat areas (~1 a field on the 2026-12-13 bench recording). Each
 * line's own noise is the larger of its sync tip's (with the lines next to it: 36 samples alone are too few) and its active part's
 * (second difference in 8 parts, the 3rd quietest, so edges in the picture do not count). Replay of that recording: dashed rows
 * 1.12 -> 0.44 a field, fine detail of clean rows -4 %; flight recording: sparks 0.340 -> 0.317 %.
 * 0: off; 1: sync tip only; 2: sync tip and active part. */
int g3_line_soft = 2;
float g3_lsoft_k = 0.2f, g3_lsoft_0 = 4.0f;   /* softening = (line noise in IRE - g3_lsoft_0) x g3_lsoft_k, at least the strip's */
static float rowvs[MAXR];                /* PAL: +1 on lines sent with V as it is, -1 on lines sent with V inverted; NTSC: +1 */
static float lv_rn[MAXR], lvn_act[MAXR];           /* each row's noise in IRE (its sync tip and its neighbours'); 0: not measured */
#define LV_K ((float)(FSAMP / 254.0))
static double lv_pv;                /* the same for the field before */
static double lv_v;                 /* absolute sample position of field line 0 (g_line1) of the running field */
static int    lv_lock;              /* a V-sync was accepted and the field clock runs */
static double lv_cand;              /* V-sync that does not fit the clock: taken if the next one agrees with it */
static int    lv_cand_on, lv_miss;
static double lv_done;              /* lines starting before this are drawn */
static int    lv_row[MAXR], lv_fl[MAXR];
static uint8_t lv_half[MAXR];       /* 1: the line sits half a field line below lv_fl (the other field of an interlaced picture) */
/* 1: each line is drawn at the height its time after the V-sync gives, halves included. NTSC sends the two fields of a picture
 * half a line apart; rounded to whole lines, one field was drawn half a line too low and a still picture bobbed up and down at
 * the field rate (measured on a GVR recording of a still scene: 0.7 screen px per field, reversing 3 times in 4). A camera that
 * sends no interlace (262 or 263 lines per field) has no half lines, so nothing changes for it. 0: whole lines, as before. */
int g3_live_half = 1;
static int    lv_sync_on;          /* the strip being drawn has sync (lv_ok is valid) */
static double lv_per = 976.25;      /* samples per line, for the field clock only (each line has its own clock) */
static double lv_flen = 262.5;     /* lines per field as received (262.5 interlaced, 262 or 263 from simple cameras) */
#define FIELD_L lv_flen

void g3_live_reset(void)
{
    lv_lock = lv_cand_on = lv_miss = lv_lev = 0; lv_done = 0; lv_h = 0; lv_blast_on = 0;
    for (int i = 0; i < S5H; i++) lvh_sum[i] = 0;
    for (int k = 0; k < LVH; k++) { lvh_c[k] = 0; for (int i = 0; i < S5H; i++) lvh[k][i] = 0; }
    lvh_n = 0;
}
double g3_live_done(void) { return lv_done; }
void g3_live_skip(double to) { if (to > lv_done) lv_done = to; }
int g3_live_locked(void) { return lv_lock; }
double g3_live_line(void) { return (double)g_lp; }      /* samples per line of the standard being decoded */

/* The standard being decoded. The line length is measured in every strip (sync_pulses); the decoder changes over when LV_STDN
 * strips in a row say the other standard, so one noisy strip cannot do it. Lines of the old standard are dropped. */
#define LV_STDN 6
int g3_std_force;                   /* 0: by the line length; 1: NTSC; 2: PAL */
static void live_set_std(int pal)
{
    g_pal = pal;
    if (pal) { g_lp = 983.04f; g_fl = 313; g_vis0 = 26; g_cx = 24; g_hl = 492; g_nv = 5; g_bp = 170; g_b0 = 88; g_bn = 32;
               g_sire = 43.0f; g_span = 100.0f; g_setup = 0.0f; g_fsc = 4433618.75; lv_flen = 312.5; }
    else     { g_lp = 976.25f; g_fl = 262; g_vis0 = 20; g_cx = 0; g_hl = 488; g_nv = 6; g_bp = 161; g_b0 = 84; g_bn = 34;
               g_sire = 40.0f; g_span = 92.5f; g_setup = 7.5f; g_fsc = 315.0e6 / 88.0; lv_flen = 262.5; }
    lv_per = (double)g_lp; lv_lock = lv_cand_on = lv_miss = lv_lev = 0; lv_h = 0; lv_blast_on = 0;
    for (int i = 0; i < FLMAX; i++) { fld_have[i] = 0; fld_ot[i] = 0; }
}
static void live_std(void)
{
    static int n;
    int want = g3_std_force ? g3_std_force : g3_std;
    if (!want || (want == 2) == g_pal) { n = 0; return; }
    if (g3_std_force || ++n >= LV_STDN) { live_set_std(want == 2); n = 0; }
}

static void live_v(double c)        /* a V-sync at absolute position c */
{
    if (!lv_lock) { lv_v = c; lv_pv = c - FIELD_L * lv_per; lv_lock = 1; lv_miss = 0; lv_cand_on = 0; return; }
    double d = (c - lv_v) / lv_per, n = __builtin_floor(d / FIELD_L + 0.5), e = d - n * FIELD_L;
    if (n < 0) return;
    if (e > -1.2 && e < 1.2) {
        if (n == 1 && lv_miss == 0) {
            double fl = __builtin_floor(d * 2.0 + 0.5) * 0.5, pr = (c - lv_v) / fl;
            if (fl == lv_flen) { if (pr > (double)g_lp - 0.75 && pr < (double)g_lp + 0.75) lv_per += 0.1 * (pr - lv_per); } else { static double cand; if (cand == fl) lv_flen = fl; cand = fl; }
        }
        if (n >= 1) lv_pv = lv_v; lv_v = c; lv_miss = 0; lv_cand_on = 0; return; }
    if (lv_cand_on) {
        d = (c - lv_cand) / lv_per; n = __builtin_floor(d / FIELD_L + 0.5); e = d - n * FIELD_L;
        if (n >= 1 && e > -1.2 && e < 1.2) { if (n >= 1) lv_pv = lv_v; lv_v = c; lv_miss = 0; lv_cand_on = 0; return; }
        if (n < 1) return;          /* the same V-sync seen again */
    }
    lv_cand = c; lv_cand_on = 1;
}

/* Sync detector input: s5[i] = sum of fm[i-7 .. i+7], as in fm_conv_job but built from sums of 2, 4 and 8, eight samples at a time. */
static void live_s5_job(int w, int lo, int hi, void *arg)
{
    (void)w; (void)arg; const int8_t *f = lv_fm; const int N = fmj.N;
    int a = lo < SHW ? SHW : lo, b = hi > N - SHW - 16 ? N - SHW - 16 : hi;
    for (int i0 = a; i0 < b; i0 += 512) {
        int n = b - i0 < 512 ? b - i0 : 512; int16_t x2[512 + 48], x4[512 + 32]; const int8_t *x = f + i0 - SHW;
        for (int i = 0; i < n + 14; i += 8) vst1q_s16(x2 + i, vaddl_s8(vld1_s8(x + i), vld1_s8(x + i + 1)));
        for (int i = 0; i < n + 10; i += 8) vst1q_s16(x4 + i, vaddq_s16(vld1q_s16(x2 + i), vld1q_s16(x2 + i + 2)));
        for (int i = 0; i < n; i += 8) {                /* 8 + 4 + 2 + 1 */
            int16x8_t v = vaddq_s16(vaddq_s16(vld1q_s16(x4 + i), vld1q_s16(x4 + i + 4)), vaddq_s16(vld1q_s16(x4 + i + 8), vld1q_s16(x2 + i + 12)));
            v = vaddw_s8(v, vld1_s8(x + i + 14));
            if (i + 8 <= n) vst1q_s16(s5 + i0 + i, v); else { int16_t t[8]; vst1q_s16(t, v); for (int k = i; k < n; k++) s5[i0 + k] = t[k - i]; }
        }
    }
    for (int i = lo; i < hi && i < a; i++) s5[i] = 32767 / 8;
    for (int i = b > lo ? b : lo; i < hi; i++) s5[i] = 32767 / 8;
}

/* Place the lines of the window: the line clock of build_rows_fm without its whole-field parts; nothing is copied. */
static int live_rows(int N)
{
    if (!number_lines()) return 0;
    static int pk[MAXE]; static float pr[MAXE], vh[2 * MAXR];
    nrows = 0; g_have_v = 0; g_line1 = 0; lv_edge = 1;
    int n = 0, i = 0; while (i < nh && !hsOk[i]) i++;
    if (i >= nh) return 0;
    const int k0 = hsIdx[i];
    for (; i < nh; i++) if (hsOk[i]) { pk[n] = hsIdx[i]; pr[n] = hsF[i] - (float)(hsIdx[i] - k0) * LINE_P; n++; }
    if (n < 4) return 0;
    int lo = k0 - LEXT, w0 = 0;
    for (int k = lo; nrows < MAXR; k++) {
        if ((float)(k - k0) * LINE_P + pr[0] < (float)COL) continue;
        while (w0 < n - 1 && pk[w0] < k - LCK) w0++;
        int a = w0, b = w0; while (b < n && pk[b] <= k + LCK) b++;
        if (b - a < 6) { b = b < 6 ? (n < 6 ? n : 6) : b; a = b - 6 < 0 ? 0 : b - 6; }
        float t[2 * LCK + 8]; int m = 0; for (int q = a; q < b && m < 2 * LCK + 8; q++) t[m++] = pr[q];
        float f = nth(t, m, m / 2), lim = 8.0f, slope = 0.0f;
        for (int it = 0; it < 3; it++) {
            float S = 0, Sx = 0, Sxx = 0, Sy = 0, Sxy = 0, sl = 0;
            for (int q = a; q < b; q++) {
                float x = (float)(pk[q] - k), e = pr[q] - (f + slope * x); if (e < 0) e = -e;
                if (e > lim) continue;
                S += 1; Sx += x; Sxx += x * x; Sy += pr[q]; Sxy += x * pr[q];
            }
            if (S < 3.0f) break;
            float D = S * Sxx - Sx * Sx;
            if (D > 1e-3f) { sl = (S * Sxy - Sx * Sy) / D; if (sl > 0.4f) sl = 0.4f; if (sl < -0.4f) sl = -0.4f; }
            f = (Sy - sl * Sx) / S; slope = sl; lim = it == 0 ? 5.0f : 3.0f;
        }
        float p = f + (float)(k - k0) * LINE_P; int ip = (int)__builtin_floorf(p + 0.5f), st = ip - COL;
        if (st < 0) continue;
        if (st + LW + 24 + g_cx > N) break;
        rowfr[nrows] = p - (float)ip; rowa[nrows] = st; rowseg[nrows] = 0; rowk[nrows] = k; nrows++;
    }
    int nhl = 2 * nrows; float best = 1e9f, bl = 0;
    for (int h = 0; h < nhl; h++) {
        int st = rowa[h / 2] + COL + (h & 1 ? g_hl : 0) + 92, a = 0;
        for (int c = 0; c < 300; c += SW) { int q = st + c + SW / 2; a += q < N ? s5[q] : 0; }
        vh[h] = (float)a / (300.0f / (float)SW);
    }
    for (int h = 0; h + g_nv <= nhl; h++) {
        float a = 0; for (int q = 0; q < g_nv; q++) a += vh[h + q];
        if (a < best) { best = a; lv_edge = h == 0 || h + g_nv == nhl; bl = (float)rowk[h / 2] + (h & 1 ? 0.5f : 0.0f); }
    }
    if (best / (float)g_nv < sync_thr) { g_have_v = 1; g_line1 = bl - 3.0f; g3_last_line1 = g_line1; }
    return nrows;
}

/* median, then the mean of what lies close to it: the samples are whole codes of 1.8 IRE, too coarse for a plain median */
static float live_level(const int8_t *x, int n)      /* n: 17 or 40 */
{
    int8_t t[48]; for (int i = 0; i < 48; i += 16) vst1q_s8(t + i, vdupq_n_s8(127));
    for (int i = 0; i < n; i++) t[i] = x[i];
    const int8x16_t a = vld1q_s8(t), b = vld1q_s8(t + 16), c = vld1q_s8(t + 32);
    int lo = -128, hi = 127;                                       /* the largest value with at most n/2 samples below it */
    while (lo < hi) {
        int v = (lo + hi + 1) >> 1; int8x16_t q = vdupq_n_s8((int8_t)v);
        int below = -vaddvq_s8(vaddq_s8(vaddq_s8(vreinterpretq_s8_u8(vcltq_s8(a, q)), vreinterpretq_s8_u8(vcltq_s8(b, q))), vreinterpretq_s8_u8(vcltq_s8(c, q))));
        if (below <= n / 2) lo = v; else hi = v - 1;
    }
    int sum = 0, k = 0;
    for (int i = 0; i < n; i++) { int d = x[i] - lo, in = (unsigned)(d + 4) <= 8u; sum += in ? x[i] : 0; k += in; }
    return (float)sum / (float)k * LV_K;
}

/* Levels of every line, as to_ire_fm: clamp to the back porch averaged over +-LCL lines, one scale for all */
static int live_levels(void)
{
    static float pp[MAXR], tt[MAXR], hh[MAXR]; float t[2 * LCL + 4];
    for (int r = 0; r < nrows; r++) {
        const int8_t *x = lv_fm + rowa[r];
        pp[r] = live_level(x + g_bp, 17); tt[r] = live_level(x + 56, 40); hh[r] = pp[r] - tt[r];
    }
    for (int r = 0; r < nrows; r++) tmpf[r] = hh[r];
    float h = nth(tmpf, nrows, nrows / 2);
    int n = nrows < 40 ? nrows : 40, o = nrows - n;          /* the newest lines: the level drifts down the picture */
    for (int r = 0; r < n; r++) tmpf[r] = pp[o + r];
    lv_blk = nth(tmpf, n, n / 2) * ((float)SW / LV_K);
    for (int r = 0; r < n; r++) tmpf[r] = tt[o + r];
    lv_tip = nth(tmpf, n, n / 2) * ((float)SW / LV_K);
    lv_lev = h >= 1e4f;
    if (!lv_lev) return 0;
    if (lv_h < 1e4f || h > 1.5f * lv_h || h < 0.5f * lv_h) lv_h = h; else lv_h += 0.2f * (h - lv_h);     /* strips of one field share the scale */
    lv_sc = g_sire / lv_h;
    /* A line is only trusted if its sync pulse has about the usual height. At weak signal the radio sends flat samples for a few
       lines about once a millisecond (no sync, no picture); measuring black on those painted whole lines black. Black levels come
       from trusted lines only, and a line whose own back porch is far from theirs is not trusted either. */
    for (int r = 0; r < nrows; r++) lv_ok[r] = hh[r] > 0.55f * h && hh[r] < 1.6f * h;
    for (int r = 0; r < nrows; r++) {
        int m = 0;
        for (int wdt = LCL; m < 3 && wdt <= 4 * LCL; wdt += LCL) { m = 0; for (int q = r - wdt; q <= r + wdt; q++) if (q >= 0 && q < nrows && lv_ok[q]) t[m++] = pp[q]; }
        if (m == 0) { lv_b[r] = pp[r]; lv_ok[r] = 0; continue; }
        float md = nth(t, m, m / 2), a = 0, w = 0;
        for (int q = r - LCL; q <= r + LCL; q++) if (q >= 0 && q < nrows && lv_ok[q]) {
            float d = (pp[q] - md) * lv_sc; if (d < 0) d = -d;
            if (d < 12.0f) { a += pp[q]; w += 1; }
        }
        lv_b[r] = w > 0 ? a / w : md;
        { float d = (pp[r] - lv_b[r]) * lv_sc; if (d < 0) d = -d; if (d > 15.0f) lv_ok[r] = 0; }
    }
    return 1;
}

/* Colour hold. In one step of the radio's gain cycle (a third of every half second, docs/G2-FINDINGS.md) the colour arrives weak and
 * noisy, or is cut: the picture flashed pale or black and white. A line from that step (the receiver says which samples: g3_live_overload),
 * or one whose colour is cut, keeps the colour that line of the picture had when it was last good, for at most CH_AGE lines of time
 * (0.3 s; the step lasts 0.17); its brightness is its own. Moving things keep their old colour for that long. g3_chold = 0 turns it off.
 * Measured on raw captures of a still scene (2026-12-23, E6): true colour in the overloaded fields 49 % -> 79 %. */
#define CH_AGE 4700u
int g3_chold = 1; unsigned g3_chold_lines;
static unsigned ch_clock;
static uint8_t rowweak[MAXR], ch_have[FLMAX]; static unsigned ch_t[FLMAX];
static int16_t ch_by[FLMAX][OUTW], ch_ry[FLMAX][OUTW], ch_y[FLMAX][OUTW];
/* Held colour only where the picture is still what it was: where the brightness of 8 pixels in a row has moved by more than CH_M0 (in
 * levels of 255, x 64) the held colour fades out, gone at CH_M1, and the line's own colour (weak there) shows instead. Without this a moving
 * thing went grey and left its colour behind as a ghost (seen live 2026-12-23). g3_chold_far (tests): hold from a line far away. */
#define CH_M0 (64 * 8)
#define CH_M1 (64 * 20)
int g3_chold_far;
int g3_over_med = 1;          /* a median of three along the line for the lines of the overloaded step */
static struct { double a, b; } ch_ov[256]; static unsigned ch_ovn; static double lv_abs0;
void g3_live_overload(double from, double to) { const unsigned k = ch_ovn & 255u; ch_ov[k].a = from; ch_ov[k].b = to; ch_ovn++; }   /* sample positions as g3_live_strip's abs0 */
/* Which receiver a stretch of samples came from (the radio's sender picks one per 1.5 ms and says so), and the noise on the sync tips of
 * each one's lines: the two reception bars. g3_live_rx_noise gives receiver k's noise since the last call (IRE rms) and how many lines. */
static struct { double a, b; int rx; } rs_src[256]; static unsigned rs_n; static double rs_e[2]; static unsigned rs_c[2];
void g3_live_source(double from, double to, int rx) { const unsigned k = rs_n & 255u; rs_src[k].a = from; rs_src[k].b = to; rs_src[k].rx = rx & 1; rs_n++; }
static int rs_of(double p) { for (int k = 0; k < 256; k++) if (p >= rs_src[k].a && p < rs_src[k].b) return rs_src[k].rx; return -1; }
unsigned g3_live_rx_noise(int k, float *ire)
{
    const unsigned c = rs_c[k &= 1]; *ire = c ? __builtin_sqrtf((float)(rs_e[k] / (double)c) / (6.0f * 36.0f)) : 0.0f; rs_e[k] = 0; rs_c[k] = 0; return c;
}
static int ch_over(double p) { for (int k = 0; k < 256; k++) if (p >= ch_ov[k].a && p < ch_ov[k].b) return 1; return 0; }
/* Half-rate samples (g3_half_rate = 1, the Goggles 2): the caller doubles 7.68 MS/s by putting the mean of its neighbours between each two
 * samples: real ones at odd absolute positions, means at even ones. A colour carrier at w (radians per 15.36 MS/s sample) comes out as
 * (m + u s) times itself, s = +1 on real samples and -1 on means, m = (1 + cos w) / 2, u = (1 - cos w) / 2: the carrier, and a mirror image
 * of it at 7.68 MHz minus the carrier (NTSC 4.10 MHz, PAL 3.25). Left alone the image stays in the brightness as fine slanted lines, and,
 * close to the carrier in NTSC, beats in the colour. Both are known exactly: the mixed colour is z = m c + u g e c*, with g what the
 * filter lets through of the image and e its phase, which is solved for m c; and what is taken from the brightness is weighed by m + u s. */
int g3_half_rate; static float lv_weak = 1.0f, lv_least = 3.0f;      /* live_burst: how weak the colour is, and the least burst that counts */
typedef struct { float d, m, u; } lv_mir_t;      /* d: how far the image lies from the carrier after mixing, radians per sample */
static lv_mir_t lv_mirror(void) { const double w = 6.283185307179586 * g_fsc / FSAMP; float c, q; sincos_cyc(g_fsc / FSAMP, &c, &q); return (lv_mir_t){ (float)(2.0 * w - 3.141592653589793), 0.5f * (1.0f + c), 0.5f * (1.0f - c) }; }
static float lv_box(int n, float d) { float a, b, c; sincos_cyc((double)d * n / 12.566370614359172, &c, &a); sincos_cyc((double)d / 12.566370614359172, &c, &b); return a / ((float)n * b); }
static int lv_real0(int r) { return ((long)lv_abs0 + rowa[r]) & 1 ? 1 : -1; }      /* s of the row's sample 0 */
/* The bend of the radio's filter (NTSC). The filter turns the colour carrier by about g3_bend x f^2 (radians, f = how far the brightness puts the
 * FM carrier from the middle of the filter, MHz). The burst sits at black, the picture above it, so the picture's hue is off by the
 * difference: 14 degrees with black at -2.2 MHz. Measured by hue against tuning (three recordings of a scene 1 MHz apart: symmetric about 0.00)
 * and against a reference receiver. g3_level0: the code (128 = 3.84 MHz) that stands for the filter's middle. PAL needs none: the mean of two lines
 * cancels it. 0: off. */
float g3_bend; int g3_level0;      /* the G2 uses 0.05: g2_live.c */
/* The edge of the radio's band (NTSC, the G2). It passes +-4.75 MHz. The colour rides 3.58 MHz either side of the carrier, so where the carrier is more
 * than about 1.2 MHz from the middle one of the two is cut off and the colour arrives at half its size: whites and light greys go pale (and, with black
 * that far out, the burst is halved instead and the darks come out too strong). lv_band: what is left of it at f MHz, from a simulated signal with the
 * swing of the R6/E6 transmitter (tip -2.5, blank -0.2, white +3.7 MHz). A pixel's colour is taken times lv_band(burst) / lv_band(pixel).
 * g3_edge: how much of that is done, 0..1. */
float g3_edge;
static float lv_band(float f) { if (f < 0) f = -f; float t = (f - 0.80f) * (1.0f / 0.60f); t = t < 0 ? 0 : t > 1 ? 1 : t; return 1.0f - 0.5f * t * t * (3.0f - 2.0f * t); }
/* Colour reference of every line, as burst_field */
static void live_burst(void)
{
    static float uR[MAXR], uI[MAXR], rc[MAXR], rs[MAXR], am[MAXR], nr[MAXR];
    const double CPS = g_fsc / FSAMP; const float g = LV_K * lv_sc; const float *cT = g_pal ? cosP : cosT, *sT = g_pal ? sinP : sinT;
    const lv_mir_t mi = lv_mirror(); const float mg = lv_box(g_bn, mi.d);
    for (int r = 0; r < nrows; r++) {
        float bR = 0, bI = 0; const int8_t *x = lv_fm + rowa[r]; const float b0 = lv_b[r] * (1.0f / LV_K);
        for (int n = COL + g_b0; n < COL + g_b0 + g_bn; n++) { float y = (float)x[n] - b0; bR += y * cT[n]; bI -= y * sT[n]; }
        bR *= g / (float)g_bn; bI *= g / (float)g_bn;
        if (g3_half_rate) {      /* z = bR + j bI here */
            const float b = mi.u * mg, k = 1.0f / (mi.m * mi.m - b * b); float c, q; sincos_cyc((double)mi.d * (COL + g_b0 + 0.5 * (g_bn - 1)) / 6.283185307179586, &c, &q);
            const float e = (float)lv_real0(r) * b * mi.m * k, a = mi.m * mi.m * k, R = bR, I = bI;      /* e (c - jq)(R - jI) */
            bR = a * R - e * (c * R - q * I); bI = a * I + e * (c * I + q * R);
        }
        sincos_cyc(CPS * (double)(rowa[r] - rowa[0]), &rc[r], &rs[r]);
        uR[r] = bR * rc[r] + bI * rs[r]; uI[r] = bI * rc[r] - bR * rs[r];
        int e = 0; for (int n = 62; n < 98; n++) { int d = x[n - 1] - 2 * x[n] + x[n + 1]; e += d * d; }
        nr[r] = (float)e * g * g;
        if (g3_line_soft >= 2) {   /* the active line in 8 parts: the second difference there is mostly noise; the 3rd quietest part (edges are few) */
            int es[8];
            for (int k = 0; k < 8; k++) { int a = 0; const int8_t *z = x + CROP0 + g_cx + 100 * k; for (int n = 1; n < 99; n++) { int d = z[n - 1] - 2 * z[n] + z[n + 1]; a += d * d; } es[k] = a; }
            for (int i = 1; i < 8; i++) { int v = es[i], j = i; while (j > 0 && es[j - 1] > v) { es[j] = es[j - 1]; j--; } es[j] = v; }
            float ea = (float)es[2] * (36.0f / 98.0f) * g * g;
            lvn_act[r] = ea;
        }
    }
    for (int r = 0; r < nrows; r++) {   /* each line with the lines next to it (36 samples alone are too few) */
        float a = nr[r]; int c = 1;
        if (r > 0 && rowk[r] - rowk[r - 1] == 1) { a += nr[r - 1]; c++; }
        if (r + 1 < nrows && rowk[r + 1] - rowk[r] == 1) { a += nr[r + 1]; c++; }
        a /= (float)c;
        if (g3_line_soft >= 2 && lvn_act[r] > a) a = lvn_act[r];   /* the line's own active part: enough samples to stand alone */
        lv_rn[r] = __builtin_sqrtf(a / (6.0f * 36.0f));
    }
    if (rs_n) {                                       /* per receiver: the middle line of its lines in this strip, as for the whole strip below */
        static float t[2][MAXR]; int c[2] = { 0, 0 };
        for (int r = 0; r < nrows; r++) { const int k = rs_of(lv_abs0 + (double)rowa[r] + 80.0); if (k >= 0) t[k][c[k]++] = nr[r]; }
        for (int k = 0; k < 2; k++) if (c[k] >= 4) { rs_e[k] += (double)nth(t[k], c[k], c[k] / 2) * c[k]; rs_c[k] += (unsigned)c[k]; }
    }
    float noise = __builtin_sqrtf(nth(nr, nrows, nrows / 2) / (6.0f * 36.0f));
    if (!g_pal) for (int r = 0; r < nrows; r++) {
        float a = 0, b = 0; int c = 0;
        for (int q = r - BAV; q <= r + BAV; q++) if (q >= 0 && q < nrows && rowk[q] - rowk[r] <= BAV && rowk[r] - rowk[q] <= BAV) { a += uR[q]; b += uI[q]; c++; }
        a /= (float)c; b /= (float)c;
        float m = __builtin_sqrtf(a * a + b * b); rowam[r] = am[r] = 2.0f * m;
        float R = a * rc[r] - b * rs[r], I = b * rc[r] + a * rs[r];
        if (m > 1e-6f) { rowcb[r] = R / m; rowsb[r] = -I / m; } else { rowcb[r] = 1; rowsb[r] = 0; }
        rowvs[r] = 1.0f;
    } else {
        /* PAL: the burst swings, 135 degrees on a line sent with V as it is and 225 on a line with V inverted. The lines of each
           kind around a line are averaged apart; the middle of the two averages is the -U axis (what NTSC's burst is), and the
           side of it the line's own kind sits on says which kind it is. Which lines are which is decided once for the whole
           strip, with every burst in it: the kinds alternate line by line without a break. */
        static float xs[MAXR]; float S = 0;
        for (int r = 0; r < nrows; r++) {
            float ea = 0, eb = 0, oa = 0, ob = 0; int ec = 0, oc = 0;
            for (int q = r - BAV; q <= r + BAV; q++) if (q >= 0 && q < nrows && rowk[q] - rowk[r] <= BAV && rowk[r] - rowk[q] <= BAV) {
                if ((rowk[q] - rowk[r]) & 1) { oa += uR[q]; ob += uI[q]; oc++; } else { ea += uR[q]; eb += uI[q]; ec++; }
            }
            ea /= (float)ec; eb /= (float)ec;
            if (oc) { oa /= (float)oc; ob /= (float)oc; } else { oa = ea; ob = eb; }
            float a = 0.5f * (ea + oa), b = 0.5f * (eb + ob), m = __builtin_sqrtf(a * a + b * b);
            rowam[r] = am[r] = __builtin_sqrtf(ea * ea + eb * eb) + __builtin_sqrtf(oa * oa + ob * ob);     /* peak to peak */
            float R = a * rc[r] - b * rs[r], I = b * rc[r] + a * rs[r];
            if (m > 1e-6f) { rowcb[r] = R / m; rowsb[r] = -I / m; } else { rowcb[r] = 1; rowsb[r] = 0; }
            xs[r] = eb * a - ea * b;                       /* this kind's burst across the axis: the sign of its V part */
            S += rowk[r] & 1 ? -xs[r] : xs[r];
        }
        for (int r = 0; r < nrows; r++) rowvs[r] = (S < 0) == !(rowk[r] & 1) ? 1.0f : -1.0f;
    }
    /* colour hold: which lines come from the overloaded gain step */
    for (int r = 0; r < nrows; r++) rowweak[r] = (uint8_t)ch_over(lv_abs0 + (double)rowa[r] + 0.5 * (double)g_lp);
    ch_clock += (unsigned)nrows;
    float amp = nth(am, nrows, nrows / 2);
    /* a strip is too short for steady statistics: smooth them, so the picture does not change in bands */
    static float nf, af; static int on;
    if (!on) { nf = noise; af = amp; on = 1; }
    nf += 0.15f * (noise - nf); af += 0.15f * (amp - af); g3_noise_ire = nf; fld_amp = af;
    /* PAL at half rate: the burst arrives at about 0.3 of NTSC's strength (synthetic signal, 2026-12-24: 1.4 against 4.7), so the limits go
       down with it; noise lifts the lowest one, or it would be taken for a burst. */
    lv_weak = g3_half_rate && g_pal ? 0.3f : 1.0f; lv_least = 3.0f;
    if (lv_weak < 1.0f) { lv_least = 0.5f * nf; if (lv_least < 0.8f) lv_least = 0.8f; if (lv_least > 3.0f) lv_least = 3.0f; }
    float q = (45.0f - nf / lv_weak) / 20.0f; fld_conf = fld_amp < lv_least ? 0.0f : q < 0 ? 0 : q > 1 ? 1 : q;
}

/* One line, samples to pixels: the same mathematics as line_rgb (filters of 17 and 13, exact resampling, softening by noise),
 * in 16-bit integers, eight lanes at a time. Units: samples and luma in 1/8 of a radio code, pixels in 1/8 of a level. */
#define LC0 (CROP0 - 16)                 /* first column worked on; a multiple of 8 */
#define LCN (CROPW + 40)
#define LCP (LCN + 32)
#define LCX 24                           /* largest g_cx */
static int16_t lv_cos[2][LC0 + LCP + LCX], lv_sin[2][LC0 + LCP + LCX]; static int lv_tab;
typedef struct { int16x8_t two; int16_t a, b; } lv_mirq_t; static lv_mirq_t lv_mq[2];      /* g3_half_rate, for 17 and 13 samples: see lv_mirror */
static int16_t lv_mc[2][LC0 + LCP + LCX + 14], lv_ms[2][LC0 + LCP + LCX + 14];
static void lv_mirror_tab(void)
{
    const double keep = g_fsc;
    for (int p = 0; p < 2; p++) {
        g_fsc = p ? 4433618.75 : 315.0e6 / 88.0; const lv_mir_t t = lv_mirror(); const float b = t.u * lv_box(17, t.d) * lv_box(13, t.d), k = 1.0f / (t.m * t.m - b * b);
        lv_mq[p].a = (int16_t)((t.m * t.m * k - 1.0f) * 32767.0f); lv_mq[p].b = (int16_t)(t.m * b * k * 32767.0f);
        int16_t w[8]; for (int i = 0; i < 8; i++) w[i] = (int16_t)(2372.0f * (1.0f + (i & 1 ? -1.0f : 1.0f) * t.u / t.m)); lv_mq[p].two = vld1q_s16(w);
        for (int n = 0; n < LC0 + LCP + LCX + 14; n++) { float c, q; sincos_cyc((double)t.d * n / 6.283185307179586, &c, &q); lv_mc[p][n] = (int16_t)(c * 32767.0f); lv_ms[p][n] = (int16_t)(q * 32767.0f); }
    }
    g_fsc = keep;
}
typedef struct { int16x8_t c, sh; } lv_gain_t;   /* gain of any size: a saturating shift and a factor below 1 */
static lv_gain_t lv_gain(float g, float biggest)
{
    int sh = 0; float m = biggest < 0 ? -biggest : biggest, k = 1.0f;
    while (m * k > 0.99f && sh < 8) { sh++; k *= 0.5f; }
    float v = g * k * 32768.0f; v = v > 32767.0f ? 32767.0f : v < -32767.0f ? -32767.0f : v;
    return (lv_gain_t){ vdupq_n_s16((int16_t)v), vdupq_n_s16((int16_t)sh) };
}
/* Luma and chroma of one line: y in 1/8 codes above its black level with the chroma taken out, R and I the chroma mixed to 0 Hz
 * and averaged over 17 then 13 samples (R[n], I[n]: the averages centred on n + 14, times 221/8). */
static void lv_chroma(int r, int16_t *y, int16_t *R, int16_t *I)
{
    int16_t R4[LCP], I4[LCP];
    const int8_t *x = lv_fm + rowa[r] + LC0 + g_cx;
    float bl = lv_b[r] * (8.0f / LV_K); bl = bl > 1000.0f ? 1000.0f : bl < -1000.0f ? -1000.0f : bl;
    const int16x8_t b = vdupq_n_s16((int16_t)__builtin_floorf(bl + 0.5f));
    {
        const int16_t *ct = lv_cos[g_pal] + LC0 + g_cx, *st = lv_sin[g_pal] + LC0 + g_cx;
        for (int n = 0; n < LCN; n += 8) {
            int16x8_t v = vsubq_s16(vshll_n_s8(vld1_s8(x + n), 3), b);
            vst1q_s16(y + n, v); vst1q_s16(R + n, vqrdmulhq_s16(v, vld1q_s16(ct + n))); vst1q_s16(I + n, vqrdmulhq_s16(v, vld1q_s16(st + n)));
        }
        for (int n = LCN; n < LCP; n += 8) { vst1q_s16(R + n, vdupq_n_s16(0)); vst1q_s16(I + n, vdupq_n_s16(0)); }
#define L(p, o) vld1q_s16((p) + n + (o))
#define SUM4(d, s, N_) { int16x8_t p_ = vld1q_s16(s); for (int n = 0; n < (N_); n += 8) { int16x8_t q_ = L(s, 8); \
        vst1q_s16((d) + n, vaddq_s16(vaddq_s16(p_, vextq_s16(p_, q_, 1)), vaddq_s16(vextq_s16(p_, q_, 2), vextq_s16(p_, q_, 3)))); p_ = q_; } }
        SUM4(R4, R, LCN); SUM4(I4, I, LCN);
        for (int n = 0; n < LCN - 16; n += 8) {
            vst1q_s16(R + n, vrshrq_n_s16(vaddq_s16(vaddq_s16(vaddq_s16(L(R4, 0), L(R4, 4)), vaddq_s16(L(R4, 8), L(R4, 12))), L(R, 16)), 3));
            vst1q_s16(I + n, vrshrq_n_s16(vaddq_s16(vaddq_s16(vaddq_s16(L(I4, 0), L(I4, 4)), vaddq_s16(L(I4, 8), L(I4, 12))), L(I, 16)), 3));
        }
        SUM4(R4, R, LCN - 16); SUM4(I4, I, LCN - 16);
        int16x8_t two = vdupq_n_s16(2372);                  /* 2 * 8 / 221 */
        if (g3_half_rate) {
            const int s0 = (LC0 + g_cx) & 1 ? -lv_real0(r) : lv_real0(r); const lv_mirq_t *mq = &lv_mq[g_pal];
            two = s0 > 0 ? mq->two : vextq_s16(mq->two, mq->two, 1);
            const int16_t *ec = lv_mc[g_pal] + LC0 + g_cx + 14, *es = lv_ms[g_pal] + LC0 + g_cx + 14; const int16x8_t al = vdupq_n_s16(mq->a), be = vdupq_n_s16((int16_t)(s0 > 0 ? mq->b : -mq->b));
            for (int n = 0; n < LCN - 32; n += 8) {
                const int16x8_t a = vaddq_s16(vaddq_s16(L(R4, 0), L(R4, 4)), vaddq_s16(L(R4, 8), L(R, 12))), c = vaddq_s16(vaddq_s16(L(I4, 0), L(I4, 4)), vaddq_s16(L(I4, 8), L(I, 12)));
                const int16x8_t C = vld1q_s16(ec + n), Q = vld1q_s16(es + n);
                const int16x8_t p = vqaddq_s16(vqrdmulhq_s16(C, a), vqrdmulhq_s16(Q, c)), q = vqsubq_s16(vqrdmulhq_s16(C, c), vqrdmulhq_s16(Q, a));
                const int16x8_t A = vqsubq_s16(vqaddq_s16(a, vqrdmulhq_s16(a, al)), vqrdmulhq_s16(p, be)), B = vqaddq_s16(vqaddq_s16(c, vqrdmulhq_s16(c, al)), vqrdmulhq_s16(q, be));
                vst1q_s16(R + n, A); vst1q_s16(I + n, B);
                const int16x8_t ch = vqaddq_s16(vqrdmulhq_s16(A, L(ct, 14)), vqrdmulhq_s16(B, L(st, 14)));
                vst1q_s16(y + n + 14, vqsubq_s16(L(y, 14), vqrdmulhq_s16(ch, two)));
            }
        } else
        for (int n = 0; n < LCN - 32; n += 8) {
            int16x8_t a = vaddq_s16(vaddq_s16(L(R4, 0), L(R4, 4)), vaddq_s16(L(R4, 8), L(R, 12)));
            int16x8_t c = vaddq_s16(vaddq_s16(L(I4, 0), L(I4, 4)), vaddq_s16(L(I4, 8), L(I, 12)));
            vst1q_s16(R + n, a); vst1q_s16(I + n, c);
            /* take the chroma out of the luma (I has the sign of +sin here) */
            int16x8_t ch = vqaddq_s16(vqrdmulhq_s16(a, L(ct, 14)), vqrdmulhq_s16(c, L(st, 14)));
            vst1q_s16(y + n + 14, vsubq_s16(L(y, 14), vqrdmulhq_s16(ch, two)));
        }
#undef L
#undef SUM4
    }
}
/* PAL: the colour of a line is the mean of its own and that of the line before, each read against its own burst and with its own
 * V sign. The radio's FM path turns the chroma's phase with the brightness of the picture; that error has opposite signs on the two
 * kinds of line, so in the mean it only costs a little saturation, where one line alone shows a wrong hue (and stripes: the two
 * kinds differ). p's chroma is turned into r's terms first, so the rest of live_line is the same for both standards. */
int g3_pal_avg = 1; int g3_ntsc_avg = 1;
static void lv_pal_mean(int r, int p, int16_t *R, int16_t *I, const int16_t *R2, const int16_t *I2)
{
    const float s = rowvs[p] * rowvs[r], cp = rowcb[p], sp = rowsb[p], cr = rowcb[r], sr = rowsb[r];
    const int16x8_t m00 = vdupq_n_s16((int16_t)((cp * cr + s * sp * sr) * 16383.0f)), m01 = vdupq_n_s16((int16_t)((sp * cr - s * cp * sr) * 16383.0f));
    const int16x8_t m10 = vdupq_n_s16((int16_t)((cp * sr - s * sp * cr) * 16383.0f)), m11 = vdupq_n_s16((int16_t)((sp * sr + s * cp * cr) * 16383.0f));
    for (int n = 0; n < LCN - 32; n += 8) {
        int16x8_t a = vld1q_s16(R2 + n), c = vld1q_s16(I2 + n);
        vst1q_s16(R + n, vaddq_s16(vshrq_n_s16(vld1q_s16(R + n), 1), vqaddq_s16(vqrdmulhq_s16(a, m00), vqrdmulhq_s16(c, m01))));
        vst1q_s16(I + n, vaddq_s16(vshrq_n_s16(vld1q_s16(I + n), 1), vqaddq_s16(vqrdmulhq_s16(a, m10), vqrdmulhq_s16(c, m11))));
    }
}
/* PAL: the chroma of the line a worker decoded last, as lv_chroma gave it: the next line down needs it again for its mean */
static int16_t lv_sR[G3_MAXW][2][LCP], lv_sI[G3_MAXW][2][LCP]; static int lv_srow[G3_MAXW], lv_sk[G3_MAXW];
static void live_line(int r, uint32_t *out, int w, int fl)
{
    int16_t y[LCP], R[LCP], I[LCP];
    float conf = fld_conf, amp, cb = rowcb[r], sb = rowsb[r], fr = rowfr[r];
    { float a = rowam[r], lo = 0.5f * fld_amp > 4.0f * lv_weak ? 0.5f * fld_amp : 4.0f * lv_weak; amp = fld_amp < lv_least ? 0.0f : a < lo ? lo : a; }
    const int8_t *x = lv_fm + rowa[r] + LC0 + g_cx;
    const float ire = LV_K * lv_sc * 0.125f;                      /* IRE in one unit */
    float bl = lv_b[r] * (8.0f / LV_K); bl = bl > 1000.0f ? 1000.0f : bl < -1000.0f ? -1000.0f : bl;
    const int16x8_t b = vdupq_n_s16((int16_t)__builtin_floorf(bl + 0.5f));
    const int mono = amp <= 0.0f || conf <= 0.0f;
    const int held = g3_chold && (mono || rowweak[r]) && ch_have[fl] && ch_clock - ch_t[fl] < CH_AGE, keep = g3_chold && !mono && !rowweak[r];
    int16_t *hb = ch_by[fl], *hr = ch_ry[fl], *hy = ch_y[fl];
    if (held && g3_chold_far) { const int f2 = fl >= 60 ? fl - 60 : fl + 60; hb = ch_by[f2]; hr = ch_ry[f2]; hy = ch_y[f2]; }
    if (held) g3_chold_lines++; else if (keep) { ch_have[fl] = 1; ch_t[fl] = ch_clock; } else if (g3_chold && ch_clock - ch_t[fl] >= CH_AGE) ch_have[fl] = 0;
    /* chroma: mix to 0 Hz, 17-sample then 13-sample average. R[n], I[n] end up as the averages centred on n + 14, times 221/8 */
    if (mono) {
        for (int n = 0; n < LCN; n += 8) vst1q_s16(y + n, vsubq_s16(vshll_n_s8(vld1_s8(x + n), 3), b));
    } else {
        lv_chroma(r, y, R, I);
        if (g_pal ? g3_pal_avg : g3_ntsc_avg) {
            const int k = lv_sk[w], have = lv_srow[w] == r - 1;
            int16_t *nR = lv_sR[w][k ^ 1], *nI = lv_sI[w][k ^ 1];
            mc_copy(nR, R, (LCN - 32) * sizeof R[0]); mc_copy(nI, I, (LCN - 32) * sizeof I[0]);
            if (r > 0 && rowk[r - 1] == rowk[r] - 1 && (!g_pal || rowvs[r - 1] != rowvs[r])) {
                if (have) lv_pal_mean(r, r - 1, R, I, lv_sR[w][k], lv_sI[w][k]);
                else { int16_t y2[LCP], R2[LCP], I2[LCP]; lv_chroma(r - 1, y2, R2, I2); lv_pal_mean(r, r - 1, R, I, R2, I2); }
            }
            lv_srow[w] = r; lv_sk[w] = k ^ 1;
        }
    }
    if (mono || !(g_pal || g3_ntsc_avg)) lv_srow[w] = -1;
    if (g3_over_med && rowweak[r]) {      /* the overloaded step: single samples knocked far out (dark specks). The middle one of three in a row */
        int16_t t[LCP]; mc_copy(t, y, LCN * sizeof y[0]);
        if (g3_over_med == 1) for (int n = 0; n + 10 <= LCN; n += 8) {
            const int16x8_t a = vld1q_s16(t + n), b = vld1q_s16(t + n + 1), c = vld1q_s16(t + n + 2);
            vst1q_s16(y + n + 1, vmaxq_s16(vminq_s16(a, b), vminq_s16(vmaxq_s16(a, b), c)));
        } else for (int n = 0; n + 12 <= LCN; n += 8) {       /* of five */
            const int16x8_t a = vld1q_s16(t + n), b = vld1q_s16(t + n + 1), e = vld1q_s16(t + n + 2), c = vld1q_s16(t + n + 3), d = vld1q_s16(t + n + 4);
            const int16x8_t f = vmaxq_s16(vminq_s16(a, b), vminq_s16(c, d)), g = vminq_s16(vmaxq_s16(a, b), vmaxq_s16(c, d));
            vst1q_s16(y + n + 2, vmaxq_s16(vminq_s16(f, g), vminq_s16(vmaxq_s16(f, g), e)));
        }

    }
    float csc = mono ? 0.0f : (g_sire / amp) * (float)g3_sat * 0.01f * conf * ire * (8.0f / 221.0f) * 8.0f;
    float cbh = cb * hue_c - sb * hue_s, sbh = sb * hue_c + cb * hue_s;
    const float cB = -255.0f / (g_span * 0.492f), cR = -255.0f / (g_span * 0.877f) * rowvs[r], big = cB * csc;
    const lv_gain_t bR = lv_gain(cB * cbh * csc, big), bI = lv_gain(cB * sbh * csc, big), rR = lv_gain(cR * sbh * csc, big), rI = lv_gain(-cR * cbh * csc, big);
    const float gy = ire * (255.0f / g_span) * 8.0f; const lv_gain_t yg = lv_gain(gy, gy);
    const int16x8_t yof = vdupq_n_s16((int16_t)(-g_setup * 255.0f / g_span * 8.0f - 0.5f));
    /* 4 pixels from 5 samples: positions 1.25 x + fr. Lane j reads sample j, or j + 1 where its fraction passes 1 */
    if (fr < 0) fr += 1.0f;
    const int back = rowfr[r] < 0 ? 1 : 0;
    int16_t ff[8]; uint8_t t0[16];
    for (int j = 0; j < 8; j++) {
        float f = 0.25f * (float)(j & 3) + fr; int o = (j & 3) + (j >> 2) * 5 + (f >= 1.0f); if (f >= 1.0f) f -= 1.0f;
        ff[j] = (int16_t)(f * 32767.0f); t0[2 * j] = (uint8_t)(2 * o); t0[2 * j + 1] = (uint8_t)(2 * o + 1);
    }
    const int16x8_t F = vld1q_s16(ff); const uint8x16_t T0 = vld1q_u8(t0), T1 = vaddq_u8(T0, vdupq_n_u8(2)), T2 = vaddq_u8(T0, vdupq_n_u8(4));
    /* The turn is k ((b + s + d)^2 - b^2): b the burst's place, s from there to picture black, d the brightness above that, MHz. With d = D y,
       y = 0..1: c + y (p + q y). In halves, as 15-bit fractions of a radian. */
    const int bend = g3_bend != 0.0f && !g_pal && !mono && lv_sc > 0; int16x8_t bc = vdupq_n_s16(0), bp = bc, bq = bc;
    if (bend) {
        const float D = 2048.0f / 8.0f * g_span / 255.0f / lv_sc * 1e-6f, s = g_setup / lv_sc * 1e-6f, h = g3_bend * 16384.0f;
        float b = (lv_b[r] / LV_K * 2.0f - (float)g3_level0) * 0.03f; while (b < -3.84f) b += 7.68f; while (b >= 3.84f) b -= 7.68f;
        const float v[3] = { h * (2.0f * b * s + s * s), h * 2.0f * (b + s) * D, h * D * D }; int16_t i[3];
        for (int k = 0; k < 3; k++) i[k] = (int16_t)(v[k] > 32767.0f ? 32767.0f : v[k] < -32767.0f ? -32767.0f : v[k]);
        bc = vdupq_n_s16(i[0]); bp = vdupq_n_s16(i[1]); bq = vdupq_n_s16(i[2]);
    }
    const int edge = g3_edge > 0.0f && !g_pal && !mono && lv_sc > 0; uint8x16x2_t et = { { vdupq_n_u8(0), vdupq_n_u8(0) } }, eu = et;
    if (edge) {      /* (gain - 1) / 2 at 17 brightnesses, 15 bits; in between a straight line */
        const float D = 2048.0f / 8.0f * g_span / 255.0f / lv_sc * 1e-6f, s = g_setup / lv_sc * 1e-6f; int16_t g[17];
        float b = (lv_b[r] / LV_K * 2.0f - (float)g3_level0) * 0.03f; while (b < -3.84f) b += 7.68f; while (b >= 3.84f) b -= 7.68f;
        const float e0 = lv_band(b); for (int k = 0; k < 17; k++) g[k] = (int16_t)(g3_edge * (e0 / lv_band(b + s + D * (float)k * 0.0625f) - 1.0f) * 16383.0f);
        et = (uint8x16x2_t){ { vreinterpretq_u8_s16(vld1q_s16(g)), vreinterpretq_u8_s16(vld1q_s16(g + 8)) } }; eu = (uint8x16x2_t){ { vreinterpretq_u8_s16(vld1q_s16(g + 1)), vreinterpretq_u8_s16(vld1q_s16(g + 9)) } };
    }
    float sl = lv_soft;
    if (g3_line_soft && lv_rn[r] > 0.0f) { float t = (lv_rn[r] - g3_lsoft_0) * g3_lsoft_k; if (t > sl) sl = t > 1.0f ? 1.0f : t; }
    const int16x8_t soft = vdupq_n_s16((int16_t)(sl * 32767.0f)), third = vdupq_n_s16(10923), hs = vdupq_n_s16(g3_ysharp == 2 ? 11469 : g3_ysharp >= 3 ? 19661 : 0);
    const int16x8_t gR = vdupq_n_s16(16679), gB = vdupq_n_s16(6357); const uint8x8_t ff8 = vdup_n_u8(255);
    const int16_t *yp = y + (CROP0 - LC0) - back - 1, *Rp = R + (CROP0 - LC0) - 14, *Ip = I + (CROP0 - LC0) - 14;
    for (int q = 0; q < OUTW / 8; q++) {
        const uint8x16x2_t s = { { vreinterpretq_u8_s16(vld1q_s16(yp + 10 * q)), vreinterpretq_u8_s16(vld1q_s16(yp + 10 * q + 8)) } };
        int16x8_t pa = vreinterpretq_s16_u8(vqtbl2q_u8(s, T0)), a = vreinterpretq_s16_u8(vqtbl2q_u8(s, T1)), c = vreinterpretq_s16_u8(vqtbl2q_u8(s, T2));
        int16x8_t Y = vaddq_s16(a, vqrdmulhq_s16(vsubq_s16(c, a), F));
        int16x8_t av = vqrdmulhq_s16(vaddq_s16(vaddq_s16(pa, a), c), third);
        Y = vaddq_s16(Y, vqrdmulhq_s16(vsubq_s16(av, Y), soft));
        Y = vaddq_s16(Y, vqrdmulhq_s16(vsubq_s16(Y, av), hs));
        Y = vqaddq_s16(yof, vqrdmulhq_s16(vqshlq_s16(Y, yg.sh), yg.c));
        uint8x8x4_t o; o.val[3] = ff8;
        if (held) {
            int16x8_t by = vld1q_s16(hb + 8 * q), ry = vld1q_s16(hr + 8 * q);
            int m = vaddlvq_s16(vsubq_s16(Y, vld1q_s16(hy + 8 * q))); if (m < 0) m = -m;
            if (m > CH_M0) {
                const int16x8_t wv = vdupq_n_s16((int16_t)(m >= CH_M1 ? 0 : (CH_M1 - m) * 32767 / (CH_M1 - CH_M0)));
                int16x8_t cb = vdupq_n_s16(0), cr = cb;
                if (!mono) {
                    int16x8_t oR = vqshlq_s16(vcombine_s16(vld1_s16(Rp + 10 * q), vld1_s16(Rp + 10 * q + 5)), bR.sh), oI = vqshlq_s16(vcombine_s16(vld1_s16(Ip + 10 * q), vld1_s16(Ip + 10 * q + 5)), bR.sh);
                    cb = vqaddq_s16(vqrdmulhq_s16(oR, bR.c), vqrdmulhq_s16(oI, bI.c)); cr = vqaddq_s16(vqrdmulhq_s16(oR, rR.c), vqrdmulhq_s16(oI, rI.c));
                }
                by = vqaddq_s16(cb, vqrdmulhq_s16(vqsubq_s16(by, cb), wv)); ry = vqaddq_s16(cr, vqrdmulhq_s16(vqsubq_s16(ry, cr), wv));
            }
            o.val[0] = vqrshrun_n_s16(vqaddq_s16(Y, by), 3); o.val[2] = vqrshrun_n_s16(vqaddq_s16(Y, ry), 3);
            o.val[1] = vqrshrun_n_s16(vqsubq_s16(vqsubq_s16(Y, vqrdmulhq_s16(ry, gR)), vqrdmulhq_s16(by, gB)), 3);
        } else if (mono) o.val[0] = o.val[1] = o.val[2] = vqrshrun_n_s16(Y, 3);
        else {
            int16x8_t oR = vqshlq_s16(vcombine_s16(vld1_s16(Rp + 10 * q), vld1_s16(Rp + 10 * q + 5)), bR.sh), oI = vqshlq_s16(vcombine_s16(vld1_s16(Ip + 10 * q), vld1_s16(Ip + 10 * q + 5)), bR.sh);
            if (bend) {
                const int16x8_t yy = vmaxq_s16(vminq_s16(Y, vdupq_n_s16(2047)), vdupq_n_s16(0)), y16 = vshlq_n_s16(yy, 4);      /* 0..1 in 15 bits */
                const int16x8_t t = vqshlq_n_s16(vqaddq_s16(bc, vqrdmulhq_s16(y16, vqaddq_s16(bp, vqrdmulhq_s16(y16, bq)))), 1), R0 = oR;
                oR = vqsubq_s16(oR, vqrdmulhq_s16(oI, t)); oI = vqaddq_s16(oI, vqrdmulhq_s16(R0, t));
            }
            if (edge) {
                const int16x8_t yy = vmaxq_s16(vminq_s16(Y, vdupq_n_s16(2047)), vdupq_n_s16(0)), ix = vshrq_n_s16(yy, 7), fr7 = vshlq_n_s16(vandq_s16(yy, vdupq_n_s16(127)), 8);
                const uint8x16_t tb = vreinterpretq_u8_s16(vaddq_s16(vmulq_n_s16(ix, 0x0202), vdupq_n_s16(0x0100)));      /* the two bytes of entry ix */
                const int16x8_t g0 = vreinterpretq_s16_u8(vqtbl2q_u8(et, tb)), g1 = vreinterpretq_s16_u8(vqtbl2q_u8(eu, tb)), g = vaddq_s16(g0, vqrdmulhq_s16(vsubq_s16(g1, g0), fr7));
                oR = vqaddq_s16(oR, vqshlq_n_s16(vqrdmulhq_s16(oR, g), 1)); oI = vqaddq_s16(oI, vqshlq_n_s16(vqrdmulhq_s16(oI, g), 1));
            }
            int16x8_t by = vqaddq_s16(vqrdmulhq_s16(oR, bR.c), vqrdmulhq_s16(oI, bI.c)), ry = vqaddq_s16(vqrdmulhq_s16(oR, rR.c), vqrdmulhq_s16(oI, rI.c));
            if (keep) { vst1q_s16(hb + 8 * q, by); vst1q_s16(hr + 8 * q, ry); vst1q_s16(hy + 8 * q, Y); }
            o.val[0] = vqrshrun_n_s16(vqaddq_s16(Y, by), 3); o.val[2] = vqrshrun_n_s16(vqaddq_s16(Y, ry), 3);
            o.val[1] = vqrshrun_n_s16(vqsubq_s16(vqsubq_s16(Y, vqrdmulhq_s16(ry, gR)), vqrdmulhq_s16(by, gB)), 3);
        }
        vst4_u8((uint8_t *)(out + 8 * q), o);
    }
}

/* The radio does something to its receiver at whole milliseconds, and now and then that leaves up to a line or so of wild samples:
 * dashes in random colours. Video cannot step by LV_CLICK codes from one sample to the next (its whole range is about 78), so such
 * samples mark a damaged line, and live_conceal fills it in from the lines above and below. */
#define LV_CLICK 64
#define LV_WEAK 36                 /* marks the rest of the damage, in a line with a click and in the lines next to it */
int g3_conceal = 1;
static int lv_d0[MAXR], lv_d1[MAXR], lv_hit[MAXR];
static uint8_t lv_skip[MAXR];       /* drawn index i was not drawn: its samples were flat (see lv_ok) */       /* damaged pixels of each drawn line; d0 >= d1: none */
static void live_damage(int i)
{
    const int8_t *x = lv_fm + rowa[lv_row[i]] + CROP0 + g_cx - 8; const uint8x16_t lim = vdupq_n_u8(LV_WEAK); uint8x16_t top = vdupq_n_u8(0);
    int a = -1, b = 0; lv_d0[i] = lv_d1[i] = 0;
    for (int n = 0; n < CROPW + 16; n += 16) {
        uint8x16_t e = vreinterpretq_u8_s8(vabdq_s8(vld1q_s8(x + n), vld1q_s8(x + n + 1))), c = vcgtq_u8(e, lim);
        top = vmaxq_u8(top, e);
        uint64x2_t q = vreinterpretq_u64_u8(c);
        if (vgetq_lane_u64(q, 0) | vgetq_lane_u64(q, 1)) { if (a < 0) a = n; b = n + 16; }
    }
    uint8_t t[16]; int m = 0; vst1q_u8(t, top); for (int k = 0; k < 16; k++) if (t[k] > m) m = t[k];
    lv_hit[i] = m > LV_CLICK;
    if (a < 0) return;
    int p0 = (a - 8 - 20) * 4 / 5, p1 = (b - 8 + 40) * 4 / 5;       /* the colour filter spreads the damage by 14 samples */
    lv_d0[i] = p0 < 0 ? 0 : p0; lv_d1[i] = p1 > OUTW ? OUTW : p1;
}
static void live_conceal(int out)
{
    static int keep[MAXR]; int bad = 0;
    for (int i = 0; i < out; i++) { keep[i] = lv_hit[i] || (i && lv_hit[i - 1]) || (i + 1 < out && lv_hit[i + 1]); bad += lv_hit[i]; }
    for (int i = 0; i < out; i++) if (!keep[i]) lv_d0[i] = lv_d1[i] = 0;
    for (int i = 0, n; i < out; i += n + 1) {                       /* more than 3 lines in a row: filling in would smear, so leave them */
        for (n = 0; i + n < out && lv_d1[i + n] > lv_d0[i + n]; n++) { }
        if (n > 3) for (int k = i; k < i + n; k++) lv_d0[k] = lv_d1[k] = 0;
    }
    if (!g3_conceal || bad * 4 > out) return;                       /* that many is a weak signal, not the radio's habit: show it as it is */
    for (int i = 0; i < out; i++) {
        int a = lv_d0[i], b = lv_d1[i], fl = lv_fl[i]; if (b <= a) continue;
        const uint32_t *u = 0, *d = 0; uint32_t *o = fld_px[fl];
        if (fl > VIS0 && fld_have[fl - 1]) u = fld_px[fl - 1];       /* already filled in itself if it was damaged */
        if (i + 1 < out && lv_fl[i + 1] == fl + 1 && !(lv_d0[i + 1] < b && lv_d1[i + 1] > a)) d = fld_px[fl + 1];
        if (!u && !d) continue;
        if (!u) u = d; if (!d) d = u;
        for (int x = a; x < b; x++) o[x] = (u[x] & d[x]) + (((u[x] ^ d[x]) & 0xfefefefeu) >> 1);
    }
}


/* Lines the radio blanked (lv_skip) are filled from the nearest good lines above and below in the same strip, a straight blend;
 * the lines on either edge of such a run are usually blank for part of their length, and only that part is filled. With no good
 * line on one side the line keeps what it showed before. */
static int lv_flat(const int8_t *x, int *p0, int *p1)      /* longest run of flat samples in the picture part of a line, in pixels */
{
    int best = 0, bs = 0, run = 0, rs = 0;
    for (int n = 0; n < CROPW; n++) {
        int v = x[CROP0 + g_cx + n]; if (v < 0) v = -v;
        if (v <= 4) { if (!run) rs = n; run++; if (run > best) { best = run; bs = rs; } } else run = 0;
    }
    if (best < 40) return 0;
    int a = (bs - 24) * 4 / 5, b = (bs + best + 24) * 4 / 5;     /* the colour filter spreads it by 14 samples */
    *p0 = a < 0 ? 0 : a; *p1 = b > OUTW ? OUTW : b; return 1;
}
static void live_fill(int out)
{
    static int f0[MAXR], f1[MAXR];
    for (int i = 0; i < out; i++) { f0[i] = 0; f1[i] = lv_skip[i] ? OUTW : 0; }
    for (int i = 0; i < out; i++) if (lv_skip[i]) for (int j = i - 1; j <= i + 1; j += 2)
        if (j >= 0 && j < out && !lv_skip[j] && lv_fl[j] == lv_fl[i] + (j - i)) { int a, b; if (lv_flat(lv_fm + rowa[lv_row[j]], &a, &b)) { f0[j] = a; f1[j] = b; } }
    for (int i = 0; i < out; i++) {
        if (f1[i] <= f0[i]) continue;
        int u = i - 1, d = i + 1;
        while (u >= 0 && (f1[u] > f0[u] || lv_fl[u] != lv_fl[i] - (i - u))) u--;
        while (d < out && (f1[d] > f0[d] || lv_fl[d] != lv_fl[i] + (d - i))) d++;
        if (u < 0 || d >= out || d - u > 8) continue;
        const uint32_t *pu = fld_px[lv_fl[u]], *pd = fld_px[lv_fl[d]]; uint32_t *o = fld_px[lv_fl[i]];
        uint32_t w = (uint32_t)(256 * (i - u) / (d - u));
        for (int x = f0[i]; x < f1[i]; x++) o[x] = lerp_px(pu[x], pd[x], w);
        fld_have[lv_fl[i]] = 1;
    }
}

/* A line the receiver lost in a short fade is full of such steps from end to end. The same line of the field before, 17 ms old, shows
 * more of the scene, so it stays, for two fields at most. Not when much of the picture is like that: then the signal is gone, and the
 * pilot has to see that it is. */
#define LV_RUIN 60                  /* steps above LV_WEAK in one line */
#define LV_HOLD 2
#ifndef LV_GONE
#define LV_GONE 0.4f
#endif
int g3_hold = 1;
static int lv_keep[MAXR]; static float lv_lostf;      /* share of lost lines, over about one field */
static int live_ruined(int r)
{
    const int8_t *x = lv_fm + rowa[r] + CROP0 + g_cx; const uint8x16_t lim = vdupq_n_u8(LV_WEAK); uint32_t c = 0;
    for (int n = 0; n + 16 <= CROPW; n += 16) c += vaddvq_u8(vshrq_n_u8(vcgtq_u8(vreinterpretq_u8_s8(vabdq_s8(vld1q_s8(x + n), vld1q_s8(x + n + 1))), lim), 7));
    return c > LV_RUIN;
}
static void live_lost(int out)
{
    int all = 0;
    for (int i = 0; i < out; i++) all += lv_keep[i] = live_ruined(lv_row[i]);
    for (int i = 0, n; i < out; i += n + 1) {           /* up to 3 lines are filled in from their neighbours: better when things move */
        for (n = 0; i + n < out && lv_keep[i + n]; n++) { }
        if (n <= 3 || !g3_hold || lv_lostf > LV_GONE) for (int k = i; k < i + n; k++) lv_keep[k] = 0;
    }
    lv_lostf += 0.2f * ((float)all / (float)out - lv_lostf);
}

static void live_rows_job(int w, int lo, int hi, void *arg)
{
    (void)arg; lv_srow[w] = -1;
    for (int i = lo; i < hi; i++) {
        int fl = lv_fl[i];
        lv_skip[i] = 0;
        /* a long run of noise-ruined lines keeps the last field's lines (live_lost); a blanked line is filled from its neighbours (live_fill) */
        if (lv_keep[i] && fld_have[fl] && fld_age[fl] < LV_HOLD) { fld_age[fl]++; lv_d0[i] = lv_d1[i] = lv_hit[i] = 0; continue; }
        if (g3_keep_bad && (lv_sync_on || g3_fly_color) && !lv_ok[lv_row[i]] && fld_have[fl]) { lv_d0[i] = lv_d1[i] = 0; lv_hit[i] = 0; lv_skip[i] = 1; continue; }
        if (g3_weave && fld_have[fl] && fld_half[fl] != lv_half[i]) { mc_copy(fld_po[fl], fld_px[fl], sizeof fld_po[fl]); fld_oh[fl] = fld_half[fl]; fld_ot[fl] = g3_fcount; }   /* weave: keep the other field's line */
        live_line(lv_row[i], fld_px[fl], w, fl); live_damage(i); if (g3_osd_fix) txt_mark(fl, lv_half[i]);
        fld_half[fl] = lv_half[i]; fld_rough[fl] = 0; fld_have[fl] = 1; fld_age[fl] = 0;
    }
}


/* FM clicks. Below the FM threshold the radio's discriminator now and then slips a whole turn of phase: a spike of up to +-127
 * codes over a sample or three. Each one became a coloured dash or a noisy band. A sample is a click when it is beyond +-96 (video
 * stays within about 78) and also stands off from the samples two places either side by more than LV_SPIKE: a sync tip that sits
 * low because of a tuning offset is flat, so it is left alone.
 * Clicks and one sample either side are replaced by a straight line between the clean samples around them. New samples are looked
 * at once (a vector scan for any beyond +-96, then the exact test); repairs are kept as spans on the absolute time line. A window
 * that holds no repair is used as it is, without a copy: decoding cost only grows where there are clicks. */
#define LV_SPIKE 40
#define LV_REPN (1 << 20)
#define LV_SPN 8192
int g3_declick = 1;
long g3_clicks;                      /* statistics: clicks repaired */
static int8_t lv_rep[LV_REPN], lv_win[NS + 64];
static long lv_rep_end = -1, lv_sp0[LV_SPN], lv_sp1[LV_SPN]; static unsigned lv_spn;     /* repaired spans [sp0, sp1), the last LV_SPN */
static inline int lv_isclick(const int8_t *x) { int v = x[0], d = 2 * v - x[-2] - x[2]; return (v > 96 || v < -96) && (d > 2 * LV_SPIKE || d < -2 * LV_SPIKE); }
static const int8_t *live_declick(const int8_t *fm, int N, long s0)
{
    long s1 = s0 + N;
    if (lv_rep_end < s0 + 4 || lv_rep_end > s1) lv_rep_end = s0 + 4;
    long a = lv_rep_end, b = s1 - 12;                      /* the last few samples wait for the next strip: a click may run on */
    const int8x16_t lim = vdupq_n_s8(96);
    for (long n = a; n < b; ) {
        if (n + 16 <= b && vmaxvq_u8(vreinterpretq_u8_s8(vcgtq_s8(vqabsq_s8(vld1q_s8(fm + (n - s0))), lim))) == 0) { n += 16; continue; }
        long e = n + 16 < b ? n + 16 : b;
        for (; n < e; n++) {
            if (!lv_isclick(fm + (n - s0))) continue;
            long m = n; while (m + 1 < b && lv_isclick(fm + (m + 1 - s0))) m++;
            long p = n - 2, q = m + 2;
            int xp = fm[p - s0], xq = fm[q - s0];
            for (long k = p + 1; k < q; k++) lv_rep[k & (LV_REPN - 1)] = (int8_t)(xp + (xq - xp) * (int)(k - p) / (int)(q - p));
            lv_sp0[lv_spn % LV_SPN] = p + 1; lv_sp1[lv_spn % LV_SPN] = q; lv_spn++;
            g3_clicks++; n = m; if (n + 1 > e) e = n + 1 < b ? n + 1 : b;
        }
    }
    if (b > lv_rep_end) lv_rep_end = b;
    unsigned i = lv_spn, lo = lv_spn > LV_SPN ? lv_spn - LV_SPN : 0;
    while (i > lo && lv_sp1[(i - 1) % LV_SPN] > s0) i--;  /* the first span that reaches into this window */
    if (i == lv_spn) return fm;                            /* nothing repaired here */
    for (int n = 0; n + 16 <= N; n += 16) vst1q_s8(lv_win + n, vld1q_s8(fm + n));
    for (int n = N & ~15; n < N; n++) lv_win[n] = fm[n];
    for (; i < lv_spn; i++) {
        long p0 = lv_sp0[i % LV_SPN], p1 = lv_sp1[i % LV_SPN];
        if (p0 < s0) p0 = s0; if (p1 > s1) p1 = s1;
        for (long k = p0; k < p1; k++) lv_win[k - s0] = lv_rep[k & (LV_REPN - 1)];
    }
    return lv_win;
}

int g3_live_strip(const int8_t *fm, int N, double abs0, g3_live_t *o)
{
    o->y0 = o->y1 = o->rows = o->sync = o->vsync = o->field = 0;
    init_tables(); hue_update();
    if (!lv_tab) {
        for (int p = 0; p < 2; p++) for (int n = 0; n < LC0 + LCP + LCX; n++) {
            float c, q; sincos_cyc((p ? 4433618.75 : 315.0e6 / 88.0) / FSAMP * (double)n, &c, &q);
            lv_cos[p][n] = (int16_t)(c * 32767.0f); lv_sin[p][n] = (int16_t)(q * 32767.0f);
            if (p && n < LW) { cosP[n] = c; sinP[n] = q; }
        }
        lv_mirror_tab(); lv_tab = 1;
    }
    if (N > NS) { fm += N - NS; abs0 += N - NS; N = NS; }
    if (N < 8 * LW) return 0;
    lv_abs0 = abs0;
    if (g3_declick) fm = live_declick(fm, N, (long)abs0);
    uint64_t pt = tick();
    lv_fm = fm; fmj.N = N;
    g3_par(live_s5_job, N, 0);
    PROF(0);
    if (!lv_lev) {
        /* not locked yet: sync tip and blank level from the histogram of the last field or so */
        uint32_t *h = lvh[lvh_i], c = 0; static uint32_t nw[S5H];
        for (int b = 0; b < S5H; b++) nw[b] = 0;
        for (int i = SHW; i < N - SHW - 16; i += 3) nw[s5[i] + S5M]++;
        for (int b = 0; b < S5H; b++) { uint32_t v = nw[b]; lvh_sum[b] += v - h[b]; h[b] = v; c += v; }
        lvh_n += c - lvh_c[lvh_i]; lvh_c[lvh_i] = c; lvh_i = (lvh_i + 1) % LVH;
        uint32_t acc = 0, t0 = lvh_n / 50u, t1 = (uint32_t)(0.35f * (float)lvh_n); int q0 = S5M, q1 = S5M, d0 = 0, d1 = 0;
        for (int b = 0; b < S5H && !(d0 && d1); b++) {
            acc += lvh_sum[b];
            if (!d0 && acc > t0) { q0 = b - S5M; d0 = 1; }
            if (!d1 && acc > t1) { q1 = b - S5M; d1 = 1; }
        }
        lv_tip = (float)q0; lv_blk = (float)q1;
    }
    g_hole0 = g_hole1 = -1;
    const double endp = (double)(N - LW - 30 - g_cx) - (double)LIVE_AHEAD * lv_per;     /* last line start that may be given out */
    double next = lv_done; int out = 0, sync = 0;
    sync_pulses(lv_tip, lv_blk, N);
    live_std();
    PROF(1);
    if (live_rows(N) >= 8) {
        PROF(2);
        int good = 0; for (int i = 0; i < nh; i++) good += hsOk[i];
        sync = good * 100 >= g3_sync_pct * (int)((float)N / LINE_P) && live_levels();
        PROF(3);
    }
    if (sync) {
        { float t[MAXR]; int m = 0; for (int r = 0; r < nrows; r++) if (lv_ok[r]) t[m++] = lv_b[r]; if (m) { lv_blast = nth(t, m, m / 2); lv_blast_on = 1; } }
        live_burst();
        PROF(4);
        if (g_have_v && !lv_edge) {
            int b = 0; float want = g_line1 + 3.0f;
            for (int r = 1; r < nrows; r++) { float d0 = (float)rowk[b] - want, d1 = (float)rowk[r] - want; if (d1 * d1 < d0 * d0) b = r; }
            live_v(abs0 + (double)(rowa[b] + COL) + (double)rowfr[b] + (double)(g_line1 - (float)rowk[b]) * lv_per);
            o->vsync = 1;
        }
        if (lv_lock) for (int r = 0; r < nrows; r++) {
            double p = (double)(rowa[r] + COL) + (double)rowfr[r], ab = abs0 + p;
            if (ab < lv_done || p > endp) continue;
            double pos = (ab - lv_v) / lv_per;
            if (pos < -0.5) pos = (ab - lv_pv) / lv_per;        /* end of the field before the V-sync just found */
            while (pos >= FIELD_L + 2.0) { lv_pv = lv_v; lv_v += FIELD_L * lv_per; pos -= FIELD_L; if (++lv_miss > 120) { lv_lock = 0; break; } }
            double fr = pos - __builtin_floor(pos); int half = g3_live_half && fr >= 0.25 && fr < 0.75;
            int fl = half ? (int)__builtin_floor(pos) : (int)__builtin_floor(pos + (g3_live_half ? 0.5 : 0.75));
            if (out && fl >= VIS0 - 1 && fl < lv_fl[out - 1]) break;      /* the next field starts its own strip */
            next = ab + 0.5 * lv_per; o->rows++;
            if (fl < VIS0 - 1 || fl >= FL || (out && fl == lv_fl[out - 1])) continue;
            lv_row[out] = r; lv_half[out] = (uint8_t)half; lv_fl[out++] = fl;
#ifdef G3_ROWDUMP
            fprintf(stderr, "R %.3f %d\n", ab, fl);
#endif
        }
    } else if (lv_lev = 0, lv_lock && lv_h > 0.0f) {
        /* no sync: run on the old clock and show the noise */
        nrows = 0; lv_sc = g_sire / lv_h;
        if (!g3_fly_color) { fld_conf = 0; fld_amp = 0; g3_noise_ire = 30.0f; }
        double q = __builtin_ceil((lv_done - lv_v) / lv_per - 1e-6);
        for (; nrows < MAXR; q += 1.0) {
            double p = lv_v + q * lv_per - abs0;
            if (p > endp) break;
            if (p < (double)COL) continue;
            double pos = q; while (pos >= FIELD_L) pos -= FIELD_L;
            int fl = (int)__builtin_floor(pos + 0.75), vis = fl >= VIS0 - 1 && fl < FL, st = (int)(p + 0.5) - COL, m = 0;
            if (vis && out && fl < lv_fl[out - 1]) break;
            for (int c = 190; c < 190 + 768; c++) m += fm[st + c];
            lv_b[nrows] = (float)m * (LV_K / 768.0f) - 35.0f / lv_sc;
            lv_pp[nrows] = live_level(fm + st + g_bp, 17);
            { int a0, a1; lv_ok[nrows] = !(lv_flat(fm + st, &a0, &a1) && a1 - a0 > 400); }   /* blanked by the radio: keep the old line */
            rowa[nrows] = st; rowfr[nrows] = 0; rowcb[nrows] = 1; rowsb[nrows] = 0; rowvs[nrows] = 1.0f; rowam[nrows] = 0; lv_rn[nrows] = 0; rowk[nrows] = (int)q;
            if (vis && !(out && fl == lv_fl[out - 1])) { lv_row[out] = nrows; lv_half[out] = 0; lv_fl[out++] = fl; }
            nrows++; next = abs0 + p + 0.5 * lv_per;
        }
        while (next - lv_v > (FIELD_L + 2.0) * lv_per) { lv_pv = lv_v; lv_v += FIELD_L * lv_per; if (++lv_miss > 240) { lv_lock = 0; break; } }
        /* the colour burst is where the clock says it is, sync or not: keep measuring it, as an analog set does (its colour killer
           is the noise and burst test inside live_burst) */
        if (g3_fly_color && nrows >= 8) {
            /* black from the back porches where the clock puts them (median over the strip): the old picture-mean guess made bands
               of the wrong brightness. Used when it is believable next to the last strip with sync. */
            float t[MAXR]; for (int r = 0; r < nrows; r++) t[r] = lv_pp[r];
            float bk = nth(t, nrows, nrows / 2), d = (bk - lv_blast) * lv_sc; if (d < 0) d = -d;
            if (!lv_blast_on || d < 25.0f) for (int r = 0; r < nrows; r++) lv_b[r] = bk;
            live_burst();
        }
    }
    o->sync = sync;
    lv_sync_on = sync;
    if (out) {
        lv_soft = (g3_noise_ire - 5.0f) * 0.1f; if (lv_soft < (float)g3_soft * 0.01f) lv_soft = (float)g3_soft * 0.01f;
        lv_soft = lv_soft < 0 ? 0 : lv_soft > 1 ? 1 : lv_soft;
        live_lost(out);
        g3_par(live_rows_job, out, 0);
        if (sync || g3_fly_color) live_fill(out);
        if (sync) live_conceal(out);
        PROF(5);
        /* canvas rows whose two field lines are now both known */
        int l0 = lv_fl[0], l1 = lv_fl[out - 1];
        const float sy = 360.0f / (float)(FL - VIS0);
        int y0 = (int)__builtin_floorf((float)(l0 - 1 - VIS0) * sy) + 1, y1 = (int)__builtin_floorf((float)(l1 - VIS0) * sy) + 1;
        if (l1 >= FL - 2) { y1 = 360; o->field = 1; g3_fcount++; }
        o->y0 = y0 < 0 ? 0 : y0; o->y1 = y1 < 0 ? 0 : y1 > 360 ? 360 : y1;
    }
    /* lines that could not be placed are given up, so the picture never waits for them */
    if (next < abs0 + endp - 1.5 * lv_per) next = abs0 + endp - 0.5 * lv_per;
    if (next > lv_done) lv_done = next;
    return out;
}
