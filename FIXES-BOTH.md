# Fixes for both machines

Bug fixes made on the Elite's branch (smk37) that the FM-1 needs too, and fixes made for the FM-1 that the Elite needs.
Each is its own commit, so it can be copied across. Tick it when it's on main.

## Waiting to go to the FM-1 (main)

- [ ] FM SYN: MIX clicks when turned (eng_digital.c syn_render; MIX now glides, ~60 ms). Confirmed on the Elite 2026-11-07.
- [ ] SEQ's picking pop-up came back by itself while SEQ was still held, covering PARAM / LOCKS and catching the next knob turn (ui_input.c hint_poll, seq_used). Waiting on the Elite's test.
- [ ] PARAM / LOCKS: a key held stopped the next key from sounding (every key plays the same note; seq.c key_on now restarts it). Waiting on the Elite's test.
- [ ] PARAM: the knob it sets goes back to the sound's own value when PARAM ends (ui_input.c par_poll). Blair's ask: a cutoff stayed dull. Waiting on the Elite's test.
- [ ] Live recording: a note plays back as long as it was held (seq.c rec_release / seq_step; the step's unused hit byte holds where the key went up, in 16ths). Measured in the emulator: held 0.23..4.64 steps plays back within ~0.05 of a step. Waiting on the Elite's test.
