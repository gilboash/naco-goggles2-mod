/* g2_view.c - Goggles 2: the live canvas (decoder/live_canvas.h, written by g2_live) on the VIDEO0 plane, 3x enlarged.
 * One 1920x1080 buffer that the panel keeps reading: every new band is drawn straight into it (lowest delay, least work).
 * Display calls as in g2/tools/g2_plane_test.c (frame record filled by DJI's libduml_fb.so; that way and the format as in
 * OpenDJI mods/g2-video0, MIT, (c) 2026 LAP87). License: GPL-3.0, as g2_live.
 * usage: g2_view CANVAS SECS [PRIO [MARK]]
 * The frame is pushed again after new bands, at most once per 8 ms. MARK 1 (test): a square, red at first; SIGUSR1: green, still
 * pushed; SIGUSR1 again: blue, drawn into the buffer but no longer pushed.     SECS 0: until stopped (SIGTERM). The plane is released at the end. */
#include <arm_neon.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "../../../decoder/live_canvas.h"
#define FMT 20014u
typedef struct { const char *name; void *attach, *detach, *rsv; } dev_entry;
typedef struct __attribute__((packed)) { uint8_t enable, global_alpha, pre_blend, pad0; uint32_t alpha; uint8_t alg, order, pad1[2]; uint32_t pos; int32_t x, y; } blend_cfg;
static volatile sig_atomic_t stop, phase; static void on_sig(int s) { (void)s; stop = 1; } static void on_usr(int s) { (void)s; phase++; }
static int on_back(void *i, int8_t p, void *f, void *u) { (void)i; (void)p; (void)f; (void)u; return 0; }
static uint64_t us(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)t.tv_sec * 1000000u + (uint64_t)t.tv_nsec / 1000u; }
static void rows3(uint8_t *va, uint32_t st, const uint32_t *px, int y0, int y1)
{
    const uint32x4_t op = vdupq_n_u32(0xff000000u);
    for (int y = y0; y < y1; y++) for (int k = 0; k < 3; k++) {
        uint32_t *d = (uint32_t *)(void *)(va + (size_t)(y * 3 + k) * st); const uint32_t *q = px + y * 640;
        for (int x = 0; x < 640; x += 4, d += 12) {
            uint32x4_t a = vorrq_u32(vld1q_u32(q + x), op), b0 = vdupq_laneq_u32(a, 0), b1 = vdupq_laneq_u32(a, 1), b2 = vdupq_laneq_u32(a, 2), b3 = vdupq_laneq_u32(a, 3);
            vst1q_u32(d, vextq_u32(b0, b1, 1)); vst1q_u32(d + 4, vextq_u32(b1, b2, 2)); vst1q_u32(d + 8, vextq_u32(b2, b3, 3));
        }
    }
}
int main(int c, char **v)
{
    setvbuf(stdout, 0, _IONBF, 0);
    if (c < 3) { printf("usage: g2_view CANVAS SECS [PRIO]\n"); return 1; }
    int secs = atoi(v[2]), pr = c > 3 ? atoi(v[3]) : 0, mark = c > 4 && atoi(v[4]), bad = 1;
    signal(SIGTERM, on_sig); signal(SIGINT, on_sig); signal(SIGHUP, on_sig); signal(SIGUSR1, on_usr);
    int fd = open(v[1], O_RDONLY); struct stat sb; if (fd < 0 || fstat(fd, &sb) || sb.st_size < (off_t)LIVE_BYTES) { printf("no canvas\n"); return 1; }
    const live_hdr_t *lc = mmap(0, LIVE_BYTES, PROT_READ, MAP_SHARED, fd, 0); close(fd);
    if (lc == MAP_FAILED || lc->magic != LIVE_CMAGIC || lc->w != 640 || lc->h != 360) { printf("not a live canvas\n"); return 1; }
    const uint32_t *px = (const uint32_t *)(const void *)((const char *)lc + LIVE_PX_OFF);
    void *L = dlopen("libduml_hal.so", RTLD_NOW | RTLD_GLOBAL), *F = L ? dlopen("libduml_fb.so", RTLD_NOW | RTLD_GLOBAL) : 0;
    if (!L || !F) { printf("dlopen: %s\n", dlerror()); return 1; }
#define S(l, r, n, a) r (*n) a = (r (*) a)dlsym(l, #n); if (!n) { printf("missing %s\n", #n); return 1; }
    S(L, int, duss_hal_initialize, (dev_entry *)) S(L, int, duss_hal_device_open, (const char *, void *, void **)) S(L, int, duss_hal_device_close, (void *))
    S(L, int, duss_hal_display_open, (void *, void **, int)) S(L, int, duss_hal_display_close, (void *, void **))
    S(L, int, duss_hal_display_aquire_plane, (void *, uint8_t, int8_t *)) S(L, int, duss_hal_display_release_plane, (void *, int8_t))
    S(L, int, duss_hal_display_register_frame_cycle_callback, (void *, int8_t, void *, void *)) S(L, int, duss_hal_display_push_frame, (void *, int8_t, void *))
    S(L, int, duss_hal_display_plane_blending_set, (void *, int8_t, void *))
    S(F, int, fb_mem_init, (void)) S(F, void *, fb_mem_alloc_with_info, (void *, uint32_t, uint32_t, uint32_t, int, int, uint32_t, void *)) S(F, int, fb_mem_free, (void *))
    static dev_entry tab[2]; tab[0] = (dev_entry){ "/dev/dji_display", dlsym(L, "duss_hal_attach_disp"), dlsym(L, "duss_hal_detach_disp"), 0 };
    if (duss_hal_initialize(tab) || fb_mem_init()) { printf("init failed\n"); return 1; }
    static uint32_t fr[128]; uint8_t *va = fb_mem_alloc_with_info(0, 1920, 1080, FMT, 1, 1, 0, fr); void *dev = 0, *disp = 0; uint32_t zero = 0, st = fr[16]; int8_t plane = 4;
    if (!va) { printf("no memory\n"); return 1; }
    if (fr[10] != FMT || fr[14] != 1920 || fr[15] != 1080 || st < 7680 || fr[32] != 1) { printf("record is not as expected\n"); goto out; }
    uint32_t seen = lc->seq; rows3(va, st, px, 0, 360);
    if (duss_hal_device_open("/dev/dji_display", &zero, &dev) || duss_hal_display_open(dev, &disp, 0)) { printf("no display\n"); goto out; }
    if (duss_hal_display_aquire_plane(disp, 6, &plane) || plane != 4) { printf("VIDEO0 not free\n"); goto out; }
    blend_cfg b = { .enable = 1, .global_alpha = 1, .alpha = 255 };
    if (duss_hal_display_plane_blending_set(disp, plane, &b) || duss_hal_display_register_frame_cycle_callback(disp, plane, (void *)on_back, 0) || duss_hal_display_push_frame(disp, plane, fr)) { printf("cannot show\n"); goto rel; }
    if (pr > 0) { struct sched_param q = { .sched_priority = pr }; if (pthread_setschedparam(pthread_self(), SCHED_FIFO, &q)) printf("no real-time priority\n"); }
    printf("[g2_view] on\n"); bad = 0;
    uint64_t t0 = us(), tw = t0, busy = 0, lat = 0, lmax = 0; uint32_t bands = 0, full = 0, pushes = 0, perr = 0; uint64_t tp = 0; int dirty = 0;
    while (!stop && (!secs || us() - t0 < (uint64_t)secs * 1000000u)) {
        uint32_t s = lc->seq; uint64_t t = us();
        if (s == seen) usleep(1000);
        else {
            __sync_synchronize();
            if (s - seen > LIVE_EV / 2u) { rows3(va, st, px, 0, 360); full++; }
            else for (uint32_t q = seen + 1u; q - 1u != s; q++) {
                int y0 = lc->ev[q % LIVE_EV].y0, y1 = lc->ev[q % LIVE_EV].y1; if (y1 > 360) y1 = 360;
                if (y0 < y1) rows3(va, st, px, y0, y1);
                uint32_t d = (uint32_t)us() - lc->ev[q % LIVE_EV].t_us; if (d < 1000000u) { lat += d; if (d > lmax) lmax = d; } bands++;
            }
            seen = s; dirty = 1; busy += us() - t;
        }
        if (dirty && us() - tp >= 8000u) {
            if (mark) { static const uint32_t col[3] = { 0xffff0000u, 0xff00ff00u, 0xff0000ffu }; uint32_t m = col[phase > 2 ? 2 : phase]; for (int y = 480; y < 600; y++) { uint32_t *d = (uint32_t *)(void *)(va + (size_t)y * st); for (int x = 900; x < 1020; x++) d[x] = m; } }
            if (!mark || phase < 2) { if (duss_hal_display_push_frame(disp, plane, fr)) perr++; else pushes++; }
            tp = us(); dirty = 0;
        }
        if (t - tw >= 2000000u) { printf("[g2_view] phase %d pushes %u/s (errors %u) bands %u/s, whole %u, busy %.0f%%, decoded to drawn %.1f ms (worst %.1f)\n", (int)phase, pushes / 2, perr, bands / 2, full, 1e2 * (double)busy / (double)(t - tw), bands ? (double)lat / bands / 1e3 : 0, (double)lmax / 1e3); tw = t; busy = lat = lmax = 0; bands = full = pushes = 0; }
    }
rel: printf("release %d\n", duss_hal_display_release_plane(disp, plane));
out: if (disp) duss_hal_display_close(dev, &disp);
    if (dev) duss_hal_device_close(dev);
    fb_mem_free((uint8_t *)fr + 0x20); printf("[g2_view] off\n"); return bad;
}
