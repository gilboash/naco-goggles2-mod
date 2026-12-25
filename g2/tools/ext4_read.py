#!/usr/bin/env python3
"""Read-only ext4 reader: ext4.py IMG ls PATH | cat PATH | label PATH | get PATH OUT | find SUBSTR"""
import struct, sys, stat
class FS:
    def __init__(s, p):
        s.f = open(p, 'rb'); sb = s.rd(1024, 1024)
        s.bs = 1024 << struct.unpack_from('<I', sb, 24)[0]; s.bpg, = struct.unpack_from('<I', sb, 32); s.ipg, = struct.unpack_from('<I', sb, 40)
        s.isz, = struct.unpack_from('<H', sb, 88); s.fdb, = struct.unpack_from('<I', sb, 20); inc, = struct.unpack_from('<I', sb, 96)
        s.dsz = struct.unpack_from('<H', sb, 254)[0] if inc & 0x80 else 32
    def rd(s, o, n): s.f.seek(o); return s.f.read(n)
    def inode(s, n):
        g, i = divmod(n - 1, s.ipg); d = s.rd((s.fdb + 1) * s.bs + g * s.dsz, s.dsz)
        t = struct.unpack_from('<I', d, 8)[0] | ((struct.unpack_from('<I', d, 40)[0] << 32) if s.dsz > 32 else 0)
        return s.rd(t * s.bs + i * s.isz, s.isz)
    def blocks(s, node):
        m, n, mx, depth = struct.unpack_from('<HHHH', node, 0); assert m == 0xF30A
        for k in range(n):
            e = node[12 + 12 * k:24 + 12 * k]
            if depth == 0:
                lb, ln, hi, lo = struct.unpack('<IHHI', e); yield lb, ln & 0x7fff, lo | (hi << 32)
            else:
                lb, lo, hi, _ = struct.unpack('<IIHH', e); yield from s.blocks(s.rd((lo | (hi << 32)) * s.bs, s.bs))
    def data(s, ino):
        size = struct.unpack_from('<I', ino, 4)[0] | (struct.unpack_from('<I', ino, 108)[0] << 32); mode, = struct.unpack_from('<H', ino, 0)
        if stat.S_ISLNK(mode) and size < 60: return ino[40:40 + size]
        out = bytearray(size)
        for lb, ln, pb in s.blocks(ino[40:100]):
            o = lb * s.bs
            if o < size: b = s.rd(pb * s.bs, min(ln * s.bs, size - o)); out[o:o + len(b)] = b
        return bytes(out)
    def ls(s, ino):
        d = s.data(ino); o = 0
        while o + 8 <= len(d):
            i, rl, nl, t = struct.unpack_from('<IHBB', d, o)
            if rl < 8: break
            if i and nl: yield d[o + 8:o + 8 + nl].decode('utf8', 'replace'), i
            o += rl
    def find(s, path):
        n = 2
        for part in [p for p in path.split('/') if p]:
            n = dict(s.ls(s.inode(n))).get(part)
            if n is None: return None
        return n
    def label(s, ino):
        def scan(buf, b, e):
            while e + 16 <= len(buf) and buf[e:e + 4] != b'\0\0\0\0':
                nl, ni, vo, vi, vs, h = struct.unpack_from('<BBHIII', buf, e); name = buf[e + 16:e + 16 + nl]
                if ni == 6 and name == b'selinux': return buf[b + vo:b + vo + vs].rstrip(b'\0').decode()
                e += (16 + nl + 3) & ~3
            return None
        r = None
        if len(ino) > 130:
            o = 128 + struct.unpack_from('<H', ino, 128)[0]
            if ino[o:o + 4] == b'\x00\x00\x02\xea': r = scan(ino, o + 4, o + 4)
        acl, = struct.unpack_from('<I', ino, 104)
        if r is None and acl:
            blk = s.rd(acl * s.bs, s.bs)
            if blk[:4] == b'\x00\x00\x02\xea': r = scan(blk, 0, 32)
        return r or '?'
    def walk(s, n=2, pre=''):
        for name, i in s.ls(s.inode(n)):
            if name in ('.', '..'): continue
            p = pre + '/' + name; yield p, i
            if stat.S_ISDIR(struct.unpack_from('<H', s.inode(i), 0)[0]): yield from s.walk(i, p)
if __name__ == '__main__':
    fs = FS(sys.argv[1]); cmd = sys.argv[2]
    if cmd == 'find':
        for p, i in fs.walk():
            if any(a in p for a in sys.argv[3:]): print(p, fs.label(fs.inode(i)))
    else:
        n = fs.find(sys.argv[3]); 
        if n is None: sys.exit('not found: ' + sys.argv[3])
        ino = fs.inode(n)
        if cmd == 'ls':
            for name, i in sorted(fs.ls(ino)):
                x = fs.inode(i); print('%06o %9d %-40s %s' % (struct.unpack_from('<H', x, 0)[0], struct.unpack_from('<I', x, 4)[0], name, fs.label(x)))
        elif cmd == 'cat': sys.stdout.buffer.write(fs.data(ino))
        elif cmd == 'label': print(fs.label(ino))
        elif cmd == 'get': open(sys.argv[4], 'wb').write(fs.data(ino))
