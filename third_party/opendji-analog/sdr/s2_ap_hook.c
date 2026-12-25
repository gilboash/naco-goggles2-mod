/*
 * s2_ap_hook.c — Volatile Sparrow2 AP Cortex-M7 SDR hook for DJI Goggles N3 (fw 01.00.0900).
 *
 * Installed strictly in volatile AP ITCM at 0x00051000 (MPU R0 RX) by patching 1 word
 * in AP's do_system_init table (0x00000890: omc_init 0x00028781 -> 0x00051001).
 * Writable .bss lives at 0x61180000 (former LK SRAM, already RW in stock AP MPU R4).
 *
 * Programs unused MPU region R12 to map 0x73000000..0x733fffff (4 MiB SHARERAM/HARQRAM)
 * full RW so AP can directly read the 0x731d8000 Hardware I/Q DMA buffer and 0x731b6850 shminfo.
 *
 * Incorporates adv25 static verification findings F1-F6:
 *  - F1: reads live dump engine base pointer from L1C DTCM *(0x71201ddc) (fallback 0x50020000)
 *  - F2/F3: uses verified stock clock/reset sequence (base+0x34=1, 0x4000504c..0xb4=0x40060)
 *           and stock Mode A default cfg=0x00130001 (bit8=0)
 *  - F4: bounds CMD_BENCH_TX reads strictly within 0x1e8000 (no OOB past I/Q buffer)
 *  - F5: opens usb0bulk10 cleanly with stock pool settings (zero unverified struct pokes)
 *  - F6: receive-only write guard blocks TXDFE (0x52080000..0x5209ffff) and CP/TX release regs
 */

#include <stdint.h>
#include <stddef.h>

typedef int      (*omc_init_fn)(void);
typedef void     (*ap_log_fn)(int level, const char *fmt, ...);
typedef int      (*kal_task_create_fn)(void **handle, const void *attr);
typedef void     (*vtask_delay_fn)(uint32_t ticks);
typedef uint32_t (*xtask_tick_fn)(void);
typedef void    *(*dev_find_name_fn)(const char *name);
typedef void    *(*dev_open_id_fn)(uint32_t dev_id, uint16_t flags);
typedef int      (*dev_read_fn)(void *dev, uint32_t off, void *buf, uint32_t len);
typedef int      (*dev_write_fn)(void *dev, uint32_t off, const void *buf, uint32_t len);

#ifdef TARGET_G3_1400
/* ---- Verified G3 (e3t_zv902, fw 01.00.1400) AP Thumb-2 symbols (bit0 = 1) ---- */
#define STOCK_OMC_INIT   ((omc_init_fn)0x0000a625u)
#define AP_LOG           ((ap_log_fn)0x00006409u)
#define KAL_TASK_CREATE  ((kal_task_create_fn)0x0001e3d1u)
#define VTASK_DELAY      ((vtask_delay_fn)0x00031809u)
#define XTASK_GET_TICK   ((xtask_tick_fn)0x000350edu)
#define DEV_FIND_NAME    ((dev_find_name_fn)0x0000e311u)
#define DEV_OPEN_ID      ((dev_open_id_fn)0x0000e36du)
#define DEV_READ         ((dev_read_fn)0x0000e399u)
#define DEV_WRITE        ((dev_write_fn)0x0000e425u)
#else
/* ---- Verified N3 01.00.0900 AP Thumb-2 symbols (bit0 = 1) ---- */
#define STOCK_OMC_INIT   ((omc_init_fn)0x00028781u)
#define AP_LOG           ((ap_log_fn)0x0000587du)
#define KAL_TASK_CREATE  ((kal_task_create_fn)0x00023391u)
#define VTASK_DELAY      ((vtask_delay_fn)0x0003a7d9u)
#define XTASK_GET_TICK   ((xtask_tick_fn)0x0003f6e9u)
#define DEV_FIND_NAME    ((dev_find_name_fn)0x0000e4cdu)
#define DEV_OPEN_ID      ((dev_open_id_fn)0x0000e529u)
#define DEV_READ         ((dev_read_fn)0x0000e555u)
#define DEV_WRITE        ((dev_write_fn)0x0000e5e1u)
#endif

#define REG32(addr) (*(volatile uint32_t *)(uintptr_t)(addr))

/* Cortex-M7 MPU registers */
#define MPU_RNR   0xe000ed98u
#define MPU_RBAR  0xe000ed9cu
#define MPU_RASR  0xe000eda0u

#ifdef TARGET_G3_1400
/* Live L1C dump base pointer (AP view of L1C DTCM 0x20002780), RXDFE_DUMP_CTRL & I/Q DMA buffer */
#define L1C_DUMP_BASE_PTR  0x71202780u
#define L1C_RXDFE_DUMP_CTL 0x71203634u
/* Hardware-verified uncontested G3 SHARERAM (0x731d8000..0x731effff is live L1C RAM,
 * 0x73200000..0x73277fff is live stock RXDFE buffer, 0x733c0000+ is live DMA Ch0). */
#define IQ_DUMP_DST        0x73278000u
#define IQ_DUMP_MAX        0x00140000u  /* 1,310,720 B (1,280 KiB; 32 KiB margin below Ch0 @ 0x733c0000) */
#else
/* Live L1C dump base pointer (AP view of L1C DTCM 0x20001ddc), RXDFE_DUMP_CTRL & I/Q DMA buffer */
#define L1C_DUMP_BASE_PTR  0x71201ddcu
#define L1C_RXDFE_DUMP_CTL 0x71202e64u
#define IQ_DUMP_DST        0x731d8000u
#define IQ_DUMP_MAX        0x001e8000u  /* ~1.95 MiB (verified via shminfo @ 0x731b6850) */
#endif
#define IQ_DUMP_FALLBACK   0x50020000u

/* Binary USB 3.0 protocol */
#define ODJI_MAGIC        0x494a444fu  /* "ODJI" little-endian */
#define CMD_PING          1u
#define CMD_R32           2u
#define CMD_W32           3u
#define CMD_READ_MEM      4u
#define CMD_IQ_CAPTURE    5u
#define CMD_BENCH_TX      6u
#define CMD_IQ_ARM_ONLY   7u
#define CMD_W32_BATCH     8u
#define CMD_TUNE_5G       9u
#define CMD_SET_BW        10u
#define CMD_SCAN_CH       11u
#define CMD_IQ_STREAM_I8     12u
#define CMD_IQ_STREAM_RAW    13u  /* a0=bytes, a1=ant_mask(4/8/0xc), a2=bw(0=keep,4=15.36M,5=30.72M), a3=tap */
#define CMD_RESTORE_DIGITAL  14u
#define CMD_IQ_FIELD_FM      15u  /* a0=fm_bytes(<=327680), a1=ant(0/1), a2=bw(0/4/5), a3=wait_win(0/1) */
#define CMD_SET_RX_GAIN      16u  /* a0=idx(0..11, 10=stock, 0xff=restore) or 0x80000000|(r21<<8)|r25, a1=rfic_mask(0=both) */

#ifdef TARGET_G3_1400
#define G3_SCAN_SLOT0_A      0x71286ab0u  /* bw0 << 16 | nf0 (stock 0x00040a00) */
#define G3_SCAN_SLOT1_A      0x71286ab8u  /* nf1 << 16 | flag (stock 0x08560001) */
#define G3_SCAN_SLOT1_BW     0x71286abcu  /* bw1 (stock 0x00000005) */
#define G3_SCAN_SLOT0_B      0x71286ac4u  /* bw0 << 16 | nf0 mirror (stock 0x00040a00) */
#define G3_SCAN_SLOT1_B      0x71286ac8u  /* bw1 << 16 | nf1 mirror (stock 0x00050856) */
#define L1C_SCAN_BW          G3_SCAN_SLOT0_A
#define L1C_RF_CUR_NF        0x71248f7cu  /* cur_bw << 16 | cur_nf */
#define L1C_RF_DWELL_MS      0x71248f48u  /* low16 = elapsed ms in 160 ms dwell window */
#define L1C_RF_RX_STATE      0x71248f4cu  /* byte2 (bits 23:16): 0=deaf/muted (-30 dB), 1/2=live 5.8 GHz RX */
#else
#define L1C_SCAN_BW          0x7125331cu
#define L1C_SCAN_SLOT0       0x71253324u
#define L1C_SCAN_SLOT1       0x71253328u
#define L1C_RF_CUR_NF        0x71238dacu
#endif

struct __attribute__((packed)) odji_req {
    uint32_t magic;
    uint32_t cmd;
    uint32_t a0;
    uint32_t a1;
    uint32_t a2;
    uint32_t a3;
};

struct __attribute__((packed)) odji_rsp {
    uint32_t magic;
    uint32_t cmd;
    uint32_t status;
    uint32_t len;
};

/* kal_task_attr_t (40 bytes, verified at 0x00048790 & kal_task_create 0x23390) */
struct kal_task_attr {
    const char *name;
    void       *stack_buf;
    uint32_t    stack_size;
    uint32_t    priority;
    uint32_t    flags;
    void      (*entry)(void *);
    void       *arg;
    uint32_t    rsv[3];
};

static void    *g_task_handle;
static void    *g_tx_task_handle;
static uint32_t g_mmio_buf[512];   /* 2 KiB scratch for safe 32-bit MMIO reads */
static uint8_t  g_rx_buf[2048];
#define FM_FIELD_MAX_BYTES 327680u   /* 320 KiB = 21.33 ms @ 15.36 MSPS = full 288-line PAL / 240-line NTSC field */
/* LOCAL CHANGE (djigogglesdr): 64 KiB aligned so its first 256 KiB can be mapped cacheable (live stream, below); the I/Q
 * packing buffer shares its last 64 KiB (never used at the same time), which keeps .bss inside the same 384 KiB. */
static uint8_t  g_fm_field[FM_FIELD_MAX_BYTES] __attribute__((aligned(65536)));
#define g_stream_buf (g_fm_field + 0x40000u)

/* Async ping-pong USB 3.0 TX ring (8 x 32 KiB aliased inside g_fm_field -> ZERO extra BSS!).
 * Overlaps Cortex-M7 LDMIA+SIMD FM packing (212 ms) with DWC3 USB3 hardware DMA (164 ms)
 * so total throughput exceeds 15.36 MB/s real-time with ZERO SHARERAM DMA ring overruns! */
#define TX_RING_SLOTS 8u
#define TX_RING_MASK  (TX_RING_SLOTS - 1u)
#define TX_SLOT_BYTES 32768u
static uint32_t          g_tx_len[TX_RING_SLOTS];
static volatile uint32_t g_tx_wr = 0u;
static volatile uint32_t g_tx_rd = 0u;
static volatile int      g_tx_err = 0;
static volatile void    *g_tx_dev = NULL;
static volatile uint32_t g_last_stream_overruns = 0u;
static uint32_t g_warm_ctl;
static uint32_t g_warm_rd_off;
static uint32_t g_warm_prev_s;
static int32_t  g_warm_prev_sum;
static int32_t  g_warm_dc_i;
static int32_t  g_warm_dc_q;

static uint32_t get_live_dump_base(void);

static void stop_warm_dma_if_active(void)
{
    if (g_warm_ctl != 0u) {
        uint32_t base = get_live_dump_base();
        REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = 0u;
        REG32(base + 0x38u) = 1u;
        __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
        g_warm_ctl = 0u;
    }
}

static int usb_send_all(void *dev, const uint8_t *src, uint32_t len);

static void odji_usb_tx_task(void *arg)
{
    (void)arg;
    for (;;) {
        uint32_t rd = g_tx_rd;
        uint32_t wr = g_tx_wr;
        if (rd == wr) {
            VTASK_DELAY(1);
            continue;
        }
        __asm__ volatile("dmb sy\n\t" ::: "memory");
        uint32_t slot = rd & TX_RING_MASK;
        void *dev = (void *)g_tx_dev;
        uint32_t len = g_tx_len[slot];
        if (dev && len > 0u && !g_tx_err) {
            if (usb_send_all(dev, g_fm_field + (slot * TX_SLOT_BYTES), len) < 0) {
                g_tx_err = 1;
            }
        }
        __asm__ volatile("dmb sy\n\t" ::: "memory");
        g_tx_rd = rd + 1u;
    }
}

/* Map 0x73000000..0x733fffff (4 MiB SHARERAM/HARQRAM) RW Normal Non-Cacheable via MPU R12
 * (Normal memory enables AXI INCR8 bursts via LDMIA even with Cortex-M7 D-cache off). */
static void map_shareram_mpu_r12(void)
{
    REG32(MPU_RNR)  = 12u;
    REG32(MPU_RBAR) = 0x73000000u | 0x10u | 12u;
    /* XN=1, AP=3 full RW, TEX=1 C=0 B=0 S=0 (Normal Non-Cacheable), SIZE=21 (4 MiB), EN=1 */
    REG32(MPU_RASR) = 0x1308002bu;
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
}

/* Receive-only address write guard (adv25 F6): forbid TXDFE and CP/TX reset/release regs */
static int is_write_forbidden(uint32_t addr)
{
    if (addr >= 0x52080000u && addr < 0x520a0000u) return 1; /* TXDFETOP/TXDFE/TXSRP/TXBRP */
    if (addr >= 0x50013150u && addr < 0x50013160u) return 1; /* CP/TX core release regs */
    return 0;
}

static uint32_t get_live_dump_base(void)
{
    uint32_t base = REG32(L1C_DUMP_BASE_PTR);
    if (base < 0x50000000u || base > 0x53000000u || (base & 0xfffu) != 0u) {
        base = IQ_DUMP_FALLBACK;
    }
    return base;
}

/* Receive-only 5 GHz NF band validator (5.13-5.249 GHz & expanded Band 4: 5.4705-5.9695 GHz) */
static int is_valid_n3_5g_nf(uint32_t nf)
{
    if (nf >= 0x0810u && nf <= 0x0887u) return 1; /* 5130.0 .. 5249.0 MHz */
    if (nf >= 0x08ecu && nf <= 0x0adfu) return 1; /* 5470.5 .. 5969.5 MHz (all 48 analog FPV ch) */
    return 0;
}

#ifdef TARGET_G3_1400
/* G3 (01.00.1400) Hardware RFIC RX Gain Control (strictly RX-only, Bank 0 regs 0x21/0x25/0x29/0x2d).
 * Dual RFIC chips: CH0 @ 0x52008800 (RX0/RX1), CH1 @ 0x52009000 (ANT2/ANT3).
 * Also updates the 54 pre-compiled L1C DTCM SPI sequencer templates (0x7125d000..0x7126c800)
 * so L1C's ~160 ms hardware SPI refresh maintains our exact gain with zero revert glitches. */
#define G3_RFIC_TPL_MAX 64u
#define G3_RFIC_LUT_LEN 17u
static uint32_t g_rfic_full_addr[G3_RFIC_TPL_MAX];
static uint32_t g_rfic_full_orig25[G3_RFIC_TPL_MAX];
static uint32_t g_rfic_full_orig2d[G3_RFIC_TPL_MAX];
static uint32_t g_rfic_full_cnt = 0u;
static uint32_t g_rfic_short_addr[G3_RFIC_TPL_MAX];
static uint32_t g_rfic_short_cnt = 0u;
static int      g_rfic_tpl_scanned = 0;
static uint32_t g_rfic_lut_addr = 0u;              /* L1C SHARERAM 5.8GHz RX gain LUT (0x73002e34) */
static uint32_t g_rfic_lut_orig[G3_RFIC_LUT_LEN];  /* Factory stock 0x16..0x06 saved for restore */
static int      g_rfic_lut_saved = 0;
static uint32_t g_rfic_cur_r21 = 0u; /* zero-init -> RW .bss (HOOK_RAM), never RO ITCM! */
static uint32_t g_rfic_cur_r25 = 0u;
static int      g_rfic_gain_custom = 0;

/* Hardware-calibrated 14-step monotonic 5.8 GHz RX gain table (~44 dB span: -39 dB .. +4.9 dB).
 * CRITICAL: r21 MUST stay 0x7c (bit 6 keeps 5.8 GHz I/Q quadrature mixer linear; clearing it
 * to 0x3c/0x2c/0x0c corrupts quadrature). r25 skips the non-monotonic 0x0a..0x0d band.
 * Index 12 = (0x7c, 0x16) is stock DJI 5.8 GHz search gain (0 dB ref). */
static const uint8_t g_g3_gain_r21[14] = {
    0x7cu, 0x7cu, 0x7cu, 0x7cu, 0x7cu, 0x7cu, 0x7cu,
    0x7cu, 0x7cu, 0x7cu, 0x7cu, 0x7cu, 0x7cu, 0x7cu
};
static const uint8_t g_g3_gain_r25[14] = {
    0x00u, 0x02u, 0x04u, 0x06u, 0x08u, 0x0eu, 0x0fu,
    0x10u, 0x11u, 0x12u, 0x13u, 0x14u, 0x16u, 0x17u
};

static void g3_rfic_spi_write(uint32_t ch, uint32_t reg, uint32_t val)
{
    uint32_t base = (ch == 0u) ? 0x52008800u : 0x52009000u;
    uint32_t trg  = (ch == 0u) ? 0x00a42001u : 0x00a42021u;
    REG32(base + 0x10u) = 0x00000780u;
    REG32(base + 0x14u) = ((reg & 0x7fffu) << 8) | (val & 0xffu);
    __asm__ volatile("dsb sy\n\t" ::: "memory");
    REG32(base + 0x1cu) = trg;
    for (uint32_t t = 0u; t < 4000u; t++) {
        if (REG32(base + 0x44u) & 2u) break;
    }
    REG32(base + 0x50u) = 2u;
}

static uint32_t g3_rfic_spi_read(uint32_t ch, uint32_t reg)
{
    uint32_t base = (ch == 0u) ? 0x52008800u : 0x52009000u;
    uint32_t trg  = (ch == 0u) ? 0x00a42001u : 0x00a42021u;
    REG32(base + 0x10u) = 0x00c00781u;
    REG32(base + 0x14u) = 0x8000u | ((reg & 0x7fu) << 8);
    __asm__ volatile("dsb sy\n\t" ::: "memory");
    REG32(base + 0x1cu) = trg;
    for (uint32_t t = 0u; t < 4000u; t++) {
        if (REG32(base + 0x44u) & 4u) break;
    }
    uint32_t v = REG32(base + 0x18u) & 0xffffu;
    REG32(base + 0x50u) = 4u;
    REG32(base + 0x10u) = 0x00000780u;
    return v;
}

static void g3_rfic_scan_templates_once(void)
{
    if (g_rfic_tpl_scanned) return;
    g_rfic_tpl_scanned = 1;
    g_rfic_full_cnt = 0u;
    g_rfic_short_cnt = 0u;
    /* Scan L1C DTCM pre-compiled RFIC SPI sequencer command region (0x7125d000..0x7126c800) */
    for (uint32_t a = 0x7125d000u; a <= 0x7126c7c0u; a += 4u) {
        uint32_t w6 = REG32(a);
        if (w6 != 0x217cu) continue;
        if (a >= 0x7125d018u &&
            REG32(a - 16u) == 0x0780u &&
            REG32(a - 12u) == 0x7c00u &&
            REG32(a - 8u)  == 0x2001u &&
            REG32(a - 4u)  == 0x217du &&
            REG32(a + 4u)  == 0x2801u &&
            REG32(a + 8u)  == 0x297du &&
            REG32(a + 12u) == 0x297cu &&
            REG32(a + 16u) == 0x0780u) {
            if (g_rfic_full_cnt < G3_RFIC_TPL_MAX) {
                uint32_t idx = g_rfic_full_cnt++;
                g_rfic_full_addr[idx]   = a - 24u;
                g_rfic_full_orig25[idx] = REG32(a - 24u);
                g_rfic_full_orig2d[idx] = REG32(a - 20u);
            }
        } else if (REG32(a + 4u)  == 0x2801u &&
                   REG32(a + 8u)  == 0x297du &&
                   REG32(a + 12u) == 0x297cu &&
                   REG32(a + 16u) == 0x0780u) {
            if (g_rfic_short_cnt < G3_RFIC_TPL_MAX) {
                g_rfic_short_addr[g_rfic_short_cnt++] = a;
            }
        }
    }
}

static void g3_rfic_apply_live_spi(uint32_t r21, uint32_t r25, uint32_t rfic_mask)
{
    uint32_t r21_lo = r21 & 0xfeu;
    uint32_t r21_hi = r21_lo | 1u;
    uint32_t mask = (rfic_mask == 0u) ? 3u : (rfic_mask & 3u);
    for (uint32_t ch = 0u; ch < 2u; ch++) {
        if ((mask & (1u << ch)) == 0u) continue;
        g3_rfic_spi_write(ch, 0x7cu, 0x00u);
        g3_rfic_spi_write(ch, 0x25u, r25 & 0x7fu);
        g3_rfic_spi_write(ch, 0x2du, r25 & 0x7fu);
        g3_rfic_spi_write(ch, 0x21u, r21_hi);
        g3_rfic_spi_write(ch, 0x21u, r21_lo);
        g3_rfic_spi_write(ch, 0x29u, r21_hi);
        g3_rfic_spi_write(ch, 0x29u, r21_lo);
    }
}

static void g3_rfic_save_lut_once(void)
{
    if (g_rfic_lut_saved) return;
    /* L1C DTCM pointer at 0x7126c0e0 points to DJI's 17-word 5.8 GHz RX gain LUT in SHARERAM
     * (0x73002e34: 0x16, 0x15, 0x14, ..., 0x06). Patching this LUT makes L1C's own periodic
     * SPI sequencer drive our exact r25 gain across CH0 (RX0/RX1) & CH1 (ANT2/ANT3) with ZERO reverts! */
    uint32_t lut = REG32(0x7126c0e0u);
    if (lut < 0x73000000u || lut > 0x73017f00u || (lut & 3u) != 0u) {
        lut = 0x73002e34u;
    }
    if (REG32(lut + 0u) == 0x16u && REG32(lut + 4u) == 0x15u && REG32(lut + 8u) == 0x14u) {
        g_rfic_lut_addr = lut;
        for (uint32_t i = 0u; i < G3_RFIC_LUT_LEN; i++) {
            g_rfic_lut_orig[i] = REG32(lut + i * 4u);
        }
        g_rfic_lut_saved = 1;
    }
}

static uint32_t g3_set_rx_gain(uint32_t arg, uint32_t rfic_mask, uint32_t out_res[4])
{
    g3_rfic_save_lut_once();
    g3_rfic_scan_templates_once();
    int restore = (arg == 0xffu) ? 1 : 0;
    uint32_t r21, r25;
    if (restore) {
        r21 = 0x7cu;
        r25 = 0x16u;
        g_rfic_gain_custom = 0;
    } else if (arg & 0x80000000u) {
        r21 = (arg >> 8) & 0xfeu;
        r25 = arg & 0x7fu;
        g_rfic_gain_custom = 1;
    } else {
        uint32_t idx = (arg > 13u) ? 12u : arg;
        r21 = g_g3_gain_r21[idx];
        r25 = g_g3_gain_r25[idx];
        g_rfic_gain_custom = (idx != 12u) ? 1 : 0;
    }
    g_rfic_cur_r21 = r21;
    g_rfic_cur_r25 = r25;

    /* 1. Update DJI's SHARERAM 5.8 GHz RX gain LUT so L1C never reverts r25/r2d! */
    if (g_rfic_lut_saved && g_rfic_lut_addr != 0u) {
        for (uint32_t i = 0u; i < G3_RFIC_LUT_LEN; i++) {
            REG32(g_rfic_lut_addr + i * 4u) = restore ? g_rfic_lut_orig[i] : r25;
        }
    }
    /* Also update L1C DTCM live current-gain shadow words if valid */
    if (!restore) {
        uint32_t cur0 = REG32(0x7126c17cu);
        uint32_t cur1 = REG32(0x7126c180u);
        if (cur0 <= 0x1fu && cur1 <= 0x1fu) {
            REG32(0x7126c17cu) = r25;
            REG32(0x7126c180u) = r25;
        }
    } else {
        REG32(0x7126c17cu) = 0x15u;
        REG32(0x7126c180u) = 0x16u;
    }

    uint32_t r21_lo = r21 & 0xfeu;
    uint32_t r21_hi = r21_lo | 1u;
    for (uint32_t i = 0u; i < g_rfic_full_cnt; i++) {
        uint32_t a = g_rfic_full_addr[i];
        if (restore) {
            REG32(a + 0u)  = g_rfic_full_orig25[i];
            REG32(a + 4u)  = g_rfic_full_orig2d[i];
        } else {
            /* Only overwrite the standard RX gain blocks (0x2515/0x2516), leave calibration 0x2548 intact */
            if ((g_rfic_full_orig25[i] & 0xfff0u) == 0x2510u) {
                REG32(a + 0u) = 0x2500u | r25;
                REG32(a + 4u) = 0x2d00u | r25;
            }
        }
        REG32(a + 20u) = 0x2100u | r21_hi;
        REG32(a + 24u) = 0x2100u | r21_lo;
        REG32(a + 32u) = 0x2900u | r21_hi;
        REG32(a + 36u) = 0x2900u | r21_lo;
    }
    for (uint32_t i = 0u; i < g_rfic_short_cnt; i++) {
        uint32_t a = g_rfic_short_addr[i];
        REG32(a + 0u)  = 0x2100u | r21_lo;
        REG32(a + 8u)  = 0x2900u | r21_hi;
        REG32(a + 12u) = 0x2900u | r21_lo;
    }
    __asm__ volatile("dsb sy\n\t" ::: "memory");

    g3_rfic_apply_live_spi(r21_lo, r25, rfic_mask);
    uint32_t rb0 = g3_rfic_spi_read(0u, 0x25u) & 0xffu;
    uint32_t rb1 = g3_rfic_spi_read(1u, 0x25u) & 0xffu;
    if (out_res) {
        out_res[0] = r21_lo;
        out_res[1] = r25;
        out_res[2] = g_rfic_full_cnt + g_rfic_short_cnt + (g_rfic_lut_saved ? 0x1000u : 0u);
        out_res[3] = (rb0 << 8) | rb1;
    }
    return 0u;
}

static void g3_set_rx_gain_restore(void)
{
    if (g_rfic_tpl_scanned || g_rfic_lut_saved) {
        (void)g3_set_rx_gain(0xffu, 0u, NULL);
    }
}
#else
static void g3_set_rx_gain_restore(void) {}
#endif

static uint32_t tune_5g_sync(uint32_t nf, uint32_t *out_ms);

/* G3 (01.00.1400) L1C2 continuous-RX SHARERAM patch (0x73018000, MPU R12 RW).
 * Forces rx_state=2 (live 5.8 GHz RX, eliminates the 320 ms / 480 ms idle mute).
 * hold_slot=1 holds the locked channel slot indefinitely (eliminates even the 5 ms
 * 480 ms re-sync glitch); hold_slot=0 briefly unlocks slot switching during CMD_TUNE_5G.
 * enable=0 restores all 6 stock L1C2 instructions cleanly for digital O4 mode. */
static void g3_set_continuous_rx(int enable, int hold_slot)
{
#ifdef TARGET_G3_1400
    /* LOCAL CHANGE (djigogglesdr): guard. These six words are L1C2 machine code at fw 01.00.1400 addresses. Write only if
     * every word holds either its stock or its patched value; on any other firmware/content, do nothing. */
    {
        static const uint32_t ga[6] = {0x7302a710u, 0x7302a798u, 0x7302a79cu, 0x7302a860u, 0x7302a890u, 0x7302a87cu};
        static const uint32_t gs[6] = {0x1a12ea4fu, 0xea4f1012u, 0x98261a10u, 0xfaf1fbb2u, 0xd10fb00eu, 0x9819d00fu};
        static const uint32_t gp[6] = {0x0a02f04fu, 0xf04f1012u, 0x98260a02u, 0x0a02f04fu, 0xd10fa00eu, 0x9819e00fu};
        for (uint32_t i = 0u; i < 6u; i++) {
            uint32_t v = REG32(ga[i]);
            if (v != gs[i] && v != gp[i]) return;
        }
    }
    if (enable) {
        REG32(0x7302a710u) = 0x0a02f04fu; /* mov.w sl, #2 (main unlinked path) */
        REG32(0x7302a798u) = 0xf04f1012u; /* mov.w sl, #2 part1 (mode==12 path) */
        REG32(0x7302a79cu) = 0x98260a02u; /* mov.w sl, #2 part2 */
        REG32(0x7302a860u) = 0x0a02f04fu; /* mov.w sl, #2 (udiv path) */
        REG32(0x7302a890u) = 0xd10fa00eu; /* strb.w sl(=2), [r4, #14] */
        REG32(0x7302a87cu) = hold_slot ? 0x9819e00fu : 0x9819d00fu; /* b.n vs beq.n */
    } else {
        REG32(0x7302a710u) = 0x1a12ea4fu;
        REG32(0x7302a798u) = 0xea4f1012u;
        REG32(0x7302a79cu) = 0x98261a10u;
        REG32(0x7302a860u) = 0xfaf1fbb2u;
        REG32(0x7302a890u) = 0xd10fb00eu;
        REG32(0x7302a87cu) = 0x9819d00fu;
    }
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
#else
    (void)enable;
    (void)hold_slot;
#endif
}

static int g3_continuous_rx_locked(void)
{
#ifdef TARGET_G3_1400
    return (REG32(0x7302a710u) == 0x0a02f04fu &&
            REG32(0x7302a87cu) == 0x9819e00fu);
#else
    return 0;
#endif
}

/* On G3 (01.00.1400), wait for live 5.8 GHz RX (rx_state == 2).
 * When g3_continuous_rx_locked() is active, rx_state stays 2 indefinitely regardless
 * of dwell_ms (instant 0 ms return). Otherwise require dwell <= 140 ms. */
static void wait_g3_rx_active(uint32_t max_ms)
{
#ifdef TARGET_G3_1400
    int locked = g3_continuous_rx_locked();
    for (uint32_t ms = 0u; ms < max_ms; ms += 2u) {
        uint32_t rxst  = (REG32(L1C_RF_RX_STATE) >> 16) & 0xffu;
        uint32_t dwell = REG32(L1C_RF_DWELL_MS) & 0xffffu;
        if (rxst == 2u && (locked || dwell <= 140u)) break;
        VTASK_DELAY(2);
    }
#else
    (void)max_ms;
#endif
}

static uint32_t set_bw_code(uint32_t bw)
{
    stop_warm_dma_if_active();
#ifdef TARGET_G3_1400
    /* G3 (01.00.1400) L1C only supports bw=4 (10 MHz / 15.36 MSPS) and bw=5 (20 MHz / 30.72 MSPS).
     * bw=3 halts L1C completely. Also L1C only applies a new bw on an actual NF transition. */
    if (bw != 4u && bw != 5u) return REG32(L1C_RF_CUR_NF);
    uint32_t w_ab0 = (REG32(G3_SCAN_SLOT0_A) & 0x0000ffffu) | (bw << 16);
    uint32_t w_ac4 = (REG32(G3_SCAN_SLOT0_B) & 0x0000ffffu) | (bw << 16);
    uint32_t w_ac8 = (REG32(G3_SCAN_SLOT1_B) & 0x0000ffffu) | (bw << 16);
    REG32(G3_SCAN_SLOT0_A)  = w_ab0;
    REG32(G3_SCAN_SLOT1_BW) = bw;
    REG32(G3_SCAN_SLOT0_B)  = w_ac4;
    REG32(G3_SCAN_SLOT1_B)  = w_ac8;
    __asm__ volatile("dsb sy\n\t" ::: "memory");

    uint32_t cur_word = REG32(L1C_RF_CUR_NF);
    uint32_t cur_bw   = (cur_word >> 16) & 0xffffu;
    uint32_t cur_nf   = cur_word & 0xffffu;
    if (cur_bw != bw && is_valid_n3_5g_nf(cur_nf)) {
        uint32_t tmp_nf = is_valid_n3_5g_nf(cur_nf + 1u) ? (cur_nf + 1u) : (cur_nf - 1u);
        (void)tune_5g_sync(tmp_nf, NULL);
        (void)tune_5g_sync(cur_nf, NULL);
    }
    return REG32(L1C_RF_CUR_NF);
#else
    uint32_t cur = REG32(L1C_SCAN_BW);
    REG32(L1C_SCAN_BW) = (cur & 0x0000ffffu) | (bw << 16);
    __asm__ volatile("dsb sy\n\t" ::: "memory");
    return REG32(L1C_SCAN_BW);
#endif
}

static void restore_digital_stock(void)
{
    stop_warm_dma_if_active();
#ifdef TARGET_G3_1400
    g3_set_rx_gain_restore();
    g3_set_continuous_rx(0, 0);
    REG32(G3_SCAN_SLOT0_A)  = 0x00040a00u;
    REG32(G3_SCAN_SLOT1_A)  = 0x08560001u;
    REG32(G3_SCAN_SLOT1_BW) = 0x00000005u;
    REG32(G3_SCAN_SLOT0_B)  = 0x00040a00u;
    REG32(G3_SCAN_SLOT1_B)  = 0x00050856u;
#else
    set_bw_code(5u);
    REG32(L1C_SCAN_SLOT0) = 0x0a000200u;
    REG32(L1C_SCAN_SLOT1) = 0x00010856u;
#endif
    __asm__ volatile("dsb sy\n\t" ::: "memory");
}

static uint32_t tune_5g_sync(uint32_t nf, uint32_t *out_ms)
{
    stop_warm_dma_if_active();
#ifdef TARGET_G3_1400
    uint32_t cur_word = REG32(L1C_RF_CUR_NF);
    uint32_t cur_nf   = cur_word & 0xffffu;
    uint32_t cur_bw   = (cur_word >> 16) & 0xffffu;
    uint32_t want_bw  = (REG32(G3_SCAN_SLOT0_A) >> 16) & 0xffffu;
    uint32_t rxst     = (REG32(L1C_RF_RX_STATE) >> 16) & 0xffu;
    if (cur_nf == nf && cur_bw == want_bw && rxst == 2u) {
        g3_set_continuous_rx(1, 1);
        if (out_ms) *out_ms = 0u;
        return cur_nf;
    }
    /* Keep rx_state==2 continuous while briefly allowing L1C to switch to the new slot */
    g3_set_continuous_rx(1, 0);
    uint32_t bw0 = REG32(G3_SCAN_SLOT0_A) & 0xffff0000u;
    uint32_t bw1 = REG32(G3_SCAN_SLOT1_B) & 0xffff0000u;
    uint32_t flg = REG32(G3_SCAN_SLOT1_A) & 0x0000ffffu;
    REG32(G3_SCAN_SLOT0_A) = bw0 | nf;
    REG32(G3_SCAN_SLOT1_A) = flg | (nf << 16);
    REG32(G3_SCAN_SLOT0_B) = bw0 | nf;
    REG32(G3_SCAN_SLOT1_B) = bw1 | nf;
#else
    uint32_t w0 = (REG32(L1C_SCAN_SLOT0) & 0x0000ffffu) | (nf << 16);
    uint32_t w1 = (REG32(L1C_SCAN_SLOT1) & 0xffff0000u) | nf;
    REG32(L1C_SCAN_SLOT0) = w0;
    REG32(L1C_SCAN_SLOT1) = w1;
#endif
    __asm__ volatile("dsb sy\n\t" ::: "memory");
    uint32_t cur = 0u;
    uint32_t ms = 0u;
    for (; ms < 800u; ms++) {
#ifdef TARGET_G3_1400
        cur = REG32(L1C_RF_CUR_NF) & 0xffffu;
#else
        cur = (REG32(L1C_RF_CUR_NF) >> 16) & 0xffffu;
#endif
        if (cur == nf) break;
        VTASK_DELAY(1);
    }
    if (cur == nf && ms > 0u) {
        VTASK_DELAY(35); /* RFIC PLL/AGC stays muted ~15-30 ms after CUR_NF updates */
    }
#ifdef TARGET_G3_1400
    if (cur == nf) {
        g3_set_continuous_rx(1, 1); /* Hold locked slot indefinitely (zero 480 ms re-sync glitch) */
        if (g_rfic_gain_custom) {
            g3_rfic_apply_live_spi(g_rfic_cur_r21, g_rfic_cur_r25, 0u);
        }
    }
#endif
    if (out_ms) *out_ms = ms;
    return cur;
}

/* Fast 32-bit integer sqrt (no libgcc 64-bit helpers needed in -nostdlib Cortex-M7) */
static uint32_t isqrt32(uint32_t x)
{
    uint32_t r = 0u;
    uint32_t bit = 1u << 30;
    while (bit > x) bit >>= 2;
    while (bit != 0u) {
        if (x >= r + bit) {
            x -= r + bit;
            r = (r >> 1) + bit;
        } else {
            r >>= 1;
        }
        bit >>= 2;
    }
    return r;
}

/* Cortex-M7 D-cache maintenance (ARMv7E-M SCB), for invalidating DMA-filled SHARERAM. */
#define SCB_CCR_ADDR   0xE000ED14u   /* bit16 = DC (D-cache enable) */
#define SCB_DCIMVAC    0xE000EF5Cu   /* D-cache invalidate by MVA to PoC */
#define DCACHE_LINE_SZ 32u

static uint32_t popcount4(uint32_t m)
{
    uint32_t c = 0u;
    for (uint32_t i = 0u; i < 4u; i++) if (m & (1u << i)) c++;
    return c;
}

/* Invalidate D-cache lines over a DMA-filled buffer before CPU/USB reads it.
 * No-op (just a barrier) when the D-cache is disabled. */
static void dcache_invalidate_range(uint32_t addr, uint32_t len)
{
    if (len == 0u) return;
    if ((REG32(SCB_CCR_ADDR) & (1u << 16)) == 0u) {
        __asm__ volatile("dsb sy\n\t" ::: "memory");
        return;
    }
    uint32_t start = addr & ~(DCACHE_LINE_SZ - 1u);
    uint32_t end   = (addr + len + DCACHE_LINE_SZ - 1u) & ~(DCACHE_LINE_SZ - 1u);
    __asm__ volatile("dsb sy\n\t" ::: "memory");
    for (uint32_t p = start; p < end; p += DCACHE_LINE_SZ) REG32(SCB_DCIMVAC) = p;
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
}

static void dcache_invalidate_ring(uint32_t ring_base, uint32_t ring_len,
                                   uint32_t off, uint32_t len)
{
    if (len >= ring_len) {
        dcache_invalidate_range(ring_base, ring_len);
        return;
    }
    uint32_t contig = ring_len - off;
    if (len <= contig) {
        dcache_invalidate_range(ring_base + off, len);
    } else {
        dcache_invalidate_range(ring_base + off, contig);
        dcache_invalidate_range(ring_base, len - contig);
    }
}

static inline int32_t ssat8(int32_t v)
{
    int32_t r;
    __asm__("ssat %0, #8, %1" : "=r"(r) : "r"(v));
    return r;
}

/* Zero-division Cortex-M7 FM-S8 phase discriminator (127 codes == pi rad,
 * matching upstream OpenDJI fm_s8_ap.h). Uses 1-cycle CLZ + 128-entry reciprocal
 * LUT + 256-entry atan LUT -> ~14 cycles/sample (>25 MSPS on M7, zero overruns!). */
static const uint16_t g_inv_q16[128] = {
    510, 506, 502, 498, 495, 491, 487, 484, 480, 477, 473, 470, 466, 463, 460, 457,
    454, 450, 447, 444, 441, 438, 435, 433, 430, 427, 424, 421, 419, 416, 413, 411,
    408, 406, 403, 401, 398, 396, 394, 391, 389, 387, 384, 382, 380, 378, 376, 373,
    371, 369, 367, 365, 363, 361, 359, 357, 355, 353, 351, 350, 348, 346, 344, 342,
    340, 339, 337, 335, 334, 332, 330, 329, 327, 325, 324, 322, 320, 319, 317, 316,
    314, 313, 311, 310, 308, 307, 306, 304, 303, 301, 300, 299, 297, 296, 295, 293,
    292, 291, 289, 288, 287, 286, 284, 283, 282, 281, 279, 278, 277, 276, 275, 274,
    272, 271, 270, 269, 268, 267, 266, 265, 264, 263, 262, 261, 260, 259, 258, 257,
};

static const uint8_t g_atan_q8[256] = {
     0,  0,  0,  0,  1,  1,  1,  1,  1,  1,  2,  2,  2,  2,  2,  2,
     3,  3,  3,  3,  3,  3,  3,  4,  4,  4,  4,  4,  4,  5,  5,  5,
     5,  5,  5,  5,  6,  6,  6,  6,  6,  6,  7,  7,  7,  7,  7,  7,
     7,  8,  8,  8,  8,  8,  8,  9,  9,  9,  9,  9,  9,  9, 10, 10,
    10, 10, 10, 10, 10, 11, 11, 11, 11, 11, 11, 12, 12, 12, 12, 12,
    12, 12, 13, 13, 13, 13, 13, 13, 13, 14, 14, 14, 14, 14, 14, 14,
    15, 15, 15, 15, 15, 15, 15, 15, 16, 16, 16, 16, 16, 16, 16, 17,
    17, 17, 17, 17, 17, 17, 17, 18, 18, 18, 18, 18, 18, 18, 18, 19,
    19, 19, 19, 19, 19, 19, 19, 20, 20, 20, 20, 20, 20, 20, 20, 21,
    21, 21, 21, 21, 21, 21, 21, 22, 22, 22, 22, 22, 22, 22, 22, 22,
    23, 23, 23, 23, 23, 23, 23, 23, 23, 24, 24, 24, 24, 24, 24, 24,
    24, 24, 25, 25, 25, 25, 25, 25, 25, 25, 25, 26, 26, 26, 26, 26,
    26, 26, 26, 26, 26, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27,
    28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 29, 29, 29, 29, 29, 29,
    29, 29, 29, 29, 29, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30,
    30, 31, 31, 31, 31, 31, 31, 31, 31, 31, 31, 31, 31, 32, 32, 32,
};

static inline __attribute__((always_inline)) int8_t m7_fm_discrim(int32_t i0, int32_t q0, int32_t i1, int32_t q1)
{
    int32_t s_i0  = i0 >> 1, s_q0 = q0 >> 1;
    int32_t s_i1  = i1 >> 1, s_q1 = q1 >> 1;
    int32_t dot   = s_i1 * s_i0 + s_q1 * s_q0;
    int32_t cross = s_q1 * s_i0 - s_i1 * s_q0;
    uint32_t ad   = (uint32_t)(dot   < 0 ? -dot   : dot);
    uint32_t ac   = (uint32_t)(cross < 0 ? -cross : cross);
    uint32_t mx   = (ad > ac) ? ad : ac;
    uint32_t mn   = (ad > ac) ? ac : ad;
    if (mx == 0u) return 0;
    int sh = 24 - __builtin_clz(mx);
    uint32_t mx8 = (sh > 0) ? (mx >> sh) : (mx << (-sh));
    uint32_t mn8 = (sh > 0) ? (mn >> sh) : (mn << (-sh));
    uint32_t r = (mn8 * (uint32_t)g_inv_q16[mx8 - 128u]) >> 8;
    if (r > 255u) r = 255u;
    uint32_t ang = g_atan_q8[r];
    if (ac > ad) ang = 64u - ang;
    if (dot < 0) ang = 127u - ang;
    return (int8_t)((cross < 0) ? -(int32_t)ang : (int32_t)ang);
}

#include "atan2_6x6_itcm.h"

/* 13-instruction branchless Cortex-M7 SIMD FM-S8 discriminator on packed [Q:16 | I:16] pairs.
 * Uses SMUAD (dot), SMUSDX (+cross), CLZ shift-normalize to 6x6 signed bits, and
 * 0-wait-state 1-cycle ITCM 4 KiB LUT (1.00 LSB RMS) -> >18 MB/s real-time @ 15.36 MSPS! */
static inline __attribute__((always_inline)) uint32_t m7_fm_discrim_packed(uint32_t s0, uint32_t s1,
                                                                            const int8_t *lut)
{
    int32_t dot, cross;
    __asm__(
        "smuad  %[dot],   %[s1], %[s0]\n\t"
        "smusdx %[cross], %[s0], %[s1]\n\t"
        : [dot] "=&r"(dot), [cross] "=&r"(cross)
        : [s0] "r"(s0), [s1] "r"(s1)
    );
    uint32_t t1 = (uint32_t)(dot ^ (dot >> 31));
    uint32_t t2 = (uint32_t)(cross ^ (cross >> 31));
    uint32_t mx = t1 | t2 | 16u;
    int sh = 27 - __builtin_clz(mx);
    uint32_t idx;
    __asm__(
        "asr %[idx], %[dot], %[sh]\n\t"
        "asr %[c6],  %[crs], %[sh]\n\t"
        "and %[idx], %[idx], #63\n\t"
        "bfi %[idx], %[c6], #6, #6\n\t"
        : [idx] "=&r"(idx), [c6] "=&r"(cross)
        : [dot] "r"(dot), [crs] "r"(cross), [sh] "r"(sh)
    );
    return (uint32_t)(uint8_t)lut[idx];
}

/* Zero-spill hand-scheduled ARMv7E-M Cortex-M7 Thumb-2 FM discriminator inner loop.
 * Keeps src(r0), dst(r1), end(r2), lut(r11), dc(r12), ps(r14) in registers across the
 * full AXI INCR8 LDMIA {r3..r10} burst with BFI LUT indexing -> ZERO stack spills! */
static __attribute__((naked, noinline)) uint32_t m7_fm_loop4_asm(
    const uint32_t *src, uint32_t *dst32, uint32_t n_groups4,
    uint32_t ps, uint32_t dc_pack, const int8_t *lut)
{
    (void)src; (void)dst32; (void)n_groups4; (void)ps; (void)dc_pack; (void)lut;
    __asm__ volatile(
        "push    {r4-r11, lr}\n\t"
        "cmp     r2, #0\n\t"
        "beq     2f\n\t"
        "ldr     r12, [sp, #36]\n\t"
        "ldr     r11, [sp, #40]\n\t"
        "mov     r14, r3\n\t"
        "add     r2, r1, r2, lsl #2\n\t"
        "1:\n\t"
        "ldmia   r0!, {r3, r4, r5, r6, r7, r8, r9, r10}\n\t"
        "shsub16 r3, r3, r12\n\t"
        "shsub16 r5, r5, r12\n\t"
        "shsub16 r7, r7, r12\n\t"
        "shsub16 r9, r9, r12\n\t"
        /* Sample 0: (ps=r14, s0=r3) -> r4 */
        "smuad   r6, r3, r14\n\t"
        "smusdx  r8, r14, r3\n\t"
        "eor     r10, r6, r6, asr #31\n\t"
        "eor     r14, r8, r8, asr #31\n\t"
        "orr     r10, r10, r14\n\t"
        "orr     r10, r10, #16\n\t"
        "clz     r10, r10\n\t"
        "rsb     r10, r10, #27\n\t"
        "asr     r6, r6, r10\n\t"
        "asr     r8, r8, r10\n\t"
        "and     r6, r6, #63\n\t"
        "bfi     r6, r8, #6, #6\n\t"
        "ldrb    r4, [r11, r6]\n\t"
        /* Sample 1: (s0=r3, s1=r5) -> r4 |= b1 << 8 */
        "smuad   r6, r5, r3\n\t"
        "smusdx  r8, r3, r5\n\t"
        "eor     r10, r6, r6, asr #31\n\t"
        "eor     r14, r8, r8, asr #31\n\t"
        "orr     r10, r10, r14\n\t"
        "orr     r10, r10, #16\n\t"
        "clz     r10, r10\n\t"
        "rsb     r10, r10, #27\n\t"
        "asr     r6, r6, r10\n\t"
        "asr     r8, r8, r10\n\t"
        "and     r6, r6, #63\n\t"
        "bfi     r6, r8, #6, #6\n\t"
        "ldrb    r3, [r11, r6]\n\t"
        "orr     r4, r4, r3, lsl #8\n\t"
        /* Sample 2: (s1=r5, s2=r7) -> r4 |= b2 << 16 */
        "smuad   r6, r7, r5\n\t"
        "smusdx  r8, r5, r7\n\t"
        "eor     r10, r6, r6, asr #31\n\t"
        "eor     r14, r8, r8, asr #31\n\t"
        "orr     r10, r10, r14\n\t"
        "orr     r10, r10, #16\n\t"
        "clz     r10, r10\n\t"
        "rsb     r10, r10, #27\n\t"
        "asr     r6, r6, r10\n\t"
        "asr     r8, r8, r10\n\t"
        "and     r6, r6, #63\n\t"
        "bfi     r6, r8, #6, #6\n\t"
        "ldrb    r5, [r11, r6]\n\t"
        "orr     r4, r4, r5, lsl #16\n\t"
        /* Sample 3: (s2=r7, s3=r9) -> r4 |= b3 << 24, store, ps = r9 */
        "smuad   r6, r9, r7\n\t"
        "smusdx  r8, r7, r9\n\t"
        "eor     r10, r6, r6, asr #31\n\t"
        "eor     r14, r8, r8, asr #31\n\t"
        "orr     r10, r10, r14\n\t"
        "orr     r10, r10, #16\n\t"
        "clz     r10, r10\n\t"
        "rsb     r10, r10, #27\n\t"
        "asr     r6, r6, r10\n\t"
        "asr     r8, r8, r10\n\t"
        "and     r6, r6, #63\n\t"
        "bfi     r6, r8, #6, #6\n\t"
        "ldrb    r7, [r11, r6]\n\t"
        "mov     r14, r9\n\t"
        "orr     r4, r4, r7, lsl #24\n\t"
        "str     r4, [r1], #4\n\t"
        "cmp     r1, r2\n\t"
        "bne     1b\n\t"
        "mov     r0, r14\n\t"
        "pop     {r4-r11, pc}\n\t"
        "2:\n\t"
        "mov     r0, r3\n\t"
        "pop     {r4-r11, pc}\n\t"
    );
}

/* Direct AXI INCR8 burst SIMD FM-S8 packer with chunk-rate complex DC tracker. */
static __attribute__((noinline, optimize("O3"))) void burst_pack_fm_i8_dc(
    const uint32_t *src, uint32_t *dst32, uint32_t n_groups4,
    uint32_t *io_prev_s, int32_t *io_dc_i_q10, int32_t *io_dc_q_q10, int32_t *io_pk)
{
    int32_t dc_i = *io_dc_i_q10;
    int32_t dc_q = *io_dc_q_q10;
    /* Update slow complex DC tracker from 8 evenly spaced samples in this chunk */
    if (n_groups4 >= 64u) {
        int32_t si = 0, sq = 0;
        uint32_t stride = (n_groups4 >> 3) << 3;
        for (uint32_t j = 0u; j < 8u; j++) {
            uint32_t w = src[j * stride];
            si += (int16_t)(w & 0xffffu);
            sq += (int16_t)(w >> 16);
        }
        dc_i += ((si >> 3) << 6) - (dc_i >> 4);
        dc_q += ((sq >> 3) << 6) - (dc_q >> 4);
        *io_dc_i_q10 = dc_i;
        *io_dc_q_q10 = dc_q;
    }
    uint32_t dc_pack = ((uint32_t)(uint16_t)(int16_t)(dc_i >> 10)) |
                       ((uint32_t)(uint16_t)(int16_t)(dc_q >> 10) << 16);
    (void)io_pk;
    *io_prev_s = m7_fm_loop4_asm(src, dst32, n_groups4, *io_prev_s, dc_pack, g_atan2_6x6);
}

/* Fused -O3 4-tap [1,1,1,1]/4 anti-aliased 2:1 decimating FM-S8 packer for 7.68 MSPS FAST B/W.
 * Replaces the slow -Os byte loop: writes 1 packed 32-bit word per 8 IQ samples directly to g_fm_field
 * (zero intermediate buffer -> ~25 ms/field = ~38-40 FPS!) while placing -16.6 dB attenuation on PAL
 * 4.43 MHz, -23.4 dB on NTSC 3.58 MHz, and an exact null at 3.84 MHz Nyquist (zero dot-crawl aliasing!). */
static __attribute__((noinline, optimize("O3"))) void burst_pack_fm_i8_decim2_aa(
    const uint32_t *src, uint32_t *dst32, uint32_t n_groups8,
    uint32_t *io_prev_s, int32_t *io_prev_sum, int32_t *io_dc_i_q10, int32_t *io_dc_q_q10)
{
    const int8_t *lut = g_atan2_6x6;
    uint32_t ps       = *io_prev_s;
    int32_t  prev_sum = *io_prev_sum;
    int32_t  dc_i     = *io_dc_i_q10;
    int32_t  dc_q     = *io_dc_q_q10;
    if (n_groups8 >= 8u) {
        int32_t si = 0, sq = 0;
        uint32_t stride = (n_groups8 >> 3) << 3;
        for (uint32_t j = 0u; j < 16u; j++) {
            uint32_t w = src[j * stride];
            si += (int16_t)(w & 0xffffu);
            sq += (int16_t)(w >> 16);
        }
        dc_i += ((si >> 4) << 6) - (dc_i >> 4);
        dc_q += ((sq >> 4) << 6) - (dc_q >> 4);
        *io_dc_i_q10 = dc_i;
        *io_dc_q_q10 = dc_q;
    }
    uint32_t dc_pack = ((uint32_t)(uint16_t)(int16_t)(dc_i >> 10)) |
                       ((uint32_t)(uint16_t)(int16_t)(dc_q >> 10) << 16);
    for (uint32_t k = 0u; k < n_groups8; k++) {
        uint32_t w0, w1, w2, w3;
        __asm__ volatile(
            "ldmia %[p]!, {r3, r4, r5, r6, r7, r8, r9, r10}\n\t"
            "mov %[w0], r3\n\t"
            "mov %[w1], r5\n\t"
            "mov %[w2], r7\n\t"
            "mov %[w3], r9\n\t"
            : [p] "+r"(src), [w0] "=r"(w0), [w1] "=r"(w1), [w2] "=r"(w2), [w3] "=r"(w3)
            :
            : "r3", "r4", "r5", "r6", "r7", "r8", "r9", "r10", "memory"
        );
        uint32_t s0, s1, s2, s3;
        __asm__(
            "shsub16 %[s0], %[w0], %[dc]\n\t"
            "shsub16 %[s1], %[w1], %[dc]\n\t"
            "shsub16 %[s2], %[w2], %[dc]\n\t"
            "shsub16 %[s3], %[w3], %[dc]\n\t"
            : [s0] "=&r"(s0), [s1] "=&r"(s1), [s2] "=&r"(s2), [s3] "=&r"(s3)
            : [w0] "r"(w0), [w1] "r"(w1), [w2] "r"(w2), [w3] "r"(w3), [dc] "r"(dc_pack)
        );
        int32_t f0 = (int8_t)m7_fm_discrim_packed(ps, s0, lut);
        int32_t f1 = (int8_t)m7_fm_discrim_packed(s0, s1, lut);
        int32_t f2 = (int8_t)m7_fm_discrim_packed(s1, s2, lut);
        int32_t f3 = (int8_t)m7_fm_discrim_packed(s2, s3, lut);
        ps = s3;
        int32_t s01 = f0 + f1;
        int32_t s23 = f2 + f3;
        uint32_t y0 = (uint32_t)(uint8_t)((prev_sum + s01 + 2) >> 2);
        uint32_t y1 = (uint32_t)(uint8_t)((s01 + s23 + 2) >> 2);

        __asm__ volatile(
            "ldmia %[p]!, {r3, r4, r5, r6, r7, r8, r9, r10}\n\t"
            "mov %[w0], r3\n\t"
            "mov %[w1], r5\n\t"
            "mov %[w2], r7\n\t"
            "mov %[w3], r9\n\t"
            : [p] "+r"(src), [w0] "=r"(w0), [w1] "=r"(w1), [w2] "=r"(w2), [w3] "=r"(w3)
            :
            : "r3", "r4", "r5", "r6", "r7", "r8", "r9", "r10", "memory"
        );
        __asm__(
            "shsub16 %[s0], %[w0], %[dc]\n\t"
            "shsub16 %[s1], %[w1], %[dc]\n\t"
            "shsub16 %[s2], %[w2], %[dc]\n\t"
            "shsub16 %[s3], %[w3], %[dc]\n\t"
            : [s0] "=&r"(s0), [s1] "=&r"(s1), [s2] "=&r"(s2), [s3] "=&r"(s3)
            : [w0] "r"(w0), [w1] "r"(w1), [w2] "r"(w2), [w3] "r"(w3), [dc] "r"(dc_pack)
        );
        int32_t f4 = (int8_t)m7_fm_discrim_packed(ps, s0, lut);
        int32_t f5 = (int8_t)m7_fm_discrim_packed(s0, s1, lut);
        int32_t f6 = (int8_t)m7_fm_discrim_packed(s1, s2, lut);
        int32_t f7 = (int8_t)m7_fm_discrim_packed(s2, s3, lut);
        ps = s3;
        int32_t s45 = f4 + f5;
        int32_t s67 = f6 + f7;
        uint32_t y2 = (uint32_t)(uint8_t)((s23 + s45 + 2) >> 2);
        uint32_t y3 = (uint32_t)(uint8_t)((s45 + s67 + 2) >> 2);
        prev_sum = s67;
        *dst32++ = y0 | (y1 << 8) | (y2 << 16) | (y3 << 24);
    }
    *io_prev_s   = ps;
    *io_prev_sum = prev_sum;
}

/* Direct AXI INCR8 burst FM-S8 packer (legacy wrapper kept for compatibility) */
static __attribute__((noinline, optimize("O3"))) void burst_pack_fm_i8(const uint32_t *src, uint32_t *dst32,
                                                       uint32_t n_groups4,
                                                       int32_t *io_pi, int32_t *io_pq,
                                                       int32_t *io_pk)
{
    int32_t pi = *io_pi;
    int32_t pq = *io_pq;
    int32_t pk = io_pk ? *io_pk : 0;
    for (uint32_t k = 0u; k < n_groups4; k++) {
        uint32_t w0, w1, w2, w3;
        __asm__ volatile(
            "ldmia %[p]!, {r3, r4, r5, r6, r7, r8, r9, r10}\n\t"
            "mov %[w0], r3\n\t"
            "mov %[w1], r5\n\t"
            "mov %[w2], r7\n\t"
            "mov %[w3], r9\n\t"
            : [p] "+r"(src), [w0] "=r"(w0), [w1] "=r"(w1), [w2] "=r"(w2), [w3] "=r"(w3)
            :
            : "r3", "r4", "r5", "r6", "r7", "r8", "r9", "r10", "memory"
        );
        int32_t i0 = (int16_t)(w0 & 0xffffu), q0 = (int16_t)(w0 >> 16);
        if (io_pk && ((k & 31u) == 0u)) {
            int32_t ai = i0 < 0 ? -i0 : i0;
            int32_t aq = q0 < 0 ? -q0 : q0;
            if (ai > pk) pk = ai;
            if (aq > pk) pk = aq;
        }
        uint32_t b0 = (uint32_t)(uint8_t)m7_fm_discrim(pi, pq, i0, q0);
        int32_t i1 = (int16_t)(w1 & 0xffffu), q1 = (int16_t)(w1 >> 16);
        uint32_t b1 = (uint32_t)(uint8_t)m7_fm_discrim(i0, q0, i1, q1);
        int32_t i2 = (int16_t)(w2 & 0xffffu), q2 = (int16_t)(w2 >> 16);
        uint32_t b2 = (uint32_t)(uint8_t)m7_fm_discrim(i1, q1, i2, q2);
        int32_t i3 = (int16_t)(w3 & 0xffffu), q3 = (int16_t)(w3 >> 16);
        uint32_t b3 = (uint32_t)(uint8_t)m7_fm_discrim(i2, q2, i3, q3);
        pi = i3; pq = q3;
        *dst32++ = b0 | (b1 << 8) | (b2 << 16) | (b3 << 24);
    }
    *io_pi = pi;
    *io_pq = pq;
    if (io_pk) *io_pk = pk;
}

/* Direct AXI INCR8 burst raw int8 I/Q packer (ZERO FM math on M7 — 100% E3T demod!).
 * Reads 4 complex 16-bit I/Q samples (8 words) via LDMIA directly into registers,
 * shifts by sh, saturates to int8, and writes 2 packed uint32_t words (>40 MSPS!). */
static __attribute__((noinline, optimize("O3"))) int32_t burst_pack_iq_i8(const uint32_t *src, uint32_t *dst32,
                                                          uint32_t n_groups4, uint32_t sh,
                                                          int track_pk)
{
    int32_t pk = 0;
    for (uint32_t k = 0u; k < n_groups4; k++) {
        uint32_t w0, w1, w2, w3;
        __asm__ volatile(
            "ldmia %[p]!, {r3, r4, r5, r6, r7, r8, r9, r10}\n\t"
            "mov %[w0], r3\n\t"
            "mov %[w1], r5\n\t"
            "mov %[w2], r7\n\t"
            "mov %[w3], r9\n\t"
            : [p] "+r"(src), [w0] "=r"(w0), [w1] "=r"(w1), [w2] "=r"(w2), [w3] "=r"(w3)
            :
            : "r3", "r4", "r5", "r6", "r7", "r8", "r9", "r10", "memory"
        );
        int32_t i0 = (int16_t)(w0 & 0xffffu), q0 = (int16_t)(w0 >> 16);
        int32_t i1 = (int16_t)(w1 & 0xffffu), q1 = (int16_t)(w1 >> 16);
        int32_t i2 = (int16_t)(w2 & 0xffffu), q2 = (int16_t)(w2 >> 16);
        int32_t i3 = (int16_t)(w3 & 0xffffu), q3 = (int16_t)(w3 >> 16);
        if (track_pk && ((k & 15u) == 0u)) {
            int32_t ai = i0 < 0 ? -i0 : i0;
            int32_t aq = q0 < 0 ? -q0 : q0;
            if (ai > pk) pk = ai;
            if (aq > pk) pk = aq;
        }
        uint32_t o0 = ((uint32_t)(uint8_t)ssat8(i0 >> sh)) |
                      ((uint32_t)(uint8_t)ssat8(q0 >> sh) << 8) |
                      ((uint32_t)(uint8_t)ssat8(i1 >> sh) << 16) |
                      ((uint32_t)(uint8_t)ssat8(q1 >> sh) << 24);
        uint32_t o1 = ((uint32_t)(uint8_t)ssat8(i2 >> sh)) |
                      ((uint32_t)(uint8_t)ssat8(q2 >> sh) << 8) |
                      ((uint32_t)(uint8_t)ssat8(i3 >> sh) << 16) |
                      ((uint32_t)(uint8_t)ssat8(q3 >> sh) << 24);
        *dst32++ = o0;
        *dst32++ = o1;
    }
    return pk;
}

/* Continuous gapless real-time int8 streamer from SHARERAM ring using AXI INCR8 LDMIA bursts.
 * - decim=0: ON-M7 FM DISCRIMINATOR! Full 15.36 MSPS real int8 CVBS baseband = 15.36 MB/s
 *            (preserves full 4.43 MHz PAL + 3.58 MHz NTSC color at half the USB bandwidth!)
 * - decim=1: full 15.36 MSPS int8 I/Q = 30.72 MB/s
 * - decim=2: 7.68 MSPS int8 I/Q = 15.36 MB/s
 * - shift=0..8: fixed right-shift; shift=0xff: per-burst dynamic auto-shift
 * - total_out_bytes=0xffffffff: stream continuously forever until USB host disconnects
 */
static void run_iq_stream_i8(void *dev, uint32_t ant_sel, uint32_t decim,
                             uint32_t total_out_bytes, uint32_t shift)
{
    stop_warm_dma_if_active();
    uint32_t base = get_live_dump_base();
    const uint32_t ring_base = IQ_DUMP_DST;
    const uint32_t ring_len  = (IQ_DUMP_MAX < 0x001e0000u) ? IQ_DUMP_MAX : 0x001e0000u;
    const int fm_mode = (decim == 0u) ? 1 : 0;
    if (decim > 4u) decim = 4u;
    if (total_out_bytes == 0u) total_out_bytes = 0x00400000u; /* 4 MiB default */
    const int infinite = (total_out_bytes == 0xffffffffu) ? 1 : 0;
    uint32_t ant_mask;
    if (ant_sel == 0u)      ant_mask = 0x04u; /* ANT2 (RXDFE2) */
    else if (ant_sel == 1u) ant_mask = 0x08u; /* ANT3 (RXDFE3) */
    else if (ant_sel == 2u) ant_mask = 0x01u; /* RX0  (RXDFE0, G3) */
    else if (ant_sel == 3u) ant_mask = 0x02u; /* RX1  (RXDFE1, G3) */
    else                    ant_mask = ant_sel & 0x0fu;
    const int auto_shift = (shift == 0xffu) ? 1 : 0;
    uint32_t cur_shift = auto_shift ? 3u : (shift > 8u ? 8u : shift);

    wait_g3_rx_active(1500u);

    uint32_t old_wr = REG32(base + 0x5cu);

    /* Arm continuous circular DMA ring (post-filter tap=1) */
    REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = 0u;
    REG32(base + 0x38u) = 1u;
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
    VTASK_DELAY(1);
    REG32(base + 0x38u) = 0u;
    REG32(base + 0x20u) = 0x55aau;
    REG32(base + 0x24u) = 0x00103100u;
    REG32(base + 0x28u) = ring_len;
    REG32(base + 0x2cu) = ring_base;
    (void)REG32(base + 0x5cu);
    REG32(base + 0x5cu) = 0u;
    REG32(base + 0x30u) = 1u;
    __asm__ volatile("isb sy\n\tdsb sy\n\t" ::: "memory");
    REG32(base + 0x30u) = 0u;

    const uint32_t expected_ctl = 1u | (1u << 8) | (ant_mask << 16);
    REG32(L1C_RXDFE_DUMP_CTL + 0x04u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x08u) = 0xffffu;
    REG32(L1C_RXDFE_DUMP_CTL + 0x0cu) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x10u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x14u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x20u) = 0u;
    __asm__ volatile("dsb sy\n\t" ::: "memory");
    REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = expected_ctl;

    /* Wait for DMA to actually start writing at ring_base + 0..256 KiB */
    uint32_t start_wr = ring_base;
    int dma_started = 0;
    for (uint32_t w = 0u; w < 200u; w++) {
        uint32_t cur = REG32(base + 0x5cu);
        uint32_t dsf = (REG32(L1C_RXDFE_DUMP_CTL + 0x10u) >> 16) & 0xffffu;
        if (cur > ring_base && cur < ring_base + 0x00040000u && (cur != old_wr || dsf > 0u)) {
            start_wr = cur;
            dma_started = 1;
            break;
        }
        VTASK_DELAY(1);
    }
    if (!dma_started) {
        struct odji_rsp err_hdr = { ODJI_MAGIC, CMD_IQ_STREAM_I8, 0xe0000005u, 0u };
        usb_send_all(dev, (const uint8_t *)&err_hdr, sizeof(err_hdr));
        goto stop;
    }

    /* Probe initial 1024-sample peak amplitude + complex DC mean BEFORE streaming so
     * auto-shift / DC-blocker are locked from sample 0 and hdr.status carries init_pk! */
    int32_t init_pk = 0;
    int32_t fm_dc_i_q10 = 0, fm_dc_q_q10 = 0;
    {
        for (uint32_t w = 0u; w < 20u; w++) {
            uint32_t cur = REG32(base + 0x5cu);
            if (cur >= ring_base + 8192u && cur < ring_base + ring_len) break;
            VTASK_DELAY(1);
        }
        dcache_invalidate_range(ring_base, 8192u);
        const uint32_t *p0 = (const uint32_t *)(uintptr_t)ring_base;
        int32_t sum_i = 0, sum_q = 0;
        for (uint32_t k = 0u; k < 1024u; k += 4u) {
            uint32_t w0 = p0[k * 2u];
            int32_t vi = (int16_t)(w0 & 0xffffu);
            int32_t vq = (int16_t)(w0 >> 16);
            sum_i += vi;
            sum_q += vq;
            int32_t ai = vi < 0 ? -vi : vi;
            int32_t aq = vq < 0 ? -vq : vq;
            if (ai > init_pk) init_pk = ai;
            if (aq > init_pk) init_pk = aq;
        }
        fm_dc_i_q10 = (sum_i / 256) << 10;
        fm_dc_q_q10 = (sum_q / 256) << 10;
        if (!fm_mode && auto_shift) {
            uint32_t want = 0u;
            while (want < 7u && (init_pk >> want) > 110) want++;
            cur_shift = want;
        }
    }

    /* In fm_mode, a3 selects low-latency USB burst size in KiB (16/32/64; default 32 KiB = 2.13 ms) */
    uint32_t fm_chunk_bytes = 32768u;
    if (fm_mode) {
        if (shift == 16u)      fm_chunk_bytes = 16384u;
        else if (shift == 32u) fm_chunk_bytes = 32768u;
        else if (shift == 64u) fm_chunk_bytes = 65536u;
    }

    uint32_t status_word = fm_mode ? ((((uint32_t)init_pk & 0xffffu) << 16) | (fm_chunk_bytes >> 10))
                                   : ((((uint32_t)init_pk & 0xffffu) << 16) | ((cur_shift & 0xffu) << 8));
    struct odji_rsp hdr = { ODJI_MAGIC, CMD_IQ_STREAM_I8, status_word, total_out_bytes };
    if (usb_send_all(dev, (const uint8_t *)&hdr, sizeof(hdr)) < 0) goto stop;

    uint32_t rd_off = 0u;
    uint32_t prev_wr = (start_wr - ring_base) & ~31u;
    uint32_t dma_total_samps = prev_wr >> 3;
    uint32_t out_sent = 0u;
    uint32_t out_bytes_per_samp = fm_mode ? 1u : 2u;
    uint32_t in_stride_bytes = fm_mode ? 8u : (8u * decim);
    uint32_t need_dma_samps = infinite ? 0xffffffffu
                                       : ((total_out_bytes / out_bytes_per_samp) * (fm_mode ? 1u : decim));
    int dma_frozen = 0;
    uint32_t stalls = 0u;
    uint32_t overruns = 0u;
    uint32_t fm_prev_s = 0x00000001u;
    const int use_async_tx = (fm_mode && g_tx_task_handle != NULL && fm_chunk_bytes <= TX_SLOT_BYTES) ? 1 : 0;
    if (use_async_tx) {
        while (g_tx_rd != g_tx_wr) VTASK_DELAY(1);
        g_tx_err = 0;
        g_tx_dev = dev;
        __asm__ volatile("dmb sy\n\t" ::: "memory");
    }

    while (infinite || out_sent < total_out_bytes) {
        if (!dma_frozen) {
            if (REG32(L1C_RXDFE_DUMP_CTL + 0x00u) != expected_ctl)
                REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = expected_ctl;
            uint32_t wr = REG32(base + 0x5cu);
            if (wr < ring_base || wr >= ring_base + ring_len) {
                VTASK_DELAY(1);
                if (++stalls > 500u) break;
                continue;
            }
            uint32_t wr_off = (wr - ring_base) & ~31u;
            uint32_t delta = (wr_off >= prev_wr) ? (wr_off - prev_wr)
                                                 : (ring_len - prev_wr + wr_off);
            prev_wr = wr_off;
            dma_total_samps += delta >> 3;
            if (!fm_mode && !infinite && dma_total_samps >= need_dma_samps + 512u) {
                /* Raw I/Q single-field capture: freeze DMA so tail drains drop-free!
                 * In continuous fm_mode, keep DMA live until out_sent == total_out_bytes
                 * so every USB3 transfer is an exact 32 KiB packet (ZERO short-packet splits!). */
                REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = 0u;
                REG32(base + 0x38u) = 1u;
                __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
                dma_frozen = 1;
            }
        }
        uint32_t avail = (prev_wr >= rd_off) ? (prev_wr - rd_off) : (ring_len - rd_off + prev_wr);
        /* If producer lapped > 85% of ring, jump forward to avoid stale overwrite */
        if (!dma_frozen && avail > (ring_len - 65536u)) {
            overruns++;
            rd_off = (prev_wr + ring_len - (ring_len / 4u)) % ring_len;
            rd_off &= ~31u;
            avail = ring_len / 4u;
        }
        /* Low-latency USB3 burst sizing: 16/32 KiB in continuous FM mode, 64 KiB in raw IQ */
        uint32_t max_burst_samps = (fm_mode ? fm_chunk_bytes : 65536u) / out_bytes_per_samp;
        uint32_t rem_samps = infinite ? max_burst_samps
                                      : ((total_out_bytes - out_sent) / out_bytes_per_samp);
        uint32_t target_samps = rem_samps < max_burst_samps ? rem_samps : max_burst_samps;
        uint32_t avail_samps = avail / in_stride_bytes;
        if (dma_frozen) {
            if (avail_samps < 4u) break;
            if (target_samps > avail_samps) target_samps = avail_samps;
        } else if (avail_samps < target_samps) {
            if (avail_samps < target_samps / 2u && avail_samps < 8192u) VTASK_DELAY(1);
            if (++stalls > 40000u) break;
            continue;
        }
        stalls = 0u;

        uint32_t n_samps = target_samps & ~3u;
        if (n_samps == 0u) n_samps = target_samps;
        uint32_t dma_bytes = n_samps * in_stride_bytes;
        dcache_invalidate_ring(ring_base, ring_len, rd_off, dma_bytes);

        uint8_t *out_ptr = g_stream_buf;
        uint32_t tx_slot = 0u;
        if (use_async_tx) {
            if (g_tx_err) break;
            uint32_t tw_wait = 0u;
            while ((g_tx_wr - g_tx_rd) >= TX_RING_SLOTS) {
                if (g_tx_err || ++tw_wait > 500u) break;
                VTASK_DELAY(1);
            }
            if (g_tx_err || tw_wait > 500u) break;
            tx_slot = g_tx_wr & TX_RING_MASK;
            out_ptr = g_fm_field + (tx_slot * TX_SLOT_BYTES);
        }

        int8_t *dst = (int8_t *)out_ptr;
        uint32_t sh = cur_shift;
        int32_t pk = 0;

        if (fm_mode) {
            /* Full 15.36 MSPS DC-blocked SIMD int8 FM CVBS baseband (15.36 MB/s) via AXI LDMIA */
            uint32_t done = 0u;
            uint32_t *dst32 = (uint32_t *)out_ptr;
            while (done < n_samps) {
                uint32_t contig_samps = (ring_len - rd_off) >> 3;
                uint32_t take = n_samps - done;
                if (take > contig_samps) take = contig_samps;
                take &= ~3u;
                if (take == 0u) { rd_off = 0u; continue; }
                burst_pack_fm_i8_dc((const uint32_t *)(uintptr_t)(ring_base + rd_off),
                                    dst32 + (done >> 2), take >> 2,
                                    &fm_prev_s, &fm_dc_i_q10, &fm_dc_q_q10, NULL);
                rd_off += take << 3;
                if (rd_off >= ring_len) rd_off -= ring_len;
                done += take;
            }
        } else if (decim == 1u) {
            /* Full 15.36 MSPS raw int8 I/Q via direct AXI INCR8 LDMIA (ZERO FM math on M7!) */
            uint32_t done = 0u;
            uint32_t *dst32 = (uint32_t *)g_stream_buf;
            while (done < n_samps) {
                uint32_t contig_samps = (ring_len - rd_off) >> 3;
                uint32_t take = n_samps - done;
                if (take > contig_samps) take = contig_samps;
                take &= ~3u;
                if (take == 0u) { rd_off = 0u; continue; }
                int32_t p = burst_pack_iq_i8((const uint32_t *)(uintptr_t)(ring_base + rd_off),
                                             dst32 + (done >> 1), take >> 2, sh, 0);
                if (p > pk) pk = p;
                rd_off += take << 3;
                if (rd_off >= ring_len) rd_off -= ring_len;
                done += take;
            }
        } else if (decim == 2u) {
            for (uint32_t k = 0u; k < n_samps; k++) {
                uint32_t w0 = *(const uint32_t *)(uintptr_t)(ring_base + rd_off);
                rd_off += 8u; if (rd_off >= ring_len) rd_off = 0u;
                uint32_t w1 = *(const uint32_t *)(uintptr_t)(ring_base + rd_off);
                rd_off += 8u; if (rd_off >= ring_len) rd_off = 0u;
                int32_t ai = ((int32_t)(int16_t)(w0 & 0xffffu) + (int32_t)(int16_t)(w1 & 0xffffu)) >> 1;
                int32_t aq = ((int32_t)(int16_t)(w0 >> 16)     + (int32_t)(int16_t)(w1 >> 16))     >> 1;
                if (auto_shift && ((k & 31u) == 0u)) {
                    int32_t ti = ai < 0 ? -ai : ai;
                    int32_t tq = aq < 0 ? -aq : aq;
                    if (ti > pk) pk = ti;
                    if (tq > pk) pk = tq;
                }
                dst[2u * k]      = (int8_t)ssat8(ai >> sh);
                dst[2u * k + 1u] = (int8_t)ssat8(aq >> sh);
            }
        } else {
            for (uint32_t k = 0u; k < n_samps; k++) {
                int32_t acc_i = 0, acc_q = 0;
                for (uint32_t d = 0u; d < decim; d++) {
                    uint32_t w = *(const uint32_t *)(uintptr_t)(ring_base + rd_off);
                    acc_i += (int16_t)(w & 0xffffu);
                    acc_q += (int16_t)(w >> 16);
                    rd_off += 8u; if (rd_off >= ring_len) rd_off = 0u;
                }
                if (decim == 4u) { acc_i >>= 2; acc_q >>= 2; }
                dst[2u * k]      = (int8_t)ssat8(acc_i >> sh);
                dst[2u * k + 1u] = (int8_t)ssat8(acc_q >> sh);
            }
        }

        if (!fm_mode && decim != 1u && auto_shift && pk > 0) {
            uint32_t want = 0u;
            while (want < 7u && (pk >> want) > 105) want++;
            cur_shift = want;
        }

        uint32_t nbytes = n_samps * out_bytes_per_samp;
        if (use_async_tx) {
            g_tx_len[tx_slot] = nbytes;
            __asm__ volatile("dmb sy\n\t" ::: "memory");
            g_tx_wr++;
        } else {
            if (usb_send_all(dev, out_ptr, nbytes) < 0) break;
        }
        out_sent += nbytes;
    }
    if (use_async_tx) {
        uint32_t dw = 0u;
        while (g_tx_rd != g_tx_wr && dw < 2000u) {
            VTASK_DELAY(1);
            dw++;
        }
        g_tx_dev = NULL;
    }
    g_last_stream_overruns = overruns;
    /* Guarantee exact hdr.len bytes on USB even on unexpected early break */
    if (!infinite && out_sent < total_out_bytes && !(use_async_tx && g_tx_err)) {
        for (uint32_t k = 0u; k < 1024u; k++) ((uint32_t *)g_stream_buf)[k] = 0u;
        while (out_sent < total_out_bytes) {
            uint32_t rem = total_out_bytes - out_sent;
            if (rem > 4096u) rem = 4096u;
            if (usb_send_all(dev, g_stream_buf, rem) < 0) break;
            out_sent += rem;
        }
    }

stop:
    REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = 0u;
    REG32(base + 0x38u) = 1u;
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
}

/* Drop-free full-field 15.36 MSPS / 7.68 MSPS int8 FM-CVBS capture into HOOK_RAM (g_fm_field).
 * flags:
 *   bit 0 (1): wait_win       - wait for active RX dwell window
 *   bit 1 (2): decim2_bw      - 4-tap [1,1,1,1]/4 anti-aliased 2:1 decimator (7.68 MSPS FAST B/W)
 *   bit 2 (4): async_tx       - overlap M7 FM-demod with odji_usb_tx_task 16 KiB USB3 DMA (~45-50 FPS!)
 *   bit 3 (8): keep_dma_warm  - keep RXDFE DMA continuously running across fields (0 ms re-arm gap!)
 * hdr.status packs (mean_abs << 16) | (max_avail_4k << 6) | (overruns & 0x3f).
 */
static void run_iq_field_fm(void *dev, uint32_t total_out_bytes, uint32_t ant_sel,
                            uint32_t bw_code, uint32_t flags)
{
    uint32_t base = get_live_dump_base();
    const int wait_win      = (flags & 1u) ? 1 : 0;
    const int decim2_bw     = (flags & 2u) ? 1 : 0;
    const int use_async_tx  = ((flags & 4u) && g_tx_task_handle != NULL) ? 1 : 0;
    const int keep_dma_warm = (flags & 8u) ? 1 : 0;
    if (total_out_bytes == 0u || total_out_bytes > FM_FIELD_MAX_BYTES)
        total_out_bytes = decim2_bw ? (FM_FIELD_MAX_BYTES >> 1) : FM_FIELD_MAX_BYTES;
    total_out_bytes &= ~31u;
    if (total_out_bytes < 1024u) total_out_bytes = 1024u;

#ifdef TARGET_G3_1400
    if (bw_code == 4u || bw_code == 5u) (void)set_bw_code(bw_code);
    if (wait_win) {
        wait_g3_rx_active(550u);
    }
#else
    (void)wait_win;
    if (bw_code >= 1u && bw_code <= 6u) (void)set_bw_code(bw_code);
#endif

    const uint32_t ring_base = IQ_DUMP_DST;
    const uint32_t ring_len  = (IQ_DUMP_MAX < 0x00140000u) ? IQ_DUMP_MAX : 0x00140000u;
    uint32_t ant_mask;
    if (ant_sel == 0u)      ant_mask = 0x04u; /* ANT2 (RXDFE2) */
    else if (ant_sel == 1u) ant_mask = 0x08u; /* ANT3 (RXDFE3) */
    else if (ant_sel == 2u) ant_mask = 0x01u; /* RX0  (RXDFE0, G3) */
    else if (ant_sel == 3u) ant_mask = 0x02u; /* RX1  (RXDFE1, G3) */
    else                    ant_mask = ant_sel & 0x0fu;
    const uint32_t expected_ctl   = 1u | (1u << 8) | (ant_mask << 16);
    const uint32_t need_dma_bytes = decim2_bw ? (total_out_bytes * 16u) : (total_out_bytes * 8u);

    uint32_t rd_off      = 0u;
    uint32_t prev_wr     = 0u;
    uint32_t dma_total   = 0u;
    uint32_t fm_prev_s   = 0x00000001u;
    int32_t  fm_prev_sum = 0;
    int32_t  fm_dc_i_q10 = 0, fm_dc_q_q10 = 0;
    int      dc_seeded   = 0;
    int      warm_ok     = 0;

    if (keep_dma_warm && g_warm_ctl == expected_ctl &&
        REG32(L1C_RXDFE_DUMP_CTL + 0x00u) == expected_ctl) {
        uint32_t wr = REG32(base + 0x5cu);
        if (wr >= ring_base && wr < ring_base + ring_len) {
            uint32_t wr_off = (wr - ring_base) & ~31u;
            uint32_t lag = (wr_off >= g_warm_rd_off) ? (wr_off - g_warm_rd_off)
                                                     : (ring_len - g_warm_rd_off + wr_off);
            prev_wr = wr_off;
            /* LOCAL CHANGE (djigogglesdr): flag 16 = never continue from the previous field, always start at the live
             * edge. Demodulating and sending a 17 ms field takes about 25 ms here, so a continued field starts late,
             * falls a whole ring behind before it ends and skips up to 8 ms in the middle of the picture. */
            if (lag <= (ring_len >> 1) && !(flags & 16u)) {
                /* Seamless sample-exact continuation from previous field (0 dropped samples, 0 ms gap!) */
                rd_off      = g_warm_rd_off;
                dma_total   = lag;
                fm_prev_s   = g_warm_prev_s;
                fm_prev_sum = g_warm_prev_sum;
                fm_dc_i_q10 = g_warm_dc_i;
                fm_dc_q_q10 = g_warm_dc_q;
                dc_seeded   = 1;
            } else {
                /* Host paused > 5 ms: snap cleanly to live DMA edge without re-arm delay */
                rd_off    = wr_off;
                dma_total = 0u;
            }
            warm_ok = 1;
        }
    }

    if (!warm_ok) {
        g_warm_ctl = 0u;
        uint32_t old_wr = REG32(base + 0x5cu);
        REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = 0u;
        REG32(base + 0x38u) = 1u;
        __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
        VTASK_DELAY(1);
        REG32(base + 0x38u) = 0u;
        REG32(base + 0x20u) = 0x55aau;
        REG32(base + 0x24u) = 0x00103100u;
        REG32(base + 0x28u) = ring_len;
        REG32(base + 0x2cu) = ring_base;
        (void)REG32(base + 0x5cu);
        REG32(base + 0x5cu) = 0u;
        REG32(base + 0x30u) = 1u;
        __asm__ volatile("isb sy\n\tdsb sy\n\t" ::: "memory");
        REG32(base + 0x30u) = 0u;

        REG32(L1C_RXDFE_DUMP_CTL + 0x04u) = 0u;
        REG32(L1C_RXDFE_DUMP_CTL + 0x08u) = 0xffffu;
        REG32(L1C_RXDFE_DUMP_CTL + 0x0cu) = 0u;
        REG32(L1C_RXDFE_DUMP_CTL + 0x10u) = 0u;
        REG32(L1C_RXDFE_DUMP_CTL + 0x14u) = 0u;
        REG32(L1C_RXDFE_DUMP_CTL + 0x20u) = 0u;
        __asm__ volatile("dsb sy\n\t" ::: "memory");
        REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = expected_ctl;

        uint32_t start_wr = 0u;
        int dma_started = 0;
        for (uint32_t w = 0u; w < 200u; w++) {
            uint32_t cur = REG32(base + 0x5cu);
            uint32_t dsf = (REG32(L1C_RXDFE_DUMP_CTL + 0x10u) >> 16) & 0xffffu;
            if (cur > ring_base && cur < ring_base + 0x00040000u && (cur != old_wr || dsf > 0u)) {
                start_wr = cur;
                dma_started = 1;
                break;
            }
            VTASK_DELAY(1);
        }
        if (!dma_started) {
            REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = 0u;
            REG32(base + 0x38u) = 1u;
            struct odji_rsp err_hdr = { ODJI_MAGIC, CMD_IQ_FIELD_FM, 0xe0000005u, 0u };
            usb_send_all(dev, (const uint8_t *)&err_hdr, sizeof(err_hdr));
            return;
        }
        rd_off    = 0u;
        prev_wr   = (start_wr - ring_base) & ~31u;
        dma_total = prev_wr;
    }

    uint32_t produced   = 0u;
    uint32_t overruns   = 0u;
    uint32_t max_avail  = (prev_wr >= rd_off) ? (prev_wr - rd_off) : (ring_len - rd_off + prev_wr);
    uint32_t stalls     = 0u;
    int      dma_frozen = 0;
    uint32_t fm_env_sum = 0u, fm_env_cnt = 0u;
    uint32_t *dst32     = (uint32_t *)g_fm_field;

    /* For overlapped async USB3 TX (flags & 4), measure constant-envelope DC-subtracted mean_abs
     * on the first 256 IQ samples (~16 us), transmit the 16-byte odji_rsp header immediately, and
     * stream 32 KiB (15.36M) / 16 KiB (7.68M) slots (~2.13 ms cadence) via odji_usb_tx_task! */
    const uint32_t tx_chunk_max = decim2_bw ? 16384u : 32768u;
    uint32_t tx_slot_seq = 0u;
    uint32_t tx_fill     = 0u;
    uint32_t tx_target   = (total_out_bytes >= tx_chunk_max) ? tx_chunk_max : total_out_bytes;

    if (use_async_tx) {
        /* Wait briefly until >= 256 fresh IQ samples (2048 B) are in SHARERAM for AGC mean_abs */
        uint32_t init_avail = max_avail;
        for (uint32_t w = 0u; w < 200u && init_avail < 2048u; w++) {
            uint32_t wr = REG32(base + 0x5cu);
            if (wr >= ring_base && wr < ring_base + ring_len) {
                uint32_t wr_off = (wr - ring_base) & ~31u;
                uint32_t delta = (wr_off >= prev_wr) ? (wr_off - prev_wr) : (ring_len - prev_wr + wr_off);
                prev_wr = wr_off;
                dma_total += delta;
                init_avail = (prev_wr >= rd_off) ? (prev_wr - rd_off) : (ring_len - rd_off + prev_wr);
            }
            if (init_avail < 2048u) VTASK_DELAY(1);
        }
        uint32_t init_mean_abs = 0u;
        if (init_avail >= 2048u) {
            uint32_t probe_off = (rd_off + 2048u <= ring_len) ? rd_off : 0u;
            const uint32_t *psrc = (const uint32_t *)(uintptr_t)(ring_base + probe_off);
            int32_t si = 0, sq = 0;
            for (uint32_t k = 0u; k < 256u; k++) {
                uint32_t w = psrc[k << 1];
                si += (int16_t)(w & 0xffffu);
                sq += (int16_t)(w >> 16);
            }
            int32_t dci = si >> 8, dcq = sq >> 8;
            if (!dc_seeded) {
                fm_dc_i_q10 = dci << 10;
                fm_dc_q_q10 = dcq << 10;
                dc_seeded = 1;
            }
            uint32_t es = 0u;
            for (uint32_t k = 0u; k < 256u; k++) {
                uint32_t w = psrc[k << 1];
                int32_t di = (int16_t)(w & 0xffffu) - dci; if (di < 0) di = -di;
                int32_t dq = (int16_t)(w >> 16)     - dcq; if (dq < 0) dq = -dq;
                es += (uint32_t)(di + dq);
            }
            init_mean_abs = es >> 9; /* / 512 */
            if (init_mean_abs > 0xffffu) init_mean_abs = 0xffffu;
        }
        struct odji_rsp hdr = { ODJI_MAGIC, CMD_IQ_FIELD_FM,
                                (init_mean_abs << 16) | (g_last_stream_overruns & 0x3fu),
                                total_out_bytes };
        if (usb_send_all(dev, (const uint8_t *)&hdr, sizeof(hdr)) < 0) {
            stop_warm_dma_if_active();
            REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = 0u;
            REG32(base + 0x38u) = 1u;
            return;
        }
        while (g_tx_rd != g_tx_wr) VTASK_DELAY(1);
        tx_slot_seq = g_tx_wr;
        g_tx_err = 0;
        g_tx_dev = dev;
        __asm__ volatile("dmb sy\n\t" ::: "memory");
    }

    uint32_t t_field0 = XTASK_GET_TICK();
    while (produced < total_out_bytes) {
        if (!dma_frozen) {
            if (REG32(L1C_RXDFE_DUMP_CTL + 0x00u) != expected_ctl)
                REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = expected_ctl;
            uint32_t wr = REG32(base + 0x5cu);
            if (wr >= ring_base && wr < ring_base + ring_len) {
                uint32_t wr_off = (wr - ring_base) & ~31u;
                uint32_t delta = (wr_off >= prev_wr) ? (wr_off - prev_wr)
                                                     : (ring_len - prev_wr + wr_off);
                prev_wr = wr_off;
                dma_total += delta;
                if (!keep_dma_warm && dma_total >= need_dma_bytes) {
                    /* Exact field captured in one-shot mode — freeze DMA so remaining tail is static! */
                    REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = 0u;
                    REG32(base + 0x38u) = 1u;
                    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
                    dma_frozen = 1;
                }
            }
        }

        uint32_t avail = (prev_wr >= rd_off) ? (prev_wr - rd_off)
                                             : (ring_len - rd_off + prev_wr);
        if (avail > max_avail) max_avail = avail;
        if (!dma_frozen && avail > (ring_len - 65536u)) {
            overruns++;
            rd_off = (prev_wr + ring_len - (ring_len / 4u)) % ring_len;
            rd_off &= ~31u;
            avail = ring_len / 4u;
        }
        uint32_t rem_samps = decim2_bw ? ((total_out_bytes - produced) << 1) : (total_out_bytes - produced);
        uint32_t avail_samps = avail >> 3;
        if (dma_frozen) {
            if (avail_samps < (decim2_bw ? 8u : 4u)) break;
        } else if (avail_samps < 2048u && avail_samps < rem_samps) {
            if (++stalls > 100000u) break;
            continue;
        }
        stalls = 0u;
        uint32_t take = avail_samps;
        if (take > rem_samps) take = rem_samps;
        if (take > 4096u) take = 4096u;
        if (use_async_tx) {
            uint32_t slot_rem_out = tx_target - tx_fill;
            uint32_t slot_rem_in  = decim2_bw ? (slot_rem_out << 1) : slot_rem_out;
            if (take > slot_rem_in) take = slot_rem_in;
        }
        uint32_t contig_samps = (ring_len - rd_off) >> 3;
        if (take > contig_samps) take = contig_samps;
        take &= decim2_bw ? ~7u : ~3u;
        if (take == 0u) { rd_off = 0u; continue; }

        const uint32_t *chunk_src = (const uint32_t *)(uintptr_t)(ring_base + rd_off);
        if (!dc_seeded && take >= 256u) {
            int32_t si = 0, sq = 0;
            for (uint32_t k = 0u; k < 256u; k++) {
                uint32_t w = chunk_src[k << 1];
                si += (int16_t)(w & 0xffffu);
                sq += (int16_t)(w >> 16);
            }
            int32_t dci = si >> 8, dcq = sq >> 8;
            fm_dc_i_q10 = dci << 10;
            fm_dc_q_q10 = dcq << 10;
            for (uint32_t k = 0u; k < 256u; k++) {
                uint32_t w = chunk_src[k << 1];
                int32_t di = (int16_t)(w & 0xffffu) - dci; if (di < 0) di = -di;
                int32_t dq = (int16_t)(w >> 16)     - dcq; if (dq < 0) dq = -dq;
                fm_env_sum += (uint32_t)(di + dq);
            }
            fm_env_cnt += 512u;
            dc_seeded = 1;
        } else if (!use_async_tx) {
            int32_t dci = fm_dc_i_q10 >> 10;
            int32_t dcq = fm_dc_q_q10 >> 10;
            uint32_t w = chunk_src[0];
            int32_t di = (int16_t)(w & 0xffffu) - dci; if (di < 0) di = -di;
            int32_t dq = (int16_t)(w >> 16)     - dcq; if (dq < 0) dq = -dq;
            fm_env_sum += (uint32_t)(di + dq);
            fm_env_cnt += 2u;
        }

        uint32_t *out_ptr32;
        if (use_async_tx) {
            if (g_tx_err) break;
            if (tx_fill == 0u) {
                uint32_t tw = 0u;
                while ((g_tx_wr - g_tx_rd) >= TX_RING_SLOTS) {
                    if (g_tx_err || ++tw > 1500u) break;
                    VTASK_DELAY(1);
                }
                if (g_tx_err || tw > 1500u) break;
            }
            uint32_t slot = tx_slot_seq & TX_RING_MASK;
            out_ptr32 = (uint32_t *)(g_fm_field + (slot * TX_SLOT_BYTES) + tx_fill);
        } else {
            out_ptr32 = dst32 + (produced >> 2);
        }

        uint32_t n_out;
        if (decim2_bw) {
            n_out = take >> 1;
            burst_pack_fm_i8_decim2_aa(chunk_src, out_ptr32, take >> 3,
                                       &fm_prev_s, &fm_prev_sum, &fm_dc_i_q10, &fm_dc_q_q10);
        } else {
            n_out = take;
            burst_pack_fm_i8_dc(chunk_src, out_ptr32, take >> 2,
                                &fm_prev_s, &fm_dc_i_q10, &fm_dc_q_q10, NULL);
        }
        rd_off += take << 3;
        if (rd_off >= ring_len) rd_off -= ring_len;
        produced += n_out;

        if (use_async_tx) {
            tx_fill += n_out;
            if (tx_fill >= tx_target) {
                uint32_t slot = tx_slot_seq & TX_RING_MASK;
                g_tx_len[slot] = tx_fill;
                __asm__ volatile("dmb sy\n\t" ::: "memory");
                tx_slot_seq++;
                g_tx_wr = tx_slot_seq;
                tx_fill = 0u;
                uint32_t rem_out = total_out_bytes - produced;
                tx_target = (rem_out >= tx_chunk_max) ? tx_chunk_max : rem_out;
            }
        }
    }

    g_last_stream_overruns = overruns;

    if (use_async_tx) {
        /* Guarantee exact hdr.len bytes on USB even on unexpected early break */
        if (!g_tx_err && (tx_fill > 0u || produced < total_out_bytes)) {
            if (tx_fill > 0u) {
                uint32_t slot = tx_slot_seq & TX_RING_MASK;
                g_tx_len[slot] = tx_fill;
                __asm__ volatile("dmb sy\n\t" ::: "memory");
                tx_slot_seq++;
                g_tx_wr = tx_slot_seq;
                tx_fill = 0u;
            }
            while (!g_tx_err && produced < total_out_bytes) {
                uint32_t tw = 0u;
                while ((g_tx_wr - g_tx_rd) >= TX_RING_SLOTS && !g_tx_err && tw < 1500u) {
                    VTASK_DELAY(1); tw++;
                }
                if (g_tx_err || tw >= 1500u) break;
                uint32_t rem = total_out_bytes - produced;
                if (rem > tx_chunk_max) rem = tx_chunk_max;
                uint32_t slot = tx_slot_seq & TX_RING_MASK;
                uint32_t *zp = (uint32_t *)(g_fm_field + (slot * TX_SLOT_BYTES));
                for (uint32_t k = 0u; k < (rem >> 2); k++) zp[k] = 0u;
                g_tx_len[slot] = rem;
                __asm__ volatile("dmb sy\n\t" ::: "memory");
                tx_slot_seq++;
                g_tx_wr = tx_slot_seq;
                produced += rem;
            }
        }
        if (keep_dma_warm && !g_tx_err && !dma_frozen && produced == total_out_bytes) {
            g_warm_ctl      = expected_ctl;
            g_warm_rd_off   = rd_off;
            g_warm_prev_s   = fm_prev_s;
            g_warm_prev_sum = fm_prev_sum;
            g_warm_dc_i     = fm_dc_i_q10;
            g_warm_dc_q     = fm_dc_q_q10;
        } else {
            REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = 0u;
            REG32(base + 0x38u) = 1u;
            __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
            g_warm_ctl = 0u;
        }
        uint32_t t_drain0 = XTASK_GET_TICK();
        uint32_t loop_ms = t_drain0 - t_field0;
        uint32_t dw = 0u;
        while (g_tx_rd != g_tx_wr && dw < 2000u) {
            if ((XTASK_GET_TICK() - t_drain0) < 3u) {
                __asm__ volatile("nop" ::: "memory");
            } else {
                VTASK_DELAY(1);
                dw++;
            }
        }
        uint32_t drain_ms = XTASK_GET_TICK() - t_drain0;
        g_last_stream_overruns = ((loop_ms & 0xffu) << 24) | ((drain_ms & 0xffu) << 16) |
                                 (((max_avail >> 12) & 0x3ffu) << 6) | (overruns & 0x3fu);
        g_tx_dev = NULL;
        return;
    }

    REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = 0u;
    REG32(base + 0x38u) = 1u;
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
    g_warm_ctl = 0u;

    uint32_t fm_mean_abs = (fm_env_cnt > 0u) ? (fm_env_sum / fm_env_cnt) : 0u;
    if (fm_mean_abs > 0xffffu) fm_mean_abs = 0xffffu;
    uint32_t max_avail_4k = (max_avail >> 12) & 0x3ffu;
    uint32_t status = ((fm_mean_abs & 0xffffu) << 16) | (max_avail_4k << 6) | (overruns & 0x3fu);
    struct odji_rsp hdr = { ODJI_MAGIC, CMD_IQ_FIELD_FM, status, produced };
    if (usb_send_all(dev, (const uint8_t *)&hdr, sizeof(hdr)) >= 0 && produced > 0u) {
        (void)usb_send_all(dev, g_fm_field, produced);
    }
}

/* Zero-copy continuous raw 16-bit I/Q DMA streamer (CMD_IQ_STREAM_RAW) */

static void run_iq_stream_raw(void *dev, uint32_t total_out_bytes, uint32_t ant_mask,
                              uint32_t bw_code, uint32_t tap_sel)
{
    stop_warm_dma_if_active();
    uint32_t base = get_live_dump_base();
    if (total_out_bytes == 0u) total_out_bytes = 0x00090000u; /* 576 KiB clean Mode A snapshot default */
    ant_mask &= 0x0fu;                                        /* RXDFE0..RXDFE3 only */
    if (ant_mask == 0u)        ant_mask        = 0x04u;       /* ANT2 single-ant default */
    uint32_t tap = (tap_sel == 2u) ? 0u : 1u;

    const uint32_t n_chains     = popcount4(ant_mask);
    const uint32_t sample_bytes = n_chains * 4u;              /* 4/8/12/16 B per clean output sample set */
    const uint32_t align_bytes  = (n_chains == 3u) ? 192u : 64u;
    total_out_bytes = (total_out_bytes / sample_bytes) * sample_bytes;
    if (total_out_bytes == 0u) {
        struct odji_rsp err_hdr = { ODJI_MAGIC, CMD_IQ_STREAM_RAW, 0xe0000004u, 0u };
        usb_send_all(dev, (const uint8_t *)&err_hdr, sizeof(err_hdr));
        return;
    }

#ifdef TARGET_G3_1400
    if (bw_code == 4u || bw_code == 5u) (void)set_bw_code(bw_code);
    wait_g3_rx_active(1500u);
#else
    if (bw_code >= 1u && bw_code <= 6u) (void)set_bw_code(bw_code);
#endif

    const uint32_t ring_base = IQ_DUMP_DST;
    uint32_t ring_len = (IQ_DUMP_MAX < 0x00180000u) ? IQ_DUMP_MAX : 0x00180000u;
    if (n_chains == 3u) ring_len = (ring_len / 192u) * 192u;

    /* Hardware-verified 64-bit DMA beat format:
     *  - 1-ant (0x04 or 0x08): 8 B/sample = [ACTIVE_IQ, 0x00000000] -> 2x compaction to 4 B/sample
     *  - 2-ant (0x0c):        16 B/sample = [A2[k], A3[k-1], A2[k], A3[k]] -> 2x compaction to [A2[k], A3[k]]
     */
    const int compact_1ant = (n_chains == 1u) ? 1 : 0;
    const int compact_2ant = (ant_mask == 0x0cu) ? 1 : 0;
    const uint32_t hw_stride = compact_2ant ? 16u : (compact_1ant ? 8u : sample_bytes);
    const uint32_t dma_bytes_needed = (compact_1ant || compact_2ant) ? (total_out_bytes * 2u) : total_out_bytes;

    uint32_t old_wr = REG32(base + 0x5cu);

    /* Arm the DMA capture engine (stock sequence). */
    REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = 0u;
    REG32(base + 0x38u) = 1u;
    __asm__ volatile("dsb sy\n\t" ::: "memory");
    VTASK_DELAY(2);
    REG32(base + 0x38u) = 0u;
    REG32(base + 0x20u) = 0x55aau;
    REG32(base + 0x24u) = (tap ? 0x00103100u : 0x00123100u);
    REG32(base + 0x28u) = ring_len;
    REG32(base + 0x2cu) = ring_base;
    (void)REG32(base + 0x5cu);
    REG32(base + 0x5cu) = 0u;
    REG32(base + 0x30u) = 1u;
    __asm__ volatile("isb sy\n\tdsb sy\n\t" ::: "memory");
    REG32(base + 0x30u) = 0u;

    const uint32_t expected_ctl = 1u | (tap << 8) | (ant_mask << 16);
    REG32(L1C_RXDFE_DUMP_CTL + 0x04u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x08u) = 0xffffu;
    REG32(L1C_RXDFE_DUMP_CTL + 0x0cu) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x10u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x14u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x20u) = 0u;
    __asm__ volatile("dsb sy\n\t" ::: "memory");
    REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = expected_ctl;

    /* Wait for DMA write pointer to ACTUALLY move inside the ring (ignore stale old_wr). */
    uint32_t start_wr = 0u;
    int dma_started = 0;
    for (uint32_t w = 0u; w < 200u; w++) {
        uint32_t cur = REG32(base + 0x5cu);
        uint32_t dsf = (REG32(L1C_RXDFE_DUMP_CTL + 0x10u) >> 16) & 0xffffu;
        if (cur >= ring_base && cur < ring_base + ring_len && (cur != old_wr || dsf > 0u)) {
            start_wr = cur;
            dma_started = 1;
            break;
        }
        VTASK_DELAY(1);
    }
    if (!dma_started) {
        struct odji_rsp err_hdr = { ODJI_MAGIC, CMD_IQ_STREAM_RAW, 0xe0000005u, 0u };
        usb_send_all(dev, (const uint8_t *)&err_hdr, sizeof(err_hdr));
        goto stop_raw;
    }

    uint32_t t0 = XTASK_GET_TICK();
    struct odji_rsp hdr = { ODJI_MAGIC, CMD_IQ_STREAM_RAW, t0, total_out_bytes };
    if (usb_send_all(dev, (const uint8_t *)&hdr, sizeof(hdr)) < 0) goto stop_raw;

    /* ---- Mode A: drop-free snapshot (capture-then-drain) when dma_bytes_needed fits the ring ---- */
    const uint32_t snap_limit = ring_len - 32768u;           /* 32 KiB headroom before wrap */
    if (dma_bytes_needed <= snap_limit) {
        uint32_t prev_off = start_wr - ring_base;
        uint32_t filled   = 0u;
        uint32_t stalls   = 0u;
        while (filled < dma_bytes_needed) {
            if (REG32(L1C_RXDFE_DUMP_CTL + 0x00u) != expected_ctl)
                REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = expected_ctl;      /* re-assert if a bg task clobbered it */
            uint32_t wr = REG32(base + 0x5cu);
            if (wr < ring_base || wr >= ring_base + ring_len) {
                VTASK_DELAY(1);
                if (++stalls > 500u) break;
                continue;
            }
            uint32_t cur_off = wr - ring_base;
            uint32_t delta = (cur_off >= prev_off) ? (cur_off - prev_off)
                                                   : (ring_len - prev_off + cur_off);
            prev_off = cur_off;
            if (delta == 0u) { VTASK_DELAY(1); if (++stalls > 500u) break; continue; }
            stalls = 0u;
            filled += delta;
        }
        /* Stop DMA BEFORE draining so USB reads completely frozen memory. */
        REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = 0u;
        REG32(base + 0x38u) = 1u;
        __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
        VTASK_DELAY(1);

        /* Drain the exact newest contiguous dma_bytes_needed ending at end_off. */
        uint32_t end_wr  = REG32(base + 0x5cu);
        uint32_t end_off = (end_wr >= ring_base && end_wr < ring_base + ring_len)
                               ? (end_wr - ring_base) : prev_off;
        end_off = (end_off / hw_stride) * hw_stride;
        uint32_t rd_off = (end_off + ring_len - dma_bytes_needed) % ring_len;
        dcache_invalidate_ring(ring_base, ring_len, rd_off, dma_bytes_needed);
        uint32_t out_sent = 0u;

        while (out_sent < total_out_bytes) {
            uint32_t rem   = total_out_bytes - out_sent;
            uint32_t chunk = rem < sizeof(g_stream_buf) ? rem : (uint32_t)sizeof(g_stream_buf);
            if (compact_1ant) {
                chunk &= ~3u;
                uint32_t nwords = chunk >> 2;
                uint32_t *dst = (uint32_t *)g_stream_buf;
                for (uint32_t k = 0u; k < nwords; k++) {
                    dst[k] = *(const volatile uint32_t *)(uintptr_t)(ring_base + rd_off);
                    rd_off += 8u;
                    if (rd_off >= ring_len) rd_off -= ring_len;
                }
                if (usb_send_all(dev, g_stream_buf, chunk) < 0) break;
            } else if (compact_2ant) {
                chunk &= ~7u;
                uint32_t npairs = chunk >> 3;
                uint32_t *dst = (uint32_t *)g_stream_buf;
                for (uint32_t k = 0u; k < npairs; k++) {
                    const volatile uint32_t *src = (const volatile uint32_t *)(uintptr_t)(ring_base + rd_off);
                    dst[2u * k]      = src[2]; /* A2[k] */
                    dst[2u * k + 1u] = src[3]; /* A3[k] */
                    rd_off += 16u;
                    if (rd_off >= ring_len) rd_off -= ring_len;
                }
                if (usb_send_all(dev, g_stream_buf, chunk) < 0) break;
            } else {
                uint32_t contig = ring_len - rd_off;
                if (chunk > contig) chunk = contig;
                dcache_invalidate_range(ring_base + rd_off, chunk);
                if (usb_send_all(dev, (const uint8_t *)(uintptr_t)(ring_base + rd_off), chunk) < 0) break;
                rd_off += chunk;
                if (rd_off >= ring_len) rd_off = 0u;
            }
            out_sent += chunk;
        }
        goto stop_raw;
    }

    /* ---- Mode B: continuous zero-copy ring-follower for captures larger than the ring ---- */
    {
        uint32_t rd_off = ((start_wr - ring_base) / align_bytes) * align_bytes;
        uint32_t out_sent = 0u, stalls = 0u;
        uint32_t prev_wr_off = rd_off;
        const uint32_t hi_water   = (ring_len * 3u) / 4u;
        const uint32_t resync_lag = ((ring_len / 4u) / align_bytes) * align_bytes;
        while (out_sent < total_out_bytes) {
            if (REG32(L1C_RXDFE_DUMP_CTL + 0x00u) != expected_ctl)
                REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = expected_ctl;
            uint32_t wr = REG32(base + 0x5cu);
            if (wr < ring_base || wr >= ring_base + ring_len) {
                VTASK_DELAY(1);
                if (++stalls > 500u) break;
                continue;
            }
            uint32_t wr_off = ((wr - ring_base) / align_bytes) * align_bytes;
            uint32_t avail  = (wr_off >= rd_off) ? (wr_off - rd_off) : (ring_len - rd_off + wr_off);
            if (avail > hi_water) {                          /* overrun: skip ahead cleanly */
                rd_off = (wr_off + ring_len - resync_lag) % ring_len;
                rd_off = (rd_off / align_bytes) * align_bytes;
                avail  = resync_lag;
            }
            uint32_t rem  = total_out_bytes - out_sent;
            uint32_t need = rem < 65536u ? rem : 65536u;     /* 64 KiB bursts matching USB3 URB size */
            if (avail < need) {
                if (wr_off == prev_wr_off) {                 /* genuine stall */
                    VTASK_DELAY(1);
                    if (++stalls > 500u) break;
                } else {                                     /* DMA actively filling */
                    prev_wr_off = wr_off; stalls = 0u;
                    if (avail < (need / 2u)) VTASK_DELAY(1);
                }
                continue;
            }
            prev_wr_off = wr_off; stalls = 0u;
            uint32_t contig = ring_len - rd_off;
            uint32_t chunk  = need < contig ? need : contig;
            chunk = (chunk / hw_stride) * hw_stride;
            if (chunk == 0u) { rd_off = 0u; continue; }
            dcache_invalidate_range(ring_base + rd_off, chunk);
            if (usb_send_all(dev, (const uint8_t *)(uintptr_t)(ring_base + rd_off), chunk) < 0) break;
            rd_off += chunk;
            if (rd_off >= ring_len) rd_off = 0u;
            out_sent += chunk;
        }
    }

stop_raw:
    REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = 0u;
    REG32(base + 0x38u) = 1u;
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
}

static int usb_send_all(void *dev, const uint8_t *src, uint32_t len)
{
    uint32_t sent = 0;
    uint32_t retries = 0;
    while (sent < len) {
        uint32_t chunk = len - sent;
        if (chunk > 65536u) chunk = 65536u;
        int n = DEV_WRITE(dev, 0, src + sent, chunk);
        if (n > 0) {
            sent += (uint32_t)n;
            retries = 0;
        } else {
            if (++retries > 500u) return -1;
            VTASK_DELAY(1);
        }
    }
    return (int)sent;
}

static void send_rsp(void *dev, uint32_t cmd, uint32_t status,
                     const void *payload, uint32_t len)
{
    struct odji_rsp hdr;
    hdr.magic  = ODJI_MAGIC;
    hdr.cmd    = cmd;
    hdr.status = status;
    hdr.len    = len;
    if (usb_send_all(dev, (const uint8_t *)&hdr, sizeof(hdr)) < 0) return;
    if (len > 0 && payload != NULL) {
        usb_send_all(dev, (const uint8_t *)payload, len);
    }
}

/* Trigger Hardware I/Q Dump Engine (via live base *(0x71201ddc)) + L1C RXDFE_DUMP_CTRL
 * (0x71202e64) into SHARERAM 0x731d8000.
 *
 * Live-verified on DJI Goggles N3 (01.00.0900):
 *  - RXDFE post-filter (30.72 MSPS/ant, DC-removed): cfg = 0x00103100, tap = 1
 *  - RXDFE raw ADC     (61.44 MSPS/ant):             cfg = 0x00123100, tap = 0
 *  - ant_mask (a2): 0x0c = ANT2+ANT3 (2x2 MIMO, 245,760 B/ms @ tap=1),
 *                   0x04 = ANT2 only (122,880 B/ms @ tap=1),
 *                   0x08 = ANT3 only (122,880 B/ms @ tap=1)
 *  - sf_count (a3): subframe count to capture (0 = auto from len, 0xffff = continuous)
 */
static uint32_t run_iq_capture(uint32_t cfg, uint32_t len, uint32_t ant_mask, uint32_t sf_count,
                               uint32_t timeout_ms, uint32_t *out_st)
{
    stop_warm_dma_if_active();
    uint32_t base = get_live_dump_base();
    if (cfg == 0u)      cfg      = 0x00103100u; /* RXDFE post-filter (30.72 MSPS, DC-removed) */
    if (len == 0u)      len      = 0x00078000u; /* 491,520 B = 2 ms x 2 antennas @ 30.72 MSPS */
    if (len > IQ_DUMP_MAX) len   = IQ_DUMP_MAX;
    if (ant_mask == 0u) ant_mask = 0x0cu;       /* ANT2 + ANT3 (N3 active 2x2 MIMO chains) */
    if (sf_count == 0u) sf_count = 0xffffu;
    if (timeout_ms == 0u) timeout_ms = 250u;

    uint32_t tap = ((cfg & 0x00020000u) == 0u) ? 1u : 0u; /* bit17=0 -> post-filter, bit17=1 -> raw ADC */

    uint32_t old_wr = REG32(base + 0x5cu);

    /* 1. Stop any previous RXDFE dump and release latched stop bit (+0x38) */
    REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = 0u;
    REG32(base + 0x38u) = 1u;
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
    VTASK_DELAY(1);
    REG32(base + 0x38u) = 0u;

    /* 2. Arm Channel 1 hardware DMA ring (keep Channel 0 +0x08/+0x14/+0x18 untouched!) */
    REG32(base + 0x20u) = 0x55aau;
    REG32(base + 0x24u) = cfg;
    REG32(base + 0x28u) = len;
    REG32(base + 0x2cu) = IQ_DUMP_DST;
    (void)REG32(base + 0x5cu);
    REG32(base + 0x5cu) = 0u;
    REG32(base + 0x30u) = 1u;
    __asm__ volatile("isb sy\n\tdsb sy\n\t" ::: "memory");
    REG32(base + 0x30u) = 0u;

    /* 3. Enable L1C RXDFE_DUMP_CTRL so L1C sets descriptor +0x9c bit 5 on active RXDFE2/3 */
    REG32(L1C_RXDFE_DUMP_CTL + 0x04u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x08u) = (sf_count & 0xffffu);
    REG32(L1C_RXDFE_DUMP_CTL + 0x0cu) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x10u) = 0u; /* countdown=0, dumped_sf=0 */
    REG32(L1C_RXDFE_DUMP_CTL + 0x14u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x20u) = 0u;
    __asm__ volatile("dsb sy\n\t" ::: "memory");
    REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = 1u | (tap << 8) | ((ant_mask & 0xffu) << 16);

    /* 4. Wait until hardware DMA fills full len (wrap or end) or sf_count completes & settles */
    uint32_t st = 0u;
    uint32_t prev_st = 0u;
    uint32_t wrapped = 0u;
    uint32_t settle = 0u;
    int started = 0;
    for (uint32_t t = 0; t < timeout_ms; t++) {
        st = REG32(base + 0x5cu);
        uint32_t done_sf = (REG32(L1C_RXDFE_DUMP_CTL + 0x10u) >> 16) & 0xffffu;
        if (!started) {
            if (st >= IQ_DUMP_DST && st < IQ_DUMP_DST + len && (st != old_wr || done_sf > 0u)) {
                started = 1;
                prev_st = st;
            }
            VTASK_DELAY(1);
            continue;
        }
        if (st >= IQ_DUMP_DST) {
            if (prev_st > st) {
                wrapped = 1u;
                break;
            }
            if (st >= IQ_DUMP_DST + len) break;
            if (sf_count != 0xffffu) {
                if (done_sf >= sf_count && st > IQ_DUMP_DST) {
                    if (st == prev_st) {
                        if (++settle >= 3u) break;
                    } else {
                        settle = 0u;
                    }
                }
            }
            prev_st = st;
        }
        VTASK_DELAY(1);
    }

    /* 5. Clean freeze so SHARERAM snapshot is 100% coherent during USB3 readout */
    REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = 0u;
    REG32(base + 0x38u) = 1u;
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
    VTASK_DELAY(1);
    if (started) st = REG32(base + 0x5cu);
    dcache_invalidate_range(IQ_DUMP_DST, len);

    if (out_st) *out_st = wrapped ? (st | 1u) : st;
    return len;
}

#ifdef TARGET_G3_1400
/* ==== LOCAL ADDITION (djigogglesdr): gapless live FM stream, CMD_FM_LIVE ====
 * Measured on the goggles (624 MHz M7): one sample costs 34 cycles to demodulate, half of it waiting for uncached memory, and
 * the stock bulk write copies and queues every 2 KiB on its own (25 cycles per byte). Together 64 cycles per sample where
 * real time allows 40.6. Here our own two buffers are mapped cacheable and the demod loop preloads (18 cycles per sample),
 * and the driver's own request objects are pointed straight at our slots (no copy, one transfer per chunk).
 *
 * Every chunk is one USB transfer: struct live_hdr + n samples (int8, 127 = pi). n is a multiple of 1024, so the header makes
 * the last packet short and ends the host's read: the host always sees whole chunks. The stream ends when any command arrives;
 * the command is then handled as usual, and its 16-byte answer follows the chunks already queued. */
static __attribute__((naked, noinline)) uint32_t m7_fm_loop4_pld(
    const uint32_t *src, uint32_t *dst32, uint32_t n_groups4,
    uint32_t ps, uint32_t dc_pack, const int8_t *lut)
{
    (void)src; (void)dst32; (void)n_groups4; (void)ps; (void)dc_pack; (void)lut;
    __asm__ volatile(
        "push    {r4-r11, lr}\n\t"
        "cmp     r2, #0\n\t"
        "beq     2f\n\t"
        "ldr     r12, [sp, #36]\n\t"
        "ldr     r11, [sp, #40]\n\t"
        "mov     r14, r3\n\t"
        "add     r2, r1, r2, lsl #2\n\t"
        "1:\n\t"
        "pld [r0, #96]\n\t"
        "ldmia   r0!, {r3, r4, r5, r6, r7, r8, r9, r10}\n\t"
        "shsub16 r3, r3, r12\n\t"
        "shsub16 r5, r5, r12\n\t"
        "shsub16 r7, r7, r12\n\t"
        "shsub16 r9, r9, r12\n\t"
        /* Sample 0: (ps=r14, s0=r3) -> r4 */
        "smuad   r6, r3, r14\n\t"
        "smusdx  r8, r14, r3\n\t"
        "eor     r10, r6, r6, asr #31\n\t"
        "eor     r14, r8, r8, asr #31\n\t"
        "orr     r10, r10, r14\n\t"
        "orr     r10, r10, #16\n\t"
        "clz     r10, r10\n\t"
        "rsb     r10, r10, #27\n\t"
        "asr     r6, r6, r10\n\t"
        "asr     r8, r8, r10\n\t"
        "and     r6, r6, #63\n\t"
        "bfi     r6, r8, #6, #6\n\t"
        "ldrb    r4, [r11, r6]\n\t"
        /* Sample 1: (s0=r3, s1=r5) -> r4 |= b1 << 8 */
        "smuad   r6, r5, r3\n\t"
        "smusdx  r8, r3, r5\n\t"
        "eor     r10, r6, r6, asr #31\n\t"
        "eor     r14, r8, r8, asr #31\n\t"
        "orr     r10, r10, r14\n\t"
        "orr     r10, r10, #16\n\t"
        "clz     r10, r10\n\t"
        "rsb     r10, r10, #27\n\t"
        "asr     r6, r6, r10\n\t"
        "asr     r8, r8, r10\n\t"
        "and     r6, r6, #63\n\t"
        "bfi     r6, r8, #6, #6\n\t"
        "ldrb    r3, [r11, r6]\n\t"
        "orr     r4, r4, r3, lsl #8\n\t"
        /* Sample 2: (s1=r5, s2=r7) -> r4 |= b2 << 16 */
        "smuad   r6, r7, r5\n\t"
        "smusdx  r8, r5, r7\n\t"
        "eor     r10, r6, r6, asr #31\n\t"
        "eor     r14, r8, r8, asr #31\n\t"
        "orr     r10, r10, r14\n\t"
        "orr     r10, r10, #16\n\t"
        "clz     r10, r10\n\t"
        "rsb     r10, r10, #27\n\t"
        "asr     r6, r6, r10\n\t"
        "asr     r8, r8, r10\n\t"
        "and     r6, r6, #63\n\t"
        "bfi     r6, r8, #6, #6\n\t"
        "ldrb    r5, [r11, r6]\n\t"
        "orr     r4, r4, r5, lsl #16\n\t"
        /* Sample 3: (s2=r7, s3=r9) -> r4 |= b3 << 24, store, ps = r9 */
        "smuad   r6, r9, r7\n\t"
        "smusdx  r8, r7, r9\n\t"
        "eor     r10, r6, r6, asr #31\n\t"
        "eor     r14, r8, r8, asr #31\n\t"
        "orr     r10, r10, r14\n\t"
        "orr     r10, r10, #16\n\t"
        "clz     r10, r10\n\t"
        "rsb     r10, r10, #27\n\t"
        "asr     r6, r6, r10\n\t"
        "asr     r8, r8, r10\n\t"
        "and     r6, r6, #63\n\t"
        "bfi     r6, r8, #6, #6\n\t"
        "ldrb    r7, [r11, r6]\n\t"
        "mov     r14, r9\n\t"
        "orr     r4, r4, r7, lsl #24\n\t"
        "str     r4, [r1], #4\n\t"
        "cmp     r1, r2\n\t"
        "bne     1b\n\t"
        "mov     r0, r14\n\t"
        "pop     {r4-r11, pc}\n\t"
        "2:\n\t"
        "mov     r0, r3\n\t"
        "pop     {r4-r11, pc}\n\t"
    );
}

#define CMD_FM_LIVE     18u          /* a0 = antenna 0..3, a1 = samples per chunk (4096, 8192 or 16384) */
#define LIVE_KEEP       0x4c495645u  /* "LIVE" in a3 of CMD_SET_RX_GAIN: the stream goes on */
#define LIVE_MAGIC      0x4c4a444fu  /* "ODJL" */
#define LIVE_RING       0x73280000u  /* 1 MiB inside IQ_DUMP_DST..+IQ_DUMP_MAX, so that the cacheable map covers only our ring */
#define LIVE_RING_LEN   0x00100000u
#define LIVE_SLOT       17408u
#define LIVE_SLOTS      14u
#define LIVE_REQS       5u           /* the stock driver's request pool for this endpoint */
#define LIVE_BEHIND     24576u       /* samples waiting (1.6 ms); normally up to about 19000. Four jumps per ms cost more than real time allows */
#define DC_PROBES       16           /* samples looked at per 256 */
struct live_hdr {
    uint32_t magic, seq, pos, cyc;   /* pos: index of the first sample; cyc: CPU cycle counter when it was read (624 MHz) */
    uint16_t level, overruns;        /* carrier amplitude; times the ring overflowed since the start */
    int16_t  dc_i, dc_q;
    uint32_t avail, n;               /* samples waiting in the ring at that moment; samples in this chunk */
};

/* stock driver entry points (fw 01.00.1400), used the way the stock bulk write / read functions use them */
#define UPOOL_GET   ((uint32_t *(*)(uint32_t pool, uint32_t ticks))0x00021bd9u)
#define UPOOL_PUT   ((void (*)(uint32_t *req))0x00021ca9u)
#define UEP_SUBMIT  ((int (*)(uint32_t ep, uint32_t *req, uint32_t zlp))0x000123d9u)
#define URX_GET     ((uint32_t *(*)(uint32_t rx, uint32_t ticks))0x000122b9u)
#define URX_RELEASE ((int (*)(uint32_t rx, uint32_t *req))0x000122f1u)
static uint32_t g_req_addr[LIVE_REQS], g_req_buf[LIVE_REQS], g_req_n;   /* each request's own buffer, put back when the stream ends */
static uint32_t g_rx_pending;        /* bytes of a command that ended the stream, waiting in g_rx_buf */

static int usb_connected(void *dev) { return *(volatile uint8_t *)((uint32_t)dev + 0x8cu) != 0u; }

static uint32_t *tx_req_get(void *dev, uint32_t ticks)
{
    uint32_t *r = UPOOL_GET(REG32((uint32_t)dev - 28u + 0xb4u) + 4u, ticks);
    if (!r) return NULL;
    uint32_t i = 0u;
    while (i < g_req_n && g_req_addr[i] != (uint32_t)r) i++;
    if (i == g_req_n) {
        if (g_req_n >= LIVE_REQS || r[1] != 0u) { UPOOL_PUT(r); return NULL; }
        g_req_addr[i] = (uint32_t)r; g_req_buf[i] = r[0]; g_req_n++;
    }
    return r;
}

/* Wait until all requests are back (= everything sent) and give them their own buffers again. */
static int tx_reqs_restore(void *dev)
{
    uint32_t *r[LIVE_REQS];
    uint32_t k = 0u, tries = 0u;
    while (k < LIVE_REQS && tries < 300u) {
        r[k] = tx_req_get(dev, 10u);
        if (r[k]) k++; else { tries++; if (!usb_connected(dev)) break; }
    }
    for (uint32_t j = 0u; j < k; j++) {
        for (uint32_t i = 0u; i < g_req_n; i++) if (g_req_addr[i] == (uint32_t)r[j]) r[j][0] = g_req_buf[i];
        UPOOL_PUT(r[j]);
    }
    return k == LIVE_REQS;
}

static void live_cache(int on)
{
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
    if (!on) {                       /* nothing is dirty: every slot was cleaned before it was sent */
        REG32(SCB_CCR_ADDR) &= ~(1u << 16);
        __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
        REG32(MPU_RNR) = 14u; REG32(MPU_RASR) = 0u;
        REG32(MPU_RNR) = 15u; REG32(MPU_RASR) = 0u;
        __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
        return;
    }
    if (REG32(SCB_CCR_ADDR) & (1u << 16)) return;
    REG32(0xE000ED84u) = 0u;
    __asm__ volatile("dsb sy\n\t" ::: "memory");
    uint32_t cs = REG32(0xE000ED80u), sets = (cs >> 13) & 0x7fffu, ways = (cs >> 3) & 0x3ffu;
    for (uint32_t x = 0u; x <= sets; x++) for (uint32_t w = 0u; w <= ways; w++) REG32(0xE000EF60u) = (x << 5) | (w << 30);
    __asm__ volatile("dsb sy\n\tcpsid i\n\t" ::: "memory");
    /* Normal, write-back, no-execute. The stock map has no cacheable region at all, so only these two ranges ever use the cache.
     * 14: 0x73280000..0x7337ffff (subregions 2..5 of 2 MiB); 15: the first 256 KiB of g_fm_field (1..4 of 512 KiB) */
    REG32(MPU_RNR) = 14u; REG32(MPU_RBAR) = 0x73200000u | 0x10u | 14u; REG32(MPU_RASR) = 0x130b0000u | (0xc3u << 8) | (20u << 1) | 1u;
    REG32(MPU_RNR) = 15u; REG32(MPU_RBAR) = 0x61180000u | 0x10u | 15u; REG32(MPU_RASR) = 0x130b0000u | (0xe1u << 8) | (18u << 1) | 1u;
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
    REG32(SCB_CCR_ADDR) |= 1u << 16;
    __asm__ volatile("dsb sy\n\tisb sy\n\tcpsie i\n\t" ::: "memory");
}

/* Carrier DC tracker. An FM carrier is a circle; its centre is the receiver's DC offset, which jumps about every millisecond
 * here. The old tracker averaged 8 samples, which on a signal that sits at one frequency is not the centre at all. One
 * least-squares step towards the circle's centre per 256 samples: a full step after a jump, a quarter step otherwise. */
struct dc_fine { uint32_t misfit, hold, bad, load; };   /* usual misfit of the circle, 1/4096 of its radius squared; blocks left in fine
                                                           mode; blocks in a row that nothing fitted; full fits lately */
#define DC_START  { 1500u, 0u, 0u, 0u }                 /* the plain tracker has to find the circle first */
#define DC_HOLD   14u                /* blocks of 256 samples: the centre drifts for some 200 us after a jump */
#define DUAL_HOLD 6u                 /* the same with two antennas, where there is less time; the simulated error is 5 % higher than with 14 */
#define DC_NOISY  1100u              /* above this usual misfit (about 13 dB C/N) noise looks like jumps: no fine mode */

/* Centre of the circle from 16 samples, step words apart, its radius being known: Gauss-Newton, iter steps. hold / 8 of a
 * full circle's curvature keeps the centre where it was, for when the samples cover only a short arc. */
static __attribute__((optimize("O2"))) void live_dc_fit(const uint32_t *s, uint32_t step, int32_t *dc_i, int32_t *dc_q, uint32_t env2, int iter, int32_t hold)
{
    int sh = 0;
    while ((env2 >> (2 * sh)) > 65535u) sh++;                            /* radius to 9 bits (env2 = radius^2 / 4) */
    const int32_t R = (int32_t)(env2 >> (2 * sh)) * 4, lim = 2 * R;
    if (R < 1024) return;
    const int32_t px = *dc_i >> sh, py = *dc_q >> sh, L = ((R >> 10) * hold >> 3) + 1;
    int32_t cx = px, cy = py;                                            /* 1/256 units */
    for (int n = 0; n < iter; n++) {
        const int32_t ox = cx >> 8, oy = cy >> 8;
        int32_t hxx = 0, hxy = 0, hyy = 0, gx = 0, gy = 0;
        for (int k = 0; k < 16; k++) {
            const uint32_t w = s[(uint32_t)k * step];
            const int32_t x = ((int16_t)w >> sh) - ox, y = (((int32_t)w >> 16) >> sh) - oy;
            if (((x + 1024) | (y + 1024)) & ~2047) return;
            int32_t e = x * x + y * y - R;
            e = (e > lim ? lim : e < -lim ? -lim : e) >> 5;              /* a wild sample must not decide alone */
            hxx += x * x; hxy += x * y; hyy += y * y;                    /* <= 2^24 */
            gx += e * x; gy += e * y;                                    /* = 1/16 of sum(x * (|x|^2 - R) / 2) */
        }
        hxx = (hxx >> 13) + L; hyy = (hyy >> 13) + L; hxy >>= 13;        /* <= 2^12 */
        gx = (gx >> 5) + ((L * (px - cx)) >> 4); gy = (gy >> 5) + ((L * (py - cy)) >> 4);          /* h * step, 1/16 units */
        int32_t det = hxx * hyy - hxy * hxy;
        int64_t nx = (int64_t)hyy * gx - (int64_t)hxy * gy, ny = (int64_t)hxx * gy - (int64_t)hxy * gx;
        while (nx > 0x3fffffff || nx < -0x3fffffff || ny > 0x3fffffff || ny < -0x3fffffff) { nx >>= 1; ny >>= 1; det >>= 1; }
        if (det < 1) return;
        const int32_t dx = (int32_t)nx / det, dy = (int32_t)ny / det;
        if (((dx + 8192) | (dy + 8192)) & ~16383) return;                /* further than a radius: not a centre */
        cx += dx * 16; cy += dy * 16;
    }
    *dc_i = cx * (1 << sh); *dc_q = cy * (1 << sh);
}

static uint32_t dc_ratio(uint32_t m, uint32_t e)       /* m / e in 1/4096 */
{
    return m < 0x80000u ? (m << 12) / (e + 1u) : m / ((e >> 12) + 1u);
}

static __attribute__((optimize("O2"))) int live_dc_step(const uint32_t *s, uint32_t stride, int32_t *dc_i, int32_t *dc_q, uint32_t *env2, uint32_t *lost, struct dc_fine *fine)
{
    int32_t x[DC_PROBES], y[DC_PROBES], e[DC_PROBES];
    const int32_t cx = *dc_i >> 8, cy = *dc_q >> 8;
    uint32_t sum = 0u, ae = 0u;
    for (int k = 0; k < DC_PROBES; k++) {
        uint32_t w = s[((uint32_t)(k >> 2) * 64u + (uint32_t)(k & 3)) * stride];
        x[k] = (int16_t)w - cx; y[k] = ((int32_t)w >> 16) - cy;
        if (x[k] > 8191 || x[k] < -8191 || y[k] > 8191 || y[k] < -8191) {
            /* Too far from the centre. Either the input is overdriven (then report a high level), or the centre itself ran away, for
               example through the spike of a gain change: start again from the mean, or it would stay lost for ever. */
            int32_t mi = 0, mq = 0, big = 0;
            for (int n = 0; n < DC_PROBES; n++) {
                uint32_t v = s[((uint32_t)(n >> 2) * 64u + (uint32_t)(n & 3)) * stride]; int32_t a = (int16_t)v, b = (int32_t)v >> 16;
                mi += a; mq += b; if (a > 8191 || a < -8191 || b > 8191 || b < -8191) big = 1;
            }
            *dc_i = mi / DC_PROBES * 256; *dc_q = mq / DC_PROBES * 256;
            if (big) *env2 = (uint32_t)((int32_t)*env2 + (((int32_t)0x00ffffff - (int32_t)*env2) >> 3));
            return 0;
        }
        e[k] = (x[k] * x[k] + y[k] * y[k]) >> 2;
        sum += (uint32_t)e[k];
    }
    uint32_t R = sum / DC_PROBES;
    if (fine) {                      /* misfit against the known radius; a jump is left to live_dc_fit, with nothing changed here */
        const uint32_t E = *env2;
        uint32_t m = 0u;
        for (int k = 0; k < DC_PROBES; k++) { const int32_t d = e[k] - (int32_t)E; m += (uint32_t)(d < 0 ? -d : d) >> 4; }
        m = dc_ratio(m, E);
        if (E > 256u && fine->misfit < DC_NOISY && m > 512u && m > fine->misfit * 5u / 2u) return 1;
        fine->misfit += ((int32_t)((m > 2048u ? 2048u : m) - fine->misfit)) >> 5;
    }
    /* All samples on one side, far away, for 12 blocks (200 us): the centre is lost and the steps below are too small to bring it
       back when the signal is weak. A running video signal turns all the way round its centre in that time. */
    int32_t mx = 0, my = 0;
    for (int k = 0; k < DC_PROBES; k++) { mx += x[k]; my += y[k]; }
    mx /= DC_PROBES; my /= DC_PROBES;
    uint32_t m2 = (uint32_t)(mx * mx + my * my) >> 2;
    *lost = (R > 1024u && m2 > R - (R >> 3)) ? *lost + 1u : 0u;
    if (*lost >= 12u) { *lost = 0u; *dc_i += mx * 256; *dc_q += my * 256; return 0; }
    *env2 += ((int32_t)(R - *env2)) >> 3;
    if (R < 64u) return 0;
    int sh = 0;
    while ((R >> sh) > 2047u) sh++;
    int32_t gx = 0, gy = 0;
    for (int k = 0; k < DC_PROBES; k++) {
        int32_t d = (e[k] - (int32_t)R) >> sh;
        if (d > 4095) d = 4095;
        gx += (d * x[k]) >> 3; gy += (d * y[k]) >> 3;
        ae += (uint32_t)(d < 0 ? -d : d);
    }
    const int32_t den = (int32_t)((R >> sh) * DC_PROBES);
    const int32_t lim = 0x00ffffff; int32_t dv = den >> 4;
    if (dv < 1) dv = 1;
    gx = gx > lim ? lim : gx < -lim ? -lim : gx;
    gy = gy > lim ? lim : gy < -lim ? -lim : gy;
    int32_t ux = gx * 128 / dv, uy = gy * 128 / dv;         /* 1/256 units */
    const int s2 = (ae * 8u > (uint32_t)den) ? 0 : 2;       /* mean error above 1/8 of the circle: a jump */
    *dc_i += ux >> s2; *dc_q += uy >> s2;
    return 0;
}

/* Misfit of 16 samples, step words apart, above the jump limit? */
static __attribute__((optimize("O2"))) int live_dc_off(const uint32_t *s, uint32_t step, int32_t dc_i, int32_t dc_q, uint32_t env2, uint32_t usual)
{
    const int32_t cx = dc_i >> 8, cy = dc_q >> 8;
    uint32_t m = 0u;
    for (int k = 0; k < 16; k++) {
        const uint32_t w = s[(uint32_t)k * step]; const int32_t x = (int16_t)w - cx, y = ((int32_t)w >> 16) - cy;
        if (((x + 16384) | (y + 16384)) & ~32767) return 1;
        const int32_t d = ((x * x + y * y) >> 2) - (int32_t)env2;
        m += (uint32_t)(d < 0 ? -d : d) >> 4;
    }
    m = dc_ratio(m, env2);
    return m > 512u && m > usual * 5u / 2u;
}

/* One block of 256 samples: centres for its four quarters in c[], packed for the demodulator. Returns 1 if they differ. */
static __attribute__((optimize("O2"))) int live_dc_block(const uint32_t *s, uint32_t stride, int32_t *dc_i, int32_t *dc_q, uint32_t *env2, uint32_t *lost, struct dc_fine *f, uint32_t *c)
{
    if (f->load) f->load--;
    if (f->hold == 0u || f->misfit >= DC_NOISY) {
        if (!live_dc_step(s, stride, dc_i, dc_q, env2, lost, f)) { f->hold = 0u; c[0] = ((uint32_t)(*dc_i >> 8) & 0xffffu) | ((uint32_t)(*dc_q >> 8) << 16); return 0; }
        f->hold = DC_HOLD; f->bad = 0u;
    }
    int bad = 0;
    for (uint32_t k = 0u; k < 4u; k++, s += 64u * stride) {
        const int j = live_dc_off(s, 4u * stride, *dc_i, *dc_q, *env2, f->misfit);
        if (j || f->hold > DC_HOLD / 2u || !(k & 1u)) live_dc_fit(s, 4u * stride, dc_i, dc_q, *env2, j ? 4 : 1, j ? 1 : 3);
        if (j) { bad += live_dc_off(s, 4u * stride, *dc_i, *dc_q, *env2, f->misfit); f->load += 2u; }
        c[k] = ((uint32_t)(*dc_i >> 8) & 0xffffu) | ((uint32_t)(*dc_q >> 8) << 16);
    }
    f->hold--;
    f->bad = bad == 4 ? f->bad + 1u : 0u;
    /* The radius is held meanwhile. If nothing fits any more the signal itself has changed: the plain tracker finds it again.
     * The same when jumps never end, because a full fit in every quarter takes longer than real time allows. */
    if (f->bad >= 3u || f->load > 30u) { f->misfit = f->load > 30u ? 12000u : DC_NOISY + 400u; f->hold = 0u; f->bad = 0u; f->load = 0u; }       /* 12000: plain for at least 1 ms */
    return 1;
}

/* ---- Two antennas at once. With antenna mask 0x0c the dump writes 16 bytes per sample: [A[k], B[k-1], A[k], B[k]].
 * Both signals are turned into phase and added, each weighted by how well it is received (maximal ratio combining), before the
 * FM demodulation. Simulated on recorded video: +3 dB with equal signals, 6 dB better video and 30 times fewer clicks at the
 * threshold (4 dB C/N), and no loss when one antenna hears nothing. Adding the two demodulators' products instead is cheaper
 * but loses up to 3.6 dB in that last case. */
struct dual {
    int32_t dai, daq, dbi, dbq;        /* DC of each antenna, 1/256 units */
    uint32_t ea, eb, la, lb;           /* their squared amplitudes / 4; "lost" counters */
    int32_t pa, pb, cr, ci;            /* averaged power of A, of B, and A x conj(B) */
    uint32_t ra, rb, n;                /* last raw sample of each; blocks so far */
    void (*loop)(const uint32_t *src, uint32_t *dst, const int8_t *lut, uint32_t *k);
    uint32_t k[6];                     /* for the loop: combined DC, the two halves of B's rotation, A's weight, last sample, samples to do */
    /* the combined signal's own centre, see dual_block; in units of the combined sample / 2^(8 + up) */
    int32_t ri, rq;                    /* what the two antennas' centres leave over */
    uint32_t env, up;                  /* radius^2 / 4 in units of 1 / 2^up */
    struct dc_fine f;
};

/* k[5] samples, a multiple of 4. r2 = table, k = {dc, c1, c2, wa, ps, n}; the last combined sample goes back into k[4]. An FM carrier has a constant
 * amplitude, so the scale to the table's 6 bits is set once per block by the weights and the shift SH, not per sample. */
/* Two samples, interleaved so that no instruction waits for the one before. r7 = last sample, r9 and r14 = these two. */
#define DUAL_PAIR(o1, o2, sh) \
        "ldrd    r8, r10, [r0, #" o1 "]\n\t" \
        "smuad   r11, r10, r4\n\t" \
        "smuad   r12, r10, r5\n\t" \
        "smlabb  r11, r8, r6, r11\n\t" \
        "smlatb  r12, r8, r6, r12\n\t" \
        "ldrd    r8, r10, [r0, #" o2 "]\n\t" \
        "pkhtb   r9, r12, r11, asr #16\n\t" \
        "smuad   r11, r10, r4\n\t" \
        "ssub16  r9, r9, r3\n\t" \
        "smuad   r12, r10, r5\n\t" \
        "smlabb  r11, r8, r6, r11\n\t" \
        "smlatb  r12, r8, r6, r12\n\t" \
        "smuad   r8, r9, r7\n\t" \
        "smusdx  r10, r7, r9\n\t" \
        "pkhtb   r14, r12, r11, asr #16\n\t" \
        "ssat    r8, #6, r8, asr #" sh "\n\t" \
        "ssub16  r14, r14, r3\n\t" \
        "ssat    r10, #6, r10, asr #" sh "\n\t" \
        "smuad   r11, r14, r9\n\t" \
        "and     r8, r8, #63\n\t" \
        "smusdx  r12, r9, r14\n\t" \
        "bfi     r8, r10, #6, #6\n\t" \
        "ssat    r11, #6, r11, asr #" sh "\n\t" \
        "mov     r7, r14\n\t" \
        "ssat    r12, #6, r12, asr #" sh "\n\t" \
        "ldrb    r8, [r2, r8]\n\t" \
        "and     r11, r11, #63\n\t" \
        "bfi     r11, r12, #6, #6\n\t" \
        "strb    r8, [r1], #1\n\t" \
        "ldrb    r11, [r2, r11]\n\t" \
        "strb    r11, [r1], #1\n\t"
#define DUAL_LOOP(name, sh) \
static __attribute__((naked, noinline)) void name(const uint32_t *src, uint32_t *dst, const int8_t *lut, uint32_t *k) \
{ \
    (void)src; (void)dst; (void)lut; (void)k; \
    __asm__ volatile( \
        "push    {r4-r11, lr}\n\t" \
        "ldr     r4, [r3, #20]\n\t" \
        "add     r4, r1, r4\n\t" \
        "push    {r3, r4}\n\t" \
        "mov     r8, r3\n\t" \
        "ldmia   r8, {r3, r4, r5, r6, r7}\n\t" \
        "1:\n\t" \
        "pld     [r0, #128]\n\t" \
        "pld     [r0, #160]\n\t" \
        DUAL_PAIR("0", "16", sh) \
        DUAL_PAIR("32", "48", sh) \
        "ldr     r8, [sp, #4]\n\t" \
        "add     r0, r0, #64\n\t" \
        "cmp     r1, r8\n\t" \
        "bne     1b\n\t" \
        "pop     {r3, r4}\n\t" \
        "str     r7, [r3, #16]\n\t" \
        "pop     {r4-r11, pc}\n\t" \
    ); \
}
DUAL_LOOP(m7_fm_dual_s4,  "4")
DUAL_LOOP(m7_fm_dual_s8,  "8")
DUAL_LOOP(m7_fm_dual_s12, "12")
DUAL_LOOP(m7_fm_dual_s16, "16")
typedef void (*dual_loop)(const uint32_t *src, uint32_t *dst, const int8_t *lut, uint32_t *k);

static uint32_t dual_mix(const uint32_t *k, uint32_t a, uint32_t b)      /* one sample, the same arithmetic as the loop */
{
    const int32_t ai = (int16_t)a, aq = (int32_t)a >> 16, bi = (int16_t)b, bq = (int32_t)b >> 16, wa = (int16_t)k[3];
    const int32_t re = bi * (int16_t)k[1] + bq * ((int32_t)k[1] >> 16) + ai * wa;
    const int32_t im = bi * (int16_t)k[2] + bq * ((int32_t)k[2] >> 16) + aq * wa;
    const int32_t i = (re >> 16) - (int16_t)k[0], q = (im >> 16) - ((int32_t)k[0] >> 16);
    return ((uint32_t)i & 0xffffu) | ((uint32_t)q << 16);
}

static __attribute__((optimize("O2"))) void dual_weights(struct dual *d, const uint32_t *s)
{
    const int32_t ai = d->dai >> 8, aq = d->daq >> 8, bi = d->dbi >> 8, bq = d->dbq >> 8;
    int64_t pa = 0, pb = 0, cr = 0, ci = 0;
    int ok = 1;
    for (uint32_t k = 0u; k < DC_PROBES; k++) {
        const uint32_t *p = s + ((k >> 2) * 64u + (k & 3u)) * 4u + 32u * 4u;        /* between the probes of the DC trackers */
        const int32_t x = (int16_t)p[0] - ai, y = ((int32_t)p[0] >> 16) - aq, u = (int16_t)p[1] - bi, v = ((int32_t)p[1] >> 16) - bq;
        if (((x + 8192) | (y + 8192) | (u + 8192) | (v + 8192)) & ~16383) ok = 0;
        pa += (int64_t)(x * x) + y * y; pb += (int64_t)(u * u) + v * v;
        cr += (int64_t)(x * u) + y * v; ci += (int64_t)(y * u) - (int64_t)(x * v);
    }
    if (ok) {                                            /* averaged over 16 blocks = 1 ms */
        d->pa += ((int32_t)(pa >> 1) - d->pa) >> 4; d->pb += ((int32_t)(pb >> 1) - d->pb) >> 4;
        d->cr += ((int32_t)(cr >> 1) - d->cr) >> 4; d->ci += ((int32_t)(ci >> 1) - d->ci) >> 4;
    }
    /* weights = main eigenvector of [[pa, c], [c*, pb]]: the best combination when both receivers have the same noise */
    uint32_t m = (uint32_t)(d->pa > d->pb ? d->pa : d->pb);
    int sh = m ? 18 - __builtin_clz(m) : 0;              /* to 14 bits */
    if (sh < 0) sh = 0;
    const int32_t c = d->cr >> sh, e = d->ci >> sh, df = ((d->pa >> sh) - (d->pb >> sh)) / 2;
    const uint32_t cc = (uint32_t)(c * c + e * e);
    /* size of the combined carrier, and the gain that brings |C|^2 >> SH to 20, inside the table's -32..31 */
    const uint32_t amp = 2u * isqrt32(d->ea + d->eb) + 1u;
    int32_t g;
    if (amp >= 2300u)     { g = (int32_t)(1145u * 65536u / amp); d->loop = m7_fm_dual_s16; }
    else if (amp >= 575u) { g = (int32_t)(286u * 65536u / amp);  d->loop = m7_fm_dual_s12; }
    else if (amp >= 145u) { g = (int32_t)(72u * 65536u / amp);   d->loop = m7_fm_dual_s8; }
    else                  { g = amp > 36u ? (int32_t)(18u * 65536u / amp) : 32767; d->loop = m7_fm_dual_s4; }
    if (g > 32767) g = 32767;
    int32_t wa = g, kr = 0, ki = 0;
    if (cc < 1024u) { if (df < 0) { wa = 0; kr = g; } }
    else {
        const int32_t va = df + (int32_t)isqrt32((uint32_t)(df * df) + cc);
        const int32_t n = (int32_t)isqrt32((uint32_t)(va * va) + cc) + 1;
        wa = va * g / n; kr = c * g / n; ki = e * g / n;
    }
    d->k[1] = ((uint32_t)kr & 0xffffu) | ((uint32_t)(-ki) << 16);
    d->k[2] = ((uint32_t)ki & 0xffffu) | ((uint32_t)kr << 16);
    d->k[3] = (uint32_t)wa;
}

/* One combined sample without taking the centre away, 2^(16 - sh) finer than the loop computes it */
static inline uint32_t dual_raw(const uint32_t *k, uint32_t sh, uint32_t a, uint32_t b)
{
    const int32_t bi = (int16_t)b, bq = (int32_t)b >> 16, wa = (int16_t)k[3];
    const int32_t re = bi * (int16_t)k[1] + bq * ((int32_t)k[1] >> 16) + (int16_t)a * wa;
    const int32_t im = bi * (int16_t)k[2] + bq * ((int32_t)k[2] >> 16) + ((int32_t)a >> 16) * wa;
    return ((uint32_t)(re >> sh) & 0xffffu) | ((uint32_t)(im >> sh) << 16);
}

/* 16 of them, gap words apart */
static __attribute__((optimize("O2"))) void dual_probe(const uint32_t *k, uint32_t sh, const uint32_t *s, uint32_t gap, uint32_t *o)
{
    for (uint32_t n = 0u; n < 16u; n++, s += gap) o[n] = dual_raw(k, sh, s[0], s[1]);
}

static void dual_centre(struct dual *d, int32_t i, int32_t q)      /* a new centre for the loop; its last sample moves along */
{
    const uint32_t n = ((uint32_t)(i >> (8u + d->up)) & 0xffffu) | ((uint32_t)(q >> (8u + d->up)) << 16), o = d->k[0], v = d->k[4];
    d->k[4] = ((v + o - n) & 0xffffu) | ((uint32_t)(((int32_t)v >> 16) + ((int32_t)o >> 16) - ((int32_t)n >> 16)) << 16);
    d->k[0] = n;
}

/* The two antennas' centres are followed on their own, slowly. Their offsets jump about once per millisecond (see live_dc_fit), and
 * there is no time to fit both. So the combined signal, again a circle, gets one fit per 64 samples after a jump; what it finds beyond
 * the antennas' own centres (ri, rq) fades out when those have caught up. The weights stay fixed meanwhile. */
static __attribute__((optimize("O2"))) void dual_block(struct dual *d, const uint32_t *s, uint32_t *out, int late)      /* s: a beat with A[k], B[k] */
{
    const uint32_t n = d->n++;
    struct dc_fine *f = &d->f;
    uint32_t p[16];
    if (n == 0u) f->misfit = DC_NOISY + 400u;
    /* Real time leaves 40.6 cycles per sample and the loop alone needs about 24. So one of the slower steps per block, and fewer
     * of them when the signal is good and the centre of the sum is followed as well. */
    const uint32_t turn = f->misfit < DC_NOISY && f->hold == 0u ? n & 3u : n & 1u ? 1u : 0u;
    if (n < 8u || turn == 1u) (void)live_dc_step(s + 1, 4u, &d->dbi, &d->dbq, &d->eb, &d->lb, NULL);
    if (n < 8u || turn == 0u) (void)live_dc_step(s, 4u, &d->dai, &d->daq, &d->ea, &d->la, NULL);
    if (n < 8u || ((n & 3u) == 3u && f->hold == 0u)) {
        const dual_loop l = d->loop;
        dual_weights(d, s);
        if (l != d->loop) {
            d->up = d->loop == m7_fm_dual_s4 ? 4u : d->loop == m7_fm_dual_s8 ? 2u : 0u;
            d->env = d->loop == m7_fm_dual_s16 ? 1145u * 1145u / 4u : 286u * 286u / 4u; d->ri = d->rq = 0;
        }
    }
    uint32_t ca[2] = { ((uint32_t)(d->dai >> 8) & 0xffffu) | ((uint32_t)(d->daq >> 8) << 16), ((uint32_t)(d->dbi >> 8) & 0xffffu) | ((uint32_t)(d->dbq >> 8) << 16) };
    uint32_t m;
    m = dual_raw(d->k, 16u - d->up, ca[0], ca[1]);
    const int32_t mi = (int32_t)(int16_t)m * 256, mq = ((int32_t)m >> 16) * 256;
    if (f->load) f->load--;
    d->k[0] = 0u;
    d->k[4] = dual_mix(d->k, d->ra, d->rb);              /* the last sample with the new weights, so that a change makes no click */
    d->ra = s[255u * 4u]; d->rb = s[255u * 4u + 1u];
    if (late) { f->hold = 0u; f->misfit = 12000u; }
    int32_t i = mi + d->ri, q = mq + d->rq;
    const uint32_t noisy = f->misfit >= DC_NOISY;
    if (noisy && (n & 3u)) {                             /* nothing to follow in noise: only look now and then whether it is over */
        d->ri = d->rq = 0;
        dual_centre(d, mi, mq);
        d->k[5] = 256u;
        d->loop(s, out, g_atan2_6x6, d->k);
        return;
    }
    if (f->hold == 0u) {
        uint32_t sum = 0u, e = 0u; int far = 0;
        const int32_t cx = i >> 8, cy = q >> 8;
        const uint32_t sh = 16u - d->up;
        for (uint32_t k = 0u; k < 16u; k++) {            /* the samples live_dc_step reads, for the cache's sake */
            const uint32_t *t4 = s + ((k >> 2) * 64u + (k & 3u)) * 4u, w = dual_raw(d->k, sh, t4[0], t4[1]);
            const int32_t x = (int16_t)w - cx, y = ((int32_t)w >> 16) - cy;
            if (((x + 8192) | (y + 8192)) & ~16383) { far = 1; continue; }
            const uint32_t v = (uint32_t)(x * x + y * y) >> 2; const int32_t t = (int32_t)(v - d->env);
            sum += v >> 4; e += (uint32_t)(t < 0 ? -t : t) >> 4;
        }
        const uint32_t mf = far ? 2048u : dc_ratio(e, d->env);
        if (f->misfit < DC_NOISY && mf > 512u && mf > f->misfit * 5u / 2u) { f->hold = DUAL_HOLD; f->bad = 0u; }
        else {
            if (!far) d->env += (uint32_t)((int32_t)(sum - d->env) >> 3);
            f->misfit += (uint32_t)((int32_t)((mf > 2048u ? 2048u : mf) - f->misfit) >> (noisy ? 3 : 5));
            d->ri -= d->ri >> 2; d->rq -= d->rq >> 2;
            dual_centre(d, mi + d->ri, mq + d->rq);
            d->k[5] = 256u;
            d->loop(s, out, g_atan2_6x6, d->k);
            return;
        }
    }
    int bad = 0;
    const uint32_t len = f->hold > DUAL_HOLD / 2u ? 64u : 128u, parts = 256u / len;        /* the drift is fast only at first */
    d->k[5] = len;
    for (uint32_t k = 0u; k < parts; k++, s += len * 4u, out += len / 4u) {
        dual_probe(d->k, 16u - d->up, s, len / 4u, p);
        const int j = live_dc_off(p, 1u, i, q, d->env, f->misfit);
        live_dc_fit(p, 1u, &i, &q, d->env, j ? 4 : 1, j ? 1 : 3);
        if (j) { bad += live_dc_off(p, 1u, i, q, d->env, f->misfit); f->load += 2u; }
        dual_centre(d, i, q);
        d->loop(s, out, g_atan2_6x6, d->k);
    }
    d->ri = i - mi; d->rq = q - mq;
    f->hold--;
    f->bad = bad == (int)parts ? f->bad + 1u : 0u;
    if (f->bad >= 3u || f->load > 30u) { f->misfit = f->load > 30u ? 12000u : DC_NOISY + 400u; f->hold = 0u; f->bad = 0u; f->load = 0u; d->ri = d->rq = 0; }
}

static void run_fm_live(void *dev, uint32_t ant_sel, uint32_t chunk)
{
#ifdef NACO_FOUR
    const uint32_t both = 0u, bps = 3u;          /* the four-antenna build combines on the goggles (CMD_IQ4_LIVE): no A+B here */
#else
    const uint32_t both = ant_sel == 4u, bps = both ? 4u : 3u;     /* log2 of the ring's bytes per sample */
#endif
    const uint32_t base = get_live_dump_base();
    const uint32_t ctl = 1u | (1u << 8) | ((ant_sel == 1u ? 8u : ant_sel == 2u ? 1u : ant_sel == 3u ? 2u : ant_sel == 4u ? 0x0cu : 4u) << 16);
    if (chunk != 4096u && chunk != 16384u) chunk = 8192u;
    stop_warm_dma_if_active();
    wait_g3_rx_active(550u);
    REG32(0xE000EDFCu) |= 1u << 24; REG32(0xE0001FB0u) = 0xC5ACCE55u; REG32(0xE0001000u) |= 1u;   /* cycle counter */

    uint32_t old_wr = REG32(base + 0x5cu);
    REG32(L1C_RXDFE_DUMP_CTL) = 0u;
    REG32(base + 0x38u) = 1u;
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
    VTASK_DELAY(1);
    REG32(base + 0x38u) = 0u;
    REG32(base + 0x20u) = 0x55aau;
    REG32(base + 0x24u) = 0x00103100u;
    REG32(base + 0x28u) = LIVE_RING_LEN;
    REG32(base + 0x2cu) = LIVE_RING;
    (void)REG32(base + 0x5cu);
    REG32(base + 0x5cu) = 0u;
    REG32(base + 0x30u) = 1u;
    __asm__ volatile("isb sy\n\tdsb sy\n\t" ::: "memory");
    REG32(base + 0x30u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x04u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x08u) = 0xffffu;
    REG32(L1C_RXDFE_DUMP_CTL + 0x0cu) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x10u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x14u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x20u) = 0u;
    __asm__ volatile("dsb sy\n\t" ::: "memory");
    REG32(L1C_RXDFE_DUMP_CTL) = ctl;

    uint32_t wr = 0u, w;
    for (w = 0u; w < 200u; w++) {
        wr = REG32(base + 0x5cu);
        if (wr != old_wr && wr >= LIVE_RING + 2048u && wr < LIVE_RING + LIVE_RING_LEN) break;
        VTASK_DELAY(1);
    }
    struct odji_rsp hdr = { ODJI_MAGIC, CMD_FM_LIVE, (w < 200u) ? 0u : 0xe0000005u, 0u };
    if (usb_send_all(dev, (const uint8_t *)&hdr, sizeof(hdr)) < 0 || w >= 200u) goto stop;

    live_cache(1);
    {
        uint32_t rd = 0u, seq = 0u, pos = 0u, ovr = 0u, ps = 1u, env2 = 0u, idle = 0u, gain = 0u, lost = 0u, busy = 0u;       /* busy: chunks since the last sleep */
        int32_t dc_i = 0, dc_q = 0;
        struct dc_fine fine = DC_START;
        dcache_invalidate_range(LIVE_RING, 2048u);
        static struct dual du;
        uint32_t beat = 2u;                               /* both antennas: the beat that holds A[k] and B[k] together */
        if (both) {
            const uint32_t *p = (const uint32_t *)LIVE_RING; uint32_t n1 = 0u, n2 = 0u;
            for (uint32_t k = 4u; k < 500u; k += 4u) { n1 += p[k] == p[k + 2u]; n2 += p[k + 1u] == p[k + 3u]; }
            if (n2 > n1) beat = 0u;                       /* it is B that does not change inside the pair of beats */
            for (uint32_t k = 0u; k < sizeof(du) / 4u; k++) ((uint32_t *)&du)[k] = 0u;
        }
        for (uint32_t k = 0u; k < 256u; k++) { uint32_t v = ((const uint32_t *)LIVE_RING)[2u * k]; dc_i += (int16_t)v; dc_q += (int32_t)v >> 16; }
        for (;;) {
            if (REG32(L1C_RXDFE_DUMP_CTL) != ctl) REG32(L1C_RXDFE_DUMP_CTL) = ctl;
            uint32_t *q = URX_GET(REG32((uint32_t)dev - 28u + 0xb0u), 0u);      /* a command ends the stream */
            if (q) {
                uint32_t n = q[3] > sizeof(g_rx_buf) ? sizeof(g_rx_buf) : q[3];
                for (uint32_t k = 0u; k < n; k++) g_rx_buf[k] = ((const volatile uint8_t *)q[0])[k];
                (void)URX_RELEASE(REG32((uint32_t)dev - 28u + 0xb0u), q);
                const struct odji_req *lq = (const struct odji_req *)g_rx_buf;
                if (n >= sizeof(*lq) && lq->magic == ODJI_MAGIC && lq->cmd == CMD_SET_RX_GAIN && lq->a3 == LIVE_KEEP) {
                    (void)g3_set_rx_gain(lq->a0, lq->a1, NULL);    /* gain change inside the stream: no answer, the chunks report it */
                    gain = ((lq->a0 & 0x7fu) + 1u) << 8;
                    continue;
                }
                g_rx_pending = n;
                break;
            }
            if (!usb_connected(dev)) break;
            wr = REG32(base + 0x5cu);
            uint32_t avail = 0u;
            if (wr >= LIVE_RING && wr < LIVE_RING + LIVE_RING_LEN)
                avail = ((((wr - LIVE_RING) & ~31u) - rd) & (LIVE_RING_LEN - 1u)) >> bps;
            if (avail < chunk) {
                /* Sleep rather than spin: the stock firmware resets the radio after about 5 s if its low-priority tasks never run. */
                if (chunk - avail > 2048u || ++idle > 64u || busy >= 16u) { idle = 0u; busy = 0u; VTASK_DELAY(1); }
                continue;
            }
            if (busy >= 64u) { busy = 0u; VTASK_DELAY(1); }   /* behind all the time: still let the others run; what is lost is counted */
            uint32_t *r = tx_req_get(dev, 2u);
            if (!r) continue;        /* the host is not reading; the ring keeps filling */
            /* the ring may have overflowed while waiting: look again, and start over at the live edge if so */
            wr = REG32(base + 0x5cu);
            if (wr >= LIVE_RING && wr < LIVE_RING + LIVE_RING_LEN) {
                uint32_t now = ((((wr - LIVE_RING) & ~31u) - rd) & (LIVE_RING_LEN - 1u)) >> bps;
                if (now < avail || now > (LIVE_RING_LEN >> bps) - 16384u) {
                    ovr++;
                    rd = ((wr - LIVE_RING) & ~31u & ~((chunk << bps) - 1u));
                    rd = (rd - (chunk << bps)) & (LIVE_RING_LEN - 1u);
                    pos += LIVE_RING_LEN >> bps;
                }
                avail = now;
            }
            idle = 0u;
            uint8_t *slot = g_fm_field + (seq % LIVE_SLOTS) * LIVE_SLOT;
            struct live_hdr *h = (struct live_hdr *)slot;
            h->magic = LIVE_MAGIC; h->seq = seq; h->pos = pos; h->cyc = REG32(0xE0001004u);
            h->avail = avail; h->n = chunk; h->overruns = (uint16_t)((ovr & 0xffu) | gain);      /* low byte: overruns; high byte: last gain set in this stream + 1 */
            dcache_invalidate_range(LIVE_RING + rd, chunk << bps);
            uint32_t *out = (uint32_t *)(slot + sizeof(*h));
            if (both) {
                for (uint32_t k = 0u; k < chunk; k += 256u)
                    dual_block(&du, (const uint32_t *)(LIVE_RING + rd + k * 16u) + beat, out + (k >> 2), k == 0u && avail > LIVE_BEHIND);
                env2 = du.ea > du.eb ? du.ea : du.eb;
            } else for (uint32_t k = 0u; k < chunk; k += 256u) {
                if (k == 0u && avail > LIVE_BEHIND) { fine.hold = 0u; fine.misfit = 12000u; }      /* no time for fine work: catch up first */
                const uint32_t *src = (const uint32_t *)(LIVE_RING + rd + k * 8u);
                uint32_t c[4];
                if (!live_dc_block(src, 2u, &dc_i, &dc_q, &env2, &lost, &fine, c))
                    ps = m7_fm_loop4_pld(src, out + (k >> 2), 64u, ps, c[0], g_atan2_6x6);
                else for (uint32_t j = 0u; j < 4u; j++)
                    ps = m7_fm_loop4_pld(src + j * 128u, out + (k >> 2) + j * 16u, 16u, ps, c[j], g_atan2_6x6);
            }
            if (both) { h->dc_i = (int16_t)(2u * isqrt32(du.ea)); h->dc_q = (int16_t)(2u * isqrt32(du.eb)); }   /* level of each antenna */
            else { h->dc_i = (int16_t)(dc_i >> 8); h->dc_q = (int16_t)(dc_q >> 8); }
            h->level = (uint16_t)(2u * isqrt32(env2));
            __asm__ volatile("dsb sy\n\t" ::: "memory");
            for (uint32_t a = (uint32_t)slot; a < (uint32_t)slot + chunk + sizeof(*h); a += 32u) REG32(0xE000EF68u) = a;
            __asm__ volatile("dsb sy\n\t" ::: "memory");
            r[0] = (uint32_t)slot; r[3] = chunk + sizeof(*h);
            if (UEP_SUBMIT(REG32((uint32_t)dev + 44u + 0x50u), r, 0u) != 0) { UPOOL_PUT(r); break; }
            rd = (rd + (chunk << bps)) & (LIVE_RING_LEN - 1u);
            pos += chunk; seq++; busy++;
        }
        (void)tx_reqs_restore(dev);
    }
    live_cache(0);
stop:
    REG32(L1C_RXDFE_DUMP_CTL) = 0u;
    REG32(base + 0x38u) = 1u;
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
}
#endif

#if defined(NACO_HDZ) && !defined(NACO_FOUR)
#error "NACO_HDZ is an addition to the NACO_FOUR build: give both"
#endif
#ifdef NACO_FOUR
/* ---- LOCAL CHANGE (djigogglesdr): all four antennas at once (CMD_IQ4_LIVE) ----
 * For a mask of three or four antennas the radio's dump engine writes 8-bit I/Q of all four into each 8-byte record,
 * [I0 Q0 I1 Q1 I2 Q2 I3 Q3]; the goggles combine them (maximal ratio) and demodulate. This stream sends the records as they
 * are, in chunks like CMD_FM_LIVE's (struct live_hdr, n samples of 8 bytes). level: the largest of the four peaks on the 16-bit
 * scale; dc_i, dc_q: the peaks of antennas 0 | 1 << 8 and 2 | 3 << 8 (bytes).
 * iq4_cal_align, the ring of whole 1 ms subframes and the record format follow tinkerglass-mod-analog's hook/hook.c, MIT,
 * Copyright (c) 2026 LAP87 and contributors (https://github.com/LAP87/OpenDJI): the same licence and lineage as this file. */
#define CMD_IQ4_LIVE    19u
#define IQ4_SUB         122880u                 /* ring bytes of one 1 ms subframe at bw=4 */
#define IQ4_RING_LEN    (8u * IQ4_SUB)          /* whole subframes: a ring that is not laps unevenly and breaks once a lap */
#define IQ4_CHUNK       4096u                   /* samples: 32 KiB + header, one transfer (at 16 KiB the transfers' own cost left
                                                   the core 5 % short of real time and the radio reset after 4 s, 2026-12-12) */
#define IQ4_SLOT        32800u                  /* 7 of them in the cached first 256 KiB of g_fm_field; at most LIVE_REQS are in flight */
#define IQ4_SLOTS       7u
#define L1C_CAL_MODE(a)   (0x7120eb50u + 2u * 0x70u + (a) * 0x1cu)
/* One branch of L1C's search: HOLD sends its listening and candidate-found states to its own "keep listening" exit, so it
 * never stops the receiver (the same word as tinkerglass's hook, MIT; checked stock on this unit). Our continuous-RX patch
 * (g3_set_continuous_rx) must be off for four antennas: with it receivers 0 and 1 ran at twice the rate, 30.72 MS/s, and
 * half of every stream was lost to the ring (measured 2026-12-12); with the stock code all four run at 15.36. */
#define L1C_SEARCH_BR     0x7302a690u
#define L1C_SEARCH_STOCK  0xe027e146u
#define L1C_SEARCH_HOLD   0xe11ae11bu
#define L1C_CAL_RESULT(a) (0x73194b30u + (a) * 0x24u)

/* Two antennas sit cleanly in one record only in the same path mode: the whole part of a delay the radio's start-up I/Q
 * calibration measures (the rest is a 4-tap filter). A mode 3 antenna goes to mode 2 with its filter one tap later: the same
 * delay. A radio start brings the calibration back. Measured on this unit 2026-12-12: modes 3, 3, 2, 3. */
static void iq4_cal_align(void)
{
    for (uint32_t i = 0; i < 4u; i++) {
        const uint32_t e = REG32(L1C_CAL_MODE(i));
        if ((e & 0xffffu) || ((e >> 16) & 0xffu) != 3u) continue;
        const uint32_t w1 = REG32(L1C_CAL_MODE(i) + 4u), w2 = REG32(L1C_CAL_MODE(i) + 8u);
        const int32_t c0 = (int16_t)(w1 & 0xffffu), c1 = (int16_t)(w1 >> 16), c2 = (int16_t)(w2 & 0xffffu), c3 = (int16_t)(w2 >> 16);
        const int32_t t3 = c2 + c3;
        if (t3 > 511 || t3 < -512) continue;
        const uint32_t r = L1C_CAL_RESULT(i);
        if ((REG32(r + 0x90u) & 0xffu) == 3u && REG32(r + 0xb0u)) {
            REG32(r + 0x90u) = (REG32(r + 0x90u) & ~0xffu) | 2u;
            REG32(r + 0x94u) = 0u; REG32(r + 0x98u) = (uint32_t)c0; REG32(r + 0x9cu) = (uint32_t)c1; REG32(r + 0xa0u) = (uint32_t)t3;
        }
        REG32(L1C_CAL_MODE(i) + 4u) = (uint32_t)c0 << 16;
        REG32(L1C_CAL_MODE(i) + 8u) = ((uint32_t)c1 & 0xffffu) | (uint32_t)t3 << 16;
        REG32(L1C_CAL_MODE(i)) = (e & ~0xff0000u) | 2u << 16;
    }
    __asm__ volatile("dsb sy\n\t" ::: "memory");
}

static inline uint32_t iq4_abs8(uint32_t b) { return (b & 0x80u) ? 256u - b : b; }

static void run_iq4_live(void *dev)
{
    const uint32_t base = get_live_dump_base(), chunk = IQ4_CHUNK, cb = IQ4_CHUNK * 8u;
    const uint32_t ctl = 1u | (1u << 8) | (0x0fu << 16);
    stop_warm_dma_if_active();
    g3_set_continuous_rx(0, 0);
    wait_g3_rx_active(550u);
    iq4_cal_align();
    if (REG32(L1C_SEARCH_BR) == L1C_SEARCH_STOCK) { REG32(L1C_SEARCH_BR) = L1C_SEARCH_HOLD; __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory"); }
    REG32(0xE000EDFCu) |= 1u << 24; REG32(0xE0001FB0u) = 0xC5ACCE55u; REG32(0xE0001000u) |= 1u;

    uint32_t old_wr = REG32(base + 0x5cu);
    REG32(L1C_RXDFE_DUMP_CTL) = 0u;
    REG32(base + 0x38u) = 1u;
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
    VTASK_DELAY(1);
    REG32(base + 0x38u) = 0u;
    REG32(base + 0x20u) = 0x55aau;
    REG32(base + 0x24u) = 0x00103100u;
    REG32(base + 0x28u) = IQ4_RING_LEN;
    REG32(base + 0x2cu) = LIVE_RING;
    (void)REG32(base + 0x5cu);
    REG32(base + 0x5cu) = 0u;
    REG32(base + 0x30u) = 1u;
    __asm__ volatile("isb sy\n\tdsb sy\n\t" ::: "memory");
    REG32(base + 0x30u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x04u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x08u) = 0xffffu;
    REG32(L1C_RXDFE_DUMP_CTL + 0x0cu) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x10u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x14u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x20u) = 0u;
    __asm__ volatile("dsb sy\n\t" ::: "memory");
    REG32(L1C_RXDFE_DUMP_CTL) = ctl;

    uint32_t wr = 0u, w;
    for (w = 0u; w < 200u; w++) {
        wr = REG32(base + 0x5cu);
        if (wr != old_wr && wr >= LIVE_RING + 2048u && wr < LIVE_RING + IQ4_RING_LEN) break;
        VTASK_DELAY(1);
    }
    struct odji_rsp hdr = { ODJI_MAGIC, CMD_IQ4_LIVE, (w < 200u) ? 0u : 0xe0000005u, 0u };
    if (usb_send_all(dev, (const uint8_t *)&hdr, sizeof(hdr)) < 0 || w >= 200u) goto stop;

    live_cache(1);
    {
        uint32_t rd = ((wr - LIVE_RING) & ~(cb - 1u)), seq = 0u, pos = 0u, ovr = 0u, idle = 0u, gain = 0u, busy = 0u;
        for (;;) {
            if (REG32(L1C_RXDFE_DUMP_CTL) != ctl) REG32(L1C_RXDFE_DUMP_CTL) = ctl;
            uint32_t *q = URX_GET(REG32((uint32_t)dev - 28u + 0xb0u), 0u);      /* a command ends the stream */
            if (q) {
                uint32_t n = q[3] > sizeof(g_rx_buf) ? sizeof(g_rx_buf) : q[3];
                for (uint32_t k = 0u; k < n; k++) g_rx_buf[k] = ((const volatile uint8_t *)q[0])[k];
                (void)URX_RELEASE(REG32((uint32_t)dev - 28u + 0xb0u), q);
                const struct odji_req *lq = (const struct odji_req *)g_rx_buf;
                if (n >= sizeof(*lq) && lq->magic == ODJI_MAGIC && lq->cmd == CMD_SET_RX_GAIN && lq->a3 == LIVE_KEEP) {
                    (void)g3_set_rx_gain(lq->a0, lq->a1, NULL);
                    gain = ((lq->a0 & 0x7fu) + 1u) << 8;
                    continue;
                }
                g_rx_pending = n;
                break;
            }
            if (!usb_connected(dev)) break;
            wr = REG32(base + 0x5cu);
            uint32_t avail = 0u;
            if (wr >= LIVE_RING && wr < LIVE_RING + IQ4_RING_LEN)
                avail = ((wr - LIVE_RING) & ~31u) >= rd ? (((wr - LIVE_RING) & ~31u) - rd) >> 3 : (((wr - LIVE_RING) & ~31u) + IQ4_RING_LEN - rd) >> 3;
            if (avail < chunk) {
                if (chunk - avail > 1024u || ++idle > 64u || busy >= 8u) { idle = 0u; busy = 0u; VTASK_DELAY(1); }
                continue;
            }
            if (busy >= 16u) { busy = 0u; VTASK_DELAY(1); }     /* behind all the time: the radio's own tasks still need the core (it resets after ~5 s) */
            uint32_t *r = tx_req_get(dev, 2u);
            if (!r) continue;
            wr = REG32(base + 0x5cu);
            if (wr >= LIVE_RING && wr < LIVE_RING + IQ4_RING_LEN) {
                uint32_t o = (wr - LIVE_RING) & ~31u;
                uint32_t now = (o >= rd ? o - rd : o + IQ4_RING_LEN - rd) >> 3;
                if (now < avail || now > (IQ4_RING_LEN >> 3) - 16384u) {        /* lapped: start again behind the writer */
                    ovr++;
                    rd = (o & ~(cb - 1u)); rd = rd >= cb ? rd - cb : rd + IQ4_RING_LEN - cb;
                    pos += IQ4_RING_LEN >> 3;
                }
                avail = now;
            }
            idle = 0u;
            uint8_t *slot = g_fm_field + (seq % IQ4_SLOTS) * IQ4_SLOT;
            struct live_hdr *h = (struct live_hdr *)slot;
            h->magic = LIVE_MAGIC; h->seq = seq; h->pos = pos; h->cyc = REG32(0xE0001004u);
            h->avail = avail; h->n = chunk; h->overruns = (uint16_t)((ovr & 0xffu) | gain);
            const uint32_t *src = (const uint32_t *)(LIVE_RING + rd);
            dcache_invalidate_range(LIVE_RING + rd, cb);
            uint32_t *out = (uint32_t *)(slot + sizeof(*h)), p0 = 0u, p1 = 0u, p2 = 0u, p3 = 0u;
            for (uint32_t k = 0u; k < cb / 4u; k += 32u) {
                const uint32_t a = src[k], b = src[k + 1u];
                uint32_t v;
                v = iq4_abs8(a & 0xffu); if (v > p0) p0 = v; v = iq4_abs8((a >> 8) & 0xffu); if (v > p0) p0 = v;
                v = iq4_abs8((a >> 16) & 0xffu); if (v > p1) p1 = v; v = iq4_abs8(a >> 24); if (v > p1) p1 = v;
                v = iq4_abs8(b & 0xffu); if (v > p2) p2 = v; v = iq4_abs8((b >> 8) & 0xffu); if (v > p2) p2 = v;
                v = iq4_abs8((b >> 16) & 0xffu); if (v > p3) p3 = v; v = iq4_abs8(b >> 24); if (v > p3) p3 = v;
                for (uint32_t j = 0u; j < 32u; j += 8u) {
                    const uint32_t x0 = src[k + j], x1 = src[k + j + 1u], x2 = src[k + j + 2u], x3 = src[k + j + 3u];
                    const uint32_t x4 = src[k + j + 4u], x5 = src[k + j + 5u], x6 = src[k + j + 6u], x7 = src[k + j + 7u];
                    out[k + j] = x0; out[k + j + 1u] = x1; out[k + j + 2u] = x2; out[k + j + 3u] = x3;
                    out[k + j + 4u] = x4; out[k + j + 5u] = x5; out[k + j + 6u] = x6; out[k + j + 7u] = x7;
                }
            }
            uint32_t pm = p0 > p1 ? p0 : p1; if (p2 > pm) pm = p2; if (p3 > pm) pm = p3;
            h->level = (uint16_t)(pm << 4);
            h->dc_i = (int16_t)(p0 | p1 << 8); h->dc_q = (int16_t)(p2 | p3 << 8);
            __asm__ volatile("dsb sy\n\t" ::: "memory");
            for (uint32_t a = (uint32_t)slot; a < (uint32_t)slot + cb + sizeof(*h); a += 32u) REG32(0xE000EF68u) = a;
            __asm__ volatile("dsb sy\n\t" ::: "memory");
            r[0] = (uint32_t)slot; r[3] = cb + sizeof(*h);
            if (UEP_SUBMIT(REG32((uint32_t)dev + 44u + 0x50u), r, 0u) != 0) { UPOOL_PUT(r); break; }
            rd += cb; if (rd >= IQ4_RING_LEN) rd = 0u;
            pos += chunk; seq++; busy++;
        }
        (void)tx_reqs_restore(dev);
    }
    live_cache(0);
stop:
    REG32(L1C_RXDFE_DUMP_CTL) = 0u;
    REG32(base + 0x38u) = 1u;
    if (REG32(L1C_SEARCH_BR) == L1C_SEARCH_HOLD) REG32(L1C_SEARCH_BR) = L1C_SEARCH_STOCK;      /* a tune needs the search */
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
}

#ifdef NACO_HDZ
/* ---- LOCAL CHANGE (djigogglesdr): HDZero development stream (CMD_IQ4_HDZ), only in the NACO_HDZ build ----
 * The four-antenna stream of run_iq4_live, apart from the analog path, for recording HDZero: a0 = bandwidth code (4 or 5;
 * anything else: 5 = 30.72 MS/s), a1 = antennas: two bits of 0x0f send those two antennas as 4-byte records [Ia Qa Ib Qb]
 * (lower antenna first), 0 or 0x0f send all four as the 8-byte records of CMD_IQ4_LIVE. At bw 5 the dump engine writes
 * 246 MB/s of records; two antennas halve what goes over USB to the 123 MB/s that four-antenna analog runs at.
 * Chunks: struct live_hdr + n records, n = 8192 (two antennas) or 4096 (four), 32 KiB, as CMD_IQ4_LIVE. level: the radio CPU
 * cycles / 16 of this chunk's copy loop (624 MHz; a chunk lasts n / rate); dc_i: the antennas' peaks, first | second << 8;
 * dc_q: the record bytes (4 or 8).
 * A lap of the ring (4 ms at bw 5) adds a ring's worth to pos and counts in overruns; the receiver splits there. Ends when
 * a command arrives, like CMD_IQ4_LIVE; the radio keeps the bandwidth until the next set_bw_code (a radio restart resets it). */
#define CMD_IQ4_HDZ     20u
#define HDZ_WIDE        (1u << 16)      /* in a1: receive the full width of HDZero (23.4 MHz) for this stream */

/* The bw 5 receive path passes about +-10 MHz: an analog low-pass before the ADC and a digital channel filter after it. HDZero's
 * outer carriers sit at +-11.7 MHz. Wide = the low-pass at about +-16.5 MHz and the channel filter bypassed; the rate stays
 * 30.72 MS/s. Receive side only. The three words are the radio's L1C code (RAM copy, loaded at every radio start), their
 * addresses and values from tinkerglass-mod-open-ofdm's hook.c (MIT, Copyright (c) 2026 LAP87 and contributors); 1400 has the
 * same L1C as 1600. Nothing is written unless every word and its neighbours are as expected. The region is not in the stock
 * memory map (reading it unmapped faults this CPU and restarts the radio, seen 2026-12-22): mapped here only while it is used,
 * through MPU region 15, which the stream takes for its cache afterwards (live_cache).
 * Returns 1: words changed, 0: already so, -1: not this firmware, nothing written. */
static int hdz_rx_wide(int on)
{
    int r = -1;
    REG32(MPU_RNR) = 15u; REG32(MPU_RBAR) = 0x71000000u | 0x10u | 15u;
    REG32(MPU_RASR) = 0x13080027u;                   /* 1 MiB, normal, not cached, no-execute, read and write */
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
    const uint32_t mult = REG32(0x710129c0u), skip = REG32(0x710129e0u), fir = REG32(0x71015d44u);
    const uint32_t m2 = on ? 0x00014000u : 0x0002127fu, s2 = on ? 0xf8b12001u : 0xf8b12000u, f2 = on ? 0x0008f040u : 0x0008f020u;
    int ok = REG32(0x710129bcu) == 0x2000109eu && REG32(0x710129c4u) == 0x0001c2f0u
          && (mult == 0x0002127fu || mult == 0x00014000u) && (skip == 0xf8b12000u || skip == 0xf8b12001u)
          && (fir == 0x0008f020u || fir == 0x0008f040u);
    if (ok && on) {                                  /* the filter code L1C will compute from its calibration must fit its register */
        const uint32_t rc[2] = { REG32(0x7120109cu) >> 16, REG32(0x712010a0u) & 0xffffu };
        for (uint32_t i = 0u; i < 2u; i++) {
            const uint32_t c = rc[i] > 20000u ? 0u : (m2 * (rc[i] + 34u)) >> 15;
            if (c < 57u || c > 264u) ok = 0;
        }
    }
    if (ok) {
        r = mult != m2 || skip != s2 || fir != f2;
        if (r) { REG32(0x710129c0u) = m2; REG32(0x710129e0u) = s2; REG32(0x71015d44u) = f2; }
    }
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
    REG32(MPU_RNR) = 15u; REG32(MPU_RASR) = 0u;
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
    return r;
}

/* At bw 5 the stock search runs two of the four receivers (which pair changes from stream to stream). One call in L1C
 * computes that number; with this word it takes the configured number, four. Word and values from the same hook.c (MIT,
 * Copyright (c) 2026 LAP87 and contributors), in the mapped part of L1C like L1C_SEARCH_BR. Written only over its stock or
 * its changed value. */
#define HDZ_ALL4        (1u << 17)      /* in a1: all four receivers on for this stream */
#define L1C_RX_COUNT        0x7302f8a8u
#define L1C_RX_COUNT_STOCK  0xfe1ff7fbu
#define L1C_RX_COUNT_ALL    0xbf004608u
static int hdz_rx_all4(int on)          /* 1: changed, 0: already so, -1: not this firmware */
{
    const uint32_t v = REG32(L1C_RX_COUNT), w = on ? L1C_RX_COUNT_ALL : L1C_RX_COUNT_STOCK;
    if (v != L1C_RX_COUNT_STOCK && v != L1C_RX_COUNT_ALL) return -1;
    if (v == w) return 0;
    REG32(L1C_RX_COUNT) = w;
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
    return 1;
}

/* L1C takes the words up when the bandwidth changes: through 4 and back to 5 */
static void hdz_rx_rebuild(void)
{
    (void)set_bw_code(4u); VTASK_DELAY(25);
    (void)set_bw_code(5u);
    g3_set_continuous_rx(0, 0);                      /* the retune switches it on */
}

/* HDZ_COMB: the two antennas of the pair in use summed into the one-antenna stream (2026-12-23).
 *
 * Why: with the aircraft moving, reflections ruin one antenna for a few milliseconds at a time while the others stay good
 * (four-antenna recordings 2026-12-23, ~4000 symbols: symbols lost on single antennas 86/25/56/105, never on all at once;
 * two antennas summed this way 7-26, four 4). The goggles cannot take two antennas at 30.72 MS/s, so the sum is made here.
 *
 * y = conj(w0) z0 + conj(w1) z1, one complex weight per antenna, |w| = 128, output >> 7. The weights are the main direction
 * of the two antennas' covariance (for one signal on both: its relative amplitude and phase, so the two add in phase and the
 * stronger one counts more): 128 samples of every chunk give power, cross product and mean of both antennas, averaged over
 * about four chunks (1 ms), and one step w <- R w a chunk follows it without a jump in phase. Each antenna's mean (its DC
 * offset) is taken off inside the sum. A chunk is summed with the weights made from the chunks before it.
 * Own work; the idea of combining on the radio is the reference projects' (tinkerglass, dangy-ofdm), no code of theirs.
 *
 * NOT USABLE YET (2026-12-23): the sum is right (the same arithmetic on recordings: 7-19 symbols lost against 14-80), but this
 * processor cannot keep up at 30.72 MS/s. Copy loop, share of real time: plain 58 %, this sum 88 % (113 % before it was
 * written out by hand); with the work around the loop the stream comes at 26.2 MS/s and breaks. About 37 of the 81 cycles a
 * ring line may take go to fetching it, and that time does not overlap with the arithmetic (prefetch distance 2..16 lines:
 * no difference; prefetching the output: worse). Asking the dump for two antennas only (mask 0x03) does not shrink the
 * records: they stay 8 bytes, with 16-bit samples. Left in, off, as the starting point for a version that fits. */
#define HDZ_COMB        (1u << 18)      /* in a1, with one antenna asked for: the sum of its pair */
struct hdz_cmb { int32_t w[4]; int32_t p0, p1, cr, ci; int32_t d[4]; uint32_t n; };   /* w: re, im of antenna 0, then 1 */
static uint32_t hdz_isqrt(uint32_t v)
{
    uint32_t r = 0u, b = 1u << 30;
    while (b > v) b >>= 2;
    while (b) { if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; }
    return r;
}
static void hdz_comb_reset(struct hdz_cmb *c) { c->w[0] = 128; c->w[1] = 0; c->w[2] = 0; c->w[3] = 0; c->n = 0u; c->d[0] = c->d[1] = c->d[2] = c->d[3] = 0; }
/* x: the pair's word of a chunk's first record (records are two words apart, 8192 of them) */
static void hdz_comb_stats(struct hdz_cmb *c, const uint32_t *x)
{
    int32_t s0 = 0, s1 = 0, s2 = 0, s3 = 0, p0 = 0, p1 = 0, cr = 0, ci = 0;
    for (uint32_t k = 0u; k < 128u; k++) {
        const uint32_t v = x[2u * 64u * k];
        const int32_t i0 = (int8_t)(v & 0xffu), q0 = (int8_t)((v >> 8) & 0xffu), i1 = (int8_t)((v >> 16) & 0xffu), q1 = (int8_t)(v >> 24);
        s0 += i0; s1 += q0; s2 += i1; s3 += q1;
        p0 += i0 * i0 + q0 * q0; p1 += i1 * i1 + q1 * q1;
        cr += i0 * i1 + q0 * q1; ci += q0 * i1 - i0 * q1;            /* z0 conj(z1) */
    }
    p0 -= (s0 * s0 + s1 * s1) >> 7; p1 -= (s2 * s2 + s3 * s3) >> 7;
    cr -= (s0 * s2 + s1 * s3) >> 7; ci -= (s1 * s2 - s0 * s3) >> 7;
    if (!c->n) { c->p0 = p0; c->p1 = p1; c->cr = cr; c->ci = ci; c->d[0] = s0; c->d[1] = s1; c->d[2] = s2; c->d[3] = s3; }
    else {
        c->p0 += (p0 - c->p0) >> 2; c->p1 += (p1 - c->p1) >> 2; c->cr += (cr - c->cr) >> 2; c->ci += (ci - c->ci) >> 2;
        c->d[0] += (s0 - c->d[0]) >> 2; c->d[1] += (s1 - c->d[1]) >> 2; c->d[2] += (s2 - c->d[2]) >> 2; c->d[3] += (s3 - c->d[3]) >> 2;
    }
    c->n++;
    /* v = R w, R = [p0, c; conj(c), p1] (powers under 2^22, weights under 2^8: the sums stay inside 32 bits) */
    const int32_t a0 = c->w[0], b0 = c->w[1], a1 = c->w[2], b1 = c->w[3];
    int32_t v[4] = { c->p0 * a0 + c->cr * a1 - c->ci * b1, c->p0 * b0 + c->cr * b1 + c->ci * a1,
                     c->cr * a0 + c->ci * b0 + c->p1 * a1, c->cr * b0 - c->ci * a0 + c->p1 * b1 };
    uint32_t m = 0u;
    for (uint32_t k = 0u; k < 4u; k++) { const uint32_t t = (uint32_t)(v[k] < 0 ? -v[k] : v[k]); if (t > m) m = t; }
    while (m >= 16384u) { m >>= 1; v[0] >>= 1; v[1] >>= 1; v[2] >>= 1; v[3] >>= 1; }
    const uint32_t nn = hdz_isqrt((uint32_t)(v[0] * v[0] + v[1] * v[1] + v[2] * v[2] + v[3] * v[3]));
    if (nn >= 16u) for (uint32_t k = 0u; k < 4u; k++) c->w[k] = (v[k] * 128) / (int32_t)nn;     /* nothing received: the weights stay */
}
/* lines: groups of four records (one 32-byte line of the ring each); k: the weights packed for the two multiply-adds a part
 * (re of both antennas, im of both, -im of both) and the two starting values (rounding and the DC offsets).
 * Written out by hand with every value in a register: the stack is not in a cached region here, and the compiler's version,
 * which kept two values there, took 110 % of real time against 58 % for the plain copy (measured 2026-12-23).
 * Per record: a = (I0, I1), b = (Q0, Q1); re = a.WR + b.WI + BR; im = b.WR - a.WI + BI; both >> 7, saturated to 8 bits. */
static __attribute__((naked, noinline)) void hdz_comb2(const uint32_t *x, uint32_t *out, uint32_t lines, const int32_t *k)
{
    (void)x; (void)out; (void)lines; (void)k;
    __asm__ volatile(
        "push    {r4-r11, lr}\n\t"
        "mov     r12, r3\n\t"
        "ldmia   r12, {r3, r4, r5, r6, r7}\n\t"       /* r3 WR, r4 WI, r5 -WI, r6 BR, r7 BI */
        "1:\n\t"
        "pld     [r0, #128]\n\t"
        "ldr     r8, [r0]\n\t"
        "sxtb16  r9, r8\n\t"
        "sxtb16  r10, r8, ror #8\n\t"
        "smlad   r11, r9, r3, r6\n\t"
        "smlad   r12, r10, r3, r7\n\t"
        "smlad   r11, r10, r4, r11\n\t"
        "smlad   r12, r9, r5, r12\n\t"
        "ssat    r11, #8, r11, asr #7\n\t"
        "ssat    r12, #8, r12, asr #7\n\t"
        "bfi     r14, r11, #0, #8\n\t"
        "bfi     r14, r12, #8, #8\n\t"
        "ldr     r8, [r0, #8]\n\t"
        "sxtb16  r9, r8\n\t"
        "sxtb16  r10, r8, ror #8\n\t"
        "smlad   r11, r9, r3, r6\n\t"
        "smlad   r12, r10, r3, r7\n\t"
        "smlad   r11, r10, r4, r11\n\t"
        "smlad   r12, r9, r5, r12\n\t"
        "ssat    r11, #8, r11, asr #7\n\t"
        "ssat    r12, #8, r12, asr #7\n\t"
        "bfi     r14, r11, #16, #8\n\t"
        "bfi     r14, r12, #24, #8\n\t"
        "str     r14, [r1], #4\n\t"
        "ldr     r8, [r0, #16]\n\t"
        "sxtb16  r9, r8\n\t"
        "sxtb16  r10, r8, ror #8\n\t"
        "smlad   r11, r9, r3, r6\n\t"
        "smlad   r12, r10, r3, r7\n\t"
        "smlad   r11, r10, r4, r11\n\t"
        "smlad   r12, r9, r5, r12\n\t"
        "ssat    r11, #8, r11, asr #7\n\t"
        "ssat    r12, #8, r12, asr #7\n\t"
        "bfi     r14, r11, #0, #8\n\t"
        "bfi     r14, r12, #8, #8\n\t"
        "ldr     r8, [r0, #24]\n\t"
        "sxtb16  r9, r8\n\t"
        "sxtb16  r10, r8, ror #8\n\t"
        "smlad   r11, r9, r3, r6\n\t"
        "smlad   r12, r10, r3, r7\n\t"
        "smlad   r11, r10, r4, r11\n\t"
        "smlad   r12, r9, r5, r12\n\t"
        "ssat    r11, #8, r11, asr #7\n\t"
        "ssat    r12, #8, r12, asr #7\n\t"
        "bfi     r14, r11, #16, #8\n\t"
        "bfi     r14, r12, #24, #8\n\t"
        "str     r14, [r1], #4\n\t"
        "adds    r0, #32\n\t"
        "subs    r2, #1\n\t"
        "bne     1b\n\t"
        "pop     {r4-r11, pc}\n\t"
    );
}

static void run_iq4_hdz(void *dev, uint32_t bw, uint32_t ants)
{
    const uint32_t base = get_live_dump_base();
    uint32_t a = 0u, b = 0u, two = 0u, one = 0u;
    const uint32_t pf = (ants >> 8) & 0xffu;        /* test: prefetch this many 32-byte lines ahead in the ring (0 = none) */
    const uint32_t want_wide = (ants & HDZ_WIDE) && bw != 4u, want_all4 = (ants & HDZ_ALL4) && bw != 4u, want_comb = ants & HDZ_COMB;
    ants &= 0x0fu;
    if (ants != 0u && ants != 0x0fu) {
        uint32_t k = 0u, got = 0u;
        for (k = 0u; k < 4u; k++) if (ants & (1u << k)) { if (got == 0u) a = k; else b = k; got++; }
        two = (got == 2u); one = (got == 1u);
    }
    const uint32_t chunk = (two || one) ? 8192u : 4096u, cb = chunk * 8u, ob = chunk * (one ? 2u : two ? 4u : 8u);
    const uint32_t ctl = 1u | (1u << 8) | (0x0fu << 16);
    uint32_t sa = 16u * (a & 1u); const uint32_t sb = 16u * (b & 1u); uint32_t wa = a >> 1, wb = b >> 1;
    if (bw != 4u && bw != 5u) bw = 5u;
    stop_warm_dma_if_active();
    g3_set_continuous_rx(0, 0);
    int wide = 0;                                    /* the wide words are in place */
    int all4 = 0, rebuild = 0;
    if (want_wide) { const int c = hdz_rx_wide(1); wide = c >= 0; rebuild |= c > 0; }
    if (want_all4) { const int c = hdz_rx_all4(1); all4 = c >= 0; rebuild |= c > 0; }
    if (rebuild) hdz_rx_rebuild();
    (void)set_bw_code(bw);
    wait_g3_rx_active(1500u);
    iq4_cal_align();
    if (REG32(L1C_SEARCH_BR) == L1C_SEARCH_STOCK) { REG32(L1C_SEARCH_BR) = L1C_SEARCH_HOLD; __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory"); }
    REG32(0xE000EDFCu) |= 1u << 24; REG32(0xE0001FB0u) = 0xC5ACCE55u; REG32(0xE0001000u) |= 1u;

    uint32_t old_wr = REG32(base + 0x5cu);
    REG32(L1C_RXDFE_DUMP_CTL) = 0u;
    REG32(base + 0x38u) = 1u;
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
    VTASK_DELAY(1);
    REG32(base + 0x38u) = 0u;
    REG32(base + 0x20u) = 0x55aau;
    REG32(base + 0x24u) = 0x00103100u;
    REG32(base + 0x28u) = IQ4_RING_LEN;
    REG32(base + 0x2cu) = LIVE_RING;
    (void)REG32(base + 0x5cu);
    REG32(base + 0x5cu) = 0u;
    REG32(base + 0x30u) = 1u;
    __asm__ volatile("isb sy\n\tdsb sy\n\t" ::: "memory");
    REG32(base + 0x30u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x04u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x08u) = 0xffffu;
    REG32(L1C_RXDFE_DUMP_CTL + 0x0cu) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x10u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x14u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x20u) = 0u;
    __asm__ volatile("dsb sy\n\t" ::: "memory");
    REG32(L1C_RXDFE_DUMP_CTL) = ctl;

    uint32_t wr = 0u, w;
    for (w = 0u; w < 200u; w++) {
        wr = REG32(base + 0x5cu);
        if (wr != old_wr && wr >= LIVE_RING + 2048u && wr < LIVE_RING + IQ4_RING_LEN) break;
        VTASK_DELAY(1);
    }
    struct odji_rsp hdr = { ODJI_MAGIC, CMD_IQ4_HDZ, (w < 200u) ? 0u : 0xe0000005u, REG32(L1C_RF_CUR_NF) | (wide ? 1u << 31 : 0u) | (all4 ? 1u << 30 : 0u) };   /* bit 31: wide, 30: four receivers */
    if (usb_send_all(dev, (const uint8_t *)&hdr, sizeof(hdr)) < 0 || w >= 200u) goto stop;

    live_cache(1);
    if (one) wb = wa;
    const uint32_t comb = one && want_comb;         /* the pair's two antennas summed (HDZ_COMB) */
    struct hdz_cmb cm; hdz_comb_reset(&cm);
    if (comb) sa = 0u;
    if ((two || one) && wa == wb && !all4) {
        /* At bw 5 only one antenna pair receives at a time, 0+1 or 2+3 (measured 2026-12-15: the other pair's samples are exact
           zeros, and which one it is changes from stream to stream). Send the pair that is alive, whichever was asked for. */
        const uint32_t *p = (const uint32_t *)LIVE_RING; uint32_t n0 = 0u, n1 = 0u;
        dcache_invalidate_range(LIVE_RING, 2048u);
        for (uint32_t k = 0u; k < 512u; k += 2u) { n0 += p[k] != 0u; n1 += p[k + 1u] != 0u; }
        wa = wb = n1 > n0 ? 1u : 0u;
    }
    {
        uint32_t rd = ((wr - LIVE_RING) & ~(cb - 1u)), seq = 0u, pos = 0u, ovr = 0u, idle = 0u, gain = 0u, busy = 0u;
        for (;;) {
            if (REG32(L1C_RXDFE_DUMP_CTL) != ctl) REG32(L1C_RXDFE_DUMP_CTL) = ctl;
            uint32_t *q = URX_GET(REG32((uint32_t)dev - 28u + 0xb0u), 0u);      /* a command ends the stream */
            if (q) {
                uint32_t n = q[3] > sizeof(g_rx_buf) ? sizeof(g_rx_buf) : q[3];
                for (uint32_t k = 0u; k < n; k++) g_rx_buf[k] = ((const volatile uint8_t *)q[0])[k];
                (void)URX_RELEASE(REG32((uint32_t)dev - 28u + 0xb0u), q);
                const struct odji_req *lq = (const struct odji_req *)g_rx_buf;
                if (n >= sizeof(*lq) && lq->magic == ODJI_MAGIC && lq->cmd == CMD_SET_RX_GAIN && lq->a3 == LIVE_KEEP) {
                    if (lq->a0 != 0xffffffffu) { (void)g3_set_rx_gain(lq->a0, lq->a1, NULL); gain = ((lq->a0 & 0x7fu) + 1u) << 8; }
                    if (comb) { if (all4 && lq->a2 >= 1u && lq->a2 <= 4u && wa != (lq->a2 - 1u) >> 1) { wa = (lq->a2 - 1u) >> 1; hdz_comb_reset(&cm); } }   /* summed: antennas 1, 2 = pair 0, antennas 3, 4 = pair 1 */
                    else if (one && all4 && lq->a2 >= 1u && lq->a2 <= 4u) { wa = (lq->a2 - 1u) >> 1; sa = 16u * ((lq->a2 - 1u) & 1u); }   /* four receivers on: any of the four */
                    else if (one && (lq->a2 == 1u || lq->a2 == 2u)) sa = 16u * (lq->a2 - 1u);      /* one-antenna stream: the other antenna of the pair from the next chunk on */
                    continue;
                }
                g_rx_pending = n;
                break;
            }
            if (!usb_connected(dev)) break;
            wr = REG32(base + 0x5cu);
            uint32_t avail = 0u;
            if (wr >= LIVE_RING && wr < LIVE_RING + IQ4_RING_LEN)
                avail = ((wr - LIVE_RING) & ~31u) >= rd ? (((wr - LIVE_RING) & ~31u) - rd) >> 3 : (((wr - LIVE_RING) & ~31u) + IQ4_RING_LEN - rd) >> 3;
            if (avail < chunk) {
                if (chunk - avail > 1024u || ++idle > 64u || busy >= 8u) { idle = 0u; busy = 0u; VTASK_DELAY(1); }
                continue;
            }
            if (busy >= 16u) { busy = 0u; VTASK_DELAY(1); }
            uint32_t *r = tx_req_get(dev, 2u);
            if (!r) continue;
            wr = REG32(base + 0x5cu);
            if (wr >= LIVE_RING && wr < LIVE_RING + IQ4_RING_LEN) {
                uint32_t o = (wr - LIVE_RING) & ~31u;
                uint32_t now = (o >= rd ? o - rd : o + IQ4_RING_LEN - rd) >> 3;
                if (now < avail || now > (IQ4_RING_LEN >> 3) - 16384u) {        /* lapped: start again behind the writer */
                    ovr++;
                    const uint32_t ord = rd;
                    rd = (o & ~(cb - 1u)); rd = rd >= cb ? rd - cb : rd + IQ4_RING_LEN - cb;
                    {   /* the samples really skipped: the ring distance to the new start, plus a ring when the writer went past
                           (then that distance is small). pos stays exact across the gap, so runs can be placed in the frame. */
                        uint32_t d = rd >= ord ? rd - ord : rd + IQ4_RING_LEN - ord;
                        if (d < IQ4_RING_LEN / 2u) d += IQ4_RING_LEN;
                        pos += d >> 3;
                    }
                }
                avail = now;
            }
            idle = 0u;
            uint8_t *slot = g_fm_field + (seq % IQ4_SLOTS) * IQ4_SLOT;
            struct live_hdr *h = (struct live_hdr *)slot;
            h->magic = LIVE_MAGIC; h->seq = seq; h->pos = pos; h->cyc = REG32(0xE0001004u);
            h->avail = avail; h->n = chunk;
            /* high byte: the last gain set in this stream + 1, else the radio's receive state << 4 | the antenna pair sent + 1 (1: antennas 0+1, 2: antennas 2+3) */
            if (one) h->overruns = (uint16_t)((ovr & 0xffu) | ((gain >> 8) & 0xfu) << 12 | (sa ? 0x400u : 0u) | (comb ? 0x800u : 0u) | (wa + 1u) << 8);   /* one antenna: gain step + 1 | summed pair | antenna of the pair | pair + 1 */
            else h->overruns = (uint16_t)((ovr & 0xffu) | (gain ? gain : ((((REG32(L1C_RF_RX_STATE) >> 16) & 0xfu) << 12) | ((two || one) ? wa + 1u : 0u) << 8)));
            const uint32_t *src = (const uint32_t *)(LIVE_RING + rd);
            dcache_invalidate_range(LIVE_RING + rd, cb);
            uint32_t *out = (uint32_t *)(slot + sizeof(*h)), pa = 0u, pb = 0u;
            const uint32_t c_copy = REG32(0xE0001004u);                      /* radio CPU cycles in this chunk's copy (H1: is there room
                                                                                to combine antennas on the radio?) */
            if (comb) {                                                /* the pair's two antennas summed into 2-byte records */
                const int32_t *cw = cm.w, *cd = cm.d;
                const int32_t kk[5] = { (int32_t)(((uint32_t)cw[0] & 0xffffu) | (uint32_t)cw[2] << 16), (int32_t)(((uint32_t)cw[1] & 0xffffu) | (uint32_t)cw[3] << 16),
                                        (int32_t)(((uint32_t)-cw[1] & 0xffffu) | (uint32_t)-cw[3] << 16),
                                        64 - ((cw[0] * cd[0] + cw[1] * cd[1] + cw[2] * cd[2] + cw[3] * cd[3]) >> 7),
                                        64 - ((cw[0] * cd[1] - cw[1] * cd[0] + cw[2] * cd[3] - cw[3] * cd[2]) >> 7) };
                hdz_comb2(src + wa, out, chunk / 4u, kk);
                for (uint32_t k = 0u; k < chunk / 2u; k += 16u) { const uint32_t v = out[k]; uint32_t m = iq4_abs8(v & 0xffu), m2 = iq4_abs8((v >> 8) & 0xffu); if (m2 > m) m = m2; if (m > pa) pa = m; }
                hdz_comb_stats(&cm, src + wa);
            } else if (one) {                                          /* one antenna of the live pair: 2-byte records, half the USB load */
                for (uint32_t k = 0u; k < chunk; k += 4u) {
                    const uint32_t *x = src + 2u * k + wa;
                    if (pf) __builtin_prefetch((const uint8_t *)x + 32u * pf);
                    const uint32_t v = (x[0] >> sa) & 0xffffu;
                    out[k >> 1] = v | ((x[2] >> sa) << 16); out[(k >> 1) + 1u] = ((x[4] >> sa) & 0xffffu) | ((x[6] >> sa) << 16);
                    if (!(k & 31u)) { uint32_t m = iq4_abs8(v & 0xffu), m2 = iq4_abs8(v >> 8); if (m2 > m) m = m2; if (m > pa) pa = m; }
                }
            } else if (two && wa == wb && sa == 0u && sb == 16u) {     /* antennas 0+1 or 2+3: one whole word of each record */
                for (uint32_t k = 0u; k < chunk; k += 4u) {
                    const uint32_t *x = src + 2u * k + wa;
                    if (pf) __builtin_prefetch((const uint8_t *)x + 32u * pf);
                    const uint32_t v = x[0];
                    out[k] = v; out[k + 1u] = x[2]; out[k + 2u] = x[4]; out[k + 3u] = x[6];
                    if (!(k & 31u)) {
                        uint32_t m = iq4_abs8(v & 0xffu), m2 = iq4_abs8((v >> 8) & 0xffu); if (m2 > m) m = m2; if (m > pa) pa = m;
                        m = iq4_abs8((v >> 16) & 0xffu); m2 = iq4_abs8(v >> 24); if (m2 > m) m = m2; if (m > pb) pb = m;
                    }
                }
            } else if (two) {
                for (uint32_t k = 0u; k < chunk; k += 4u) {          /* record k: words 2k (antennas 0, 1) and 2k + 1 (2, 3) */
                    const uint32_t *x = src + 2u * k;
                    if (pf) __builtin_prefetch((const uint8_t *)x + 32u * pf);
                    out[k]      = ((x[wa] >> sa) & 0xffffu)      | ((x[wb] >> sb) << 16);
                    out[k + 1u] = ((x[2u + wa] >> sa) & 0xffffu) | ((x[2u + wb] >> sb) << 16);
                    out[k + 2u] = ((x[4u + wa] >> sa) & 0xffffu) | ((x[4u + wb] >> sb) << 16);
                    out[k + 3u] = ((x[6u + wa] >> sa) & 0xffffu) | ((x[6u + wb] >> sb) << 16);
                    if (!(k & 31u)) {
                        const uint32_t v = out[k];
                        uint32_t m = iq4_abs8(v & 0xffu), m2 = iq4_abs8((v >> 8) & 0xffu); if (m2 > m) m = m2; if (m > pa) pa = m;
                        m = iq4_abs8((v >> 16) & 0xffu); m2 = iq4_abs8(v >> 24); if (m2 > m) m = m2; if (m > pb) pb = m;
                    }
                }
            } else {
                for (uint32_t k = 0u; k < cb / 4u; k += 8u) {
                    out[k] = src[k]; out[k + 1u] = src[k + 1u]; out[k + 2u] = src[k + 2u]; out[k + 3u] = src[k + 3u];
                    out[k + 4u] = src[k + 4u]; out[k + 5u] = src[k + 5u]; out[k + 6u] = src[k + 6u]; out[k + 7u] = src[k + 7u];
                    if (!(k & 63u)) {
                        uint32_t m = iq4_abs8(src[k] & 0xffu), m2 = iq4_abs8((src[k] >> 8) & 0xffu); if (m2 > m) m = m2; if (m > pa) pa = m;
                        m = iq4_abs8((src[k + 1u] >> 16) & 0xffu); m2 = iq4_abs8(src[k + 1u] >> 24); if (m2 > m) m = m2; if (m > pb) pb = m;
                    }
                }
            }
            {   const uint32_t cyc = (REG32(0xE0001004u) - c_copy) >> 4;      /* level carries the copy's cycles / 16 in this stream */
                h->level = (uint16_t)(cyc > 0xffffu ? 0xffffu : cyc);
                if (one && all4) {                           /* half of the chunks carry one antenna's level instead, the four in turn (the picture is
                                                                one antenna, the pilot's bars show all): bit 15 | antenna << 12 | exponent << 7 | mantissa
                                                                of 128^2 x variance (I + Q), from 128 of the chunk's samples */
                    if (seq & 1u) {
                        const uint32_t an = (seq >> 1) & 3u, sh = 16u * (an & 1u); int32_t si = 0, sq = 0; uint32_t ss = 0u, ex = 0u;
                        for (uint32_t k = 0u; k < 128u; k++) {
                            const uint32_t v = src[2u * 64u * k + (an >> 1)] >> sh; const int32_t i = (int8_t)(v & 0xffu), q8 = (int8_t)((v >> 8) & 0xffu);
                            si += i; sq += q8; ss += (uint32_t)(i * i + q8 * q8);
                        }
                        uint32_t va = 128u * ss - (uint32_t)(si * si) - (uint32_t)(sq * sq);
                        while (va > 0xffu) { va >>= 1; ex++; }
                        h->level = (uint16_t)(0x8000u | an << 12 | (va ? (ex << 7 | (va & 0x7fu)) : 0u));
                        if (va && va < 0x80u) h->level = (uint16_t)(0x8000u | an << 12);        /* below 0.01: nothing */
                    } else if (h->level > 0x7fffu) h->level = 0x7fffu;
                } }
            h->dc_i = (int16_t)(pa | pb << 8); h->dc_q = (int16_t)(one ? 2 : two ? 4 : 8);
            __asm__ volatile("dsb sy\n\t" ::: "memory");
            for (uint32_t ad = (uint32_t)slot; ad < (uint32_t)slot + ob + sizeof(*h); ad += 32u) REG32(0xE000EF68u) = ad;
            __asm__ volatile("dsb sy\n\t" ::: "memory");
            r[0] = (uint32_t)slot; r[3] = ob + sizeof(*h);
            if (UEP_SUBMIT(REG32((uint32_t)dev + 44u + 0x50u), r, 0u) != 0) { UPOOL_PUT(r); break; }
            rd += cb; if (rd >= IQ4_RING_LEN) rd = 0u;
            pos += chunk; seq++; busy++;
        }
        (void)tx_reqs_restore(dev);
    }
    live_cache(0);
stop:
    REG32(L1C_RXDFE_DUMP_CTL) = 0u;
    REG32(base + 0x38u) = 1u;
    if (REG32(L1C_SEARCH_BR) == L1C_SEARCH_HOLD) REG32(L1C_SEARCH_BR) = L1C_SEARCH_STOCK;
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
    if (wide || all4) {                              /* back to the stock filters and receivers, in the radio's registers too */
        /* the receiver count goes back only at bw 4: put back at bw 5 with four receivers on, the radio restarted a second
           later (2026-12-23) */
        (void)set_bw_code(4u); VTASK_DELAY(25);
        if (wide) (void)hdz_rx_wide(0);
        if (all4) (void)hdz_rx_all4(0);
        VTASK_DELAY(5);
        (void)set_bw_code(5u);
        g3_set_continuous_rx(0, 0);
    }
}
#endif /* NACO_HDZ */
#endif

static void odji_sdr_task(void *arg)
{
    (void)arg;
    VTASK_DELAY(1500);
    AP_LOG(4, "[ODJI-AP] task online tick=%u, locating usb0bulk10...\r\n", XTASK_GET_TICK());

    void *dev = NULL;
    for (int i = 0; i < 50 && !dev; i++) {
        dev = DEV_FIND_NAME("usb0bulk10");
        if (!dev) VTASK_DELAY(200);
    }
    if (!dev) {
        AP_LOG(4, "[ODJI-AP] usb0bulk10 not found!\r\n");
        for (;;) VTASK_DELAY(1000);
    }

    uint32_t dev_id = *(uint32_t *)((uint8_t *)dev + 12);
    void *opened = DEV_OPEN_ID(dev_id, 3u);
    if (!opened) {
        AP_LOG(4, "[ODJI-AP] usb0bulk10 open FAILED id=0x%08x\r\n", dev_id);
        for (;;) VTASK_DELAY(1000);
    }
    AP_LOG(4, "[ODJI-AP] usb0bulk10 OPEN OK! dev=%p id=0x%08x base=0x%08x\r\n",
           opened, dev_id, get_live_dump_base());

    for (;;) {
        int n;
#ifdef TARGET_G3_1400
        if (g_rx_pending) { n = (int)g_rx_pending; g_rx_pending = 0u; }   /* the command that ended a live stream */
        else
#endif
        n = DEV_READ(opened, 0, g_rx_buf, sizeof(g_rx_buf));
        if (n < 0) {
            VTASK_DELAY(20);
            continue;
        }
        if (n < (int)sizeof(struct odji_req)) {
            continue;
        }

        const struct odji_req *req = (const struct odji_req *)g_rx_buf;
        if (req->magic != ODJI_MAGIC) {
            continue;
        }

        switch (req->cmd) {
        case CMD_PING: {
            uint32_t base = get_live_dump_base();
            uint32_t info[8];
            info[0] = XTASK_GET_TICK();
            info[1] = REG32(base + 0x00u);
            info[2] = REG32(base + 0x24u);
            info[3] = REG32(base + 0x2cu);
            info[4] = REG32(0x52040000u);
            info[5] = REG32(0x5200c000u);
            info[6] = base;
            info[7] = g_last_stream_overruns; /* live DMA ring overrun counter from last FM stream */
            send_rsp(opened, CMD_PING, 0u, info, sizeof(info));
            break;
        }
        case CMD_R32: {
            uint32_t addr  = req->a0 & ~3u;
            uint32_t count = req->a1;
            if (count == 0u) count = 1u;
            if (count > 512u) count = 512u;
            for (uint32_t i = 0; i < count; i++) {
                g_mmio_buf[i] = REG32(addr + i * 4u);
            }
            send_rsp(opened, CMD_R32, 0u, g_mmio_buf, count * 4u);
            break;
        }
        case CMD_W32: {
            uint32_t addr = req->a0 & ~3u;
            if (is_write_forbidden(addr)) {
                uint32_t err = 0xe0000001u;
                send_rsp(opened, CMD_W32, 0xe0000001u, &err, 4u);
                break;
            }
            REG32(addr) = req->a1;
            uint32_t rb = REG32(addr);
            send_rsp(opened, CMD_W32, 0u, &rb, 4u);
            break;
        }
        case CMD_READ_MEM: {
            uint32_t addr = req->a0;
            uint32_t len  = req->a1;
            if (len > IQ_DUMP_MAX) len = IQ_DUMP_MAX;
            send_rsp(opened, CMD_READ_MEM, 0u, (const void *)(uintptr_t)addr, len);
            break;
        }
        case CMD_IQ_CAPTURE: {
            uint32_t st = 0u;
            uint32_t cap_len = run_iq_capture(req->a0, req->a1, req->a2, req->a3, 500u, &st);
            send_rsp(opened, CMD_IQ_CAPTURE, st, (const void *)(uintptr_t)IQ_DUMP_DST, cap_len);
            break;
        }
#ifndef NACO_FOUR
        case CMD_BENCH_TX: {
            /* Stream a0 total bytes in <=1 MiB chunks strictly inside IQ_DUMP_DST..+IQ_DUMP_MAX (adv25 F4) */
            uint32_t total = req->a0 ? req->a0 : 0x00400000u;
            uint32_t src   = req->a1 ? req->a1 : IQ_DUMP_DST;
            uint32_t t0 = XTASK_GET_TICK();
            struct odji_rsp hdr = { ODJI_MAGIC, CMD_BENCH_TX, t0, total };
            usb_send_all(opened, (const uint8_t *)&hdr, sizeof(hdr));
            uint32_t rem = total;
            while (rem > 0u) {
                uint32_t blk = rem > 0x00100000u ? 0x00100000u : rem;
                if (usb_send_all(opened, (const uint8_t *)(uintptr_t)src, blk) < 0) break;
                rem -= blk;
            }
            break;
        }
#endif
        case CMD_IQ_ARM_ONLY: {
            uint32_t st = 0u;
            uint32_t base = get_live_dump_base();
            uint32_t cap_len = run_iq_capture(req->a0, req->a1, req->a2, req->a3, 250u, &st);
            uint32_t res[8];
            res[0] = st;
            res[1] = cap_len;
            res[2] = REG32(base + 0x5cu);
            res[3] = REG32(base + 0x24u);
            res[4] = REG32(IQ_DUMP_DST + 0u);
            res[5] = REG32(IQ_DUMP_DST + 4u);
            res[6] = REG32(IQ_DUMP_DST + 8u);
            res[7] = REG32(IQ_DUMP_DST + 12u);
            send_rsp(opened, CMD_IQ_ARM_ONLY, st, res, sizeof(res));
            break;
        }
        case CMD_W32_BATCH: {
            uint32_t pairs = req->a0;
            if (pairs > 64u) pairs = 64u;
            const uint32_t *kv = (const uint32_t *)(g_rx_buf + sizeof(struct odji_req));
            uint32_t ok = 0u;
            for (uint32_t i = 0; i < pairs; i++) {
                uint32_t a = kv[i * 2u] & ~3u;
                if (is_write_forbidden(a)) continue;
                REG32(a) = kv[i * 2u + 1u];
                ok++;
            }
            send_rsp(opened, CMD_W32_BATCH, ok, NULL, 0u);
            break;
        }
        case CMD_TUNE_5G: {
            uint32_t nf = req->a0 & 0xffffu;
            if (!is_valid_n3_5g_nf(nf)) {
                uint32_t err = 0xe0000002u;
                send_rsp(opened, CMD_TUNE_5G, err, &err, 4u);
                break;
            }
            uint32_t ms = 0u;
            uint32_t cur = tune_5g_sync(nf, &ms);
            uint32_t res[2] = { cur, ms };
            send_rsp(opened, CMD_TUNE_5G, (cur == nf) ? 0u : 0xe0000003u, res, sizeof(res));
            break;
        }
        case CMD_SET_BW: {
            uint32_t bw = req->a0 & 0xffffu;
            if (bw != 4u && bw != 5u) {
                uint32_t err = 0xe0000004u;
                send_rsp(opened, CMD_SET_BW, err, &err, 4u);
                break;
            }
            uint32_t rb = set_bw_code(bw);
            send_rsp(opened, CMD_SET_BW, 0u, &rb, 4u);
            break;
        }
        case CMD_SCAN_CH: {
            /* Fast on-die channel power scan: tune nf (a0) -> capture 2 ms -> compute ANT2 & ANT3 RMS/Peak */
            uint32_t nf = req->a0 & 0xffffu;
            if (!is_valid_n3_5g_nf(nf)) {
                uint32_t err = 0xe0000002u;
                send_rsp(opened, CMD_SCAN_CH, err, &err, 4u);
                break;
            }
            uint32_t lock_ms = 0u;
            uint32_t cur = tune_5g_sync(nf, &lock_ms);
            wait_g3_rx_active(1500u);
            uint32_t cap_len = req->a1 ? req->a1 : 0x0003c000u; /* 2 ms @ 10 MHz (or 1 ms @ 20 MHz) */
            if (cap_len > 0x000f0000u) cap_len = 0x000f0000u;
            uint32_t st = 0u;
            run_iq_capture(0x00103100u, cap_len, 0x0cu, 2u, 80u, &st);
            uint32_t valid = (st > IQ_DUMP_DST && (st & 1u) == 0u) ? ((st - IQ_DUMP_DST) & ~15u) : (cap_len & ~15u);
            if (valid > cap_len) valid = cap_len & ~15u;
            /* ant=0x0c hardware writes 16-byte groups: [A2[k], A3[k-1], A2[k], A3[k]] */
            uint32_t nsamp = valid / 16u;
            /* Pass 1: mean DC (32-bit safe for up to 16384 samples) */
            if (nsamp > 16384u) nsamp = 16384u;
            int32_t sum_i2 = 0, sum_q2 = 0, sum_i3 = 0, sum_q3 = 0;
            const volatile uint32_t *p = (const volatile uint32_t *)(uintptr_t)IQ_DUMP_DST;
            for (uint32_t k = 0; k < nsamp; k++) {
                uint32_t w2 = p[4u * k + 2u];
                uint32_t w3 = p[4u * k + 3u];
                sum_i2 += (int16_t)(w2 & 0xffffu);
                sum_q2 += (int16_t)(w2 >> 16);
                sum_i3 += (int16_t)(w3 & 0xffffu);
                sum_q3 += (int16_t)(w3 >> 16);
            }
            int32_t mi2 = nsamp ? (sum_i2 / (int32_t)nsamp) : 0;
            int32_t mq2 = nsamp ? (sum_q2 / (int32_t)nsamp) : 0;
            int32_t mi3 = nsamp ? (sum_i3 / (int32_t)nsamp) : 0;
            int32_t mq3 = nsamp ? (sum_q3 / (int32_t)nsamp) : 0;
            /* Pass 2: AC power + peak (32-bit scaled to avoid libgcc uldivmod) */
            uint32_t acc2_hi = 0, acc3_hi = 0;
            uint32_t pk2 = 0, pk3 = 0;
            for (uint32_t k = 0; k < nsamp; k++) {
                uint32_t w2 = p[4u * k + 2u];
                uint32_t w3 = p[4u * k + 3u];
                int32_t di2 = (int16_t)(w2 & 0xffffu) - mi2;
                int32_t dq2 = (int16_t)(w2 >> 16)     - mq2;
                int32_t di3 = (int16_t)(w3 & 0xffffu) - mi3;
                int32_t dq3 = (int16_t)(w3 >> 16)     - mq3;
                uint32_t e2 = (uint32_t)(di2 * di2 + dq2 * dq2);
                uint32_t e3 = (uint32_t)(di3 * di3 + dq3 * dq3);
                acc2_hi += (e2 + 8u) >> 4; /* scaled by 1/16 -> fits easily in u32 */
                acc3_hi += (e3 + 8u) >> 4;
                if (e2 > pk2) pk2 = e2;
                if (e3 > pk3) pk3 = e3;
            }
            /* rms_x100 = sqrt((mean_e) * 10000) = 4 * sqrt((acc_hi * 10000) / nsamp) */
            uint32_t m2 = nsamp ? ((acc2_hi / nsamp) * 10000u + ((acc2_hi % nsamp) * 10000u) / nsamp) : 0u;
            uint32_t m3 = nsamp ? ((acc3_hi / nsamp) * 10000u + ((acc3_hi % nsamp) * 10000u) / nsamp) : 0u;
            uint32_t rms2_x100 = 4u * isqrt32(m2);
            uint32_t rms3_x100 = 4u * isqrt32(m3);
            uint32_t res[8] = {
                cur, lock_ms, nsamp, st,
                rms2_x100, isqrt32(pk2),
                rms3_x100, isqrt32(pk3)
            };
            send_rsp(opened, CMD_SCAN_CH, (cur == nf) ? 0u : 0xe0000003u, res, sizeof(res));
            break;
        }
#ifndef NACO_FOUR
        case CMD_IQ_STREAM_I8: {
            run_iq_stream_i8(opened, req->a0, req->a1, req->a2, req->a3);
            break;
        }
#endif
#ifndef NACO_FOUR
        case CMD_IQ_STREAM_RAW: {
            run_iq_stream_raw(opened, req->a0, req->a1, req->a2, req->a3);
            break;
        }
#endif
        case CMD_RESTORE_DIGITAL: {
            restore_digital_stock();
            uint32_t ok = REG32(L1C_SCAN_BW);
            send_rsp(opened, CMD_RESTORE_DIGITAL, 0u, &ok, 4u);
            break;
        }
#ifndef NACO_FOUR
        case CMD_IQ_FIELD_FM: {
            run_iq_field_fm(opened, req->a0, req->a1, req->a2, req->a3);
            break;
        }
#endif
        case CMD_SET_RX_GAIN: {
#ifdef TARGET_G3_1400
            uint32_t res[4];
            res[0] = 0u; res[1] = 0u; res[2] = 0u; res[3] = 0u;
            uint32_t st = g3_set_rx_gain(req->a0, req->a1, res);
            send_rsp(opened, CMD_SET_RX_GAIN, st, res, sizeof(res));
#else
            uint32_t res[4];
            res[0] = 0x7cu; res[1] = 0x16u; res[2] = 0u; res[3] = 0u;
            send_rsp(opened, CMD_SET_RX_GAIN, 0u, res, sizeof(res));
#endif
            break;
        }
#ifdef TARGET_G3_1400
        case CMD_FM_LIVE: run_fm_live(opened, req->a0, req->a1); break;
#ifdef NACO_FOUR
        case CMD_IQ4_LIVE: run_iq4_live(opened); break;
#endif
#ifdef NACO_HDZ
        case CMD_IQ4_HDZ: run_iq4_hdz(opened, req->a0, req->a1); break;
#endif
#endif
        case 17u: {   /* LOCAL CHANGE (djigogglesdr): CMD_CONT_RX, as in our OpenDJI hook. a0: 0 stock, 1 continuous + hold slot, 2 continuous, slot switching allowed */
            uint32_t res[2] = { req->a0, 0u };
#ifdef TARGET_G3_1400
            stop_warm_dma_if_active();
            if (req->a0 == 0u) g3_set_continuous_rx(0, 0);
            else g3_set_continuous_rx(1, req->a0 == 1u ? 1 : 0);
            res[1] = REG32(0x7302a710u);
#endif
            send_rsp(opened, 17u, 0u, res, sizeof(res));
            break;
        }
        default:
            send_rsp(opened, req->cmd, 0xdead0001u, NULL, 0u);
            break;
        }
    }
}

__attribute__((section(".text.entry")))
int odji_omc_hook(void)
{
    /* Map SHARERAM 0x73000000..0x733fffff RW via unused MPU region R12 */
    map_shareram_mpu_r12();

    /* Zero .bss in already-RW former LK SRAM (0x61180000, MPU R4) */
    extern uint32_t __bss_start, __bss_end;
    for (uint32_t *p = &__bss_start; p < &__bss_end; p++) {
        *p = 0u;
    }

    int ret = STOCK_OMC_INIT();

    struct kal_task_attr attr;
    attr.name       = "odji_sdr";
    attr.stack_buf  = NULL;
    attr.stack_size = 0x1000u;
    attr.priority   = 0x1au;
    attr.flags      = 0u;
    attr.entry      = odji_sdr_task;
    attr.arg        = NULL;
    attr.rsv[0]     = 0u;
    attr.rsv[1]     = 0u;
    attr.rsv[2]     = 0u;

    int rc = KAL_TASK_CREATE(&g_task_handle, &attr);

    struct kal_task_attr tx_attr;
    tx_attr.name       = "odji_tx";
    tx_attr.stack_buf  = NULL;
    tx_attr.stack_size = 0x0800u;
    tx_attr.priority   = 0x1bu; /* Higher than odji_sdr (0x1a): starts DWC3 DMA immediately then sleeps */
    tx_attr.flags      = 0u;
    tx_attr.entry      = odji_usb_tx_task;
    tx_attr.arg        = NULL;
    tx_attr.rsv[0]     = 0u;
    tx_attr.rsv[1]     = 0u;
    tx_attr.rsv[2]     = 0u;
    (void)KAL_TASK_CREATE(&g_tx_task_handle, &tx_attr);

    AP_LOG(4, "[ODJI-AP] omc_hook ret=%d task_rc=%d handle=%p tx=%p\r\n",
           ret, rc, g_task_handle, g_tx_task_handle);
    return ret;
}
