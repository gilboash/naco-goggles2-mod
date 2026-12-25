#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Lock-all volatile bake for G2 fw 10.00.81.97: RTA7 hook + widened band limits +
every content-verified 5.8 GHz channel/search list pinned to one channel.

Why: the plain pin (bake_full_8197.py) left the radio cycling between frequencies
(~0.5 s on / ~0.5 s off). OpenDJI saw the same on 81.84 and, besides pinning, WIDENS
the band-limit tables to 5470-5969 MHz (pigeon_patch_analog.py, --lock-all-tables;
MIT, (c) 2026 LAP87). This baker reproduces that recipe on OUR 81.97 offsets, found
by content (see G2-FINDINGS.md):
  X164 band descriptor   0x0985B0  (min,max,base_kHz)  stock (0x09EB,0x0A80,5725500)
  X164 limit pairs       0x0E69B8, 0x0E6AD8  5 pairs each (0x120 apart, as in 81.84)
  RTOS window pairs      0x2BF484  24 pairs
  + all lists from bake_full_8197 + ten X164 20 MHz grids, a Raceband list and two
    short lists that the plain pin missed.
Every slot is checked against its expected stock content before it is written.

Receive-only, volatile (power cycle restores stock).
  python3 bake_lockall_8197.py --vendor-dir <dir> --hook <hook.bin> --tools <mods> \
      --ogs <ogs> --freq 5843 --out <outdir>
"""
import argparse, os, struct, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
from bake_m1_8197 import install_hook
from bake_full_8197 import X164_PIN_TABLES, RTOS_PIN_TABLES, freq_to_nf, pin_tables

X164_EXTRA_PIN = tuple((0x0E6B0C + d, 8) for d in (0x00, 0x28, 0x50, 0x88, 0xD8, 0x11C, 0x150, 0x188, 0x1B0)) + \
    ((0x0E6CF4, 10), (0x0E69EC, 6), (0x0E9958, 3), (0x0E9966, 3))
X164_DESC = 0x0985B0
X164_LIMITS = ((0x0E69B8, 5), (0x0E6AD8, 5))
RTOS_LIMITS = ((0x2BF484, 24),)
WIDE_MIN, WIDE_MAX = 0x08EC, 0x0ADF                    # 5470..5969 MHz (OpenDJI)
WIDE_BASE_KHZ = 5725500 - (0x09EB - WIDE_MIN) * 1000  # keep stock nf->kHz mapping


def widen_pairs(chunk: bytes, tables, name: str) -> bytes:
    buf = bytearray(chunk)
    for off, npairs in tables:
        for i in range(npairs):
            lo, hi = struct.unpack_from("<HH", buf, off + 4 * i)
            if not (0x09D0 <= lo < hi <= 0x0A90):
                raise ValueError(f"{name} limit {off:#x}[{i}] = ({lo:#x},{hi:#x}) not a stock 5.8 GHz window")
            struct.pack_into("<HH", buf, off + 4 * i, WIDE_MIN, WIDE_MAX)
        print(f"  {name} widen {off:#08x} x{npairs} pairs -> ({WIDE_MIN:#x},{WIDE_MAX:#x})")
    return bytes(buf)


def widen_desc(x164: bytes) -> bytes:
    buf = bytearray(x164)
    got = struct.unpack_from("<HHI", buf, X164_DESC)
    if got != (0x09EB, 0x0A80, 5725500):
        raise ValueError(f"X164 descriptor @{X164_DESC:#x} = {got}, expected stock Band 4")
    struct.pack_into("<HHI", buf, X164_DESC, WIDE_MIN, WIDE_MAX, WIDE_BASE_KHZ)
    print(f"  X164 descriptor {got} -> ({WIDE_MIN:#x},{WIDE_MAX:#x},{WIDE_BASE_KHZ})")
    return bytes(buf)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--vendor-dir", required=True, type=Path)
    ap.add_argument("--hook", required=True, type=Path)
    ap.add_argument("--tools", required=True)
    ap.add_argument("--ogs")
    ap.add_argument("--key-hex")
    ap.add_argument("--freq", type=int, required=True, help="channel MHz (5650-5950)")
    ap.add_argument("--out", required=True, type=Path)
    a = ap.parse_args(argv)
    if not (5650 <= a.freq <= 5950):
        sys.exit(f"--freq {a.freq} outside 5650-5950")
    nf = freq_to_nf(a.freq)
    sys.path.insert(0, a.tools)
    import pigeon_unpack as pu, pigeon_repack as pr
    raw = a.key_hex or os.environ.get("PIGEON_TBIE_KEY")
    key = bytes.fromhex(raw.replace("0x", "")) if raw else pu._load_ogs_key(Path(a.ogs), "TBIE-2020-02")
    a.out.mkdir(parents=True, exist_ok=True)

    cp_c = pu.parse_container(a.vendor_dir / "cp.img")
    cp = pu.decrypt_container(cp_c, key, verify=True)
    print(f"Lock-all bake (hook + widen + pin -> {a.freq} MHz = nf {nf:#x}):")
    rtos = install_hook(cp["RTOS"], a.hook.read_bytes())
    rtos = widen_pairs(rtos, RTOS_LIMITS, "RTOS")
    rtos = pin_tables(rtos, RTOS_PIN_TABLES, nf, "RTOS")
    x164 = widen_desc(cp["X164"])
    x164 = widen_pairs(x164, X164_LIMITS, "X164")
    x164 = pin_tables(x164, X164_PIN_TABLES + X164_EXTRA_PIN, nf, "X164")
    (a.out / "cp_full_plain.img").write_bytes(
        pr.repack_container(cp_c, key, chunk_overrides={"RTOS": rtos, "X164": x164}, plaintext=True))

    nm_c = pu.parse_container(a.vendor_dir / "normal.img")
    nm = pu.decrypt_container(nm_c, key, verify=True)
    (a.out / "normal_adb_plain.img").write_bytes(
        pr.repack_container(nm_c, key, chunk_overrides={"LRFS": pr.build_adb_patched_lrfs(nm["LRFS"])}, plaintext=True))
    info_c = pu.parse_container(a.vendor_dir / "info.img")
    (a.out / "info_plain.img").write_bytes(pr.repack_container(info_c, key, plaintext=True))
    for n in ("cp_full_plain.img", "normal_adb_plain.img", "info_plain.img"):
        print(f"  wrote {a.out / n} ({(a.out / n).stat().st_size} B)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
