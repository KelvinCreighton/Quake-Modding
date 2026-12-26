#!/usr/bin/env python3
"""Makes the patch of ice that the freeze gun leaves on the map, and its sounds.

    python3 src/tools/make_ice.py          (needs numpy)

Writes src/shatteredvoid/gfx/minimods/ice_patch.tga and src/shatteredvoid/sound/minimods/ice_*.wav,
which are committed.
"""
import os
import struct
import wave
import numpy as np

SIZE = 512
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../shatteredvoid/gfx/minimods/ice_patch.tga")
rng = np.random.default_rng(5)
yy, xx = np.meshgrid(np.arange(SIZE), np.arange(SIZE), indexing="ij")
px, py = (xx + 0.5) / SIZE * 2 - 1, (yy + 0.5) / SIZE * 2 - 1
r = np.hypot(px, py)

# plates: every point belongs to the nearest seed, cracks are where two are equally near
seeds = rng.uniform(-1.1, 1.1, (210, 2))
d = np.sort(np.hypot(px[..., None] - seeds[:, 0], py[..., None] - seeds[:, 1]), -1)
which = np.argmin(np.hypot(px[..., None] - seeds[:, 0], py[..., None] - seeds[:, 1]), -1)
crack = np.clip(1 - (d[..., 1] - d[..., 0]) / 0.013, 0, 1)
plate = rng.uniform(0, 1, len(seeds))[which]

# the edge: points of different lengths
angle = np.arctan2(py, px)
edge = np.full_like(r, 0.60)
for a, length, width in zip(rng.uniform(-np.pi, np.pi, 60), rng.uniform(0.68, 0.97, 60), rng.uniform(0.04, 0.13, 60)):
    off = np.abs((angle - a + np.pi) % (2 * np.pi) - np.pi)
    edge = np.maximum(edge, 0.60 + (length - 0.60) * np.clip(1 - off / width, 0, 1))
inside = np.clip((edge - r) / 0.03, 0, 1)
rim = np.clip(1 - np.abs(edge - r - 0.025) / 0.03, 0, 1)

grain = rng.uniform(0, 1, (SIZE, SIZE))
light = np.clip(0.66 + 0.2 * plate + 0.3 * crack + 0.22 * rim + 0.06 * grain, 0, 1)
alpha = inside * np.clip(0.56 + 0.22 * plate + 0.35 * crack + 0.3 * rim, 0, 0.95)
rgba = np.stack([light ** 1.7 * 232, light ** 1.15 * 246, np.clip(light * 268, 0, 255), alpha * 255], -1)
rgba = (np.round(rgba / 8) * 8).clip(0, 255).astype(np.uint8)          # fewer shades: packs smaller
with open(OUT, "wb") as f:
    f.write(struct.pack("<3B2HB4H2B", 0, 0, 2, 0, 0, 0, 0, 0, SIZE, SIZE, 32, 8) + rgba[::-1][:, :, [2, 1, 0, 3]].tobytes())

# sounds: many tiny cracks. Creeping ice slows down, a crushed crystal is one crunch
RATE = 22050


def cracks(name, seconds, count, spread, low, high, level):
    n = int(seconds * RATE)
    x = np.zeros(n)
    for _ in range(count):
        at, m = int(rng.exponential(spread) * RATE), int(rng.uniform(0.004, 0.022) * RATE)
        if at + m >= n:
            continue
        t = np.arange(m) / RATE
        hz = rng.uniform(low, high)
        g = (np.sin(2 * np.pi * hz * t) + rng.normal(size=m) * 0.7) * np.exp(-t * 6 * RATE / m)
        x[at:at + m] += g * rng.uniform(0.15, 1) ** 2
    x = x / np.abs(x).max() * level
    x[-400:] *= np.linspace(1, 0, 400)
    with wave.open(os.path.join(os.path.dirname(OUT), "../../sound/minimods", name), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes((x * 32767).astype("<i2").tobytes())


cracks("ice_creep.wav", 1.5, 150, 0.38, 1400, 6500, 0.5)
cracks("ice_crunch.wav", 0.3, 45, 0.045, 1800, 7500, 0.45)
