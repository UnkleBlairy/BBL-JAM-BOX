# Elite -> FM-1 sync list

Every sound fix made on the smk37 branch, and whether the FM-1 build gets it for free.
shared = engine/mix code both builds use (comes with the merge); port = needs its own FM-1 change.

| Date | Fix | FM-1 |
|------|-----|------|
| 2026-11-11 | tools/snd: rec_dev.py (record the device over USB audio + MIDI), analyze.py (level, bands) | works on both |
| 2026-11-11 | FM BD starting sound: TUNE 0 -> -27 (~49 Hz, was 66 Hz), DEC 100 -> 110 (eng_digital.c preset) | shared |
| 2026-11-12 | Output stage (fx.c master_out): -6 dB trim (OUT_TRIM), 1.45 ms look-ahead limiter at -2.5 dBFS (LIM_*), straight up to there then a short tanh knee. Was: tanh over the whole range + a few-sample limiter (distortion 12 dB under six hits, 30 dB under one kick). Everything is ~6 dB quieter at the same MASTER. | shared |
| 2026-11-12 | Finding, not fixed: FM PERC's starting sound carries a slow DC offset (wasted headroom; the DC blocker removes it) | shared |
| 2026-11-12 | tools/snd/bench.py + emu_shot bwav:/master:/non:/noff: (the mix before and after the output stage; fx.c BENCH_TAP, emulator only) | tools |
| 2026-11-12 | MASTER moved out of the mix to the 24-bit stage (audio.c audio_block; master_out gives Q16 so the -6 dB trim keeps its bit; usb.c uac_w16, click.c and the scope take the 24-bit word). A low MASTER no longer crunches tails. The DJ filter / comb now always see the full-level mix (they no longer change with MASTER). | shared |
| 2026-11-12 | Found, not fixed: the engines and the mix bus are Q15 integers, so a fading tail (808 kick at 0.5 s: ~5 bits) has grit ~40 dB under it. Fix = more bits through the voices and the bus (big job) | shared |
| 2026-11-12 | Mix bus 8 bits wider (dsp.c MIX_SH): voice_amp and the 808 output keep the bits below Q15, the mixer (fx.c mix_plain / glide / spread, mulq12r), the reverb's side, DJ (64-bit SVF), comb dry path, DC blocker, limiter and MASTER (audio.c) carry them. Sends, delay, reverb, comb line, beat repeats stay Q15. Same levels and limiter (A/B: full mix differs -80 dB, DJ only by its old rounding noise). 808 kick tail now continues past 1 s; its grit only ~3 dB better: the rest is inside the 808 engine (next). tools/build.py: two clamp constants allowed (look like ROM addresses) | shared |
| 2026-11-12 | 808 voices 8 bits wider (eng_analog.c AN_SH): oscillators, envelopes (an_g uses the whole Q28 envelope), filters (same maths, the output keeps its bits), DRIVE (an_tanh_w, finely interpolated), CRUSH, LEVEL and the output all at Q15 << 8; the FILTER page's filter (flt_run, Q15) gets a copy when it is on. Kick tail grit (> 3 kHz): 0.3-0.6 s 51 -> 84 dB under, 0.6-1 s 28 -> 53 dB under. Levels unchanged on all eight machines (A/B), hats lost the most rounding noise (they are trimmed +19 dB after the voice) | shared |
| 2026-11-12 | The FILTER page filter 8 bits wider (eng_digital.c mono_filter, dsp.c FLT_SH / softclip_w / voice_amp_w): in, states and out at Q15 << 8 for FM SYN, MONO, the FM drums, the sampler (LEVEL kept wide into it) and the 808s (no Q15 copy any more). Same sound (A/B differs ~-77 dB). Grit > 3 kHz on a MONO at CUT 4: ~70 -> ~82 dB under; a closed 808 kick tail now dies to exactly 0. tools/build.py: -(16000 << 8) allowed (looks like a ROM address) | shared |
