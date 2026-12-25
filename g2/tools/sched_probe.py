#!/usr/bin/env python3
# -I safe. Offline parser for p_sched_info dumps captured via m1_capture.sh peekdump.
#
# p_sched_info is a live-RAM global at RTOS VA 0x10AE78EC (found by disassembling the
# schedule-builder at VA 0x10069BE8, which does `ldr r4,[pc,#524]` -> 0x10AE78EC and then
# walks the struct: [+8]=entry count, [+0x18]=entry-list head; the sibling builder asserts
# `head_addr + schedule_size == p_ram`). The struct holds the head_addr of the RAM buffer
# into which the RTOS writes the live RX schedule the X164 reads.
#
# Usage (all offline; feed it files pulled by `m1_capture.sh peekdump`):
#   1) parse the struct dump to find head_addr / schedule_size / entry list:
#        sched_probe.py struct sched_info_0.bin
#   2) differential-scan the schedule buffer across cadence phases:
#        sched_probe.py diff buf_strong_*.bin buf_dead_*.bin
#
# No device access here. This only reads local dump files passed as arguments.

import sys, struct, glob

PSI_VA = 0x10AE78EC  # p_sched_info global


def u32(b, o): return struct.unpack_from('<I', b, o)[0]


def looks_ram_ptr(v):
    # RTOS live RAM/bss regions observed: 0x104xxxxx, 0x108xxxxx, 0x10Axxxxx, 0x110xxxxx
    return (0x10400000 <= v < 0x10C00000) or (0x11000000 <= v < 0x11200000)


def cmd_struct(path):
    b = open(path, 'rb').read()
    print(f"# p_sched_info @ {PSI_VA:#x}, {len(b)} bytes dumped")
    # print the first 0x40 bytes as annotated u32 fields
    for o in range(0, min(len(b), 0x40), 4):
        v = u32(b, o)
        tag = ''
        if looks_ram_ptr(v):
            tag = '  <-- RAM ptr (head_addr candidate)'
        elif 0 < v < 0x10000:
            tag = '  <-- small int (schedule_size / count candidate)'
        print(f"  +{o:#04x}: {v:#010x}{tag}")
    # heuristic: head_addr is the first RAM-ptr field; schedule_size is a small int whose
    # sum with head_addr is another RAM ptr field value in the struct (the p_ram tail).
    fields = [(o, u32(b, o)) for o in range(0, min(len(b), 0x40), 4)]
    ptrs = [(o, v) for o, v in fields if looks_ram_ptr(v)]
    ints = [(o, v) for o, v in fields if 0 < v < 0x10000]
    print("\n# candidates:")
    for (po, pv) in ptrs:
        for (io, iv) in ints:
            tail = pv + iv
            if any(abs(tail - qv) <= 4 for (qo, qv) in ptrs if qo != po):
                print(f"  head_addr=+{po:#x} ({pv:#x})  schedule_size=+{io:#x} ({iv})"
                      f"  -> tail {tail:#x} matches a struct ptr  [LIKELY]")
    if ptrs:
        print(f"\n# if no match above, scan the buffer at the first RAM ptr:"
              f" head_addr≈{ptrs[0][1]:#x}")
    print("# entry-list head is field +0x18; entry count is field +0x08 (from the disasm).")


def cmd_diff(args):
    # group into two sets by the first glob vs the rest; compare min-length overlap
    strong = sorted(glob.glob(args[0])) if any(c in args[0] for c in '*?[') else [args[0]]
    dead = []
    for a in args[1:]:
        dead += sorted(glob.glob(a)) if any(c in a for c in '*?[') else [a]
    S = [open(f, 'rb').read() for f in strong]
    D = [open(f, 'rb').read() for f in dead]
    n = min(min(len(x) for x in S), min(len(x) for x in D))
    n -= n % 4
    import numpy as np
    A = np.array([np.frombuffer(x[:n], '<u4') for x in S])
    B = np.array([np.frombuffer(x[:n], '<u4') for x in D])
    # a window-control word: stable within each phase, differs between phases
    s_stable = (A.max(0) == A.min(0))
    d_stable = (B.max(0) == B.min(0))
    differ = (A[0] != B[0])
    cand = np.where(s_stable & d_stable & differ)[0]
    print(f"# {len(strong)} strong + {len(dead)} dead dumps, {n} bytes each")
    print(f"# {len(cand)} word(s) stable-per-phase AND differing strong vs dead:")
    for i in cand[:60]:
        print(f"  +{4*i:#06x}: strong {A[0][i]:#010x}  dead {B[0][i]:#010x}")
    if not len(cand):
        print("  (none — schedule buffer is identical across phases => cadence is likely"
              " internal to the X164; use the DSP read path next)")


if __name__ == '__main__':
    if len(sys.argv) < 3 or sys.argv[1] not in ('struct', 'diff'):
        print(__doc__ or "usage: sched_probe.py struct FILE | diff STRONG... DEAD...")
        sys.exit(2)
    if sys.argv[1] == 'struct':
        cmd_struct(sys.argv[2])
    else:
        cmd_diff(sys.argv[2:])
