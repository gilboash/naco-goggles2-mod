# NACO G3 → G2 analog port plan (plan of record)

Target: own DJI Goggles 2, rooted on fw **V01.05** (`e3t_zv900`), staying on 1.05.
Ground rules (carried from the G3 work): **own device only, receive-only, never
transmit, read-only diagnostics to the radio (no guessed tune/write commands),
RAM-only / reboot-reversible before anything persistent.** G2 work lives only in
`g2/` and never touches `goggles/` (the same separation the N3 port used).

This file is the plan the user built, adopted as the record. It supersedes the
earlier `docs/G2-ANALOG-PLAN.md` and the verity-reflash idea (dropped: too risky,
and unnecessary for a RAM-only approach).

## The one seam that matters

The decoder consumes a sample stream and emits a canvas. The port is defined
around this boundary (`decoder/g3_analog.h`):

- **IN, option A (raw I/Q):** `g3_analog_process_tail(raw, nbytes, st)` — 8-byte
  pairs, 15.36 MSPS, host-side demod.
- **IN, option B (radio FM):** `g3_analog_process_fm(fm, n, st)` /
  `g3_live_strip(...)` — int8 FM, 127 = π/sample, 15.36 MSPS (needs a radio-side
  FM hook, the G2 analogue of `CMD_IQ_FIELD_FM`).
- **OUT:** `g3_analog_blit()` → 640×360 ARGB → `struct sdr_canvas_hdr` + pixels →
  canvas file → NACO display-hook.

Everything below this seam is radio-agnostic and ports unchanged.

## Carries over to G2 unchanged (copied into g2/)

| Component | Files | Notes |
|---|---|---|
| Analog decoder | `decoder/g3_analog.c/.h`, `g3_live.h`, `live_canvas.h` | pure DSP; NTSC/PAL, sync, field-merge (GPL-3.0) |
| Canvas/IPC contract | `struct sdr_canvas_hdr`, canvas file, `/data/local/tmp/odji/*` | keep byte-identical so UI/mods are reused |
| UI / display-hook | from `goggles/naco/*` + OpenDJI mods | adapt hook point for G2 (see risks) |
| Replay/test harness | `goggles/tools/g3_replay*` | validate decoder off-device |

## Must be written for G2 (the Pigeon backend)

All Sparrow2-specific logic (in G3's `daemon/s2_sdr_daemon.c`) sits behind the
new vtable (`daemon/radio_backend.h`):
- usbfs transport + the `odji_req`/`odji_rsp` protocol with the `CMD_*` opcodes.
- Capture: `CMD_IQ_ARM_ONLY` + `CMD_READ_MEM` from `IQ_RAM_BASE`, and/or
  `CMD_IQ_FIELD_FM`.
- Tune / gain / scan.

Key fact: the `CMD_IQ_*` opcodes are **not stock** — on G3 they are implemented
by the OpenDJI-Analog CP hook inside Sparrow2. The G2 equivalent (a Pigeon
RTA7/AP hook) is the unknown, and the evidence (Yarden's architecture doc) says
G2 is the "write a hook" case, not the best-case raw-IQ read.

## Step 1 — Backend vtable (offline, no device)
Extract a `radio_backend_t` (see `daemon/radio_backend.h`) so the radio is
swappable behind the seam. `backend_sparrow2.c` is the reference backend (built
host-side, validated bit-identical against saved G3 captures via `g3_replay`).
The Pigeon work then becomes one more `.c` file, not a rewrite.

## Step 2 — Pigeon recon on the rooted G2 (receive-only, read-only)
Run `tools/pigeon_recon.sh`. No writes, no guessed commands. Gather:
1. Transport: Pigeon USB enumeration (done this session — `2ca3:5002`, 11 ifaces).
2. The SELinux gate on opening the USB node (done — the su domain can't; needs a
   dji-service-domain launch, same pattern G3 used, or an approved boot/policy step).
3. The plaintext radio UART console under `/blackbox` (the G2 analogue of G3's
   `SDRUART-*.log`): mine offline for the capture/arm opcode(s) and any sample
   ring / mmap / RAM base (the thing that makes host read-back possible).
Decide the path: host-readable buffer → `backend_pigeon.read_iq`; else a Pigeon
hook is required (scope separately).

## Step 3 — Prove the decoder on G2 before the radio is solved
Build decoder + canvas writer + display-hook for G2. Feed a **saved G3 capture**
through `g3_replay` so a known-good picture renders on the G2 panel through the
G2 hook. Shakes out the G2 display issues (hook entry point, no writable
`/vendor` → data-dir via tinkerglass `TG_CURRENT_DIR`, SELinux context) with zero
radio dependency.

## Step 4 — Wire the Pigeon backend
Only after Steps 2–3. Implement `backend_pigeon` (`read_iq`, or `read_fm` via a
hook), set `sample_rate_hz`, port the radio bring-up. Start in option A if a
host-readable buffer exists; otherwise option B via a hook.

## Risks / unknowns (priority order)
1. **No host-readable IQ path on Pigeon** — the gate on the whole project. Step 2
   settles it. Evidence leans "needs a hook".
2. **Display hook point differs on G2** — different HAL push entry than G3; no
   writable `/vendor`. Step 3 isolates this.
3. **Sample-rate / format mismatch** — if Pigeon IQ isn't 15.36 MSPS, resample at
   the backend boundary so the decoder's line-length constants are untouched.
4. **tinkerglass G2 runtime is draft (PR #266)** — install/boot-start refused on
   G2; run per-session over ADB from a data dir. Fine for the RAM-only phase.
