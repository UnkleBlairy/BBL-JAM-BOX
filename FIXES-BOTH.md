# Fixes for both machines

Fixes made on the Elite's branch (smk37) that the FM-1 needs too, and fixes made for the FM-1 that the Elite needs.
Each is its own commit (or a split commit, below), so it can be copied across. Tick it when it's on main.
Sound changes are also described in more detail in docs/FM1_SYNC.md.

Sorted 2026-11-15: all 42 commits on smk37 that aren't on main (main fbcda26 .. smk37 e5f1475). Each commit was built
for the FM-1 and its firmware compared byte for byte with the one before, so "Elite-only" means the FM-1's firmware
doesn't change.

Elite status: **confirmed** = Blair tried it on the Elite and said it works; **ran** = in a build Blair played or
measured on the Elite, nothing wrong reported, but not checked on its own; **not checked** = no record of a try.

## Hold back from the FM-1

- [ ] **Second core** (3828514). Only tested on the Elite: 0 misreads in ~2 min of a busy loop, worst moments 72-106 %
  (one core: 95-125), 1 cut in 90 s. As written it turns the second core ON for the FM-1 too (FELUCCA_SIMPLE builds
  start core 1 by default, after raising the chip's supply to the makers' level, hal/fm1_sys.h fm1_supply_stock).
  The second core crashed Blair's FM-1 on 2026-11-02 (at the lower supply). Before the FM-1 gets it: an FM-1 test of
  its own, and a longer jam on the Elite. Until then the FM-1 build should keep one core. The commit also carries the
  USB load stats (tools/elite_stats.ps1).
- [ ] **CPU test readouts** (4070d58, under the message "how we work: Claude does the testing"). Not guarded by board:
  on the FM-1 too, the CLOCK page's 2nd and 3rd dials would show CUTS and PEAK in place of SWING and the clock source
  (the knobs still change those, the screen hides them). Leave out of the FM-1, or take out on both once measuring is
  done. Its CLAUDE.md part is split off: branch split/4070d58-docs.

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
