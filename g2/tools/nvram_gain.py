#!/usr/bin/env python3
"""Hold the receive gain: a copy of the radio's calibration file (rf_nvram.bin) with one gain in every row of the receive gain ladders.
usage: nvram_gain.py IN.bin OUT.bin LEVEL [EDGE LEVEL2]     LEVEL: even, -80..8 (dB): every row gets the stock row for that level;
       with EDGE LEVEL2 the rows from EDGE up get the stock row of LEVEL2 instead (untested on the radio, 2026-12-25)
The ladders are 32-bit words, 45 rows for -80..+8 dB, coarse step * 32 + fine step, the same rows as the lists in the DSP image (0xA68FC, 0xA6A0A).
The G3 hook holds its gain by overwriting the same list (17 words 0x16..0x06) in the radio's memory. Nothing else in the file changes, transmit
tables included; the checksum (CRC-16 0x8408, start 0x3692, over 0x20..end-18) is redone. For the radio's RAM at bring-up only, never for /cali."""
import struct, sys
T17 = list(range(22, 5, -1)) + [40, 39, 38, 72, 71, 70, 69]
A = T17 + [106, 105, 104, 103, 102, 101, 138, 137, 136, 135, 134, 133, 132, 131, 130, 129] + [128] * 5
B = T17 + [68, 67, 107, 106, 105, 104, 103, 102, 139, 138, 137, 136, 135, 134, 133, 132, 131, 130, 129] + [128] * 2
def crc(d):
    c = 0x3692
    for x in d:
        c ^= x
        for _ in range(8): c = (c >> 1) ^ 0x8408 if c & 1 else c >> 1
    return c
def flat(b, level):
    if level % 2 or not -80 <= level <= 8: raise ValueError('level: even, -80..8')
    if len(b) != 114736 or b[:4] != b'SDRH' or b[-16:-12] != b'SDRH': raise ValueError('not the rf_nvram.bin this was made for')
    if crc(b[0x20:-18]) != struct.unpack_from('<H', b, len(b) - 18)[0]: raise ValueError('checksum of the input is wrong')
    out = bytearray(b); n = [0, 0]
    for k, t in enumerate((A, B)):
        p = struct.pack('<45I', *t); i = b.find(p)
        while i >= 0:
            out[i:i + 180] = struct.pack('<I', t[(level + 80) // 2]) * 45; n[k] += 1; i = b.find(p, i + 1)
    if n != [6, 30]: raise ValueError('ladders found: %s, expected 6 and 30' % n)
    struct.pack_into('<H', out, len(out) - 18, crc(out[0x20:-18])); return bytes(out), n
def split(b, level, edge, level2):
    """rows for edge..+8 dB get the stock row of level2, the rows below edge that of level: for the radio's step that reads a high row with 23 dB less"""
    for x in (level, edge, level2):
        if x % 2 or not -80 <= x <= 8: raise ValueError('levels: even, -80..8')
    o, n = flat(b, level); out = bytearray(o); k = (edge + 80) // 2
    for t in (A, B):
        p = struct.pack('<45I', *([t[(level + 80) // 2]] * 45)); i = o.find(p)
        while i >= 0:
            out[i + 4 * k:i + 180] = struct.pack('<I', t[(level2 + 80) // 2]) * (45 - k); i = o.find(p, i + 1)
    struct.pack_into('<H', out, len(out) - 18, crc(out[0x20:-18])); return bytes(out), n
if __name__ == '__main__':
    b = open(sys.argv[1], 'rb').read()
    o, n = split(b, int(sys.argv[3]), int(sys.argv[4]), int(sys.argv[5])) if len(sys.argv) > 5 else flat(b, int(sys.argv[3])); open(sys.argv[2], 'wb').write(o)
    d = [i for i in range(len(b)) if b[i] != o[i]]; print(sum(n), 'ladders,', len(d), 'bytes changed, 0x%x..0x%x; gain word' % (d[0], d[-1]), A[(int(sys.argv[3]) + 80) // 2], B[(int(sys.argv[3]) + 80) // 2])
