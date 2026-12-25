/* backend_replay — host-only radio_backend_t that serves saved captures from disk.
 * Each read_iq() returns the next file in the list, so the analog core can be run
 * exactly as it would run against a radio. Used by tools/g2_core_test (Mac). Not a
 * device backend. MIT. */
#include <stdio.h>
#include <string.h>
#include "radio_backend.h"

static const char **g_paths;
static int g_n, g_next;

void backend_replay_set(const char **paths, int n) { g_paths = paths; g_n = n; g_next = 0; }

static int rp_open(void) { return 0; }
static int rp_tune(int h, uint32_t mhz) { (void)h; (void)mhz; return 0; }
static int rp_gain(int h, uint32_t gain) { (void)h; (void)gain; return 0; }
static int rp_cont(int h, uint32_t mode) { (void)h; (void)mode; return 0; }
static void rp_close(int h) { (void)h; }

static int rp_read_iq(int h, uint32_t ant, uint8_t *dst, uint32_t max, rb_capture_t *out)
{
    (void)h; (void)ant;
    if (g_next >= g_n) return -1;                      /* list exhausted */
    FILE *f = fopen(g_paths[g_next++], "rb");
    if (!f) return -2;
    size_t n = fread(dst, 1, max, f);
    fclose(f);
    memset(out, 0, sizeof *out);
    out->bytes = (uint32_t)n;
    return 0;
}

const radio_backend_t backend_replay = {
    .name           = "replay",
    .sample_rate_hz = 15360000u,
    .open           = rp_open,
    .tune           = rp_tune,
    .set_gain       = rp_gain,
    .read_iq        = rp_read_iq,
    .read_fm        = 0,
    .set_cont_rx    = rp_cont,
    .close          = rp_close,
};
