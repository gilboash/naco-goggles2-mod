# NACO on the DJI Goggles 2 — full install guide (fork to flight)

Everything needed to take a stock DJI Goggles 2 to running NACO analog-FPV mode, start to finish, for anyone who forks this
repo. It points at the exact script to run at each step. Read **§0** first.

> **Scope & safety.** Your own goggles only. The radio is used **receive-only; nothing here ever transmits.** Every kernel
> write is value-guarded and RAM-only (a power cycle restores stock). Nothing is written to `/system`, `/vendor`, the
> bootloader or the radio flash. Rooting, the firmware update and this mod go beyond DJI's supported use: they **may void
> your warranty**, DJI's terms may let them act on your account, and the firmware update **can fail** (the G2 has no public
> recovery). Hobby beta, **no warranty**, not affiliated with DJI. **Never share, publish or redistribute DJI firmware,
> firmware backups, or the baked radio images** (they are DJI's code). The owner of a *private* repo may keep their own
> images in it for disaster recovery (§5a) — their own device and private storage only; if you fork this to share, strip
> them first. See §13.

Verified on one unit: `e3t_zv900`, firmware **V01.14 / `10.00.81.97`**, rooted (`uid=0`, `u:r:su:s0`), kernel 4.9.130-rt125.

---

## 0. Map of the journey

| Phase | You do | Script / source |
|---|---|---|
| 0 Preflight | check host tools (and the device) | `g2/install/g2_preflight.sh` |
| 1 Backup | full firmware backup first | `g2/tools/backup_fw.sh` |
| 2 Root + V01.14 | GxVRX root on V01.05, OTA to V01.14 | `g2/docs/G2-ROOT-AND-UPGRADE.md` |
| 3 Toolchains | install NDK / arm-none-eabi-gcc / node / python3 | this doc, §3 |
| 4 Bake YOUR images | build the receive-only radio images from your backup | `g2/pigeon/bake_m1_8197.py` (+ `offsets_8197.py`) |
| 5 Build the package | one command → a shareable `dist/` package (or `--self-contained` for a private one with your images) | `g2/install/make_release.sh` |
| 6 Install | **one command** (own device, non-web), or browser / adb from the package | `g2/install/install_g2.sh`; or `dist/.../install-web.sh` / `install.sh` |
| 7 No-PC launch | optional: 3 s touchpad hold starts NACO after a power-up | built into install (`--boot`) or `g2/naco/boot/setup_boot_launch_g2.sh` |
| 8 Use / update / remove | fly it, bump the version, go back to stock | `g2/naco/README.md`, §8–9 |

A faster developer loop that skips the package (build + push straight to the goggles) is in §6c.

---

## 1. Preflight (§0 script)

```sh
# host only:
g2/install/g2_preflight.sh /path/to/ndk/toolchains/llvm/prebuilt/<host>/bin
# host + attached rooted goggles:
g2/install/g2_preflight.sh /path/to/ndk/.../bin --device
```

It reports the host build tools, and — with `--device` and a rooted G2 attached — the model, firmware, the SELinux enforce
word, and the root marker. Fix every `FAIL` before building. (Phases 2–3 below get you the pieces it looks for.)

---

## 2. Back up, then root to V01.14 (one time)

**Back up first.** The output is DJI firmware — it lives outside the repo (default `~/Documents/goggles-backups`, git-ignored):

```sh
g2/tools/backup_fw.sh 81097          # 19 partitions, each hash-verified; prints OUT=<dir>
```

**Root path (summary — the full, verified procedure is [`G2-ROOT-AND-UPGRADE.md`](G2-ROOT-AND-UPGRADE.md)):**

1. Put the goggles on the rootable firmware **V01.05** and root with **[GxVRX](https://twotoz.github.io/GxVRX/)** (WebUSB,
   Chrome). GxVRX roots V01.05 **only**; it plants the marker `/data/enable_uvc`, which survives the next update and keeps root.
2. With the marker present, update to **V01.14** with **DJI Assistant 2 (Consumer)**. Keep it charged and plugged in until it
   reboots itself. **Assistant 2 stalls at ~85% and never reaches 100% — that's normal:** the rooted ADB path blocks it from
   completing. Wait a minute or two, confirm the goggles reboot on their own, then it's safe to disconnect (ignore the stuck
   bar). The goggles then boot rooted on V01.14 with ADB on at every power-up (USB PID `2ca3:0021`).
3. Verify:
   ```sh
   adb shell getprop ro.dji.build.version   # -> 10.00.81.97
   adb shell getprop ro.product.device      # -> e3t_zv900
   adb shell id                             # -> uid=0(root) ... u:r:su:s0
   adb shell ls -l /data/enable_uvc         # -> present (survived the OTA)
   ```

GxVRX and DJI Assistant 2 are not part of this repo; their own notices and instructions come first. This repo and its
packages contain **no DJI firmware** and cannot hand you the V01.05 / V01.14 files.

---

## 3. Host toolchains (for building)

- **Android NDK** — the `llvm/prebuilt/<host>/bin` folder with `aarch64-linux-android28-clang` and `clang`. Pass this folder
  to the build scripts, or set `NDK=<that folder>`.
- **`arm-none-eabi-gcc`** — for the ARMv7 radio programs (and the bake hook). macOS: `brew install arm-none-eabi-gcc`.
- **node + npm** — builds the browser installer's script (`g2/web`). Once: `cd g2/web && npm ci`.
- **python3** — the image-bake tools.
- **git, zip, adb, shasum/sha256sum** — packaging, install, verification.

`g2/install/g2_preflight.sh` checks all of these.

---

## 4. Bake YOUR OWN radio images (required for a live picture)

A live picture needs the radio brought up in **receive mode**, which loads image files into the radio's RAM. **Those images
are DJI firmware (decrypted and patched); they are never put in a shareable package or redistributed to anyone** — you make
your own from your own goggles. (The owner of this private repo keeps a copy in `g2/install/images/` for their own disaster
recovery — see §5a; that is a private backup, not redistribution.) See [`G2-WEB-INSTALLER.md`](G2-WEB-INSTALLER.md) for why,
and [`G2-FINDINGS.md`](G2-FINDINGS.md) for the detail.

The installer consumes an **image folder** containing exactly:

```
cp_m1_plain.img  normal_adb_plain.img  info_plain.img  tune.bin  SHA256
```

Produce it from your V01.14 firmware backup (§2) with the bake tool. The patch **offsets are specific to firmware
`10.00.81.97`** and were re-derived against a real decrypted `cp.img` — see [`g2/pigeon/offsets_8197.py`](../pigeon/offsets_8197.py):

```sh
python3 g2/pigeon/bake_m1_8197.py --help
# shape (needs: your own cp.img/normal.img/info.img from the backup; OpenDJI pigeon_unpack/repack; DJI keys):
python3 g2/pigeon/bake_m1_8197.py \
    --vendor-dir <dir with YOUR cp.img normal.img info.img> \
    --hook       <pigeon_rta7_hook_m1.bin, built from g2/pigeon/src/pigeon_rta7_hook_g2.c> \
    --tools      <OpenDJI mods dir with pigeon_unpack.py / pigeon_repack.py> \
    --ogs        <dji-firmware-tools dir with dji_imah_fwsig.py>   # or --key-hex / env PIGEON_TBIE_KEY \
    --out        <your image folder>
```

Then make `tune.bin` (the compiled tune hook, `g2/pigeon/src/pigeon_rta7_hook_tune.c`) and a `SHA256` over the whole set
(`cd <imgfolder> && shasum -a 256 *.img tune.bin > SHA256`). By default this folder lives **outside the repo** (e.g. under
`~/Documents/goggles-backups/`). On a *private* repo you may instead keep a copy at `g2/install/images/` so a clone is
self-contained (§5a); never do that on anything you intend to share.

**Already have your images?** If a copy is committed at `g2/install/images/` (this repo keeps one) or your external folder
exists (ours is `~/Documents/goggles-backups/g2tune-images-81097-*`), you don't bake again — skip to §6; `install_g2.sh`
prefers the in-repo copy, then the newest external folder. Baking (above) is only for a fresh firmware or a machine without
the images yet.

> Heads-up: the bake pipeline (build the hook → unpack → patch → repack → plaintext images) is the most involved step and is
> not yet a single scripted command; it needs the DJI keys and OpenDJI tools (not in this repo). Receive-only: the M1 bake
> never touches `modem-pub_key`/OTP and enables no TX/PA.

---

## 5. Build the package (one command)

```sh
g2/install/make_release.sh  /path/to/ndk/.../llvm/prebuilt/<host>/bin
```

This builds every binary from source, bundles the browser installer, and writes `dist/naco-g2-<version>.zip` (and the
unzipped folder). With **no flag** the package contains **only NACO's own GPL/MIT code — no radio image or DJI firmware — and
is safe to share.** Layout and hosting are documented in [`G2-WEB-INSTALLER.md`](G2-WEB-INSTALLER.md).

- `pigeon_adb` has no source in this repo; `make_release.sh` takes it from `g2/install/prebuilt/pigeon_adb` (capture it once
  from your device — see [`g2/install/prebuilt/README.md`](../install/prebuilt/README.md)) or from `PIGEON_ADB=<path>`.
- `<version>` is `g2/VERSION` + the short git commit. **Bump `g2/VERSION` with every installed change.**

### 5a. Self-contained private package (disaster recovery)

```sh
g2/install/make_release.sh --self-contained  /path/to/ndk/.../llvm/prebuilt/<host>/bin
```

Same package, but it also bundles **your** radio images from `g2/install/images/` into `bin/radio/`, so the zip (or a fresh
clone) can flash with no external image folder. **The result contains DJI firmware: for your own device and private storage
only — never share or publish it.** `install.sh` inside such a package uses the bundled images automatically.

Because `dist/` is git-ignored, the zip itself never reaches your remote. What makes a clone self-contained is that the image
*inputs* are committed at `g2/install/images/` (and `pigeon_adb` at `g2/install/prebuilt/`). `.gitattributes` marks both
`export-ignore`, so they never leak into the GPL `source.tar.gz`. **Disaster recovery:** on a new machine, `git clone` your
private repo, install the toolchains (§3), capture `pigeon_adb` if it isn't committed yet, then run `install_g2.sh` (§6a) or
this build — everything else is in the clone.

---

## 6. Install onto the goggles

Plug the rooted goggles into the computer with a USB-C **data** cable.

### 6a. One command, non-web (own device) — the whole flow

```sh
g2/install/install_g2.sh            # preflight -> permissive -> stage bridge -> build+push NACO+your images -> no-PC launch -> start
g2/install/install_g2.sh --arm      # same, but arm the touch listener instead of starting now
g2/install/install_g2.sh --no-boot --no-start   # just install the files
g2/install/install_g2.sh --remove   # stop and take it all back off
```

Everything we do by hand, in one step. It auto-detects the attached device, the NDK and the images — the in-repo
`g2/install/images/` copy if present, else your newest `g2tune-images-81097-*` folder; override with `SERIAL=`, `NDK=`,
`IMGDIR=`, `LABEL=`, `PIGEON_ADB=` (see the script header). `pigeon_adb` is taken from `PIGEON_ADB` (default
`g2/install/prebuilt/pigeon_adb`) or kept from the device if it's already staged there. This is the path to use on your own
goggles, and the one-command disaster-recovery path after a fresh clone of a self-contained repo (§5a).

It also **holds the receive gain at `-50s` by default and sets sender mode `levw`** (`gain_install.sh` + `tools/nvram_gain.py`):
a copy of *this unit's own* `/cali/sdr/nvram/rf_nvram.bin` with −50 dB in every receive row and the highest rows (from −40 dB up)
at −70 dB, loaded into radio RAM at bring-up so DJI's link search can't step into its overloaded top gain. `-50s` is the setting
this release was flown with and `levw` is what gives the colour. `/cali` is only read; a power cycle restores DJI's automatic gain
and sender mode. Change it with `--gain=-60s` (less gain, for close-in) or an even dB, or `--stock` to leave both to DJI.

### 6b. Browser (fully web — no adb on the user's computer)

> **Status:** the page and its WebUSB script build and bundle (Tango ADB, MIT; `g2/web`), and the G2 device/enforce/image
> constants are wired in. The in-browser **receive-gain** transform is verified **byte-identical to the `-50s` table actually
> flown** on this unit (built from its real `/cali`), and the same gain/sender adb steps were run end-to-end on the G2
> (2026-12-25) via `gain_install.sh` and the package `install.sh`. The one part not yet exercised through a **browser** is the
> Connect → USB-grant → Install click-through (the USB grant needs a human). Until that's done, prefer **6a** (`install_g2.sh`)
> or **6c** (`install.sh`) — both run on-device; 6b performs the identical operations and should behave the same.

```sh
cd dist/naco-g2-<version>
./install-web.sh              # macOS / Linux (needs python3); Windows: double-click install-web.bat
```

It opens `http://localhost:8724/install.html` in **Chrome or Edge**. On the page: **Connect** → **Load radio images** (pick
your own image folder's files; verified and pushed over USB, nothing uploaded anywhere) → **Install** (leave "hold the
touchpad 3 s" ticked for the no-PC launch; tick "start it now" to run it immediately). The **receive gain** selector defaults
to **`-50s`** and sets sender mode `levw`: the page reads this unit's own `/cali` calibration, builds the fixed-gain copy *in the
browser* (a JS port of `nvram_gain.py`, no python needed) and pushes it — so the whole install, gain and sender mode included, is
pure connect-and-flash.

### 6c. adb terminal (from the built package)

```sh
cd dist/naco-g2-<version>
./install.sh --boot --start --images /path/to/your/image/folder
./install.sh --check          # show state;  --logs collect logs;  --remove go back to stock
```

`--boot` sets up the 3 s touchpad launch; `--start` runs it now (needs `--images`, or images already present); `--images
DIR` pushes your own images. Omit `--images` for a software-only install. It **holds the receive gain at `-50s` and sets sender
mode `levw`** too (`--gain=-60s` / an even dB / `--stock`); that step needs `python3` on this computer (the browser installer does
it without python). If `python3` isn't found it leaves gain and sender mode at DJI's automatic and says so.

### 6d. Developer loop (the individual pieces install_g2.sh wraps)

```sh
g2/naco/build_install.sh <OUTDIR> <IMGDIR>      # env SERIAL=<adb serial>, NDK=<ndk bin>
adb shell sh /data/local/tmp/naco/naco_g2.sh arm   # once per power-up: then a 3 s touchpad hold starts NACO
# or start it right away:
adb shell sh /data/local/tmp/naco/naco_g2.sh start
```

`IMGDIR` is your image folder from §4. `build_install.sh` builds, refuses if NACO is running, and pushes to
`/data/local/tmp/naco`; it needs `pigeon_adb` and `die_probe` already in `/data/local/tmp`.

---

## 7. No-PC launch (optional, persistent)

`--boot` / the page's checkbox already sets this up. To add or re-check it on its own:

```sh
g2/naco/boot/setup_boot_launch_g2.sh /path/to/ndk/.../bin [LABEL]   # install
g2/naco/boot/setup_boot_launch_g2.sh --check                        # show watcher + context
g2/naco/boot/setup_boot_launch_g2.sh --remove                       # undo
```

After this, a **3 s touchpad hold** starts NACO after any power-up (hold again to stop) — no computer needed. It relies on an
SELinux exec label (default `dji_sys_exec`); if the watcher doesn't come up in a kmem-capable DJI domain (the `--check`
output / its log show the context), try `dji_display_exec` or `start_dji_camera_exec`. **Verify on your device.** Details in
[`G2-BOOT-LAUNCH.md`](G2-BOOT-LAUNCH.md) (§7).

---

## 8. Using it

Full touchpad menu (bands, channels, aspect, GVR, exit) and gestures are in [`g2/naco/README.md`](../naco/README.md). In
short: tap = menu, swipe = move/change, hold 3 s = start/stop, power cycle = back to fully stock.

## 9. Updating / versioning

Re-run the installer the same way; it stops and removes the old release before copying the new one (and keeps the touch
launch if it was set up). Bump [`g2/VERSION`](../VERSION) with every installed change; it shows on the splash and in
`naco.log`.

## 10. Back to stock / uninstall

- Any time: **power-cycle** the goggles — the radio change is RAM-only, so they return to stock.
- Remove the files: page **Remove NACO**, or `./install.sh --remove`, or `g2/naco/boot/setup_boot_launch_g2.sh --remove`
  (clears the no-PC launch). Nothing was ever written to `/system`/`/vendor`/flash.

---

## 11. Troubleshooting

- **Installer refuses: wrong firmware / model** — it checks `ro.product.device == e3t_zv900` and `ro.dji.build.version ==
  10.00.81.97`. Different firmware has different radio code and addresses; see "Other firmware" below.
- **"unexpected word at 0x12c85b4"** — the SELinux enforce address is firmware-specific and was only verified on
  `10.00.81.97`. Do not force it. Re-derive with `g2/tools/find_enforce_g2.py` for your firmware.
- **No picture, "radio images missing"** — you installed software-only. Load your own images (§4, §6a/6b).
- **Touch-hold doesn't start NACO after a power-up** — the boot watcher's SELinux label (§7). Check its context; or just use
  `naco_g2.sh arm` from adb once per power-up.
- **Browser can't open the goggles** — close other tabs/`adb kill-server` (one program owns the USB); on Windows install the
  WinUSB driver with Zadig (the page explains); unplug/replug if the ADB link is stuck.
- **Collect logs** to report: page **Collect logs**, or `./install.sh --logs` (NACO's own logs + the build string only).

## 12. Other firmware, or a second pair of goggles

Three things are firmware/device-specific and must be re-established — **never guess an address**:

1. **SELinux enforce address** — re-find with `g2/tools/find_enforce_g2.py`; the value is baked into
   `g2/naco/boot/naco_keywatch_g2.c` and the installers, guarded by the expected word.
2. **Radio patch offsets** — re-derive against that firmware's decrypted `cp.img` (see `g2/pigeon/offsets_8197.py` for how
   `10.00.81.97` was done) and bake fresh images (§4).
3. **Boot watcher SELinux label** (§7).

For a second pair on the **same** firmware: the software and package are identical; each pair still needs its **own** baked
images (per-device calibration is read off the device at runtime, but confirm the images behave). See
[`G2-WEB-INSTALLER.md`](G2-WEB-INSTALLER.md).

## 13. What never gets shared, and licences

**Never share, publish or hand to anyone:** DJI firmware, firmware backups (`backup_fw.sh` output), or the baked radio images
— they are DJI's proprietary code. A **shareable** package (`make_release.sh` with no flag) never contains them, and
`.gitattributes` keeps them out of its `source.tar.gz`.

Making a **private backup of your own images for your own device is not redistribution** — it has no recipient. This private
repo therefore commits the owner's own images at `g2/install/images/` (and `pigeon_adb` at `g2/install/prebuilt/`) so a clone
is self-contained for disaster recovery. That is a deliberate owner-only choice:

- It is sound only while the repo stays **private**. Keep 2FA on the account; if the repo is ever made public — or forked to
  share — those files go with it, so **strip `g2/install/images/` and `g2/install/prebuilt/` first.**
- Full firmware backups stay **out of the repo** (default `~/Documents/goggles-backups`, git-ignored); only the small
  receive-only baked images are kept in-repo.

NACO's decoder/daemon are GPL-3.0; the viewer, touch, recorder, boot watcher and radio programs are MIT/GPL as marked in
source; `die_probe` is OpenDJI (MIT); the browser installer's ADB-over-WebUSB is Tango (MIT). The logo is NACO FPV's.

NACO's decoder/daemon are GPL-3.0; the viewer, touch, recorder, boot watcher and radio programs are MIT/GPL as marked in
source; `die_probe` is OpenDJI (MIT); the browser installer's ADB-over-WebUSB is Tango (MIT). The logo is NACO FPV's.
