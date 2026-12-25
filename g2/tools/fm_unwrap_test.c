/* fm_unwrap_test: fu_run (16 at a time) against fu_ref (one at a time) on recordings, and how often the slow way is taken.
 * build (arm64 Mac): cc -arch arm64 -O2 -o fm_unwrap_test tools/fm_unwrap_test.c     usage: fm_unwrap_test REC... (records as g2_live --file) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../decoder/fm_unwrap.h"
#define HB 11520u
int main(int c, char **v)
{
    static int8_t b[16 + HB], a[2 * HB], r[2 * HB]; int bad = 0;
    for (int k = 1; k < c; k++) {
        FILE *f = fopen(v[k], "rb"); if (!f) { perror(v[k]); return 2; }
        fu_t x = { .fresh = 1 }, y = { .fresh = 1 }; unsigned n = 0, diff = 0; uint32_t seq = 0, s; int on = 0; double tr = 0, tv = 0;
        for (int turn = -120; fread(b, 1, sizeof b, f) == sizeof b; n++) {
            memcpy(&s, b + 4, 4); if (on && s != seq + 1) x.fresh = y.fresh = 1;          /* a hole, as g2_live does */
            seq = s; on = 1; if (n % 97 == 0) { turn += 37; if (turn > 127) turn -= 256; x.fresh = y.fresh = 1; }   /* and all turns, in turn */
            clock_t t0 = clock(); fu_ref(&x, b + 16, r, HB, (int8_t)turn); clock_t t1 = clock(); fu_run(&y, b + 16, a, HB, (int8_t)turn); clock_t t2 = clock();
            tr += (double)(t1 - t0); tv += (double)(t2 - t1);
            if (memcmp(a, r, sizeof a) || x.u != y.u || x.out != y.out || x.raw != y.raw) diff++;
        }
        fclose(f); bad += diff != 0;
        printf("%-28.28s %6u records, %u differ, slow blocks %.2f %%, time one-by-one %.0f ms, by 16 %.0f ms\n", strrchr(v[k], '/') ? strrchr(v[k], '/') + 1 : v[k], n, diff, 100.0 * y.slow / (n * (HB / 16.0)), tr * 1e3 / CLOCKS_PER_SEC, tv * 1e3 / CLOCKS_PER_SEC);
    }
    puts(bad ? "FAILED" : "ALL THE SAME"); return bad;
}
