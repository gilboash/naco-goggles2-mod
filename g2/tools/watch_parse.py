#!/usr/bin/env python3
# Parse a pigeon_watch dump (read-only sampler in pigeon_rta7_hook_g2.c). Offline, -I safe.
#
#   watch_parse.py peaks FILE          peak log: histogram + phase timeline (pick thresholds)
#   watch_parse.py events FILE 0xbase   (mode 1) changed-word timeline vs strong/dead phases
#   watch_parse.py cand  FILE [min_n] [0xbase]  (base: the watched address; the header's is 0)
#                                    words stable within each bucket but different between
#                                      strong and dead (the receive-window control candidates)
#
# File layout: 64 B header = mb[16..31]; then 0x10000 B = 0x0F80F000..0x0F81F000:
#   +0x0000 PLOG 1024 u32 (peak | bucket<<30; bucket 1=strong 2=dead 0=ignored)
#   +0x1000 HI vals (u32 x n)   +0x5000 LO vals   +0x9000 HI-unstable u8   +0xA000 LO-unstable u8
#   +0xB000 change counts u8    +0xC000 prev vals
import sys, struct

def load(path):
    b = open(path, 'rb').read()
    if len(b) < 64 + 0x10000:
        sys.exit(f"short file: {len(b)} B")
    h = struct.unpack_from('<16I', b, 0)
    r = b[64:]
    hdr = dict(addr=h[0], words=h[1], hi=h[2], lo=h[3], n_hi=h[4], n_lo=h[5], n_mid=h[6],
               faults=h[7], plog_n=h[8], every=h[9])
    return hdr, r

def cmd_peaks(path):
    hdr, r = load(path)
    n = min(hdr['plog_n'], 1024)
    start = hdr['plog_n'] - n
    ent = [struct.unpack_from('<I', r, 4 * ((start + i) & 1023))[0] for i in range(n)]
    pk = [e & 0x3FFFFFFF for e in ent]; bk = [e >> 30 for e in ent]
    print(f"# header: addr={hdr['addr']:#x} words={hdr['words']} hi={hdr['hi']} lo={hdr['lo']} "
          f"every={hdr['every']} strong={hdr['n_hi']} dead={hdr['n_lo']} mid={hdr['n_mid']} "
          f"faults={hdr['faults']} plog={hdr['plog_n']}")
    if not pk:
        print("no peak samples"); return
    s = sorted(pk)
    q = lambda f: s[min(len(s) - 1, int(f * len(s)))]
    print(f"# {len(pk)} samples (each = 1 DMA half every {hdr['every']} halves = "
          f"{1.5 * max(1, hdr['every']):.1f} ms apart)")
    print(f"# peak quantiles: p5={q(.05)} p25={q(.25)} p50={q(.5)} p75={q(.75)} p95={q(.95)} max={s[-1]}")
    # log-spaced histogram
    edges = [0, 8, 16, 32, 64, 128, 256, 512, 1024, 2048, 4096, 8192, 16384, 32768, 1 << 30]
    for a, b2 in zip(edges, edges[1:]):
        c = sum(1 for x in pk if a <= x < b2)
        if c: print(f"   [{a:6d},{b2:6d}) {c:5d} {'#' * min(60, c * 60 // len(pk) + 1)}")
    # crude timeline: one char per sample, by quartile of log peak
    import math
    lg = [math.log2(x + 1) for x in pk]; lo, hi = min(lg), max(lg)
    chars = " .:-=+*#%@"
    line = ''.join(chars[int((v - lo) / (hi - lo + 1e-9) * (len(chars) - 1))] for v in lg)
    print("# timeline (left->right, darker = higher peak):")
    for i in range(0, len(line), 100): print("   " + line[i:i + 100])

def cmd_events(path, base):
    b = open(path, 'rb').read(); h = struct.unpack_from('<16I', b, 0); r = b[64:]
    nev = h[11]; plog_n = h[8]
    if plog_n > 1024: print("# warning: >1024 samples, only the last 1024 have peaks")
    ph = {}
    for i in range(min(plog_n, 1024)):
        si = plog_n - min(plog_n, 1024) + i
        ph[si] = struct.unpack_from('<I', r, 4 * (si & 1023))[0] >> 30
    ev = []
    for k in range(min(nev, 8192)):
        a, v = struct.unpack_from('<II', r, 0x1000 + 8 * k)
        ev.append((a >> 12, a & 0xFFF, v))
    print(f"# samples={plog_n} events={nev}{' (truncated to 8192)' if nev > 8192 else ''} "
          f"strong={h[4]} dead={h[5]} mid={h[6]} faults={h[7]}")
    # strong runs -> edges
    S = sorted(ph); runs = []; cur = None
    for si in S:
        st = ph[si] == 1
        if cur and cur[0] == st and si == cur[2] + 1: cur[2] = si
        else:
            cur = [st, si, si]; runs.append(cur)
    on = [r0[1] for r0 in runs if r0[0] and r0[2] - r0[1] >= 4]
    off = [r0[2] + 1 for r0 in runs if r0[0] and r0[2] - r0[1] >= 4]
    print(f"# strong-phase starts at samples {on}\n# strong-phase ends   at samples {off}")
    near = lambda s0, E: any(abs(s0 - e) <= 2 for e in E)
    by = {}
    for si, w, v in ev: by.setdefault(w, []).append((si, v))
    span = max(1, len(S))
    exp_frac = min(1.0, 5.0 * (len(on) + len(off)) / span)
    rows = []
    for w, L in by.items():
        n_on = sum(1 for si, _ in L if near(si, on)); n_off = sum(1 for si, _ in L if near(si, off))
        frac = (n_on + n_off) / len(L)
        rows.append((frac, len(L), n_on, n_off, w, L))
    rows.sort(key=lambda x: (-x[0], -x[1]))
    print(f"# {len(by)} words changed; random expectation of 'near an edge' ~{exp_frac:.0%}")
    print("# words whose changes cluster at phase edges (top 30):")
    for frac, n, a1, a2, w, L in rows[:30]:
        vals = ' '.join(f"{si}:{v:#x}/{'S' if ph.get(si) == 1 else ('d' if ph.get(si) == 2 else '.')}" for si, v in L[:8])
        print(f"  {base + 4 * w:#010x} changes={n:3d} at_on={a1:2d} at_off={a2:2d} edge={frac:4.0%}  {vals}")

def cmd_cand(path, min_n=3, base=None):
    hdr, r = load(path)
    n = hdr['words']; base = base if base is not None else hdr['addr']
    HI = struct.unpack_from(f'<{n}I', r, 0x1000); LO = struct.unpack_from(f'<{n}I', r, 0x5000)
    HF = r[0x9000:0x9000 + n]; LF = r[0xA000:0xA000 + n]; CH = r[0xB000:0xB000 + n]
    print(f"# addr={base:#x} words={n} strong={hdr['n_hi']} dead={hdr['n_lo']} "
          f"mid={hdr['n_mid']} faults={hdr['faults']}")
    if hdr['n_hi'] < min_n or hdr['n_lo'] < min_n:
        print(f"# too few samples in a bucket (need >= {min_n} each); adjust thresholds")
        return
    cands = [i for i in range(n) if not HF[i] and not LF[i] and HI[i] != LO[i]
             and HI[i] != 0xDEADFA01 and LO[i] != 0xDEADFA01]
    unstable = sum(1 for i in range(n) if HF[i] or LF[i])
    print(f"# {unstable} words change within a phase (counters/buffers); "
          f"{len(cands)} words are stable-per-phase AND differ strong vs dead:")
    for i in cands[:80]:
        a = base + 4 * i
        print(f"  {a:#010x}: strong {HI[i]:#010x}  dead {LO[i]:#010x}  changes={CH[i]}")

if __name__ == '__main__':
    if len(sys.argv) < 3 or sys.argv[1] not in ('peaks', 'cand', 'events'):
        sys.exit("usage: watch_parse.py peaks FILE | cand FILE [min_n] [0xbase] | events FILE 0xbase")
    if sys.argv[1] == 'peaks': cmd_peaks(sys.argv[2])
    elif sys.argv[1] == 'events': cmd_events(sys.argv[2], int(sys.argv[3], 0))
    else: cmd_cand(sys.argv[2], int(sys.argv[3]) if len(sys.argv) > 3 else 3,
                   int(sys.argv[4], 0) if len(sys.argv) > 4 else None)
