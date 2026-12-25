/* backend_pigeon — G2 (ZV900 "Pigeon") radio backend. STUB.
 *
 * Non-functional on purpose. Status (docs/G2-FINDINGS.md, 2026-12-20):
 *   - Option A (host-readable raw I/Q from stock) is RULED OUT: every stock bulk
 *     endpoint is either idle (0 bytes with a live VTX on R6) or held by DJI's
 *     daemon (EBUSY).
 *   - Option B (a Pigeon-side hook feeding a free bulk endpoint) is the only
 *     remaining route. Its implementation is not in this repo and is not
 *     something this backend will attempt, so every pointer stays NULL.
 *
 * Until an option-B source exists, the daemon reports "pigeon backend not
 * implemented" instead of guessing commands at the radio.
 */
#include "radio_backend.h"

const radio_backend_t backend_pigeon = {
    .name           = "pigeon",
    .sample_rate_hz = 0,      /* TBD: the real Pigeon RX rate */
    .open           = 0,
    .tune           = 0,
    .set_gain       = 0,
    .read_iq        = 0,      /* option A: ruled out */
    .read_fm        = 0,      /* option B: not implemented here */
    .set_cont_rx    = 0,
    .close          = 0,
};
