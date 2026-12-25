/* Replay a recorded FM-phase stream (pigeon_iq_rec) through the daemon's decoder on the host.
 * usage: fm_phase_replay FILE RATE_HZ COLOR(0|1) OUT_PREFIX FIRST_FIELD STEP COUNT */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "../pigeon/src/daemon/fm_cvbs_demod.h"
static fm_cvbs_demod_t d; static uint32_t px[640 * 360];
int main(int c, char **v)
{
    if (c < 8) return 2;
    FILE *f = fopen(v[1], "rb"); if (!f) return 2;
    int first = atoi(v[5]), step = atoi(v[6]), cnt = atoi(v[7]), shot = 0; uint32_t seq = 1, last = 0, good = 0, col = 0;
    static int8_t b[11520]; size_t n; unsigned long tot = 0; clock_t t = clock();
#ifdef ODJI_CVBS_WORKER
    if (!cvbs_start_worker()) return 3;
#endif
    fm_cvbs_init(&d, (uint32_t)atoi(v[2]), atoi(v[3])); fm_cvbs_set_std(&d, CVBS_STD_NTSC);
    while ((n = fread(b, 1, sizeof b, f)) > 0) {
        tot += n; fm_cvbs_push_phase_i8(&d, b, (uint32_t)n, seq++);
        if (d.frames_completed == last) continue;
        last = d.frames_completed;
        if (d.hsync_locked && d.rows_last_field >= 180) { good++; col += d.color_locked != 0; }
        if ((int)last >= first + shot * step && shot < cnt && d.rows_last_field >= 230) {
            char p[512]; fm_cvbs_blit_640x360(&d, px, 640); snprintf(p, sizeof p, "%s%d.ppm", v[4], ++shot);
            FILE *o = fopen(p, "wb"); fprintf(o, "P6\n640 360\n255\n");
            for (int i = 0; i < 640 * 360; i++) { unsigned char q[3] = {(unsigned char)(px[i] >> 16), (unsigned char)(px[i] >> 8), (unsigned char)px[i]}; fwrite(q, 1, 3, o); }
            fclose(o);
        }
    }
    printf("bytes %lu fields %u good %u colour-locked %u snr %.1f cpu %.2f s\n", tot, last, good, col, d.est_snr_db, (double)(clock() - t) / CLOCKS_PER_SEC);
    return 0;
}
