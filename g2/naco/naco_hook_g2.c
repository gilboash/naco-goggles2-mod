/* naco_hook_g2.c - resident touchpad listener for the Goggles 2, loaded by LD_PRELOAD into the UI process (dji_glasses).
 *
 * Why interposition and not an inline hook: under G2's enforcing SELinux the dji_glasses domain has neither execmem nor
 * execmod on /system libraries, so the OpenDJI/G3 inline hook of libew_gls.so (which needs writable+executable code pages)
 * is denied here - it only worked on G3 because G3 runs permissive. dji_glasses instead holds /dev/input/event7 (the
 * touchpad) open and reads it, and it imports libc read/__read_chk. We interpose those by ordinary dynamic-linker
 * precedence (no code patching, no execmem) and watch the evdev stream. The gesture engine is g2/naco/touch_g2.h; the
 * 3-second hold (TG_HOLD) is the launch gesture, matching the stock naco arm gesture.
 *
 * The touchpad can fall silent while a finger is held still, so a ticker thread calls tg_tick on a monotonic clock; the
 * interposer and the ticker share one tg_t under a mutex, both timing in CLOCK_MONOTONIC microseconds.
 *
 * On the hold we drop a trigger file ($DIR/launch). The dji_glasses domain can set dji-dot and ctl-dot properties but
 * cannot open the radio USB, so the privileged radio bring-up is driven elsewhere off this trigger (see
 * g2/docs/G2-FINDINGS.md). In RE mode (NACO_HOOK_RE=1) nothing is launched; it only logs the event stream and the gesture.
 *
 * License: MIT.
 */
#define _GNU_SOURCE
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <time.h>
#include <pthread.h>
#include <dlfcn.h>
#include <sys/types.h>
#include "touch_g2.h"

#define DIR "/data/local/tmp/naco"
#define LOG DIR "/hook.log"
#define TRIGGER DIR "/launch"
#define TOUCH_DEV "/input/event7"       /* the cyttsp5 touchpad */

/* evdev record as the kernel delivers it on this 64-bit build: struct timeval{long,long}=16B, then type,code,value. */
struct ievent { long sec, usec; uint16_t type, code; int32_t value; };

static tg_t g_tg;
static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
static int g_re;                         /* RE mode: log only, launch nothing */
static volatile int g_finger_down;       /* a finger is currently down (ticker runs the hold clock then) */
static volatile int g_fired;             /* latched after one launch, cleared when all fingers lift */
static int8_t g_kind[4096];              /* fd -> -1 unknown, 0 other, 1 touchpad */

static long now_us(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000000L + t.tv_nsec / 1000; }

static void lg(const char *fmt, ...)
{
    va_list ap; FILE *f = fopen(LOG, "a"); if (!f) return;
    fprintf(f, "%ld ", now_us() / 1000);
    va_start(ap, fmt); vfprintf(f, fmt, ap); va_end(ap); fputc('\n', f); fclose(f);
}

static int fd_is_touch(int fd)
{
    if (fd < 0 || fd >= 4096) return 0;
    if (g_kind[fd] < 0) {
        char p[64], t[256]; snprintf(p, sizeof p, "/proc/self/fd/%d", fd);
        ssize_t r = readlink(p, t, sizeof t - 1);
        if (r <= 0) return 0;            /* leave unknown: pipes/sockets answer here too, retry next time */
        t[r] = 0;
        g_kind[fd] = strstr(t, TOUCH_DEV) ? 1 : 0;
        if (g_kind[fd] == 1) lg("touchpad fd %d = %s", fd, t);
    }
    return g_kind[fd] == 1;
}

static void do_launch(void)
{
    g_fired = 1;
    lg("GESTURE: 3s hold -> launch");
    if (g_re) return;
    int fd = open(TRIGGER, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) { (void)!write(fd, "1\n", 2); close(fd); }
    /* dji_glasses may set dji.* props; a privileged watcher off $TRIGGER does the USB bring-up. */
}

/* feed one read's worth of records to the gesture engine */
static void feed_batch(const struct ievent *ev, size_t n)
{
    long t = now_us();
    pthread_mutex_lock(&g_mu);
    for (size_t i = 0; i < n; i++) {
        if (g_re && ev[i].type != 0) lg("  ev type=%u code=%u val=%d", ev[i].type, ev[i].code, ev[i].value);
        int r = tg_feed(&g_tg, ev[i].type, ev[i].code, ev[i].value, t);
        if (ev[i].type == EV_SYN && ev[i].code == SYN_REPORT) g_finger_down = g_tg.n > 0;
        if (r == TG_HOLD && !g_fired) do_launch();
        else if (g_re && r) lg("  gesture=%d", r);
    }
    if (!g_finger_down) g_fired = 0;     /* re-arm once all fingers are up */
    pthread_mutex_unlock(&g_mu);
}

static void observe(int fd, const void *buf, ssize_t n)
{
    if (n < (ssize_t)sizeof(struct ievent) || !fd_is_touch(fd)) return;
    feed_batch((const struct ievent *)buf, (size_t)n / sizeof(struct ievent));
}

/* ---- interposed libc entry points (resolved past us with RTLD_NEXT) ---- */
typedef ssize_t (*read_fn)(int, void *, size_t);
typedef ssize_t (*readchk_fn)(int, void *, size_t, size_t);

ssize_t read(int fd, void *buf, size_t n)
{
    static read_fn real;
    if (!real) real = (read_fn)dlsym(RTLD_NEXT, "read");
    ssize_t r = real(fd, buf, n);
    if (r > 0) observe(fd, buf, r);
    return r;
}

ssize_t __read_chk(int fd, void *buf, size_t n, size_t buflen)
{
    static readchk_fn real;
    if (!real) real = (readchk_fn)dlsym(RTLD_NEXT, "__read_chk");
    ssize_t r = real(fd, buf, n, buflen);
    if (r > 0) observe(fd, buf, r);
    return r;
}

static void *ticker(void *u)
{
    (void)u;
    for (;;) {
        usleep(100 * 1000);
        if (!g_finger_down || g_fired) continue;
        pthread_mutex_lock(&g_mu);
        if (tg_tick(&g_tg, now_us()) == TG_HOLD && !g_fired) do_launch();
        pthread_mutex_unlock(&g_mu);
    }
    return NULL;
}

__attribute__((constructor)) static void ctor(void)
{
    const char *re = getenv("NACO_HOOK_RE"); g_re = re && re[0] == '1';
    memset(g_kind, -1, sizeof g_kind);
    tg_init(&g_tg);
    lg("listener up: pid=%d re=%d (interposing read/__read_chk on %s)", getpid(), g_re, TOUCH_DEV);
    pthread_t th; if (pthread_create(&th, NULL, ticker, NULL)) lg("ticker thread failed");
}
