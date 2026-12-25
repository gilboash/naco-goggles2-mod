# OpenDJI (vendored, MIT)

These files are copied from **OpenDJI by LAP87**, unmodified except where a file says LOCAL CHANGE (djigogglesdr), so that this repository builds and installs without
cloning anything else.

- Upstream: https://github.com/LAP87/OpenDJI
- Pinned commit: `c140dbf24e30af73329390961a078cb39a349c94` (2026-12-07)
- Licence: MIT, see `LICENSE` (root) and `LICENSE.mods` / `NOTICE.mods` (the `mods/` part). Keep them with the files.

What is here, and why:

| Path | Used for |
|---|---|
| `sdr/s2_ap_bringup.py`, `sdr/sparrow2_lk_dump.py` | host-side radio bring-up (loads the volatile hook into the Sparrow2 radio) |
| `sdr/s2_ap_hook.c`, `sdr/s2_ap_hook.ld` | the radio hook (built for fw 1400 with `-DTARGET_G3_1400`) |
| `sdr/s2_usb3_ctl.c`, `sdr/die-usb/` | USB client and the usbfs probe the bring-up script drives on the goggles |
| `sdr/fm_cvbs_demod.[ch]` | stock FM/CVBS demod linked into the daemon (kept for the dBm reading and spectrum view) |
| `sdr/s2_sdr_daemon.c` | the **upstream** daemon, kept pristine for reference only; the daemon that is built is `goggles/daemon/s2_sdr_daemon.c` (derived from it, with our changes; diff in `patches/`) |
| `mods/api.h`, `mods/hookkit.h`, `mods/loader/` | the LD_PRELOAD loader and mod API |
| `mods/mods/display-hook`, `mods/mods/input-guard` | display pass-through and the optional stock-key block |

No DJI firmware or binaries are included. The bring-up script uses the firmware images already on the goggles.
The upstream files were reviewed by the author before the first use on their own unit.

To update: copy the same files from a newer upstream commit, rebuild, retest on the goggles, change the commit above.

Local change (NACO): `mods/mods/display-hook/display_hook.c` has one lock around all pushes and `odji_display_hook_set_filter()`,
used by `goggles/naco/ui_shield.h` to cover stock UI frames.
