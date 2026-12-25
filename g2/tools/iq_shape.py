#!/usr/bin/env python3
"""Gain-independent carrier test for raw-IQ captures: passband SHAPE, not level.
Noise -> flat passband (bump ~<1 dB). A VTX inside the window -> a bump of several dB.
bump = max(smoothed PSD) - median(PSD) over |f| 0.3..4.3 MHz (DC excluded).
  iq_shape.py CAPTURE.bin [...]
"""
import struct, sys
import numpy as np
FS, REC = 15.36e6, 46112
def shape(path, nfft=1024):
    b = open(path, "rb").read(); w = np.hanning(nfft); acc = np.zeros(nfft); n = 0
    for i in range(0, len(b) - REC + 1, REC):
        h = struct.unpack_from("<8I", b, i)
        if h[0] != 0x38514952: continue
        iq = np.frombuffer(b, np.int8, 46080, i + 32).astype(np.float32)
        x = iq[0::2] + 1j * iq[1::2]; x -= x.mean()
        p = np.zeros(nfft)
        for k in range(0, len(x) - nfft + 1, nfft): p += np.abs(np.fft.fft(x[k:k+nfft] * w)) ** 2
        acc += p / p.mean(); n += 1          # per-record normalised -> immune to shift/gain
    f = np.fft.fftshift(np.fft.fftfreq(nfft, 1/FS)) / 1e6
    d = 10*np.log10(np.fft.fftshift(acc / max(n, 1)) + 1e-12)
    m = (np.abs(f) > 0.3) & (np.abs(f) < 4.3)
    s = np.convolve(d, np.ones(9)/9, "same")
    med = np.median(d[m]); k = np.argmax(np.where(m, s, -1e9))
    return n, s[k] - med, f[k], d, f, m
if __name__ == "__main__":
    for p in sys.argv[1:]:
        n, bump, at, d, f, m = shape(p)
        tag = "<<< LIT" if bump > 3 else ("< maybe" if bump > 1.5 else "")
        print(f"{p.split('/')[-1]:24} recs={n:3}  bump={bump:+5.2f} dB at {at:+5.2f} MHz  {tag}")
