/* Host test for naco_channels.h. usage: channels_test path/to/goggles/naco/naco.c */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "naco_channels.h"
static int bad, n;
#define CK(x) do { n++; if (!(x)) { bad++; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)
int main(int argc, char **argv)
{
    /* the table must equal the one in G3's naco.c */
    static char t[400000]; FILE *f = argc > 1 ? fopen(argv[1], "r") : 0; CK(f != 0); if (!f) return 1;
    t[fread(t, 1, sizeof t - 1, f)] = 0; fclose(f);
    char *p = strstr(t, "BANDF[11][8] = {"); CK(p != 0); if (!p) return 1;
    p += strlen("BANDF[11][8] = {");
    for (int b = 0; b < 11; b++) for (int c = 0; c < 8; c++) {
        while (*p < '0' || *p > '9') p++;
        CK(strtol(p, &p, 10) == NACO_MHZ[b][c]);
    }
    char *q = strstr(t, "BANDS[11] = {"); CK(q != 0); if (!q) return 1;
    for (int b = 0; b < 11; b++) { q = strchr(q, '"'); CK(q[1] == NACO_BAND_LETTER[b]); q += 3; }

    static const int R[8] = {2472, 2509, 2546, 2583, 2620, 2657, 2694, 2731};   /* = N3 launcher list */
    for (int c = 0; c < 8; c++) CK(naco_chan_nf((naco_chan_t){4, c}) == R[c]);
    CK(naco_mhz_to_nf(5469) == 0 && naco_mhz_to_nf(5470) == 2284 && naco_mhz_to_nf(5925) == 2739 && naco_mhz_to_nf(5926) == 0);
    CK(naco_chan_nf((naco_chan_t){4, 8}) == 0 && naco_chan_nf((naco_chan_t){-1, 0}) == 0);

    naco_chan_t c = {4, 7}; c = naco_step_ch(c, 1); CK(c.band == 4 && c.ch == 0); c = naco_step_ch(c, -1); CK(c.ch == 7);
    c = (naco_chan_t){2, 6}; c = naco_step_ch(c, 1); CK(c.ch == 0);             /* E8 5945 is skipped */
    c = (naco_chan_t){3, 7}; c = naco_step_band(c, -1); CK(c.band == 2 && naco_chan_nf(c));
    c = (naco_chan_t){9, 0}; c = naco_step_band(c, 1); CK(c.band == 0);         /* X has nothing tunable */
    c = (naco_chan_t){0, 0}; for (int i = 0; i < 500; i++) { c = i % 3 ? naco_step_ch(c, i % 2 ? 1 : -1) : naco_step_band(c, i % 2 ? 1 : -1); CK(naco_chan_nf(c)); }

    for (int b = 0; b < 11; b++) for (int k = 0; k < 8; k++) {                  /* the line naco.c sends */
        char l[96]; naco_chan_t o = {-5, -5}, w = {b, k};
        snprintf(l, sizeof l, "set-mode analog band %c ch %d freq %d\n", NACO_BAND_LETTER[b], k + 1, NACO_MHZ[b][k]);
        int nf = naco_parse_tune(l, &o); CK(nf == naco_chan_nf(w)); CK(nf ? o.band == b && o.ch == k : o.band == -5);
    }
    static const char *const no[] = {"", "set-mode digital", "set-mode analog", "set-mode analog band R ch 1", "set-mode analog band R ch 9 freq 5658",
        "set-mode analog band R ch 0 freq 5658", "set-mode analog band Z ch 1 freq 5658", "set-mode analog band R ch 1 freq 5695", "set-mode analog band R ch 1 freq 5658x",
        "set-mode analog band R ch 1 freq 99999999999", "set-mode analog band R\nch 1 freq 5658", "xset-mode analog band R ch 1 freq 5658", "set-mode analog band RR ch 1 freq 5658"};
    for (unsigned i = 0; i < sizeof no / sizeof *no; i++) { naco_chan_t o; CK(naco_parse_tune(no[i], &o) == 0); }
    printf("%d checks, %d failed\n", n, bad); return bad != 0;
}
