"""Makes the pictures and sounds of Slag Works. Everything is computed here, nothing
comes from id's files. Results in src/slagworks/mod/ are committed.

    python3 src/slagworks/tools/make_assets.py          (needs numpy)"""
import os
import struct
import wave
import numpy as np

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../mod")
rng = np.random.default_rng(11)
RATE = 22050


def clouds(h, w, size, power=1.0):
    """Soft noise that repeats, about `size` = (y, x) pixels per blob, 0-1"""
    fy, fx = np.fft.fftfreq(h)[:, None] * size[0], np.fft.rfftfreq(w)[None, :] * size[1]
    x = np.fft.irfft2(np.fft.rfft2(rng.normal(size=(h, w))) * np.exp(-(fy ** 2 + fx ** 2) * 2 * power), (h, w))
    return (x - x.min()) / (x.max() - x.min())


def tga(name, rgb):
    a = (np.clip(rgb, 0, 1) * 255).astype("u1")
    with open(os.path.join(OUT, "textures/slagworks", name + ".tga"), "wb") as f:
        f.write(struct.pack("<BBBHHBHHHHBB", 0, 0, 2, 0, 0, 0, 0, 0, a.shape[1], a.shape[0], 24, 0))        # (Quake 3 wants the bottom row first)
        f.write(a[::-1, :, ::-1].tobytes())


def mix(a, b, k):
    return a + (b - a) * k[..., None]


C = lambda *v: np.array(v, float)
y, x = np.mgrid[0:128, 0:128].astype(float)

# the belt: rubber with ribs, and arrows that point along +x
grain = clouds(128, 128, (2, 2)) * 0.5 + clouds(128, 128, (12, 12)) * 0.5
rgb = mix(np.broadcast_to(C(.10, .10, .11), (128, 128, 3)), C(.22, .21, .21), grain)
rib = (x % 16) < 3
rgb = rgb * np.where(rib, 1.7, 1.0)[..., None]
along = (x + np.abs(y - 63.5) * 0.8) % 128
arrow = (along > 70) & (along < 96) & (np.abs(y - 63.5) < 44)
rgb = mix(rgb, C(.85, .55, .08), np.where(arrow, np.clip(grain * 2.2 - .35, 0, .9), 0))
rgb = rgb * np.where((y < 5) | (y > 122), .5, 1)[..., None]
tga("belt", rgb)

# black and yellow
wear = clouds(128, 128, (5, 5))
stripe = ((x + y) % 64) < 32
rgb = np.where(stripe[..., None], C(.72, .50, .06), C(.07, .07, .07))
tga("hazard", mix(rgb, C(.25, .16, .11), np.clip(wear * 3 - 1.7, 0, 1)) * (.75 + .4 * clouds(128, 128, (2, 9)))[..., None])

# molten metal: a hot skin with dark crust on it, and the same falling down
hot = lambda k: np.stack([np.clip(k * 1.9 + .25, 0, 1), np.clip(k * 1.5 - .25, 0, 1), np.clip(k * 1.6 - .95, 0, 1)], -1)
k = 1 - np.abs(clouds(128, 128, (26, 26)) * 2 - 1) * 1.5
tga("molten", hot(np.clip(k * .8 + clouds(128, 128, (6, 6)) * .3, 0, 1)))
tga("pour", hot(clouds(128, 128, (90, 7)) * .75 + clouds(128, 128, (30, 3)) * .4))


def save(name, x, level):
    x = x / np.abs(x).max() * level
    with wave.open(os.path.join(OUT, "sound/slagworks", name + ".wav"), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes((x * 32767).astype("<i2").tobytes())


def noise(n, low, high):
    f = np.fft.rfft(rng.normal(size=n))
    hz = np.fft.rfftfreq(n, 1 / RATE)
    a = np.fft.irfft(f / (1 + (low / np.maximum(hz, 1)) ** 4) / (1 + (hz / high) ** 4), n)
    return a / np.abs(a).max()


# a press comes down: a thud, and the metal rings
n = int(1.3 * RATE)
t = np.arange(n) / RATE
ring = sum(np.sin(2 * np.pi * hz * t + hz) * np.exp(-t * d) * a
           for hz, d, a in ((173, 5, .5), (291, 6, .4), (457, 8, .35), (743, 10, .3), (1291, 14, .25), (2130, 20, .2)))
thud = np.sin(2 * np.pi * (48 * t + 4 * np.exp(-t * 18))) * np.exp(-t * 9) * 1.6
save("slam", thud + ring + noise(n, 200, 5000) * np.exp(-t * 32) * 1.2, .9)
# the metal is about to come
n = int(1.1 * RATE)
t = np.arange(n) / RATE
save("hiss", noise(n, 900, 6000) * np.clip(t * 4, 0, 1) * np.clip((1.1 - t) * 5, 0, 1)
     + np.sin(2 * np.pi * 660 * t) * ((t * 6) % 1 < .5) * .35, .6)
