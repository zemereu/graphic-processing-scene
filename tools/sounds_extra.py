"""Synthesizes the sounds that are not recordings: the bell of the palace tower (sounds/bell.wav) and a
tawny owl's call (sounds/owl.wav). 22050 Hz, mono, 16 bit, like the others.

python tools/sounds_extra.py
"""
import wave

import numpy as np

RATE = 22050
rng = np.random.default_rng(5)


def save(path, x):
    x = x / np.max(np.abs(x)) * 0.9
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes((x * 32767).astype(np.int16).tobytes())


def bell(seconds=6.0, fundamental=196.0):
    """A big bell struck once: its partials (hum, prime, tierce, quint, nominal...) out of tune with each
    other as in a real bell, each fading at its own rate, the high ones first; a short knock at the strike."""
    t = np.arange(int(seconds * RATE)) / RATE
    partials = [(0.5, 0.55, 0.35), (1.0, 1.0, 0.6), (1.19, 0.65, 0.9), (1.5, 0.45, 1.2), (2.0, 0.8, 1.0),
                (2.51, 0.35, 1.8), (2.66, 0.3, 2.0), (3.01, 0.25, 2.4), (4.17, 0.18, 3.2), (5.43, 0.1, 4.5)]
    x = np.zeros_like(t)
    for ratio, amplitude, decay in partials:
        f = fundamental * ratio
        beat = 1.0 + 0.04 * np.sin(2 * np.pi * (0.7 + ratio * 0.3) * t)   # the slow beating of a real bell
        x += amplitude * beat * np.sin(2 * np.pi * f * t + rng.uniform(0, 6.28)) * np.exp(-t * decay * 0.55)
    knock = rng.normal(0, 1, len(t)) * np.exp(-t * 60.0)
    knock = np.convolve(knock, np.ones(6) / 6, mode="same")
    x += 0.5 * knock
    attack = np.clip(t / 0.004, 0, 1)
    return x * attack


def hoot(start, length, f0, f1, t):
    """One hoot: a breathy tone gliding from f0 to f1, swelling and fading."""
    local = t - start
    inside = (local >= 0) & (local < length)
    u = np.clip(local / length, 0, 1)
    f = f0 + (f1 - f0) * u
    phase = 2 * np.pi * np.cumsum(f) / RATE
    vibrato = 1.0 + 0.08 * np.sin(2 * np.pi * 9.0 * local)
    envelope = np.sin(np.pi * u) ** 1.5 * inside
    tone = np.sin(phase) + 0.25 * np.sin(2 * phase)
    # breath: noise in a narrow band around the tone (slow noise times the tone)
    breath = np.convolve(rng.normal(0, 1, len(t)), np.ones(200) / 200, mode="same") * 8.0
    return envelope * vibrato * (tone * (1.0 + 0.3 * breath))


def owl():
    """The tawny owl's call: a long hoo, a pause, then a quavering hoo-hoo-hooo."""
    t = np.arange(int(4.2 * RATE)) / RATE
    x = hoot(0.05, 0.75, 420, 390, t)
    x += 0.8 * hoot(1.7, 0.18, 400, 410, t)
    x += 0.85 * hoot(1.95, 0.2, 410, 420, t)
    long = hoot(2.25, 1.1, 430, 380, t)
    tremolo = 0.65 + 0.35 * np.sin(2 * np.pi * 11.0 * (t - 2.25))
    x += long * tremolo
    # a little room: the night air between the trees
    echo = np.zeros_like(x)
    d = int(0.09 * RATE)
    echo[d:] = x[:-d] * 0.25
    return x + echo


save("sounds/bell.wav", bell())
save("sounds/owl.wav", owl())
print("sounds/bell.wav, sounds/owl.wav")
