/* Host (arm64) test for pigeon/src/fm_half.h, both versions: random IQ against libm, and a gain step mid-buffer.
 * build: cc -arch arm64 -O2 -o fm_half_test fm_half_test.c -lm */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "../pigeon/src/fm_half.h"
#define N 23040
static short a[2 * N], b[2 * N]; static signed char o[N / 2], g[N / 2];
static void run(int v, const short *in, signed char *out) { if (v) { fm_prev16_t p = {0, 0}; fm_half16(in, out, N, &p); } else { fm_prev_t p = {0, 0}; fm_half(in, out, N, &p); } }
int main(void)
{
    int fail = 0;
    for (int v = 0; v < 2; v++) {
        int bad = 0; long cnt = 0; double worst = 0, sq = 0, ph = 0; srand(1);
        for (int t = 0; t < 60; t++) {
            double amp = t % 6 == 0 ? 30 : t % 6 == 1 ? 1000 : t % 6 == 2 ? 30000 : t % 6 == 3 ? 6 : t % 6 == 4 ? 32767 : 200;
            for (int i = 0; i < N; i++) {
                ph += t % 6 == 5 ? 0.9 * sin(i * 0.01) + (rand() % 200 - 100) / 1000.0 : (rand() % 2000 - 1000) / 1000.0;
                a[2*i] = (short)lrint(amp * cos(ph)); a[2*i+1] = (short)lrint(amp * sin(ph));
                if (t % 6 == 4 && i % 97 == 0) { a[2*i] = -32768; a[2*i+1] = i % 2 ? -32768 : 32767; }      /* the extremes */
            }
            run(v, a, o);
            for (int k = 1; k < N / 2; k++) {
                double ci = a[4*k] + a[4*k+2], cq = a[4*k+1] + a[4*k+3], pi = a[4*k-4] + a[4*k-2], pq = a[4*k-3] + a[4*k-1];
                if ((ci == 0 && cq == 0) || (pi == 0 && pq == 0)) continue;
                double d = atan2(cq * pi - ci * pq, ci * pi + cq * pq) * 128 / M_PI, e = fabs(d - o[k]);
                if (e > 128) e = 256 - e;
                if (e > worst) worst = e;
                sq += e * e; cnt++; if (e > 1.6) bad++;
            }
            if (amp <= 30) {                              /* x512 from the middle on must change nothing but one pair */
                int cut = 4 * (N / 8 + 3);
                for (int i = 0; i < 2 * N; i++) b[i] = i >= cut ? (short)(a[i] * 512) : a[i];
                run(v, b, g); for (int k = 0; k < N / 2; k++) if (abs(g[k] - o[k]) > 1 && abs(g[k] - o[k]) < 255) bad++;
            }
        }
        printf("%s: worst error %.2f, rms %.3f steps of pi/128, %d bad\n", v ? "integer" : "float  ", worst, sqrt(sq / cnt), bad); fail |= bad != 0;
    }
    return fail;
}
