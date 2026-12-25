/*
 * pigeon_watch.c — g2 tool, derived from pigeon_peek.c (itself a g2 copy of OpenDJI
 * sdr/pigeon_peek.c, MIT, (c) 2026 LAP87; see src/daemon/LICENSE.OpenDJI).
 * Drives the READ-ONLY "watch" sampler in pigeon_rta7_hook_g2.c: configures the
 * watch fields, runs CMD_STREAM (no consumer needed; the IQ ring just wraps) for a
 * number of rounds, disables the watch, and saves the bucket buffers to a file.
 * It reads radio memory only through the hook; it writes only the shared DDR mailbox.
 *
 * Usage on Pigeon:
 *   pigeon_watch <0xaddr> <words<=4096> <hi_thr> <lo_thr> <every> <rounds> <outfile> [mode]
 *   mode bit0: 0 = strong/dead buckets, 1 = event log of every changed word.
 *   mode bit1: 0 = sample inside CMD_STREAM rounds (blocks the hooked task),
 *              1 = PASSIVE: sample on idle hook calls (~28/s); <rounds> = seconds.
 * Output file: 64 B header (mb[16..31]) + 0x11000 B region 0x0F80F000..0x0F820000
 *   (PLOG 4K | mode0: HI 16K, LO 16K, HIF 4K, LOF 4K | mode1: events 64K).
 */
typedef unsigned char u8;
typedef unsigned int u32;
typedef int i32;

#define SYS_write       4
#define SYS_open        5
#define SYS_close       6
#define SYS_mmap2       192
#define SYS_munmap      91
#define SYS_nanosleep   162
#define SYS_exit_group  248

#define O_RDWR    2
#define O_CREAT   0100
#define O_TRUNC   01000
#define O_SYNC    04010000
#define PROT_RW   3
#define MAP_SHARED 1

#define MB_PHYS   0x0F800000U
#define MB_SIZE   0x00030000U /* 4KB mailbox + 188KB output (fits 184,320 B atomic capture) */
#define RING_PHYS 0x0F000000U
#define HALF_BYTES 46080U
#define MB_MAGIC  0x50494732U

struct timespec { i32 tv_sec; i32 tv_nsec; };

static inline i32 sc3(i32 n, i32 a0, i32 a1, i32 a2) {
    register i32 r7 __asm__("r7") = n;
    register i32 r0 __asm__("r0") = a0;
    register i32 r1 __asm__("r1") = a1;
    register i32 r2 __asm__("r2") = a2;
    __asm__ volatile("svc #0" : "+r"(r0) : "r"(r7), "r"(r1), "r"(r2) : "memory");
    return r0;
}

static inline i32 sc6(i32 n, i32 a0, i32 a1, i32 a2, i32 a3, i32 a4, i32 a5) {
    register i32 r7 __asm__("r7") = n;
    register i32 r0 __asm__("r0") = a0;
    register i32 r1 __asm__("r1") = a1;
    register i32 r2 __asm__("r2") = a2;
    register i32 r3 __asm__("r3") = a3;
    register i32 r4 __asm__("r4") = a4;
    register i32 r5 __asm__("r5") = a5;
    __asm__ volatile("svc #0" : "+r"(r0) : "r"(r7), "r"(r1), "r"(r2), "r"(r3), "r"(r4), "r"(r5) : "memory");
    return r0;
}

static u32 xstrlen(const char *s) { u32 n = 0; while (s[n]) n++; return n; }
static void out_str(const char *s) { sc3(SYS_write, 1, (i32)s, (i32)xstrlen(s)); }
static void out_hex32(u32 v) {
    static const char h[] = "0123456789abcdef";
    char b[8];
    for (int i = 0; i < 8; i++) b[7 - i] = h[(v >> (i * 4)) & 0xf];
    sc3(SYS_write, 1, (i32)b, 8);
}

static u32 parse_u32(const char *s) {
    u32 v = 0;
    int base = 10;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) { base = 16; s += 2; }
    while (*s) {
        char c = *s++;
        u32 d;
        if (c >= '0' && c <= '9') d = (u32)(c - '0');
        else if (base == 16 && c >= 'a' && c <= 'f') d = (u32)(c - 'a' + 10);
        else if (base == 16 && c >= 'A' && c <= 'F') d = (u32)(c - 'A' + 10);
        else break;
        v = v * (u32)base + d;
    }
    return v;
}


#define CMD_STREAM 4U
#define SRC_CH0    0xFAD40000U
#define REG_OFF    0xF000U   /* 0x0F80F000 - MB_PHYS */
#define REG_LEN    0x11000U

static void zero_region(volatile u32 *p, u32 words) { for (u32 i = 0; i < words; i++) p[i] = 0U; }

int c_main(int argc, char **argv) {
    if (argc < 8) {
        out_str("usage: pigeon_watch <0xaddr> <words> <hi> <lo> <every> <rounds> <outfile>\n");
        return 1;
    }
    u32 addr = parse_u32(argv[1]), words = parse_u32(argv[2]);
    u32 hi = parse_u32(argv[3]), lo = parse_u32(argv[4]);
    u32 every = parse_u32(argv[5]), rounds = parse_u32(argv[6]);
    u32 mode = (argc >= 9) ? parse_u32(argv[8]) : 0U;
    if (words == 0U || words > 4096U) { out_str("words 1..4096\n"); return 1; }

    i32 fd = sc3(SYS_open, (i32)"/dev/mem", O_RDWR | O_SYNC, 0);
    if (fd < 0) { out_str("open /dev/mem failed\n"); return 2; }
    i32 map = sc6(SYS_mmap2, 0, MB_SIZE, PROT_RW, MAP_SHARED, fd, (i32)(MB_PHYS >> 12));
    if (map < 0 && map > -4096) { out_str("mmap2 failed\n"); return 3; }
    volatile u32 *mb = (volatile u32 *)(u32)map;
    if (mb[1] != MB_MAGIC) { out_str("bad magic\n"); return 4; }
    if (mb[2] != 0U) { out_str("mailbox busy (stop iq_tx first): cmd="); out_hex32(mb[2]); out_str("\n"); return 5; }

    mb[16] = 0U;                       /* off while configuring */
    zero_region((volatile u32 *)((u32)map + REG_OFF), REG_LEN / 4U);
    mb[17] = words; mb[18] = hi; mb[19] = lo;
    mb[20] = 0U; mb[21] = 0U; mb[22] = 0U; mb[23] = 0U; mb[24] = 0U;
    mb[25] = every; mb[26] = 0U; mb[27] = 0U; mb[28] = mode & 1U; mb[29] = 0U;
    __asm__ volatile("dsb sy" ::: "memory");
    mb[16] = addr;
    __asm__ volatile("dsb sy" ::: "memory");

    struct timespec ts = {0, 5000000};
    u32 done_rounds = 0U;
    if (mode & 2U) {                             /* passive: sample on idle hook calls */
        struct timespec one = {1, 0};
        mb[29] = 1U;
        for (u32 r = 0; r < rounds; r++) { sc3(SYS_nanosleep, (i32)&one, 0, 0); done_rounds++; }
        mb[29] = 2U;                             /* hook flushes buffers, then clears */
        for (int i = 0; i < 400 && mb[29] != 0U; i++) sc3(SYS_nanosleep, (i32)&ts, 0, 0);
        if (mb[29] != 0U) { mb[29] = 0U; out_str("flush timeout\n"); }
        rounds = 0U;
    }
    for (u32 r = 0; r < rounds; r++) {
        mb[3] = SRC_CH0; mb[4] = 300U;
        __asm__ volatile("dsb sy" ::: "memory");
        mb[2] = CMD_STREAM;
        __asm__ volatile("dsb sy" ::: "memory");
        u32 ok = 0U;
        for (int i = 0; i < 400; i++) {            /* <= 2 s per 300-half round */
            if (mb[2] == 0U) { ok = 1U; break; }
            sc3(SYS_nanosleep, (i32)&ts, 0, 0);
        }
        if (!ok) { mb[2] = 0U; out_str("round timeout\n"); break; }
        done_rounds++;
    }
    mb[16] = 0U;
    __asm__ volatile("dsb sy" ::: "memory");

    out_str("rounds="); out_hex32(done_rounds);
    out_str(" strong="); out_hex32(mb[20]); out_str(" dead="); out_hex32(mb[21]);
    out_str(" mid="); out_hex32(mb[22]); out_str(" faults="); out_hex32(mb[23]);
    out_str(" plog="); out_hex32(mb[24]); out_str(" events="); out_hex32(mb[27]); out_str("\n");

    i32 ofd = sc3(SYS_open, (i32)argv[7], O_RDWR | O_CREAT | O_TRUNC, 0644);
    if (ofd < 0) { out_str("open outfile failed\n"); return 6; }
    sc3(SYS_write, ofd, (i32)((u32)map + 64U), 64);
    sc3(SYS_write, ofd, (i32)((u32)map + REG_OFF), (i32)REG_LEN);
    sc3(SYS_close, ofd, 0, 0);
    sc3(SYS_munmap, map, MB_SIZE, 0);
    sc3(SYS_close, fd, 0, 0);
    return 0;
}

__attribute__((naked)) void _start(void) {
    __asm__ volatile(
        "ldr r0, [sp]\n"
        "add r1, sp, #4\n"
        "bl c_main\n"
        "mov r7, #248\n"
        "svc #0\n"
    );
}
