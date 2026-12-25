#!/usr/bin/env python3
"""Runs the built tune hook (pigeon_rta7_hook_tune.c -> tune.bin) in an ARM emulator. usage: hook_tune_test.py tune.bin"""
import struct, sys
from unicorn import *
from unicorn.arm_const import *
HOOK, ORIG, MB, CTX = 0x1027D560, 0x10074808, 0x0F800000, 0x11150444
code = open(sys.argv[1], 'rb').read()
def run(cmd, a, b, pair):
    u = Uc(UC_ARCH_ARM, UC_MODE_ARM); u.ctl_set_cpu_model(UC_CPU_ARM_CORTEX_A7)
    for base in (0x10000000, 0x10200000, 0x11100000, 0x0F800000): u.mem_map(base, 0x100000)
    u.mem_map(0x20000000, 0x10000)
    u.mem_write(HOOK, code); u.mem_write(ORIG, struct.pack('<I', 0xE12FFF1E))          # the replaced call: bx lr
    u.mem_write(CTX, b'\x11' * 64); u.mem_write(CTX + 8, struct.pack('<HH', *pair))
    u.mem_write(MB, struct.pack('<6I', 7, 0, cmd, a, b, 99))
    regs = [UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3, UC_ARM_REG_R4, UC_ARM_REG_R5, UC_ARM_REG_R6, UC_ARM_REG_R7, UC_ARM_REG_R8, UC_ARM_REG_R12]
    for i, r in enumerate(regs): u.reg_write(r, 0x1000 + i)
    u.reg_write(UC_ARM_REG_SP, 0x20008000); u.reg_write(UC_ARM_REG_LR, 0x10000100); w = []
    u.hook_add(UC_HOOK_MEM_WRITE, lambda uc, t, ad, sz, v, d: w.append((ad, sz, v)))
    u.emu_start(HOOK, 0x10000100, count=20000)
    assert u.reg_read(UC_ARM_REG_PC) == 0x10000100, 'did not return'
    assert u.reg_read(UC_ARM_REG_SP) == 0x20008000 and [u.reg_read(r) for r in regs] == [0x1000 + i for i in range(10)], 'registers changed'
    outside = [x for x in w if not (0x20000000 <= x[0] < 0x20010000 or MB <= x[0] < MB + 0x2000)]
    m = struct.unpack('<6I', u.mem_read(MB, 24)); return m, struct.unpack('<HH', u.mem_read(CTX + 8, 4)), outside, struct.unpack('<I', u.mem_read(MB + 0x1000, 4))[0]
n = 0
def ok(c, what):
    global n; n += 1; assert c, what
m, p, o, _ = run(0, 0, 0, (2656, 2656)); ok(m[0] == 8 and m[1] == 0x50494732 and p == (2656, 2656) and not o, 'idle')
for nf in (2284, 2471, 2656, 2730, 2739):
    m, p, o, _ = run(5, nf, 0, (2560, 2626)); ok(m[2] == 0 and m[5] == 0 and p == (nf, nf) and [x[:2] for x in o] == [(CTX + 8, 2), (CTX + 10, 2)], nf)
m, p, o, _ = run(5, 2560, 2626, (2471, 2471)); ok(m[5] == 0 and p == (2560, 2626), 'restore')
for a, b in ((2283, 0), (2740, 0), (0, 0), (65535, 0), (2656, 2740), (2656, 70000)):
    m, p, o, _ = run(5, a, b, (2560, 2626)); ok(m[5] == 1 and m[2] == 0 and p == (2560, 2626) and not o, ('refuse', a, b))
for q in ((1020, 1060), (0, 0), (2560, 1060)):
    m, p, o, _ = run(5, 2656, 0, q); ok(m[5] == 2 and p == q and not o, ('wrong place', q))
m, p, o, v = run(1, CTX + 8, 1, (2560, 2626)); ok(v == 2560 | 2626 << 16 and not o, 'peek')
print(n, 'checks, 0 failed')
