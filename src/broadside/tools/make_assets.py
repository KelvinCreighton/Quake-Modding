"""Makes the pictures, models and sounds of Broadside. Everything is computed here, nothing comes
from id's files. Results in src/broadside/mod/ are committed.

    python3 src/broadside/tools/make_assets.py          (needs numpy and PIL)"""
import os
import struct
import wave
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../mod")
rng = np.random.default_rng(1718)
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
    path = os.path.join(OUT, path + ".tga" if "/" in path else "textures/broadside/" + path + ".tga")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(struct.pack("<BBBHHBHHHHBB", 0, 0, 2, 0, 0, 0, 0, 0, a.shape[1], a.shape[0], 24 if alpha is None else 32, 0 if alpha is None else 8))
        f.write(a[::-1][..., [2, 1, 0] + ([] if alpha is None else [3])].tobytes())


def mix(a, b, k):
    return a + (b - a) * np.asarray(k)[..., None]

def wav(name, a, peak=.8, end=True):
    a = a / np.abs(a).max() * peak
    if end:
        n = min(400, len(a) // 4)
        a[-n:] *= np.linspace(1, 0, n)
    p = os.path.join(OUT, "sound/broadside", name + ".wav")
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with wave.open(p, "wb") as f:
        f.setnchannels(1); f.setsampwidth(2); f.setframerate(RATE)
        f.writeframes((a * 32767).astype("<i2").tobytes())


def band(a, lo, hi):
    f = np.fft.rfft(a)
    q = np.fft.rfftfreq(len(a), 1 / RATE)
    return np.fft.irfft(f * np.exp(-np.clip(lo - q, 0, None) / (lo * .3)) * np.exp(-np.clip(q - hi, 0, None) / (hi * .3)), len(a))

def icon(name, colour, draw):
    big = Image.new("L", (256, 256), 0)
    draw(ImageDraw.Draw(big))
    k = np.asarray(big.resize((64, 64), Image.LANCZOS)) / 255
    fat = np.asarray(big.filter(ImageFilter.MaxFilter(17)).resize((64, 64), Image.LANCZOS)) / 255
    y = np.mgrid[0:64, 0:64][0]
    tga("icons/iconw_" + name, mix(np.ones((64, 64, 3)) * C(.03, .05, .03), colour, k) * (1.15 - y / 64 * .4)[..., None], np.clip(fat, 0, 1))

def lathe(profile, sides, axis=2):
    v, n, st, tri = [], [], [], []
    for (r1, z1), (r2, z2) in zip(profile, profile[1:]):
        b = len(v)
        l = np.hypot(r2 - r1, z2 - z1)
        for s in range(sides + 1):
            w = 2 * np.pi * s / sides
            for r, z, t in ((r1, z1, 0), (r2, z2, l / 16)):
                v.append((r * np.cos(w), r * np.sin(w), z))
                n.append((np.cos(w) * (z2 - z1) / l, np.sin(w) * (z2 - z1) / l, (r1 - r2) / l))
                st.append((s / sides * 2, t))
        for s in range(sides):
            a = b + 2 * s
            tri += [(a, a + 1, a + 2), (a + 2, a + 1, a + 3)]                # clockwise from outside
    v, n = np.array(v, float), np.array(n, float)
    if axis == 1:                                                           # lies on its side
        v, n = v[:, [1, 2, 0]], n[:, [1, 2, 0]]
    return v, n, np.array(st, float), np.array(tri)


def move(m, by):
    return m[0] + np.array(by, float), m[1], m[2], m[3]


def join(*ms):
    out, k = [[], [], [], []], 0
    for m in ms:
        for i in range(3):
            out[i].append(m[i])
        out[3].append(m[3] + k)
        k += len(m[0])
    return tuple(np.concatenate(a) for a in out)


def blob(at, r, sides=12):
    """An egg: middle, half its size in x, y, z"""
    w = np.linspace(-np.pi / 2, np.pi / 2, sides // 2 + 2)
    p = [(max(np.cos(a), .001), np.sin(a)) for a in w]
    v, n, st, tri = lathe(p, sides)
    n = v / np.array(r, float)
    return v * np.array(r, float) + np.array(at, float), n / np.linalg.norm(n, axis=1)[:, None], st, tri


def rod(a, b, r1, r2, sides=8):
    """From a to b, thick r1 there and r2 here"""
    a, b = np.array(a, float), np.array(b, float)
    l = np.linalg.norm(b - a)
    e = (b - a) / l
    u = np.cross(e, (0, 0, 1) if abs(e[2]) < .9 else (1, 0, 0)); u /= np.linalg.norm(u)
    m = np.array([u, np.cross(e, u), e])
    v, n, st, tri = lathe([(.01, 0), (r1, 0), (r2, l), (.01, l)], sides)
    return v @ m + a, n @ m, st, tri


def md3(name, surfaces, tags=()):
    q = lambda a: np.round(a * 255 / (2 * np.pi)).astype(int) & 255
    body = b""
    parts_ = []
    for shader, (v, n, st, tri) in surfaces:            # (999 points at most in one part)
        while len(tri):
            seen = np.zeros(len(v), int)
            _, first = np.unique(tri, return_index=True)
            seen[tri.ravel()[np.sort(first)]] = np.arange(1, len(first) + 1)
            k = np.maximum.accumulate(seen[tri].max(1)) < 990
            k[1900:] = False
            use, back = np.unique(tri[k], return_inverse=True)
            parts_.append((shader, (v[use], n[use], st[use], back.reshape(-1, 3))))
            tri = tri[~k]
    surfaces = parts_
    for i, (shader, (v, n, st, tri)) in enumerate(surfaces):
        assert len(v) < 1000 and len(tri) < 2000, (name, i, len(v))
        xyz = np.zeros(len(v), np.dtype([("p", "<i2", 3), ("n", "u1", 2)]))
        xyz["p"] = np.round(v * 64)
        xyz["n"][:, 0] = q(np.arccos(np.clip(n[:, 2], -1, 1)))
        xyz["n"][:, 1] = q(np.arctan2(n[:, 1], n[:, 0]))
        parts = [tri.astype("<i4").tobytes(), struct.pack("<64si", shader.encode(), 0), st.astype("<f4").tobytes(), xyz.tobytes()]
        o = np.cumsum([108] + [len(b) for b in parts])
        body += struct.pack("<4s64s10i", b"IDP3", b"part%d" % i, 0, 1, 1, len(v), len(tri), *map(int, o)) + b"".join(parts)
    a = np.concatenate([s[1][0] for s in surfaces])
    info = struct.pack("<10f16s", *a.min(0), *a.max(0), 0, 0, 0, float(np.linalg.norm(a, axis=1).max()), b"made")
    tag = b"".join(struct.pack("<64s12f", t.encode(), *at, 1, 0, 0, 0, 1, 0, 0, 0, 1) for t, at in tags)
    o = 108 + len(info)
    os.makedirs(os.path.join(OUT, "models/broadside"), exist_ok=True)
    with open(os.path.join(OUT, "models/broadside", name + ".md3"), "wb") as f:
        f.write(struct.pack("<4si64s9i", b"IDP3", 15, name.encode(), 0, 1, len(tags), len(surfaces), 0, 108, o, o + len(tag), o + len(tag) + len(body)) + info + tag + body)

T = lambda sec: np.arange(int(sec * RATE)) / RATE
noise = lambda t, lo, hi: (lambda a: a / np.abs(a).max())(band(rng.normal(size=len(t)), lo, hi))
sweep = lambda f0, f1, d, t: np.sin(2 * np.pi * np.cumsum(f0 + (f1 - f0) * np.clip(t / d, 0, 1)) / RATE)


# ------------------------------------------------------------ wood
def planks(size, n, dark, light, along=1, nails=True, gap=.35, wear=.0, butt=3):
    """n boards. along = 1: they run up the picture, 0: across it"""
    y, x = np.mgrid[0:size, 0:size].astype(float)
    if not along:
        x, y = y, x
    w = size / n
    i = (x // w).astype(int)
    grain = clouds(size, size, 8)
    f = np.fft.rfft2(rng.normal(size=(size, size)))
    fy, fx = np.fft.fftfreq(size)[:, None], np.fft.rfftfreq(size)[None, :]
    a, b = (90, 2.2) if along else (2.2, 90)
    streak = np.fft.irfft2(f * np.exp(-((fy * a) ** 2 + (fx * b) ** 2) * 2), (size, size))
    streak = (streak - streak.min()) / (streak.max() - streak.min())
    tone = rng.uniform(.72, 1.15, (n, butt))
    off = rng.integers(0, size, n)
    j = (((y + off[i]) % size) // (size / butt)).astype(int) % butt
    img = mix(dark, light, np.clip(streak * 1.5 - .25, 0, 1) * .8 + grain * .2) * tone[i, j][..., None]
    e = np.minimum(x % w, w - x % w)
    be = (y + off[i]) % (size / butt)
    be = np.minimum(be, size / butt - be)
    img *= np.clip(e / 2.2, gap, 1)[..., None] * np.clip(be / 1.6, gap + .15, 1)[..., None]
    if nails:
        for q in (.22, .78):
            d = np.hypot((x % w) - q * w, be - 5)
            img = mix(img, C(.10, .09, .08), np.clip(2.2 - d, 0, 1))
    if wear:
        img = mix(img, img.mean(-1, keepdims=True) * 1.25, np.clip(clouds(size, size, 50) * 2 - .8, 0, 1) * wear)
    return img


tga("deck", planks(256, 8, C(.30, .21, .13), C(.62, .47, .31), 1, wear=.5))
tga("inside", planks(256, 6, C(.17, .11, .07), C(.38, .26, .16), 0))
tga("wall", planks(256, 8, C(.20, .13, .08), C(.44, .30, .18), 1))
tga("ceil", planks(256, 6, C(.16, .11, .07), C(.32, .22, .14), 0, nails=False))
tga("hull_a", planks(256, 8, C(.055, .05, .055), C(.19, .17, .17), 0))
tga("hull_b", planks(256, 8, C(.24, .13, .06), C(.52, .31, .15), 0))
tga("trim_a", planks(256, 4, C(.30, .03, .02), C(.62, .10, .06), 0, nails=False))
tga("trim_b", planks(256, 4, C(.50, .33, .08), C(.95, .72, .26), 0, nails=False))
k = planks(256, 8, C(.10, .11, .09), C(.24, .26, .20), 0)
shells = np.clip(clouds(256, 256, 4) * 5 - 3.1, 0, 1) * np.clip(clouds(256, 256, 40) * 2 - .5, 0, 1)
tga("keel", mix(mix(k, C(.10, .20, .10), np.clip(clouds(256, 256, 24) * 2 - .8, 0, 1) * .7), C(.62, .62, .52), shells))
tga("beam", planks(128, 2, C(.13, .085, .05), C(.33, .23, .14), 1, nails=False, butt=1))
tga("mast", planks(128, 3, C(.30, .20, .11), C(.62, .45, .27), 1, nails=False, gap=.6, butt=1))
y, x = np.mgrid[0:128, 0:128].astype(float)
b = planks(128, 4, C(.24, .16, .09), C(.55, .39, .23), 1)
e = np.minimum(np.minimum(x, 127 - x), np.minimum(y, 127 - y))
b = mix(b, planks(128, 1, C(.20, .13, .07), C(.48, .33, .19), 0, False, butt=1), e < 14) * np.where(np.abs(e - 14) < 1.5, .45, 1)[..., None]
d = np.abs((x - y))
b = mix(b, planks(128, 1, C(.22, .14, .08), C(.50, .35, .20), 0, False, butt=1), (d < 9) & (e >= 14)) * np.where((np.abs(d - 9) < 1.5) & (e >= 14), .5, 1)[..., None]
tga("crate", b)
s = (np.sin(x / 128 * 2 * np.pi * 8 + np.sin(y / 128 * 2 * np.pi * 8) * .6) * .5 + .5)
tga("rope", mix(C(.26, .19, .10), C(.72, .58, .36), .5 + .5 * np.sin((x * 2 + y) / 128 * 2 * np.pi * 8)))
tga("iron", mix(C(.07, .07, .08), C(.27, .26, .26), clouds(128, 128, 12) * .7 + clouds(128, 128, 2) * .3))
tga("rust", mix(C(.12, .09, .08), C(.42, .24, .13), clouds(128, 128, 14)))
tga("brass", mix(C(.36, .22, .06), C(.98, .78, .36), clouds(128, 128, 20)))
tga("red", mix(C(.30, .03, .04), C(.58, .09, .08), clouds(128, 128, 9)))
tga("straw", mix(C(.34, .25, .10), C(.80, .66, .34), clouds(128, 128, 3)))
tga("sack", mix(C(.34, .27, .17), C(.68, .57, .40), clouds(128, 128, 3) * .5 + .5 * clouds(128, 128, 24)))
tga("bone", mix(C(.42, .36, .25), C(.92, .88, .74), clouds(128, 128, 20)))
g = np.clip(clouds(128, 128, 5) * 2.4 - .7, 0, 1)
tga("gold", mix(C(.34, .18, .02), C(1, .82, .30), g))
tga("shine", mix(C(.0, .0, .0), C(1, .85, .5), np.clip(clouds(128, 128, 10) * 5 - 3.6, 0, 1)))
tga("black", np.ones((16, 16, 3)) * C(.02, .02, .02))
tga("white", np.ones((16, 16, 3)))
# a stern window: small panes with candle light behind
y, x = np.mgrid[0:128, 0:128].astype(float)
lead = np.minimum(np.abs((x % 32) - 16), np.abs((y % 32) - 16)) < 2.2
tga("window", mix(mix(C(.75, .42, .12), C(1, .84, .46), clouds(128, 128, 30)), C(.10, .08, .06), lead), np.where(lead, 1, .62))
# things with holes
y, x = np.mgrid[0:128, 0:128].astype(float)
bars = (np.minimum(x % 32, 32 - x % 32) < 5) | (np.minimum(y % 32, 32 - y % 32) < 5)
tga("grate", planks(128, 4, C(.18, .12, .07), C(.44, .31, .19), 1, False) * np.where(bars, 1, .3)[..., None], bars * 1.)
r = (np.minimum(x % 32, 32 - x % 32) < 2.4) | (np.abs((y + 1.5 * np.sin(x / 32 * 2 * np.pi)) % 32 - 16) < 2.0)
tga("net", mix(C(.20, .14, .07), C(.62, .49, .30), clouds(128, 128, 3)), r * 1.)


# ------------------------------------------------------------ sails and flags
def skull_mask(size, swords):
    im = Image.new("L", (size, size), 0)
    d = ImageDraw.Draw(im)
    s = size / 256
    q = lambda *a: tuple(v * s for v in a)
    for a, b in (((40, 60), (216, 214)), ((216, 60), (40, 214))):
        d.line(q(*a, *b), fill=255, width=int(17 * s))
        if swords:
            for (x, y), sx in ((b, np.sign(b[0] - 128)),):
                d.line(q(x - 34 * sx, y + 2, x + 2 * sx, y - 34), fill=255, width=int(11 * s))
        else:
            for x, y in (a, b):
                sx = np.sign(x - 128)
                for dx, dy in ((7 * sx, -9), (9 * sx, 7), (0, 0)):
                    d.ellipse(q(x + dx - 14, y + dy - 14, x + dx + 14, y + dy + 14), fill=255)
    d.ellipse(q(76, 40, 180, 142), fill=255)
    d.rounded_rectangle(q(94, 120, 162, 176), 12 * s, fill=255)
    d.ellipse(q(91, 78, 122, 112), fill=0); d.ellipse(q(134, 78, 165, 112), fill=0)
    d.polygon(q(128, 110, 119, 130, 137, 130), fill=0)
    for x in (108, 121, 135, 148):
        d.line(q(x, 148, x, 176), fill=0, width=int(4 * s))
    if swords:                                                              # an eye patch
        d.ellipse(q(86, 72, 126, 116), fill=0); d.line(q(78, 62, 176, 92), fill=0, width=int(8 * s))
    return np.asarray(im) / 255


def cloth(base, dirt, seams=5, size=256):
    y, x = np.mgrid[0:size, 0:size].astype(float)
    a = mix(base * .72, base * 1.08, clouds(size, size, 46) * .7 + clouds(size, size, 2) * .3)
    a = mix(a, dirt, np.clip(clouds(size, size, 30) * 2.4 - 1.3, 0, 1) * .5)
    w = size / seams
    return a * np.where(np.minimum(x % w, w - x % w) < 1.3, .72, 1)[..., None]


def torn(size, amount):
    """Ragged at the bottom, a few holes"""
    y, x = np.mgrid[0:size, 0:size].astype(float)
    edge = size - amount * size * (.25 + clouds(size, size, 9)[0][None, :] * .9)
    hole = clouds(size, size, 13)
    return ((y < edge) & (hole < .86)) * 1.


tga("sail_a", cloth(C(.20, .18, .19), C(.09, .07, .07)), torn(256, .10))
m = skull_mask(256, False)
tga("sailskull_a", mix(cloth(C(.20, .18, .19), C(.09, .07, .07)), C(.86, .80, .68), m * (.65 + .35 * clouds(256, 256, 8))), torn(256, .08))
y, x = np.mgrid[0:256, 0:256].astype(float)
stripe = ((x // 51.2).astype(int) % 2) * 1.
tga("sail_b", mix(cloth(C(.92, .84, .66), C(.52, .40, .24)), cloth(C(.68, .14, .10), C(.30, .06, .05)), stripe * .92), torn(256, .05))
m = skull_mask(256, True)
tga("sailskull_b", mix(cloth(C(.92, .84, .66), C(.52, .40, .24)), C(.12, .07, .06), m * (.75 + .25 * clouds(256, 256, 8))), torn(256, .05))
f = np.clip(skull_mask(256, False), 0, 1)
tga("flag_a", mix(cloth(C(.045, .04, .05), C(.02, .02, .02), 1), C(.95, .92, .84), f), torn(256, .0) * 0 + 1)
f = np.clip(skull_mask(256, True), 0, 1)
tga("flag_b", mix(cloth(C(.60, .05, .05), C(.25, .02, .02), 1), C(.97, .93, .84), f), np.ones((256, 256)))


# ------------------------------------------------------------ sea, sky, islands
HAZE = C(.86, .60, .46)
swell = clouds(256, 256, 34) * .55 + clouds(256, 256, 13) * .3 + clouds(256, 256, 5) * .15
swell = (swell - swell.min()) / (swell.max() - swell.min())
tga("sea", mix(C(.015, .085, .115), C(.09, .30, .32), swell))
k = clouds(256, 256, 20)
ridge = np.clip(1 - np.abs(k - .5) * 14, 0, 1) * np.clip(clouds(256, 256, 40) * 2.2 - .8, 0, 1)
tga("glint", ridge[..., None] * C(.62, .40, .24))
k = clouds(256, 256, 17)
f = np.clip(1 - np.abs(k - .5) * 22, 0, 1) * np.clip(clouds(256, 256, 36) * 4 - 2.3, 0, 1)
f = np.clip(f + np.clip(clouds(256, 256, 5) * 5 - 3.8, 0, 1) * np.clip(clouds(256, 256, 40) * 4 - 2.4, 0, 1), 0, 1)
tga("foam", np.ones((256, 256, 3)) * C(.95, .90, .84), f * .8)
y, x = np.mgrid[0:128, 0:256].astype(float)                                 # along the hull: thick at the top, gone at the bottom
f = np.clip(clouds(128, 256, 9) * 2.4 - .2 - (y / 128) * 1.6, 0, 1) * np.clip(y / 3, 0, 1)
tga("wake", np.ones((128, 256, 3)) * C(1, .96, .90), f)
yy, xx = np.mgrid[0:64, 0:64] - 31.5
r = np.hypot(xx, yy) / 31.5
tga("puff", np.ones((64, 64, 3)), np.clip(1 - r, 0, 1) ** .8 * (.35 + .65 * clouds(64, 64, 12)))
tga("glow", np.repeat(np.clip(1 - r, 0, 1)[..., None] ** 2, 3, -1))
yy, xx = np.mgrid[0:128, 0:128] - 63.5
r = np.hypot(xx, yy) / 63.5
tga("splash", np.ones((128, 128, 3)) * C(.93, .95, .95), np.clip(1 - r, 0, 1) * np.clip(clouds(128, 128, 8) * 2.6 - .5, 0, 1))
im = Image.new("L", (128, 128), 0)                                          # a hole that a ball made
d = ImageDraw.Draw(im)
for i in range(22):
    w = i * 2 * np.pi / 22
    a = rng.uniform(34, 62)
    d.polygon([(64 + np.cos(w - .2) * 24, 64 + np.sin(w - .2) * 24), (64 + np.cos(w) * a, 64 + np.sin(w) * a), (64 + np.cos(w + .2) * 24, 64 + np.sin(w + .2) * 24)], fill=170)
d.ellipse((36, 36, 92, 92), fill=255)
a = np.asarray(im.filter(ImageFilter.GaussianBlur(1))) / 255
tga("ballhole", mix(np.ones((128, 128, 3)) * C(.42, .28, .16), C(.012, .01, .01), np.clip(a * 3 - 2, 0, 1)), np.clip(a * 1.4, 0, 1))
im = Image.new("L", (256, 128), 0)                                          # a gull
d = ImageDraw.Draw(im)
d.polygon([(128, 60), (70, 34), (8, 52), (72, 48), (120, 78)], fill=255); d.polygon([(128, 60), (186, 34), (248, 52), (184, 48), (136, 78)], fill=255)
d.ellipse((112, 54, 144, 84), fill=255)
a = np.asarray(im.resize((64, 32), Image.LANCZOS)) / 255
tga("gull", np.ones((32, 64, 3)) * C(.92, .84, .80), a)
k = clouds(256, 256, 60) * .6 + clouds(256, 256, 22) * .3 + clouds(256, 256, 8) * .1
k = np.clip((k - k.min()) / (k.max() - k.min()) * 2.3 - .95, 0, 1)
shade = np.clip(np.roll(k, 9, 0) - k + .5, 0, 1)
tga("clouds", mix(C(.62, .40, .44), C(1, .82, .62), shade), k * .85)

F = 512
v, u = np.mgrid[0:F, 0:F] / (F - 1) * 2 - 1
sides = {"rt": lambda a, b: (np.ones_like(a), -a, -b), "lf": lambda a, b: (-np.ones_like(a), a, -b), "bk": lambda a, b: (a, np.ones_like(a), -b),
         "ft": lambda a, b: (-a, -np.ones_like(a), -b), "up": lambda a, b: (b, -a, np.ones_like(a)), "dn": lambda a, b: (-b, -a, -np.ones_like(a))}
sun = C(.42, .88, .15); sun /= np.linalg.norm(sun)
os.makedirs(os.path.join(OUT, "env"), exist_ok=True)
for name, f in sides.items():
    d = np.stack(f(u, v), -1)
    d /= np.linalg.norm(d, axis=-1)[..., None]
    h = np.clip(d[..., 2], -1, 1)
    c = d @ sun
    toward = np.clip(c * .5 + .5, 0, 1) ** 2
    low = mix(C(.74, .50, .50), C(1, .66, .34), toward)
    high = mix(C(.20, .24, .42), C(.42, .40, .52), toward)
    img = mix(low, high, np.clip(h * 1.7, 0, 1) ** .62)
    img = mix(HAZE, img, np.clip((h - .012) / .13, 0, 1))
    img += (np.clip(c, 0, 1) ** 60 * .32)[..., None] * C(1, .62, .26) + (np.clip(c, 0, 1) ** 700 * .5)[..., None] * C(1, .8, .5)
    img = mix(img, C(1, .97, .82), np.clip((c - .99895) / .00025, 0, 1))
    if name != "dn":
        pass
    Image.fromarray((np.clip(img, 0, 1) * 255).astype("u1")).save(os.path.join(OUT, "env/broadside_%s.jpg" % name), quality=92)
y, x = np.mgrid[0:256, 0:256].astype(float)
k = clouds(256, 256, 16) * .6 + clouds(256, 256, 5) * .4
tga("rock", mix(C(.20, .16, .16), C(.52, .42, .36), k) * (.75 + .4 * np.clip(np.sin(y / 256 * 2 * np.pi * 9 + 4 * k), 0, 1))[..., None])
tga("jungle", mix(C(.05, .11, .05), C(.24, .36, .13), clouds(256, 256, 6)))
tga("sand", mix(C(.62, .48, .32), C(.92, .78, .56), clouds(128, 128, 8)))
tga("deep", np.ones((16, 16, 3)) * C(.012, .06, .075))
im = Image.new("L", (128, 128), 0)                                          # a palm leaf
d = ImageDraw.Draw(im)
for i in range(20):
    x0 = 6 + i * 6
    d.line((x0, 64, x0 + 14, 64 - (44 - abs(i - 8) * 3.0)), fill=255, width=4); d.line((x0, 64, x0 + 14, 64 + (44 - abs(i - 8) * 3.0)), fill=255, width=4)
d.line((0, 64, 126, 64), fill=255, width=5)
tga("palm", mix(C(.06, .14, .05), C(.24, .40, .14), clouds(128, 128, 9)), np.asarray(im) / 255)
tga("shark", mix(C(.20, .25, .29), C(.40, .46, .50), clouds(128, 128, 18)))
tga("feather", mix(C(.55, .05, .04), C(.95, .20, .12), clouds(64, 64, 6)))


# ------------------------------------------------------------ icons
def p_blunder(d):
    d.polygon([(24, 200), (70, 224), (112, 150), (86, 134)], fill=255)
    d.line((84, 154, 176, 82), fill=255, width=26)
    d.polygon([(158, 72), (186, 108), (240, 84), (206, 22)], fill=255)
    d.arc((96, 128, 142, 176), 0, 200, fill=255, width=7)


def p_harpoon(d):
    d.line((24, 232, 190, 66), fill=255, width=16)
    d.polygon([(244, 12), (160, 60), (184, 72), (196, 96)], fill=255)
    d.arc((14, 120, 130, 240), 150, 330, fill=255, width=9)
    d.arc((44, 150, 160, 262), 180, 330, fill=255, width=9)


def p_keg(d):
    d.rounded_rectangle((62, 74, 194, 232), 34, fill=255)
    for y in (108, 196):
        d.line((60, y, 196, y), fill=0, width=9)
    d.line((128, 74, 138, 44, 166, 34), fill=255, width=10)
    for i in range(8):
        w = i * np.pi / 4
        d.line((174, 32, 174 + 27 * np.cos(w), 32 + 27 * np.sin(w)), fill=255, width=6)


def p_cannon(d):
    d.polygon([(36, 126), (54, 96), (214, 60), (228, 104), (66, 158)], fill=255)
    d.ellipse((46, 142, 112, 208), fill=255); d.ellipse((128, 126, 184, 182), fill=255)
    d.ellipse((70, 166, 88, 184), fill=0); d.ellipse((148, 146, 164, 162), fill=0)
    d.ellipse((24, 104, 50, 130), fill=255)


def p_ship(d):
    d.polygon([(16, 168), (240, 158), (206, 222), (52, 222)], fill=255)
    d.line((124, 170, 124, 20), fill=255, width=9)
    d.polygon([(132, 40), (132, 148), (208, 148)], fill=255); d.polygon([(114, 56), (114, 148), (48, 148)], fill=255)


icon("blunderbuss", C(1, .80, .40), p_blunder)
icon("harpoon", C(.75, .90, 1), p_harpoon)
icon("keg", C(1, .55, .28), p_keg)
icon("cannon", C(1, .92, .75), p_cannon)
icon("ship", C(1, .95, .85), p_ship)


# ------------------------------------------------------------ models
S = lambda n: "broadside/" + n
turnz = lambda m, deg: (lambda c, s: (m[0] @ np.array([(c, s, 0), (-s, c, 0), (0, 0, 1)]), m[1] @ np.array([(c, s, 0), (-s, c, 0), (0, 0, 1)])) + m[2:])(np.cos(np.radians(deg)), np.sin(np.radians(deg)))
tox = lambda m: (m[0][:, [2, 0, 1]], m[1][:, [2, 0, 1]]) + m[2:]               # standing (z) -> lying (x)
toy = lambda m: (m[0][:, [1, 2, 0]], m[1][:, [1, 2, 0]]) + m[2:]               # standing (z) -> lying (y)
big = lambda m, k: (m[0] * k,) + m[1:]


def slab(x1, y1, z1, x2, y2, z2, s=32):
    v, n, st, tri = [], [], [], []
    lo, hi = (x1, y1, z1), (x2, y2, z2)
    for a in range(3):
        b, c = (a + 1) % 3, (a + 2) % 3
        for e, k in ((lo, -1), (hi, 1)):
            i = len(v)
            for p, q in ((0, 0), (1, 0), (1, 1), (0, 1)):
                w = [0, 0, 0]
                w[a], w[b], w[c] = e[a], (lo, hi)[p][b], (lo, hi)[q][c]
                v.append(w); n.append([k * (j == a) for j in range(3)]); st.append((w[b] / s, w[c] / s))
            tri += [(i, i + 2, i + 1), (i, i + 3, i + 2)] if k > 0 else [(i, i + 1, i + 2), (i, i + 2, i + 3)]
    return np.array(v, float), np.array(n, float), np.array(st, float), np.array(tri)


def sheet(rows, both=True):
    """A surface through a grid of points"""
    p = np.array(rows, float)
    h, w = p.shape[:2]
    a, b = np.gradient(p, axis=0), np.gradient(p, axis=1)
    n = np.cross(b, a)
    n /= np.linalg.norm(n, axis=-1)[..., None] + 1e-9
    st = np.stack(np.meshgrid(np.linspace(0, 1, w), np.linspace(0, 1, h)), -1).reshape(-1, 2)
    tri = []
    for j in range(h - 1):
        for i in range(w - 1):
            q = j * w + i
            tri += [(q, q + 1, q + w), (q + 1, q + w + 1, q + w)]
    return p.reshape(-1, 3), n.reshape(-1, 3), st, np.array(tri)


hoop = lambda r, z, h=1.4, t=.5, sides=14: lathe([(r, z - h / 2), (r + t, z - h / 2), (r + t, z + h / 2), (r, z + h / 2)], sides)


def barrel(r=13, h=36, sides=14):
    """It stands on z = 0"""
    p = [(.01, 0), (r * .82, 0), (r * .94, h * .2), (r, h * .5), (r * .94, h * .8), (r * .82, h), (r * .74, h), (r * .74, h - 1.5), (.01, h - 1.5)]
    return lathe(p, sides), join(*[hoop(r * a, h * z, 2.4, .5, sides) for a, z in ((.85, .1), (.96, .28), (.96, .72), (.85, .9))])


w, i = barrel()
md3("barrel", [(S("barrelwood"), w), (S("iron"), i)])
# the powder keg: middle at 0
w, i = barrel(7.5, 17, 12)
fuse = rod((0, 0, 7), (2, 0, 12), .7, .5, 5)
md3("keg", [(S("kegwood"), move(w, (0, 0, -8.5))), (S("iron"), move(i, (0, 0, -8.5))), (S("rope"), fuse)])

# the big gun: carriage (z = 0 is the deck, it points along x), barrel (turns about its middle)
side = [slab(-26, 11 * y - 2.5, 8, 10, 11 * y + 2.5, 20) for y in (-1, 1)] + [slab(-10, 11 * y - 2.5, 20, 14, 11 * y + 2.5, 28) for y in (-1, 1)]
bed = [slab(-28, -11, 8, 12, 11, 13)]
wheels = [move(toy(lathe([(.01, -2.5), (r, -2.5), (r, 2.5), (.01, 2.5)], 14)), (x, 16.5 * y, r)) for x, r in ((-18, 7), (6, 8)) for y in (-1, 1)]
axles = [move(toy(lathe([(1.5, -20), (1.5, 20)], 8)), (x, 0, r)) for x, r in ((-18, 7), (6, 8))]
md3("carriage", [(S("carriage"), join(*side, *bed)), (S("beam"), join(*wheels)), (S("iron"), join(*axles))])
tube = [(.01, -34), (2.4, -33), (3.0, -31), (2.4, -29), (3.5, -27.5), (8.6, -26), (9.4, -22), (9.4, -19), (8.8, -18), (8.6, -6), (9.2, -5), (9.2, -2), (8, -1), (7.2, 18), (7.8, 19), (7.8, 21), (6.9, 22), (6.2, 38), (7.8, 41), (8.2, 44), (7.4, 46), (5.0, 46)]
md3("cannon", [(S("cannon"), tox(lathe(tube, 16))), (S("black"), tox(lathe([(5.0, 46), (4.6, 34), (.01, 34)], 12))), (S("cannon"), move(toy(lathe([(.01, -14.5), (2.6, -14.5), (2.6, 14.5), (.01, 14.5)], 10)), (0, 0, 0)))], [("tag_flash", (48, 0, 0))])
md3("ball", [(S("iron"), blob((0, 0, 0), (6, 6, 6), 12))])

# guns. They point along x
stock = join(rod((-15, 0, -5.5), (-5, 0, -1.6), 2.6, 1.7), rod((-5, 0, -1.6), (9, 0, -1.4), 1.7, 1.4), blob((-15, 0, -5.4), (1.6, 1.5, 3.0), 10))
bell = tox(lathe([(.01, -5), (1.9, -5), (2.0, 0), (1.6, 6), (1.7, 13), (2.2, 17), (3.5, 20.5), (5.2, 22.5), (5.6, 23.2), (5.1, 23.2), (3.2, 20.8), (1.8, 17)], 14))
lock = [slab(-4, .9, -.6, 1.6, 2.2, 1.6), rod((-3, 1.7, 1.2), (-.4, 1.7, 4.2), .6, .45, 6), rod((-3, 0, -3), (-1, 0, -4.6), .4, .4, 5), rod((-1, 0, -4.6), (1.4, 0, -2.6), .4, .4, 5)]
bands = [move(tox(hoop(1.7, 0, 1.0, .35, 12)), (x, 0, .9)) for x in (4, 11)]
md3("blunderbuss", [(S("gunwood"), stock), (S("brassgun"), join(move(bell, (0, 0, .9)), *bands)), (S("iron"), join(*lock))], [("tag_flash", (24, 0, 1))])


def head(x, s=1.0):
    """The point of the harpoon, its tip at x"""
    v = [rod((x - 9 * s, 0, 0), (x - 5 * s, 0, 0), .8 * s, .9 * s, 6), rod((x - 6 * s, 0, 0), (x, 0, 0), 1.7 * s, .05, 6)]
    for y in (-1, 1):
        v += [rod((x - 4 * s, y * .6 * s, 0), (x - 8.5 * s, y * 3.4 * s, 0), .75 * s, .08, 5)]
    return v


body = [rod((-14, 0, -4.5), (-6, 0, -1.2), 2.2, 1.6), slab(-7, -1.7, -1.8, 9, 1.7, .4)]
bow = [rod((7, 0, -.4), (4, 9, -.4), 1.1, .5, 6), rod((7, 0, -.4), (4, -9, -.4), 1.1, .5, 6)]
drum = move(toy(lathe([(.01, -2.6), (3.6, -2.6), (3.6, -2.0), (2.4, -2.0), (2.4, 2.0), (3.6, 2.0), (3.6, 2.6), (.01, 2.6)], 14)), (-2, 0, -4.4))
coil = move(toy(lathe([(3.1, -1.9), (3.1, 1.9)], 14)), (-2, 0, -4.4))
md3("harpoongun", [(S("gunwood"), join(*body)), (S("iron"), join(*bow, drum)), (S("rope"), join(coil, rod((4, 9, -.4), (-3, 0, .8), .25, .25, 4), rod((4, -9, -.4), (-3, 0, .8), .25, .25, 4))),
                   (S("steel"), join(*[move(m, (0, 0, 1.4)) for m in head(23)], rod((-4, 0, 1.4), (15, 0, 1.4), .6, .6, 6)))], [("tag_flash", (24, 0, 1.4))])
md3("harpoon", [(S("steel"), join(*head(16, 1.35))), (S("beam"), rod((-22, 0, 0), (5, 0, 0), .8, .9, 6)), (S("rope"), blob((-21, 0, 0), (1.6, 1.6, 1.6), 6))])
sling = [rod((-14, 0, -5), (-4, 0, -2.2), 2.0, 1.6), rod((-4, 0, -2.2), (3, 0, -2.6), 1.6, 1.6)]
cradle = [move(tox(lathe([(5.6, -3), (6.2, -3), (6.2, 13), (5.6, 13)], 14)), (3, 0, .6)), rod((-4, 0, .6), (1, 0, .6), 1.2, 5.2, 10)]
w, i = barrel(4.6, 11, 12)
lie = lambda m: move(tox(m), (6, 0, .6))
md3("keggun", [(S("gunwood"), join(*sling)), (S("rust"), join(*cradle)), (S("kegwood"), lie(w)), (S("iron"), lie(i)), (S("rope"), rod((1, 0, 6), (-3, 0, 8.4), .4, .3, 5))], [("tag_flash", (18, 0, .6))])
# ammunition
box_ = [slab(-9, -7, -13, 9, 7, -2)]
junk = [blob(rng.uniform((-6, -5, -2), (6, 5, 0)), (1.7, 1.7, 1.7), 6) for _ in range(14)] + [rod(rng.uniform((-7, -5, -2), (0, 5, 0)), rng.uniform((0, -5, -1), (7, 5, 3)), .5, .3, 5) for _ in range(8)]
md3("ammo_blunder", [(S("crate"), join(*box_)), (S("brassgun"), join(*junk))])
md3("ammo_harpoon", [(S("crate"), join(slab(-8, -5, -13, 8, 5, -8))), (S("beam"), join(*[rod((x, y, -10), (x * 1.4, y, 10), .8, .8, 6) for x, y in ((-4, -2), (0, 2), (4, -1))])),
                     (S("steel"), join(*[rod((x * 1.4, y, 10), (x * 1.6, y, 18), 2.2, .1, 6) for x, y in ((-4, -2), (0, 2), (4, -1))])), (S("rope"), join(*[move(hoop(4.6, z, 1.6, 1.3, 10), (0, 0, 0)) for z in (-6, -4)]))])
w, i = barrel(5.5, 13, 12)
trio = lambda m: join(*[move(m, p) for p in ((-6, -4, -13), (6, -4, -13), (0, 6, -13), (0, 0, -1))])
md3("ammo_keg", [(S("kegwood"), trio(w)), (S("iron"), trio(i))])


# things on the ships (misc_model in the map)
def skull(at, s):
    at = np.array(at, float)
    p = lambda x, y, z: at + np.array((x, y, z)) * s
    r = lambda *v: np.array(v) * s
    bone = [blob(p(0, 0, 1), r(4.6, 3.7, 3.9)), blob(p(2.6, 0, -1.6), r(2.4, 2.5, 2.4), 10), blob(p(2.2, 0, -4.2), r(2.4, 2.2, .9), 10)]
    bone += [rod(p(4.3, y, -3), p(4.4, y, -4.2), .28 * s, .22 * s, 5) for y in (-1.2, -.6, 0, .6, 1.2)]
    return bone, [blob(p(3.75, 1.55 * y, .5), r(1.0, 1.05, 1.05), 8) for y in (-1, 1)]


ring = lambda r, t, n=20: toy(lathe([(r - t, -t), (r + t, -t), (r + t, t), (r - t, t), (r - t, -t)], n))
spokes = [rod((np.cos(a) * 4, 0, np.sin(a) * 4), (np.cos(a) * 30, 0, np.sin(a) * 30), 1.5, 1.2, 6) for a in np.arange(8) * np.pi / 4]
md3("wheel", [(S("gunwood"), join(ring(21, 2.2), *spokes)), (S("brassgun"), join(toy(lathe([(.01, -4), (5, -4), (5, 4), (.01, 4)], 12)), ring(21, 1.0)))])
bone, eyes = skull((0, 0, 0), 3.4)                                         # the figurehead: a skull with a crown and wings of bone
crown = move(lathe([(11, 12), (13, 12), (14.5, 21), (13, 21), (11, 13)], 10), (0, 0, 0))
ribs = [rod((-4, y * 8, -6 + 5 * k), (-34, y * (26 - 3 * k), 4 + 9 * k), 2.2, .7, 6) for k in range(4) for y in (-1, 1)]
md3("figurehead", [(S("bone"), join(*bone)), (S("bone"), join(*ribs)), (S("ember"), join(*eyes)), (S("gold"), crown)])
cage = [rod((6 * np.cos(a), 6 * np.sin(a), -9), (6 * np.cos(a), 6 * np.sin(a), 9), .6, .6, 5) for a in np.arange(6) * np.pi / 3]
md3("lantern", [(S("iron"), join(*cage, lathe([(.01, 14), (3, 12), (7.4, 9), (7.4, 8), (.01, 8)], 10), lathe([(.01, -8), (7, -8), (7, -10), (.01, -10)], 10))), (S("candle"), blob((0, 0, 0), (4.4, 4.4, 7), 8))])
an = [rod((0, 0, 0), (0, 0, 44), 2.2, 1.8), rod((-13, 0, 38), (13, 0, 38), 1.6, 1.6), ring(5, 1.0, 12)[:1] and move(ring(5, 1.0, 12), (0, 0, 50))]
an += [rod((0, 0, 0), (12 * s, 0, 4), 2.2, 2.0) for s in (-1, 1)] + [rod((12 * s, 0, 4), (21 * s, 0, 15), 2.0, 1.4) for s in (-1, 1)] + [rod((18 * s, 0, 14), (25 * s, 0, 20), 4.0, .2, 6) for s in (-1, 1)]
md3("anchor", [(S("iron"), join(*an))])
heap = move(lathe([(52, 0), (44, 8), (30, 18), (14, 26), (.01, 29)], 14), (0, 0, 0))
bits = [move(lathe([(.01, 0), (2.6, 0), (2.6, .8), (.01, .8)], 8), (r * np.cos(a), r * np.sin(a), 29 - r * .55 + 1)) for r, a in zip(rng.uniform(4, 48, 30), rng.uniform(0, 6.3, 30))]
cup = move(lathe([(.01, 0), (4, 0), (1.2, 2), (1.2, 6), (4.5, 9), (5, 15), (4.2, 15), (.01, 9)], 10), (12, 14, 18))
sk, ey = skull((-16, -8, 27), 1.2)
md3("treasure", [(S("goldheap"), heap), (S("gold"), join(*bits, cup)), (S("bone"), join(*sk)), (S("black"), join(*ey))])
# somebody who has been in the brig for a while (sits at the wall, looks along x)
sk, ey = skull((6, 0, 34), 1.15)
rib = [rod((0, y * 1, 14 + 3.4 * k), (5, y * 6, 13 + 3.4 * k), .7, .6, 5) for k in range(4) for y in (-1, 1)] + [rod((5, y * 6, 13 + 3.4 * k), (9, y * 1.5, 12.5 + 3.4 * k), .6, .5, 5) for k in range(4) for y in (-1, 1)]
limb = [rod((0, 0, 2), (0, 0, 29), 1.3, 1.1, 6), rod((0, -5, 4), (0, 5, 4), 2.6, 2.6, 6)]
for y in (-1, 1):
    limb += [rod((2, y * 5, 4), (19, y * 8, 15), 1.3, 1.1, 6), rod((19, y * 8, 15), (32, y * 9, 1), 1.1, .9, 6), rod((32, y * 9, 1), (39, y * 10, 1.5), 1.2, .7, 6),
             rod((1, y * 7, 26), (4, y * 13, 14), 1.0, .9, 6), rod((4, y * 13, 14), (14, y * 12, 5), .9, .8, 6), rod((0, 0, 27), (1, y * 7, 26), .9, .9, 6)]
md3("prisoner", [(S("bone"), join(*sk, *rib)), (S("bone"), join(*limb)), (S("black"), join(*ey))])
md3("bell", [(S("brassgun"), lathe([(.01, 13), (3, 13), (6, 10), (7, 2), (10, -3), (9, -3), (6, 2), (5, 9), (.01, 11)], 14)), (S("iron"), blob((0, 0, -3), (2, 2, 2.4), 8))])

# far away
def island(name, seed, r, h, peaks):
    g = np.random.default_rng(seed)
    n, m = 13, 26
    rows, top = [], []
    for j in range(n):
        a = j / (n - 1)
        row = []
        for i in range(m + 1):
            w = 2 * np.pi * (i % m) / m
            rr = r * a * (1 + .22 * np.sin(2 * w + seed) + .13 * np.sin(3 * w + 2 * seed) + .06 * np.sin(7 * w))
            x_, y_ = rr * np.cos(w), rr * np.sin(w) * 1.6
            z = sum(ph * h * np.exp(-(((x_ - px * r) ** 2 + (y_ - py * r * 1.6) ** 2) / (pw * r) ** 2)) for px, py, ph, pw in peaks)
            z = z * (1 + .16 * np.sin(5 * w + a * 9)) * (1 - a ** 5) - 20 * a ** 6 + 12 * (1 - a)
            row.append((x_, y_, z))
        rows.append(row)
    k = 9
    f = lambda m_, s: (np.clip(m_[0] / 8, -500, 500), m_[1], m_[2] * s, m_[3])
    up, lo = sheet(rows[:k][::-1]), sheet(rows[k - 1:][::-1])
    leaves, trunks = [], []
    for _ in range(9):
        j, i = g.integers(5, 10), g.integers(0, m)
        b = np.array(rows[j][i])
        t = b + (g.uniform(-14, 14), g.uniform(-14, 14), g.uniform(70, 120))
        trunks.append(rod(b - (0, 0, 9), t, 5, 3, 5))
        for q in range(6):
            w = q * np.pi / 3 + g.uniform(0, 1)
            c, s = np.cos(w), np.sin(w)
            l = 62
            leaves.append(sheet([[t + (c * l * u_ - s * o * 17, s * l * u_ + c * o * 17, 16 * u_ - 52 * u_ * u_) for u_ in (0, .35, .7, 1)] for o in (-1, 1)]))
    md3(name, [(S("isle_jungle"), f(up, 9)), (S("isle_sand"), f(lo, 6)), (S("isle_trunk"), f(join(*trunks), 1)), (S("isle_palm"), f(join(*leaves), 1))])


island("isle1", 1, 900, 520, ((0, 0, 1, .34), (.45, .3, .5, .3), (-.4, -.35, .45, .3)))
island("isle2", 2, 620, 240, ((.1, .1, 1, .5), (-.45, .2, .7, .35)))
island("isle3", 5, 700, 820, ((0, 0, 1, .24), (.3, -.25, .55, .22), (-.3, .4, .38, .3)))
# a lonely needle of rock
st_ = [rod((0, 0, -10), (3, 2, 50), 26, 15, 7), rod((3, 2, 50), (-2, 5, 86), 15, 2, 7), rod((22, 6, -10), (26, 8, 34), 13, 3, 6)]
md3("needle", [(S("isle_rock"), join(*st_))])

# the shark (looks along x, its back at z = 0)
sb = lathe([(.01, -52), (2.2, -46), (4.2, -34), (8.5, -14), (10.5, 6), (9.5, 24), (6.5, 36), (3, 43), (.01, 46)], 12)
sb = tox(sb)
sb = (sb[0] * (1, .85, 1),) + sb[1:]
fin = lambda pts: sheet([[pts[0], pts[1]], [pts[3], pts[2]]])
fins = [fin(((4, 0, 8), (-10, 0, 8), (-15, 0, 26), (-9, 0, 26))), fin(((-46, 0, 0), (-54, 0, 0), (-66, 0, 21), (-61, 0, 20))), fin(((-46, 0, 0), (-54, 0, 0), (-62, 0, -13), (-58, 0, -13)))]
fins += [fin(((14, 6 * y, -3), (4, 7 * y, -4), (-6, 25 * y, -9), (0, 24 * y, -9))) for y in (-1, 1)]
md3("shark", [(S("shark"), move(sb, (0, 0, -8))), (S("sharkfin"), join(*[move(f_, (0, 0, -8)) for f_ in fins])), (S("black"), join(*[blob((33, 5.6 * y, -5), (1.1, .6, 1.1), 6) for y in (-1, 1)]))])
# floating past
w, i = barrel(11, 30, 10)
md3("drift1", [(S("barrelwood"), move(tox(w), (-15, 0, 0))), (S("iron"), move(tox(i), (-15, 0, 0)))])
md3("drift2", [(S("beam"), join(slab(-34, -7, -2, 30, 2, 1), slab(-22, 3, -1.5, 40, 11, 1.4)))])
# foam along the hull, unit size: x along (0..1), y away from it (0..1). And splinters
grid = [[(a, b, 0) for a in np.linspace(0, 1, 9)] for b in np.linspace(0, 1, 3)]
md3("splinter", [(S("beam"), rod((-7, 0, 0), (7, .5, .4), .9, .1, 4))])
md3("plank", [(S("beam"), slab(-16, -3, -.8, 13, 3, .8))])
md3("rope_seg", [(S("rope"), tox(lathe([(1.0, 0), (1.0, 32)], 6)))])


# ------------------------------------------------------------ sounds
t = T(2.6)
boom = noise(t, 25, 140) * np.exp(-t * 2.4) * 1.3 + sweep(95, 28, .5, t) * np.exp(-t * 4) + noise(t, 200, 3500) * np.exp(-t * 11) * .7 + noise(t, 60, 600) * np.exp(-t * 1.6) * .3
wav("cannon", np.tanh(boom * 1.9), .95)
t = T(3.2)
far = noise(t, 25, 110) * np.exp(-t * 1.5) + noise(t, 60, 400) * np.exp(-t * 2.3) * .35 + np.roll(noise(t, 25, 90) * np.exp(-t * 1.6), int(.35 * RATE)) * .4
wav("cannon_far", far, .8)
t = T(1.2)
knock = sum((t > s) * np.exp(-np.clip(t - s, 0, 9) * k_) * noise(t, 200 + 300 * i, 1500 + 700 * i) * a for i, (s, k_, a) in enumerate(((0, 18, 1), (.05, 22, .8), (.13, 26, .6), (.24, 30, .5), (.41, 34, .35))))
wav("crash", knock + noise(t, 40, 200) * np.exp(-t * 7), .95)
t = T(3.4)
gr = np.sin(2 * np.pi * np.cumsum(46 + 22 * np.sin(t * 1.9) + 9 * np.sin(t * 11)) / RATE)
wav("groan", (np.sign(gr) * np.abs(gr) ** .35 * .5 + band(np.sign(gr), 150, 700) * .8) * np.sin(np.clip(t / 3.4, 0, 1) * np.pi) ** 1.5 + noise(t, 60, 300) * .12, .8)
t = T(1.1)
wav("splash", noise(t, 300, 5000) * np.exp(-t * 5) * np.clip(t * 40, 0, 1) + noise(t, 80, 500) * np.exp(-t * 7), .8)
t = T(.9)
wav("blunder", np.tanh((noise(t, 60, 500) * np.exp(-t * 7) * 1.4 + noise(t, 500, 7000) * np.exp(-t * 16) + sweep(180, 50, .2, t) * np.exp(-t * 12)) * 1.7), .9)
t = T(.5)
wav("coin", sum(np.sin(2 * np.pi * f_ * t) * a for f_, a in ((2310, .5), (3870, .35), (5620, .2))) * np.exp(-t * 15), .5)
t = T(.5)
wav("harpoon", noise(t, 700, 5000) * np.exp(-t * 14) * .8 + sweep(520, 130, .12, t) * np.exp(-t * 18) + noise(t, 80, 300) * np.exp(-t * 14), .85)
t = T(.6)
wav("stab", noise(t, 90, 700) * np.exp(-t * 16) * 1.3 + noise(t, 1500, 6000) * np.exp(-t * 30) * .6 + sweep(900, 700, .3, t) * np.exp(-t * 9) * .15, .85)
t = T(1.12)
cl = np.clip(np.sin(2 * np.pi * 12.5 * t) * 4 - 3, 0, 1)
wav("reel", noise(t, 900, 4200) * cl + .12 * noise(t, 200, 900), .55, False)
t = T(1.6)
n = noise(t, 2500, 9500) * (.45 + .55 * clouds(1, len(t), 260)[0])
k = 1500
fz = np.concatenate([n[:k] * np.linspace(0, 1, k) + n[-k:] * np.linspace(1, 0, k), n[k:-k]])
wav("fuse", fz, .4, False)
t = T(.45)
wav("kegthrow", noise(t, 200, 1500) * np.exp(-((t - .08) / .06) ** 2) + sweep(150, 90, .1, t) * np.exp(-t * 20) * .5, .7)
t = T(.3)
wav("kegbounce", sweep(210, 140, .1, t) * np.exp(-t * 22) + noise(t, 200, 1300) * np.exp(-t * 34) * .8, .8)
t = T(3.0)
bell_ = sum(np.sin(2 * np.pi * f_ * t) * a * np.exp(-t * d_) for f_, a, d_ in ((620, 1, 1.7), (1240, .5, 2.4), (1560, .45, 2.8), (2480, .3, 4), (3410, .2, 6)))
b2 = np.zeros_like(bell_); q = int(.34 * RATE); b2[q:] = bell_[:-q]
wav("bell", bell_ + b2, .7)
t = T(4.0)                                                                  # water rushing in (loop)
n = noise(t, 120, 1800) * (.7 + .3 * clouds(1, len(t), 2500)[0]); k = 6000
wav("flood", np.concatenate([n[:k] * np.linspace(0, 1, k) ** .5 + n[-k:] * np.linspace(1, 0, k) ** .5, n[k:-k]]), .5, False)
t = T(8.0)                                                                  # sea and wind (loop)
n = noise(t, 60, 900) * (.45 + .55 * np.sin(2 * np.pi * t / 4) ** 2) + noise(t, 250, 700) * (.5 + .5 * np.sin(2 * np.pi * t / 8)) * .3; k = 12000
wav("sea", np.concatenate([n[:k] * np.linspace(0, 1, k) ** .5 + n[-k:] * np.linspace(1, 0, k) ** .5, n[k:-k]]), .4, False)
t = T(.7)
wav("gull", band(np.sign(np.sin(2 * np.pi * np.cumsum(1500 - 700 * (t / .7) + 220 * np.sin(t * 60)) / RATE)), 900, 4200) * np.sin(np.clip(t / .7, 0, 1) * np.pi) ** .6, .35)
t = T(1.0)
wav("bite", noise(t, 100, 900) * np.exp(-((t - .08) / .05) ** 2) * 1.5 + noise(t, 700, 5000) * np.exp(-((t - .2) / .04) ** 2) + noise(t, 60, 400) * np.exp(-t * 5) * .6, .9)
t = T(.5)
wav("creak", band(np.sign(np.sin(2 * np.pi * np.cumsum(120 + 60 * t / .5 + 12 * np.sin(t * 70)) / RATE)), 200, 1500) * np.sin(np.clip(t / .5, 0, 1) * np.pi), .4)
t = T(.8)
wav("gate", sum((t > s) * np.exp(-np.clip(t - s, 0, 9) * 12) * sum(np.sin(2 * np.pi * f_ * t) for f_ in (310, 742, 1190, 1833)) * .25 for s in (0, .09)) + noise(t, 300, 3000) * np.exp(-t * 14), .85)
# a tune for a new ship: a horn over the water
t = T(2.2)
h = sum(np.sin(2 * np.pi * f_ * m_ * t) / m_ * np.clip((t - s) * 14, 0, 1) * np.exp(-np.clip(t - s - l, 0, 9) * 6) for f_, s, l in ((196, 0, .3), (262, .4, .3), (330, .8, .9)) for m_ in (1, 2, 3, 4, 5))
wav("horn", h, .6)
