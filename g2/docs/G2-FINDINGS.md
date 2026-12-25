# G2 findings log (what the device told us)

## 2026-12-25 (09:52 to 10:20): beside a G3; why the colours are pale; 0.5.28

- G2 (0.5.27) and G3 side by side, same flight, both DVRs (goggles-backups g2-g3-sidebyside-20261225, G3 1.80 s later). Lost at the same spot in the kitchen;
  frames over the noise mark there 14 % each. On the way out noise spikes in 7 % of the G2's frames, 2 % of the G3's.
- **Colour**: E6, still: G2 17-60 % of the G3's, turned by 15-70 degrees, both by brightness. Measured on raw recordings: tip -2.5 MHz, blank -0.2, white +3.7
  (0.058 MHz per IRE). (1) The radio's hole at 0 MHz: the burst sits on it, and where the picture is 3.58 MHz from the centre its colour falls into it. levv
  leaves the hole; meant for blank at +750 kHz, but it is mostly at -200..+400. Filled (levw): 13-35 % more colour, same recording. (2) The band ends at
  +-4.75 MHz: beyond about 1.2 MHz from the centre one of the colour's two halves is cut off. Given back in g3_live.h (g3_edge). Simulation cc/sim2.py.
  Both together about twice the colour on two recordings. Hue and strength against the G3 NOT checked yet.
- 0.5.28 live on E6 beside the G3: 58-75 % of its colour (mean 11 against 16; before 4.7), but speckles in lights and pink walls: another drone, tip at -1.05 MHz, so
  white at about +5.1, past the band's edge; blank read 270 or 870 by turns. 0.5.29 aims by the tip, at -2.8 MHz (--aim-fit). Not flown yet.
- 0.5.29 flown (DVR 0946): tip at -3.06 MHz, the user: "color much better", "penetration also good", but constant fine ripples close by. Overload: how square I and Q
  are (mean of r e^-4ja over r) close by, E6: strong steps 0.26 at -60, 0.23 at -56, 0.06 at -50; the weak step 0.004 at all three; with -60s the weak step
  gets the -80 word and overloads too. Table -50s (`nvram_gain.py IN OUT -50 -40 -70`), R6 close by: 0.004-0.009 in all steps, level even within 4 dB, no
  ripple in the decoded picture. Cost in range by the noise figures: 0.3 dB at most. Not flown yet.
- Flight with -50s (0.5.29, DVR 0947), the user: "best release to date", with a hiccup towards the end. Not the processor: the decoder was at 83 % with all strips up to the
  channel change (R6 -> L6 -> R6 by touch, 6 s without a picture); its 93 % in the last 10 s began as NACO was being left. In the last seconds of the flight the viewer moved the
  panel's phase three times in 4 s (0.35, 0.30 and 0.53 s): bands 10.2 ms EARLY were read as 6.5 ms late (rule of 0.5.26: above 0.6 of a frame = late), with 0 late bands in that 5 s.
  0.5.30 takes the bands of a field round their own middle and judges only the low end (`tools/pace_low_test.c`: the old rule gives -6543 there, the log had -6518). Not flown yet.
- Flight with 0.5.30, the user: "it looks good". Decoder 82 %, no false late reading in flight; two panel moves 65 s in: low end 7277 us, just over the limit of 7000 with no band
  late, aimed at 2000, landed at 611, so moved again. The low end landed 1.1-1.7 ms below the aim in several logs. 0.5.31: aim 3500, upper limit 9000 (at most 1.5-2 ms more delay).
  Installed, not flown. `gain_install.sh` now makes -50s and sets levw (run on the goggles: same bytes as the table flown). What installers have to do: `G2-INSTALLERS.md`.
- Breaks close by, E6, still, strips torn a minute (G2 / G3): 81-89 / 7 at 99 % in a run started on R6 and changed to E6; 17-19 / 26 at 100 % and 17 / 21 at 99 %
  in runs started on E6. So not the limit (stays 99 %); the channel change is the suspect. Losses the same in the first two (5-6 gaps a second).
- The decoder's load goes from 80 to 90 % after 85-130 s in three flights, not in 270 s of standing still. Open.

## 2026-12-25 (09:28 to 09:47): the radio's first gain step levelled (0.5.26, naco-gain -60s); a stutter once a second

- Old bursts with DJI's own table: noise 6, 13, 41 dB in the three steps, so each step reads its own row. `nvram_gain.py IN OUT -60 -40 -80` gives the rows from
  -40 dB up the -80 word, all others -60. Noise only, R6: receiver 2 at 33 dB for the whole 345 ms burst (plain -60: 12 then 29). With the edge at -34 the low step
  stays (32 and 13), so the first step reads a row in -40..-36. Two bursts with a drone were too weak to judge the picture by.
- Flight, 25 mW, R6 (DVR 0941): the user: "penetration and image are better, but i keep getting hiccups".
- DVR grain in noisy 8-s stretches, strength of the 0.49 s rhythm against the median of 0.5-8 Hz, median over the stretches: -44 about 200, -50 8, -60 19,
  -60s 5. Different flights and paths; few stretches.
- Panel: 0-21 late bands per 5 s; the new rule for late bands acted twice in the first seconds.
- **The hiccups**: naco.log "real-time limit pigeon_adb: claim iface 6 failed". That one call to the radio failed, the 950 ms limit stayed, and the sender stood
  still about 35 ms once a second for the whole flight (lost 28-33 of 665 pieces a second against 6-10; "waiting over 5 ms" at every x.076 s; stalls=1 in every
  report). The six flights before it all had 990000. Not the gain table.
- 0.5.27, NOT installed: the step is tried again up to eight times and the log says so if it still fails. Tested with a pretended radio only.

## 2026-12-25 (07:30 to 07:45): flights at -60, -50, -60; the panel lock fails again after a channel change

- 0.5.25 = 0.5.24's code with `naco-gain` -60 (copies for -56, -50, -44 also on the goggles; the splash still says 0.5.24, the viewer was not rebuilt).
- First -60 flight (07:33, DVR 0936/0937): a DIFFERENT drone (the user). Break-ups even close by; no tuning reading for the first 12 s of picture, blank read
  2070-2910 kHz. Not a judgement of the gain: the close-range streams of 07:12 replayed through the decoder give a valid reading at -50, -56 and -60.
- -50 (07:38, yesterday's drone, DVR 0938/0939): trim -1 as usual, blank 330, noise 0.7.
- -60 again (07:42, yesterday's drone, DVR 0940): the user: "60 was definetly better in penetration". Blank read 1110-1410, no trim (the limit is 600 off the
  aim of 750; it sat at about 500-600). Left on the goggles at -60.
- Seconds with a signal, share with full sync: -44 last night 28 %, -50 85 %, -60 80 %. Different flights and paths: not a measurement of the gain.
- **Panel lock, -60 flight:** three corrections in the first 8 s (each asked for 1.1-1.4 ms; the low end stayed under 1 ms), then "holding"; the channel was
  changed and back; 1227-1339 of 1640 bands late for 25 s. pace_fresh did not help: the picture never went away. Cause in the controller's input:
  a field's smallest slack was taken as it came, so with most bands late (reading a frame early) and one in time the field read 634 us.
- Fix, built as 0.5.26, NOT installed, not seen on a panel: a slack over 0.6 of a frame counts as negative for the controller; a negative low end is corrected
  past the limit of three a minute (up to eight).
- Open: pale colours since yesterday (the user: secondary). Why three corrections in a row do not raise the low end at the start.

## 2026-12-25 (07:00 to 07:30): gains -50, -56, -60 recorded close by, -44 and -60 at a weak spot

`gain_test.sh` with `RFNV=` copies from `tools/nvram_gain.py`, `SEND=levv`; radio RAM only, the radio given back after each. Data: goggles-backups
g2-floor50-, g2-floor56-, g2-gains-near-, g2-gains-kitchen2-20261225 (g2-gains-kitchen-20261225: the drone was being carried, then its battery died; not used).

- Noise floors rx1/rx2, dB, low step | high step: -44 7.4/6.5 | 10.4/14.0; -50 6.7/7.6 | 17.7/24.1; -56 9.1/10.3 | 23.3/29.8; -60 10.0/11.8 | 25.1/29.4.
  In the low step the floor hardly moves with the gain (the converter's own noise), so there every dB of gain is a dB of S/N.
- Close by (E6, 1-2 m), 8 s of the sender each: bands with sync 20321/20460, 20301/20456, 20237/20384 at -50, -56, -60, although 92-99 % of the blocks in the
  high step touch the limit. One-line streaks 0.58, 0.77, 0.80 % of the picture, torn rows 2.1, 2.4, 2.4 a picture. NO -44 recording made the same way
  (the test loses 4 % of the halves, naco 1 %), so how much of that is overload is not known.
- Weak spot (R6, drone still, two minutes apart): signal about 6 dB over the high step's floor at either gain. Bands with sync: -44 793/20392 (4 %),
  -60 4958/19807 (25 %). Neither is a picture. One recording each.

## 2026-12-25 (after the 0.5.24 flight): the gain step is still there under the held gain, and it IS the range limit

Corrects "gain is not the range limit" (door test, 2026-12-24): that compared the strong step only.

- 0.5.24 (envelope rule + lock fix), R6, 25 mW. Close by: sync 326-330 of 330, noise 0.6-0.8. Panel: late bands per 5 s 0-43 in most reports, but
  284, 189, 110, 101 and 86 in five (0.5.22's flight: 1213-1477): much better, not clean. Kitchen: about half the bands with sync; the user: "one second image one second noise".
- The DVR's grain in the kitchen repeats every 0.490-0.493 s (three stretches, 770-1170 x the median power): the radio's gain cycle.
- Raw bursts (0.35 s each) split by receiver 2's level. Both receivers drop together for 35-42 % of a burst, so no choice of receiver helps:

      door, gain -44   low step  S/N rx1  9-10 dB, rx2  9-10 dB     high step  rx1 29-30, rx2 25-26
      door, gain -60   low step  S/N rx1 22-23 dB, rx2 19-20 dB     high step  rx2 25-26 (rx1 switches between two levels, S/N not reliable)

  At -44 the low step loses about 23 dB of signal but only 3-8 dB of noise.
- Those stretches weakened further with the radio's own noise, through the sender's model (envelope rule) and the decoder, bands with sync:
  -44 low step 99 % at the door, 0 % from 3 dB weaker; -60 low step 99 % down to 15 dB weaker, 27 % at 18. High steps 99 % throughout.
  Model only: one burst per setting, 0.14 s of low step repeated four times.
- Close by, samples at the limit in the high step: -36 0 %, -44 53 %, -50 89 %, -64 98 % (and 17-19 % in the low step). The 2026-12-24 roughness test
  found no overload at -50 and 53-64 % at -64. -50 at a distance and -60 close by: not measured.

## 2026-12-25 (00:20 to 01:00): 0.5.22 tried and taken back; the blur was the panel lock

- 0.5.22 (the receiver chosen by its envelope) was installed, flown for 13 s on a nearly empty battery, and the user asked for it to be reverted: "picture gets
  completly blurry on movement". 0.5.21 is back on the goggles (was-0.5.21 copied back, checked by md5). The kitchen was not reached.
- **Not the sender.** live.log of that flight: sync 329/329, noise 0.7-1.0 IRE, 0 to 13 changes of receiver in 2 s. The DVR is as sharp in movement as 0.5.21's
  (gradient measure at movement 10..20 and over: 5.2 and 5.4 against 4.7 and 5.0); the DVR is taken before the panel.
- **The panel lock.** view.log: three corrections in the first 10 s (each landed with the low end of the slack still under 1 ms, so the next followed), then the
  drone was restarted twice; when its picture came back the limit of three corrections a minute held the lock off for 14 s. In those 5-s reports
  1477, 1470 and 1213 of about 1640 bands reached the panel late (0.5.21's flight: 5 to 23), the median slack jumping by 10-11 ms from field to field.
  Late bands show a frame later than their neighbours: torn pictures in movement.
- Fix, built, not installed: when the picture returns after there was none, the limit and the slack history start again (pace_fresh).
- Open: after a move the low end of the slack does not move by what was asked (asked +1969, +1924, +1751: read 76, 249, 908 afterwards). Either the
  moves fall short or the 10 % low end of the per-field minimum is held down by something else. Needs a look with a picture on the panel.

## 2026-12-25 (00:00 to 00:20): 0.5.21 flown, the kitchen, the receiver chosen by its envelope

- **0.5.21** (levv, tuned low, the hole bare): the user: "by far the best version we had until now". Close by: sync 329/329, noise 0.7 IRE, 6-10 pieces lost a second;
  it started at nf 2655, read blank at +1590 and went to 2656 (blank about +500).
- **The kitchen** (a floor down): clean and all-noise pictures alternating within 0.25 s. live.log, 94-99 s: the first receiver's lines read -80 to -84, the
  second's -57 to -64, roughness 450-680 against 150-250, and the sender was on the first receiver for 65-80 % of the time. Choosing by strength held
  the worse receiver. Why the first is strong and bad there is not known (no raw recording from that place): something else on the air, or its noise is
  not what the floor recording says.
- **By the envelope instead** (fm_level.h): FM has a constant envelope, so q = mean(P)^2 / var(P) over a few raw samples measures what was added to it, whatever
  it is. Weakened door recordings, 32 samples: q 125 at 30 dB, 24 at 18, 8 at 12, 2.8 at 6, 1.2 on noise. Fade model: the same as by strength
  (2.1 against 2.0 %, 16 against 14 %, 5.3 against 5.3 % of the lines spoilt). With noise 12 dB up on the first receiver only: 55 % by strength, 2.3 % by the
  envelope; another FM transmitter on the first receiver only: 100 % against 0.1 %. Combining as the G3 does also fails there (19 %, 100 %).
- **On the radio:** 32 samples of each: 1292 us a half and 361 halves lost in 8 s (pickv in the same run: 1288, 190). 16 samples: 1285 us, 101 and 117 lost
  (pickv 1292, 87 and 84); in the model 16 does as well as 32.

## 2026-12-24 (late evening): levw on the radio, the walk, the hole left unfilled

- **Time on the radio** (transmitter off, 99 % limit, 8 s each): pickw with the scaling undone 1288-1291 us a half, 114-119 halves lost (0.5.18: the same).
  levw as first written 1475 us: the 32 samples of each receiver were read in place, and that memory costs about 0.4 us per 64 bytes touched or per load.
  One 64-byte block of each copied out: 1298, but twice the losses, because every 8th half still converted a piece of both receivers for the roughness figure
  (160 us in that half). Roughness of the receiver in use only: **1281 us, 94 lost** (pickw in the same run: 1291, 114).
- **The walk** (R6, 25 mW, nf 2655, the user carrying the drone out of the door and down; 8 s per mode, one after the other, so not the same moments):
  bands with sync levw 75 %, pickw 52 %, levw 89 %, pickw 100 %, levw 100 %, pickw 99 %. The VRX had no picture at all (line lock 0, 5-12 dB) through the
  first two stretches and part of the third. levw changed receiver 20-37 times a second, pickw 1-4.
- **Tuned low, the fill is the fine ripple.** Pictures of the walk showed a fine ripple on every white wall, strong signal too. Undoing the high pass raises the
  noise beside the centre up to 7.8 x and it beats with the carrier, at 3.5 MHz on whites. Tuned low the carrier passes the centre only in the sync edges,
  so nothing needs undoing: texture on a white wall 3.3-3.5 filled, 2.2-2.7 bare (sender code, door recordings), 10-20 % less at every strength down to 4.5 dB,
  sync the same. On the channel the fill is needed (bare: coloured contours). Sender modes ending in v (levv): bare, and naco gives g2_live --aim-low for them.

## 2026-12-24 (19:10 to 19:40, offline): the flight's end, tuning low, a faster choice of receiver

- The flight's final loss was the drone's battery coming loose in the crash (the user). What is left to explain: the breaks of 0.1 to 0.3 s before it.
- **Tuned 2 MHz low, real data** (the door recordings, nf 2655): blank +450, tip -1040, the hole at -12 IRE, 2.2 % of the time within 160 kHz of it (on the channel:
  48 IRE, 21.7 %); no waves on the white wall. The fine grain there grows as the recording is weakened: noise. Close by it is still to be seen live.
- **Choice of receiver, simulated**: the door recordings (4 frames, repeated), each receiver faded on its own (Rayleigh, or with a direct part 4 x the scattered;
  30 and 100 Hz), the radio's recorded noise added. Lines spoilt, rx1 only / 0.5.21's rule / by strength per 187 us / combined as the G3 does:
  mean S/N 20 and 15 dB: 7.1 / 7.1 / 2.0 / 1.1 % (30 Hz), 7.3 / 7.7 / 2.0 / 1.1 % (100 Hz); 14 and 9 dB: 20 / 21 / 10 / 5.5 % and 26 / 25 / 14 / 7.9 %;
  with a direct part, 14 and 9 dB: 7.6 / 8.3 / 2.9 / 1.3 % and 9.0 / 9.0 / 4.8 / 2.2 %. The roughness rule (every 12 ms, averaged over 50) changes 0 to 10 times in
  2 s and gains nothing; by strength: 26 to 230 changes. The fades are a model, not a measurement of this house.
- So sender mode `levw` (fm_level.h): strength from 32 samples of each receiver before every piece, the radio's scaling taken out, the second receiver's noise
  counted 2.2 x; change at 3 dB. Built, NOT RUN ON THE RADIO: its time per half is unknown. Combining needs both receivers converted: no time for it on this CPU as it is.

## 2026-12-24 (18:50 to 19:10): the drone at the door, -44 against -60

- **More gain does not hear better.** 25 mW, R6, tuned nf 2655, a still drone at the door; noise recorded with the transmitter off (nf 2657). S/N in units of the radio's own
  step: receiver 1 29.9 dB at -44, 29.8 at -60; receiver 2 25.5 and 25.5. Signal and noise both rise 15 dB. -44 stays.
- Decoded on the Mac: clean pictures at both gains from either receiver, sync in 99 %, while the VRX (another place and antenna) stood at 5-13 dB with heavy noise.
- The same recording weakened with the radio's own noise added: usable to about 10 dB, many dots at 7.5, breaking up at 4.5. So 15 dB or more to spare at that spot.
- Free space, 25 mW, 2.5 m: about -42 dBm, near 55 dB over the noise of an ordinary receiver (7 dB noise figure, 10 MHz); measured 57. No large loss in our receive path.
- The decoder is not left stuck by a loss: picture, 1 or 10 s of noise, picture again down to 7.5 dB: sync back within 0.25 s (Mac).
- 0.5.20 flight: clean frames right up to the last one, broken stretches of 0.1-0.3 s between them, then nothing. The sender's figures after that are like
  those of earlier logs with no picture. Cause of the breaks not proven; the still recording had none.
- The scaling also comes in factors 2 and 4 (receiver 1 at -60); fm_half16w only recognises 16 to 256.

## 2026-12-24 (18:20 to 18:40): 0.5.20 flown, the waves explained, the gain steps are digital

- **The panel's rate works** (0.5.20): 59.94 Hz with the picture, no band late in the settled stretches. The second timing change of a phase move takes 2.02 ms longer
  than the first on this panel; from 0 the first two moves landed 2 ms late, so g_xb now starts there (built, not installed).
- **Waves: the hole at the radio's centre.** Raw, R6, the drone that flies, 2-3 m: the same waves with either receiver, also at the full rate, only when the
  radio's 157 kHz high pass is undone, and to the right of where the picture crosses the centre. There blank lay at -1650 kHz, the hole at 48 IRE,
  22 % of the time within 160 kHz of it. The E6 recording tuned low had the hole at -12 IRE, 0.2 % of the time, and no waves. Another leak of the integral
  (20, 10, 5, 2.5, 1 kHz) does not help. The VRX tunes beside the channel for this reason. `--aim-low` (built, not installed): blank at +850 kHz.
- **The 24 and 30 dB gain steps are digital**, factors 16 and 32: in the loud slots the samples are multiples of 32 (of 256 with nothing on the air), the signal in
  units of that step is the same in loud and quiet slots (78 and 78). Nothing is lost in them; levels of different slots or receivers must be
  compared in steps, not counts. Withdrawn: that an amplifier stage switches.
- **The scaling undone** (built, not installed): a scaled stretch ends on the first sample of a 0.5 ms slot and starts there or on a later multiple of 16.
  `fm_half16w` finds it by its zero low bits and keeps its state across it. Receiver 1 against receiver 2 in two recordings with jumps: samples off by more
  than 8 steps 1.03 to 0.03 % and 1.18 to 0.30 %, no dashes left; bench recordings unchanged bit for bit. So 0.5.19's rule of leaving such a receiver for 3 s
  is gone: it could hold the sender on the worse receiver.
- **How the signal was lost** (DVR, 0.5.20): clean and broken pictures alternate within 1/8 s, so brief fades more than a steady loss. At 2-3 m the 25 mW drone stood 57 and
  49 dB above the noise. The receivers are compared every 12 ms and averaged over 4 of those, slow against such fades.
- **Noise at -44 with nothing on the air:** 3.3 and 4.9 steps, against 0.4 from rounding. So rounding is not what limits weak signals at -44.
  Whether more gain gives a better signal to noise is open: needs the same drone, far away, at two gains.
- **Flight of 0.5.20:** the user: flew well, signal lost right outside the door. Bands with sync fell from 91 to 0 % within 3 s.

## 2026-12-24 (evening): 0.5.16 to 0.5.19, against the VRX and the G3; the panel's rate

- **The radio's real-time limit.** Linux on the radio stops real-time programs at 95 % of each second (stalls of ~30 ms). The sender needs 99 %:
  set in the cpu cgroup, in RAM, by naco_g2.sh.
- **High pass of the radio:** first order, 157 kHz (fitted by making the carrier's strength constant). Its inverse must follow every pair: held over four
  pairs it drew stripes on flat walls. The bench transmitter also sends a sound carrier at 6.50 MHz.
- **Angle first, then halve the rate** (0.5.19). Averaging two samples before the angle made coloured dashes on hard edges and about 1 MHz waves near white
  (reproduced on raw samples of a ceiling, tuned 2 MHz low). `fm_half16w` takes the angle between all samples, as the G3 does, then weights 1 2 1.
  1285 us a half, processor 95 %, lost halves 17-22 per 2 s, no more than 0.5.18. The weights leave 84 % at 2 MHz and 67 % at 3 MHz; undoing that
  in the receiver gave a little more detail and ripple, not used: detail is about the VRX's already.
- **OPEN, waves:** 0.5.19's flight recording still shows waves on white walls. The transmitter of the drone that flew was never recorded raw.
- **OPEN, gain steps with the fixed-gain table loaded:** at -44 receiver 1 fell by 30.1 dB for one 0.5 ms slot in every 3 ms, receiver 2 once by 24 dB for the
  rest of a recording. The picture goes on; the jumps leave dashes. Not seen in the recording at -60. Which stage does it is not known. The sender now
  leaves a receiver that does this for 3 s (`fm_pick_drop`).
- **-60 is too much close by:** a third of the samples of both receivers at the limit. -44 stays. Not compared at a distance.
- **Flight of 0.5.19** (indoors, R6): the user finds it better in all aspects, still a bit blurry and late. Decoded to drawn under 5 ms all the time.
  Camera to screen was never measured. Colour about half as strong as the VRX's.
- **Panel:** 100.08 Hz against 59.94 fields a second, so fields stay for 2, 2, 1, ... refreshes. The G3's pacing is ported (`naco_pace_g2.h`); not yet run on the goggles.

## 2026-12-23: WITHDRAWN: "register space 0x58-0x5c" and the scan of p_sched_info

An entry here (commit 2fb9471) said the radio's registers are at 0x58000000-0x5cffffff and proposed two scans. Checked again, wrong:
- The 0x58..0x5c words are program code: all but 17 of 6479 lie in the code blocks, the commonest are 0x58803ca0 and 0x58205880 (0x3ca0 is
  the image's filler), and other ranges taken as a control (0x20, 0x30, 0x98) have as many. Where the G2's registers are is unknown. Do not read
  there on the strength of that entry: a read of an unknown register can have effects.
- p_sched_info was read live on 2026-12-21: all zero (dead end). Its names (head_len, tb_byte_size) are those of data blocks, not of a receive schedule.
- RTOS memory and the DSP's shared memory were watched through the gain cycle on 2026-12-23: nothing follows it.
- "A disassembler would not help because the image is a load copy" is wrong too: the DSP starts from that image, so changed code would run.
Holds: 0xFAD40000 twice and 0xFAD9A000 stand in a table of buffer addresses at X164 file 0xA0130.
Still open for the gain cycle: the DSP's private memory (only through a message to the radio that has never been sent: P_DIAG_HLC_ACCESS_MEMORY_REQ,
effects unknown, needs the user's OK) or its code (no disassembler).

## 2026-12-21 (night): where the lost samples went; sender rewritten (loss 10 % -> 2-3 %), VTX off
Measured with counters in `pigeon_iq_direct` on the radio (one Cortex-A7 core, 100 Hz tick, no fine timers):
- The sender was simply too slow: copy 629 us + FM conversion 764 us + USB 96 us = 1489 us of the 1500 us a half lasts.
  The copy is from uncached device memory and cannot be sped up; converting in cache-sized pieces changed nothing.
- `fm_half16` (16-bit integers, each sample pair scaled by itself): copy + convert 1010 us. Against atan2: worst 1.41, rms 0.622
  steps of pi/128 (the float version: 1.39, 0.608); weak samples and a x512 gain step pass (`tools/fm_half_test.c`).
- Queued (AIO) USB writes report through a kernel worker that runs as an ordinary program: waiting for one took over 0.6 ms
  52 times in 8 s. Plain blocking writes are woken by the USB thread itself (`irq/18-dwc3`, real-time 50; the sender now runs at 40).
- Watching the buffer mark all the time uses over 95 % of the processor: Linux then stops the program for the rest of each second
  (33 ms, 22 halves). A timed sleep wakes only on the 10 ms tick (201 of 1340 halves taken). So the sender now sleeps in 16-byte
  "FILL" USB writes until 130 us before a half is due: 86 % processor, nothing stopped.
- Result: 10.3 % lost -> 2.7 % (358 of 13207 in 20 s), 1.5-3.3 % per 2 s.
- The radio's programs got no processor for a channel change while the new sender ran (no answer in 10 s). `g2_live` now stops
  taking USB data during a change, the sender sleeps in its write: a change takes 0.4-0.5 s (was about 2 s).
- **What is left is the radio's own:** watching 32 places of the buffer for 0.3 s showed the writer stop for 2.0 ms (its phase jumps
  by 2000 us) at 64.5 ms and 229 ms; lost halves come 30, 60, 90 or 164 ms apart. Not understood yet (search hop between the channel
  pair?). The half that holds such a stop has a 2 ms jump inside that the decoder is not told about: next step.
- Also seen: every place is written twice per lap, the second time 0.5-1.2 ms later in blocks (the radio's own second pass, likely
  the gain step). The sender's "late" counter mostly counts these, not losses.
- One of five bring-ups failed ("programs did not arrive", radio re-enumerated); the next one worked. Needs a retry.

## 2026-12-21 (evening): the whole naco flow runs on the goggles (`g2/naco/`), VTX off
- Confirmed by the user on the goggles afterwards, with a finger and the VTX: start, menu and exit "works perfect". Before that,
  tested with made-up touches written to the touchpad device (`sendevent`):
  3 s hold on DJI's screen -> splash -> radio from DJI's firmware to the analog image, without the Mac -> receiving after 27 s
  (4 s when the image is still loaded); tap, swipes, R8 -> R1 (pair read back 2471); second hold -> DJI's radio back after 15 s, menus
  running, 27 s in all. Screen contents checked from dumps of the frame buffer.
- Touchpad `event7` opens for the adb shell (only listing /dev/input is refused). 0..1319 both ways, slots, tracking ids.
- Refused for the adb shell: files in /tmp, memfd. Works: ashmem over an abstract socket (as on the N3).
- NV12 frame record: `fb_mem_alloc_with_info(0, 1920, 1080, 2, 256, 1, 0, rec)`: stride 2048 at +0x40, colour offset at +0x54.
- Panel timing (read only): 237.6 MHz, 2135 x 1112 = 100.08 Hz, mode 2011.
- The decoder finds NTSC by itself: same result as with NTSC fixed on the R1 recording (1485/1518 bands).
- `/data/dji/on_boot.sh` never ran (its log does not exist): arming at boot needs another way.

## 2026-12-21 (16:29-16:31) — MILESTONE: live analog video on the Goggles 2 screen (R8, seen by the user)

Two runs of 30 s, VTX on R8, same programs, frame pushed again after new bands:

| DJI's menus | user sees | fields/s | bands with sync | records lost | times behind |
|---|---|---|---|---|---|
| running | only the menus | 49 | 96 % | 10.0 % | 1 |
| stopped (`dji.glasses_service 0`) | the live picture | 50 | 93 % | 9.2 % | 1 (at the start) |

- So DJI's menu plane (GRAP0) covers VIDEO0. Naco mode has to stop or hide the menus. Stopping costs a black
  screen of roughly half a minute when they come back. Whether the menus can be hidden instead: open.
- Whether pushing only once would be enough with the menus stopped: probably (the frames drawn in place are the same
  buffer), not established.
- Not measured: delay from camera to screen. Next: the ~9 % lost in the radio's sender.

## 2026-12-21 (16:23-16:30) — what is visible on the Goggles 2 screen

- Live R8 for 30 s through the first `g2_view` (frame pushed once, then drawn into): 50 fields/s, 0 times behind,
  9 % lost, but the user saw NOTHING. The live runs before it also saved pictures; writing those is the likely
  cause of their stalls (not tested on its own).
- `g2_view` now pushes the same frame again after new bands. (A test with the R1 recording and coloured squares was
  first read as "visible with the menus running too"; the next two live runs show that this was wrong.)
- After `dji_glasses` is started again the screen is black for roughly half a minute, then the home screen.
- Launch gesture decided by the user: one finger held still on the touchpad for 3 s (a one-finger hold does nothing
  in DJI's UI; two fingers lock it). Open: may a boot-started program read the touchpad (event7)?

## 2026-12-21 (16:18-16:25) — our own picture on the Goggles 2 screen, from a separate process

- `g2/tools/g2_plane_test.c`: colour bars on VIDEO0 (plane 4), ARGB8_I32 (20014), buffer and frame record from
  `libduml_fb.so`. 100 frames/s, 0 errors, for 20 s, also while `dji_glasses` was stopped and started again
  (`dji.glasses_service` 0 / 1). The user saw the bars full screen with the moving line.
- The plane's hardware scaler refuses all 64 settings tried (errno 22). NEON 3x enlargement: 3.2 ms per picture.
- `g2/pigeon/src/daemon/g2_view.c`: live canvas -> VIDEO0, one buffer, each band drawn as it comes. With `g2_live`
  playing the R1 recording in real time: viewer 24 % of a core, 1.5 ms from decoded to drawn (worst 16.6).
- In that replay the decoder never fell behind until a 230-record gap near the end, at 82-89 % load, 48-52
  fields/s. So the ~45 fields/s live are mostly the lost records, and the live stalls are not decoding time alone.
  Without real-time priority the decoder is 99 % busy: keep the priority.
- Inputs: `gpio_keys` event0 has one key, code 202; touchpad `cyttsp5_mt` event7; /dev/input is not readable from
  the adb shell.

## 2026-12-21 (16:07-16:20) — live tuning works; R6, R1 and R8 decoded live on the goggles with one image

- Image `g2tune-images-81097-20261221`, radio up from start to the end of the session (> 8 min), no restart.
- Pair read back as 2656/2656 at 0x1115044C (address confirmed). In the first 30 s the old client printed "0 0":
  a failed read and a real zero looked the same. The client now tells them apart; which one it was is unknown.
- Retunes 2656 -> 2471 -> 2730 -> 2656, VTX off: the radio's message log (slots of 0x688 bytes from 0x10fa3a28)
  shows for each one: stop (0x61), start (0x60) with the new pair 0-1 ticks later, 0x63 about 2640 ticks later,
  then a second start with the same pair. A tick looks like 1 ms. How soon video is back after a retune: not measured.
- Live, 3 threads, 800 MHz, `g2_live` + numbered records:

  | channel | time | fields/s (of 59.94) | bands with sync | records lost | decoder load |
  |---|---|---|---|---|---|
  | R6 (nf 2656) | 13.9 s | 45 | 97 % | 10.1 % | 78 % |
  | R1 (nf 2471) | 8.9 s | 45 | 98 % | 9.4 % | 78 % |
  | R8 (nf 2730) | 9.9 s | 45 | 96 % | 9.5 % | 77 % |

  R6: 1 of 6 saved pictures torn. R1: 0 of 5. R8: 2 of 6 badly broken. Colour in all. Speckle on sharp edges.
- About every second or two the decoder is > 300 lines behind and skips, although its load is < 90 %: the cause
  is open. Nearly all lost records are lost in the radio's sender.
- Speed on the synthetic signal at 800 MHz: 98-99 % busy, all fields with 3 threads.
- `scaling_setspeed` cannot be written: "Permission denied" for root in u:r:su:s0. CPU stays at 800 MHz.
- The sender ends with "usb stuck" because the receiver closes first; it does exit.
- Recordings with numbering (Mac only): r1_records.bin (3000 records), r8_records.bin (5738 records).

## 2026-12-21 (night) — live receiver around the G3 decoder (offline; NOT yet run on the goggles)

- `g2/pigeon/src/daemon/g2_live.c`: USB or file -> G3 live decoder -> live canvas (`live_canvas.h`, what naco-view
  reads on G3). Own USB thread, 1-3 decoder threads, 40-line bands, holes kept on the time line as in
  `goggles/daemon/live.h`. Status line has the decoder's stage times.
- `pigeon_iq_direct` now sends numbered records (16-byte header + 1.5 ms), so losses are known. `raw` as second
  argument gives the old format for `pigeon_sdr_daemon`.
- `g2/tools/make_ntsc_fm.py`: synthetic colour NTSC at 7.68 MS/s with chosen losses. Score against the loss-free
  picture (10 pictures each, Mac, real time):

  | loss | PSNR median / worst | bad rows |
  |---|---|---|
  | none | 28.4 / 26.8 dB | 2.9 % |
  | 5.4 % marked | 26.9 / 18.0 | 4.8 % |
  | 9.5 % marked | 27.1 / 21.1 | 3.8 % |
  | 22 % marked | 27.0 / 14.3 | 11 % |
  | 9.5 % unmarked (old sender) | 9.0 / 6.9 | 49 % |

  The picture is a still one: with movement, lost bands show the older field instead.
- Known flaw: now and then a band right after a loss has the wrong brightness (no sync found in it).
- `g2/pigeon/build_live.sh`, `g2/pigeon/live_test.sh` (load / bench / show / tune / live): the next session's steps.

## 2026-12-21 (evening) — live tuning worked out from the code (offline; NOT yet tried on the goggles)

One image per channel was only a proof step. The way to tune with one image:

- The search context is fixed RAM, 0x11150444 (literal at 0x102148fc). The channel pair is at +8/+10
  (0x1115044C / 0x1115044E), set at init by 0x102173a4 and by two other mode changes (0x101a11a4, 0x101df82c).
- The search-start builder 0x10215010 reads the pair from there every time it runs.
- The search request handler 0x10215a28 with op **1**, in search state 7 and sub-state 0..2, first sends the stop
  (0x1021579c, id 0x61) and then builds a new start (id 0x60). So one message does stop + re-read + start.
  It refuses a start less than 600 ticks after the last one.
- Bytes for op 1: `CE FA ED FE 03 40 3F 01 00` to `/dev/dmi_msg_local_cmd` (the approved stop was the same with 02).
  The device is held by `dji_hdvt_gnd`, which has to be stopped while tuning.
- `g2/pigeon/src/pigeon_rta7_hook_tune.c`: tune-only hook, 784 bytes (was 4088), no streaming. Writes the pair only
  if a 5.8 GHz pair is there now, range 2284..2739. `g2/tools/hook_tune_test.py`: machine code in an
  emulator, 17 checks. `pigeon_tune.c`: client (show / set / go / tune).
- Image with this hook, start pair 2656: Mac-only `g2tune-images-81097-20261221`. R1 (2471) and R8 (2730) images are
  also built, as a fallback.
- Calibration: `goggles/daemon/live_centre.h` (pure logic) needs only "tune to MHz", "level at MHz" and a swing
  measurement, so it can be reused once tuning works. How long a G2 retune takes is unknown; its +-8 MHz
  scan is 17 tunes, and the 600-tick limit may make that slow.

## 2026-12-21 (15:45) — R6 decodes clean and in colour offline; the goggles' CPU is now the limit

- **First whole pictures.** `pigeon_iq_direct` + VTX on R6 (5843, image 2656): 7.5 s recorded on the goggles
  with `pigeon_iq_rec`, replayed on the Mac: 286 of 301 fields good; 5 of 6 sampled frames whole. The
  same setup decoded live on the goggles: locked, about 20-28 fps, but torn into strips.
- **Cause of the live tearing: the decoder is too slow**, so USB backs up and the radio drops 1.5 ms halves
  (24-27 % lost live; 10-17 % while only recording; 8 % with the VTX off). Radio side alone still loses some.
- **Colour works at 7.68 MS/s.** 3.5794 MHz stands ~17 dB out of the noise. The OpenDJI decoder only refused below
  10 MS/s; limit now 7 (268 of 286 fields colour-locked). `--mono` had been hiding it.
- Decode time on the goggles for 3.0 s of signal (cores at 800 MHz, governor `userspace`, max 1200):

  | decoder | time |
  |---|---|
  | OpenDJI, mono / colour, -O3 | 3.65 / 5.68 s (CPU) |
  | same, -ffast-math | 3.17 / 4.96 s (CPU) |
  | same + `cvbs_neon.h`, colour (with or without worker) | 4.4 s (CPU) |
  | G3 live decoder, 1 thread, 1.5 / 3 / 6 ms pieces | 5.1 / 4.5 / 4.0 s |
  | G3 live decoder, 2 / 3 threads, 6 ms pieces | 2.79 / 2.76 s |

- **The G3 live decoder (`g2/decoder`) gives the better picture** and handles gaps. At 93 % of real time it
  has no margin yet. It is fed samples doubled to 15.36 MS/s; a native 7.68 MS/s path should save a good part.
- The recording has no gap marks. The sender should mark lost halves so the decoder keeps its time line.
- Sender: USB writes now queued through kernel AIO; a late half no longer costs a whole lap by design.
- **Display (read-only look):** `/dev/dji_display` + `/dev/ion` exist (root, `/dev/ion0` does not; plane_test opens
  that name). UI: init service `dji_glasses`, property `dji.glasses_service`, plane GRAP0, 1920x1080 ARGB.
  `libdisp_eng.so` imports `duss_hal_display_push_frame`. Libraries saved Mac-only. No display test run yet.
  **Frame record differs from G3/N3** (read from `fb_generate_frame_info` in our 81.97 `libduml_fb.so`): +0x20 memory
  handle, +0x28 format, +0x38/+0x3c width/height, then 0x10 per plane from +0x40 {stride, offset, lines, bytes},
  plane count at **+0x80** (G3's naco_view: 0x1c per plane, count at +0xb0). Do not push a G3/N3 record on G2; best
  let `fb_mem_alloc_with_info` fill it. Later phase: own naco-view process, as on G3.
- Tools: `g2/tools/fm_phase_replay.c`, `g2/tools/g3_live_replay.c`.

## 2026-12-21 (15:00) — samples can be read from the Pigeon's Linux, no RTOS hook

- `/dev/mem` on the Pigeon maps the RXDFE buffer 0xFAD40000 directly and it reads live. The hook copy
  through the RTOS is not needed for capture.
- Buffer timing (`front` probe, 60 ms): written in a circle, 3 ms per lap. Each third is then rewritten
  in place in a fast pass (~140 us), 0.5-1.0 ms after it was sampled. The rewrite is a gain: x512 exactly,
  0 deg phase change (17 of 18 blocks; in the other no rewrite was seen in time). VTX off; the
  factor probably follows the level.
- Consequence for the hook: it picks ONE shift from 16 samples for a whole half, so any part not yet
  boosted can be shifted to ~0. A likely cause of torn bands; not proven on a picture.
- No pause over 35 ms in 24 s of polling. (One test did see the buffer frozen for its whole run;
  not explained.) nanosleep on the Pigeon has a 10 ms grain.
- `g2/pigeon/src/pigeon_iq_direct.c` + `fm_half.h`: read a half (0.62 ms), convert to FM phase at
  7.68 MS/s at full precision (0.61 ms), USB (0.15-0.23 ms). VTX off: 92-94 % of halves delivered (old
  sender: 44 % full rate, 81-90 % half rate). The rest is mainly a 50 ms realtime-throttle
  pause each second. Converter test: `g2/tools/fm_half_test.c` (arm64 host), worst error 1.4/128 pi.
- Not yet tested with a VTX. The patched RTOS is now only needed for the pinned channel.

## 2026-12-21 (14:30) — channel logic; what the capture hook costs the radio

- `g2/daemon/naco_channels.h`: band/channel table, tune-line parser and menu stepping for the G2 naco
  mode, same table and command line as goggles/naco/naco.c (`g2/tools/build_channels_test.sh`, 806
  checks). Not wired to a radio yet: G2 has no runtime tune, a channel still means a new image.
  It uses the G3/N3 rule nf = 2284 + (MHz - 5470), so R1..R8 = 2472..2731, one higher than the
  rounded-down values used so far (R6 image is 2656). R6 measured +0.7..+1.6 MHz above centre,
  which favours the higher value.
- Hook call rate is ~30/s idle and 26-31/s while streaming, not every ~1.5 ms as noted earlier. So
  messages do not pile up in the hooked task, and one-piece-per-call capture is not possible there.
- The hook needs ~1.66 ms per 1.5 ms half (half-rate mode: 960 halves in 1.59 s; `zw=107` of 120
  halves were already waiting). It never idles, so it holds the CP for the whole 180 ms chunk.
- `m1_capture.sh live MHZ SECS [7m]` stops the sender while the decoder drains (no stuck senders).
  The radio still restarted in the second 8 s run, VTX off, 120-half chunks. So neither kill -9
  nor 300-half chunks are needed for the crash. Suspect: other CP tasks starved by the busy hook.
- AddressSanitizer does not work on this Mac (an empty program aborts); the test uses UBSan.

## 2026-12-21 (14:17) — R6 (raceband) received and decoded with --pin-pair 2656

- Live 0x60 message holds (2656, 2656). VTX on R6 5843: decoder `--ntsc --mono` locked and published
  172 frames in 12 s (10-16 fps); the saved frame shows the real scene with the NACO OSD text, but torn.
- So tuning by the search pair works at a channel DJI's search does not use. R1/R8 not tested.
- `iq_timeline.py` called these captures "no video": its threshold (7) was tuned on off-centre B5.
  R6 blocks score 4.6-8.5 (all 177), VTX-off blocks at most 4.1. Threshold now 4.4.
- Tearing cause: lost data. Full-rate mode (15.36 MB/s needed) delivers ~6.8 MB/s = 44 %.
  Half-rate mode (`pigeon_iq_tx 120 7m`, daemon `--7m68`) delivers 6.2-6.9 of 7.68 MB/s = 81-90 %,
  VTX off, picture not tested yet.
- `/tmp/pigeon_stop` does not stop a sender blocked in a USB write: old senders pile up and compete.
  Check `ps` and stop them before starting another.
- The radio went down right after the sender was killed (-9) and restarted with 300-half bursts
  (450 ms instead of 180 ms). Which of the two did it is unknown.

## 2026-12-21 (14:15) — channel map, crash correlation, decoder data rate

- Channel map: `g2/tools/channel_map.py`. X164 has a frequency table at file 0x98590; its 5.8 GHz entries (from 0x985a8) are
  2284..2538, 2539..2688, 2689..2739 (about 5470..5925 MHz), so R1..R8 (nf 2471..2730) are all
  inside it. E8 (2758) is outside. Being in the table does not prove the radio tunes there:
  only 2560 and 2626 have been seen working.
- `--pin-pair` now accepts any nf in that table. R6 = 2656 image built, NOT run.
- All 8 logged DSP crashes happened within about 1.5 min of our starting a capture/decoder session
  (15-90 s for seven, one 87 s into a sequence that started a capture about then). Suspect: the
  CMD_STREAM loop in our hook, which holds the RTOS while it waits for samples. Correlation only.
- Decoder dry run (VTX off): deploys and runs, no lock (correct), radio stayed up. But it receives
  ~7.6 MB/s; the full 15.36 MS/s IQ8 stream is 30.7 MB/s. About 3/4 of the signal is lost
  before the decoder, so steady video needs a faster path (or the 7.68 MS/s mode).
  **CORRECTED below: the sender uses 1 byte/sample, so full rate is 15.36 MB/s.**

## 2026-12-21 (14:00) — cycle cause PROVEN and removed: the search hops 2560 <-> 2626 every 492 ms

- The goggles save the radio's DSP log in `/blackbox/sdrs_log/dsp0_log`. `g2/tools/dsp_channel_log.py`
  reads the channel per 164-tick search step. Unchanged images: 2560 x3, 2626 x3, repeating
  (3 x 164 = 492 ticks, ~0.5 s if 1 tick = 1 ms). This supersedes the "gain cadence, not a hop" reading.
- Image baked with `--pin-pair 2626`: 845 of 845 steps on 2626, no changes (log 20).
- VTX on B5, one 1.4 s capture: CONTINUOUS, video in 59/59 blocks. Unchanged images: 42-64 % today.
  Records are dropped by the capture tool (gaps of up to ~170 ms), so sub-gap dropouts are not
  excluded. Repeated at 14:05: 4 more captures, all 59/59 blocks (5 of 5 CONTINUOUS), offset
  -2.84..-2.90 MHz, radio up 303 s with no restart.
- Level still steps (peak ~2000 vs clipped 4095, roughly every 0.4 s) with video present: a gain
  issue to look at, not a dropout.

Restarts to stock: logged in `/blackbox/sdrs_log/ap_log` as
`arm crash: Assertion Failed: phy_info.state != E_PHY_ERR dji_hlc_ap.c:1405`, then
`sdrs_reboot: dsp_error`. The DSP reports an error and DJI's code reboots the radio.
- Not new: same assert 12-20 21:11, 21:59 and 12-21 08:14 (images without the pin).
- Pinned today: two such crashes (13:51:51 VTX on, 13:57:50 after VTX-off request), one early
  drop with no crash logged, one run of 2 min incl. captures that survived.
  Whether the pin makes it more frequent is unknown. Root cause open.
- Not a missed host heartbeat: `dji_sdrs_agent` logs "Find heartbeat node failed", i.e. it has no
  heartbeat configured here, and the crash text names the DSP.

## 2026-12-21 (afternoon) — the search uses TWO channels, 2560 and 2626 (offline; fix NOT yet tested)

- 0x102173a4 sets the search channel pair (search ctx +8/+10). Mode 1 = (1020, 1060),
  mode 2 = (2560, 2626), mode 3 = (1020, 2560). The search-start message to the DSP (id 0x60,
  builder 0x10215324) carries the pair at msg +36/+38.
- Seen on the live radio: the 0x60 message in the RAM message log (slot 4, tick 16) holds
  `0a420a00` = 2560, 2626.
- With the G3 numbering (5470.5 MHz at 2284, 1 MHz steps; assumed to hold on G2) these are
  about 5746.5 and 5812.5 MHz. That fits the two dwell centres measured earlier (~5744, ~5812)
  and B5 (5809) appearing at about -2.9 MHz.
- Working explanation of the on/off cycle: the DSP alternates between the two channels, so a
  VTX near one of them is seen only part of the time. This would supersede the "gain cadence,
  not a frequency hop" correction below, but it is not proven until a pinned image is tested.
- `bake_m1_8197.py --pin-pair 2560|2626` makes both channels the same. It accepts only those
  two stock values and checks the stock bytes. Without the option the cp image is
  byte-identical to the current one; with it, one RTOS byte plus container checksums change.
- Open: the DSP may still leave short gaps while searching (G3 had 6 ms gaps), and
  only these two channels are covered, not arbitrary tuning.

Factory test ("amt") mode, static only: dispatcher 0x101d049c, ids 0x602..0x618. Payloads of
0x603/0x611/0x616 are copied to the DSP without the RTOS saying whether they receive or
transmit, and the config includes a TX antenna bitmap. Receive-only is NOT shown, so nothing
from it is to be sent.

## LIVE 2026-12-21 — DJI's stop-search command works, and it closes the receiver

* Command (user-approved, sent once): CE FA ED FE 03 40 3F 02 00 to /dev/dmi_msg_local_cmd.
  The node is single-open: `stop dji_hdvt_gnd` first (EBUSY otherwise). Payload is op, param;
  the CP handler gets a pointer to the command id, so op is at byte 1 there.
* Paused service, before the command: still search, B5 CYCLING (42% and 51% duty).
* After: CP state idle ("not work state", HLC byte 0xFF), id 0x61 logged to the DSP.
* The RXDFE Chain-0 buffer then stopped updating: 6 records, all byte-identical, hook timeouts.
  No fresh IQ was seen while idle. So the search is what keeps the receiver running; whether it
  also causes the ~0.5 s cycle is still open.
* The radio then re-enumerated on stock firmware. Cause not established. Suspect: our capture
  hook, which busy-waits inside an RTOS task when the DMA is stopped (up to 4 long timeouts per
  round). Before capturing in idle again, make the hook give up quickly.
* Next lead: a receive mode that is neither search nor idle. HLC state 6 "amt" (factory test)
  has DJI_MSG_AMT_RF_TEST_CFG_REQ. It also carries TX settings (u16_tx_ant_bitmap), so it must be
  proven receive-only on paper before anything is sent.

## 2026-12-21 — what the CP asks the DSP for, and a real "stop search" path (static + live log)

* HLC state names from the firmware (0x101ccf08): 0 idle, 1 pair, 2 connected, 3 loss, 4 erra7,
  5 errdsp, 6 amt, 7 search, 8 rach.
* CP->DSP messages all go through 0x10082d68 (IPC channel 20). It logs the last 128 in RAM:
  base 0x10fa3a28, stride 0x688, index 0x10401e14; tick at +12, id at +16, body from +24.
* Live log (radio in search, 64 entries): nine messages in the first ~8000 ticks (ids 79 01 23
  2f 60 79 07 25 25), then only id 0x55 every ~10480 ticks, plus two extra 0x55. So no message
  through this path paces the ~0.5 s cycle. (Tick assumed to be 1 ms.)
* id 0x60 = search start (0x10215010 / 0x10215324). 0x10215a28 handles a search request with
  op at byte 1: 1/3 start, 0 -> 0x102145f4 (id 0x65), anything else -> 0x1021579c = id 0x61
  with empty body, then set_state(0 idle).
* AP side: dji_hdvt_gnd 0x6e5c, "send uib search request(op_code, param)", SDR_AP_CMD_SEARCH_REQ.
* G3 precedent: goggles/install/naco_radio_up.sh drops the one L1C call that asks the DSP to
  search. Its symptom there was 6 ms gaps, not a ~0.5 s cycle, so this is a lead, not proof.
* NOT TESTED: whether stopping the search ends the cycle, or also closes the receiver.
* Corrections: wNeedGoSearchFlag is a task-scheduler flag. In the SET_ANALOG_MODE sender
  (0x10d08, set 1 cmd 0x2e) the u16 at msg+16 is the payload LENGTH, not a channel.

## CORRECTION 2026-12-21 — the "naco mode office test plan" was wrong (removed)

It assumed naco mode was an existing G2 feature that could be switched on to pause the DJI
link. Naco mode is our own analog mode (G3: goggles/, N3: n3/); nothing of it exists on G2.
The two 45 s link_probe.sh (then naco_probe.sh) runs are therefore only a baseline: search state throughout, HLC
byte 7, seq advancing ~2/s. They say nothing about whether leaving search stops the cadence.
Still UNTESTED: that the DJI search causes the cadence, and that DJI's "racing"/
SET_ANALOG_MODE path would stop it (command format unknown).
Design rule: pause the DJI link only while naco mode is running.
Order: radio + decode first, then init-script launch, menus and splash.

## LIVE 2026-12-21 — option B result: the cycle is DSP-autonomous (not message-driven)

1. **Stream-mode sampling blocks the hooked RTOS task.** In event mode inside CMD_STREAM
   rounds (VTX off), every change in the message area `0x110DF000..0x110E1000` landed exactly
   on a round boundary (samples 37, 75): that traffic cannot run while the hook loops. The
   on/off cadence nevertheless kept cycling during those rounds (IQ peak runs, cal1) -> the
   cadence does not need that RTOS task. (This also caveats the earlier 9-slice bucket
   sweep: it could only see contexts that run during the loop.)
2. **Passive mode** (hook samples on idle calls, ~28/s, non-blocking; phase from a 16-point
   peak of the live Chain-0 buffer `0xFAD40000`). VTX on B5, 10 s per area, 0 faults:
   strong phases recur every ~29 samples (~1.0 s). Message traffic is bursty (130-280
   word writes per burst every ~0.5-1 s; slot pairs with headers `0x0087000B/0C`,
   `0xFFFF0030`, `0x2002`, seq-like `0x4a/0x4b/0x4c` + `0x720000xx`), but bursts do NOT align
   with window edges: some coincide, many fall mid-dead-phase, most strong starts see ~5
   writes. Edge-alignment ~44-50% vs ~25% chance — weak, not a trigger.
=> The receive-window cadence runs inside the X164 on its own schedule. Remaining levers:
   (A) patch the X164 image before boot (CEVA-X1643, no disassembler yet), or (C) stop the
   CP-side DJI link from engaging the DSP search mode at all (needs explicit user decision).

## LIVE 2026-12-21 — DSP live memory is NOT visible from the RTA7 hook

- Readable (0 faults) from the hook: `0x12804000..0x128F4DC0` = the X164 image. A full dump
  (VTX off) is **byte-identical to cp_X164.bin**, including its data section; past the end is
  0xFF uninitialised DDR. `0x12A00000` / `0x12C00000` are likewise static copies of
  X450 / X451 image bytes. => These are LOAD copies; each DSP runs from private memory.
- Consequence: runtime writes to X164 tables at `0x128Exxxx` (OpenDJI CMD_SET_NF spans)
  cannot affect the running DSP — matches every earlier "table pin has no effect" result.
- The scheduler state (DjiL1cRxdfeSchedule) is therefore reachable only by (a) patching
  the X164 image before boot (we already bake cp.img; needs CEVA-X1643 code analysis), or
  (b) the RTOS->DSP command interface (what the CP asks the DSP to do each cycle).
- The 2nd sampler-sweep reset occurred while sampling `0x110DE000..0x110E0000`, which holds
  the message-slot words that toggled in the 12-20 diff scan (`0x110DF5C4..`).

## LIVE 2026-12-21 — phase-bucketed sampler: no RTOS word follows the on/off cycle

Sampler hook (pigeon_rta7_hook_g2.c, read-only) loaded volatile; verified on hardware.
- Phase marker found: with VTX on B5, the per-half IQ peak saturates (>= 4000) in runs of
  ~180 ms recurring ~1 s apart (= OpenDJI's ~170-180 ms "strong" phase). Buckets used:
  strong >= 4000, dead <= 2600.
- Swept 9 x 8 KB RTOS RAM slices (`0x1085C000-0x10864000` incl. the HLC state byte,
  `0x1114E000-0x11152000` incl. the state subscriber table, `0x110D8000-0x110DE000`), each
  ~4.5 s, ~40-70 strong and ~290-320 dead samples, 0 faults: **0 words are stable within a
  phase and different between phases.** Most of these slices do not change at all.
  => The cadence is not reflected in CP (RTOS) RAM here; consistent with the window being
  driven inside the X164 DSP (DjiL1cRxdfeSchedule), as OpenDJI found on G3.
- Load limit: 4096 words every 2 halves reset the radio on the first slice; 2048 every 8
  ran 9 slices with VTX on, then the radio reset on the 10th (`0x110DE000`, which had passed
  a VTX-off dry run). Cause not identified; suspect the IRQ-off windows (256 words) under
  live RX load. Every reset is a clean volatile revert (re-enumeration, stock Pigeon).

## LIVE 2026-12-21 — the radio is in DJI-link SEARCH; search runs inside the CP itself

- Pigeon Linux runs `dji_hdvt_gnd`; `modem_info.sh cps` (read-only) reports
  `search state, run as cp glass mode`, with the report `seq` advancing ~2/s (~one per
  ~0.5 s on/off cycle).
- `stop dji_hdvt_gnd` (volatile; restarted afterwards with `start`): the CP stays in search,
  seq keeps advancing. So hdvt only kicks the search off; the CP runs it autonomously.
- Anchor chain (static, verified against live values): topinfo `0xFFFC1100` (+0x1C/1D/1E =
  cp_state / report / seq) is written by the CP report function `0x102270B4`
  (maps state, `seq++`). Its callers use HLC `set_state` `0x101D722C` / `get_state`
  `0x101D7218`; get_state returns byte `0x1085FBCD + path_idx`. Live peek:
  `0x1085FBCC = 0x000007FF` -> state byte **7**, path_idx 0. set_state has no
  transition guard; it stores the byte, mirrors into 10 subscriber slots at `0x1114FD10`,
  and calls notifiers — so a raw write to the byte would bypass the notifiers (not done).
- HaloOS public docs (halo.racecopter.io/analog.html): analog runs in their test build; they
  state "the DJI link is paused while Analog is on" and combine antennas "inside the
  goggles' radio, on a processor core of their own". No mechanism is published.

## LIVE 2026-12-21 — p_sched_info lead is a DEAD END (correction)

Fresh bringup (needed after power-cycle: CNXN fails until it completes; Pigeon re-enumerates
002/002 -> 002/003). `pigeon_peek` now prints the hook's fault count (`mb[5]`) for PEEK32,
so zero vs unreadable can be told apart. Results (all `faults=0`):
- known-good: `0x101D7878 -> 0x110BCEB8`, ul_ch_sel center `0x09F6` — identical to 12-20.
- `0x10AE78EC` ("p_sched_info") and its pool neighbours `0x10AE7170/7460/7864`: readable,
  **all zero**, before AND after a few seconds of iq_tx streaming.
So nothing populates it. Re-reading the pool: the `0x10AE7xxx` words sit beside
`0x4D45xxxx` (DJI log message IDs) — they are most likely assert/log string pointers into a
stripped region, not a live RX schedule. The 12-21 night entry calling this "nailed" was
wrong. Mechanism finding (gain/search cadence, X164 DjiL1cRxdfeSchedule) still stands; the
RTOS-side handle is NOT located yet.

## READY FOR THE BENCH — concrete target + morning sequence (2026-12-21, offline)

Disassembled the RTOS schedule-builder at VA `0x10069BE8`: it does `ldr r4,[pc,#524]` loading
**`p_sched_info` = the global struct at VA `0x10AE78EC`** (confirmed live RAM/bss: it is past
the 3.71 MB image that loads at `0x10020000`, so it is peekable). The builder walks the struct
(`[+0x08]` entry count, `[+0x18]` entry-list head) and a sibling asserts
`head_addr + schedule_size == p_ram` — i.e. the struct points at the RAM buffer the RTOS
writes the live RX schedule into, which the X164 then reads. This is the reachable handle on
the receive-window cadence.

Tool added: `g2/tools/sched_probe.py` (offline, `-I`-safe, self-tested on synthetic dumps):
- `struct FILE` parses a `p_sched_info` dump and auto-identifies `head_addr` / `schedule_size`.
- `diff STRONG... DEAD...` finds words that are stable within each phase but differ strong vs
  dead — the window-open/close control (G3's analog was `#0xad` open / `#0xae` close).

**Morning sequence (goggles on, VTX on a known-good channel e.g. B5 5809; all read-only until
the final, separately-approved hold):**
```
# one-time: volatile M1 bringup + hook, start iq_tx + daemon so the cadence is running
./m1_capture.sh peekdeploy
# 1. dump p_sched_info, find head_addr/schedule_size
./m1_capture.sh peekdump 0x10AE78EC 16 sched_info.bin   # 16 words = 0x40 bytes
python3 tools/sched_probe.py struct <pulled>/sched_info.bin
# 2. with HEAD/SIZE from step 1, grab the schedule buffer repeatedly while watching a
#    concurrent rawgrab's iq_timeline to label each dump strong (video) vs dead (noise):
#    (peek and iq_tx share mb[2], so interleave: short rawgrab to see phase, then peekdump)
./m1_capture.sh peekdump <HEAD> <SIZE/4> buf_A.bin     # repeat, tag by phase
python3 tools/sched_probe.py diff 'buf_strong_*.bin' 'buf_dead_*.bin'
```
- If `diff` finds a toggling word in RTOS RAM → the cadence is RTOS-driven and reachable.
  Then propose ONE verified hold (show the exact addr+both values first; pin to the open
  value) via a hook poke or builder patch. User approval required before any write.
- If `diff` finds nothing (buffer identical across phases) → the 3-phase stepping is internal
  to the X164; go in via the DSP read path (`P_DIAG_HLC_ACCESS_MEMORY_REQ` /
  `SDR_AP_CMD_SDR_DEBUG_READ`) and differential-scan X164 memory the same way.

Success check: strong-phase share in `iq_timeline` goes from ~35% to ~100% (continuous video).

## NAILED — mechanism + the HaloOS-style fix path (2026-12-21, offline)

**Mechanism (high confidence).** The ~0.5 s on/off is the stock radio's 3-phase AGC/"search"
RX-window cadence, not a frequency hop (see the correction below; matches OpenDJI G3 and our
data). On G2 the pieces are now located:
- **X164 DSP** runs the scheduler: strings `DjiL1cRxdfeSchedule`, `P_HLC_L1C_CELL_SEARCH_REQ`,
  `scan_mode`, `agc can't get fine`, `AGC error current/new`, `DEBUG MGAP AGC`, `RX_PROC_DL/UL`.
  This is the G2 equivalent of G3's L1C2 scheduler whose Case-5 "active search" branch
  OpenDJI patched for search-hold.
- **RTOS** (control plane, disassemblable, reachable) drives it through the HLC layer:
  `dji_hlc.c`, `dji_hlc_phy.c`, `dji_hlc_x1643_intf.c` (interface to the X1643/X164),
  `dji_hlc_timer.c`, the HLC state machine (`reset hlc to idle`, `E_HLC_STATE_NUM`),
  `wNeedGoSearchFlag`, and a RAM **schedule builder** at RTOS `0x10069BE8`
  (asserts `p_sched_info->head_addr + schedule_size == p_ram`). The schedule lives in
  RTOS-reachable RAM.
- **Reachable DSP read/write exists** (the bridge a HaloOS-style fix needs): RTOS
  `P_DIAG_HLC_ACCESS_MEMORY_REQ` (mode 0 read / 1 write) and the AP path
  `SDR_AP_CMD_SDR_DEBUG_READ/WRITE` (set 3, id 0x06/0x07; core-agnostic, processor_source
  selects DSP0-2/RTA7/M0/AP), sent by the Pigeon's `dji_hdvt_gnd` / `dji_mb_ctrl`.

**Why HaloOS can do it:** search-hold is a few-byte patch to the RX-window scheduler state;
OpenDJI proved 35%->100% strong-phase on G3 by writing two words. The same class of fix
applies on G2 once its hold address is found. (OpenDJI: G2 register map differs, must be
located on G2 itself.)

**Concrete next-session experiment (needs goggles; reads first, one approved write):**
1. Peek the RTOS schedule builder's `p_sched_info` (disassemble `0x10069BE8` offline to get
   the global holding `head_addr`), then **differential-scan the schedule RAM across the
   cadence phases** with the existing `peekdump`/`iq_scandiff.py` — the word(s) that toggle
   dead<->strong are the window-open/close control (the G2 analog of G3's `0x7302A690`).
2. If that control is in RTOS-reachable RAM: a verified **hold** (shown first, user-approved)
   either by writing that word each hook cycle (add a poke to the hook) or patching the
   builder. If it is only in X164 data RAM: reach it via `P_DIAG_HLC_ACCESS_MEMORY_REQ` /
   `SDR_AP_CMD_SDR_DEBUG_*`.
3. Confirm with a rawgrab: strong-phase share should go from ~35% to ~100% (continuous video).

Any write to the radio stays gated on explicit approval and is shown first; everything up to
step 3's write is read-only.

## MAJOR CORRECTION — the on/off cycle is an AGC/"search" gain cadence, not a frequency hop

OpenDJI measured the identical cycle on their G3 (`findings/sdr/analog-receive-cycle.md`)
and resolved it: in analog mode the stock radio runs a **3-phase gain/search cadence** of
~507 ms — three ~169 ms phases **dead / weak / strong** — stepping a gain-state byte
(`0x0a -> 0x2b -> 0xec`). RX power registers drop ~10,000x in the dead phase. **Channel,
antenna and RXDFE config are UNCHANGED across the cycle.** True dead time is ~105–145 ms;
the rest of the strong phase gives pictures. This exactly matches:
- our ~0.5 s on / ~0.5 s off (the strong phase vs dead/weak),
- OpenDJI's own G2 note (`g2-analog.md`): "pk swinging 2->581->29->182, clean OSD
  alternating with static noise bands" — the same cadence on our die,
- why NO RTOS RAM word toggled and the ul_ch_sel center was stable 5736: there is no
  frequency hop. The radio stays tuned; the receiver is gated.

**So the channel-pin / lock-all / table work was chasing the wrong problem.** The frequency
was never the issue. (Caveat: the carrier offset differing by VTX — B5 at -2.6 MHz, F1 at
-4.3 — still isn't fully explained by a single fixed center; possibly a wide/dual-band RX
or a slow search still visits a few centers. But the dominant on/off is the gain cadence.)

**The fix is "search-hold": keep the receiver in the strong phase.** OpenDJI proved this on
G3 `za530_pro` by patching two words in the L1C2 AGC/search state machine
(`0x7302A690: 0xE027E146 -> 0xE11AE11B`, `0x7302F8A8: 0xFE1FF7FB -> 0xBF004608`), taking the
strong-phase share from 35% to **100%** live. They expose it as `CMD_SEARCH_HOLD`.
**But G3 != G2:** OpenDJI states plainly that G2/zv900 "uses an older radio with a different
register map; nothing of this carries over without locating its own gain register first."
On G2 this AGC/search machine is most likely in the X164 DSP (which OpenDJI found is
unreachable — custom ISA, efuse-verified container) or in the RTOS/M0.

**Next (offline):** find the G2 equivalent of the Case-5 search/gain state machine. Leads:
the RTOS `wNeedGoSearchFlag` + cp_state (7=search); the gain-tier logic our own hook already
samples (`pick_iq_shift_tier`, `mb[11]=peak`); and peeking the G2 RXDFE/gain registers live
to characterize the three phases (read-only). Then, if the machine is in reachable RTOS/M0
memory, a verified search-hold patch (shown first, user-approved) is the real fix. If it is
only in the X164, this may not be solvable from our side.

Living doc. Newest on top. Everything here was read read-only from the user's
own rooted G2, or derived offline from backups. No writes to the
goggles except the documented SELinux/root-flag steps.

## Offline lead (night): the search is commanded by dji_hdvt_gnd on the radio's own Linux

From OpenDJI `findings/sdr/pigeon-sdr-command-map.md` (static, MIT notes): the Pigeon Linux
service **`dji_hdvt_gnd`** sends hdvt frames (`0xFEEDFACE`) to the radio CPU through
`/dev/dmi_msg_*`, including `SDR_AP_CMD_SEARCH_REQ` (set 1, id 0x3F), an unnamed
"scan-freq" (set 3, id 0x1C), `SDR_AP_CMD_SET_SDR_SILENT` (1/0x19) and
**`SDR_AP_CMD_SET_ANALOG_MODE` (1/0x2E)**. OpenDJI never had a Pigeon shell to try these; we
do (`pigeon_adb`). Our radio rootfs (`normal.img` LRFS, gzip cpio) starts it via
`start_dji_system.sh` → `start dji_hdvt_gnd`. Hypothesis: the ~1 s on/off is the search that
`dji_hdvt_gnd` keeps requesting because no DJI air unit answers.

Read-only checks for the next session (no writes):
- `ps` on the Pigeon: is `dji_hdvt_gnd` running under our volatile image?
- `modem_info.sh cps` on the Pigeon: reads `cp_state` (0xFFFC111C; 7 = search) and the report
  seq. **Use only `cps`. Do NOT run `modem_info.sh pair`: it WRITES 0x80 to cp_state.**
- Sample `cps` repeatedly alongside a rawgrab to see if the state tracks the on/off.

Not done yet (offline, next): disassemble `dji_hdvt_gnd` (Thumb-2 ELF) around the
SET_ANALOG_MODE sender (@0x10D08) and SEARCH_REQ sender (@0x6E5C) to learn what triggers
the search and the analog-mode payload. Any command sent to the radio is a write and needs
explicit user approval first.

## STEP 1 cont 2 — sweep is live, but not visible in RTOS RAM arenas scanned

With the VTX on B5 (M1 image), a rawgrab confirmed the cycle is happening right now
(video 0–426 ms, gone ~430–960 ms, back at 990 ms; ~1 s period). Yet 8 snapshot rounds of
four RTOS RAM arenas (`0x110C4000`, `0x110D8000`, `0x110DC000`, `0x110E0000`, 16 KB each)
show **no u16 toggling in the nf range**. Words that do flip between two values
(`0x110DF5C4..`, `0x110E02D4..`) look like message-queue slots (headers like `0x0087000B`,
`0x00210009`, pointers `0x108E6CD0`), i.e. messages flowing, not a stored frequency.
Most likely reading: the hop itself runs inside the **X164 DSP** (its private TCM; OpenDJI
already found the X164 caches the channel there), driven by a message from the RTOS. Open
options: decode those message payloads for the frequency command; find X164's TCM mapping
from the RTOS side; or trace dji_rrm's send path statically.

## STEP 1 cont — differential RAM scan tooling; sweep not seen while idle

Added read-only `peekdump ADDR WORDS OUT` to `m1_capture.sh` (pigeon_peek -> file ->
base64 back) and `scandiff.py` (finds u16 words toggling in the dwell-nf range across
snapshots). Live run over arenas `0x110D8000` and `0x110DC000` (6 snapshots, VTX off, SDR
idle): **no nf-valued word toggled.** Reading: the downlink search only sweeps while the
SDR pipeline is active with a signal (that is when the ~0.5 s on/off was measured), not when
idle — so the scan must run DURING a capture. Next: snapshot during a live `rawgrab`/decoder
run with the VTX on, to catch the sweeping RX-freq word, then peek-confirm and (approved) pin.

## STEP 1 RESULT — live peek works; ul_ch_sel is UPLINK, RX sweep is elsewhere

Live read-only peek via the hook (VTX on B5, M1 hook image) confirmed working:
- base ptr `*0x101D7878` = `0x110BCEB8` (RAM). Path index byte `0x110C5757` = 0.
- `ul_ch_sel` structA resolves to `0x110DCBEE`; `[+2]` center nf = `0x09F6` = **5736 MHz**,
  `[+4]` idx = 3 — and both are **STABLE** over 16 samples / several seconds.
- A fixed 5736 center cannot explain video on B5 (5809) half the time, so `ul_ch_sel.c` is
  the **uplink** (controller->drone) channel select, not the video RX tuning. Wrong function.
- The RX frequency that actually sweeps ~5736<->~5812 is in the **downlink** path:
  `dji_rrm.c` / `dji_rrm_p1.c` (`dl_freq`, `s16_freq_offset`, `E_DL_FREQ_SET_ALL`,
  `wNeedGoSearchFlag`). Next: trace those offline to find the live dl-freq variable, then
  peek it to confirm the sweep, then (approved) pin it.
- Live band table `0x11150834` and span table `0x1085E8BC` dumped (RAM; not the cp tables).

## STEP 1 TOOLING — live read-only peek of the channel-select state (built, untested)

The existing M1 hook already implements `CMD_PEEK32` (mailbox 0x0F800000): the host asks it
to read any RTOS address and it does so in RTOS context via a fault-safe load. So observing
the live sweep needs NO new firmware. Forked OpenDJI's `pigeon_peek.c` (MIT) to
`g2/pigeon/src/pigeon_peek.c` (ARMv7, 2836 B) and added `peekdeploy` / `peek ADDR WORDS`
read-only subcommands to `m1_capture.sh`. The hook runs every ~1.5 ms whenever the radio's
capture loop runs (no iq_tx needed), so peek works standalone.

Live plan (needs goggles + VTX on a known channel, e.g. B5): peek `0x101D7878` (base ptr),
`0x1085E8BC` (span table) and `0x11150834` (band table) — all RAM, invisible statically —
then snapshot the struct region repeatedly to catch the u16 that sweeps in nf 2474..2736 in
step with the ~0.5 s on/off. That pins down the live `center` address + value, which is both
the confirmation (step 1) and the exact, verified target for step 2's clamp. Note:
`pigeon_peek` maps `/dev/mem` on the Pigeon; it is read-only and power-cycle reversible, but
it is a /dev/mem map (the earlier wedge was a raw `dd` of the ring, a different access).

## WHY TABLE PATCHING CAN'T PIN THE RADIO — RTOS static analysis (offline, read-only)

Disassembled the RTOS chunk (loads at VA 0x10020000) with `g2/tools/rtos_disas.py`
(arm-none-eabi-objdump + movw/movt + assert-string xref). The frequency code is named by
assert strings: `protocol/CMN/src/ul_ch_sel.c` (channel select), `dji_rrm.c`, `dji_rrm_p1.c`
(radio-resource mgmt). Findings:

- **The dwell frequency is COMPUTED at runtime, not read from a channel table.** The
  `ul_ch_sel.c` function at **file 0x1A0FE8** does `nf = center - (span[idx] >> 1)`, where
  `center` and `span` come from RAM structs (ptrs the fn loads: `0x1085E8BC`, `0x1085FCAC`,
  and a band table at `0x11150834`). All three are **above the image** (RAM, built at boot),
  so the cp static tables we patched are not what the classifier/selector actually reads.
  This is why every table bake (plain pin AND lock-all) left the radio where it was.
- **The in-code band clamp is 5660–5922 MHz** (movw 0x9AA at file 0x1A1074/0x1A1080; cmp
  rotated-imm 0xAB0 at 0x1A1088/0x1A1090). **R6 5843 is inside it** — the clamp is not the
  blocker.
- **nf→band-index classifier at file 0x1FF69C** walks `(min,max)` pairs at stride 0x20 from
  the RAM band table `0x11150834` — again RAM, not image.
- `rf_nvram.bin` and `amt.bin` (both A/B slots, 70.96 & 81.97) contain **no** 5.8 GHz nf
  values, so the RAM tables are computed/handshake-driven, not loaded from NVRAM.

**Conclusion:** the radio cycles because its search state machine sweeps a *computed* center
while no DJI drone answers the handshake. A static image can't override a runtime-computed
value. The only ways to pin it are at runtime, inside the RTOS: (a) read-only — extend our
RTA7 hook (already runs in-RTOS every ~1.5 ms) to report the live `center`/index each cycle,
confirming the sweep; then (b) with explicit user approval and a verified write, hold that
center fixed or clamp `ul_ch_sel`'s output. (b) is a radio write and is gated by the
project's no-guessed-write rule. Next actionable, in-rules step: build the read-only hook
telemetry (needs goggles).

## FIRST LIGHT — analog video decoded on the G2's own radio (2026-12-20, late night)

**How it was found:** VTX channel sweep with the raw-IQ tool, scored by passband *shape*
(`g2/tools/iq_shape.py`; absolute level is useless because gain differs between bringups).
VTX off +0.3 dB, R6 5843 +0.9, A8 5725 +1.1, **F1 5740 +9.1 dB**: a structured FM-video
spectrum filling −5…−1.4 MHz, clipped by the lower passband edge → radio centre ≈ 5744–5745.
**A7 = 5745 MHz** → centred (raw shape then looks flat, because the FM signal fills the
whole ~9.6 MHz passband). Running the normal chain on A7 (`m1_capture.sh deploy` + `grab
5745 15`): daemon **published 70 locked frames** (fps 1–7, canvas header 100 = locked
publish path, not the snow placeholder 10), signal_db 12. Frame shows the real scene + OSD
(craft name, battery + voltage). Colour badly wrong (chroma artefacts); lock intermittent.
Image + captures (private, not in repo): `~/Documents/goggles-backups/first-light-20261220/`.

**What this means:** the hook-capture-decode chain works end to end on this unit's radio
firmware. The radio sits near **5745 MHz** in this state. It was running the channel-pin
image, but the pin targeted 5843, so 5745 is almost certainly *not* from the pin (most
likely the stock search/default channel, or a hop it parks on). Untested: whether
hook-only M1 parks there too, whether it's stable across boots, and whether it's exactly
5745. Our unit's radio code (RTOS f4e23c5b…, X164 fde3c932…) is identical in slot 1
(build 2021-11-23 RC), in 70.96 slot 2 and in 81.97; OpenDJI's 81.84 is a different build
(hook call site 12 bytes off), so their offsets never applied. Other notes: the radio
falls back to stock mid-session at times (re-enumerates, patched ADB gone) — reload and
retry; `g2/tools/ext4_extract.py` (stdlib) pulls `/modem_firmware/pigeon` from partition
dumps (live firmware is in A/B slot 2, `vendor_2`).

**Offline follow-up (same night, VTX resting):**
- **Standard is NTSC.** FM-demod of the F1 raw capture (`g2/tools/iq_cvbs_probe.py`): line
  rate ≈15766 Hz, strongest 3–5 MHz tone **3.5794 MHz** (NTSC subcarrier). The daemon is
  already `--ntsc`. (The probe's numbers are meaningless on a noise-only capture.)
- **Colour damage = noise let through as chroma.** 99% of the frame's pixels are
  saturated, though the link SNR is ~4 dB. The **luma alone is a clean picture** (scene + OSD).
  Added `--mono` (luma only) to a g2 copy of the daemon (`g2/pigeon/src/daemon/`, MIT from
  OpenDJI) and `DAEMON=`/`DFLAGS=` to `m1_capture.sh`.
- **Spectrum is not mirrored.** The on-radio discriminator uses the same I/Q convention as
  the offline tools, and the daemon decoded a correct-polarity picture with `invert_fm=0`,
  so the ≈5745 MHz centre stands.
- **The A7 raw capture itself was noise** (envelope stats ≈ Rayleigh), but the decoder run
  right after it locked. Most likely the VTX hadn't switched yet. Unresolved; re-capture.
- **Lead on why the pin parks at 5745:** RTOS `0x2BF484` (48 × u16, left untouched by the
  pin bake) is a table of **(min,max) windows**: (5745,5829) (5735,5839) (5730,5844)
  (5731,5843) (5745,5804)…, and records near `0x2BF08C/0x2BF17C` carry 5745/5849, 5735/5829
  and similar. **5745 = the first window's minimum.** Hypothesis (untested): the pinned R6
  (5843) is outside [5745,5829], gets rejected, and the radio falls to the window floor.
  Test: a pin **inside** the window, R5 5806 (`bake_full_8197.py --freq 5806`, nf 0x0A3C).
- `g2/pigeon/chan_test.sh TAG MHZ [m1|pin|IMGDIR]`: one-command channel test (load image if
  needed → raw IQ + shape score + NTSC probe → decoder, mono → frame PNG). Dry run with the
  VTX off on hook-only M1: flat (+0.46 dB), decoder streams, no lock, as expected.

**Session 2 (same night, hook-only M1 image, decoder `--mono`, `chan_test.sh`):**

| VTX | raw: line-rate video test (`iq_linerate.py`) | decoder |
|---|---|---|
| off | 3.7σ (noise) | no lock |
| R6 5843 | 3.8σ, none | no lock (also never on pin image) |
| A7 5745 | 2.9σ; 5.0σ re-captured right after a `--freq 5745` decoder run | **locked, 52 frames, clean mono picture** |
| R3 5732 | 3.5σ (shape +3.5 dB low side, no video) | no lock |
| ref: F1 5740 (session 1) | **15.7σ** | not tested |

- **The pin is irrelevant**: hook-only M1 decodes A7 just like the pin image did.
- **R6 does not reach the radio** in this state.
- **Open contradiction:** the decoder locks with the VTX on A7, yet three A7 raw captures
  show no video. The raw tool saw video only at F1. Mirrored-spectrum (centre ≈5736)
  is not supported by R3. Unresolved: a difference between the raw path and the
  iq_tx/daemon path (incl. the daemon's tune command), or timing. Next: decoder at F1;
  raw capture at A7 *while* the decoder runs.

**Session 3 (R5 pin image, `bake_full_8197.py --freq 5806`, VTX on R5 5806):**
- Decoder `--freq 5806`: 19 frames published, rows 148–187, lock flag flickering; frame is
  badly torn / hard-clipped but shows scene structure (not snow). Raw: no video (2.8σ).
- Control A, same image, decoder `--freq 5745`, VTX believed still on R5: 14 frames,
  lock=1, **same scene**. So the decoder's `--freq` does not matter (refutes the idea that
  the daemon tune works inside the window).
- Control B, hook-only M1, decoder 5806: 0 frames, but the **VTX was switched off around
  then, so B is void**.
- Reading (not yet proven): a pin **inside** the (5745,5829) window moves the radio; the
  R6 pin failed because 5843 is outside it. Needed: repeat B with the VTX confirmed on R5;
  A7 on the R5-pin image should go dark; then work out why the R5 picture is torn
  (offset from centre? gain?), and widen the window table for R6.

**Session 4 (VTX confirmed on R5) — corrects sessions 2–3:**
- **Pin does nothing (final).** Hook-only M1 and the R5-pin image both give ~32–37 torn
  frames with the VTX on R5. The "pin inside the window" reading is wrong.
- **`iq_linerate.py` was flawed**: a rawgrab capture spans ~12 s (records are sparse, see
  `t_us`), and the old version scored one run of records, often an empty one. Now scores
  20-record blocks. Re-scored: A7, R6, A8, off = no video; F1 = video throughout (8–11σ);
  R5 = video in part of every capture (7–10σ); R3 = weak late trace (5–6σ).
- **Signal comes and goes over seconds.** 13.3 s capture on R5: video ~6 s, none ~4 s,
  video again. When present it sits at the low passband edge (−4.3 MHz), as F1 did.
  Hypothesis (untested): the radio steps between frequencies by itself (stock search),
  dwelling seconds on each; R5 5806 and F1 5740 are each ~4 MHz below a dwell frequency
  (≈5810, ≈5744). Still unexplained: A7 decodes cleanly but never shows in raw.
- Next: a long capture per VTX channel to map dwell frequencies and timing; try a VTX
  channel on a dwell centre (Band B ch5 5809); then find and freeze the step logic.

**Session 5 (R5-pin image loaded; pin known irrelevant; 2 × 13 s raw per channel):**

| VTX | raw video score while present | where in window | decoder |
|---|---|---|---|
| F4 5800 | 5–7σ, on/off | lower edge | 1 frame / 20 s |
| R5 5806 | 7–10σ, on/off | lower edge | ~35 torn frames |
| **B5 5809** | **11–14σ**, on ~6–8 s / off ~4 s | **−2.9 MHz (inside)** | 10 frames / 20 s, lock flag on; saved frame was snow (captured in an off phase) |

- Sync polarity checked on F1/R5 raw: sync at the low-frequency side → **not mirrored**.
- So one dwell centre is ≈ **5812 MHz** (B5 at −2.9 MHz). The on/off cycle is seconds long
  and repeats. F1 (5740) showed video in all blocks; how that fits a second dwell near
  5744 is open.
- Next: the on/off timing as a function of channel (does the radio alternate between
  ~5744 and ~5812?), then find and freeze the step logic in the RTOS.

**Offline after session 5 — timing correction (`g2/tools/iq_timeline.py`):**
- A rawgrab capture is **~1.3 s of live data**, not 12 s. The first record is stale ring
  content with a ~12 s timestamp gap after it, which inflated the span. All "seconds"
  figures in sessions 4–5 are wrong by ~10×.
- Real cycle with the VTX on B5/R5/F4: video **~0.3–0.55 s on, ~0.5–0.6 s off**, repeating
  (B5: on 0–526 ms, off to 1026 ms, on again). In the off stretch the passband is flat
  noise (low/up ratio 0 dB); in the on stretch the carrier is on the low side (+18…+27 dB).
  A7 and R6 captures are flat throughout.
- OpenDJI saw the same symptom on 81.84 ("clean OSD alternating with static noise bands",
  `docs/guides/g2-analog.md`) and blamed an unpinned 5.8 GHz search list; their fix
  (`--lock-all-tables`) is marked pending bench test. Their patcher also **widens the
  band-limit tables to 5470–5969 MHz**, which our 81.97 bake does not do (limit tables
  left untouched).
- A firmware search for a table holding both dwell values (~5744, ~5812) found nothing
  conclusive (hits are code bytes).

**Lock-all bake built (`g2/pigeon/bake_lockall_8197.py`, untested on hardware):** OpenDJI's
`--lock-all-tables` recipe on our 81.97 offsets. It widens the band limits to 5470–5969 MHz
(X164 descriptor `0x985B0` with the stock 0.5 MHz base kept; X164 limit pairs `0x0E69B8`,
`0x0E6AD8`, 5 each; RTOS window pairs `0x2BF484`, 24) and pins 50 RTOS + 131 X164 slots
(the earlier lists + ten unpinned X164 20 MHz grids `0x0E6B0C..0x0E6CF4`, Raceband list
`0x0E69EC`, `0x0E9958/66`). Each slot is checked against stock content first; the
diff against the plain R6 pin image is exactly those locations + container hashes. Images
for 5843 (R6) and 5809 (B5). Test: B5 image + VTX B5 should give video with no off
stretches; R6 image + VTX R6 is the real goal.

**Lock-all tested (B5 image, VTX on B5): did NOT stop the cycle and did NOT move the radio.**
Raw timeline over 1.4 s: video 0–542 ms, flat 575–1026 ms, video again from 1063 ms: same
~0.5 s on / ~0.5 s off as stock. Carrier at −2.6 MHz (stock: −2.9), so the radio still
sits near 5812 instead of the pinned 5809, which would centre B5. Decoder: 9 frames / 20 s.
A second long capture returned only 10 records (radio stalled). Conclusion: on 81.97 the
stopping frequencies and the cycle do not come from any of the 181 pinned slots or the
widened limit tables; they come from somewhere else (code or runtime state).

**Next:** (1) re-test on hook-only M1 (drop the pin); (2) fine-tune VTX offset (F2 5760 /
custom) and find the exact centre from the raw spectrum; (3) fix colour (NTSC/PAL setting,
`--auto`, chroma phase); (4) longer, steadier lock; (5) only then the real goal: choosing
the channel (find where the RTOS controller sets the hop list).

## Boot-time channel pin attempted — NOT working; raw-IQ spectrum tool built (2026-12-20, night)

**Runtime tuning is a dead end on this die.** OpenDJI `docs/guides/g2-analog.md`: the CEVA X164
caches its channel in private TCM after boot, so `CMD_SET_NF` cannot retune; channel changes
need `pigeon_patch_analog.py --freq` + LK reload. Their launcher (`g2_analog_start.sh`) tunes
only via that boot bake; `dji_glasses`/`mod_*.so` are the display path, not needed for the
daemon to lock. OpenDJI never finished the 81.97 full mode (RTOS/X164 NF slot lists empty).

**Content-verified 81.97 tables** (our blob, all in-band u16, nf = 2284 + (MHz − 5470)):
X164 `0x0DC836` x8 = 20-MHz grid 5735…5874; `0x0E6D70` x13, `0x0E9848` x4 grids;
`0x0E6EC8` x12 and RTOS `0x2BEFCE` x11 = pairs symmetric about 5787.5 MHz (sweep-like);
RTOS `0x2BEC84` x8 = (ch, ch+1) pairs at 5732/5771/5810/5849; RTOS `0x2BEEB0` x13 grid.
`(min,max)`-looking tables at X164 `0x0E69B8`, RTOS `0x2BF484`. On 81.97 the stock
`(0x09EB,0x0A80)` limit pair occurs only once (the X164 descriptor @ `0x985B0`), so the
81.84 limit tables were reorganised, not shifted. All cp blobs on disk are 81.97; no 81.84
reference to diff against.

**Pin bake** `g2/pigeon/bake_full_8197.py --freq 5843`: hook + 87 slots (RTOS 50, X164 37)
of the tables above set to 0x0A61, band-edge tables untouched. Diff vs M1 = exactly those
slots + container header hashes. Boots fine (volatile, LK mode-0).

**Result: no lock, and no evidence the radio moved to R6.**
| image / VTX | rows per completed field | lock |
|---|---|---|
| hook-only, R6 | 0 … | 0 |
| hook-only, R3 5732 (exact table channel) | 0 (stream stalled) | 0 |
| pinned, R6, run 1 | 0,0,0,0,0,11 | 0 |
| pinned, R6, run 2 | 215,0,219,0,215,219 | 0 |
| pinned, VTX off | 0 ×6 | 0 |
| pinned, R6, run 3 | 0,16,0,0,0,0 | 0 |
Hook `mb[11]` peak |IQ16| (sampled subset of each half; tiers to 5120, so 1536 is not a
ceiling): VTX off 1536 ×4; VTX on R6 1536,1536,1536,1536,1192,1024,1384,1536 — no rise.
Run 2 never reproduced; treat as unexplained. Conclusion: the pinned tables are not what the
X164 uses for its LO (or the LO is set elsewhere).

**Corrections to earlier entries:** the canvas `hsync_score=10` is a hard-coded constant the
daemon writes on its *unlocked snow* path (`render_unlocked_snow` publish), not a measurement;
comparisons that used it ("same as no-VTX") carry no information. The daemon only blits a real
picture when `hsync_locked && rows_last_field >= 180`; `rows` alone can be non-zero unlocked.
`iq_tx` (upstream) exits after its `120` arg window; "stalls" mid-session were that, plus
re-deploys without a fresh bringup. Reading the ring with `busybox dd if=/dev/mem` from Pigeon
Linux hung `pigeon_adb` (CNXN failed); a `--restore` recovered it — don't do that again.

**New diagnostic (built, not yet run on hardware):** `g2/pigeon/src/pigeon_iq_raw.c` (fork of
OpenDJI `pigeon_iq_tx.c`, MIT) adds `raw` mode: 600 untouched 1.5 ms IQ8 ring halves, each with
a 32-B header (`RIQ8`, seq, shift, peak), over the working bulk10 path.
`g2/pigeon/src/pigeon_iq_rec.c` (e3t, usbfs sync bulk on iface 10 / ep 0x8b) records it to a
file. `m1_capture.sh rawgrab TAG` drives both; `g2/tools/iq_raw_spectrum.py OFF ON` gives
averaged PSD, ON−OFF difference and a carrier verdict (validated on synthetic noise vs
FM-video-like carrier: detects +12 dB at the injected offset; off-vs-off reports none).
**Ran it (pinned image, VTX off then on R6, 600 records = 900 ms each, 0 resync errors):**
the tool works on hardware. Captured band = a flat ~±4.8 MHz passband (channel filter) inside
15.36 MS/s, DC spike, small spurs near +3.4/+3.65 MHz. Hook shift varies per stream (2–8).
**R6 carrier is NOT in the captured window**: like-for-like (same shift) passband change
−0.12 dB (sh=4) / −0.33 dB (sh=6); only "rise" is DC residue. A nearby on-channel VTX would be
≥10 dB. So the radio is not tuned within ~±5 MHz of 5843 with the pin bake. (First analyzer
pass said "present" — false positive from the DC spike + mixing shifts; analyzer fixed to
exclude DC and compare same-shift records, re-validated on synthetic.) Weak lead only: with
VTX on the hook picked the larger shift more often (sh=6 458 vs 310 records) → larger
pre-filter peaks, consistent with VTX energy reaching the front end outside the window.
Files (Mac scratch): `capture/iqraw_{off,on}.bin`, `spec_onoff.png`.

## Capture chain runs end-to-end on 81.97; lock blocked only by runtime tuning (2026-12-20, earlier — superseded above)

Built the full capture toolchain from OpenDJI sources (ziglang pip wheel = zig+lld, since
brew/CLT can't build lld on this Intel Mac): **pigeon_iq_tx** (ARMv7, 17,660 B),
**pigeon_sdr_daemon** + **pigeon_adb** (aarch64 via `zig cc`, daemon 194,968 B ≈ OpenDJI's
~195 KB; pigeon_adb runs on the e3t), **analog_offline** (host demod). Capture driver +
canvas parser: `g2/pigeon/m1_capture.sh`, `g2/tools/canvas_to_ppm.py`.

On-hardware with a real R6 (5843 MHz) VTX transmitting, the **whole chain works**:
M1 image boots → `pigeon_iq_tx` streams IQ over bulk10 at ~7.9 mbps → `pigeon_sdr_daemon`
reads it, runs the FM-CVBS demod, renders the 640×360 `sdr-canvas.shm` (magic `OSDR`, mode
ANALOG, freq 5843) → pulled + parsed to PNG. Everything moves.

**But it does not LOCK** (`snr_db=1`, `hsync_score=10`, `rows=0`, `locked=0` — ~identical to
the no-VTX snow). Root cause pinned: the daemon writes an NF tune request
(`nf = 2284+(MHz−5470)`, 0x0A61 for R6) which `pigeon_iq_tx` applies via the hook's
**`CMD_SET_NF`** — but our M1 hook has `CMD_SET_NF` **no-op'd**. Its `g_rtos_nf_spans` /
`g_x164_nf_spans` are the **81.84** live NF-table VAs (`0x102DEBF6…` RTOS = cp file 0x2BEBF6;
`0x128E292C…` X164 = cp file 0x0DE92C — exactly OpenDJI's 81.84 NF slots as VAs); those tables
moved on 81.97 so we emptied them. Result: nothing steers the LO to R6 → demod sees noise.
The IQ/USB/demod path is proven; the **only** missing piece is runtime tuning.

This is the same table-identification RE as the boot-time LO park, surfaced at runtime, and it
concretely re-explains the old "dwell-only / LO won't park" verdict: without correct NF-table
addresses, the hook's tune is a no-op and the radio only ever locks when the *stock* stack
happens to dwell on-channel. `derive_8197.py` already located the 81.97 in-band NF clusters
(RTOS 0x2BEC84/0x2BECA0/0x2BECC2/0x2BEEB0/0x2BEFCE/0x2BF484; many X164). **Next:** map the
81.84 hook's 12 RTOS + 7 X164 NF tables to their 81.97 locations by structure, rebuild the hook
with real (un-emptied) spans, re-bring-up, and retest `CMD_SET_NF` tuning with a short VTX burst.

## On 81.97 now; inherited 81.97 offsets were WRONG; M1 image re-derived + verified (2026-12-20, later)

Upgraded V01.05/70.96 → **V01.14/10.00.81.97, root survived** (marker on `/data`
rode the OTA; full procedure + verified end state in `G2-ROOT-AND-UPGRADE.md`).
Pulled this unit's modem `cp/normal/info.img` (hash-verified) and stood up the full
offline bake pipeline — decrypt (TBIE-2020-02), repack, ARM hook build — all working.

**Major correction.** The goggles2-port "finalized" 81.97 offsets
(`GOGGLES2-OFFSETS-8197.md`, `pigeon_patch_analog_8197.py`, `park_bake_full_8197.py`)
**do not match this device's actual decrypted cp.img.** Our blob is authoritative:
`pigeon_unpack extract` == `decrypt_container`, both byte-identical to the prior
session's stored blobs (cp_RTOS `f4e23c5b…`, cp_X164 `fde3c932…`). Against it:
- X164 band4 descriptor: inherited `0x9A3B0` is **all zeros**; the real unique
  `(0x09EB,0x0A80)` pair is at **`0x985B0`**. `derive_8197.py`'s own scan prints
  `0x985B0` while a hardcoded line says `0x9A3B0` → transcription error propagated.
- RTOS hook `bl`: inherited `0x586AC` is an `add`; the real unique `52 f0 ff eb`
  (`bl`) is at **`0x586B8`** (+0xC), original callee **`0x10074808`** (= `…47FC`+0xC).
- `park_bake` RTOS NF spans (`0x2BF01E…`) miss the real in-band clusters
  (`0x2BEC84 / 0x2BECA0 / 0x2BECC2 / 0x2BEEB0 / 0x2BEFCE / 0x2BF484`).
Ground truth now in **`g2/pigeon/offsets_8197.py`**. This also re-opens the old
"LO un-parkable" verdict: a bake on non-matching offsets never validly tested it.

**M1 (hook-only) image built + verified offline.** `g2/pigeon/bake_m1_8197.py` +
the corrected hook (`0x100747fc`→`0x10074808`, body at verified zero-run VA
`0x1027D560`). Re-reading the plaintext chunk: `bl @0x586b8 → 0x1027d560` ✅, hook
body is valid ARM, and **the only diff vs stock cp_RTOS is the 3-byte `bl` + the
3064-byte hook body — nothing else.** Images saved Mac-only
(`goggles-backups/m1-images-81097-*`, cp_m1 sha `c39fd329…`). M1 needs **no** X164
edits: it relies on the radio tuning normally to a VTX in stock Band 4 (5725–5874 MHz).

**Still open (the real RE):** the X164 *channel search list* the DSP sweeps — one of
90+ in-band clusters (dense 118–125-slot ones are likely cal tables, not channels).
Disambiguation needs OpenDJI's 81.84 cp_X164 to diff, DSP disassembly, or a guarded
live test. Deferred until M1 proves the capture path.

**VALIDATED ON HARDWARE (2026-12-20):** volatile LK mode-0 bringup of the M1 set via
`pigeon_bringup.py` (die_probe sha `2efb79d1…`, source byte-identical to OpenDJI's)
ran clean: gpio0 → BootROM `2ca3:0040` → `brload` stock bootarea → LK `18d1:d00d`
(`product:eagle-fpga`, verify-mode 0) → fastboot-flashed 6 DDR partitions (our M1 cp
5944 KB + M1 normal 24768 KB, `modem-pub_key` omitted) → **Pigeon re-enumerated as
Linux `2ca3:5002`** and stayed up through the 45 s watchdog (keepalive). So our
**re-derived** cp_RTOS hook (`bl @0x586b8` → `0x1027d560`, callee `0x10074808`) boots a
STABLE radio — it did not hang. The inherited `0x586ac` would have overwritten an `add`
and corrupted the RTOS; this is direct proof the re-derivation fixed a real bug, and the
whole decrypt→patch→repack→volatile-boot pipeline works end-to-end on-device.

**Remaining:** capture IQ and check for demodulable video — needs a VTX on a stock-band
channel (5725–5874 MHz), not available at test time. Bringup is a ~3 s turnkey re-run
when one is. The X164 channel-search list (out-of-band / anti-rescan LO park) is still
the open RE.

## Unit identity (2026-12-20)
- `ro.dji.build.version` = **10.00.70.96 (V01.05)**. `e3t_zv900-userdebug`,
  Android 9, `PD1A.180720.031`, build incremental 6165, test-keys.
- adb root: `uid=0`, context `u:r:su:s0`.
- Kernel cmdline: `androidboot.selinux=enforcing androidboot.veritymode=enforcing
  androidboot.verity=1`, active slot `_2` (`slot_suffix=1`). A/B partitions
  (`normal`/`normal_2` 32 MB, `system`/`system_2` 512 MB). **No vbmeta/boot
  partition** — verity is on the cmdline + tied to `normal`.
- hw_version 03.05.01.00.

## Pigeon radio USB (2026-12-20, full enumeration)
- On the goggles' own USB bus as `2ca3:5002 pigeon`, **speed=5000 (USB3
  SuperSpeed)** — earlier "USB2" note was wrong; the bulk maxpkt 0x400 is the
  sysfs descriptor value, the link is SuperSpeed.
- 11 interfaces, all class ff subclass 0x43 proto 0x01 (vendor) except the RNDIS pair:
  - `1.0` class e0 (ep_82 interrupt) + `1.1` class 0a (ep_01/0x81) → `rndis_host`.
  - `1.2` ep_02/0x83 → usbfs
  - `1.3` ep_03/0x84 → (unbound)
  - `1.4` ep_04/0x85 → (unbound)
  - `1.5` ep_05/0x86 → usbfs
  - `1.6` ep_06/0x87 → (unbound)
  - `1.7` ep_07/0x88 → usbfs   ← Pigeon log mux (reference)
  - `1.8` ep_08/0x89 → (unbound)
  - `1.9` ep_09/0x8a → usbfs
  - `1.10` ep_0a/**0x8b** → (unbound)  ← **matches the reference's "iface 0x0a
    exposes ep_8b even in stock = the daemon's drain". The G2 analogue of G3's
    Sparrow2 bulk10 (which was iface 10, ep 0x0b/0x8b). Prime SDR-data candidate.**
- `/dev/usb-ffs/bulk10` absent on stock (that is the reference's patched path).
- Contrast with G3 Sparrow2: `2ca3:1020` iface 10, ep 0x0b/0x8b. Same ep_8b idea,
  different device id and iface index.

## Pigeon inter-core architecture (from its boot dmesg, 2026-12-20)
The `/blackbox/sdrs_log/serial_log/UART*.log` files are the **Pigeon SoC's own
Linux kernel boot logs** (`DJI Pigeon ZV900`, kernel 4.9.130-rt, `mem=512M`,
`androidboot.hardware=pigeon`, hw_version 14.03.07.00). Not an app command
console, but they expose the P1 topology and shared memory:

- **Cores (via the `bridge` / `icc_chnl_v2` inter-core driver):** `ap0` (this
  Linux), `ap1` (second ARM / RTOS), `dsp0 = x1643` (the X164/CEVA that owns the
  LO per the reference), `dsp1 = xc4500`, `dsp2`.
- **ION shared-memory region:** `bridge ... ion debug info: 0x132a0000, 6291456,
  0xe2d01000` → phys `0x132a0000`, size 6 MB, kernel virt `0xe2d01000`. Candidate
  shared buffer between cores.
- **DMI bridge channels** (`add bridge dmi_*`, with a type code 0=ctrl/log/msg,
  1=ip, 2=high-rate/video, 3=audio/display):
  - video/data (type 2): `dmi_data_video`, `dmi_data_video2`, `dmi_media_video`,
    `dmi_video_playback`, `dmi_liveview_store`, `dmi_data_hs`
  - ip (type 1): `dmi_data_ip`, `dmi_test_ip`  ← likeliest raw candidates
  - ctrl/log (type 0): `dmi_log_rta7`, `dmi_log_x1643`, `dmi_log_xc4500_0/1`,
    `dmi_media_control`, `dmi_fcr_cmd`, `dmi_msg_{amt,local,remote}_cmd`
  - audio/display (type 3): `dmi_display_rx`, `dmi_display_tx`, `dmi_audio_tx`
  These DMI channels are what the 11 USB vendor interfaces carry to the host.

- **UIO:** only `f0a00000.apb:gpio1_uio` (a GPIO UIO, and it "failed to get IRQ").
  There is **no RXDFE/IQ UIO node** — so option A "mmap an IQ buffer from
  userspace via UIO" is not available stock. A host-readable IQ path, if any,
  would be a DMI channel over one of the bulk interfaces.

## CORRECTION (2026-12-20, later): the su shell CAN open the Pigeon USB node
The earlier "su cannot open /dev/bus/usb" conclusion was WRONG. It was inferred
from `ls /dev/bus/usb` being denied (that is a *directory listing* = dir:read
denied), but opening the known leaf node is a different SELinux check and IS
allowed. Proven by `pigeon_probe` (static aarch64, receive-only) run from the
plain adb su shell:
- found `/dev/bus/usb/002/002`, `open(O_RDWR)` **succeeded**, and
  `USBDEVFS_CLAIMINTERFACE(10)` **succeeded** — no "open failed", no "claim failed".
- the bulk read on iface 1.10 / ep 0x8b then timed out with **0 bytes** in ~1.5 s
  → the endpoint simply isn't streaming while the radio is idle, NOT an access
  denial.

**Implication (reopens the RAM-only path):** the host-side drain can run straight
from adb root — **no DUML, no `/vendor` push, no `dji_services` launch required**
for USB access. The SELinux-launch-gate analysis below still correctly describes
what is denied (setenforce, dir listing, netlink up, policy read), but opening a
known USB leaf node is NOT among them. The remaining open question is purely what
the endpoints carry when the radio is producing (option A vs B), which needs the
radio actively streaming.

Caution: claiming the SDR drain interface may perturb the stock USB gadget; the
reference warns not to toggle `dji.sdrs_agent_service` mid-session (breaks the USB
CNXN). Possible cause of the adb drop after the probe run — treat interface claims
gently and expect occasional re-enumeration.

## The SELinux launch gate — (what IS denied; node-open is NOT, see correction above)
The e3t adb-shell domain `u:r:su:s0` is root but **hard-confined**. Verified this
session, all denied:
- `setenforce 0` AND `getenforce` → Permission denied; direct write to
  `/sys/fs/selinux/enforce` → denied. **We cannot make SELinux permissive from
  the shell** (this is the key difference from the G3 setups where the toggle
  worked).
- `open(/dev/bus/usb/002/002)` (the Pigeon node) → denied; `ls /dev` → denied.
- `ip link set rndis0 up` → denied (netlink admin blocked), so the internal
  RNDIS link (e3t `192.168.60.2`, Pigeon would be `.1`) stays `linkdown` and the
  socket route around usbfs is **also closed**.
- Binary policy `/sys/fs/selinux/policy` reads empty; `/system/etc/selinux/*`
  unreadable; `ps -AZ` can't read other processes' labels.
What IS allowed: exec our own binaries and scripts from `/data/odji` (toybox ran
from there); `/data/local/tmp` is itself denied (use `/data/odji`).

**Cross-check with the reference:** Yarden's own docs hit the exact same wall and
left it OPEN — they note "`/dev/bus/usb` and `getenforce` return Permission
denied … run the daemon from a permissive/system context (`setenforce 0`, or a
service domain)" and list the lever as "**replace / LD_PRELOAD the agent, or a
helper binary**". So the device-side launch gate was never solved on G2; it is
the real blocker, not transport.

**Consequence:** the stock daemons `usb_bulk_raw` (pids ~331–356) + `dji_sdrs_agent`
already open the Pigeon usbfs node, but in a DJI service domain we can't read into
or inject from the confined shell. To drain the Pigeon from the e3t we must run
our code in a permitted domain, and the only ways to get there both require a
persistent change:
  (a) get a DJI service to load our code (LD_PRELOAD / replace) — but the service
      launchers and binaries live on `/system` (RO, dm-verity), and G2 has no
      `/data` boot-hook like the N3 did; or
  (b) flash the e3t boot so it comes up `androidboot.selinux=permissive` — a
      verity-protected `normal`/boot reflash with no public recovery path.
Neither is RAM-only. The "non-persistent first" posture cannot open the radio on
this G2; opening it needs one deliberate persistent step.

## Launch-route research — how G3/OpenDJI gets into a permitted domain (2026-12-20)
From OpenDJI's `mods/manifest.toml` + README (MIT), the G3 mechanism to run mod
code in the `dji_services` domain (which *can* open the radio / map vendor_file):
- `loader = "/vendor/libodji_loader.so"` — the LD_PRELOAD loader lives in
  **/vendor**. Note: "dji_services can map vendor_file; **/data .so files fail
  with CANNOT LINK** in dji_services." So the injected `.so` must be in /vendor,
  not /data.
- `domain_preserving_start = "odji-ui.sh from dji_services (blackbox RCE)"` — the
  launch into dji_services is done via a **DUML "blackbox RCE"** (a DUML command
  that executes a shell line in the dji_services domain). `tools/root/vendor_push.py`
  is the tool that runs commands/pushes files that way.

So the proven launch lever = **DUML blackbox RCE → run in dji_services →
LD_PRELOAD a /vendor .so**. This is the *same* DUML + `/vendor`-push mechanism as
the N3/G3 work — i.e. the user's own step to run (the assistant does not drive the
DUML RCE or the `/vendor` write).

**But on G2 this lever was found blocked:** Yarden's notes record `duss_shell`
(DUML inject + sniffer) "**blocked from the DUSS mailbox (errno13)**" from the
confined `u:r:su:s0` shell — so the DUML path into a permitted domain was not open
on G2 from the shell. That is why the device-side launch gate is OPEN on G2.

**Net:** the realistic ways to open the Pigeon radio from the e3t on this G2 are
(a) establish a DUML-or-other route into `dji_services` on G2 (exploit-dependent;
the user's territory / external references), then LD_PRELOAD a /vendor drain .so;
or (b) a permissive-boot `normal` reflash (heavy; no public recovery). Neither is
RAM-only, and (a) is not something the assistant drives.

## DECISIVE: option A ruled out, option B required (2026-12-20, VTX on R6/5843)
`pigeon_probe` swept all bulk IN endpoints from the adb su shell, with a live
analog VTX on R6 (5843 MHz, in the stock band). Result (survived via the on-device
log even across adb drops):
- **Claimable but 0 bytes (idle):** iface 1.10/ep 0x8b (the SDR drain), and
  1.6/0x87, 1.8/0x89, 1.3/0x84, 1.4/0x85. No stream in stock, even with RF present.
- **EBUSY (held by the stock `usb_bulk_raw`/`dji_sdrs_agent`):** iface 1.7/ep 0x88
  (log mux), 1.9/0x8a, 1.2/0x83, 1.5/0x86 — the stock digital pipeline + log.

**Conclusion:** stock streams **no host-readable raw IQ**. The free endpoints are
silent; the active ones are held by DJI's daemon and carry the digital waveform /
log, not retunable analog IQ. So **option A (read raw IQ from stock) is ruled
out**, and **option B (a Pigeon-side hook feeds IQ/FM to a free bulk ep) is the
required path** — and ep 0x8b / iface 1.10 is exactly the free, claimable drain a
hook would feed (matches the reference's "iface 0x0a / ep_8b = the daemon's
drain"). This is the same shape as G3/OpenDJI and what the reference proved on G2.

Corollary on the adb instability: the drops correlate with SDR-interface activity;
to inspect the EBUSY endpoints we'd have to stop `dji_sdrs_agent`, which the
reference warns breaks the USB CNXN (needs a re-flash/power-cycle to recover). So
do NOT stop the stock daemon over the adb link. The drop-tolerant pattern
(background the tool, write a `/data/odji` log, read it after reconnect) works and
should be the default for any radio-touching tool.

## Capture-path assessment (Step 2 interim)
- **Option A (host-readable raw IQ, no radio code):** looks unlikely. Stock
  exposes DMI *video/control* channels, not a raw RXDFE drain; no IQ UIO. The one
  thing to still check is what `dmi_data_ip`/`dmi_test_ip` and the unbound ep_8b
  actually carry — but reading them needs the SELinux-permitted opener below.
- **Option B (Pigeon-side hook feeds IQ/FM out a bulk ep):** the reference's
  proven shape (RTA7 hook → ring → `pigeon_iq_tx` → bulk). Evidence favors this.
  Blocked on: a re-derived hook for THIS cp_RTOS build (a third build; offsets
  don't transfer) and the SELinux-permitted USB opener.
- **Next decisive read-only test:** open ep_8b / the type-1 DMI channel from a
  permitted domain and look at what streams in stock. That is the gate between A
  and B, and it needs the domain question solved first.

## SELinux gate (the real blocker for host read-back) (2026-12-20)
- The adb-shell root domain `u:r:su:s0` **cannot** open `/dev/bus/usb` or
  `/dev/usb-ffs` (permission denied), and **cannot `setenforce 0`** (denied).
  So, unlike some G3 setups, flipping SELinux globally is not available from the
  adb shell here.
- Implication: opening the Pigeon bulk endpoints needs a process in a permitted
  domain (the G3 pattern ran the opener in the `dji_services` domain), or an
  approved boot/policy change. This is the gate for Step 2/Step 4, not transport.
- Yarden's runbook corroborates: G2 root shell is confined (SELinux enforcing,
  domain not unconfined; can read raw partitions, start/stop `dji.*` services).

## Radio firmware image (offline, from backups) (2026-12-20)
- Backed up `/vendor/modem_firmware/pigeon/` + `/cali/sdr` + build props to
  `~/g2-backups/20261220-1024/` (outside the repo; DJI firmware stays off git).
- Decrypted `cp.img` with `pigeon_unpack.py` + TBIE-2020-02 (via o-gs tools).
  Chunk table: RTOS `0x38a5d4`, M0IM, X164 `0x0f0dc0`, X450, X451, SHRI, PHYS, RFNV.
- Chunk hashes vs the reference branch's two builds:
  - `cp_M0IM` = `fae19f3c…` — **identical** to reference (decrypt verified good).
  - `cp_RTOS` = `f4e23c5b…` — **differs** from both 70.96 (`0x3771bc`) and 81.97
    (`0x377668`) reference sizes. This unit's RTOS is `0x38a5d4` — a **third
    build**. So the reference's 70.96 hook offsets do NOT transfer directly.
  - `cp_X164` = `fde3c932…` — differs from reference too.
- Consequence: the reference's prebuilt M1 images / hardcoded hook offsets cannot
  be flashed as-is. A hook site must be re-derived for this image if the hook
  route is taken. (Offline RE this session located the setter `0x100747fc` and
  four callers, and a free hook-body zero-run at VA `0x1027D1A8` (~10 KB), but
  the RTA7-tick call site is NOT confirmed — do not patch on this yet.)

## Tooling present / cloned (scratch, not in repo)
- OpenDJI (MIT, LAP87) and o-gs/dji-firmware-tools cloned to scratch for offline
  decrypt/analysis. `pigeon_bringup.py` (MIT) is receive-only, volatile, omits
  `modem-pub_key`, never touches OTP/efuse/bootloader/`/vendor`.

## Open operational notes
- USB stability: the unit dropped off adb every ~1–2 min during this session.
  Suspected low battery (reference runbook calls low battery the real brick risk
  and says charge to 100% before firmware ops). Charging in progress. Re-verify
  stability before any device-side capture.
- Use USB-C⇆USB-A on a rear port (reference: C-to-C and front-hub ports drop).
- Root flag `/data/enable_uvc` present (from the GxVRX WebUSB step). Removing it +
  power-cycle returns the unit to stock USB mode (needed for DJI Assistant to see
  it); re-rooting then needs the GxVRX step again (V01.05 only).

## Backend refactor status (2026-12-20)
- `g2/daemon/radio_backend.h`: the swappable vtable. Antenna (raw cur_ant 2/3/4) and FM flags are explicit arguments; the backend holds no antenna state. `arm_capture` removed (ARM+READ are one call in the original).
- `g2/daemon/backend_sparrow2.c`: transcribed from `goggles/daemon/s2_sdr_daemon.c`, each function citing its original call site. Diffed against the original and corrected three things: the I/Q amask is `(ant==2)?0x08:0x04`; the FM request sends an antenna **select** (`(ant==2)?1:0`) in a1, not a mask; the FM flags (8, or 4|8 overlapped) pass through. Close mirrors `restore_digital_mode` (cmd 14).
- `g2/daemon/sys_aarch64.h`: shared transport. `bulk_read_exact` checked against the original (matches).
- Built with NDK `-Wall -Wextra` via `g2/daemon/build_device.sh`; link-check resolves both vtable symbols.
- **Not done:** the daemon core (`s2_sdr_daemon.c`) still calls its own `s2_cmd`; it is not wired to the vtable yet. The live-stream close (`g_lr_on`) stays in the daemon core per radio_backend.h. Nothing in this backend has run on a device from this tree.
- `backend_pigeon.c`: stub, all pointers NULL (option A ruled out; option B not implemented here).

## Step 3 result: the G3 decoder decodes a saved capture through the G2 harness (2026-12-20)
Unchanged decoder (`g2/decoder`), driven by `g2/tools/g2_replay.c`, no radio involved.
- Input: the five `data/r1_raw16_c{7,11,21,22,26}.iq` captures (G3 Sparrow2, 1,966,080 bytes each, 8-byte pairs, full ring). The decoder takes only the **post-dead-block tail**, so each is sliced from byte `0x9e000` (`TAIL_OFF`) to the end, 1,318,912 bytes (10.7 ms).
- Result: c7 locked (rows 168, corr 0.88); c26 locked (rows 163, corr 0.93); c21 locked with vsync (rows 155); c22 and c11 did not lock (ok=0). The c7 frame shows the chessboard scene with the NACO OSD (`RPM LIMIT OFF`, `THR LIMIT OFF`, `MOTOR LIMIT 100`, `R:1:25`, `SPY`), matching the DVR photo in the 2026-12-06 status doc. Lower third is noisy and the tail has a hole, as expected from a single 10.7 ms window.
- Recipe (do not skip the slice):
  `tail -c +$((0x9e000+1)) data/r1_raw16_c7.iq > c7.tail`
  `g2_replay <out_dir> c7.tail`
- **Wrong input, avoid it:** `data/r1_chessboard_*.iq` and `data/r1_clean_k*.iq` are already unpacked by `scripts/g3_unpack_capture.py` (int16 I/Q, 4 bytes/sample, 15.36 MS/s, a continuous 16 ms or 10.7 ms timeline). Feeding them to the 8-byte tail path gives `ok=0` and no picture. They belong with the C5VRX-style scripts, not `g2_replay`.
- Not done: the full 16 ms field (needs the unpacker's head + filler + tail path), the other captures' failures, and live video.

## Radio-agnostic analog core, verified on host (2026-12-20)
- `g2/daemon/analog_core.c`: the decode loop (`read_iq` -> `g3_analog_process_tail` -> `g3_analog_blit` -> callback). It takes any `radio_backend_t`; it has no radio code.
- `g2/daemon/backend_replay.c`: host-only backend that serves saved tails from disk, so the core runs as if it were a radio.
- `g2/tools/g2_core_test.c` (`build_core_test.sh`): runs the core over the same five `r1_raw16` tails as `g2_replay`.
- **Result:** all five frames are byte-identical to `g2_replay`'s PPMs, and the per-frame stats match (ok/rows/vsync/corr). The vtable seam carries the decode without changing it.
- **Not done:** the device daemon (`goggles/daemon/s2_sdr_daemon.c` `c_main`, ~600 lines of command loop, OSD, scan, live stream) is not rewired. It still calls its own `s2_cmd`. That is the next step, and it needs a Sparrow2 to test on device, so it is not verified here.

## Device build of the analog core (2026-12-20)
- `g2/daemon/build_device.sh` now builds the device analog core: decoder + `analog_core` + `backend_sparrow2` + `libc_min` (memset/memcpy/memmove, volatile loops) + `core_dev_main` (`_start` opens Sparrow2, runs one capture through the vtable, closes).
- Links as a static aarch64 binary with no unresolved symbols (93,008 bytes).
- **Not run.** Running needs a Sparrow2 on the bus; the Mac cannot execute the aarch64 binary. The next check is on the G3 hardware, to compare the Sparrow2 transcription against the original daemon's output.

## 2026-12-21 (offline, from the firmware backup): decode-path port + boot/DVR research

Firmware read on the Mac with `g2/tools/ext4_read.py` (new, read-only ext4 reader for system.img/vendor.img: ls, cat,
selinux label, find; run `python3 -I`). Backup: ~/Documents/goggles-backups/full-81097-20261220-1809 (Mac only).

### Decode path brought over from G3 (committed, replays on the Mac, not yet on the goggles)
- `g2/tools/build_live_mac.sh` builds `g2_live` on an arm64 Mac (force-include `g2/tools/mac_compat.h`; USB/ashmem/RT are
  stubs) so recordings replay through the real receiver. `g2_live --file REC --fast --canvas F --shots P F S N`.
- Seven R8 recordings at nf 2727..2733 (VTX ~on label), `g2/tools/ext4_read.py` not involved:
  bands with sync vs centre offset — +2.7 MHz 85 %, +1.8 99 %, +0.9 98 %, -0.2 97 %, -1.2 99 %, about -2.2 14 %.
  The good stretch is about -1.2..+1.8 MHz of video centre; +1 MHz off the label already starts to break up.
- **fm_turn.h** (new): the half-rate FM only holds +-3.84 MHz; a VTX ~1 MHz off pushes an end past the edge and it wraps.
  A constant added mod 256 turns it back. The constant is the middle of the empty stretch of the sample histogram; it moves
  only after FT_AGREE looks agree. Replays: 59.94 fields/s (was ~53); sync 97-99 % across -2..+1 MHz (was 14-98 %).
- **Radio's 2 ms stops placed right**: in the FMG2 recordings a single lost half is really the radio stopping 2.0 ms right
  *after* the record that carries the mark (the line timing jumps 0.47 lines 1.47-1.55 ms into that record, 12 of 12). take()
  now holds the gap and inserts it one record late (`--old-holes` for the previous behaviour). +2-3 points of sync.
- **fm_centre.h** + G3's **live_centre.h/live_offset.h** (copied unchanged): auto-centre. The measure is fm_turn's video
  centre; it aims at +0.3 MHz, retunes when >1.5 MHz off, one lower as everywhere (2284..2739 only). `tools/centre_test.c`
  (10 cases, 0 bad). `--no-centre` / `--no-turn` to switch each off.

### Boot persistence: the G3 route does NOT port as-is (no change made; needs a new plan + user OK)
- G2 has the same mechanism: `start_dji_system.sh` runs `start_upgrade_test.sh -s -r` -> `upgrade_test load_cmd`, which runs
  the saved command blocks from `/cache/upgrade_test/` at every boot. `/cache/upgrade_test/` holds two root-only files
  already (not readable by the adb shell; left alone).
- **But the saved command runs in the `dji_upgrade` SELinux domain, which is sandboxed** (vendor_sepolicy.cil):
  it may set only `system_prop` properties, NOT `ctl.*` (so no `setprop ctl.loadrc`) and NOT `dji.*` (so it cannot start
  dji_glasses/agent/media_server by their `on property:dji.*` triggers). It has no `execute` on shell/toolbox/system_file/
  vendor_file, so it cannot exec our watcher from /data/local/tmp. G3's route (ctl.loadrc an .rc + a keywatch in
  dji_services_exec) therefore cannot be planted the same way here.
- Leads for a G2 boot route (all later, all need user approval): (a) find a `system_prop` the upgrade domain may set that an
  existing init `on property:` already acts on in a useful way; (b) a different persistence point entirely; (c) nothing at
  boot - a one-key re-arm after power-on. No enforce-byte/SELinux bypass without asking.

### DVR: a standalone recorder test tool exists (promising; nothing built)
- `/system/bin/omx_recordtest` (label system_file, so the adb shell can exec it) is driven by single chars on a fifo:
  `i` init, `1 <file>` start record, `3 <file>` background record, `2`/`4` stop, `g` fetch background file, `d`/`x` exit;
  `record_test_script.sh` shows the sequence and records to `/blackbox/record/*.mp4`. `/blackbox` is writable.
  Also present: `e3t_venc_test`, `media-launch-1.0`, `dji_media_server` (running, started by `dji.media_server=1`).
  Open: what omx_recordtest takes as its encoder input (DJI's display/venc bus vs a buffer we can fill with NACO frames).

### 2026-12-21 boot, decisive: no SELinux-respecting auto-arm exists on G2 (same wall as G3)
Read from the firmware backup's `vendor_sepolicy.cil` / `plat_sepolicy.cil` / property_contexts:
- **Files already persist**: `/data/local/tmp` is on /data and survives reboot (naco.conf kept "R 8 5917" across a session).
  So "loading it all there" is a one-time cost; only the *running watcher* is lost on reboot.
- The watcher must read the touchpad (`/dev/input/event7`). Only these domains may open `input_device` chr_file:
  charger, healthd, inputflinger, **shell**, slideshow, **su**, **vendor_shell**, system_server.
- **init cannot launch any of those touch-capable domains as our code**: the only `typetransition init *_exec process *`
  rules target HAL and dji_* service domains (none can read input); there is NO init->shell/su/vendor_shell transition,
  and `shell`/`init` transitions are guarded by neverallow. Hijacking a dji_* service binary would run in a dji_* domain
  that also cannot read input.
- The boot saved-command domain `dji_upgrade` can set system_prop (which does include `dji.*`, `sys.*`, `persist.sys.*`),
  but setting a property only starts DJI's own /system services; none runs our code. `upgrade_test`'s saved slot is a
  firmware-upgrade *resume* mechanism (upgrade-protocol verbs), not a shell hook.
- `dji.console_shell` is `security_prop` (boot domain can't set it) and isn't a launcher anyway. No su/magisk daemon
  (root is via adbd), so no root boot-hook to borrow. init imports .rc from /system/etc/init + /vendor/etc/init (both
  read-only; writable only by remounting the firmware partition).

**Conclusion**: a true zero-touch auto-arm at boot needs the same tradeoff G3 used — run the system globally **permissive**
(clear the enforce byte) so a boot-script-spawned child (in start_dji_system/root domain) can open event7. That is a
persistent security downgrade; the user flagged SELinux bypass on G2 as needing explicit approval, so it is NOT done.
Options to put to the user:
  A. One-command re-arm after each power-on: `adb shell /data/local/tmp/naco/naco_g2.sh arm` (works from any adb host incl.
     a phone, no Mac/build; files already persist). Lowest risk, not zero-touch.
  B. Boot auto-arm via global permissive + a line appended to a boot script (or a dropped /system/etc/init/naco.rc),
     mirroring G3. Zero-touch, but persistent enforce-off; reversible; must be shown and approved first; needs reboots to test.
  C. Research a narrower sepolicy injection (rebuild precompiled_sepolicy with one added domain) to avoid global permissive —
     heavier, offline-researchable, not yet done.

### 2026-12-21 boot, on-device (stage 1, RAM-only, nothing written): mechanics work, verified enforce address NOT yet pinned
- `setenforce 0` and reads of /sys/fs/selinux/enforce, /proc/kallsyms, /proc/kcore, /proc/iomem, dmesg are all DENIED to
  the su shell. So permissive must come from poking the kernel's `selinux_enforcing` via /dev/mem (bypasses the setenforce
  check), as on G3.
- **/dev/mem reaches kernel RAM here** (STRICT_DEVMEM not blocking RAM): `kpeek` (new, read-only, g2/tools/kpeek.c, dynamic
  PIE - static aborts on bionic) maps /dev/mem a page at a time and reads real data; DRAM is 0x0..0x40000000 (dtb memory node).
- Kernel extracted from the decrypted boot image: `~/Documents/goggles-backups/*/normal_adb_plain.img` is an IM*H container
  with a gzip at ~0x56000 -> **Linux 4.9.130-rt125** arm64. kallsyms parsed (g2/tools kallsyms scripts): names decode cleanly
  (linux_banner, selinux_enforcing, selinux_enabled, ...); addresses are int32 base-relative with relbase stored 0.
- **The mapping to a verified physical address does NOT converge yet.** Five copies of the banner string are in RAM
  (0x8000c0 = the kexec'd kernel2, + four more); none sits at a page-aligned _text for voff(linux_banner)=0x8f8268, and
  reading selinux_enforcing/enabled at the decoded distances (d=0x9dca00 / 0x74da48) from any copy does NOT give 1/1.
  A file cross-check (blob offset banner+0x74da48) lands on a descriptor table, not the selinux_enabled int - so either the
  decoded distance is wrong or the **running kernel is the kexec'd kernel2**, a different image from normal.img.
- **No write performed.** Rule kept: never poke a guessed kernel address (crash/boot-brick risk).
- Next safe step (read-only, more work): reconstruct kallsyms from the *live* kernel in RAM (scan for the token_index
  signature), resolve selinux_enforcing's real runtime VA, and anchor PA via the true banner copy - self-consistent, no
  dependence on matching an offline image. Then verify the byte reads 1 before any poke. Alternative: fall back to the
  one-command re-arm (no permissive) until this is nailed.

### 2026-12-21 boot, PIVOT to the OpenDJI/G3 in-UI listener (drops the permissive route)
User reframed the goal: a resident **button listener that survives reboot and launches naco on the 3 s hold** (not boot
auto-start). OpenDJI/G3 already do exactly this, with no kernel/permissive work:
- The UI process `dji_glasses` links **`libew_gls.so`**, which on G2 exports **`EwBspTouchEventProcess`** and
  `EwBspKeyEventProcess` (llvm-nm on the firmware `/system/lib64/libew_gls.so`) - the SAME inline-hook points as G3.
  Signature `void(void*,void*,void*,void*)`, returns void; MIT hook code in `third_party/opendji/.../input_guard.c`.
- Plan: LD_PRELOAD a loader `.so` into dji_glasses -> inline-hook EwBspTouchEventProcess -> detect the 3 s hold with
  `g2/naco/touch_g2.h` logic -> launch naco. No /dev/input, no permissive, no /system.
- Persistence: `/vendor/etc/init/naco.rc` with `override` of dji_glasses + `setenv LD_PRELOAD /vendor/odji/libodji_loader.so`,
  loader+mod in `/vendor/odji`. G2 init reads /vendor/etc/init/*.rc + supports `override` (docs/SELF-LAUNCH-PLAN.md);
  /vendor is non-verity, writable after one `mount -o remount,rw /vendor`. Reversible (delete the file). Needs approval.
- Enforcing-SELinux caveat (G3 ran permissive): `dji_glasses` domain allows exec of /vendor binaries + sysfs (gpio) writes,
  but NOT obviously usb_device/property_set. To confirm whether the gesture can trigger the full radio bring-up in-domain,
  or whether a privileged helper is needed. RAM-first: restart dji_glasses with LD_PRELOAD (G3's naco_inject.sh style) to RE
  the EwBspTouchEventProcess arg layout and test launch, before any /vendor write.
- The permissive/enforce-byte route is DROPPED: setenforce denied; /dev/mem reaches RAM but the verified selinux_enforcing
  address never converged (running kernel may be the kexec'd kernel2). `g2/tools/kpeek.c` (read-only mem reader) kept as a tool.

### 2026-12-21 the listener mechanism that works under enforcing SELinux: a read-interposer (not an inline hook)
Mapped exactly what the dji_glasses (UI) domain may do, from the firmware sepolicy, then built to it:
- inline hook of libew_gls.so is DENIED here: dji_domain has no `execmem` (no anonymous executable trampoline) and no
  `execmod` on `system_file` (can't make the .so text writable). G3's hook worked only because G3 runs permissive. Confirmed
  on-device: the hook address resolves (libew_gls base + 0x659a54) but install never succeeds in the su-shell test either.
- WORKS instead: LD_PRELOAD symbol interposition. dji_glasses holds /dev/input/event7 (the cyttsp5 touchpad, fd 56) open
  and reads it, and imports libc `read`/`__read_chk`. Our preloaded .so exports read/__read_chk; the dynamic linker gives
  our copies precedence (global group) - no code patching, no execmem, legal in the dji_glasses domain. We watch the evdev
  stream and run it through g2/naco/touch_g2.h; a ticker thread calls tg_tick so the 3 s hold is caught even if the pad goes
  silent. Code: g2/naco/naco_hook_g2.c. Confirmed on-device that the .so LOADS into every dji_glasses process (constructor
  logs). Seeing real touches needs the STOCK init-started UI with the preload (the manual-restart UI runs degraded -
  "DjiGuiMwHandleMsg error" - and does not service its input loop), i.e. the /vendor override below.
- Persist via /vendor/etc/init/naco.rc with `override` of the dji_glasses service + `setenv LD_PRELOAD /vendor/odji/
  naco_hook_g2.so` (stock service def is just `/system/bin/dji_glasses -g -f; disabled; user root`). Files + reversible
  install/remove script in g2/naco/install/. dji_glasses may `execute` vendor_file, so a /vendor .so loads (a /data .so may
  not link in this domain). /vendor is non-verity, writable after one remount; delete the two files to fully revert.

### 2026-12-21 the launch-privilege wall (what the UI domain can and cannot do)
The listener detects the gesture, but the radio bring-up is a separate privilege problem:
- dji_glasses/dji_domain CAN: set props incl. `dji_prop`, `system_prop`, and `ctl_default_prop` (ctl.start/ctl.stop -> can
  start init services); write sysfs (gpio pulse); exec /vendor binaries (execute_no_trans, stays in dji_glasses domain).
- dji_glasses/dji_domain CANNOT: open the radio USB. `usb_device` is allowed only to su, system_server, isolated_app. So
  die_probe/pigeon_adb (the brload of the analog image over USB 2ca3:5002) cannot run in the UI domain, and no ordinary
  init service can get usb_device either (init->su is neverallow'd). This is the real blocker for a fully self-contained
  launch. Our current naco_g2.sh does the USB bring-up from the su (adb) shell, which has usb_device.
- Open options to bridge it: (A) listener writes /data/local/tmp/naco/launch; the USB bring-up still runs from su/adb for
  now (listener as groundwork); (B) a sepolicy change to grant a boot service usb_device (bigger persistent change); (C)
  investigate whether DJI's own privileged radio agent can be driven to load the analog image via props the UI CAN set
  (most elegant if it exists - no direct USB from us). C needs research.

### 2026-12-21 permissive on G2: only via /dev/mem from the su shell (the G3 route, with G2's stricter limits)
Re-examined the G3 installer (goggles/install/setup_boot_launch.sh): G3 never writes /system or /vendor - it plants files in
/cache + /data/local/tmp, chcons them to dji_services_exec / vendor_configs_file so init runs its watcher in dji_services,
boots via DJI's saved-command slot (/cache/upgrade_test), and its watcher pokes the kernel enforce byte at a HARDCODED,
value-guarded address (0x17b6648 for G3 fw; it reads the word first and only writes if it is 0x01000100/0x01000000).
G2 has the same DJI boot machinery (dji_upgrade, upgrade_test, start_upgrade_test.sh, /cache/upgrade_test). But two G2
policy facts (from the firmware sepolicy) decide the route:
- setenforce: ALLOW only for `kernel`; `dji_domain` is explicitly NEVERALLOW'd. So no DJI/UI/boot domain can call setenforce
  (an earlier note here that dji_domain could was a grep misread of the neverallow). Permissive therefore needs the kernel
  enforce-byte poke, exactly like G3.
- /dev/mem (kmem_device) write: ALLOW only for `su`. Not dji_services/dji_sys/dji_upgrade/ueventd. So on G2 only the su adb
  shell can poke the enforce byte; G3's in-domain watcher poke does NOT port. A boot-time autonomous poke is blocked (init
  cannot start a service in su domain - neverallow).
Consequences:
- Permissive is reachable from the PC/adb shell once we have the VERIFIED G2 enforce address (value-guarded poke via
  `busybox devmem`, reversible by reboot). It is NOT reachable autonomously at boot without a persistent policy change.
- The listener itself needs no permissive (the read-interposer loads fine); only the radio USB bring-up needs su/permissive.
- Bootstrap that unlocks everything: find the enforce address -> permissive once from adb -> su (now permissive) can write
  /vendor and sepolicy -> make the persistent changes (install the /vendor listener override; optionally patch sepolicy to
  grant a small boot domain usb_device so the launch is autonomous WITHOUT runtime permissive) -> reboot.
- THE single open RE task: G2's selinux_enforcing physical address. Pinning it from normal.img did not validate (running
  kernel looks kexec'd - a different base and/or kernel2). Next: find it from the RUNNING kernel via /dev/mem (su can read),
  by locating the kernel base from in-RAM banner/kallsyms copies and matching the right kernel image's symbol offset. Never
  poke a guessed address; always value-guard (read 0x0100xx00 first).

### 2026-12-21 VERIFIED G2 enforce address: selinux_enforcing @ phys 0x12c85b4
The running arm64 kernel (PREEMPT RT, 4.9.130-rt125, built 07:21:25) is NOT in normal.img (that holds the 32-bit radio
kernel, built 07:13:14). Read the running kernel from RAM via /dev/mem and parsed its kallsyms (g2/tools/find_enforce_g2.py):
- kimage_voffset = 0xffffff8008000000 (from the VMCOREINFO note + init_uts_ns found in RAM; _stext -> phys 0x80800).
- kallsyms token_table in RAM at phys 0xaf7400; offsets array anchored on two known symbols (linux_banner off 0x7800c0,
  init_uts_ns off 0xe324b8), monotonic, off[0]=0.
- RESULT, cross-validated against BOTH the RAM dump and a live /dev/mem read:
    selinux_enforcing    @ phys 0x12c85b4 (vaddr 0xffffff80092c85b4) = 1  (enforcing)
    selinux_enabled      @ phys 0xef5aa0  = 1
    selinux_checkreqprot @ phys 0x12c85d0 = 0
  Three known-value symbols agree -> the address is VERIFIED, not guessed.
To go permissive (su can write /dev/mem): value-guard (read 0x12c85b4, require 0x00000001) then write 0
(`busybox devmem 0x12c85b4 32 0`). RAM-only, reboot-reversible. Needs explicit user approval before any write.
Tools: g2/tools/kpeek.c gained a `dump <pa> <len> <outfile>` mode (used: `kpeek dump 0x80000 0x2400000 kdump.bin`).

### 2026-12-21 END-TO-END: 3s-hold -> naco launch works (standalone watcher + permissive)
Pivoted the listener from an LD_PRELOAD interposer to a standalone watcher (g2/naco/naco_watch.c, the G2 analog of G3's
keywatch): the LD_PRELOAD read-interposer loaded into dji_glasses but never saw the event7 reads - the UI reads it from a
library in a different linker namespace, which LD_PRELOAD interposition cannot reach. Since the launch needs permissive
anyway (usb_device), the watcher simply opens /dev/input/event7 as its own evdev client (the kernel delivers each event to
every open client, so it does not disturb the UI) and detects the 3 s hold with g2/naco/touch_g2.h + a 100 ms poll tick.
Validated on-device (permissive via the 0x12c85b4 poke):
- watcher logs "GESTURE: 3s hold" on a 3 s hold (sendevent-injected on event7; getevent confirmed injection reaches event7).
- wired to `naco_g2.sh start`, the hold brought up the radio (naco.log: die_probe flashed the analog image,
  "Writing 'modem-normal' ... Finished"; radio enumerated 2ca3:5002) and started naco_view_g2 (view.log: VIDEO0 1920x1080
  NV12, picture 1440 wide). Full chain hold -> radio -> viewer confirmed.
The inert /vendor LD_PRELOAD override (naco.rc + /vendor/odji) was removed; the watcher supersedes it. Note: G2 has no
/vendor/etc/init dir by default (init imports only /system/etc/init here), and `override` of dji_glasses can be loaded at
runtime with `setprop ctl.loadrc <file>` (dji_domain may set ctl_default_prop) - but that path is no longer used.
Still open (persistence): start naco_watch at boot and re-apply permissive at boot (devmem poke needs su; G2 has DJI's
saved-command slot /cache/upgrade_test like G3). The permissive poke is RAM-only and auto-reverts on power-off/reboot.

## 2026-12-21 (23:45) — processor room for a recorder

- Stock clocking: governor `userspace`, cores 0-2 at 800 MHz (steps up to 1200), core 3 offline. Who sets it is not known.
- Picture on R6 at 800 MHz: the three cores are 99 % busy and the decoder is short of time: about 210-230 bands a second
  with work done, against 330 at 1200 MHz. About 55 fields/s either way.
- Same picture at 1200 MHz for about a minute (`scaling_setspeed`, put back after): 78-79 % busy, `g2_live` busy 65 %, band
  convert 0.95 ms instead of 2.1. Nothing changed the speed back meanwhile. Heat and battery use were not measured.
- A recorder therefore needs the higher speed, core 3, or a lighter decoder.
- `naco_g2.sh` now runs NACO at 1200 MHz and puts 800 back when it ends (run of 23:49-23:52: up at start, 2 min with a picture,
  back at the exit). A long run for heat has not been done.
- Recording for offline work, R6, camera still (Mac only): `g2-iq-r6-still-20261221/r6_still_records.bin`, 57 s, 4.3 % of the
  pieces lost (live: about 1 %). Line rate clear at 1, 15 and 30 s, gone at 45 s and 56 s. The raw file has 16-byte "FILL"
  records between the pieces, which `g2_live --file` cannot read; the `_records` copy is without them.

## 2026-12-22 (night, offline) — two decode fixes from the recordings. NOT YET RUN ON THE GOGGLES

Worked from recordings only (goggles off): the 60 s still on R6 of 2026-12-21 (bright room), the R8 and R1 live recordings, an older
R6 one, and the five R8 tuning recordings that hold a picture. Receiver built for the Mac (`tools/build_live_mac.sh`).

1. **Wrong turn on a bright scene** (`decoder/fm_turn.h`). The turn was taken from the widest empty stretch of the histogram. A
   bright scene fills the top of the range, the gap between sync tip and black becomes the widest, and the picture comes out dark,
   inverted and torn (the still recording: `--no-turn` gave a good picture, the turn a bad one). Now the sync tip itself is found
   (a narrow heap, 4..11 % of the samples, an empty step above it, the picture above that) and turned to a fixed place.
2. **Samples past the end of the range** (`decoder/fm_unwrap.h`, new). The video does not always fit the circle of the half-rate
   samples: colour on a bright wall goes past white and came back in at the bottom, as red/blue/black patches in whites and as
   false sync. Each sample is now taken as the value nearest to the one before (the video cannot jump half the range in one
   sample), with a restart from the plain value after 32 samples outside, so an error cannot stay. `--no-unwrap` gives the old way.

Bands with sync, before -> after (r6 still, r8, r1, r6 old, tunings 2727..2731):
`6051 1680 893 1130 816 945 933 930 945` -> `6866 1711 900 1131 914 946 950 947 948` (sum 14323 -> 15313; no recording worse).
With the unwrap, where the sync tip is turned to hardly matters any more (-110..-85 steps all within 0.2 %); without it the best
place moved with the scene. Pictures: the still recording goes from unusable to a clean colour picture; the worst tuning (+2.7 MHz
off) from grey with black holes to colour with patches left only at the very top.

Cost: the unwrap is done 16 samples at a time where none leaves the range (`tools/fm_unwrap_test.c`: same output as one at a time
on all recordings). On the Mac one thread went from 2.6 s to 3.3 s of work for 60 s of signal; on the goggles expect a few per
cent of one core. To be measured there.

Open: `ft.centre` (what the auto-centre steers by) now comes from the sync tip and reads up to 2 MHz differently from the old
value on some recordings (R8 live: +1.6 MHz before, -0.4 now); `FC_AIM_KHZ` was set with the old reading. The simulated-transmitter
test passes, but the retune limits should be looked at again with the goggles. Still visible after both fixes: colour fringes on
sharp edges, speckle in very contrasty detail, and the lost pieces (4 % in the offline recording, about 1 % live).

## 2026-12-22 (night, offline) — the GVR recorder for the G2: built, NOT YET RUN

`g2/dvr/naco_dvr_g2.c` is the Goggles 3 recorder (`goggles/dvr/naco_dvr.c`) with three changes: the folder
(`/data/local/tmp/naco`), the way to the live picture (shared memory from the receiver's socket `naco-live`, taken again after
the receiver restarts) and the report (`dvr.status`, rewritten every second, because the menu ignores one older than 3 s).
Checked against the firmware backup 10.00.81.97 (read on the Mac only): `libOmxCore.so` exports `OMX_Init/GetHandle/FreeHandle`,
the component list holds `OMX.dji.video_encoder.avc.vc8000e` (and `.hevc.`), `libduml_hal.so` exports `duss_hal_initialize`:
the same names the G3 recorder uses. The live picture has the same layout (`live_canvas.h`), and the receiver publishes the band
events and the "video" flag the recorder steers by.

`naco_g2.sh start` starts it after the receiver when the program is there (log `dvr.log`), `stop` ends it first so it closes its
file; `build_install.sh` builds and pushes it. It loads the encoder only when the menu row GVR is ON and there is a picture.

To do with the goggles, in this order: (1) `naco_dvr_g2 -t pictures.bgrx out.mp4` with NACO off: does the encoder open, does the
file play; (2) GVR ON with a picture: dot blinks, file grows in `<card>/DCIM`, processor load and picture smoothness with it on;
(3) pull the power while recording: the file must play up to the last second; (4) does DJI's album show the file.
Unknown until then: whether the encoder can be opened while DJI's own services are stopped, what selinux says, and whether one
write a second of the small report to /data should move to memory.

## 2026-12-22 (morning) — first run on the goggles; the dashes; what the G3 and C5 projects already learned

**On the goggles** (R6, 1200 MHz): the two decode fixes hold 327..330 of ~330 bands with sync a second; the receiver is 67 % busy,
74 % with the recorder on; three cores together about 74 %.

**GVR**: the encoder opens while DJI's services are stopped; 640x360 H.264 at 4.5 ms a picture. The G2 album lists only
`DCIM/100MEDIA/DJI_NNNN.*` and its player reads only a plain MP4/MOV (a file in pieces: first picture, then stuck; index entry
with frame rate 90000/0). The recorder now writes pieces and makes the file plain on closing. OPEN: after a naco session in which
something was recorded, DJI's media server was a new process, looked for recordings in the internal memory ("Empty file list")
and the player stuck on every file until a power cycle. Stopping/starting DJI's UI alone, and a whole naco session with the
recorder idle, do not restart the media server. Not reproduced yet with a recording (VTX was off).

**Black/white dashes** in the first recordings from the goggles: partly my own. The unwrap (fm_unwrap.h) allowed 64 steps
outside the range; a noise spike that slipped a whole turn near the sync tip still counted as inside, stayed 32 samples and drew
a dash of up to 50 pixels. Dash pixels per picture on the bright still recording (36 pictures): 129 without unwrap, 369 with
limit 64, 158 with limit 28; sync gain the same. Limit now 28, run 12. The dashes that remain are in the signal: FM clicks.

**What the G2 path does today**: ONE antenna (RXDFE chain 0), demodulated on the radio at 7.68 MS/s after averaging sample
pairs (no real channel filter), amplitude thrown away; decoder `g3_analog.c`, which has no click repair, no line trust and no
concealment.
**What the G3 does** (goggles/, docs/NACO-TECHNICAL-NOTES.md): four antennas as raw I/Q at 15.36 MS/s, combined in phase before
the FM demodulation (live_mrc4.h: broken lines 0.24 % against 12.8 % for one antenna; in flight sync loss in 15 % against 37 % of
seconds); spikes repaired before decoding; lines without a normal sync filled from neighbours; clicked lines concealed. Its notes
say of 7.68 MS/s: "loses colour, tears", and of clicks: they "have to be prevented before detection". A click filter and a
low-pass after the discriminator were tried there and did not help.
**From the C5 receiver** (c5_hdzero_vrx/host/analog.c, one antenna, 40 MS/s): sync timed at the middle of its edges and a
straight-line fit over +-10 lines (jitter 1.03 -> 0.15 px); a 2 us smoothed copy only for sync slicing (lock down to 3-4 dB);
burst smoothed over lines and chroma averaged with the line above (colour noise 15.9 -> 3.5); colour faded by sync-tip noise.
At 7.68 MS/s a click cannot be told from colour (3.58 MHz is nearly every other sample), so click repair needs the full rate.

Order that follows: (1) full-rate samples from the radio (15.36 MS/s, or I/Q) — is there processor and USB room on the radio's
A7; (2) are the other receive chains' buffers readable like chain 0 (read-only look), then combine as on the G3; (3) the G3
decoder's repair/trust/conceal steps; (4) the C5 line-clock fit and chroma smoothing where the G3 decoder lacks them.

## 2026-12-22 (07:45) — a second receiver's samples can be read

The radio firmware (81.97, read on the Mac) holds a table of buffer areas three times; around ours it reads
`... fad40000 fad40000 fad9a000 fadf4000 fae46800 ...`. Read-only words from the radio, radio up and tuned, DJI's menus on:
`0xFAD40000` changes on every read (chain 0), `0xFAD9A000` changes on every read and looks like small I/Q pairs,
`0xFADF4000` changes slowly, the half-way addresses (`+0x2D000`) never change.
`pigeon/src/pigeon_snap.c` (read only) sent 200 snapshots of the same 4096-sample stretch of all three, VTX on R6 nearby
(kept on the Mac: goggles-backups/g2-snap-two-buffers-20261222):
- buffer 0 and buffer at `0xFAD9A000`: both FM (step spread 0.22 of pi); on clean pieces their complex correlation is 0.90,
  at lag 0 (349 pieces), -1 (80) or +1 (40) samples; the phase between them holds within 0.34 rad; levels about equal on
  those pieces (chain 0 after the firmware's in-place gain step, the second one without).
- the second buffer is SILENT in a third of the pieces (548 of 1600): that receiver is not on all the time.
- `0xFADF4000`: full-scale, not FM, no correlation with either: not a receiver of this signal.
- a crude equal-weight sum was no cleaner than chain 0 alone on this strong signal (envelope spread 0.179 against 0.174):
  no gain shown yet. To do: why the second receiver pauses and the one-sample slips, then the G3's weighted sum
  (goggles/daemon/live_mrc4.h) on a weak signal.
Also: the link radio-goggles is USB 3 (5000 Mb/s). `pigeon_adb` commands fail while the live receiver runs; with only the
radio up (`naco_g2.sh radio-up`) they work.

## 2026-12-22 (08:00) — both receivers stay on once settled; with the VTX nearby both are CLIPPED

- 400 snapshots taken 30 s after tuning (radio only, VTX on R6 nearby): the second receiver was silent in 0 % (34 % in the run
  taken 1-6 s after tuning). Both step through three levels in about 0.48 s (high / low / medium): DJI's gain cycle.
- `pigeon/src/pigeon_burst.c` (read only): 230 halves of raw IQ16 from both buffers, copied as each half completes; 108 in a
  row without a gap (162 ms). The radio has ONE processor and 124 MB free; copying both halves takes up to 1.7 ms of the
  1.5 ms a half lasts, so a continuous two-receiver stream needs a cheaper copy than this.
- The buffers hold 13-bit samples: both stop at exactly +-4095. With the transmitter on the desk next to the goggles,
  12 % of chain 0's samples and 27 % of the second receiver's sit on those limits (in single halves up to 26 % and 35 %).
  Chain 0's FM has 4..10 times as many spikes as the second receiver's; a plain sum of the two demodulators' products had
  fewer than either. On this overdriven capture no way of combining lowered the noise floor (+0.3 dB for the product sum,
  +1.0 dB for a phase-aligned sum; the second receiver alone is 3..4 dB worse than chain 0).
- The receivers line up at lag 0 (100 halves) or 1 sample (8).
So a transmitter close by is NOT a clean test signal on the G2: the receivers are overdriven for part of every gain cycle. The
G3 notes found the same there ("the radio's own gain/search cycle overdrove the ADC, about 20 dB noisier", cured by a fixed
gain), and the C5 receiver's colour moire came from clipping too. To do: the same capture with the transmitter far away or
on low power (is the clipping gone, does combining then help); find the gain state the cycle steps through.
Data: goggles-backups/g2-snap-two-buffers-20261222 (burst_r6_near.bin, snap_settled.bin, the scripts).

## 2026-12-22 (08:07) — walk recording: the worst defect is lost pieces, not signal

User walked with the goggles, GVR on (kept on the Mac: goggles-backups/g2-walk-20261222: DJI_0893/0894.MP4, live.log).
219 s, 119 of them with a picture. In those the receiver lost 3.5 % of the 1.5 ms pieces from the radio (1.5..6 % per second),
the same near the transmitter (noise 0.6 IRE) as far away: it does not depend on the signal. This morning's sessions lost
about 1.5 %, last night's offline recording 4.3 %; why it differs from start to start is not known.
In the recording every such hole shows: a band of about 24 lines torn, shifted sideways, or with a black block, 20 times a
second. Also seen: fine diagonal colour pattern over flat areas at middling signal; snow when weak, as expected.
Next: (1) what becomes of a hole in the decoder (reproducible offline: the still recording has 4.3 % holes) so a hole costs a
stale band at most, never a shifted or black one; (2) why the sender on the radio's one processor loses pieces (its own log
/tmp/iqd.log cannot be read while the receiver runs); then gain/clipping and the second receiver.

## 2026-12-22 (08:15) — the picture noise pulses with DJI's gain cycle; what a torn band is

- Roughness of each picture over time, both in the walk recording (DJI_0893, 10..26 s, camera at rest) and in a real-time
  replay of last night's still recording: a strict 0.5 s rhythm (15 recorded frames / 30 fields), about a third of it clean and
  the rest visibly noisier (in the replay about 10 fields in 30 are rough, some of them pure noise). That is the radio's
  three-step gain cycle (0.48 s, seen in the raw snapshots). The once-a-second "noise=" figure is taken from one field and
  does not show it. The G3 had the same and was cured by holding the gain (docs/NACO-TECHNICAL-NOTES.md).
- A torn band (walk recording, 17 of 121 frames in a 4 s stretch) shows the sync pulse and colour burst inside the picture,
  stretched over the full width: after a hole the decoder draws lines with the wrong line phase until it locks again. The
  hole is placed as "2.0 ms after the record that carries the mark" (g2_live.c take()); when the true stop differs, the phase
  is off. Cure to try: after a hole draw nothing until a sync pulse has been found again (the band stays as it was).
Order now: (1) hold the gain (needs the radio's gain state found, and a change to what is loaded into the radio: to be shown
to the user first); (2) no drawing after a hole until sync is found; (3) second receiver.
- `g2_live --hold N` (off by default, UNTESTED): a strip without sync in a picture that has sync keeps its old band. On the
  still recording (fast replay) it held 4..47 strips a second but the count of damaged pictures hardly moved (62 % -> 57 %):
  that recording is ruled by the gain-cycle noise, so it cannot judge tears. Needs a capture with the transmitter metres away.

## 2026-12-22 (08:18) — the clipping does not go away with distance: it is the gain cycle

Same burst capture with the transmitter a few metres away (burst_r6_metres.bin, analysis clip.py, both in goggles-backups):
in the high step of the gain cycle chain 0 still has 26 % of its samples on +-4095 and the second receiver 23 % (worst single
piece 37 %); in the middle step 8 % / 7 %; in the low step none, but there the second receiver is as good as off (level 24
against 1104). So the radio's cycle raises the gain until it clips whatever the distance: moving the transmitter away is not
a cure, holding the gain at a step that does not clip is. Chain 0's noise floor is best in the middle step (0.095 rad) and
worst in the high one (0.127).

## 2026-12-22 (Opus, offline) — the gain machine is in the X164 DSP; no static firmware fix; G3 auto-gain can't be switched on

Searched the stock decrypted radio image (cp_m1_plain.img). Every gain/AGC/search string sits in the X164 DSP chunk
(file offset > the RTOS chunk end 0x38A1D4): "agc can't get fine" 0x470dc4, "agc index out of range" 0x471780,
"DjiL1cRxdfeSchedule" 0x4721f8, "Node dtected AGC error current/new" 0x472710, "scan_mode not support" 0x472874,
"DEBUG MGAP AGC" 0x474d88. The RTOS chunk (offset < 0x38A1D4) has NO gain/agc/lna/rssi string at all — only
"wNeedGoSearchFlag" (a flag it sets for the DSP). So the 3-phase gain cycle is driven inside the X164 DSP, exactly the
part OpenDJI found unreachable for a static patch (custom ISA, efuse-verified container; it cannot be repacked).

Consequences:
- There is no gain register to patch in the image we load, and no RTOS gain-setter to call. A HaloOS/OpenDJI-style
  static "search-hold" is NOT available on the G2 the way it was on the G3.
- The G3 auto-gain (goggles/daemon/live_gain.h) cannot simply be turned on here: it needs (a) a radio command to SET
  the gain (G3 had CMD_SET_RX_GAIN for its own, different, radio chip; the G2's ZV900 has none we can reach) and (b) a
  per-sample level, which the G2 path throws away (the radio sends only FM phase).

The only path left to actually HOLD the gain is a RUNTIME write into X164 memory through the RTOS bridge the notes
already found (P_DIAG_HLC_ACCESS_MEMORY_REQ mode 1, or SDR_AP_CMD_SDR_DEBUG_WRITE set 3 id 0x07). That is: device-only,
needs experimentation (find the live gain word by differential scan across the cycle), is a write to the radio (brick-class,
must be shown and approved and value-guarded), and may still fail if the word is write-protected. Deferred, not attempted.

Lower-risk software levers (no X164 needed), for comparison:
- The decoder already runs the G3's spike repair (g3_declick=1) and concealment (live_conceal/live_fill/live_lost,
  line-trust). On the still recording declick on vs off is 62% vs 62% damaged pictures: on STRONG signal the damage is
  the whole-phase gain-cycle noise, which no click repair can touch. (`g2_live --no-declick` added as a measuring switch.)
- A real software mitigation that does NOT need the X164: have the radio sender (our own pigeon_iq_direct.c, which still
  has the raw amplitude) report a per-record clip level, and have the decoder conceal the high-gain CLIPPING-phase bands.
  chain 0 clips only in the high phase (26%); it is clean in the low (0%) and mid (8%) phases. So concealing ~1/3 of the
  time could keep the other 2/3 clean instead of pulsing noise. Costs timing budget in the radio loop (already tight:
  "every tenth half came too late"); to be built with a level field and shown before loading.

## 2026-12-22 (Opus, offline) — two-receiver combine helps ONLY the clipping phase; the radio CPU blocks it

SNR-weighted MRC of the two receivers on burst_r6_metres.bin, per gain phase (floor = FM noise, radians; spikes per half):
  LOW  : chain0 0.114 -> MRC 0.113 | spikes 299 -> 318   (second receiver dead; weighting ignores it, no harm)
  MID  : chain0 0.113 -> MRC 0.112 | spikes 516 -> 466
  HIGH : chain0 0.208 -> MRC 0.140 | spikes 596 -> 219   (chain0 clipped; the second receiver rescues it)
  kept LOW+MID: 0.113 -> 0.113, spikes 377 -> 366 (no change)
So proper MRC does NOT hurt the clean phases and clearly helps the clipping (HIGH) phase. BUT:
- If we CONCEAL the HIGH phase (lever A), the kept phases gain nothing from the second antenna -> D is then near useless.
- The radio has ONE processor and already spends ~1.4 ms of the 1.5 ms half on one receiver (copy 629 + convert 764 us).
  Two receivers (demod both, or copy both then combine) do not fit the real-time budget. So D is CPU-blocked on the radio
  as the code stands; it would need a cheaper radio-side combine (fuse a weighted complex sum into the copy, before the one
  FM demod) and even then the double copy is ~1.26 ms + 0.76 ms convert ~ over budget. Not a quick win.

Revised order: lever A (conceal the clipping phase) is the cheap, feasible win. The HIGH phase is detectable in the
decoder itself from its own FM noise (floor 0.208 vs 0.113, ~2x) WITHOUT the radio reporting anything -- a noise-gated
conceal (extend the --hold band-keep to trigger on high g3_noise_ire, not only on sync loss). Risk to watch: at real range
the whole signal is noisy, so the gate must distinguish the ~160/480 ms periodic cycle from sustained weak signal, or it
will freeze the picture when flying far. Prototype offline on the still recording next.

## 2026-12-22 (Opus, offline) — noise-hold built but the near recording is the wrong test; needs a records capture at range

Built `g2_live --noise-hold N [--noise-margin IRE]` (off by default, UNTESTED): keeps the old band for up to N strips whose
noise is well above a slowly-tracked clean baseline, only while a clean baseline exists (so range does not freeze). On the
still recording (r6_still, taken with the VTX NEAR) it keeps 165..552 strips but the roughness over time does not improve:
the near recording's high-gain phase is TOTALLY clipped -> ~160 ms (~10 fields) of pure noise with NO usable signal and no
recent clean band to hold (see nhcmp.png: the whole field is noise). Holding cannot manufacture content that was never
received. So on a NEAR signal, software concealment of the clipping phase cannot win; only stopping the cycle could.

But at operating distance the burst capture showed the LOW phase is actually clean (floor 0.114) and only the HIGH phase
clips -- so lever A should do much better a few metres away than on this near recording. The missing piece is a FM-records
capture (what g2_live replays) taken with the VTX a few metres away; the burst captures are raw IQ, not records. To test
lever A properly: record pigeon_iq_direct output (the fmrec stream) at ~operating distance, then replay with --noise-hold.
If even then the dead phase is pure noise, the honest options are (1) freeze the whole last-good FIELD during the dead phase
(clean ~3 fps stutter instead of noise -- a taste call for the user), or (2) revisit the risky X164 runtime gain hold.

## 2026-12-22 (09:10, offline) — the pattern in the high-gain step, and combining before the demodulator (CORRECTS the entries above)

New recording: goggles-backups/g2-iq-r6-metres-20261222 (30 s of demodulated records, VTX a few metres away, no retune:
centre -1.2 MHz; 455 of 20440 pieces lost). Raw capture: burst_r6_metres.bin. Scripts beside it: declip.py, spec.py, methods.py,
methods2.py, score.py. The raw capture is 0.35 s of ONE scene, played three times and scored on the last pass.

- The noisy third of each cycle (period 29 fields) is a regular wave pattern over an intact picture, not snow.
- WRONG above: "clipping at +-4095 causes it". Rebuilding the clipped samples from the constant FM envelope changed the noise
  floor 0.1963 -> 0.1956 rad, i.e. nothing. The high step adds 4..6 dB of distortion at 2..6 MHz in the demodulated signal and
  up to 9 dB beyond +-4.8 MHz in the radio signal: it arises before the samples reach us. Channel filters and demodulating
  at the full rate did not remove it either.
- WRONG above: "combining helps only the clipping phase, and is CPU-blocked". Decoded to pictures (median second difference
  along a line, rest of the cycle / high-gain step; share of dots):
      receiver 1 (today)        7.0 / 11.0   0.43 %   (colour mostly lost in this capture)
      receiver 2 alone          7.5 /  9.0   0.13 %   (colour kept, although its level in the low steps is only 3..7 counts)
      both, weights per 1024    5.3 /  7.3   0.20 %
      both, weights per half    5.7 /  7.3   0.19 %
      both, high step only      6.3 /  7.0   0.32 %
  Lost colour itself raises the figure (colour left in the brightness), so part of the difference is that.
  "CPU-blocked" was an estimate, never measured: combining comes BEFORE the one demodulation, so only the second read is extra.
  The sender's log shows copy + demodulate = 1013 us of 1500. The read of the second buffer has to be timed on the radio.
- WRONG above: "no gain setter exists". Only strings were searched. Absence of a string is not absence of a function: unknown.
- `--noise-hold` does not work: its noise figure is smoothed, it fires late and freezes bands that already carry the pattern
  (2239 bands held, picture unchanged). It stays off. Not worth tuning before the combining has been tried.
Next: a sender that reads both buffers and combines before demodulating, timed on the radio; fallback: read receiver 2 only or
switch per half (costs no processor time).

## 2026-12-22 (offline, later) — choosing the better receiver per half ("pick"); full combining does not fit

CORRECTION to 09:10: the time for reading a buffer WAS measured (2026-12-21): 629 us, and 1010 us with the conversion. Two full
reads and one conversion are at least 1640 us of the 1500 us a half lasts, before combining. Combining all samples does not fit.
Instead (`pigeon/src/fm_pick.h`, `pigeon_iq_direct SECONDS pick`): the first 1/8 of a half is converted from both receivers, the
rougher result is the noisier one, the rest is read from the better. Expected extra time about 130 us (1/8 of 1010), NOT measured.
Host test with the same code (`tools/fm_pick_test.c`) on the two raw captures (0.35 s each, played three times; score.py):
      VTX beside the goggles: receiver 1  10.0 / 16.0, dots 2.13 % | receiver 2  5.5 / 10.3, 0.43 % | pick  5.0 / 10.3, 0.44 %
      VTX a few metres away:  receiver 1   7.0 / 13.0, dots 0.55 % | receiver 2  7.7 /  9.3, 0.14 % | pick  7.0 /  9.0, 0.42 %
Averaging the figure over 4 halves and asking for 1/8 less noise worked best of six rules (67 changes -> 1 in the near capture).
Colour still comes and goes with pick in the second capture. The naco start does not use it: default is as before.
`pigeon/pick_test.sh` times the three modes on the radio (not run yet). `tools/strip_fill.py`: raw recording -> replayable records.

## 2026-12-22 (offline, last) — lost pieces: the real gap is whole milliseconds; the receiver now measures it

Fields are 262.5 lines apart, so the V-syncs show how much time is really missing. In both recordings the radio stops for WHOLE
milliseconds: 2 (most), 3, also 5, 6 and 8; never the 1.5 ms steps its marks count. Some marks have nothing missing, some stops have
no mark. A wrong length moves the picture up or down (1 ms = 23 rows of 360) until the V-sync has been seen again twice.
`decoder/fm_seam.h`: every whole number of ms moves the line sync by its own amount, so the sync's place before and after each
seam gives the length. Seams hidden by the V-sync are settled at the next readable one. No readable sync: the marks, as before.
V-syncs more than a line off (g2_live --step, same recording every time):
                                       marks, before 12-21   marks (0.2.0)   measured (new, default)
      r6_metres (30 s, few metres)        496 of 2586          112 of 2623       11 of 2636
      r6_still  (VTX beside it)           590 of 3030          138 of 3069       28 of 3090
(V-syncs seen by two overlapping strips count twice.) Cost: 2 us per seam on the Mac, not measured on the goggles.
NOT RUN ON THE GOGGLES. `--marks` gives the old rule. The number of lost pieces itself is unchanged: about 2 % of the time.
Do not compare torn-picture counts between real-time replays: the same settings gave 6.9 % and 24.7 %. The count from pictures
stayed at about 4-6 % with either rule and is too coarse to show this; use `--step` and the V-sync error. `--hold` showed no gain.

## 2026-12-22 18:14 `pick` on the radio: it fits, and receiver 2 was far better here

`pick_test.sh`, R6, one place, 8 s each in this order, transmitter just switched on. Large jumps: samples whose wrapped second difference is over 80 of 256.

| mode | work per half (of 1500 us) | CPU | halves lost | large jumps | roughness |
|---|---|---|---|---|---|
| first receiver (0.2.0) | 1004-1010 us | 76 % | 85 of 5319 | 16.7 % | 40.0 |
| pick | 1151-1155 us | 85 % | 106 of 5319 | 5.1 % | 27.2 |
| second receiver only | 1011-1018 us | 77 % | 97 of 5319 | 5.0 % | 26.9 |

Pictures: first receiver without colour, two of six sampled frames full of snow; the other two in colour, lettering readable. The wave pattern still comes twice a second.
Not shown by this: that pick beats the better single receiver (here it did not), what happens in motion, or whether the extra loss is real (one run each).

The status line's `rough=` figures mislead: the gain cycle is 333 halves (0.4995 s), so a line every 2 s always falls on the same point of it, here
the one where receiver 1 is better. The rx1/rx2 counts cover the whole time.

Version 0.4.0 (installed 18:19, not yet run as a whole when this was written): `pick` by default (file `naco-one-receiver` in the naco folder: first
receiver only) and g2_live with gaps measured from the line sync. The 0.2.0 files are in `naco/was-0.2.0` on the goggles.

## 2026-12-22 evening: what the wave pattern is, and taking it out (`decoder/fm_wave.h`)

From the raw bursts of the morning. In the loud gain step (level pinned near 4600 on both receivers, at any distance) the carrier has copies at -3 x
(0.26 of it), +5 x (0.13) and -7 x (0.07) its frequency; in the quiet steps they are absent (below 0.005). That is I and Q cut off square in a stage
BEFORE the radio's filter. The clipping at +-4095 is a later one and harmless, which is why undoing it did nothing: the morning's "clipping is not the
cause" was about the wrong stage. In the picture: a wave at 4 x the carrier frequency, so it follows brightness, and rainbow where it meets 3.58 MHz.
Undoing it from the bent phase is ambiguous (0.39 rad x 4 > 1). Taking the phase from a 9-sample smoothing works. Unseen halves, loud step,
second receiver near the VTX: roughness 34.0 -> 18.3, wave 14.0 -> 8.5, jumps 11.7 -> 2.8 % (quiet step: 20.0, 7.7, 2.5).
It works from the 8-bit steps alone: no change to the radio program. Whole recordings, jumps: r6_metres (not used for tuning) 3.6 -> 2.5 %, tonight's
pick 5.1 -> 4.1 %, receiver 2 5.0 -> 3.2 %; r6_still (first receiver) hardly changes, its noise is something else. Bands with sync unchanged.
Cost on the goggles: 370 us per 1.5 ms at 800 MHz, one core (measured, stand-alone); same bytes as on the Mac. `--no-wave` turns it off.
Not yet run live.

Speckles along one brightness: the radio blocks DC, and our carrier crosses 0 MHz at mid grey. The level there drops to 0.67 and jumps peak (3-8 % against
under 1 %). Filling the hole (corner about 0.1 MHz) offline cuts the jumps to a half or a third in most sets, but it needs the raw samples, i.e. radio
time, and it drifted on one set. Not built. Other way to try: tune so that 0 MHz falls where the picture seldom is.

## 2026-12-22 18:48 first live run of 0.4.1, and what the grain is

Live, R6, 57 s with a picture (DJI_0896): no waves (user and recording). Fine coloured grain, worst on dark textured areas; OSD letters change shape
from frame to frame (the user is not sure they were better before); the picture still jumps now and then. Log: sync 99-100 %, noise 0.5-1.0,
decoder 65 % at 1200 MHz, never behind, lost 2.9 %. The turn changed 8 times in 50 s (10 in 212 s in the morning; the hand over the camera moves the
VTX's carrier, so this may be real). The sender's log was lost with the radio's reset: naco now keeps it (`iqd.log`).

CORRECTION to the wave note above: replayed side by side, the pictures with and without fm_wave look nearly alike, faint waves in both; frame-to-frame
change of a still scene 7.60 -> 7.59, text pixels 18.1 -> 18.0 (and 12.0 -> 12.1 on r6_metres). It lowers the count of jumps in the samples; what the
eye gains is small. The waves going away live is mostly the second receiver. fm_wave does not hurt text either.

**The grain is the radio's centre gap.** Jumps against the carrier's frequency (raw bursts, both receivers, both gain steps): 2.4-6 % within 0.2 MHz
of 0, under 1 % from 0.8 MHz on; the level there is 0.7. The radio takes slow parts out of I and Q (high pass, corner about 0.16 MHz): where the
picture rests on the grey that lies on 0 MHz, the carrier fades within a few pixels and noise is left. Live, with the auto-centre's aim (+0.3 MHz),
that grey is the middle of the scale: sync tip at about -3.1 MHz, so 0 MHz is 45-58 IRE.

From the G3 (same decoder, identical files): its "travelling noise" fix, taking each block's mean off I and Q, does nothing here (at most 3 %, the
radio has already removed it; `dc.py`). Its lost-lines rule and click repair are already in.

Two ways out, neither run on the goggles:
1. **Put the slow part back on the radio** (`fm_half16f`, sender modes `f`, `2f`, `pickf`): jumps 0.80 -> 0.46 % (quiet step) and 1.43 -> 0.70 %
   (loud) with the second receiver near the VTX, 1.23 -> 0.67 and 1.63 -> 0.75 with the first at a few metres; through the whole decoder, damaged
   pixels at the grey on 0 MHz 7.6 -> 4.1 %, 8.9 -> 5.3, 7.1 -> 3.8, all pixels 10-20 % fewer. Bands with sync fell a little on a 1 s loop (341 ->
   326-335 of 344): watch it live. The loop is 80 instructions for 64: about +95 us a half expected, NOT MEASURED. The old modes give the same bytes.
2. **Tune so that 0 MHz lies between sync tip and blank**, the only level the picture never rests on (centre about +2.1 MHz instead of +0.3; tuning
   goes in 1 MHz steps, so it lands within 0.5). White then sits near +4.2 MHz: whether the radio's filter passes that is not known (flat to +3.6).
   The 85 % at +2.7 MHz of 2026-12-21 was probably the sync tip on the gap, not the filter's edge.

For comparing on the goggles: file `naco-sender-mode` (today, 2, pick, f, 2f, pickf), file `naco-no-wave`; `MODES="..." pick_test.sh` times any of them.

## 2026-12-22 night: whites turning black (the OSD "jumping and blurring")

The user: the OSD jumps and blurs over the picture. In DJI_0896 the letters keep their place (moved in under 1 % of the steady pictures), but on a
bright background their white filling is gone and coloured streaks run sideways from them; a lamp is a solid black blob with black dashes to its
right, and lines near it are displaced.

Cause: **the circle of the half-rate samples is too small for this transmitter.** Sync tip to blank is 72 steps (2.16 MHz) in three captures, so
white (100 IRE) lies 259 steps above the sync tip, and the circle has 256. White comes back in at the sync tip. fm_unwrap.h followed it for 12
samples and then started again from the plain value: black from there on, and a false sync for the decoder. (The 5.3 MHz "sync tip to white" of
2026-12-21 was the brightest thing in that scene, not white.) In the 8 s captures of 18:14, 14 % of bright samples were followed by one below the sync tip.

Fix, decoder only (`fm_unwrap.h`, `fm_turn.h`), replayed on the three 8 s captures (36 pictures each, against the median picture):

| capture | damaged pixels | in whites (208-255) | bright turned black | bands with sync |
|---|---|---|---|---|
| pick, before | 3.25 % | 40.8 % | 0.630 % | 2610/2615 |
| pick, after | 1.91 % | 5.2 % | 0.069 % | 2610/2615 |
| second receiver, before | 2.60 % | 33.3 % | 0.479 % | 2615/2617 |
| second receiver, after | 1.56 % | 3.7 % | 0.048 % | 2611/2617 |
| first receiver (weak), before | 11.69 % | 44.0 % | 0.860 % | 2614/2623 |
| first receiver (weak), after | 10.54 % | 12.5 % | 0.279 % | 2612/2623 |

OSD text against its own median: name 0.91 -> 0.94 and voltage 0.90 -> 0.97 (pick), 0.84 -> 0.95 (metres). Dark pixels turned bright rise from 0.007
to 0.025 % (the sync tip is nearer the bottom). Not run on the goggles; the one-by-one path runs more often in bright scenes, its time there is not measured.
Still open: the tuning. Live the auto-centre puts the sync tip near -3.2 MHz and white near +4.5 MHz at the radio; a signal 7.6 MHz wide would
sit better about 0.7 MHz lower. Whether the radio's filter hurts white up there can only be seen live.

## 2026-12-22 23:07-23:23 live with 0.5.1: whites fixed, colour lost in the gain rhythm, and why (tuning)

DJI_0897 (pick) and DJI_0898 (second receiver only): lamp, ceiling and OSD letters whole. But 30 % of the pictures have no colour and more speckles, 4 of
every 15 recorded pictures = the radio's gain cycle (0.4995 s). Not in DJI_0896 or 0893. Same with the second receiver alone, so not the choice of receiver.

Three 8 s captures the same minute, second receiver, radio pair 2656 / 2657 / 2658 (`goggles-backups/g2-tune-20261222`; naco's "nf 2657" is pair 2656):

| pair | sync tip at | centre (fm_centre) | fields without colour | bands with sync | lost |
|---|---|---|---|---|---|
| 2656 (the live runs) | -2.1 MHz | +0.75 MHz | 33 of 120, 8-9 in a row every 25 | 2606/2620 | 95 |
| 2657 | -3.1 MHz | -0.27 MHz | 0 | 2608/2615 | 117 |
| 2658 | -4.1 MHz | -1.23 MHz | 0 | 2583/2607 | 163 |

The same with the 0.4.1 and the 0.5.1 receiver: it is the tuning. The transmitter now sits 1.2 MHz higher than at 18:48 (centre -0.33 then, clean); the
auto-centre only moved from 1.5 MHz off its aim of +0.3. Now: aim -0.3 MHz, retune from 0.6 MHz off (`fm_centre.h`; `live_centre.h` only lets it set
AC_FINE_KHZ). Host check of the decision only; not run on the goggles. Why colour dies there is not known (blank, where the burst sits, is then 0.8 MHz
from the radio's centre gap; a guess).

Also seen:
- The transmitter's swing is not constant: sync tip to blank 44 steps (1.3 MHz) in these captures, 72 at 18:14. Its battery read 4.13 V then, 3.8-3.9 V
  now. So "259 steps to white" was the fresh-battery case; fm_unwrap.h's sync limit (tip + 30) still lies below blank at 44.
- pick costs signal: the radio lost 3.4 % of the halves with pick (44-50 of 1330), 1.0-1.4 % with one receiver (12-19), same place, minutes apart.
- After the exit that restarts DJI's media server (a recording was made), the next two starts had a black screen: `VIDEO0 plane: -1001` after 10 s of
  trying, naco stopped itself. A power cycle cured it. File `naco-no-album` skips that restart; cause not found.
- naco's stop takes 36 s (13 s of it before "speed: 800000 again").

## 2026-12-22 23:47-23:53 live with 0.5.2: colour stays, the half-second pulse does not go away

- **Auto-centre works live** (DJI_0899, second receiver; DJI_0900, pick): it found the video at +720 and +780 kHz, moved one step (nf 2657 -> 2658), and
  the centre then read -330. Colourless pictures 30 % -> none while the first transmitter had a good signal.
- **A pulse is left**: about 5 of 15 recorded pictures pale, with waves and coloured speckles on edges. It is the overloaded gain step. Size of the
  half-second part of the fine noise: 1.7 (0899, second receiver), 0.85 (0900, pick, another quad, so not a clean comparison), 0.5 (0896), 0.9-1.4
  (0893), up to 4 (0894, walking). It is in EVERY recording. pick does not remove it: both receivers step together.
- **What fm_wave leaves** (tuned capture nf2657, size of the 4x wobble in stretches of 64 samples, by carrier frequency): 0.17-0.33 rad as received,
  0.07-0.11 after it, 0.01-0.04 in the quiet step. Through the decoder, fine noise in the overloaded step 8.1 without it, 6.3 with it, 3.4 in the clean
  step. A second pass gives 6.1 for twice the time, a higher limit (1.4 -> 2.2) nothing: neither taken over.
- Starting again without a power cycle after a recording worked with `naco-no-album` set (0899, then 0900, same boot). One case; supports the media
  server restart as the cause of the black screen.
- Holding the gain: no address of a gain setting is known. Nothing to write; a guess is ruled out.

## 2026-12-23 00:08-00:11 same quad, pick against the second receiver; and why colour drops (the 4x wobble on the burst)

Same place, fresh battery (OSD 4.13 V), goggles and camera at rest, 0.5.2, centre -120..-150 kHz (no retune). `goggles-backups/g2-ab-20261223`.

| | pick (DJI_0901) | second receiver (DJI_0902) |
|---|---|---|
| radio: halves lost | 3.07 % | 1.34 % |
| radio: time to convert a half | 1143 us | 1006 us |
| receiver: pieces lost / bands with sync | 2.90 % / 99.92 % | 1.14 % / 99.99 % |
| pictures without colour | 17 % | 30 % |
| fine noise, clean / overloaded phase | 4.95 / 5.99 | 4.89 / 6.16 |
| pick's choice | first 29 %, second 71 % | - |

Colour came back as a problem although the centre was near its aim: 97-98 % of the colourless pictures lie in the overloaded phase.

**Why.** In the overloaded step the phase wobbles at 4 x the carrier frequency (fm_wave.h), for carriers within 1.9 MHz of the radio's centre. The colour
burst rides on blank. With blank at -0.81 MHz the wobble is at 3.24 MHz, on the colour carrier (3.58): the burst is spoilt, the decoder drops colour.
Blank at 0.75..1.18 MHz either side is the bad stretch (3.58 and 7.68 - 3.58 = 4.1, +-0.6, over 4). Every recording and capture fits:

| | blank at | colour |
|---|---|---|
| capture pair 2656 (battery low) | -0.78 MHz | lost in 33 of 120 fields |
| DJI_0897 / 0898 | about -0.7 | lost in 30 % |
| DJI_0901 / 0902 | -0.81 | lost in 17 / 30 % |
| capture pair 2657 | -1.79 | never |
| DJI_0899 (after the retune) | -1.88 | never |
| captures of 18:14 | -2.14 | never (0 of 200) |
| capture pair 2658 | -2.75 | never |

The middle of the video does not show it: blank lies 44 steps above the sync tip with a tired transmitter battery and 72 with a fresh one, 0.85 MHz
apart. So 0.5.2's aim was right only for the tired battery. **0.5.3** (not installed, not run on the goggles): fm_turn.h finds blank (the first heap
above the tip; within 60 kHz over each capture), fm_centre.h aims it at -1.9 MHz, the middle of the free stretch 1.2..2.6, retune from 0.6 MHz off.
On the captures it would move 2656 and 2658 by one step and leave the rest. With a fresh battery the sync tip then lies at -4.06 MHz, past the
samples' +-3.84: fm_turn turns that back, but what the radio's filter does to it there has to be seen live (pair 2658: 2583 of 2607 bands in sync).

## 2026-12-23 night: 0.5.3 live, and why the overloaded third of the cycle is pale

**0.5.3 live** (DJI_0903, R6, fresh battery, second receiver only): blank read at -1440 kHz, one retune (trim 1 MHz), then blank -2130..-2160 kHz and
sync 327/328 bands. No picture lost its colour (0 of 600; 17-30 % before). The half-second pulse is unchanged: about 34 % of pictures are pale
(mean colour 20 -> 14), with waves and speckles.

**The paleness is the price of fm_wave.h, not the decoder's colour fade.** Capture pair 2657, still scene, overloaded pictures against the clean
ones (true colour = the part of the chroma that agrees with the clean picture):

| | true colour kept | false colour | chroma error | fine luma noise |
|---|---|---|---|---|
| no wave filter | 66 % | 8.1 | 18.4 | 8.2 |
| fm_wave (0.4.1..0.5.3) | 26 % | 4.6 | 12.7 | 6.4 |

Ruled out: the colour fade (stays 1.0, burst amplitude steady 5.1-5.4); 8-bit halving in fm_unwrap (full precision: no change); the wave lying on
the colour carrier at one brightness (leaving 0.78-1.14 MHz out of the measurement: 26 -> 29 %; the loss is at every brightness); the limit of the
correction (lower limits only trade colour for waves: 1.0 -> 28 %, 0.7 -> 38 %, 0.4 -> 51 %). An artificial wave from fm_wave's own table added to
clean signal is taken out with 95 % of the colour kept: the filter is sound when the wave keeps one angle.

On the real overload it does not: the fitted angle moves 107 degrees (median) over 8 stretches of 64 samples, against 32 for the artificial wave,
so the fit follows whatever lies there, colour included; a fit over a whole 1.5 ms piece does nothing at all (64 % colour, waves as without).
Guess (REFUTED below): the wave is a fixed function of the ABSOLUTE phase of I/Q, and pigeon_iq_direct sends rounded phase
steps (angle of each sample against the one before), whose sum drifts.

**Lead, offline only so far:** send the difference of rounded absolute angles instead (same cost on the radio: one angle per sample, no product;
quantising noise moves towards high frequencies). Raw capture burst_r6_near.bin, second receiver, rebuilt both ways: with absolute angles a single
fit per 1.5 ms piece removes the wave as well as today's short fit (chroma error 8.98 against 9.33, fine noise 4.10 against 4.20; no filter 17.96
and 7.00). That capture's tuning does not show the colour loss (73 % kept either way), so the gain in colour is NOT shown yet: it needs a raw
two-receiver capture at today's tuning (blank near -2.1 MHz), then a new sender, which needs the user's OK and a timing test.

## 2026-12-24: the absolute-phase lead is refuted; the pale phase stays

Three raw two-receiver captures at the live tuning (goggles-backups/g2-burst-20261224, pair 2657, blank -2160 kHz, R6, fresh battery, 1 m).
Second receiver rebuilt as today's phase steps (A) and as differences of rounded absolute angles (B), overloaded pictures against clean ones:

| | true colour kept | false colour | chroma error | fine luma noise |
|---|---|---|---|---|
| A, no wave filter | 82 % | 12.4 | 15.6 | 7.4 |
| A, fm_wave (today) | 42 % | 8.0 | 12.5 | 5.1 |
| B, fm_wave | 40 % | 8.0 | 12.6 | 5.1 |
| B, one fit per 1.5 ms piece | 41 % | 7.9 | 12.4 | 5.1 |

With absolute angles one fit per piece does work (with today's steps it does nothing), but the colour is lost just the same: the loss does not
come from the fit following the colour. Burst amplitude (3.7-3.8) and the colour fade (1.0) are the same with and without the filter. So taking
the modelled wave out takes that colour out; why is not understood. A new sender is NOT worth it for this.

Also tried and dropped: more colour gain where the filter works (x2: true colour 68 %, but false colour 8.0 -> 13.1 and chroma error
12.5 -> 17.1: coloured noise instead of a pale picture).

Levels per 1.5 ms piece in these captures (rms of I+jQ; samples at +-4095): both receivers are in the overloaded step together (28 % of the
pieces, 25 % of samples at the limit; the limit itself is harmless, see 2026-12-22). Outside it the first receiver stays at 500..2900, while the
SECOND drops to about 45 for a quarter of the time (near: 45; metres away: 3..8). With the second receiver alone a quarter of the time has next
to no signal once the transmitter is not close: pick mode covers that step with the first receiver (it used the first for 29 % of the time).

## 2026-12-24 (07:00): carried through the house in pick mode, 0.5.3: colour is still cut in the overloaded step

DJI_0904 (goggles-backups/g2-range-20261224; R6, 3.73 V, quad carried from room to room, pick mode). Whole pictures are black and white, 4-5 of
every 15, in the half-second rhythm, with blank at -2.0..-2.1 MHz: so the band rule of 2026-12-23 (blank 0.75..1.18 MHz off centre) is not the
whole story, and 0.5.3 has not cured the colour drop-outs; last night's 0 of 600 was one near-field case. Blank also moves with the scene
(-1.2..-3.0 MHz within the minute, two retunes): the transmitter is AC coupled, a bright scene pushes blank down.

What the cut is (capture pair 2656, the one that loses colour): in that step the burst comes out at about a fifth of its size (1.4-1.6 against
7.1) and turned by a steady 26 degrees (spread 13) against the reference held from the good lines; under 3 the decoder shows no colour. The
colour crystal runs 22-27 Hz off the sample clock and wanders: predicting it 0.17 s ahead is off by 3..46 degrees (pair 2656) or 41..76 (2657),
so a free-running reference alone is not good enough; the burst is not tied to the line timing either.

Tried, NOT adopted: "burst hold" (weak burst keeps the usual size and its own phase less the turn measured where the weak stretch begins;
patch beside the recording, burst_hold_patch.py). No black-and-white pictures left, but those pictures carry 39 % of the true colour with a hue
error of -14..69 degrees and coloured noise (burst_hold_sheet.png). Whether that looks better than black and white has to be judged live.

## 2026-12-24: the receive gain list is FOUND (X164 0xA68FC); a flat-gain image is built, NOT run yet

Corrects "no gain address is known". Offline, from the unpacked cp.img (same bytes in all three firmware builds here):
- X164 file offset 0xA68FC and 0xA6A0A: two lists of 45 rows of (int16 level dB, u16 front-end step 0..4, u16 fine gain), level -80..+8 in steps of
  2. The first 17 rows count fine gain 0x16 down to 0x06: exactly the G3's 5.8 GHz receive gain list (OpenDJI: 17 words 0x16..0x06, stock 0x16;
  there, rewriting that list holds the gain). The same part has the messages "agc index out of range", "RF module rx template type error", "spi cmd
  num overflow". That this list drives the search's gain is a strong inference, not yet shown on the radio.
- The cycle is three fixed steps. Second receiver, raw captures: 33 dB, 62 dB, over 73 dB (at the limit); 28.5 dB between the first two = 14 rows.
- The running DSP cannot be written from our hook (private memory, 2026-12-21), but the list can be changed in the image before the radio starts,
  the way naco already loads its own image: volatile, stock again after the next radio restart.
- `bake_m1_8197.py --flat-gain -50`: every row gets the stock row for -50 dB (step 0, fine 7), a setting DJI uses itself. Against naco's image only
  those lists (136 bytes) and the container's checksums differ; without the option the builder reproduces naco's cp image byte for byte.
- `pigeon/gain_test.sh` loads it once, records raw captures and gives the radio back; `tools/gain_steps.py` prints the levels. Open: earlier changes to
  X164 channel tables in the image had no effect, so this list may turn out not to be the one used; -50 is a guess for the middle step; one fixed
  gain trades range against overload, so a second value for far flying may be needed.

## 2026-12-24 (07:20): flat-gain image run on the radio: NO effect

`gain_test.sh` with g2gain50-images-81097-20261224 (both lists at 0xA68FC / 0xA6A0A flat at step 0, fine 7), pair 2657, R6 near, four raw captures
(goggles-backups/g2-gain50-20261224; the transmitter came on during the first). The radio started and tuned, and gave back to DJI at the end.
The second receiver still steps 33 / 62-64 / 73 dB with 24 % of samples at the limit in the top step, the first 60-65 / 73 dB: as with the stock
lists. So these two lists are not what sets the gain in the search (or are overridden). Not yet looked at: the two lists of 8-byte rows just before
them (0xA652C and 0xA6724, levels -46..+3 with three columns).

## 2026-12-24: all four RX gain tables in one test image (built, NOT run)

The two 6-byte lists at 0xA68FC/0xA6A0A had no effect. Beside them are two finer, strictly monotonic gain ladders of 8-byte rows
(level dB and three gain columns): A 0xA652C and B 0xA6724, 59 rows each, -46..+12 dB. A is cut by a 32-byte load block header at 0xA6580, left as
it is (the first build of this image covered only 35 of its rows; replaced before it was run). Which of the two is used, if any, is not known. `flat_gain` in bake_m1_8197.py now
flattens all four (coarse lists + both ladders); level column untouched, no-option build still byte-identical to naco's image. Image
g2gainall20-images-81097-20261224 holds every row at the stock gain of its -20 dB row (a guess; the lists may count level differently). The gain-table edit is before boot, volatile, stock after the next
radio restart -- the running DSP is never written. Test with gain_test.sh; gain_steps.py should show the three steps collapse to one level.

## 2026-12-24 (07:28): all four gain tables flat: NO effect either

`gain_test.sh` with g2gainall20-images-81097-20261224, pair 2657, R6 near, transmitter on throughout, four captures (goggles-backups/g2-gainall20-20261224).
Second receiver 32-34 / 61-63 / 73 dB, first 61-66 / 73 dB, about 25 % of samples at the limit in the top step: the same three steps as with the stock
tables. Radio started, tuned and went back to DJI normally.
Two readings, not told apart yet: (a) the search takes its three gains from somewhere else, not from these tables; (b) edits to the X164 part of the
image do not reach the running DSP at all. NO edit to that part has ever shown an effect here (channel tables 2026-12-20, these two images), so (b) must
be settled first, or further "no effect" results say nothing.

## 2026-12-24: where the X164 image is loaded (offline); corrects "each DSP runs from private memory"

cp_X164.bin is a chain of blocks with 32-byte headers (type 1 code / 2 data, size, address): `tools/x164_map.py`. Code 0x0..0x3F940 (inside the DSP),
0x11400000..0x114547A0, 0x12800000..; data 0x0..0xE2C0 (inside), 0x11604E40..0x11644E80, 0x116D3200..0x116DB000, 0xFAC62000..0xFAC67FC0. So most of it runs
from shared memory; only the low parts are private, and 0x12804000 is the load copy. The four gain tables lie at 0x11608DEC, 0x11608FC4, 0x1160919C and
0x116092AA; the frequency table is private (0x44B0). Next check, read only, NOT run yet: `RD=pigeon_rd gain_test.sh` prints the tables from memory after the
edited image has started, `tools/x164_check.py` says whether they are the edited or the stock ones.

## 2026-12-24 (08:10): edits to the X164 image DO reach its memory; the four gain tables are not what the search uses

Read-only check (`RD=pigeon_rd gain_test.sh`, image g2gainall20): with the edited image started, 0x11608DEC..0x116093FF read from the radio's Linux is the
edited image byte for byte (0 of 1556 bytes differ; 419 against stock). The read worked without trouble; the radio went back to DJI normally. No signal captures in this
run; the captures of 07:28 with the same image showed the three steps unchanged. So reading (b) of that entry is out for this memory, and (a) stands: the
search takes its three gains from elsewhere. Read once, before tuning: a later rewrite is not excluded, but nothing points to one.
New way in: the DSP's data in shared memory (0x11604E40..0x11644E80, 0x116D3200..0x116DB000) can be read while it runs. The 2026-12-21 sampler only
covered RTOS memory, so a word that follows the gain step may still be found there.

## 2026-12-24 (08:14): the DSP's loaded data in shared memory does not hold the gain step

Three read-only runs of `pigeon_dspwatch` (goggles-backups/g2-dspwatch-20261224, naco's usual image, R6 near): 140 snapshots 30 ms apart = 4.2 s and 8-9 visits
of each step per run, over 0x11604E40..0x11644E80 and 0x116D3200..0x116DB000. 281 of 147232 words change, the same ones in all runs; none follows the step
(dsp_follow.py: 0). The closest links are 0.4 of 1.58 bits. Nearly all lie in 0x1163AD00..0x1163D6FE and take 17-18 values in 4.2 s, about one per
250 ms: they look like measurement results, not a setting (inference). 0x11644DEA counts up.
NOT read yet: the 569 KB between the two areas (0x11644E80..0x116D3200; no image block loads there, probably working data), and the private memory
(0x0..0xE2C0 and up), which cannot be read from here. `pigeon_dspwatch 72g` covers the gap; not run yet.

## 2026-12-24 (08:19): nothing changes at all between the DSP's data areas

Three read-only runs of `pigeon_dspwatch 72g` (goggles-backups/g2-dspgap-20261224, naco's usual image, R6 near) over 0x11644E80..0x116D3200: 72 snapshots,
2.1 s and 4-5 visits of each step per run. 0 of 291264 words change. So this stretch is not live working data in this state, and the gain step
does not show in any shared memory of the DSP read so far. What is left for the setting: the DSP's private memory (not readable from here) or its code.
Not looked at yet: whether the RTOS hands the three gains over in the search request it sends to the DSP (P_HLC_L1C_CELL_SEARCH_REQ); that side can be
disassembled.

## 2026-12-24: RTOS -> DSP requests looked at offline: no answer on the gain

RTOS (cp_RTOS.bin, base 0x10020000): requests to the DSP are built with `0x10254F38(1, length, id)` and sent with `0x10082D68`; about 40 builders at
0x1019CC48..0x1019F44C (dji_hlc_x1643_intf.c). The search request is most likely id 14, 68 bytes, builder 0x1019D0F4 (a bitmap at +40/+44 defaulting
to 15; the DSP's checks name "scan_mode" and "bch ssid bitmap" for P_HLC_L1C_CELL_SEARCH_REQ; inference, no names on the RTOS side): about 20 fields copied
from a caller's struct, none recognisable as a gain without live values. Id 1 (236 bytes, 0x1019EBB8) is the configuration.
DSP text: "Node dtected AGC error current/new", "agc index out of range", "DEBUG MGAP AGC": the search has its own gain control in the DSP.
No three constants spaced like the steps (+29, +11 dB) in any DSP data block, as 8-, 16- or 32-bit values; the near hits are other things
(lists of five odd numbers at 0x116D7600, a table of sizes at 0xFAC66590).
Open, read only: values of the id-14 request while searching, and whether any RTOS memory follows the step (2026-12-21 covered only 72 KB of it).

## 2026-12-23 (08:55): no RTOS memory follows the gain step either; and 5905 MHz (E6) received

`pigeon_rtoswatch` (read only, naco's usual image, transmitter without OSD on E6 5905, pair 2719), report goggles-backups/g2-rtoswatch2-20261224/partial.log:
0x10380000..0x11400000 (16.5 MB, all RTOS data after its code) in 512 KB pieces, about 215 copies and 10-11 visits of each step per piece. 0 words hold one
value per step. The last piece (0x11380000) lost its middle step in this run; the run before had 87 copies and 10-11 visits there, also 0. That first run,
in 2 MB pieces, was too slow for the rest. Limits: 32-bit words, strict rule; a value present for only part of a step, or a request already consumed, would be missed.
With the DSP's shared memory (08:14, 08:19) this makes it likely that the steps are decided inside the DSP (private memory or code). Not proven.
Raw captures on E6 (g2-e6-5905-20261224): second receiver 47-48 / 60-62 / 73 dB, top step 23 % at the limit: the cycle does not depend on the channel.
(The entries above headed 2026-12-24 were made on 2026-12-23.)

## 2026-12-23: 0.5.4 (built, NOT installed): colour hold, both reception bars, sync tip of a wide signal

Offline only, on raw two-receiver captures turned into records (grain/absgen.py), replayed with `g2_live --step` on the Mac.
- **Colour hold** (`decoder/g3_live.h`, `g3_chold`, `--no-chold`, switch file `naco-no-chold`): the receiver marks the records of the overloaded
  gain step by fm_wave's own count (180 of 180 stretches corrected there, at most 141 elsewhere; rule: 160, or 120 right after one), the
  decoder gives those lines, and lines whose colour is cut, the colour their picture line had when it was last good (at most 0.3 s old).
  Still scene, pale fields / true colour in them: R6 (g2-burst-20261224) 14 of 56 -> 0, 37 % -> 79 %; E6 (g2-e6-5905-20261224, no OSD)
  19 of 157 -> 4 (the 4 are joins of the looped capture), 49 % -> 77 %. Good fields unchanged. Decoder time unchanged within the measurement.
  NOT measured: moving scenes (old colour stays up to 0.17 s on what moves; a simulation on the recordings DJI_0904/0905 looked acceptable),
  and the luma wave and noise of that step, which stay.
- **Sync tip of a wide signal** (`fm_turn.h`): the E6 transmitter's blank sits 78 steps (2.3 MHz) above its sync tip; the finder wanted
  black within 34..64 steps and found no tip in the raw captures (dark picture, 918 of 1040 bands). Window now 34..90: 1025 of 1037; five
  older record sets give the same turn and sync counts as before. Live the same transmitter had been found (73 steps): it was at the edge.
- **Two bars**: the sender marks each record with the receiver it came from (top bits of `late`; needs the NEW sender on the radio, not
  loaded yet), the decoder keeps the sync-tip noise of each receiver's lines apart, and each bar is today's figure from its own lines
  (under 30 lines in a second: empty). Made-up pick records from the E6 captures: -60 / -70; records without the mark: one bar as before.
  Looked at and dropped: the pick roughness (1700 clean, about 2700 noise: no range) and envelope steadiness (0 dB without a signal, 2..25 dB
  with one, follows the picture).
- `tools/build_core_test.sh` does not build on this Mac (NEON headers; the same at the commit before), so that test was NOT run; channels test 806 of 806.

## 2026-12-23: 0.5.4 live (E6 5905, pick), and 0.5.5 (built, NOT installed): the second bar

0.5.4 with its sender ran 104 s (logs and DJI_0907.MP4 in g2-054-20261223). Lost pieces 3.5 % (0.5.3: about 4 %), receiver busy 78 %: the
sender's extra header bits cost nothing. Recording, 30 s, same measure as before: pale bands 21 % (this morning's DJI_0905: 35 %; another
scene, so a hint only). The count of held lines was not in the log; it is now (`held=`).
- **Only one bar showed** (user). Of 49 seconds with a picture both bars had a figure in 23, one in 21, none in 5: the sender stays on one
  receiver for whole seconds, and a receiver that gave no lines had nothing to measure. 0.5.5: the sender also sends the roughness it works
  out for BOTH receivers every half (fm_pick.h; bits 0..19 and 29 of `late`), and a receiver without lines is placed below the other by how
  much rougher it is, down to -95 at the roughness of no signal (`RG_NONE` 2200). Measured with the sender's own code (tools/fm_pick_test.c,
  which now writes the same header): picture 440..680 (R6), 370..770 (E6); no signal 2000..2400. Replays: E6 -65 / -51 (both measured), R6
  -50 / -49 (first estimated), R6 on the first and no signal on the second: -54 / -95. Records of the older senders: as before. The earlier
  note "1700 clean, 2700 noise: no range" was wrong, those were the sums over FP_AVG halves.
- **Sync lost twice** (64..67 s and 78..80 s): the tip finder jumped between two places 2.1 MHz apart (turn 1470 and -600), about the
  distance from this transmitter's tip to its blank. This morning's 0.5.3 session with the same transmitter shows the same (35 jumps in
  231 s), so it is not from the wider window of 0.5.4. NOT solved; the next thing to look at. It needs records from a live session.
- **Two starts at once leave the radio in its loader** ("radio: not back (power cycle)"): the start watcher after a boot is
  /cache/naco/naco_keywatch_g2, and `naco_g2.sh arm` beside it started a second one. Look for `naco_keywatch_g2` before arming anything.

## 2026-12-23: 0.5.5 live, and 0.5.6 (built, NOT installed): the colour hold lets go of what moves

0.5.5 ran 86 s on E6 5905 (g2-055-20261223, DJI_0908.MP4): both bars a figure in every second with a picture (-46..-57), sync 26832 of
26842 bands, no jump of the tip finder this time, lost 3.5 %, 4000..5700 lines a second given held colour, decoder 77 %.
- **User: bad in the detail.** In the recording a hand waved in front of the camera is grey for the frames of the overloaded step, and its
  skin colour stays behind on the wall where it was: the hold's old colour, as warned, and worse to look at than the pale flash.
- 0.5.6: the hold also stores the brightness; where 8 pixels in a row are brighter or darker than stored by more than 8 levels of 255
  the held colour fades, by 20 it is gone and the line's own colour shows (`CH_M0`, `CH_M1`). `--chold-far` (tests) holds from a line 60
  rows away, as if everything had moved. Replays (E6 one receiver, colour of the 61 pale fields as a share of normal): hold off 70 %,
  0.5.5 78 %, 0.5.6 76 %, 0.5.6 with --chold-far 71 %. So a still picture keeps most of the hold and a moved one falls back to what it was
  without it. NOT tested: real movement (no records of any), and in flight most of the picture moves, so the pale flash will be back there.

## 2026-12-23: 0.5.6 installed and run live

Started by the user's hold (g2-056b-20261223, DJI_0910.MP4, 40 s of picture): sync full from 7 s to the end of the signal, no jump of the
tip finder, both bars a figure in 42 of 49 seconds (the rest: start and the transmitter going off), lost about 3 %, decoder 78 %.
A hand moved through the picture: no colour left behind on the wall, the hand keeps a (weaker) colour. What is left in the frames of the
overloaded step is in the brightness: black specks, torn edges and short horizontal streaks on moving edges. That is the next quality item.
- **Started from adb the screens stay black** (g2-056-20261223): `naco_g2.sh start` run from an adb shell, even detached with setsid,
  decodes and "draws" (view.log counts fields) but nothing reaches the displays; a start that is not detached dies with the adb command.
  Only the watcher's start (/cache/naco/naco_keywatch_g2, 3 s hold) shows a picture. In that black session the tip finder jumped once
  (620 s, 2 s without sync), so that fault is still there.

## 2026-12-23: the pale colour of the overloaded step comes from our own wave filter (offline; nothing changed in the code)

Looking for the specks and the pale colour of the overloaded step in the raw two-receiver captures.
- **Not plain clipping.** The mid step of g2-e6-5905 multiplied by 4.5 and cut at +-4095 (44 % of the samples at the limit, as in the real
  overloaded step: 44 %, both I and Q 3 %) decodes like the untouched one: FM step error 0.05 rad rms, colour and roughness of the fields
  unchanged. The real step has a flatter envelope (10 % point 3000 against 2300 in the made one): the damage is done before the last
  limit, as fm_wave.h says. Filling the cut samples in (from the envelope, or band-limited, 30 rounds) was tried on the made one: it
  halves an error that does no harm anyway. No use for the sender.
- **fm_wave costs half the colour there.** Overloaded fields, true colour / colour error / fine brightness error (still scene, hold off):
  E6 with the filter 49 % / 10.0 / 4.53, without 77 % / 12.7 / 6.25; R6 37 % / 12.9 / 5.13, without 72 % / 15.9 / 7.30. Other fields the
  same either way. So the filter trades the wave (and its false colour) for the colour; by the error figure it still wins.
- Tried and dropped (both left colour near 50 %): measuring the wave's strength over longer stretches (12, 40, 170 either side instead
  of 3: at 170 colour 57..66 % but the wave is back, fine error 5.5..6.2), and leaving the carrier frequencies where the wave falls on
  the colour carrier (12..20 steps of 60 kHz from the centre) out of the measuring. So it is not the fit mistaking colour for wave.
- Not tried: brightness from the filtered signal and colour from the unfiltered one. `naco-no-wave` on the goggles shows the unfiltered
  picture (colour kept, wave back) for a judgment by eye.

## 2026-12-23: 0.5.7 (built, NOT installed): catching the tip finder's jumps

`g2_live --catch DIR` (switch file `naco-catch`): the last 4000 records (6 s, 46 MB of memory) are kept, and each time the tip finder moves
they are written to DIR/jump-K.bin 2 s later by a child process, at most 4 times a run (the first is the lock at the start, 16 MB; up to
154 MB in all). Mac replay: the file is written and replays (125 fields, sync 704 of 716). NOT run on the goggles: memory and the cost of
the write there are not measured.

## 2026-12-23: the tip finder's jump caught and explained; 0.5.8 (built, NOT installed)

0.5.7 with `naco-catch` ran 66 s on E6 5905 (g2-057-20261223: jump-0..2.bin, 6 s each; the first --catch build ignored SIGCHLD and every
tune timed out, fixed before this run). jump-1.bin replays the fault on the Mac (tools: a look-by-look trace of ft_feed, scratch only).
- **The tip really moves.** In 0.6 s it went from 3.54 MHz to 2.94 and back (raw, before the turn) while the scene went dark: the
  transmitter's carrier follows the picture's mean brightness. The finder follows in steps of 0.3 MHz after 3 looks; that part is fine.
- **The false jump.** With the tip at 2.85 MHz the dark scene's black level, 5.3 MHz higher and so round the circle at -2.46 MHz, looked
  like a tip with a better score (67 % against 43 %) for 4 looks (0.2 s). The turn went there, 177 steps away, sync was lost, and it took
  the usual seconds to come back.
- **0.5.8** (`fm_turn.h`): a heap within FT_NEAR (40 steps, 1.2 MHz) of the tip in use is taken as the tip while it scores a quarter of
  the samples and at least half of the best heap anywhere; a move farther than FT_NEAR needs FT_FAR (10) looks in a row, 0.5 s. jump-1.bin:
  bands with sync 1920 -> 1994 of 1999, no far move. jump-0, jump-2, e6_rec, abs_A, pk_r6, pk_e6, pk_mix: turn and sync counts unchanged.
  NOT run on the goggles.
- **How the sibling projects stand** (read by a subagent, 2026-12-23). G3 (goggles/): its FM samples hold +-7.68 MHz, twice ours, so
  nothing comes round the circle and this fault cannot happen there. Its radio retune is slow on purpose (live_centre.h: median of 4,
  act beyond 1.5 MHz, in watch mode 5 agreeing readings and one step per 30 s, undone if no better); the fast drift is taken up in the
  decoder, which once locked reads tip and back porch of every line at their known times (median of the newest 40 lines, clamp per line,
  g3_live.h live_levels) and no longer uses a histogram. Our decoder has that same code after the turn. HDZero (hdzero/): digital OFDM,
  offset from cyclic prefix and pilots; only its relock policy (quick relock after 1 bad frame, full reset after 5) is of the same kind.
  The idea worth taking over, NOT done: once locked, set the turn from the decoder's own tip level instead of the histogram.

## 2026-12-23: 0.5.8 installed and run live

50 s on E6 5905 (g2-058-20261223): bands with sync 15089 of 15095. The tip moved 0.39 MHz and back within two seconds (24..25 s, turn
1230 -> 1620 -> 1260) and the finder followed without a far move and without losing sync. One session; `naco-catch` stays on the goggles.

## 2026-12-23: what the overloaded step adds in live E6 records, and 0.5.9 (built, NOT installed): a median along its lines

On jump-1.bin of g2-058-20261223 (pick, E6 5905, a hand moving):
- The wave table fits this transmitter too (measured again per carrier frequency: same shape and angles), but the wave is weak here
  (coherent part 157 of an rms of 2387 in the high part of the phase) and no other multiple of the carrier phase (1..12 x) stands out.
  What the step adds is plain noise in the high part of the phase: rms 2387 against 1445 in the other steps. fm_wave takes the fine
  roughness of those fields from 7.0 to 4.8; the other fields have 3.6 (whole picture) / 3.1 (middle).
- 0.5.9: the brightness of lines from overloaded records goes through a median of three samples along the line (`g3_over_med`,
  `--no-med`, switch file `naco-no-med`; `--med5` for five). Overloaded fields, fine roughness / line-to-line roughness / dark dashes per
  10000 pixels: none 4.88 / 7.03 / 31, three 3.68 / 6.40 / 29, five 2.89 / 5.82 / 27 (the other fields: 3.12 / 4.46 / 16). Three is
  taken: five is softer than a normal field. Sync counts of e6_rec, abs_A, pk_r6 unchanged.
- NOT solved: the short dark dashes on edges (one line high, 2..4 samples long); they need the lines above and below. Not run on the goggles.

## 2026-12-23: 0.5.9 installed; `--catch` stopped the video a second time, switched off

First start of 0.5.9 (with `naco-catch`): the first tune and the first centre trim went through, then a second trim timed out after 10.9 s
and the stream ended ("tuning" on the screen). The likely cause, from reading the code: the child writing jump-0.bin had inherited the open
radio device. The writer now closes every inherited file (d927a1c), NOT run on the goggles and newer than the g2_live installed there.
`naco-catch` is removed on the goggles; without it none of that code runs. The picture of 0.5.9 itself, the median included, has not been
judged live yet. Do not use `naco-catch` before the fix is tested on the bench.

## 2026-12-23: first flight on 0.5.9 (very bad), and 0.5.10: the auto-centre waits for a steady reading (built, NOT installed)

Flight: R6, 400 mW, outdoors, DJI_0915 (goggles-backups/g2-059-flight-20261223; the flight's own live.log was wiped by the next start).
21 % of the recorded pictures have next to no colour, most of them noise. In 25..56 s and 107..165 s that comes every 0.49-0.51 s for about
0.17 s: the radio's gain rhythm. Not solved by anything below.

Tuning, from the retunes in all kept live.logs (12 starts):
- One step up from the label was right every time (blank then at -2.1 MHz). Three starts went two steps up and lost the picture: their
  first reading (blank -330, -60, +30 kHz) was about 1 MHz higher than at the same tuning a moment later. It was taken 0.4 s after the
  signal came. Likely the camera's own start (the video is AC coupled), not shown.
- In the start of 14:29 the retune from trim +2 back to 0 was answered "ok", but blank read -3060/-3150 before and after: it looks as if the
  radio did not move. pigeon_tune only knows that its message was taken. 11 s without a picture followed.
- 0.5.10 (fm_centre.h): a reading is the median of 2 s and must be steady; one step at a time below 2.5 MHz; a retune that did not move
  blank is sent once more; the watch wants 15 s of the same answer (was 5), so that a bright or dark scene does not retune in flight.
- `tools/centre_test.c` was blind since 0.5.3 (it set the middle, the code aims by blank). Rewritten: 13 cases x 50 seeds, 0 bad; the 0.5.9
  logic fails 5 of them, the three bad starts included. A simulation: not run on the goggles.
- naco_g2.sh keeps the logs of the last five starts (logs.1 .. logs.5).

Black dashes along one brightness of the sky: noise peaks where the carrier crosses the radio's centre, at all three tunings of
g2-tune-20261222 (2.0-3.2 % jumps there, 0.0-0.6 % two bins away). With blank at -2.1 MHz that is a mid grey. That this is what
the dashes in the sky are is likely, not shown. The target is unchanged: moving the spot into the sync pulse would put blank at about
+0.7..+1.1 MHz, where the overloaded step spoils the colour (see 2026-12-23 00:08) and white may fall outside the filter. Needs
raw captures of a bright scene at several tunings.

## 2026-12-23: 0.5.11 (built, NOT installed): samples knocked out at the radio's centre are repaired (fm_dot.h)

The black dashes in the sky of the first flight (DJI_0915): dark specks peak at brightness 80..111 of 255; with blank at -2.1 MHz (the
14:29 session; the flight's own log is lost) and 5.4 MHz from blank to white, 0 MHz lies at about 99. In the raw steps the knocks are
5-6 % of flat samples at 0, 0.3-0.5 % at 0.9-1.6 MHz off, about 90 % one sample long.
Repair: a lone sample more than 0.84 MHz off between neighbours that agree, level within 0.36 MHz of 0, becomes the mean of the samples two
places either side. `--no-dot`, switch file `naco-no-dot`. `tools/fm_dot_test.c`: 0 bad. 1.7 us a record on the Mac; not timed on the goggles.
Specks (luma more than 40 from the still scene's median), limits chosen on 2657, the others are the check:

| | all pixels | flat areas at the brightness with most specks |
|---|---|---|
| 2657 | 2.33 -> 2.14 % | 2.02 -> 0.65 % |
| 2656 (same limits, sweep build) | 1.59 -> 1.51 % | 3.52 -> 2.13 % |
| 2658 | 4.27 -> 4.28 % | 6.22 -> 5.78 % (brightness 200: most likely not the dead spot but white past the range) |

Sync counts of six recordings within 1 band. It has to run after fm_wave.h: before it the picture got worse. Wider limits do harm too.
NOT shown: the effect on a bright sky (indoor recordings only), and it does nothing for the gain rhythm.

## 2026-12-23 (evening): 0.5.11 live, and 0.5.12 (built, NOT installed): runs of knocked samples, one colour peak past white

**0.5.11 live** (E6, bench, DJI_0918, goggles-backups/g2-0511-20261223): naco started before the VTX; picture 1 s after the VTX came on, ONE
retune (blank read -1170, trim +1), then 323/323 bands until the VTX went off. The start that failed three times in 0.5.9 worked. One run.
The dead-spot line: on a grey lampshade a thin blue line instead of black dashes; on an orange wall the black dashes are still there (user and
recording agree). The ring light has black wedges. About 5 of 15 pictures carry waves and dark dots: the gain rhythm, unchanged.

Offline since, on old captures (none has a strongly coloured bright surface, so the orange wall itself is NOT reproduced):
- Raw I/Q, flat areas: knocks at the centre are 57 % lone in the quiet gain steps, 77 % in the loud one; the rest are runs. 0.5.11 caught
  5-18 % of them in the quiet steps and about half in the loud one. On strongly coloured flat areas knocks are rare (0.2-0.5 %): the carrier
  does not rest on 0 there. So the dashes on the orange wall are probably not knocks at the centre.
- A candidate for them: the colour carrier's peak on a bright surface passes fm_unwrap's limit (108 IRE) and the sample starts again a turn
  lower, black. It happens 5000..56000 times in each 3-8 s recording. FU_PEAKN 1 lets one such sample stand.
- fm_dot.h rewritten: prediction from the four samples 2 and 4 places either side, all four must agree.

| specks (luma more than 40 off) | 2656 | 2657 | 2658 |
|---|---|---|---|
| all pixels: none / 0.5.11 / 0.5.12 | 1.59 / 1.51 / 1.48 % | 2.33 / 2.19 / 2.18 % | 4.27 / 4.24 / 4.21 % |
| flat areas at the spot: none / 0.5.11 / 0.5.12 | 3.52 / 2.16 / 1.79 % | 2.02 / 0.69 / 0.34 % | 6.22 / 5.26 / 5.17 % |

(0.5.11's column here includes FU_PEAKN 1.) Dark specks in bright areas of 2658 with FU_PEAKN 1: 5.16 -> 4.53 %, sync 2542 -> 2550 of 2607.
Sync of e6_rec, pk_r6, jump-1 within 1 band. `tools/fm_unwrap_test` (16-at-a-time against one-at-a-time) FAILS on 1-5 records of some
recordings; it did so before this change too (2658: 1, pk_r6: 5), now also 1 in jump-1. Not looked into.
Needed next: a raw capture of the orange wall with the ring light (pick_test.sh, 8 s, E6), to see what those dashes are.

## 2026-12-23 (night): 0.5.12 does not help on the real scene; next is the sender's `pickf` mode

Raw capture of the workshop, E6, mode pick, 8 s (goggles-backups/g2-wall-20261223; `wall_rec.bin` = pick.bin through strip_fill.py, without that
g2_live --file hangs). Blank at -2160 kHz, 2626/2626 bands with sync, 75 of 5318 halves lost, sender cpu 84-85 %.
Dark specks, all pixels: 0.5.11 0.34 %, 0.5.12 0.37 %. So 0.5.12 is not worth installing for this; the guess about colour peaks past white is not supported.
Seen in the median of 90 pictures: glowing orange / blue outlines along one brightness. They stay in the median, so they are not noise. Likely the
radio's centre gap distorting level and colour there (inference); that would also make a wall too orange (the user: it is not orange).
fm_dot cannot mend that, it only replaces single samples. `pickf` (slow part put back on the radio, built 2026-12-22, in the installed sender)
aims at exactly this and has never been run on the radio. Expected cost about +95 us of 1500 us a half (not measured).
Next: `MODES="pick pickf" pick_test.sh`, same scene, compare outlines, specks, lost halves and cpu.

## 2026-12-23 23:45: first run of `pickf` on the radio: fast enough, and better at the centre gap

`MODES="pick pickf" pick_test.sh`, E6, the workshop, 8 s each, one after the other (goggles-backups/g2-wall-pickf-20261223), decoded with 0.5.11, 90 pictures each:

| | pick | pickf |
|---|---|---|
| sender: fm step per half / cpu / lost halves | 1139-1144 us / 84-85 % / 70 of 5319 | 1165-1167 us / 85-86 % / 74 of 5319 |
| slowest pass | 4.4 ms | 7.8 ms |
| bands with sync | 2625/2627 | 2625/2629 |
| specks (luma > 50 off the median) | 0.59 % | 0.45 % |
| the same at brightness 80-95 (the outlines) | 1.03 % | 0.46 % |
| colour strength there, 90th percentile (the glow) | 92 | 73 |
| bands with waves, wave filter off (ceiling / wall) | 32 / 30 % | 35 / 29 % |
| grain of flat areas, filter on (ceiling / wall) | 2.2 / 2.3 | 2.5 / 2.5 |

The outlines are weaker, not gone. Waves (gain rhythm) unchanged. Grain slightly up. One scene, one run each. Not run inside naco.

## 2026-12-24 (07:40-08:35): a reference receiver beside the goggles; the overload is one fixed curve; what the G3 and the C5 receiver have that the G2 lacks

**Paired recording** (goggles-backups/g2-ref-pair-20261224): E6, the same transmitter at the same time, goggles (pick, pickf, 8 s each) and the C5 project's USB
dongle receiver (localhost:8098). Camera and transmitter are clean: waves, dots and outlines come from the goggles' radio. In the quiet gain step the goggles'
picture is close to the reference. The dongle ran at half rate on the channel in the paired run (waves of its own); `first.mjpeg`, 10 MHz beside the channel, is the good reference.
`pick_test.sh`: `tr -u`, otherwise the log arrives only at the end.

**The overload is one curve** (three raw captures of g2-burst-20261224, both receivers): amplitude by angle within a quadrant 3710 3890 4290 4885 5050 4470 3970 3730,
the same to about 1 % each time. A simulation (I and Q cut off at 1/2.7 of the signal, I/Q angle error about -0.045 rad, filter +-4.8 MHz, high pass 0.16 MHz) fits it.

**Undoing it with a trained filter** (`tools/fm_net/`, offline only, NOT in the decoder). Trained on simulated pairs, no real signal. Real recording, roughness 5/50/95 %:
today 2.3 / 2.5 / 3.7, large network 1.8 / 1.9 / 2.3; outlines, dots and false reds mostly gone; older recordings (E6 wall, R6, pairs 2656, 2658) better too, colour back
where the decoder had dropped it. Fine detail and OSD text softer. The large one (168k weights) is far too slow. Small ones (312-2010 products a sample) leave the loud step rough
(3.4-4.4). Budget on the goggles about 330-450 products a sample (A55: 8 half-precision products a cycle at best, about 4-5 measured). First timings 216: 1.2 ms, 688: 2.8 ms
a record of 1.5 ms at 800 MHz. The user asked not to reinvent the wheel: stopped here, kept as a fallback.

**What the others do** (read, not guessed):
- The G2 decoder is byte for byte the G3's (goggles/g3_analog.c): nothing to port there.
- G3: the same fault (57 % of captures overdriven at stock gain), cured by writing the RF chip's gain (registers 0x25/0x2d over SPI at 0x52008800), its 17-word gain list and the
  ready-made SPI sequences. None of those constants or sequences is in any part of the G2 image (0x780 in the RTOS part is 1920x1080 video timing). Our image has the same 17-step list, which
  had no effect (2026-12-24 07:20).
- C5 receiver: tunes 5-10 MHz beside the channel, so the overtones and the centre gap fall outside the picture (21 dB on the channel, 31 dB at +5, 34.5 at +6). Needs more than
  our +-4.8 MHz. G3 and N3 use 10 MHz for analog too; the G3 can do 20 MHz (code 5 beside the channel number in the scan slots).
- G2: the search request (id 0x60, 0x10215010) has the channel pair and ctx[6], always 2 and logged beside the pair: number of channels or bandwidth, see 08:35-09:07 below. No bandwidth field seen. The DSP's "Get unsupported
  dl_bandwidth from HLC" shows that the RTOS sends a bandwidth in some other request.

**Lead: the factory test request.** 0x603 (dispatcher 0x101d049c -> 0x101975ec) copies 48 bytes to the DSP as id 0x12, state 6 "amt"; bytes +28/+30 are forced to 0x7fff, +46 to 0. The DSP has separate
messages for rx and tx parameters. A test mode should hold channel, width and gain (inference). NOT known: which bytes are receive, transmit, gain, width. It can transmit, so nothing is to
be sent until receive-only is shown.

Core 3 of the goggles is off (`online` 0-2, kernel `maxcpus=4`); who switches it off is not known. Not touched.
VTX plug: Home Assistant `switch.smart_plug_3_socket_1`, at most 5 min on, then 5 min off, enforced there.

## 2026-12-24 (08:35-09:07): search request byte 2 -> 1: the radio's start fails, twice out of two

- Setup message id 1 (0x101cfbb0, 0x1019f...) carries frequency words split as low half / high half; words are packed channel | byte << 16 (0x101b19c8, 0x101a50cc), as on the G3.
  0x101a3098 converts HLC bandwidth 1 2 3 4 to 5 4 3 2; G3 numbering: 5 = 20 MHz, 4 = 10 MHz. Search context +6 is set to 2 by 0x102173b0 and copied to messages 0x60 and 0x5f beside the pair.
- Test image (`bake_m1_8197.py --pin-pair 2656 --search-byte 1`, user-approved, RAM only): equals the installed image but for that byte and 37 header bytes; the rebuild without it is identical to the installed one.
- Result: loads, radio Linux comes up, the tuning hook does not answer for 6-7 minutes, 2 of 2. Same procedure with the installed image in between: tuned at once, two recordings
  (g2-searchbyte2-20261224). So the byte is almost certainly the cause. What stops is not known: the mailbox could not be read (USB interface busy / adb refused).
- NOT shown: what the byte means. The image had it from the first boot search on; changing it later, on a running radio, is untested and could stop the radio the same way.
- Factory request: transmit-antenna bitmap is a setup field stored at HLC +0x20f1e, 0x7fff = not set. Receive-only still not shown; nothing sent.

**Cause (radio logs under /blackbox/sdrs_log: serial_log, ap_log; copies in g2-searchbyte1-20261224/sdrlog):** both failed starts log `dsp crash: 0x08C1041D, 0x00545341` ("AST")
about 8.5 s after start, then the RTOS assert `phy_info.state != E_PHY_ERR` (dji_hlc_ap.c:1405), and sdrs_log reboots the radio at 10 s into DJI's firmware. The code is in no other log on the
goggles. So the DSP checks the value and refuses 1; the loader was waiting for a hook that was gone. `gain_test.sh` now tries 8 times instead of 40. After a failed start read ap_log first.

**Correction to the bandwidth numbering above:** 0x101e0560 asserts value <= 3 with the text `bandwidth <= E_DL_FREQ_SET_10M`, so HLC 3 = 10 MHz, not 2. "HLC 1 = 20 MHz, 2 = 10 MHz as on the G3" is not supported.
We measure a 10 MHz channel while the byte is 2, so a channel count (we send two channels) is the likelier reading. Not proven. No way to a wider receive mode is known.

## 2026-12-24 (09:12-09:40): THE RECEIVE GAIN CONTROL: the ladders in rf_nvram.bin

- `/cali/sdr/nvram/rf_nvram.bin` (fastboot modem-rf_nvram at bring-up, radio RAM) holds 36 copies of the receive gain ladder: 45 words of 32 bits, coarse * 32 + fine, for -80..+8 dB,
  184 bytes apart, 12 each from 0x378, 0x3c7c, 0x7580 (6 as the DSP list 0xA68FC, 30 as 0xA6A0A). The G3 hook overwrites the same list (17 words 0x16..0x06) in RAM to hold its gain. The file
  seems to take the place of the lists in the DSP image, which would be why --flat-gain had no effect. Checksum: CRC-16 0x8408, start 0x3692, over 0x20..end-18, stored at end-18.
- `tools/nvram_gain.py IN OUT LEVEL`: one gain in every row, nothing else changed, transmit tables included. `RFNV=OUT SEND=pickf gain_test.sh ...` loads it into the radio's RAM; /cali is only read
  (sha256 checked the same after every run).
- E6, same place, image as installed (rx1 / rx2 level in dB, share of pieces with > 15 % of the samples at the limit on rx1):
  stock 63/57, 66/71, 73/73, 6-10 %; -64: 66/71, 73/73, 53-64 %; -50: 64/57, 69.5/72, 0 %; -44: 63/51, 63/72, 0 %; -36: 66/45, 60-66/66, 0 %. More gain asked, more overload; less, none.
- What is left is a two-step switch (most on rx2), by something other than these ladders. Not found yet.
- Picture (pickf, 60 fields spread over 5 s, compared with the pair recording of 07:52): roughness 5/50/95 % 2.6 2.8 3.9 stock, 2.4 2.4 2.4 at -36, 2.4 2.4 2.5 at -44. The speckled fields are gone; the
  worst field is like the best. Still there: contour lines round bright areas and fine diagonal ripple (present in every field), so not yet the reference picture.
- NOT tested: weak signals. The gain is now fixed at start; a low one will cost range. The G3 has a live gain choice (goggles/daemon/live_gain.h). Not installed in naco.
- Lost pieces were higher in these runs (85 and 180 of about 5320, 62 in the pair run); not looked into.

## 2026-12-24 (10:00): 0.5.13 / 0.5.14 - gain held in naco, mirror image of the colour carrier removed, PAL colour

- **0.5.13**: `naco-gain` (-44) makes radio-up load a copy of rf_nvram.bin with that gain in every row (`naco/gain_install.sh`, `tools/nvram_gain.py`).
  /cali is only read. Undo: `echo stock > naco-gain`. Installed and checked on E6 indoors in one session: roughness 5/50/95 % 2.4/2.5/2.5 against
  2.4/2.6/3.6 with DJI's gain. Range with a weak signal: NOT tested.
- **The fine slanted lines were ours.** The radio sends 7.68 MS/s; `fm_unwrap.h` doubles it with means of neighbours, which leaves a mirror image of
  the colour carrier at 7.68 MHz minus the carrier: 4.10 MHz (NTSC), 3.25 MHz (PAL). It stayed in the brightness, and beat in the colour. Shown with
  synthetic bars through `fm_half16`: stripes on a perfect signal. Place and strength are known exactly, so it is solved for (`g3_half_rate` in
  `decoder/g3_live.h`, off for full-rate samples; `g2_live --no-mirror`).
- **NTSC colour averaged with the line above**, as the VRX does (was PAL only; `--no-navg`). Three fixed-gain recordings, both changes together:
  colour noise 3.5-3.7 -> 2.1-2.3, roughness 2.4 -> 2.0, edges unchanged.
- **PAL had no colour on the G2**: its burst arrives at 0.3 of NTSC's strength and was under the limit for "no colour". The limits are scaled now.
  Tested with synthetic PAL only (clean, 25 dB, 14 dB); no PAL transmitter tried.
- With the gain held (`gain.now`, written by radio-up), `--no-wave --no-chold --no-med` are given: the colour hold was used on 0 lines (32509 in 8 s with
  DJI's gain), the wave remover changed nothing. With DJI's gain they come back. File `naco-repairs` keeps them.
- Live on the goggles, 20 s, 800 MHz, no viewer: bands with sync 3412/3412, 55 fields/s (0.5.13's receiver: 3730/3730, 56), a band costs 5.5 ms against 5.0.
  At naco's 1200 MHz: not measured. The full naco start of 0.5.14: not run yet.
- Against the VRX in the same seconds (`g2-live0514-44-20261224/side.png`): the G2's hues are off (brown door red, orange cushion pink), it has more
  outlines beside dark edges, and dark specks in the brightest red.

## 2026-12-24 (later): wrong hues = the radio's filter; 0.5.15 (built, NOT installed, offline tests only)

- Against the VRX in the same seconds, every object's hue was turned by 11-16 degrees (brown door red, orange cushion pink). Not the decoder: known
  synthetic bars come out within 0.2 degrees, 1.5 MHz off tune as well. Not the reference: the VRX's decoder gives the same bars within 0.6.
- It is the radio's filter: one scene at three tunings 1 MHz apart (g2-tune-20261222) differs by up to 17 degrees. The colour carrier is turned by about
  k f^2, f = place of the FM carrier from the filter's middle (the tunings alone put that middle at 0.00 MHz). The burst sits at black, near the filter's
  edge when tuned low, the picture above it.
- `g3_bend` (g3_live.h, NTSC; PAL's mean of two lines cancels it): the picture's colour is turned back by the difference. k from the VRX pairs 0.058, from the
  tunings 0.028; 0.05 taken. Mean turn: today's pair -14.7 -> -2.6, the earlier pair -12.4 -> -1.7 (neither is untouched: both had a say in k; with k
  from the other recordings alone today's went 14 -> 3-6). `g2_live --bend 0` switches it off.
- Saturation is still 1.3-1.5 times the VRX's in dark and middle tones of today's pair. Not corrected: the VRX's own saturation differed too much between the two
  pairs to go by. The burst weakened by the filter's edge would do it.
- The test scripts tune to a fixed place (middle at -1.5 MHz) and skip naco's auto-centre, which aims at -0.3: the error in a real naco run
  should be smaller than in these pictures. Not checked.
