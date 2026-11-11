"""Measure WAVs: peak dBFS, loudness (RMS dB over the loud part), share of energy per band, clipped samples.
python3 analyze.py file.wav ..."""
import sys, wave, numpy as np
B = [(20, 60), (60, 120), (120, 250), (250, 1000), (1000, 4000), (4000, 10000), (10000, 22000)]
def load(p):
    w = wave.open(p); sr = w.getframerate(); n = w.getnchannels()
    x = np.frombuffer(w.readframes(w.getnframes()), '<i2').astype(float).reshape(-1, n) / 32768
    return x.mean(1), sr, x
print('%-14s %6s %6s %5s  ' % ('file', 'peak', 'rms', 'clip') + ' '.join('%5d' % b[0] for b in B))
for p in sys.argv[1:]:
    m, sr, x = load(p)
    pk = 20 * np.log10(np.abs(x).max() + 1e-9)
    e = m ** 2; win = int(sr * 0.3); i = np.argmax(np.convolve(e, np.ones(win), 'same'))
    seg = m[max(0, i - win // 2): i + win // 2]
    rms = 10 * np.log10(np.mean(seg ** 2) + 1e-12)
    clip = int((np.abs(x) > 0.995).sum())
    f = np.fft.rfftfreq(len(m), 1 / sr); s = np.abs(np.fft.rfft(m)) ** 2; tot = s.sum() + 1e-20
    sh = ['%5.0f' % (100 * s[(f >= a) & (f < b)].sum() / tot) for a, b in B]
    print('%-14s %6.1f %6.1f %5d  ' % (p.split('/')[-1], pk, rms, clip) + ' '.join(sh))
