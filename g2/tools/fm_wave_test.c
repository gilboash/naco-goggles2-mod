/* fm_wave_test IN OUT : runs fm_wave.h over a recording of FMG2 records (as g2_live does, record by record) and times it */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "../decoder/fm_wave.h"
int main(int c, char **v)
{
    if (c < 3) return 1; FILE *i = fopen(v[1], "rb"), *o = fopen(v[2], "wb"); if (!i || !o) return 2;
    static uint8_t r[16 + 11520]; static fw_t w; double t = 0; int n = 0;
    while (fread(r, 1, sizeof r, i) == sizeof r) {
        struct timespec a, b; clock_gettime(CLOCK_MONOTONIC, &a); fw_run(&w, (int8_t *)r + 16, (int8_t *)r + 16, 11520); clock_gettime(CLOCK_MONOTONIC, &b);
        t += (double)(b.tv_sec - a.tv_sec) * 1e6 + (double)(b.tv_nsec - a.tv_nsec) / 1e3; n++; fwrite(r, 1, sizeof r, o); }
    fclose(o); printf("%d records, %.0f us each, corrected %.0f %% of the time\n", n, t / n, 100.0 * w.on / w.blocks); return 0;
}
