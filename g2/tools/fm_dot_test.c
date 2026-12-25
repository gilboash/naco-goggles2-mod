/* fm_dot_test.c - fm_dot.h: the fast way against the plain one, and that a clean colour signal passes untouched. cc -arch arm64 -O2 -o t fm_dot_test.c -lm && ./t */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "../decoder/fm_dot.h"
#define N 11520
int main(void)
{
    static int8_t s[N], o[N], p[N]; int bad = 0; long reps = 0;
    for (int t = 0; t < 400; t++) {
        const int amp = t % 4 == 0 ? 255 : t % 4 == 1 ? 40 : 14;
        for (int i = 0; i < N; i++) { s[i] = (int8_t)(rand() % (amp + 1) - amp / 2); if (rand() % 12 == 0) s[i] = (int8_t)(rand() & 255); }
        uint32_t k = fd_run(s, o, N), r = 0; memcpy(p, s, N); for (int i = 4; i < N - 4; i++) r += (uint32_t)fd_one(s + i, p + i);
        if (k != r || memcmp(o, p, N)) bad++; reps += r;
    }
    printf("random: %d of 400 records differ from the plain way, %ld repairs\n", bad, reps);
    /* clean: a ramp through the centre with 40 IRE of colour (13 steps), then a full-swing step through a 4.2 MHz edge; one knock in it */
    for (int i = 0; i < N; i++) s[i] = (int8_t)lrint(-40 + 80.0 * i / N + 13 * sin(2 * M_PI * 3.579545 / 7.68 * i));
    uint32_t k = fd_run(s, o, N); printf("clean ramp with colour: %u changed\n", k); bad += k != 0;
    s[5760] += 90; k = fd_run(s, o, N); int e = o[5760] - (s[5760] - 90); printf("one knock of 2.7 MHz: %u repaired, left over %d steps\n", k, e); bad += k != 1 || abs(e) > 6;
    s[5761] -= 80; k = fd_run(s, o, N); printf("two knocked side by side: %u repaired\n", k); bad += k != 2; s[5760] -= 90; s[5761] += 80;
    for (int i = 0; i < N; i++) { double x = (i % 64) - 32.0, v = 0; for (int h = 1; h <= 9; h += 2) v += sin(2 * M_PI * h * x / 20 * 0.08 * 6.8) / h; s[i] = (int8_t)lrint(fmax(-100, fmin(100, 60 * v))); }
    k = fd_run(s, o, N); printf("sharp edges through the centre: %u changed\n", k); bad += k != 0;
    printf("%d bad\n", bad); return bad != 0;
}
