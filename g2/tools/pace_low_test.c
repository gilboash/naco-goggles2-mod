/* pace_low_test.c - the low end of a field's slacks (naco_pace_g2.h) against the two older ways. License: MIT. */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
static double frame_us(void) { return 16683.0; }
#include "pace_low_extract.h"
static int cmp(const void *a, const void *b) { double x = *(double*)a, y = *(double*)b; return x < y ? -1 : x > y; }
/* true slacks (negative = late): uniform lo..hi; what the viewer sees is that modulo a frame */
static int run(const char *name, double lo, double hi, double wl, double wh)
{
    const double f = frame_us(); double v[3][64]; low_t t = {0}; srand(1);
    for (int k = 0; k < 264; k++) { double a = 1e9, b = 1e9;
        for (int i = 0; i < 6; i++) { double s = lo + (hi - lo) * rand() / RAND_MAX; while (s < 0) s += f; while (s >= f) s -= f;
            if (s < a) a = s; double u = s > .6 * f ? s - f : s; if (u < b) b = u; low_band(&t, s); }
        double c = low_end(&t); t.n = 0; if (k >= 200) { v[0][k-200] = a; v[1][k-200] = b; v[2][k-200] = c; } }
    for (int i = 0; i < 3; i++) qsort(v[i], 64, 8, cmp);
    const int ok = v[2][6] >= wl && v[2][6] <= wh;
    printf("%-34s true %6.0f..%6.0f  to 0.5.25 %6.0f  0.5.26-29 %6.0f  now %6.0f  %s\n", name, lo, hi, v[0][6], v[1][6], v[2][6], ok ? "ok" : "WRONG"); return !ok;
}
int main(void)
{
    int bad = run("steered", 2000, 7000, 1000, 3500) + run("early, as in flight 0947", 4400, 10600, 4000, 7000) + run("most late, one in time", -2500, 700, -2600, -1500)
        + run("half late", -3000, 3000, -3100, -1500) + run("all late", -5000, -1000, -5100, -3500) + run("early, wider", 3000, 11000, 2900, 5500);
    printf("%s\n", bad ? "FAILED" : "all ok"); return bad;
}
