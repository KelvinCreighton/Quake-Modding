#!/usr/bin/env python3
"""Makes the frost you see when the freeze gun hits you: ice ferns growing in
from the edges of the screen, clear in the middle.

    python3 src/tools/make_frost.py          (needs numpy)

Writes src/shatteredvoid/gfx/minimods/frost.tga, which is committed.
"""
import os
import struct
import numpy as np

SIZE = 512
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../shatteredvoid/gfx/minimods/frost.tga")
rng = np.random.default_rng(11)
ice = np.zeros((SIZE, SIZE))


def line(x, y, angle, length, strength):
    """a needle that gets thinner; returns points along it"""
    t = np.arange(0, length, 0.5)
    px, py = x + np.cos(angle) * t, y + np.sin(angle) * t
    s = strength * (1 - 0.75 * t / length)
    ix, iy = np.floor(px).astype(int), np.floor(py).astype(int)
    fx, fy = px - ix, py - iy
    for dx, dy, w in ((0, 0, (1 - fx) * (1 - fy)), (1, 0, fx * (1 - fy)), (0, 1, (1 - fx) * fy), (1, 1, fx * fy)):
        ok = (ix + dx >= 0) & (ix + dx < SIZE) & (iy + dy >= 0) & (iy + dy < SIZE)
        np.maximum.at(ice, (iy[ok] + dy, ix[ok] + dx), (s * w ** 0.5)[ok])


def fern(x, y, angle, length, strength, depth):
    line(x, y, angle, length, strength)
    if depth == 0:
        return
    step = max(4.0, length / 16)
    for d in np.arange(step, length * 0.95, step):
        for side in (-1, 1):
            fern(x + np.cos(angle) * d, y + np.sin(angle) * d, angle + side * np.radians(60 + rng.uniform(-5, 5)),
                 (length - d) * rng.uniform(0.25, 0.5) + 2, strength * 0.8, depth - 1)


def noise(cells):
    g = rng.uniform(0, 1, (cells + 1, cells + 1))
    y, x = np.meshgrid(np.arange(SIZE) * cells / SIZE, np.arange(SIZE) * cells / SIZE, indexing="ij")
    i, j = y.astype(int), x.astype(int)
    fy, fx = (v * v * (3 - 2 * v) for v in (y - i, x - j))
    return (g[i, j] * (1 - fx) + g[i, j + 1] * fx) * (1 - fy) + (g[i + 1, j] * (1 - fx) + g[i + 1, j + 1] * fx) * fy


for k in range(76):
    side, p = k % 4, rng.uniform(0, SIZE)
    x, y, a = ((p, 0, 90), (SIZE, p, 180), (p, SIZE, 270), (0, p, 0))[side]
    fern(x, y, np.radians(a + rng.uniform(-38, 38)), rng.uniform(50, 175), rng.uniform(0.6, 1), 2)

yy, xx = np.meshgrid(np.arange(SIZE), np.arange(SIZE), indexing="ij")
edge = np.minimum(np.minimum(xx, SIZE - 1 - xx), np.minimum(yy, SIZE - 1 - yy)) / (SIZE / 2)     # 0 = edge, 1 = middle
rough = (noise(6) + noise(14) * 0.6 + noise(40) * 0.3) / 1.9
haze = np.clip(1 - (edge + (rough - 0.5) * 0.35) / 0.42, 0, 1) ** 1.3
fade = np.clip((0.78 - edge) / 0.4, 0, 1)
alpha = np.clip(haze * (0.62 + 0.3 * noise(90)) + ice * fade * 0.8, 0, 1)
light = np.clip(0.72 + ice * 0.4 - haze * 0.12, 0, 1)
rgba = np.stack([light * 215, light * 238, np.clip(light * 262, 0, 255), alpha * 255], -1)
rgba = (np.round(rgba / 8) * 8).clip(0, 255).astype(np.uint8)          # fewer shades: packs smaller

os.makedirs(os.path.dirname(OUT), exist_ok=True)
with open(OUT, "wb") as f:
    f.write(struct.pack("<3B2HB4H2B", 0, 0, 2, 0, 0, 0, 0, 0, SIZE, SIZE, 32, 8) + rgba[::-1][:, :, [2, 1, 0, 3]].tobytes())
