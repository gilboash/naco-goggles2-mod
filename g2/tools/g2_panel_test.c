/* The Goggles 2 panel at 59.94 Hz for a few seconds, then DJI's own mode again: does it take the rate, and does it come back?
 *   g2_panel_test            only reads: mode, timing record, measured rate
 *   g2_panel_test SECS       also sets 59.94 Hz for SECS (1..15)       License: MIT.
 * A child process puts the panel back if this one dies or hangs; a restart of the goggles does so in any case.
 * Build: aarch64-linux-android28-clang -O2 -o g2_panel_test g2_panel_test.c -ldl */
#include <dlfcn.h>
#include <math.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#define LOG(...) do { printf(__VA_ARGS__); putchar('\n'); fflush(stdout); } while (0)
typedef struct { const char *name; void *attach, *detach, *rsv; } dev_entry;
static struct { void *dev, *disp; } D;
static volatile sig_atomic_t g_stop;
static long us_now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000000L + t.tv_nsec / 1000; }
#pragma clang diagnostic ignored "-Wunused-function"
#include "../naco/naco_pace_g2.h"
static void crash(int s) { timing_restore(); signal(s, SIG_DFL); raise(s); }
static void rate(const char *n) { h_wait(D.disp); long a = us_now(), l = a, mx = 0; int k = 0; for (; k < 120; k++) { if (h_wait(D.disp)) break; long b = us_now(); if (b - l > mx) mx = b - l; l = b; } if (k) LOG("%s: %.3f Hz over %d refreshes, longest %ld us", n, k * 1e6 / (l - a), k, mx); else LOG("%s: no vsync", n); }
static void *open_panel(void)
{
    void *L = dlopen("libduml_hal.so", RTLD_NOW | RTLD_GLOBAL); if (!L) { LOG("%s", dlerror()); return 0; }
    int (*init)(dev_entry *) = dlsym(L, "duss_hal_initialize"), (*dopen)(const char *, void *, void **) = dlsym(L, "duss_hal_device_open"), (*dis)(void *, void **, int) = dlsym(L, "duss_hal_display_open");
    static dev_entry tab[2]; tab[0] = (dev_entry){ "/dev/dji_display", dlsym(L, "duss_hal_attach_disp"), dlsym(L, "duss_hal_detach_disp"), 0 }; uint32_t zero = 0;
    if (!init || !dopen || !dis || init(tab) || dopen("/dev/dji_display", &zero, &D.dev) || dis(D.dev, &D.disp, 0)) { LOG("display not available"); return 0; }
    return L;
}
int main(int c, char **v)
{
    int secs = c > 1 ? atoi(v[1]) : 0; if (secs < 0 || secs > 15) return 2;
    if (secs) {      /* the guard: opens the display itself, so it does not depend on this process */
        int p[2]; if (pipe(p)) return 1; pid_t g = fork(); if (g < 0) return 1;
        if (!g) { close(p[1]); setsid(); signal(SIGHUP, SIG_IGN); signal(SIGINT, SIG_IGN); alarm(secs + 20); char b; fd_set f; FD_ZERO(&f); FD_SET(p[0], &f); struct timeval t = { secs + 8, 0 };
            int ok = select(p[0] + 1, &f, 0, 0, &t) == 1 && read(p[0], &b, 1) == 1; if (ok) _exit(0);
            void *L = open_panel(); if (L && !timing_open(L)) { uint32_t m[64] = { 0 }; if (!h_tget(D.disp, m) && m[0] == MODE_OWN) { T.timing_ours = 1; timing_restore(); } } _exit(1); }
        close(p[0]);
        signal(SIGSEGV, crash); signal(SIGBUS, crash); signal(SIGABRT, crash); signal(SIGTERM, crash); signal(SIGINT, crash); signal(SIGHUP, crash); signal(SIGPIPE, SIG_IGN);
        void *L = open_panel(); if (!L || timing_open(L)) { (void)!write(p[1], "x", 1); _exit(1); }
        rate("before");
        if (timing(H_NTSC, V_NTSC)) LOG("59.94 Hz refused"); else { uint32_t m[64] = { 0 }; h_tget(D.disp, m); LOG("set 59.94 Hz, mode reads %u", m[0]); usleep(200000); rate("at 59.94"); usleep((useconds_t)secs * 1000000u > 2200000u ? (useconds_t)secs * 1000000u - 2200000u : 0); }
        timing_restore(); usleep(300000); rate("after"); { uint32_t m[64] = { 0 }; h_tget(D.disp, m); LOG("mode reads %u", m[0]); }
        (void)!write(p[1], "x", 1); _exit(0);
    }
    void *L = open_panel(); if (!L) _exit(1); int r = timing_open(L); rate("now"); _exit(r ? 1 : 0);
}
