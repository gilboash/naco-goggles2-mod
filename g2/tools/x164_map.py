"""Where the parts of the Pigeon DSP image (cp_X164.bin) are loaded. The image is a chain of blocks: 32-byte header
(u32 type 1 code / 2 data, u32 size, u32 address, zeros), then the bytes. Offline, read only.
usage: x164_map.py cp_X164.bin [FILE_OFFSET...]      no offsets: the runs of blocks; else the address of each offset"""
import struct, sys
def blocks(b):
    o = 0
    while o + 32 <= len(b):
        t, n, a = struct.unpack_from('<3I', b, o)
        if t not in (1, 2) or not 0 < n <= 0x1000 or any(b[o + 12:o + 32]): break
        yield o, t, n, a
        o += 32 + n
def addr(b, off):
    for o, t, n, a in blocks(b):
        if o + 32 <= off < o + 32 + n: return t, a + off - o - 32
    return None
if __name__ == '__main__':
    b = open(sys.argv[1], 'rb').read()
    if len(sys.argv) > 2:
        for x in sys.argv[2:]:
            r = addr(b, int(x, 0)); print(x, '-> %s 0x%08x' % (('code', 'data')[r[0] - 1], r[1]) if r else '-> a header or outside')
    else:
        run = []
        for o, t, n, a in blocks(b):
            if run and run[-1][1] == t and run[-1][3] == a: run[-1][3] = a + n; run[-1][4] = o + 32 + n
            else: run.append([o, t, a, a + n, o + 32 + n])
        for o, t, a, e, oe in run: print('file 0x%06x..0x%06x  %s  0x%08x..0x%08x  %6.1f KB' % (o, oe, ('code', 'data')[t - 1], a, e, (e - a) / 1024))
