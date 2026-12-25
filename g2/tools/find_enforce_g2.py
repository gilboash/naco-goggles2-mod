#!/usr/bin/env python3 -I
"""find_enforce_g2.py - derive the G2 kernel's selinux_enforcing PHYSICAL address from a RAM dump, by parsing the
running kernel's kallsyms. READ-ONLY analysis; prints the address, never writes. Own device only.

Why this exists: G2 boots an arm64 "PREEMPT RT" kernel (Linux 4.9.130-rt125, Tue Aug 11 07:21:25) that is NOT in
normal.img (that image carries the 32-bit radio kernel at gzip@0x560fd, built 07:13:14). The only reliable source of
the arm64 symbols is the running kernel in RAM, read via /dev/mem (su can read it).

Method (all cross-checked, nothing guessed):
  1. kimage_voffset: read the kernel VMCOREINFO note from RAM (it sits near phys 0x10ca000, from crashkernel=12M). It
     gives SYMBOL(init_uts_ns)=0xffffff8008eb24b8 etc. init_uts_ns.name.sysname ("Linux") is found in RAM at phys
     0xeb24bc, which is init_uts_ns+4, so kimage_voffset = 0xffffff8008eb24bc - 0xeb24bc = 0xffffff8008000000.
     => phys = vaddr - 0xffffff8008000000 ; and _stext (0xffffff8008080800) -> phys 0x80800.
  2. Dump the kernel image region from /dev/mem: `kpeek dump 0x80000 0x2400000 kdump.bin` (dump offset O <-> vaddr
     0xffffff8008080000 + O).
  3. Parse kallsyms in the dump: token_table is a window dense in short NUL-terminated BPE strings (found at dump
     off 0xa77400). Decode kallsyms_names with it; relative_base = 0xffffff8008080000; the kallsyms_offsets s32 array
     is anchored by two KNOWN symbols: linux_banner must read offset 0x7800c0 (its rodata copy is at phys 0x8000c0)
     and init_uts_ns must read 0xe324b8. That locks the array; it is monotonic with off[0]=0.
  4. selinux_enforcing offset -> vaddr 0xffffff80092c85b4 -> phys 0x12c85b4. Validated: the dump AND live /dev/mem read
     1 there; selinux_enabled (phys 0xef5aa0)=1; selinux_checkreqprot (phys 0x12c85d0)=0. Three known-value symbols agree.

RESULT for fw 10.00.81.97 (dji build), kernel built Tue Aug 11 07:21:25 CST 2026:
  selinux_enforcing   @ phys 0x12c85b4   (vaddr 0xffffff80092c85b4)   value 1 = enforcing
  selinux_enabled     @ phys 0xef5aa0
  selinux_checkreqprot@ phys 0x12c85d0
To go PERMISSIVE (only with explicit user approval; RAM-only, reboot-reversible; value-guard first):
  read 0x12c85b4 -> must be 0x00000001, then write 0 (busybox devmem 0x12c85b4 32 0, or a tiny /dev/mem writer as su).

Usage: python3 -I find_enforce_g2.py kdump.bin        # re-derives and prints the addresses from a fresh dump
"""
import sys, struct, re

KVOFF = 0xffffff8008000000        # phys = vaddr - KVOFF
RELBASE = 0xffffff8008080000      # kallsyms relative_base (= _text)
DUMP_PHYS_BASE = 0x80000          # phys of dump offset 0 (from `kpeek dump 0x80000 ...`)

def main(path):
    img = open(path, 'rb').read(); n = len(img)
    vbase = RELBASE               # vaddr of dump offset 0
    # 1) token_table: the window densest in short NUL-terminated printable strings
    def dens(a, b):
        c = 0; i = a
        while i < b:
            j = img.find(b'\x00', i, b)
            if j < 0: break
            ln = j - i
            if 1 <= ln <= 20 and all(32 <= x < 127 for x in img[i:j]): c += 1
            i = j + 1
        return c
    tt = max(range(0x600000, min(n, 0xf00000), 512), key=lambda w: dens(w, w + 1024))
    toks = []; p = tt
    for _ in range(256):
        q = img.find(b'\x00', p); toks.append(img[p:q]); p = q + 1
    # 2) names: longest valid decoded run before the token_table
    typ = set(b'tTdDbBrRwWvVaAsS'); pat = re.compile(rb'^[a-zA-Z_][0-9A-Za-z_.$]*$')
    def decode(ns, stop=tt):
        names = []; p = ns
        while p < stop:
            ln = img[p]; p += 1
            if ln == 0 or p + ln > stop: break
            try: nm = b''.join(toks[img[p + j]] for j in range(ln))
            except Exception: break
            p += ln; names.append(nm)
        return names
    def valid(x): return len(x) >= 2 and x[0] in typ and pat.match(x[1:])
    best = (0, 0); j = max(0, tt - 8_000_000)
    while j < tt - 200:
        if img[j - 1] == 0 and 1 <= img[j] <= 40:
            nm = decode(j)
            if len(nm) > 120 and sum(1 for x in nm[:120] if valid(x)) >= 118 and len(nm) > best[0]:
                best = (len(nm), j); j += 4096; continue
        j += 1
    names = decode(best[1]); num = len(names)
    idx = {}
    for i, x in enumerate(names):
        idx.setdefault(x[1:], i)
    Ib, Iu = idx[b'linux_banner'], idx[b'init_uts_ns']
    # 3) anchor the s32 offsets array on linux_banner (0x7800c0) and init_uts_ns (0xe324b8)
    EXP_B = 0x8000c0 - DUMP_PHYS_BASE; EXP_U = 0xeb24bc - 4 - DUMP_PHYS_BASE
    base = None; pos = -1; needle = struct.pack('<i', EXP_B)
    while True:
        pos = img.find(needle, pos + 1)
        if pos < 0: break
        cand = pos - 4 * Ib
        if cand >= 0 and struct.unpack_from('<i', img, cand + 4 * Iu)[0] == EXP_U:
            base = cand; break
    assert base is not None, "offsets array not anchored"
    def phys_of(name):
        o = struct.unpack_from('<i', img, base + 4 * idx[name])[0] & 0xffffffff
        return (RELBASE + o) - KVOFF
    for nm in (b'selinux_enforcing', b'selinux_enabled', b'selinux_checkreqprot'):
        ph = phys_of(nm); do = ph - DUMP_PHYS_BASE
        val = struct.unpack_from('<i', img, do)[0] if 0 <= do <= n - 4 else None
        print("%-22s phys 0x%-9x  dump_value=%s" % (nm.decode(), ph, val))

if __name__ == '__main__':
    main(sys.argv[1] if len(sys.argv) > 1 else 'kdump.bin')
