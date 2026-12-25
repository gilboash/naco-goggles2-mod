/* pigeon_dspwatch.c - snapshots of the DSP's data in shared memory, each with the signal level at that moment, to find a word that follows
 * DJI's gain steps. Receive only, read only (all /dev/mem maps PROT_READ).
 *
 * Copied: 0x11604E40..0x11644E80 and 0x116D3200..0x116DB000, where cp_X164.bin's data blocks are loaded (tools/x164_map.py), every 20 ms; then
 * the lot is sent on USB bulk10. Record: { magic "DSPW", index, microseconds, 0, rx1 level, rx2 level (mean |I|+|Q| of 512 samples over the
 * last 3 ms), rx1 and rx2 samples at the limit, 8 zero words } + 0x40040 + 0x7E00 bytes. Read with tools/dsp_follow.py.
 * usage: pigeon_dspwatch COUNT(1..140)        140 = 4.2 s = 41 MB (30 ms apart in practice)
 *        pigeon_dspwatch COUNTg(1..72)        the gap between the two areas instead, 0x11644E80..0x116D3200 (no image block: working data?); magic "DSPG"
 * build: as pigeon_iq_direct (build_live.sh) */
typedef unsigned int u32; typedef int i32;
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
#define A1 0x11604E40u
#define N1 0x40040u
#define A2 0x116D3200u
#define N2 0x7E00u
#define A3 (A1 + N1)
#define N3 (A2 - A3)
#define IQW 46080u                               /* samples in a receive buffer (3 ms) */
static i32 fd;
static u32 map(u32 a, u32 n) { u32 pg = a & ~0xfffu; i32 m = sc(192, 0, (i32)((a - pg + n + 0xfffu) & ~0xfffu), 1, 1, fd, (i32)(pg >> 12)); return m < 0 && m > -4096 ? 0 : (u32)m + (a - pg); }
static void level(const volatile u32 *w, u32 *lev, u32 *lim)
{
    u32 s = 0, c = 0;
    for (u32 k = 0; k < 512; k++) { u32 v = w[k * 90u]; i32 i = (short)v, q = (short)(v >> 16); if (i < 0) i = -i; if (q < 0) q = -q; s += (u32)(i + q); c += i >= 4090 || q >= 4090; }
    *lev = s >> 9; *lim = c;
}
int c_main(u32 *sp)
{
    u32 cnt = 0; if (sp[0] > 1) for (const char *p = (const char *)sp[2]; *p >= '0' && *p <= '9'; p++) cnt = cnt * 10 + (u32)(*p - '0');
    const u32 gap = sp[0] > 1 && ((const char *)sp[2])[cnt > 99 ? 3 : cnt > 9 ? 2 : 1] == 'g', n1 = gap ? N3 : N1, n2 = gap ? 0 : N2, REC = 64u + n1 + n2;
    if (!cnt || cnt > (gap ? 72u : 140u)) { ps("usage: pigeon_dspwatch COUNT(1..140) | COUNTg(1..72)\n"); return 1; }
    fd = sc(5, (i32)"/dev/mem", 04010000, 0, 0, 0, 0); if (fd < 0) { ps("open /dev/mem failed\n"); return 2; }
    u32 a = map(gap ? A3 : A1, n1), b = map(A2, N2), r1 = map(0xFAD40000u, IQW * 4u), r2 = map(0xFAD9A000u, IQW * 4u); if (!a || !b || !r1 || !r2) { ps("mmap failed\n"); return 3; }
    i32 ufd = sc(5, (i32)"/dev/usb-ffs/bulk10/ep2", 1, 0, 0, 0, 0); if (ufd < 0) { ps("open bulk10 failed\n"); return 4; }
    i32 mem = sc(192, 0, (i32)(cnt * REC + 4096u), 3, 0x22, -1, 0); if (mem < 0 && mem > -4096) { ps("no memory\n"); return 5; }
    for (u32 o = 0; o < cnt * REC; o += 4096u) ((volatile char *)(u32)mem)[o] = 0;
    u32 worst = 0;
    for (u32 i = 0; i < cnt; i++) {
        u32 *r = (u32 *)((u32)mem + i * REC), t = us(); r[0] = gap ? 0x47505344u : 0x57505344u; r[1] = i; r[2] = t;
        level((const volatile u32 *)r1, r + 4, r + 6); level((const volatile u32 *)r2, r + 5, r + 7);
        copy64((const void *)a, r + 16, n1); if (n2) copy64((const void *)b, r + 16 + n1 / 4u, n2);
        u32 e = us() - t; if (e > worst) worst = e;
        i32 ts[2] = { 0, e < 19000u ? (i32)(20000u - e) * 1000 : 1000000 }; sc(162, (i32)ts, 0, 0, 0, 0, 0);
    }
    ps("[dspwatch] taken "); pd(cnt); ps(", slowest copy "); pd(worst); ps(" us\n");
    u32 bad = 0; for (u32 o = 0; o < cnt * REC; ) { u32 n = cnt * REC - o; if (n > 0x20000u) n = 0x20000u; if (sc(4, ufd, (i32)((u32)mem + o), (i32)n, 0, 0, 0) != (i32)n) bad++; o += n; }
    ps("[dspwatch] sent, failed writes "); pd(bad); ps("\n"); return bad ? 6 : 0;
}
__attribute__((naked)) void _start(void) { __asm__ volatile("mov r0, sp\n bl c_main\n mov r7, #248\n svc #0"); }
