# NACO mode on the Goggles 2

Runs on the goggles alone. DJI's menus and link stop only while NACO runs; a power cycle always gives the stock goggles back.

| File | What | License |
|---|---|---|
| `naco_g2.sh` | start, stop, status, arm, disarm; includes the radio bring-up (image in RAM only) | GPL-3.0 |
| `naco_touch_g2.c` | start gesture: one finger held still 3 s on the touchpad | MIT |
| `naco_view_g2.c`, `naco_ui_g2.h` | splash, picture (NV12 on VIDEO0), menu, "NACO OFF"; after `n3/view/` | MIT |
| `touch_g2.h` | touchpad gestures (test: `tools/touch_test.c`) | MIT |
| `../pigeon/src/daemon/g2_live.c` | receiver and decoder; takes channel picks from `analog.cmd` | GPL-3.0 |

    ./build_install.sh OUTDIR IMGDIR                      # build, copy to /data/local/tmp/naco, start nothing
    adb shell sh /data/local/tmp/naco/naco_g2.sh arm      # once per power-on: the 3 s hold then starts NACO

    ./upgrade.sh OUTDIR IMGDIR                            # a new version over an old one, which stays in was-VERSION
    ./gain_install.sh WORKDIR -50s -50s                   # once per pair of goggles: gain table and sender mode; needed for the flown picture

`arm` only without the boot watcher (`boot/`): with both, one hold starts NACO twice. All of it: `../docs/G2-INSTALLERS.md`.

## Using it: the touchpad

The Goggles 2 have no buttons for this, only the touchpad. All gestures are with one finger unless noted.

| Where | Gesture | What it does |
|---|---|---|
| DJI's screen | hold one finger still for 3 s | starts NACO (splash, "NACO LOADING", about 25 s) |
| NACO, menu closed | tap | opens the menu (on the BAND row) |
| NACO, menu open | swipe up / down | previous / next row |
| NACO, menu open | swipe left / right | previous / next value of the row (band, channel, aspect) |
| NACO, menu open | tap | next value of the row; on EXIT NACO: leaves NACO |
| NACO, menu open | tap with two fingers | closes the menu |
| NACO, anywhere | hold one finger still for 3 s | leaves NACO ("NACO OFF", DJI's screen after about 30 s) |

- A band or channel change is tuned one second after the last step, or at once when the menu is closed.
- The menu closes by itself after 15 s without a touch.
- "Still" means the finger wanders less than about a fifteenth of the pad; a hold that moves, or a second finger, does nothing.
- DJI's own gestures are untouched: a two-finger hold still locks DJI's screen, and DJI's screen gets every touch while NACO is off.
- Rows: MODE (analog only for now), BAND (A B E F R L D U O H X, those the radio can tune), CHANNEL 1-8, ASPECT 4:3 / 16:9, GVR, EXIT NACO.
- GVR (as on the G3): the row makes or removes the switch file `naco-dvr`. A blinking red dot top left means a recorder reports
  "rec" in `dvr.status` (at least once a second; older than 3 s does not count). The recorder is `../dvr/naco_dvr_g2.c` (the G3 one, ported
  2026-12-22): it builds and the launch script starts it, but it has NOT YET RUN on the goggles. Without it ON shows "NOT RUNNING".
- The hold works without a PC after a power cycle once the boot watcher is set up (`../docs/G2-BOOT-LAUNCH.md`); without it,
  `naco_g2.sh arm` once per power-on.

For comparison: Goggles 3 uses its keys (centre opens/applies, up/down row, left/right value, BACK closes, BACK held 3 s
toggles NACO); the N3 has two keys (OK = next row, OK held = change, Back = close, Back held 3 s = toggle).

Not there yet: signal bars (no level measured), a recorder proven on the goggles, antenna choice, panel paced to the camera. The radio images are DJI's firmware: never in the repo.
