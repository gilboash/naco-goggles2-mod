#!/usr/bin/env python3
"""Video-presence test for raw-IQ (RIQ8) captures: strength of the TV line-rate
periodicity in the FM-demodulated signal (autocorrelation peak near 64 us, in sigma
over the background), per 20-record block. Noise ~3-4 sigma; real video >= 8.
A rawgrab capture spans SECONDS (records are not contiguous; see t_us in the header),
and the signal can come and go within it, so blocks are scored separately.
  iq_linerate.py CAPTURE.bin [...]
"""
import struct, sys
import numpy as np
FS, BLK = 15.36e6, 20
for p in sys.argv[1:]:
    b = open(p, "rb").read()
    R = [(struct.unpack_from("<8I", b, i), i) for i in range(0, len(b) - 46111, 46112)]
    out = []
    for k0 in range(0, len(R) - BLK + 1, BLK):
        acc = None
        for h, i in R[k0:k0 + BLK]:
            q = np.frombuffer(b, np.int8, 46080, i + 32).astype(np.float32)
            x = q[0::2] + 1j * q[1::2]
            v = np.angle(x[1:] * np.conj(x[:-1])); v -= v.mean()
            a = np.fft.irfft(np.abs(np.fft.rfft(v, 2 * len(v))) ** 2)[:3000]
            acc = a if acc is None else acc + a
        acc /= acc[0]
        lo, hi = int(FS / 16200), int(FS / 15200); L = lo + np.argmax(acc[lo:hi])
        k = np.arange(1100, 2800); out.append(acc[L] / np.std(acc[k][np.abs(k - 2 * L) > 20]))
    span = (R[-1][0][7] - R[0][0][7]) / 1e6
    print(f"{p.split('/')[-1]:26} {span:5.1f} s  sigma/block: " + " ".join(f"{s:4.0f}" for s in out) + ("   <<< VIDEO" if max(out) > 8 else ""))
