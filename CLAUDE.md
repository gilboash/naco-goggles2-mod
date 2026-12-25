# NACO — DJI Goggles 2 analog-FPV mod

Private project to run **NACO** (analog FPV *receive* mode) on a **DJI Goggles 2 the user owns**
(`e3t_zv900`, firmware V01.14 / `10.00.81.97`, rooted). Receive only — nothing transmits.

## Principles
- **Own device only.** Nothing here touches hardware the user doesn't own.
- **Receive only.** The radio is brought up in receive mode; NACO never transmits.
- **Reversible by default.** Everything is RAM-only or pushed to `/data/local/tmp` and `/cache`; a
  power cycle restores the fully stock radio and UI. Nothing is written to `/system`, `/vendor`, the
  bootloader or the radio's flash.
- **No redistribution of others' firmware.** DJI firmware (the radio images) and any HDZero reference
  spec are never shared, published, or put in a shareable build. The images under `g2/install/images/`
  are the user's own, kept **only** for private disaster recovery in this private repo; `.gitattributes`
  export-ignore keeps them out of any `source.tar.gz`. If this repo is ever made public or shared,
  strip `g2/install/images/` and `g2/install/prebuilt/` first.

## What's here
- `g2/` — the whole project: receiver/decoder (`pigeon`, `decoder`), viewer/touch/recorder (`naco`,
  `dvr`), radio tooling (`tools`, `pigeon`), install tooling (`install`), the browser installer (`web`),
  assets (`assets`), and documentation (`docs`).
- `third_party/opendji`, `third_party/opendji-analog` — OpenDJI (MIT): `die_probe` source + licences.

## Key facts (verify before relying on any)
- Device `e3t_zv900`; firmware **`10.00.81.97`** (V01.14) only — radio offsets and the SELinux enforce
  address are firmware-specific. **Never guess the enforce address.**
- Rooting is a one-time GxVRX (on V01.05) + DJI Assistant 2 (→ V01.14) procedure — see
  `g2/docs/G2-ROOT-AND-UPGRADE.md`.
- The release is flown with the receive gain held (`-50s`) and sender mode `levw`, both built at install
  time from this unit's own `/cali` (read only, never written) — see `g2/docs/G2-INSTALLERS.md`.

## Install (start here)
- Full guide: `g2/docs/G2-INSTALL.md`. Installer spec: `g2/docs/G2-INSTALLERS.md`.
  Browser installer: `g2/docs/G2-WEB-INSTALLER.md`.
- Own device, one command: `g2/install/install_g2.sh`.
- Build the browser + adb package: `g2/install/make_release.sh <NDK-llvm-bin-dir>`.

## How the user works
Pragmatic, execution-oriented; prefers simple solutions and reasonable assumptions over waiting for
every detail. RAM-only / reversible before anything persistent.
