/* backend_sparrow2 — the G3 Sparrow2 radio behind the radio_backend_t vtable.
 *
 * Transcribed from goggles/daemon/s2_sdr_daemon.c (MIT). Each function notes the
 * original call site it mirrors, so the command stream can be checked by reading.
 * Receive-only. Device build only; compile-checked on the Mac, not yet run on a
 * Sparrow2 from this tree (the G3 daemon in goggles/ is untouched).
 */
#include "radio_backend.h"
#include "sys_aarch64.h"

#define PID_SPARROW2 0x1020u
#define IFACE_BULK10 10u
#define EP_OUT       0x0bu
#define EP_IN        0x8bu

#define IQ_RAM_BASE   0x731d8000u
#define RING_LEN      0x001e0000u
#define TAIL_OFF      0x0009e000u
#define TAIL_LEN      (RING_LEN - TAIL_OFF)     /* 0x142000 = 10.7 ms */
#define FM_FIELD_BYTES 262144u                  /* one NTSC field + V-sync */

/* Antenna masks, from the original capture path (s2_sdr_daemon.c ~1922):
 *   I/Q tail ARM_ONLY a2 = (cur_ant == 2) ? 0x08 : 0x04
 * and the FM field request (~1812) takes an antenna SELECT in a1, not a mask:
 *   a1 = (cur_ant == 2) ? 1 : 0   */
static uint32_t s2_amask(uint32_t ant)   { return ant == 2u ? 0x08u : 0x04u; }
static uint32_t s2_asel_fm(uint32_t ant) { return ant == 2u ? 1u : 0u; }

static uint32_t g_cont;   /* mirrors the daemon's g_cont (0 stock, 1 hold, 2 free) */

static int s2_open(void) { return odji_open(PID_SPARROW2, IFACE_BULK10); }

/* Original: tune (~1349-1353). A held slot cannot retune, so drop to free (2)
 * around the tune and restore the hold afterwards. */
static int s2_tune(int h, uint32_t mhz) {
    uint32_t nf = mhz_to_nf(mhz); if (!nf) return -1;
    struct odji_rsp r; uint32_t cx[2], tres[2];
    if (g_cont == 1u) odji_cmd(h, EP_OUT, EP_IN, CMD_CONT_RX, 2u, 0, 0, 0, &r, cx, sizeof cx, 3000);
    int rc = odji_cmd(h, EP_OUT, EP_IN, CMD_TUNE_5G, nf, 0, 0, 0, &r, tres, sizeof tres, 3000);
    if (g_cont == 1u) odji_cmd(h, EP_OUT, EP_IN, CMD_CONT_RX, 1u, 0, 0, 0, &r, cx, sizeof cx, 3000);
    return rc;
}

/* Original: CMD_SET_RX_GAIN with a0 = gain, payload 4 words (~1617). */
static int s2_set_gain(int h, uint32_t gain) {
    struct odji_rsp r; uint32_t gres[4];
    return odji_cmd(h, EP_OUT, EP_IN, CMD_SET_RX_GAIN, gain, 0, 0, 0, &r, gres, sizeof gres, 4000);
}

/* Original: CMD_CONT_RX with a0 = mode (~1625). */
static int s2_set_cont(int h, uint32_t mode) {
    struct odji_rsp r; uint32_t cres[4];
    int rc = odji_cmd(h, EP_OUT, EP_IN, CMD_CONT_RX, mode, 0, 0, 0, &r, cres, sizeof cres, 4000);
    if (rc == 0) g_cont = mode;
    return rc;
}

/* Original: worker_main I/Q path (~489-505). ARM_ONLY, then READ_MEM of the clean
 * tail, de-rotating the ring by the write pointer. */
static int s2_read_iq(int h, uint32_t ant, uint8_t *dst, uint32_t max, rb_capture_t *out) {
    if (max < TAIL_LEN) return -1;
    struct odji_rsp r1, r2; uint32_t res[8];
    if (odji_cmd(h, EP_OUT, EP_IN, CMD_IQ_ARM_ONLY, 0x00103100u, RING_LEN,
                 s2_amask(ant), 0xffffu, &r1, res, sizeof res, 3000) != 0) return -1;
    uint32_t st = r1.status, off = 0;
    if ((st & 1u) && st > IQ_RAM_BASE) { off = (st - IQ_RAM_BASE) & ~7u; if (off >= RING_LEN) off = 0; }
    uint32_t m0 = off + TAIL_OFF;
    if (m0 >= RING_LEN) {
        if (odji_cmd(h, EP_OUT, EP_IN, CMD_READ_MEM, IQ_RAM_BASE + (m0 - RING_LEN), TAIL_LEN,
                     0, 0, &r2, dst, TAIL_LEN, 3000) != 0) return -2;
    } else {
        uint32_t n1 = RING_LEN - m0;
        if (odji_cmd(h, EP_OUT, EP_IN, CMD_READ_MEM, IQ_RAM_BASE + m0, n1, 0, 0, &r2, dst, n1, 3000) != 0) return -2;
        if (off > 0u && odji_cmd(h, EP_OUT, EP_IN, CMD_READ_MEM, IQ_RAM_BASE, off, 0, 0, &r2, dst + n1, off, 3000) != 0) return -3;
    }
    if (out) { out->bytes = TAIL_LEN; out->abs_pos = 0; out->gap = 0; out->std_hint = 0; }
    return 0;
}

/* Original: CMD_IQ_FIELD_FM (~486 worker, ~1812 request). a0 = bytes, a1 = antenna
 * select, a2 = 0, a3 = flags (8 keep running; 4|8 overlapped send). */
static int s2_read_fm(int h, uint32_t ant, uint32_t flags, int8_t *dst, uint32_t max, rb_capture_t *out) {
    if (max < FM_FIELD_BYTES) return -1;
    struct odji_rsp r;
    if (odji_cmd(h, EP_OUT, EP_IN, CMD_IQ_FIELD_FM, FM_FIELD_BYTES, s2_asel_fm(ant), 0u, flags,
                 &r, dst, max, 3000) != 0) return -1;
    if (out) { out->bytes = r.len; out->abs_pos = 0; out->gap = 0; out->std_hint = 0; }
    return 0;
}

/* Original: restore_digital_mode (~1291-1296). Reply is ignored, as in the original. */
static void s2_close(int h) {
    struct odji_rsp r; uint32_t rb = 0;
    odji_cmd(h, EP_OUT, EP_IN, CMD_RESTORE_DIGITAL, 0, 0, 0, 0, &r, &rb, 4u, 3000);
    sys_close(h);
}

const radio_backend_t backend_sparrow2 = {
    .name           = "sparrow2",
    .sample_rate_hz = 15360000u,
    .open           = s2_open,
    .tune           = s2_tune,
    .set_gain       = s2_set_gain,
    .read_iq        = s2_read_iq,
    .read_fm        = s2_read_fm,
    .set_cont_rx    = s2_set_cont,
    .close          = s2_close,
};
