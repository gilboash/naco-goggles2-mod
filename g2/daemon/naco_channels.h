/* naco_channels.h - band/channel logic for the G2 naco mode (no I/O, no libc, no radio access).
 *
 * Same 11x8 table, band letters and command line as goggles/naco/naco.c and n3/view/naco_ui_n3.h:
 *     set-mode analog band R ch 1 freq 5658
 * nf (the radio's channel number) uses the G3/N3 rule: 2284 + (MHz - 5470).
 * NACO_NF_MIN..MAX is what the G2 DSP frequency table lists (g2/docs/G2-FINDINGS.md). Being in the
 * range does not prove the radio tunes there: seen working on G2 are only 2560, 2626 and 2656.
 */
#ifndef NACO_CHANNELS_H
#define NACO_CHANNELS_H

#define NACO_BANDS 11
#define NACO_CHANS 8
#define NACO_NF_MIN 2284
#define NACO_NF_MAX 2739

static const char NACO_BAND_LETTER[NACO_BANDS + 1] = "ABEFRLDUOHX";
static const unsigned short NACO_MHZ[NACO_BANDS][NACO_CHANS] = {
    {5865,5845,5825,5805,5785,5765,5745,5725}, {5733,5752,5771,5790,5809,5828,5847,5866},
    {5705,5685,5665,5645,5885,5905,5925,5945}, {5740,5760,5780,5800,5820,5840,5860,5880},
    {5658,5695,5732,5769,5806,5843,5880,5917}, {5333,5373,5413,5453,5493,5533,5573,5613},
    {5362,5399,5436,5473,5510,5547,5584,5621}, {5325,5348,5371,5394,5417,5440,5463,5486},
    {5474,5492,5510,5528,5546,5564,5582,5600}, {5653,5703,5753,5803,5853,5903,5953,6003},
    {4990,5020,5050,5080,5110,5140,5170,5200}
};

typedef struct { int band, ch; } naco_chan_t;      /* both from 0; R1 = {4, 0} */

/* radio channel number, or 0 if the G2 radio table does not list it */
static inline int naco_mhz_to_nf(int mhz)
{
    int nf = 2284 + (mhz - 5470);
    return nf >= NACO_NF_MIN && nf <= NACO_NF_MAX ? nf : 0;
}

static inline int naco_chan_ok(naco_chan_t c)
{
    return c.band >= 0 && c.band < NACO_BANDS && c.ch >= 0 && c.ch < NACO_CHANS;
}

static inline int naco_chan_mhz(naco_chan_t c) { return naco_chan_ok(c) ? NACO_MHZ[c.band][c.ch] : 0; }
static inline int naco_chan_nf(naco_chan_t c) { return naco_chan_ok(c) ? naco_mhz_to_nf(naco_chan_mhz(c)) : 0; }

static inline int naco_band_index(char l)
{
    for (int i = 0; i < NACO_BANDS; i++) if (NACO_BAND_LETTER[i] == l) return i;
    return -1;
}

/* Menu CHANNEL row: next (dir > 0) or previous channel in the band, wrapping, skipping what cannot be
 * tuned. Unchanged if the band has no other tunable channel. */
static inline naco_chan_t naco_step_ch(naco_chan_t c, int dir)
{
    naco_chan_t n = c;
    if (!naco_chan_ok(c)) return c;
    for (int i = 0; i < NACO_CHANS; i++) {
        n.ch = (n.ch + (dir > 0 ? 1 : NACO_CHANS - 1)) % NACO_CHANS;
        if (naco_chan_nf(n)) return n;
    }
    return c;
}

/* Menu BAND row: next or previous band with a tunable channel. Keeps the channel number if it can. */
static inline naco_chan_t naco_step_band(naco_chan_t c, int dir)
{
    naco_chan_t n = c;
    if (!naco_chan_ok(c)) return c;
    for (int i = 0; i < NACO_BANDS; i++) {
        n.band = (n.band + (dir > 0 ? 1 : NACO_BANDS - 1)) % NACO_BANDS;
        n.ch = c.ch;
        if (!naco_chan_nf(n)) n = naco_step_ch(n, 1);
        if (naco_chan_nf(n)) return n;
    }
    return c;
}

static inline const char *naco_after(const char *s, const char *key)
{
    for (; *s && *s != '\n' && *s != '\r'; s++) {
        int i = 0;
        while (key[i] && s[i] == key[i]) i++;
        if (!key[i]) return s + i;
    }
    return 0;
}

static inline int naco_num(const char *s)           /* -1: not a number of 1..5 digits */
{
    int v = 0, d = 0;
    while (*s >= '0' && *s <= '9' && d < 6) { v = v * 10 + (*s++ - '0'); d++; }
    return d == 0 || d > 5 || (*s && *s != ' ' && *s != '\n' && *s != '\r') ? -1 : v;
}

/* Parse one tune line. Returns nf and sets *out, or 0 (and leaves *out) if it is not a tune line, the
 * band/channel is unknown, freq disagrees with the table, or the radio table does not list it. */
static inline int naco_parse_tune(const char *line, naco_chan_t *out)
{
    static const char head[] = "set-mode analog ";
    for (int i = 0; head[i]; i++) if (line[i] != head[i]) return 0;
    const char *b = naco_after(line, " band "), *c = naco_after(line, " ch "), *f = naco_after(line, " freq ");
    if (!b || !c || !f || b[1] != ' ') return 0;
    naco_chan_t n = { naco_band_index(b[0]), naco_num(c) - 1 };
    if (!naco_chan_ok(n) || naco_num(f) != naco_chan_mhz(n)) return 0;
    int nf = naco_chan_nf(n);
    if (nf) *out = n;
    return nf;
}

#endif
