/* NACO G2 boot watcher (MIT, this repo). The Goggles 2 port of goggles/boot/keywatch.c. Reads the touchpad
 * (/dev/input/event7) and, on a 3-second hold (via g2/naco/touch_g2.h), toggles NACO (start if off, stop if on).
 * Meant to run from /cache/naco/naco_keywatch_g2, labelled into a DJI domain that has kmem_device, so init starts it
 * at boot (via the /cache/upgrade_test saved-command trigger -> ctl.loadrc naco.rc -> dji.naco.boot=1). It re-plants
 * that trigger each boot (DJI's upgrade_test consumes it) and switches SELinux permissive this-boot-only before a launch
 * - the same approach as G3. Nothing is written to /system or /vendor. See g2/docs/G2-BOOT-LAUNCH.md.
 *   Build: aarch64-linux-android28-clang -O2 -Wall -I g2/naco -o naco_keywatch_g2 g2/naco/boot/naco_keywatch_g2.c
 *
 * SAFETY: the enforce write is guarded - the 32-bit word at ENFORCE_ADDR must read 0x00000001 (enforcing) or
 * 0x00000000 (already permissive) or nothing is written; and the launch only runs on the firmware the address was
 * verified on. The address 0x12c85b4 was found + verified (g2/tools/find_enforce_g2.py), never guessed. */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
#include <stdarg.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <sys/file.h>
#include <poll.h>
#include "touch_g2.h"

#define DEV "/dev/input/event7"                 /* cyttsp5 touchpad (G3 used event0 BACK) */
#define LOG "/data/dji/naco_keywatch_g2.log"
#define DIR "/data/local/tmp/naco"
#define FW_EXPECT "10.00.81.97"                 /* fw the enforce address was verified on; refuse to poke/launch otherwise */
#define ENFORCE_ADDR "0x12c85b4"                /* phys selinux_enforcing (int); low byte is the flag on little-endian */
#define SLOT_DIR "/cache/upgrade_test/"
#define TRIGGER "setprop ctl.loadrc /data/local/tmp/odji/naco.rc; setprop dji.naco.boot 1; : upgrade_test"

struct ievent { long sec, usec; uint16_t type, code; int32_t value; };
static void klog(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

/* ---- re-plant the boot trigger for the next boot (identical scheme to G3's keywatch) ---- */
static int put_file(const char *path, const char *data, size_t len) {
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0) return -1;
    int ok = write(fd, data, len) == (ssize_t)len && fsync(fd) == 0;
    close(fd);
    return ok ? 0 : -1;
}
static size_t get_file(const char *path, char *buf, size_t cap) {
    size_t n = 0; FILE *f = fopen(path, "r");
    if (f) { n = fread(buf, 1, cap - 1, f); fclose(f); }
    buf[n] = 0;
    return n;
}
static int replant(void) {         /* 0 ours already, 1 written, -1 someone else's cmd, -2 write failed */
    char tag[2048], blk[512], want[96]; size_t len = strlen(TRIGGER);
    snprintf(want, sizeof want, "upgrade_tag:client_saved_cmd_size\nvalue:0x%zx\n", len);
    get_file(SLOT_DIR "upgrade_info", tag, sizeof tag);
    size_t n = get_file(SLOT_DIR "UP_INFO_BLK_UP_TEST_SAVED_CMD", blk, sizeof blk);
    if (strstr(tag, "client_saved_cmd_size") && n) {
        if (n == len && !memcmp(blk, TRIGGER, len) && strstr(tag, want)) return 0;
        if (n != len || memcmp(blk, TRIGGER, len)) return -1;
    }
    if (put_file(SLOT_DIR "UP_INFO_BLK_UP_TEST_SAVED_CMD", TRIGGER, len) || put_file(SLOT_DIR "upgrade_info", want, strlen(want))) return -2;
    int d = open(SLOT_DIR, O_RDONLY | O_DIRECTORY); if (d >= 0) { fsync(d); close(d); }
    return 1;
}
static void keep_planted(void) {
    int last = 0;
    for (int i = 0; i < 90; i++) {
        int rc = replant();
        if (rc == 1) klog("re-planted trigger for next boot (%d s after start)", i);
        else if (rc != last && rc == -1) klog("trigger slot holds another command: leaving it alone");
        else if (rc != last && rc == -2) klog("replant: write failed, errno %d", errno);
        last = rc;
        sleep(1);
    }
}

static void klog(const char *fmt, ...) {
    FILE *f = fopen(LOG, "a");
    if (!f) return;
    time_t t = time(NULL); char ts[32];
    strftime(ts, sizeof ts, "%H:%M:%S", localtime(&t));
    fprintf(f, "%s ", ts);
    va_list ap; va_start(ap, fmt); vfprintf(f, fmt, ap); va_end(ap);
    fputc('\n', f);
    fflush(f); fsync(fileno(f));
    fclose(f);
}
static long now_us(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000000L + t.tv_nsec / 1000; }

static int fw_ok(void) {
    char bld[64] = ""; FILE *p = popen("getprop ro.dji.build.version", "r");
    if (p) { if (!fgets(bld, sizeof bld, p)) bld[0] = 0; pclose(p); }
    bld[strcspn(bld, "\r\n")] = 0;
    if (strcmp(bld, FW_EXPECT) == 0) return 1;
    klog("firmware '%s' is not %s: not poking/launching (enforce address is firmware-specific)", bld, FW_EXPECT);
    return 0;
}

/* switch permissive only if the enforce word reads a known value; low byte of the int at ENFORCE_ADDR */
static void make_permissive(void) {
    char buf[64] = "";
    FILE *p = popen("busybox devmem " ENFORCE_ADDR " 32", "r");
    if (p) { if (!fgets(buf, sizeof buf, p)) buf[0] = 0; pclose(p); }
    if (strstr(buf, "0x00000000")) return;                              /* already permissive */
    if (!strstr(buf, "0x00000001")) { klog("enforce word unexpected (%s): not writing", buf); return; }
    system("busybox devmem " ENFORCE_ADDR " 8 0 >/dev/null 2>&1");
    klog("SELinux -> permissive (this boot only)");
}

static int naco_running(void) { return system("pgrep -x naco_view_g2 >/dev/null 2>&1") == 0; }

static void toggle_naco(void) {
    if (!fw_ok()) return;
    if (naco_running()) {
        klog("3s hold: stopping NACO");
        system("sh " DIR "/naco_g2.sh stop >> " DIR "/naco.log 2>&1");
        return;
    }
    make_permissive();
    klog("3s hold: starting NACO");
    int rc = system("sh " DIR "/naco_g2.sh start >> " DIR "/naco.log 2>&1");
    klog("naco_g2.sh start returned %d (running=%d)", rc, naco_running());
}

int main(void) {
    /* single instance: init may (re)start us and orphans can linger; only one watcher must own event7 + the trigger */
    int lk = open("/data/dji/naco_keywatch_g2.lock", O_CREAT | O_RDWR, 0600);
    if (lk >= 0 && flock(lk, LOCK_EX | LOCK_NB) < 0) {
        if (errno == EWOULDBLOCK) { klog("another instance holds the lock; exiting"); return 0; }
        klog("flock error errno %d; continuing", errno);
    }

    /* the trigger is consumed at every boot, so re-plant first, in a child, whatever happens below */
    if (fork() == 0) { keep_planted(); _exit(0); }

    int fd = -1, tries = 0;
    while ((fd = open(DEV, O_RDONLY)) < 0) {        /* event7 may not exist yet this early */
        if (tries == 0) klog("waiting for %s: errno %d", DEV, errno);
        if (++tries >= 240) { klog("cannot open %s after %d s: errno %d", DEV, tries / 2, errno); return 1; }
        usleep(500000);
    }
    if (tries) klog("%s opened after %.1f s", DEV, tries * 0.5);
    klog("listening on %s for a 3 s hold (toggles NACO; re-plants trigger; permissive per boot)", DEV);

    tg_t g; tg_init(&g);
    int down = 0, fired = 0;
    struct ievent ev[64];
    for (;;) {
        while (waitpid(-1, NULL, WNOHANG) > 0) { }   /* reap the re-plant child */
        struct pollfd pfd = { fd, POLLIN, 0 };
        int pr = poll(&pfd, 1, 100);                 /* 100 ms tick so the still-hold fires with no events */
        long t = now_us();
        if (pr < 0) { if (errno == EINTR) continue; klog("poll failed: errno %d", errno); break; }
        if (pr > 0 && (pfd.revents & POLLIN)) {
            ssize_t n = read(fd, ev, sizeof ev);
            if (n <= 0) { klog("read failed: errno %d", errno); break; }
            for (size_t i = 0; i * sizeof(struct ievent) < (size_t)n; i++) {
                int r = tg_feed(&g, ev[i].type, ev[i].code, ev[i].value, t);
                if (ev[i].type == EV_SYN && ev[i].code == SYN_REPORT) down = g.n > 0;
                if (r == TG_HOLD && !fired) { fired = 1; toggle_naco(); }
            }
        }
        if (down && !fired) { if (tg_tick(&g, t) == TG_HOLD) { fired = 1; toggle_naco(); } }
        if (!down) fired = 0;                        /* re-arm after all fingers lift */
    }
    klog("read stopped");
    return 1;
}
