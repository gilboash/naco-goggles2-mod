/* analog_core — see analog_core.h. Mirrors tools/g2_replay.c's decode calls exactly
 * (tail path, blit, no reset between captures), so the output can be compared. */
#include <string.h>
#include "analog_core.h"

#define TAIL_BUF_MAX 0x142000u   /* 1,319,424 B: one 10.7 ms tail (TAIL_LEN on the Sparrow2) */

static uint8_t  g_buf[TAIL_BUF_MAX] __attribute__((aligned(16)));
static uint32_t g_px[ANALOG_W * ANALOG_H];

int analog_run(const radio_backend_t *be, int h, uint32_t ant, int frames, analog_frame_cb cb, void *ctx)
{
    if (!be || !be->read_iq) return -1;
    for (int i = 0; i < frames; i++) {
        rb_capture_t cap; memset(&cap, 0, sizeof cap);
        g3_stat_t st;     memset(&st, 0, sizeof st);
        int rc = be->read_iq(h, ant, g_buf, sizeof g_buf, &cap);
        int ok = 0;
        if (rc == 0) ok = g3_analog_process_tail(g_buf, cap.bytes, &st);
        g3_analog_blit(g_px, ANALOG_W);
        if (cb) cb(ctx, i, ok, &st, g_px);
        if (rc != 0) break;
    }
    return 0;
}
