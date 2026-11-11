# Elite -> FM-1 sync list

Every sound fix made on the smk37 branch, and whether the FM-1 build gets it for free.
shared = engine/mix code both builds use (comes with the merge); port = needs its own FM-1 change.

| Date | Fix | FM-1 |
|------|-----|------|
| 2026-11-11 | tools/snd: rec_dev.py (record the device over USB audio + MIDI), analyze.py (level, bands) | works on both |
| 2026-11-11 | FM BD starting sound: TUNE 0 -> -27 (~49 Hz, was 66 Hz), DEC 100 -> 110 (eng_digital.c preset) | shared |
