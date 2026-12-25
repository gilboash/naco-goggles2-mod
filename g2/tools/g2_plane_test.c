/* g2_plane_test.c - colour bars on the Goggles 2 VIDEO0 plane (fw 81.97), for a few seconds, then the plane is released.
 * Follows goggles/tools/plane_test.c (ours, G3). On G2 the frame record is different, so DJI's libduml_fb.so fills it
 * (fb_mem_alloc_with_info; that call and the ARGB8_I32 format as in OpenDJI mods/g2-video0, MIT, (c) 2026 LAP87). License: MIT.
 *   g2_plane_test probe W H                     buffers only: print the record, do not open the display
 *   g2_plane_test show W H OUTW OUTH SECS [ORDER]   OUTW 0: 1:1, else the plane's scaler enlarges
 * build: aarch64-linux-android28-clang -O2 -o g2_plane_test g2_plane_test.c -ldl */
#include <dlfcn.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#define PW 1920
#define PH 1080
#define ARGB8_I32 20014u
#define NB 2
typedef struct { const char *name; void *attach, *detach, *rsv; } dev_entry;
typedef struct __attribute__((packed)) { uint8_t enable, global_alpha, pre_blend, pad0; uint32_t alpha; uint8_t alg, order, pad1[2]; uint32_t pos; int32_t x, y; } blend_cfg;
typedef struct { uint8_t enable, vsfirst, pad[2]; uint32_t type, hsize, vsize; } scale_cfg;
static volatile sig_atomic_t stop; static void on_sig(int s) { (void)s; stop = 1; }
static void on_alarm(int s) { (void)s; static const char m[] = "stuck, giving up\n"; if (write(1, m, sizeof m - 1)) {} _exit(9); }
static volatile int back; static int on_back(void *i, int8_t p, void *f, void *u) { (void)i; (void)p; (void)f; (void)u; back++; return 0; }
static long us(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000000L + t.tv_nsec / 1000; }
static uint32_t bar(int x, int y, int w, int h)
{
    static const uint32_t c[8] = { 0xffffffff, 0xffffff00, 0xff00ffff, 0xff00ff00, 0xffff00ff, 0xffff0000, 0xff0000ff, 0xff000000 };
    if (x == 0 || y == 0 || x == w - 1 || y == h - 1) return 0xffffffff;
    if (y < h * 3 / 4) return c[x * 8 / w];
    uint32_t g = (uint32_t)(255 * x / w); return 0xff000000u | g << 16 | g << 8 | g;
}
int main(int c, char **v)
{
    setvbuf(stdout, 0, _IONBF, 0);
    int show = c > 6 && !strcmp(v[1], "show");
    if (!show && !(c == 4 && !strcmp(v[1], "probe"))) { printf("usage: probe W H | show W H OUTW OUTH SECS [ORDER]\n"); return 1; }
    int w = atoi(v[2]) & ~1, h = atoi(v[3]) & ~1, ow = show ? atoi(v[4]) : 0, oh = show ? atoi(v[5]) : 0, secs = show ? atoi(v[6]) : 0, order = c > 7 ? atoi(v[7]) : 0;
    if (w < 64 || h < 64 || w > PW || h > PH || ow < 0 || oh < 0 || ow > PW || oh > PH || secs < 0 || secs > 30) { printf("bad size or time\n"); return 1; }
    signal(SIGTERM, on_sig); signal(SIGINT, on_sig); signal(SIGHUP, on_sig); signal(SIGALRM, on_alarm); alarm((unsigned)secs + 8);
    void *L = dlopen("libduml_hal.so", RTLD_NOW | RTLD_GLOBAL), *F = L ? dlopen("libduml_fb.so", RTLD_NOW | RTLD_GLOBAL) : 0;
    if (!L || !F) { printf("dlopen: %s\n", dlerror()); return 1; }
#define S(l, r, n, a) r (*n) a = (r (*) a)dlsym(l, #n); if (!n) { printf("missing %s\n", #n); return 1; }
    S(L, int, duss_hal_initialize, (dev_entry *)) S(L, int, duss_hal_device_open, (const char *, void *, void **)) S(L, int, duss_hal_device_close, (void *))
    S(L, int, duss_hal_display_open, (void *, void **, int)) S(L, int, duss_hal_display_close, (void *, void **))
    S(L, int, duss_hal_display_aquire_plane, (void *, uint8_t, int8_t *)) S(L, int, duss_hal_display_release_plane, (void *, int8_t))
    S(L, int, duss_hal_display_register_frame_cycle_callback, (void *, int8_t, void *, void *)) S(L, int, duss_hal_display_push_frame, (void *, int8_t, void *))
    S(L, int, duss_hal_display_plane_blending_set, (void *, int8_t, void *)) S(L, int, duss_hal_display_plane_scale_set, (void *, int8_t, void *))
    S(L, int, duss_hal_display_wait_sync_signal, (void *))
    S(F, int, fb_mem_init, (void)) S(F, uint32_t, fb_pixfmt_get_id_by_name, (const char *)) S(F, void *, fb_mem_alloc_with_info, (void *, uint32_t, uint32_t, uint32_t, int, int, uint32_t, void *)) S(F, int, fb_mem_free, (void *))
    static dev_entry tab[2]; tab[0] = (dev_entry){ "/dev/dji_display", dlsym(L, "duss_hal_attach_disp"), dlsym(L, "duss_hal_detach_disp"), 0 };
    int r = duss_hal_initialize(tab); printf("init %d\n", r); if (r) return 1;
    r = fb_mem_init(); uint32_t fmt = fb_pixfmt_get_id_by_name("DUSS_PIXFMT_ARGB8_I32"); printf("memory %d, format %u\n", r, fmt);
    if (r || fmt != ARGB8_I32) return 1;
    static uint32_t fr[NB][128]; uint8_t *va[NB]; int bad = 0, nb = 0; uint32_t st = 0;
    for (; nb < NB; nb++) {
        if (!(va[nb] = fb_mem_alloc_with_info(0, (uint32_t)w, (uint32_t)h, fmt, 1, 1, 0, fr[nb]))) { printf("no memory for buffer %d\n", nb); bad = 1; break; }
        uint32_t *f = fr[nb]; st = f[16];
        if (!nb) { printf("record:"); for (int i = 8; i < 34; i++) printf(" %x", f[i]); printf("\n"); }
        if (f[10] != fmt || f[14] != (uint32_t)w || f[15] != (uint32_t)h || st < (uint32_t)w * 4 || f[32] != 1) { printf("record is not as expected\n"); bad = 1; nb++; break; }
        long t = us(); for (int y = 0; y < h; y++) { uint32_t *p = (uint32_t *)(void *)(va[nb] + (size_t)y * st); for (int x = 0; x < w; x++) p[x] = bar(x, y, w, h); }
        printf("buffer %d drawn in %.1f ms, stride %u\n", nb, (double)(us() - t) / 1e3, st);
    }
    void *dev = 0, *disp = 0; uint32_t zero = 0; int8_t plane = 4;
    if (bad || !show) goto out;
    r = duss_hal_device_open("/dev/dji_display", &zero, &dev); if (!r) r = duss_hal_display_open(dev, &disp, 0);
    printf("display %d\n", r); if (r) { bad = 1; goto out; }
    r = duss_hal_display_aquire_plane(disp, 6, &plane); printf("acquire %d plane %d\n", r, plane);
    if (r || plane != 4) { bad = 1; if (!r) duss_hal_display_release_plane(disp, plane); goto out; }
    if (ow) { scale_cfg s = { 1, 0, { 0, 0 }, 0, (uint32_t)ow, (uint32_t)oh }; printf("scale %d\n", duss_hal_display_plane_scale_set(disp, plane, &s)); }
    { int sw = ow ? ow : w, sh = ow ? oh : h; blend_cfg b = { .enable = 1, .global_alpha = 1, .alpha = 255, .order = (uint8_t)order, .x = ((PW - sw) / 2) & ~1, .y = ((PH - sh) / 2) & ~1 };
      printf("blend %d\n", duss_hal_display_plane_blending_set(disp, plane, &b)); }
    printf("callback %d\n", duss_hal_display_register_frame_cycle_callback(disp, plane, (void *)on_back, 0));
    { long t0 = us(); int n = 0, e = 0, old[NB] = { -1, -1 };
      for (; !stop && us() - t0 < secs * 1000000L; n++) {
        int k = n % NB, mx = (n * 4) % (w - 8);
        for (int y = 0; y < h; y++) { uint32_t *p = (uint32_t *)(void *)(va[k] + (size_t)y * st); if (old[k] >= 0) for (int x = old[k]; x < old[k] + 8; x++) p[x] = bar(x, y, w, h); for (int x = mx; x < mx + 8; x++) p[x] = 0xff808080; }
        old[k] = mx;
        if ((r = duss_hal_display_push_frame(disp, plane, fr[k])) && e++ < 3) printf("push %d\n", r);
        duss_hal_display_wait_sync_signal(disp);
      }
      printf("pushed %d, errors %d, returned %d, %.1f per s\n", n, e, back, n * 1e6 / (double)(us() - t0)); }
    printf("release %d\n", duss_hal_display_release_plane(disp, plane));
out:
    if (disp) printf("close %d\n", duss_hal_display_close(dev, &disp));
    if (dev) duss_hal_device_close(dev);
    for (int i = 0; i < nb; i++) if (va[i]) fb_mem_free((uint8_t *)fr[i] + 0x20);
    printf("done\n"); return bad;
}
