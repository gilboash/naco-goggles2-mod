# third_party/opendji-analog

Source: https://github.com/0x796935/OpenDJI-Analog (MIT, Copyright (c) 2026 LAP87; see LICENSE), commit ccc40b8ae580, fetched 2026-12-08.
A fork of OpenDJI with a field-FM capture path (`CMD_IQ_FIELD_FM`), RX gain control and continuous RX for the Goggles 3.

Files: `sdr/s2_ap_hook.c`, `sdr/s2_ap_hook.ld`, `sdr/atan2_6x6_itcm.h`, `sdr/fm_s8_ap.h`.

Local changes (marked `LOCAL CHANGE (djigogglesdr)` in the source):
- Command 17 (`CMD_CONT_RX`) added to the dispatcher so the same daemon drives either hook.
- `run_iq_field_fm()`: flag 16 starts every field at the live edge of the capture instead of continuing from the previous field.
- `g3_set_continuous_rx()`: writes the six L1C2 code words only if each holds its stock or its patched value.

Built as `build/radio/s2_ap_hook_g3_fm.bin`, beside the older hook from `third_party/opendji` (`s2_ap_hook_g3.bin`), which stays the default.
