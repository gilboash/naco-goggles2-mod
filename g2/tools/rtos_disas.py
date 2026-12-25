#!/usr/bin/env python3
"""Read-only RTOS (Pigeon AP0 ARMv7) analysis helper for the extracted cp RTOS chunk.

Offline only; never touches the goggles. The RTOS chunk loads at VA 0x10020000.

  rtos_disas.py RTOS.bin xref STR_FILE_OFF   # callers of the string's file (assert) ref
  rtos_disas.py RTOS.bin func FILE_OFF [N]   # disassemble the function containing FILE_OFF
  rtos_disas.py RTOS.bin movw ADDR_VA        # code sites building ADDR_VA via movw/movt
  rtos_disas.py RTOS.bin strings REGEX       # matching strings: file_off, va, text

Needs arm-none-eabi-objdump on PATH.
"""
import re, struct, subprocess, sys

BASE = 0x10020000


def load(p):
    return open(p, "rb").read()


def prologue(b, off):
    n = len(b) // 4
    W = struct.unpack(f"<{n}I", b[: n * 4])
    i = off // 4
    while i > 0:
        w = W[i]
        if (w & 0x0FFF0000) == 0x092D0000 and (w >> 28) == 0xE:   # push {..,lr}
            return i * 4
        i -= 1
    return None


def disas(p, start_off, end_off):
    out = subprocess.run(
        ["arm-none-eabi-objdump", "-D", "-b", "binary", "-m", "arm", "-EL",
         f"--adjust-vma={BASE:#x}",
         f"--start-address={BASE + start_off:#x}",
         f"--stop-address={BASE + end_off:#x}", p],
        capture_output=True, text=True).stdout
    return "\n".join(l for l in out.splitlines() if ":\t" in l)


def movw_refs(b, target):
    n = len(b) // 4
    W = struct.unpack(f"<{n}I", b[: n * 4])
    hits = []
    for i, w in enumerate(W):
        if (w & 0x0FF00000) == 0x03000000 and (w >> 28) != 0xF:
            rd = (w >> 12) & 0xF
            lo = ((w >> 4) & 0xF000) | (w & 0xFFF)
            for j in range(i + 1, min(i + 10, n)):
                v = W[j]
                if (v & 0x0FF00000) == 0x03400000 and ((v >> 12) & 0xF) == rd:
                    hi = ((v >> 4) & 0xF000) | (v & 0xFFF)
                    if ((hi << 16) | lo) == target:
                        hits.append(i * 4)
                    break
    return hits


def main():
    p, cmd = sys.argv[1], sys.argv[2]
    b = load(p)
    if cmd == "func":
        off = int(sys.argv[3], 0); n = int(sys.argv[4], 0) if len(sys.argv) > 4 else 0x200
        pr = prologue(b, off)
        print(f"; function @ file {pr:#x} (va {BASE + pr:#x}); target +{off - pr:#x}")
        print(disas(p, pr, pr + n))
    elif cmd == "movw":
        for h in movw_refs(b, int(sys.argv[3], 0)):
            print(f"{h:#x} (va {BASE + h:#x})")
    elif cmd == "strings":
        rx = re.compile(sys.argv[3].encode())
        for m in re.finditer(rb"[\x20-\x7e]{6,}", b):
            if rx.search(m.group()):
                print(f"{m.start():#08x}  va {BASE + m.start():#x}  {m.group().decode('latin1')[:70]}")
    elif cmd == "xref":
        off = int(sys.argv[3], 0)
        s = off
        while s > 0 and b[s - 1] != 0:
            s -= 1
        print(f"; string file {s:#x} va {BASE + s:#x}")
        for h in movw_refs(b, BASE + s):
            print(f"movw ref {h:#x}")
        pat = struct.pack("<I", BASE + s)
        i = b.find(pat)
        while i != -1:
            print(f"pool ref {i:#x}")
            i = b.find(pat, i + 1)
    else:
        print(__doc__)


if __name__ == "__main__":
    main()
