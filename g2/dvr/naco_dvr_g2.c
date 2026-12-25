/* NACO GVR for the Goggles 2: records the live picture (640x360, every second field: about 30 a second) to the SD card as H.264 in
 * an MP4 file, compressed by the goggles' own hardware encoder (DJI's OMX component "OMX.dji.video_encoder.avc.vc8000e": the same
 * name and the same libOmxCore.so calls as on the Goggles 3, read from the G2 firmware 10.00.81.97).
 * This is goggles/dvr/naco_dvr.c of the Goggles 3 with three things changed: the folder, the way to the live picture (shared memory
 * from the receiver's socket "naco-live", taken again when the receiver has been restarted), and the report, which is written
 * every second because the G2 menu ignores an old one.
 * A process of its own at low priority, so nothing that happens here can reach the picture in the goggles.
 *   naco_dvr_g2              runs until SIGTERM: records while there is video and the switch file exists (the menu row GVR makes it)
 *   naco_dvr_g2 -t IN OUT    test: raw BGRX pictures (640x360) from IN to the MP4 file OUT; needs no receiver
 * Files go where the G2's album looks: <card>/DCIM/100MEDIA/DJI_NNNN.MP4, the next number after DJI's own.
 * While recording the file is a fragmented MP4: every second is complete in itself, so a power cut costs at most the last second
 * (such a file plays on a computer, not in the goggles). Closing makes it a plain MP4, which the goggles' player needs. License: MIT. */
#define _GNU_SOURCE
#include <arm_neon.h>
#include <dirent.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <stddef.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/time.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>
#include "../decoder/live_canvas.h"
#define ODIR "/data/local/tmp/naco"
#define LIVE_SOCK "naco-live"
#define SWITCH ODIR "/naco-dvr"           /* exists: record */
#define STATUS ODIR "/dvr.status"      /* "rec SECONDS FILE", "wait", "off", "full", "no card" or "error" */
#define W 640
#define H 360
#define MH 368                           /* whole 16x16 blocks */
#define FPS 30
#define KBIT 8000                        /* about 60 MB a minute; the analog picture's noise needs more than a clean one */
#define KEEP_FREE 300000000ull           /* bytes left on the card for DJI's own recordings */
#define MAX_PART 1800                    /* seconds in one file */

static uint64_t us(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)t.tv_sec * 1000000u + (uint64_t)t.tv_nsec / 1000u; }

/* ---- OpenMAX IL, the parts used here. DJI's components accept version 1.0 only. ---- */
typedef uint32_t U32; typedef int32_t S32; typedef void *HANDLE;
typedef union { struct { uint8_t a, b, c, d; } s; U32 v; } VER;
enum { CmdStateSet = 0, StLoaded = 1, StIdle = 2, StExecuting = 3, EvCmdComplete = 0, EvError = 1, EvBufferFlag = 4 };
enum { IdxPortDef = 0x02000001, CodingAVC = 7, ColorNV12 = 0x15 };
enum { FlEOS = 0x1, FlEndOfFrame = 0x10, FlExtra = 0x40 };
typedef struct { char *mime; void *render; U32 w, h; S32 stride; U32 slice, bitrate, xfps, conceal, coding, color; void *win; } VIDEODEF;
typedef struct { U32 size; VER ver; U32 port, dir, count, count_min, buf_size, enabled, populated, domain; union { VIDEODEF video; uint8_t pad[64]; } f; U32 contiguous, align; } PORTDEF;
typedef struct { U32 size; VER ver; uint8_t *buf; U32 alloc_len, filled, offset; void *app, *platform, *in_priv, *out_priv; HANDLE mark_target; void *mark_data; U32 ticks; int64_t ts; U32 flags, out_port, in_port; } BUFHDR;
typedef struct { U32 (*event)(HANDLE, void *, U32, U32, U32, void *); U32 (*empty_done)(HANDLE, void *, BUFHDR *); U32 (*fill_done)(HANDLE, void *, BUFHDR *); } CALLBACKS;
typedef struct {
    U32 size; VER ver; void *priv, *app;
    U32 (*GetComponentVersion)(HANDLE, char *, VER *, VER *, void *); U32 (*SendCommand)(HANDLE, U32, U32, void *);
    U32 (*GetParameter)(HANDLE, U32, void *); U32 (*SetParameter)(HANDLE, U32, void *); U32 (*GetConfig)(HANDLE, U32, void *); U32 (*SetConfig)(HANDLE, U32, void *);
    U32 (*GetExtensionIndex)(HANDLE, char *, U32 *); U32 (*GetState)(HANDLE, U32 *); U32 (*TunnelRequest)(HANDLE, U32, HANDLE, U32, void *);
    U32 (*UseBuffer)(HANDLE, BUFHDR **, U32, void *, U32, uint8_t *); U32 (*AllocateBuffer)(HANDLE, BUFHDR **, U32, void *, U32);
    U32 (*FreeBuffer)(HANDLE, U32, BUFHDR *); U32 (*EmptyThisBuffer)(HANDLE, BUFHDR *); U32 (*FillThisBuffer)(HANDLE, BUFHDR *);
} COMP;
#define OINIT(o) do { memset(&(o), 0, sizeof(o)); (o).size = sizeof(o); (o).ver.s.a = 1; } while (0)
static U32 (*omx_init)(void), (*omx_get)(HANDLE *, const char *, void *, CALLBACKS *), (*omx_free)(HANDLE);

/* ---- the encoder ---- */
#define MAXB 16
static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t cv = PTHREAD_COND_INITIALIZER;
static int e_state = -1, e_error, e_eos; static BUFHDR *in_free[MAXB], *out_ready[MAXB], *ib[MAXB], *ob[MAXB]; static int in_nfree, out_nready;
static COMP *enc; static U32 e_stride, e_slice, e_nin, e_nout;
static U32 on_event(HANDLE h, void *a, U32 ev, U32 d1, U32 d2, void *p)
{
    (void)h; (void)a; (void)p; pthread_mutex_lock(&mu);
    if (ev == EvCmdComplete && d1 == CmdStateSet) e_state = (int)d2;
    else if (ev == EvError) { e_error = 1; fprintf(stderr, "encoder error 0x%x\n", d1); }
    else if (ev == EvBufferFlag && (d2 & FlEOS)) e_eos = 1;
    pthread_cond_broadcast(&cv); pthread_mutex_unlock(&mu); return 0;
}
static U32 on_empty(HANDLE h, void *a, BUFHDR *b) { (void)h; (void)a; pthread_mutex_lock(&mu); in_free[in_nfree++] = b; pthread_cond_broadcast(&cv); pthread_mutex_unlock(&mu); return 0; }
static U32 on_fill(HANDLE h, void *a, BUFHDR *b) { (void)h; (void)a; pthread_mutex_lock(&mu); out_ready[out_nready++] = b; pthread_cond_broadcast(&cv); pthread_mutex_unlock(&mu); return 0; }
static CALLBACKS cbs = { on_event, on_empty, on_fill };
static void wait_ms(int ms) { struct timespec t; clock_gettime(CLOCK_REALTIME, &t); t.tv_nsec += ms * 1000000L; if (t.tv_nsec >= 1000000000L) { t.tv_sec++; t.tv_nsec -= 1000000000L; } pthread_cond_timedwait(&cv, &mu, &t); }
static int wait_state(int st)
{
    uint64_t end = us() + 3000000u; pthread_mutex_lock(&mu); while (e_state != st && !e_error && us() < end) wait_ms(20);
    int ok = e_state == st; pthread_mutex_unlock(&mu); return ok ? 0 : -1;
}
static int enc_load(void)                 /* once: DJI's HAL (it needs a device table, an empty one will do) and the OMX core */
{
    static int done; if (done) return done > 0 ? 0 : -1; done = -1;
    void *hal = dlopen("libduml_hal.so", RTLD_NOW | RTLD_GLOBAL), *core = dlopen("libOmxCore.so", RTLD_NOW | RTLD_GLOBAL);
    if (!hal || !core) { fprintf(stderr, "dlopen: %s\n", dlerror()); return -1; }
    int (*hal_init)(void *) = (int (*)(void *))dlsym(hal, "duss_hal_initialize");
    omx_init = (U32 (*)(void))dlsym(core, "OMX_Init"); omx_get = (U32 (*)(HANDLE *, const char *, void *, CALLBACKS *))dlsym(core, "OMX_GetHandle"); omx_free = (U32 (*)(HANDLE))dlsym(core, "OMX_FreeHandle");
    static void *table[4];
    if (!hal_init || !omx_init || !omx_get || !omx_free || hal_init(table) || omx_init()) { fprintf(stderr, "encoder: no HAL or OMX\n"); return -1; }
    done = 1; return 0;
}
static void enc_close(void)
{
    if (!enc) return;
    enc->SendCommand(enc, CmdStateSet, StIdle, 0); wait_state(StIdle); enc->SendCommand(enc, CmdStateSet, StLoaded, 0);
    for (U32 i = 0; i < e_nin; i++) enc->FreeBuffer(enc, 0, ib[i]);
    for (U32 i = 0; i < e_nout; i++) enc->FreeBuffer(enc, 1, ob[i]);
    wait_state(StLoaded); omx_free(enc); enc = 0;
}
static int enc_open(void)
{
    if (enc_load()) return -1;
    HANDLE h = 0; e_state = -1; e_error = e_eos = 0; in_nfree = out_nready = 0; e_nin = e_nout = 0;
    if (omx_get(&h, "OMX.dji.video_encoder.avc.vc8000e", 0, &cbs) || !h) { fprintf(stderr, "encoder: no handle\n"); return -1; }
    enc = h; PORTDEF di, dout; OINIT(di); OINIT(dout); dout.port = 1;
    if (enc->GetParameter(enc, IdxPortDef, &di) || enc->GetParameter(enc, IdxPortDef, &dout)) goto fail;
    di.f.video.w = W; di.f.video.h = H; di.f.video.stride = W; di.f.video.slice = MH; di.f.video.xfps = FPS << 16; di.f.video.color = ColorNV12;
    dout.f.video.w = W; dout.f.video.h = H; dout.f.video.bitrate = KBIT * 1000u; dout.f.video.xfps = FPS << 16; dout.f.video.coding = CodingAVC;
    dout.count = 3; dout.buf_size = 1u << 20;             /* the default is 6 of 2 MB: too much for the goggles' memory */
    if (enc->SetParameter(enc, IdxPortDef, &di) || enc->SetParameter(enc, IdxPortDef, &dout)) goto fail;
    OINIT(di); OINIT(dout); dout.port = 1; enc->GetParameter(enc, IdxPortDef, &di); enc->GetParameter(enc, IdxPortDef, &dout);
    e_stride = di.f.video.stride > 0 ? (U32)di.f.video.stride : W; e_slice = di.f.video.slice >= MH ? di.f.video.slice : MH;
    if (di.f.video.color != ColorNV12 || di.count > MAXB || dout.count > MAXB || di.buf_size < e_stride * e_slice * 3 / 2) { fprintf(stderr, "encoder: unexpected input port\n"); goto fail; }
    if (enc->SendCommand(enc, CmdStateSet, StIdle, 0)) goto fail;
    for (; e_nin < di.count; e_nin++) if (enc->AllocateBuffer(enc, &ib[e_nin], 0, 0, di.buf_size)) goto fail;
    for (; e_nout < dout.count; e_nout++) if (enc->AllocateBuffer(enc, &ob[e_nout], 1, 0, dout.buf_size)) goto fail;
    if (wait_state(StIdle) || enc->SendCommand(enc, CmdStateSet, StExecuting, 0) || wait_state(StExecuting)) goto fail;
    for (U32 i = 0; i < e_nin; i++) in_free[in_nfree++] = ib[i];
    for (U32 i = 0; i < e_nout; i++) enc->FillThisBuffer(enc, ob[i]);
    fprintf(stderr, "encoder: %ux%u in %u x %u bytes, out %u x %u bytes\n", e_stride, e_slice, e_nin, di.buf_size, e_nout, dout.buf_size); return 0;
fail:
    fprintf(stderr, "encoder: setup failed\n"); enc_close(); return -1;
}

/* ---- BGRX to NV12, BT.601 limited range (what players expect of H.264), NEON: 16 pixels and two rows at a time ---- */
#define YN 8u                           /* pictures taken but not encoded yet */
static uint8_t yring[YN][W * MH * 3 / 2];
static void convert(uint8_t *dst, const uint8_t *px)
{
    uint8_t *C = dst + W * MH;
    for (int y = 0; y < H; y += 2) {
        const uint8_t *a = px + y * W * 4, *b = a + W * 4; uint8_t *y0 = dst + y * W, *y1 = y0 + W, *c = C + (y / 2) * W;
        for (int x = 0; x < W; x += 16, a += 64, b += 64, y0 += 16, y1 += 16, c += 16) {
            uint8x16x4_t p = vld4q_u8(a), q = vld4q_u8(b);
#define LY(g, v) vaddhn_u16(vmlal_u8(vmlal_u8(vmull_u8(g(v.val[2]), vdup_n_u8(66)), g(v.val[1]), vdup_n_u8(129)), g(v.val[0]), vdup_n_u8(25)), vdupq_n_u16(128 + 4096))
            vst1q_u8(y0, vcombine_u8(LY(vget_low_u8, p), LY(vget_high_u8, p))); vst1q_u8(y1, vcombine_u8(LY(vget_low_u8, q), LY(vget_high_u8, q)));
#define AV(i) vreinterpretq_s16_u16(vrshrq_n_u16(vpadalq_u8(vpaddlq_u8(p.val[i]), q.val[i]), 2))
            int16x8_t B = AV(0), G = AV(1), R = AV(2), o = vdupq_n_s16(128); uint8x8x2_t uv;
            uv.val[0] = vqmovun_s16(vaddq_s16(vrshrq_n_s16(vmlsq_n_s16(vmlsq_n_s16(vmulq_n_s16(B, 112), R, 38), G, 74), 8), o));
            uv.val[1] = vqmovun_s16(vaddq_s16(vrshrq_n_s16(vmlsq_n_s16(vmlsq_n_s16(vmulq_n_s16(R, 112), G, 94), B, 18), 8), o));
            vst2_u8(c, uv);
        }
    }
    for (int y = H; y < MH; y++) memcpy(dst + y * W, dst + (H - 1) * W, W);
    for (int y = H / 2; y < MH / 2; y++) memcpy(C + y * W, C + (H / 2 - 1) * W, W);
}

/* ---- MP4 ---- */
#define TS 90000u
#define MAXF 64
static uint8_t box[4096]; static uint8_t *bp; static uint32_t at_moov, at_dur[3];     /* where the header's durations are (mvhd, tkhd, mehd): filled in when the file is closed */ static uint8_t g_sps[64], g_pps[64]; static int g_nsps, g_npps;
static void u32_(uint32_t v) { *bp++ = (uint8_t)(v >> 24); *bp++ = (uint8_t)(v >> 16); *bp++ = (uint8_t)(v >> 8); *bp++ = (uint8_t)v; }
static void u16_(uint32_t v) { *bp++ = (uint8_t)(v >> 8); *bp++ = (uint8_t)v; }
static uint8_t *open_(const char *t) { uint8_t *s = bp; u32_(0); memcpy(bp, t, 4); bp += 4; return s; }
static void close_(uint8_t *s) { uint32_t n = (uint32_t)(bp - s); s[0] = (uint8_t)(n >> 24); s[1] = (uint8_t)(n >> 16); s[2] = (uint8_t)(n >> 8); s[3] = (uint8_t)n; }
static void zero(int n) { memset(bp, 0, (size_t)n); bp += n; }
static void put(const void *p, int n) { memcpy(bp, p, (size_t)n); bp += n; }
static void matrix(void) { static const uint32_t m[9] = { 0x10000,0,0, 0,0x10000,0, 0,0,0x40000000 }; for (int i = 0; i < 9; i++) u32_(m[i]); }
static size_t mp4_head(int wide)              /* needs the stream's SPS and PPS: written when the first second is */
{
    bp = box; uint8_t *a, *b, *c, *d, *e, *f; const uint32_t dw = W; (void)wide;          /* square pixels either way: at 4:3 the picture itself has the side bars (squeeze) */
    a = open_("ftyp"); put("isom", 4); u32_(0x200); put("isomiso5avc1mp41", 16); close_(a);
    at_moov = (uint32_t)(bp - box); a = open_("moov"); b = open_("mvhd"); zero(12); u32_(TS); at_dur[0] = (uint32_t)(bp - box); u32_(0); u32_(0x10000); u16_(0x100); zero(10); matrix(); zero(24); u32_(2); close_(b);
    b = open_("trak"); c = open_("tkhd"); u32_(7); zero(8); u32_(1); zero(4); at_dur[1] = (uint32_t)(bp - box); u32_(0); zero(16); matrix(); u32_(dw << 16); u32_(H << 16); close_(c);
    c = open_("mdia"); d = open_("mdhd"); zero(12); u32_(TS); u32_(0);       /* stays 0: in a fragmented file it counts only samples in the header, and players add it to the fragments */ u16_(0x55c4); u16_(0); close_(d);
    d = open_("hdlr"); zero(8); put("vide", 4); zero(12); put("NACO", 5); close_(d);
    d = open_("minf"); e = open_("vmhd"); u32_(1); zero(8); close_(e);
    e = open_("dinf"); f = open_("dref"); u32_(0); u32_(1); { uint8_t *g = open_("url "); u32_(1); close_(g); } close_(f); close_(e);
    e = open_("stbl"); f = open_("stsd"); u32_(0); u32_(1);
    { uint8_t *g = open_("avc1"); zero(6); u16_(1); zero(16); u16_(W); u16_(H); u32_(0x480000); u32_(0x480000); u32_(0); u16_(1); *bp++ = 4; put("NACO", 4); zero(27); u16_(24); u16_(0xffff);
      uint8_t *k = open_("avcC"); *bp++ = 1; *bp++ = g_sps[1]; *bp++ = g_sps[2]; *bp++ = g_sps[3]; *bp++ = 0xff; *bp++ = 0xe1; u16_((uint32_t)g_nsps); put(g_sps, g_nsps); *bp++ = 1; u16_((uint32_t)g_npps); put(g_pps, g_npps); close_(k);
      uint8_t *p = open_("pasp"); u32_(1); u32_(1); close_(p); close_(g); }
    close_(f);
    f = open_("stts"); zero(8); close_(f); f = open_("stsc"); zero(8); close_(f); f = open_("stsz"); zero(12); close_(f); f = open_("stco"); zero(8); close_(f);
    close_(e); close_(d); close_(c); close_(b);
    b = open_("mvex"); c = open_("mehd"); u32_(0); at_dur[2] = (uint32_t)(bp - box); u32_(0); close_(c); c = open_("trex"); u32_(0); u32_(1); u32_(1); u32_(0); u32_(0); u32_(0x00010000); close_(c); close_(b); close_(a); return (size_t)(bp - box);
}
static size_t mp4_part(uint32_t seq, uint64_t start, const uint32_t *size, const uint32_t *dur, const uint8_t *key, int n, uint32_t bytes)
{
    bp = box; uint8_t *a = open_("moof"), *b = open_("mfhd"); u32_(0); u32_(seq); close_(b);
    b = open_("traf"); uint8_t *c = open_("tfhd"); u32_(0x020000); u32_(1); close_(c); c = open_("tfdt"); u32_(0x01000000); u32_((uint32_t)(start >> 32)); u32_((uint32_t)start); close_(c);
    c = open_("trun"); u32_(0x000701); u32_((uint32_t)n); uint8_t *off = bp; u32_(0);
    for (int i = 0; i < n; i++) { u32_(dur[i]); u32_(size[i]); u32_(key[i] ? 0x02000000u : 0x01010000u); }
    close_(c); close_(b); close_(a);
    uint8_t *e = bp; bp = off; u32_((uint32_t)(e - a) + 8u); bp = e; u32_(bytes + 8u); put("mdat", 4); return (size_t)(bp - box);
}

/* ---- writer: a queue of pictures to the card, which at times takes most of a second for one write ---- */
#define QB (8u << 20)
typedef struct { uint32_t at, n; uint64_t us; uint8_t key; } pic_t;
#define QN 512u
static uint8_t *qb; static pic_t qp[QN]; static volatile uint32_t qw, qr; static uint32_t qat;
static volatile int g_stop, g_err, g_end, g_wide; static int g_fd = -1; static uint64_t g_maxw, g_bytes, g_dur;
/* The index for the end of the file. DJI's player on the Goggles 2 reads only a plain file (one moov with the whole sample table):
 * of the pieces it showed the first picture and stopped (2026-12-22; plain copies of the same recording played). So the pieces stay,
 * for the power cut, and closing adds a plain moov behind them and turns the first moov and every moof into "free". */
typedef struct { uint32_t size, dur; } smp_t; typedef struct { uint64_t moof, data; uint32_t n; } chk_t;
static smp_t *x_s; static uint32_t *x_key; static chk_t *x_c; static uint32_t x_ns, x_nkey, x_nc, x_cap_s, x_cap_k, x_cap_c; static uint64_t g_pos; static int x_bad;
static void *grow(void *p, uint32_t *cap, uint32_t need, size_t one) { if (need <= *cap) return p; uint32_t c = *cap ? *cap * 2u : 4096u; while (c < need) c *= 2u; void *q = realloc(p, c * one); if (!q) { x_bad = 1; return p; } *cap = c; return q; }
static void x_add(uint64_t moof, uint64_t data, const uint32_t *size, const uint32_t *dur, const uint8_t *key, uint32_t n)
{
    x_s = grow(x_s, &x_cap_s, x_ns + n, sizeof *x_s); x_key = grow(x_key, &x_cap_k, x_nkey + n, sizeof *x_key); x_c = grow(x_c, &x_cap_c, x_nc + 1u, sizeof *x_c); if (x_bad) return;
    x_c[x_nc++] = (chk_t){ moof, data, n };
    for (uint32_t i = 0; i < n; i++) { if (key[i]) x_key[x_nkey++] = x_ns + 1u; x_s[x_ns++] = (smp_t){ size[i], dur[i] }; }
}
static int wr(const void *p, size_t n) { const uint8_t *b = p; while (n) { ssize_t w = write(g_fd, b, n); if (w <= 0) return -1; b += w; n -= (size_t)w; } return 0; }
static void *writer(void *arg)
{
    (void)arg; uint32_t seq = 0, size[MAXF], dur[MAXF]; uint8_t key[MAXF]; uint64_t t0 = 0, pos = 0; setpriority(PRIO_PROCESS, 0, 8);
    for (;;) {
        uint32_t r = qr, w = __atomic_load_n(&qw, __ATOMIC_ACQUIRE), n = w - r; const int end = g_end;
        if (n <= 30u && !end) { usleep(50000); continue; }               /* one picture stays, its length is not known yet */
        n = __atomic_load_n(&qw, __ATOMIC_ACQUIRE) - r; if (!n) break;
        if (!seq) { size_t m = mp4_head(g_wide); if (wr(box, m)) { g_err = 1; return 0; } t0 = qp[r % QN].us; g_pos = m; }
        uint32_t k = end && n <= 30u ? n : 30u, bytes = 0;
        for (uint32_t i = 0; i < k; i++) {
            const pic_t *p = &qp[(r + i) % QN]; uint64_t e = r + i + 1u != r + n ? (qp[(r + i + 1u) % QN].us - t0) * 9u / 100u : pos + 3003u;
            if (e <= pos) e = pos + 1u;
            size[i] = p->n; key[i] = p->key; bytes += p->n; dur[i] = (uint32_t)(e - pos); pos = e;
        }
        uint64_t st = pos; for (uint32_t i = 0; i < k; i++) st -= dur[i];
        uint64_t t = us(); size_t m = mp4_part(++seq, st, size, dur, key, (int)k, bytes);
        if (wr(box, m)) { g_err = 1; return 0; }
        for (uint32_t i = 0; i < k; i++) { if (wr(qb + qp[r % QN].at, qp[r % QN].n)) { g_err = 1; return 0; } __atomic_store_n(&qr, ++r, __ATOMIC_RELEASE); }
        fdatasync(g_fd); t = us() - t; if (t > g_maxw) g_maxw = t;       /* whole seconds on the card: a power cut loses no more */
        x_add(g_pos, g_pos + m, size, dur, key, k); g_pos += m + bytes;
        g_bytes += m + bytes; g_dur = pos;
    }
    return 0;
}
/* one encoded picture, Annex B, into the queue as MP4 samples (length before every NAL unit); SPS and PPS go to the header */
static int queue(const uint8_t *s, uint32_t n, uint64_t t)
{
    uint32_t r = __atomic_load_n(&qr, __ATOMIC_ACQUIRE), w = qw; if (w - r >= QN - 1u) return -1;
    uint32_t at = qat; if (at + n + 64u > QB) at = 0;
    if (w != r) { uint32_t tail = qp[r % QN].at; if (qat >= tail ? (at < qat && at + n + 64u >= tail) : at + n + 64u >= tail) return -1; }
    uint8_t *o = qb + at, *o0 = o; int key = 0; uint32_t i = 0;
    while (i + 3u <= n && !(s[i] == 0 && s[i + 1] == 0 && s[i + 2] == 1)) i++;
    while (i + 3u <= n) {
        uint32_t a = i + 3u, e = a; while (e + 3u <= n && !(s[e] == 0 && s[e + 1] == 0 && s[e + 2] == 1)) e++; if (e + 3u > n) e = n;
        uint32_t z = e; while (z > a && !s[z - 1]) z--;                   /* the next start code's leading zero */
        const uint32_t len = z - a; const int type = len ? s[a] & 0x1f : 0;
        if (type == 7 && len <= sizeof g_sps) { memcpy(g_sps, s + a, len); g_nsps = (int)len; }
        else if (type == 8 && len <= sizeof g_pps) { memcpy(g_pps, s + a, len); g_npps = (int)len; }
        else if (len && type != 9) {
            if ((uint32_t)(o - o0) + len + 4u > n + 64u) return -1;
            *o++ = (uint8_t)(len >> 24); *o++ = (uint8_t)(len >> 16); *o++ = (uint8_t)(len >> 8); *o++ = (uint8_t)len; memcpy(o, s + a, len); o += len; key |= type == 5;
        }
        i = e;
    }
    if (o == o0) return 0;
    if (!g_nsps || !g_npps) return -1;                                      /* the header cannot be written without them */
    qp[w % QN] = (pic_t){ at, (uint32_t)(o - o0), t, (uint8_t)key }; qat = at + (uint32_t)(o - o0); __atomic_store_n(&qw, w + 1u, __ATOMIC_RELEASE); return 0;
}

/* ---- feeder: pictures to the encoder, its output to the queue ---- */
static pthread_t g_th, g_tc; static uint64_t yus[YN], g_cost, tsq[64]; static volatile uint32_t yw, yr, g_drop; static volatile int g_cend; static uint32_t tw, tr;
static uint8_t g_hdr[256]; static uint32_t g_nhdr;
static void drain(void)                   /* called with mu held */
{
    while (out_nready) {
        BUFHDR *b = out_ready[--out_nready]; pthread_mutex_unlock(&mu);
        if (b->flags & FlExtra) {           /* SPS and PPS come as OMX extradata after the first picture */
            U32 at = (b->offset + b->filled + 3u) & ~3u; g_nhdr = 0;
            while (at + 20u <= b->alloc_len) {
                const uint8_t *x = b->buf + at; U32 sz, type, n; memcpy(&sz, x, 4); memcpy(&type, x + 12, 4); memcpy(&n, x + 16, 4);
                if (!type || sz < 20u || at + sz > b->alloc_len || n > sz - 20u || g_nhdr + n > sizeof g_hdr) break;
                memcpy(g_hdr + g_nhdr, x + 20, n); g_nhdr += n; at += sz;
            }
            if (g_nhdr) queue(g_hdr, g_nhdr, 0);       /* takes SPS and PPS, queues nothing */
        }
        if (b->filled) {                   /* the encoder's buffers are uncached: one bulk copy, then read it byte by byte */
            static uint8_t cp[1u << 20]; const uint32_t n = b->filled < sizeof cp ? b->filled : (uint32_t)sizeof cp; memcpy(cp, b->buf + b->offset, n);
            uint64_t t = tr != tw ? tsq[tr++ % 64u] : 0; if (queue(cp, n, t)) g_drop++;
        }
        const int eos = b->flags & FlEOS; b->filled = 0; b->flags = 0; enc->FillThisBuffer(enc, b);
        pthread_mutex_lock(&mu); if (eos) e_eos = 1;
    }
}
static void *feeder(void *arg)
{
    (void)arg; setpriority(PRIO_PROCESS, 0, 5); int eos_sent = 0; uint64_t end_at = 0;
    pthread_mutex_lock(&mu);
    for (;;) {
        drain();
        if (e_eos || e_error) break;
        if (eos_sent) { if (us() > end_at) break; wait_ms(10); continue; }
        const uint32_t k = yr, have = k != __atomic_load_n(&yw, __ATOMIC_ACQUIRE);
        if (!have && g_cend && in_nfree) {
            BUFHDR *b = in_free[--in_nfree]; b->filled = 0; b->flags = FlEOS; b->ts = 0; pthread_mutex_unlock(&mu);
            enc->EmptyThisBuffer(enc, b); pthread_mutex_lock(&mu); eos_sent = 1; end_at = us() + 2000000u; continue;
        }
        if (!have || !in_nfree) { wait_ms(4); continue; }
        BUFHDR *b = in_free[--in_nfree]; pthread_mutex_unlock(&mu);
        uint64_t t = us(); const uint8_t *y = yring[k % YN]; uint8_t *d = b->buf + b->offset;
        for (int r = 0; r < MH; r++) memcpy(d + (size_t)r * e_stride, y + r * W, W);
        for (int r = 0; r < MH / 2; r++) memcpy(d + (size_t)(e_slice + r) * e_stride, y + W * MH + r * W, W);
        b->filled = e_stride * e_slice * 3u / 2u; b->flags = FlEndOfFrame; b->ts = (int64_t)yus[k % YN];
        tsq[tw++ % 64u] = yus[k % YN];
        const U32 e = enc->EmptyThisBuffer(enc, b); g_cost += us() - t; __atomic_store_n(&yr, k + 1u, __ATOMIC_RELEASE);
        pthread_mutex_lock(&mu); if (e) { e_error = 1; break; }
    }
    if (e_error) g_err = 1;
    pthread_mutex_unlock(&mu); return 0;
}
/* 4:3: the picture (stretched over the 640 columns, as the canvas holds it) squeezed into the middle 480 columns, black on both
   sides, as the goggles show it. The file is then plain square-pixel video: players that ignore the MP4's aspect box (many do)
   showed it stretched to 16:9. */
#define PB 80                                  /* (640 - 480) / 2 */
static void squeeze(uint8_t *dst, const uint8_t *px)
{
    /* every 4 source pixels to 3: (3 s0 + s1) / 4, (s1 + s2) / 2, (s2 + 3 s3) / 4, per byte (rounded halving adds). vld4q_u32 puts
       pixel 4k + j of 16 into val[j], so one load gives four groups at once and vst3q_u32 writes their 12 pixels back in order */
    for (int y = 0; y < H; y++) {
        const uint32_t *a = (const uint32_t *)(px + (size_t)y * W * 4); uint32_t *d = (uint32_t *)(dst + (size_t)y * W * 4);
        memset(d, 0, PB * 4); memset(d + PB + 480, 0, PB * 4); d += PB;
        for (int x = 0; x < W; x += 16, a += 16, d += 12) {
            const uint32x4x4_t v = vld4q_u32(a);
            const uint8x16_t s0 = vreinterpretq_u8_u32(v.val[0]), s1 = vreinterpretq_u8_u32(v.val[1]), s2 = vreinterpretq_u8_u32(v.val[2]), s3 = vreinterpretq_u8_u32(v.val[3]);
            uint32x4x3_t o;
            o.val[0] = vreinterpretq_u32_u8(vrhaddq_u8(s0, vrhaddq_u8(s0, s1)));
            o.val[1] = vreinterpretq_u32_u8(vrhaddq_u8(s1, s2));
            o.val[2] = vreinterpretq_u32_u8(vrhaddq_u8(s3, vrhaddq_u8(s2, s3)));
            vst3q_u32(d, o);
        }
    }
}
static int take(const uint8_t *px, uint64_t t)
{
    if (yw - __atomic_load_n(&yr, __ATOMIC_ACQUIRE) >= YN || tw - tr >= 60u) return -1;
    static uint8_t sq[W * H * 4];
    uint64_t c = us(); if (!g_wide) { squeeze(sq, px); px = sq; } convert(yring[yw % YN], px); g_cost += us() - c; yus[yw % YN] = t; __atomic_store_n(&yw, yw + 1u, __ATOMIC_RELEASE); return 0;
}
static int begin(const char *path, int wide)
{
    if (enc_open()) return -1;
    if ((g_fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0664)) < 0) { enc_close(); return -1; }
    qw = qr = qat = yw = yr = g_drop = tw = tr = 0; g_err = g_end = g_cend = 0; g_maxw = g_cost = g_bytes = g_dur = 0; g_nsps = g_npps = 0; g_wide = wide;
    if (pthread_create(&g_th, 0, writer, 0)) { close(g_fd); g_fd = -1; enc_close(); return -1; }
    if (pthread_create(&g_tc, 0, feeder, 0)) { g_end = 1; pthread_join(g_th, 0); close(g_fd); g_fd = -1; enc_close(); return -1; }
    return 0;
}
/* the plain moov: the header's boxes again (built anew: SPS and PPS are still here), with the sample table filled in */
static int mp4_plain(void)
{
    if (x_bad || !x_ns || g_pos > 0xfff00000ull) return -1;               /* 32-bit offsets: a part ends long before (MAX_PART) */
    const size_t room = 4096u + (size_t)x_ns * 12u + (size_t)x_nkey * 4u + (size_t)x_nc * 16u; uint8_t *m = malloc(room); if (!m) return -1;
    mp4_head(0); const uint8_t *h = box + at_moov; uint32_t hn = (uint32_t)(bp - h);       /* the old header: its boxes are copied by name */
    #define OLD(name, var) const uint8_t *var = 0; for (uint32_t i = 4; i + 4u <= hn; i++) if (!memcmp(h + i, name, 4)) { var = h + i - 4; break; }
    #define LEN(v) (((uint32_t)(v)[0] << 24) | ((uint32_t)(v)[1] << 16) | ((uint32_t)(v)[2] << 8) | (v)[3])
    OLD("mvhd", mvhd) OLD("tkhd", tkhd) OLD("mdhd", mdhd) OLD("hdlr", hdlr) OLD("vmhd", vmhd) OLD("dinf", dinf) OLD("stsd", stsd)
    if (!mvhd || !tkhd || !mdhd || !hdlr || !vmhd || !dinf || !stsd) { free(m); return -1; }
    const uint32_t d = g_dur > 0xffffffffull ? 0xffffffffu : (uint32_t)g_dur;
    bp = m; uint8_t *a = open_("moov"), *b, *c, *e, *f, *g, *q;
    q = bp; put(mvhd, (int)LEN(mvhd)); bp = q + 24; u32_(d); bp = q + LEN(mvhd);
    b = open_("trak"); q = bp; put(tkhd, (int)LEN(tkhd)); bp = q + 28; u32_(d); bp = q + LEN(tkhd);
    c = open_("mdia"); q = bp; put(mdhd, (int)LEN(mdhd)); bp = q + 24; u32_(d); bp = q + LEN(mdhd); put(hdlr, (int)LEN(hdlr));
    e = open_("minf"); put(vmhd, (int)LEN(vmhd)); put(dinf, (int)LEN(dinf));
    f = open_("stbl"); put(stsd, (int)LEN(stsd));
    g = open_("stts"); u32_(0); uint8_t *cnt = bp; u32_(0); uint32_t runs = 0;
    for (uint32_t i = 0; i < x_ns;) { uint32_t k = i + 1u; while (k < x_ns && x_s[k].dur == x_s[i].dur) k++; u32_(k - i); u32_(x_s[i].dur); runs++; i = k; }
    q = bp; bp = cnt; u32_(runs); bp = q; close_(g);
    g = open_("stss"); u32_(0); u32_(x_nkey); for (uint32_t i = 0; i < x_nkey; i++) u32_(x_key[i]); close_(g);
    g = open_("stsc"); u32_(0); cnt = bp; u32_(0); runs = 0;
    for (uint32_t i = 0; i < x_nc; i++) if (!i || x_c[i].n != x_c[i - 1u].n) { u32_(i + 1u); u32_(x_c[i].n); u32_(1); runs++; }
    q = bp; bp = cnt; u32_(runs); bp = q; close_(g);
    g = open_("stsz"); u32_(0); u32_(0); u32_(x_ns); for (uint32_t i = 0; i < x_ns; i++) u32_(x_s[i].size); close_(g);
    g = open_("stco"); u32_(0); u32_(x_nc); for (uint32_t i = 0; i < x_nc; i++) u32_((uint32_t)x_c[i].data); close_(g);
    close_(f); close_(e); close_(c); close_(b); close_(a);
    int bad = (size_t)(bp - m) > room || pwrite(g_fd, m, (size_t)(bp - m), (off_t)g_pos) != (ssize_t)(bp - m) || fdatasync(g_fd); free(m);
    if (bad) { if (ftruncate(g_fd, (off_t)g_pos)) {} return -1; }         /* as it was: pieces, which every other player reads */
    for (uint32_t i = 0; i < x_nc && !bad; i++) bad = pwrite(g_fd, "free", 4, (off_t)x_c[i].moof + 4) != 4;       /* only now: until here the file was whole as pieces */
    if (!bad) bad = pwrite(g_fd, "free", 4, (off_t)at_moov + 4) != 4;
    return bad ? -1 : 0;
}
static void finish(const char *path)
{
    g_cend = 1; pthread_join(g_tc, 0); g_end = 1; pthread_join(g_th, 0); enc_close();
    if (g_bytes) {                           /* the length, for players that read it from the header only (DJI's album shows 0:00 without it) */
        const uint32_t d = g_dur > 0xffffffffull ? 0xffffffffu : (uint32_t)g_dur; const uint8_t v[4] = { (uint8_t)(d >> 24), (uint8_t)(d >> 16), (uint8_t)(d >> 8), (uint8_t)d };
        for (int i = 0; i < 3; i++) if (pwrite(g_fd, v, 4, at_dur[i]) != 4) break;
        if (!g_err && mp4_plain()) fprintf(stderr, "%s: no plain index, left as pieces\n", path);
    }
    x_ns = x_nkey = x_nc = 0; x_bad = 0;
    fsync(g_fd); close(g_fd); g_fd = -1;
    if (!g_bytes) unlink(path);                /* nothing was recorded: no empty file in the album */
}

static void status(const char *s)
{
    static char was[300]; static uint64_t at; const uint64_t t = us();        /* again every second: naco_view_g2 ignores a report older than 3 s */
    if (!strcmp(was, s) && t - at < 1000000u) return; snprintf(was, sizeof was, "%s", s); at = t;
    int f = open(STATUS ".new", O_WRONLY | O_CREAT | O_TRUNC, 0644); if (f < 0) return; if (write(f, s, strlen(s)) > 0) rename(STATUS ".new", STATUS); close(f);
}
static int card(char *dir, size_t n)       /* the mounted SD card's DCIM folder, where DJI's album looks */
{
    FILE *m = fopen("/proc/mounts", "r"); char l[512], p[200]; int ok = 0; if (!m) return 0;
    while (!ok && fgets(l, sizeof l, m)) if (sscanf(l, "%*s %199s", p) == 1 && !strncmp(p, "/mnt/media_rw/sdcard", 20)) {      /* not "emulated", the small memory inside */ snprintf(dir, n, "%s/DCIM", p); ok = 1; }
    if (ok) { mkdir(dir, 0775); size_t k = strlen(dir); snprintf(dir + k, n - k, "/100MEDIA"); }      /* the G2 album lists only DCIM/100MEDIA/DJI_NNNN.* */
    fclose(m); if (ok) mkdir(dir, 0775); return ok;
}
static uint64_t room(const char *dir) { struct statvfs v; return statvfs(dir, &v) ? 0 : (uint64_t)v.f_bavail * v.f_frsize; }
static void new_name(char *path, size_t n, const char *dir)     /* DJI_NNNN.MP4: the number after the highest in the folder, whatever its ending (DJI's are .MOV) */
{
    int max = 0, k; struct dirent *e; DIR *dd = opendir(dir);
    if (dd) { while ((e = readdir(dd))) if (sscanf(e->d_name, "DJI_%4d.", &k) == 1 && k > max) max = k; closedir(dd); }
    snprintf(path, n, "%s/DJI_%04d.MP4", dir, max % 9999 + 1);
}
static int wide(void) { char b[8] = ""; FILE *f = fopen(ODIR "/naco-aspect", "r"); if (f) { if (!fgets(b, sizeof b, f)) b[0] = 0; fclose(f); } return b[0] == '1' && b[1] == '6'; }        /* "16:9" or "4:3" (naco_view_g2) */
/* the live picture from the receiver's socket (g2_live --canvas mem), or -1 */
static int live_fd(void)
{
    int s = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0); if (s < 0) return -1;
    struct sockaddr_un a = { .sun_family = AF_UNIX }; memcpy(a.sun_path + 1, LIVE_SOCK, sizeof LIVE_SOCK - 1);
    struct timeval lim = { 1, 0 }; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &lim, sizeof lim);
    int fd = -1; char byte; struct iovec io = { &byte, 1 }; union { struct cmsghdr h; char room[CMSG_SPACE(sizeof(int))]; } c;
    struct msghdr m = { .msg_iov = &io, .msg_iovlen = 1, .msg_control = &c, .msg_controllen = sizeof c };
    if (!connect(s, (struct sockaddr *)&a, (socklen_t)(offsetof(struct sockaddr_un, sun_path) + 1 + sizeof LIVE_SOCK - 1)) && recvmsg(s, &m, MSG_CMSG_CLOEXEC) == 1) {
        struct cmsghdr *h = CMSG_FIRSTHDR(&m); if (h && h->cmsg_level == SOL_SOCKET && h->cmsg_type == SCM_RIGHTS) memcpy(&fd, CMSG_DATA(h), sizeof fd);
    }
    close(s); return fd;
}
static void onsig(int s) { (void)s; g_stop = 1; }
static void report(const char *path, uint32_t n, double secs, uint32_t drop)
{
    fprintf(stderr, "%s: %u pictures in %.1f s, %u dropped, %.1f ms each, %.1f MB, longest write %.0f ms%s\n", path, n, secs, drop + g_drop, n ? (double)g_cost / 1000.0 / n : 0,
            (double)g_bytes / 1e6, (double)g_maxw / 1000.0, g_err ? ", ERROR" : "");
}

int main(int ac, char **av)
{
    qb = mmap(0, QB, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); if (qb == MAP_FAILED) return 1;
    if (ac == 4 && !strcmp(av[1], "-t")) {
        static uint8_t px[W * H * 4]; FILE *f = fopen(av[2], "rb"); if (!f || begin(av[3], 0)) return 1;
        uint64_t t = 0, t0 = us(); uint32_t n = 0, drop = 0; while (fread(px, 1, sizeof px, f) == sizeof px) { while (take(px, t)) { if (g_err) break; usleep(1000); } t += 33367; n++; }
        finish(av[3]); report(av[3], n, (double)(us() - t0) / 1e6, drop); return g_err;
    }
    signal(SIGHUP, SIG_IGN); signal(SIGTERM, onsig); signal(SIGINT, onsig);
    const uint8_t *m = 0; const live_hdr_t *h = 0; char dir[220], path[260], st[300]; int rec = 0, odd = 0, seen = 1; uint32_t s = 0, n = 0, drop = 0, py = 0; uint64_t on = 0, live = 0, t0 = 0, chk = 0, fail = 0, asked = 0;
    while (!g_stop) {
        uint64_t t = us();
        if (h && !rec && (uint32_t)(t / 1000u) - h->beat_ms > 3000u && t - asked > 2000000u) { munmap((void *)m, LIVE_BYTES); m = 0; h = 0; }   /* receiver gone or new: its memory is another one */
        if (!h) {
            asked = t; int f = live_fd(); if (f >= 0) { m = mmap(0, LIVE_BYTES, PROT_READ, MAP_SHARED, f, 0); close(f); if (m != MAP_FAILED) h = (const live_hdr_t *)m; else m = 0; }
            if (!h) { status(access(SWITCH, F_OK) ? "off" : "wait"); usleep(500000); continue; }
            s = h->seq;
        }
        const int video = h->magic == LIVE_CMAGIC && (uint32_t)(t / 1000u) - h->beat_ms < 1000u && h->video_live;
        if (video) { if (!on) on = t; live = t; } else if (t - live > 1000000u) on = 0;
        if (t - chk > 500000u) {
            chk = t; const int want = access(SWITCH, F_OK) == 0;
            if (rec && (!want || g_err || t - live > 10000000u || t - t0 > MAX_PART * 1000000ull || room(dir) < KEEP_FREE)) { finish(path); report(path, n, (double)(t - t0) / 1e6, drop); rec = 0; }
            if (!rec) {
                if (!want) status("off"); else if (!card(dir, sizeof dir)) status("no card"); else if (room(dir) < KEEP_FREE + 50000000u) status("full");
                else if (fail && t - fail < 10000000u) status("error");           /* the encoder would not start: try again in 10 s */
                else if (on && t - on > 1000000u) {
                    new_name(path, sizeof path, dir);
                    if (begin(path, wide())) { status("error"); fail = t; } else { rec = 1; n = drop = 0; t0 = t; s = h->seq; fail = 0; }
                } else status("wait");
            }
            if (rec) { snprintf(st, sizeof st, "rec %u %s", (unsigned)((t - t0) / 1000000u), path); status(st); }
        }
        if (!rec) { usleep(200000); continue; }
        int grab = 0; uint32_t now = h->seq; if (now - s > LIVE_EV / 2u) s = now - 1u;
        while (s != now) {                 /* a field is complete with its last band, or at the latest when the next one begins */
            s++; const uint32_t y0 = h->ev[s % LIVE_EV].y0, y1 = h->ev[s % LIVE_EV].y1;
            if (y0 < py && !seen) { if (++odd & 1) grab = 1; } if (y0 < py) seen = 0;
            if (y1 >= 350u && !seen) { seen = 1; if (++odd & 1) grab = 1; }
            py = y0;
        }
        if (!grab) { usleep(2000); continue; }
        if (take(m + LIVE_PX_OFF, t)) drop++; n++;
    }
    if (rec) { finish(path); report(path, n, (double)(us() - t0) / 1e6, drop); }
    status("off"); return 0;
}
