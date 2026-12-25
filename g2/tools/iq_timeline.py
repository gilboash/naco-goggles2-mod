#!/usr/bin/env python3
"""Timeline of a raw-IQ (RIQ8) capture in short blocks: time (from the record's t_us),
hook shift, peak |IQ16|, IQ16 power, lower/upper passband ratio (carrier position) and
line-rate video score. Records before the first big time gap (stale ring content) are
skipped.
  iq_timeline.py CAPTURE.bin [BLOCK_RECS=10]
"""
import struct, sys
import numpy as np
FS = 15.36e6
b = open(sys.argv[1], "rb").read(); BLK = int(sys.argv[2]) if len(sys.argv) > 2 else 10
R = [(struct.unpack_from("<8I", b, i), i) for i in range(0, len(b) - 46111, 46112)]
t = np.array([h[7] for h, _ in R], dtype=np.int64)
gap = np.argmax(np.diff(t)) + 1 if np.diff(t).max() > 1e6 else 0
R = R[gap:]; t0 = R[0][0][7]
f = np.fft.fftfreq(1024, 1 / FS)
print(f"skipped {gap} stale records; {len(R)} records over {(R[-1][0][7]-t0)/1e3:.0f} ms")
print("   t_ms  shift  peak  pwr_dB  low/up_dB  video_sigma")
present = []  # (t_ms, video?) per block, for the duty/transition verdict
for k in range(0, len(R) - BLK + 1, BLK):
    acc = None; pw = []; lu = []; pk = []; sh = []
    for h, i in R[k:k + BLK]:
        q = np.frombuffer(b, np.int8, 46080, i + 32).astype(np.float32)
        x = q[0::2] + 1j * q[1::2]; xs = x * (1 << h[3])
        P = (np.abs(np.fft.fft((xs[:22528] - xs.mean()).reshape(-1, 1024) * np.hanning(1024), axis=1)) ** 2).mean(0)
        pw.append(10 * np.log10(P.mean())); lu.append(10 * np.log10(P[(f < -1.5e6) & (f > -4.8e6)].mean() / P[(f > 1.5e6) & (f < 4.5e6)].mean()))
        pk.append(h[4]); sh.append(h[3])
        v = np.angle(x[1:] * np.conj(x[:-1])); v -= v.mean()
        a = np.fft.irfft(np.abs(np.fft.rfft(v, 2 * len(v))) ** 2)[:3000]; acc = a if acc is None else acc + a
    acc /= acc[0]; lo, hi = int(FS / 16200), int(FS / 15200); L = lo + np.argmax(acc[lo:hi])
    kk = np.arange(1100, 2800); sig = acc[L] / np.std(acc[kk][np.abs(kk - 2 * L) > 20])
    mlu = np.median(lu)
    # line-rate structure is the robust, channel-independent video indicator:
    # calibrated on live B5, video blocks sigma ~10-16, noise/dead ~2 (one spike 5.1).
    # A centred carrier scores lower: R6 (0.7-1.6 MHz off) 4.6-8.5 over 177 blocks while the
    # decoder was locked; two VTX-off captures peaked at 4.1. 4.4 is fitted to those captures,
    # and one older noise spike reached 5.1, so judge weak results by the whole capture.
    vid = sig > 4.4
    present.append(((R[k][0][7] - t0) / 1e3, vid))
    print(f"{(R[k][0][7]-t0)/1e3:7.0f}  {max(set(sh), key=sh.count):3}  {int(np.median(pk)):5}  {np.median(pw):6.1f}  {mlu:+7.1f}    {sig:5.1f} {'#'*int(min(sig,20))}{'  <video' if vid else ''}")

# --- verdict: duty cycle + on/off transitions over the capture ---
if present:
    vids = [v for _, v in present]
    duty = 100.0 * sum(vids) / len(vids)
    trans = sum(1 for a, b2 in zip(vids, vids[1:]) if a != b2)
    span = present[-1][0] - present[0][0]
    if trans == 0:
        verdict = "CONTINUOUS (video present throughout)" if vids and vids[0] else \
                  "NO VIDEO (flat throughout)"
    else:
        verdict = f"CYCLING ({trans} on/off transitions in {span:.0f} ms)"
    print(f"\n# verdict: {verdict}; video-present duty = {duty:.0f}% of {len(vids)} blocks")
    print(f"#   (block = {BLK} records x 1.5 ms = {BLK*1.5:.0f} ms; cadence stops => duty near 100%, 0 transitions)")
