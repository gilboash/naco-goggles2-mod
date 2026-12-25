#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Full-mode volatile bake for G2 fw 10.00.81.97: RTA7 hook + channel PIN.

Boot-time channel pin. OpenDJI's finding (g2-analog.md): the CEVA X164 caches its
channel in private TCM at boot, so runtime CMD_SET_NF cannot retune -- the channel
MUST be baked into cp.img before the LK reload. OpenDJI never finished this for
81.97 (pigeon_patch_analog_8197.py left RTOS/X164 NF slots empty). This baker pins
the channel/scan/search tables we CONTENT-VERIFIED on our own 81.97 blob to the
target nf, so the radio boots tuned to one in-band analog channel.

The pinned tables are the clean 20-unit scan grids, the per-channel tables, and the
symmetric center-expanding acquisition-search tables. We deliberately DO NOT touch
the (min,max) band-edge tables (pinning those would collapse the band). Target must
be inside stock Band 4 (5725-5874 MHz); no band widen needed.

Receive-only, volatile (power cycle restores stock). Reuses bake_m1_8197.install_hook.

Usage:
  python3 bake_full_8197.py --vendor-dir <dir> --hook <hook.bin> --tools <mods> \
      --ogs <ogs> --freq 5843 --out <outdir>
"""
import argparse, os, struct, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import offsets_8197 as O
from bake_m1_8197 import install_hook

# Content-verified on OUR 81.97 cp chunks (file offset, u16 count). In-band NF tables.
# Verified values (stock): X164 0xDC836 = 20-unit grid 5735..5874; 0xE6EC8/RTOS 0x2BEFCE
# = symmetric pairs about band centre (acquisition sweep); RTOS 0x2BEC84 = per-channel.
X164_PIN_TABLES = ((0x0DC836, 8), (0x0E6D70, 13), (0x0E6EC8, 12), (0x0E9848, 4))
RTOS_PIN_TABLES = ((0x2BEC84, 8), (0x2BECA0, 12), (0x2BECC2, 6),
                   (0x2BEEB0, 13), (0x2BEFCE, 11))
BAND4_NF_MIN, BAND4_NF_MAX = 0x09EB, 0x0A80          # stock Band 4 (5725..5874 MHz)


def freq_to_nf(mhz: int) -> int:
    # daemon convention: nf = 2284 + (MHz - 5470); 1 unit == 1 MHz
    return 2284 + (mhz - 5470)


def pin_tables(chunk: bytes, tables, nf: int, name: str) -> bytes:
    buf = bytearray(chunk)
    total = 0
    for off, cnt in tables:
        before = [struct.unpack_from("<H", buf, off + 2 * i)[0] for i in range(cnt)]
        if not all(BAND4_NF_MIN <= v <= BAND4_NF_MAX for v in before):
            raise ValueError(f"{name} table {off:#x} x{cnt} not all in-band: "
                             f"{[hex(v) for v in before]} -- blob/offset mismatch")
        for i in range(cnt):
            struct.pack_into("<H", buf, off + 2 * i, nf)
        total += cnt
        print(f"  {name} pin {off:#08x} x{cnt}: {[hex(v) for v in before[:4]]}... -> {nf:#x}")
    print(f"  {name}: pinned {total} slots to {nf:#x}")
    return bytes(buf)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--vendor-dir", required=True, type=Path)
    ap.add_argument("--hook", required=True, type=Path)
    ap.add_argument("--tools", required=True)
    ap.add_argument("--ogs")
    ap.add_argument("--key-hex")
    ap.add_argument("--freq", type=int, default=5843, help="park centre MHz (in stock Band 4)")
    ap.add_argument("--out", required=True, type=Path)
    a = ap.parse_args(argv)
    if not (5725 <= a.freq <= 5874):
        sys.exit(f"--freq {a.freq} outside stock Band 4 5725-5874")
    nf = freq_to_nf(a.freq)
    sys.path.insert(0, a.tools)
    import pigeon_unpack as pu, pigeon_repack as pr
    raw = a.key_hex or os.environ.get("PIGEON_TBIE_KEY")
    key = bytes.fromhex(raw.replace("0x", "")) if raw else pu._load_ogs_key(Path(a.ogs), "TBIE-2020-02")
    a.out.mkdir(parents=True, exist_ok=True)
    hook = a.hook.read_bytes()

    cp_c = pu.parse_container(a.vendor_dir / "cp.img")
    cp = pu.decrypt_container(cp_c, key, verify=True)
    print(f"Full bake (hook + channel pin -> {a.freq} MHz = nf {nf:#x}):")
    rtos = install_hook(cp["RTOS"], hook)
    rtos = pin_tables(rtos, RTOS_PIN_TABLES, nf, "RTOS")
    x164 = pin_tables(cp["X164"], X164_PIN_TABLES, nf, "X164")
    (a.out / "cp_full_plain.img").write_bytes(
        pr.repack_container(cp_c, key, chunk_overrides={"RTOS": rtos, "X164": x164}, plaintext=True))

    nm_c = pu.parse_container(a.vendor_dir / "normal.img")
    nm = pu.decrypt_container(nm_c, key, verify=True)
    lrfs = pr.build_adb_patched_lrfs(nm["LRFS"])
    (a.out / "normal_adb_plain.img").write_bytes(
        pr.repack_container(nm_c, key, chunk_overrides={"LRFS": lrfs}, plaintext=True))

    info_c = pu.parse_container(a.vendor_dir / "info.img")
    (a.out / "info_plain.img").write_bytes(pr.repack_container(info_c, key, plaintext=True))
    for n in ("cp_full_plain.img", "normal_adb_plain.img", "info_plain.img"):
        print(f"  wrote {a.out / n} ({(a.out / n).stat().st_size} B)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
