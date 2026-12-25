#include "g3_analog.h"

/* stage times of the live path, in 10 ns units (summed; the daemon reads and clears them) */
uint32_t g3_prof[8];
#if defined(__aarch64__) && !defined(__APPLE__)
static inline uint64_t tick(void) { uint64_t t, f; __asm__ volatile("isb\n\tmrs %0, cntvct_el0\n\tmrs %1, cntfrq_el0" : "=r"(t), "=r"(f)); return t * (100000000u / f); }
#else
static inline uint64_t tick(void) { return 0; }
#endif
#define PROF(i) do { uint64_t t_ = tick(); g3_prof[i] += (uint32_t)(t_ - pt); pt = t_; } while (0)

#define NS      262144      /* one NTSC field of field-FM samples (17.07 ms); I/Q captures use up to 245760 */
#define FSAMP   15360000.0
/* Video standard. NTSC is the default; the live path switches to PAL when the line length says so (g3_live.h, live_std).
 * Everything that differs between the two is in these variables; with the NTSC values the arithmetic is what it was. */
#define FLMAX   320         /* field lines stored (PAL: 313) */
static int   g_pal;                         /* 0 NTSC, 1 PAL */
static float g_lp = 976.25f;                /* samples per line: 63.556 us; PAL 64 us = 983.04 */
static int   g_fl = 262;                    /* field lines kept; PAL 313 */
static int   g_vis0 = 20;                   /* first visible field line (rest is vertical blanking); PAL 26 */
static int   g_cx;                          /* picture start after CROP0, samples: PAL's back porch is longer (24) */
static int   g_hl = 488;                    /* half a line, samples; PAL 492 */
static int   g_nv = 6;                      /* broad half-lines in the V-sync; PAL 5 */
static int   g_bp = 161;                    /* back porch after the burst, from the row start; PAL 170 */
static int   g_b0 = 84, g_bn = 34;          /* burst window: start after the sync edge, length; PAL 88, 32 */
static float g_sire = 40.0f;                /* sync height in IRE; PAL 43 (300 mV of 700) */
static float g_span = 92.5f, g_setup = 7.5f;/* black to white, and black above blanking, IRE; PAL 100 and 0 */
static double g_fsc = 315.0e6 / 88.0;       /* colour subcarrier, Hz; PAL 4433618.75 */
#define LINE_P  g_lp
#define COL     40
#define FL      g_fl
#define LW      976
#define MAXE    700
#define MAXR    320
#define OUTW    640
#define TWO_PI  6.283185307179586
#define PI_F    3.14159265f
#define HALF_PI_F 1.57079632679489661923f
#define LUMA_A  200
#define LUMA_N  750
#define CROP0   176
#define CROPW   800
int g3_std;   /* detected video standard: 0 unknown, 1 NTSC, 2 PAL (PAL is decoded by the live path only) */
#define RX_GAP  92160       /* samples the radio drops at each of its 6 ms receive breaks */
#define SW 15                    /* sync smoothing window (odd). Was 5: a 72-sample line sync survives 15 intact, with ~5 dB less noise */
#define SHW (SW / 2)
#define S5M (255 * SW)           /* s5 in -S5M..S5M */
#define S5H (2 * S5M + 1)
#define VIS0    g_vis0

static float hz[NS];
static float v5[NS];
static int16_t s5[NS];   /* field-FM path: sum of 5 neighbouring (byte - median) values, the sync detector's input */

/* parallel-for hook: the daemon installs its thread pool (g3_par = ...). fn(worker, lo, hi, arg) runs once per worker over
   its share of [0, n); worker indexes are 0..G3_MAXW-1. The default runs everything on the calling thread. */
static void g3_par_serial(g3_job_fn fn, int n, void *arg) { fn(0, 0, n, arg); }
void (*g3_par)(g3_job_fn fn, int n, void *arg) = g3_par_serial;
struct g3_scr { float dR[LW], dI[LW], lpR[LW], lpI[LW], yv[LW], PR[LW + 1], PI[LW + 1], oy[OUTW], oR[OUTW], oI[OUTW]; };
static struct g3_scr g3_scr[G3_MAXW];
/* output pixel x -> luma sample position (quarter-sample exact: 800/640 = 5/4) and chroma sample index; set in init_tables */
static int ox_q[OUTW], ox_n[OUTW]; static float ox_fr[OUTW];
static float rowbuf[MAXR][LW];
static int   rowk[MAXR];
static int   nrows;
static float fld_luma[FLMAX][LUMA_N];
static float fld_luma4[FLMAX][(LUMA_N + 3) / 4];
static float fld_sum[FLMAX], fld_sq[FLMAX];
static float fld_sum4[FLMAX], fld_sq4[FLMAX];   /* the same statistics over every 4th luma sample (registration search) */
#define LUMA_S 4
#define LUMA_M ((LUMA_N + LUMA_S - 1) / LUMA_S)
static uint8_t fld_have[FLMAX];
static uint8_t fld_age[FLMAX];
static uint8_t fld_half[FLMAX];      /* 1: this line came from a field that sits half a line lower (the other NTSC field) */       /* merged captures since this line was last updated */
static float fld_rough[FLMAX];       /* roughness (noise) of the stored line */
static uint32_t fld_px[FLMAX][OUTW];
/* Weave. Both NTSC fields write the same field line numbers, half a line apart (fld_half), so each new field overwrote the other's
 * lines and the screen only ever held one field stretched over the full height: thin horizontal detail (OSD text, edges) moved up and
 * down by a line 30 times a second. Measured on the bench 2026-12-13 (f101, still scene): OSD text differed twice as much from one
 * picture to the next as from one to the next-but-one (same field), flat areas not at all. So before a line is overwritten by the
 * other field it is kept here, and the blit draws from both fields' lines at their true heights. fld_ot: field count when kept; only
 * used while that is at most WEAVE_MAXAGE fields old (one field lost on the way is fine; a camera that sends one field type only never
 * fills it). g3_weave 0: one field, as before.
 * OFF by default: in flight (2026-12-13, GVR DJI_0052 against 0051) every moving edge came out double (the two fields are 16 ms apart)
 * and the extra copying cost about a fifth of the pictures (34 against 42 a second): blurry and stuttery. Only a still picture gains. */
#define WEAVE_MAXAGE 3u
static uint32_t fld_po[FLMAX][OUTW];
static uint8_t fld_oh[FLMAX];        /* fld_half of the kept line */
static uint32_t fld_ot[FLMAX], g3_fcount;
int g3_weave = 0;

/* OSD text. The camera's OSD chip draws the same text into both fields, on the same field lines, so where the scene is right with
 * the second field half a line lower (g3_live_half), the text jumped half a line every field: the most visible jitter on a still
 * picture (bench 2026-12-13). Blocks of 16 pixels on a line that hold both near-white and near-black (the text's white with its
 * black edge), and that are also the same in the other field's line of the same number (the text is; a scene edge, half a line
 * away there, is not), are marked when the line is stored, and drawn with both fields at the same height, a quarter line from each:
 * the text then stays still. Tinkerglass's test (near-white and near-black in a block) caught dark/bright borders of the scene and
 * little of our OSD, whose white the decoder gives at 160-250. The placement is an idea from
 * tinkerglass-mod-analog (picture.c, AGPL; not its code). g3_osd_fix 0: off. */
#define TXT_B 16
#define TXT_N (OUTW / TXT_B)
#define TXT_LIGHT 140             /* levels of green as the decoder gives the OSD: its black edge 0-20, its white 160-250 */
#define TXT_DARK 30
static uint8_t fld_txt[FLMAX][TXT_N], fld_tcnt[FLMAX][TXT_N];   /* tcnt: fields in a row that matched, up to 4; text from 2 (no flicker) */
static uint16_t fld_tdark[2][FLMAX][TXT_N];  /* each field's dark pixels per block (a bit each), per line; 0: not text-like */
int g3_osd_fix = 1;
static void txt_mark(int fl, int half)
{
    const uint32_t *p = fld_px[fl];
    uint16_t *me = fld_tdark[half & 1][fl], *other = fld_tdark[!(half & 1)][fl];
    for (int b = 0; b < TXT_N; b++, p += TXT_B) {
        unsigned dark = 0, flips = 0; int last = 0;
        for (int x = 0; x < TXT_B; x++) {
            unsigned g = (p[x] >> 8) & 255u; int c = g <= TXT_DARK ? -1 : g >= TXT_LIGHT ? 1 : 0;
            if (c < 0) dark |= 1u << x;
            if (c) { flips += last && c != last; last = c; }
        }
        me[b] = flips >= 2 ? (uint16_t)dark : 0;            /* a stroke: dark, light, dark (or the other way) */
        const unsigned both = (unsigned)__builtin_popcount(me[b] & other[b]), any = (unsigned)__builtin_popcount(me[b] | other[b]);
        const int match = me[b] && other[b] && both * 2 >= any;   /* the other field has its dark pixels in the same places */
        uint8_t *c = &fld_tcnt[fl][b];
        *c = match ? (*c < 4 ? *c + 1 : 4) : (*c ? *c - 1 : 0);
        fld_txt[fl][b] = *c >= 2;
    }
}
static float tmpf[NS];
static uint32_t bins[4096];
static uint8_t nzm[NS];
static int16_t sI[NS], sQ[NS];
static float cosT[LW], sinT[LW];
static float cosP[LW], sinP[LW];      /* the same for the PAL subcarrier */
static int tables_ready;
static int g_hole0, g_hole1;      /* overwritten block (pair indices), -1 if none */


static inline float fast_atan2f(float y, float x)
{
    float ax = x < 0.0f ? -x : x, ay = y < 0.0f ? -y : y;
    float mn = ax < ay ? ax : ay, mx = ax > ay ? ax : ay;
    if (mx < 1e-12f) return 0.0f;
    float a = mn / mx, s = a * a;
    float r = ((-0.0464964749f * s + 0.15931422f) * s - 0.327622764f) * s * a + a;
    if (ay > ax) r = HALF_PI_F - r;
    if (x < 0.0f) r = PI_F - r;
    if (y < 0.0f) r = -r;
    return r;
}

/* p-quantile (0..1) of a[0..n) using a 4096-bin histogram */
static float quant(const float *a, int n, float p)
{
    float lo = a[0], hi = a[0];
    for (int i = 1; i < n; i++) { if (a[i] < lo) lo = a[i]; if (a[i] > hi) hi = a[i]; }
    if (hi - lo < 1e-9f) return lo;
    for (int i = 0; i < 4096; i++) bins[i] = 0;
    float sc = 4095.0f / (hi - lo);
    for (int i = 0; i < n; i++) bins[(int)((a[i] - lo) * sc)]++;
    uint32_t target = (uint32_t)(p * (float)n), acc = 0;
    for (int i = 0; i < 4096; i++) { acc += bins[i]; if (acc > target) return lo + ((float)i + 0.5f) / sc; }
    return hi;
}

/* two quantiles of a[0..n) from one 4096-bin histogram (same binning as quant) */
static void quant2(const float *a, int n, float p0, float p1, float *q0, float *q1)
{
    float lo = a[0], hi = a[0];
    for (int i = 1; i < n; i++) { float v = a[i]; lo = v < lo ? v : lo; hi = v > hi ? v : hi; }
    if (hi - lo < 1e-9f) { *q0 = *q1 = lo; return; }
    for (int i = 0; i < 4096; i++) bins[i] = 0;
    float sc = 4095.0f / (hi - lo);
    for (int i = 0; i < n; i++) bins[(int)((a[i] - lo) * sc)]++;
    uint32_t t0 = (uint32_t)(p0 * (float)n), t1 = (uint32_t)(p1 * (float)n), acc = 0; int d0 = 0, d1 = 0;
    *q0 = *q1 = hi;
    for (int i = 0; i < 4096 && !(d0 && d1); i++) {
        acc += bins[i];
        if (!d0 && acc > t0) { *q0 = lo + ((float)i + 0.5f) / sc; d0 = 1; }
        if (!d1 && acc > t1) { *q1 = lo + ((float)i + 0.5f) / sc; d1 = 1; }
    }
}

static float nth(float *a, int n, int k)
{
    int l = 0, r = n - 1;
    while (l < r) {
        float p = a[(l + r) / 2]; int i = l, j = r;
        while (i <= j) {
            while (a[i] < p) i++;
            while (a[j] > p) j--;
            if (i <= j) { float t = a[i]; a[i] = a[j]; a[j] = t; i++; j--; }
        }
        if (k <= j) r = j; else if (k >= i) l = i; else break;
    }
    return a[k];
}

static void init_tables(void)
{
    if (tables_ready) return;
    double W = TWO_PI * (315.0e6 / 88.0) / FSAMP, c = 1.0, s = 0.0;
    /* exact rotation by W each step, in double precision */
    double cw, sw; {
        /* cos/sin of W by Taylor after range reduction */
        double x = W; double x2 = x * x;
        cw = 1 - x2 / 2 + x2 * x2 / 24 - x2 * x2 * x2 / 720 + x2 * x2 * x2 * x2 / 40320 - x2 * x2 * x2 * x2 * x2 / 3628800;
        sw = x - x * x2 / 6 + x * x2 * x2 / 120 - x * x2 * x2 * x2 / 5040 + x * x2 * x2 * x2 * x2 / 362880 - x * x2 * x2 * x2 * x2 * x2 / 39916800;
    }
    for (int n = 0; n < LW; n++) {
        cosT[n] = (float)c; sinT[n] = (float)s;
        double nc = c * cw - s * sw, ns = s * cw + c * sw; c = nc; s = ns;
    }
    for (int x = 0; x < OUTW; x++) {
        int fx4 = CROP0 * 4 + x * 5;
        ox_q[x] = fx4 >> 2; ox_fr[x] = (float)(fx4 & 3) * 0.25f;
        if (ox_q[x] > LW - 2) { ox_q[x] = LW - 2; ox_fr[x] = 1.0f; }   /* never read past the line */
        ox_n[x] = CROP0 + (x * CROPW) / OUTW;
    }
    tables_ready = 1;
}

void g3_analog_reset(void)
{
    for (int i = 0; i < FL; i++) { fld_have[i] = 0; fld_ot[i] = 0; for (int b = 0; b < TXT_N; b++) fld_tdark[0][i][b] = fld_tdark[1][i][b] = 0; }
    g3_fcount += 2u * WEAVE_MAXAGE;   /* every kept line is too old now */
}

/* ---- 1. unpack the 8-byte-pair capture onto one timeline ---- */
static int g_nohole;     /* 1: the buffer is the clean tail only, skip dead-block detection */
static int unpack(const uint8_t *raw, uint32_t nbytes)
{
    const int16_t *s = (const int16_t *)raw;
    int N = (int)(nbytes / 8); if (N > NS) N = NS;
    for (int n = 0; n < N; n++) nzm[n] = (s[4 * n + 2] | s[4 * n + 3]) != 0;
    int e0 = -1, e1 = -1, cnt = 0, prev = 0;
    for (int n = 0; n < 32 && n < N; n++) cnt += nzm[n];
    for (int n = 0; n < N && !g_nohole; n++) {
        if (n + 32 < N) cnt += nzm[n + 32];
        if (n - 33 >= 0) cnt -= nzm[n - 33];
        int m = cnt * 2 > 65;
        if (n > 0 && m != prev) { if (e0 < 0) e0 = n; else if (e1 < 0) { e1 = n; break; } }
        prev = m;
    }
    g_hole0 = e0; g_hole1 = e1;
    if (e0 < 0 || e1 < 0) {
        for (int n = 0; n < N; n++) { sI[n] = s[4 * n]; sQ[n] = s[4 * n + 1]; }
        return N;
    }
    for (int n = 0; n < e0; n++) { sI[n] = s[4 * n]; sQ[n] = s[4 * n + 1]; }
    for (int n = e1; n < N; n++) { sI[n] = s[4 * n]; sQ[n] = s[4 * n + 1]; }
    /* tail statistics -> blanking-level tone for the overwritten block */
    int tn = N - e1; double mi = 0, mq = 0;
    for (int n = e1; n < N; n++) { mi += sI[n]; mq += sQ[n]; }
    mi /= tn; mq /= tn;
    double e = 0;
    for (int n = e1; n < N; n++) { double a = sI[n] - mi, b = sQ[n] - mq; e += a * a + b * b; }
    float amp = __builtin_sqrtf((float)(e / tn));
    for (int n = 1; n < tn; n++) {
        float ai = (float)(sI[e1 + n - 1] - mi), aq = (float)(sQ[e1 + n - 1] - mq), bi = (float)(sI[e1 + n] - mi), bq = (float)(sQ[e1 + n] - mq);
        tmpf[n] = fast_atan2f(ai * bq - aq * bi, ai * bi + aq * bq);
    }
    tmpf[0] = tmpf[1];
    for (int n = 0; n < tn; n++) {
        float a = 0; int c = 0;
        for (int k = -2; k <= 2; k++) if (n + k >= 0 && n + k < tn) { a += tmpf[n + k]; c++; }
        hz[n] = a / 5.0f; (void)c;           /* zero-padded mean like numpy 'same' */
    }
    float w = quant(hz, tn, 0.35f);
    double c = 1, sn = 0, cw = 1 - (double)w * w / 2 + (double)w * w * w * w / 24, sw = (double)w - (double)w * w * w / 6 + (double)w * w * w * w * w / 120;
    for (int n = e0; n < e1; n++) {
        sI[n] = (int16_t)(amp * c + mi + (amp * c + mi >= 0 ? 0.5 : -0.5));
        sQ[n] = (int16_t)(amp * sn + mq + (amp * sn + mq >= 0 ? 0.5 : -0.5));
        double nc = c * cw - sn * sw, ns2 = sn * cw + c * sw; c = nc; sn = ns2;
    }
    return N;
}

/* ---- 2. ellipse-corrected FM discriminator (C5VRX) ---- */
static int solve5(double A[5][6])
{
    for (int c = 0; c < 5; c++) {
        int p = c; for (int r = c + 1; r < 5; r++) if (A[r][c] * A[r][c] > A[p][c] * A[p][c]) p = r;
        if (A[p][c] * A[p][c] < 1e-30) return 0;
        for (int k = 0; k < 6; k++) { double t = A[c][k]; A[c][k] = A[p][k]; A[p][k] = t; }
        for (int r = 0; r < 5; r++) if (r != c) { double f = A[r][c] / A[c][c]; for (int k = c; k < 6; k++) A[r][k] -= f * A[c][k]; }
    }
    return 1;
}

static void discriminate(int N)
{
    double mi = 0, mq = 0;
    for (int n = 0; n < N; n++) { mi += sI[n]; mq += sQ[n]; }
    mi /= N; mq /= N;
    double e = 0;
    for (int n = 0; n < N; n++) { double a = sI[n] - mi, b = sQ[n] - mq; e += a * a + b * b; }
    double sc = 1.0 / __builtin_sqrt(e / N + 1e-9);
    double A[5][6]; for (int r = 0; r < 5; r++) for (int c = 0; c < 6; c++) A[r][c] = 0;
    for (int n = 0; n < N; n += 4) {
        double x = (sI[n] - mi) * sc, y = (sQ[n] - mq) * sc, f[5] = { x * x, x * y, y * y, x, y };
        for (int r = 0; r < 5; r++) { for (int c = 0; c < 5; c++) A[r][c] += f[r] * f[c]; A[r][5] += f[r]; }
    }
    double x0 = 0, y0 = 0, gi, gq, rho;
    if (solve5(A)) {
        double a = A[0][5] / A[0][0], b = A[1][5] / A[1][1], cc = A[2][5] / A[2][2], d = A[3][5] / A[3][3], ee = A[4][5] / A[4][4];
        double m00 = 2 * a, m01 = b, m11 = 2 * cc, det = m00 * m11 - m01 * m01;
        if (det * det > 1e-30) { x0 = (-d * m11 + ee * m01) / det; y0 = (-ee * m00 + d * m01) / det; }
    }
    double sxx = 0, syy = 0, sxy = 0; int cnt = 0;
    for (int n = 0; n < N; n += 4) { double x = (sI[n] - mi) * sc - x0, y = (sQ[n] - mq) * sc - y0; sxx += x * x; syy += y * y; sxy += x * y; cnt++; }
    gi = __builtin_sqrt(sxx / cnt); gq = __builtin_sqrt(syy / cnt);
    rho = sxy / cnt / (gi * gq + 1e-12);
    double s = __builtin_sqrt(1.0 - rho * rho > 1e-9 ? 1.0 - rho * rho : 1e-9);
    float px = 0, py = 0;
    {
        /* x = ((I-mi)*sc - x0)/gi ; y = ((((Q-mq)*sc - y0)/gq) - rho*x)/s, folded into float constants */
        float ax = (float)(sc / gi), bx = (float)(-(mi * sc + x0) / gi);
        float ay = (float)(sc / (gq * s)), by0 = (float)(-(mq * sc + y0) / (gq * s)), rr = (float)(rho / s);
        for (int n = 0; n < N; n++) {
            float cx = (float)sI[n] * ax + bx;
            float cy = (float)sQ[n] * ay + by0 - rr * cx;
            if (n == 0) { hz[0] = 0; } else hz[n] = fast_atan2f(px * cy - py * cx, px * cx + py * cy) * (float)(FSAMP / TWO_PI);
            px = cx; py = cy;
        }
    }
    hz[0] = hz[1];
    float med = quant(hz, N, 0.5f);
    for (int n = 0; n < N; n++) hz[n] -= med;
}

/* ---- 3. colour for one line (IRE row in, ARGB out) ---- */
int g3_cfilt = 1;
int g3_sat = 70;     /* colour saturation in percent of the burst-normalised level (100 = strict NTSC). 70: closer to an analog monitor */
int g3_hue = 0;      /* hue rotation in degrees */
int g3_soft = 0;     /* luma softening in percent (0 = off) */
static float hue_c = 1.0f, hue_s = 0.0f; static int hue_set = 0;
static void hue_update(void)
{
    if (hue_set == g3_hue) return;
    hue_set = g3_hue;
    float x = (float)g3_hue * (PI_F / 180.0f), x2 = x * x;      /* |hue| <= 45 degrees: Taylor is exact enough */
    hue_c = 1 - x2 / 2 + x2 * x2 / 24 - x2 * x2 * x2 / 720;
    hue_s = x - x * x2 / 6 + x * x2 * x2 / 120 - x * x2 * x2 * x2 / 5040;
}
int g3_ysharp = 1;   /* luma resampling: 0 = 3-sample average (old), 1 = exact position, 2/3 = plus mild/stronger sharpening */   /* chroma low-pass: 0 = one 24-tap average (old), 1 = 17 then 13 */

float g3_noise_ire;      /* white noise of the last field, measured on the sync tips (IRE rms) */
static int g_fmrow;      /* 1: rows come from build_rows_fm/burst_field (common colour reference, sub-sample position) */
static void line_ref(const float *r, float *cb, float *sb, float *amp, float *conf, float *fr);
static void line_rgb(const float *r, uint32_t *out, struct g3_scr *scr)   /* call hue_update() once before a batch */
{
    float *dR = scr->dR, *dI = scr->dI, *lpR = scr->lpR, *lpI = scr->lpI, *yv = scr->yv;
    float bR = 0, bI = 0;
    for (int n = 0; n < LW; n++) { dR[n] = r[n] * cosT[n]; dI[n] = -r[n] * sinT[n]; }   /* r * exp(-jWn) */
    for (int n = COL + 84; n < COL + 84 + 34; n++) { bR += dR[n]; bI += dI[n]; }
    bR /= 34; bI /= 34;
    float amp = 2.0f * __builtin_sqrtf(bR * bR + bI * bI);
    int mono = amp < 2.0f;
    float cb = 1, sb = 0;
    if (!mono) { float m = amp / 2.0f; cb = bR / m; sb = -bI / m; }      /* exp(-j angle(b)) = conj(b)/|b| */
    float conf = 1.0f, fr = 0.0f, soft_auto = 0.0f;
    if (g_fmrow) { line_ref(r, &cb, &sb, &amp, &conf, &fr); mono = amp <= 0.0f; soft_auto = (g3_noise_ire - 5.0f) * (1.0f / 10.0f); }
    if (g3_cfilt == 0) {                                                   /* old: moving average of 24, 'same' alignment */
        float a = 0, b2 = 0;
        for (int k = 0; k < 12 && k < LW; k++) { a += dR[k]; b2 += dI[k]; }   /* window for n=0 is [-12,11] */
        for (int n = 0; n < LW; n++) {
            int hi = n + 11, lo = n - 13;
            if (n > 0 && hi < LW) { a += dR[hi]; b2 += dI[hi]; }
            if (n > 0 && lo >= 0) { a -= dR[lo]; b2 -= dI[lo]; }
            lpR[n] = a * (1.0f / 24.0f); lpI[n] = b2 * (1.0f / 24.0f);
        }
    } else {
        /* moving average of 17 then of 13: both lengths hold a near-whole number of subcarrier periods, so the luma that the
           mix moved up to -fsc is cancelled (about -79 dB at DC, -38 dB up to 1 MHz of luma, against -24 dB for one 24-tap
           average, which left the cross-colour checkerboard), and chroma keeps ~325 kHz (-3 dB) instead of ~284 kHz.
           Windows shrink at the line ends, as a 'same' moving average (samples outside the line count as nothing).
           Each average is a difference of running totals: one add per sample, then a branch-free loop the compiler
           vectorises (the earlier rolling-window loop took ~26 us per line on the goggles' A55). */
        static const float rcp[20] = { 0.0f, 1.0f, 1.0f / 2, 1.0f / 3, 1.0f / 4, 1.0f / 5, 1.0f / 6, 1.0f / 7, 1.0f / 8, 1.0f / 9,
            1.0f / 10, 1.0f / 11, 1.0f / 12, 1.0f / 13, 1.0f / 14, 1.0f / 15, 1.0f / 16, 1.0f / 17, 1.0f / 18, 1.0f / 19 };
        float *PR = scr->PR, *PI = scr->PI, *tR = dR, *tI = dI;   /* the mix is in PR/PI once summed: t reuses its buffers */
        PR[0] = PI[0] = 0.0f;
        for (int k = 0; k < LW; k++) { PR[k + 1] = PR[k] + dR[k]; PI[k + 1] = PI[k] + dI[k]; }
        for (int m = 0; m < 8; m++) { int b = m + 8; float iv = rcp[b + 1]; tR[m] = PR[b + 1] * iv; tI[m] = PI[b + 1] * iv; }
        for (int m = 8; m < LW - 8; m++) { tR[m] = (PR[m + 9] - PR[m - 8]) * (1.0f / 17.0f); tI[m] = (PI[m + 9] - PI[m - 8]) * (1.0f / 17.0f); }
        for (int m = LW - 8; m < LW; m++) { int a = m - 8; float iv = rcp[LW - a]; tR[m] = (PR[LW] - PR[a]) * iv; tI[m] = (PI[LW] - PI[a]) * iv; }
        PR[0] = PI[0] = 0.0f;
        for (int k = 0; k < LW; k++) { PR[k + 1] = PR[k] + tR[k]; PI[k + 1] = PI[k] + tI[k]; }
        for (int n = 0; n < 6; n++) { int b = n + 6; float iv = rcp[b + 1]; lpR[n] = PR[b + 1] * iv; lpI[n] = PI[b + 1] * iv; }
        for (int n = 6; n < LW - 6; n++) { lpR[n] = (PR[n + 7] - PR[n - 6]) * (1.0f / 13.0f); lpI[n] = (PI[n + 7] - PI[n - 6]) * (1.0f / 13.0f); }
        for (int n = LW - 6; n < LW; n++) { int a = n - 6; float iv = rcp[LW - a]; lpR[n] = (PR[LW] - PR[a]) * iv; lpI[n] = (PI[LW] - PI[a]) * iv; }
    }
    for (int n = 0; n < LW; n++) {
        float chroma = 2.0f * (lpR[n] * cosT[n] - lpI[n] * sinT[n]);     /* Re(lp * exp(+jWn)) */
        yv[n] = mono ? r[n] : r[n] - chroma;
    }
    /* picture controls: saturation (percent) and hue (degrees) rotate/scale the burst-referenced colour vector */
    float csc = mono || conf <= 0.0f ? 0.0f : (40.0f / amp) * (float)g3_sat * 0.01f * conf;
    float cbh = cb * hue_c - sb * hue_s, sbh = sb * hue_c + cb * hue_s;
    float soft = (float)g3_soft * 0.01f;        /* noisy field: soften the luma, up to a plain 3-sample average */
    if (soft_auto > soft) soft = soft_auto > 1.0f ? 1.0f : soft_auto;
    float *oy = scr->oy, *oR = scr->oR, *oI = scr->oI;
    if (g3_ysharp == 0) {                           /* old: average of 3 samples (cuts 3 MHz detail to ~56%) */
        for (int x = 0; x < OUTW; x++) {
            int n = CROP0 + (x * CROPW) / OUTW; float y = 0;
            for (int k = -1; k <= 1; k++) { int q = n + k; q = q < 0 ? 0 : q >= LW ? LW - 1 : q; y += yv[q]; }
            oy[x] = y / 3.0f;
        }
    } else {                                        /* sample at the exact position (x * 1.25), linear */
        for (int x = 0; x < OUTW; x++) { float f = ox_fr[x] + fr; int q = ox_q[x] + (f >= 1.0f) - (f < 0.0f); f -= (float)(f >= 1.0f) - (float)(f < 0.0f); oy[x] = yv[q] + (yv[q + 1] - yv[q]) * f; }
        if (soft > 0.0f)                            /* soften: blend toward a 3-sample average (tames edge halos) */
            for (int x = 0; x < OUTW; x++) {
                int q = ox_q[x], q0 = q > 0 ? q - 1 : 0; float m3 = (yv[q0] + yv[q] + yv[q + 1]) * (1.0f / 3.0f);
                oy[x] += (m3 - oy[x]) * soft;
            }
        if (g3_ysharp >= 2)                         /* mild unsharp mask against a 5-sample average */
            for (int x = 0; x < OUTW; x++) {
                int q = ox_q[x]; float m = 0; for (int k = -2; k <= 2; k++) { int t = q + k; t = t < 0 ? 0 : t >= LW ? LW - 1 : t; m += yv[t]; }
                oy[x] += (oy[x] - m * 0.2f) * (g3_ysharp == 2 ? 0.35f : 0.6f);
            }
    }
    for (int x = 0; x < OUTW; x++) { int n = ox_n[x]; oR[x] = lpR[n]; oI[x] = lpI[n]; }
    /* colour and packing: branch-free, so it vectorises; mono lines have csc = 0, which gives grey exactly as before */
    const float kR = cbh * csc, kI = sbh * csc;
    for (int x = 0; x < OUTW; x++) {
        float y = (oy[x] - 7.5f) * (1.0f / 92.5f);
        float relR = oR[x] * kR - oI[x] * kI, relI = oR[x] * kI + oI[x] * kR;
        float by = -relR * (1.0f / (92.5f * 0.492f)), ry = -relI * (1.0f / (92.5f * 0.877f));
        float R = y + ry, G = y - 0.509f * ry - 0.194f * by, B = y + by;
        R = R < 0.0f ? 0.0f : R > 1.0f ? 1.0f : R; G = G < 0.0f ? 0.0f : G > 1.0f ? 1.0f : G; B = B < 0.0f ? 0.0f : B > 1.0f ? 1.0f : B;
        out[x] = 0xff000000u | ((uint32_t)(R * 255.0f + 0.5f) << 16) | ((uint32_t)(G * 255.0f + 0.5f) << 8) | (uint32_t)(B * 255.0f + 0.5f);
    }
}

/* ---- 4. sync, rows, field merge ---- */
static int hsE[MAXE], hsIdx[MAXE], bpE[64], nh, nbp;
/* g3_subsync: each line sync's position to a fraction of a sample, from the middle of its two threshold crossings (both edges,
   each interpolated between the two samples around it); 0: the first sample under the threshold, as before. The line clock
   fits these. With the leading edge, each strip's own threshold moved its lines by up to 4 samples (~60-120 ns of jitter). */
int g3_subsync = 1;
#define SYNC_HALF 36.1f   /* 4.7 us / 2 at 15.36 MS/s */
static float hsF[MAXE], hsW[MAXE];

/* starts of runs of v5 < thr whose length lies in [minl, maxl] */
static int collect(int N, float thr, int minl, int maxl, int *out, int cap)
{
    int n = 0, i = 0;
    while (i < N) {
        if (v5[i] < thr) {
            int st = i; while (i < N && v5[i] < thr) i++;
            int l = i - st;
            if (l >= minl && l <= maxl && n < cap) out[n++] = st;
        } else i++;
    }
    return n;
}

static void sync_stage(int N)
{
    for (int n = 0; n < 2 && n < N; n++) {      /* edges: missing taps count as zero, as before */
        float a = 0; for (int k = -2; k <= 2; k++) if (n + k >= 0 && n + k < N) a += hz[n + k];
        v5[n] = a / 5.0f;
    }
    for (int n = (N > 4 ? N - 2 : 2); n < N; n++) {
        float a = 0; for (int k = -2; k <= 2; k++) if (n + k >= 0 && n + k < N) a += hz[n + k];
        v5[n] = a / 5.0f;
    }
    for (int n = 2; n < N - 2; n++) v5[n] = (hz[n - 2] + hz[n - 1] + hz[n] + hz[n + 1] + hz[n + 2]) * 0.2f;
    float tip, blank; quant2(v5, N, 0.02f, 0.35f, &tip, &blank);
    float thr50 = tip + 0.5f * (blank - tip), thr75 = tip + 0.75f * (blank - tip);
    static int first[MAXE], cand[MAXE];
    nh = collect(N, thr50, 55, 110, hsE, MAXE);
    int nf = nh; for (int i = 0; i < nf; i++) first[i] = hsE[i];
    int nc = collect(N, thr75, 50, 120, cand, MAXE);
    for (int i = 0; i < nc && nh < MAXE; i++) {
        int far = 1;
        for (int j = 0; j < nf; j++) { int d = first[j] - cand[i]; if (d < 0) d = -d; if (d <= 300) { far = 0; break; } }
        if (far) hsE[nh++] = cand[i];
    }
    for (int i = 1; i < nh; i++) { int v = hsE[i], j = i - 1; while (j >= 0 && hsE[j] > v) { hsE[j + 1] = hsE[j]; j--; } hsE[j + 1] = v; }
    nbp = collect(N, thr50, 350, 1 << 30, bpE, 64);
    /* video standard from the line length: NTSC 63.56 us = 976.3 samples, PAL 64.00 us = 983.0 samples */
    {
        static int dl[MAXE]; int nd = 0;
        for (int i = 1; i < nh; i++) { int d = hsE[i] - hsE[i - 1]; if (d > 960 && d < 1000) dl[nd++] = d; }
        if (nd >= 40) {
            for (int i = 1; i < nd; i++) { int v = dl[i], j = i - 1; while (j >= 0 && dl[j] > v) { dl[j + 1] = dl[j]; j--; } dl[j + 1] = v; }
            int med = dl[nd / 2];
            g3_std = med <= 979 ? 1 : 2;
        }
    }
}

static float lumaf(const float *r, int n) { return (r[n - 2] + r[n - 1] + r[n] + r[n + 1]) * 0.25f; }

static int g_have_v;
static float g_line1;
float g3_last_line1;   /* debug: fractional first-line position of the last field with a V-sync */

/* A break in the stream that is not the radio's usual 92160-sample gap cannot be placed: the line count across it is
   unknown, and guessing moves every later row (the picture tears). With g3_gapstop the rows after it are dropped and the
   previous field's lines stay there instead. */
int g3_gapstop = 1, g3_jit;
int g3_gap_ok, g3_gap_bad, g3_gap_pos = -1, g3_gap_pos2 = -1;   /* gap positions (sample index of the first pulse after the gap) */   /* debug: re-anchors over the radio gap that fitted 92160 samples / that did not */
static uint8_t hsOk[MAXE], hsGap[MAXE];   /* accepted line syncs; first one after a stream break */
static int number_lines(void)
{
    g3_gap_ok = g3_gap_bad = g3_jit = 0; g3_gap_pos = g3_gap_pos2 = -1;
    if (nh < 2) return 0;
    /* Line numbers. A pulse counts as an H-sync only if it sits a whole number of line periods (within 8 samples) after
       the last accepted one; anything else (equalising pulses at half lines, noise) is dropped. Counting every pulse as
       at least one new line, as before, pushed all later rows down by one per false pulse. */
    int g0 = -1;
    for (int i = 0; i + 1 < nh && g0 < 0; i++) {
        float d = (float)(hsE[i + 1] - hsE[i]) - LINE_P;
        if (d > -4.0f && d < 4.0f) g0 = i;
    }
    if (g0 < 0) return 0;
    for (int i = 0; i < nh; i++) { hsOk[i] = 0; hsIdx[i] = 0; hsGap[i] = 0; }
    hsOk[g0] = 1; hsIdx[g0] = (int)((float)hsE[g0] / LINE_P);          /* lines since the start of the buffer */
    for (int i = g0 + 1, pg = g0; i < nh; i++) {
        float q = (float)(hsE[i] - hsE[pg]) / LINE_P; int r = (int)(q + 0.5f);
        float e = (q - (float)r) * LINE_P;
        int ok = r >= 1 && e > -8.0f && e < 8.0f;
        if (!ok && i + 1 < nh) {
            /* The radio stops receiving for exactly 6 ms (92160 samples) about every 55 ms and the stream closes up over the
               gap (measured on field-FM recordings: every break shifts the line phase by the same 394 samples). A pulse that
               fits with that gap added is 94.4 lines later; otherwise re-anchor on a pulse whose successor is one line on. */
            float d = (float)(hsE[i + 1] - hsE[i]) - LINE_P;
            if (d > -4.0f && d < 4.0f) {
                float q2 = (float)(hsE[i] - hsE[pg] + RX_GAP) / LINE_P; int r2 = (int)(q2 + 0.5f);
                float e2 = (q2 - (float)r2) * LINE_P;
                ok = 1;
                if (e2 > -20.0f && e2 < 20.0f) { r = r2; hsGap[i] = 1; g3_gap_ok++; if (g3_gap_pos < 0) g3_gap_pos = hsE[i]; else g3_gap_pos2 = hsE[i]; }
                else if (e > -100.0f && e < 100.0f) { if (r < 1) r = 1; g3_jit++; }   /* one pulse off by a few dozen samples (noise): keep counting lines */
                else { g3_gap_bad++; if (g3_gapstop) break; if (r < 1) r = 1; }
            }
        }
        if (ok) { hsOk[i] = 1; hsIdx[i] = hsIdx[pg] + r; pg = i; }
    }
    for (int i = g0 - 1, pg = g0; i >= 0; i--) {
        float q = (float)(hsE[pg] - hsE[i]) / LINE_P; int r = (int)(q + 0.5f);
        float e = (q - (float)r) * LINE_P;
        int ok = r >= 1 && e > -8.0f && e < 8.0f;
        if (!ok && i >= 1) {
            float d = (float)(hsE[i] - hsE[i - 1]) - LINE_P;
            if (d > -4.0f && d < 4.0f) {
                float q2 = (float)(hsE[pg] - hsE[i] + RX_GAP) / LINE_P; int r2 = (int)(q2 + 0.5f);
                float e2 = (q2 - (float)r2) * LINE_P;
                ok = 1;
                if (e2 > -20.0f && e2 < 20.0f) { r = r2; hsGap[pg] = 1; g3_gap_ok++; if (g3_gap_pos < 0) g3_gap_pos = hsE[pg]; else g3_gap_pos2 = hsE[pg]; }
                else if (e > -100.0f && e < 100.0f) { if (r < 1) r = 1; g3_jit++; }   /* one pulse off by a few dozen samples (noise): keep counting lines */
                else { g3_gap_bad++; if (g3_gapstop) break; if (r < 1) r = 1; }
            }
        }
        if (ok) { hsOk[i] = 1; hsIdx[i] = hsIdx[pg] - r; pg = i; }
    }
    return 1;
}

static int build_rows(int N)
{
    if (!number_lines()) return 0;
    nrows = 0;
    for (int i = 0; i < nh && nrows < MAXR; i++) {
        if (!hsOk[i]) continue;
        int a = hsE[i] - COL;
        if (a >= 0 && a + LW <= N && !(g_hole0 >= 0 && a < g_hole1 + 8 && a + LW > g_hole0 - 8)) { for (int n = 0; n < LW; n++) rowbuf[nrows][n] = hz[a + n]; rowk[nrows++] = hsIdx[i]; }
    }
    g_have_v = 0; g_line1 = 0;
    if (nbp >= 4) {
        int j = -1; for (int i = 0; i < nh; i++) if (hsOk[i] && hsE[i] < bpE[0]) j = i;
        if (j >= 0) { g_have_v = 1; g_line1 = (float)hsIdx[j] + (float)(bpE[0] - hsE[j]) / LINE_P - 3.0f; g3_last_line1 = g_line1; }
    }
    return nrows;
}

/* ---- field-FM path: line clock ----
 * Cutting every line at its own sync edge turns edge noise into jagged verticals, and a line whose sync is lost is lost too.
 * Here each line position comes from a straight line fitted through the syncs of the LCK lines on each side (outliers left
 * out), and lines without a usable sync are placed by the same clock. The window must stay local: a real camera's line rate
 * bends by ~5 samples inside a field and steps at the V-sync, so one straight line over the field is wrong (measured on 11
 * recorded fields). A break in the stream starts a new clock. */
#define LCK   10
#define LEXT  24          /* lines the clock may run on past the first/last sync of a stretch */
static float rowfr[MAXR]; /* sub-sample part of each row's position */
static int   rowa[MAXR];  /* absolute sample index of each row's first column */
static int   rowseg[MAXR];
static float sync_thr;    /* tip/blank midpoint, in the smoothed-sum units of s5 */
static int build_rows_fm(int N)
{
    if (!number_lines()) return 0;
    static int pk[MAXE]; static float pr[MAXE], vh[2 * MAXR];
    nrows = 0; g_have_v = 0; g_line1 = 0;
    int i = 0, seg = 0; float bestv = 1e9f, bestl = 0; int bestok = 0;
    while (i < nh && nrows < MAXR) {
        while (i < nh && !hsOk[i]) i++;
        if (i >= nh) break;
        int n = 0; int k0 = hsIdx[i];
        for (int first = 1; i < nh && (first || !hsGap[i]); i++) {
            if (!hsOk[i]) continue;
            first = 0;
            pk[n] = hsIdx[i]; pr[n] = (float)hsE[i] - (float)(hsIdx[i] - k0) * LINE_P; n++;     /* position minus the nominal grid */
        }
        if (n < 4) continue;
        int nextE = -1; for (int q = i; q < nh; q++) if (hsOk[q]) { nextE = hsE[q]; break; }
        int lo = pk[0] - (seg == 0 ? LEXT : 0), hi = pk[n - 1] + LEXT, row0 = nrows, w0 = 0;
        if (pk[0] - k0 == 0 && seg == 0) while (lo < pk[0] && (float)(lo - k0) * LINE_P + pr[0] < (float)COL) lo++;
        for (int k = lo; k <= hi && nrows < MAXR; k++) {
            while (w0 < n - 1 && pk[w0] < k - LCK) w0++;
            int a = w0, b = w0; while (b < n && pk[b] <= k + LCK) b++;
            if (b - a < 4) { a = b - 4 < 0 ? 0 : b - 4; b = a + 4 > n ? n : a + 4; if (b - a < 4) a = b - 4; }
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
            if (st + LW + 2 > N || (nextE >= 0 && i < nh && st + LW > nextE - 40)) break;
            for (int c = 0; c < LW; c++) rowbuf[nrows][c] = hz[st + c];
            rowfr[nrows] = p - (float)ip; rowa[nrows] = st; rowseg[nrows] = seg; rowk[nrows] = k; nrows++;
        }
        /* V-sync: the six half lines whose body sits at sync-tip level. Averaging 300 samples per half line on the known grid keeps
           this working long after single broad pulses are too torn to measure. */
        int nhl = 2 * (nrows - row0);
        for (int h = 0; h < nhl; h++) {
            int st = rowa[row0 + h / 2] + COL + (h & 1 ? 488 : 0) + 92, a = 0;
            for (int c = 0; c < 300; c += SW) { int q = st + c + SW / 2; a += q < N ? s5[q] : 0; }
            vh[h] = (float)a / (300.0f / (float)SW);
        }
        for (int h = 0; h + 6 <= nhl; h++) {
            float a = 0; for (int q = 0; q < 6; q++) a += vh[h + q];
            if (a < bestv) { bestv = a; bestl = (float)rowk[row0 + h / 2] + (h & 1 ? 0.5f : 0.0f); bestok = a / 6.0f < sync_thr; }
        }
        seg++;
    }
    if (bestok) { g_have_v = 1; g_line1 = bestl - 3.0f; g3_last_line1 = g_line1; }
    return nrows;
}

/* Levels for the FM path: clamp every line to its own back porch, as an analog receiver does. The VTX is AC-coupled, so the whole
 * signal sinks by ~20 IRE from the top of the picture to the bottom (measured); one black level per field cannot follow that.
 * The porch is averaged over +-LCL lines (median of each line first), the sync height (scale) is common to the field. */
#define LCL 3
static int to_ire_fm(void)
{
    static float pp[MAXR], tt[MAXR], hh[MAXR]; float t[40];
    for (int r = 0; r < nrows; r++) {
        int m = 0; for (int c = 161; c < 178; c++) t[m++] = rowbuf[r][c];
        pp[r] = nth(t, m, m / 2);
        m = 0; for (int c = 56; c < 96; c++) t[m++] = rowbuf[r][c];
        tt[r] = nth(t, m, m / 2); hh[r] = pp[r] - tt[r];
    }
    for (int r = 0; r < nrows; r++) tmpf[r] = hh[r];
    float h = nth(tmpf, nrows, nrows / 2);
    if (h < 1e4f) return 0;                                 /* under 10 kHz of sync: no video */
    float sc = 40.0f / h;
    for (int r = 0; r < nrows; r++) {
        int m = 0; for (int q = r - 4; q <= r + 4; q++) if (q >= 0 && q < nrows && rowseg[q] == rowseg[r]) t[m++] = pp[q];
        float md = nth(t, m, m / 2), a = 0, w = 0;
        for (int q = r - LCL; q <= r + LCL; q++) if (q >= 0 && q < nrows && rowseg[q] == rowseg[r]) {
            float d = (pp[q] - md) * sc; if (d < 0) d = -d;
            if (d < 12.0f) { a += pp[q]; w += 1; }          /* a streaked porch does not move its neighbours */
        }
        float b = w > 0 ? a / w : md;
        for (int c = 0; c < LW; c++) rowbuf[r][c] = (rowbuf[r][c] - b) * sc;
    }
    return 1;
}

/* Colour reference for the whole field: the burst of each line, turned to one common phase and averaged over +-BAV lines, so the
 * noise of a single burst no longer tints its whole line. Colour fades out when the picture noise would drown it. */
#define BAV 4
static float rowcb[MAXR], rowsb[MAXR], rowam[MAXR]; static float fld_amp, fld_conf = 1.0f;
static void sincos_cyc(double cyc, float *c, float *s)     /* cos/sin of 2*pi*cyc */
{
    cyc -= __builtin_floor(cyc + 0.5);                      /* -0.5..0.5 turns */
    double x = cyc * (TWO_PI / 4), x2 = x * x;              /* quarter angle, then double twice */
    double cc = 1 - x2 / 2 * (1 - x2 / 12 * (1 - x2 / 30 * (1 - x2 / 56))), ss = x * (1 - x2 / 6 * (1 - x2 / 20 * (1 - x2 / 42)));
    for (int i = 0; i < 2; i++) { double t = cc * cc - ss * ss; ss = 2 * cc * ss; cc = t; }
    *c = (float)cc; *s = (float)ss;
}
static void burst_field(void)
{
    static float uR[MAXR], uI[MAXR], rc[MAXR], rs[MAXR], am[MAXR];
    const double CPS = (315.0e6 / 88.0) / FSAMP;            /* subcarrier cycles per sample */
    static float nr[MAXR];
    for (int r = 0; r < nrows; r++) {
        float bR = 0, bI = 0; const float *x = rowbuf[r];
        for (int n = COL + 84; n < COL + 84 + 34; n++) { bR += x[n] * cosT[n]; bI -= x[n] * sinT[n]; }
        bR /= 34; bI /= 34;
        sincos_cyc(CPS * (double)(rowa[r] - rowa[0]), &rc[r], &rs[r]);          /* this row's start, in subcarrier phase */
        uR[r] = bR * rc[r] + bI * rs[r]; uI[r] = bI * rc[r] - bR * rs[r];        /* b * exp(-j phase) */
        float e = 0; for (int n = 62; n < 98; n++) { float d = x[n - 1] - 2 * x[n] + x[n + 1]; e += d * d; }
        nr[r] = e;
    }
    g3_noise_ire = nrows ? __builtin_sqrtf(nth(nr, nrows, nrows / 2) / (6.0f * 36.0f)) : 0.0f;   /* median line: a few streaked lines do not count */
    for (int r = 0; r < nrows; r++) {
        float a = 0, b = 0; int c = 0;
        for (int q = r - BAV; q <= r + BAV; q++) if (q >= 0 && q < nrows && rowseg[q] == rowseg[r] && rowk[q] - rowk[r] <= BAV && rowk[r] - rowk[q] <= BAV) { a += uR[q]; b += uI[q]; c++; }
        a /= (float)c; b /= (float)c;
        float m = __builtin_sqrtf(a * a + b * b); am[r] = 2.0f * m;
        float R = a * rc[r] - b * rs[r], I = b * rc[r] + a * rs[r];
        if (m > 1e-6f) { rowcb[r] = R / m; rowsb[r] = -I / m; } else { rowcb[r] = 1; rowsb[r] = 0; }
    }
    for (int r = 0; r < nrows; r++) rowam[r] = am[r];       /* local: the colour level follows the carrier down the picture */
    fld_amp = nrows ? nth(am, nrows, nrows / 2) : 0;
    float g = (45.0f - g3_noise_ire) / 20.0f; fld_conf = fld_amp < 3.0f ? 0.0f : g < 0 ? 0 : g > 1 ? 1 : g;
}

/* debug (host replay): the IRE-scaled rows of the last field */
int g3_debug_rows(const float **rows, int *lw) { *rows = &rowbuf[0][0]; *lw = LW; return nrows; }

static int to_ire(void)
{
    int n = 0;
    for (int r = 0; r < nrows; r++) for (int c = 50; c < 100; c++) tmpf[n++] = rowbuf[r][c];
    float tipl = nth(tmpf, n, n / 2);
    static float med[LW], col[MAXR];
    for (int c = 158; c < 182; c++) { for (int r = 0; r < nrows; r++) col[r] = rowbuf[r][c]; med[c] = nth(col, nrows, nrows / 2); }
    float v[20];
    /* back porch between the burst and the picture. The old window (170..190) reached into the picture: black came out ~9 IRE too high. */
    for (int c = 162; c < 177; c++) { float a = 0; for (int k = -4; k < 4; k++) a += med[c + k]; v[c - 162] = a / 8.0f; }
    float blk = nth(v, 15, 7);
    if (blk - tipl < 1e-3f) return 0;
    float sc = 40.0f / (blk - tipl);
    for (int r = 0; r < nrows; r++) for (int c = 0; c < LW; c++) rowbuf[r][c] = (rowbuf[r][c] - blk) * sc;
    return 1;
}

uint32_t g3_cnt[16];
int g3_gate = 1;
int g3_mthr = 24;       /* gate 4: a pixel whose brightness (green) moved more than this is new picture content: take it, do not average */
int g3_vonly = 0;       /* 1: merge only captures that contain a vertical sync (rows placed exactly, no registration guess) */
int g3_dead_rms = 60;   /* qgate: captures below this RMS are dead (no signal / receiver off); good ones read 140..300 at gain 2 */
int g3_qgate = 0;          /* capture quality gate: 1 = reject overdriven and dead captures */
int g3_last_rms, g3_last_clip;
int g3_hist_rms[16], g3_hist_clip[16], g3_hist_n;   /* the last 16 captures, for the daemon's stats file */   /* last capture: rms |I+jQ| and clipped samples per 100000 */
static int g3_since_ok;    /* captures rejected since the last accepted one */
static float g_corr;

int g3_mc_shift_y, g3_mc_shift_x;   /* last applied shift (rows, output pixels) for diagnostics */
/* ---- global motion compensation of the stored picture ----
 * A capture refreshes only part of the field (the radio cannot hold more), so the other rows are older. When the camera
 * pans, those old rows sit where the scene used to be and show up as sideways-shifted strips. Measure the global shift of the
 * new rows against the stored ones (vertical +-DYM rows, horizontal +-DXM luma4 steps), and if one is clearly better than
 * none, move the whole stored picture by it before the new rows go in. */
int g3_mc = 0;
static uint32_t mc_px[FLMAX][OUTW]; static float mc_l[FLMAX][LUMA_N]; static float mc_l4[FLMAX][LUMA_M];
static uint8_t mc_have[FLMAX], mc_age[FLMAX]; static float mc_rough[FLMAX];
static void mc_copy(void *d, const void *sr, unsigned long n)   /* freestanding build: no memcpy */
{
    uint32_t *dd = (uint32_t *)d; const uint32_t *ss = (const uint32_t *)sr;
    for (unsigned long i = 0; i < n / 4; i++) dd[i] = ss[i];
}
static void mc_warp(float off)
{
    enum { RS = 3, DYM = 6, DXM = 14 };
    static float nl[MAXR / RS + 2][LUMA_M]; static int nf[MAXR / RS + 2];
    int ns = 0;
    for (int r = 0; r < nrows && ns < MAXR / RS + 1; r += RS) {
        int fl = (int)__builtin_floorf((float)rowk[r] + off + 0.5f); fl = ((fl % FL) + FL) % FL;
        for (int m = 0; m < LUMA_M; m++) nl[ns][m] = lumaf(rowbuf[r], LUMA_A + m * LUMA_S);
        nf[ns++] = fl;
    }
    if (ns < 12) return;
    double best = 1e30, zero = 1e30; int bdy = 0, bdx = 0;
    for (int dy = -DYM; dy <= DYM; dy++) for (int dx = -DXM; dx <= DXM; dx++) {
        double sad = 0; long cnt = 0;
        int m0 = dx > 0 ? dx : 0, m1 = dx < 0 ? LUMA_M + dx : LUMA_M;
        for (int q = 0; q < ns; q++) {
            int sl = nf[q] - dy; if (sl < 0 || sl >= FL || !fld_have[sl]) continue;
            const float *a = nl[q], *b = fld_luma4[sl];
            for (int m = m0; m < m1; m++) sad += (double)__builtin_fabsf(a[m] - b[m - dx]);
            cnt += m1 - m0;
        }
        if (cnt < 2000) continue;
        sad /= (double)cnt;
        if (dy == 0 && dx == 0) zero = sad;
        if (sad < best) { best = sad; bdy = dy; bdx = dx; }
    }
    if ((bdy == 0 && bdx == 0) || zero >= 1e29 || best > 0.85 * zero) return;     /* not clearly better than no motion */
    int dxs = bdx * LUMA_S, dxp = (int)((float)dxs * (float)OUTW / (float)CROPW + (dxs > 0 ? 0.5f : -0.5f));
    mc_copy(mc_px, fld_px, sizeof mc_px); mc_copy(mc_l, fld_luma, sizeof mc_l); mc_copy(mc_l4, fld_luma4, sizeof mc_l4);
    for (int i = 0; i < FL; i++) { mc_have[i] = fld_have[i]; mc_age[i] = fld_age[i]; mc_rough[i] = fld_rough[i]; }
    for (int fl = 0; fl < FL; fl++) {
        int sl = fl - bdy; if (sl < 0 || sl >= FL || !mc_have[sl]) continue;
        for (int x = 0; x < OUTW; x++) { int sx = x - dxp; if (sx >= 0 && sx < OUTW) fld_px[fl][x] = mc_px[sl][sx]; }
        for (int n = 0; n < LUMA_N; n++) { int sn = n - dxs; if (sn >= 0 && sn < LUMA_N) fld_luma[fl][n] = mc_l[sl][sn]; }
        for (int m = 0; m < LUMA_M; m++) { int sm = m - bdx; if (sm >= 0 && sm < LUMA_M) fld_luma4[fl][m] = mc_l4[sl][sm]; }
        fld_have[fl] = 1; fld_age[fl] = mc_age[sl]; fld_rough[fl] = mc_rough[sl];
        double sa = 0, sb = 0, a4 = 0, b4 = 0;
        for (int n = 0; n < LUMA_N; n++) { float l = fld_luma[fl][n]; sa += l; sb += (double)l * l; }
        for (int m = 0; m < LUMA_M; m++) { float l = fld_luma4[fl][m]; a4 += l; b4 += (double)l * l; }
        fld_sum[fl] = (float)sa; fld_sq[fl] = (float)sb; fld_sum4[fl] = (float)a4; fld_sq4[fl] = (float)b4;
    }
    g3_mc_shift_y = bdy; g3_mc_shift_x = dxp;
}

/* raw gate (every line replaces its slot): colour-decode the rows on all workers. Row -> slot is decided first, in row
   order, so when two rows land in one slot the later one wins exactly as in the sequential loop. */
static int m_rfl[MAXR], m_last[FLMAX];
static void merge_raw_job(int w, int lo, int hi, void *arg)
{
    (void)arg;
    for (int r = lo; r < hi; r++) {
        int fl = m_rfl[r];
        if (m_last[fl] != r) continue;
        line_rgb(rowbuf[r], fld_px[fl], &g3_scr[w]);
        double a4 = 0, b4 = 0;
        for (int n = 0; n < LUMA_M; n++) { float l = lumaf(rowbuf[r], LUMA_A + n * LUMA_S); fld_luma4[fl][n] = l; a4 += l; b4 += (double)l * l; }
        fld_sum4[fl] = (float)a4; fld_sq4[fl] = (float)b4;
        fld_rough[fl] = 0; fld_have[fl] = 1; fld_age[fl] = 0;
    }
}

static void line_ref(const float *r, float *cb, float *sb, float *amp, float *conf, float *fr)
{
    int i = (int)((r - &rowbuf[0][0]) / LW);
    *cb = rowcb[i]; *sb = rowsb[i]; float a = rowam[i], lo = 0.5f * fld_amp > 4.0f ? 0.5f * fld_amp : 4.0f; *amp = fld_amp < 3.0f ? 0.0f : a < lo ? lo : a; *conf = fld_conf; *fr = rowfr[i];
}

static int merge_field(void)
{
    float off = 0;
    hue_update();
    if (g_have_v) off = -g_line1;
    else if (g3_vonly) { g3_cnt[5]++; return 0; }
    else {
        static float Lr[MAXR / 3 + 2][LUMA_M]; static double lsum[MAXR / 3 + 2], lsq[MAXR / 3 + 2];
        int ns = 0, sk[MAXR / 3 + 2];
        for (int r = 0; r < nrows; r += 3) {
            double a = 0, b = 0;
            for (int n = 0; n < LUMA_M; n++) { float l = lumaf(rowbuf[r], LUMA_A + n * LUMA_S); Lr[ns][n] = l; a += l; b += (double)l * l; }
            lsum[ns] = a; lsq[ns] = b; sk[ns++] = rowk[r];
        }
        double best = -2; int bo = -1;
        for (int o = 0; o < FL; o++) {
            double sx = 0, sxx = 0, sy = 0, syy = 0, sxy = 0; int cnt = 0;
            for (int s = 0; s < ns; s++) {
                int fl = (sk[s] + o) % FL;
                if (!fld_have[fl]) continue;
                float c = 0; const float *a = Lr[s], *b = fld_luma4[fl];
                for (int n = 0; n < LUMA_M; n++) c += a[n] * b[n];
                sx += lsum[s]; sxx += lsq[s]; sy += fld_sum4[fl]; syy += fld_sq4[fl]; sxy += c; cnt++;
            }
            if (cnt < 12) continue;
            double N = (double)cnt * LUMA_M, den = (N * sxx - sx * sx) * (N * syy - sy * sy);
            if (den <= 0) continue;
            double corr = (N * sxy - sx * sy) / __builtin_sqrt(den);
            if (corr > best) { best = corr; bo = o; }
        }
        g_corr = (float)best;
        if (bo < 0 || best < 0.5) return 0;
        off = (float)bo;
    }
    g3_mc_shift_y = g3_mc_shift_x = 0;
    if (g3_mc) mc_warp(off);
    for (int i = 0; i < FL; i++) if (fld_age[i] < 255) fld_age[i]++;
    if (g3_gate == 2 && !g3_mc) {
        static uint8_t seen[FLMAX];
        for (int i = 0; i < FL; i++) { m_last[i] = -1; seen[i] = 0; }
        for (int r = 0; r < nrows; r++) {
            float pos = (float)rowk[r] + off;                   /* same placement as below (x.5 goes to x+1) */
            int fl = (int)__builtin_floorf(pos + 0.75f);
            fl = ((fl % FL) + FL) % FL;
            fld_half[fl] = 0;
            g3_cnt[8]++; if (fld_have[fl] || seen[fl]) g3_cnt[10]++; else g3_cnt[12]++;
            seen[fl] = 1; m_rfl[r] = fl; m_last[fl] = r;
        }
        g3_par(merge_raw_job, nrows, 0);
        return 1;
    }
    for (int r = 0; r < nrows; r++) {
        /* V-sync places a field at a whole or a half line (x.5 for the other NTSC field). The picture lines up when x.5 is
           taken as x+1 (measured: no vertical movement between fields), but plain rounding sent x.499 and x.501 to
           different slots, so the picture jumped a line now and then. Rounding at .25 keeps every x.5 on x+1. */
        float pos = (float)rowk[r] + off;
        int fl = (int)__builtin_floorf(pos + 0.75f);
        fl = ((fl % FL) + FL) % FL;
        fld_half[fl] = 0;
        if (g3_gate == 2 && !g3_mc) {
            /* raw gate: every line replaces its slot, so only the registration luma (every 4th sample) is kept up to date */
            g3_cnt[8]++; if (fld_have[fl]) g3_cnt[10]++; else g3_cnt[12]++;
            line_rgb(rowbuf[r], fld_px[fl], &g3_scr[0]);
            double a4 = 0, b4 = 0;
            for (int n = 0; n < LUMA_M; n++) { float l = lumaf(rowbuf[r], LUMA_A + n * LUMA_S); fld_luma4[fl][n] = l; a4 += l; b4 += (double)l * l; }
            fld_sum4[fl] = (float)a4; fld_sq4[fl] = (float)b4;
            fld_rough[fl] = 0; fld_have[fl] = 1; fld_age[fl] = 0;
            continue;
        }
        float ln[LUMA_N], rough = 0, dif = 0;
        for (int n = 0; n < LUMA_N; n++) ln[n] = lumaf(rowbuf[r], LUMA_A + n);
        for (int n = 1; n < LUMA_N - 1; n++) rough += __builtin_fabsf(ln[n - 1] - 2.0f * ln[n] + ln[n + 1]);
        rough /= LUMA_N;
        if (fld_have[fl]) { for (int n = 1; n < LUMA_N - 1; n++) dif += __builtin_fabsf(ln[n] - fld_luma[fl][n]); dif /= LUMA_N; }
        /* weight of the new line, 0..256: noisy line next to a cleaner stored one is ignored, a line that
           differs strongly is new picture content (take it at once = low latency), else blend for noise */
        int w = 256;
        g3_cnt[8]++;
        if (g3_gate == 2) w = 256;   /* raw, as OpenDJI: every merged line replaces its slot */
        else if (g3_gate == 4 || g3_gate == 5) {     /* motion-adaptive: noisy-line hold as gate 3, otherwise per-pixel blend below */
            if (fld_have[fl] && rough > 6.0f && fld_rough[fl] < rough && fld_age[fl] < 3) w = 0; else w = fld_have[fl] ? (rough > 3.0f ? 96 : 168) : 256;
            if (fld_have[fl]) { if (w == 0) g3_cnt[9]++; else if (w == 256) g3_cnt[10]++; else g3_cnt[11]++; } else g3_cnt[12]++;
        }
        else if (g3_gate == 3) {     /* no blending (a moving object must not be averaged into a see-through copy), but a noise-burst line
                                        next to a cleaner, fresh stored one is still held off */
            if (fld_have[fl] && rough > 6.0f && fld_rough[fl] < rough && fld_age[fl] < 3) w = 0; else w = 256;
            if (fld_have[fl]) { if (w == 0) g3_cnt[9]++; else g3_cnt[10]++; } else g3_cnt[12]++;
        }
        else if (fld_have[fl]) {
            /* new content wins at once unless the line is a noise burst; a rougher line is only held off while the
               stored one is fresh (2 captures), so detail and text can never freeze the picture */
            if (!g3_gate) {   /* original gate, kept for A/B comparison */
                if (rough > 6.0f && fld_rough[fl] < rough) w = 0;
                else if (dif > 22.0f) w = 256;
                else w = rough > 3.0f ? 96 : 168;
            } else if (dif > 22.0f && rough <= 14.0f) w = 256;
            else if (rough > 6.0f && fld_rough[fl] < rough && fld_age[fl] < 3) w = 0;
            else w = rough > 3.0f ? 96 : 168;
            if (w == 0) g3_cnt[9]++; else if (w == 256) g3_cnt[10]++; else g3_cnt[11]++;
        } else g3_cnt[12]++;
        if (w == 0) continue;
        static uint32_t nw[OUTW];
        line_rgb(rowbuf[r], nw, &g3_scr[0]);
        if (w < 256) {
            for (int x = 0; x < OUTW; x++) {
                uint32_t p = fld_px[fl][x], q = nw[x]; int v = 256 - w;
                if (g3_gate == 5) {   /* luma always from the new capture (sharp), colour averaged over time (low-res, hides colour noise) */
                    int pr = (int)(p >> 16 & 255), pg = (int)(p >> 8 & 255), pb = (int)(p & 255), qr = (int)(q >> 16 & 255), qg = (int)(q >> 8 & 255), qb = (int)(q & 255);
                    int yp = (77 * pr + 150 * pg + 29 * pb) >> 8, yq = (77 * qr + 150 * qg + 29 * qb) >> 8, dy = yp - yq;
                    if (dy < 0) dy = -dy;
                    if (dy > g3_mthr) { fld_px[fl][x] = q; continue; }   /* real change: all new */
                    int cr = (((pr - yp) * v + (qr - yq) * w) >> 8) + yq, cg = (((pg - yp) * v + (qg - yq) * w) >> 8) + yq, cb = (((pb - yp) * v + (qb - yq) * w) >> 8) + yq;
                    cr = cr < 0 ? 0 : cr > 255 ? 255 : cr; cg = cg < 0 ? 0 : cg > 255 ? 255 : cg; cb = cb < 0 ? 0 : cb > 255 ? 255 : cb;
                    fld_px[fl][x] = 0xff000000u | ((uint32_t)cr << 16) | ((uint32_t)cg << 8) | (uint32_t)cb;
                    continue;
                }
                if (g3_gate == 4) {
                    int dr = (int)(p >> 16 & 255) - (int)(q >> 16 & 255), dg = (int)(p >> 8 & 255) - (int)(q >> 8 & 255), db_ = (int)(p & 255) - (int)(q & 255);
                    if (dr < 0) dr = -dr; if (dg < 0) dg = -dg; if (db_ < 0) db_ = -db_;
                    (void)dr; (void)db_;   /* brightness only: colour noise between captures is far larger than luma noise */
                    if (dg > g3_mthr) { fld_px[fl][x] = q; continue; }
                }
                uint32_t R = ((p >> 16 & 255) * v + (q >> 16 & 255) * w) >> 8, G = ((p >> 8 & 255) * v + (q >> 8 & 255) * w) >> 8, B = ((p & 255) * v + (q & 255) * w) >> 8;
                fld_px[fl][x] = 0xff000000u | (R << 16) | (G << 8) | B;
            }
            fld_rough[fl] = fld_rough[fl] * (float)(256 - w) / 256.0f + rough * (float)w / 256.0f;
        } else { for (int x = 0; x < OUTW; x++) fld_px[fl][x] = nw[x]; fld_rough[fl] = rough; }
        double sa = 0, sb = 0;
        for (int n = 0; n < LUMA_N; n++) { fld_luma[fl][n] = ln[n]; sa += ln[n]; sb += (double)ln[n] * ln[n]; }
        fld_sum[fl] = (float)sa; fld_sq[fl] = (float)sb;
        { double a4 = 0, b4 = 0; for (int n = 0; n < LUMA_M; n++) { float l = ln[n * LUMA_S]; fld_luma4[fl][n] = l; a4 += l; b4 += (double)l * l; } fld_sum4[fl] = (float)a4; fld_sq4[fl] = (float)b4; }
        fld_have[fl] = 1; fld_age[fl] = 0;
    }
    return 1;
}

static int process_common(const uint8_t *raw, uint32_t nbytes, g3_stat_t *st)
{
    g3_stat_t z = {0, 0, 0, 0, 0, 0};
    if (!st) st = &z;
    *st = z; g_corr = 0; g3_cnt[0]++;
    init_tables();
    int N = unpack(raw, nbytes);
    if (N < 100000) { g3_cnt[1]++; return 0; }
    {   /* Capture quality. A radio whose ADC sits on the rails (12-bit, +-2047) gives an FM output about 20 dB noisier
           than the same signal at a lower level, and its gain changes from capture to capture. */
        /* full captures: skip the block the radio overwrites (pairs 19239..80679, fixed); tail captures: all valid */
        int from = (!g_nohole && N > 81000) ? 81000 : 0, cq = N - from; long cl = 0; double ss = 0;
        for (int n = from; n < N; n++) {
            int a = sI[n], b = sQ[n];
            if (a >= 2046 || a <= -2046 || b >= 2046 || b <= -2046) cl++;
            ss += (double)a * a + (double)b * b;
        }
        g3_last_rms = (int)__builtin_sqrt(ss / (cq > 0 ? cq : 1)); g3_last_clip = (int)(cl * 100000L / (cq > 0 ? cq : 1));
        g3_hist_rms[g3_hist_n & 15] = g3_last_rms; g3_hist_clip[g3_hist_n & 15] = g3_last_clip; g3_hist_n++;
        if (g3_qgate) {
            if (g3_last_rms < g3_dead_rms) { g3_since_ok++; g3_cnt[13]++; return 0; }                     /* dead capture */
            if (g3_last_clip > 40) {                                                              /* overdriven */
                if (++g3_since_ok < 8) { g3_cnt[14]++; return 0; }
                g3_cnt[15]++;                                                                     /* keep the picture alive */
            }
        }
        g3_since_ok = 0;
    }
    discriminate(N);
    sync_stage(N);
    st->line_hz = nh;
    if (!build_rows(N)) { g3_cnt[2]++; return 0; }
    st->rows = nrows;
    int have = 0; for (int i = 0; i < FL; i++) have += fld_have[i];
    st->lines_have = have;
    if (nrows < (g_nohole ? 110 : 140)) { g3_cnt[3]++; return 0; }
    if (!to_ire()) { g3_cnt[4]++; return 0; }
    st->vsync = g_have_v;
    int ok = merge_field();
    if (!ok) g3_cnt[5]++; else { g3_cnt[6]++; if (g_have_v) g3_cnt[7]++; }
    st->corr = g_corr; st->merged = ok;
    have = 0; for (int i = 0; i < FL; i++) have += fld_have[i];
    st->lines_have = have;
    return ok;
}

int g3_analog_process(const uint8_t *raw, uint32_t nbytes, g3_stat_t *st)
{
    g_nohole = 0;
    return process_common(raw, nbytes, st);
}

/* raw = the capture after the radio's dead block (about 10.7 ms), nbytes a multiple of 8 */
int g3_analog_process_tail(const uint8_t *raw, uint32_t nbytes, g3_stat_t *st)
{
    g_nohole = 1;
    int r = process_common(raw, nbytes, st);
    g_nohole = 0;
    return r;
}

/* Field-FM input: the radio has already run the FM discriminator (CMD_IQ_FIELD_FM in the OpenDJI-Analog hook) and
 * sends one signed byte per sample at 15.36 MS/s, 127 codes = pi radians of phase step. A 262144-sample buffer is
 * 17.07 ms = 268.5 NTSC lines, so every buffer holds a V-sync and a whole field. */
/* field-FM front end, run on all workers: byte histogram (for the median), then bytes -> Hz plus the 5-sums of the
   centred bytes and their histogram. The 5-sum is v5 of the I/Q path in byte units (v5 = s5 * k / 5), so the sync levels
   and pulse runs are the same, read exactly from integers instead of a 4096-bin float histogram. */
static struct { const int8_t *fm; int N, mc; float lut[256]; uint32_t h[G3_MAXW][256]; uint32_t h5[G3_MAXW][S5H]; } fmj;
static void fm_hist_job(int w, int lo, int hi, void *arg)
{
    (void)arg; uint32_t *h = fmj.h[w];
    for (int i = 0; i < 256; i++) h[i] = 0;
    for (int i = lo; i < hi; i++) h[(uint8_t)fmj.fm[i]]++;
}
static void fm_conv_job(int w, int lo, int hi, void *arg)
{
    (void)arg; const int8_t *fm = fmj.fm; const int N = fmj.N, mc = fmj.mc; uint32_t *h5 = fmj.h5[w];
    for (int i = 0; i < S5H; i++) h5[i] = 0;
    for (int i = lo; i < hi; i++) hz[i] = fmj.lut[(uint8_t)fm[i]];
    /* edges of the buffer: missing taps count as 0 Hz; inside: a running sum, no branches */
    int a = lo < SHW ? SHW : lo, b = hi > N - SHW ? N - SHW : hi;
    for (int i = lo; i < hi && i < a; i++) { int t = 0; for (int k = -SHW; k <= SHW; k++) if (i + k >= 0 && i + k < N) t += fm[i + k] - mc; s5[i] = (int16_t)t; }
    for (int i = (b > a ? b : a); i < hi; i++) { int t = 0; for (int k = -SHW; k <= SHW; k++) if (i + k >= 0 && i + k < N) t += fm[i + k] - mc; s5[i] = (int16_t)t; }
    if (b > a) {
        int t = -SW * mc + mc; for (int k = -SHW; k < SHW; k++) t += fm[a + k];      /* window of a, minus its last tap */
        for (int i = a; i < b; i++) { t += fm[i + SHW] - mc; s5[i] = (int16_t)t; t -= fm[i - SHW] - mc; }
    }
    /* the levels only need two quantiles: every second sample is plenty */
    for (int i = lo + (lo & 1); i < hi; i += 2) h5[s5[i] + S5M]++;
}

/* One scan, two thresholds (s5 < c50 inside s5 < c75 since c50 <= c75): runs below c50 of 55..110 samples are line syncs
   (hsE), of 350+ are V-sync broad pulses (bpE); runs below c75 of 50..120 are candidates for weak syncs. An integer
   s5 is below a float threshold t exactly when it is below ceil(t). */
static float candF[MAXE], candW[MAXE];
static int collect5x2(int N, float thr50, float thr75, int *ncand, int *cand)
{
    int c50 = (int)__builtin_ceilf(thr50), c75 = (int)__builtin_ceilf(thr75);
    if (c75 < c50) c75 = c50;   /* no signal (blank below tip): keep the nesting the scan relies on */
    int n = 0, m = 0, nc = 0, i = 0;
    nbp = 0;
    while (i < N) {
        if (s5[i] >= c75) {                             /* runs under 50 samples do not count, so look at every 16th sample only */
            while (i + 16 < N && s5[i + 16] >= c75) i += 16;
            i++; continue;
        }
        int st75 = i;                                   /* a run below c75; runs below c50 can only lie inside it */
        while (i < N && s5[i] < c75) {
            if (s5[i] < c50) {
                int st = i; while (i < N && s5[i] < c50) i++;
                int l = i - st;
                if (l >= 55 && l <= 110 && n < MAXE) {
                    float a = st > 0 ? (float)st - 1.0f + ((float)s5[st - 1] - thr50) / (float)(s5[st - 1] - s5[st]) : (float)st;
                    float b = i < N ? (float)i - 1.0f + (thr50 - (float)s5[i - 1]) / (float)(s5[i] - s5[i - 1]) : (float)i;
                    hsF[n] = 0.5f * (a + b); hsW[n] = b - a; hsE[n++] = st;
                }
                if (l >= 350 && m < 64) bpE[m++] = st;
            } else i++;
        }
        int l = i - st75;
        if (l >= 50 && l <= 120 && nc < MAXE) {
            float a = st75 > 0 ? (float)st75 - 1.0f + ((float)s5[st75 - 1] - thr75) / (float)(s5[st75 - 1] - s5[st75]) : (float)st75;
            float b = i < N ? (float)i - 1.0f + (thr75 - (float)s5[i - 1]) / (float)(s5[i] - s5[i - 1]) : (float)i;
            candF[nc] = 0.5f * (a + b); candW[nc] = b - a; cand[nc++] = st75;
        }
    }
    nbp = m; *ncand = nc;
    return n;
}

static void sync_pulses(float tip, float blank, int N);
static void sync_stage_fm(int N)
{
    /* tip and blank level: 2% and 35% quantiles of s5, exact from the workers' histograms */
    uint32_t t0 = (uint32_t)(0.01f * (float)N), t1 = (uint32_t)(0.175f * (float)N), acc = 0;   /* histogram holds N/2 samples */ int q0 = S5M, q1 = S5M, d0 = 0, d1 = 0;
    for (int b = 0; b < S5H && !(d0 && d1); b++) {
        uint32_t hb = 0; for (int w = 0; w < G3_MAXW; w++) hb += fmj.h5[w][b];
        acc += hb;
        if (!d0 && acc > t0) { q0 = b - S5M; d0 = 1; }
        if (!d1 && acc > t1) { q1 = b - S5M; d1 = 1; }
    }
    sync_pulses((float)q0, (float)q1, N);
}
static void sync_pulses(float tip, float blank, int N)
{
    float thr50 = tip + 0.5f * (blank - tip), thr75 = tip + 0.75f * (blank - tip);
    sync_thr = thr50;
    static int first[MAXE], cand[MAXE];
    int nc;
    nh = collect5x2(N, thr50, thr75, &nc, cand);
    /* sub-sample positions: the middle of the pulse, which does not move when the threshold does (each strip sets its own, and the
       leading edge moved with it by up to 4 samples: the whole strip jumped sideways), less a fixed half sync width (4.7 us) so
       the picture stays where it was */
    for (int i = 0; i < nh; i++) hsF[i] = g3_subsync ? hsF[i] - SYNC_HALF : (float)hsE[i];
    for (int i = 0; i < nc; i++) candF[i] = g3_subsync ? candF[i] - SYNC_HALF : (float)cand[i];
    int nf = nh; for (int i = 0; i < nf; i++) first[i] = hsE[i];
    for (int i = 0; i < nc && nh < MAXE; i++) {
        int far = 1;
        for (int j = 0; j < nf; j++) { int d = first[j] - cand[i]; if (d < 0) d = -d; if (d <= 300) { far = 0; break; } }
        if (far) { hsF[nh] = candF[i]; hsE[nh++] = cand[i]; }
    }
    for (int i = 1; i < nh; i++) { int v = hsE[i]; float f = hsF[i]; int j = i - 1; while (j >= 0 && hsE[j] > v) { hsE[j + 1] = hsE[j]; hsF[j + 1] = hsF[j]; j--; } hsE[j + 1] = v; hsF[j + 1] = f; }
    {   /* video standard from the line length, as in sync_stage */
        static int dl[MAXE]; int nd = 0;
        for (int i = 1; i < nh; i++) { int d = hsE[i] - hsE[i - 1]; if (d > 960 && d < 1000) dl[nd++] = d; }
        if (nd >= 40) {
            for (int i = 1; i < nd; i++) { int v = dl[i], j = i - 1; while (j >= 0 && dl[j] > v) { dl[j + 1] = dl[j]; j--; } dl[j + 1] = v; }
            g3_std = dl[nd / 2] <= 979 ? 1 : 2;
        }
    }
}

int g3_analog_process_fm(const int8_t *fm, uint32_t n, g3_stat_t *st)
{
    g3_stat_t z = {0, 0, 0, 0, 0, 0};
    if (!st) st = &z;
    *st = z; g_corr = 0; g3_cnt[0]++;
    init_tables();
    int N = (int)n; if (N > NS) N = NS;
    if (N < 100000) { g3_cnt[1]++; return 0; }
    const float k = (float)(FSAMP / 254.0);
    {   /* median straight from the 256 byte values, then one pass to Hz (and the sync detector's 5-sums) */
        fmj.fm = fm; fmj.N = N;
        g3_par(fm_hist_job, N, 0);
        uint32_t acc = 0; int mc = 0;
        for (int c = -128; c < 128; c++) {
            uint32_t hc = 0; for (int w = 0; w < G3_MAXW; w++) hc += fmj.h[w][(uint8_t)(int8_t)c];
            acc += hc; if (acc > (uint32_t)N / 2u) { mc = c; break; }
        }
        fmj.mc = mc;
        for (int c = -128; c < 128; c++) fmj.lut[(uint8_t)(int8_t)c] = (float)(c - mc) * k;
        g3_par(fm_conv_job, N, 0);
    }
    g_hole0 = g_hole1 = -1;
    g_nohole = 1;
    int ok = 0;
    sync_stage_fm(N);
    st->line_hz = nh;
    if (!build_rows_fm(N)) { g3_cnt[2]++; goto out; }
    st->rows = nrows;
    if (nrows < 110) { g3_cnt[3]++; goto out; }
    if (!to_ire_fm()) { g3_cnt[4]++; goto out; }
    burst_field();
    st->vsync = g_have_v;
    g_fmrow = 1; ok = merge_field(); g_fmrow = 0;
    if (!ok) g3_cnt[5]++; else { g3_cnt[6]++; if (g_have_v) g3_cnt[7]++; }
    st->corr = g_corr; st->merged = ok;
out:
    g_nohole = 0;
    { int have = 0; for (int i = 0; i < FL; i++) have += fld_have[i]; st->lines_have = have; }
    return ok;
}

static inline uint32_t lerp_px(uint32_t a, uint32_t b, uint32_t w)   /* w 0..256 toward b */
{
    uint32_t iw = 256u - w;
    uint32_t rb = (((a & 0x00ff00ffu) * iw + (b & 0x00ff00ffu) * w) >> 8) & 0x00ff00ffu;
    uint32_t g  = (((a & 0x0000ff00u) * iw + (b & 0x0000ff00u) * w) >> 8) & 0x0000ff00u;
    return 0xff000000u | rb | g;
}

int g3_vinterp = 1;   /* 1: draw each line at its true height with vertical interpolation; 0: nearest line (old) */

static struct { uint32_t *dst; int stride, y0; } bj;
static void blit_job(int wk, int lo, int hi, void *arg)
{
    (void)wk; (void)arg;
    for (int y = bj.y0 + lo; y < bj.y0 + hi; y++) {
        uint32_t *o = bj.dst + (long)y * bj.stride;
        if (!g3_vinterp) {
            int fl = VIS0 + (y * (FL - VIS0)) / 360;
            if (fld_have[fl]) for (int x = 0; x < OUTW; x++) o[x] = fld_px[fl][x];
            else for (int x = 0; x < OUTW; x++) o[x] = 0xff000000u;
            continue;
        }
        float t = (float)VIS0 + (float)y * (float)(FL - VIS0) / 360.0f;   /* height in field lines */
        int a = -1, b = -1; float pa = -1e9f, pb = 1e9f;
        const uint32_t *sa = 0, *sb = 0;
        for (int k = (int)t - 2; k <= (int)t + 2; k++) {
            if (k < 0 || k >= FL || !fld_have[k]) continue;
            float pk = (float)k + 0.5f * (float)fld_half[k];
            if (pk <= t && pk > pa) { pa = pk; a = k; sa = fld_px[k]; }
            if (pk > t && pk < pb) { pb = pk; b = k; sb = fld_px[k]; }
            if (g3_weave && fld_ot[k] && g3_fcount - fld_ot[k] <= WEAVE_MAXAGE && fld_oh[k] != fld_half[k]) {   /* the other field's line */
                pk = (float)k + 0.5f * (float)fld_oh[k];
                if (pk <= t && pk > pa) { pa = pk; a = k; sa = fld_po[k]; }
                if (pk > t && pk < pb) { pb = pk; b = k; sb = fld_po[k]; }
            }
        }
        if (a < 0 && b < 0) { for (int x = 0; x < OUTW; x++) o[x] = 0xff000000u; continue; }
        if (a < 0 || b < 0 || pb - pa > 2.0f) { const uint32_t *s = a >= 0 ? sa : sb; for (int x = 0; x < OUTW; x++) o[x] = s[x]; continue; }
        uint32_t w = (uint32_t)((t - pa) / (pb - pa) * 256.0f + 0.5f);
        if (w == 0) for (int x = 0; x < OUTW; x++) o[x] = sa[x];
        else for (int x = 0; x < OUTW; x++) o[x] = lerp_px(sa[x], sb[x], w);
        if (g3_osd_fix && g3_live_half) {   /* OSD text: both fields at the same height, k + 1/4 */
            int ta = -1, tb = -1; float qa = -1e9f, qb = 1e9f;
            for (int k = (int)t - 2; k <= (int)t + 2; k++) {
                if (k < 0 || k >= FL || !fld_have[k]) continue;
                float pk = (float)k + 0.25f;
                if (pk <= t && pk > qa) { qa = pk; ta = k; }
                if (pk > t && pk < qb) { qb = pk; tb = k; }
            }
            if (ta < 0 || tb < 0 || qb - qa > 2.0f) continue;
            uint8_t near[TXT_N + 2] = { 0 };
            for (int l = ta - 1; l <= tb + 1; l++) if (l >= 0 && l < FL && fld_have[l]) for (int j = 0; j < TXT_N; j++) near[j + 1] |= fld_txt[l][j];
            const uint32_t tw = (uint32_t)((t - qa) / (qb - qa) * 256.0f + 0.5f), *ua = fld_px[ta], *ub = fld_px[tb];
            for (int j = 0; j < TXT_N; j++) if (near[j] | near[j + 1] | near[j + 2])
                for (int x = j * TXT_B; x < (j + 1) * TXT_B; x++) o[x] = lerp_px(ua[x], ub[x], tw);
        }
    }
}
void g3_analog_blit(uint32_t *dst, int stride) { bj.dst = dst; bj.stride = stride; bj.y0 = 0; blit_job(0, 0, 360, 0); }
void g3_analog_blit_rows(uint32_t *dst, int stride, int y0, int y1)
{
    if (y1 <= y0) return;
    bj.dst = dst; bj.stride = stride; bj.y0 = y0; g3_par(blit_job, y1 - y0, 0);
}

#include "g3_live.h"
