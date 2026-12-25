/* g2_replay — offline Step-3 harness: run the (unchanged) G3 decoder over saved
 * captures and emit, per capture, BOTH a viewable PPM and the real
 * struct sdr_canvas IPC artifact the G2 display-hook will consume.
 *
 * This proves the whole decode -> canvas half of the G2 port on the host, with
 * no radio and no device. When the Pigeon backend lands, the same canvas bytes
 * flow to the G2 panel through the display mod.
 *
 * Inputs (same formats as the G3 daemon's "rec N"):
 *   default            raw tail captures (8-byte I/Q pairs) -> g3_analog_process_tail
 *   G3_FM=1            model the radio FM hook on raw I/Q   -> g3_analog_process_fm
 *   G3_FM=2            recorded .fm8 fields                 -> g3_analog_process_fm
 *
 * Usage: g2_replay <out_dir> <cap0> [cap1 ...]
 * Writes <out_dir>/f%03d.ppm and <out_dir>/f%03d.canvas (sizeof(struct sdr_canvas)).
 *
 * Decoder is GPL-3.0 (g3_analog.c); the FM model table is MIT. */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "g3_analog.h"
#include "sdr_canvas.h"
#include "atan2_6x6_itcm.h"   /* the radio hook's own lookup table (OpenDJI-Analog, MIT) */

/* Host model of the radio hook's inner loop: raw I/Q -> int8 FM (127 = pi). */
static int32_t asr(int32_t v, int sh) { return sh >= 0 ? v >> sh : v; }
static int iq_to_fm(const uint8_t *raw, size_t nbytes, int8_t *out)
{
    const int16_t *s = (const int16_t *)raw; int N = (int)(nbytes / 8);
    int32_t dci = 0, dcq = 0; int seeded = 0; int32_t pi = 1, pq = 0;
    for (int c = 0; c < N; c += 4096) {
        int take = N - c < 4096 ? N - c : 4096;
        if (!seeded && take >= 256) {
            int32_t si = 0, sq = 0; for (int k = 0; k < 256; k++) { si += s[4 * (c + k)]; sq += s[4 * (c + k) + 1]; }
            dci = (si >> 8) << 10; dcq = (sq >> 8) << 10; seeded = 1;
        }
        if (take / 4 >= 64) {
            int32_t si = 0, sq = 0; int stride = ((take / 4) >> 3) << 3;
            for (int j = 0; j < 8; j++) { si += s[4 * (c + j * stride / 2)]; sq += s[4 * (c + j * stride / 2) + 1]; }
            dci += ((si >> 3) << 6) - (dci >> 4); dcq += ((sq >> 3) << 6) - (dcq >> 4);
        }
        int32_t di = (int16_t)(dci >> 10), dq = (int16_t)(dcq >> 10);
        for (int n = c; n < c + take; n++) {
            int32_t i = (s[4 * n] - di) >> 1, q = (s[4 * n + 1] - dq) >> 1;
            int32_t dot = i * pi + q * pq, cross = pi * q - pq * i;
            uint32_t mx = (uint32_t)(dot ^ (dot >> 31)) | (uint32_t)(cross ^ (cross >> 31)) | 16u;
            int sh = 27 - __builtin_clz(mx);
            uint32_t idx = ((uint32_t)asr(dot, sh) & 63u) | (((uint32_t)asr(cross, sh) & 63u) << 6);
            out[n] = g_atan2_6x6[idx];
            pi = i; pq = q;
        }
    }
    return N;
}

int main(int argc, char **argv)
{
    if (argc < 3) { fprintf(stderr, "usage: %s out_dir cap0 [cap1 ...]  (env G3_FM=1|2, G3_GATE, G3_QGATE)\n", argv[0]); return 2; }
    if (getenv("G3_GATE"))  g3_gate  = atoi(getenv("G3_GATE"));
    if (getenv("G3_QGATE")) g3_qgate = atoi(getenv("G3_QGATE"));
    int fmmode = getenv("G3_FM") ? atoi(getenv("G3_FM")) : 0;

    static uint8_t buf[2100000];
    static struct sdr_canvas cv;
    cv.hdr.magic = SDR_CANVAS_MAGIC; cv.hdr.w = CANVAS_W; cv.hdr.h = CANVAS_H;
    cv.hdr.mode = 1 /* analog */; cv.hdr.ant_sel = 0;

    for (int i = 2; i < argc; i++) {
        FILE *f = fopen(argv[i], "rb"); if (!f) { perror(argv[i]); continue; }
        size_t n = fread(buf, 1, sizeof buf, f); fclose(f);
        g3_stat_t st; int ok;
        if (fmmode == 2)      ok = g3_analog_process_fm((const int8_t *)buf, (uint32_t)n, &st);
        else if (fmmode == 1) { static int8_t fm[270000]; int N = iq_to_fm(buf, n, fm); ok = g3_analog_process_fm(fm, (uint32_t)N, &st); }
        else                  ok = g3_analog_process_tail(buf, (uint32_t)n, &st);

        printf("%2d %-28s ok=%d rows=%d vsync=%d corr=%.2f std=%d\n",
               i - 2, argv[i], ok, st.rows, st.vsync, st.corr, g3_std);

        g3_analog_blit(cv.pixels, (int)CANVAS_W);
        cv.hdr.seq++;
        cv.hdr.std = (uint32_t)g3_std;
        cv.hdr.hsync_score = st.rows > 0 ? (st.rows > 100 ? 100u : (uint32_t)st.rows) : 0u;
        cv.hdr.video_live = (ok && st.rows > 0) ? 1u : 0u;

        char nm[480];
        snprintf(nm, sizeof nm, "%s/f%03d.canvas", argv[1], i - 2);
        FILE *c = fopen(nm, "wb"); if (c) { fwrite(&cv, sizeof cv, 1, c); fclose(c); }

        snprintf(nm, sizeof nm, "%s/f%03d.ppm", argv[1], i - 2);
        FILE *o = fopen(nm, "wb"); if (!o) continue;
        fprintf(o, "P6\n640 360\n255\n");
        for (int k = 0; k < (int)(CANVAS_W * CANVAS_H); k++) {
            uint32_t p = cv.pixels[k];
            fputc((p >> 16) & 255, o); fputc((p >> 8) & 255, o); fputc(p & 255, o);
        }
        fclose(o);
    }
    return 0;
}
