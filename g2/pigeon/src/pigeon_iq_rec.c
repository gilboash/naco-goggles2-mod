/*
 * pigeon_iq_rec.c — g2 E3T-side recorder for the Pigeon bulk10 stream.
 *
 * Claims usbfs interface 10 on the Pigeon (2ca3:5002) and writes everything read
 * from bulk IN ep 0x8b to a file, up to max_bytes. Pairs with pigeon_iq_raw "raw"
 * mode for spectrum diagnostics (host: g2/tools/iq_raw_spectrum.py). Read-only on
 * the radio side. Do not run while pigeon_sdr_daemon holds the interface.
 *
 * Usage (E3T):  pigeon_iq_rec <usb_devnode> <out_file> <max_bytes>
 * Build: zig cc --target=aarch64-linux-gnu -O2 -ffreestanding -fno-builtin \
 *        -nostdlib -static -fno-stack-protector -Wl,--build-id=none \
 *        -Wl,-z,max-page-size=4096 pigeon_iq_rec.c -o pigeon_iq_rec
 */
typedef unsigned char u8;
typedef unsigned int u32;
typedef long i64;
typedef unsigned long u64;

#define SYS_ioctl      29
#define SYS_openat     56
#define SYS_close      57
#define SYS_write      64
#define SYS_exit_group 94
#define AT_FDCWD (-100)
#define O_WRONLY 1
#define O_RDWR   2
#define O_CREAT  0100
#define O_TRUNC  01000

#define USBDEVFS_BULK             0xC0185502UL  /* _IOWR('U',2,struct bulktransfer[24]) */
#define USBDEVFS_CLAIMINTERFACE   0x8004550fUL
#define USBDEVFS_RELEASEINTERFACE 0x80045510UL
#define PIGEON_BULK_IFACE 10U
#define PIGEON_BULK_EP_IN 0x8bU
#define XFER 16384U

struct usbdevfs_bulktransfer { u32 ep; u32 len; u32 timeout; void *data; };

static inline i64 sc3(i64 n, i64 a0, i64 a1, i64 a2) {
    register i64 x8 __asm__("x8") = n;
    register i64 x0 __asm__("x0") = a0;
    register i64 x1 __asm__("x1") = a1;
    register i64 x2 __asm__("x2") = a2;
    __asm__ volatile("svc #0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2) : "memory");
    return x0;
}
static inline i64 sc4(i64 n, i64 a0, i64 a1, i64 a2, i64 a3) {
    register i64 x8 __asm__("x8") = n;
    register i64 x0 __asm__("x0") = a0;
    register i64 x1 __asm__("x1") = a1;
    register i64 x2 __asm__("x2") = a2;
    register i64 x3 __asm__("x3") = a3;
    __asm__ volatile("svc #0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2), "r"(x3) : "memory");
    return x0;
}

static void put(const char *s) { u64 n = 0; while (s[n]) n++; sc3(SYS_write, 2, (i64)s, (i64)n); }
static void putu(u64 v) {
    char b[24]; int i = 23; b[i] = 0;
    if (!v) b[--i] = '0';
    while (v) { b[--i] = (char)('0' + v % 10); v /= 10; }
    put(&b[i]);
}
static u64 parse_u64(const char *s) { u64 v = 0; while (*s >= '0' && *s <= '9') v = v * 10 + (u64)(*s++ - '0'); return v; }

static u8 g_buf[XFER] __attribute__((aligned(4096)));

int c_main(int argc, char **argv) {
    if (argc < 4) { put("usage: pigeon_iq_rec <usb_devnode> <out_file> <max_bytes>\n"); return 1; }
    u64 max_bytes = parse_u64(argv[3]);
    int ufd = (int)sc4(SYS_openat, AT_FDCWD, (i64)argv[1], O_RDWR, 0);
    if (ufd < 0) { put("open usb devnode failed\n"); return 2; }
    u32 iface = PIGEON_BULK_IFACE;
    if (sc3(SYS_ioctl, ufd, (i64)USBDEVFS_CLAIMINTERFACE, (i64)&iface) < 0) {
        put("claim interface 10 failed (daemon running?)\n"); sc3(SYS_close, ufd, 0, 0); return 3;
    }
    int ofd = (int)sc4(SYS_openat, AT_FDCWD, (i64)argv[2], O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (ofd < 0) { put("open out failed\n"); return 4; }

    u64 total = 0; int misses = 0;
    while (total < max_bytes && misses < 4) {
        struct usbdevfs_bulktransfer bt = { PIGEON_BULK_EP_IN, XFER, 1500U, g_buf };
        i64 n = sc3(SYS_ioctl, ufd, (i64)USBDEVFS_BULK, (i64)&bt);
        if (n <= 0) { misses++; continue; }
        misses = 0;
        u64 done = 0;
        while (done < (u64)n) {
            i64 w = sc3(SYS_write, ofd, (i64)(g_buf + done), (i64)((u64)n - done));
            if (w <= 0) { put("file write failed\n"); goto out; }
            done += (u64)w;
        }
        total += (u64)n;
    }
out:
    sc3(SYS_ioctl, ufd, (i64)USBDEVFS_RELEASEINTERFACE, (i64)&iface);
    sc3(SYS_close, ofd, 0, 0);
    sc3(SYS_close, ufd, 0, 0);
    put("[pigeon_iq_rec] bytes="); putu(total); put(misses >= 4 ? " (stopped: no data)\n" : "\n");
    return 0;
}

__attribute__((naked)) void _start(void) {
    __asm__ volatile(
        "ldr x0, [sp]\n"
        "add x1, sp, #8\n"
        "bl c_main\n"
        "mov x8, #94\n"
        "svc #0\n");
}
