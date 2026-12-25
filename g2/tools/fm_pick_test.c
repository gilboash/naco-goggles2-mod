/* Host test of pigeon/src/fm_pick.h + fm_half.h on a capture of both receivers (pigeon_burst).
 * usage: fm_pick_test BURST OUT.bin 1|2|pick|1f|2f|pickf [PASSES]    f: with the centre gap filled (fm_half16f)    writes records g2_live --file can replay
 * build: cc -arch arm64 -O2 -Wall -o fm_pick_test fm_pick_test.c */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../pigeon/src/fm_half.h"
#include "../pigeon/src/fm_pick.h"
#define HALF 23040u
#define CHUNK 2880u
static struct { unsigned h[4]; short s[2][2 * HALF]; } r; static signed char out[HALF / 2], alt[CHUNK / 2];
#define HF(in, o, n, p, f) (fill ? fm_half16f(in, o, n, p, f) : fm_half16(in, o, n, p))
int main(int c, char **v)
{
    if (c < 4) return 1;
    FILE *f = fopen(v[1], "rb"), *o = fopen(v[2], "wb"); if (!f || !o) { perror("open"); return 1; }
    const int fill = v[3][strlen(v[3]) - 1] == 'f', mode = !strncmp(v[3], "pick", 4) ? 0 : atoi(v[3]), passes = c > 4 ? atoi(v[4]) : 1; unsigned seq = 0; fm_pick_t pk = {0};
    for (int p = 0; p < passes; p++) { rewind(f); fm_prev16_t pv = {0, 0}; fm_fill_t fv = {{0, 0}};
        while (fread(&r, sizeof r, 1, f) == 1) {
            const int was = pk.cur; int k = mode - 1; unsigned late = 0;
            if (!mode) {        /* as in pigeon_iq_direct: the first piece from both */
                fm_prev16_t a = was ? (fm_prev16_t){0, 0} : pv, b = was ? pv : (fm_prev16_t){0, 0}; fm_fill_t fa = was ? (fm_fill_t){{0, 0}} : fv, fb = was ? fv : (fm_fill_t){{0, 0}};
                HF(r.s[0], out, CHUNK, &a, &fa); HF(r.s[1], alt, CHUNK, &b, &fb);
                const unsigned q0 = fm_rough(out + 16, CHUNK / 2 - 16), q1 = fm_rough(alt + 16, CHUNK / 2 - 16); k = fm_pick(&pk, q0, q1);
                late = 0x20000000u | (q0 >> 3 > 1023u ? 1023u : q0 >> 3) | (q1 >> 3 > 1023u ? 1023u : q1 >> 3) << 10;      /* as pigeon_iq_direct.c fills it */
                if (k) memcpy(out, alt, sizeof alt);
                pv = k ? b : a; fv = k ? fb : fa; HF(r.s[k] + 2 * CHUNK, out + CHUNK / 2, HALF - CHUNK, &pv, &fv);
                if (k != was) out[0] = out[1];
                if (!p) printf("%d:%u/%u%s", k + 1, pk.r[0], pk.r[1], seq % 8 == 7 ? "\n" : "  ");
            } else HF(r.s[k], out, HALF, &pv, &fv);
            unsigned h[4] = { 0x32474D46u, seq++, HALF / 2, late | 0x80000000u | (k ? 0x40000000u : 0u) }; fwrite(h, sizeof h, 1, o); fwrite(out, sizeof out, 1, o);
        } }
    printf("\nchanges %u, halves from receiver 1: %u, 2: %u\n", pk.changes, pk.half[0], pk.half[1]); return fclose(o);
}
