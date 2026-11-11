"""Compare the mix before (F.pre) and after (F) the output stage, from emu_shot bwav:F,ms.
Gain change and how much the stage adds that isn't the input (distortion), in dB under the signal."""
import sys, numpy as np
def db(v): return 20 * np.log10(v + 1e-12)
print('%-12s %7s %7s %7s %8s' % ('file', 'pre pk', 'out pk', 'out rms', 'added'))
for p in sys.argv[1:]:
    y = np.fromfile(p, np.float32).reshape(-1, 2)[:, 0]
    x = np.fromfile(p + '.pre', np.float32).reshape(-1, 2)[:, 0]
    n = min(len(x), len(y)); x, y = x[:n], y[:n]
    def hp(v):                                                     # ignore < 10 Hz (DC the output removes on purpose)
        F = np.fft.rfft(v); F[np.fft.rfftfreq(len(v), 1 / 44100) < 10] = 0; return np.fft.irfft(F, len(v))
    x, y = hp(x), hp(y)
    c = np.fft.irfft(np.fft.rfft(y, 2 * n) * np.conj(np.fft.rfft(x, 2 * n)))
    lag = int(np.argmax(np.r_[c[-4096:], c[:4096]])) - 4096          # the stage's delay (and the emulator's ring)
    x, y = (x[:n - lag], y[lag:]) if lag >= 0 else (x[-lag:], y[:n + lag])
    sc = y.max() and np.dot(x, y) / (np.dot(x, x) + 1e-20)   # best plain gain from in to out
    res = y - sc * x
    print('%-12s lag %5d %7.1f %7.1f %7.1f %8.1f' % (p.split('/')[-1], lag, db(abs(x).max()), db(abs(y).max()), db(np.sqrt((y**2).mean())),
          db(np.sqrt((res**2).mean())) - db(np.sqrt((y**2).mean()))))
