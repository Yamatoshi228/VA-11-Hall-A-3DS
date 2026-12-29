#!/usr/bin/env python3
"""Cuts the menu's tune out of a decoded song: menu_tune.py <song.wav> <about where, s> <out.wav>
The 3DS menu plays at most 3 seconds: this takes 2.9, from the strongest hit near the given place, and lets it fade away."""
import sys, struct, wave
import numpy as np
b = open(sys.argv[1], 'rb').read(); at = float(sys.argv[2]); i = b.find(b'data') + 8
assert struct.unpack_from('<HHI', b, 20) == (1, 2, 44100), 'needs 16-bit stereo at 44.1 kHz'
a = np.frombuffer(b[i:i + (len(b) - i) // 4 * 4], '<i2').reshape(-1, 2).astype(float); R = 44100
lo = int((at - 0.6) * R); seg = np.abs(a[lo:lo + int(1.2 * R)]).mean(1); h = 220
e = np.array([seg[k:k + h * 6].mean() / (seg[max(0, k - h * 12):k].mean() + 60) for k in range(h * 12, len(seg) - h * 6, h)])
s = lo + h * 12 + int(e.argmax()) * h - 200
c = a[s:s + int(2.9 * R)].copy(); n = len(c)
c[:200] *= np.linspace(0, 1, 200)[:, None]; f = int(0.7 * R); c[-f:] *= (np.cos(np.linspace(0, np.pi, f)) / 2 + .5)[:, None]
c *= min(26000 / np.abs(c).max(), 5200 / np.sqrt((c ** 2).mean()))
with wave.open(sys.argv[3], 'wb') as w: w.setnchannels(2); w.setsampwidth(2); w.setframerate(R); w.writeframes(np.round(c).astype('<i2').tobytes())
print('tune: from %.2f s, %.2f s long, peak %d, loudness %d' % (s / R, n / R, np.abs(c).max(), np.sqrt((c ** 2).mean())))
