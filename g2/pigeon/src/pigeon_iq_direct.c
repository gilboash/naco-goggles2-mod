/* pigeon_iq_direct.c - stream analog video samples from the Pigeon's Linux side, without the RTOS hook.
 *
 * Reads the RXDFE chain-0 buffer (0xFAD40000: 46080 IQ16 samples = 3 ms, written in a circle) through a
 * read-only /dev/mem map, converts each finished 1.5 ms half to FM phase at 7.68 MS/s (fm_half.h) and
 * writes it to USB bulk10, the format "pigeon_iq_tx 7m" sends (decoder: --7m68). Receive only: it writes
 * nothing to the radio and needs no patched RTOS code.
 *
 * usage: pigeon_iq_direct SECONDS [raw | pick | 2 | pickf | 2f | f]
 *   pick: per half the better of the two receivers (fm_pick.h; the second one's buffer is at 0xFAD9A000, as read by pigeon_burst)
 *   2: the second receiver only. Both run on the radio 2026-12-22: pick 1151 us per half, one receiver 1010
 *   f, or an f at the end: the radio's centre gap filled in (fm_half16f): draws stripes on flat walls, do not use.
 *   w at the end (pickw, 2w, w): steps without the +-3.84 MHz limit and the high pass really undone (fm_half16w, 2026-12-24)
 *   v in place of the w (levv, pickv, 2v, v): the same, the high pass left as it is: for a picture tuned beside the centre (g2_live --aim-low)
 *   levw: as pickw, but the receiver is chosen for every piece of 187 us, by how steady its envelope is (fm_level.h). (2026-12-24)
 *   raw: samples only, no record headers (pigeon_sdr_daemon, old recordings). Stops by itself, or when /tmp/pigeon_stop exists
 * build: arm-none-eabi-gcc -mcpu=cortex-a7 -mfpu=neon-vfpv4 -mfloat-abi=softfp -marm -O2 -ffreestanding
 *        -nostdlib -static -fno-builtin -Wl,-Ttext=0x10000
 */
#include "fm_half.h"
#include "fm_pick.h"
#include "fm_level.h"
typedef unsigned int u32; typedef int i32;
#define HALF 23040u                              /* complex samples (= 32-bit words) per half */

static inline i32 sc(i32 n, i32 a, i32 b, i32 c, i32 d, i32 e, i32 f)
{
    register i32 r7 __asm__("r7") = n; register i32 r0 __asm__("r0") = a; register i32 r1 __asm__("r1") = b;
    register i32 r2 __asm__("r2") = c; register i32 r3 __asm__("r3") = d; register i32 r4 __asm__("r4") = e;
    register i32 r5 __asm__("r5") = f;
    __asm__ volatile("svc #0" : "+r"(r0) : "r"(r7), "r"(r1), "r"(r2), "r"(r3), "r"(r4), "r"(r5) : "memory");
    return r0;
}
static u32 us(void) { i32 t[2]; sc(263, 1, (i32)t, 0, 0, 0, 0); return (u32)t[0] * 1000000u + (u32)t[1] / 1000u; }
static u32 cpu_us(void) { i32 t[2]; sc(263, 2, (i32)t, 0, 0, 0, 0); return (u32)t[0] * 1000000u + (u32)t[1] / 1000u; }   /* processor time used by this program */
static void ps(const char *p) { u32 n = 0; while (p[n]) n++; sc(4, 2, (i32)p, (i32)n, 0, 0, 0); }
static void pd(u32 v) { char b[12]; int i = 11; b[i] = 0; do { b[--i] = (char)('0' + v % 10); v /= 10; } while (v); ps(b + i); }

__attribute__((noinline)) static void copy64(const void *a, void *b, u32 n)
{
    __asm__ volatile("1: vldmia %0!,{d0-d7}\n vstmia %1!,{d0-d7}\n subs %2,%2,#64\n bne 1b"
                     : "+r"(a), "+r"(b), "+r"(n) : : "d0", "d1", "d2", "d3", "d4", "d5", "d6", "d7", "cc", "memory");
}

#define CHUNK 2880u                              /* samples copied and converted at a time: 11.5 kB */
static short iq[2 * CHUNK] __attribute__((aligned(64)));
#define HF(in, o, n, p, f, x) (wide ? fm_half16w(in, o, n, x) : fill ? fm_half16f(in, o, n, p, f) : fm_half16(in, o, n, p))
static u32 scales; static fl_t flv;                               /* how often the radio changed its own scaling (fm_half16w) */
#define OTHER (0x5A000u / 4u)                    /* the second receiver's buffer, in words from the first */
static signed char alt[CHUNK / 2] __attribute__((aligned(64)));
/* Each USB write is one record: this header, then the samples. seq counts halves since the start, lost ones included, so the
 * receiver knows where the holes are. The odd size makes every record end in a short packet: one record, one USB transfer. */
typedef struct { u32 magic, seq, bytes, late; } fmrec_t;      /* the same as fmrec_t in daemon/g2_live.c */
#define FM_FILL 0x4C4C4946u                       /* "FILL": a record without samples, see the main loop */
#define FILL_US 130u                             /* no more of them this close to the next half */
#define FM_MAGIC 0x32474D46u                      /* "FMG2" */
static signed char out[1][64 + HALF / 2] __attribute__((aligned(64)));      /* samples at +64, the header right before them */
static i32 rec_len = HALF / 2 + sizeof(fmrec_t); static u32 bad_io;

int c_main(u32 *sp)
{
    u32 secs = 0; if (sp[0] > 1) for (const char *p = (const char *)sp[2]; *p >= '0' && *p <= '9'; p++) secs = secs * 10 + (u32)(*p - '0');
    const int probe = sp[0] > 1 && *(const char *)sp[2] == 'p';
    if (!probe && (!secs || secs > 3600)) { ps("usage: pigeon_iq_direct SECONDS(1..3600) [raw | pick | 2 | pickf | 2f | f | pickw | 2w | w]\n"); return 1; }
    const int raw = sp[0] > 2 && *(const char *)sp[3] == 'r'; if (raw) rec_len = HALF / 2;
    const char how = sp[0] > 2 ? *(const char *)sp[3] : 0; const int lev = how == 'l', pick = how == 'p' || lev; fm_pick_t pk = { how == '2' };
    int fill = 0, wide = 0; fm_wide_t wv = {0}; if (sp[0] > 2) { const char *e = (const char *)sp[3]; while (e[0] && e[1]) e++; fill = *e == 'f'; wide = *e == 'w' || *e == 'v'; wv.bare = *e == 'v'; } fm_fill_t fv = {{0, 0}};
    i32 fd = sc(5, (i32)"/dev/mem", 04010000, 0, 0, 0, 0); if (fd < 0) { ps("open /dev/mem failed\n"); return 2; }
    i32 m = sc(192, 0, pick || pk.cur ? 0x87000 : 0x2D000, 1, 1, fd, (i32)(0xFAD40000u >> 12)); if (m < 0 && m > -4096) { ps("mmap failed\n"); return 3; }
    i32 ufd = sc(5, (i32)"/dev/usb-ffs/bulk10/ep2", 1, 0, 0, 0, 0); if (ufd < 0) { ps("open bulk10 failed\n"); return 4; }
    const volatile u32 *w = (const volatile u32 *)(u32)m;
    if (probe) {            /* "probe": how the radio fills its buffer. 32 places, 94 us apart; when each changes */
        static u32 ev[6000], last[32]; u32 ne = 0, t0 = us(), t;
        for (u32 k = 0; k < 32; k++) last[k] = w[k * 1440u] ^ w[k * 1440u + 1u];
        while (ne < 6000u && (t = us()) - t0 < 400000u) for (u32 k = 0; k < 32; k++) { u32 x = w[k * 1440u] ^ w[k * 1440u + 1u]; if (x != last[k]) { last[k] = x; ev[ne++] = (us() - t0) << 5 | k; if (ne == 6000u) break; } }
        for (u32 k = 0; k < ne; k++) { pd(ev[k] >> 5); ps(" "); pd(ev[k] & 31u); ps("\n"); }
        return 0;
    }
    i32 pr = 40;   /* below the radio's USB thread (irq/18-dwc3, real-time 50): at 50 the USB only moved while this program slept, and waiting
                     for it cost up to 140 ms in 2 s (measured 2026-12-21) */
    if (sc(156, 0, 1, (i32)&pr, 0, 0, 0) < 0) ps("no realtime priority\n");


    fm_prev16_t pv = {0, 0};
    u32 nfill = 0, n_reap = 0, t_reap = 0, n_work = 0, t_work = 0, spin = 0, h = 0, seq = 0, seq0 = 0, sent = 0, lost = 0, stalls = 0, late = 0, a_cp = 0, a_fm = 0, a_us = 0, mx = 0, wsent = 0, wlost = 0;
    u32 t0 = us(), win = t0, tb = 0;             /* tb: when the last taken half was completed */
    u32 mark = w[HALF + 8];                      /* first words of the other half: they change when half h is complete */
    for (;;) {
        u32 t = us(), n = t, waited = 0; int ok = 1;
        while (w[(h ^ 1u) * HALF + 8] == mark) { waited = 1; n = us(); if (n - t > 20000u) { ok = 0; break; } }
        n = us();
        if (waited) spin += n - t;
        if (!ok) stalls++;                       /* tb is kept: the hole is counted when samples come again */
        else if (!waited && tb && n - (tb + 1500u) > 1300u) {   /* too late, being overwritten: wait for a fresh one. Also taken (the
                                                                   difference wraps) when the mark changed before the half was due:
                                                                   the radio goes over its samples a second time 0.5-1.2 ms after
                                                                   writing them, which is not a new half */
            late++; mark = w[(h ^ 1u) * HALF + 8]; continue;
        } else {
            if (!waited && tb) { tb += 1500u; seq++; }
            else { if (tb) { u32 g = (n - tb + 750u) / 1500u; if (!g) g = 1; seq += g; lost += g - 1; wlost += g - 1; } tb = n; }
            /* Taken before the work, so a half that completes meanwhile is still noticed. */
            u32 next = w[h * HALF + 8];
            /* In pieces that fit the first-level cache: converting the whole half after copying it read it from memory again
               (copy 629 + convert 764 us of the 1500 a half lasts, measured 2026-12-21: every tenth half came too late). */
            u32 a = n, o = 0; static u32 rgh; signed char *const to = out[0] + 64; int swapped = 0;
            if (lev && wide) {                   /* by the envelope, for every piece (fm_level.h); the roughness every 8th half, for the goggles' bars only */
                const char *const s0 = (const char *)(u32)m + h * HALF * 4u;
                for (; o < HALF; o += CHUNK) {
                    static short lv[2][2 * FL_S] __attribute__((aligned(64))); copy64(s0 + o * 4u, lv[0], FL_S * 4u); copy64(s0 + (o + OTHER) * 4u, lv[1], FL_S * 4u);
                    const int sw = fl_pick(&flv, lv[0], lv[1], &pk.cur);
                    if (sw) { wv = (fm_wide_t){ .bare = wv.bare }; pk.changes++; }
                    copy64(s0 + (o + (pk.cur ? OTHER : 0u)) * 4u, iq, CHUNK * 4u); fm_half16w(iq, to + o / 2u, CHUNK, &wv); if (sw) to[o / 2u] = to[o / 2u + 1u];
                    if (!o && !(sent & 7u)) {          /* the receiver in use only: converting the other as well made every 8th half 160 us longer, and those came late. The other's figure is its last */
                        pk.r[pk.cur] = fm_rough(to + 16, CHUNK / 2u - 16u) * FP_AVG; const u32 r0 = pk.r[0] / FP_AVG >> 2, r1 = pk.r[1] / FP_AVG >> 2;
                        rgh = 0x20000000u | (r0 > 1023u ? 1023u : r0) | (r1 > 1023u ? 1023u : r1) << 10;
                    }
                }
                pk.half[pk.cur]++;
            } else if (pick && (!wide || !(sent & 7u))) {      /* wide: every 8th half (12 ms), there is no time for more (1213 us without, measured 2026-12-24); rgh stays in between */
                                                 /* the first piece from both receivers, then the rest from the better one */
                const int was = pk.cur; fm_prev16_t p2 = {0, 0}; fm_fill_t f2 = {{0, 0}}; fm_wide_t w2 = { .bare = wv.bare };
                copy64((const char *)(u32)m + (h * HALF + (was ? OTHER : 0u)) * 4u, iq, CHUNK * 4u); HF(iq, to, CHUNK, &pv, &fv, &wv);
                copy64((const char *)(u32)m + (h * HALF + (was ? 0u : OTHER)) * 4u, iq, CHUNK * 4u); HF(iq, alt, CHUNK, &p2, &f2, &w2);
                const u32 rm = fm_rough(to + 16, CHUNK / 2u - 16u), ro = fm_rough(alt + 16, CHUNK / 2u - 16u);
                if (fm_pick(&pk, was ? ro : rm, was ? rm : ro) != was) { copy64(alt, to, CHUNK / 2u & ~63u); for (u32 k = CHUNK / 2u & ~63u; k < CHUNK / 2u; k++) to[k] = alt[k]; pv = p2; fv = f2; wv = w2; swapped = 1; }
                { u32 r0 = (was ? ro : rm) >> (3 - wide), r1 = (was ? rm : ro) >> (3 - wide); rgh = 0x20000000u | (r0 > 1023u ? 1023u : r0) | (r1 > 1023u ? 1023u : r1) << 10; }
                o = CHUNK;
            }
            for (; o < HALF; o += CHUNK) { copy64((const char *)(u32)m + (h * HALF + o + (pk.cur ? OTHER : 0u)) * 4u, iq, CHUNK * 4u); HF(iq, to + o / 2u, CHUNK, &pv, &fv, &wv); }
            if (wide) { scales += (u32)wv.drops; wv.drops = 0; }
            if (swapped) to[0] = to[1];          /* the first step ran from one receiver to the other */
            if (seq != seq0 + 1u) out[0][64] = 0;      /* first step after a hole means nothing */
            seq0 = seq; { fmrec_t *q = (fmrec_t *)(void *)(out[0] + 64 - sizeof(fmrec_t)); q->magic = FM_MAGIC; q->seq = seq; q->bytes = HALF / 2; q->late = (late > 255u ? 255u : late) << 20 | 0x80000000u | (pk.cur ? 0x40000000u : 0u) | (wide ? 0x10000000u : 0u) | rgh; }
            /* Bit 28: samples of fm_half16w, 64 = pi. The rest is for the two bars. Bit 31: bit 30 says which receiver this half came from. Bit 29 (pick only): bits 0..9 and 10..19 are this half's
               roughness of the first and the second receiver, / 8 (fm_pick.h; of two views of the same picture the rougher is the noisier). */ u32 b = us();
            /* A plain write: it sleeps exactly while the USB carries the record and is woken by the USB thread itself. (Queued
               writes are reported through a kernel worker that runs as an ordinary program: waiting for one took over 0.6 ms
               52 times in 8 s and cost a quarter of the lost halves, measured 2026-12-21. A timed sleep is no use either: the
               radio's Linux wakes only on its 10 ms tick.) The sleep also keeps this program under Linux's 95 % real-time limit. */
            i32 wr = sc(4, ufd, (i32)(out[0] + 64 - (raw ? 0 : sizeof(fmrec_t))), rec_len, 0, 0, 0); u32 y = us();
            if (wr != rec_len) { bad_io++; if (wr < 0 && wr != -4) { ps("usb write failed\n"); break; } }
            if (y - b > 600u) { n_reap++; t_reap += y - b; }
            /* Until the next half is nearly due: sleep in small USB writes (a 16-byte record the receiver ignores) instead of
               watching the mark. Watching it all the time used over 95 % of the processor, and Linux then stops a real-time
               program for the rest of the second: 33 ms each second, 22 halves (measured 2026-12-21). */
            if (!raw) while ((i32)(tb + 1500u - us()) > (i32)FILL_US) { static const fmrec_t f = { FM_FILL, 0, 0, 0 }; if (sc(4, ufd, (i32)&f, sizeof f, 0, 0, 0) != sizeof f) break; nfill++; }
            if (b - n > 1500u) { n_work++; t_work += b - n; }
            u32 e = us(); a_cp += a - n; a_fm += b - a; a_us += e - b; if (e - n > mx) mx = e - n;
            sent++; wsent++; h ^= 1u; mark = next;
        }
        if (!ok) mark = w[(h ^ 1u) * HALF + 8];
        if (us() - win > 2000000u) {
            ps("[iq_direct] halves="); pd(wsent); ps(" lost="); pd(wlost); ps(" stalls="); pd(stalls); ps(" late="); pd(late); ps(" bad_io="); pd(bad_io);
            if (pick) { ps(" rx1="); pd(pk.half[0]); ps(" rx2="); pd(pk.half[1]); ps(" changes="); pd(pk.changes); ps(" scale_changes="); pd(scales); scales = 0; ps(" rough="); pd(pk.r[0] / FP_AVG); ps("/"); pd(pk.r[1] / FP_AVG); pk.half[0] = pk.half[1] = pk.changes = 0; }
            if (wsent) { ps(" copy_us="); pd(a_cp / wsent); ps(" fm_us="); pd(a_fm / wsent); ps(" usb_us="); pd(a_us / wsent); }
            ps(" worst_us="); pd(mx); if (wsent) { ps(" spin_us="); pd(spin / wsent); } ps(" slow: work "); pd(n_work); ps("/"); pd(t_work / 1000u); ps("ms fill "); pd(nfill); nfill = 0; { static u32 c0, w0; u32 c = cpu_us(), x = us(); if (w0) { ps(" cpu "); pd((c - c0) / ((x - w0) / 100u)); ps("%"); } c0 = c; w0 = x; } ps(" usb "); pd(n_reap); ps("/"); pd(t_reap / 1000u); ps("ms\n"); spin = n_reap = t_reap = n_work = t_work = 0;
            wsent = wlost = a_cp = a_fm = a_us = mx = late = 0; win = us();
            i32 f = sc(5, (i32)"/tmp/pigeon_stop", 0, 0, 0, 0, 0); if (f >= 0) { sc(6, f, 0, 0, 0, 0, 0); break; }
            if (win - t0 > secs * 1000000u) break;
        }
    }
    ps("[iq_direct] done, halves "); pd(sent); ps(" lost "); pd(lost); ps("\n");
    return 0;
}
__attribute__((naked)) void _start(void) { __asm__ volatile("mov r0, sp\n bl c_main\n mov r7, #248\n svc #0"); }
