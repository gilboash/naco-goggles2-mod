#!/usr/bin/env python3
"""Spectrum diagnostics for G2 Pigeon raw IQ captures (pigeon_iq_raw "raw" mode).

Record format (little-endian), repeated:
  u32 magic 'RIQ8' (0x38514952), rd_seq, wr_seq, shift, peak|IQ16|, overruns, n_bytes, t_us
  n_bytes (46080) of interleaved int8 I,Q  = 23040 complex samples @ 15.36 MS/s (1.5 ms)

Usage:
  iq_raw_spectrum.py OFF.bin [ON.bin] [--png out.png] [--center-mhz 5843]
With one file: stats + spectrum. With two: also ON-minus-OFF difference, which is
what answers "is the VTX carrier inside the band the radio is capturing?".
"""
from __future__ import annotations

import argparse
import struct
import sys

import numpy as np

MAGIC = 0x38514952
HDR = 32
FS = 15.36e6
NORMALIZE = True
CLIPS: list[float] = []


def parse(path: str):
    CLIPS.clear()
    raw = open(path, "rb").read()
    recs, hdrs, i, skipped = [], [], 0, 0
    while i + HDR <= len(raw):
        magic = struct.unpack_from("<I", raw, i)[0]
        if magic != MAGIC:
            # resync on next magic (USB short reads never split records here, but be safe)
            j = raw.find(struct.pack("<I", MAGIC), i + 1)
            if j < 0:
                break
            skipped += j - i
            i = j
            continue
        h = struct.unpack_from("<8I", raw, i)
        n = h[6]
        if n != 46080 or i + HDR + n > len(raw):
            break
        iq = np.frombuffer(raw, dtype=np.int8, count=n, offset=i + HDR).astype(np.float32)
        # hook packs IQ16 -> IQ8 with a per-stream right shift; undo it so records
        # captured at different shifts are on one (IQ16) scale
        CLIPS.append(float(np.mean(np.abs(iq) >= 127)))   # before any rescale
        x = iq[0::2] + 1j * iq[1::2]
        if NORMALIZE and h[3] < 16:
            x = x * float(1 << int(h[3]))
        recs.append(x)
        hdrs.append(h)
        i += HDR + n
    return recs, np.array(hdrs, dtype=np.uint64) if hdrs else np.zeros((0, 8)), skipped


def psd(recs, nfft=2048):
    win = np.hanning(nfft).astype(np.float32)
    norm = (win ** 2).sum()
    acc, cnt = np.zeros(nfft), 0
    for x in recs:
        x = x - x.mean()
        for k in range(0, len(x) - nfft + 1, nfft // 2):
            X = np.fft.fft(x[k:k + nfft] * win)
            acc += (np.abs(X) ** 2) / norm
            cnt += 1
    p = np.fft.fftshift(acc / max(cnt, 1))
    f = np.fft.fftshift(np.fft.fftfreq(nfft, 1 / FS)) / 1e6
    return f, 10 * np.log10(p + 1e-12)


def stats(name, recs, hdrs, skipped):
    print(f"== {name}: {len(recs)} records ({len(recs) * 1.5:.0f} ms of IQ), resync-skipped {skipped} B")
    if not recs:
        return
    allx = np.concatenate(recs)
    re, im = allx.real, allx.imag
    clip = (float(np.mean(CLIPS)) * 100) if CLIPS else 0.0   # IQ8 rails, pre-rescale
    print(f"   shift(sh)={sorted(set(int(v) for v in hdrs[:, 3]))}  hook peak|IQ16| "
          f"min/med/max={int(hdrs[:, 4].min())}/{int(np.median(hdrs[:, 4]))}/{int(hdrs[:, 4].max())}")
    print(f"   rms I={re.std():.2f} Q={im.std():.2f}  DC I={re.mean():+.2f} Q={im.mean():+.2f}  "
          f"clipped={clip:.3f}%  power={10*np.log10(np.mean(np.abs(allx)**2)+1e-12):.2f} dBFS8")
    gaps = np.diff(hdrs[:, 1].astype(np.int64))
    print(f"   rd_seq gaps: contiguous={int(np.sum(gaps == 1))} jumps={int(np.sum(gaps != 1))}")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("off")
    ap.add_argument("on", nargs="?")
    ap.add_argument("--png")
    ap.add_argument("--center-mhz", type=float, default=0.0, help="label axis as RF if known")
    ap.add_argument("--no-normalize", action="store_true", help="do not undo the hook's IQ16->IQ8 shift")
    a = ap.parse_args()
    global NORMALIZE
    NORMALIZE = not a.no_normalize

    r_off, h_off, s_off = parse(a.off)
    stats(a.off, r_off, h_off, s_off)
    if not r_off:
        return 1
    f, p_off = psd(r_off)
    curves = [("off" if a.on else a.off, p_off)]

    if a.on:
        r_on, h_on, s_on = parse(a.on)
        stats(a.on, r_on, h_on, s_on)
        if not r_on:
            return 1
        _, p_on = psd(r_on)
        curves.append(("on", p_on))
        d = p_on - p_off
        # smooth difference over ~240 kHz to ignore bin noise
        k = 32
        ds = np.convolve(d, np.ones(k) / k, mode="same")
        print("== ON minus OFF")
        print(f"   band-average rise: {d.mean():+.2f} dB   max smoothed rise {ds.max():+.2f} dB "
              f"at {f[ds.argmax()]:+.2f} MHz from centre")
        for lo, hi in ((-7.68, -4), (-4, -1), (-1, 1), (1, 4), (4, 7.68)):
            m = (f >= lo) & (f < hi)
            print(f"   {lo:+6.2f}..{hi:+6.2f} MHz: {d[m].mean():+6.2f} dB")
        nodc = np.abs(f) > 0.15          # DC spike moves with LO leakage; never a carrier
        print(f"   max smoothed rise excl. DC: {ds[nodc].max():+.2f} dB at {f[nodc][ds[nodc].argmax()]:+.2f} MHz")
        # like-for-like: records sharing the same hook shift, un-normalized
        common = sorted(set(int(v) for v in h_off[:, 3]) & set(int(v) for v in h_on[:, 3]))
        best = None
        for sh in common:
            ro = [r for r, h in zip(r_off, h_off) if int(h[3]) == sh]
            rn = [r for r, h in zip(r_on, h_on) if int(h[3]) == sh]
            if min(len(ro), len(rn)) < 20:
                continue
            _, po = psd(ro); _, pn = psd(rn)
            dd = np.convolve(pn - po, np.ones(k) / k, mode="same")
            m = dd[nodc].max()
            print(f"   same-shift sh={sh} ({len(ro)} off / {len(rn)} on recs): "
                  f"passband mean {(pn - po)[nodc & (np.abs(f) < 4.3)].mean():+.2f} dB, max {m:+.2f} dB "
                  f"at {f[nodc][dd[nodc].argmax()]:+.2f} MHz")
            best = m if best is None else max(best, m)
        score = best if best is not None else ds[nodc].max()
        verdict = ("CARRIER ENERGY PRESENT in captured band" if score > 3.0
                   else "no clear carrier energy (<3 dB rise outside DC, like-for-like)")
        print(f"   verdict: {verdict}")

    if a.png:
        import matplotlib
        matplotlib.use("Agg")
        import matplotlib.pyplot as plt
        x = f + a.center_mhz
        fig, ax = plt.subplots(2 if a.on else 1, 1, figsize=(10, 7 if a.on else 4), squeeze=False)
        for name, p in curves:
            ax[0][0].plot(x, p, lw=0.8, label=name)
        ax[0][0].set_ylabel("PSD (dB, arb.)")
        ax[0][0].legend()
        ax[0][0].grid(alpha=0.3)
        if a.on:
            ax[1][0].plot(x, curves[1][1] - curves[0][1], lw=0.6, color="gray")
            ax[1][0].plot(x, np.convolve(curves[1][1] - curves[0][1], np.ones(32) / 32, mode="same"), lw=1.2)
            ax[1][0].axhline(0, color="k", lw=0.5)
            ax[1][0].set_ylabel("ON - OFF (dB)")
            ax[1][0].grid(alpha=0.3)
        ax[-1][0].set_xlabel("MHz" + (" (RF, assumed centre)" if a.center_mhz else " from capture centre"))
        fig.tight_layout()
        fig.savefig(a.png, dpi=110)
        print(f"   wrote {a.png}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
