/* pigeon_rtoswatch.c - which words of the RTOS's memory follow DJI's gain steps? Receive only, read only (all /dev/mem maps PROT_READ).
 *
 * Goes through 0x10380000..0x11400000 (the RTOS's data, after its code; plain memory, no device registers) 512 KB at a time (2 MB took longer to copy than a step lasts). For about 5 s per
 * piece: note the gain step (low / middle / top, from the second receiver's level), copy the piece, note the step again; a copy counts when
 * both agree and the copies before and after it are in the same step. Per word it keeps the value seen in each step and whether it ever differed within a step. Printed:
 *   F ADDR LOW MIDDLE TOP    a word that held one value per step, not the same in all three, over at least 3 visits of each step
 * (at most 150 per piece, the count is always given). Nothing is sent or stored on the radio.
 * usage: pigeon_rtoswatch
 * build: as pigeon_iq_direct (build_live.sh; NEON flags needed); host test of the bookkeeping: cc -DHOSTTEST */
typedef unsigned int u32; typedef int i32; typedef unsigned char u8;
#define PIECE 0x80000u
#define WORDS (PIECE / 4u)
static u32 val[3][WORDS]; static u8 flag[WORDS];        /* flag: bit k = seen in step k, bit 4+k = differed within step k */
static void clear(void) { for (u32 i = 0; i < WORDS; i++) flag[i] = 0; }
static void take(const u32 *buf, u32 words, u32 step)
{
    const u8 seen = (u8)(1u << step), diff = (u8)(16u << step); u32 *v = val[step];
    for (u32 i = 0; i < words; i++) { u8 f = flag[i]; if (!(f & seen)) { v[i] = buf[i]; flag[i] = f | seen; } else if (v[i] != buf[i]) flag[i] = f | diff; }
}
static int follows(u32 i) { return flag[i] == 7 && !(val[0][i] == val[1][i] && val[1][i] == val[2][i]); }
#ifdef HOSTTEST
#include <stdio.h>
#include <stdlib.h>
int main(void)
{
    static u32 buf[WORDS]; srand(1); for (u32 i = 0; i < WORDS; i++) buf[i] = (u32)rand();
    clear();
    for (u32 n = 0; n < 120; n++) {
        u32 step = n / 5 % 3; buf[1000] = 7 + 14 * step; buf[2000] = step == 2; buf[3000] = n; buf[4000] = n / 7 % 3; buf[5000] = (u32)rand();
        buf[6000] = step == 1 && n > 60 ? 9 : 4;                    /* follows only later on: must not count */
        if (n % 5 >= 2) take(buf, WORDS, step);                     /* as in the real loop: not right after a change */
    }
    u32 c = 0; for (u32 i = 0; i < WORDS; i++) if (follows(i)) { printf("F %u %u %u %u\n", i, val[0][i], val[1][i], val[2][i]); c++; }
    printf("%u followers (expected 2: words 1000 and 2000)\n", c); return c != 2;
}
#else
static inline i32 sc(i32 n, i32 a, i32 b, i32 c, i32 d, i32 e, i32 f)
{
    register i32 r7 __asm__("r7") = n; register i32 r0 __asm__("r0") = a; register i32 r1 __asm__("r1") = b;
    register i32 r2 __asm__("r2") = c; register i32 r3 __asm__("r3") = d; register i32 r4 __asm__("r4") = e;
    register i32 r5 __asm__("r5") = f;
    __asm__ volatile("svc #0" : "+r"(r0) : "r"(r7), "r"(r1), "r"(r2), "r"(r3), "r"(r4), "r"(r5) : "memory");
    return r0;
}
static u32 us(void) { i32 t[2]; sc(263, 1, (i32)t, 0, 0, 0, 0); return (u32)t[0] * 1000000u + (u32)t[1] / 1000u; }
static void nap(u32 ms) { i32 ts[2] = { 0, (i32)ms * 1000000 }; sc(162, (i32)ts, 0, 0, 0, 0, 0); }
static char ob[4096]; static u32 on;
static void fl(void) { if (on) sc(4, 1, (i32)ob, (i32)on, 0, 0, 0); on = 0; }
static void pc(char c) { if (on == sizeof ob) fl(); ob[on++] = c; }
static void ps(const char *p) { while (*p) pc(*p++); }
static void px(u32 v) { for (i32 s = 28; s >= 0; s -= 4) { u32 d = (v >> s) & 15u; pc((char)(d < 10 ? '0' + d : 'a' + d - 10)); } }
static void pd(u32 v) { char b[12]; int i = 11; b[i] = 0; do { b[--i] = (char)('0' + v % 10); v /= 10; } while (v); ps(b + i); }
static const volatile u32 *rx2; static u32 thr;
static u32 level(u32 *lim)
{
    u32 s = 0, c = 0;
    for (u32 k = 0; k < 512; k++) { u32 v = rx2[k * 90u]; i32 i = (short)v, q = (short)(v >> 16); if (i < 0) i = -i; if (q < 0) q = -q; s += (u32)(i + q); c += i >= 4090 || q >= 4090; }
    *lim = c; return s >> 9;
}
static u32 step(void) { u32 c, l = level(&c); return c > 40 ? 2u : l > thr ? 1u : 0u; }
static u32 bufs[2][WORDS] __attribute__((aligned(64)));
__attribute__((noinline)) static void copy64(const void *a, void *b, u32 n)
{
    __asm__ volatile("1: vldmia %0!,{d0-d7}\n vstmia %1!,{d0-d7}\n subs %2,%2,#64\n bne 1b"
                     : "+r"(a), "+r"(b), "+r"(n) : : "d0", "d1", "d2", "d3", "d4", "d5", "d6", "d7", "cc", "memory");
}
int c_main(u32 *sp)
{
    (void)sp;
    i32 fd = sc(5, (i32)"/dev/mem", 04010000, 0, 0, 0, 0); if (fd < 0) { ps("open /dev/mem failed\n"); fl(); return 2; }
    i32 m = sc(192, 0, 0x2D000, 1, 1, fd, (i32)(0xFAD9A000u >> 12)); if (m < 0 && m > -4096) { ps("mmap failed\n"); fl(); return 3; }
    rx2 = (const volatile u32 *)(u32)m;
    u32 lo = ~0u, hi = 0, top = 0;                                           /* where low and middle lie, from 1.5 s */
    for (u32 i = 0; i < 100; i++) { u32 c, l = level(&c); if (c > 40) top++; else { if (l < lo) lo = l; if (l > hi) hi = l; } nap(15); }
    ps("[rtoswatch] levels low "); pd(lo); ps(" middle "); pd(hi); ps(", top in "); pd(top); ps(" of 100\n");
    if (!top || top > 80 || hi < lo * 3u) { ps("[rtoswatch] the three steps are not there: stopped\n"); fl(); return 4; }
    for (thr = 1; thr * thr < lo * hi; thr++) ;                               /* halfway in dB */
    for (u32 a = 0x10380000u; a < 0x11400000u; a += PIECE) {
        const u32 n = PIECE;
        i32 q = sc(192, 0, (i32)n, 1, 1, fd, (i32)(a >> 12)); if (q < 0 && q > -4096) { ps("[rtoswatch] cannot map "); px(a); ps("\n"); continue; }
        clear(); u32 vis[3] = { 0, 0, 0 }, used = 0, all = 0, prev = 9, run = 0, k = 0, t0 = us(), slow = 0;
        while (us() - t0 < 5000000u) {
            u32 s1 = step(), t = us(); copy64((const void *)(u32)q, bufs[k], n); t = us() - t; if (t > slow) slow = t; u32 s2 = step(); all++;
            if (s1 != s2) prev = 9;
            else if (s1 != prev) { prev = s1; run = 0; }
            else { if (run >= 1) { if (run == 1) vis[s1]++; take(bufs[k ^ 1u], n / 4u, s1); used++; } run++; k ^= 1u; nap(4); continue; }
            k ^= 1u; nap(4);
        }
        u32 c = 0, ch = 0; for (u32 i = 0; i < n / 4u; i++) { if (flag[i] & 0x70) ch++; if (follows(i)) c++; }
        ps("[rtoswatch] "); px(a); ps(" copies "); pd(used); pc('/'); pd(all); ps(" slowest us "); pd(slow); ps(" visits "); pd(vis[0]); pc(' '); pd(vis[1]); pc(' '); pd(vis[2]); ps(" changing "); pd(ch); ps(" followers "); pd(c);
        if (vis[0] < 3 || vis[1] < 3 || vis[2] < 3) ps(" TOO FEW VISITS");
        pc('\n');
        c = 0; for (u32 i = 0; i < n / 4u && c < 150; i++) if (follows(i)) { ps("F "); px(a + i * 4u); pc(' '); px(val[0][i]); pc(' '); px(val[1][i]); pc(' '); px(val[2][i]); pc('\n'); c++; }
        fl(); sc(91, q, (i32)n, 0, 0, 0, 0);
    }
    ps("[rtoswatch] done\n"); fl(); return 0;
}
__attribute__((naked)) void _start(void) { __asm__ volatile("mov r0, sp\n bl c_main\n mov r7, #248\n svc #0"); }
#endif
