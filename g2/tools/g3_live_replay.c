/* Replay a 7.68 MS/s FM-phase recording (pigeon_iq_rec of pigeon_iq_direct) through the G3 live decoder.
 * The stream is doubled to the decoder's 15.36 MS/s. usage: g3_live_replay FILE OUT_PREFIX FIRST STEP COUNT [THREADS [PIECES]] (PIECES: 1.5 ms pieces per decoder call) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <pthread.h>
#include <arm_neon.h>
#include "../decoder/g3_analog.h"
#define CAP (1 << 18)
static int8_t w[CAP * 2]; static uint32_t px[640 * 360];
static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t go = PTHREAD_COND_INITIALIZER, fin = PTHREAD_COND_INITIALIZER;
static g3_job_fn jf; static void *ja; static int jn, jgen, jleft, nt = 1;
static void share(int i) { jf(i, (int)((long)jn * i / nt), (int)((long)jn * (i + 1) / nt), ja); }
static void *wk(void *p)
{
    int i = (int)(long)p, g = 0;
    for (;;) { pthread_mutex_lock(&mu); while (jgen == g) pthread_cond_wait(&go, &mu); g = jgen; pthread_mutex_unlock(&mu);
        share(i); pthread_mutex_lock(&mu); if (--jleft == 0) pthread_cond_signal(&fin); pthread_mutex_unlock(&mu); }
    return 0;
}
static void par(g3_job_fn f, int n, void *a)
{
    pthread_mutex_lock(&mu); jf = f; ja = a; jn = n; jleft = nt - 1; jgen++; pthread_cond_broadcast(&go); pthread_mutex_unlock(&mu);
    share(0); pthread_mutex_lock(&mu); while (jleft) pthread_cond_wait(&fin, &mu); pthread_mutex_unlock(&mu);
}
static void up2(const int8_t *s, int n, int8_t *o, int8_t *last)     /* each input step becomes two half steps, interpolated */
{
    int8x16_t p = vdupq_n_s8(*last); int i = 0;
    for (; i + 16 <= n; i += 16) { int8x16_t c = vld1q_s8(s + i), q = vextq_s8(p, c, 15);
        int8x16x2_t r = {{ vshrq_n_s8(vrhaddq_s8(q, c), 1), vshrq_n_s8(c, 1) }}; vst2q_s8(o + 2 * i, r); p = c; }
    *last = s[n - 1];
}
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
int main(int c, char **v)
{
    if (c < 6) return 2;
    FILE *f = fopen(v[1], "rb"); if (!f) return 2;
    int first = atoi(v[3]), step = atoi(v[4]), cnt = atoi(v[5]), shot = 0; if (c > 6) nt = atoi(v[6]); int pc = c > 7 ? atoi(v[7]) : 1;
    fseek(f, 0, SEEK_END); long len = ftell(f) / 11520 * 11520; rewind(f); int8_t *all = malloc(len); if (fread(all, 1, len, f) != (size_t)len) return 2;
    if (nt > 1) { for (long i = 1; i < nt; i++) { pthread_t t; pthread_create(&t, 0, wk, (void *)i); } g3_par = par; }
    g3_analog_reset(); g3_live_reset(); g3_std_force = 1; g3_qgate = 0;
    double base = 0, end = 0, worst = 0, t0 = now(); int n = 0; int8_t last = 0; long lines = 0, fields = 0, strips = 0, synced = 0;
    for (long p = 0; p < len; p += 11520) {
        up2(all + p, 11520, w + n, &last); n += 23040; end += 23040;
        if ((p / 11520 + 1) % pc) continue;
        double from = g3_live_done() - G3_LIVE_CTX * g3_live_line(); if (from < end - 120000) from = end - 120000; if (from < base) from = base;
        int cut = (int)(from - base); if (cut > 0) { memmove(w, w + cut, n - cut); n -= cut; base += cut; }
        g3_live_t o; double a = now(); int r = g3_live_strip(w, n, base, &o); strips++; synced += o.sync != 0;
        if (r > 0) { lines += r; if (o.y1 > o.y0) g3_analog_blit_rows(px, 640, o.y0, o.y1); }
        double e = now() - a; if (e > worst) worst = e;
        if (r > 0 && o.field && ++fields >= first + shot * step && shot < cnt) {
            char s[512]; snprintf(s, sizeof s, "%s%d.ppm", v[2], ++shot); FILE *q = fopen(s, "wb"); fprintf(q, "P6\n640 360\n255\n");
            for (int i = 0; i < 640 * 360; i++) { unsigned char b[3] = {(unsigned char)(px[i] >> 16), (unsigned char)(px[i] >> 8), (unsigned char)px[i]}; fwrite(b, 1, 3, q); } fclose(q); }
    }
    double el = now() - t0;
    printf("signal %.2f s decode %.2f s = %.0f %%  threads %d  lines %ld fields %ld synced %ld/%ld strips worst %.1f ms\n", len / 7.68e6, el, 100 * el / (len / 7.68e6), nt, lines, fields, synced, strips, worst * 1e3);
    return 0;
}
