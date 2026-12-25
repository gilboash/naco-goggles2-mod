#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""g2 full-table LO-park bake for DJI Goggles 2 (ZV900 / Pigeon) fw 10.00.81.97.

SUPERSEDED, kept for the record: do not load an image made with this. offsets_8197.py and docs/G2-FINDINGS.md
found that the RTOS NF spans below miss the real tables. naco does not use it: see bake_m1_8197.py.

Fork of goggles2-port scripts/park_bake_full_8197.py, extended to close the gap
that got the "LO un-parkable" verdict shelved: the old bake carried only the
X164 *base* NF spans (== OpenDJI X164_NF_SLOTS shifted +0x3A0) and LEFT OUT
OpenDJI's X164_EXTRA_NF_SLOTS -- most importantly the 12-entry 5.8 GHz channel
*search list*, which is the table that actively re-steers the LO. This fork adds
those extra spans (OpenDJI --lock-all-tables, shifted to 81.97), so the baked
image == OpenDJI WITH --lock-all-tables.

Receive-only. Builds a PLAINTEXT cp.img for VOLATILE LK mode-0 bringup via
pigeon_bringup.py (never flashes modem-pub_key, never touches OTP/efuse, never
enables TX/PA). Nothing here is persistent; a power cycle restores stock radio fw.

Offset provenance:
  X164: uniform +0x3A0 shift vs OpenDJI 81.84 (desc 0x09A010->0x09A3B0 and both
        limit tables verified exact against this session's decrypted cp.img).
  RTOS: re-derived for 81.97 by goggles2-port (scan-collapse of dense search runs,
        in-range-guarded). RTOS extra spans here use a +0x450 shift (LIMIT_OFF
        0x2BF400->0x2BF850) that is UNVERIFIED as an exact slot map; the in-range
        guard (only values already in [NFMIN..NFMAX] are rewritten) makes adding
        them safe -- a wrong offset simply rewrites nothing, never a flag word.

Attribution: derived from goggles2-port park_bake_full_8197.py (GPL-side project
work) + LAP87/OpenDJI pigeon_patch_analog.py slot analysis (MIT).

Usage:
  # offline slot plan (no key, no firmware needed) -- shows exactly what is pinned:
  python3 park_bake_full2_8197.py --plan [PARK_NF_HEX]
  # real bake (needs pigeon_unpack/repack, the TBIE key dir, a stock 81.97 cp.img,
  # and the compiled RTA7 hook bin):
  python3 park_bake_full2_8197.py --bake --cp dev/cp.img --ogs ogs \
      --hook build/pigeon_rta7_hook_8197.bin --out build/cp_full2_plain.img [PARK_NF_HEX]
"""
import argparse, struct, sys
from pathlib import Path

# --- band / park ------------------------------------------------------------
WIDE_MIN, WIDE_MAX = 0x08EC, 0x0ADF      # 5470.5 .. 5969.5 MHz widened Band 4
NFMIN, NFMAX       = 0x08EC, 0x0ADF
BASE_KHZ           = 5470000
DEFAULT_PARK       = 0x0A3B              # 5805 MHz

# --- cp_X164 (81.97, +0x3A0 vs OpenDJI 81.84) -------------------------------
X164_DESC_OFF    = 0x9A3B0
X164_DESC_ORIG   = (0x09EB, 0x0A80)
X164_LIMIT_OFFS  = (0xE8E30, 0xE8F50)
X164_LIMIT_PAIRS = 5
# base spans (== cont#40 bake; these alone did NOT park the LO)
X164_NF_SPANS = [(0xDECCC,4),(0xE8E58,12),(0xE8F84,4),(0xE8FDC,4),(0xE8FE6,4),(0xE9164,11),(0xEBB68,4)]
# EXTRA spans -- the gap. OpenDJI X164_EXTRA_NF_SLOTS shifted +0x3A0.
X164_EXTRA_NF_SPANS = [
    (0xE8FC4, 11),   # 0x0E8C24.. search run
    (0xE8FE4, 1),    # 0x0E8C44  single
    (0xE8FEE, 4),    # 0x0E8C4E.. search run
    (0xE9044, 26),   # 0x0E8CA4.. trailing search table
    (0xE917C, 12),   # 0x0E8DDC.. **5.8 GHz 12-channel search list** (the LO's escape route)
]

# --- cp_RTOS (81.97, goggles2-port scan-derived) ----------------------------
RTOS_LIMIT_OFF   = 0x2BF850
RTOS_LIMIT_PAIRS = 18
RTOS_NF_SPANS = [(0x2BF01E,22),(0x2BF052,12),(0x2BF074,6),(0x2BF262,39),(0x2BF39A,11),
                 (0x375F36,7),(0x375F5E,6),(0x375F72,6)]
# EXTRA scan spans -- OpenDJI RTOS_EXTRA_NF_SLOTS shifted +0x450 (unverified map;
# in-range-guarded so safe to scan). Only collapses values already in the NF band.
RTOS_EXTRA_NF_SPANS = [
    (0x2BF22C, 9),   # 0x2BEDDC.. region (DDC + DE6/8/A/C neighbours)
    (0x2BF2A6, 13),  # 0x2BEE56.. run
]

def _expand(spans):
    out = []
    for base, cnt in spans:
        out += [base + 2*k for k in range(cnt)]
    return out

def plan(park, lock_all):
    x164 = _expand(X164_NF_SPANS) + (_expand(X164_EXTRA_NF_SPANS) if lock_all else [])
    rtos = _expand(RTOS_NF_SPANS) + (_expand(RTOS_EXTRA_NF_SPANS) if lock_all else [])
    print(f"park nf = {park:#06x}   lock_all_tables = {lock_all}")
    print(f"X164: desc@{X164_DESC_OFF:#x} + {len(X164_LIMIT_OFFS)*X164_LIMIT_PAIRS} limit pairs "
          f"+ {len(x164)} NF slots")
    print(f"      base={len(_expand(X164_NF_SPANS))}  extra(+lock_all)={len(_expand(X164_EXTRA_NF_SPANS))}")
    print(f"RTOS: {RTOS_LIMIT_PAIRS} limit pairs + up to {len(rtos)} NF slots (in-range-guarded)")
    print(f"      base-span-slots={len(_expand(RTOS_NF_SPANS))}  extra-span-slots={len(_expand(RTOS_EXTRA_NF_SPANS))}")
    print("\nNEW vs cont#40 bake (what closes the LO escape route):")
    for base, cnt in X164_EXTRA_NF_SPANS:
        print(f"  X164 {base:#08x} x{cnt}")
    return x164, rtos

def patch_x164(blob, park, lock_all):
    buf = bytearray(blob)
    pre = struct.unpack_from("<HH", buf, X164_DESC_OFF)
    assert pre == X164_DESC_ORIG, f"X164 desc sanity failed: {pre} (wrong fw rev?)"
    struct.pack_into("<HHI", buf, X164_DESC_OFF, WIDE_MIN, WIDE_MAX, BASE_KHZ)
    for base in X164_LIMIT_OFFS:
        for i in range(X164_LIMIT_PAIRS):
            struct.pack_into("<HH", buf, base + 4*i, WIDE_MIN, WIDE_MAX)
    n = 0
    # base spans: unconditional overwrite (variant B x164all -- these are all real slots)
    for off in _expand(X164_NF_SPANS):
        struct.pack_into("<H", buf, off, park); n += 1
    if lock_all:
        for off in _expand(X164_EXTRA_NF_SPANS):
            struct.pack_into("<H", buf, off, park); n += 1
    print(f"  X164: desc + limits + {n} NF slots -> {park:#06x} (lock_all={lock_all})")
    return bytes(buf)

def patch_rtos(blob, hook_bin, park, lock_all, patch_hook):
    buf = bytearray(patch_hook(blob, hook_bin))
    for i in range(RTOS_LIMIT_PAIRS):
        struct.pack_into("<HH", buf, RTOS_LIMIT_OFF + 4*i, WIDE_MIN, WIDE_MAX)
    n = 0
    spans = RTOS_NF_SPANS + (RTOS_EXTRA_NF_SPANS if lock_all else [])
    for off in _expand(spans):
        v = struct.unpack_from("<H", buf, off)[0]
        if NFMIN <= v <= NFMAX:            # in-range guard: never touch flags
            struct.pack_into("<H", buf, off, park); n += 1
    print(f"  RTOS: hook + {RTOS_LIMIT_PAIRS} limit pairs + {n} in-range NF slots -> {park:#06x}")
    return bytes(buf)

def bake(args, park):
    sys.path.insert(0, args.ogs_tools or ".")
    import pigeon_unpack as pu, pigeon_repack as pr
    import pigeon_patch_analog_8197 as P   # provides patch_rtos_hook(blob, hook_bytes)
    key = pu._load_ogs_key(Path(args.ogs), "TBIE-2020-02")
    cp_c = pu.parse_container(Path(args.cp))
    cp_plain = pu.decrypt_container(cp_c, key, verify=True)
    print(f"baking park={park:#06x} into BOTH cores (lock_all={args.lock_all}):")
    rtos = patch_rtos(cp_plain["RTOS"], Path(args.hook).read_bytes(), park, args.lock_all, P.patch_rtos_hook)
    x164 = patch_x164(cp_plain["X164"], park, args.lock_all)
    out = pr.repack_container(cp_c, key, chunk_overrides={"RTOS": rtos, "X164": x164}, plaintext=True)
    Path(args.out).parent.mkdir(parents=True, exist_ok=True)
    Path(args.out).write_bytes(out)
    print("wrote", args.out)

def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("park", nargs="?", default=hex(DEFAULT_PARK), help="park NF word, hex (default 0xA3B = 5805 MHz)")
    ap.add_argument("--plan", action="store_true", help="print slot plan only; no key/firmware needed")
    ap.add_argument("--bake", action="store_true", help="build the plaintext cp.img")
    ap.add_argument("--no-lock-all", dest="lock_all", action="store_false", help="reproduce the old cont#40 bake (base spans only)")
    ap.add_argument("--cp"); ap.add_argument("--ogs"); ap.add_argument("--ogs-tools")
    ap.add_argument("--hook"); ap.add_argument("--out", default="build/cp_full2_plain.img")
    ap.set_defaults(lock_all=True)
    args = ap.parse_args(argv)
    park = int(args.park, 16)
    if park < NFMIN or park > NFMAX:
        raise SystemExit(f"park {park:#x} outside widened Band 4 [{NFMIN:#x}..{NFMAX:#x}]")
    if args.plan or not args.bake:
        plan(park, args.lock_all); return 0
    for req in ("cp", "ogs", "hook"):
        if not getattr(args, req):
            raise SystemExit(f"--bake needs --{req}")
    bake(args, park); return 0

if __name__ == "__main__":
    raise SystemExit(main())
