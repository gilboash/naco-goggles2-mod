/* fm_seam.h - how much time is missing between two records, read from the line sync.
 * The radio's marks (seq) count halves of 1.5 ms by its own clock and are often wrong. Measured with the V-syncs of two recordings
 * (2026-12-22, docs/G2-FINDINGS.md): the radio really stops for whole milliseconds, 2 or 3 mostly, also 5 or 6, sometimes where there
 * is no mark, and some marks have nothing missing. Every whole number of ms moves the line sync by its own amount (NTSC: 2 ms
 * -29.8 us, 3 ms -12.9 us, 5 ms +20.9 us ...), so the sync's place before and after the seam tells which it was.
 * Samples: FM phase steps, 7.68 MS/s. */
#ifndef FM_SEAM_H
#define FM_SEAM_H
#include <stdint.h>
#define FS_LINES 8                       /* lines looked at on each side */
#define FS_W     34                      /* a bit less than the sync pulse, 4.7 us */
#define FS_MAXMS 12
#define FS_TAIL  (FS_LINES * 492 + 8)    /* samples needed on each side (PAL: 491.5 a line) */
/* Place of the sync pulse from the start of p, 0..line; negative: none to be seen, or the V-sync with its pulses twice a line. */
static float fs_place(const int8_t *p, int turn, float line)
{
    int32_t f[600] = {0}; const int L = (int)line; if (L < 400 || L > 500) return -1;
    for (int k = 0; k < FS_LINES; k++) { const int8_t *q = p + (int)((float)k * line + 0.5f);
        for (int i = 0; i < L; i++) { int v = (int8_t)(q[i] + turn); f[i] += v > -30 ? -30 : v; } }
    for (int i = 0; i < FS_W; i++) f[L + i] = f[i];
    int32_t s = 0, all = 0, best = 1 << 30; int at = 0; static int32_t b[500];
    for (int i = 0; i < FS_W; i++) s += f[i];
    for (int i = 0; i < L; i++) { b[i] = s; all += f[i]; if (s < best) { best = s; at = i; } s += f[i + FS_W] - f[i]; }
    const int32_t mean = (int32_t)((int64_t)all * FS_W / L), deep = mean - best;
    if (deep < 25 * FS_LINES * FS_W) return -1;
    for (int d = L / 2 - 12; d <= L / 2 + 12; d++) if (mean - b[(at + d) % L] > deep / 2) return -1;
    float w = 0, m = 0; for (int d = -6; d <= 6; d++) { float v = (float)(mean - b[(at + d + L) % L]) - 0.7f * (float)deep; if (v > 0) { w += v; m += v * (float)d; } }
    return (float)at + (w > 0 ? m / w : 0);
}
/* The V-sync hides the line sync for about 15 lines. A seam there is left open and settled at the next one that can be read, against
 * the last place seen before it: the hole then sits up to a record late, inside the blanking. */
typedef struct { float place; int ok, open, due; int32_t from; } fs_t;    /* place at the start of a stretch that began `from` samples before the seam */
#define FS_OPEN 3                        /* so many seams in a row without a line sync: no signal, the marks decide again */
/* Whole ms that explain a sync moved by j samples, 0..max; -1: none does (within 0.8 us). */
static int fs_ms(float j, float line, int max)
{
    int best = -1; float bd = 6.0f;
    for (int ms = 0; ms <= max; ms++) { float d = j + 7680.0f * (float)ms; d -= line * (float)(int)(d / line + 0.5f); if (d < 0) d = -d; if (d < bd) { bd = d; best = ms; } }
    return best;
}
/* tail: the last FS_TAIL samples before the seam, next: the first after it, n: samples in a record, skip: halves missing by the marks.
 * Whole ms missing, 0..FS_MAXMS; -1: cannot be told yet (insert nothing); -2: not at all (use the marks). */
static int fs_missing_ms(fs_t *s, const int8_t *tail, const int8_t *next, int n, int turn, float line, int skip)
{
    int max = 3 + skip * 3 / 2, late = 0; const int due = s->due; s->due = 0; if (max > FS_MAXMS) max = FS_MAXMS;
    const float a = fs_place(tail, turn, line), b = fs_place(next, turn, line);
    if (a >= 0) {
        if (s->ok && s->open) { late = fs_ms(a + (float)(s->from - FS_TAIL) - s->place, line, max); if (late < 0) late = 0; }    /* a seam left open before */
        s->place = a; s->from = FS_TAIL; s->ok = 1; s->open = 0;
    }
    if (!s->ok) { if (b >= 0) { s->place = b; s->from = n; s->ok = 1; s->open = 0; } return -2; }
    if (b >= 0) {
        const int ms = fs_ms(b + (float)s->from - s->place, line, max);
        s->due = skip == 1 && ms == 0;
        s->place = b; s->from = n; s->open = 0;                                /* for the next seam: from the start of this record */
        return ms < 0 ? (late ? late : -2) : ms + late > FS_MAXMS ? FS_MAXMS : ms + late;
    }
    /* A mark with nothing missing at its own seam: the 2 ms stop comes one record later. Take that as given if it falls out of sight. */
    if (due && !late) { s->from += n + 2 * 7680; s->open = 1; return 2; }
    s->from += n; if (++s->open > FS_OPEN) { s->ok = 0; return late ? late : -2; }
    return late ? late : -1;
}
#endif
