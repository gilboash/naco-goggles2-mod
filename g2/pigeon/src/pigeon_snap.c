/* pigeon_snap.c - snapshots of the radio's receive buffers, to see which carry the same signal. Receive only, read only.
 *
 * The radio firmware's memory table lists three areas in a row: 0xFAD40000 (chain 0, the one pigeon_iq_direct reads), 0xFAD9A000
 * and 0xFADF4000; the second was seen changing like samples (2026-12-22). Each snapshot copies the same 16 kB stretch (4096 IQ16
 * samples, 0.27 ms) of all three, one right after the other, and sends them as one record on USB bulk10:
 *   { magic "SNAP", index, offset in bytes, microseconds } + 3 x 16384 bytes.     The goggles record them with pigeon_iq_rec.
 * usage: pigeon_snap COUNT(1..2000)
 * build: as pigeon_iq_direct (build_live.sh), without NEON flags needed. */
typedef unsigned int u32; typedef int i32;
#define N 16384u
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
static void cp(const volatile u32 *a, u32 *b, u32 words) { for (u32 i = 0; i < words; i++) b[i] = a[i]; }
static u32 rec[4 + 3 * N / 4] __attribute__((aligned(64)));
int c_main(u32 *sp)
{
    u32 cnt = 0; if (sp[0] > 1) for (const char *p = (const char *)sp[2]; *p >= '0' && *p <= '9'; p++) cnt = cnt * 10 + (u32)(*p - '0');
    if (!cnt || cnt > 2000) { ps("usage: pigeon_snap COUNT(1..2000)\n"); return 1; }
    i32 fd = sc(5, (i32)"/dev/mem", 04010000, 0, 0, 0, 0); if (fd < 0) { ps("open /dev/mem failed\n"); return 2; }
    i32 m = sc(192, 0, 0xE1000, 1, 1, fd, (i32)(0xFAD40000u >> 12)); if (m < 0 && m > -4096) { ps("mmap failed\n"); return 3; }   /* PROT_READ */
    i32 ufd = sc(5, (i32)"/dev/usb-ffs/bulk10/ep2", 1, 0, 0, 0, 0); if (ufd < 0) { ps("open bulk10 failed\n"); return 4; }
    const volatile u32 *w = (const volatile u32 *)(u32)m; u32 sent = 0;
    for (u32 i = 0; i < cnt; i++) {
        const u32 off = (i * 7u % 41u) * 0x1000u;                  /* 0 .. 0x28000, the buffers are 0x2D000 long */
        rec[0] = 0x50414E53u; rec[1] = i; rec[2] = off; rec[3] = us();
        cp(w + off / 4u, rec + 4, N / 4u); cp(w + (0x5A000u + off) / 4u, rec + 4 + N / 4u, N / 4u); cp(w + (0xB4000u + off) / 4u, rec + 4 + 2u * N / 4u, N / 4u);
        if (sc(4, ufd, (i32)rec, sizeof rec, 0, 0, 0) == (i32)sizeof rec) sent++;
        i32 ts[2] = { 0, 15000000 }; sc(162, (i32)ts, 0, 0, 0, 0, 0);
    }
    ps("[snap] done\n"); return sent == cnt ? 0 : 5;
}
__attribute__((naked)) void _start(void) { __asm__ volatile("mov r0, sp\n bl c_main\n mov r7, #248\n svc #0"); }
