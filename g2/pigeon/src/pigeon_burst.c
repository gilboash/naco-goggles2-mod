/* pigeon_burst.c - a short unbroken run of raw samples from BOTH receivers, for trying antenna combining offline.
 * Receive only, read only (the same /dev/mem map as pigeon_iq_direct, PROT_READ).
 *
 * The two buffers (chain 0 at 0xFAD40000, the second receiver at 0xFAD9A000, docs/G2-FINDINGS.md 2026-12-22) are written in a
 * circle, 3 ms a lap, in two halves of 1.5 ms. Each time a half is complete it is copied from both buffers into memory (IQ16,
 * 92160 bytes each); nothing else is done meanwhile, so COUNT halves in a row fit in time. Afterwards the lot is sent on USB
 * bulk10, one record per half:  { magic "BRST", index, microseconds when it was taken, 0 } + chain 0 + second receiver.
 * usage: pigeon_burst COUNT(1..230)        230 halves = 0.345 s = 42 MB
 * build: as pigeon_iq_direct (build_live.sh) */
typedef unsigned int u32; typedef int i32;
#define HALF 23040u                              /* complex samples (= 32-bit words) per half */
#define OTHER (0x5A000u / 4u)                    /* the second buffer, in words from the first */
static inline i32 sc(i32 n, i32 a, i32 b, i32 c, i32 d, i32 e, i32 f)
{
    register i32 r7 __asm__("r7") = n; register i32 r0 __asm__("r0") = a; register i32 r1 __asm__("r1") = b;
    register i32 r2 __asm__("r2") = c; register i32 r3 __asm__("r3") = d; register i32 r4 __asm__("r4") = e;
    register i32 r5 __asm__("r5") = f;
    __asm__ volatile("svc #0" : "+r"(r0) : "r"(r7), "r"(r1), "r"(r2), "r"(r3), "r"(r4), "r"(r5) : "memory");
    return r0;
}
static u32 us(void) { i32 t[2]; sc(263, 1, (i32)t, 0, 0, 0, 0); return (u32)t[0] * 1000000u + (u32)t[1] / 1000u; }
static void ps(const char *p) { u32 n = 0; while (p[n]) n++; sc(4, 2, (i32)p, (i32)n, 0, 0, 0); }
static void pd(u32 v) { char b[12]; int i = 11; b[i] = 0; do { b[--i] = (char)('0' + v % 10); v /= 10; } while (v); ps(b + i); }
__attribute__((noinline)) static void copy64(const void *a, void *b, u32 n)
{
    __asm__ volatile("1: vldmia %0!,{d0-d7}\n vstmia %1!,{d0-d7}\n subs %2,%2,#64\n bne 1b"
                     : "+r"(a), "+r"(b), "+r"(n) : : "d0", "d1", "d2", "d3", "d4", "d5", "d6", "d7", "cc", "memory");
}
#define REC (16u + 2u * HALF * 4u)
int c_main(u32 *sp)
{
    u32 cnt = 0; if (sp[0] > 1) for (const char *p = (const char *)sp[2]; *p >= '0' && *p <= '9'; p++) cnt = cnt * 10 + (u32)(*p - '0');
    if (!cnt || cnt > 230) { ps("usage: pigeon_burst COUNT(1..230)\n"); return 1; }
    i32 fd = sc(5, (i32)"/dev/mem", 04010000, 0, 0, 0, 0); if (fd < 0) { ps("open /dev/mem failed\n"); return 2; }
    i32 m = sc(192, 0, 0x87000, 1, 1, fd, (i32)(0xFAD40000u >> 12)); if (m < 0 && m > -4096) { ps("mmap failed\n"); return 3; }     /* PROT_READ */
    i32 ufd = sc(5, (i32)"/dev/usb-ffs/bulk10/ep2", 1, 0, 0, 0, 0); if (ufd < 0) { ps("open bulk10 failed\n"); return 4; }
    i32 mem = sc(192, 0, (i32)(cnt * REC + 4096u), 3, 0x22, -1, 0); if (mem < 0 && mem > -4096) { ps("no memory\n"); return 5; }      /* private, anonymous */
    for (u32 o = 0; o < cnt * REC; o += 4096u) ((volatile char *)(u32)mem)[o] = 0;             /* have the pages before the clock runs */
    i32 pr = 40; if (sc(156, 0, 1, (i32)&pr, 0, 0, 0) < 0) ps("no realtime priority\n");
    const volatile u32 *w = (const volatile u32 *)(u32)m; u32 h = 0, mark = w[HALF + 8], worst = 0, tmo = 0;
    for (u32 i = 0; i < cnt; i++) {
        u32 t = us(); while (w[(h ^ 1u) * HALF + 8] == mark) if (us() - t > 20000u) { tmo++; break; }
        u32 n = us(), next = w[h * HALF + 8]; u32 *r = (u32 *)((u32)mem + i * REC);
        r[0] = 0x54535242u; r[1] = i; r[2] = n; r[3] = 0;
        copy64((const char *)(u32)m + h * HALF * 4u, r + 4, HALF * 4u);
        copy64((const char *)(u32)m + (OTHER + h * HALF) * 4u, r + 4 + HALF, HALF * 4u);
        u32 e = us() - n; if (e > worst) worst = e;
        h ^= 1u; mark = next;
    }
    ps("[burst] taken "); pd(cnt); ps(" halves, slowest copy "); pd(worst); ps(" us, timeouts "); pd(tmo); ps("\n");
    u32 bad = 0; for (u32 i = 0; i < cnt; i++) if (sc(4, ufd, (i32)((u32)mem + i * REC), (i32)REC, 0, 0, 0) != (i32)REC) bad++;
    ps("[burst] sent, failed writes "); pd(bad); ps("\n"); return bad ? 6 : 0;
}
__attribute__((naked)) void _start(void) { __asm__ volatile("mov r0, sp\n bl c_main\n mov r7, #248\n svc #0"); }
