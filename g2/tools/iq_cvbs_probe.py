#!/usr/bin/env python3
"""Offline FM demod of a raw-IQ (RIQ8) capture -> measure the video standard.
Uses the longest run of consecutive records. Reports line rate (NTSC 15734 / PAL 15625 Hz)
and colour-subcarrier energy at 3.5795 (NTSC) vs 4.4336 MHz (PAL), and saves a line-stacked
luma image (raw, no sync) for eyeballing.
  iq_cvbs_probe.py CAPTURE.bin OUT.png
"""
import struct, sys
import numpy as np
FS, REC = 15.36e6, 46112
b = open(sys.argv[1], "rb").read()
recs = [(struct.unpack_from("<8I", b, i), i) for i in range(0, len(b) - REC + 1, REC)]
runs, cur = [], [recs[0]]
for r in recs[1:]:
    (cur.append(r) if r[0][1] == cur[-1][0][1] + 1 else (runs.append(cur), cur := [r]))
runs.append(cur); run = max(runs, key=len)
x = np.concatenate([(lambda q: q[0::2] + 1j*q[1::2])(np.frombuffer(b, np.int8, 46080, i+32).astype(np.float32)) * (1 << h[3]) for h, i in run])
v = np.angle(x[1:] * np.conj(x[:-1]))           # FM discriminator
print(f"longest contiguous run: {len(run)} recs = {len(x)/FS*1e3:.1f} ms")
# line rate: autocorrelation peak near 64 us
n = 1 << 20; seg = v[:n] - v[:n].mean()
ac = np.fft.irfft(np.abs(np.fft.rfft(seg, 2*n))**2)[:2000]
lo, hi = int(FS/16200), int(FS/15200); L = lo + np.argmax(ac[lo:hi])
# refine with parabolic fit
a0, a1, a2 = ac[L-1], ac[L], ac[L+1]; Lf = L + 0.5*(a0-a2)/(a0-2*a1+a2)
print(f"line period {Lf:.2f} samples = {Lf/FS*1e6:.3f} us -> {FS/Lf:.1f} Hz  (NTSC 15734.3 / PAL 15625.0)")
# subcarrier energy
P = np.abs(np.fft.rfft(seg * np.hanning(n)))**2; f = np.fft.rfftfreq(n, 1/FS)
def band(c, w=60e3): m = (f > c-w) & (f < c+w); return 10*np.log10(P[m].sum()+1e-9)
ref = 10*np.log10(P[(f > 2.5e6) & (f < 5e6)].mean()*np.sum((f > 0) & (f < 120e3)) + 1e-9)
for name, c in (("NTSC 3.5795", 3579545.45), ("PAL  4.4336", 4433618.75)):
    print(f"  {name} MHz band: {band(c)-ref:+.1f} dB vs local floor")
pk = f[(f > 3e6) & (f < 5e6)][np.argmax(P[(f > 3e6) & (f < 5e6)])]
print(f"  strongest 3-5 MHz tone: {pk/1e6:.4f} MHz")
# line-stacked image
Li = int(round(Lf)); rows = len(v)//Li
img = v[:rows*Li].reshape(rows, Li)[:600]
img = np.clip((img - np.percentile(img, 1)) / (np.percentile(img, 99) - np.percentile(img, 1)), 0, 1)
import matplotlib; matplotlib.use("Agg"); import matplotlib.pyplot as plt
plt.imsave(sys.argv[2], img, cmap="gray")
