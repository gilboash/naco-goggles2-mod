# NACO Goggles 2 web installer — package format, build, and hosting

A browser-based (WebUSB) installer for NACO mode on a rooted **DJI Goggles 2** (e3t_zv900, firmware V01.14 / 10.00.81.97),
built to the **same package format as the Goggles 3 installer** (`goggles/web/`, `goggles/install/make_release.sh`,
`docs/WEB-INSTALLER-HOSTING.md`) so it can be hosted the same way on the portal. Written 2026-12-22; mirrors the proven G3
installer and the verified G2 scripts, but has **not yet been built or run end-to-end** — see "To verify" at the end.

> Scope & safety: own device only, receive-only radio. **No DJI firmware is committed, packaged, or served, ever.** The
> radio images are the user's own, handled at install time (see "Radio images"). Nothing is written to /system, /vendor,
> the bootloader or the radio flash; a power cycle restores stock.

**Since 0.5.x the files alone are not enough:** each pair of goggles needs its own gain table and the sender mode `levw`, and an update must keep
them. Steps, checks and what the page has to do: [`G2-INSTALLERS.md`](G2-INSTALLERS.md).

Everything new lives under `g2/`:

```
g2/web/                     the browser installer
  install.html              the page (ids the script needs: connect, disconnect, check, install, startnow, remove,
                            remove-ok, logs, boot, start, force, state, pkg, installed, bar, log, imgfiles, loadimg, imgstate)
  src/app.js                the WebUSB logic (bundled to install-web.js by build.sh via esbuild + Tango, MIT)
  build.sh  package.json    node build of install-web.js
  install-web.sh/.ps1/.bat  local static server (localhost:8724) that opens the page
g2/install/
  make_release.sh           builds everything and assembles dist/naco-g2-<ver>/(.zip)
  naco_uninstall_g2.sh       on-device stop+delete (pushed into bin/; --check prints "version boot running")
  release/install.sh         the adb-terminal installer (fallback / Linux-Mac power users)
  release/README.md          the package's own README
g2/docs/G2-WEB-INSTALLER.md  this file
```

## The package (dist/naco-g2-&lt;ver&gt;/) — same shape as G3

```
install.html              the page
install-web.js            the bundled script (our GPL-3.0 code + Tango ADB, MIT)
install-web.sh/.ps1/.bat  local server for macOS/Linux and Windows
install.sh                the adb installer (does the same steps without a browser)
VERSION                   fetched by the page, shown as "package"
README.md
bin/                      the files pushed to the goggles — ALL NACO's own GPL/MIT code, NO DJI firmware:
  g2_live  naco_view_g2  naco_touch_g2  naco_dvr_g2  naco_keywatch_g2  pigeon_iq_direct  pigeon_tune
  die_probe  pigeon_adb  naco_g2.sh  naco.rc  naco_logo_540.rgb  naco_uninstall_g2.sh
LICENSES/  source.tar.gz  SHA256SUMS
```

All page paths are **relative**: `install.html` must be served from the package root, with `bin/` and `VERSION` beside it —
identical to the G3 hosting contract.

## What it does on the goggles (same flow as the G3 installer)

Both the page (`app.js`) and `install.sh` do the same steps, the G2 analog of `goggles/install/release/install.sh`:

1. **Preflight** — adb is root; `ro.product.device` == `e3t_zv900`; `ro.dji.build.version` == `10.00.81.97` (else refuse,
   or `--force` / "other firmware").
2. **Enforce guard + permissive-for-this-boot** — read the 32-bit word at **`0x12c85b4`**; it must be `0x00000001`
   (enforcing) or `0x00000000` (permissive), else refuse. If enforcing, `busybox devmem 0x12c85b4 8 0` switches permissive
   for this boot only (a reboot undoes it). This is the exact write `naco_keywatch_g2` makes; the address was verified for
   this firmware only (`g2/tools/find_enforce_g2.py`) — never guessed.
3. **Free-space check** on /data.
4. **Uninstall first** (`naco_uninstall_g2.sh`) so an older release never mixes with the new one.
5. **Copy** NACO's files to `/data/local/tmp/naco` (+ `radio/`).
5a. **Hold the receive gain and set the sender mode** (default `-50s`; selector on the page / `--gain=-60s`/even dB / `--stock`):
   read this unit's own `/cali/sdr/nvram/rf_nvram.bin`, make a copy with the release's fixed gain (`-50s` = −50 dB in every
   receive row, −70 dB in the rows from −40 dB up), push it as `radio/rf_nvram_<lvl>.bin` with a `RFSHA<lvl>` manifest, and write
   `naco-gain` (the level) and `naco-sender-mode` (`levw`). `naco_g2.sh` loads the copy into radio RAM at bring-up only if that
   manifest's two sha256 lines (the copy **and** the live `/cali` file) verify, else falls back to DJI's own gain. `/cali` is
   never written; a power cycle restores stock gain and sender mode. The page does the transform **in the browser** (a JS port of
   `tools/nvram_gain.py`, verified byte-identical to the Python tool on this unit's real `/cali`); `install.sh` uses `python3` +
   `bin/nvram_gain.py`, degrading to stock if python is absent.
6. **Optionally set up the no-PC touch launch** (the `--boot` / "hold 3 s" box): push `naco_keywatch_g2` to `/cache/naco`
   (chcon into a kmem-capable DJI domain, default `dji_sys_exec`), `naco.rc` to `/data/local/tmp/odji` (chcon
   `vendor_configs_file`), plant the saved-command trigger in `/cache/upgrade_test`, and `start naco_watch`. This is exactly
   `g2/naco/boot/setup_boot_launch_g2.sh`.
7. **Optionally start now** — `setsid sh .../naco_g2.sh start`, then watch `naco.log` for `NACO_STARTED`.

## How it differs from the G3 installer (and why)

| | G3 (`goggles/`) | G2 (`g2/`) |
|---|---|---|
| Device / firmware check | `ro.dji.build.version` 10.00.62.24 (fw 01.00.1400) | `ro.product.device` e3t_zv900 **and** build 10.00.81.97 (fw V01.14) |
| Enforce word | `0x17b6648`, guard `0x01000100`/`0x01000000`, byte at `+1` | `0x12c85b4`, guard `0x00000001`/`0x00000000`, byte at the word |
| Start trigger | hold **BACK** (event0) | hold the **touchpad** 3 s (event7) |
| On-device tree | `/data/local/tmp` + `/data/local/tmp/odji` (+ LD_PRELOAD mods) | `/data/local/tmp/naco` (+ `/odji` for `naco.rc`); no mods |
| Enable ADB each boot | toolya, per power-up | none — GxVRX root rides the OTA; adb is on every boot (PID `2ca3:0021`) |
| Radio code shipped | yes — a from-source MIT **hook** injected into DJI's *running* radio | **no** — G2 reflashes whole **decrypted DJI images**, which can't ship |
| Radio images | n/a (hook only) | **user-supplied** via the in-page picker or `--images DIR` |
| Local server port | 8723 | 8724 |

## Radio images — the one real difference, and the reason the package can't be a copy

The G3 package is self-contained because everything on its radio side is **compiled from source in this repo**
(`third_party/opendji-analog/sdr/s2_ap_hook.c`, MIT): a small hook injected into DJI's radio firmware while that firmware
keeps running. DJI's code is never copied out.

The G2 radio bring-up (`naco_g2.sh` → `radio_up`) is different in kind: it **fastboot-flashes whole images into the radio's
RAM** — `cp_m1_plain.img`, `normal_adb_plain.img`, `info_plain.img`. Those are DJI's own `cp.img`/`normal.img`/`info.img`,
**decrypted with DJI's keys and patched** (`g2/pigeon/offsets_8197.py`, `bake_m1_8197.py`). Shipping them would be
redistributing decrypted DJI firmware — against this project's rule and a copyright problem. So:

- **The package never contains any radio image.** `make_release.sh` builds `bin/` from repo source only; no `.img` goes near it.
- **The user supplies their own**, from their own goggles, at install time:
  - Browser: the **"Load radio images"** step. The page reads the files the user picks (`cp_m1_plain.img`,
    `normal_adb_plain.img`, `info_plain.img`, `tune.bin`, `SHA256`), verifies each against the `SHA256` with WebCrypto, and
    pushes them to `/data/local/tmp/naco/radio` over USB. **Nothing is uploaded anywhere** — the page only fetches its own
    files and talks to USB.
  - adb: `./install.sh --images DIR` (DIR = the folder they baked the images in; verified against `SHA256` before pushing).
- The `/cali/sdr/nvram/*` calibration is read off the device at runtime by `radio_up`, never packaged.
- `tune.bin` is NACO's own compiled tune hook, but it is baked per-firmware and travels with the images (it's in the same
  `SHA256`), so the picker treats it as part of the user's bundle.

Skipping the images still gives a working **software-only** install; NACO just won't start a picture until images are present
(`check` / the page say so, and `start` refuses with a clear message).

## Building the package

```sh
PIGEON_ADB=/abs/path/to/pigeon_adb  g2/install/make_release.sh  /path/to/ndk/.../llvm/prebuilt/<host>/bin
```

Needs: Android NDK llvm bin (`aarch64-linux-android28-clang`, `clang`), `arm-none-eabi-gcc` (radio programs), `node` (the
web script: `cd g2/web && npm ci` once), `python3`, `git`, `zip`. Output: `dist/naco-g2-<ver>.zip` and the unzipped folder.
`<ver>` is `g2/VERSION` + the short git commit. Bump `g2/VERSION` with every installed change.

The web script is built by `g2/web/build.sh` (esbuild bundles `src/app.js` with Tango). To iterate on the page without a full
release, run `g2/web/install-web.sh` from a folder that has `install.html`, `install-web.js`, `VERSION` and `bin/`.

## Hosting on the portal (mediabox.nacofpv.com)

Identical contract to `docs/WEB-INSTALLER-HOSTING.md`, just a second version folder:

- **HTTPS (or localhost)** only — WebUSB/WebCrypto need a secure context. **Top-level page, not an iframe**; don't send
  `Permissions-Policy: usb=()` (if any is set it must allow `usb=(self)`).
- Serve the whole package folder under one directory URL (e.g. `/vrx/install/g2/<ver>/install.html`, with `bin/<file>` and
  `VERSION` resolving beside it); allow-list + realpath-check like the existing routes; behind `@login_required` / `VRX_PAUSED`.
- **CSP:** `default-src 'none'; script-src 'self'; style-src 'unsafe-inline'; img-src 'self'; connect-src 'self'; base-uri 'none'; form-action 'none'; frame-ancestors 'none'`.
- **MIME:** `.html` text/html, `.js` text/javascript, `VERSION` text/plain, `bin/*` application/octet-stream;
  `X-Content-Type-Options: nosniff`; `Cache-Control: no-store`.
- Keep `source.tar.gz` downloadable beside it (the hosted script is GPL). Licences are static files in `LICENSES/`.
- **No DJI firmware** on the portal, ever. The page never serves an image; the picker is purely client-side (USB only).
- The page looks elements up by id (listed above); a rebrand changes only `install.html` + CSS.

## On-device effects, safety, removal

- Files land only under `/data/local/tmp/naco`, `/data/local/tmp/odji/naco.rc`, `/cache/naco`, `/cache/upgrade_test`.
- The radio change is RAM-only; a power cycle gives the stock radio and UI back.
- Remove: **Remove NACO** in the page, or `./install.sh --remove`, runs `naco_uninstall_g2.sh` (stops NACO, deletes the
  files, clears the boot trigger).

## Licensing

Decoder/daemon GPL-3.0; viewer/touch/recorder/boot-watcher/radio-programs MIT or GPL as marked in source; `die_probe`
OpenDJI (MIT); Tango (ADB-over-WebUSB) MIT. `source.tar.gz` is `git archive HEAD g2 third_party`. No DJI code.

## To verify before a real release (open items)

1. **`pigeon_adb` provenance.** Its source is not in the repo; `make_release.sh` requires `PIGEON_ADB=<path>` and refuses
   without it. Confirm what it is built from and under what licence before it is ever bundled/redistributed (`die_probe` is
   fine — OpenDJI MIT, built from source here).
2. **SELinux exec label for the boot watcher.** Default `dji_sys_exec`; `setup_boot_launch_g2.sh` notes it may need
   `dji_display_exec` or `start_dji_camera_exec`. The page/`install.sh` print the watcher's context and warn if it isn't in a
   kmem-capable domain. Verify on the actual second device before trusting a no-PC boot.
3. **Per-device radio calibration.** Whether images baked on one pair work on another is unverified — the picker sidesteps
   it (each user supplies images from their own goggles), but document the expectation when sharing.
4. **End-to-end test.** Build the zip, serve it, and run Connect → Load radio images → Install → Start on a real rooted G2;
   then test `install.sh` the same way. Windows needs one real test (Zadig WinUSB driver, `install-web.bat`).
5. **Receive-gain hold + sender mode.** The in-browser transform is verified **byte-identical on this unit's real `/cali`** —
   both to `tools/nvram_gain.py` and to the `-50s` table actually flown (sha `e0129f62…`). The adb orchestration it drives (pull
   `/cali` as root, push `rf_nvram_-50s.bin` + `RFSHA-50s`, on-device `sha256sum -c`, write `naco-gain` and `naco-sender-mode`)
   was run end-to-end on the G2 (2026-12-25) via `gain_install.sh` and the package `install.sh` gain block — both OK, checksums
   pass. Still to do from an actual **browser** session: click Connect → grant USB → Install and confirm the page's Tango
   `sync.read`/`sync.write` do the same (the USB device-grant needs a human, so it can't be scripted).
