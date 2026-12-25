#!/usr/bin/env python3
"""Minimal read-only ext4 extractor (stdlib only) for raw partition dumps.

Lists a directory or copies one file out of a raw ext4 image (e.g. vendor.img
from tools/backup_fw.sh) without mounting it. Supports extents (incl. index
nodes), 32/64-bit group descriptors, linear and htree directories (walked
linearly). Never writes to the image.

  ext4_extract.py IMG ls  /modem_firmware/pigeon
  ext4_extract.py IMG get /modem_firmware/pigeon/cp.img OUT
"""
import struct
import sys


class Ext4:
    def __init__(self, path):
        self.f = open(path, "rb")
        sb = self._read(1024, 1024)
        if struct.unpack_from("<H", sb, 56)[0] != 0xEF53:
            raise SystemExit("not ext4 (bad superblock magic)")
        self.bs = 1024 << struct.unpack_from("<I", sb, 24)[0]
        self.ipg = struct.unpack_from("<I", sb, 40)[0]
        self.isz = struct.unpack_from("<H", sb, 88)[0]
        incompat = struct.unpack_from("<I", sb, 96)[0]
        self.is64 = bool(incompat & 0x80)
        self.dsz = struct.unpack_from("<H", sb, 254)[0] if self.is64 else 32
        self.gdt = (2 if self.bs == 1024 else 1) * self.bs

    def _read(self, off, n):
        self.f.seek(off)
        return self.f.read(n)

    def inode(self, ino):
        g, idx = divmod(ino - 1, self.ipg)
        gd = self._read(self.gdt + g * self.dsz, self.dsz)
        tbl = struct.unpack_from("<I", gd, 8)[0]
        if self.is64 and self.dsz >= 64:
            tbl |= struct.unpack_from("<I", gd, 0x28)[0] << 32
        return self._read(tbl * self.bs + idx * self.isz, self.isz)

    def _extents(self, node):
        magic, entries, _max, depth = struct.unpack_from("<HHHH", node, 0)
        if magic != 0xF30A:
            raise SystemExit("unsupported inode layout (no extents)")
        out = []
        for i in range(entries):
            e = node[12 + 12 * i: 24 + 12 * i]
            if depth == 0:
                lblk, ln, hi, lo = struct.unpack("<IHHI", e)
                if ln > 32768:            # uninitialized extent -> reads as zeros
                    ln -= 32768
                    out.append((lblk, ln, None))
                else:
                    out.append((lblk, ln, (hi << 32) | lo))
            else:
                _lb, lo, hi = struct.unpack_from("<IIH", e, 0)
                out += self._extents(self._read(((hi << 32) | lo) * self.bs, self.bs))
        return out

    def data(self, ino):
        ind = self.inode(ino)
        size = struct.unpack_from("<I", ind, 4)[0] | (struct.unpack_from("<I", ind, 108)[0] << 32)
        flags = struct.unpack_from("<I", ind, 32)[0]
        if not flags & 0x80000:
            raise SystemExit("inode does not use extents")
        buf = bytearray(size)
        for lblk, ln, pblk in self._extents(ind[40:100]):
            off = lblk * self.bs
            if off >= size:
                continue
            n = min(ln * self.bs, size - off)
            if pblk is not None:
                buf[off:off + n] = self._read(pblk * self.bs, n)
        return bytes(buf)

    def listdir(self, ino):
        d, out, i = self.data(ino), {}, 0
        while i + 8 <= len(d):
            inum, rec, nlen, ftype = struct.unpack_from("<IHBB", d, i)
            if rec < 8:
                break
            if inum and nlen:
                out[d[i + 8:i + 8 + nlen].decode("latin1")] = (inum, ftype)
            i += rec
        return out

    def lookup(self, path):
        ino = 2
        for part in [p for p in path.split("/") if p]:
            ents = self.listdir(ino)
            if part not in ents:
                raise SystemExit(f"not found: {part} in {path}")
            ino = ents[part][0]
        return ino


def main():
    if len(sys.argv) < 4:
        raise SystemExit(__doc__)
    fs, cmd, path = Ext4(sys.argv[1]), sys.argv[2], sys.argv[3]
    ino = fs.lookup(path)
    if cmd == "ls":
        for name, (inum, ft) in sorted(fs.listdir(ino).items()):
            size = struct.unpack_from("<I", fs.inode(inum), 4)[0]
            print(f"{'d' if ft == 2 else '-'} {size:>10}  {name}")
    elif cmd == "get":
        data = fs.data(ino)
        open(sys.argv[4], "wb").write(data)
        print(f"wrote {sys.argv[4]} ({len(data)} B)")
    else:
        raise SystemExit(__doc__)


if __name__ == "__main__":
    main()
