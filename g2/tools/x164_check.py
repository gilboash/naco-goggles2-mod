"""Compare the 'mem ADDR HEX' lines of gain_test.log with images: x164_check.py LOG cp_X164.bin NAME=cp_plain.img...
Says for each piece of memory whether it holds the stock tables or those of an edited image."""
import os, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from x164_map import blocks
def mem(b, a, n):
    r = bytearray(n); seen = 0
    for o, t, l, d in blocks(b):
        if t == 2:
            s, e = max(a, d), min(a + n, d + l)
            if s < e: r[s - a:e - a] = b[o + 32 + s - d:o + 32 + e - d]; seen += e - s
    assert seen == n; return bytes(r)
x = open(sys.argv[2], 'rb').read(); im = {'stock': x}
for v in sys.argv[3:]:
    k, f = v.split('=', 1); b = open(f, 'rb').read(); i = b.find(x[:0xa0000]); assert i > 0; im[k] = b[i:i + len(x)]
for l in open(sys.argv[1]):
    if l.startswith('mem '):
        q = l.split(); h = bytes.fromhex(q[2]) if len(q) == 3 and len(q[2]) % 2 == 0 and all(c in '0123456789abcdef' for c in q[2]) else b''
        print(q[1], len(h), 'bytes:', ', '.join('%s %d differ' % (k, sum(u != w for u, w in zip(h, mem(v, int(q[1], 16), len(h))))) for k, v in im.items()) if h else 'no data: ' + ' '.join(q[2:]))
