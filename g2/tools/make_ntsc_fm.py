#!/usr/bin/env python3
"""Synthetic NTSC colour video as FM phase steps at 7.68 MS/s, in the record format of pigeon_iq_direct (one per 1.5 ms).
usage: make_ntsc_fm.py OUT SECONDS [--holes PERCENT] [--unmarked] [--noise CODES] [--seed N]
--unmarked: the lost records leave no gap in the numbering, as with the old sender."""
import argparse, struct
import numpy as np
p = argparse.ArgumentParser(); p.add_argument('out'); p.add_argument('secs', type=float); p.add_argument('--holes', type=float, default=0)
p.add_argument('--unmarked', action='store_true'); p.add_argument('--noise', type=float, default=2); p.add_argument('--seed', type=int, default=1); a = p.parse_args()
FS, FH, FSC = 7.68e6, 15734.2657, 3579545.45; rng = np.random.default_rng(a.seed)
W, H = 640, 240
yy, xx = np.mgrid[0:H, 0:W]; bars = np.array([[.75, .75, .75], [.75, .75, 0], [0, .75, .75], [0, .75, 0], [.75, 0, .75], [.75, 0, 0], [0, 0, .75]])
img = bars[np.minimum(xx * 7 // W, 6)].astype(float); low = yy > 160; img[low] = (xx[low] / W)[:, None]
r = np.hypot((xx - 320) * .75, (yy - 120) * 1.5); img[(r > 80) & (r < 88)] = 1; img[(yy % 40 == 0)] = 1
Y = img @ [.299, .587, .114]; U = .492 * (img[..., 2] - Y); V = .877 * (img[..., 0] - Y)
n = int(a.secs * FS); out = np.empty(n, np.int8); HL = 0.5 / FH
for s in range(0, n, 1 << 19):
    k = np.arange(s, min(n, s + (1 << 19))); t = k / FS; hl = np.floor(t / HL).astype(np.int64); fhl = hl % 525      # half lines in the field
    th = t - hl * HL                                             # time in the half line
    field = hl // 525; lt = np.where(hl % 2 == 0, th, th + HL)         # time in the line: the line clock runs on through the fields,
    line = (fhl + field % 2) // 2;                                    # so every second field starts in the middle of a line
    ire = np.zeros(len(k)); w = 2 * np.pi * FSC * t
    normal = fhl >= 18
    ire[normal & (lt < 4.7e-6)] = -40
    b = normal & (lt > 5.3e-6) & (lt < 7.8e-6); ire[b] = 20 * -np.sin(w[b])
    v = (fhl >= 40) & (lt >= 9.4e-6) & (lt < 62.0e-6); row = np.clip(line - 20, 0, H - 1); col = np.clip(((lt - 9.4e-6) / 52.6e-6 * W).astype(int), 0, W - 1)
    c = Y + U * 0; q = (Y[row, col] + U[row, col] * np.sin(w) + V[row, col] * np.cos(w)); ire[v] = 7.5 + 92.5 * q[v]
    eq = (fhl < 6) | ((fhl >= 12) & (fhl < 18)); ire[eq & (th < 2.3e-6)] = -40; br = (fhl >= 6) & (fhl < 12); ire[br & (th < HL - 4.7e-6)] = -40
    f = -2.0 + (ire + 40) / 140 * 3.6                              # MHz off centre
    out[s:s + len(k)] = np.clip(np.round(f / 3.84 * 128 + rng.normal(0, a.noise, len(k))), -127, 127)
o = open(a.out, 'wb'); seq = i = lost = 0; N = n // 11520
while i < N:
    if i > 40 and rng.random() < a.holes / 200: g = int(rng.choice([1, 2, 2, 3])); i += g; lost += g; seq += 0 if a.unmarked else g; continue
    o.write(struct.pack('<4I', 0x32474D46, seq, 11520, 0) + out[i * 11520:(i + 1) * 11520].tobytes()); i += 1; seq += 1
print(f'{N} records, {lost} lost ({100 * lost / N:.1f} %), {"unmarked" if a.unmarked else "marked"}')
