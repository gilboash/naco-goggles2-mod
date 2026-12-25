/* naco_touch_g2: starts NACO on the Goggles 2 from the goggles: one finger held still on the touchpad for 3 s.
 *
 * Runs beside DJI's UI (started by "naco_g2.sh arm", until disarmed or the goggles restart). It only reads the touchpad; DJI's UI
 * keeps getting every touch, and does nothing with a one-finger hold. While a NACO session exists (its lock folder) the viewer
 * handles the touches, so the same hold leaves NACO again. After n3/keys/naco_keys_n3.c.
 *   naco_touch_g2 --print [SECS]   show the gestures and where the finger went, start nothing. License: MIT. */
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "touch_g2.h"
#ifndef DIR
#define DIR "/data/local/tmp/naco"
#endif
static long us_now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000000L + t.tv_nsec / 1000; }
int main(int c, char **v)
{
    int print = c > 1 && !strcmp(v[1], "--print"); long end = print && c > 2 ? us_now() + atol(v[2]) * 1000000L : 0, quiet = 0;
    static const char *const names[] = { "", "tap", "two-finger tap", "swipe x-", "swipe x+", "swipe y-", "swipe y+", "hold" };
    setvbuf(stdout, 0, _IOLBF, 0); signal(SIGCHLD, SIG_IGN);
    int fd = open("/dev/input/event7", O_RDONLY | O_CLOEXEC), m = CLOCK_MONOTONIC; char nm[64] = "";
    if (fd < 0 || ioctl(fd, EVIOCGNAME(sizeof nm - 1), nm) < 0 || strcmp(nm, "cyttsp5_mt")) { printf("no touchpad (%s): %s\n", nm, strerror(errno)); return 1; }
    ioctl(fd, EVIOCSCLOCKID, &m);
    printf("%s\n", print ? "watching" : "armed: hold one finger still for 3 s to start NACO");
    tg_t g; tg_init(&g); struct pollfd pf = { fd, POLLIN, 0 };
    while (!end || us_now() < end) {
        int r = poll(&pf, 1, g.n ? 50 : end ? 500 : -1), ev; struct input_event e[32]; ssize_t n = r > 0 ? read(fd, e, sizeof e) : 0;
        if ((r < 0 || n < 0) && errno != EINTR) { printf("touchpad lost: %s\n", strerror(errno)); return 1; }
        int k = n > 0 ? (int)(n / (ssize_t)sizeof *e) : 0;
        for (int i = 0; i <= k; i++) {
            ev = i < k ? tg_feed(&g, e[i].type, e[i].code, e[i].value, (long)e[i].time.tv_sec * 1000000L + e[i].time.tv_usec) : tg_tick(&g, us_now());
            if (!ev) continue;
            if (print) { printf("%s, from %d,%d to %d,%d\n", names[ev], g.x0, g.y0, g.x[g.first], g.y[g.first]); continue; }
            struct stat st; if (ev != TG_HOLD || !stat(DIR "/naco.lock", &st) || us_now() < quiet) continue;
            quiet = us_now() + 5000000L; printf("held 3 s: starting NACO\n");
            if (fork() == 0) {
                setsid(); signal(SIGCHLD, SIG_DFL);
                int o = open("/dev/null", O_RDWR); if (o >= 0) { dup2(o, 0); dup2(o, 1); dup2(o, 2); if (o > 2) close(o); }
                execl("/system/bin/sh", "sh", DIR "/naco_g2.sh", "start", (char *)0); _exit(127);
            }
        }
    }
    return 0;
}
