/* g2_core_test — runs the radio-agnostic analog core against the replay backend and
 * writes one PPM per capture. Its output must be byte-identical to g2_replay's:
 * that proves the vtable seam carries the decode without changing it.
 * Usage: g2_core_test <out_dir> <tail0> [tail1 ...] */
#include <stdio.h>
#include <stdint.h>
#include "analog_core.h"
#include "radio_backend.h"

void backend_replay_set(const char **paths, int n);

struct ctx { const char *outdir; };

static void on_frame(void *c, int frame, int ok, const g3_stat_t *st, const uint32_t *px)
{
    const struct ctx *x = c;
    char nm[512];
    snprintf(nm, sizeof nm, "%s/f%03d.ppm", x->outdir, frame);
    FILE *o = fopen(nm, "wb"); if (!o) return;
    fprintf(o, "P6\n640 360\n255\n");
    for (int k = 0; k < ANALOG_W * ANALOG_H; k++) {
        uint32_t p = px[k];
        fputc((p >> 16) & 255, o); fputc((p >> 8) & 255, o); fputc(p & 255, o);
    }
    fclose(o);
    printf("%2d ok=%d rows=%d vsync=%d corr=%.2f\n", frame, ok, st->rows, st->vsync, st->corr);
}

int main(int argc, char **argv)
{
    if (argc < 3) { fprintf(stderr, "usage: %s out_dir tail0 [tail1 ...]\n", argv[0]); return 2; }
    struct ctx x = { argv[1] };
    backend_replay_set((const char **)(argv + 2), argc - 2);
    int h = backend_replay.open();
    int rc = analog_run(&backend_replay, h, 0u, argc - 2, on_frame, &x);
    backend_replay.close(h);
    return rc;
}
