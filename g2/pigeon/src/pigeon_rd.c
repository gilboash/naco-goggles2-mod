/* pigeon_rd.c - prints a piece of the DSP's data area in shared memory, to see whether an edited image arrives there. Read only (PROT_READ).
 * Only 0x11604e40..0x116db000, where cp_X164.bin's data blocks are loaded (tools/x164_map.py); anything else is refused.
 * usage: pigeon_rd HEXADDR HEXBYTES(4..1000, whole words)       output: one line of hex bytes in memory order
 * build: arm-none-eabi-gcc -mcpu=cortex-a7 -mfloat-abi=soft -marm -O2 -ffreestanding -nostdlib -static -fno-builtin -Wl,-Ttext=0x10000 */
typedef unsigned int u32; typedef int i32;
static inline i32 sc(i32 n, i32 a, i32 b, i32 c, i32 d, i32 e, i32 f)
{
    register i32 r7 __asm__("r7") = n; register i32 r0 __asm__("r0") = a; register i32 r1 __asm__("r1") = b;
    register i32 r2 __asm__("r2") = c; register i32 r3 __asm__("r3") = d; register i32 r4 __asm__("r4") = e;
    register i32 r5 __asm__("r5") = f;
    __asm__ volatile("svc #0" : "+r"(r0) : "r"(r7), "r"(r1), "r"(r2), "r"(r3), "r"(r4), "r"(r5) : "memory");
    return r0;
}
static void out(i32 fd, const char *p, u32 n) { sc(4, fd, (i32)p, (i32)n, 0, 0, 0); }
static u32 hex(const char *p, u32 *bad)
{
    u32 v = 0, n = 0;
    for (; *p; p++, n++) { char c = *p; if (c >= '0' && c <= '9') c -= '0'; else if (c >= 'a' && c <= 'f') c -= 'a' - 10; else { *bad = 1; return 0; } v = v << 4 | (u32)c; }
    if (!n || n > 8) *bad = 1;
    return v;
}
static char line[8194];
int c_main(u32 *sp)
{
    u32 bad = sp[0] != 3, a = 0, n = 0;
    if (!bad) { a = hex((const char *)sp[2], &bad); n = hex((const char *)sp[3], &bad); }
    if (bad || (a | n) & 3 || n < 4 || n > 0x1000 || a < 0x11604e40u || a > 0x116db000u - n) { out(2, "usage: pigeon_rd HEXADDR HEXBYTES (11604e40..116db000)\n", 56); return 1; }
    i32 fd = sc(5, (i32)"/dev/mem", 04010000, 0, 0, 0, 0); if (fd < 0) { out(2, "open failed\n", 12); return 2; }
    const u32 pg = a & ~0xfffu; i32 m = sc(192, 0, 0x2000, 1, 1, fd, (i32)(pg >> 12)); if (m < 0 && m > -4096) { out(2, "mmap failed\n", 12); return 3; }
    const volatile u32 *w = (const volatile u32 *)((u32)m + (a - pg));
    for (u32 i = 0; i < n / 4; i++) { u32 v = w[i]; for (u32 k = 0; k < 4; k++, v >>= 8) for (u32 h = 0; h < 2; h++) { u32 d = (v >> (h ? 0 : 4)) & 15; line[i * 8 + k * 2 + h] = (char)(d < 10 ? '0' + d : 'a' + d - 10); } }
    line[n * 2] = '\n'; out(1, line, n * 2 + 1); return 0;
}
__attribute__((naked)) void _start(void) { __asm__ volatile("mov r0, sp\n bl c_main\n mov r7, #248\n svc #0"); }
