/* analog_core — the radio-agnostic analog decode loop. Runs on ANY radio_backend_t:
 * read_iq -> g3_analog_process_tail -> g3_analog_blit -> callback. The radio never
 * appears here; only the vtable does. MIT (the decoder it calls is GPL-3.0). */
#ifndef ANALOG_CORE_H
#define ANALOG_CORE_H
#include <stdint.h>
#include "radio_backend.h"
#include "g3_analog.h"

#define ANALOG_W 640
#define ANALOG_H 360

/* Called once per capture with the decoded 640x360 ARGB frame. */
typedef void (*analog_frame_cb)(void *ctx, int frame, int ok, const g3_stat_t *st, const uint32_t *pixels);

/* Pull `frames` captures from `be` and decode each. Returns 0 when the run ends
 * (frames done, or the backend ran out / failed). */
int analog_run(const radio_backend_t *be, int h, uint32_t ant, int frames, analog_frame_cb cb, void *ctx);

#endif
