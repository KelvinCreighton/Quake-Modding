#!/usr/bin/env python3
"""Makes the patch of ice that the freeze gun leaves on the map.

    python3 src/tools/make_ice.py          (needs numpy)

Writes src/minimods/gfx/minimods/ice_patch.tga, which is committed.
"""
import os
import struct
import numpy as np

SIZE = 256
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../minimods/gfx/minimods/ice_patch.tga")
rng = np.random.default_rng(5)
yy, xx = np.meshgrid(np.arange(SIZE), np.arange(SIZE), indexing="ij")
px, py = (xx + 0.5) / SIZE * 2 - 1, (yy + 0.5) / SIZE * 2 - 1
r = np.hypot(px, py)

# plates: every point belongs to the nearest seed, cracks are where two are equally near
seeds = rng.uniform(-1.1, 1.1, (46, 2))
d = np.sort(np.hypot(px[..., None] - seeds[:, 0], py[..., None] - seeds[:, 1]), -1)
which = np.argmin(np.hypot(px[..., None] - seeds[:, 0], py[..., None] - seeds[:, 1]), -1)
crack = np.clip(1 - (d[..., 1] - d[..., 0]) / 0.028, 0, 1)
plate = rng.uniform(0, 1, len(seeds))[which]

# the edge: points of different lengths
angle = np.arctan2(py, px)
edge = np.full_like(r, 0.60)
for a, length, width in zip(rng.uniform(-np.pi, np.pi, 34), rng.uniform(0.68, 0.97, 34), rng.uniform(0.07, 0.2, 34)):
    off = np.abs((angle - a + np.pi) % (2 * np.pi) - np.pi)
    edge = np.maximum(edge, 0.60 + (length - 0.60) * np.clip(1 - off / width, 0, 1))
inside = np.clip((edge - r) / 0.07, 0, 1)
rim = np.clip(1 - np.abs(edge - r - 0.05) / 0.05, 0, 1)

grain = rng.uniform(0, 1, (SIZE, SIZE))
light = np.clip(0.66 + 0.2 * plate + 0.3 * crack + 0.22 * rim + 0.06 * grain, 0, 1)
alpha = inside * np.clip(0.50 + 0.2 * plate + 0.35 * crack + 0.3 * rim, 0, 0.95)
rgba = np.stack([light ** 1.7 * 232, light ** 1.15 * 246, np.clip(light * 268, 0, 255), alpha * 255], -1)
rgba = (np.round(rgba / 8) * 8).clip(0, 255).astype(np.uint8)          # fewer shades: packs smaller
with open(OUT, "wb") as f:
    f.write(struct.pack("<3B2HB4H2B", 0, 0, 2, 0, 0, 0, 0, 0, SIZE, SIZE, 32, 8) + rgba[::-1][:, :, [2, 1, 0, 3]].tobytes())
