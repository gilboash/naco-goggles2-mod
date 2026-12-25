#define _GNU_SOURCE
/* g2_live.c - Goggles 2 analog receiver: samples from the radio (pigeon_iq_direct, USB bulk10) -> the G3 live decoder
 * (g2/decoder, GPL-3.0) -> the live canvas naco-view reads (live_canvas.h). The feeding rules (time line with holes, bands of 40
 * lines) follow goggles/daemon/live.h. License: GPL-3.0, as the decoder.
 *
 * usage: g2_live [options] USB_DEVNODE        e.g. /dev/bus/usb/002/018
 *        g2_live [options] --file REC [--fast]   replay a recording (records, or raw 7.68 MS/s samples); --fast: not in real time;
 *          --step: one record at a time, the same result in every run (for comparing)
 * options: --secs N (0: until stopped)  --threads 1..3  --strip LINES  --ntsc | --pal  --freq MHZ  --canvas PATH
 *          (PATH mem: shared memory, handed out on the abstract socket LIVE_SOCK)
 *          --prio N   real-time priority of the decoder threads (default 10; 0: none)
 *          --cmd FILE TUNER   naco mode: read channel picks from FILE ("set-mode analog band R ch 1 freq 5658", as on the G3) and
 *                     carry them out with TUNER USB_DEVNODE "/tmp/pigeon_tune tune NF" (TUNER: pigeon_adb)
 *          --aim-tip  the auto-centre goes by the sync tip (centre at -0.3 MHz), not by blank at -1.9 MHz (fm_centre.h)
 *          --no-turn  leave the samples as they come (fm_turn.h)
 *          --no-unwrap  samples past the end of the range come back in at the other end (as before 2026-12-22)
 *          --no-centre  no retune to where the transmitter is (fm_centre.h)
 *          --old-holes  place a lost piece in front of the record that reports it (as before 2026-12-21)
 *          --marks    believe the radio's marks about lost pieces, do not measure them (as before 2026-12-22, fm_seam.h)
 *          --hold N   strips without sync, in a picture that has sync, that keep the old band instead of being drawn (default 0: off. UNTESTED, 2026-12-22)
 *          --no-chold  no colour hold through the overloaded gain step (g3_live.h)
 *          --no-dot   leave the samples knocked out at the radio's centre as they are (fm_dot.h)
 *          --no-wave  leave the wave pattern of the overloaded gain step in (fm_wave.h)
 *          --no-declick  turn off the FM spike repair (g3_live.h live_declick), for measuring its effect
 *          --noise-hold N   keep the old band for up to N strips in a row whose noise is well above a clean baseline (the
 *                     radio gain cycle's clipping step); only while a clean baseline exists, so range does not freeze (UNTESTED)
 *          --noise-margin IRE   how far above the baseline counts as noisy (default 3.0)
 *          --shots PREFIX FIRST STEP COUNT   save pictures as PPM, counted in fields
 * Stops on SIGTERM/SIGINT. One status line a second. Without --cmd nothing is sent to the radio; with it only the channel number, checked
 * against the table in daemon/naco_channels.h (and again by pigeon_tune: 2284..2739). */
#include <arm_neon.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "../../../decoder/g3_analog.h"
#include "../../../decoder/live_canvas.h"
#include "../../../decoder/fm_centre.h"
#include "../../../decoder/fm_dot.h"
#include "../../../decoder/fm_seam.h"
#include "../../../decoder/fm_unwrap.h"
#include "../../../decoder/fm_wave.h"
#include "../../../daemon/naco_channels.h"

typedef struct { uint32_t magic, seq, bytes, late; } fmrec_t;   /* the same as in pigeon_iq_direct.c */
#define FM_MAGIC 0x32474D46u
static int step; static volatile int hungry;   /* --step: the reader gives one record each time the decoder has run out */
static int seam = 1; static uint32_t c_seam[FS_MAXMS + 2];   /* seams by whole ms missing; the last: not to be told */
static int old_holes, hold_max = 0, noise_hold = 0; static float nbase = 99.0f, nh_margin = 3.0f; static uint32_t c_kept;
#define HB   11520u                  /* bytes per 1.5 ms half at 7.68 MS/s */
#define HS   (2u * HB)               /* the decoder's 15.36 MS/s samples per half */
#define RN   46u                     /* halves in the ring: 69 ms */
#define LRN  (RN * HS)
#define MIR  (12u * HS)              /* mirrored past the end, so any window is in one piece */

static int8_t ring[LRN + MIR + 64];
/* One producer (reader), one consumer (decoder). head: absolute position after the newest sample. A hole is [hs, he); hn counts them. */
static uint64_t head = 0, hs, he; static uint32_t hn; static int8_t last;
static uint32_t c_recs, c_lost, c_bad, c_over; static uint64_t dec_pos;   /* dec_pos: the decoder still needs samples from here on */
static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t cv = PTHREAD_COND_INITIALIZER;
static volatile sig_atomic_t stop; static volatile int ended;
static void on_sig(int s) { (void)s; stop = 1; }
static uint64_t now_us(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)t.tv_sec * 1000000u + (uint64_t)t.tv_nsec / 1000u; }

/* ---- samples in ---- */
extern float g3_noise_ire;    /* g3_analog.c: white noise of the last field, IRE rms, from the sync tips */
static ft_t ft; static int no_turn; static uint32_t c_turns;
static fu_t fu = { .fresh = 1 }; static int no_unwrap;   /* fm_unwrap.h */
static void up2(const int8_t *s, int8_t *o)     /* one 7.68 MS/s step becomes two half steps, the first one interpolated */
{
    const int8_t tn = (int8_t)ft.turn;
    if (!no_unwrap) { fu_run(&fu, s, o, HB, tn); last = (int8_t)(s[HB - 1] + tn); return; }
    int8x16_t p = vdupq_n_s8(last); const int8x16_t tv = vdupq_n_s8(tn);
    for (unsigned i = 0; i < HB; i += 16) {
        int8x16_t c = vaddq_s8(vld1q_s8(s + i), tv), q = vextq_s8(p, c, 15);
        int8x16x2_t r = {{ vshrq_n_s8(vrhaddq_s8(q, c), 1), vshrq_n_s8(c, 1) }};
        vst2q_s8(o + 2 * i, r); p = c;
    }
    last = (int8_t)(s[HB - 1] + tn);
}
static fw_t fw; static int no_wave;   /* fm_wave.h */
static int no_mirror; static int no_dot; static uint64_t c_dots;   /* fm_dot.h */
/* gap: samples (15.36 MS/s) missing in front of this record */
#define RG_NONE 2200.0f             /* roughness of a receiver with no signal at all; measured, see docs/G2-FINDINGS.md 2026-12-23 */
/* --catch DIR: the last CR_N records (6 s) are kept, and each time the tip finder moves they are written to DIR/jump-K.bin 2 s later (at most
 * CR_MAX times; a child writes, the receiver goes on). For looking at why it moved: the files replay with --file. */
#define CR_N 4000u
#define CR_MAX 4u
#define CR_RS (sizeof(fmrec_t) + HB)
static const char *catch_dir; static uint8_t *cring; static uint32_t cr_n, cr_due, cr_files, cr_seen;
static void catch_rec(const void *b)
{
    if (!cring && !(cring = malloc((size_t)CR_N * CR_RS))) { catch_dir = 0; return; }
    memcpy(cring + (size_t)(cr_n % CR_N) * CR_RS, b, CR_RS); cr_n++;
    if (c_turns != cr_seen) { cr_seen = c_turns; if (!cr_due && cr_files < CR_MAX) cr_due = cr_n + 1333u; }
    if (!cr_due || cr_n < cr_due) return;
    cr_due = 0; const uint32_t k = cr_files++; fflush(stdout);
    const pid_t pid = fork();
    if (pid > 0) { int st; waitpid(pid, &st, 0); }       /* the child leaves at once; its child writes (SIGCHLD stays as it is: the tune command is waited for) */
    if (pid == 0) {
        if (fork()) _exit(0);
        for (int fd = 3; fd < 1024; fd++) close(fd);        /* above all the radio: held open here, the tune command waited 10 s for it and the stream ended (live 2026-12-23) */
        char nm[256]; snprintf(nm, sizeof nm, "%s/jump-%u.bin", catch_dir, k); FILE *f = fopen(nm, "wb");
        if (f) { const uint32_t have = cr_n < CR_N ? cr_n : CR_N; for (uint32_t i = cr_n - have; i != cr_n; i++) fwrite(cring + (size_t)(i % CR_N) * CR_RS, CR_RS, 1, f); fclose(f); }
        _exit(0);
    }
    printf("[g2_live] tip finder moved (turn %d, move %u): records kept in jump-%u.bin\n", ft.turn * 30, c_turns, k);
}
static uint32_t rg_a[2], rg_s[2], rg_n;      /* the sender's roughness of each receiver (/ 8), summed since the bars were last worked out, and how many */
static int wide;       /* the sender's records are fm_half16w's: 64 = pi, so already the decoder's units (60 kHz), nothing wraps, nothing to turn or unwrap */
static void up2w(const int8_t *s, int8_t *o)
{
    int8x16_t p = vdupq_n_s8(last);
    for (unsigned i = 0; i < HB; i += 16) { const int8x16_t c = vld1q_s8(s + i); int8x16x2_t r = {{ vrhaddq_s8(vextq_s8(p, c, 15), c), c }}; vst2q_s8(o + 2 * i, r); p = c; }
    last = s[HB - 1];
}
static void put(uint64_t gap, const int8_t *s, int src)
{   /* s: 128 = pi. raw: the record as it came, for wide */
    const int8_t *const raw = s + (wide ? HB : 0);
    uint64_t h = head, h2 = h + gap;
    if (src >= 0) g3_live_source((double)h2, (double)(h2 + HS), src);
    static int8_t clean[HB], dot[HB];
    if (!no_wave && !wide) {                                              /* the overloaded step: the wave is in (nearly) every stretch of the record */
        static int was; const uint32_t o0 = fw.on; fw_run(&fw, s, clean, HB); s = clean;
        const uint32_t d = fw.on - o0; was = d >= 160u || (was && d >= 120u); if (was) g3_live_overload((double)h2, (double)(h2 + HS));
    }
    if (!no_dot && !wide) { c_dots += fd_run(s, dot, HB); s = dot; }      /* after fm_wave: that one adds the steps up to the carrier's phase, which the knocks are a part of */
    pthread_mutex_lock(&mu);
    if (h2 + HS > dec_pos + LRN) c_over++;                       /* the decoder is a whole ring behind; it notices by itself (300 lines rule) */
    pthread_mutex_unlock(&mu);
    if (!no_turn && ft_feed(&ft, s, HB)) { c_turns++; last = (int8_t)(s[0] + ft.turn); fu.fresh = 1; }
    if (gap) { last = (int8_t)(s[0] + ft.turn); fu.fresh = 1; }
    uint32_t pos = (uint32_t)(h2 % LRN); if (wide) { if (gap) last = raw[0]; up2w(raw, ring + pos); } else up2(s, ring + pos);
    if (pos + HS > LRN) memcpy(ring, ring + LRN, pos + HS - LRN);                 /* ran past the end: that part belongs at the start */
    if (pos < MIR) memcpy(ring + LRN + pos, ring + pos, MIR - pos < HS ? MIR - pos : HS);
    pthread_mutex_lock(&mu);
    if (gap) { hs = h; he = h2; hn++; }
    head = h2 + HS; c_recs++; pthread_cond_signal(&cv);
    pthread_mutex_unlock(&mu);
}
/* One USB transfer.
 *  seq counts halves, lost ones included. A single lost half is in truth the radio
 *  stopping for 2.0 ms right AFTER the record that carries the mark (found in the R8 recordings: the line timing jumps by 0.47
 *  lines 1.47-1.55 ms into that record, 12 of 12 times; 2 ms = 31.47 lines), so that is how it is placed. */
#define US2S(us) ((uint64_t)(us) * 1536u / 100u)
/* for the report: the longest wait between two records (ms), records that came less than 0.3 ms after the one before, the longest single band
   (ms), the most lines the decoder had waiting, and how long the report line itself took (ms). All since the last report. */
static uint32_t w_gap, w_burst, w_strip, w_back, w_print, w_in, w_reap, w_n, w_at[6], w_k; static uint64_t w_last, w_t0;   /* w_in: the longest time one record took in here; w_reap: the longest wait for the radio; w_n: USB blocks */
static int take(const uint8_t *b, unsigned n)
{
    static uint32_t prev; static int on; static uint64_t after;
    fmrec_t r; if (n == sizeof r && !memcmp(b, "FILL", 4)) return 0;      /* the sender sleeps in these, see pigeon_iq_direct.c */
    if (n != sizeof r + HB) return -1;
    memcpy(&r, b, sizeof r); if (r.magic != FM_MAGIC || r.bytes != HB) return -1;
    { const uint64_t tn = now_us(); if (w_last) { const uint32_t d = (uint32_t)(tn - w_last); if (d > w_gap) w_gap = d; if (d < 300u) w_burst++; } w_last = tn; }
    uint64_t gap = after; after = 0;
    uint32_t skip = on ? r.seq - prev - 1u : 0u;
    if (skip >= 1000000u) skip = 0, on = 0;                       /* the sender was restarted: a hole of unknown length */
    if (!on && head) gap += 2u * HS;
    else if (skip == 1u && !old_holes) after = US2S(2000);
    else gap += (uint64_t)skip * HS;
    /* The line sync knows better than the marks (fm_seam.h). Where it cannot be read (no picture, V-sync) the marks decide, as above. */
    static int8_t tail[FS_TAIL]; static int have; static fs_t fs; const int8_t *smp = (const int8_t *)b + sizeof r;
    /* wide: the tip finder, the auto-centre and the seams go on with the old units (128 = pi, wrapping): in front; the record itself behind it */
    static int8_t both[2 * HB]; wide = (int)(r.late >> 28 & 1u); if (r.late >> 31 == 0) wide = 0;
    if (wide) { for (unsigned i = 0; i < HB; i += 16) vst1q_s8(both + i, vshlq_n_s8(vld1q_s8(smp + i), 1)); memcpy(both + HB, smp, HB); smp = both; }
    if (seam && have && on && skip <= 7u) {
        const int ms = fs_missing_ms(&fs, tail, smp, HB, ft.turn, (float)g3_live_line() * 0.5f, (int)skip);
        if (ms >= 0) { gap = US2S(1000u * (unsigned)ms); after = 0; c_seam[ms]++; } else { if (ms == -1) gap = after = 0; c_seam[FS_MAXMS + 1]++; }
    } else fs.ok = 0;
    memcpy(tail, smp + HB - FS_TAIL, FS_TAIL); have = 1;
    if (gap) c_lost += (uint32_t)((gap + HS / 2u) / HS);
    if (catch_dir) catch_rec(b);
    prev = r.seq; on = 1; if (r.late >> 29 & 1u) { rg_s[0] += r.late & 1023u; rg_s[1] += r.late >> 10 & 1023u; rg_n++; }
    put(gap, smp, r.late >> 31 ? (int)(r.late >> 30 & 1u) : -1);
    { const uint32_t d = (uint32_t)(now_us() - w_last); if (d > w_in) w_in = d; } return 0;       /* the sender says which receiver, see pigeon_iq_direct.c */
}

struct urb { uint8_t type, ep; int status; uint32_t flags; void *buf; int len, actual, start, npk, err; uint32_t sig; void *ctx; };
#define U_SUBMIT  0x8038550aUL
#define U_DISCARD 0x0000550bUL
#define U_REAPND  0x4008550dUL
#define U_CLAIM   0x8004550fUL
#define U_RELEASE 0x80045510UL
#define NU 24
static uint8_t ub[NU][16384] __attribute__((aligned(4096))); static struct urb us[NU];
static int rt = 10;                                    /* --prio: real-time priority of the decoder threads, 0: normal scheduling */
static int prio(int p) { if (p <= 0) return 0; struct sched_param q = { .sched_priority = p }; return pthread_setschedparam(pthread_self(), SCHED_FIFO, &q); }
static int usub(int fd, int i) { memset(&us[i], 0, sizeof us[i]); us[i].type = 3; us[i].ep = 0x8b; us[i].buf = ub[i]; us[i].len = sizeof ub[i]; us[i].ctx = (void *)(long)i; return ioctl(fd, U_SUBMIT, &us[i]); }
/* hold: take no more from the radio for now. The sender then sleeps in its USB write, and the radio's one processor is free for
   the tuning command (with the sender running it got no answer in 10 s, measured 2026-12-21). */
static volatile int hold; static int held[NU], nheld;
static void *usb_reader(void *a)
{
    int fd = (int)(long)a; prio(12);
    for (int i = 0; i < NU; i++) if (usub(fd, i)) { perror("submit"); stop = 1; }
    while (!stop) {
        struct urb *u = 0; static uint64_t tr; if (!tr) tr = now_us();
        if (!hold) while (nheld) if (usub(fd, held[--nheld])) { perror("submit"); stop = 1; break; }
        if (ioctl(fd, U_REAPND, &u)) { if (errno == EAGAIN) { usleep(500); continue; } if (errno == EINTR) continue; perror("usb"); break; }
        { const uint64_t tn = now_us(); const uint32_t d = (uint32_t)(tn - tr); if (d > w_reap) w_reap = d; w_n++; if (!w_t0) w_t0 = tn; if (d > 5000u && w_k < 6u) w_at[w_k++] = (uint32_t)((tn - w_t0) / 1000u); }
        if (u->status) { fprintf(stderr, "usb status %d\n", u->status); break; }
        if (u->actual && take(u->buf, (unsigned)u->actual)) c_bad++;
        if (hold) { held[nheld++] = (int)(long)u->ctx; continue; }       /* not handed back: the sender's next write waits */
        if (usub(fd, (int)(long)u->ctx)) { perror("submit"); break; }
        tr = now_us();
    }
    for (int i = 0; i < NU; i++) ioctl(fd, U_DISCARD, &us[i]);
    pthread_mutex_lock(&mu); ended = 1; pthread_cond_signal(&cv); pthread_mutex_unlock(&mu); return 0;
}
static const char *rec; static int fast;
static void *file_reader(void *a)
{
    (void)a; FILE *f = fopen(rec, "rb"); static uint8_t b[sizeof(fmrec_t) + HB]; uint32_t m = 0, seq = 0; uint64_t t0 = now_us();
    if (!f || fread(&m, 4, 1, f) != 1) { perror(rec); goto out; }
    rewind(f); int raw = m != FM_MAGIC; uint32_t s0 = 0; int first = 1;
    while (!stop) {
        if (raw) { fmrec_t r = { FM_MAGIC, seq++, HB, 0 }; memcpy(b, &r, sizeof r); if (fread(b + sizeof r, 1, HB, f) != HB) break; }
        else if (fread(b, 1, sizeof b, f) != sizeof b) break;
        fmrec_t r; memcpy(&r, b, sizeof r); if (first) { s0 = r.seq; first = 0; }
        if (step) { while (!hungry && !stop) usleep(20); hungry = 0; }
        else if (!fast) { uint64_t due = t0 + (uint64_t)(r.seq - s0) * 1500u; int64_t w = (int64_t)(due - now_us()); if (w > 0) usleep((useconds_t)w); }
        else for (;;) { pthread_mutex_lock(&mu); int full = head > dec_pos + 8u * HS; pthread_mutex_unlock(&mu); if (!full || stop) break; usleep(50); }
        if (take(b, sizeof b)) c_bad++;
    }
out:
    pthread_mutex_lock(&mu); ended = 1; pthread_cond_signal(&cv); pthread_mutex_unlock(&mu); return 0;
}

/* ---- helper threads for the decoder's g3_par ---- */
static pthread_mutex_t pm = PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t pg = PTHREAD_COND_INITIALIZER, pf = PTHREAD_COND_INITIALIZER;
static g3_job_fn jf; static void *ja; static int jcnt, jgen, jleft, jnext, nt = 2;
/* work is handed out in small pieces, so a helper held up by another process does not hold up the band */
static void work(int w) { for (;;) { int g = jcnt / (nt * 4) + 1, lo = __atomic_fetch_add(&jnext, g, __ATOMIC_RELAXED); if (lo >= jcnt) return; jf(w, lo, lo + g > jcnt ? jcnt : lo + g, ja); } }
static void *helper(void *p)
{
    int w = (int)(long)p, g = 0; prio(rt);
    for (;;) { pthread_mutex_lock(&pm); while (jgen == g) pthread_cond_wait(&pg, &pm); g = jgen; pthread_mutex_unlock(&pm);
        work(w); pthread_mutex_lock(&pm); if (--jleft == 0) pthread_cond_signal(&pf); pthread_mutex_unlock(&pm); }
    return 0;
}
static void par(g3_job_fn f, int n, void *a)
{
    if (n <= 0) return;
    pthread_mutex_lock(&pm); jf = f; ja = a; jcnt = n; jnext = 0; jleft = nt - 1; jgen++; pthread_cond_broadcast(&pg); pthread_mutex_unlock(&pm);
    work(0); pthread_mutex_lock(&pm); while (jleft) pthread_cond_wait(&pf, &pm); pthread_mutex_unlock(&pm);
}

/* ---- picture out ---- */
#define LIVE_SOCK "naco-live"
static live_hdr_t *lc; static uint32_t *lpx;
static int sfd = -1;                                     /* --canvas mem: shared memory, handed out on an abstract socket (as on the N3) */
static void *share(void *a)
{
    int f = (int)(long)a;
    for (;;) {
        int k = accept4(sfd, 0, 0, SOCK_CLOEXEC); if (k < 0) { usleep(100000); continue; }
        char b = 'L'; struct iovec io = { &b, 1 }; union { struct cmsghdr h; char room[CMSG_SPACE(sizeof(int))]; } u; memset(&u, 0, sizeof u);
        struct msghdr m = { .msg_iov = &io, .msg_iovlen = 1, .msg_control = &u, .msg_controllen = sizeof u };
        struct cmsghdr *h = CMSG_FIRSTHDR(&m); h->cmsg_level = SOL_SOCKET; h->cmsg_type = SCM_RIGHTS; h->cmsg_len = CMSG_LEN(sizeof f); memcpy(CMSG_DATA(h), &f, sizeof f);
        sendmsg(k, &m, MSG_NOSIGNAL); close(k);
    }
    return 0;
}
static int canvas(const char *path)
{
    int mem = !strcmp(path, "mem"), f = open(mem ? "/dev/ashmem" : path, O_RDWR | O_CLOEXEC | (mem ? 0 : O_CREAT), 0666);
    if (f < 0 || (mem ? ioctl(f, 0x40087703UL, (size_t)LIVE_BYTES) : ftruncate(f, LIVE_BYTES))) { perror(path); return -1; }   /* ASHMEM_SET_SIZE */
    void *m = mmap(0, LIVE_BYTES, PROT_READ | PROT_WRITE, MAP_SHARED, f, 0); if (m == MAP_FAILED) { perror("mmap"); return -1; }
    if (!mem) close(f);
    else {
        struct sockaddr_un a = { .sun_family = AF_UNIX }; memcpy(a.sun_path + 1, LIVE_SOCK, sizeof LIVE_SOCK - 1);
        sfd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0); pthread_t t;
        if (sfd < 0 || bind(sfd, (struct sockaddr *)&a, (socklen_t)(offsetof(struct sockaddr_un, sun_path) + sizeof LIVE_SOCK)) || listen(sfd, 4) || pthread_create(&t, 0, share, (void *)(long)f)) { perror("socket"); return -1; }
    }
    lc = m; lpx = (uint32_t *)(void *)((char *)m + LIVE_PX_OFF); lc->w = 640; lc->h = 360; lc->video_live = 0;
    for (int i = 0; i < 640 * 360; i++) lpx[i] = 0xff000000u;
    __sync_synchronize(); lc->magic = LIVE_CMAGIC; return 0;
}
static void shot(const char *pre, int k)
{
    char p[512]; snprintf(p, sizeof p, "%s%d.ppm", pre, k); FILE *f = fopen(p, "wb"); if (!f) return;
    fprintf(f, "P6\n640 360\n255\n");
    for (int i = 0; i < 640 * 360; i++) { uint8_t b[3] = { (uint8_t)(lpx[i] >> 16), (uint8_t)(lpx[i] >> 8), (uint8_t)lpx[i] }; fwrite(b, 1, 3, f); }
    fclose(f);
}

/* ---- channel picks ---- */
static const char *cmdf, *tuner, *usbdev; static uint32_t c_tunes; static volatile uint64_t t_tuned;
static ac_t ac; static fc_t fcm; static volatile int pic_ok; static int no_centre;     /* auto-centre: fm_centre.h */
static int run_tuner(int nf)
{
    char a[64]; snprintf(a, sizeof a, "/tmp/pigeon_tune tune %d", nf > NACO_NF_MIN ? nf - 1 : nf);   /* one below the G3's rule: R1, R6 and R8 were received at 2471, 2656, 2730 */
    pid_t p = fork(); if (p < 0) return -1;
    if (!p) { struct sched_param q = { .sched_priority = 0 }; sched_setscheduler(0, SCHED_OTHER, &q); execl(tuner, tuner, usbdev, a, (char *)0); _exit(127); }
    int st = -1; for (int i = 0; i < 1000; i++) { if (waitpid(p, &st, WNOHANG) == p) return WIFEXITED(st) ? WEXITSTATUS(st) : -1; usleep(10000); }
    kill(p, SIGKILL); waitpid(p, &st, 0); return -2;                                                  /* 10 s without an answer */
}
static void *cmd_thread(void *a)
{
    (void)a; long at = 0; char ln[200]; int nf = 0, len = 0, now = 0;
    while (!stop) {
        FILE *f = fopen(cmdf, "r");
        if (f) {
            fseek(f, 0, SEEK_END); if (ftell(f) < at) at = 0; fseek(f, at, SEEK_SET);
            while (fgets(ln, sizeof ln, f)) {                                                          /* only the last pick counts */
                len = (int)strlen(ln); if (ln[len - 1] != '\n' && len < (int)sizeof ln - 1) break;     /* still being written */
                at = ftell(f); naco_chan_t ch; int q = naco_parse_tune(ln, &ch); if (q) nf = q; else printf("[g2_live] not a channel: %s", ln);
            }
            fclose(f);
        }
        if (nf && nf != now) {
            int want = nf; lc->calib = 1; lc->video_live = 0; uint64_t t = now_us();
            const int off = fc_fit ? FC_FIT_MHZ : fc_low ? FC_LOW_MHZ : 0, low = want + off >= 2285 ? off : 0;
            hold = 1; int e = run_tuner(want + low); hold = 0; c_tunes++;
            printf("[g2_live] tune nf %d (%d MHz): %s (code %d), %.1f s\n", want, want - 2284 + 5470, e ? "FAILED" : "ok", e, (double)(now_us() - t) / 1e6); fflush(stdout);
            if (!e) { now = want; lc->freq_mhz = (uint32_t)(want - 2284 + 5470); t_tuned = now_us(); ac_pick(&ac, (uint32_t)(t_tuned / 1000u)); fc_reset(&fcm); fcm.step = 0; ac.trim = low; lc->trim_mhz = low; }
            else { usleep(1000000); }
            lc->calib = 0;
        } else if (now && !no_centre) {
            fc_look(&fcm, &ft);
            if (fc_missed(&fcm)) {
                hold = 1; int e = run_tuner(now + ac.trim); hold = 0; c_tunes++; t_tuned = now_us(); fc_reset(&fcm); ac.t_mark = (uint32_t)(t_tuned / 1000u); ac.n = 0;
                printf("[g2_live] centre: nf %d did not take (blank still %d kHz), sent again: %s (code %d)\n", now + ac.trim, fcm.med, e ? "FAILED" : "ok", e); fflush(stdout);
            }
            live_off_t o; const live_off_t *po = ac_wants_meas(&ac) ? fc_meas(&fcm, &o) : 0; const int was = ac.trim;
            if (ac_tick(&ac, (uint32_t)(now_us() / 1000u), pic_ok, po) == AC_TUNE) {                  /* AC_SCAN: there is no level to scan by here */
                int want = now + ac.trim; if (want < 2285) want = 2285; if (want > 2740) want = 2740;  /* sent one lower: 2284..2739 */
                ac.trim = want - now; lc->calib = !ac.quiet; uint64_t t = now_us(); const int32_t rd = fcm.med;
                hold = 1; int e = run_tuner(want); hold = 0; c_tunes++; t_tuned = now_us(); lc->trim_mhz = ac.trim; lc->calib = 0; fc_sent(&fcm, ac.trim - was);
                printf("[g2_live] centre: %s at %d kHz, trim %d MHz (nf %d): %s (code %d), %.1f s\n", fc_fit ? "tip" : fc_tip && !fc_low ? "centre" : "blank", rd, ac.trim, want, e ? "FAILED" : "ok", e, (double)(t_tuned - t) / 1e6); fflush(stdout);
            }
        }
        usleep(100000);
    }
    return 0;
}

int main(int c, char **v)
{
    { extern float g3_edge; g3_edge = 1.0f; }
    { extern float g3_bend; g3_bend = -1.0f; }      /* not given: 0.05, see g3_live.h */
    const char *dev = 0, *cp = "/tmp/odji-live.bin", *sp = 0; int secs = 0, strip = 40, std = 0, sf = 0, ss = 1, sc = 0, sk = 0; uint32_t freq = 0;
    for (int i = 1; i < c; i++) {
        if (!strcmp(v[i], "--file") && i + 1 < c) rec = v[++i];
        else if (!strcmp(v[i], "--fast")) fast = 1;
        else if (!strcmp(v[i], "--step")) step = 1;
        else if (!strcmp(v[i], "--secs") && i + 1 < c) secs = atoi(v[++i]);
        else if (!strcmp(v[i], "--threads") && i + 1 < c) nt = atoi(v[++i]);
        else if (!strcmp(v[i], "--strip") && i + 1 < c) strip = atoi(v[++i]);
        else if (!strcmp(v[i], "--freq") && i + 1 < c) freq = (uint32_t)atoi(v[++i]);
        else if (!strcmp(v[i], "--canvas") && i + 1 < c) cp = v[++i];
        else if (!strcmp(v[i], "--prio") && i + 1 < c) rt = atoi(v[++i]);
        else if (!strcmp(v[i], "--cmd") && i + 2 < c) { cmdf = v[++i]; tuner = v[++i]; }
        else if (!strcmp(v[i], "--no-turn")) no_turn = 1;
        else if (!strcmp(v[i], "--no-unwrap")) no_unwrap = 1;
        else if (!strcmp(v[i], "--no-wave")) no_wave = 1;
        else if (!strcmp(v[i], "--no-dot")) no_dot = 1;
        else if (!strcmp(v[i], "--catch") && i + 1 < c) catch_dir = v[++i];
        else if (!strcmp(v[i], "--no-med")) { extern int g3_over_med; g3_over_med = 0; }
        else if (!strcmp(v[i], "--med5")) { extern int g3_over_med; g3_over_med = 2; }
        else if (!strcmp(v[i], "--no-chold")) { extern int g3_chold; g3_chold = 0; }
        else if (!strcmp(v[i], "--chold-far")) { extern int g3_chold_far; g3_chold_far = 1; }      /* tests: as if everything had moved */
        else if (!strcmp(v[i], "--bend") && i + 1 < c) { extern float g3_bend; g3_bend = (float)atof(v[++i]); }      /* the radio filter's bend, rad/MHz^2; 0: not corrected */
        else if (!strcmp(v[i], "--edge") && i + 1 < c) { extern float g3_edge; g3_edge = (float)atof(v[++i]); }      /* colour halved by the edge of the radio's band given back, 0..1 (g3_live.h) */
        else if (!strcmp(v[i], "--no-mirror")) no_mirror = 1;
        else if (!strcmp(v[i], "--no-navg")) { extern int g3_ntsc_avg; g3_ntsc_avg = 0; }
        else if (!strcmp(v[i], "--no-centre")) no_centre = 1;
        else if (!strcmp(v[i], "--aim-tip")) fc_tip = 1;      /* auto-centre by the sync tip, not by blank (fm_centre.h): for a held gain */
        else if (!strcmp(v[i], "--aim-low")) fc_low = 1;      /* the picture beside the radio's centre: for wide samples only (fm_centre.h) */
        else if (!strcmp(v[i], "--aim-fit")) fc_fit = 1;      /* by the sync tip, the whole swing inside the band: wide samples, hole filled (fm_centre.h) */
        else if (!strcmp(v[i], "--old-holes")) old_holes = 1;
        else if (!strcmp(v[i], "--marks")) seam = 0;
        else if (!strcmp(v[i], "--hold") && i + 1 < c) hold_max = atoi(v[++i]);
        else if (!strcmp(v[i], "--no-declick")) { extern int g3_declick; g3_declick = 0; }
        else if (!strcmp(v[i], "--noise-hold") && i + 1 < c) noise_hold = atoi(v[++i]);
        else if (!strcmp(v[i], "--noise-margin") && i + 1 < c) nh_margin = (float)atof(v[++i]);
        else if (!strcmp(v[i], "--ntsc")) std = 1;
        else if (!strcmp(v[i], "--pal")) std = 2;
        else if (!strcmp(v[i], "--shots") && i + 4 < c) { sp = v[i + 1]; sf = atoi(v[i + 2]); ss = atoi(v[i + 3]); sc = atoi(v[i + 4]); i += 4; }
        else if (v[i][0] != '-' && !dev) dev = v[i];
        else { fprintf(stderr, "bad option %s\n", v[i]); return 1; }
    }
    if ((!dev && !rec) || nt < 1 || nt > 3 || strip < 16 || strip > 120) { fprintf(stderr, "usage: g2_live [options] USB_DEVNODE | --file REC\n"); return 1; }
    signal(SIGTERM, on_sig); signal(SIGINT, on_sig);
    if (canvas(cp)) return 2;
    lc->freq_mhz = freq; ac_init(&ac);
    int fd = -1; uint32_t itf = 10; pthread_t rd;
    if (!rec) { fd = open(dev, O_RDWR); if (fd < 0 || ioctl(fd, U_CLAIM, &itf)) { perror(dev); return 3; } }
    if (nt > 1) { for (long i = 1; i < nt; i++) { pthread_t t; if (pthread_create(&t, 0, helper, (void *)i)) { perror("thread"); return 4; } } g3_par = par; }
    g3_analog_reset(); g3_live_reset(); g3_std_force = std; g3_qgate = 0; { extern int g3_half_rate; g3_half_rate = !no_mirror; } { extern float g3_bend; if (g3_bend < 0) g3_bend = 0.05f; }
    if (cmdf && dev) { usbdev = dev; pthread_t t; if (pthread_create(&t, 0, cmd_thread, 0)) { perror("thread"); return 4; } }
    if (pthread_create(&rd, 0, rec ? file_reader : usb_reader, (void *)(long)fd)) { perror("thread"); return 4; }
    prio(rt);

    extern unsigned g3_chold_lines; unsigned held0 = 0;      /* lines given held colour, for the report */
    uint64_t t0 = now_us(), tw = t0, tsync = 0, busy = 0, tot = 0; uint32_t gseen = 0, ok_s = 0, nos = 0, ncons = 0, k0 = 0, n = 0, ns = 0, nf = 0, l0 = 0, r0 = 0, behind = 0; long allf = 0, alls = 0, allsy = 0;
    extern uint32_t g3_prof[8];
    for (;;) {
        const double ln = g3_live_line(), ctx = (double)G3_LIVE_CTX * ln;
        double done = g3_live_done();
        pthread_mutex_lock(&mu); uint64_t hd = head, gs = hs, ge = he; uint32_t gn = hn; int fin = ended;
        dec_pos = done > ctx ? (uint64_t)(done - ctx) : 0; if (gn != gseen && dec_pos < gs && 0) dec_pos = gs; pthread_mutex_unlock(&mu);
        uint64_t t = now_us(), lim = hd, from = 0;
        if (t - tw >= 1000000u || stop || fin) {
            ok_s = n > 5 && ns * 2u > n ? ok_s + (ok_s < 3) : ok_s - (ok_s > 0);   /* seconds with most bands in sync, 0..3: noise alone gives stray syncs */
            uint32_t rr = c_recs - r0, ll = c_lost - l0; r0 = c_recs; l0 = c_lost; double el = (double)(t - tw) / 1e6;
            lc->beat_ms = (uint32_t)(t / 1000u); pic_ok = ok_s >= 2 && tsync > t_tuned; lc->video_live = !lc->calib && pic_ok; lc->std = g3_std ? (ln > 980.0 ? 2u : 1u) : 0u;
            /* The bar in the goggles. The G2's samples carry no level (only the angle is sent), so the figure is made from the
               picture's own noise, measured on the sync tips: 0.5 IRE or less reads -45 (a transmitter nearby gives 0.4), ten times the noise
               30 lower (5 IRE: -75, yellow; 10 IRE: -84, red; the still recording as its transmitter went off: 9 IRE). It is a
               quality on the G3's dBm scale, not a measured power. With a sender that says which receiver each record came from, each
               receiver's bar is the same figure from its own lines (byte k of ant_db; a receiver with under 30 lines in the second: empty). */
            { int db = 0; if (lc->video_live) { const float nz = g3_noise_ire < 0.5f ? 0.5f : g3_noise_ire; db = -45; for (float r = nz / 0.5f; r >= 1.0798f && db > -95; r *= 1.0f / 1.0798f) db--;       /* 1.0798 = 10^(1/30): no libm on the goggles' build */ if (db < -95) db = -95; }
              lc->signal_db = db; uint32_t ad = db ? (uint32_t)(-db) : 0u;
              float z[2]; const unsigned c0 = g3_live_rx_noise(0, &z[0]), c1 = g3_live_rx_noise(1, &z[1]);
              rg_a[0] = rg_n ? rg_s[0] * 8u / rg_n : 0; rg_a[1] = rg_n ? rg_s[1] * 8u / rg_n : 0; rg_s[0] = rg_s[1] = rg_n = 0;
              if (db && c0 + c1 >= 30u) { int dk[2] = { 0, 0 };
                  for (int k = 0; k < 2; k++) if ((k ? c1 : c0) >= 30u) { const float nz = z[k] < 0.5f ? 0.5f : z[k]; int d = -45; for (float r = nz / 0.5f; r >= 1.0798f && d > -95; r *= 1.0f / 1.0798f) d--; dk[k] = d; }
                  /* a receiver the sender did not take this second has no lines to measure: placed below the other by how much rougher the
                     sender found it, down to -95 where it is as rough as no signal at all (RG_NONE). An estimate, not a measurement. */
                  for (int k = 0; k < 2; k++) if (!dk[k] && dk[!k] && rg_a[0] && rg_a[1]) {
                      const float m = (float)rg_a[!k], f = m < RG_NONE ? ((float)rg_a[k] - m) / (RG_NONE - m) : 1.0f;
                      dk[k] = dk[!k] - (int)((f < 0 ? 0 : f > 1 ? 1 : f) * (float)(dk[!k] + 95)); }
                  ad = (uint32_t)(-dk[0]) | (uint32_t)(-dk[1]) << 8; }
              lc->ant_db = ad; }
            printf("[g2_live] %.1fs fields=%u sync=%u/%u busy=%.0f%% turn=%d%s/%u centre=%d blank=%d lost=%u/%u behind=%u over=%u bad=%u kept=%u noise=%.1f bar=%d ant=%d/%d rough=%u/%u held=%u ms:", (double)(t - t0) / 1e6, nf, ns, n, 1e-4 * (double)busy / el, ft.turn * 30, ft.ok ? "" : "?", c_turns, ft.centre * 30, ft.blank * 30, ll, rr + ll, behind, c_over, c_bad, c_kept - k0, (double)g3_noise_ire, (int)lc->signal_db, -(int)(lc->ant_db & 255u), -(int)(lc->ant_db >> 8 & 255u), rg_a[0], rg_a[1], g3_chold_lines - held0); held0 = g3_chold_lines;
            for (int i = 0; i < 6; i++) { printf(" %u", g3_prof[i] / 100000u); g3_prof[i] = 0; }
            printf(" wait=%.1f burst=%u band=%.1f back=%u print=%.1f in=%.1f radio=%.1f blocks=%u\n", 1e-3 * w_gap, w_burst, 1e-3 * w_strip, w_back, 1e-3 * w_print, 1e-3 * w_in, 1e-3 * w_reap, w_n); w_gap = w_burst = w_strip = w_back = w_in = w_reap = w_n = 0;
            if (w_k) { printf("[g2_live] the radio kept us waiting over 5 ms at (ms):"); for (uint32_t i = 0; i < w_k; i++) printf(" %u", w_at[i]); printf("\n"); w_k = 0; }
            { const uint64_t tp = now_us(); fflush(stdout); w_print = (uint32_t)(now_us() - tp); } k0 = c_kept; tw = t; tot += busy; busy = 0; nf = n = ns = behind = 0;
            if (stop || (fin && (double)hd - done < 60.0 * ln) || (secs && t - t0 >= (uint64_t)secs * 1000000u)) break;
        }
        if (gn != gseen) {                                       /* first what came before the hole, then on from its end */
            if ((double)gs > done + 8.0 * ln) lim = gs; else { g3_live_skip((double)ge); done = g3_live_done(); gseen = gn; }
        }
        from = ge < lim ? ge : 0;
        { const double bk = ((double)hd - done) / ln; if (bk > (double)w_back) w_back = (uint32_t)bk; }
        if ((double)hd - done > 300.0 * ln) { g3_live_skip((double)hd - (double)(strip + 6) * ln); done = g3_live_done(); behind++; if (gn != gseen && (double)ge <= done) { gseen = gn; lim = hd; from = ge; } }
        if (lim == hd && (double)hd - 1.0 - done < ((double)strip + 5.2) * ln) {
            if (fin) { usleep(1000); tw = 0; continue; }
            pthread_mutex_lock(&mu);
            if (head == hd && !ended) { hungry = 1; struct timespec w; clock_gettime(CLOCK_REALTIME, &w); w.tv_nsec += 20000000; if (w.tv_nsec >= 1000000000) { w.tv_nsec -= 1000000000; w.tv_sec++; } pthread_cond_timedwait(&cv, &mu, &w); }
            pthread_mutex_unlock(&mu); continue;
        }
        uint64_t a = done > ctx ? (uint64_t)(done - ctx) : 0; if (a < from) a = from;
        if (lim <= a || lim - a < 9000u) {
            if (lim != hd) { g3_live_skip((double)ge); gseen = gn; continue; }
            pthread_mutex_lock(&mu); if (head == hd && !ended) { hungry = 1; struct timespec w; clock_gettime(CLOCK_REALTIME, &w); w.tv_nsec += 5000000; if (w.tv_nsec >= 1000000000) { w.tv_nsec -= 1000000000; w.tv_sec++; } pthread_cond_timedwait(&cv, &mu, &w); } int e = ended; pthread_mutex_unlock(&mu);
            if (e) break;
            continue;
        }
        if (lim - a > MIR) a = lim - MIR;
        g3_live_t o; uint64_t t1 = now_us();
        { extern int g3_level0; g3_level0 = wide ? 0 : ft.turn; }
        g3_live_strip(ring + a % LRN, (int)(lim - a), (double)a, &o);
        { const uint32_t d = (uint32_t)(now_us() - t1); if (d > w_strip) w_strip = d; }
        n++; alls++; if (o.sync) { ns++; allsy++; tsync = t1; }
        if (lim != hd) { g3_live_skip((double)ge); gseen = gn; }
        /* A strip without sync while the picture is otherwise in sync is nearly always the strip after a hole: its lines would be
           drawn on the old line clock, which the hole has shifted (seen in a recording as a band with the sync pulse and the colour
           burst inside the picture). The band keeps what it showed. After HOLD_MAX such strips in a row the signal is really gone,
           and the noise is shown as before. */
        if (o.sync) nos = 0; else nos++;
        int keep = hold_max && !o.sync && ok_s >= 2 && nos <= (uint32_t)hold_max;
        /* Noise-gated conceal (--noise-hold): the radio's gain cycle makes ~1/3 of every 0.48 s much noisier (its ADC clips in
           the high-gain step). Such a strip still has sync but is full of clicks. Keep the old band for it, BUT only while clean
           strips are also arriving (a low baseline) so the cycle, not a genuinely weak signal at range, is the cause: otherwise
           the picture would freeze when flying far. base = the quietest noise seen lately (slow min that leaks up). */
        {
            float nz = g3_noise_ire;
            if (nz < nbase) nbase = nz; else nbase += (nz - nbase) * 0.002f;   /* fall fast to a clean strip, rise slowly */
            int noisy = noise_hold && o.sync && nbase < 2.0f && nz > nbase + nh_margin;
            if (noisy && ncons < (uint32_t)noise_hold) { keep = 1; ncons++; } else if (!noisy) ncons = 0;
        }
        if (keep) c_kept++;
        if (o.y1 > o.y0 && !keep) {
            g3_analog_blit_rows(lpx, 640, o.y0, o.y1);
            uint32_t s = lc->seq + 1u; lc->ev[s % LIVE_EV].y0 = (uint16_t)o.y0; lc->ev[s % LIVE_EV].y1 = (uint16_t)o.y1; lc->ev[s % LIVE_EV].t_us = (uint32_t)now_us();
            __sync_synchronize(); lc->seq = s; syscall(__NR_futex, &lc->seq, 1 /* FUTEX_WAKE */, 8, 0, 0, 0);
        }
        busy += now_us() - t1;
        if (o.field) { nf++; allf++; if (sp && sk < sc && allf >= sf + sk * ss) shot(sp, ++sk); }
    }
    double sig = (double)(c_recs + c_lost) * 0.0015;
    printf("[g2_live] seams, ms missing 0..%d, unknown:", FS_MAXMS); for (int i = 0; i < FS_MAXMS + 2; i++) printf(" %u", c_seam[i]);
    printf("\n");
    printf("[g2_live] past white: %u times a sample passed the limit from the picture, %u went above the range\n", fu.overs, fu.ups);
    printf("[g2_live] total: signal %.2f s, decoder %.2f s = %.0f %%, fields %ld, bands with sync %ld/%ld, lost %u of %u pieces\n", sig, (double)tot / 1e6, 100.0 * (double)tot / 1e6 / (sig > 0 ? sig : 1), allf, allsy, alls, c_lost, c_lost + c_recs);
    stop = 1; pthread_join(rd, 0); lc->video_live = 0;
    if (fd >= 0) { ioctl(fd, U_RELEASE, &itf); close(fd); }
    return 0;
}
