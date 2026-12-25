"""Which words of the DSP's shared data follow DJI's gain steps? usage: dsp_follow.py WATCH.bin... (pigeon_dspwatch records)
Every snapshot is put in the low, middle or top step by the second receiver's level (snapshots near a change are left out). Listed: 16-bit words
that hold one value for >= 85 % of a step's snapshots and not the same one in all steps, seen in at least 3 separate visits of each step."""
import sys, numpy as np
PARTS = ((0x11604E40, 0x40040), (0x116D3200, 0x7E00)); GAP = ((0x11644E80, 0x8E380),)
def load(f):
    global PARTS
    b = np.fromfile(f, dtype=np.uint8); i = 0; r = []; magic = b'DSPW'
    if b'DSPG' in bytes(b[:4096]): PARTS = GAP; magic = b'DSPG'
    REC = 64 + sum(n for _, n in PARTS)
    while i + REC <= len(b):
        if bytes(b[i:i + 4]) == magic: r.append(b[i:i + REC]); i += REC
        else: i += 16
    r = np.stack(r); h = r[:, :64].copy().view('<u4'); return h, r[:, 64:].copy().view('<u2')
def steps(h):
    db = 20 * np.log10(np.maximum(h[:, 5], 1)); s = np.where(h[:, 7] > 40, 2, np.where(db < 47, 0, 1)); keep = np.ones(len(s), bool)
    keep[1:] &= s[1:] == s[:-1]; keep[:-1] &= s[1:] == s[:-1]; visit = np.r_[0, np.cumsum(np.diff(s) != 0)]; return db, s, keep, visit
def run(h, d, names=True):
    db, s, keep, visit = steps(h)
    print('snapshots', len(s), '| second receiver by step:', ', '.join('%s %d (%.0f dB, %d visits)' % (n, (s == k).sum(), np.median(db[s == k]) if (s == k).any() else 0, len(set(visit[(s == k) & keep]))) for k, n in enumerate(('low', 'middle', 'top'))))
    ch = np.flatnonzero((d != d[0]).any(0)); print('words that change at all: %d of %d' % (len(ch), d.shape[1])); out = []
    ks = [k for k in range(3) if len(set(visit[(s == k) & keep])) >= 3]
    if len(ks) < 2: print('fewer than two steps seen often enough'); return out
    for c in ch:
        m = []
        for k in ks:
            v, n = np.unique(d[(s == k) & keep, c], return_counts=True); j = n.argmax(); m.append((int(v[j]), n[j] / n.sum()))
        if min(x[1] for x in m) >= .85 and len(set(x[0] for x in m)) > 1:
            o = c * 2; a = PARTS[0][0] + o if o < PARTS[0][1] else PARTS[1][0] + o - PARTS[0][1]; out.append((min(x[1] for x in m), a, m))
    print('words that follow the steps:', len(out))
    for q, a, m in sorted(out, reverse=True)[:60]: print('  0x%08x  %s' % (a, '  '.join('%s %04x (%.0f%%)' % (('low', 'middle', 'top')[k], v, 100 * p) for k, (v, p) in zip(ks, m))))
    return out
if __name__ == '__main__':
    H, D = zip(*(load(f) for f in sys.argv[1:]))
    if len(H) == 1: run(H[0], D[0])
    else:
        a = None
        for f, h, d in zip(sys.argv[1:], H, D): print('==', f); q = {x[1]: x[2] for x in run(h, d)}; a = q if a is None else {k: v for k, v in a.items() if k in q and [x[0] for x in q[k]] == [x[0] for x in v]}
        print('in every file, with the same values: %d' % len(a)); [print('  0x%08x' % k, ' '.join('%04x' % x[0] for x in v)) for k, v in sorted(a.items())[:60]]
