# Goggles 2 — NACO launch & boot methodology

How analog NACO is launched on demand on the DJI Goggles 2 (E3T / ZV900 "Pigeon" radio), own device only. This is the
consolidated, reproducible write-up: the kernel memory addresses we verified, how we found them, how the touchpad gesture
launches NACO, and what is still needed for reboot survival.

Scope & safety: own device, receive-only radio, nothing committed from DJI firmware. Every kernel-memory write is value-
guarded (read first, write only if the expected value is there) and RAM-only / reboot-reversible. See also the dated
research log in `G2-FINDINGS.md`.

---

## 1. The launch chain (what happens on a 3-second hold)

```
touchpad 3 s hold  ──▶  naco_watch (standalone evdev client, g2/naco/naco_watch.c)
                         detects TG_HOLD via g2/naco/touch_g2.h
                   ──▶  runs:  sh naco_g2.sh start
                         • stops the DJI digital link
                         • die_probe / pigeon_adb flash the analog image into the Pigeon radio die
                           (radio enumerates on USB as 2ca3:5002)
                         • g2_live decodes, naco_view_g2 renders (1920x1080 NV12, 1440-wide picture)
```

A second 3-second hold inside NACO exits it (NACO's own UI), and `naco_g2.sh stop` restores the DJI link.

Two preconditions, both covered below:
1. **SELinux must be permissive** — the radio bring-up opens the radio over USB (`usb_device`), which under enforcing is
   allowed only to `su`/`system_server`, not to any bootable DJI domain. Permissive lifts that (and lets `naco_watch` open
   `/dev/input`).
2. **`naco_watch` must be running** — today it is started by hand from the adb/su shell; boot-autostart is the open item
   in §6.

---

## 2. Verified kernel memory addresses (fw dji 10.00.81.97, kernel 4.9.130-rt125 built Tue Aug 11 07:21:25 CST 2026)

All are **physical** addresses (what `/dev/mem` and `busybox devmem` use). Virtual→physical here is
`phys = vaddr − kimage_voffset`, with **`kimage_voffset = 0xffffff8008000000`**.

| symbol                 | phys        | vaddr                | value (enforcing) | meaning |
|------------------------|-------------|----------------------|-------------------|---------|
| `selinux_enforcing`    | `0x12c85b4` | `0xffffff80092c85b4` | `1`               | 1 = enforcing, 0 = permissive — **the byte we flip** |
| `selinux_enabled`      | `0xef5aa0`  | `0xffffff8008ef5aa0` | `1`               | cross-check anchor |
| `selinux_checkreqprot` | `0x12c85d0` | `0xffffff80092c85d0` | `0`               | cross-check anchor |
| `_stext`               | `0x80800`   | `0xffffff8008080800` | —                 | kernel text start |
| `init_uts_ns`          | `0xeb24b8`  | `0xffffff8008eb24b8` | —                 | used to pin `kimage_voffset` |

These are **verified, not guessed**: the kallsyms parse was anchored on two independent known symbols and the result was
confirmed by three known-value symbols reading `1 / 1 / 0`, in both a RAM dump and a live `/dev/mem` read.

### Flip to permissive (needs explicit approval each time; RAM-only, reverts on reboot)
```sh
# value-guard: the 32-bit word must read 0x00000001 first
busybox devmem 0x12c85b4 32            # expect 0x1
busybox devmem 0x12c85b4 32 0x0        # -> permissive   (getenforce now prints "Permissive")
# revert:
busybox devmem 0x12c85b4 32 0x1        # -> enforcing    (or just reboot/power-off)
```
Only `su` may write `/dev/mem` on G2 (`setenforce` itself is `neverallow` for every DJI domain — only `kernel` has it), so
the poke must come from the adb/su shell. This is the same mechanism G3 uses (G3's enforce byte is `0x17b6648`).

---

## 3. How the enforce address was found (reproducible)

The running kernel is an **arm64 "PREEMPT RT"** build. It is **not** in `normal.img`: that image carries the **32-bit
Cortex-A7 radio kernel** (gzip @ `0x560fd`, non-RT, built 07:13:14, relative_base `0xc0008000`). The reliable source is
the running kernel in RAM, read via `/dev/mem` (which `su` can read). Tool: `g2/tools/find_enforce_g2.py`.

1. **`kimage_voffset`** — read the kernel VMCOREINFO note in RAM (near phys `0x10ca000`, present because of
   `crashkernel=12M`). It lists `SYMBOL(init_uts_ns)=0xffffff8008eb24b8` etc. `init_uts_ns.name.sysname` ("Linux\0") is in
   RAM at phys `0xeb24bc` = `init_uts_ns + 4`, so `kimage_voffset = 0xffffff8008eb24bc − 0xeb24bc = 0xffffff8008000000`.
2. **Dump the kernel image** — `kpeek dump 0x80000 0x2400000 kdump.bin` (`g2/tools/kpeek.c`, read-only; dump offset `O`
   ↔ vaddr `0xffffff8008080000 + O`).
3. **Parse kallsyms in the dump** — the token table is the window densest in short NUL-terminated BPE strings (phys
   `0xaf7400`); decode `kallsyms_names`; `relative_base = 0xffffff8008080000`. Anchor the `s32` offsets array on two known
   symbols: `linux_banner` must read offset `0x7800c0` (its rodata copy is at phys `0x8000c0`) and `init_uts_ns` must read
   `0xe324b8`. The array is then monotonic with `off[0]=0`.
4. **Resolve + validate** — `selinux_enforcing` → vaddr `0xffffff80092c85b4` → phys `0x12c85b4`; the dump and a live read
   both show `1` there, with `selinux_enabled=1` and `selinux_checkreqprot=0`. Three agreeing known-value symbols ⇒ verified.

Re-run after any firmware change:
```sh
adb shell '/data/local/tmp/naco/kpeek dump 0x80000 0x2400000 /data/local/tmp/naco/kdump.bin'
adb pull /data/local/tmp/naco/kdump.bin
python3 -I g2/tools/find_enforce_g2.py kdump.bin     # prints the phys addresses, cross-checked
```

---

## 4. Launching methodology — the watcher (`g2/naco/naco_watch.c`)

NACO is launched by a **standalone touchpad watcher**, the G2 analog of G3's `keywatch`:

- It **opens `/dev/input/event7` as its own evdev client**. The kernel delivers every input event to *every* open client,
  so the watcher sees the same touches as the UI **without interfering** with the UI's own reading.
- It feeds the evdev stream to the shared gesture engine **`g2/naco/touch_g2.h`** and polls with a 100 ms timeout so the
  **3-second still-hold (`TG_HOLD`)** fires even when the pad sends no events while held.
- On the hold it runs its action argument, e.g. `sh /data/local/tmp/naco/naco_g2.sh start`, and re-arms when all fingers
  lift. It needs permission to open `/dev/input`, i.e. permissive (which the radio bring-up needs anyway).

```sh
# build (NDK): aarch64-linux-android28-clang -O2 -fPIE -pie -I g2/naco -o naco_watch g2/naco/naco_watch.c
# run (after permissive):
/data/local/tmp/naco/naco_watch /dev/input/event7 "sh /data/local/tmp/naco/naco_g2.sh start"
# log-only (validation): omit the action argument; gestures go to /data/local/tmp/naco/watch.log
```

### Two approaches that did NOT work on G2 (kept in-repo, superseded)
- **Inline hook of `EwBspTouchEventProcess` in `libew_gls.so`** (OpenDJI/G3 style): the symbol exists on G2, but the
  `dji_glasses` domain has no `execmem` and no `execmod` on `system_file`, so the writable+executable code patch is denied
  under enforcing. G3 only gets away with it because G3 runs permissive.
- **LD_PRELOAD read-interposer** (`g2/naco/naco_hook_g2.c`, exports `read`/`__read_chk`): loads into `dji_glasses` fine
  but never sees the event7 reads — the UI reads the device from a library in a different **linker namespace**, which
  LD_PRELOAD interposition cannot reach. (It can be loaded at runtime with a `/vendor/etc/init/naco.rc` `override` +
  `setprop ctl.loadrc`, but G2 has no `/vendor/etc/init` by default and the approach is abandoned.)

The standalone watcher sidesteps both: no code patching, no namespace dependence, no UI injection.

---

## 5. SELinux constraint map (the facts that shaped all of the above)

From the firmware sepolicy (`plat`/`vendor` CIL), for the UI/boot DJI domains:

| capability                 | who has it on G2                          | consequence |
|----------------------------|-------------------------------------------|-------------|
| `security setenforce`      | **only `kernel`** (`dji_domain` neverallow)| can't flip permissive from any DJI/boot domain → must poke `/dev/mem` |
| write `/dev/mem` (kmem)    | **only `su`**                             | the enforce poke must come from the adb/su shell; no boot domain qualifies |
| open radio USB (`usb_device`)| `su`, `system_server`, `isolated_app`   | the radio bring-up can't run in the UI/boot domain → permissive needed |
| set props (`dji_prop`, `ctl.*`)| `dji_domain` (incl. `dji_glasses`)    | UI domain can `setprop`/`ctl.start`, just not USB |
| write `/vendor`            | nobody under enforcing (`su` only `/data`)| persistent installs need permissive first |

Net: a fully autonomous, no-PC permissive flip **at every boot** is blocked (nothing in `su` domain runs at boot). The
bootstrap is: permissive once from the PC → then `su` can write `/vendor` and sepolicy → make persistent changes → reboot.

---

## 6. Status & what's left

**Done / validated on-device (2026-12-21):**
- Verified `selinux_enforcing` @ `0x12c85b4`; flipped to permissive and back (`getenforce` → Permissive; `/vendor` writable).
- Standalone watcher detects the 3-second hold and launches NACO end-to-end: radio flashed + enumerated `2ca3:5002`,
  `naco_view_g2` rendering.

## 7. Reboot survival (no-PC boot-autostart) — port of G3's `/cache` + saved-command route

This is G3's exact mechanism (`docs/NACO-BOOT-SETUP.md`), ported to G2. **Nothing is written to `/system` or `/vendor`;
no reflash, no verity change.** (`/system` is AVB dm-verity-enforcing and `adb disable-verity` is N/A here, but it does
not matter — the hook lives in `/cache` + DJI's saved-command slot.)

```
power-up
 -> start_dji_system.sh runs start_upgrade_test.sh -s -r   (confirmed present on G2, start_dji_system.sh:194)
    -> upgrade_test runs the saved command in /cache/upgrade_test  (our trigger)
       -> setprop ctl.loadrc /data/local/tmp/odji/naco.rc ; setprop dji.naco.boot 1
          -> init starts /cache/naco/naco_keywatch_g2 in a kmem-capable DJI domain (via its SELinux exec-label)
             -> re-plants the trigger for the next boot, waits for /dev/input/event7
3 s touchpad hold
 -> enforce byte 0x12c85b4 set to 0 (permissive, this boot only; guarded, firmware-checked)
 -> naco_g2.sh start (radio + viewer); a second hold -> naco_g2.sh stop
```

Files (all new, `g2/naco/boot/`): `naco_keywatch_g2.c` (the G2 watcher: touch 3 s hold via `touch_g2.h`, guarded
permissive poke of `0x12c85b4`, trigger re-plant), `naco.rc` (the init service), `setup_boot_launch_g2.sh`
(install/check/remove). Install: `g2/naco/boot/setup_boot_launch_g2.sh <ndk-llvm-bin> [LABEL]`.

**Status 2026-12-21: works without a PC after a full power cycle** (user's test, "all worked"). The logs show two
power cycles (23:34 and 23:36), each followed by a 3 s hold and `naco_g2.sh start` returning 0 after 29 s; the second
run's log has "junk command cleared", four channel changes and a picture. (Only the last run's own log is kept.)

- Seen working without a PC: the trigger starts the watcher at boot, it re-plants the trigger, a real 3 s finger hold is
  detected, the watcher sets permissive itself, the radio image loads. Both labels (`dji_sys_exec` on the binary,
  `vendor_configs_file` on `naco.rc`) persist across reboot. Labelling needs a one-time permissive at install.
- The watcher runs in `u:r:dji_sys:s0` (read through `/proc/PID/exe`). The earlier "su:s0" and "two instances" readings
  were most likely `pgrep -f` matching the adb shell that ran it.
- **Fixed: "the tuning hook does not answer" after a power-on.** The hook ran all along (about 28 calls/s). Its command
  word, `0x0F800008` in the radio's RAM, held power-on junk (`0xFFFFFFFF`). The hook ignores unknown commands and
  `pigeon_tune` waits for 0 before it writes, so neither ever cleared it. It survives radio resets and reloads.
  `pigeon_peek` writes without waiting, which is why the hook "woke up" after a peek. `radio_up` now clears the word
  (`unjam`). Shown both ways: junk = no answer, cleared = `pair 2656 2656`, junk put back = no answer, and a full load
  with the junk in place then succeeded in 21 s.
- Stopping DJI's search (`dji_hdvt_gnd`) before asking is NOT the cure (6046b32 said so).
- Not the cause: the images, `rta7_nvram_r2.bin` (the previous day's copy failed the same way), the VTX.
- Do not run `/system/bin/adb` on the goggles while testing: its server takes the radio's USB interface 6 and naco then
  fails with "claim iface 6 failed" / "programs did not arrive". `/system/bin/adb kill-server` clears it.

Firmware guard reads `ro.dji.build.version`. Design route credit: tinkerglass (AGPL), read for ideas only.

**Files:** `g2/naco/naco_watch.c` (standalone watcher, PC-run), `g2/naco/boot/naco_keywatch_g2.c` (boot watcher),
`g2/naco/boot/naco.rc`, `g2/naco/boot/setup_boot_launch_g2.sh`, `g2/naco/touch_g2.h` (gestures),
`g2/naco/naco_g2.sh` (bring-up), `g2/tools/kpeek.c` (read-only /dev/mem reader + `dump`),
`g2/tools/find_enforce_g2.py` (address finder).
