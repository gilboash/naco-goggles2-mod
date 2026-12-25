/* g3_analog — NTSC colour decoder for 16 ms single-antenna captures from the Goggles 3 Sparrow2 radio.
 * Freestanding C (no libc, no libm). Port of scripts/c5vrx_field_color.py / g3_viewer.py.
 * FM discriminator and ellipse correction follow C5VRX (Twotoz and contributors, GPL-3.0,
 * https://github.com/Twotoz/C5VRX , https://twotoz.github.io/C5VRX/).  This file is GPL-3.0 as a result. */
#ifndef G3_ANALOG_H
#define G3_ANALOG_H
#include <stdint.h>

typedef struct {
    int rows;        /* lines with a locked H-sync in this capture */
    int merged;      /* 1 if the capture was merged into the field */
    int vsync;       /* 1 if placed by the V-sync pulses, 0 if registered by correlation */
    float corr;      /* registration correlation (0 when placed by V-sync) */
    int lines_have;  /* field lines holding picture data */
    int line_hz;     /* measured sync-pulse count in the capture */
} g3_stat_t;

/* raw: the capture exactly as the patched daemon receives it (8-byte pairs, 16 ms). */
int  g3_analog_process_tail(const uint8_t *raw, uint32_t nbytes, g3_stat_t *st);  /* capture bytes after the dead block */
int  g3_analog_process(const uint8_t *raw, uint32_t nbytes, g3_stat_t *st);
/* fm: FM-demodulated samples from the radio (CMD_IQ_FIELD_FM), int8, 127 = pi rad per sample, 15.36 MS/s. */
int  g3_analog_process_fm(const int8_t *fm, uint32_t n, g3_stat_t *st);
/* Parallel-for hook. The decoder splits its heavy loops through g3_par; the daemon points it at a thread pool. fn runs
   once per worker (index 0..G3_MAXW-1) over that worker's share [lo, hi) of [0, n). Default: serial on the caller. */
#define G3_MAXW 4
typedef void (*g3_job_fn)(int worker, int lo, int hi, void *arg);
extern void (*g3_par)(g3_job_fn fn, int n, void *arg);
/* Draw the current field scaled to 640x360 ARGB. */
void g3_analog_blit(uint32_t *dst, int stride_px);
void g3_analog_reset(void);
/* Live stream (decode while receiving). fm: n samples ending at the newest one, abs = position of fm[0] on the sample time
 * line; start the window G3_LIVE_CTX lines before g3_live_done(). Returns the number of lines drawn; y0..y1 are the 640x360 rows to redraw
 * with g3_analog_blit_rows. */
#define G3_LIVE_CTX 22
typedef struct { int y0, y1, rows, sync, vsync, field; } g3_live_t;   /* sync: H-sync present; field: the last line of a field is in */
int  g3_live_strip(const int8_t *fm, int n, double abs, g3_live_t *o);
double g3_live_done(void);
void g3_live_reset(void);
void g3_live_skip(double to);      /* give up the lines before this position (a hole in the stream): the old picture stays there */
int  g3_live_locked(void);
double g3_live_line(void);         /* samples per line of the standard being decoded (NTSC 976.25, PAL 983.04) */
extern int g3_pal_avg;             /* PAL: 1 the colour of a line is the mean of its own and the line before's; 0 its own */
extern int g3_std_force;           /* 0: standard by the line length; 1: NTSC; 2: PAL */
void g3_analog_blit_rows(uint32_t *dst, int stride_px, int y0, int y1);
/* Diagnostic counters (cumulative): 0 captures, 1 too few samples, 2 no row build, 3 too few rows, 4 IRE scale failed,
   5 registration rejected, 6 merged, 7 merged by V-sync, 8 lines seen, 9 lines ignored (rough), 10 lines replaced (new
   content), 11 lines blended, 12 lines fresh (nothing stored), 13 dead captures rejected, 14 overdriven rejected,
   15 overdriven let through to keep the picture alive */
extern uint32_t g3_cnt[16];
/* Line gate: 2 = raw (every merged line replaces its slot, as OpenDJI does), 0 = original (a rougher line is
   ignored while the stored one is cleaner), 1 = bounded (default) */
extern int g3_gate;
/* Capture quality gate (default 0 = off; experimental): 1 = reject dead (rms < 300) and overdriven (> 40 clipped per 100k samples) captures;
   at most 7 in a row, so the picture never freezes. g3_last_* describe the last capture. */
extern int g3_qgate, g3_last_rms, g3_last_clip;
extern int g3_mc, g3_mc_shift_y, g3_mc_shift_x;   /* motion-compensated fill on/off, last applied shift */
extern int g3_mthr;   /* gate 4: per-pixel motion threshold */
extern int g3_vonly;   /* 1: only merge captures with a vertical sync */
extern int g3_dead_rms;   /* qgate: RMS below this = dead capture */
extern int g3_cfilt;
extern int g3_ysharp;
extern int g3_vinterp;
void g3_live_source(double from, double to, int rx);   /* live: these samples came from receiver rx (0, 1) */
unsigned g3_live_rx_noise(int rx, float *ire);        /* live: lines from receiver rx since the last call, and the noise on their sync tips */
void g3_live_overload(double from, double to);   /* live: these samples come from the radio's overloaded gain step (colour hold, g3_live.h) */
extern int g3_live_half;     /* live: draw the second field half a line lower (g3_live.h) */
extern int g3_line_soft;      /* 0: lines softened by their strip's noise only; 1/2: also by their own (sync tip; and active part) */
extern int g3_osd_fix;        /* 1: OSD text drawn at the same height in both fields (no text jitter) */
extern int g3_weave;          /* 1: draw both NTSC fields' lines (no line twitter on still detail, but moving edges double); 0: one field (default) */
extern int g3_std;
extern int g3_gapstop, g3_jit;
extern int g3_gap_ok, g3_gap_bad, g3_gap_pos, g3_gap_pos2;   /* radio-gap debug: count and sample position(s) of the last field's gap(s), -1 = none */   /* detected video standard: 0 unknown, 1 NTSC, 2 PAL (detected from the line length; only NTSC is decoded) */
extern int g3_sat, g3_hue, g3_soft;   /* picture controls: saturation %, hue degrees (-45..45), luma softening % */   /* 1: vertical interpolation at each line's true height (default); 0: nearest line (old) */   /* luma resampling: 0 = 3-sample average (old), 1 = exact position (default), 2/3 = plus sharpening */   /* chroma low-pass: 0 = one 24-tap average (old), 1 = 17 then 13 (default) */
extern int g3_hist_rms[16], g3_hist_clip[16], g3_hist_n;
#endif
