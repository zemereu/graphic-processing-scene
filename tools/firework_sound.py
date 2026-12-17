# usage: python tools/firework_sound.py sounds/firework.wav
# a firework bang: a low thump, the crack of the burst, then a crackle that dies away (22050 Hz mono)
import wave, sys
import numpy as np
rate = 22050
t = np.arange(int(rate * 2.6)) / rate
rng = np.random.default_rng(7)
noise = rng.standard_normal(len(t))
def lowpass(x, a):
    y = np.empty_like(x); acc = 0.0
    for i, v in enumerate(x):
        acc += a * (v - acc); y[i] = acc
    return y
thump = lowpass(noise, 0.04) * np.exp(-t * 9.0) * 6.0 + np.sin(2 * np.pi * 55 * t) * np.exp(-t * 12.0) * 0.7
crack = noise * np.exp(-t * 45.0) * 0.9
crackle = np.zeros_like(t)
for _ in range(140):   # short clicks scattered over the next two seconds, fewer and softer later
    start = 0.15 + rng.exponential(0.45)
    if start > 2.4: continue
    i = int(start * rate); n = int(0.004 * rate)
    crackle[i:i + n] += rng.standard_normal(min(n, len(t) - i)) * np.exp(-np.arange(min(n, len(t) - i)) / (0.0012 * rate)) * 0.5 * np.exp(-start * 1.3)
echo = np.zeros_like(t); d = int(0.35 * rate)
mix = thump + crack + crackle
echo[d:] = lowpass(mix, 0.1)[:-d] * 0.25
out = mix + echo
out *= np.minimum(1.0, (len(t) - np.arange(len(t))) / (0.2 * rate))   # fade the very end
out = out / np.max(np.abs(out)) * 0.9
w = wave.open(sys.argv[1], "wb"); w.setnchannels(1); w.setsampwidth(2); w.setframerate(rate)
w.writeframes((out * 32767).astype(np.int16).tobytes()); w.close()
