/* g2_wordsel — host-side MIMO word-selection diagnostic for the G2 70.96
 * capture-format bug, driven through OUR OWN decoder (g3_analog, GPL-3.0).
 *
 * Background: on G2 (Pigeon/ZV900) build 10.00.70.96, a raw capture off the
 * RXDFE came back mirror-symmetric / non-quadrature and never demodulated
 * (docs: GOGGLES2-ANALOG-CAPTURE-DIAGNOSIS-2026-12-16). The suspected cause is
 * the 2x2 RXDFE word layout: our pack/decoder assume each 8-byte sample pair is
 * [word0_I16, word0_Q16, word1_I16, word1_Q16] with the I/Q in word 0, but 70.96
 * may carry the quadrature pair in the OTHER word. This tool settles that OFFLINE
 * on a raw host16 capture (8-byte 2x2 int16 pairs, e.g. from pigeon_iq_tx raw16 /
 * the hook's CMD_CAP_184K) by decoding each word choice and comparing lock.
 *
 * g3_analog's unpack() reads I/Q from word 0 only (s[4n], s[4n+1]) and uses
 * word 1 (s[4n+2], s[4n+3]) as a presence mask, so selecting word 1 is a pure
 * repack (swap the two words); the decoder itself is unchanged.
 *
 * Usage:  g2_wordsel <out_dir> <cap.iq> [word 0|1] [tail_off_bytes]
 *   word          which 8-byte-group word to treat as I/Q (default 0)
 *   tail_off_bytes slice the capture from this byte offset first (default 0;
 *                  G3 Sparrow2 full-ring captures use 0x9e000 to skip the dead block)
 * Writes <out_dir>/wordN.ppm and prints ok/rows/vsync/corr.
 *
 * Decoder is GPL-3.0 (g3_analog.c); this harness is part of the g2/ port. */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "g3_analog.h"

#define CANVAS_W 640
#define CANVAS_H 360

/* Repack each 8-byte (4x int16) pair so the chosen word's I/Q land at offset 0,
 * where g3_analog's unpack() reads them. word 0 = identity; word 1 = swap the
 * two 32-bit words so the former word 1 becomes the decoder's I/Q. */
static void select_word(uint8_t *buf, size_t nbytes, int word)
{
    if (word == 0) return;
    int16_t *s = (int16_t *)buf;
    size_t N = nbytes / 8;
    for (size_t n = 0; n < N; n++) {
        int16_t i0 = s[4 * n], q0 = s[4 * n + 1];
        int16_t i1 = s[4 * n + 2], q1 = s[4 * n + 3];
        s[4 * n] = i1;      s[4 * n + 1] = q1;   /* chosen (word 1) -> decoder I/Q */
        s[4 * n + 2] = i0;  s[4 * n + 3] = q0;   /* old word 0 -> presence mask slot */
    }
}

int main(int argc, char **argv)
{
    if (argc < 3) {
        fprintf(stderr, "usage: %s out_dir cap.iq [word 0|1] [tail_off_bytes]\n", argv[0]);
        return 2;
    }
    const char *out_dir = argv[1];
    const char *cap = argv[2];
    int word = argc >= 4 ? (int)strtol(argv[3], NULL, 0) : 0;
    size_t tail_off = argc >= 5 ? (size_t)strtoul(argv[4], NULL, 0) : 0;

    FILE *f = fopen(cap, "rb");
    if (!f) { perror(cap); return 1; }
    fseek(f, 0, SEEK_END);
    long fsz = ftell(f);
    rewind(f);
    if (fsz <= 0 || (size_t)fsz <= tail_off) { fprintf(stderr, "capture too small\n"); fclose(f); return 1; }
    size_t nbytes = (size_t)fsz - tail_off;
    nbytes &= ~(size_t)7;   /* whole 8-byte pairs */
    uint8_t *buf = malloc(nbytes);
    if (!buf) { fclose(f); return 1; }
    fseek(f, (long)tail_off, SEEK_SET);
    if (fread(buf, 1, nbytes, f) != nbytes) { fprintf(stderr, "short read\n"); free(buf); fclose(f); return 1; }
    fclose(f);

    select_word(buf, nbytes, word);

    g3_stat_t st;
    int ok = g3_analog_process_tail(buf, (uint32_t)nbytes, &st);
    printf("%-28s word=%d tail_off=0x%zx bytes=%zu  ok=%d rows=%d vsync=%d corr=%.2f\n",
           cap, word, tail_off, nbytes, ok, st.rows, st.vsync, st.corr);

    static uint32_t fb[CANVAS_W * CANVAS_H];
    g3_analog_blit(fb, CANVAS_W);
    char nm[512];
    snprintf(nm, sizeof nm, "%s/word%d.ppm", out_dir, word);
    FILE *o = fopen(nm, "wb");
    if (o) {
        fprintf(o, "P6\n%d %d\n255\n", CANVAS_W, CANVAS_H);
        for (int k = 0; k < CANVAS_W * CANVAS_H; k++) {
            uint32_t p = fb[k];
            fputc((p >> 16) & 255, o); fputc((p >> 8) & 255, o); fputc(p & 255, o);
        }
        fclose(o);
    }
    free(buf);
    return ok ? 0 : 3;
}
