/* naco_ui_g2.h: NACO's own screens on the Goggles 2, included by naco_view_g2.c.
 *
 * Look, drawing code and the way the UI is blended into the NV12 picture are the N3's (n3/view/naco_ui_n3.h, itself after the
 * Goggles 3 mod, goggles/naco/naco.c); copied, so neither build depends on the other. DJI's UI is stopped meanwhile.
 *
 * Touchpad (touch_g2.h), as the G3's keys:
 *   menu closed:  tap opens it.   One finger held still 3 s leaves NACO.
 *   menu open:    swipe up/down = row, swipe left/right = value, tap = next value (or do it), two-finger tap = close.
 *
 * Font: 5x7 bitmap from MIT-licensed source (as in the G3 mod). License of this file: MIT. */
#include "bc_logo.h"          /* n3/view/assets */
#include "touch_g2.h"
#include "../daemon/naco_channels.h"
#ifndef NACO_VERSION
#define NACO_VERSION "G2-DEV"
#endif
#define FW PANEL_W
#define FH PANEL_H
#define P_CMD DIR "/analog.cmd"
#define P_EXIT DIR "/naco-exit"              /* the viewer asks the session to end (naco_g2.sh watch) */
#define P_CONF DIR "/naco.conf"              /* "R 8 5917": the channel for the next start */
#define P_DVR DIR "/naco-dvr"                /* exists: the recorder records whenever there is a picture (menu row GVR) */
#define P_DVR_ST DIR "/dvr.status"           /* the recorder writes it at least once a second: "rec SECONDS FILE", "wait", "off", "no card", "full" or "error" */
#define P_LOGO DIR "/naco_logo_540.rgb"
#define P_TOUCH "/dev/input/event7"
#define LOGO_S 540

/* ---------- touch ---------- */
/* What a swipe means: from the pad's axes to the wearer's directions (TOUCH_MAP, 4 letters for x-, x+, y-, y+; file naco-touch-map
   overrides it while this is being settled). */
#ifndef TOUCH_MAP
#define TOUCH_MAP "LRUD"
#endif
enum { EV_NONE, EV_TAP, EV_TAP2, EV_LEFT, EV_RIGHT, EV_UP, EV_DOWN, EV_HOLD };
#define KQ 16
static volatile int g_kq[KQ]; static volatile unsigned g_kw, g_kr;
static char g_tmap[8] = TOUCH_MAP;
static void *touch_thread(void *x)
{
    (void)x;
    int fd = -1; for (int i = 0; i < 20 && fd < 0 && !g_stop; i++) { fd = open(P_TOUCH, O_RDONLY | O_CLOEXEC); if (fd < 0) usleep(250000); }
    if (fd < 0) { LOG("touch: %s", strerror(errno)); return 0; }
    { FILE *f = fopen(DIR "/naco-touch-map", "r"); char b[8] = ""; if (f) { if (fgets(b, sizeof b, f) && strspn(b, "LRUD") == 4) memcpy(g_tmap, b, 4); fclose(f); } }
    { int m = CLOCK_MONOTONIC; ioctl(fd, EVIOCSCLOCKID, &m); }
    tg_t g; tg_init(&g); g.used = 1;                       /* the finger that started NACO may still be down */
    struct pollfd pf = { fd, POLLIN, 0 };
    while (!g_stop) {
        int r = poll(&pf, 1, 50), ev; struct input_event e[32]; ssize_t n = r > 0 ? read(fd, e, sizeof e) : 0;
        if (n < 0 && errno != EINTR) { LOG("touch: %s", strerror(errno)); return 0; }
        for (ssize_t i = 0; i <= n / (ssize_t)sizeof *e; i++) {
            ev = i < n / (ssize_t)sizeof *e ? tg_feed(&g, e[i].type, e[i].code, e[i].value, (long)e[i].time.tv_sec * 1000000L + e[i].time.tv_usec) : tg_tick(&g, us_now());
            if (!ev) continue;
            int k = ev == TG_TAP ? EV_TAP : ev == TG_TAP2 ? EV_TAP2 : ev == TG_HOLD ? EV_HOLD : 0;
            if (!k) { char c = g_tmap[ev - TG_XM]; k = c == 'L' ? EV_LEFT : c == 'R' ? EV_RIGHT : c == 'U' ? EV_UP : EV_DOWN; }
            LOG("touch: gesture %d -> %d", ev, k);
            if (g_kw - g_kr < KQ) { g_kq[g_kw % KQ] = k; __sync_synchronize(); g_kw++; }
        }
    }
    close(fd); return 0;
}

static uint8_t glyph(char c, int r)
{
    if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
    static const uint8_t DIG[10][7] = {
        {0x0e,0x11,0x13,0x15,0x19,0x11,0x0e}, {0x04,0x0c,0x04,0x04,0x04,0x04,0x0e},
        {0x0e,0x11,0x01,0x06,0x08,0x10,0x1f}, {0x1e,0x01,0x01,0x0e,0x01,0x01,0x1e},
        {0x02,0x06,0x0a,0x12,0x1f,0x02,0x02}, {0x1f,0x10,0x1e,0x01,0x01,0x11,0x0e},
        {0x06,0x08,0x10,0x1e,0x11,0x11,0x0e}, {0x1f,0x01,0x02,0x04,0x08,0x08,0x08},
        {0x0e,0x11,0x11,0x0e,0x11,0x11,0x0e}, {0x0e,0x11,0x11,0x0f,0x01,0x02,0x0c} };
    static const uint8_t LET[26][7] = {
        {0x0e,0x11,0x11,0x1f,0x11,0x11,0x11}, {0x1e,0x11,0x11,0x1e,0x11,0x11,0x1e},
        {0x0e,0x11,0x10,0x10,0x10,0x11,0x0e}, {0x1c,0x12,0x11,0x11,0x11,0x12,0x1c},
        {0x1f,0x10,0x10,0x1e,0x10,0x10,0x1f}, {0x1f,0x10,0x10,0x1e,0x10,0x10,0x10},
        {0x0e,0x11,0x10,0x17,0x11,0x11,0x0f}, {0x11,0x11,0x11,0x1f,0x11,0x11,0x11},
        {0x0e,0x04,0x04,0x04,0x04,0x04,0x0e}, {0x07,0x02,0x02,0x02,0x02,0x12,0x0c},
        {0x11,0x12,0x14,0x18,0x14,0x12,0x11}, {0x10,0x10,0x10,0x10,0x10,0x10,0x1f},
        {0x11,0x1b,0x15,0x15,0x11,0x11,0x11}, {0x11,0x19,0x15,0x13,0x11,0x11,0x11},
        {0x0e,0x11,0x11,0x11,0x11,0x11,0x0e}, {0x1e,0x11,0x11,0x1e,0x10,0x10,0x10},
        {0x0e,0x11,0x11,0x11,0x15,0x12,0x0d}, {0x1e,0x11,0x11,0x1e,0x14,0x12,0x11},
        {0x0f,0x10,0x10,0x0e,0x01,0x01,0x1e}, {0x1f,0x04,0x04,0x04,0x04,0x04,0x04},
        {0x11,0x11,0x11,0x11,0x11,0x11,0x0e}, {0x11,0x11,0x11,0x11,0x11,0x0a,0x04},
        {0x11,0x11,0x11,0x15,0x15,0x1b,0x11}, {0x11,0x11,0x0a,0x04,0x0a,0x11,0x11},
        {0x11,0x11,0x0a,0x04,0x04,0x04,0x04}, {0x1f,0x01,0x02,0x04,0x08,0x10,0x1f} };
    if (r < 0 || r >= 7) return 0;
    if (c >= '0' && c <= '9') return DIG[c - '0'][r];
    if (c >= 'A' && c <= 'Z') return LET[c - 'A'][r];
    if (c == '-') return r == 3 ? 0x1f : 0;
    if (c == '+') return r == 3 ? 0x1f : (r >= 1 && r <= 5) ? 0x04 : 0;
    if (c == '.') return r == 6 ? 0x04 : 0;
    if (c == ':') return (r == 2 || r == 5) ? 0x04 : 0;
    if (c == '|') return 0x04;
    if (c == '/') return (r >= 1 && r <= 5) ? (uint8_t)(1u << (r - 1)) : 0;
    if (c == '<') return (r == 3) ? 0x08 : (r == 2 || r == 4) ? 0x04 : (r == 1 || r == 5) ? 0x02 : 0;
    if (c == '>') return (r == 3) ? 0x02 : (r == 2 || r == 4) ? 0x04 : (r == 1 || r == 5) ? 0x08 : 0;
    return 0;
}

/* ---------- the ARGB layer (0 = see-through) and drawing on it, as on the G3 ---------- */
static uint32_t *g_ui;
static int g_ux0[FH], g_ux1[FH];             /* per row: columns drawn since the last clear */
static void fill(uint32_t *fb, int x, int y, int w, int h, uint32_t col, int alpha)
{
    if (x < 0) { w += x; x = 0; } if (x + w > FW) w = FW - x; if (w <= 0) return;
    for (int j = 0; j < h; j++) {
        int yy = y + j; if (yy < 0 || yy >= FH) continue;
        uint32_t *row = fb + (size_t)yy * FW;
        if (x < g_ux0[yy]) g_ux0[yy] = x; if (x + w > g_ux1[yy]) g_ux1[yy] = x + w;
        for (int xx = x; xx < x + w; xx++) {
            if (alpha >= 255) { row[xx] = col; continue; }
            uint32_t p = row[xx];
            if (p >> 24 != 255u) {      /* over a see-through pixel (the picture below): straight alpha */
                uint32_t pa = p >> 24, rest = pa * (255u - (uint32_t)alpha) / 255u, ao = (uint32_t)alpha + rest;
                if (!ao) { row[xx] = 0; continue; }
                uint32_t q = ao << 24;
                for (int sh = 0; sh <= 16; sh += 8) q |= ((((col >> sh) & 255u) * (uint32_t)alpha + ((p >> sh) & 255u) * rest) / ao) << sh;
                row[xx] = q; continue;
            }
            uint32_t r = (((p >> 16) & 255) * (255 - alpha) + ((col >> 16) & 255) * alpha) / 255;
            uint32_t g = (((p >> 8) & 255) * (255 - alpha) + ((col >> 8) & 255) * alpha) / 255;
            uint32_t b = ((p & 255) * (255 - alpha) + (col & 255) * alpha) / 255;
            row[xx] = 0xff000000u | (r << 16) | (g << 8) | b;
        }
    }
}
static void text(uint32_t *fb, int x, int y, const char *s, int sc, uint32_t col)
{
    for (; *s; s++, x += 6 * sc)
        for (int r = 0; r < 7; r++) {
            uint8_t bits = glyph(*s, r);
            for (int c = 0; c < 5; c++) if (bits & (0x10u >> c)) fill(fb, x + c * sc, y + r * sc, sc, sc, col, 255);
        }
}
static void disc(uint32_t *fb, int cx, int cy, int r, uint32_t col, int alpha)
{
    for (int y = -r; y <= r; y++) { int x = 0; while ((x + 1) * (x + 1) + y * y <= r * r) x++; fill(fb, cx - x, cy + y, 2 * x + 1, 1, col, alpha); }
}
static int text_w(const char *s, int sc) { return (int)strlen(s) * 6 * sc; }
static void ui_clear(void)
{
    for (int y = 0; y < FH; y++) {
        if (g_ux1[y] > g_ux0[y]) memset(g_ui + (size_t)y * FW + g_ux0[y], 0, (size_t)(g_ux1[y] - g_ux0[y]) * 4);
        g_ux0[y] = FW; g_ux1[y] = 0;
    }
}

/* ---------- the layer as Y/UV with alpha, and blending it into the panel's rows ---------- */
static uint8_t *g_oy, *g_oa, *g_ouv, *g_oac;  /* FW x FH luma + alpha; FW x FH/2 interleaved U V + alpha per byte */
static int g_oy0[FH], g_oy1[FH], g_oc0[FH / 2], g_oc1[FH / 2];   /* per row: the columns to blend (multiples of 16), empty if x0 >= x1 */
static int ov_init(void)
{
    g_ui = calloc((size_t)FW * FH, 4); g_oy = malloc((size_t)FW * FH); g_oa = malloc((size_t)FW * FH);
    g_ouv = malloc((size_t)FW * FH / 2); g_oac = malloc((size_t)FW * FH / 2);
    for (int y = 0; y < FH; y++) { g_ux0[y] = FW; g_ux1[y] = 0; g_oy0[y] = g_oy1[y] = 0; }
    for (int q = 0; q < FH / 2; q++) g_oc0[q] = g_oc1[q] = 0;
    return g_ui && g_oy && g_oa && g_ouv && g_oac ? 0 : -1;
}
static void ov_build(void)
{
    for (int y = 0; y < FH; y++) {
        int x0 = g_ux0[y] & ~15, x1 = (g_ux1[y] + 15) & ~15; if (x1 > FW) x1 = FW;
        if (g_ux1[y] <= g_ux0[y]) { g_oy0[y] = g_oy1[y] = 0; continue; }
        g_oy0[y] = x0; g_oy1[y] = x1;
        const uint32_t *p = g_ui + (size_t)y * FW; uint8_t *oy = g_oy + (size_t)y * FW, *oa = g_oa + (size_t)y * FW;
        for (int x = x0; x < x1; x++) {
            const uint32_t c = p[x], R = (c >> 16) & 255, G = (c >> 8) & 255, B = c & 255;
            oy[x] = (uint8_t)((66 * R + 129 * G + 25 * B + 128 + 16 * 256) >> 8); oa[x] = (uint8_t)(c >> 24);
        }
    }
    for (int q = 0; q < FH / 2; q++) {
        const int a = 2 * q, b = a + 1;
        int x0 = g_oy0[a], x1 = g_oy1[a];
        if (g_oy1[b] > g_oy0[b]) { if (x1 <= x0) { x0 = g_oy0[b]; x1 = g_oy1[b]; } else { if (g_oy0[b] < x0) x0 = g_oy0[b]; if (g_oy1[b] > x1) x1 = g_oy1[b]; } }
        if (x1 <= x0) { g_oc0[q] = g_oc1[q] = 0; continue; }
        g_oc0[q] = x0; g_oc1[q] = x1;
        uint8_t *ouv = g_ouv + (size_t)q * FW, *oac = g_oac + (size_t)q * FW;
        for (int x = x0; x < x1; x += 2) {   /* alpha-weighted colour of the 2 x 2 pixels, and their mean alpha */
            uint32_t sa = 0, sr = 0, sg = 0, sb = 0;
            for (int k = 0; k < 4; k++) {
                const int yy = k < 2 ? a : b, xx = x + (k & 1);
                const uint32_t c = (xx >= g_ux0[yy] && xx < g_ux1[yy]) ? g_ui[(size_t)yy * FW + xx] : 0, al = c >> 24;
                sa += al; sr += ((c >> 16) & 255) * al; sg += ((c >> 8) & 255) * al; sb += (c & 255) * al;
            }
            uint8_t U = 128, V = 128;
            if (sa) {
                const int R = (int)(sr / sa), G = (int)(sg / sa), B = (int)(sb / sa);
                U = (uint8_t)((-38 * R - 74 * G + 112 * B + 128 + 128 * 256) >> 8); V = (uint8_t)((112 * R - 94 * G - 18 * B + 128 + 128 * 256) >> 8);
            }
            ouv[x] = U; ouv[x + 1] = V; oac[x] = oac[x + 1] = (uint8_t)(sa / 4);
        }
    }
}
/* d = d + (o - d) * a / 256, 16 bytes at a time */
static void ov_blend(uint8_t *d, const uint8_t *o, const uint8_t *a, int n)
{
    for (int x = 0; x < n; x += 16) {
        const uint8x16_t D = vld1q_u8(d + x), O = vld1q_u8(o + x), A = vld1q_u8(a + x), IA = vmvnq_u8(A);
        const uint16x8_t lo = vmlal_u8(vmull_u8(vget_low_u8(O), vget_low_u8(A)), vget_low_u8(D), vget_low_u8(IA));
        const uint16x8_t hi = vmlal_u8(vmull_u8(vget_high_u8(O), vget_high_u8(A)), vget_high_u8(D), vget_high_u8(IA));
        vst1q_u8(d + x, vcombine_u8(vrshrn_n_u16(lo, 8), vrshrn_n_u16(hi, 8)));
    }
}
/* the layer blended into one luma row r / chroma row q held in row[] (column 0 first), columns [x0, x1) only (multiples of 16).
   Always on a row in normal memory, copied to the panel afterwards: blending in the panel's own buffer shows half-drawn rows
   (menu and loading screen flickered, 2026-12-19) and that memory is slow to read. */
static inline int ov_has_y(int r) { return g_oy1[r] > g_oy0[r]; }
static inline int ov_has_uv(int q) { return g_oc1[q] > g_oc0[q]; }
static void ov_y_row(uint8_t *row, int r, int x0, int x1)
{
    int a = g_oy0[r] > x0 ? g_oy0[r] : x0, b = g_oy1[r] < x1 ? g_oy1[r] : x1; if (b <= a) return;
    ov_blend(row + a, g_oy + (size_t)r * FW + a, g_oa + (size_t)r * FW + a, b - a);
}
static void ov_uv_row(uint8_t *row, int q, int x0, int x1)
{
    int a = g_oc0[q] > x0 ? g_oc0[q] : x0, b = g_oc1[q] < x1 ? g_oc1[q] : x1; if (b <= a) return;
    ov_blend(row + a, g_ouv + (size_t)q * FW + a, g_oac + (size_t)q * FW + a, b - a);
}

/* ---------- what is on screen ---------- */
enum { PH_LOADING, PH_LIVE, PH_LEAVING };
static int g_phase = PH_LOADING, g_shown;    /* g_shown: the picture is on screen (else the splash) */
static long g_phase_us;                      /* when the phase began (the loading and leaving bars) */
static live_hdr_t *g_hd;                     /* the receiver's live picture header, once there */
static int g_ui_dirty = 1;
enum { R_MODE, R_BAND, R_CH, R_ASPECT, R_GVR, R_EXIT, NROWS };
static naco_chan_t g_c = { 4, 7 };           /* R8 */
static struct { int open, row, dirty_tune; long t_key, t_change; } M = { 0, R_BAND, 0, 0, 0 };
static char g_toast[48]; static long g_toast_until;
static uint8_t *g_logo;
static void toast(const char *s) { snprintf(g_toast, sizeof g_toast, "%s", s); g_toast_until = us_now() + 3000000L; g_ui_dirty = 1; }

static void conf_read(void)
{
    FILE *f = fopen(P_CONF, "r"); if (!f) return;
    char b = 0; int c = 0;
    if (fscanf(f, " %c %d", &b, &c) == 2) { naco_chan_t n = { naco_band_index(b), c - 1 }; if (naco_chan_nf(n)) g_c = n; }
    fclose(f);
}
static void tune_now(void)
{
    char l[80]; const int mhz = naco_chan_mhz(g_c), b = NACO_BAND_LETTER[g_c.band];
    snprintf(l, sizeof l, "set-mode analog band %c ch %d freq %d\n", b, g_c.ch + 1, mhz);
    int fd = open(P_CMD, O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC, 0666); if (fd >= 0) { if (write(fd, l, strlen(l)) < 0) {} close(fd); }
    FILE *f = fopen(P_CONF, "w"); if (f) { fprintf(f, "%c %d %d\n", b, g_c.ch + 1, mhz); fclose(f); }
    char t[40]; snprintf(t, sizeof t, "%c%d  %d MHZ", b, g_c.ch + 1, mhz); toast(t);
    LOG("tune %s", t); M.dirty_tune = 0;
}

static void draw_splash(uint32_t *fb, const char *msg)
{
    fill(fb, 0, 0, FW, FH, 0xff000000u, 255);
    const int lx = (FW - LOGO_S) / 2, ly = (FH - LOGO_S) / 2 - 40;
    if (g_logo) {
        for (int y = 0; y < LOGO_S; y++) {
            uint32_t *r = fb + (size_t)(ly + y) * FW + lx; const uint8_t *p = g_logo + (size_t)y * LOGO_S * 3;
            for (int x = 0; x < LOGO_S; x++, p += 3) r[x] = 0xff000000u | ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | p[2];
        }
    } else text(fb, (FW - text_w("NACO FPV", 10)) / 2, ly + 220, "NACO FPV", 10, 0xfff070a0u);
    for (int y = 0; y < BC_H; y++) {          /* Breaking Carbon mark top left, as on the G3 */
        uint32_t *r = fb + (size_t)(44 + y) * FW + 48; const uint8_t *p = g_bc_rgb + (size_t)y * BC_W * 3;
        for (int x = 0; x < BC_W; x++, p += 3) r[x] = 0xff000000u | ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | p[2];
    }
    char v[32]; snprintf(v, sizeof v, "V%s", NACO_VERSION);
    if (!g_toast[0]) text(fb, (FW - text_w(v, 3)) / 2, FH - 70, v, 3, 0xff90a4b0u);   /* the message is drawn there */
    if (msg) text(fb, (FW - text_w(msg, 3)) / 2, ly + LOGO_S + 40, msg, 3, 0xff90a4b0u);
}
#define SPLASH_MSG_Y ((FH - LOGO_S) / 2 - 40 + LOGO_S + 40)
/* "NACO LOADING" / "NACO OFF" with a bar that goes to 90 % in about s seconds and then ever slower (as on the G3) */
static void draw_progress(uint32_t *fb, const char *m, double s)
{
    draw_splash(fb, 0);
    const int y = SPLASH_MSG_Y;
    text(fb, (FW - text_w(m, 5)) / 2, y, m, 5, 0xffffffffu);
    const double e = (us_now() - g_phase_us) / 1e6, f = e < s ? 0.9 * e / s : 0.9 + 0.09 * (e - s) / e;
    const int bw = 640, bh = 18, bx = (FW - bw) / 2, by = y + 76;
    fill(fb, bx - 3, by - 3, bw + 6, bh + 6, 0xff404850u, 255);
    fill(fb, bx, by, bw, bh, 0xff101820u, 255);
    fill(fb, bx, by, (int)(bw * f), bh, 0xff2fd3c8u, 255);
}

/* signal, top right, as on the G3: one line per antenna, taller = stronger, red / yellow / green by height (-100 .. -45 on the G3's
   dBm scale). The G2 path has two receivers (docs/G2-FINDINGS.md 2026-12-22), so two lines; the receiver fills ant_db byte a for
   antenna a (0 = not measured: an empty track). Today only the first, and from the picture's noise, not a measured power. */
#define N_ANT 2
static int g_sig_lv = -1;
static int ant_h(int a)       /* height of antenna a's line in pixels of 48, 0 = empty */
{
    if (!g_hd || !g_hd->video_live) return 0;
    const int v = (int)((g_hd->ant_db >> (8 * a)) & 255u); if (!v) return 0;
    int h = (100 - v) * 48 / 55; return h < 3 ? 3 : h > 48 ? 48 : h;
}
static int sig_level(void) { int k = 0; for (int a = 0; a < N_ANT; a++) k = k * 64 + ant_h(a) / 2; return k; }     /* changes when a line does */
static void draw_bar(uint32_t *fb)
{
    const int LW = 10, GAP = 14, LH = 48, W = N_ANT * LW + (N_ANT - 1) * GAP, x0 = FW - 34 - W, yb = 18 + LH;
    fill(fb, x0 - 12, 10, W + 24, LH + 16, 0xff000000u, 110);
    for (int a = 0; a < N_ANT; a++) {
        const int x = x0 + a * (LW + GAP), h = ant_h(a);
        fill(fb, x, 18, LW, LH, 0xff303840u, 255);
        if (h) fill(fb, x, yb - h, LW, h, h * 10 < LH * 3 ? 0xffe04030u : h * 10 < LH * 6 ? 0xffffc040u : 0xff40d060u, 255);
    }
}

/* recording (GVR), as on the G3: the menu makes or removes the switch file, the recorder says what it does. A report older than 3 s
   does not count, so a recorder that died never leaves the dot blinking. */
static int g_dvr_on; static char g_dvr[16];  /* the switch; the first word of the report, empty: no recorder runs */
static int g_dot = -1;                       /* -1 not recording, else 1 lit / 0 dark: on 0.6 s, off 0.4 s */
static void dvr_poll(long now)
{
    static long t = -1000000L;
    if (now - t >= 250000L) {
        t = now; char w[16] = ""; struct stat st; struct timespec c; clock_gettime(CLOCK_REALTIME, &c);
        if (!stat(P_DVR_ST, &st) && c.tv_sec - st.st_mtime <= 3 && st.st_mtime - c.tv_sec <= 3) {
            FILE *f = fopen(P_DVR_ST, "r"); if (f) { if (fscanf(f, "%15s", w) != 1) w[0] = 0; fclose(f); }
        }
        const int on = !access(P_DVR, F_OK);
        if (on != g_dvr_on || strcmp(w, g_dvr)) { g_dvr_on = on; memcpy(g_dvr, w, sizeof w); if (M.open) g_ui_dirty = 1; }
    }
    const int dot = strcmp(g_dvr, "rec") ? -1 : now % 1000000L < 600000L;
    if (dot != g_dot) { g_dot = dot; if (g_phase == PH_LIVE) g_ui_dirty = 1; }
}
static const char *dvr_text(void)
{
    return !g_dvr_on ? "< OFF >" : !g_dvr[0] ? "NOT RUNNING" : !strcmp(g_dvr, "no") ? "NO SD CARD" : !strcmp(g_dvr, "full") ? "SD CARD FULL"
         : !strcmp(g_dvr, "error") ? "WRITE ERROR" : "< ON >";
}
static void dvr_toggle(void)
{
    if (g_dvr_on) { unlink(P_DVR); g_dvr_on = 0; toast("GVR OFF"); return; }
    int fd = open(P_DVR, O_WRONLY | O_CREAT | O_CLOEXEC, 0666);
    if (fd < 0) { toast("GVR: WRITE ERROR"); return; }
    close(fd); g_dvr_on = 1; toast(g_dvr[0] ? "GVR ON" : "GVR ON - NO RECORDER YET");
}

static void draw_ui(uint32_t *fb)
{
    char b[80];
    const uint32_t WHITE = 0xffffffffu, CYAN = 0xff2fd3c8u, DIM = 0xff90a4b0u;
    draw_bar(fb);
    if (g_dot >= 0) { disc(fb, 40, 40, 19, 0xff000000u, 110); if (g_dot) disc(fb, 40, 40, 13, 0xffff3030u, 255); }   /* recording */
    if (g_toast[0] && us_now() < g_toast_until) {
        int tw = text_w(g_toast, 4) + 48;
        fill(fb, (FW - tw) / 2, FH - 76, tw, 56, 0xff000000u, 170);
        text(fb, (FW - text_w(g_toast, 4)) / 2, FH - 68, g_toast, 4, WHITE);
    }
    if (!M.open) return;
    const int pw = 900, ph = 31 + 116 + NROWS * 62 + 100, px = (FW - pw) / 2, py = (FH - ph) / 2;
    fill(fb, px - 4, py - 4, pw + 8, ph + 8, CYAN, 255);
    fill(fb, px, py, pw, ph, 0xff0a1a24u, 235);
    text(fb, px + 40, py + 28, "NACO", 6, CYAN);
    text(fb, px + 40 + text_w("NACO ", 6), py + 28, "RECEIVER", 6, WHITE);
    static const char *const names[NROWS] = { "MODE", "BAND", "CHANNEL", "ASPECT", "GVR", "EXIT NACO" };
    const uint32_t std = g_hd ? g_hd->std : 0;
    for (int i = 0; i < NROWS; i++) {
        int y = py + 116 + i * 62;
        if (i == M.row) fill(fb, px + 20, y - 11, pw - 40, 58, 0xff143848u, 255);
        text(fb, px + 50, y, names[i], 5, i == M.row ? WHITE : DIM);
        const char *v = "";
        switch (i) {
        case R_MODE: v = std == 1 ? "ANALOG  NTSC" : std == 2 ? "ANALOG  PAL" : "ANALOG"; break;
        case R_BAND: snprintf(b, sizeof b, "< %c >", NACO_BAND_LETTER[g_c.band]); v = b; break;
        case R_CH: snprintf(b, sizeof b, "< %d >  %d MHZ", g_c.ch + 1, naco_chan_mhz(g_c)); v = b; break;
        case R_ASPECT: v = D.pw == 1920 ? "< 16:9 >" : "< 4:3 >"; break;
        case R_GVR: v = dvr_text(); break;
        case R_EXIT: v = i == M.row ? "TAP" : ""; break;
        }
        text(fb, px + pw - 50 - text_w(v, 5), y, v, 5, i == M.row ? CYAN : DIM);
    }
    text(fb, px + 40, py + ph - 94, "SWIPE UP/DOWN: ROW   LEFT/RIGHT: CHANGE", 3, DIM);
    text(fb, px + 40, py + ph - 50, "TWO-FINGER TAP: CLOSE   HOLD 3 S: LEAVE", 3, DIM);
}

/* redraw the layer and put it on screen. With the picture shown only the bars beside it are repainted here (the picture's own
   rows take the layer as the next field writes them); without it the whole panel is black plus the layer. */
static void aspect_set(int wide);
static void ui_paint(void)
{
    ui_clear();
    if (g_phase == PH_LOADING) draw_progress(g_ui, "NACO LOADING", LOAD_S);
    else if (g_phase == PH_LEAVING) draw_progress(g_ui, "NACO OFF", LEAVE_S);
    else if (!g_shown) { draw_splash(g_ui, g_hd && g_hd->calib ? "TUNING" : "WAITING FOR VIDEO"); draw_ui(g_ui); }
    else draw_ui(g_ui);
    ov_build();
    const size_t ysz = (size_t)D.stride * PANEL_H;
    static uint8_t t[FW + 64] __attribute__((aligned(16)));
    const int all = g_phase != PH_LIVE || !g_shown, lw = D.px, rx = D.px + D.pw, rw = D.ow - rx;
    if (all || lw > 0) {
        for (int r = 0; r < PANEL_H; r++) {
            uint8_t *d = D.y + (size_t)r * D.stride;
            memset(t, 16, (size_t)D.ow); ov_y_row(t, r, 0, D.ow);
            if (all) memcpy(d, t, (size_t)D.ow); else { memcpy(d, t, (size_t)lw); memcpy(d + rx, t + rx, (size_t)rw); }
        }
        for (int q = 0; q < PANEL_H / 2; q++) {
            uint8_t *d = D.uv + (size_t)q * D.stride;
            memset(t, 128, (size_t)D.ow); ov_uv_row(t, q, 0, D.ow);
            if (all) memcpy(d, t, (size_t)D.ow); else { memcpy(d, t, (size_t)lw); memcpy(d + rx, t + rx, (size_t)rw); }
        }
        flush(D.y, ysz + ysz / 2); __asm__ volatile("dsb sy" ::: "memory");
    }
    g_ui_dirty = 0;
}

static void leave(void)
{
    if (g_phase == PH_LEAVING) return;
    LOG("leaving NACO");
    int fd = open(P_EXIT, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666); if (fd >= 0) close(fd);
    g_phase = PH_LEAVING; g_phase_us = us_now(); M.open = 0; g_ui_dirty = 1;
}

static void change(int dir)
{
    switch (M.row) {
    case R_MODE: toast("HDZERO NOT ON G2 YET"); break;
    case R_BAND: g_c = naco_step_band(g_c, dir); M.dirty_tune = 1; M.t_change = us_now(); break;
    case R_CH: g_c = naco_step_ch(g_c, dir); M.dirty_tune = 1; M.t_change = us_now(); break;
    case R_ASPECT: aspect_set(D.pw != 1920); toast(D.pw == 1920 ? "ASPECT 16:9" : "ASPECT 4:3"); break;
    case R_GVR: dvr_toggle(); break;
    }
}
static void ui_key(int ev)
{
    M.t_key = us_now(); g_ui_dirty = 1;
    if (ev == EV_HOLD) { leave(); return; }
    if (g_phase != PH_LIVE) return;
    if (!M.open) { if (ev == EV_TAP) { M.open = 1; M.row = R_BAND; } return; }
    switch (ev) {
    case EV_TAP2: M.open = 0; if (M.dirty_tune) tune_now(); break;
    case EV_UP: M.row = (M.row + NROWS - 1) % NROWS; break;
    case EV_DOWN: M.row = (M.row + 1) % NROWS; break;
    case EV_LEFT: change(-1); break;
    case EV_RIGHT: change(1); break;
    case EV_TAP: if (M.row == R_EXIT) leave(); else change(1); break;
    }
}

/* once a main-loop turn: touches, the timed things, and a repaint when anything on screen changed */
static void ui_tick(void)
{
    const long now = us_now();
    while (g_kr != g_kw) { int ev = g_kq[g_kr % KQ]; __sync_synchronize(); g_kr++; ui_key(ev); }
    { static long t; if (g_phase != PH_LEAVING && now - t > 250000L) { t = now;      /* naco_g2.sh stop asks: "NACO OFF" until it ends us */
        if (!access(P_EXIT, F_OK)) { LOG("stop requested"); g_phase = PH_LEAVING; g_phase_us = now; M.open = 0; g_ui_dirty = 1; } } }
    if (M.dirty_tune && now - M.t_change > 1000000L) tune_now();              /* a second after the last band/channel step */
    if (M.open && now - M.t_key > 15000000L) { M.open = 0; g_ui_dirty = 1; }   /* the menu closes by itself after 15 s */
    dvr_poll(now);
    if (g_toast[0] && now >= g_toast_until) { g_toast[0] = 0; g_ui_dirty = 1; }
    { const int lv = sig_level(); if (lv != g_sig_lv) { g_sig_lv = lv; g_ui_dirty = 1; } }
    { static uint32_t std, cal; const uint32_t s = g_hd ? g_hd->std : 0, k = g_hd ? g_hd->calib : 0; if (s != std || k != cal) { std = s; cal = k; g_ui_dirty = 1; } }
    if (g_phase != PH_LIVE) { static long t; if (now - t > 100000L) { t = now; g_ui_dirty = 1; } }   /* the bar moves */
    if (g_ui_dirty) ui_paint();
}

static void ui_start(void)
{
    if (ov_init()) LOG("no memory for the UI layer");
    FILE *lf = fopen(P_LOGO, "rb");
    if (lf) { g_logo = malloc((size_t)LOGO_S * LOGO_S * 3); if (g_logo && fread(g_logo, 1, (size_t)LOGO_S * LOGO_S * 3, lf) != (size_t)LOGO_S * LOGO_S * 3) { free(g_logo); g_logo = 0; } fclose(lf); }
    conf_read(); g_phase_us = us_now();
}
