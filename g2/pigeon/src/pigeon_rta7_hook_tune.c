/*
 * pigeon_rta7_hook_tune.c - tune-only RTOS hook for Goggles 2 fw 81.97. Cut down from pigeon_rta7_hook_g2.c
 * (derived from OpenDJI sdr/pigeon_rta7_hook.c, MIT, (c) 2026 LAP87; see src/daemon/LICENSE.OpenDJI).
 *
 * No sample streaming: samples come from Pigeon Linux (pigeon_iq_direct), so this returns at once.
 * Mailbox 0x0F800000: [0] calls, [1] magic, [2] command (cleared when done), [3] [4] arguments, [5] faults / result.
 *   1 PEEK32    [3] address, [4] words (<= 1024) -> 0x0F801000
 *   5 SET_NF    [3] nf, [4] second nf (0: the same) -> the search channel pair in RAM. Takes effect at the next search start
 *               (DJI message 0x3F op 1, see pigeon_tune.c). Only writes when the pair there now is a 5.8 GHz pair, i.e. when
 *               the address really is the search context. [5]: 0 ok, 1 bad nf, 2 no such pair there, 3 fault.
 * Search context: 0x11150444 (literal at 0x102148fc); pair at +8/+10, read by the search-start builder 0x10215010.
 */
typedef unsigned int u32;
#define MB_BASE     0x0F800000U
#define MB_OUT_BASE 0x0F801000U
#define MB_MAGIC    0x50494732U
#define PAIR_ADDR   0x1115044CU
#define NF_MIN      2284U
#define NF_MAX      2739U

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

static int nf_ok(u32 nf) { return nf >= NF_MIN && nf <= NF_MAX; }

void rta7_hook_body(void)
{
    ((void (*)(void))0x10074808U)();                  /* the call this hook replaced */
    volatile u32 *mb = (volatile u32 *)MB_BASE;
    dcache_inv_line(MB_BASE); dsb_sy();
    mb[0] = mb[0] + 1U; mb[1] = MB_MAGIC;
    u32 cmd = mb[2], f = 0U;
    if (cmd == 1U) {
        u32 src = mb[3] & ~3U, n = mb[4], bad = 0U; volatile u32 *dst = (volatile u32 *)MB_OUT_BASE;
        if (n > 1024U) n = 1024U;
        for (u32 i = 0; i < n; i++) { dst[i] = safe_read32_asm(src + i * 4U, &f); bad += f; }
        for (u32 off = 0; off < n * 4U; off += 64U) dcache_clean_inv_line(MB_OUT_BASE + off);
        mb[5] = bad; mb[2] = 0U;
    } else if (cmd == 5U) {
        u32 a = mb[3], b = mb[4] ? mb[4] : a, r = 0U, now = safe_read32_asm(PAIR_ADDR, &f);
        if (!nf_ok(a) || !nf_ok(b)) r = 1U;
        else if (f) r = 3U;
        else if (!nf_ok(now & 0xFFFFU) || !nf_ok(now >> 16)) r = 2U;
        else {
            u32 g = 0U;
            safe_write16_asm(PAIR_ADDR, a, &f); safe_write16_asm(PAIR_ADDR + 2U, b, &g);
            if (f | g) r = 3U;
        }
        mb[5] = r; mb[2] = 0U;
    }
    dcache_clean_inv_line(MB_BASE); dsb_sy();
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
