#!/usr/bin/env python3
"""Quick 'did the band light up?' score for a raw-IQ capture vs a VTX-off baseline.

Compares passband power (|f| 0.3..4.3 MHz, DC excluded) at IQ16 scale (undoing the
hook's per-stream shift), median over records, against the baseline capture.
  iq_band_score.py BASELINE.bin CAPTURE.bin [CAPTURE2.bin ...]
"""
import struct
import sys

import numpy as np

FS, REC, HDR = 15.36e6, 46112, 32


def passband_db(path, nfft=2048):
    b = open(path, "rb").read()
    f = np.fft.fftfreq(nfft, 1 / FS) / 1e6
    m = (np.abs(f) > 0.3) & (np.abs(f) < 4.3)
    w = np.hanning(nfft)
    vals, peaks = [], []
    for i in range(0, len(b) - REC + 1, REC):
        h = struct.unpack_from("<8I", b, i)
        if h[0] != 0x38514952:
            continue
        iq = np.frombuffer(b, np.int8, 46080, i + HDR).astype(np.float32)
        x = (iq[0::2] + 1j * iq[1::2]) * float(1 << int(h[3]))
        x -= x.mean()
        p = np.zeros(nfft)
        for k in range(0, len(x) - nfft + 1, nfft):
            p += np.abs(np.fft.fft(x[k:k + nfft] * w)) ** 2
        vals.append(10 * np.log10(p[m].mean() + 1e-9))
        peaks.append(h[4])
    return float(np.median(vals)), len(vals), int(np.median(peaks)), p, f


def main():
    base, n0, pk0, _, _ = passband_db(sys.argv[1])
    print(f"baseline {sys.argv[1].split('/')[-1]}: {base:.2f} dB ({n0} recs, peak med {pk0})")
    for p in sys.argv[2:]:
        v, n, pk, spec, f = passband_db(p)
        d = v - base
        tag = "<<< LIT" if d > 6 else ("< maybe" if d > 2.5 else "")
        print(f"{p.split('/')[-1]:22} {d:+6.2f} dB  ({n} recs, peak med {pk})  {tag}")


if __name__ == "__main__":
    main()
