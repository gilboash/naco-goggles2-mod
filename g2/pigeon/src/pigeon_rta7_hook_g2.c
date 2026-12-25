/*
 * pigeon_rta7_hook_g2.c — g2 fork of OpenDJI sdr/pigeon_rta7_hook.c (MIT, (c) 2026
 * LAP87; see src/daemon/LICENSE.OpenDJI). Base: the 81.97 M1 hook (NF spans empty,
 * tail-call 0x10074808, linked at 0x1027D560 via pigeon_rta7_hook_8197.ld).
 * g2 addition: a READ-ONLY phase-bucketed memory sampler ("watch") inside the
 * CMD_STREAM loop. It never writes radio memory: it reads a block of RTOS RAM through
 * a fault-safe path every Nth DMA half and files it by that half's IQ peak into
 * strong/dead buckets in the shared DDR mailbox (0x0F80F000..0x0F824000).
 *
 * Watch mailbox fields (second cache line):
 *   mb[16] W_ADDR  (0 = off)       mb[17] W_WORDS (<= 4096)
 *   mb[18] W_HI    peak >= HI -> strong bucket
 *   mb[19] W_LO    peak <= LO -> dead bucket (between -> ignored)
 *   mb[20] n strong samples   mb[21] n dead samples   mb[22] n ignored
 *   mb[23] read faults        mb[24] peak-log index   mb[25] sample every N halves
 *   mb[26] half divider (internal)  mb[27] event count  mb[28] mode (0 buckets, 1 event log)
 *   mb[29] passive watch on idle hook calls (1 run, 2 flush+stop); phase from 0xFAD40000
 * Buffers: PLOG 0x0F80F000 (1024 u32: peak | bucket<<30), HI vals 0x0F810000,
 *   LO vals 0x0F814000, HI-unstable u8 0x0F818000, LO-unstable u8 0x0F819000,
 *   scratch 0x0F820000. Event mode (mb[28]=1): events 0x0F810000 (8192 x 8 B),
 *   previous block 0x0F824000. (Bucket-mode change counts were dropped for size.)
 */
/*
 * pigeon_rta7_hook.c — Read-only v2 RTA7 (Cortex-A7 ARM32) mailbox hook with
 * VBAR Data Abort guard for DJI Goggles 2 (ZV900) Pigeon `cp_RTOS.bin`.
 *
 * Installed strictly in volatile RAM (`cp_analog_plain.img`, zero flash writes)
 * at 0x10230c00 (unused display test .text), hooked from 0x100786ac
 * (`bl 0x10074808` -> `bl 0x10230c00`).
 *
 * Shared non-secure DDR mailbox at 0x0F800000 (RW from Pigeon AP0 Linux):
 *   mb[0]:  tick counter
 *   mb[1]:  magic 0x50494732 ("PIG2")
 *   mb[2]:  cmd (0=idle, 1=PEEK32, 2=CAP_184K, 3=BURST, 4=STREAM_15M36,
 *                5=SET_NF, 6=STREAM_7M68)
 *   mb[3]:  src addr (or NF u16 for CMD_SET_NF)
 *   mb[4]:  count / halves limit / table mask
 *   mb[5]:  completed count or fault count
 *   mb[6]:  total wait loop iterations
 *   mb[7]:  timeouts
 *   mb[8]:  live ring write seq (consumed by pigeon_iq_tx)
 *   mb[9]:  last CMD_SET_NF value written
 *   mb[10]: active IQ16->IQ8 right-shift tier (0/2/4/6/8)
 *   mb[11]: last sampled peak |IQ16|
 *   mb[12]: halves where wait==0 (ring overrun/missed DMA half indicator)
 *   0x0F801000..0x0F804FFF: PEEK32 output buffer
 */

typedef unsigned int u32;

#define MB_BASE      0x0F800000U
#define MB_OUT_BASE  0x0F801000U
#define RING_BASE    0x0F000000U
#define RING_SLOTS   128U        /* 128 * 46,080 B = 5,898,240 B (192 ms @ 15.36 MSPS IQ8) */
#define HALF_WORDS   23040U      /* 0x16800 = 92,160 B IQ16 = 46,080 B IQ8 = 1.5 ms @ 15.36 MSPS */
#define HALF_IQ8_B   46080U
#define HALF_IQ8_7M  23040U      /* 11,520 samples * 2 B IQ8 = 1.5 ms @ 7.68 MSPS */
#define MB_MAGIC     0x50494732U /* "PIG2" */
#define CMD_PEEK32      1U
#define CMD_CAP_184K    2U
#define CMD_BURST       3U       /* mb[3]=src, mb[4]=n_halves (<=64) -> RING_BASE */
#define CMD_STREAM      4U       /* bounded continuous 15.36 MSPS ring */
#define CMD_SET_NF      5U       /* mb[3]=nf_u16 (0x08ec..0x0adf): update RTOS + X164 tables */
#define CMD_STREAM_7M68 6U       /* bounded continuous 2x-decimated 7.68 MSPS ring */
#define MAX_STREAM_HALVES 300U
#define DEF_STREAM_HALVES 200U
#define NF_MIN_58G   0x08ECU
#define NF_MAX_58G   0x0ADFU
#define MAX_WORDS    4096U
#define CAP_WORDS    46080U      /* 0x2D000 = 184,320 B = full 3.0 ms RXDFE Chain 0 buffer */
#define FAULT_VAL    0xDEADFA01U
#define W_MAXW       4096U
#define W_PLOG       0x0F80F000U
#define W_HI         0x0F810000U
#define W_LO         0x0F814000U
#define W_HIF        0x0F818000U
#define W_LOF        0x0F819000U
#define W_CHG        0x0F81A000U
#define W_PREV       0x0F81B000U
#define W_SCR        0x0F820000U
#define W_EVT        0x0F810000U   /* event mode: 8192 x {u32 (sample<<12)|word, u32 value} */
#define W_EVPREV     0x0F824000U   /* event mode: previous block (u32 x n) */
#define W_EVMAX      8192U

static inline void dcache_clean_inv_line(u32 addr) {
    __asm__ volatile("mcr p15, 0, %0, c7, c14, 1" :: "r"(addr & ~63U) : "memory");
}

static inline void dcache_inv_line(u32 addr) {
    __asm__ volatile("mcr p15, 0, %0, c7, c6, 1" :: "r"(addr & ~63U) : "memory");
}

static inline void dsb_sy(void) {
    __asm__ volatile("dsb sy" ::: "memory");
}

__attribute__((naked))
static u32 safe_read32_asm(u32 addr, u32 *faulted) {
    __asm__ volatile(
        "push {r4-r6, lr}\n"
        "mov  r4, #0\n"
        "mrs  r5, cpsr\n"
        "cpsid iaf\n"
        "mrc  p15, 0, r6, c12, c0, 0\n"
        "adr  r2, 10f\n"
        "mcr  p15, 0, r2, c12, c0, 0\n"
        "isb\n"
        "dsb  sy\n"
        "mov  r3, r0\n"
        "ldr  r0, [r3]\n"
        "dsb  sy\n"
        "b    20f\n"
        "20:\n"
        "mcr  p15, 0, r6, c12, c0, 0\n"
        "isb\n"
        "msr  cpsr_c, r5\n"
        "str  r4, [r1]\n"
        "pop  {r4-r6, pc}\n"

        "dabt_trampoline:\n"
        "ldr  r0, =0xDEADFA01\n"
        "mov  r4, #1\n"
        "subs pc, lr, #4\n"

        ".balign 32\n"
        "10:\n"
        "b .\n" "b .\n" "b .\n" "b .\n"
        "b dabt_trampoline\n"
        "b .\n" "b .\n" "b .\n"
        ".ltorg\n"
    );
}

__attribute__((naked))
static void safe_write16_asm(u32 addr, u32 val, u32 *faulted) {
    (void)addr; (void)val; (void)faulted;
    __asm__ volatile(
        "push {r4-r7, lr}\n"
        "mov  r4, #0\n"
        "mrs  r5, cpsr\n"
        "cpsid iaf\n"
        "mrc  p15, 0, r6, c12, c0, 0\n"
        "mrc  p15, 0, r7, c3, c0, 0\n"
        "mvn  r3, #0\n"
        "mcr  p15, 0, r3, c3, c0, 0\n"
        "adr  r3, 30f\n"
        "mcr  p15, 0, r3, c12, c0, 0\n"
        "isb\n"
        "dsb  sy\n"
        "strh r1, [r0]\n"
        "dsb  sy\n"
        "mcr  p15, 0, r0, c7, c14, 1\n"
        "dsb  sy\n"
        "mcr  p15, 0, r6, c12, c0, 0\n"
        "mcr  p15, 0, r7, c3, c0, 0\n"
        "isb\n"
        "msr  cpsr_c, r5\n"
        "str  r4, [r2]\n"
        "pop  {r4-r7, pc}\n"

        "dabt_w_trampoline:\n"
        "mov  r4, #1\n"
        "subs pc, lr, #4\n"

        ".balign 32\n"
        "30:\n"
        "b .\n" "b .\n" "b .\n" "b .\n"
        "b dabt_w_trampoline\n"
        "b .\n" "b .\n" "b .\n"
    );
}

/* g2: fault-safe block read (read-only). Same VBAR data-abort guard as
 * safe_read32_asm, but one guard for up to 256 words. A faulting word reads
 * as 0xDEADFA01 and counts as a fault. Returns the fault count. Called in 64-word
 * chunks so interrupts are never masked for long. */
__attribute__((naked))
static u32 safe_read_block(u32 src, u32 dst, u32 n) {
    (void)src; (void)dst; (void)n;
    __asm__ volatile(
        "push {r4-r7, lr}\n"
        "mov  r4, #0\n"
        "mrs  r5, cpsr\n"
        "cpsid iaf\n"
        "mrc  p15, 0, r6, c12, c0, 0\n"
        "adr  r3, 50f\n"
        "mcr  p15, 0, r3, c12, c0, 0\n"
        "isb\n"
        "dsb  sy\n"
        "cmp  r2, #0\n"
        "beq  2f\n"
        "1:\n"
        "ldr  r7, [r0]\n"
        "add  r0, r0, #4\n"
        "str  r7, [r1], #4\n"
        "subs r2, r2, #1\n"
        "bne  1b\n"
        "2:\n"
        "dsb  sy\n"
        "mcr  p15, 0, r6, c12, c0, 0\n"
        "isb\n"
        "msr  cpsr_c, r5\n"
        "mov  r0, r4\n"
        "pop  {r4-r7, pc}\n"
        "dabt_blk:\n"
        "ldr  r7, =0xDEADFA01\n"
        "add  r4, r4, #1\n"
        "subs pc, lr, #4\n"
        ".balign 32\n"
        "50:\n"
        "b .\n" "b .\n" "b .\n" "b .\n"
        "b dabt_blk\n"
        "b .\n" "b .\n" "b .\n"
        ".ltorg\n"
    );
}

/* g2: read n words at addr into W_SCR in 64-word IRQ-off chunks; returns faults. */
static __attribute__((noinline)) u32 watch_read(u32 addr, u32 n) {
    u32 f = 0U;
    for (u32 off = 0U; off < n; off += 64U) {
        u32 m = n - off; if (m > 64U) m = 64U;
        f += safe_read_block(addr + off * 4U, W_SCR + off * 4U, m);
    }
    return f;
}

/* g2: one watch step for a DMA half with IQ peak `peak` (read-only sampler). */
static void watch_step(volatile u32 *mb, u32 peak) {
    u32 addr = mb[16] & ~3U;
    if (addr == 0U) return;
    u32 every = mb[25];
    if (every == 0U) every = 1U;
    u32 div = mb[26] + 1U;
    if (div < every) { mb[26] = div; return; }
    mb[26] = 0U;
    u32 n = mb[17];
    if (n == 0U || n > W_MAXW) n = (n == 0U) ? 1U : W_MAXW;
    u32 bucket = (peak >= mb[18]) ? 1U : ((peak <= mb[19]) ? 2U : 0U);
    volatile u32 *plog = (volatile u32 *)W_PLOG;
    u32 pi = mb[24];
    plog[pi & 1023U] = (peak & 0x3FFFFFFFU) | (bucket << 30);
    mb[24] = pi + 1U;
    if (mb[28] == 1U) {                     /* event mode: log every changed word */
        mb[23] = mb[23] + watch_read(addr, n);
        volatile u32 *scr = (volatile u32 *)W_SCR;
        volatile u32 *prv = (volatile u32 *)W_EVPREV;
        volatile u32 *ev  = (volatile u32 *)W_EVT;
        u32 ne = mb[27];
        if (pi == 0U) {
            for (u32 i = 0U; i < n; i++) prv[i] = scr[i];
        } else {
            for (u32 i = 0U; i < n; i++) {
                u32 v = scr[i];
                if (v != prv[i]) {
                    prv[i] = v;
                    if (ne < W_EVMAX) { ev[2U * ne] = (pi << 12) | i; ev[2U * ne + 1U] = v; }
                    ne++;
                }
            }
        }
        mb[27] = ne;
        mb[bucket == 1U ? 20U : (bucket == 2U ? 21U : 22U)] += 1U;
        return;
    }
    if (bucket == 0U) { mb[22] = mb[22] + 1U; return; }
    mb[23] = mb[23] + watch_read(addr, n);
    volatile u32 *scr  = (volatile u32 *)W_SCR;
    volatile u32 *vals = (volatile u32 *)(bucket == 1U ? W_HI : W_LO);
    volatile unsigned char *fl = (volatile unsigned char *)(bucket == 1U ? W_HIF : W_LOF);
    u32 idx = (bucket == 1U) ? 20U : 21U;
    if (mb[idx] == 0U) {
        for (u32 i = 0U; i < n; i++) { vals[i] = scr[i]; fl[i] = 0U; }
    } else {
        for (u32 i = 0U; i < n; i++) if (vals[i] != scr[i]) fl[i] = 1U;
    }
    mb[idx] = mb[idx] + 1U;
}

static void watch_flush(void) {
    for (u32 a = W_PLOG; a < W_SCR; a += 64U) dcache_clean_inv_line(a);
    dcache_clean_inv_line(MB_BASE + 64U);
    dsb_sy();
}

/* Fast 8-word burst copy + constant-shift ubfx IQ16 -> IQ8 pack + dcache clean:
 * five shift tiers (0, 2, 4, 6, 8) cover full signed IQ16 range cleanly. */
#define DEFINE_COPY_IQ8_SHIFT(SH) \
__attribute__((naked)) \
static void copy_half_iq8_sh##SH(u32 src_addr, u32 dst_addr) { \
    (void)src_addr; (void)dst_addr; \
    __asm__ volatile( \
        "push {r4-r11, lr}\n" \
        "mov  r2, #2880\n" \
        "1:\n" \
        "ldmia r0!, {r4-r11}\n" \
        "ubfx r3, r4, #" #SH ", #8\n" \
        "ubfx lr, r4, #" #SH "+16, #8\n" \
        "orr  r3, r3, lr, lsl #8\n" \
        "ubfx lr, r5, #" #SH ", #8\n" \
        "orr  r3, r3, lr, lsl #16\n" \
        "ubfx lr, r5, #" #SH "+16, #8\n" \
        "orr  r4, r3, lr, lsl #24\n" \
        "ubfx r3, r6, #" #SH ", #8\n" \
        "ubfx lr, r6, #" #SH "+16, #8\n" \
        "orr  r3, r3, lr, lsl #8\n" \
        "ubfx lr, r7, #" #SH ", #8\n" \
        "orr  r3, r3, lr, lsl #16\n" \
        "ubfx lr, r7, #" #SH "+16, #8\n" \
        "orr  r5, r3, lr, lsl #24\n" \
        "ubfx r3, r8, #" #SH ", #8\n" \
        "ubfx lr, r8, #" #SH "+16, #8\n" \
        "orr  r3, r3, lr, lsl #8\n" \
        "ubfx lr, r9, #" #SH ", #8\n" \
        "orr  r3, r3, lr, lsl #16\n" \
        "ubfx lr, r9, #" #SH "+16, #8\n" \
        "orr  r6, r3, lr, lsl #24\n" \
        "ubfx r3, r10, #" #SH ", #8\n" \
        "ubfx lr, r10, #" #SH "+16, #8\n" \
        "orr  r3, r3, lr, lsl #8\n" \
        "ubfx lr, r11, #" #SH ", #8\n" \
        "orr  r3, r3, lr, lsl #16\n" \
        "ubfx lr, r11, #" #SH "+16, #8\n" \
        "orr  r7, r3, lr, lsl #24\n" \
        "stmia r1!, {r4-r7}\n" \
        "subs r2, r2, #1\n" \
        "bne  1b\n" \
        "mov  r2, #720\n" \
        "2:\n" \
        "sub  r1, r1, #64\n" \
        "mcr  p15, 0, r1, c7, c14, 1\n" \
        "subs r2, r2, #1\n" \
        "bne  2b\n" \
        "pop  {r4-r11, pc}\n" \
    ); \
}

/* 2x decimated 7.68 MSPS copy: takes even samples r4, r6, r8, r10 -> 8 B out per 32 B in */
#define DEFINE_COPY_IQ8_7M_SHIFT(SH) \
__attribute__((naked)) \
static void copy_half_iq8_7m_sh##SH(u32 src_addr, u32 dst_addr) { \
    (void)src_addr; (void)dst_addr; \
    __asm__ volatile( \
        "push {r4-r11, lr}\n" \
        "mov  r2, #2880\n" \
        "1:\n" \
        "ldmia r0!, {r4-r11}\n" \
        "ubfx r3, r4, #" #SH ", #8\n" \
        "ubfx lr, r4, #" #SH "+16, #8\n" \
        "orr  r3, r3, lr, lsl #8\n" \
        "ubfx lr, r6, #" #SH ", #8\n" \
        "orr  r3, r3, lr, lsl #16\n" \
        "ubfx lr, r6, #" #SH "+16, #8\n" \
        "orr  r4, r3, lr, lsl #24\n" \
        "ubfx r3, r8, #" #SH ", #8\n" \
        "ubfx lr, r8, #" #SH "+16, #8\n" \
        "orr  r3, r3, lr, lsl #8\n" \
        "ubfx lr, r10, #" #SH ", #8\n" \
        "orr  r3, r3, lr, lsl #16\n" \
        "ubfx lr, r10, #" #SH "+16, #8\n" \
        "orr  r5, r3, lr, lsl #24\n" \
        "stmia r1!, {r4, r5}\n" \
        "subs r2, r2, #1\n" \
        "bne  1b\n" \
        "mov  r2, #360\n" \
        "2:\n" \
        "sub  r1, r1, #64\n" \
        "mcr  p15, 0, r1, c7, c14, 1\n" \
        "subs r2, r2, #1\n" \
        "bne  2b\n" \
        "pop  {r4-r11, pc}\n" \
    ); \
}

DEFINE_COPY_IQ8_SHIFT(0)
DEFINE_COPY_IQ8_SHIFT(2)
DEFINE_COPY_IQ8_SHIFT(4)
DEFINE_COPY_IQ8_SHIFT(6)
DEFINE_COPY_IQ8_SHIFT(8)

DEFINE_COPY_IQ8_7M_SHIFT(0)
DEFINE_COPY_IQ8_7M_SHIFT(2)
DEFINE_COPY_IQ8_7M_SHIFT(4)
DEFINE_COPY_IQ8_7M_SHIFT(6)
DEFINE_COPY_IQ8_7M_SHIFT(8)

static u32 pick_iq_shift_tier(const volatile u32 *s, u32 *peak_out) {
    u32 peak = 0U;
    for (u32 i = 0U; i < 16U; i++) {
        u32 w = s[i * 1400U];
        int vi = (short)(w & 0xFFFFU);
        int vq = (short)(w >> 16);
        u32 ai = (u32)(vi < 0 ? -vi : vi);
        u32 aq = (u32)(vq < 0 ? -vq : vq);
        if (ai > peak) peak = ai;
        if (aq > peak) peak = aq;
    }
    *peak_out = peak;
    if (peak <= 80U) return 0U;
    if (peak <= 320U) return 2U;
    if (peak <= 1280U) return 4U;
    if (peak <= 5120U) return 6U;
    return 8U;
}

typedef struct {
    u32 base;
    u32 count;
} nf_span_t;

static const nf_span_t g_rtos_nf_spans[] = { {0u, 0u} };

static const nf_span_t g_x164_nf_spans[] = { {0u, 0u} };

static u32 write_nf_spans(const nf_span_t *spans, u32 n_spans, unsigned short nf) {
    u32 faults = 0U;
    for (u32 i = 0; i < n_spans; i++) {
        u32 addr = spans[i].base;
        u32 cnt  = spans[i].count;
        for (u32 k = 0; k < cnt; k++) {
            u32 f = 0U;
            safe_write16_asm(addr + k * 2U, (u32)nf, &f);
            faults += f;
        }
    }
    return faults;
}

void rta7_hook_body(void) {
    ((void (*)(void))0x10074808U)();

    volatile u32 *mb = (volatile u32 *)MB_BASE;
    dcache_inv_line(MB_BASE);
    dcache_inv_line(MB_BASE + 64U);
    dsb_sy();

    mb[0] = mb[0] + 1U;
    mb[1] = MB_MAGIC;

    u32 cmd = mb[2];
    if (cmd == CMD_PEEK32) {
        u32 src = mb[3] & ~3U;
        u32 cnt = mb[4];
        if (cnt > MAX_WORDS) cnt = MAX_WORDS;
        volatile u32 *dst = (volatile u32 *)MB_OUT_BASE;
        u32 faults = 0U;
        for (u32 i = 0; i < cnt; i++) {
            u32 f = 0U;
            dst[i] = safe_read32_asm(src + i * 4U, &f);
            faults += f;
        }
        for (u32 off = 0; off < cnt * 4U; off += 64U) {
            dcache_clean_inv_line(MB_OUT_BASE + off);
        }
        mb[5] = faults;
        mb[2] = 0U;
    } else if (cmd == CMD_CAP_184K) {
        u32 src = mb[3] & ~3U;
        volatile u32 *s = (volatile u32 *)src;
        volatile u32 *d = (volatile u32 *)MB_OUT_BASE;
        for (u32 i = 0; i < CAP_WORDS; i++) {
            d[i] = s[i];
        }
        for (u32 off = 0; off < CAP_WORDS * 4U; off += 64U) {
            dcache_clean_inv_line(MB_OUT_BASE + off);
        }
        mb[5] = 0U;
        mb[2] = 0U;
    } else if (cmd == CMD_BURST || cmd == CMD_STREAM || cmd == CMD_STREAM_7M68) {
        u32 is_7m68 = (cmd == CMD_STREAM_7M68);
        u32 is_stream = (cmd == CMD_STREAM || is_7m68);
        u32 src = mb[3] & ~3U;
        u32 limit = mb[4];
        if (!is_stream) {
            if (limit > RING_SLOTS) limit = RING_SLOTS;
        } else {
            if (limit == 0U) limit = DEF_STREAM_HALVES;
            if (limit > MAX_STREAM_HALVES) limit = MAX_STREAM_HALVES;
        }

        const volatile u32 *s = (const volatile u32 *)src;
        u32 h0_a = s[HALF_WORDS - 2U], h0_b = s[HALF_WORDS - 1U];
        u32 h1_a = s[CAP_WORDS - 2U],  h1_b = s[CAP_WORDS - 1U];
        u32 seq = 0U, total_wait = 0U, timeouts = 0U, zero_wait = 0U;
        u32 stride = is_7m68 ? HALF_IQ8_7M : HALF_IQ8_B;

        for (u32 n = 0; n < limit; n++) {
            u32 half = n & 1U;
            u32 t_idx = half ? (CAP_WORDS - 2U) : (HALF_WORDS - 2U);
            u32 pa = half ? h1_a : h0_a;
            u32 pb = half ? h1_b : h0_b;
            u32 w = 0U;
            while (w < 600000U) {
                u32 ca = s[t_idx];
                u32 cb = s[t_idx + 1U];
                if (ca != pa || cb != pb) {
                    if (half) { h1_a = ca; h1_b = cb; }
                    else      { h0_a = ca; h0_b = cb; }
                    break;
                }
                w++;
            }
            if (w == 0U) zero_wait++;
            if (w >= 600000U) {
                timeouts++;
                if (timeouts >= 4U) break;
            }
            total_wait += w;
            u32 slot = seq & (RING_SLOTS - 1U);
            u32 dst = RING_BASE + slot * stride;
            u32 half_addr = src + (half ? (HALF_WORDS * 4U) : 0U);
            u32 peak = 0U;
            u32 sh = pick_iq_shift_tier((const volatile u32 *)half_addr, &peak);
            mb[10] = sh;
            mb[11] = peak;
            if (is_stream) watch_step(mb, peak);
            if (is_7m68) {
                if (sh == 0U)      copy_half_iq8_7m_sh0(half_addr, dst);
                else if (sh == 2U) copy_half_iq8_7m_sh2(half_addr, dst);
                else if (sh == 4U) copy_half_iq8_7m_sh4(half_addr, dst);
                else if (sh == 6U) copy_half_iq8_7m_sh6(half_addr, dst);
                else               copy_half_iq8_7m_sh8(half_addr, dst);
            } else {
                if (sh == 0U)      copy_half_iq8_sh0(half_addr, dst);
                else if (sh == 2U) copy_half_iq8_sh2(half_addr, dst);
                else if (sh == 4U) copy_half_iq8_sh4(half_addr, dst);
                else if (sh == 6U) copy_half_iq8_sh6(half_addr, dst);
                else               copy_half_iq8_sh8(half_addr, dst);
            }
            seq++;
            mb[8] = seq;
            mb[5] = seq;
            mb[6] = total_wait;
            mb[7] = timeouts;
            mb[12] = zero_wait;
            dcache_clean_inv_line(MB_BASE);
            dsb_sy();

            if (is_stream) {
                dcache_inv_line(MB_BASE);
                dsb_sy();
                if (mb[2] != cmd) break;
            }
        }
        mb[5] = seq;
        mb[6] = total_wait;
        mb[7] = timeouts;
        mb[12] = zero_wait;
        if (is_stream && mb[16] != 0U) watch_flush();
        mb[2] = 0U;
    } else if (cmd == CMD_SET_NF) {
        u32 nf = mb[3];
        u32 mask = mb[4];
        if (mask == 0U) mask = 3U;
        if (nf >= NF_MIN_58G && nf <= NF_MAX_58G) {
            u32 faults = 0U;
            if (mask & 1U) {
                faults += write_nf_spans(g_rtos_nf_spans,
                                         sizeof(g_rtos_nf_spans) / sizeof(g_rtos_nf_spans[0]),
                                         (unsigned short)nf);
            }
            if (mask & 2U) {
                faults += write_nf_spans(g_x164_nf_spans,
                                         sizeof(g_x164_nf_spans) / sizeof(g_x164_nf_spans[0]),
                                         (unsigned short)nf);
            }
            if (faults == 0U) mb[9] = nf;
            mb[5] = faults;
        } else {
            mb[5] = 0xFFFFFFFFU;
        }
        mb[2] = 0U;
    }

    /* g2 passive watch (mb[29]): sample on idle hook calls without blocking the task.
     * 1 = run, 2 = flush buffers and stop. Phase from the live Chain-0 RX buffer. */
    u32 pw = mb[29];
    if (pw != 0U && mb[2] == 0U) {
        if (pw == 1U) {
            u32 peak = 0U;
            (void)pick_iq_shift_tier((const volatile u32 *)0xFAD40000U, &peak);
            watch_step(mb, peak);
        } else {
            watch_flush();
            mb[29] = 0U;
            dcache_clean_inv_line(MB_BASE + 64U);
        }
    }

    dcache_clean_inv_line(MB_BASE);
    dsb_sy();
}

__attribute__((naked, section(".text.entry")))
void rta7_hook_entry(void) {
    __asm__ volatile(
        "push {r0-r7, r12, lr}\n"
        "bl rta7_hook_body\n"
        "pop  {r0-r7, r12, lr}\n"
        "ldr  pc, 1f\n"
        "1: .word 0x10074808\n"
    );
}
