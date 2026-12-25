#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""M1 (hook-only) volatile image bake for G2 fw 10.00.81.97 — VERIFIED offsets.

Installs ONLY the cp_RTOS RTA7 IQ hook + the normal.img Pigeon-ADB patch. NO X164
band/NF edits, so it needs none of the unresolved channel-list RE: it relies on the
radio tuning normally to a VTX inside stock Band 4 (5725-5874 MHz). This is the
right first bring-up to prove the 81.97 capture path with CORRECT offsets (the
inherited ones were wrong; see offsets_8197.py).

Receive-only. Plaintext output for VOLATILE LK mode-0 bringup via pigeon_bringup.py
(never flashes modem-pub_key / OTP; no TX/PA). A power cycle restores stock radio fw.

Deps (pass --tools): OpenDJI pigeon_unpack.py / pigeon_repack.py (MIT). Key via --ogs
(dji-firmware-tools dir holding dji_imah_fwsig.py) or PIGEON_TBIE_KEY.

Usage:
  python3 bake_m1_8197.py --vendor-dir <dir w/ cp.img normal.img info.img> \
      --hook build-m1/pigeon_rta7_hook_m1.bin --tools <mods> --ogs <ogs> --out <outdir>
"""
import argparse, os, struct, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import offsets_8197 as O


def arm_bl_imm(src_va: int, dst_va: int) -> bytes:
    """Low 3 bytes of ARM `bl dst` at src_va (opcode byte 0xEB stays at +3)."""
    off = (dst_va - (src_va + 8)) >> 2
    imm24 = off & 0xFFFFFF
    return bytes((imm24 & 0xFF, (imm24 >> 8) & 0xFF, (imm24 >> 16) & 0xFF))


def install_hook(rtos: bytes, hook_bin: bytes) -> bytes:
    if len(hook_bin) > O.RTOS_HOOK_MAX_BYTES:
        raise ValueError(f"hook too large: {len(hook_bin)} > {O.RTOS_HOOK_MAX_BYTES}")
    buf = bytearray(rtos)
    got = bytes(buf[O.RTOS_HOOK_CALL_OFF:O.RTOS_HOOK_CALL_OFF + 3])
    if got != O.RTOS_HOOK_CALL_ORIG:
        raise ValueError(f"RTOS hook-site mismatch at {O.RTOS_HOOK_CALL_OFF:#x}: {got.hex()} "
                         f"(expected {O.RTOS_HOOK_CALL_ORIG.hex()}) -- wrong fw?")
    if buf[O.RTOS_HOOK_CALL_OFF + 3] != 0xEB:
        raise ValueError(f"byte+3 at hook site is {buf[O.RTOS_HOOK_CALL_OFF+3]:#x}, expected 0xEB (BL)")
    region = buf[O.RTOS_HOOK_BIN_OFF:O.RTOS_HOOK_BIN_OFF + len(hook_bin)]
    if any(region):
        raise ValueError(f"hook body region {O.RTOS_HOOK_BIN_OFF:#x} not all-zero")
    # redirect bl -> hook body VA (keep opcode byte 0xEB at +3); place body
    src_va = O.RTOS_LOAD_VA + O.RTOS_HOOK_CALL_OFF
    buf[O.RTOS_HOOK_CALL_OFF:O.RTOS_HOOK_CALL_OFF + 3] = arm_bl_imm(src_va, O.RTOS_HOOK_BIN_VA)
    buf[O.RTOS_HOOK_BIN_OFF:O.RTOS_HOOK_BIN_OFF + len(hook_bin)] = hook_bin
    patched = bytes(buf[O.RTOS_HOOK_CALL_OFF:O.RTOS_HOOK_CALL_OFF + 4])
    print(f"  RTOS hook: bl @ {O.RTOS_HOOK_CALL_OFF:#x} -> {O.RTOS_HOOK_BIN_VA:#x} "
          f"(bytes {patched.hex()}); body {len(hook_bin)}B @ {O.RTOS_HOOK_BIN_OFF:#x}; "
          f"orig callee {O.RTOS_HOOK_ORIG_TGT:#x}")
    return bytes(buf)


PAIR58_OFF = 0x1F73F8      # RTOS VA 0x102173F8: the 5.8 GHz search pair, (2560, 2626)
PAIR58_STOCK = struct.pack("<4I", 0xE3000A00, 0xE1C400B8, 0xE3000A42, 0xE1C400BA)


def pin_search_pair(rtos: bytes, nf: int) -> bytes:
    """Make both 5.8 GHz search channels `nf`.

    Allowed range: the X164 frequency table at file 0x985a8 (2284..2538, 2539..2688, 2689..2739).
    Only 2626 has been run on the device; any other value needs its own approval first.
    """
    if not 2284 <= nf <= 2739:
        raise ValueError(f"nf {nf}: outside the DSP frequency table (2284..2739)")
    if rtos[PAIR58_OFF:PAIR58_OFF + 16] != PAIR58_STOCK:
        raise ValueError("search-pair bytes mismatch -- wrong fw?")
    buf = bytearray(rtos)
    struct.pack_into("<I", buf, PAIR58_OFF, 0xE3000000 | nf)
    struct.pack_into("<I", buf, PAIR58_OFF + 8, 0xE3000000 | nf)
    print(f"  search pair @ {PAIR58_OFF:#x}: (2560, 2626) -> ({nf}, {nf})")
    return bytes(buf)


SEARCH6_OFF = 0x1F73B0      # RTOS VA 0x102173B0: `mov r0, #2`, stored at search context +6 and sent to the DSP next to the channel pair
SEARCH6_SITE = struct.pack("<3I", 0xE3A00002, 0xE5C40006, 0xE3550003)      # mov r0,#2; strb r0,[r4,#6]; cmp r5,#3


def search_byte(rtos: bytes, v: int) -> bytes:
    """Send `v` in place of the constant 2 in the search request. Meaning not proven, probably the channel count. 1 makes the DSP assert at start (2026-12-24)."""
    if v not in (1, 2):
        raise ValueError("search byte: 1 or 2")
    if rtos[SEARCH6_OFF:SEARCH6_OFF + 12] != SEARCH6_SITE:
        raise ValueError("search-byte site mismatch -- wrong fw?")
    buf = bytearray(rtos); buf[SEARCH6_OFF] = v
    print(f"  search request byte @ {SEARCH6_OFF:#x}: 2 -> {v}")
    return bytes(buf)


GAIN_OFF = (0xA68FC, 0xA6A0A)   # X164: two coarse receive gain lists, 45 rows of (level dB int16, front-end step u16, fine u16), -80..+8 dB
GAIN_ROWS = 45
# Two finer monotonic gain ladders beside them, rows of (level dB int16, step u16, vga u16, fine u16): the search's RX AGC ladder candidates.
# The first is cut in two by the 32-byte header of a load block at 0xA6580 (inside its row for -36), which must stay as it is.
LADDERS = ((0xA652C, 59, -46, 12), (0xA6724, 59, -46, 12))
BLOCK_HDR = (0xA6580, 32)


def flat_gain(x164: bytes, level: int) -> bytes:
    """Hold the receive gain: give every row of all four RX gain tables the gain of its stock row for `level` dB (level column untouched).

    DJI's link search steps the gain in three steps ~28 dB apart; with one gain in every row the steps should flatten. The two coarse lists
    at 0xA68FC had no effect on the device (2026-12-24); the two ladders at 0xA65A4/0xA6724 are the fuller monotonic candidates. NOT a blind
    write: the running DSP is never touched -- this edits the image before boot, volatile, stock again at the next radio restart.
    """
    if level % 2 or not -80 <= level <= 8:
        raise ValueError("level: even, -80..8")
    buf = bytearray(x164)
    for off in GAIN_OFF:
        rows = [struct.unpack_from("<hHH", buf, off + 6 * i) for i in range(GAIN_ROWS)]
        if [r[0] for r in rows] != list(range(-80, 10, 2)) or rows[0][1:] != (0, 0x16) or any(r[1] > 4 or r[2] > 0x16 for r in rows):
            raise ValueError(f"gain list mismatch at {off:#x} -- wrong fw?")
        _, step, fine = rows[(level + 80) // 2]
        for i in range(GAIN_ROWS):
            struct.pack_into("<HH", buf, off + 6 * i + 2, step, fine)
        print(f"  coarse list @ {off:#x}: all {GAIN_ROWS} rows -> step {step}, fine {fine:#x} (stock row {level} dB)")
    h0, hn = BLOCK_HDR
    if struct.unpack_from("<2I", buf, h0) != (2, 0x1000):
        raise ValueError("load block header not where expected -- wrong fw?")
    for off, n, lo, hi in LADDERS:
        at = [o if off > h0 or o < h0 else o + hn for o in range(off, off + 8 * n, 2)]     # file offset of every 16-bit word
        w = [struct.unpack_from("<H", buf, o)[0] for o in at]
        if [(x ^ 0x8000) - 0x8000 for x in w[::4]] != list(range(lo, hi + 1)) or any(w[k + 4:k + 8][1:] <= w[k:k + 4][1:] for k in range(0, 4 * n - 4, 4)):
            raise ValueError(f"gain ladder mismatch at {off:#x} -- wrong fw?")
        pick = max(lo, min(hi, level)); gain = w[4 * (pick - lo) + 1:4 * (pick - lo) + 4]
        for k, o in enumerate(at):
            if k % 4:
                struct.pack_into("<H", buf, o, gain[k % 4 - 1])
        print(f"  gain ladder @ {off:#x}: all {n} rows -> {gain} (stock row {pick} dB)")
    return bytes(buf)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--vendor-dir", required=True, type=Path)
    ap.add_argument("--hook", required=True, type=Path)
    ap.add_argument("--tools", required=True, help="dir with pigeon_unpack.py/pigeon_repack.py")
    ap.add_argument("--ogs", help="dji-firmware-tools dir (dji_imah_fwsig.py)")
    ap.add_argument("--key-hex")
    ap.add_argument("--pin-pair", type=int, metavar="NF", help="set both 5.8 GHz search channels to NF (see tools/channel_map.py)")
    ap.add_argument("--flat-gain", type=int, metavar="DB", help="one receive gain in every row: the stock row for DB (even, -80..8); untested")
    ap.add_argument("--search-byte", type=int, metavar="V", help="1: replace the constant 2 beside the search channels; the DSP crashes with it")
    ap.add_argument("--out", required=True, type=Path)
    a = ap.parse_args(argv)
    sys.path.insert(0, a.tools)
    import pigeon_unpack as pu, pigeon_repack as pr
    raw = a.key_hex or os.environ.get("PIGEON_TBIE_KEY")
    key = bytes.fromhex(raw.replace("0x", "")) if raw else pu._load_ogs_key(Path(a.ogs), "TBIE-2020-02")
    a.out.mkdir(parents=True, exist_ok=True)
    hook = a.hook.read_bytes()

    cp_c = pu.parse_container(a.vendor_dir / "cp.img")
    cp = pu.decrypt_container(cp_c, key, verify=True)
    print("M1 bake (hook-only, no X164/NF edits):")
    rtos = install_hook(cp["RTOS"], hook)
    if a.pin_pair is not None:
        rtos = pin_search_pair(rtos, a.pin_pair)
    if a.search_byte is not None:
        rtos = search_byte(rtos, a.search_byte)
    chunks = {"RTOS": rtos}
    if a.flat_gain is not None:
        chunks["X164"] = flat_gain(cp["X164"], a.flat_gain)
    (a.out / "cp_m1_plain.img").write_bytes(
        pr.repack_container(cp_c, key, chunk_overrides=chunks, plaintext=True))

    nm_c = pu.parse_container(a.vendor_dir / "normal.img")
    nm = pu.decrypt_container(nm_c, key, verify=True)
    lrfs = pr.build_adb_patched_lrfs(nm["LRFS"])
    (a.out / "normal_adb_plain.img").write_bytes(
        pr.repack_container(nm_c, key, chunk_overrides={"LRFS": lrfs}, plaintext=True))

    info_c = pu.parse_container(a.vendor_dir / "info.img")
    (a.out / "info_plain.img").write_bytes(pr.repack_container(info_c, key, plaintext=True))
    for n in ("cp_m1_plain.img", "normal_adb_plain.img", "info_plain.img"):
        print(f"  wrote {a.out / n} ({(a.out / n).stat().st_size} B)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
