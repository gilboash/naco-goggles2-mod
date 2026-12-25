# G2 Root + Root-Survival Upgrade to 81.97 — verified procedure

Our-side replication of Yarden's `GOGGLES2-ROOT-PROCEDURE.md`. This is the path we
actually executed on **this unit** to go from stock-rooted **V01.05 / 10.00.70.96**
to rooted **V01.14 / 10.00.81.97** — the firmware the analog chain is built against —
**without losing root**. Every value below was verified over adb on 2026-12-20.

> Own device only. Receive-only work. Nothing in this procedure flashes a signed
> image, touches OTP/efuse, or enables TX. The one real risk is the OTA itself
> (community-verified once; G2 has no public recovery). Make the backup first.

---

## 0. Why this works

- **GxVRX** (`https://twotoz.github.io/GxVRX/`) roots **only V01.05** (keyed to
  firmware minor = 70). It injects via a Wi-Fi-SSID shell escape that writes the
  marker file **`/data/enable_uvc`**.
- The boot script checks for that marker **unconditionally** (not build-gated) and,
  when present, boots the diagnostic/rooted path: USB PID **`2ca3:0021`**, `adb`
  as `uid=0` in a confined `u:r:su:s0` context. Absent → stock `2ca3:0020`, no adb.
- `/data` is **userdata (`mmcblk0p22`)**, which the official OTA does **not** wipe.
  So if the marker is present *before* the OTA, it rides through the update and the
  goggles boot rooted on the new firmware. GxVRX cannot re-root 81.97 — if root is
  ever lost, the only way back is downgrade → 01.05 → re-root, so the marker must
  survive, not be re-created.

USB PIDs for reference: `2ca3:0020` stock · `2ca3:0021` rooted/diagnostic ·
`2ca3:0040` BootROM · `2ca3:5002` Pigeon Linux.

---

## 1. Back up first (both firmwares)

Method that works on this device (toybox `dd bs=1M` fails — "illegal number"):
per partition `adb exec-out 'cat /dev/block/by-name/<part>'`, then verify
device `sha256sum` == local `shasum -a 256`. Script:
`g2/tools/` → see `backup_fw.sh` pattern; the 19-partition firmware set is:

```
gpt env panic factory cali meta_raw scp scp_2 tos tos_2 \
normal normal_2 system system_2 vendor vendor_2 factory_raw cali_raw1 cali_raw2
```

(userdata / media / cache are data/scratch — excluded.) Backups are **DJI firmware
→ never committed**; they live Mac-only under `~/Documents/goggles-backups/`.

Restore points created:
- `full-70096-20261220-1529/` — stock-rooted 70.96 (**the downgrade anchor; keep it**:
  GxVRX only roots 01.05, so this is the only route back if root is lost).
- `full-81097-20261220-1809/` — rooted 81.97 (post-upgrade). 19/19 hash-verified.

### What the OTA changed (70.96 → 81.97), by partition hash

| changed | unchanged |
|---|---|
| `env`, `factory`, `cali`, `vendor`, `vendor_2`, `factory_raw`, `cali_raw1` | `gpt`, `panic`, `meta_raw`, `scp(_2)`, `tos(_2)`, **`normal`(kernel)**, **`system`(rootfs)**, `cali_raw2` |

Takeaways: (a) **kernel + Android rootfs are byte-identical across the bump** — our
root/adb mechanics are unchanged; (b) the version bump lives entirely in the
**radio/vendor payload** (vendor/factory/cali) — which is why the 81.97 bake offsets
differ from 70.96. Flag: `cali` changed (normally per-unit); watch it if radio
behaviour looks off.

---

## 2. The upgrade cycle (step by step, as executed)

Pre-req: on rooted 70.96, marker present, full backup done.

1. **Remove the marker** so the *new* injection is what survives, not a stale one:
   `adb shell 'rm -f /data/enable_uvc; sync'` → confirm gone. Then `adb kill-server`
   to free USB.
2. **Power-cycle to stock** (`2ca3:0020`).
3. **GxVRX re-inject, NO reboot after:** Chrome → GxVRX → Connect → confirm it reads
   **V01.05** → *Enable root ADB* → wait for *"Procedure finished"*. Do **not**
   power-cycle; leave the goggles as they are. (This re-writes `/data/enable_uvc`.)
4. **Assistant 2 update, don't touch anything:** close the GxVRX tab (no reboot) →
   DJI Assistant 2 (Consumer Drones Series) → select Goggles 2 → Firmware Update →
   **V01.14** → run it, keep charged, let it reboot itself.

   > **The progress bar stalls at ~85% — this is normal, don't unplug.** The rooted
   > ADB path blocks Assistant 2 from completing the handshake, so the update **never
   > reaches 100%** in Assistant — that is expected, not a failure. Wait a minute or
   > two and confirm the **goggles reboot on their own**. Once they've rebooted it is
   > safe to disconnect and ignore Assistant (it will sit at ~85% forever). The flash
   > itself is done; verify with the checks below.
5. **Verify** (the three checks that matter):

```
adb kill-server; adb start-server; adb devices
adb shell getprop ro.dji.build.version   # -> 10.00.81.97
adb shell id                             # -> uid=0(root) ... u:r:su:s0
adb shell ls -l /data/enable_uvc         # -> present (survived the OTA)
```

### Verified end state (this unit, 2026-12-20)

```
serial                 987654321ABCDEF
ro.dji.build.version   10.00.81.97
ro.product.device      e3t_zv900
id                     uid=0(root) ... context=u:r:su:s0
/data/enable_uvc       present (0 bytes, 15:47) — rode through the OTA
```

SELinux stays **enforcing / confined** even at uid=0 (same as 70.96). Expected.

### If it goes wrong
- **Root lost** (booted stock 81.97, no adb): not a brick. Downgrade to 01.05 via
  Assistant 2, re-root with GxVRX, redo from step 1.
- **Bad OTA / bricked radio behaviour**: restore from a backup in §1.

---

## 3. Where this leaves the project

81.97 is the firmware the goggles2-port analog chain was built and bench-tested
against (real NTSC *inside a dwell*). The gating experiment forward is the
**full-table LO park** — see `g2/pigeon/park_bake_full2_8197.py` (offline `--plan`
shows the slot map) and `G2-FINDINGS.md` for why the earlier "LO un-parkable"
verdict rested on an *incomplete* bake. Decode (the IQ chain) is already proven
inside a dwell; CPU must be measured on-device before any live-path handover.
