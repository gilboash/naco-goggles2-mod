/* Shared live picture: the radio daemon draws into it while a field is still arriving, mod_naco shows each band at once.
 * One file in tmpfs, mapped by both. The daemon never truncates or replaces it, so a mapping stays good when it restarts. License: MIT. */
#ifndef LIVE_CANVAS_H
#define LIVE_CANVAS_H
#include <stdint.h>
#define LIVE_PATH "/tmp/odji-live.bin"
#define LIVE_CMAGIC 0x3156494cu       /* "LIV1" */
#define LIVE_EV 32u
typedef struct {
    uint32_t magic, w, h;
    volatile uint32_t seq;            /* bands published; also the futex the mod sleeps on */
    volatile uint32_t beat_ms;        /* CLOCK_MONOTONIC ms, refreshed while live mode runs (old = ignore this file) */
    volatile uint32_t video_live, std, freq_mhz; volatile int32_t signal_db; volatile uint32_t ant;
    volatile uint32_t present_us;     /* written by the mod: average time from publish to pushed */
    volatile uint32_t calib;          /* 1 while the daemon finds the transmitter's real frequency after a channel pick (live_centre.h): the pilot waits */
    volatile int32_t trim_mhz;        /* tuned = labelled frequency + this */
    volatile uint32_t ant_db;         /* all four antennas: byte a = -dBm of antenna a (strongest = signal_db, the others by their power
                                         relative to it); 0 = not measured (one antenna) */
    volatile uint32_t view_ms;        /* written by naco_view: CLOCK_MONOTONIC ms while it shows the picture on the video plane (0 = not) */
    uint32_t rsv[1];
    struct { uint16_t y0, y1; uint32_t t_us; } ev[LIVE_EV];   /* ev[seq % LIVE_EV]: rows changed by band number seq, and when */
} live_hdr_t;
#define LIVE_PX_OFF 4096u
#define LIVE_BYTES (LIVE_PX_OFF + 640u * 360u * 4u)
#endif
