#!/usr/bin/env python3
"""Makes the sounds of the breakable map (cg_break.c): stone that cracks, starts to
fall, and crashes; the hum of the lasers that repair it, and a piece that's back. All computed here. Results in src/shatteredvoid/sound/break/ are committed.

    python3 src/tools/make_break_sounds.py          (needs numpy)"""
import os
import wave
import numpy as np

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../shatteredvoid/sound/break")
RATE = 22050
rng = np.random.default_rng(7)


def noise(n, low, high):
    """Noise with only the frequencies between low and high"""
    f = np.fft.rfft(rng.normal(size=n))
    hz = np.fft.rfftfreq(n, 1 / RATE)
    f *= 1 / (1 + (low / np.maximum(hz, 1)) ** 4) / (1 + (hz / high) ** 4)
    x = np.fft.irfft(f, n)
    return x / np.abs(x).max()


def grains(seconds, count, first, spread, low, high, length):
    """Many small knocks: rubble"""
    n = int(seconds * RATE)
    x = np.zeros(n)
    for _ in range(count):
        at = int((first + rng.exponential(spread)) * RATE)
        m = int(length * RATE * rng.uniform(0.5, 1.5))
        if at + m >= n:
            continue
        hz = rng.uniform(low, high)
        g = noise(m, hz * 0.6, hz * 1.6) * np.exp(-np.arange(m) / m * 6)
        x[at:at + m] += g * rng.uniform(0.2, 1)
    return x


def save(name, x, level):
    x = x / np.abs(x).max() * level
    x[-400:] *= np.linspace(1, 0, 400)
    with wave.open(os.path.join(OUT, name + ".wav"), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes((x * 32767).astype("<i2").tobytes())


os.makedirs(OUT, exist_ok=True)
for k in range(3):
    n = int(0.55 * RATE)
    t = np.arange(n) / RATE
    snap = noise(n, 700, 5200 - k * 900) * np.exp(-t * 45)
    body = noise(n, 90, 500 + 90 * k) * np.exp(-t * 16)
    save("crack%d" % (k + 1), snap + body * 0.8 + grains(0.55, 16, 0.04, 0.12, 700, 2600, 0.03) * 0.45, 0.6)
n = int(1.3 * RATE)
t = np.arange(n) / RATE
groan = noise(n, 50, 190) * np.minimum(t / 0.25, 1) * np.exp(-t * 1.6)
save("fall", groan + grains(1.3, 45, 0.02, 0.4, 400, 1900, 0.04) * 0.5, 0.75)
n = int(2.2 * RATE)
t = np.arange(n) / RATE
boom = noise(n, 28, 130) * np.exp(-t * 4) * 1.4 + noise(n, 120, 2400) * np.exp(-t * 9)
save("crash", boom + grains(2.2, 120, 0.03, 0.45, 300, 2200, 0.05) * 0.55, 0.95)

# the hum goes round and round: whole numbers of waves, and no fade
n = RATE
t = np.arange(n) / RATE
hum = sum(np.sin(2 * np.pi * hz * t + k) * a for k, (hz, a) in enumerate(((110, 1), (220, .6), (331, .35), (662, .3), (1318, .12))))
hum *= 1 + 0.35 * np.sin(2 * np.pi * 9 * t)
hum = hum / np.abs(hum).max() * 0.35
with wave.open(os.path.join(OUT, "laser.wav"), "wb") as w:
    w.setnchannels(1)
    w.setsampwidth(2)
    w.setframerate(RATE)
    w.writeframes((hum * 32767).astype("<i2").tobytes())
n = int(0.28 * RATE)
t = np.arange(n) / RATE
save("mend", np.sin(2 * np.pi * (420 * t + 1500 * t * t)) * np.exp(-t * 14) + noise(n, 1500, 5000) * np.exp(-t * 40) * 0.5, 0.3)
