# NACO mode for the DJI Goggles 2: analog FPV on the goggles' own radio

Watch analog 5.8 GHz FPV video on a DJI Goggles 2 with **no extra hardware**: no receiver, no dongle. The goggles' own
radio is used in receive mode and the picture is decoded on the goggles and shown full screen, with a small touchpad menu
(band, channel, aspect). **Receive only: nothing here transmits.** Beta: expect rough edges. You are testing it.

## What you need

- A **DJI Goggles 2 (e3t_zv900) that is yours, on firmware V01.14 / 10.00.81.97, already rooted** with `adb` working
  (`adb shell id` shows `uid=0`). The installer checks the device and firmware and refuses anything else. Getting to a
  rooted V01.14 is a one-time procedure (GxVRX on V01.05, then the DJI Assistant 2 update to V01.14) and is outside this
  package — the browser installer's Step 1 links it; full detail is in the project's `G2-ROOT-AND-UPGRADE.md`.
- A computer with desktop **Chrome** or **Edge** (for the browser installer), or `adb` (Android platform-tools) for the
  terminal installer.
- An analog 5.8 GHz video transmitter (VTX) to look at.
- **Your own radio images.** See "Radio images" below.

## Radio images (not included — your own)

A live picture needs the radio brought up in receive mode, which loads image files into the radio's RAM. **Those images are
DJI firmware and are not in this package** — they are never shipped or redistributed. You supply the ones **you baked from
your own goggles** (`cp_m1_plain.img`, `normal_adb_plain.img`, `info_plain.img`, `tune.bin`, `SHA256`), and they are loaded
into RAM only (a power cycle restores the stock radio). Only ever use images from goggles you own.

## Install from the browser (no adb needed)

- **macOS / Linux:** `./install-web.sh` in this folder (needs python3, which both have).
- **Windows:** double-click `install-web.bat`. Chrome needs the WinUSB driver on the goggles' ADB connection (one time,
  with Zadig; the page explains). *Not yet tested on Windows by the author.*

It opens `http://localhost:8724/install.html` in your browser. Use desktop **Chrome** or **Edge** (not Firefox or Safari:
no WebUSB). The page runs on this computer only and talks to the goggles directly; it sends nothing anywhere else. Follow
its steps: Connect, (optionally) Load radio images (your own), Install.

## Install from a terminal (adb)

Plug the rooted goggles in over USB, then in this folder:

```sh
./install.sh --boot --start --images /path/to/your/image/folder
```

- `--boot` makes NACO startable without a computer: after a power-up **hold the touchpad for 3 s** to start NACO, hold again to stop.
- `--start` runs NACO now (the radio takes about a minute to come up; needs `--images`, or images already present).
- `--images DIR` pushes **your own** radio images from `DIR` (the folder you baked them in). Omit it to install the software only.
- The installer also **holds the receive gain** (default `-50s`) and sets **sender mode `levw`** — the settings this release was
  flown with, for a steady picture and the colour. It builds them from **your own** goggles' `/cali` (read only), and a power
  cycle restores DJI's defaults. Change with `--gain=-60s` (for close-in) or an even dB, or `--stock` to leave both to DJI. The
  terminal installer needs `python3` for this step; the browser installer does it without python.
- Without flags it only copies the files. `./install.sh --check` shows the state; `./install.sh --remove` takes it all off.
- **Updating:** run the new installer the same way. It finds an older NACO, stops it and deletes all its files before copying
  the new one (keeps the touch-hold launch if the old one had it, and remakes the gain table and sender mode from your `/cali`).

## Use

- While waiting you see the NACO logo. When a picture arrives it fills the screen.
- **Tap the touchpad**: menu. Swipe up/down to choose a row, left/right to change it, tap to apply, two-finger tap to close.
  Rows: MODE (analog), BAND, CHANNEL, ASPECT (4:3 / 16:9), GVR (goggles video recording to the SD card), EXIT NACO.
- **Hold the touchpad 3 s**: start / stop NACO (needs `--boot`, or run `naco_g2.sh arm` once per power-up).
- A power cycle returns the goggles completely to stock (the radio change lives in RAM only).

## Safety

Everything is installed to `/data/local/tmp` and `/cache`; nothing is written to `/system`, `/vendor`, the bootloader or the
radio flash. `./install.sh --remove` (or Remove in the page) takes it all off again. Use it only on your own goggles.
Receiving analog video is passive; do not use any of this to interfere with anyone else.

## Known limits (beta)

- Firmware V01.14 / 10.00.81.97 only. Analog only.
- The GVR recorder is ported but not yet proven on the Goggles 2.
- Switching bands/channels takes about a second.
- The no-PC touch launch depends on an SELinux label that is device-verified; if the touch-hold doesn't start NACO after a
  power-up, see `G2-WEB-INSTALLER.md` (SELinux label) or just use `naco_g2.sh arm` from adb once per power-up.

## When something is wrong

Run `./install.sh --logs` (or Collect logs in the page) and send the log file it writes, plus what you saw (and what VTX you
used). It contains only NACO's own logs and the firmware build string. Look inside before you send it if you want.

## Licences

The decoder and daemon are GPL-3.0; the viewer, touch, recorder, boot watcher and radio programs are MIT/GPL as marked in the
source. `die_probe` is OpenDJI (MIT). ADB-over-WebUSB in the browser installer is Tango (MIT). Full source is in
`source.tar.gz`; licence texts are in `LICENSES/`. The logo is NACO FPV's. **No DJI firmware or code is included.**
