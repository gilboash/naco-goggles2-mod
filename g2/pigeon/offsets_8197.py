#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""VERIFIED Pigeon (ZV900) offsets for DJI Goggles 2 fw 10.00.81.97.

Ground truth, re-derived 2026-12-20 against THIS device's own decrypted cp.img
(OpenDJI pigeon_unpack extract == decrypt_container, both byte-identical to the
prior session's stored blobs; sha cp_RTOS=f4e23c5b.., cp_X164=fde3c932..).

WHY THIS FILE EXISTS: the inherited goggles2-port "finalized" offsets
(docs/GOGGLES2-OFFSETS-8197.md, pigeon_patch_analog_8197.py, park_bake_full_8197.py)
DO NOT MATCH this blob. Evidence:
  - They put the X164 band4 descriptor at 0x9A3B0 ("single occurrence"); the real
    unique (0x09EB,0x0A80) pair is at 0x985B0, and 0x9A3B0 is all zero. derive_8197.py's
    OWN scan prints 0x985B0 while a hardcoded line claims 0x9A3B0 -> transcription error.
  - They put the RTOS hook `bl` at 0x586AC; the real unique `52 f0 ff eb` is at 0x586B8
    (+0xC), and its original target is 0x10074808 (= 0x100747FC + 0xC), not 0x100747FC.
  - park_bake RTOS NF spans (0x2BF01E..) miss the real in-band clusters entirely.
Do NOT trust the inherited values. Use these.

Chunk sizes (both unpackers agree): cp_RTOS = 3,712,468 B ; cp_X164 = 986,560 B.
RTOS load VA 0x10020000 ; X164 load VA 0x12804000.
HW addrs (byte-identical DTB/M0IM vs 70.96, carry): RXDFE 0xFAD40000, IQ8 ring
0x0F000000, mailbox 0x0F800000.
"""

RTOS_LOAD_VA = 0x10020000
X164_LOAD_VA = 0x12804000

# ---- RTOS RTA7 hook  (VERIFIED on this blob) -------------------------------
RTOS_HOOK_CALL_OFF  = 0x586B8          # unique `52 f0 ff eb` (= `bl 0x10074808`)
RTOS_HOOK_CALL_ORIG = b"\x52\xf0\xff"  # low 3 bytes; byte+3 = 0xEB (BL opcode)
RTOS_HOOK_ORIG_TGT  = 0x10074808       # original callee the hook must tail-call
RTOS_HOOK_BIN_OFF   = 0x25D560         # hook body placement (file)
RTOS_HOOK_BIN_VA    = RTOS_LOAD_VA + RTOS_HOOK_BIN_OFF   # 0x1027D560
# confirmed all-zero exec zero-run containing the body: file 0x25D1A8 len 0x28B8
RTOS_HOOK_ZERORUN   = (0x25D1A8, 0x28B8)
RTOS_HOOK_MAX_BYTES = 0x1000

# ---- X164 band limit table  (VERIFIED) -------------------------------------
# Contiguous sub-band [min,max] u16 entries on an 8-byte stride; band4 = the one
# whose pair is the stock (0x09EB,0x0A80) = 5725.5-5874 MHz.
X164_BAND4_DESC_OFF    = 0x985B0
X164_BAND4_ORIG_PREFIX = (0x09EB, 0x0A80)       # stock min,max
X164_BAND4_BASE_KHZ    = 5725500
X164_BAND_ENTRY_STRIDE = 0x8
# neighbouring sub-bands (for reference): 0x985A8=(0x08EC,0x09EA), 0x985B8=(0x0A81,0x0AB3)

# widen targets (OpenDJI band4 widening): 5470.5 .. 5969.5 MHz
WIDE_MIN, WIDE_MAX, WIDE_BASE_KHZ = 0x08EC, 0x0ADF, 5470000
# stock band4 NF range (for in-band cluster scans)
NF_STOCK_MIN, NF_STOCK_MAX = 0x09EB, 0x0A80

# ---- OPEN (NOT YET RESOLVED): X164 channel search list ---------------------
# The table the X164 DSP sweeps to (re)acquire a 5.8 GHz channel -- the one whose
# entries must be pinned to the park channel to stop the LO wandering. derive_8197
# finds 90+ in-band u16 clusters in cp_X164; the dense 118-125-slot ones are almost
# certainly cal/gain tables, not channel lists. Disambiguation needs one of:
#   (a) OpenDJI's decrypted 81.84 cp_X164 to diff structurally (their list = 0x0E8DDC,
#       12 entries) -> map the corresponding 81.97 table;
#   (b) X164 DSP disassembly of the search routine;
#   (c) guarded live RF test.
# Until resolved, do a HOOK-ONLY (M1) bring-up (VTX in stock band4 5725-5874 MHz),
# which needs none of this.  see bake_m1_8197.py
X164_RTOS_INBAND_CLUSTERS = [  # candidates only, NOT pinned yet
    ("RTOS", 0x2BEC84, 8), ("RTOS", 0x2BECA0, 12), ("RTOS", 0x2BECC2, 6),
    ("RTOS", 0x2BEEB0, 13), ("RTOS", 0x2BEFCE, 11), ("RTOS", 0x2BF484, 48),
]
