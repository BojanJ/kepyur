#!/usr/bin/env python3
"""The Python against itself (the bar check_frontend.py holds the native front end to): frames decoded from
chunks shifted by 0.13 s against spike/out/ref. Slow (about a minute per recording); run by hand from the repo root:

    python3 native/tests/python_self.py NAME
"""
import os, sys
sys.path.insert(0, 'spike')
import numpy as np
np.save = lambda *a, **k: None  # do not cache the shifted chunks in rec/
import thumb, ofdm
name = sys.argv[1]
path = f'spike/rec/{name}.cs16'
pattern = np.load('spike/xor_pattern.npy')
seconds = os.path.getsize(path) / 4 / 40e6
alt = []
for start in np.arange(0.18, seconds - 0.27, 0.26):
    Z = ofdm.symbols(ofdm.load27(path, start=round(float(start), 2)))[0]
    E, ph = ofdm.equalize(Z), ofdm.pilot_phase(Z)
    q = ofdm.decide(E)
    for i in ofdm.frame_starts(E[:, ofdm.DATA]):
        if i >= 0 and i + ofdm.FRAME <= len(q):
            f = thumb.stream_bits(q[i:i + ofdm.FRAME], ph[i:i + ofdm.FRAME], pattern)
            if len(f) == thumb.STREAM:
                alt.append((f.astype(np.uint8) << np.arange(4, dtype=np.uint8)).sum(1, dtype=np.uint8))
ref = np.fromfile(f'spike/out/ref/{name}.cells', np.uint8).reshape(-1, thumb.STREAM)
car = np.fromfile(f'spike/out/ref/{name}.carrier', np.int16).reshape(-1, thumb.STREAM)
out = []
for a in alt:
    best = max(range(len(ref)), key=lambda j: (a == ref[j]).mean())
    notch = (car[best] >= 64) & (car[best] <= 80)
    s = (a == ref[best])[~notch].mean()
    if s >= 0.8: out.append(s)  # the same frame, as check_frontend.py counts it
print(f'{name}: python vs python, {len(out)} frames, equal {np.mean(out)*100:.3f} % outside 64-80; per frame {np.round(out, 4).tolist()}')
