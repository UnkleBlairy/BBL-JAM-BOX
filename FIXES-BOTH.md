# Fixes for both machines

Fixes made on the Elite's branch (smk37) that the FM-1 needs too, and fixes made for the FM-1 that the Elite needs.
Each is its own commit (or a split commit, below), so it can be copied across. Tick it when it's on main.
Sound changes are also described in more detail in docs/FM1_SYNC.md.

Sorted 2026-11-15: all 42 commits on smk37 that aren't on main (main fbcda26 .. smk37 e5f1475). Each commit was built
for the FM-1 and its firmware compared byte for byte with the one before, so "Elite-only" means the FM-1's firmware
doesn't change.

Elite status: **confirmed** = Blair tried it on the Elite and said it works; **ran** = in a build Blair played or
measured on the Elite, nothing wrong reported, but not checked on its own; **not checked** = no record of a try.

## Pre v1 member requests (2026-11-27)

- [ ] **OCT- double press clear: the octave back as it was** (members: the next take came out 2 octaves down). Both
  machines; built for both, not tried on hardware yet. Mod Swapper fork: carry over.
- [ ] **Hold OCT- + turn a knob: that knob's automation cleared** (its locks stay; SAVE held brings it back). While OCT-
  is held the knobs with automation on the track show inverted, as a step's locks. A knob turned in the hold cancels the
  rest of OCT-'s hold (octave back, no track clear, no CLEAR ALL?). Both machines; built for both, not tried yet.

## Elite installer with its own backup (2026-11-16)

- [x] **Elite-only: the install page backs up the whole Elite first** (no Python, no admin, no jl-uboot-tool). The
  update loader got one read-only command (SMK builds only: ota.c ota_flash_dump, cmd 0x6B); the page reads the 1 MiB
  flash twice before the first write, checks they match and the calibration mark ("trimdat" at 0xC1224), saves the .bin
  and asks before going on. The FM-1's firmware and loader are byte-identical (checked); its page hides the backup box.
  Checked on the computer (the page against the loader's real C code) and confirmed on the Elite 2026-11-16: its backup
  matches the first (jl-uboot-tool) backup byte for byte in the head, calibration, USR and key areas.

## Second core and test readouts (2026-11-15)

- [x] **Second core on for both** (3828514; Blair: the voices need it). At start-up the chip's supply goes up to the
  level M-VAVE's own FM-1 firmware (V15) and the Elite's set (VDC14 7, SYSVDD 15, the 1.4 V rail first, a step per
  100 us; fc79's reading of V15, charlesvestal/fm1-x0x#21, #10), then core 1 starts. A misread = one core until
  power-off; a crash in the first 30 s = one core at the next start.
- [x] CPU test readouts off the screen (they covered CLOCK's SWING and clock dials, and the Elite's MIX faders); the
  USB stats stay.

## Findings on the FM-1 (2026-11-15), for the Elite too

- Second core on the FM-1: the supply reads back 7 / 15, no misreads. Busy patterns read over USB (its serial port):
  all FM 65-76 % at worst; four 808s + MONO + FM SYN up to 84 %; 808s + the sampler + MONO + FM SYN up to 90 % for
  single moments, no cuts (cutting needs two in a row over 85 %). Both machines are at the edge with the sampler:
  next idea (waiting for Blair's yes) = the reverb and delay on core 1, for both.

## Both machines (2026-11-15)

- [ ] **Reverb and delay on the second core** (fx.c bus_take / bus_keep / bus_run). Each block's reverb and delay now
  run during the next block, on core 1 alongside its tracks (or on core 0 with one core), so core 0 no longer does
  them after the tracks. The same echoes and reverb, sample for sample, 32 samples (0.7 ms) later (checked on the
  computer: 3 s, six tracks, reverb / delay knobs turning, FX LFOs on R.CLK and R.OUT). No memory added (the sends
  wait in the buffers the buses write into). Core 1's split now counts the buses' cost. FM-1 measured 2026-11-15
  (808s + sampler + MONO + FM SYN): worst moments 69-82 % (were 74-90), no overloads, no cuts. Elite: not yet measured.

## Waiting to go to the FM-1 (main)

Bug fixes

- [ ] FM SYN: MIX clicks when turned (eng_digital.c syn_render; MIX now glides, ~60 ms). 741fe0e. **Confirmed** 2026-11-07.
- [ ] SEQ's picking pop-up came back by itself while SEQ was still held, covering PARAM / LOCKS and catching the next
  knob turn (ui_input.c hint_poll, seq_used). From 3fef28b, split: **split/3fef28b-shared**. **Confirmed** 2026-11-07.
- [ ] PARAM / LOCKS: a key held stopped the next key from sounding (every key plays the same note; seq.c key_on now
  restarts it). split/3fef28b-shared. **Confirmed** 2026-11-07.
- [ ] PARAM: the knob it sets goes back to the sound's own value when PARAM ends (ui_input.c par_poll). Blair's ask: a
  cutoff stayed dull. split/3fef28b-shared. **Confirmed** 2026-11-07.
- [ ] Live recording: a note plays back as long as it was held (seq.c rec_release / seq_step; the step's unused hit
  byte holds where the key went up, in 16ths). split/3fef28b-shared. **Confirmed** 2026-11-07.
- [ ] FM PERC: DC offset (its FM amount pushed the wave off centre; a ~14 Hz DC blocker). c213506. **Ran**.

Sound quality

- [ ] Output stage: -6 dB headroom, look-ahead limiter, straight until the top (was tanh on everything). b166133. **Confirmed** ("bass BOOMS", 2026-11-12).
- [ ] MASTER at 24 bits after the limiter: a low MASTER keeps quiet tails clean. b3e0a17. **Confirmed** (same build).
  Doesn't build alone (a build check trips on a number that looks like a ROM address): take it with c97968e.
- [ ] Mix bus 8 bits wider. c97968e. **Confirmed** (same build).
- [ ] 808 voices 8 bits wider: clean kick tails. 2c96045. **Confirmed** ("bass BOOMS").
- [ ] FILTER page filter 8 bits wider: dark filter tails without grit. 02ef34d. **Ran**.
- [ ] 808s run from fast memory (same sound, less CPU). 81cb8a6. **Ran** (measured: a small win).

Knob smoothing and live knobs

- [ ] Knob smoothing step 1 (smooth.c: filter, mix, FM SYN, MONO, master FX). a345f63. **Confirmed** ("sounds smooooth").
- [ ] Slow turns glide too. d62186d. **Confirmed** (same test).
- [ ] Knob smoothing step 2 (FM drums, 808 level/crush/drive, sampler, envelope and LFO times, mod amounts). 7c131fc. **Confirmed** (in the 99288a1 build: "that feels good").
- [ ] Shorter glides. 2e04acc, then a fraction tighter 99288a1. **Confirmed** ("that feels good", 2026-11-14).
- [ ] 808 hits follow their knobs while ringing. 9da0758. **Ran**.
- [ ] PITCH follows the knob while a note sounds. 6826ef0. **Ran**.
- [ ] Sampler MODE and GATE follow the knob while a sound plays. a6d6428. **Ran**.

Sounds and knobs (Blair's list, 2026-11-14)

- [ ] FM kick tuned down to ~49 Hz, a little longer decay. 87a0f8f. **Not checked**.
- [ ] FM SD start sound, FM PERC knob names (FM, FMDEC), FM HH/CYM NOIS + FOLD on the metal only, 808 RIM longer,
  808 TOM noise heard, smooth PITCH from the crossfader / faders / macros. From e5f1475, split: **split/e5f1475-shared**
  (everything but the Elite's pad debounce). **Not checked** (Elite site rebuilt, no report yet).

Tools and notes (no change to the FM-1's firmware)

- [ ] Sound test tools (tools/snd: record the device over USB, measure levels and bands) + docs/FM1_SYNC.md. 2645807, 49593ed. Used on the Elite.
- [ ] CLAUDE.md "how we work": df9bb89, and split/4070d58-docs.

## Not going anywhere (tried and undone)

- 12 voices (a811500), undone by 0e813f5: overloaded the CPU, more cuts.
- 808 one loop per machine (6407d71), undone by 561f282: zippy noise on the Elite.

## Elite-only (the FM-1's firmware doesn't change)

All checked byte for byte. Status on the Elite:

- Board layer and package (66ba0fa), flash backup (e34931d, 1fded71), install / Samples pages name the model
  (98dc09d, ee4548f): **confirmed** (backup good, first install worked 2026-11-07).
- Buttons by position (c027e0a), < > tracks and bank buttons machines (7e5d3fc): **confirmed**.
- Stage 2 pads and keys (3fef28b, its Elite part): **confirmed**.
- Pad bounce and velocity, SEQ held pages (53b5576); faders = macros 1-4, no fader lag (ffbcb64); MIX 1-4 / 5-6, slide
  menu stays up (5e85424): **confirmed**.
- KEY LOCK, SAVE keys from the lowest C, PERF on the pads (e3e002d): KEY LOCK **confirmed**, the rest **ran**. (Changes
  the FM-1's firmware by 12 bytes: one track number now kept in range; it behaves the same.)
- CONTROLLER MODE (21338fe, f0c2fa3) and its lights (99f2854): **not checked** (no record of a try).
- Pad double hits (the hal/smk_input.h part of e5f1475): **not checked**.

## How they go across

main has nothing smk37 doesn't, so smk37 sits straight on top of it. Copying the shared commits one by one onto main
works up to 02ef34d (tried on a copy, 2026-11-15); from knob smoothing (a345f63) on they also touch Elite code (faders,
MIX, the board layer) that main doesn't have, so they clash. The simpler way: bring the whole branch to main (the
Elite-only commits don't change the FM-1's firmware) and, in the same step, keep the FM-1 on one core and leave out
the CPU test readouts (above).

## 2026-11-16

- [x] **Sampler starts on slot 1 (S01) on every track** (Blair; was track n = slot n, so track 4 showed S04). ui.c
  machine_defaults_p. Shared code, both builds. Not yet checked on either machine.
- [x] **No flicker of the key lights when the last jam (or any save) writes** (FM-1 only: storage_hw.c st_prog turns
  the LED rows off during each page write, as the erase already did; the Elite's lights are latched, no scan to stop).
  A patron was confused by it. Not yet checked on the FM-1.
- [x] **PERF: the keys show only the macros**, no more the selected track's sequencer / arp notes (ui_input.c
  key_leds; Blair). Shared code, both builds. Not yet checked on either machine.
- [x] **MIX pages: level meters instead of VOL numbers** (Blair; ui_gb.c gb_meters, mt_*). Live level after VOL from
  fx.c t->peak (yellow / orange / red), a white line = the VOL. FM-1: in place of the VOL dials; Elite: in place of the
  fader icons. Checked in emu_shot (FM-1 layout); confirmed on the Elite by Blair 2026-11-16, FM-1 not yet seen.
- Elite read of the reverb + delay on core 1 (2026-11-16, build 2937203; 8BD 8SD 8HH MONO MONO FMSYN, 30 s): second core
  fine (bad 0, gave 0, supply 7 / 15), cuts 0, late 0, worst half 62-86 % (one single over 85), verb on core 0 0-2 %.
  Before the move the Elite read up to 106 % with a cut and late blocks. Sampler not in this pattern.

## Manual (2026-11-16)

- FM-1 manual, first edition for members: web/manual (manual.html + build.py: one file with the font, logo and 72
  emulator screens; make_site.py puts it at webapp/manual/ on the FM-1 site). Screens from tools/manual_shots (emu_shot,
  FM-1 layout). Printed button names (FX = sound pages, EDIT = effects). Elite: needs its own copy later (its controls by
  position, faders, pads, MIX 1-4 pages); the chapters and glossary carry over.
- [x] Track 4 starts as the sampler (SMPL) at power-on and after CLEAR ALL, as the manual tells it (engines.c TRK_SMPL;
  main.c felucca_init, ui_input.c CLEAR ALL). Both machines (shared code), both built; checked in emu_shot (FM-1 layout).
  A saved last jam still comes back as it was.
- [x] Track 5 starts as MONO too (Blair's own init), power-on and CLEAR ALL: engines.c TRK_MACH (a machine per track over
  TRK_DEF's preset). Both built; checked in emu_shot: FMBD FMSD FMHH SMPL MONO FMSYN.

## MIDI (2026-11-25)

- FM-1: MIDI in and clock sync **Confirmed** by Blair ("all good"; nothing changed, on the 0.9 code; USB or TRS not said).
- SMK-37 Elite: MIDI in and sync over USB not checked yet (Blair, next time).
- Elite TRS to FM-1 TRS not checked: the Elite's jack is an OUT and this build has no driver for it (FELUCCA_UART 0,
  UART1 TX on PC7 per felucca.c's Pro note; pin not confirmed on the Elite), so it must be built first. The FM-1's is an IN.

- 2026-11-28 FM-1 release identity FM-1_2212xyz (c4422f4, The Firmware Hub asks for its own number): FM-1 only, tested on the FM-1 (1.0.1: over 1.0, back to V15, again from V15). Elite/Pro keep SMK-37 *_9xy. Fork and Mega: no FM-1 package identity of this kind, skip.
