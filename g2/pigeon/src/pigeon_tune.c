/* pigeon_tune.c - Pigeon Linux client for pigeon_rta7_hook_tune.c.
 *   pigeon_tune show              read the search channel pair (no change)
 *   pigeon_tune set NF [NF2]      write the pair in RAM only; the radio keeps its channel until the next search start
 *   pigeon_tune go                DJI's own "start search" message: it stops the search, reads the pair, starts again
 *   pigeon_tune tune NF [NF2]     set, check, go
 * go needs the message device, which dji_hdvt_gnd holds while it runs. NF = 2284 + (MHz - 5470), 2284..2739. Receive only.
 * build: as pigeon_iq_direct.c */
typedef unsigned int u32; typedef int i32;
static inline i32 sc(i32 n, i32 a, i32 b, i32 c, i32 d, i32 e, i32 f)
{
    register i32 r7 __asm__("r7") = n; register i32 r0 __asm__("r0") = a; register i32 r1 __asm__("r1") = b; register i32 r2 __asm__("r2") = c;
    register i32 r3 __asm__("r3") = d; register i32 r4 __asm__("r4") = e; register i32 r5 __asm__("r5") = f;
    __asm__ volatile("svc #0" : "+r"(r0) : "r"(r7), "r"(r1), "r"(r2), "r"(r3), "r"(r4), "r"(r5) : "memory"); return r0;
}
static void ps(const char *p) { u32 n = 0; while (p[n]) n++; sc(4, 1, (i32)p, (i32)n, 0, 0, 0); }
static void pd(u32 v) { char b[12]; int i = 11; b[i] = 0; do { b[--i] = (char)('0' + v % 10); v /= 10; } while (v); ps(b + i); }
static u32 num(const char *p) { u32 v = 0; while (*p >= '0' && *p <= '9' && v < 100000u) v = v * 10 + (u32)(*p++ - '0'); return *p ? 0 : v; }
static int is(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }
static volatile u32 *mb;
static int cmd(u32 c, u32 a, u32 b)
{
    for (int i = 0; i < 100 && mb[2]; i++) { i32 t[2] = {0, 10000000}; sc(162, (i32)t, 0, 0, 0, 0, 0); }
    if (mb[2]) return -1;
    mb[3] = a; mb[4] = b; mb[5] = 99; __asm__ volatile("dsb sy" ::: "memory"); mb[2] = c; __asm__ volatile("dsb sy" ::: "memory");
    for (int i = 0; i < 100 && mb[2]; i++) { i32 t[2] = {0, 10000000}; sc(162, (i32)t, 0, 0, 0, 0, 0); }
    if (mb[2]) { mb[2] = 0; return -1; }
    return (int)mb[5];
}
static u32 pair(void) { return cmd(1, 0x1115044C, 1) ? 0 : mb[0x400]; }
static void show(void) { int r = cmd(1, 0x1115044C, 1); u32 v = mb[0x400]; if (r) { ps(r < 0 ? "no answer from the hook\n" : "read fault\n"); return; } ps("pair "); pd(v & 0xffff); ps(" "); pd(v >> 16); ps("\n"); }
static int go(void)
{
    static const unsigned char m[9] = {0xCE, 0xFA, 0xED, 0xFE, 0x03, 0x40, 0x3F, 0x01, 0x00};
    i32 fd = sc(5, (i32)"/dev/dmi_msg_local_cmd", 1, 0, 0, 0, 0); if (fd < 0) { ps("message device busy\n"); return 6; }
    i32 r = sc(4, fd, (i32)m, 9, 0, 0, 0); sc(6, fd, 0, 0, 0, 0, 0);
    ps(r == 9 ? "search restarted\n" : "message not taken\n"); return r == 9 ? 0 : 7;
}
int c_main(u32 *sp)
{
    int n = (int)sp[0]; const char *a = n > 1 ? (const char *)sp[2] : "";
    if (is(a, "go") && n == 2) return go();
    int set = is(a, "set") || is(a, "tune"); u32 x = 0, y = 0;
    if (set) { if (n < 3 || n > 4) set = 0; else { x = num((const char *)sp[3]); y = n > 3 ? num((const char *)sp[4]) : x; } }
    if (!(is(a, "show") && n == 2) && !(set && x >= 2284 && x <= 2739 && y >= 2284 && y <= 2739)) { ps("usage: pigeon_tune show | set NF [NF2] | go | tune NF [NF2]  (2284..2739)\n"); return 1; }
    i32 fd = sc(5, (i32)"/dev/mem", 04010002, 0, 0, 0, 0); if (fd < 0) { ps("/dev/mem failed\n"); return 2; }
    i32 p = sc(192, 0, 0x2000, 3, 1, fd, 0x0F800); if (p < 0 && p > -4096) { ps("mmap failed\n"); return 3; }
    mb = (volatile u32 *)(u32)p;
    if (mb[1] != 0x50494732u) { ps("no hook\n"); return 4; }
    show(); if (!set) return 0;
    int r = cmd(5, x, y); u32 v = r ? 0 : pair();
    if (r || v != (x | y << 16)) { ps("set failed, code "); pd((u32)(r < 0 ? 100 : r)); ps("\n"); return 5; }
    show(); return is(a, "tune") ? go() : 0;
}
__attribute__((naked)) void _start(void) { __asm__ volatile("mov r0, sp\n bl c_main\n mov r7, #248\n svc #0"); }
