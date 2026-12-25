/*
 * s2_usb3_ctl.c — Freestanding static aarch64 Linux usbfs USB 3.0 SuperSpeed client
 * for Sparrow2 s2_ap_hook (DJI Goggles N3, 2ca3:1020 interface 10: ep 0x0b / ep 0x8b).
 *
 * Zero libc dependencies (matches tools/die_usb/build.sh for E3T zv300 kernel).
 *
 * Usage:
 *   s2_usb3_ctl ping
 *   s2_usb3_ctl r32 <hex_addr> [dec_count]
 *   s2_usb3_ctl w32 <hex_addr> <hex_val>
 *   s2_usb3_ctl read <hex_addr> <hex_len> <outfile>
 *   s2_usb3_ctl iq <outfile> [hex_len] [hex_cfg] [hex_mux0] [hex_mux1]
 *   s2_usb3_ctl iqarm [hex_cfg] [hex_len] [hex_mux0] [hex_mux1]
 *   s2_usb3_ctl stream [hex_total] [decim] [ant] [shift] [outfile|-]
 *   s2_usb3_ctl streamraw [hex_total] [ant_hex] [bw_dec] [tap_dec] [outfile|-]
 *   s2_usb3_ctl restore
 *   s2_usb3_ctl bench [hex_bytes] [hex_addr]
 */

typedef unsigned char      u8;
typedef unsigned short     u16;
typedef unsigned int       u32;
typedef unsigned long      u64;
typedef signed long        s64;
typedef unsigned long      size_t;

#define NULL ((void *)0)

/* Linux aarch64 syscall numbers */
#define SYS_ioctl         29
#define SYS_openat        56
#define SYS_close         57
#define SYS_getdents64    61
#define SYS_read          63
#define SYS_write         64
#define SYS_exit_group    94
#define SYS_clock_gettime 113

#define AT_FDCWD          (-100)
#define O_RDONLY          0
#define O_WRONLY          1
#define O_RDWR            2
#define O_CREAT           0100
#define O_TRUNC           01000
#define O_DIRECTORY       040000
#define CLOCK_MONOTONIC   1

/* Linux usbdevice_fs.h ioctls */
#define USBDEVFS_BULK             0xc0185502UL
#define USBDEVFS_SUBMITURB        0x8038550aUL
#define USBDEVFS_DISCARDURB       0x0000550bUL
#define USBDEVFS_REAPURB          0x4008550cUL
#define USBDEVFS_CLAIMINTERFACE   0x8004550fUL
#define USBDEVFS_RELEASEINTERFACE 0x80045510UL
#define USBDEVFS_URB_TYPE_BULK    3u

struct usbdevfs_bulktransfer {
    u32 ep;
    u32 len;
    u32 timeout;
    u32 _pad;
    void *data;
};

struct usbdevfs_urb {
    u8   type;
    u8   endpoint;
    int  status;
    u32  flags;
    void *buffer;
    int  buffer_length;
    int  actual_length;
    int  start_frame;
    int  number_of_packets;
    int  error_count;
    u32  signr;
    void *usercontext;
};

struct timespec {
    s64 tv_sec;
    s64 tv_nsec;
};

struct linux_dirent64 {
    u64 d_ino;
    s64 d_off;
    u16 d_reclen;
    u8  d_type;
    char d_name[];
};

#define VID_DJI         0x2ca3u
#define PID_SPARROW2    0x1020u
#define IFACE_BULK10    10u
#define EP_OUT          0x0bu
#define EP_IN           0x8bu

#define ODJI_MAGIC      0x494a444fu
#define CMD_PING        1u
#define CMD_R32         2u
#define CMD_W32         3u
#define CMD_READ_MEM    4u
#define CMD_IQ_CAPTURE  5u
#define CMD_BENCH_TX    6u
#define CMD_IQ_ARM_ONLY 7u
#define CMD_W32_BATCH    8u
#define CMD_TUNE_5G      9u
#define CMD_SET_BW       10u
#define CMD_SCAN_CH      11u
#define CMD_IQ_STREAM_I8     12u
#define CMD_IQ_STREAM_RAW    13u
#define CMD_RESTORE_DIGITAL  14u

struct __attribute__((packed)) odji_req {
    u32 magic, cmd, a0, a1, a2, a3;
};

struct __attribute__((packed)) odji_rsp {
    u32 magic, cmd, status, len;
};

static inline s64 sc6(u64 nr, u64 a0, u64 a1, u64 a2, u64 a3, u64 a4, u64 a5)
{
    register u64 x8 __asm__("x8") = nr;
    register u64 x0 __asm__("x0") = a0;
    register u64 x1 __asm__("x1") = a1;
    register u64 x2 __asm__("x2") = a2;
    register u64 x3 __asm__("x3") = a3;
    register u64 x4 __asm__("x4") = a4;
    register u64 x5 __asm__("x5") = a5;
    __asm__ volatile("svc #0"
                     : "+r"(x0)
                     : "r"(x8), "r"(x1), "r"(x2), "r"(x3), "r"(x4), "r"(x5)
                     : "memory");
    return (s64)x0;
}

static s64 sys_open(const char *p, int flags, int mode)
{ return sc6(SYS_openat, (u64)AT_FDCWD, (u64)p, (u64)flags, (u64)mode, 0, 0); }
static s64 sys_close(int fd) { return sc6(SYS_close, (u64)fd, 0, 0, 0, 0, 0); }
static s64 sys_read(int fd, void *b, size_t n) { return sc6(SYS_read, (u64)fd, (u64)b, n, 0, 0, 0); }
static s64 sys_write(int fd, const void *b, size_t n) { return sc6(SYS_write, (u64)fd, (u64)b, n, 0, 0, 0); }
static s64 sys_ioctl(int fd, u64 req, void *arg) { return sc6(SYS_ioctl, (u64)fd, req, (u64)arg, 0, 0, 0); }
static s64 sys_getdents64(int fd, void *b, size_t n) { return sc6(SYS_getdents64, (u64)fd, (u64)b, n, 0, 0, 0); }
__attribute__((unused)) static void sys_exit(int code) { sc6(SYS_exit_group, (u64)code, 0, 0, 0, 0, 0); for(;;); }

static u64 now_us(void)
{
    struct timespec ts = {0, 0};
    sc6(SYS_clock_gettime, CLOCK_MONOTONIC, (u64)&ts, 0, 0, 0, 0);
    return (u64)ts.tv_sec * 1000000ULL + (u64)ts.tv_nsec / 1000ULL;
}

static size_t slen(const char *s) { size_t n = 0; while (s[n]) n++; return n; }
static int streq(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return (*a == 0 && *b == 0);
}
static int has_char(const char *s, char c) { while (*s) { if (*s++ == c) return 1; } return 0; }
static void scpy(char *d, const char *s) { while ((*d++ = *s++) != 0); }
static void scat(char *d, const char *s) { while (*d) d++; scpy(d, s); }

static void out_str(const char *s) { sys_write(1, s, slen(s)); }
static void err_str(const char *s) { sys_write(2, s, slen(s)); }

static void out_u64(u64 v)
{
    char b[24]; int i = 0;
    if (v == 0) { sys_write(1, "0", 1); return; }
    while (v) { b[i++] = (char)('0' + (v % 10)); v /= 10; }
    while (i--) sys_write(1, &b[i], 1);
}

static void out_s64(s64 v)
{
    if (v < 0) { sys_write(1, "-", 1); v = -v; }
    out_u64((u64)v);
}

static void out_hex32(u32 v)
{
    static const char H[] = "0123456789abcdef";
    char b[8];
    for (int i = 7; i >= 0; i--) { b[i] = H[v & 0xf]; v >>= 4; }
    sys_write(1, b, 8);
}

static u32 parse_hex(const char *s)
{
    u32 v = 0;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2;
    while (*s) {
        char c = *s++;
        u32 d;
        if (c >= '0' && c <= '9') d = (u32)(c - '0');
        else if (c >= 'a' && c <= 'f') d = (u32)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') d = (u32)(c - 'A' + 10);
        else break;
        v = (v << 4) | d;
    }
    return v;
}

static u32 parse_dec(const char *s)
{
    u32 v = 0;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) return parse_hex(s);
    while (*s >= '0' && *s <= '9') v = v * 10u + (u32)(*s++ - '0');
    return v;
}

static int read_sys_str(const char *path, char *buf, size_t max)
{
    s64 fd = sys_open(path, O_RDONLY, 0);
    if (fd < 0) return -1;
    s64 n = sys_read((int)fd, buf, max - 1);
    sys_close((int)fd);
    if (n <= 0) return -1;
    buf[n] = 0;
    return 0;
}

static void fmt_3dec(char *dst, u32 v)
{
    dst[0] = (char)('0' + (v / 100u) % 10u);
    dst[1] = (char)('0' + (v / 10u) % 10u);
    dst[2] = (char)('0' + v % 10u);
    dst[3] = 0;
}

static int open_sparrow2_bulk10(void)
{
    s64 dfd = sys_open("/sys/bus/usb/devices", O_RDONLY | O_DIRECTORY, 0);
    if (dfd < 0) { err_str("ERROR: open /sys/bus/usb/devices\n"); return -1; }

    static u8 dbuf[8192];
    char devpath[64]; devpath[0] = 0;

    for (;;) {
        s64 n = sys_getdents64((int)dfd, dbuf, sizeof(dbuf));
        if (n <= 0) break;
        s64 pos = 0;
        while (pos < n) {
            struct linux_dirent64 *de = (struct linux_dirent64 *)(dbuf + pos);
            pos += de->d_reclen;
            const char *name = de->d_name;
            if (name[0] == '.' || has_char(name, ':')) continue;
            char p[160], tmp[32];

            scpy(p, "/sys/bus/usb/devices/"); scat(p, name); scat(p, "/idVendor");
            if (read_sys_str(p, tmp, sizeof(tmp)) != 0 || parse_hex(tmp) != VID_DJI) continue;

            scpy(p, "/sys/bus/usb/devices/"); scat(p, name); scat(p, "/idProduct");
            if (read_sys_str(p, tmp, sizeof(tmp)) != 0 || parse_hex(tmp) != PID_SPARROW2) continue;

            scpy(p, "/sys/bus/usb/devices/"); scat(p, name); scat(p, "/busnum");
            if (read_sys_str(p, tmp, sizeof(tmp)) != 0) continue;
            u32 bus = parse_dec(tmp);

            scpy(p, "/sys/bus/usb/devices/"); scat(p, name); scat(p, "/devnum");
            if (read_sys_str(p, tmp, sizeof(tmp)) != 0) continue;
            u32 dev = parse_dec(tmp);

            char b3[4], d3[4];
            fmt_3dec(b3, bus); fmt_3dec(d3, dev);
            scpy(devpath, "/dev/bus/usb/"); scat(devpath, b3); scat(devpath, "/"); scat(devpath, d3);
            break;
        }
        if (devpath[0]) break;
    }
    sys_close((int)dfd);

    if (!devpath[0]) { err_str("ERROR: 2ca3:1020 not found\n"); return -1; }
    s64 fd = sys_open(devpath, O_RDWR, 0);
    if (fd < 0) { err_str("ERROR: open usbfs failed\n"); return -1; }
    u32 iface = IFACE_BULK10;
    if (sys_ioctl((int)fd, USBDEVFS_CLAIMINTERFACE, &iface) < 0) {
        err_str("ERROR: CLAIMINTERFACE(10) failed\n");
        sys_close((int)fd);
        return -1;
    }
    return (int)fd;
}

static s64 bulk_xfer(int fd, u32 ep, void *buf, u32 len, u32 timeout_ms)
{
    struct usbdevfs_bulktransfer bt;
    bt.ep = ep; bt.len = len; bt.timeout = timeout_ms; bt._pad = 0; bt.data = buf;
    return sys_ioctl(fd, USBDEVFS_BULK, &bt);
}

static int bulk_read_exact(int fd, u8 *dst, u32 total, u32 timeout_ms)
{
    u32 got = 0;
    while (got < total) {
        u32 rem = total - got;
        u32 chunk = rem > 65536u ? 65536u : rem;
        s64 n = bulk_xfer(fd, EP_IN, dst + got, chunk, timeout_ms);
        if (n < 0) {
            err_str("ERROR: bulk IN rc="); out_s64(n); err_str("\n");
            return -1;
        }
        if (n == 0) continue;
        got += (u32)n;
    }
    return 0;
}

static int send_cmd_hdr(int fd, u32 cmd, u32 a0, u32 a1, u32 a2, u32 a3,
                        struct odji_rsp *rsp, u32 timeout_ms)
{
    struct odji_req req = { ODJI_MAGIC, cmd, a0, a1, a2, a3 };
    s64 n = bulk_xfer(fd, EP_OUT, &req, sizeof(req), 2000);
    if (n != (s64)sizeof(req)) {
        err_str("ERROR: bulk OUT rc="); out_s64(n); err_str("\n");
        return -1;
    }
    if (bulk_read_exact(fd, (u8 *)rsp, sizeof(*rsp), timeout_ms) != 0) return -1;
    if (rsp->magic != ODJI_MAGIC || rsp->cmd != cmd) {
        err_str("ERROR: bad rsp magic="); out_hex32(rsp->magic); err_str("\n");
        return -1;
    }
    return 0;
}

static int write_file_all(const char *path, const u8 *buf, u32 len)
{
    s64 fd = sys_open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) { err_str("ERROR: create outfile\n"); return -1; }
    u32 off = 0;
    while (off < len) {
        s64 n = sys_write((int)fd, buf + off, len - off);
        if (n <= 0) { sys_close((int)fd); return -1; }
        off += (u32)n;
    }
    sys_close((int)fd);
    return 0;
}

/* Static 2 MiB BSS transfer buffer (safe with -Wl,-z,max-page-size=4096) */
static u8 g_xfer_buf[2u * 1024u * 1024u];
#define RAW_ASYNC_URBS  8u
#define RAW_URB_CHUNK   65536u
static u8 g_async_buf[RAW_ASYNC_URBS][RAW_URB_CHUNK];

static void print_rate(u64 bytes, u64 dt_us)
{
    if (dt_us == 0) dt_us = 1;
    u64 ms_10 = (dt_us + 50ULL) / 100ULL;
    /* MB/s * 100 = bytes * 100 / (1048576 * dt_us / 1e6) = bytes * 1e8 / (1048576 * dt_us) */
    u64 mbs_100 = (bytes * 100000000ULL) / (1048576ULL * dt_us);
    out_u64(ms_10 / 10ULL); out_str("."); out_u64(ms_10 % 10ULL); out_str(" ms (");
    out_u64(mbs_100 / 100ULL); out_str(".");
    u64 frac = mbs_100 % 100ULL;
    if (frac < 10) out_str("0");
    out_u64(frac);
    out_str(" MB/s)");
}

int c_main(int argc, char **argv)
{
    if (argc < 2) {
        err_str("Usage: s2_usb3_ctl <ping|r32|w32|read|iq|iqarm|tune|bw|scan|stream|streamraw|restore|bench> ...\n");
        return 2;
    }

    int fd = open_sparrow2_bulk10();
    if (fd < 0) return 1;

    int rc = 0;
    const char *op = argv[1];

    if (streq(op, "ping")) {
        struct odji_rsp rsp;
        u32 info[8];
        if (send_cmd_hdr(fd, CMD_PING, 0, 0, 0, 0, &rsp, 3000) != 0 ||
            rsp.len > sizeof(info) ||
            bulk_read_exact(fd, (u8 *)info, rsp.len, 3000) != 0) { rc = 1; goto out; }
        out_str("PONG tick="); out_u64(info[0]);
        out_str(" dump_id=0x"); out_hex32(info[1]);
        out_str(" dump_cfg=0x"); out_hex32(info[2]);
        out_str(" dump_dst=0x"); out_hex32(info[3]);
        out_str(" rxdfetop=0x"); out_hex32(info[4]);
        out_str(" rfc_id=0x"); out_hex32(info[5]);
        out_str(" txpool="); out_u64(info[6]); out_str("x"); out_u64(info[7]);
        out_str("\n");
    } else if (streq(op, "r32") && argc >= 3) {
        u32 addr = parse_hex(argv[2]);
        u32 cnt  = (argc >= 4) ? parse_dec(argv[3]) : 1u;
        if (cnt > 512u) cnt = 512u;
        struct odji_rsp rsp;
        u32 buf[512];
        if (send_cmd_hdr(fd, CMD_R32, addr, cnt, 0, 0, &rsp, 3000) != 0 ||
            bulk_read_exact(fd, (u8 *)buf, rsp.len, 3000) != 0) { rc = 1; goto out; }
        for (u32 i = 0; i < rsp.len / 4u; i += 4u) {
            out_str("0x"); out_hex32(addr + i * 4u); out_str(":");
            for (u32 j = 0; j < 4u && (i + j) < rsp.len / 4u; j++) {
                out_str(" "); out_hex32(buf[i + j]);
            }
            out_str("\n");
        }
    } else if (streq(op, "w32") && argc >= 4) {
        u32 addr = parse_hex(argv[2]);
        u32 val  = parse_hex(argv[3]);
        struct odji_rsp rsp;
        u32 rb = 0;
        if (send_cmd_hdr(fd, CMD_W32, addr, val, 0, 0, &rsp, 3000) != 0 ||
            bulk_read_exact(fd, (u8 *)&rb, 4, 3000) != 0) { rc = 1; goto out; }
        out_str("W32 0x"); out_hex32(addr); out_str(" = 0x"); out_hex32(val);
        out_str(" -> rb=0x"); out_hex32(rb); out_str("\n");
    } else if (streq(op, "read") && argc >= 5) {
        u32 addr = parse_hex(argv[2]);
        u32 len  = parse_hex(argv[3]);
        if (len > sizeof(g_xfer_buf)) len = sizeof(g_xfer_buf);
        u64 t0 = now_us();
        struct odji_rsp rsp;
        if (send_cmd_hdr(fd, CMD_READ_MEM, addr, len, 0, 0, &rsp, 5000) != 0 ||
            bulk_read_exact(fd, g_xfer_buf, rsp.len, 10000) != 0) { rc = 1; goto out; }
        u64 dt = now_us() - t0;
        if (write_file_all(argv[4], g_xfer_buf, rsp.len) != 0) { rc = 1; goto out; }
        out_str("READ 0x"); out_hex32(addr); out_str(" len="); out_u64(rsp.len);
        out_str(" -> "); out_str(argv[4]); out_str(" in "); print_rate(rsp.len, dt); out_str("\n");
    } else if (streq(op, "iq") && argc >= 3) {
        u32 len  = (argc >= 4) ? parse_hex(argv[3]) : 0x0012c000u;
        u32 cfg  = (argc >= 5) ? parse_hex(argv[4]) : 0x00103100u;
        u32 ant  = (argc >= 6) ? parse_hex(argv[5]) : 0x0000000cu;
        u32 sfc  = (argc >= 7) ? parse_hex(argv[6]) : 0x0000ffffu;
        if (len > sizeof(g_xfer_buf)) len = sizeof(g_xfer_buf);
        u64 t0 = now_us();
        struct odji_rsp rsp;
        if (send_cmd_hdr(fd, CMD_IQ_CAPTURE, cfg, len, ant, sfc, &rsp, 5000) != 0 ||
            bulk_read_exact(fd, g_xfer_buf, rsp.len, 10000) != 0) { rc = 1; goto out; }
        u64 dt = now_us() - t0;
        if (write_file_all(argv[2], g_xfer_buf, rsp.len) != 0) { rc = 1; goto out; }
        out_str("IQ_CAPTURE st=0x"); out_hex32(rsp.status);
        out_str(" cfg=0x"); out_hex32(cfg);
        out_str(" len="); out_u64(rsp.len);
        out_str(" -> "); out_str(argv[2]); out_str(" in "); print_rate(rsp.len, dt); out_str("\n");
        out_str("First 8 words:");
        u32 *w = (u32 *)g_xfer_buf;
        for (u32 i = 0; i < 8 && (i * 4u + 4u) <= rsp.len; i++) {
            out_str(" "); out_hex32(w[i]);
        }
        out_str("\n");
    } else if (streq(op, "iqarm")) {
        u32 cfg  = (argc >= 3) ? parse_hex(argv[2]) : 0x00130101u;
        u32 len  = (argc >= 4) ? parse_hex(argv[3]) : 0x00010000u;
        u32 mux0 = (argc >= 5) ? parse_hex(argv[4]) : 0x00000cffu;
        u32 mux1 = (argc >= 6) ? parse_hex(argv[5]) : 0x03f30c00u;
        struct odji_rsp rsp;
        u32 res[8];
        if (send_cmd_hdr(fd, CMD_IQ_ARM_ONLY, cfg, len, mux0, mux1, &rsp, 5000) != 0 ||
            bulk_read_exact(fd, (u8 *)res, rsp.len, 3000) != 0) { rc = 1; goto out; }
        out_str("IQ_ARM st=0x"); out_hex32(res[0]);
        out_str(" len=0x"); out_hex32(res[1]);
        out_str(" st2=0x"); out_hex32(res[2]);
        out_str(" cfg=0x"); out_hex32(res[3]);
        out_str(" w0..3="); out_hex32(res[4]); out_str(" "); out_hex32(res[5]);
        out_str(" "); out_hex32(res[6]); out_str(" "); out_hex32(res[7]); out_str("\n");
    } else if (streq(op, "tune") && argc >= 3) {
        u32 nf = parse_hex(argv[2]);
        struct odji_rsp rsp;
        u32 res[2] = {0, 0};
        if (send_cmd_hdr(fd, CMD_TUNE_5G, nf, 0, 0, 0, &rsp, 3000) != 0 ||
            rsp.len > sizeof(res) ||
            bulk_read_exact(fd, (u8 *)res, rsp.len, 3000) != 0) { rc = 1; goto out; }
        out_str("TUNE nf=0x"); out_hex32(nf);
        out_str(" status=0x"); out_hex32(rsp.status);
        out_str(" cur_nf=0x"); out_hex32(res[0]);
        out_str(" lock_ms="); out_u64(res[1]); out_str("\n");
        if (rsp.status != 0) rc = 1;
    } else if (streq(op, "bw") && argc >= 3) {
        u32 bw = parse_dec(argv[2]);
        struct odji_rsp rsp;
        u32 rb = 0;
        if (send_cmd_hdr(fd, CMD_SET_BW, bw, 0, 0, 0, &rsp, 3000) != 0 ||
            bulk_read_exact(fd, (u8 *)&rb, 4, 3000) != 0) { rc = 1; goto out; }
        out_str("BW code="); out_u64(bw);
        out_str(" status=0x"); out_hex32(rsp.status);
        out_str(" reg=0x"); out_hex32(rb); out_str("\n");
        if (rsp.status != 0) rc = 1;
    } else if (streq(op, "scan") && argc >= 3) {
        u32 nf = parse_hex(argv[2]);
        u32 cap_len = (argc >= 4) ? parse_hex(argv[3]) : 0x0003c000u;
        struct odji_rsp rsp;
        u32 res[8] = {0};
        u64 t0 = now_us();
        if (send_cmd_hdr(fd, CMD_SCAN_CH, nf, cap_len, 0, 0, &rsp, 4000) != 0 ||
            rsp.len > sizeof(res) ||
            bulk_read_exact(fd, (u8 *)res, rsp.len, 3000) != 0) { rc = 1; goto out; }
        u64 dt = now_us() - t0;
        out_str("SCAN nf=0x"); out_hex32(res[0]);
        out_str(" lock_ms="); out_u64(res[1]);
        out_str(" nsamp="); out_u64(res[2]);
        out_str(" rms2="); out_u64(res[4] / 100u); out_str(".");
        if ((res[4] % 100u) < 10u) out_str("0");
        out_u64(res[4] % 100u);
        out_str(" pk2="); out_u64(res[5]);
        out_str(" rms3="); out_u64(res[6] / 100u); out_str(".");
        if ((res[6] % 100u) < 10u) out_str("0");
        out_u64(res[6] % 100u);
        out_str(" pk3="); out_u64(res[7]);
        out_str(" dt_ms="); out_u64(dt / 1000u); out_str("\n");
        if (rsp.status != 0) rc = 1;
    } else if (streq(op, "stream")) {
        /* stream [total_hex] [decim] [ant_0or1] [shift] [outfile_or_dash] */
        u32 total = (argc >= 3) ? parse_hex(argv[2]) : 0x00400000u;
        u32 decim = (argc >= 4) ? parse_dec(argv[3]) : 2u;
        u32 ant   = (argc >= 5) ? parse_dec(argv[4]) : 0u;
        u32 shift = (argc >= 6) ? parse_dec(argv[5]) : 0u;
        const char *outpath = (argc >= 7) ? argv[6] : NULL;
        s64 ofd = -1;
        if (outpath && !(outpath[0] == '-' && outpath[1] == 0)) {
            ofd = sys_open(outpath, O_WRONLY | O_CREAT | O_TRUNC, 0644);
            if (ofd < 0) { err_str("ERROR: create stream outfile\n"); rc = 1; goto out; }
        }
        u64 t0 = now_us();
        struct odji_rsp rsp;
        if (send_cmd_hdr(fd, CMD_IQ_STREAM_I8, ant, decim, total, shift, &rsp, 5000) != 0) {
            if (ofd >= 0) sys_close((int)ofd);
            rc = 1; goto out;
        }
        u32 got = 0;
        while (got < rsp.len) {
            u32 rem = rsp.len - got;
            u32 chunk = rem > 32768u ? 32768u : rem;
            s64 n = bulk_xfer(fd, EP_IN, g_xfer_buf, chunk, 5000);
            if (n < 0) { err_str("ERROR: stream bulk IN rc="); out_s64(n); err_str("\n"); rc = 1; break; }
            if (n == 0) continue;
            if (ofd >= 0) sys_write((int)ofd, g_xfer_buf, (size_t)n);
            got += (u32)n;
        }
        if (ofd >= 0) sys_close((int)ofd);
        u64 dt = now_us() - t0;
        out_str("STREAM_I8 ant="); out_u64(ant);
        out_str(" decim="); out_u64(decim);
        out_str(" bytes="); out_u64(got);
        out_str(" in "); print_rate(got, dt); out_str("\n");
    } else if (streq(op, "streamraw")) {
        /* streamraw [total_hex] [ant_hex] [bw_dec] [tap_dec] [outfile_or_dash] [async] */
        u32 total = (argc >= 3) ? parse_hex(argv[2]) : 0x00800000u;
        u32 ant   = (argc >= 4) ? parse_hex(argv[3]) : 0x04u;
        u32 bw    = (argc >= 5) ? parse_dec(argv[4]) : 0u;
        u32 tap   = (argc >= 6) ? parse_dec(argv[5]) : 1u;
        const char *outpath = (argc >= 7) ? argv[6] : NULL;
        int want_async = (argc >= 8 && streq(argv[7], "async")) ? 1 : 0;
        s64 ofd = -1;
        if (outpath && !(outpath[0] == '-' && outpath[1] == 0)) {
            ofd = sys_open(outpath, O_WRONLY | O_CREAT | O_TRUNC, 0644);
            if (ofd < 0) { err_str("ERROR: create streamraw outfile\n"); rc = 1; goto out; }
        }
        u64 t0 = now_us();
        struct odji_rsp rsp;
        if (send_cmd_hdr(fd, CMD_IQ_STREAM_RAW, total, ant, bw, tap, &rsp, 5000) != 0) {
            if (ofd >= 0) sys_close((int)ofd);
            rc = 1; goto out;
        }
        u32 expected = rsp.len;
        u32 got = 0;
        u32 queued = 0;
        u32 submitted = 0;
        int async_ok = want_async;
        struct usbdevfs_urb urbs[RAW_ASYNC_URBS];
        if (want_async) {
            for (u32 i = 0; i < RAW_ASYNC_URBS; i++) {
                for (u32 b = 0; b < (u32)sizeof(urbs[i]); b++) ((u8 *)&urbs[i])[b] = 0;
                u32 rem = expected - submitted;
                if (rem == 0) break;
                u32 chunk = rem > RAW_URB_CHUNK ? RAW_URB_CHUNK : rem;
                urbs[i].type = USBDEVFS_URB_TYPE_BULK;
                urbs[i].endpoint = EP_IN;
                urbs[i].buffer = g_async_buf[i];
                urbs[i].buffer_length = (int)chunk;
                urbs[i].usercontext = (void *)(u64)i;
                if (sys_ioctl(fd, USBDEVFS_SUBMITURB, &urbs[i]) < 0) {
                    async_ok = 0;
                    break;
                }
                submitted += chunk;
                queued++;
            }
        }
        if (async_ok && queued > 0) {
            while (queued > 0) {
                struct usbdevfs_urb *reaped = NULL;
                if (sys_ioctl(fd, USBDEVFS_REAPURB, &reaped) < 0 || !reaped) {
                    err_str("ERROR: REAPURB failed\n");
                    rc = 1;
                    break;
                }
                queued--;
                if (reaped->status < 0) {
                    err_str("ERROR: URB status="); out_s64(reaped->status); err_str("\n");
                    rc = 1;
                    break;
                }
                u32 alen = (u32)reaped->actual_length;
                if (alen > 0) {
                    if (ofd >= 0) sys_write((int)ofd, reaped->buffer, alen);
                    got += alen;
                }
                u32 rem = expected - submitted;
                if (rem > 0) {
                    u32 chunk = rem > RAW_URB_CHUNK ? RAW_URB_CHUNK : rem;
                    reaped->status = 0;
                    reaped->actual_length = 0;
                    reaped->buffer_length = (int)chunk;
                    if (sys_ioctl(fd, USBDEVFS_SUBMITURB, reaped) < 0) {
                        err_str("ERROR: resubmit URB failed\n");
                        rc = 1;
                        break;
                    }
                    submitted += chunk;
                    queued++;
                }
            }
            while (queued > 0) {
                struct usbdevfs_urb *reaped = NULL;
                for (u32 i = 0; i < RAW_ASYNC_URBS; i++) sys_ioctl(fd, USBDEVFS_DISCARDURB, &urbs[i]);
                if (sys_ioctl(fd, USBDEVFS_REAPURB, &reaped) < 0) break;
                queued--;
            }
        } else {
            for (u32 i = 0; i < queued; i++) {
                struct usbdevfs_urb *reaped = NULL;
                sys_ioctl(fd, USBDEVFS_DISCARDURB, &urbs[i]);
                sys_ioctl(fd, USBDEVFS_REAPURB, &reaped);
            }
            while (got < expected) {
                u32 rem = expected - got;
                u32 chunk = rem > 65536u ? 65536u : rem;
                s64 n = bulk_xfer(fd, EP_IN, g_xfer_buf, chunk, 5000);
                if (n < 0) { err_str("ERROR: streamraw bulk IN rc="); out_s64(n); err_str("\n"); rc = 1; break; }
                if (n == 0) continue;
                if (ofd >= 0) sys_write((int)ofd, g_xfer_buf, (size_t)n);
                got += (u32)n;
            }
        }
        if (ofd >= 0) sys_close((int)ofd);
        u64 dt = now_us() - t0;
        out_str("STREAM_RAW "); out_str(async_ok ? "async" : "sync");
        out_str(" ant=0x"); out_hex32(ant);
        out_str(" bw="); out_u64(bw);
        out_str(" tap="); out_u64(tap);
        out_str(" bytes="); out_u64(got);
        out_str(" in "); print_rate(got, dt); out_str("\n");
#ifdef NACO_HDZ
    } else if (streq(op, "hdzcap") && argc >= 6) {
        /* LOCAL CHANGE (djigogglesdr), only in the NACO_HDZ build (s2_usb3_ctl_hdz): record the HDZero development stream
         * (CMD_IQ4_HDZ of the NACO_HDZ hook) into RAM, then to a file.
         * hdzcap MS BW ANTS_HEX OUTFILE   e.g. hdzcap 200 5 3 /data/local/tmp/hdz.cap   (antennas 0 and 1 at 30.72 MS/s)
         * File: 32-byte header "HDZ1", bw, record bytes, antenna mask, the radio's NF word, sample rate, chunks, 0; then per
         * chunk: u32 pos, u32 n, u32 overruns | gain << 8 | copy cycles / 16 << 16, u32 radio cycle counter (624 MHz), n records. */
        u32 ms = parse_dec(argv[2]), bw = parse_dec(argv[3]), ants = parse_hex(argv[4]);
        if (bw != 4u) bw = 5u;
        if (ms == 0u || ms > 1000u) ms = 200u;
        const u32 fs = bw == 5u ? 30720000u : 15360000u, want = (u32)((u64)fs * ms / 1000u);
        struct odji_rsp rsp;
        if (send_cmd_hdr(fd, 20u, bw, ants, 0, 0, &rsp, 5000) != 0) { rc = 1; goto out; }
        if (rsp.status) { err_str("ERROR: HDZ stream did not start, status=0x"); out_hex32(rsp.status); err_str("\n"); rc = 1; goto out; }
        static u8 cap[96u << 20];                       /* untouched pages cost nothing; 500 ms at 123 MB/s is 62 MiB */
        u32 used = 32u, got = 0u, chunks = 0u, recb = 0u, ovr0 = 0xffffffffu, ovr = 0u, ended = 0u, queued = 0u;
        struct usbdevfs_urb urbs[RAW_ASYNC_URBS];
        for (u32 i = 0; i < RAW_ASYNC_URBS; i++) {
            for (u32 b = 0; b < (u32)sizeof(urbs[i]); b++) ((u8 *)&urbs[i])[b] = 0;
            urbs[i].type = USBDEVFS_URB_TYPE_BULK; urbs[i].endpoint = EP_IN;
            urbs[i].buffer = g_async_buf[i]; urbs[i].buffer_length = (int)RAW_URB_CHUNK;
            if (sys_ioctl(fd, USBDEVFS_SUBMITURB, &urbs[i]) == 0) queued++;
        }
        u64 t0 = now_us();
        while (queued > 0u) {
            struct usbdevfs_urb *u = NULL;
            if (sys_ioctl(fd, USBDEVFS_REAPURB, &u) < 0 || !u) { err_str("ERROR: REAPURB failed\n"); rc = 1; break; }
            queued--;
            if (u->status < 0) { err_str("ERROR: URB status="); out_s64(u->status); err_str("\n"); rc = 1; break; }
            const u32 alen = (u32)u->actual_length, *h = (const u32 *)u->buffer;
            if (alen >= 16u && h[0] == ODJI_MAGIC) { ended = 1u; break; }       /* the answer to our ping: the stream is over */
            if (alen >= 32u && h[0] == 0x4c4a444fu && !ended) {               /* live_hdr: magic seq pos cyc level|ovr dc_i|dc_q avail n */
                const u32 n = h[7], rb = (h[5] >> 16) & 0xffu, o = (h[4] >> 16) & 0xffffu;
                if ((rb == 2u || rb == 4u || rb == 8u) && alen == 32u + n * rb && got < want && used + 16u + n * rb <= sizeof(cap)) {
                    u32 *d = (u32 *)(cap + used);
                    d[0] = h[2]; d[1] = n; d[2] = o | (h[4] & 0xffffu) << 16; d[3] = h[3];    /* overruns|gain, radio copy cycles / 16 */
                    u64 *dq = (u64 *)(cap + used + 16u); const u64 *sq = (const u64 *)((const u8 *)u->buffer + 32u);
                    for (u32 b = 0; b < n * rb / 8u; b++) dq[b] = sq[b];
                    used += 16u + n * rb; got += n; chunks++; recb = rb;
                    if (ovr0 == 0xffffffffu) ovr0 = o & 0xffu;
                    ovr = ((o & 0xffu) - ovr0) & 0xffu;
                    if (got >= want) {                                        /* enough: end the stream with a ping */
                        struct odji_req pq = { ODJI_MAGIC, CMD_PING, 0, 0, 0, 0 };
                        if (bulk_xfer(fd, EP_OUT, &pq, sizeof(pq), 2000) != (s64)sizeof(pq)) { err_str("ERROR: ping OUT\n"); rc = 1; break; }
                    }
                }
            }
            u->actual_length = 0;
            if (sys_ioctl(fd, USBDEVFS_SUBMITURB, u) == 0) queued++;
        }
        u64 dt = now_us() - t0;
        for (u32 i = 0; i < RAW_ASYNC_URBS; i++) sys_ioctl(fd, USBDEVFS_DISCARDURB, &urbs[i]);
        while (queued > 0u) { struct usbdevfs_urb *u = NULL; if (sys_ioctl(fd, USBDEVFS_REAPURB, &u) < 0) break; queued--; }
        { u32 info[8]; (void)bulk_xfer(fd, EP_IN, info, sizeof(info), 300); }   /* the ping's payload, if it came apart */
        u32 *hd = (u32 *)cap;
        hd[0] = 0x315a4448u; hd[1] = bw; hd[2] = recb; hd[3] = ants; hd[4] = rsp.len; hd[5] = fs; hd[6] = chunks; hd[7] = 0u;
        if (chunks && write_file_all(argv[5], cap, used) != 0) rc = 1;
        out_str("HDZCAP bw="); out_u64(bw); out_str(" ants=0x"); out_hex32(ants);
        out_str(" nf=0x"); out_hex32(rsp.len); out_str(" record="); out_u64(recb);
        out_str(" samples="); out_u64(got); out_str(" chunks="); out_u64(chunks);
        out_str(" overruns="); out_u64(ovr); out_str(ended ? " ended" : " NOT ended");
        out_str(" in "); print_rate((u64)got * (recb ? recb : 1u), dt); out_str("\n");
    } else if ((streq(op, "hdzpipe") && argc >= 4) || (streq(op, "hdzshm") && argc >= 5)) {
        /* hdzshm BW ANTS PATH: the same stream into a shared file in place of stdout (hdzero/c/hdz_shm.h): the USB reads
         * land in its slots, in order, and `done` (a futex) counts them. No pipe, no copy here. Ends on SIGINT/SIGTERM. */
        u8 *shm = NULL; u32 seq = 0u;
        if (streq(op, "hdzshm")) {
            const u64 bytes = 4096ull + 128ull * RAW_URB_CHUNK;
            s64 sf = sys_open(argv[4], 2 | 0100 /* O_RDWR | O_CREAT */, 0666);
            if (sf < 0 || sc6(46 /* ftruncate */, (u64)sf, bytes, 0, 0, 0, 0) != 0) { err_str("ERROR: hdzshm file\n"); rc = 1; goto out; }
            s64 m = sc6(222 /* mmap */, 0, bytes, 3 /* READ | WRITE */, 1 /* MAP_SHARED */, (u64)sf, 0);
            sys_close((int)sf);
            if (m < 0 && m > -4096) { err_str("ERROR: hdzshm mmap\n"); rc = 1; goto out; }
            shm = (u8 *)m;
            for (u32 b = 0; b < 4096u; b++) shm[b] = 0;
            ((u32 *)shm)[1] = RAW_URB_CHUNK; ((u32 *)shm)[2] = 128u;
        }
        /* LOCAL CHANGE (djigogglesdr), NACO_HDZ build only: the HDZero development stream to stdout, in the hdzcap file
         * format (header with chunks = 0, then chunks), until SIGINT/SIGTERM or the reader goes away. For hdz_live:
         *   s2_usb3_ctl_hdz hdzpipe BW ANTS_HEX | hdz_live        Messages go to stderr only. */
        u32 bw = parse_dec(argv[2]), ants = parse_hex(argv[3]);
        if (bw != 4u) bw = 5u;
        const u32 fs = bw == 5u ? 30720000u : 15360000u;
        u64 sigs = (1ull << 1) | (1ull << 12) | (1ull << 14);              /* SIGINT, SIGPIPE, SIGTERM: blocked, polled below */
        sc6(135 /* rt_sigprocmask */, 0 /* SIG_BLOCK */, (u64)&sigs, 0, 8, 0, 0);
        sc6(25 /* fcntl */, 1, 1031 /* F_SETPIPE_SZ */, 1u << 20, 0, 0, 0);  /* fails harmlessly when stdout is not a pipe */
        struct odji_rsp rsp;
        if (send_cmd_hdr(fd, 20u, bw, ants, 0, 0, &rsp, 5000) != 0) { rc = 1; goto out; }
        if (rsp.status) { err_str("ERROR: HDZ stream did not start\n"); rc = 1; goto out; }
        const u32 am = ants & 0xfu, nb = (am & 1u) + ((am >> 1) & 1u) + ((am >> 2) & 1u) + (am >> 3);     /* 1, 2 or all antennas: 2-, 4-, 8-byte records */
        u32 hd[8] = { 0x315a4448u, bw, nb == 1u ? 2u : nb == 2u ? 4u : 8u, ants, rsp.len, fs, 0u, 0u };
        u32 recb = 0u, chunks = 0u, ended = 0u, stopping = 0u, queued = 0u, head_sent = 0u;
        struct usbdevfs_urb urbs[RAW_ASYNC_URBS];
        for (u32 i = 0; i < RAW_ASYNC_URBS; i++) {
            for (u32 b = 0; b < (u32)sizeof(urbs[i]); b++) ((u8 *)&urbs[i])[b] = 0;
            urbs[i].type = USBDEVFS_URB_TYPE_BULK; urbs[i].endpoint = EP_IN;
            urbs[i].buffer = shm ? shm + 4096u + (u64)(seq++ % 128u) * RAW_URB_CHUNK : g_async_buf[i]; urbs[i].buffer_length = (int)RAW_URB_CHUNK;
            if (sys_ioctl(fd, USBDEVFS_SUBMITURB, &urbs[i]) == 0) queued++;
        }
        u32 sdone = 0u, rd_last = 0u, rd_still = 0u, ctl_last = 0u;
        while (queued > 0u) {
            struct usbdevfs_urb *u = NULL;
            if (sys_ioctl(fd, USBDEVFS_REAPURB, &u) < 0 || !u) { err_str("ERROR: REAPURB failed\n"); rc = 1; break; }
            queued--;
            if (u->status < 0) { err_str("ERROR: URB status\n"); rc = 1; break; }
            const u32 alen = (u32)u->actual_length; u32 *h = (u32 *)u->buffer;
            if (alen >= 16u && h[0] == ODJI_MAGIC) { ended = 1u; break; }
            if (shm && (u8 *)u->buffer != shm + 4096u + (u64)(sdone % 128u) * RAW_URB_CHUNK) { err_str("ERROR: hdzshm transfers out of order\n"); rc = 1; break; }
            if (!stopping) {
                u64 pend = 0; sc6(136 /* rt_sigpending */, (u64)&pend, 8, 0, 0, 0, 0);
                if (pend & sigs) stopping = 1u;
            }
            if (alen >= 32u && h[0] == 0x4c4a444fu && !stopping) {
                const u32 n = h[7], rb = (h[5] >> 16) & 0xffu, o = (h[4] >> 16) & 0xffffu;
                if ((rb == 2u || rb == 4u || rb == 8u) && alen == 32u + n * rb) {
                    u32 pos = h[2], cyc = h[3], lv = h[4] & 0xffffu;
                    if (shm) {
                        if (!head_sent) { hd[2] = rb; for (u32 b = 0; b < 8u; b++) ((u32 *)shm)[4u + b] = hd[b]; ((u32 *)shm)[0] = 0x58525a48u; head_sent = 1u; }
                        h[4] = pos; h[5] = n; h[6] = o | lv << 16; h[7] = cyc;
                    } else {
                    if (!head_sent) { hd[2] = rb; if (sys_write(1, hd, 32) != 32) stopping = 1u; head_sent = 1u; }
                    h[4] = pos; h[5] = n; h[6] = o | lv << 16; h[7] = cyc;        /* the chunk header right before the records */
                    const u8 *w = (const u8 *)u->buffer + 16u; u32 left = 16u + n * rb;
                    while (left && !stopping) { s64 k = sys_write(1, w, left); if (k <= 0) stopping = 1u; else { w += k; left -= (u32)k; } }
                    }
                    chunks++; recb = rb;
                } else if (shm) h[5] = 0u;
            } else if (shm) h[5] = 0u;
            if (shm) {                                                        /* this slot is done, the next transfer goes into the next free one */
                { const u32 rdn = *(volatile u32 *)(shm + 52u);                 /* the reader's progress: gone for 5 s = end the stream */
                  if (rdn == 0xffffffffu && !stopping) stopping = 1u;                  /* the reader said it is leaving */
                  else if (rdn != rd_last) { rd_last = rdn; rd_still = 0u; } else if (++rd_still > 20000u && !stopping) { err_str("hdzshm: no reader\n"); stopping = 1u; } }
                sdone++; __atomic_store_n((u32 *)(shm + 48u), sdone, __ATOMIC_RELEASE);
                sc6(98 /* futex */, (u64)(shm + 48u), 1 /* FUTEX_WAKE */, 1, 0, 0, 0);
                u->buffer = shm + 4096u + (u64)(seq++ % 128u) * RAW_URB_CHUNK;
            }
            if (shm && !stopping) {                                           /* the reader wants another gain step or antenna (hdz_shm.h, ctl): told inside the stream, no answer */
                const u32 cw = __atomic_load_n((u32 *)(shm + 56u), __ATOMIC_ACQUIRE);
                if (cw && cw != ctl_last) {
                    struct odji_req lq = { ODJI_MAGIC, 16u, ((cw >> 8) & 0xffu) ? ((cw >> 8) & 0xffu) - 1u : 0xffffffffu, 0, cw & 7u, 0x4c495645u };
                    if (bulk_xfer(fd, EP_OUT, &lq, sizeof(lq), 200) == (s64)sizeof(lq)) ctl_last = cw;
                }
            }
            if (stopping == 1u) {                                             /* end the stream: the ping's answer closes it */
                struct odji_req pq = { ODJI_MAGIC, CMD_PING, 0, 0, 0, 0 };
                if (bulk_xfer(fd, EP_OUT, &pq, sizeof(pq), 2000) != (s64)sizeof(pq)) { err_str("ERROR: ping OUT\n"); rc = 1; break; }
                stopping = 2u;
            }
            u->actual_length = 0;
            if (sys_ioctl(fd, USBDEVFS_SUBMITURB, u) == 0) queued++;
        }
        for (u32 i = 0; i < RAW_ASYNC_URBS; i++) sys_ioctl(fd, USBDEVFS_DISCARDURB, &urbs[i]);
        while (queued > 0u) { struct usbdevfs_urb *u = NULL; if (sys_ioctl(fd, USBDEVFS_REAPURB, &u) < 0) break; queued--; }
        { u32 info[8]; (void)bulk_xfer(fd, EP_IN, info, sizeof(info), 300); }
        { char b[96], *q = b; const char *t = "HDZPIPE chunks="; while (*t) *q++ = *t++;
          char d[12]; int nd = 0; u32 v = chunks; do { d[nd++] = (char)('0' + v % 10u); v /= 10u; } while (v);
          while (nd) *q++ = d[--nd];
          t = recb == 8u ? " record=8" : recb == 2u ? " record=2" : " record=4"; while (*t) *q++ = *t++;
          t = ended ? " ended\n" : " NOT ended\n"; while (*t) *q++ = *t++;
          sys_write(2, b, (size_t)(q - b)); }
    } else if (streq(op, "gain") && argc >= 3) {
        /* LOCAL CHANGE (djigogglesdr), NACO_HDZ build only: the radio's receive gain step (CMD_SET_RX_GAIN of the hook), 0..13,
         * 12 = DJI's stock search gain (0 dB), 0 = about -39 dB, 255 = restore. OFDM needs headroom that analog FM doesn't: at
         * the stock gain a VTX on the bench overloads the receiver (H1, 2026-12-14). The hook keeps it across tune and hdzcap. */
        u32 gi = parse_dec(argv[2]), res[4] = {0, 0, 0, 0};
        struct odji_rsp rsp;
        if (gi > 13u && gi != 255u) gi = 12u;
        if (send_cmd_hdr(fd, 16u, gi, 0, 0, 0, &rsp, 4000) != 0 || rsp.len > sizeof(res) ||
            bulk_read_exact(fd, (u8 *)res, rsp.len, 4000) != 0) { rc = 1; goto out; }
        out_str("GAIN idx="); out_u64(gi); out_str(" status=0x"); out_hex32(rsp.status);
        out_str(" r21=0x"); out_hex32(res[0]); out_str(" r25=0x"); out_hex32(res[1]); out_str("\n");
        if (rsp.status != 0) rc = 1;
    } else if (streq(op, "gainraw") && argc >= 4) {
        /* LOCAL CHANGE (djigogglesdr), NACO_HDZ build only, development: the two receive gain registers as they are
         * (hook CMD_SET_RX_GAIN raw form): gainraw R21_HEX R25_HEX. For finding which stage a strong transmitter overloads
         * (r25 is the stage after it). RAM only; "gain 255" or a radio restart puts the stock values back. */
        u32 r21 = parse_hex(argv[2]) & 0xfeu, r25 = parse_hex(argv[3]) & 0x7fu, res[4] = {0, 0, 0, 0};
        struct odji_rsp rsp;
        if (send_cmd_hdr(fd, 16u, 0x80000000u | (r21 << 8) | r25, 0, 0, 0, &rsp, 4000) != 0 || rsp.len > sizeof(res) ||
            bulk_read_exact(fd, (u8 *)res, rsp.len, 4000) != 0) { rc = 1; goto out; }
        out_str("GAINRAW status=0x"); out_hex32(rsp.status);
        out_str(" r21=0x"); out_hex32(res[0]); out_str(" r25=0x"); out_hex32(res[1]); out_str("\n");
        if (rsp.status != 0) rc = 1;
#endif
    } else if (streq(op, "restore")) {
        struct odji_rsp rsp;
        u32 rb = 0;
        if (send_cmd_hdr(fd, CMD_RESTORE_DIGITAL, 0, 0, 0, 0, &rsp, 3000) != 0 ||
            bulk_read_exact(fd, (u8 *)&rb, 4, 3000) != 0) { rc = 1; goto out; }
        out_str("RESTORE_DIGITAL status=0x"); out_hex32(rsp.status);
        out_str(" scan_bw=0x"); out_hex32(rb); out_str("\n");
    } else if (streq(op, "bench")) {
        u32 total = (argc >= 3) ? parse_hex(argv[2]) : 0x00800000u; /* 8 MiB */
        u32 src   = (argc >= 4) ? parse_hex(argv[3]) : 0x731d8000u;
        u64 t0 = now_us();
        struct odji_rsp rsp;
        if (send_cmd_hdr(fd, CMD_BENCH_TX, total, src, 0, 0, &rsp, 5000) != 0) { rc = 1; goto out; }
        u32 got = 0;
        while (got < rsp.len) {
            u32 rem = rsp.len - got;
            u32 chunk = rem > 65536u ? 65536u : rem;
            s64 n = bulk_xfer(fd, EP_IN, g_xfer_buf, chunk, 5000);
            if (n < 0) { err_str("ERROR: bench bulk IN\n"); rc = 1; goto out; }
            got += (u32)n;
        }
        u64 dt = now_us() - t0;
        out_str("BENCH src=0x"); out_hex32(src); out_str(" bytes="); out_u64(got);
        out_str(" in "); print_rate(got, dt); out_str("\n");
    } else {
        err_str("Unknown op\n");
        rc = 2;
    }

out:
    {
        u32 iface = IFACE_BULK10;
        sys_ioctl(fd, USBDEVFS_RELEASEINTERFACE, &iface);
    }
    sys_close(fd);
    return rc;
}

__attribute__((naked)) void _start(void)
{
    __asm__ volatile(
        "ldr x0, [sp]\n"
        "add x1, sp, #8\n"
        "bl c_main\n"
        "mov x8, #94\n"
        "svc #0\n"
    );
}
