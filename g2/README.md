# g2 — NACO analog on DJI Goggles 2 (ZV900 / Pigeon)

Port of the G3 NACO analog-FPV stack to the user's own DJI Goggles 2, rooted on
firmware **V01.05**, now on **V01.14** (`e3t_zv900`). Receive-only, RAM-only / reversible first.

**Install it:** the full fork-to-flight guide (backup, root to V01.14, build, bake
your own radio images, install over USB/the browser, no-PC launch, uninstall) is
[`docs/G2-INSTALL.md`](docs/G2-INSTALL.md). Start with `install/g2_preflight.sh`.

**Separate path:** everything G2 lives here in `g2/`. It never touches `goggles/`
(G3) — the same rule the N3 port follows.

## Layout
- `naco/`: NACO on the goggles: start script, viewer, touch, install and upgrade scripts, start after power-up (`naco/README.md`).
- `pigeon/`: the radio side: the sender that runs on the radio, the image bake, the receiver program `g2_live`.
- `decoder/`: the analog decoder, from the G3 (GPL-3.0). `dvr/`: the recorder. `tools/`: tests and measuring tools.
- `docs/G2-INSTALLERS.md`: **installing and updating, and what every installer has to do.**
- `docs/G2-ROOT-AND-UPGRADE.md`: root and firmware V01.14. `docs/G2-BOOT-LAUNCH.md`: starting without a computer.
- `docs/G2-WEB-INSTALLER.md`: the browser installer and its package. `docs/G2-FINDINGS.md`: all measurements. `docs/G2-PORT-PLAN.md`: the first plan.

## Status
Analog video in flight on firmware V01.14 (`10.00.81.97`), started by a 3 s hold on the touchpad, no computer needed. Version: `VERSION`.

## Ground rules
Own device only. Receive-only, never transmit. No guessed tune/write commands at
the radio. RAM-only / reboot-reversible before anything persistent. DJI firmware
and the HDZero spec are never redistributed or committed.
