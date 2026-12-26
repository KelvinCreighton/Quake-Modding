"""Makes the pictures and sounds of Grave Moon. Everything is computed here, nothing comes from
id's files. Results in src/gravemoon/mod/ are committed. (Still the plain test look.)

    python3 src/gravemoon/tools/make_assets.py          (needs numpy and PIL)"""
import os
import struct
import wave
import numpy as np
from PIL import Image, ImageFilter

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../mod")
rng = np.random.default_rng(13)
RATE = 22050
C = lambda *v: np.array(v, float)


def clouds(h, w, size):
    """Soft noise that repeats, about `size` pixels per blob, 0-1"""
    fy, fx = np.fft.fftfreq(h)[:, None] * size, np.fft.rfftfreq(w)[None, :] * size
    a = np.fft.irfft2(np.fft.rfft2(rng.normal(size=(h, w))) * np.exp(-(fy ** 2 + fx ** 2) * 2), (h, w))
    return (a - a.min()) / (a.max() - a.min())


def tga(path, rgb, alpha=None):
    a = rgb if alpha is None else np.concatenate([rgb, alpha[..., None]], -1)
    a = (np.clip(a, 0, 1) * 255).astype("u1")
    path = os.path.join(OUT, "textures/gravemoon", path + ".tga")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(struct.pack("<BBBHHBHHHHBB", 0, 0, 2, 0, 0, 0, 0, 0, a.shape[1], a.shape[0], 24 if alpha is None else 32, 0 if alpha is None else 8))
        f.write(a[::-1][..., [2, 1, 0] + ([] if alpha is None else [3])].tobytes())


def mix(a, b, k):
    return a + (b - a) * np.asarray(k)[..., None]


N = 256
y, x = np.mgrid[0:N, 0:N].astype(float)
rough = lambda: clouds(N, N, 40) * .5 + clouds(N, N, 10) * .3 + clouds(N, N, 2) * .2

# earth, stone blocks, a paler stone for graves, bone-coloured blocks for below
g = rough()
tga("ground", mix(C(.10, .095, .10), C(.30, .28, .27), g))
row = (y // 64).astype(int)
bx = (x + row % 2 * 64) % 128
edge = np.minimum(np.minimum(y % 64, 64 - y % 64), np.minimum(bx, 128 - bx))
tone = np.array([[.85, 1.05], [1.1, .9], [.95, 1.0], [1.05, .88]])[row % 4, ((x + row % 2 * 64) // 128).astype(int) % 2]
s = mix(C(.17, .18, .21), C(.42, .43, .47), rough()) * tone[..., None]
tga("wall", s * np.clip(edge / 5, .3, 1)[..., None])
tga("stone", mix(C(.33, .34, .37), C(.60, .61, .63), rough()))
s = mix(C(.20, .18, .15), C(.45, .41, .33), rough()) * tone[..., None]
tga("crypt", s * np.clip(edge / 5, .3, 1)[..., None])
tga("candle", mix(C(.35, .9, .25), C(.8, 1, .6), clouds(64, 64, 20)))

# mould on the dead (see-through), a cold glow on skeletons
k = np.clip(clouds(N, N, 22) * 1.8 - .55, 0, 1)
tga("rot", mix(C(.16, .24, .08), C(.36, .10, .08), np.clip(clouds(N, N, 30) * 3 - 1.7, 0, 1)) * (.6 + .6 * clouds(N, N, 5))[..., None], .35 + .5 * k)
tga("soul", mix(C(.0, .02, .0), C(.10, .30, .08), clouds(N, N, 26) ** 2))
yy, xx = np.mgrid[0:32, 0:32] - 15.5
r = np.hypot(xx, yy) / 15.5
tga("eye", np.repeat(np.clip(1 - r, 0, 1)[..., None] ** 1.6, 3, -1))
yy, xx = np.mgrid[0:64, 0:64] - 31.5
r = np.hypot(xx, yy) / 31.5
tga("dust", np.ones((64, 64, 3)) * .5, np.clip(1 - r, 0, 1) * (.4 + .6 * clouds(64, 64, 14)))

# the sky: stars, and a huge moon in the south
F = 512
v, u = np.mgrid[0:F, 0:F] / (F - 1) * 2 - 1
sides = {"rt": lambda a, b: (np.ones_like(a), -a, -b), "lf": lambda a, b: (-np.ones_like(a), a, -b), "bk": lambda a, b: (a, np.ones_like(a), -b),
         "ft": lambda a, b: (-a, -np.ones_like(a), -b), "up": lambda a, b: (b, -a, np.ones_like(a)), "dn": lambda a, b: (-b, -a, -np.ones_like(a))}
stars = rng.normal(size=(900, 3))
stars /= np.linalg.norm(stars, axis=1)[:, None]
moon = C(-.35, -.8, .42)
moon /= np.linalg.norm(moon)
mu = np.cross(moon, C(0, 0, 1)); mu /= np.linalg.norm(mu)
mv = np.cross(mu, moon)
spots = clouds(512, 512, 60) * .7 + clouds(512, 512, 16) * .3
os.makedirs(os.path.join(OUT, "env"), exist_ok=True)
for name, f in sides.items():
    d = np.stack(f(u, v), -1)
    d /= np.linalg.norm(d, axis=-1)[..., None]
    img = mix(C(.055, .075, .085), C(.012, .012, .035), np.clip(d[..., 2] * 1.6 + .2, 0, 1))
    for st in stars:
        c = d @ st
        img += (np.clip((c - .999985) / .000015, 0, 1) * rng.uniform(.3, 1))[..., None]
    a, b, c = d @ mu, d @ mv, d @ moon
    rr = np.where(c > 0, np.hypot(a, b), 9) / .36
    tex = spots[(np.clip(b / .36, -1, 1) * 200 + 256).astype(int), (np.clip(a / .36, -1, 1) * 200 + 256).astype(int)]
    ball = mix(C(.50, .55, .42), C(.95, 1, .80), np.clip(tex * 1.6 - .3, 0, 1)) * np.sqrt(np.clip(1.08 - rr ** 2, 0, 1))[..., None]
    img = mix(img, ball, np.clip((1 - rr) * 120, 0, 1)) + (np.clip(1.9 - rr, 0, 1) ** 3 * (rr > 1) * .25)[..., None] * C(.7, .9, .6)
    Image.fromarray((np.clip(img, 0, 1) * 255).astype("u1")).save(os.path.join(OUT, "env/gravemoon_%s.jpg" % name), quality=90)


# ------------------------------------------------------------ sounds
def wav(name, a, peak=.8):
    a = a / np.abs(a).max() * peak
    n = min(400, len(a) // 4)
    a[-n:] *= np.linspace(1, 0, n)
    p = os.path.join(OUT, "sound/gravemoon", name + ".wav")
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with wave.open(p, "wb") as f:
        f.setnchannels(1); f.setsampwidth(2); f.setframerate(RATE)
        f.writeframes((a * 32767).astype("<i2").tobytes())


def band(a, lo, hi):
    f = np.fft.rfft(a)
    q = np.fft.rfftfreq(len(a), 1 / RATE)
    return np.fft.irfft(f * np.exp(-np.clip(lo - q, 0, None) / (lo * .3)) * np.exp(-np.clip(q - hi, 0, None) / (hi * .3)), len(a))


def groan(secs, pitch, bend):
    t = np.arange(int(secs * RATE)) / RATE
    k = t / secs
    f = pitch * (1 + bend * np.sin(k * np.pi) + .03 * np.sin(t * 31) + .05 * band(rng.normal(size=len(t)), 1, 12) * 20)
    ph = np.cumsum(f) / RATE
    voice = 2 * (ph % 1) - 1
    voice += .5 * (2 * (ph * .5 % 1) - 1)                   # a rattle an octave below
    out = 0
    for lo, hi, g in ((300, 520, 1), (750, 1000, .55), (2100, 2500, .16)):
        out = out + band(voice, lo, hi) * g
    return (out + band(rng.normal(size=len(t)), 500, 1800) * .12) * np.sin(np.clip(k * 1.05, 0, 1) * np.pi) ** .6


wav("groan1", groan(1.5, 78, .25))
wav("groan2", groan(2.1, 64, -.2))
wav("groan3", groan(1.1, 95, .4))
t = np.arange(int(.35 * RATE)) / RATE
wav("claw", band(rng.normal(size=len(t)), 700, 3000) * np.exp(-((t - .06) / .035) ** 2) + 1.4 * band(rng.normal(size=len(t)), 80, 500) * np.exp(-np.clip(t - .1, 0, 1) * 22) * (t > .1))
t = np.arange(int(1.9 * RATE)) / RATE
crumbs = sum(np.roll(band(rng.normal(size=len(t)), 300, 1500) * np.exp(-t * 40), int(p * RATE)) for p in rng.uniform(0, 1.3, 26))
wav("rise", crumbs + band(rng.normal(size=len(t)), 60, 220) * np.sin(np.clip(t / 1.9, 0, 1) * np.pi) * .9)
