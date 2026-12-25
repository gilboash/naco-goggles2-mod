/* naco_view_g2: NACO on the Goggles 2: splash, live picture with NACO's menu on it, "NACO OFF".
 *
 * After n3/view/naco_view_n3.c (scaler and UI blending copied from there). The receiver (g2_live --canvas mem) draws each band of
 * lines into the live picture (../decoder/live_canvas.h, 640 x 360 ARGB, ashmem from the abstract socket "naco-live") as it is
 * decoded; each band is turned into NV12 right in the one buffer the panel shows on the VIDEO0 plane (picture 1440 x 1080 at 4:3,
 * 1920 x 1080 at 16:9). The frame record is filled by DJI's libduml_fb.so (the route and record are OpenDJI's mods/g2-video0,
 * MIT, (c) 2026 LAP87). While a picture is there the panel runs at the camera's rate, as on the G3 (naco_pace_g2.h).
 *
 * usage: naco_view_g2 [--wide|--43] [--no-pace] | --restore (the panel's own mode back, if a run that was killed left ours).
 * File naco-no-pace: the panel stays at DJI's 100 Hz (for comparing).  Stops on SIGTERM/SIGINT, or when the receiver has stopped for 10 s. License: MIT. */
#define _GNU_SOURCE
#include <arm_neon.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/futex.h>
#include <linux/input.h>
#include <math.h>
#include <poll.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>
#include "../decoder/live_canvas.h"
#define LIVE_SOCK "naco-live"
#ifndef DIR
#define DIR "/data/local/tmp/naco"
#endif
#define P_ASPECT DIR "/naco-aspect"
#define P_LOG DIR "/view.log"
#define CW 640
#define CH 360
#define PANEL_W 1920
#define PANEL_H 1080
#define LOAD_S 30          /* the bars' length: a start with radio bring-up, and an exit */
#define LEAVE_S 30
#define NV12 2u

/* ---- DJI's display ---- */
typedef struct { const char *name; void *attach, *detach, *rsv; } dev_entry;
typedef struct __attribute__((packed)) { uint8_t enable, global_alpha, pre_blend, pad0; uint32_t alpha; uint8_t alg, order, pad1[2]; uint32_t pos; int32_t x, y; } blend_cfg;
static int (*h_init)(dev_entry *), (*h_dopen)(const char *, void *, void **), (*h_dclose)(void *);
static int (*h_open)(void *, void **, int), (*h_close)(void *, void **), (*h_acq)(void *, uint8_t, int8_t *), (*h_rel)(void *, int8_t);
static int (*h_cycle)(void *, int8_t, int (*)(void *, int8_t, void *, void *), void *), (*h_push)(void *, int8_t, void *), (*h_blend)(void *, int8_t, void *);
static int (*f_init)(void), (*f_free)(void *);
static void *(*f_alloc)(void *, uint32_t, uint32_t, uint32_t, int, int, uint32_t, void *);

static FILE *g_log;
static long us_now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000000L + t.tv_nsec / 1000; }
#define LOG(...) do { if (g_log) { fprintf(g_log, "[%.1f] ", us_now() / 1e6); fprintf(g_log, __VA_ARGS__); fputc('\n', g_log); fflush(g_log); } } while (0)

static struct {
    void *dev, *disp; uint32_t frame[256];
    int8_t plane;
    uint8_t *y, *uv; int stride, ow, ox;     /* the buffer on the panel; its width and place */
    int pw, px;                              /* the picture in it: its width and first column */
} D = { .plane = -1 };
static volatile sig_atomic_t g_stop, g_dump;
static void on_usr1(int s) { (void)s; g_dump = 1; }
static void on_signal(int s) { (void)s; g_stop = 1; }
static int nop_back(void *i, int8_t p, void *fb, void *u) { (void)i; (void)p; (void)fb; (void)u; return 0; }

#include "naco_pace_g2.h"
static void on_crash(int s) { timing_restore(); signal(s, SIG_DFL); raise(s); }   /* never leave the panel on our timing */

static void ui_paint(void);
static void *g_lib;
static int plane_open(int wide)
{
    void *L = dlopen("libduml_hal.so", RTLD_NOW | RTLD_GLOBAL), *F = L ? dlopen("libduml_fb.so", RTLD_NOW | RTLD_GLOBAL) : 0;
    if (!L || !F) { LOG("dlopen: %s", dlerror()); return -1; }
    g_lib = L;
#define S(l, v, n) if (!(*(void **)&v = dlsym(l, n))) { LOG("missing %s", n); return -1; }
    S(L, h_init, "duss_hal_initialize") S(L, h_dopen, "duss_hal_device_open") S(L, h_dclose, "duss_hal_device_close")
    S(L, h_open, "duss_hal_display_open") S(L, h_close, "duss_hal_display_close") S(L, h_acq, "duss_hal_display_aquire_plane") S(L, h_rel, "duss_hal_display_release_plane")
    S(L, h_cycle, "duss_hal_display_register_frame_cycle_callback") S(L, h_push, "duss_hal_display_push_frame") S(L, h_blend, "duss_hal_display_plane_blending_set")
    S(F, f_init, "fb_mem_init") S(F, f_alloc, "fb_mem_alloc_with_info") S(F, f_free, "fb_mem_free")
#undef S
    static dev_entry tab[2]; tab[0] = (dev_entry){ "/dev/dji_display", dlsym(L, "duss_hal_attach_disp"), dlsym(L, "duss_hal_detach_disp"), 0 };
    int r = h_init(tab); if (r || f_init()) { LOG("display init %d", r); return -1; }
    D.y = f_alloc(0, PANEL_W, PANEL_H, NV12, 256, 1, 0, D.frame); const uint32_t *f = D.frame;
    if (!D.y) { LOG("no memory for the picture"); return -1; }
    if (f[10] != NV12 || f[14] != PANEL_W || f[15] != PANEL_H || f[16] < PANEL_W || (f[16] & 63) || f[32] != 2 || f[21] < f[16] * PANEL_H) { LOG("frame record is not as expected"); return -1; }
    D.stride = (int)f[16]; D.uv = D.y + f[21]; D.ow = PANEL_W; D.ox = 0; D.pw = wide ? 1920 : 1440; D.px = (D.ow - D.pw) / 2;
    if (D.uv != D.y + (size_t)D.stride * PANEL_H) { LOG("planes are not next to each other"); return -1; }
    ui_paint();                                              /* the first picture on screen is already the splash */
    uint32_t zero = 0;
    if ((r = h_dopen("/dev/dji_display", &zero, &D.dev)) || (r = h_open(D.dev, &D.disp, 0))) { LOG("display %d", r); return -1; }
    r = -1;
    for (int t = 0; t < 50 && !g_stop; t++) {                /* DJI's UI may hold it for a moment after it was told to stop */
        D.plane = 4; r = h_acq(D.disp, 6, &D.plane);
        if (!r && D.plane == 4) break;
        if (!r) { h_rel(D.disp, D.plane); r = -1; }
        usleep(200000);
    }
    if (r) { LOG("VIDEO0 plane: %d", r); D.plane = -1; return -1; }
    blend_cfg b = { .enable = 1, .global_alpha = 1, .alpha = 255 };
    if ((r = h_blend(D.disp, D.plane, &b)) || (r = h_cycle(D.disp, D.plane, nop_back, 0)) || (r = h_push(D.disp, D.plane, D.frame))) { LOG("plane setup %d", r); return -1; }
    LOG("VIDEO0: 1920x1080 NV12, stride %d, picture %d wide", D.stride, D.pw);
    return 0;
}
static void plane_close(void)
{
    timing_restore();
    if (D.plane >= 0) h_rel(D.disp, D.plane);
    if (D.disp) h_close(D.dev, &D.disp);
    if (D.dev) h_dclose(D.dev);
    if (D.y) f_free((uint8_t *)D.frame + 0x20);
    D.plane = -1; D.disp = D.dev = 0; D.y = 0;
}

/* ---- the scaler: canvas rows to NV12 rows ----
 * Each changed canvas row is converted to Y, U, V (BT.601 limited range) and widened once, with fixed patterns only: x3 (640 to
 * 1920), then for 4:3 x3/4 (1920 to 1440); chroma the same, then halved. Output rows are a vertical blend of two widened rows (or a
 * copy). Measured on the goggles: ~7 ms a picture with per-row table resampling, see git history. */
#define WMAX 1920
static uint8_t g_wy[CH][WMAX] __attribute__((aligned(16)));           /* widened luma of each canvas row */
static uint8_t g_wc[CH][WMAX] __attribute__((aligned(16)));           /* widened chroma, U V U V ..., of each canvas row */
static int16_t g_ya[PANEL_H], g_ca[PANEL_H / 2]; static uint8_t g_yv[PANEL_H], g_cv[PANEL_H / 2];   /* per output row: upper source row, weight of the lower (of 256) */

static void tables(void)
{
    for (int r = 0; r < PANEL_H; r++) {          /* x3: rows y, y + 1/3, y + 2/3 */
        int i = r / 3, w = (r % 3) * 256 / 3; if (i >= CH - 1) { i = CH - 1; w = 0; }
        g_ya[r] = (int16_t)i; g_yv[r] = (uint8_t)(w == 170 ? 171 : w);
    }
    for (int r = 0; r < PANEL_H / 2; r++) {      /* x1.5: rows y, y + 2/3, y + 4/3 */
        int num = r * 2, i = num / 3, w = (num % 3) * 256 / 3; if (i >= CH - 1) { i = CH - 1; w = 0; }
        g_ca[r] = (int16_t)i; g_cv[r] = (uint8_t)(w == 170 ? 171 : w);
    }
}

/* 640 pixels (B G R A) to Y, U, V planes of 640 */
static void convert_row(const uint32_t *px, uint8_t *yo, uint8_t *uo, uint8_t *vo)
{
    const uint8_t *p = (const uint8_t *)px;
    const uint16x8_t by = vdupq_n_u16(16 * 256 + 128), bc = vdupq_n_u16(128 * 256 + 128);
    for (int x = 0; x < CW; x += 16, p += 64) {
        uint8x16x4_t v = vld4q_u8(p);
        uint8x8_t Bl = vget_low_u8(v.val[0]), Bh = vget_high_u8(v.val[0]), Gl = vget_low_u8(v.val[1]), Gh = vget_high_u8(v.val[1]), Rl = vget_low_u8(v.val[2]), Rh = vget_high_u8(v.val[2]);
#define YC(R, G, B) vshrn_n_u16(vmlal_u8(vmlal_u8(vmlal_u8(by, R, vdup_n_u8(66)), G, vdup_n_u8(129)), B, vdup_n_u8(25)), 8)
#define UC(R, G, B) vshrn_n_u16(vmlsl_u8(vmlsl_u8(vmlal_u8(bc, B, vdup_n_u8(112)), R, vdup_n_u8(38)), G, vdup_n_u8(74)), 8)
#define VC(R, G, B) vshrn_n_u16(vmlsl_u8(vmlsl_u8(vmlal_u8(bc, R, vdup_n_u8(112)), G, vdup_n_u8(94)), B, vdup_n_u8(18)), 8)
        vst1q_u8(yo + x, vcombine_u8(YC(Rl, Gl, Bl), YC(Rh, Gh, Bh)));
        vst1q_u8(uo + x, vcombine_u8(UC(Rl, Gl, Bl), UC(Rh, Gh, Bh)));
        vst1q_u8(vo + x, vcombine_u8(VC(Rl, Gl, Bl), VC(Rh, Gh, Bh)));
#undef YC
#undef UC
#undef VC
    }
}

/* n (multiple of 16) to 3n: p, (2p+q)/3, (p+2q)/3. s needs one valid byte past n. */
static void up3(const uint8_t *s, uint8_t *d, int n)
{
    const uint8x8_t k171 = vdup_n_u8(171), k85 = vdup_n_u8(85);
    for (int x = 0; x < n; x += 16) {
        uint8x16_t p = vld1q_u8(s + x), q = vld1q_u8(s + x + 1);
        uint8x16x3_t o;
        o.val[0] = p;
        o.val[1] = vcombine_u8(vrshrn_n_u16(vmlal_u8(vmull_u8(vget_low_u8(p), k171), vget_low_u8(q), k85), 8), vrshrn_n_u16(vmlal_u8(vmull_u8(vget_high_u8(p), k171), vget_high_u8(q), k85), 8));
        o.val[2] = vcombine_u8(vrshrn_n_u16(vmlal_u8(vmull_u8(vget_low_u8(p), k85), vget_low_u8(q), k171), 8), vrshrn_n_u16(vmlal_u8(vmull_u8(vget_high_u8(p), k85), vget_high_u8(q), k171), 8));
        vst3q_u8(d + 3 * x, o);
    }
}

/* 4n/3... : every 4 inputs to 3 outputs at 1/6, 3/2, 17/6 (nout a multiple of 48) */
static void down43(const uint8_t *s, uint8_t *d, int nout)
{
    const uint8x8_t k213 = vdup_n_u8(213), k43 = vdup_n_u8(43);
    for (int o = 0; o < nout; o += 48, s += 64) {
        uint8x16x4_t a = vld4q_u8(s);
        uint8x16x3_t r;
        r.val[0] = vcombine_u8(vrshrn_n_u16(vmlal_u8(vmull_u8(vget_low_u8(a.val[0]), k213), vget_low_u8(a.val[1]), k43), 8), vrshrn_n_u16(vmlal_u8(vmull_u8(vget_high_u8(a.val[0]), k213), vget_high_u8(a.val[1]), k43), 8));
        r.val[1] = vrhaddq_u8(a.val[1], a.val[2]);
        r.val[2] = vcombine_u8(vrshrn_n_u16(vmlal_u8(vmull_u8(vget_low_u8(a.val[2]), k43), vget_low_u8(a.val[3]), k213), 8), vrshrn_n_u16(vmlal_u8(vmull_u8(vget_high_u8(a.val[2]), k43), vget_high_u8(a.val[3]), k213), 8));
        vst3q_u8(d + o, r);
    }
}

static void widen_row(const uint32_t *px, int y)
{
    static uint8_t cy[CW + 16], cu[CW + 16], cv[CW + 16], t[WMAX + 16] __attribute__((aligned(16))), u2[WMAX], v2[WMAX];
    convert_row(px, cy, cu, cv);
    cy[CW] = cy[CW - 1]; cu[CW] = cu[CW - 1]; cv[CW] = cv[CW - 1];
    const int wide = D.pw == 1920, half = D.pw / 2;
    if (wide) up3(cy, g_wy[y], CW); else { up3(cy, t, CW); down43(t, g_wy[y], 1440); }
    uint8_t *pl[2] = { u2, v2 }; const uint8_t *src[2] = { cu, cv };
    for (int c = 0; c < 2; c++) {              /* analog colour has little horizontal detail: halve to 320, then x3 (960) and for 4:3 x3/4 (720) */
        static uint8_t h[CW / 2 + 16] __attribute__((aligned(16)));
        for (int x = 0; x < CW / 2; x += 16) { uint8x16x2_t q = vld2q_u8(src[c] + 2 * x); vst1q_u8(h + x, vrhaddq_u8(q.val[0], q.val[1])); }
        h[CW / 2] = h[CW / 2 - 1];
        if (wide) up3(h, pl[c], CW / 2); else { up3(h, t, CW / 2); down43(t, pl[c], 720); }
    }
    for (int x = 0; x < half; x += 16) { uint8x16x2_t o = { { vld1q_u8(u2 + x), vld1q_u8(v2 + x) } }; vst2q_u8(g_wc[y] + 2 * x, o); }
}

/* a and b blended (w of 256 toward b) into dst, n bytes */
static void vblend(const uint8_t *a, const uint8_t *b, int w, uint8_t *dst, int n)
{
    if (!w) { memcpy(dst, a, (size_t)n); return; }
    if (w == 85 || w == 171) {   /* thirds as quarters, two averaging instructions: 3/4 a + 1/4 b (or the other way) */
        const uint8_t *near = w == 85 ? a : b;
        int x = 0;
        for (; x + 32 <= n; x += 32) {
            uint8x16_t p0 = vld1q_u8(a + x), q0 = vld1q_u8(b + x), p1 = vld1q_u8(a + x + 16), q1 = vld1q_u8(b + x + 16);
            vst1q_u8(dst + x, vrhaddq_u8(vld1q_u8(near + x), vrhaddq_u8(p0, q0)));
            vst1q_u8(dst + x + 16, vrhaddq_u8(vld1q_u8(near + x + 16), vrhaddq_u8(p1, q1)));
        }
        if (x < n) vst1q_u8(dst + x, vrhaddq_u8(vld1q_u8(near + x), vrhaddq_u8(vld1q_u8(a + x), vld1q_u8(b + x))));   /* n is a multiple of 16 */
        return;
    }
    const uint8x8_t wa = vdup_n_u8((uint8_t)(256 - w)), wb = vdup_n_u8((uint8_t)w);
    for (int x = 0; x < n; x += 16) {
        uint8x16_t p = vld1q_u8(a + x), q = vld1q_u8(b + x);
        vst1q_u8(dst + x, vcombine_u8(vrshrn_n_u16(vmlal_u8(vmull_u8(vget_low_u8(p), wa), vget_low_u8(q), wb), 8),
                                      vrshrn_n_u16(vmlal_u8(vmull_u8(vget_high_u8(p), wa), vget_high_u8(q), wb), 8)));
    }
}

static int g_noflush;
static inline void flush(const uint8_t *p, size_t n)
{
    if (g_noflush) return;
    for (size_t i = 0; i < n; i += 64) __asm__ volatile("dc cvac, %0" :: "r"(p + i) : "memory");
}

#include "naco_ui_g2.h"

/* canvas rows [y0, y1) changed: redo every output row that reads one of them; the UI layer goes on top of them */
static void band(const uint32_t *px, int y0, int y1)
{
    static uint8_t g_row[PANEL_W + 64] __attribute__((aligned(16)));
    for (int y = y0; y < y1; y++) widen_row(px + (size_t)y * CW, y);
    int r0 = 3 * y0 - 3, r1 = 3 * y1 + 3; if (r0 < 0) r0 = 0; if (r1 > PANEL_H) r1 = PANEL_H;
    int f0 = -1, f1 = -1;
    for (int r = r0; r < r1; r++) {
        int a = g_ya[r], b = g_yv[r] ? a + 1 : a; if (b < y0 || a >= y1) continue;
        uint8_t *d = D.y + (size_t)r * D.stride + D.px;
        if (ov_has_y(r)) { vblend(g_wy[a], g_wy[b], g_yv[r], g_row + D.px, D.pw); ov_y_row(g_row, r, D.px, D.px + D.pw); memcpy(d, g_row + D.px, (size_t)D.pw); }   /* the UI on this row: finished off-screen, then copied */
        else vblend(g_wy[a], g_wy[b], g_yv[r], d, D.pw);
        if (f0 < 0) f0 = r; f1 = r;
    }
    if (f0 >= 0) { flush(D.y + (size_t)f0 * D.stride, (size_t)(f1 - f0) * D.stride + (size_t)D.ow); }
    int q0 = r0 / 2 - 1, q1 = r1 / 2 + 1; if (q0 < 0) q0 = 0; if (q1 > PANEL_H / 2) q1 = PANEL_H / 2;
    f0 = -1;
    for (int q = q0; q < q1; q++) {
        int a = g_ca[q], b = g_cv[q] ? a + 1 : a; if (b < y0 || a >= y1) continue;
        uint8_t *d = D.uv + (size_t)q * D.stride + D.px;
        if (ov_has_uv(q)) { vblend(g_wc[a], g_wc[b], g_cv[q], g_row + D.px, D.pw); ov_uv_row(g_row, q, D.px, D.px + D.pw); memcpy(d, g_row + D.px, (size_t)D.pw); }
        else vblend(g_wc[a], g_wc[b], g_cv[q], d, D.pw);
        if (f0 < 0) f0 = q; f1 = q;
    }
    if (f0 >= 0) { flush(D.uv + (size_t)f0 * D.stride, (size_t)(f1 - f0) * D.stride + (size_t)D.ow); }
    __asm__ volatile("dsb sy" ::: "memory");
}

static int aspect_wide(void) { FILE *f = fopen(P_ASPECT, "r"); char b[8] = ""; if (f) { if (!fgets(b, sizeof b, f)) b[0] = 0; fclose(f); } return !strncmp(b, "16", 2); }
/* 4:3 or 16:9 on the full-width plane: only the picture's width and first column change; the next field draws it */
static void aspect_set(int wide)
{
    D.pw = wide ? 1920 : 1440; D.px = (D.ow - D.pw) / 2;
    FILE *f = fopen(P_ASPECT, "w"); if (f) { fputs(wide ? "16:9\n" : "4:3\n", f); fclose(f); }
    const size_t ysz = (size_t)D.stride * PANEL_H; memset(D.y, 16, ysz); memset(D.uv, 128, ysz / 2);
    g_ui_dirty = 1; LOG("aspect %s", wide ? "16:9" : "4:3");
}

/* the live picture from the receiver's socket, or -1 */
static int live_fd(void)
{
    int s = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0); if (s < 0) return -1;
    struct sockaddr_un a = { .sun_family = AF_UNIX };
    memcpy(a.sun_path + 1, LIVE_SOCK, sizeof LIVE_SOCK - 1);
    struct timeval lim = { 1, 0 }; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &lim, sizeof lim);
    int fd = -1; char byte; struct iovec io = { &byte, 1 };
    union { struct cmsghdr h; char room[CMSG_SPACE(sizeof(int))]; } c;
    struct msghdr m = { .msg_iov = &io, .msg_iovlen = 1, .msg_control = &c, .msg_controllen = sizeof c };
    if (!connect(s, (struct sockaddr *)&a, (socklen_t)(offsetof(struct sockaddr_un, sun_path) + 1 + sizeof LIVE_SOCK - 1)) && recvmsg(s, &m, MSG_CMSG_CLOEXEC) == 1) {
        struct cmsghdr *h = CMSG_FIRSTHDR(&m);
        if (h && h->cmsg_level == SOL_SOCKET && h->cmsg_type == SCM_RIGHTS) memcpy(&fd, CMSG_DATA(h), sizeof fd);
    }
    close(s);
    return fd;
}

/* the panel to the rate of the camera's standard, the measurements from the start */
static void rate_set(int pal)
{
    g_vpal = pal; g_H0 = g_wantH = pal ? H_PAL : H_NTSC; g_V0 = g_wantV = pal ? V_PAL : V_NTSC;
    if (timing(g_H0, g_V0)) { LOG("panel stays at its own rate"); T.ok = 0; }
    else LOG("panel at %.2f Hz, %u x %u (%s)", CLK_KHZ * 1e3 / ((double)g_H0 * g_V0), g_H0, g_V0, pal ? "PAL" : "NTSC");
    g_vlast = g_vn; memset(&P, 0, sizeof P); P.t_next = us_now() + 1000000L;
}
static int restore(void)      /* --restore: only looks unless the panel is on a timing of ours */
{
    void *L = dlopen("libduml_hal.so", RTLD_NOW | RTLD_GLOBAL); if (!L) return 1;
#define S(v, n) if (!(*(void **)&v = dlsym(L, n))) return 1;
    S(h_init, "duss_hal_initialize") S(h_dopen, "duss_hal_device_open") S(h_open, "duss_hal_display_open") S(h_tget, "duss_hal_display_timing_get") S(h_tset, "duss_hal_display_timing_set")
#undef S
    static dev_entry tab[2]; tab[0] = (dev_entry){ "/dev/dji_display", dlsym(L, "duss_hal_attach_disp"), dlsym(L, "duss_hal_detach_disp"), 0 };
    uint32_t zero = 0, m[64] = { 0 };
    if (h_init(tab) || h_dopen("/dev/dji_display", &zero, &D.dev) || h_open(D.dev, &D.disp, 0) || h_tget(D.disp, m)) return 1;
    if (m[0] == MODE_OWN) { LOG("the panel was left on our timing"); T.mode0 = MODE_DEFAULT; T.timing_ours = 1; timing_restore(); }
    return 0;
}

int main(int argc, char **argv)
{
    int wide = -1;
    if (argc > 1 && !strcmp(argv[1], "--restore")) { g_log = fopen(P_LOG, "a"); _exit(restore()); }
    if (!access(DIR "/naco-no-pace", F_OK)) g_pace = 0;
    for (int i = 1; i < argc; i++) { if (!strcmp(argv[i], "--wide")) wide = 1; else if (!strcmp(argv[i], "--43")) wide = 0; else if (!strcmp(argv[i], "--no-pace")) g_pace = 0; }
    if (wide < 0) wide = aspect_wide();
    g_log = fopen(P_LOG, "a"); LOG("naco_view_g2 start: %s", wide ? "16:9" : "4:3");
    struct sigaction sa = { .sa_handler = on_signal }; sigaction(SIGTERM, &sa, 0); sigaction(SIGINT, &sa, 0); sigaction(SIGHUP, &sa, 0);
    signal(SIGUSR1, on_usr1); signal(SIGPIPE, SIG_IGN);
    signal(SIGSEGV, on_crash); signal(SIGBUS, on_crash); signal(SIGABRT, on_crash); signal(SIGILL, on_crash); signal(SIGFPE, on_crash);
    tables(); ui_start();
    if (plane_open(wide)) { plane_close(); _exit(1); }
    pthread_t kt; pthread_create(&kt, 0, touch_thread, 0);
    /* "NACO LOADING" while naco_g2.sh brings the radio and the receiver up (the viewer starts first) */
    int fd = -1; long t_fd = 0, t_push = 0;
#define PUSH() do { if (us_now() - t_push >= (T.timing_ours ? 20000 : 8000)) { h_push(D.disp, D.plane, D.frame); t_push = us_now(); } } while (0)
    for (long t0 = us_now(); fd < 0 && !g_stop && us_now() - t0 < 120000000L; ) {
        ui_tick(); PUSH();
        if (g_phase == PH_LOADING && us_now() - t_fd > 200000L) { t_fd = us_now(); fd = live_fd(); }
        if (fd < 0) usleep(50000);
    }
    if (fd < 0) { if (!g_stop) LOG("no live picture from the receiver"); plane_close(); _exit(g_stop ? 0 : 1); }
    uint8_t *m = mmap(0, LIVE_BYTES, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0); close(fd);
    if (m == MAP_FAILED) { LOG("live picture: %s", strerror(errno)); plane_close(); _exit(1); }
    live_hdr_t *hd = (live_hdr_t *)m; const uint32_t *px = (const uint32_t *)(m + LIVE_PX_OFF);
    if (hd->magic != LIVE_CMAGIC) LOG("live picture: magic %08x", hd->magic);
    g_hd = hd; const long t_live = us_now();
    { struct sched_param sp = { .sched_priority = 11 }; if (sched_setscheduler(0, SCHED_FIFO, &sp)) LOG("no real-time priority"); }

    pthread_t vt, mt; int nstd = 0, nlate = 0, sn = 0, mv = 0; double smin = 1e9, ssum = 0, styp = -1;
    if (g_pace && !timing_open(g_lib)) { pthread_create(&vt, 0, vsync_thread, 0); pthread_create(&mt, 0, mover_thread, 0); } else g_pace = 0;
    uint32_t last = hd->seq; long t_stat = us_now(), t_dead = 0, conv = 0, vmax = 0; int nb = 0, nf = 0, prev_y0 = 0;
    while (!g_stop) {
        uint32_t s = hd->seq;
        if (s == last) syscall(SYS_futex, &hd->seq, FUTEX_WAIT, s, &(struct timespec){ 0, 20000000 }, 0, 0);
        s = hd->seq; __sync_synchronize();
        long now = us_now(); hd->view_ms = (uint32_t)(now / 1000);
        ui_tick();
        if (g_dump) {
            g_dump = 0; FILE *f = fopen(DIR "/view.nv12", "wb");
            if (f) { for (int r = 0; r < PANEL_H * 3 / 2; r++) fwrite(D.y + (size_t)r * D.stride, 1, PANEL_W, f); fclose(f); LOG("dumped"); }
        }
        if (g_phase == PH_LOADING && (hd->video_live || now - t_live > 6000000L)) { g_phase = PH_LIVE; g_ui_dirty = 1; }   /* the picture, or the splash saying there is none */
        if (g_phase == PH_LEAVING) {                                          /* "NACO OFF" until naco_g2.sh ends us (90 s at most) */
            if (T.timing_ours && !g_moving) timing_restore();            /* DJI's menus come up behind this on their own timing */
            if (now - g_phase_us > 90000000L) { LOG("leaving: no stop came"); break; }
            PUSH(); last = s; usleep(50000); continue;
        }
        if ((uint32_t)(now / 1000) - hd->beat_ms > 3000u && now - t_live > 5000000L) {   /* the receiver is not running */
            if (!t_dead) t_dead = now; else if (now - t_dead > 10000000L) { LOG("receiver stopped: stopping"); break; }
            PUSH(); last = s; continue;
        }
        t_dead = 0;
        if (now - t_stat > 5000000L) {
            LOG("5s: bands %d fields %d, convert %.0f us/band (%.0f%% of a core), decoded to drawn max %ld us", nb, nf, nb ? (double)conv / nb : 0, 1e2 * conv / (now - t_stat), vmax);
            if (T.timing_ours) LOG("5s: ready before the scan: least %.0f, mean %.0f us, late %d, panel %u x %u, vsyncs %u", sn ? smin : 0, sn ? ssum / sn : 0, nlate, T.H, T.V, g_vn);
            nb = nf = 0; conv = vmax = 0; t_stat = now; nlate = sn = 0; smin = 1e9; ssum = 0;
        }
        if (g_phase == PH_LOADING) { PUSH(); last = s; continue; }
        if (!hd->video_live) { if (g_shown) { g_shown = 0; g_ui_dirty = 1; LOG("no picture: splash"); } PUSH(); last = s; continue; }
        if (!g_shown) { g_shown = 1; g_ui_dirty = 1; LOG("picture"); pace_fresh(); }
        if (g_pace && T.ok && !g_moving) {                                    /* the camera's standard, seen for a while: the panel's rate with it */
            const int pal = hd->std == 2;
            if (!T.timing_ours || pal != g_vpal) { if (++nstd >= 100) { rate_set(pal); nstd = 0; } } else nstd = 0;
        }
        uint32_t n = s - last; if (n > LIVE_EV - 2) { last = s - (LIVE_EV - 2); n = LIVE_EV - 2; }
        for (uint32_t k = last + 1; n && k != s + 1; k++) {
            int y0 = hd->ev[k % LIVE_EV].y0, y1 = hd->ev[k % LIVE_EV].y1; uint32_t tr = hd->ev[k % LIVE_EV].t_us;
            if (y1 <= y0 || y1 > CH) continue;
            long a = us_now(); band(px, y0, y1); long b = us_now(); conv += b - a; nb++;
            long vd = (long)(int32_t)((uint32_t)b - tr); if (vd >= 0 && vd < 1000000L && vd > vmax) vmax = vd;
            if (T.timing_ours && !g_moving) {                                 /* how long before the scan gets there, as on the G3 */
                const double sl = slack(b, 3 * y0);
                if (y0 < prev_y0) { if (g_low.n) pace_field(low_end(&g_low), b); g_low.n = 0; }
                if (mv != g_moves) { mv = g_moves; styp = -1; g_low.set = 0; g_low.n = 0; }
                low_band(&g_low, sl); if (sl < smin) smin = sl; ssum += sl; sn++;
                if (styp < 0) styp = sl; else if (sl - styp > frame_us() / 3) nlate++; else styp += 0.05 * (sl - styp);
            }
            if (y0 < prev_y0) nf++; prev_y0 = y0;
        }
        last = s; PUSH();
    }
    g_stop = 1; pthread_mutex_lock(&g_mv_mx); pthread_cond_signal(&g_mv_cv); pthread_mutex_unlock(&g_mv_mx);
    for (int i = 0; i < 100 && g_moving; i++) usleep(10000);
    plane_close(); hd->view_ms = 0; LOG("naco_view_g2 stop");
    _exit(0);   /* DJI's HAL leaves a thread behind that a normal exit waits on forever */
}
