# Goggles 2: what an installer has to do (from 0.5.31)

For whoever installs NACO on a rooted Goggles 2 (`e3t_zv900`, firmware `10.00.81.97`) and for whoever maintains the installers: the
developer scripts here, and the one-command, terminal and browser installers of the `g2-web-installer` branch. What is new since 0.4.0, the
version those were written for: **files alone no longer give the picture that was flown. Two settings have to be made on each pair of goggles.**

## The short way (developer scripts, macOS/Linux)

    cd g2
    export SERIAL=<adb serial, or USB port such as 0-1.1.2 when a Goggles 3 with the same serial is plugged in too>
    bash tools/is_g2.sh $SERIAL                         # stops unless this is a Goggles 2
    bash naco/build_install.sh OUTDIR IMGDIR            # first install: builds, copies, starts nothing
    bash naco/upgrade.sh OUTDIR IMGDIR                  # later ones: keeps the old version in was-VERSION, checks every file by MD5
    bash naco/gain_install.sh WORKDIR -50s -50s         # once per pair: the gain table and the sender mode
    bash naco/boot/setup_boot_launch_g2.sh NDKBIN       # once: the 3 s hold starts NACO without a computer

- `IMGDIR`: `cp_m1_plain.img normal_adb_plain.img info_plain.img tune.bin SHA256`. `OUTDIR`, `WORKDIR`: any folders outside the repo.
- `NDK` (environment): the NDK's `llvm/prebuilt/<host>/bin`. `pigeon_adb` and `die_probe` must already be in `/data/local/tmp`.
- `adb` must be root and SELinux permissive; NACO must be off (all of them refuse while `naco.lock` exists).
- Do not run `naco_g2.sh arm` when the boot watcher is set up: two watchers start NACO twice on one hold.

## What has to be on the goggles

All in `/data/local/tmp/naco`:

| File | From | Needed |
|---|---|---|
| `NACO_VERSION` | `g2/VERSION` | yes (splash, log, `upgrade.sh`) |
| `naco_g2.sh`, `g2_live`, `naco_view_g2`, `naco_touch_g2`, `naco_dvr_g2`, `naco_logo_540.rgb` | built / copied | yes |
| `pigeon_adb`, `die_probe` | prebuilt / built | yes |
| `radio/pigeon_iq_direct`, `radio/pigeon_tune` | built | yes; **must be the same version as `naco_g2.sh`** (older senders do not know `levw`) |
| `radio/cp_m1_plain.img`, `normal_adb_plain.img`, `info_plain.img`, `tune.bin`, `SHA256` | the owner's images | yes for a picture |
| `radio/rf_nvram_-50s.bin`, `radio/RFSHA-50s` | made from these goggles' `/cali` | **yes for the flown picture** |
| `naco-gain` containing `-50s` | setting | **yes for the flown picture** |
| `naco-sender-mode` containing `levw` | setting | **yes for the flown picture** |

Boot start: `/cache/naco/naco_keywatch_g2`, `/data/local/tmp/odji/naco.rc`, `/cache/upgrade_test/` (`G2-BOOT-LAUNCH.md`).

## The two settings

**Gain table.** DJI's radio changes its receive gain in steps, every 0.49 s; close by the strong steps overload (ripples), far away the weak one
is lost in noise. `-50s` is a copy of the calibration file with -50 dB in every receive row and the -70 dB word in the rows from -40 dB up.

1. Read `/cali/sdr/nvram/rf_nvram.bin`. **Only read it. Nothing may ever write to `/cali`.**
2. Make the copy: `python3 -I tools/nvram_gain.py IN rf_nvram_-50s.bin -50 -40 -70`. The tool refuses unless the file is 114736 bytes, starts and
   ends with the `SDRH` marks, has the right checksum, and holds exactly 6 + 30 gain ladders; it then redoes the checksum. A port of it (the
   browser page needs one in JavaScript) must keep all of these checks and give the same bytes as the Python tool.
3. Write `RFSHA-50s`, two lines, two blanks between checksum and name:

       <sha256 of the copy>  rf_nvram_-50s.bin
       <sha256 of the original>  /cali/sdr/nvram/rf_nvram.bin

4. Put both into `radio/`, run `cd radio && sha256sum -c RFSHA-50s` there, and only then write `-50s` to `naco-gain`.

The table belongs to one pair of goggles: never put it in a package, never copy it to another pair. At each start `naco_g2.sh` checks
`RFSHA-50s` and falls back to DJI's own gain if anything does not fit; the copy goes into the radio's RAM only.

**Sender mode.** `echo levw > naco-sender-mode`. Without the file NACO uses `pick`, an older mode. With a held gain, `levw` also makes the
receiver tune by the picture's sync tip (`--aim-fit`), which is what gives the colours.

Without the two settings NACO still works, with overloaded steps and paler colours. An installer should say so rather than finish silently.

## Checks after an install

- `NACO_VERSION` is the new version; MD5 of every copied file equals the one sent.
- `radio/`: `sha256sum -c SHA256` and `sha256sum -c RFSHA-50s` both fine.
- After the first start, `naco.log` has: `gain: held at -50s dB`, `radio: analog image loaded`, `speed: 1200000`, `sender: levw`,
  `radio: real-time limit 990000`, `NACO_STARTED`. "DJI's own" in the gain line means the table was not used; "real-time limit NOT set" means
  a stutter once a second.

## Updating and removing

- Keep `naco-gain`, `naco-sender-mode`, `radio/rf_nvram_*` and `radio/RFSHA*` over an update. **An installer that removes the old version first
  has to save these or make them again.** Make the table again after a DJI firmware update (the check fails if `/cali` has changed).
- Back one version: `cp -p was-VERSION/* .` and `cp -p was-VERSION/radio/* radio/`. Back to DJI's gain: `gain_install.sh WORKDIR stock`.
- Removing takes away `/data/local/tmp/naco`, the watcher, `naco.rc` and the trigger. A power cycle always gives the stock radio.

## Switch files (in `/data/local/tmp/naco`; normally none)

| File | Effect |
|---|---|
| `naco-repairs` | with a held gain: keep the three repairs made for the overloaded step |
| `naco-no-edge` | no colour correction for the edge of the radio's band |
| `naco-rt-stock` | leave the radio's real-time limit alone (stutters) |
| `naco-stock-speed` | leave the processor at 800 MHz (too slow for the decoder) |
| `naco-one-receiver` | first receiver only; `naco-sender-mode` goes before it |
| `naco-keep-radio` | keep the analog image in the radio when NACO stops (tests) |
| `naco-no-album` | no media server restart after a recording: DJI's album shows it only after the next power-on (set on the goggles this was flown on) |
| `naco-dvr` | recorder on; made and removed by the GVR row of the menu |

## Known limits (0.5.31)

- Ripples with the drone right beside the goggles, faint ones on some plain walls.
- A channel change costs a few seconds of flicker while the receiver tunes.
- Tried on one pair of goggles, NTSC cameras.
- 0.5.31 = 0.5.30, which was flown, with wider limits for moving the panel's timing (fewer blinks); that change itself has not been flown.

## For the `g2-web-installer` branch

- It left this line at `4177d01` and holds 0.4.0. Merging main conflicts in `g2/VERSION`, `g2/docs/G2-FINDINGS.md`, `g2/naco/naco_g2.sh` and
  `g2/pigeon/src/pigeon_iq_direct.c`: its three changes there are the receiver choice, which main has in a newer form. Compare, then take main's.
- To add: the two settings in `install_g2.sh`, `release/install.sh` and `web/src/app.js`; keeping them over an update; the checks above.
