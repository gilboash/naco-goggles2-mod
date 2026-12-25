/* Host test: decode raw 16 ms captures with g3_analog.c and write the field as a PPM.
 * Usage: g3t out.ppm raw1.iq raw2.iq ...   (raw = file straight from the patched daemon) */
#include <stdio.h>
#include <stdlib.h>
#include "g3_analog.h"
static uint32_t px[640 * 360];
int main(int argc, char **argv)
{
    static uint8_t buf[1966080];
    for (int i = 2; i < argc; i++) {
        FILE *f = fopen(argv[i], "rb"); if (!f) { perror(argv[i]); continue; }
        size_t n = fread(buf, 1, sizeof buf, f); fclose(f);
        g3_stat_t st; int ok = getenv("G3TAIL") ? g3_analog_process_tail(buf + 0x9e000, (uint32_t)(n > 0x9e000 ? n - 0x9e000 : 0), &st) : g3_analog_process(buf, (uint32_t)n, &st);
        printf("%s: sync %d rows %d merged %d vsync %d corr %.2f field %d\n", argv[i], st.line_hz, st.rows, ok, st.vsync, st.corr, st.lines_have);
    }
    g3_analog_blit(px, 640);
    FILE *o = fopen(argv[1], "wb"); fprintf(o, "P6\n640 360\n255\n");
    for (int i = 0; i < 640 * 360; i++) { fputc((px[i] >> 16) & 255, o); fputc((px[i] >> 8) & 255, o); fputc(px[i] & 255, o); }
    fclose(o); return 0;
}
