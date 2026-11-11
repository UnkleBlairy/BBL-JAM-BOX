"""Record the device's USB audio while playing notes over USB MIDI (Windows Python).
py rec_dev.py OUTDIR [notes]   -> OUTDIR/trkN.wav for tracks 1-6 (MIDI ch 1-6), plus silence.wav"""
import sys, os, time, wave, numpy as np, sounddevice as sd, mido
out = sys.argv[1]; os.makedirs(out, exist_ok=True)
SR = 44100
dev = next(i for i, d in enumerate(sd.query_devices())
           if 'LOOM' in d['name'] and d['max_input_channels'] >= 2
           and 'WASAPI' in sd.query_hostapis(d['hostapi'])['name'])
port = mido.open_output(next(n for n in mido.get_output_names() if 'Felucca' in n))
def save(name, x):
    with wave.open(os.path.join(out, name), 'wb') as w:
        w.setnchannels(2); w.setsampwidth(2); w.setframerate(SR)
        w.writeframes(np.clip(x, -32768, 32767).astype('<i2').tobytes())
def take(ch, note, secs=2.5, hold=0.25):
    rec = sd.rec(int(SR * secs), samplerate=SR, channels=2, dtype='int16', device=dev)
    time.sleep(0.3)
    if ch is not None:
        port.send(mido.Message('note_on', channel=ch, note=note, velocity=100))
        time.sleep(hold)
        port.send(mido.Message('note_off', channel=ch, note=note))
    sd.wait(); return rec
save('silence.wav', take(None, 0))
notes = [int(n) for n in sys.argv[2].split(',')] if len(sys.argv) > 2 else [36, 50, 84, 72, 48, 60]
for t in range(6):
    save('trk%d.wav' % (t + 1), take(t, notes[t]))
    time.sleep(0.5)
print('done', out)
