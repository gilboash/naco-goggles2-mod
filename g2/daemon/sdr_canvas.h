/* sdr_canvas — the decoder→display IPC contract, shared by the daemon and the
 * replay harness. Byte-identical to the G3 daemon's struct so the existing NACO
 * display-hook / UI mods can be reused unchanged on G2.
 *
 * The daemon writes one of these (header + 640x360 ARGB pixels) to the canvas
 * file; the display mod reads it and blits it onto the G2 VIDEO plane. Keep this
 * struct and the magic exactly as on G3. MIT. */
#ifndef SDR_CANVAS_H
#define SDR_CANVAS_H
#include <stdint.h>

#define SDR_CANVAS_MAGIC 0x5244534fu   /* "OSDR" */
#define CANVAS_W 640u
#define CANVAS_H 360u

struct sdr_canvas_hdr {
    uint32_t magic;
    uint32_t w;
    uint32_t h;
    uint32_t seq;
    uint32_t mode;        /* 0=digital, 1=analog, 2=scanning */
    uint32_t freq_mhz;
    int32_t  signal_db;
    uint32_t ant_sel;     /* 0=AUTO, 1=ANT2, 2=ANT3 */
    uint32_t hsync_score; /* 0..100 analog video sync confidence */
    uint32_t video_live;  /* 1: a picture was merged within the last 2 s */
    uint32_t std;         /* 0 unknown, 1 NTSC, 2 PAL */
    uint32_t reserved[5];
};

/* One full canvas as written to the IPC file. */
struct sdr_canvas {
    struct sdr_canvas_hdr hdr;
    uint32_t pixels[CANVAS_W * CANVAS_H];
};

#endif /* SDR_CANVAS_H */
