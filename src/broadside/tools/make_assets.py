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
k = np.linspace(0, 1, 128)[:, None].repeat(8, 1)                 # the deeper, the darker (i_reef in the shader file)
tga("depth", np.ones((128, 8, 3)) * C(3, 15, 19) / 255, np.where(k > .02, .12 + .9 * (1 - (1 - k) ** 1.7), 0))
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
# a palm to walk under (maps/broadside.py)
bend = [np.array((26 * t * t, 5 * np.sin(3 * t), 290 * t)) for t in np.linspace(0, 1, 7)]
trunk = [rod(a, b, 11 - 1.0 * i, 9.6 - 1.0 * i, 8) for i, (a, b) in enumerate(zip(bend, bend[1:]))]
nuts = [blob(bend[-1] + (9 * np.cos(w), 9 * np.sin(w), -8), (6, 6, 7), 8) for w in (0, 2.1, 4.2)]
leaves = []
for q in range(10):
    w, l, h = q * np.pi / 5 + .2 * np.sin(q * 5), 140 + 22 * np.sin(q * 3), 26 + 20 * (q % 2)
    c, s = np.cos(w), np.sin(w)
    leaves.append(sheet([[bend[-1] + (c * l * u_ - s * o * 34, s * l * u_ + c * o * 34, h * 2 * u_ - (92 + h) * u_ * u_ - abs(o) * 10 * u_) for u_ in (0, .2, .4, .6, .8, 1)] for o in (-1, 0, 1)]))
md3("palm", [(S("beam"), join(*trunk, *nuts)), (S("isle_palm"), join(*leaves))])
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


# --------------------------------------------------------------------------------------------------
# The second time around: bigger ships, other guns, a treasure map, a kraken.
# (All new things are down here: the noise above stays the same then, and so do those files.)
# --------------------------------------------------------------------------------------------------
def poly_mask(size, draw, blur=0):
    im = Image.new("L", (size * 4, size * 4), 0)
    draw(ImageDraw.Draw(im), size * 4)
    im = im.resize((size, size), Image.LANCZOS)
    return np.asarray(im.filter(ImageFilter.GaussianBlur(blur)) if blur else im) / 255


# ------------------------------------------------------------ pictures
y, x = np.mgrid[0:64, 0:128].astype(float)
f = np.clip(1 - np.abs(y - 31.5) / 31.5, 0, 1) ** .7 * (.35 + .65 * clouds(64, 128, 13))
tga("smoketrail", np.ones((64, 128, 3)), f)
y, x = np.mgrid[0:64, 0:128].astype(float)                                  # powder: grains, thick in the middle
k = np.clip(1 - np.abs(y - 31.5 - 5 * np.sin(x / 128 * 2 * np.pi * 2)) / 24, 0, 1)
g = (rng.random((64, 128)) < .15 + .85 * k ** .8) * np.clip(k * 3, 0, 1)
tga("powder", mix(C(.035, .035, .04), C(.24, .23, .23), rng.random((64, 128)) ** 3), g)


def d_cross(d, n):
    q = lambda *a: [v * n for v in a]
    for a, b in (((.14, .17), (.86, .84)), ((.85, .13), (.16, .88))):
        d.line(q(*a, *b), fill=255, width=int(n * .17))
        for c in (a, b):
            d.ellipse(q(c[0] - .08, c[1] - .08, c[0] + .08, c[1] + .08), fill=255)


k = poly_mask(128, d_cross, .8)
k = np.clip(k * (.55 + .8 * clouds(128, 128, 5)), 0, 1)
tga("cross", mix(C(.42, .015, .01), C(.86, .06, .03), clouds(128, 128, 9)), np.clip(k * 1.5, 0, 1))
tga("dot", np.ones((32, 32, 3)), poly_mask(32, lambda d, n: d.ellipse((n * .06, n * .06, n * .94, n * .94), fill=255)))


def d_paper(d, n):
    g = np.random.default_rng(4)
    pts = []
    for i in range(160):
        a = i / 160 * 4
        s, t = int(a), a % 1
        o = .012 + .03 * abs(g.normal())
        pts.append({0: (t, o), 1: (1 - o, t), 2: (1 - t, 1 - o), 3: (o, 1 - t)}[s])
    d.polygon([(min(max(p[0], .01), .99) * n, min(max(p[1], .01), .99) * n) for p in pts], fill=255)


PY, PX = lambda v: .5 + v / 3900, lambda v: .5 + v / 2300                  # as OnMap in cg_deck.c


def d_ships(d, n):
    rib = [(-1400, 256), (-1120, 340), (-800, 360), (760, 360), (1040, 316), (1240, 236), (1380, 128), (1500, 30)]
    lw = int(n * .008)
    for c in (-600, 600):
        up, lo = [(PY(y_) * n, PX(c - w_) * n) for y_, w_ in rib], [(PY(y_) * n, PX(c + w_) * n) for y_, w_ in rib]
        d.line(up + lo[::-1] + up[:1], fill=255, width=lw, joint="curve")
        for y_ in (-640, 800):                                              # the high decks
            d.line((PY(y_) * n, PX(c - 345) * n, PY(y_) * n, PX(c + 345) * n), fill=170, width=int(lw * .7))
        for y_, r_ in ((-40, 60), (700, 46), (-1040, 40)):                  # masts
            d.ellipse((PY(y_ - r_) * n, PX(c - r_ * .62) * n, PY(y_ + r_) * n, PX(c + r_ * .62) * n), outline=255, width=int(lw * .8))
        for k_ in range(9):                                                 # planks
            y_ = -1250 + k_ * 280
            for o in (-160, 0, 160):
                d.line((PY(y_ + o * .4) * n, PX(c + o) * n, PY(y_ + 150 + o * .4) * n, PX(c + o) * n), fill=70, width=max(1, lw // 3))
    for i in range(7):                                                      # waves between them
        a = -1500 + i * 460
        d.arc((PY(a) * n, PX(-90) * n, PY(a + 150) * n, PX(60) * n), 200, 340, fill=150, width=lw // 2)
        d.arc((PY(a + 130) * n, PX(-90) * n, PY(a + 280) * n, PX(60) * n), 200, 340, fill=150, width=lw // 2)
    d.line((.955 * n, .20 * n, .955 * n, .04 * n), fill=255, width=lw // 2); d.polygon([(.955 * n, .03 * n), (.94 * n, .075 * n), (.97 * n, .075 * n)], fill=255)


paper = mix(C(.62, .47, .27), C(.93, .82, .58), np.clip(clouds(256, 256, 50) * .7 + clouds(256, 256, 6) * .4, 0, 1))
yy, xx = np.mgrid[0:256, 0:256] / 255 * 2 - 1
edge = np.clip((np.maximum(np.abs(xx), np.abs(yy)) - .74) * 3.2, 0, 1)
paper = mix(paper, C(.30, .17, .07), edge * .8)
for c in (85, 171):                                                         # where it was folded
    paper = paper * (1 - .22 * np.exp(-((np.arange(256) - c) / 2.0) ** 2))[None, :, None] * (1 + .10 * np.exp(-((np.arange(256) - c - 4) / 3.0) ** 2))[None, :, None]
ink = poly_mask(256, d_ships)
tga("parchment", mix(paper, C(.22, .11, .05), ink * .82), poly_mask(256, d_paper))
yy, xx = np.mgrid[0:128, 0:128] / 127 * 2 - 1                               # the sea when something is below it
f = np.clip((1 - np.abs(yy) ** 3) * 1.25, 0, 1) * np.clip((1 - np.abs(xx) ** 4) * 1.6, 0, 1)
tga("darkwater", mix(C(.004, .008, .02), C(.02, .045, .06), clouds(128, 128, 9)), f * (.72 + .28 * clouds(128, 128, 16)))
yy, xx = np.mgrid[0:128, 0:128] / 127 * 2 - 1                               # an eye in it
r = np.hypot(xx, yy * 1.25)
iris = np.clip(1 - np.abs(r - .36) / .34, 0, 1) * (.7 + .5 * np.abs(np.sin(np.arctan2(yy, xx) * 17)))
slit = np.clip((np.hypot(xx * 1.05, yy * 5.6) - .42) * 6, 0, 1)
tga("krakeneye", (iris * slit)[..., None] * C(1, .72, .12) + (np.clip(1 - r, 0, 1) ** 2 * .35 * slit)[..., None] * C(.3, .8, .35))
k = clouds(256, 256, 24) * .6 + clouds(256, 256, 7) * .4                    # its skin
skin = mix(C(.16, .035, .07), C(.50, .16, .17), k)
spots = np.clip(clouds(256, 256, 11) * 5 - 3.3, 0, 1)
tga("tentacle", mix(skin, C(.72, .42, .28), spots * .55) * (.8 + .35 * clouds(256, 256, 3))[..., None])
yy, xx = np.mgrid[0:64, 0:64] / 63 * 2 - 1
r = np.hypot(xx, yy)
tga("sucker", mix(C(.80, .58, .50), C(.26, .08, .10), np.clip(1 - np.abs(r - .30) * 3.2, 0, 1)) * (.85 + .25 * clouds(64, 64, 6))[..., None])
y, x = np.mgrid[0:256, 0:256].astype(float)                                 # its mouth: rings of wet flesh, black deep down (bottom of the picture)
k = clouds(256, 256, 14)
ringy = .5 + .5 * np.sin(y / 256 * 2 * np.pi * 7 + 5 * k)
tga("gullet", mix(C(.22, .02, .035), C(.74, .20, .18), np.clip(ringy * .7 + k * .4, 0, 1)) * (np.clip(1.12 - y / 256 * 1.05, .03, 1) ** 1.4)[..., None])
tga("slime", mix(C(.08, .06, .10), C(.30, .24, .30), clouds(128, 128, 7)), np.clip(1 - np.hypot(*(np.mgrid[0:128, 0:128] / 63.5 - 1)), 0, 1) ** .6 * np.clip(clouds(128, 128, 10) * 3 - .9, 0, 1))
wood = planks(256, 10, C(.30, .035, .025), C(.66, .10, .06))
m = np.asarray(Image.fromarray((skull_mask(256, False) * 255).astype("u1")).resize((108, 150), Image.LANCZOS)) / 255
label = np.zeros((256, 256)); label[52:202, 10:118] = m; label[52:202, 138:246] = m
tga("redbarrel", mix(wood, C(.93, .86, .70), label * (.6 + .4 * clouds(256, 256, 6))))
rag = cloth(C(.78, .68, .54), C(.42, .32, .24), 3, 128)
tga("rag", rag, torn(128, .42) * (clouds(128, 128, 10) < .8))
rag = cloth(C(.42, .07, .06), C(.10, .03, .03), 2, 128)
tga("bandana", rag)
yy, xx = np.mgrid[0:128, 0:128] / 127 * 2 - 1
k = clouds(128, 128, 22) * .55 + clouds(128, 128, 4) * .45
tga("oldbone", mix(C(.34, .26, .16), C(.86, .79, .62), np.clip(k * 1.25, 0, 1)) * (.82 + .3 * clouds(128, 128, 2))[..., None])


y, x = np.mgrid[0:128, 0:128].astype(float)
k = clouds(128, 128, 3)[:, :1] * .5 + clouds(128, 128, 26) * .5
tga("steel", mix(C(.36, .38, .41), C(.78, .80, .82), k) * (1 - .5 * np.clip(clouds(128, 128, 14) * 4 - 2.9, 0, 1))[..., None])


# ------------------------------------------------------------ icons
def p_hook(d):
    d.arc((70, 30, 200, 160), 150, 395, fill=255, width=22)
    d.line((186, 128, 150, 172), fill=255, width=20)
    d.polygon([(74, 118), (100, 108), (66, 66)], fill=255)
    d.polygon([(176, 150), (128, 176), (70, 240), (150, 244), (190, 196)], fill=255)


def p_handcannon(d):
    d.polygon([(70, 82), (222, 46), (236, 104), (86, 142)], fill=255); d.ellipse((210, 38, 246, 112), fill=255)
    d.polygon([(66, 96), (108, 134), (62, 226), (18, 206)], fill=255)
    d.ellipse((216, 56, 238, 96), fill=0)


def p_musket(d):
    d.line((74, 170, 246, 34), fill=255, width=15)
    d.polygon([(10, 206), (34, 244), (108, 178), (84, 148)], fill=255)
    d.arc((78, 142, 122, 192), 0, 190, fill=255, width=7); d.line((104, 134, 92, 108), fill=255, width=11)


def p_axe(d):
    d.line((52, 236, 174, 40), fill=255, width=17)
    d.polygon([(136, 58), (190, 88), (176, 170), (72, 96)], fill=255)
    d.pieslice((52, 34, 190, 172), 80, 205, fill=255)
    d.polygon([(172, 46), (196, 62), (240, 34)], fill=255)


def p_flare(d):
    d.polygon([(44, 118), (170, 118), (170, 158), (100, 158), (84, 230), (38, 230), (56, 156), (44, 148)], fill=255)
    for i in range(9):
        w = i * np.pi / 4.5
        d.line((206, 96, 206 + 44 * np.cos(w), 96 + 44 * np.sin(w)), fill=255, width=9)
    d.ellipse((188, 78, 224, 114), fill=255)


def p_map(d):
    d.polygon([(28, 58), (96, 36), (160, 62), (230, 40), (230, 200), (160, 222), (96, 196), (28, 218)], fill=255)
    for a in ((96, 40, 96, 194), (160, 64, 160, 220)):
        d.line(a, fill=90, width=6)
    d.line((174, 96, 214, 142), fill=0, width=13); d.line((214, 96, 174, 142), fill=0, width=13)
    for i in range(4):
        d.line((46 + i * 28, 168 - i * 13, 60 + i * 28, 162 - i * 13), fill=0, width=8)


icon("hook", C(.85, .90, .95), p_hook)
icon("handcannon", C(1, .72, .38), p_handcannon)
icon("musket", C(1, .86, .45), p_musket)
icon("axe", C(.80, .88, .95), p_axe)
icon("flare", C(1, .30, .22), p_flare)
icon("map", C(1, .86, .56), p_map)


# ------------------------------------------------------------ guns (they point along x)
def path(pts, rs, sides=8):
    """A bent rod in one piece, closed at its ends"""
    pts, rs = np.array(pts, float), list(rs)
    d = np.gradient(pts, axis=0)
    d /= np.linalg.norm(d, axis=1)[:, None] + 1e-9
    u = np.cross(d[0], (0, 0, 1) if abs(d[0][2]) < .9 else (1, 0, 0))
    v, n, st, tri = [], [], [], []
    l_ = 0
    for k_, (p_, e, r_) in enumerate(zip(pts, d, rs)):
        u = u - e * np.dot(u, e); u /= np.linalg.norm(u)
        w_ = np.cross(e, u)
        l_ += np.linalg.norm(p_ - pts[k_ - 1]) if k_ else 0
        for a in np.arange(sides + 1) * 2 * np.pi / sides:
            o = u * np.cos(a) + w_ * np.sin(a)
            v.append(p_ + o * r_); n.append(o); st.append((a / np.pi, l_ / 16))
    for k_ in range(len(pts) - 1):
        for a in range(sides):
            q = k_ * (sides + 1) + a
            tri += [(q, q + sides + 1, q + 1), (q + 1, q + sides + 1, q + sides + 2)]
    for k_, e, up in ((0, -d[0], 0), (len(pts) - 1, d[-1], 1)):
        c = len(v)
        v.append(pts[k_] + e * rs[k_] * .45); n.append(e); st.append((0, 0))
        for a in range(sides):
            q = k_ * (sides + 1) + a
            tri.append((q, c, q + 1) if up else (q, q + 1, c))
    return np.array(v), np.array(n), np.array(st, float), np.array(tri)


bend = [(15 + 5.6 * np.sin(a) - 0, 0, 5.4 - 5.4 * np.cos(a) - .4) for a in np.linspace(0, 4.35, 12)]
md3("hookhand", [(S("steel"), path([(4, 0, -.4), (10, 0, -.4)] + bend, [1.35, 1.25] + list(np.linspace(1.2, .16, 12)))),
                 (S("gunwood"), join(tox(lathe([(.01, -14), (3.4, -14), (3.7, -6), (3.3, 0), (.01, 0)], 12)))),
                 (S("brassgun"), join(tox(lathe([(3.4, -1), (3.9, -1), (4.0, 1), (2.6, 3.6), (1.6, 4.6), (.01, 4.6)], 12)), *[move(tox(hoop(3.6, 0, 1.2, .3, 12)), (x_, 0, 0)) for x_ in (-12, -7)]))], [("tag_flash", (20, 0, 0))])
stock = join(rod((-10, 0, -8), (-4, 0, -1.4), 2.1, 1.9), rod((-4, 0, -1.2), (6, 0, -1.4), 2.0, 2.1), blob((-10.4, 0, -8.6), (2.5, 2.2, 2.2), 10))
tube = tox(lathe([(.01, -7), (1.2, -6.6), (1.6, -5.8), (1.0, -5.2), (3.6, -4.2), (4.0, -2.4), (3.7, -1.6), (3.6, 4), (4.0, 4.4), (4.0, 5.6), (3.4, 6), (3.2, 13), (4.4, 15), (4.7, 16.6), (4.2, 17.4), (2.9, 17.4), (2.8, 6), (.01, 6)], 16))
md3("handcannon", [(S("gunwood"), stock), (S("cannon"), move(tube, (0, 0, 1.9))),
                   (S("brassgun"), join(*[move(tox(hoop(r_, 0, 1.0, .45, 14)), (x_, 0, 1.9)) for x_, r_ in ((2, 3.6), (9.5, 3.35))], rod((-1, -4.4, 1.9), (-1, 4.4, 1.9), 1.0, 1.0, 8), rod((-3, 0, -3.4), (0, 0, -4.8), .4, .4, 5), rod((0, 0, -4.8), (2, 0, -3), .4, .4, 5))),
                   (S("rope"), path([(-2.6, 0, 5.2), (-2.8, .4, 7.4), (-4.4, 1.0, 8.2)], [.45, .4, .3], 6))], [("tag_flash", (19, 0, 1.9))])
stock = join(rod((-19, 0, -5.4), (-7, 0, -1.6), 2.5, 1.5), rod((-7, 0, -1.6), (16, 0, -.9), 1.5, 1.1), blob((-19, 0, -5.3), (1.5, 1.4, 3.1), 10))
md3("musket", [(S("gunwood"), stock), (S("brassgun"), join(tox(move(lathe([(.01, -7), (1.35, -7), (1.35, -2), (1.0, 4), (.92, 30), (1.35, 31), (1.35, 32.4), (.7, 32.4), (.6, 28)], 12), (0, .9, 0))) if False else move(tox(lathe([(.01, -7), (1.35, -7), (1.35, -2), (1.0, 4), (.92, 30), (1.35, 31), (1.35, 32.4), (.7, 32.4), (.6, 28)], 12)), (0, 0, .9)),
                                                           *[move(tox(hoop(1.35, 0, .9, .35, 10)), (x_, 0, .2)) for x_ in (3, 10, 16)], slab(-19.8, -.9, -8.2, -19.2, .9, -2.4),
                                                           rod((-6, 0, -2.6), (-4, 0, -4.4), .35, .35, 5), rod((-4, 0, -4.4), (-1.4, 0, -2.4), .35, .35, 5))),
               (S("iron"), join(slab(-6, 1.1, -.8, -.6, 2.1, 1.1), rod((-5, 1.7, .8), (-2.8, 1.7, 3.8), .55, .4, 6), rod((29, 0, 1.8), (29.6, 0, 3.0), .3, .15, 5)))], [("tag_flash", (34, 0, .9))])


def blade(z, k=1.0):
    """An axe's head, thin at its edge. The edge looks along x"""
    out, inner = [(8.6, 6.4), (10.0, 3.4), (10.5, 0), (10.0, -3.8), (8.2, -7.6)], [(1.2, 2.0), (1.2, 1.2), (1.2, 0), (1.2, -1.4), (1.2, -2.4)]
    f_ = lambda s_: sheet([[(a[0] * k, 0, z + a[1] * k) for a in out], [(b[0] * k, s_ * 1.0 * k, z + b[1] * k) for b in inner]])
    return [f_(1), f_(-1)]


helve = path([(-3.4, 0, -12), (-1.4, 0, -4), (0, 0, 6), (.4, 0, 21)], [1.25, 1.0, .95, 1.05])
md3("axe", [(S("gunwood"), helve), (S("steelflat"), join(*blade(16.5, 1.15), rod((-1, 0, 16.5), (-7.4, 0, 15.4), 1.5, .15, 6))),
            (S("iron"), join(slab(-1.7, -1.4, 14, 1.9, 1.4, 19.4))), (S("rope"), join(*[move(hoop(1.05, 0, 1.1, .3, 8), (-3.0 + i_ * .42, 0, -10.6 + i_ * 1.5)) for i_ in range(5)]))], [("tag_flash", (10, 0, 16))])
grip = join(rod((-8, 0, -7.6), (-4.4, 0, -.6), 1.7, 1.45), rod((-4.4, 0, -.2), (2, 0, -.4), 1.4, 1.3), blob((-8.2, 0, -8), (1.9, 1.7, 1.6), 8))
md3("flaregun", [(S("gunwood"), grip), (S("brassgun"), join(move(tox(lathe([(.01, -5), (2.2, -5), (2.4, -4), (2.4, 9), (2.8, 9.6), (2.8, 11), (1.9, 11), (1.8, 2), (.01, 2)], 14)), (0, 0, 1.4)), rod((-3, 0, -2.4), (-1, 0, -4.2), .35, .35, 5), rod((-1, 0, -4.2), (1.2, 0, -1.8), .35, .35, 5), rod((-5.4, 0, 2.6), (-7, 0, 4.6), .6, .45, 6))),
                 (S("redflat"), join(*[move(tox(hoop(2.4, 0, 1.6, .25, 14)), (x_, 0, 1.4)) for x_ in (1.5, 5.5)]))], [("tag_flash", (13, 0, 1.4))])
page = sheet([[(4.4 + .8 * np.cos(u_ * 5) + (v_ - .5) * -2.6, 10 - 20 * u_, 12 - 14.5 * v_) for u_ in np.linspace(0, 1, 9)] for v_ in np.linspace(0, 1, 4)])
rolls = [move(toy(lathe([(.01, -10.6), (.9, -10.6), (.9, 10.6), (.01, 10.6)], 9)), (x_, 0, z_)) for x_, z_ in ((5.9, 12.2), (3.4, -2.6))]
md3("map", [(S("parchmentv"), page), (S("ragv"), join(*rolls))], [("tag_flash", (8, 0, 5))])

# ammunition
w, i = barrel(6.4, 15, 12)
cart = lambda x_, y_, z_: rod((x_, y_, z_), (x_, y_, z_ + 11), 1.9, 1.9, 9)
md3("ammo_flare", [(S("crate"), join(slab(-9, -7, -13, 9, 7, -4))), (S("redflat"), join(*[cart(x_, y_, -8) for x_ in (-5, 0, 5) for y_ in (-3, 3)])), (S("brassgun"), join(*[move(hoop(1.9, 0, 1.6, .25, 9), (x_, y_, 2.2)) for x_ in (-5, 0, 5) for y_ in (-3, 3)]))])
pile = [blob((4.4 * a, 4.4 * b, -9), (4.3, 4.3, 4.3), 10) for a, b in ((-1, -1), (1, -1), (-1, 1), (1, 1))] + [blob((0, 0, -2.8), (4.3, 4.3, 4.3), 10)]
md3("ammo_balls", [(S("cannon"), join(*pile)), (S("crate"), slab(-10, -10, -14.5, 10, 10, -12.6))])
sack_ = join(lathe([(.01, -13), (6.4, -13), (8.0, -8), (6.8, -2), (2.6, 1.4), (1.9, 2.6), (3.6, 5.2), (.01, 4.2)], 12))
md3("ammo_musket", [(S("ragv"), sack_), (S("rope"), hoop(2.0, 2.4, 1.3, .6, 10)), (S("brassgun"), join(*[blob(p_, (1.5, 1.5, 1.5), 7) for p_ in ((8, 6, -11.6), (10, 2, -11.6), (9, -6, -11.6), (5.6, 9, -11.6), (8.6, 3.4, -9.4))]))])

# ------------------------------------------------------------ things that break
md3("barrel", [(S("barrelwood"), barrel(15, 42)[0]), (S("iron"), barrel(15, 42)[1])])
w, i = barrel(15, 42)
rr = np.hypot(w[0][:, 0], w[0][:, 1])
ang = np.arctan2(w[0][:, 1], w[0][:, 0]) / (2 * np.pi) % 1
n_ = w[2][:, 0] / 2                                                         # (0..1 around, no seam)
w = (w[0], w[1], np.stack([n_ * 2, 1 - w[0][:, 2] / 42], 1), w[3])
md3("redbarrel", [(S("redbarrel"), w), (S("iron"), i), (S("rope"), path([(3, 0, 40), (4, 1, 45), (7, 0, 47)], [.8, .6, .4], 6))])
c_ = [slab(-18.6, -18.6, 1.4, 18.6, 18.6, 38.6, 37.2)]
rail = [slab(a * 18 - 2, b * 18 - 2, 0, a * 18 + 2, b * 18 + 2, 40) for a in (-1, 1) for b in (-1, 1)]
rail += [slab(-16, b * 18 - 2, z_, 16, b * 18 + 2, z_ + 4) for b in (-1, 1) for z_ in (0, 36)] + [slab(b * 18 - 2, -16, z_, b * 18 + 2, 16, z_ + 4) for b in (-1, 1) for z_ in (0, 36)]
md3("crate", [(S("crate"), join(*c_)), (S("beam"), join(*rail))])


# ------------------------------------------------------------ the skeletons in the brig
def frame(up, front):
    """Three directions: front, left, up"""
    up = np.array(up, float) / np.linalg.norm(up)
    front = np.array(front, float) - up * np.dot(front, up); front /= np.linalg.norm(front)
    return np.array([front, np.cross(up, front), up])


def put(m, f_, at_):
    return m[0] @ f_ + np.array(at_, float), m[1] @ f_, m[2], m[3]


def bone(a, b, r):
    """Thin in the middle, with knobs"""
    a, b = np.array(a, float), np.array(b, float)
    e = (b - a) / np.linalg.norm(b - a)
    s_ = np.cross(e, (.3, .2, 1)); s_ /= np.linalg.norm(s_)
    at_ = lambda t_: a + (b - a) * t_
    out = [path([a - e * r * .3, at_(.07), at_(.2), at_(.5), at_(.8), at_(.93), b + e * r * .3], [r * k_ for k_ in (1.0, 1.25, .8, .68, .8, 1.25, 1.0)], 6)]
    return out + [blob(p_ + s_ * o * r * .75, (r * 1.1,) * 3, 5) for p_ in (a, b) for o in (-1, 1)]


def skull2(jaw=.0):
    """Looks along x, middle of the brain at 0. (bone, holes)"""
    b_ = [blob((-.6, 0, 1.2), (5.2, 4.1, 4.3), 14), blob((2.2, 0, .6), (3.2, 3.6, 3.2), 12), blob((2.7, 0, -2.6), (2.5, 2.3, 2.0), 10)]
    b_ += [blob((3.6, y_ * 2.4, -1.5), (1.5, 1.3, .9), 8) for y_ in (-1, 1)]                       # cheeks
    b_ += [blob((4.5, y_ * 1.75, 1.7), (1.0, 1.7, .55), 8) for y_ in (-1, 1)]                      # brows
    b_ += [path([(4.6 - abs(y_) * .28, y_, -3.4), (4.7 - abs(y_) * .28, y_, -4.7)], [.34, .26], 4) for y_ in np.linspace(-1.75, 1.75, 7)]
    c_, s_ = np.cos(jaw), np.sin(jaw)
    turn_ = lambda p_: ((p_[0] + 1) * c_ + (p_[2] + 2) * s_ - 1, p_[1], -(p_[0] + 1) * s_ + (p_[2] + 2) * c_ - 2)
    arc = [turn_((x_, y_, z_)) for x_, y_, z_ in ((-1.4, 3.1, -1.8), (-.6, 3.0, -4.6), (2.4, 2.3, -6.2), (4.4, .9, -6.5), (4.4, -.9, -6.5), (2.4, -2.3, -6.2), (-.6, -3.0, -4.6), (-1.4, -3.1, -1.8))]
    b_ += [path(arc, [.6, .75, .85, .95, .95, .85, .75, .6], 6)]
    b_ += [path([turn_((4.5 - abs(y_) * .4, y_, -6.0)), turn_((4.6 - abs(y_) * .4, y_, -4.9))], [.32, .26], 4) for y_ in np.linspace(-1.5, 1.5, 6)]
    h_ = [blob((4.35, y_ * 1.8, .25), (1.35, 1.32, 1.25), 9) for y_ in (-1, 1)] + [blob((5.1, 0, -1.7), (.55, .62, .95), 7)]
    return join(*b_), join(*h_)


def body_(hip, chest, neck, front, look, up, legs, arms, jaw=.1, hat=True, shirt=True):
    """Points in the world. legs: (knee, foot, toes), arms: (elbow, hand, fingers) for right and left"""
    hip, chest, neck = (np.array(p_, float) for p_ in (hip, chest, neck))
    b_, black, rag_, red = [], [], [], []
    f_ = frame(chest - hip, front)
    p_ = put(join(blob((0, 3.4, .6), (2.0, 3.2, 3.3), 8), blob((0, -3.4, .6), (2.0, 3.2, 3.3), 8), blob((-1.2, 0, 0), (1.8, 2.2, 2.6), 8), blob((1.6, 0, -1.8), (.9, 2.6, 1.0), 8)), f_, hip)
    b_.append(p_)
    for a, c, n_v in ((hip, chest, 5), (chest, neck, 7)):                   # the spine
        for k_ in range(n_v):
            q_ = a + (c - a) * (k_ + .6) / n_v
            fr = frame(c - a, front)
            b_.append(put(join(blob((-1.6, 0, 0), (1.25, 1.35, .95), 6), path([(-2.4, 0, 0), (-4.0, 0, -.7)], [.5, .2], 4)), fr, q_))
    fr = frame(neck - chest, front)
    high = np.linalg.norm(neck - chest)
    for k_ in range(7):                                                     # ribs: round, and hanging to the front
        z_ = high * (.02 + .125 * k_)
        w_, d_ = 5.9 - .30 * abs(k_ - 2.4) ** 1.35, 7.4 - .42 * abs(k_ - 2.2) ** 1.3
        for s_ in (-1, 1):
            if (k_, s_) in ((1, 1), (4, -1)):
                pts = [(a, 1) for a in (0, .55, 1.1)]                       # a broken one
            else:
                pts = [(a, 1) for a in (0, .55, 1.1, 1.7, 2.25, 2.8)]
            pp = [(-1.6 + d_ * .5 * (1 - np.cos(a)) , s_ * w_ * np.sin(a) ** .8 if a else s_ * .8, z_ + 1.0 - 2.9 * (a / 2.8)) for a, _ in pts]
            b_.append(put(path(pp, list(np.linspace(.62, .42, len(pp))), 4), fr, chest))
    b_.append(put(path([(5.4, 0, high * .74), (5.8, 0, high * .4), (5.2, 0, high * .08)], [.9, .95, .5], 6), fr, chest))
    sh = [neck + fr[1] * s_ * 7.4 - fr[2] * 1.8 for s_ in (-1, 1)]
    for s_, p_ in zip((-1, 1), sh):                                          # shoulders
        b_ += [path([neck + fr[0] * 4.2 - fr[2] * 1.4 + fr[1] * s_ * .8, p_ + fr[0] * 1.8 + fr[2] * .8, p_], [.6, .55, .9], 6)]
        b_.append(put(blob((-1.8, s_ * 5.2, high * .62), (.6, 2.2, 3.2), 7), fr, chest))
    for (k_, a_, t_), s_ in zip(legs, (-1, 1)):
        h_ = hip + f_[1] * s_ * 4.4 - f_[2] * .8
        b_ += bone(h_, k_, 1.25) + bone(k_, a_, 1.0) + [blob(a_, (1.5, 1.5, 1.4), 7)]
        k_, a_, t_ = (np.array(v_, float) for v_ in (k_, a_, t_))
        side_ = np.cross(t_ - a_, (0, 0, 1)); side_ /= np.linalg.norm(side_) + 1e-9
        for o in (-1.2, -.6, 0, .6, 1.2):
            b_.append(path([a_, a_ + (t_ - a_) * .6 + side_ * o * .8, t_ + side_ * o * 1.15], [.55, .42, .25], 4))
    for (e_, h_, t_), p_ in zip(arms, sh):
        b_ += bone(p_, e_, 1.0) + bone(e_, h_, .82) + [blob(h_, (1.15, 1.15, .95), 7)]
        h_, t_ = np.array(h_, float), np.array(t_, float)
        side_ = np.cross(t_ - h_, (0.2, .1, 1)); side_ /= np.linalg.norm(side_) + 1e-9
        for o in (-1.5, -.75, 0, .75, 1.5):
            b_.append(path([h_, h_ + (t_ - h_) * .5 + side_ * o * .75, t_ + side_ * o * 1.1 - np.array((0, 0, .5 * abs(o)))], [.42, .34, .2], 4))
    sk, ho = skull2(jaw)
    fs = frame(up, look)
    top_ = neck + fs[2] * 7.6 + fs[0] * .8
    b_.append(rod(neck, neck + fs[2] * 4.5, .9, .9, 6))
    b_.append(put(sk, fs, top_)); black.append(put(ho, fs, top_))
    if hat:                                                                 # a scarf around the head
        v_, n_, st_, tr_ = blob((-.7, 0, 1.5), (5.5, 4.45, 4.6), 14)
        keep = (v_[tr_][:, :, 2] + v_[tr_][:, :, 0] * .12 > 1.7).all(1)
        red.append(put((v_, n_, st_, tr_[keep]), fs, top_)); red.append(put(path([(-5.6, 1, 2), (-7.4, 1.6, -.5), (-7.8, 1.2, -4)], [.9, .8, .3], 5), fs, top_))
    if shirt:                                                               # what's left of a shirt, and trousers
        g_ = np.random.default_rng(int(abs(hip[0] * 7 + chest[2] * 3)) + 5)
        rows = []
        for j in range(6):
            t_ = j / 5
            row = []
            for a in np.linspace(-2.6, 2.6, 13):
                w_ = 7.0 + g_.normal() * .45 + t_ * .9
                row.append((-1.2 + (5.6 + t_ * 1.4) * np.cos(a) * 1.0 + 1.2, w_ * np.sin(a), high * (.93 - t_ * 1.05)))
            rows.append(row)
        rag_.append(put(sheet(rows), fr, chest))
        for (k_, a_, t_), s_ in zip(legs, (-1, 1)):
            h_ = hip + f_[1] * s_ * 4.2; k_ = np.array(k_, float)
            ax = frame(h_ - k_, front)
            l_ = np.linalg.norm(k_ - h_)
            rows = [[(np.cos(a) * (3.4 - .3 * j) + g_.normal() * .2, np.sin(a) * (3.4 - .3 * j) + g_.normal() * .2, l_ * (1.05 - .23 * j)) for a in np.linspace(0, 2 * np.pi, 10)] for j in range(4)]
            for r_ in rows:
                r_[-1] = r_[0]
            rag_.append(put(sheet(rows), ax, k_))
    return b_, black, rag_, red


def shackle(at_, along, r=2.0):
    f_ = frame(along, (.31, .2, .4))
    return put(join(hoop(r, 0, 2.0, .7, 10)), f_, at_)


def chain(a, b, sag=0.0, size=1.0):
    """Links from a to b"""
    a, b = np.array(a, float), np.array(b, float)
    n = max(3, int(np.linalg.norm(b - a) * (1 + abs(sag) / 40) / (2.7 * size)))
    p_ = [a + (b - a) * k_ / n - np.array((0, 0, 4 * sag * (k_ / n) * (1 - k_ / n))) for k_ in range(n + 1)]
    out = []
    for k_, (u_, v_) in enumerate(zip(p_, p_[1:])):
        f_ = frame(v_ - u_, (.9, .1, .3) if k_ % 2 else (.1, .95, -.2))
        l_ = np.linalg.norm(v_ - u_) * .72
        ov = [(np.cos(a_) * size * .95, 0, np.sin(a_) * l_) for a_ in np.linspace(0, 2 * np.pi, 6)]
        out.append(put(path(ov, [.32 * size] * 6, 3), f_, (u_ + v_) / 2))
    return out


def skeleton(name, made, iron_):
    b_, black, rag_, red = made
    parts = [(S("oldbone"), join(*b_)), (S("black"), join(*black)), (S("iron"), join(*iron_))]
    if rag_:
        parts.append((S("rag"), join(*rag_)))
    if red:
        parts.append((S("bandana"), join(*red)))
    md3(name, parts)


# one: sits at the wall (at x = 0, looks along x), a knee up, an arm on it, the head sunk to a shoulder
s1 = body_((5.5, 0, 4.4), (4.6, .3, 14.5), (5.2, .8, 29), (1, 0, .1), (1, .45, -.55), (.42, .30, 1),
           (((22, -8.5, 15), (28, -8, 1.6), (35, -9, 1.2)), ((22.5, 8, 3.0), (39.5, 11, 2.2), (43, 13, 7.5))),
           (((13.5, -12.5, 17.5), (22.5, -7.5, 17.8), (28.5, -6.5, 14.2)), ((3.4, 14.5, 17), (9, 18.5, 3.4), (15, 20.5, 1.2))), .5)
skeleton("skeleton1", s1, [shackle((37, 10.6, 2.4), (1, .2, 0)), move(toy(hoop(2.2, 0, .8, .7, 10)), (1, 24, 7))] + chain((35.6, 10.4, 1.0), (22, 20, .9), 0, 1.15) + chain((22, 20, .9), (1.4, 24, 5.4), 0, 1.15))
# two: lies on the back, one arm stretched out after something (its head to +x)
s2 = body_((-9, 0, 3.2), (1.5, .4, 4.2), (15.5, 1.5, 4.0), (0, .12, 1), (.25, .75, .62), (1, .25, -.05),
           (((-24, -5, 9.5), (-39, -8, 1.8), (-43.5, -9.5, 6.8)), ((-26, 9, 2.6), (-20.5, 25, 2.0), (-20, 28.5, 6))),
           (((8.5, -14.5, 1.6), (-2, -19.5, 1.6), (-8, -20.5, .9)), ((25, 15, 1.8), (37, 21.5, 1.6), (43.5, 24.5, .8))), .75)
skeleton("skeleton2", s2, [shackle((-1, -19, 1.8), (1, .5, 0))] + chain((-2.6, -19.6, .9), (-20, -30, .9), 0, 1.15))
# three: hangs at the wall by the wrists, the knees gave in
s3 = body_((7.2, 0, 27), (5.4, 0, 37), (6.6, 0, 51.5), (1, 0, -.1), (1, -.35, -1.0), (.72, -.22, 1),
           (((17.5, -6, 14.5), (5.5, -6.4, 2.6), (12, -7.4, 1.0)), ((18.6, 5, 16), (8, 6.6, 3.2), (14.4, 7.6, 1.0))),
           (((8.4, -17.5, 58.5), (4.6, -21.5, 73), (6.6, -20.4, 78.6)), ((8.4, 17.5, 58.5), (4.6, 21.5, 73), (8.4, 23.5, 77.4))), .28, False)
skeleton("skeleton3", s3, [shackle((4.9, s_ * 21, 71.4), (-.1, s_ * .25, 1)) for s_ in (-1, 1)] + chain((4, -21.8, 73.6), (.6, -26, 92), 0, 1.25) + chain((4, 21.8, 73.6), (.6, 26, 92), 0, 1.25)
         + [move(tox(lathe([(.01, 0), (3.2, 0), (3.2, 1), (.01, 1)], 8)), (0, s_ * 26, 93)) for s_ in (-1, 1)])

# ------------------------------------------------------------ the kraken
# a piece of a tentacle: 32 long (z), 12 thick, the suckers at +y
tube = lathe([(9.4, -5), (12, 1), (12.2, 16), (12, 31), (9.4, 37)], 12)
sucks = []
for z_ in (3, 13.5, 24):
    for x_ in (-4.4, 4.4):
        f_ = frame((x_ * .55, 1, 0), (0, 0, 1))
        sucks.append(put(lathe([(4.1, -2.6), (4.3, 0), (3.4, 1.7), (2.2, 1.3), (1.6, -.6), (.01, -1.1)], 9), f_, (x_ * 1.02, 10.6, z_ + (2 if x_ > 0 else -2))))
md3("tentacle", [(S("tentacle"), tube), (S("sucker"), join(*sucks))])
tip = lathe([(9.4, -5), (12, 1), (11.4, 14), (8.4, 30), (4, 46), (.01, 54)], 12)
md3("tentacle_tip", [(S("tentacle"), tip), (S("sucker"), join(*[put(lathe([(3.4 - i_ * .7, -2.2), (3.6 - i_ * .7, 0), (1.6, 1.0), (.01, -.8)], 8), frame((0, 1, .12 * i_), (0, 0, 1)), (0, 10.4 - i_ * 2.0, 3 + i_ * 11)) for i_ in range(3)]))])
ragged = lathe([(9.4, -5), (12, 1), (12.4, 14), (12.0, 22), (9.8, 24)], 12)
md3("tentacle_cut", [(S("tentacle"), ragged), (S("gulletv"), lathe([(9.8, 24), (7.4, 20.5), (4, 22), (.01, 19)], 12)), (S("sucker"), join(*sucks[:2])), (S("oldbone"), blob((0, 0, 20), (2.6, 2.6, 3), 8))])
# the mouth: as big as a ship (the game draws it four times this size), rings of teeth that lean in
RX, RY = 178, 412
rows = []
for r_, z_ in ((1.09, -95), (1.09, -4), (1.05, 11), (.985, 12), (.93, -2), (.86, -34), (.72, -74), (.5, -112), (.2, -140), (.01, -146)):
    rows.append([(RX * r_ * np.cos(a), RY * r_ * np.sin(a), z_ + (3.4 * np.sin(a * 9) if z_ > -20 else 0)) for a in np.linspace(0, 2 * np.pi, 57)])
for r_ in rows:
    r_[-1] = r_[0]
lip, throat = sheet(rows[:4][::-1]), sheet(rows[3:][::-1])
rep = lambda m, a, b: (m[0], m[1], m[2] * (a, b), m[3])
teeth = []
for k_, (r_, z_, n, l_) in enumerate(((1.0, 8, 46, 46), (.925, -6, 40, 32), (.85, -40, 34, 26))):
    for q_ in range(n):
        a = 2 * np.pi * (q_ + .5 * k_) / n + rng.normal() * .015
        l2 = l_ * rng.uniform(.72, 1.18)
        p_ = np.array((RX * r_ * np.cos(a), RY * r_ * np.sin(a), z_))
        o = np.array((np.cos(a) / RX, np.sin(a) / RY, 0)); o /= np.linalg.norm(o)
        teeth.append(path([p_ - (0, 0, 5), p_ + o * 2 + (0, 0, l2 * .5), p_ - o * l2 * .34 + (0, 0, l2)], [6.4 * l_ / 36, 4.4 * l_ / 36, .25], 5))
# (that was its first mouth. "krakenbody" at the end of this file has taken its place)

# ------------------------------------------------------------ sounds
swish = lambda t, at_, w_, lo, hi: noise(t, lo, hi) * np.exp(-((t - at_) / w_) ** 2)
tone = lambda t, fs, d_: sum(np.sin(2 * np.pi * f_ * t) * a_ for f_, a_ in fs) * np.exp(-t * d_)
late = lambda a, s_: np.concatenate([np.zeros(int(s_ * RATE)), a])[:len(a)]
t = T(.4)
wav("hook", swish(t, .09, .045, 700, 4200) + tone(t, ((1900, .2), (3130, .12)), 14) * .5, .6)
t = T(.5)
wav("axe", swish(t, .14, .07, 250, 2200), .7)
t = T(.5)
wav("steal", late(tone(t, ((1480, .6), (2230, .5), (3710, .35), (5170, .2)), 11), .05) + swish(t, .05, .03, 1500, 7000), .75)
t = T(1.3)
wav("flare", noise(t, 80, 900) * np.exp(-t * 26) * 1.6 + noise(t, 1800, 8000) * np.exp(-t * 3.2) * np.clip(t * 20, 0, 1) * .7 + sweep(500, 1500, .8, t) * np.exp(-t * 4) * .15, .75)
t = T(.9)
wav("flareland", noise(t, 1500, 8000) * np.exp(-t * 5) + noise(t, 100, 600) * np.exp(-t * 20), .7)
t = T(1.3)
wav("handcannon", np.tanh((noise(t, 35, 260) * np.exp(-t * 5.5) * 1.5 + sweep(150, 38, .25, t) * np.exp(-t * 7) + noise(t, 400, 5000) * np.exp(-t * 18) * .8) * 1.9), .9)
t = T(1.5)
crack = noise(t, 900, 9000) * np.exp(-t * 38) * 1.4 + noise(t, 90, 900) * np.exp(-t * 11) + sweep(320, 70, .1, t) * np.exp(-t * 20)
wav("musket", np.tanh(crack * 1.6) + late(crack, .19) * .22 + late(crack, .41) * .12 + noise(t, 80, 500) * np.exp(-t * 3) * .15, .92)
t = T(.9)
wav("rip", noise(t, 1200, 7500) * (np.clip(t * 9, 0, 1) * np.exp(-np.clip(t - .35, 0, 9) * 9)) * (.4 + .6 * (clouds(1, len(t), 130)[0] > .5)) + noise(t, 100, 500) * np.exp(-((t - .5) / .1) ** 2) * .8, .8)
t = T(1.6)
wav("whoosh", swish(t, .35, .28, 200, 1800) + swish(t, .5, .35, 900, 4000) * .4, .75)
t = T(.8)
wav("smash", sum(late(noise(t, 250 + 200 * i, 2200 + 900 * i) * np.exp(-t * (20 + 5 * i)), s_) * a for i, (s_, a) in enumerate(((0, 1.2), (.05, .8), (.11, .6), (.2, .4), (.33, .22)))) + noise(t, 70, 300) * np.exp(-t * 16), .85)
t = T(1.4)
n = noise(t, 900, 7000) * (.35 + .65 * clouds(1, len(t), 160)[0]) + noise(t, 100, 500) * .3; k = 1800
wav("burn", np.concatenate([n[:k] * np.linspace(0, 1, k) + n[-k:] * np.linspace(1, 0, k), n[k:-k]]), .55, False)
t = T(2.4)
coins = sum(late(tone(t, ((2100 + 370 * (i % 5), .5), (3700 + 290 * (i % 4), .3)), 13), .05 + .085 * i + .02 * (i % 3)) for i in range(15)) * .35
chord = sum(late(tone(t, ((f_, .5), (2 * f_, .22), (3 * f_, .1)), 2.2), s_) for f_, s_ in ((392, .1), (523, .24), (659, .38), (784, .52), (1046, .7)))
wav("treasure", coins + chord * .7, .8)
t = T(4.2)                                                                  # it roars, a long way down
v = np.cumsum(52 - 14 * t / 4.2 + 9 * np.sin(t * 3.1) + 5 * clouds(1, len(t), 900)[0]) / RATE
r_ = np.sign(np.sin(2 * np.pi * v)) * .5 + np.sin(2 * np.pi * v * .5) + band(np.sign(np.sin(2 * np.pi * v * 1.5)), 100, 900) * .8
wav("roar", np.tanh((r_ * (.7 + .5 * clouds(1, len(t), 340)[0]) + noise(t, 40, 500) * .8) * 1.3) * np.sin(np.clip(t / 4.2, 0, 1) ** .7 * np.pi) ** .8, .95)
t = T(1.2)
wav("slam", np.tanh((noise(t, 30, 200) * np.exp(-t * 6) * 1.6 + sweep(110, 32, .2, t) * np.exp(-t * 8) + noise(t, 300, 3000) * np.exp(-t * 22) + late(noise(t, 400, 3500) * np.exp(-t * 9), .06) * .5) * 1.6), .95)
t = T(.8)
wav("grab", noise(t, 150, 1100) * np.exp(-((t - .12) / .07) ** 2) * 1.3 + noise(t, 600, 2600) * (np.sin(t * 95) > .2) * np.exp(-t * 6) * .4, .8)
t = T(1.1)
wav("cutoff", noise(t, 120, 1300) * np.exp(-t * 13) * 1.4 + late(noise(t, 250, 2400) * np.exp(-t * 6) * (.4 + .6 * clouds(1, len(t), 300)[0]), .1) + sweep(260, 90, .5, t) * np.exp(-t * 5) * .4, .85)
t = T(3.6)
g_ = np.sin(2 * np.pi * np.cumsum(70 + 60 * np.sin(t * 5.2) ** 2 - 12 * t) / RATE)
wav("gulp", np.tanh((g_ * np.exp(-((t - 1.6) / 1.1) ** 2) * 1.5 + noise(t, 40, 700) * np.clip(t * 1.2, 0, 1) * np.exp(-np.clip(t - 1.8, 0, 9) * 2)) * 1.3), .95)


# --------------------------------------------------------------------------------------------------
# The drowned dead: ghosts with hats and cutlasses.
n_ = clouds(128, 128, 26) * .6 + clouds(128, 128, 9) * .4
tga("ghost", (n_ * .55 + .2)[..., None] * C(1, 1, 1), np.clip(n_ * .8 + .5, 0, 1))
y, x = np.mgrid[0:128, 0:128] / 63.5 - 1
r = np.hypot(x, y)
tga("ghostrim", (np.clip((r - .45) / .5, 0, 1) ** 2 * .34 * np.clip((1.35 - r) * 3, 0, 1))[..., None] * C(.75, 1, .95))
# a cocked hat: the brim turned up on three sides. 0 = middle of the head's top
rows = []
for k_ in np.linspace(0, 1, 6):
    row = []
    for a in np.linspace(0, 2 * np.pi, 37):
        up_ = .5 + .5 * np.cos(3 * a + np.pi)                               # 0 at the three corners
        rad = 4.6 + (5.6 - 3.0 * up_) * k_
        row.append((rad * np.cos(a) * 1.08, rad * np.sin(a), -.2 + (.5 + 4.6 * up_) * k_ ** 1.3))
    rows.append(row)
crown = lathe([(4.75, -.6), (4.7, 1.4), (4.0, 3.6), (2.4, 4.6), (.01, 4.8)], 16)
feather = sheet([[(-2 - 7 * t_ + w_ * .4, 4.2 + .8 * np.sin(t_ * 3), 3 + 6.5 * np.sin(t_ * 2.2) + w_ * (1.5 * np.sin(t_ * np.pi) + .2)) for w_ in (-1, 0, 1)] for t_ in np.linspace(0, 1, 8)])
md3("ghosthat", [(S("ghosthat"), join(sheet(rows), crown, feather))])
v_, nn, st_, tr_ = blob((0, 0, 0), (5.3, 4.5, 4.5), 16)
keep = (v_[tr_][:, :, 2] > -.6).all(1)
md3("ghostscarf", [(S("ghosthat"), join((v_, nn, st_, tr_[keep]), hoop(4.75, -.6, 1.3, .35, 16), path([(-4.8, 1, 0), (-7.4, 1.8, -1.6), (-9.4, 1.2, -5), (-10.4, 2, -8)], [1.0, .9, .7, .2], 6),
                                        path([(-4.8, -.6, 0), (-7.0, -1.8, -2.4), (-8.0, -1.4, -6.2)], [.9, .8, .2], 6)))])
# the cutlass points along x, curved up, the edge below
back = [(3 + 27 * t_, 0, .7 + 4.6 * t_ ** 2) for t_ in np.linspace(0, 1, 10)]
edge = [(3 + 27.6 * t_, 0, -1.3 - 1.0 * np.sin(t_ * np.pi) + 6.2 * t_ ** 2.6) for t_ in np.linspace(0, 1, 10)]
mid = lambda s_: [((a[0] + b[0]) / 2, s_ * .34, a[2] * .65 + b[2] * .35) for a, b in zip(back, edge)]
md3("ghostcutlass", [(S("ghoststeel"), join(sheet([back, mid(1), edge]), sheet([back, mid(-1), edge]), rod((-4.4, 0, -.3), (3, 0, -.2), .75, .8, 8), blob((-4.8, 0, -.3), (1.1, 1.1, 1.1), 8),
                                          path([(3.2, 0, 1.4), (3.4, 0, -2.4), (1.0, 0, -4.2), (-2.6, 0, -3.6), (-4.8, 0, -.8)], [.8, 1.1, .9, .7, .5], 6)))])
# voices from the bottom of the sea
def voice(t, f0, vowels, breath=.25):
    v_ = band(np.sign(np.sin(2 * np.pi * np.cumsum(f0 * (1 + .025 * np.sin(t * 27) + .05 * (clouds(1, len(t), 3000)[0] - .5))) / RATE)), 60, 5000)
    v_ = v_ * .5 + noise(t, 200, 4000) * breath
    return sum(band(v_, f_ * .82, f_ * 1.2) * a * (.55 + .45 * np.sin(t * w_ + i)) for i, (f_, a, w_) in enumerate(vowels))


def hall(a, *echoes):
    return a + sum(late(a, s_) * k_ for s_, k_ in echoes)


t = T(2.6)
e_ = np.sin(np.clip(t / 2.1, 0, 1) * np.pi) ** 1.2
wav("ghostmoan1", hall(voice(t, 82 + 34 * np.sin(t * 1.5), ((420, 1, 2.1), (760, .8, 3.2), (2300, .25, 5))) * e_, (.13, .5), (.29, .35), (.47, .2)), .8)
wav("ghostmoan2", hall(voice(t, 128 - 24 * t, ((330, 1, 1.7), (980, .6, 2.6), (2600, .3, 4)), .4) * e_, (.17, .5), (.36, .35), (.55, .2)), .8)
t = T(4.5)                                                                  # (loop)
n = voice(t, 235 + 38 * np.sin(2 * np.pi * t / 2.0), ((480, .8, 3.1), (900, .7, 1.6), (1500, .3, 2.2)), .5) + noise(t, 300, 900) * .12; k = 11025
wav("ghostwail", np.concatenate([n[:k] * np.linspace(0, 1, k) ** .5 + n[-k:] * np.linspace(1, 0, k) ** .5, n[k:-k]]), .35, False)
t = T(.8)
wav("ghostslash", swish(t, .1, .05, 900, 6500) + late(tone(t, ((1720, .5), (2790, .35), (4450, .2)), 7), .12) * .35 + swish(t, .2, .1, 200, 900) * .4, .75)

# The undead crew: a cutlass in the planks, bones that fall in a heap, and a horn from the bottom of the sea
t = T(.45)
wav("chop", np.tanh((noise(t, 90, 900) * np.exp(-t * 26) * 1.5 + sweep(260, 90, .06, t) * np.exp(-t * 20) + noise(t, 1500, 6000) * np.exp(-t * 60) * .8 + late(noise(t, 700, 3500) * np.exp(-t * 30), .05) * .5) * 1.5), .7)
t = T(1.1)
wav("bones", sum(late(tone(t, ((f_, 1), (f_ * 2.7, .5), (f_ * 4.3, .25)), 46) + noise(t, 1200, 5000) * np.exp(-t * 90) * .7, s_) * k_
                 for f_, s_, k_ in ((520, 0, 1), (690, .07, .8), (430, .13, .9), (810, .21, .6), (610, .27, .7), (480, .38, .5), (900, .47, .35), (720, .6, .25))), .75)
t = T(4)
n = np.sin(np.clip(t / 3.3, 0, 1) * np.pi) ** .6
wav("deadhorn", hall(sum(np.tanh(2.2 * np.sin(2 * np.pi * f_ * t + .6 * np.sin(t * 2.2))) * a for f_, a in ((58, 1), (87.4, .6), (116.5, .35))) * n + voice(t, 66 + 5 * np.sin(t * 2), ((300, 1, 1.3), (640, .5, 2.2))) * n * 1.4, (.21, .45), (.43, .3)), .85)

# ------------------------------------------------------------ the island on the treasure map, crows, and the cursed cannon
IY, IX = lambda v: .5 + v / 4000, lambda v: .5 + v / 2700                   # as OnMap in cg_deck.c


def d_isle(d, n):
    lw = int(n * .008)
    shore = lambda k_: [(IY(1755 * k_ * np.sin(a_)) * n, IX(970 * k_ * np.cos(a_)) * n) for a_ in np.linspace(0, 2 * np.pi, 60)]
    wob = [(p[0] + n * .006 * np.sin(i_ * 1.7), p[1] + n * .012 * np.cos(i_ * 1.1)) for i_, p in enumerate(shore(.92))]
    d.line(wob + wob[:1], fill=255, width=lw, joint="curve")
    d.line(shore(1.02), fill=90, width=lw // 2)
    for s_ in (-1, 1):                                                      # the piers
        for y_ in (-105, 375):
            d.line((IY(y_) * n, IX(s_ * 760) * n, IY(y_) * n, IX(s_ * 1220) * n), fill=230, width=int(lw * 1.6))
    for y_, r_ in ((1026, 260), (-1066, 210)):                              # the two hills
        for k_ in (1, .62, .3):
            d.arc(((IY(y_ - r_ * k_)) * n, IX(-r_ * k_) * n, IY(y_ + r_ * k_) * n, IX(r_ * k_) * n), 150 + 40 * k_, 400, fill=200, width=int(lw * .7))
    d.rectangle((IY(80) * n, IX(-130) * n, IY(260) * n, IX(130) * n), outline=255, width=lw)      # the hut
    d.line((IY(170) * n, IX(-130) * n, IY(170) * n, IX(130) * n), fill=200, width=lw // 2)
    d.ellipse((IY(-1080) * n - 9, IX(0) * n - 9, IY(-1080) * n + 9, IX(0) * n + 9), fill=255)       # the idol
    for x_, y_ in ((-540, 324), (405, 446), (338, -702), (-635, -648), (513, 1215), (-526, 1147), (650, -445), (-405, 945), (-810, 54), (445, -1255)):      # palms
        for a_ in np.linspace(0, 2 * np.pi, 6)[:5]:
            d.line((IY(y_) * n, IX(x_) * n, IY(y_ + 95 * np.cos(a_)) * n, IX(x_ + 62 * np.sin(a_)) * n), fill=190, width=int(lw * .6))
    for i_ in range(6):                                                     # waves
        a_ = -1900 + i_ * 700
        for x_ in (-1200, 1090):
            d.arc((IY(a_) * n, IX(x_) * n, IY(a_ + 160) * n, IX(x_ + 110) * n), 200, 340, fill=150, width=lw // 2)


tga("islemap", mix(paper, C(.22, .11, .05), poly_mask(256, d_isle) * .82), poly_mask(256, d_paper))
y, x = np.mgrid[0:64, 0:64].astype(float)
tga("crow", mix(C(.018, .018, .024), C(.10, .10, .13), np.clip(.5 + .5 * np.sin(x / 64 * 2 * np.pi * 7 + 2 * np.sin(y / 9)), 0, 1) * clouds(64, 64, 6)))
crow = [blob((0, 0, 0), (6.4, 2.5, 2.4), 10), blob((6.2, 0, 1.5), (2.3, 1.8, 1.9), 9),
        sheet([[(-4, w_ * 1.2, .4) for w_ in (-1, 0, 1)], [(-8, w_ * 2.1, .5) for w_ in (-1, 0, 1)], [(-12.5, w_ * 3.4, .1) for w_ in (-1, 0, 1)]])]
md3("crow", [(S("crow"), join(*crow)), (S("iron"), join(rod((8, 0, 1.4), (11.6, 0, .7), .8, .08, 6))), (S("redflat"), join(*[blob((7.5, 1.35 * s_, 2.2), (.42, .42, .42), 6) for s_ in (-1, 1)]))])
md3("crowwing", [(S("crow"), sheet([[(4.4 - .3 * t_ * 9, 15 * t_, .9 * np.sin(t_ * 2.6)), (0, 15.5 * t_, 1.1 * np.sin(t_ * 2.6)), (-5.2 - 1.5 * np.sin(t_ * 3) + 1.4 * t_ + .9 * (i_ % 2), 15 * t_, .5 * np.sin(t_ * 2.6))] for i_, t_ in enumerate(np.linspace(0, 1, 9))]))])
md3("crowfeather", [(S("crow"), sheet([[(-3 + 6 * t_, w_ * .9 * np.sin(t_ * np.pi) ** .6, .5 * np.sin(t_ * 3)) for w_ in (-1, 0, 1)] for t_ in np.linspace(0, 1, 6)]))])


def p_curse(d):
    d.polygon([(8, 108), (120, 84), (120, 168), (8, 150)], fill=255); d.polygon([(22, 146), (62, 140), (44, 232), (6, 222)], fill=255)
    d.ellipse((104, 44, 232, 172), fill=255); d.rectangle((140, 150, 214, 200), fill=255)
    for a in (150, 194):
        d.ellipse((a - 4, 92, a + 28, 128), fill=0)
    d.polygon([(184, 132), (176, 150), (194, 150)], fill=0)
    for a in (156, 174, 192):
        d.line((a, 170, a, 200), fill=0, width=6)


icon("curse", C(.42, 1, .50), p_curse)
# a fat old gun: a skull bites on its mouth, and something green lives in it
stock = join(rod((-12, 0, -9), (-6, 0, -2), 2.3, 2.0), rod((-6, 0, -2), (8, 0, -2.4), 2.1, 2.3), blob((-12.4, 0, -9.6), (2.7, 2.4, 2.4), 10))
tube = tox(lathe([(.01, -11), (1.6, -10.4), (2.0, -9.4), (1.3, -8.6), (4.6, -7.2), (5.2, -5), (4.8, -4), (4.6, 5), (5.1, 5.6), (5.1, 7), (4.5, 7.6), (4.3, 13), (.01, 13)], 16))
bones_, eyes_ = skull((15, 0, 2.6), 1.2)
fit = lambda m_: move(big(m_, .72), (2, 0, 0))
md3("curse", [(n_, fit(m_)) for n_, m_ in ((S("gunwood"), stock), (S("cannon"), move(tube, (0, 0, 2))), (S("oldbone"), join(*bones_)), (S("cursefire"), join(*eyes_, move(tox(hoop(4.72, 0, .8, .12, 16)), (-1.5, 0, 2)), move(tox(hoop(4.6, 0, .8, .12, 16)), (3.2, 0, 2)))),
              (S("brassgun"), join(*[move(tox(hoop(r_, 0, 1.5, .5, 16)), (x_, 0, 2)) for x_, r_ in ((-6, 4.9), (1, 4.7), (9.5, 4.4))])))], [("tag_flash", (19, 0, 1.4))])
bones_, eyes_ = skull((0, 0, 1), 1.5)
md3("curseskull", [(S("oldbone"), join(*bones_)), (S("cursefire"), join(*eyes_, blob((-5, 0, 1), (4.5, 3.6, 3.8), 9)))])
t = T(1.5)
howl = voice(t, 420 - 190 * np.clip(t / .9, 0, 1) + 25 * np.sin(t * 31), ((620, 1, 3), (1250, .8, 5), (2700, .4, 7)), .35) * np.exp(-t * 3.2)
wav("curse", hall(np.tanh((noise(t, 35, 300) * np.exp(-t * 9) * 1.4 + sweep(170, 40, .2, t) * np.exp(-t * 9)) * 1.8) + howl * 2.2, (.11, .3), (.23, .18)), .9)
for i_, (f_, l_) in enumerate(((620, .42), (540, .55))):                    # caw
    t = T(l_)
    e_ = np.clip(t / .03, 0, 1) * np.clip((l_ - t) / .16, 0, 1)
    c_ = np.sign(np.sin(2 * np.pi * np.cumsum(f_ * (1.05 - .28 * t / l_) * (1 + .10 * rng.normal(size=len(t)))) / RATE)) * (.6 + .4 * np.sin(2 * np.pi * 74 * t))
    wav("caw%d" % (i_ + 1), (band(c_, 900, 1700) + band(c_, 2100, 3400) * .7 + noise(t, 1000, 4000) * .3) * e_, .7)

# ------------------------------------------------------------ Neptune's trident


def p_trident(d):
    d.line((30, 226, 150, 106), fill=255, width=17)
    d.line((150, 106, 226, 30), fill=255, width=14)
    d.line((112, 90, 166, 144), fill=255, width=15)
    d.line((112, 90, 176, 26), fill=255, width=13); d.line((166, 144, 230, 80), fill=255, width=13)
    for x_, y_ in ((226, 30), (180, 22), (234, 76)):
        d.polygon([(x_ + 10, y_ - 10), (x_ - 26, y_ + 4), (x_ - 4, y_ + 26)], fill=255)


icon("trident", C(.45, .78, 1), p_trident)
y, x = np.mgrid[0:32, 0:8].astype(float)
b_ = np.exp(-((y - 15.5) / 5.2) ** 2) - np.exp(-(15.5 / 5.2) ** 2)
tga("bolt", mix(C(0, 0, 0), C(1, 1, 1), np.clip(b_, 0, 1)))
prong_ = lambda y_, l_: join(rod((22 + l_, y_, 0), (29 + l_, y_, 0), 1.9, .05, 4), rod((22.5 + l_, y_, 0), (19.5 + l_, y_ + 2.2, 0), .9, .05, 4), rod((22.5 + l_, y_, 0), (19.5 + l_, y_ - 2.2, 0), .9, .05, 4))
arm_ = lambda s_: path([(9, 0, 0), (10.5, 3.6 * s_, 0), (13.5, 6 * s_, 0), (17.5, 6.6 * s_, 0), (22.5, 6 * s_, 0)], [1.5, 1.4, 1.2, 1.05, .9], 8)
shaft_ = join(rod((-26, 0, 0), (8, 0, 0), 1.15, 1.25, 10), blob((-27, 0, 0), (2.2, 1.7, 1.7), 10), rod((8, 0, 0), (25, 0, 0), 1.3, .9, 8))
rings_ = join(*[move(tox(hoop(r_, 0, h_, .5, 14)), (x_, 0, 0)) for x_, r_, h_ in ((-20, 1.1, 1.6), (-7, 1.15, 1.2), (3, 1.15, 1.2), (6, 1.2, 2.2))])
md3("trident", [(S("gold"), join(shaft_, arm_(1), arm_(-1), prong_(0, 3), prong_(6, 0), prong_(-6, 0))), (S("brassgun"), rings_),
                (S("seafire"), join(blob((9.5, 0, 0), (2.5, 2.3, 2.3), 12), *[move(tox(hoop(1.22, 0, .7, .1, 12)), (x_, 0, 0)) for x_ in (-16, -13.5, -11)]))], [("tag_flash", (30, 0, 0))])
t = T(1.4)
crack = noise(t, 900, 7000) * np.exp(-t * 26) * 1.5 + noise(t, 2500, 9000) * (np.sin(2 * np.pi * 61 * t) > .2) * np.exp(-t * 11) * .7
wav("trident", hall(np.tanh((crack + noise(t, 30, 190) * np.exp(-t * 4.2) * 2.2 + sweep(210, 45, .12, t) * np.exp(-t * 14)) * 1.7), (.09, .3), (.21, .2)), .92)
t = T(.35)
wav("zap", (noise(t, 1800, 8000) * (np.sin(2 * np.pi * 93 * t) > .1) + .5 * np.sign(np.sin(2 * np.pi * 118 * t))) * np.exp(-t * 13), .6)
# what the two big guns of the island shoot
three_ = [skull((x_, y_, -8.4), .85) for x_, y_ in ((5.5, 0), (-4, 5.2), (-4, -5.2))] + [skull((-1, 0, .2), .9)]
md3("ammo_curse", [(S("oldbone"), join(*[m_ for b__, _ in three_ for m_ in b__])), (S("cursefire"), join(*[m_ for _, e__ in three_ for m_ in e__], blob((-1, 0, -7.5), (3.4, 3.4, 5), 9)))])
pearls_ = [blob((x_, y_, z_), (3.9, 3.9, 3.9), 12) for x_, y_, z_ in ((5, 0, -7.4), (-3, 4.6, -7.4), (-3, -4.6, -7.4), (-.4, 0, -1.2))]
md3("ammo_storm", [(S("seafire"), join(*pearls_)), (S("gold"), join(lathe([(.01, -12.6), (8, -12.6), (10.5, -8.6), (9.8, -8.4), (7.4, -11.8), (.01, -11.8)], 14), hoop(10, -8.4, 1.1, .8, 14)))])
# ------------------------------------------------------------ the island, from close by
many_ = lambda *k_: sum(clouds(256, 256, s_) * w_ for s_, w_ in k_) / sum(w_ for _, w_ in k_)
norm_ = lambda a_: (a_ - a_.min()) / (a_.max() - a_.min())
base_ = norm_(many_((60, 1), (24, .8), (9, .5), (3, .3)))
crack_ = 1 - (1 - np.clip(np.abs(clouds(256, 256, 40) - .5) * 60, 0, 1)) * np.clip(clouds(256, 256, 22) * 4 - 2.1, 0, 1)     # (they begin and end somewhere)
chip_ = norm_(np.roll(base_, (1, 2), (0, 1)) - base_)                       # light from above on what's rough
moss_ = np.clip(clouds(256, 256, 26) * 4 - 2.4, 0, 1) * (.5 + .5 * clouds(256, 256, 3))
tga("i_rock", mix(mix(C(.25, .23, .22), C(.60, .55, .49), base_), C(.26, .33, .15), moss_ * .6) * ((.55 + .45 * crack_) * (.55 + .9 * chip_))[..., None])
blades_ = Image.new("L", (512, 512), 0); bd_ = ImageDraw.Draw(blades_)
for x_, y_, l_, a_, v_ in zip(rng.uniform(0, 512, 5200), rng.uniform(0, 512, 5200), rng.uniform(7, 17, 5200), rng.uniform(-.9, .9, 5200), rng.uniform(60, 255, 5200)):
    for ox_ in (-512, 0, 512):
        for oy_ in (-512, 0, 512):
            if -20 < x_ + ox_ < 532 and -20 < y_ + oy_ < 532:
                bd_.line((x_ + ox_, y_ + oy_, x_ + ox_ + l_ * np.sin(a_), y_ + oy_ - l_ * np.cos(a_)), fill=int(v_), width=2)
blades_ = np.asarray(blades_.resize((256, 256), Image.LANCZOS)) / 255
tga("i_grass", mix(mix(C(.10, .17, .045), C(.36, .47, .14), blades_ * .75 + .25 * clouds(256, 256, 5)), C(.42, .40, .16), np.clip(clouds(256, 256, 40) * 2.2 - 1.1, 0, 1) * .45))
y, x = np.mgrid[0:256, 0:256].astype(float)
row_ = (y % 64) / 64
straws_ = norm_(np.fft.irfft2(np.fft.rfft2(rng.normal(size=(256, 256))) * np.exp(-((np.fft.fftfreq(256)[:, None] * 26) ** 2 + (np.fft.rfftfreq(256)[None, :] * 1.6) ** 2) * 2), (256, 256)))
tga("i_thatch", mix(C(.30, .21, .09), C(.84, .68, .36), straws_) * (.55 + .45 * np.clip(row_ * 3.2 + .35 * (straws_ - .5), 0, 1))[..., None])
# a fire: eight pictures that follow each other
y, x = np.mgrid[0:128, 0:64].astype(float)
wild_ = np.concatenate([clouds(128, 64, 15), clouds(128, 64, 15)]) * 0 + np.tile(clouds(128, 64, 14) * .6 + clouds(128, 64, 7) * .4, (2, 1))
for k_ in range(8):
    n_ = np.roll(wild_, -16 * k_, 0)[:128]
    up_ = 1 - y / 127
    side_ = np.abs((x - 31.5) / 32 + (n_ - .5) * .75 * up_)
    f_ = np.clip((1.02 - side_ / (.80 * (1 - up_) ** .75 + .04)) * 1.5, 0, 1) * np.clip(1.25 - up_ * 1.15 + (n_ - .5) * 1.5, 0, 1) * np.clip((1 - np.abs(x - 31.5) / 31.5) * 6, 0, 1) * np.clip(up_ * 14, 0, 1)
    tga("i_flame%d" % (k_ + 1), np.stack([np.clip(f_ * 1.9, 0, 1), np.clip(f_ * 1.25 - .12, 0, 1) ** 1.3, np.clip(f_ * .9 - .35, 0, 1) ** 1.6], -1))
# a bush
leaves = []
for q in range(13):
    w, l, h = q * 2.4, 34 + 16 * np.sin(q * 5), 30 + 14 * np.sin(q * 3)
    c, s = np.cos(w), np.sin(w)
    leaves.append(sheet([[(c * l * u_ - s * o * 13, s * l * u_ + c * o * 13, -4 + h * 2.1 * u_ - h * 1.35 * u_ * u_ - abs(o) * 4 * u_) for u_ in (0, .33, .66, 1)] for o in (-1, 0, 1)]))
md3("bush", [(S("isle_palm"), join(*leaves))])
# ------------------------------------------------------------ Skull Grotto (maps/lands/cave.py)
rng = np.random.default_rng(77)
base_ = norm_(many_((70, 1), (28, .8), (11, .5), (3, .35)))
lay_ = norm_(clouds(256, 256, 40) * 1.4 + .5 * np.sin(np.mgrid[0:256, 0:256][0] / 256 * 2 * np.pi * 5 + 5 * clouds(256, 256, 60)))
chip_ = norm_(np.roll(base_, (2, 1), (0, 1)) - base_)
tga("c_rock", mix(mix(C(.20, .20, .27), C(.55, .52, .60), base_ * .7 + lay_ * .3), C(.20, .36, .38), np.clip(clouds(256, 256, 30) * 4 - 2.5, 0, 1) * .5) * (.5 + chip_)[..., None])
peb_ = norm_(many_((30, .7), (7, 1), (3, .6)))
tga("c_floor", mix(C(.24, .22, .25), C(.62, .56, .52), peb_) * (.7 + .5 * norm_(np.roll(peb_, 1, 0) - peb_))[..., None])
y, x = np.mgrid[0:64, 0:64].astype(float)
fac_ = norm_(.6 * clouds(64, 64, 20) + .4 * np.abs((x + y * .4) / 64 * 3 % 1 - .5) * 2)
for n_, a_, b_ in (("c_crystal1", C(.02, .30, .42), C(.45, .98, 1)), ("c_crystal2", C(.26, .05, .45), C(.88, .55, 1))):
    tga(n_, mix(a_, b_, fac_ ** 1.5))
bone_ = norm_(many_((80, 1), (30, .8), (8, .5)))
tga("c_skull", mix(mix(C(.30, .27, .25), C(.70, .65, .57), bone_), C(.28, .32, .20), np.clip(clouds(256, 256, 44) * 4 - 2.3, 0, 1) * .6) * (.6 + .7 * norm_(np.roll(bone_, 2, 0) - bone_))[..., None])

# the mouth of the cave: the end of its shell (the same numbers in maps/lands/cave.py)
CAVE = (2250, 1900, .6, 2400)                                               # half its width, height, how square, half its length


def mouth_(k):                                                              # k = 0 - 1 from the right side of the water over the top to the left
    if k < .04: return CAVE[0], -330 + 330 * k / .04
    if k > .96: return -CAVE[0], -330 + 330 * (1 - k) / .04
    a_ = (k - .04) / .92 * np.pi
    return CAVE[0] * np.sign(np.cos(a_)) * abs(np.cos(a_)) ** CAVE[2], CAVE[1] * np.sin(a_) ** CAVE[2]


def grid_(P, tile=520.):
    """A net of points (rows x columns x 3) that you see from both sides of nothing: its front is where the rows turn right"""
    P = np.asarray(P, float)
    du, dv = np.gradient(P, axis=1), np.gradient(P, axis=0)
    n = np.cross(dv, du); n /= np.linalg.norm(n, axis=2)[..., None] + 1e-9
    h, w = P.shape[:2]
    st = np.stack([np.cumsum(np.r_[[np.zeros(w)], np.linalg.norm(np.diff(P, axis=0), axis=2)], 0), np.cumsum(np.c_[np.zeros(h), np.linalg.norm(np.diff(P, axis=1), axis=2)], 1)], -1) / tile
    tri = []
    for i in range(h - 1):
        for j in range(w - 1):
            a_ = i * w + j
            tri += [(a_, a_ + 1, a_ + w), (a_ + w, a_ + 1, a_ + w + 1)]
    return P.reshape(-1, 3), n.reshape(-1, 3), st.reshape(-1, 2), np.array(tri)


def flip_(m):
    return m[0], -m[1], m[2], m[3][:, ::-1]


bump_ = lambda x, z, cx, cz, rx, rz, h, s=2.: h * np.exp(-(((x - cx) / rx) ** 2 + ((z - cz) / rz) ** 2) ** (s / 2))


def face_(x, z):
    """How far the skull comes out towards you"""
    o = 620 * np.sqrt(np.clip(1 - (x / 3000) ** 2 - ((z - 2300) / 2500) ** 2, 0, 1))
    for s_ in (-1, 1):
        o = o - bump_(x, z, s_ * 960, 2760, 560, 430, 950, 4) + bump_(x, z, s_ * 980, 3290, 720, 190, 260) + bump_(x, z, s_ * 1950, 2180, 480, 330, 330)
        o = o - bump_(x, z, s_ * 2500, 1500, 420, 500, 260)
        o = o - bump_(x, z, s_ * 130, 2230, 130, 230, 480, 3)
    o = o - bump_(x, z, 0, 2380, 150, 170, 420, 3) + bump_(x, z, 0, 2700, 170, 330, 160)
    return o + 60 * np.sin(x / 260 + 1) * np.sin(z / 310) + 30 * np.sin(x / 97) * np.cos(z / 121)


cols_ = np.linspace(0, 1, 97)
rim_ = np.array([mouth_(k_) for k_ in cols_])


def hood_(k):                                                               # its outline from the front
    if k < .04: return 2900, -330 + 330 * k / .04
    if k > .96: return -2900, -330 + 330 * (1 - k) / .04
    a_ = (k - .04) / .92 * np.pi
    s_ = np.sin(a_) ** .8
    return 2900 * np.sign(np.cos(a_)) * abs(np.cos(a_)) ** .8 * (1 + .06 * np.sin(np.pi * s_)), 4100 * s_


hoods_ = np.array([hood_(k_) for k_ in cols_])
fx_ = []
for r_ in np.linspace(0, 1, 19):                                            # the face, from its lips outwards
    p_ = rim_ * (1 - r_) + hoods_ * r_
    o_ = face_(p_[:, 0], p_[:, 1]) * np.clip(r_ * 9, 0, 1) * np.clip((1 - r_) * 5, .0, 1) + 110 * np.clip(r_ * 14, 0, 1)
    fx_.append(np.stack([p_[:, 0], -CAVE[3] - o_, p_[:, 1]], 1))
side_ = [fx_[-1]]
ang_ = cols_ * 9
for q_ in np.linspace(0, 1, 13)[1:]:                                        # over the top to the other side
    k_ = 1 - .30 * q_ ** 2 + .035 * np.sin(ang_ * 3 + q_ * 9) + .03 * np.sin(ang_ * 5.3 - q_ * 14)
    edge_ = np.clip(np.minimum(cols_, 1 - cols_) * 14, 0, 1)
    k_ = 1 + (k_ - 1) * edge_
    side_.append(np.stack([hoods_[:, 0] * k_, np.full(97, -CAVE[3] - 110 + q_ * (2 * CAVE[3] + 220)), hoods_[:, 1] * np.maximum(k_, .62)], 1))
for p_ in side_[1:]:                                                        # (nowhere inside the walls of the cave)
    n_ = ((abs(p_[:, 0]) / (CAVE[0] * 1.19)) ** (2 / CAVE[2]) + (np.maximum(p_[:, 2], 0) / (CAVE[1] * 1.19)) ** (2 / CAVE[2])) ** (CAVE[2] / 2)
    p_[:, 0] /= np.minimum(n_, 1); p_[:, 2] = np.where(p_[:, 2] > 0, p_[:, 2] / np.minimum(n_, 1), p_[:, 2])
back_ = []
for r_ in np.linspace(1, 0, 8):
    p_ = rim_[:, 0:2] * (1 - r_) + side_[-1][:, [0, 2]] * r_
    o_ = (90 * np.sin(p_[:, 0] / 230) * np.sin(p_[:, 1] / 190) + 200 * np.sin(np.pi * r_)) * np.clip(r_ * 5, 0, 1)
    back_.append(np.stack([p_[:, 0], np.full(97, CAVE[3] + 110. * (r_ > .01)) + o_ * (r_ < .99), p_[:, 1]], 1))
big_ = 1 / 10.
front_ = grid_(fx_)
rest_ = grid_(np.concatenate([side_, back_[1:]]))
if front_[1][:, 1].mean() > 0: front_, rest_ = flip_(front_), flip_(rest_)
scaled_ = lambda m_, k_=big_: (m_[0] * k_,) + m_[1:]
teeth_ = []
for i_, k_ in enumerate(np.linspace(.17, .83, 14)):                         # teeth, above the masts
    x_, z_ = mouth_(k_)
    w_, l_ = 150 - 40 * (i_ % 2), 250 + 70 * np.cos(i_ * 2.3)
    teeth_.append(rod((x_, -CAVE[3] - 100, z_ + 150), (x_ * .985, -CAVE[3] - 170, z_ - l_ * .62), w_, w_ * .32, 7))
md3("skullrock", [(S("skullrock"), scaled_(front_)), (S("cliffrock"), scaled_(rest_)), (S("bone"), scaled_(join(*teeth_)))])
md3("skulleyes", [(S("ember"), scaled_(join(*[blob((s_ * 960, -CAVE[3] - 40, 2740), (85, 60, 78), 14) for s_ in (-1, 1)])))])

# crystals: what the geode gun makes, and what grows in the cave
def spike_(at, to, r, sides=6):
    at, to = np.array(at, float), np.array(to, float)
    m_ = at + (to - at) * .72
    return join(rod(at, m_, r * .8, r, sides), rod(m_, to, r, .05, sides))


md3("crystals", [(S("crystal"), join(*[spike_((3 * np.cos(q_ * 2.4) * (q_ > 0), 3 * np.sin(q_ * 2.4) * (q_ > 0), -4),
    (l_ * np.sin(t_) * np.cos(q_ * 2.4), l_ * np.sin(t_) * np.sin(q_ * 2.4), l_ * np.cos(t_)), r_)
    for q_, (l_, t_, r_) in enumerate([(62, 0, 8)] + [(34 + 20 * abs(np.sin(i_ * 2.1)), .35 + .85 * ((i_ * .618) % 1), 4 + 2 * abs(np.cos(i_ * 1.7))) for i_ in range(1, 15)])]))])
md3("crystalshard", [(S("crystal"), spike_((-5, 0, 0), (7, .5, 0), 1.7, 5))])
geode_ = blob((0, 0, 0), (6.4, 6, 6), 9)
md3("geode", [(S("stonev"), geode_), (S("crystal"), join(*[spike_((3 * np.cos(q_), 3 * np.sin(q_), 2 * np.sin(q_ * 3)), (9.5 * np.cos(q_), 9.5 * np.sin(q_), 6 * np.sin(q_ * 3)), 1.7, 5) for q_ in np.linspace(0, 2 * np.pi, 8)[:7]]))])
tite_ = [rod((0, 0, 12), (2, 1, -50), 31, 21, 8), rod((2, 1, -50), (-1, 2, -112), 21, 10, 8), rod((-1, 2, -112), (0, 0, -168), 10, .3, 8), rod((21, 9, 12), (24, 11, -66), 14, .5, 6), rod((-18, -13, 12), (-22, -14, -48), 13, .5, 6)]
md3("stalactite", [(S("stonev"), join(*tite_))])
caps_ = [(0, 0, 26, 13), (13, 7, 15, 8), (-11, 9, 18, 9), (4, -13, 11, 7)]
md3("glowcap", [(S("bone"), join(*[rod((x_, y_, -3), (x_ * .9, y_ * .9, h_), 2.2, 1.6, 7) for x_, y_, h_, r_ in caps_])),
                (S("glowcap"), join(*[move(lathe([(.01, r_ * .62), (r_ * .55, r_ * .48), (r_, 0), (r_ * .8, -1.2), (.01, 1)], 12), (x_ * .9, y_ * .9, h_)) for x_, y_, h_, r_ in caps_]))])


def shell_(size, turns=3.1, open_=1.):
    """A sea snail's house. Its opening looks along x"""
    ps, rs = [], []
    for u_ in np.linspace(0, 1, 44):
        g_ = np.exp(-3.0 * (1 - u_))
        w_ = u_ * turns * 2 * np.pi
        ps.append((size * (-1.75 + 1.5 * u_ ** .8), size * .62 * g_ * np.cos(w_), size * .62 * g_ * np.sin(w_)))
        rs.append(size * (.05 + .56 * g_))
    a_ = path(ps, rs, 12)
    e_, f_ = np.array(ps[-1]), rs[-1]
    lip_ = tox(lathe([(f_ * .9, -f_ * .6), (f_ * 1.15, f_ * .5), (f_ * 1.62 * open_, f_ * 1.35), (f_ * 1.3 * open_, f_ * 1.25), (f_ * .6, 0), (.01, -f_ * .3)], 16))
    return a_, move(lip_, e_ + (f_ * .3, 0, 0))


sh_, lip_ = shell_(7.6)
horn_ = [move(m_, (12, 0, 2.2)) for m_ in (sh_, lip_)]
md3("conchgun", [(S("shellv"), horn_[0]), (S("shellin"), horn_[1]), (S("gunwood"), join(rod((-9, 0, -3), (3, 0, -2.2), 1.6, 1.4, 8), rod((-3, 0, -3), (-6, 0, -9), 1.4, 1.2, 8))),
                 (S("gold"), join(*[move(tox(hoop(r_, 0, 1.0, .5, 12)), (x_, 0, -2.6)) for x_, r_ in ((-6, 1.7), (1, 1.7))])), (S("rope"), rod((-1, 0, -2.4), (5, 0, .4), .8, .8, 6))], [("tag_flash", (24, 0, 2))])
sh_, lip_ = shell_(5.2)
md3("ammo_conch", [(S("shellv"), move(sh_, (3, 0, -7))), (S("shellin"), move(lip_, (3, 0, -7))), (S("gold"), lathe([(.01, -14.6), (8, -14.6), (9.6, -12.4), (7, -12.8), (.01, -12.8)], 14))])
sh_, lip_ = shell_(46, 3.1, 1.15)
md3("bigshell", [(S("shellv"), sh_), (S("shellin"), lip_)])
tube_ = tox(lathe([(.01, -5), (3.4, -5), (3.8, -3), (3.6, 8), (4.6, 12), (5.6, 13), (5.6, 15), (4.2, 15), (3.2, 8), (.01, 7)], 14))
md3("geodegun", [(S("gunwood"), join(rod((-15, 0, -3.4), (-4, 0, -.4), 1.8, 2.2, 8), rod((-4, 0, -2.4), (9, 0, -2.6), 2.0, 1.6, 8), rod((-5, 0, -2), (-8, 0, -8), 1.4, 1.2, 8))),
                 (S("cannon"), move(tube_, (3, 0, 1.4))), (S("brassgun"), join(*[move(tox(hoop(r_, 0, 1.1, .6, 14)), (x_, 0, 1.4)) for x_, r_ in ((-1, 3.8), (6, 3.7), (10.5, 3.9))])),
                 (S("crystal"), join(*[spike_((x_, y_, 4), (x_ - 1.6, y_ * 2.1, 4 + h_), 1.0, 5) for x_, y_, h_ in ((0, 0, 6), (2, 1.2, 4), (2.4, -1.2, 4.6), (4.6, .3, 3.4), (-1.8, -1, 3.6))], move(blob((0, 0, 0), (3.2, 3.2, 3.2), 8), (14, 0, 1.4))))],
    [("tag_flash", (19, 0, 1.4))])
md3("ammo_geode", [(S("crate"), join(slab(-9, -8, -14.6, 9, 8, -13), slab(-9, -8, -13, -7.6, 8, -8), slab(7.6, -8, -13, 9, 8, -8), slab(-9, -8, -13, 9, -6.8, -8), slab(-9, 6.8, -13, 9, 8, -8))),
                   (S("stonev"), join(*[blob(p_, (4, 3.8, 3.8), 9) for p_ in ((-3.6, -2.6, -9), (3.8, 2, -9), (0, 0, -3.6))])),
                   (S("crystal"), join(*[spike_(p_, np.array(p_) + 6.2 * np.array((np.cos(q_), np.sin(q_), .7)), 1.2, 5) for p_ in ((-3.6, -2.6, -9), (3.8, 2, -9), (0, 0, -3.6)) for q_ in (0, 1.7, 3.3, 4.9)]))])


def p_conch(d):
    for k_ in np.linspace(0, 1, 60):
        w_, r_ = k_ * 14, 8 + 62 * k_ ** 1.6
        d.ellipse((50 + 92 * k_ + 20 * k_ * np.cos(w_) - r_, 206 - 88 * k_ + 20 * k_ * np.sin(w_) - r_, 50 + 92 * k_ + 20 * k_ * np.cos(w_) + r_, 206 - 88 * k_ + 20 * k_ * np.sin(w_) + r_), fill=255 if int(k_ * 14) % 2 else 150)
    d.ellipse((126, 62, 206, 170), fill=40)
    for r_ in (76, 104):
        d.arc((166 - r_, 116 - r_, 166 + r_, 116 + r_), -62, 32, fill=255, width=12)


def p_geode(d):
    for a_, l_, w_ in ((0, 118, 25), (-.55, 100, 21), (.55, 100, 21), (-1.1, 80, 18), (1.1, 80, 18)):
        e_, s_ = np.array((np.sin(a_), -np.cos(a_))), np.array((np.cos(a_), np.sin(a_)))
        o_ = np.array((128, 186.))
        d.polygon([tuple(p_) for p_ in (o_ - s_ * w_ * .6, o_ + e_ * l_ * .7 - s_ * w_, o_ + e_ * l_ * 1.3, o_ + e_ * l_ * .7 + s_ * w_, o_ + s_ * w_ * .6)], fill=255, outline=70)
    d.pieslice((46, 130, 210, 250), 0, 180, fill=190)


icon("conch", C(1, .72, .62), p_conch)
icon("geode", C(.50, 1, 1), p_geode)
y, x = np.mgrid[0:128, 0:128].astype(float)
r_ = np.hypot(x - 63.5, y - 63.5) / 63.5
tga("ring", mix(C(0, 0, 0), C(1, 1, 1), np.clip(np.exp(-((r_ - .82) / .055) ** 2) + .35 * np.exp(-((r_ - .66) / .05) ** 2) + .14 * np.clip(1 - r_ / .85, 0, 1), 0, 1) * (r_ < .99)))
sv_ = clouds(128, 128, 14)
band_ = .5 + .5 * np.sin(y / 128 * 2 * np.pi * 6 + 2.4 * sv_)
tga("shellv", mix(mix(C(.60, .28, .20), C(.98, .86, .70), band_), C(.95, .60, .50), clouds(128, 128, 40)))
tga("shellin", mix(C(.95, .42, .40), C(1, .84, .76), norm_(.7 * (y / 128) + .3 * sv_)))
ring_ = lambda t, fs_, d_: sum(np.sin(2 * np.pi * f_ * t) * a_ for f_, a_ in fs_) * np.exp(-t * d_)
t = T(1.3)
blow_ = sum(np.tanh(1.8 * np.sin(2 * np.pi * np.cumsum(np.interp(t, (0, .12, 1.3), (f_ * .7, f_, f_ * .93))) / RATE)) * a_ for f_, a_ in ((233, 1), (466, .45), (699, .22))) * np.clip(t * 18, 0, 1) * np.exp(-np.clip(t - .28, 0, 9) * 6)
wav("conch", hall(blow_ + noise(t, 300, 2500) * np.exp(-t * 11) * .7 + sweep(120, 45, .2, t) * np.exp(-t * 9), (.11, .45), (.24, .3), (.4, .18)), .92)
t = T(.8)
wav("echo", hall(ring_(t, ((466, 1), (699, .5), (932, .3)), 9) * np.clip(t * 60, 0, 1) + noise(t, 100, 700) * np.exp(-t * 26) * .8, (.09, .5), (.19, .3)), .7)
t = T(.9)
wav("geodefire", np.tanh((noise(t, 50, 420) * np.exp(-t * 11) * 1.5 + sweep(230, 60, .15, t) * np.exp(-t * 11) + ring_(t, ((2093, .16), (3136, .11)), 9)) * 1.6), .9)
t = T(1.1)
wav("crystalgrow", sum(late(ring_(t, ((f_, 1), (f_ * 2.41, .4), (f_ * 3.9, .2)), 13), s_) * a_ for s_, f_, a_ in ((0, 1250, .8), (.05, 1580, .7), (.1, 1980, .7), (.15, 2480, .6), (.2, 3100, .5))) + noise(t, 1500, 7000) * np.exp(-((t - .08) / .07) ** 2) * .5 + noise(t, 60, 400) * np.exp(-t * 15), .8)
t = T(1.3)
wav("crystalbreak", noise(t, 2200, 9500) * np.exp(-t * 11) + noise(t, 60, 500) * np.exp(-t * 14) * 1.1 + sum(late(ring_(t, ((f_, .5), (f_ * 1.63, .3)), 15), s_) for s_, f_ in ((.03, 3300), (.09, 2700), (.16, 4100), (.24, 3700), (.35, 3000), (.5, 4400))), .9)
t = T(1.6)
wav("stonefall", np.tanh((noise(t, 35, 300) * np.exp(-t * 5) * 1.6 + noise(t, 300, 3500) * np.exp(-t * 10) + late(noise(t, 200, 2200) * np.exp(-t * 7), .13) * .7 + late(noise(t, 500, 3000) * np.exp(-t * 16), .38) * .4) * 1.6), .95)
t = T(.6)
wav("stonecrack", noise(t, 700, 6000) * np.exp(-t * 40) + late(noise(t, 400, 3500) * np.exp(-t * 28), .07) * .8 + late(noise(t, 300, 2200) * np.exp(-t * 16), .16) * .6, .8)
t = T(9)
air_ = band(rng.normal(size=len(t)), 40, 260); air_ /= np.abs(air_).max()
drip_ = np.zeros(len(t))
for s_ in rng.uniform(.3, 8.2, 15):
    f_ = rng.uniform(900, 2300)
    drip_ += late(hall(np.sin(2 * np.pi * np.cumsum(f_ * (1 + .5 * np.clip(t / .05, 0, 1))) / RATE) * np.exp(-t * 34), (.13, .4), (.27, .25), (.43, .14)), s_) * rng.uniform(.3, 1)
k = RATE
n = air_ * .5 * (.6 + .4 * np.sin(t / 9 * 2 * np.pi)) + drip_ * .5
wav("cave", np.concatenate([n[:k] * np.linspace(0, 1, k) ** .5 + n[-k:] * np.linspace(1, 0, k) ** .5, n[k:-k]]), .55, False)


def d_cave(d, n):
    lw = int(n * .008)
    oval = lambda a_, b_, wob=0: [(IY(b_ * np.sin(w_) * (1 + wob * np.sin(w_ * 7))) * n, IX(a_ * np.cos(w_) * (1 + wob * np.sin(w_ * 9))) * n) for w_ in np.linspace(0, 2 * np.pi, 80)]
    d.line(oval(900, 1640, .03), fill=255, width=lw, joint="curve")
    d.line(oval(545, 1290, .02), fill=200, width=lw, joint="curve")
    way = lambda *p_: d.line([(IY(b_) * n, IX(a_) * n) for a_, b_ in p_], fill=150, width=int(lw * 3.2), joint="curve")
    way((0, -1250), (0, 1250)); way((-560, -105), (560, -105)); way((-560, 375), (560, 375))
    way((-330, -105), (-330, -620), (330, -620), (330, -105)); way((-330, 375), (-330, 850), (330, 850), (330, 375))
    d.ellipse((IY(-95) * n, IX(-230) * n, IY(365) * n, IX(230) * n), fill=255)
    for s_ in (-1, 1):
        for y_ in (-105, 375):
            d.line((IY(y_) * n, IX(s_ * 760) * n, IY(y_) * n, IX(s_ * 1220) * n), fill=230, width=int(lw * 1.6))
        d.line([(IY(b_) * n, IX(s_ * a_) * n) for a_, b_ in ((1290, -1900), (1200, -1100), (1310, -300), (1230, 500), (1300, 1200), (1210, 1900))], fill=120, width=lw)
    cx_, cy_ = IY(-1840) * n, IX(0) * n                                      # a skull, where it opens
    r_ = n * .035
    d.ellipse((cx_ - r_, cy_ - r_ * 1.2, cx_ + r_, cy_ + r_), fill=255)
    for s_ in (-1, 1):
        d.ellipse((cx_ + s_ * r_ * .45 - r_ * .25, cy_ - r_ * .4, cx_ + s_ * r_ * .45 + r_ * .25, cy_ + r_ * .15), fill=0)


tga("cavemap", mix(paper, C(.22, .11, .05), poly_mask(256, d_cave) * .82), poly_mask(256, d_paper))
y, x = np.mgrid[0:64, 0:64].astype(float)
tga("ray", mix(C(0, 0, 0), C(1, .84, .66), np.sin(np.pi * x / 63) ** 2 * np.clip(1 - y / 63, 0, 1) ** .8 * (.8 + .2 * np.sin(x * .9))))
sb_ = blob((0, 0, 0), (4, 3.2, 2.8), 6)
md3("stonebit", [(S("stonev"), (sb_[0] * (1 + .18 * np.sin(sb_[0][:, :1] * 3 + sb_[0][:, 1:2] * 2)),) + sb_[1:])])

# ------------------------------------------------------------ the whole kraken: a body like a sack, the mouth on top
# (the game draws it 3 times as wide and 4 times as high; 0 = its lips)
RX, RY = 178, 412
A_ = np.linspace(0, 2 * np.pi, 73)
bump = lambda a, z: 1 + .018 * np.sin(a * 11 + z * .05) * np.clip(-z / 60, 0, 1) + .03 * np.sin(a * 4 + z * .021) * np.clip(-z / 90, 0, 1)
skin_ = []
for r_, z_ in ((.985, 12), (1.05, 11), (1.09, -4), (1.075, -20), (1.13, -44), (1.19, -80), (1.20, -120), (1.15, -165), (1.04, -208), (.85, -248), (.58, -280), (.28, -298), (.01, -302)):
    skin_.append([(RX * r_ * bump(a, z_) * np.cos(a), RY * r_ * bump(a, z_) * np.sin(a), z_ + (3.4 * np.sin(a * 9) if z_ > -10 else 0)) for a in A_])
    skin_[-1][-1] = skin_[-1][0]
gullet_ = [skin_[0]] + [[(RX * r_ * np.cos(a), RY * r_ * np.sin(a), z_) for a in A_] for r_, z_ in ((.93, -2), (.86, -34), (.74, -84), (.6, -140), (.4, -190), (.2, -225), (.01, -236))]
for r_ in gullet_:
    r_[-1] = r_[0]
md3("krakenbody", [(S("tentaclebig"), rep(sheet(skin_), 16, 6)), (S("gullet"), rep(sheet(gullet_), 9, 1))])
# a tooth, 100 long, x = outwards; it bends inwards a little
md3("krakentooth", [(S("oldbone"), path([(0, 0, -14), (1.5, 0, 10), (3.2, 0, 34), (2.6, 0, 62), (-1, 0, 84), (-5, 0, 100)], [12.5, 12.2, 9.8, 6.6, 3.6, .3], 9)),
                    (S("tentaclebig"), path([(0, 0, -12), (0, 0, 2), (.4, 0, 9), (.8, 0, 11)], [18, 18.5, 15.5, 11.5], 10))])
t = T(1.7)
wav("jaws", np.tanh((noise(t, 30, 260) * np.exp(-t * 5) * 1.6 + sweep(120, 34, .25, t) * np.exp(-t * 4) * 1.3 + noise(t, 900, 5000) * np.exp(-t * 34)
                     + sum(late(noise(t, 300, 3600) * np.exp(-t * 26), s_) * k_ for s_, k_ in ((.05, .9), (.13, .7), (.2, .8), (.34, .5), (.52, .4)))) * 1.7), .95)
t = T(1.9)                                                                  # a mast: it groans, cracks twice, and comes down
creak_ = np.sign(np.sin(2 * np.pi * np.cumsum(38 + 60 * np.clip(t / .5, 0, 1) ** 2) / RATE)) * np.exp(-((t - .3) / .22) ** 2)
wav("mastsnap", np.tanh((band(creak_, 200, 2600) * .8 + late(noise(t, 200, 5200) * np.exp(-t * 30), .42) * 1.7 + late(noise(t, 120, 2800) * np.exp(-t * 13), .55) * 1.2
                         + late(noise(t, 400, 6000) * np.exp(-t * 40), .74) * .7) * 1.6), .85)

# ------------------------------------------------------------ Wreckers' Shore (maps/lands/shore.py), the plank gun and the whip
rng = np.random.default_rng(1720)
base_ = norm_(many_((80, 1), (30, .9), (12, .5), (4, .35)))
lay_ = norm_(np.sin((np.mgrid[0:256, 0:256][0] + 26 * clouds(256, 256, 50)) / 256 * 2 * np.pi * 7) + 1.6 * clouds(256, 256, 24))
chip_ = norm_(np.roll(base_ + .5 * lay_, (2, 1), (0, 1)) - base_ - .5 * lay_)
tga("s_rock", mix(mix(C(.15, .17, .20), C(.46, .49, .52), base_ * .6 + lay_ * .4), C(.20, .29, .22), np.clip(clouds(256, 256, 26) * 4 - 2.6, 0, 1) * .5) * (.45 + 1.1 * chip_)[..., None])
peb_ = norm_(many_((40, .5), (9, 1), (3.5, .8)))
weed_ = np.clip(clouds(256, 256, 20) * 5 - 3.4, 0, 1)
tga("s_sand", mix(mix(C(.26, .27, .29), C(.60, .58, .54), peb_), C(.16, .22, .15), weed_ * .7) * (.65 + .6 * norm_(np.roll(peb_, 1, 0) - peb_))[..., None])
y, x = np.mgrid[0:256, 0:256].astype(float)
brick_ = np.minimum(1, np.minimum(np.abs((y % 32) - 16) * -1 + 16, np.abs(((x + 32 * ((y // 32) % 2)) % 64) - 32) * -1 + 32) / 2.2)
stain_ = np.clip(clouds(256, 256, 34) * 1.5 - .3, 0, 1) * (.4 + .6 * clouds(256, 256, 7))
flake_ = np.clip(clouds(256, 256, 11) * 9 - 5.6, 0, 1)
for name_, c_ in (("s_white", C(.86, .85, .80)), ("s_red", C(.62, .13, .10))):
    tga(name_, mix(mix(c_[None, None] * (.86 + .14 * clouds(256, 256, 5))[..., None], C(.34, .31, .27), stain_ * .55), C(.45, .42, .39), flake_) * (.62 + .38 * brick_)[..., None])
puffs_ = norm_(many_((90, 1), (40, .8), (16, .4), (7, .2)))
tga("stormcloud", mix(C(.20, .23, .28), C(.60, .64, .70), puffs_ ** 1.4))
y, x = np.mgrid[0:128, 0:16].astype(float)
tga("stormfog", np.ones((128, 16, 3)) * C(.62, .67, .74), np.clip((y / 127 - .12) / .5, 0, 1) ** 1.5)
y, x = np.mgrid[0:64, 0:8].astype(float)
tga("rain", (np.sin(np.pi * (x + .5) / 8) ** 2 * np.sin(np.pi * y / 63) ** 1.2)[..., None] * C(.8, .9, 1))
y, x = np.mgrid[0:64, 0:64].astype(float)
tga("beamlight", (np.sin(np.pi * x / 63) ** 2 * np.clip(np.minimum(y, 63 - y) / 3, 0, 1))[..., None] * C(1, 1, 1))
y, x = np.mgrid[0:128, 0:256].astype(float)
fo_ = norm_(clouds(128, 256, 14) * .7 + clouds(128, 256, 4) * .5)
tga("wavefoam", np.ones((128, 256, 3)) * (.8 + .2 * fo_)[..., None], np.clip((fo_ - .32 - .42 * np.abs(y / 127 * 2 - 1) ** 1.6) * 5, 0, 1))


def dome_(r, lo, hi, rows, tile, flat=False):
    """A sky around your head"""
    P = [[(r * np.cos(e_) * np.cos(w_), r * np.cos(e_) * np.sin(w_), r * np.sin(e_)) for w_ in np.linspace(0, 2 * np.pi, 33)] for e_ in np.radians(np.linspace(lo, hi, rows))]
    m_ = grid_(P)
    v_ = m_[0]
    if flat:                                                                # (the picture fits its height once)
        st_ = np.stack([np.zeros(len(v_)), 1 - np.repeat(np.linspace(0, 1, rows), 33)], 1)
        st_[:, 1] = 1 - st_[:, 1]; st_[:, 1] = 1 - st_[:, 1]
    else:                                                                   # clouds: seen from below, flat overhead
        k_ = tile / (v_[:, 2:] / r + .22)
        st_ = v_[:, :2] / r * k_
    return v_, m_[1], st_, m_[3]


rows_ = [grid_([[(r_ * np.cos(w_), r_ * np.sin(w_), .6) for w_ in np.linspace(0, 2 * np.pi, 33)] for r_ in (70, 150, 250, 380, 496)])]
haze_ = (rows_[0][0], rows_[0][1], np.stack([np.zeros(165), np.repeat((.12, .35, .50, .59, .62), 33)], 1), rows_[0][3])      # over the sea
md3("storm", [(S("stormdome"), dome_(500, -5, 90, 14, .9)), (S("stormfog"), dome_(488, -5, 24, 6, 1, True)), (S("stormfog"), haze_)])


def wave_(dy):
    """How high it is there (as BG_Wave in bg_ships.c)"""
    return np.where(dy < -60, 0, np.where(dy < 0, (dy + 60) / 60, np.clip(1 - dy / 420, 0, 1) ** 2))


xs_, dys_ = np.linspace(-1150, 1150, 35), np.array([-62, -52, -40, -26, -12, 0, 18, 45, 85, 140, 210, 300, 420.])
side_ = lambda x_: np.clip((1150 - abs(x_)) / 160, 0, 1) ** .5
wob_ = lambda x_: 22 * np.sin(x_ / 210) + 13 * np.sin(x_ / 83 + 1)
top_ = lambda x_, d_: -4 + 116 * wave_(np.asarray(d_, float)) * side_(x_) * (1 + .07 * np.sin(x_ / 130 + 2))
P_ = [[(x_, d_ + wob_(x_) - (12 * (d_ > -30) * (d_ < 10)), top_(x_, d_)) for x_ in xs_] for d_ in dys_]
foam_ = [[(x_, d_ + wob_(x_) - (12 * (d_ > -30) * (d_ < 10)) - (2 if d_ < 0 else 0), top_(x_, d_) + 2.5) for x_ in xs_] for d_ in (-56, -40, -26, -12, 0, 18, 45, 85)]
fg_ = grid_(foam_)
fg_ = (fg_[0], fg_[1], np.stack([fg_[0][:, 0] / 330, np.repeat(np.linspace(0, 1, 8), 35)], 1), fg_[3])
md3("wave", [(S("wave"), scaled_(grid_(P_, 260.))), (S("wavefoam"), scaled_(fg_))])

md3("bigplank", [(S("beam"), join(slab(-46, -15, -3, 46, -5.4, 3), slab(-46, -4.9, -3, 44, 4.8, 2.7), slab(-45, 5.3, -3, 46, 15, 3))), (S("iron"), join(*[blob((x_, y_, 3), (1.3, 1.3, .9), 6) for x_ in (-40, 39) for y_ in (-10, 0, 10)]))])
# the plank gun: a trough with a spring of rope, a board in it and two more on top
md3("plankgun", [(S("gunwood"), join(rod((-16, 0, -4), (-5, 0, -1), 1.8, 2.1, 8), rod((-6, 0, -2.5), (-9, 0, -9), 1.4, 1.2, 8), slab(-6, -4.4, -2.4, 15, 4.4, -1), slab(-6, -4.6, -2.4, 15, -3.7, 2.4), slab(-6, 3.7, -2.4, 15, 4.6, 2.4))),
                 (S("beam"), join(slab(-5, -3.4, -.8, 23, 3.4, .3), slab(-7, -3.3, 3.2, 9, 3.3, 4.2), slab(-6.4, -3.2, 4.4, 9.5, 3.2, 5.4))), (S("iron"), join(slab(2, -5, -2.8, 3.4, 5, 2.8), slab(11.4, -5, -2.8, 12.8, 5, 2.8), rod((-3, -4.9, 0), (-3, 4.9, 0), .8, .8, 8), slab(-4, -3.9, 2.2, -2.8, 3.9, 6), slab(5, -3.9, 2.2, 6.2, 3.9, 6))),
                 (S("rope"), join(rod((12, -5.4, 0), (-3, -5, .4), .6, .6, 6), rod((12, 5.4, 0), (-3, 5, .4), .6, .6, 6), rod((-5, -3, .2), (-5, 3, .2), .7, .7, 6)))], [("tag_flash", (24, 0, 0))])
md3("ammo_plank", [(S("beam"), join(*[slab(-13 + i_, -7 + (i_ % 2) * .8, -14.6 + i_ * 2.6, 13 - (i_ % 3), 6 + (i_ % 2) * .7, -12.5 + i_ * 2.6) for i_ in range(5)])), (S("rope"), join(*[slab(x_ - .9, -7.6, -14.9, x_ + .9, 7.6, -1.2) for x_ in (-7, 7)]))])
curl_ = [(7 * np.exp(-.10 * w_) * np.cos(w_) + 8 + .7 * w_, 1.6 * np.sin(w_ * .5), 7 * np.exp(-.10 * w_) * np.sin(w_) + 3) for w_ in np.linspace(-1.7, 9.5, 34)]
suck_ = [blob(np.array(p_) + (0, 1.5 - .035 * i_, 0), (.75, .5, .75), 6) for i_, p_ in enumerate(curl_[2:26:2])]
md3("whipgun", [(S("gunwood"), join(rod((-14, 0, -4), (4, 0, -3.4), 1.5, 1.9, 10), blob((-15, 0, -4), (2.2, 2.2, 2.2), 8))), (S("rope"), join(*[move(tox(hoop(1.7, 0, 1.2, .35, 10)), (x_, 0, -3.9 + (x_ + 12) * .035)) for x_ in (-11, -9.4, -7.8, -6.2, -4.6)])),
                (S("gold"), move(tox(lathe([(1.9, -1.5), (2.9, -1), (3.0, 1), (2.2, 2.4), (.01, 2.4)], 12)), (3, 0, -3.4))), (S("tentacle"), path([(4, 0, -3.4)] + curl_, [2.3] + list(np.linspace(2.3, .25, 34)), 9)), (S("sucker"), join(*suck_))], [("tag_flash", (26, 0, 2))])
md3("ammo_whip", [(S("crate"), lathe([(.01, -14.6), (6.6, -14.6), (8, -9), (7.6, -3), (5, -.6), (5.4, .6), (4.6, .6), (4.2, -1), (.01, -1.6)], 14)), (S("rope"), join(hoop(7.9, -8, 1.3, .5, 14), hoop(5, -.8, 1.2, .5, 12))),
                  (S("tentacle"), path([(0, 0, -2), (1, 0, 3), (4, .6, 6.4), (8, 1.4, 5.4), (8.6, 1.8, 2), (6.6, 2, 1)], [2.4, 2.1, 1.7, 1.2, .8, .25], 9))])


def p_plank(d):
    for i_, (y_, a_) in enumerate(((150, .0), (112, -.10), (76, .07))):
        c_, s_ = np.cos(a_), np.sin(a_)
        q_ = [(-88, -15), (70, -15), (88, -6), (80, 2), (90, 15), (-88, 15)]
        d.polygon([(128 + p_ * c_ - r_ * s_, y_ + p_ * s_ + r_ * c_) for p_, r_ in q_], fill=255 - 38 * i_, outline=40)
        for p_ in (-72, 58):
            x_, z_ = 128 + p_ * c_, y_ + p_ * s_
            d.ellipse((x_ - 5, z_ - 5, x_ + 5, z_ + 5), fill=30)
    d.polygon([(84, 170), (172, 170), (150, 214), (106, 214)], fill=215)


def p_whip(d):
    pts_ = [(74 + 13 * w_ + 62 * np.exp(-.13 * w_) * np.cos(w_), 122 - 62 * np.exp(-.13 * w_) * np.sin(w_)) for w_ in np.linspace(-1.9, 9.2, 90)]
    for i_, (x_, y_) in enumerate(pts_):
        r_ = 17 * (1 - i_ / 96)
        d.ellipse((x_ - r_, y_ - r_, x_ + r_, y_ + r_), fill=255)
    for i_ in range(4, 80, 8):
        x_, y_ = pts_[i_]; r_ = 5.5 * (1 - i_ / 110)
        d.ellipse((x_ - r_, y_ - r_, x_ + r_, y_ + r_), fill=60)
    d.line((22, 232, 66, 178), fill=230, width=24)


icon("plank", C(1, .74, .42), p_plank)
icon("whip", C(.80, .48, 1), p_whip)


def d_shore(d, n):
    lw = int(n * .008)
    P2 = lambda a_, b_: (IY(b_) * n, IX(a_) * n)
    edge_ = []
    for w_ in np.linspace(0, 2 * np.pi, 90):
        a_, b_ = np.cos(w_), np.sin(w_)
        r_ = 1 / (abs(a_ / 850) ** 3.2 + abs(b_ / 1720) ** 3.2) ** (1 / 3.2) * (1 + .02 * np.sin(w_ * 13))
        edge_.append(P2(a_ * r_, b_ * r_))
    d.line(edge_, fill=255, width=lw, joint="curve")
    for y_ in (1330, -1290):                                                # the cliffs, with strokes down their sides, and the tunnels
        for w_ in np.linspace(0, 2 * np.pi, 34):
            d.line((*P2(470 * np.cos(w_), y_ + 330 * np.sin(w_)), *P2(395 * np.cos(w_), y_ + 270 * np.sin(w_))), fill=210, width=int(lw * .8))
        for x_ in range(-560, 560, 110):
            d.line((*P2(x_, y_), *P2(x_ + 60, y_)), fill=140, width=int(lw * 1.5))
    for y1_, y2_, o_ in ((-600, -18, -14), (236, 721, 16)):                 # the wreck
        d.line([P2(o_ + a_, b_) for a_, b_ in ((-165, y1_), (-165, y2_), (130, y2_), (130, y1_), (-165, y1_))], fill=255, width=lw)
        for y_ in np.arange(y1_, y2_, 97):
            d.line((*P2(o_ - 165, y_), *P2(o_ + 130, y_)), fill=170, width=int(lw * .7))
    for a_, b_ in ((721, 1062), (-600, -1020), (-18, 236)):                 # the bridges
        for y_ in np.linspace(a_, b_, 9):
            d.line((*P2(-40, y_), *P2(50, y_)), fill=230, width=int(lw * .8))
    cx_, cy_ = P2(0, 1450)                                                  # the lighthouse, and its light
    for w_ in np.linspace(0, 2 * np.pi, 13)[:-1]:
        d.line((cx_ + np.cos(w_) * n * .038, cy_ + np.sin(w_) * n * .038, cx_ + np.cos(w_) * n * .062, cy_ + np.sin(w_) * n * .062), fill=255, width=int(lw * .8))
    d.ellipse((cx_ - n * .028, cy_ - n * .028, cx_ + n * .028, cy_ + n * .028), fill=255)
    d.polygon([P2(130, -1270), P2(-130, -1270), P2(-105, -1420), P2(0, -1520), P2(105, -1420)], fill=255)
    for s_ in (-1, 1):
        for y_ in (-105, 375):
            d.line((*P2(s_ * 700, y_), *P2(s_ * 1220, y_)), fill=230, width=int(lw * 1.6))
    for i_ in range(6):
        for x_ in (-1200, 1090):
            d.arc((IY(-1900 + i_ * 700) * n, IX(x_) * n, IY(-1740 + i_ * 700) * n, IX(x_ + 110) * n), 200, 340, fill=150, width=lw // 2)


tga("shoremap", mix(paper, C(.22, .11, .05), poly_mask(256, d_shore) * .82), poly_mask(256, d_paper))
t = T(.6)
wav("plankgun", np.tanh((tone(t, ((92, 1), (171, .6), (260, .3)), 14) + noise(t, 200, 2600) * np.exp(-t * 34) * 1.2 + late(tone(t, ((410, .4), (655, .3)), 30), .03) + swish(t, .10, .05, 400, 2600) * .6) * 1.6), .85)
t = T(.7)
wav("nailed", np.tanh((tone(t, ((130, 1), (212, .7), (388, .5), (640, .25)), 19) + noise(t, 300, 5200) * np.exp(-t * 60) * 1.5 + late(tone(t, ((145, .5), (236, .4)), 16), .06) * (1 + .7 * np.sin(2 * np.pi * 31 * t))) * 1.7), .85)
t = T(.55)
wav("whip", swish(t, .10, .06, 120, 1500) * .9 + late(noise(t, 700, 8000) * np.exp(-t * 55), .16) * 1.5 + late(noise(t, 80, 600) * np.exp(-t * 24), .15) * .8, .85)
t = T(.6)
wav("whipgrab", np.tanh((noise(t, 150, 1400) * np.exp(-((t - .08) / .05) ** 2) + late(noise(t, 60, 500) * np.exp(-t * 18), .1) * 1.3 + late(sum(np.sin(2 * np.pi * np.cumsum(f_ + 240 * t) / RATE) for f_ in (310, 470)) * np.exp(-t * 20) * .3, .12)) * 1.5), .8)
t = T(4.2)
wav("thunder", np.tanh((noise(t, 900, 7000) * np.exp(-t * 16) * 1.3 + noise(t, 60, 900) * np.exp(-t * 4.5) * 1.5 + noise(t, 22, 130) * np.exp(-t * 1.1) * 1.8 * (.55 + .45 * np.sin(2 * np.pi * (1.3 * t + .3 * np.sin(5 * t))))) * 1.8), .95)
t = T(2.6)
zz_ = np.zeros(len(t))
for s_ in np.sort(rng.uniform(0, 1, 46) ** .62) * 2.4:                      # it gets denser
    zz_ += late(noise(t, 1500, 9000) * np.exp(-t * rng.uniform(80, 260)), s_) * rng.uniform(.2, 1)
wav("crackle", zz_ + sum(np.sin(2 * np.pi * f_ * t) for f_ in (100, 200, 300)) * .10 * (t / 2.6) ** 2, .8)
t = T(6.5)
sw_ = np.clip(t / 1.9, 0, 1) ** 2 * np.exp(-np.clip(t - 2.3, 0, 9) * .75)
wav("bigwave", np.tanh((noise(t, 40, 320) * 1.2 + noise(t, 300, 3400) * .8 * (.75 + .25 * np.sin(t * 21 + 3 * np.sin(t * 5)))) * sw_ * 1.6), .95)
t = T(8)                                                                    # rain and wind (loop)
rain_ = band(rng.normal(size=len(t)), 1400, 9000); rain_ /= np.abs(rain_).max()
wind_ = band(rng.normal(size=len(t)), 90, 520); wind_ /= np.abs(wind_).max()
surf_ = band(rng.normal(size=len(t)), 40, 900); surf_ /= np.abs(surf_).max()
k = RATE
n = rain_ * .55 + wind_ * (.55 + .4 * np.sin(2 * np.pi * t / 4 + 1)) + surf_ * .6 * (.5 + .5 * np.sin(2 * np.pi * t / 7.0)) ** 2
wav("storm", np.concatenate([n[:k] * np.linspace(0, 1, k) ** .5 + n[-k:] * np.linspace(1, 0, k) ** .5, n[k:-k]]), .5, False)
# ------------------------------------------------------------ The Hag's Mire (maps/lands/mire.py), the voodoo doll and the mirror
rng = np.random.default_rng(1721)
y, x = np.mgrid[0:256, 0:256].astype(float)
mud_ = norm_(many_((90, 1), (36, .8), (14, .6), (5, .5)))
lit_ = lambda a_, k_=1.0: (1 - .35 * k_ + .7 * k_ * norm_(np.roll(a_, (2, 1), (0, 1)) - a_))[..., None]
tga("m_mud", mix(mix(C(.13, .10, .07), C(.36, .30, .20), mud_), C(.17, .25, .10), np.clip(clouds(256, 256, 30) * 4 - 1.9, 0, 1) * .75) * lit_(mud_))
wob_ = 9 * np.sin(y / 256 * 2 * np.pi * 2) + 26 * (clouds(256, 256, 44) - .5)
bark_ = norm_(np.abs(np.sin((x + wob_) / 256 * np.pi * 11)) ** .6 * 1.4 + .8 * clouds(256, 256, 7) + .5 * np.sin((y + 60 * clouds(256, 256, 30)) / 256 * 2 * np.pi * 5))
tga("m_bark", mix(mix(C(.07, .06, .055), C(.38, .33, .28), bark_), C(.20, .30, .13), np.clip(clouds(256, 256, 34) * 4 - 2.5, 0, 1) * .6) * lit_(bark_, .8))
st_ = norm_(many_((60, 1), (18, .7), (5, .6), (2.5, .4)))
tga("m_stone", mix(mix(C(.20, .21, .22), C(.55, .56, .54), st_), C(.20, .31, .13), np.clip(clouds(256, 256, 24) * 4.5 - 2.5, 0, 1) * .8) * lit_(st_))
straw_ = norm_(clouds(256, 256, 3) * .4 + norm_(np.fft.irfft2(np.fft.rfft2(rng.normal(size=(256, 256))) * np.exp(-((np.fft.fftfreq(256)[:, None] * 34) ** 2 + (np.fft.rfftfreq(256)[None] * 2.2) ** 2) * 2), (256, 256))))
rows__ = .45 + .55 * np.clip((y % 42) / 30, 0, 1) ** .7
tga("m_thatch", mix(C(.15, .11, .06), C(.52, .41, .22), straw_) * rows__[..., None] * mix(C(1, 1, 1), C(.62, .82, .50), np.clip(clouds(256, 256, 40) * 3 - 1.2, 0, 1)))
b_ = norm_(many_((40, 1), (14, .8), (6, .4)))
tga("m_brew", mix(C(.05, .30, .04), C(.72, 1, .30), b_ ** 1.6))
tga("m_swamp", mix(C(.05, .11, .04), C(.26, .38, .12), norm_(many_((70, 1), (22, .7), (7, .5)))) * 1.0, .62 + .3 * clouds(256, 256, 30))
y, x = np.mgrid[0:128, 0:64].astype(float)
strand_ = np.zeros((128, 64))
for _ in range(26):
    c_, l_, a_ = rng.uniform(5, 59), rng.uniform(40, 124), rng.uniform(1, 4)
    strand_ = np.maximum(strand_, np.clip(1.7 - np.abs(x - c_ - a_ * np.sin(y / rng.uniform(9, 17) + c_)) * .9, 0, 1) * (y < l_))
strand_ = np.maximum(strand_, (y < 9 + 5 * np.sin(x / 3)) * 1.)
tga("m_moss", mix(C(.12, .15, .08), C(.40, .45, .27), clouds(128, 64, 6)), strand_)
y, x = (np.mgrid[0:256, 0:256] - 127.5) / 127.5
r_ = np.hypot(x, y)
disc_ = np.clip((.62 - r_) * 40, 0, 1)
crater_ = norm_(many_((60, 1), (24, .7), (9, .3)))
tga("m_moon", (mix(C(.52, .80, .50), C(.92, 1, .82), crater_) * disc_[..., None] + C(.22, .50, .26) * (np.clip(1 - r_, 0, 1) ** 2.2 * .75 * (1 - disc_))[..., None]))
f_ = norm_(np.abs(np.sin(np.mgrid[0:128, 0:128][0] / 128 * np.pi * 8 + 1.6 * np.abs(np.sin(np.mgrid[0:128, 0:128][1] / 128 * np.pi * 8)))) + .5 * clouds(128, 128, 5))
tga("feathers", mix(C(.10, .07, .06), C(.46, .33, .25), f_))
s_ = norm_(np.minimum(np.abs(np.sin(np.mgrid[0:128, 0:128][0] / 128 * np.pi * 10)), .8) + .35 * clouds(128, 128, 9))
tga("scales", mix(C(.26, .16, .05), C(.80, .62, .24), s_))
k = np.mgrid[0:64, 0:64].astype(float)
tga("burlap", (.62 + .22 * np.sin(k[0] * np.pi / 2) * np.sin(k[1] * np.pi / 2) + .16 * clouds(64, 64, 9))[..., None] * C(1, .95, .84))
rot_ = norm_(many_((40, 1), (12, .8), (4, .4)))[:128, :128]
tga("rotten", mix(mix(C(.10, .15, .09), C(.42, .50, .33), rot_), C(.30, .06, .07), np.clip(clouds(128, 128, 14) * 5 - 3.2, 0, 1) * .8))
tga("pumpkin", mix(C(.40, .12, .02), C(.95, .46, .08), norm_(clouds(64, 64, 10) * .6 + np.abs(np.sin(np.mgrid[0:64, 0:64][1] / 64 * np.pi * 4)))))
y, x = np.mgrid[0:128, 0:128].astype(float)
tga("glass", mix(C(.16, .22, .26), C(.86, .94, 1), np.clip(norm_(np.sin((x + y) / 128 * 2 * np.pi * 2) + .8 * np.sin((x * 2 + y) / 128 * 2 * np.pi) + .6 * clouds(128, 128, 30)), 0, 1) ** 1.6))

md3("cauldron", [(S("iron"), join(lathe([(.01, 5), (16, 6), (29, 15), (33, 27), (30, 39), (33.5, 42), (33, 44), (28, 43), (27, 36)], 18), *[rod((22 * np.cos(a_), 22 * np.sin(a_), 12), (27 * np.cos(a_), 27 * np.sin(a_), 0), 3.4, 2, 7) for a_ in (.5, 2.6, 4.7)],
                                           *[move(tox(hoop(5, 0, 1.6, 1.4, 12)), (s_ * 33, 0, 31)) for s_ in (-1, 1)])),
                 (S("brew"), lathe([(29, 38.4), (12, 39.4), (.01, 39.8)][::-1][::-1], 18)), (S("brew"), join(*[blob((r_ * np.cos(a_), r_ * np.sin(a_), 39), (s_, s_, s_ * .8), 8) for r_, a_, s_ in ((13, .4, 4), (17, 2.2, 3), (9, 3.7, 5), (20, 4.9, 3.4), (4, 1.6, 2.4))])),
                 (S("ember"), join(*[blob((r_ * np.cos(a_), r_ * np.sin(a_), 1), (5, 4, 3), 7) for r_, a_ in ((6, 0), (14, 1), (12, 2.4), (15, 3.6), (9, 4.4), (14, 5.5))]))])
stick_ = [((-8, -3), 13, 2.6), ((2, 5), 21, 2.4), ((7, -4), 9, 3), ((-3, -9), 17, 2.1), ((12, 5), 6, 2.6), ((-11, 6), 8, 2.3)]
md3("candles", [(S("bone"), join(*[join(lathe([(.01, h_ - .8), (r_ * .7, h_ - .6), (r_, h_), (r_ * .9, h_ * .5), (r_ * 1.5, 1), (r_ * 1.7, 0)][::-1], 8), rod((0, 0, h_ - 1), (0, 0, h_ + 1.4), .25, .2, 4)) if False else move(lathe([(r_ * 1.7, 0), (r_ * 1.3, 1.2), (r_ * .95, h_ * .5), (r_, h_), (r_ * .6, h_ - .7), (.01, h_ - .8)], 8), (*p_, 0)) for p_, h_, r_ in stick_])),
                (S("candle"), join(*[blob((*p_, h_ + 2.6), (1.1, 1.1, 2.9), 7) for p_, h_, r_ in stick_]))])


def gourd_(r, h, n=10):
    P_ = []
    for e_ in np.linspace(-1.45, 1.35, 11):
        P_.append([(r * np.cos(e_) ** .8 * (1 - .13 * abs(np.sin(w_ * n / 2)) ** .4) * np.cos(w_), r * np.cos(e_) ** .8 * (1 - .13 * abs(np.sin(w_ * n / 2)) ** .4) * np.sin(w_), h * (1 + np.sin(e_)) - (2.4 if e_ > 1.2 else 0)) for w_ in np.linspace(0, 2 * np.pi, 41)])
    return grid_(P_, 40.)


eye_ = lambda a_, z_, w_, h_: (lambda c_, s_, r_: rod((r_ * c_ - 3, r_ * s_ - 3 * s_, z_), (r_ * c_ + 1.4, r_ * s_ + 1.4 * s_, z_), w_, w_ * .9, 3))(np.cos(a_), np.sin(a_), 12.3)
md3("pumpkin", [(S("pumpkin"), gourd_(14, 10)), (S("beam"), path([(0, 0, 17), (.6, 0, 21), (3, 1, 24)], [2.2, 1.5, 1.1], 6)),
                (S("ember"), join(eye_(-.42, 13, 2.6, 2), eye_(.42, 13, 2.6, 2), eye_(0, 10, 1.3, 1), *[blob((13.2 * np.cos(a_), 13.2 * np.sin(a_), 5.6 + 5 * abs(a_) ** 1.5 + .9 * (i_ % 2)), (1.5, 1.8, 1.5), 6) for i_, a_ in enumerate(np.linspace(-.6, .6, 7))]))])
b_, h_ = skull2(.35)
turn_z = lambda m_, a_: (m_[0] @ np.array([[np.cos(a_), np.sin(a_), 0], [-np.sin(a_), np.cos(a_), 0], [0, 0, 1]]), m_[1] @ np.array([[np.cos(a_), np.sin(a_), 0], [-np.sin(a_), np.cos(a_), 0], [0, 0, 1]])) + m_[2:]
# (many of them hang there, and each one is in the map: few corners)
lite_ = lambda a, b, r: path([a, (np.array(a) + b) / 2, b], [r * 1.35, r * .8, r * 1.35], 4)
md3("charm", [(S("rope"), path([(0, 0, 2), (.8, 0, -20), (0, 0, -42)], [.7, .6, .6], 3)),
              (S("bone"), join(blob((-.6, 0, -45.6), (5.4, 4.3, 4.6), 8), blob((2.6, 0, -49.6), (2.6, 2.5, 2.9), 6), lite_((0, -11, -62), (0, 10, -54), 1.4), lite_((0, 11, -63), (0, -9, -55), 1.4), lite_((0, -5, -20), (0, 6, -23), 1.0), lite_((0, 3, -68), (0, 4, -78), .8), lite_((0, -4, -67), (0, -5, -80), .8))),
              (S("black"), join(*[blob((4.0, y_ * 1.8, -46.4), (1.5, 1.35, 1.3), 5) for y_ in (-1, 1)]))])
# one of stone, on the corners of the crypt
md3("stoneskull", [(S("skullrock"), join(blob((-4, 0, 48), (36, 30, 34), 16), blob((20, 0, 40), (19, 24, 22), 10), blob((24, 0, 16), (15, 15, 17), 8), *[blob((32, y_ * 12, 53), (9, 12, 5), 7) for y_ in (-1, 1)])),
                   (S("black"), join(*[blob((36, y_ * 11, 42), (6, 8, 8), 7) for y_ in (-1, 1)], blob((40, 0, 29), (3, 4, 6), 5), *[blob((37, y_, 11), (4, 2, 4), 4) for y_ in (-7, 0, 7)]))])
# the legs of the hut. Thigh and shin: 100 long, along x
md3("hutthigh", [(S("feathers"), join(path([(-14, 0, 0), (0, 0, 0), (22, 0, 0), (52, 0, 0), (80, 0, 0), (103, 0, 0)], [20, 27, 30, 23, 15, 9], 14), *[rod((x_, r_ * .8 * np.cos(a_), r_ * .8 * np.sin(a_)), (x_ + 24, (r_ + 6) * np.cos(a_), (r_ + 6) * np.sin(a_)), 5, .5, 5) for x_, r_ in ((2, 26), (24, 28), (46, 24), (68, 18), (84, 13)) for a_ in np.arange(9) * 2 * np.pi / 9 + x_]))])
md3("hutshin", [(S("scales"), join(path([(-4, 0, 0), (0, 0, 0), (12, 0, 0), (50, 0, 0), (88, 0, 0), (103, 0, 0)], [8, 11, 9, 7, 7.4, 10], 12), *[move(tox(hoop(7.2, 0, 2, 1.2, 12)), (x_, 0, 0)) for x_ in range(20, 96, 9)]))])
toes_ = [((0, 0, 8), (np.cos(a_) * l_ * .5, np.sin(a_) * l_ * .5, 13), (np.cos(a_) * l_, np.sin(a_) * l_, 5)) for a_, l_ in ((0, 58), (.62, 50), (-.62, 50), (np.pi, 34))]
md3("hutfoot", [(S("scales"), join(blob((0, 0, 10), (13, 13, 10), 12), *[path([a_, b_, c_], [10, 8.5, 6.5], 9) for a_, b_, c_ in toes_])),
                (S("black"), join(*[path([c_, np.array(c_) * (1.2, 1.2, 1) + (0, 0, 3), np.array(c_) * (1.45, 1.45, 0)], [5.6, 4, .4], 7) for a_, b_, c_ in toes_]))])
# the doll: straw in sacking, tied with thread. Its cloth has the colour of whoever it is
md3("doll", [(S("dollcloth"), join(blob((0, 0, 0), (2.5, 3.5, 4.8), 12), *[path([(0, y_ * 2.6, 2.6), (.6, y_ * 6, 1.6), (1, y_ * 9.4, 2.6)], [1.5, 1.35, 1.7], 8) for y_ in (-1, 1)], *[path([(0, y_ * 1.6, -3.4), (.4, y_ * 2.4, -7), (.8, y_ * 2.9, -10.6)], [1.8, 1.5, 1.9], 8) for y_ in (-1, 1)])),
             (S("goldheap"), join(*[rod((1, y_ * 9.4, 2.6), (1.4 + rng.uniform(-1, 1), y_ * 12.6, 2.6 + rng.uniform(-1.8, 1.8)), .28, .1, 4) for y_ in (-1, 1) for _ in range(6)], *[rod((.8, y_ * 2.9, -10.6), (1.2 + rng.uniform(-1, 1), y_ * 3 + rng.uniform(-1.6, 1.6), -13.6), .28, .1, 4) for y_ in (-1, 1) for _ in range(6)])),
             (S("redthread"), join(hoop(1.7, 4.6, .8, .3, 10), *[rod((2.3 - .06 * abs(z_), -.9, z_), (2.3 - .06 * abs(z_), .9, z_ + .3), .22, .22, 4) for z_ in (-2.4, -1, .4, 1.8)], blob((2.1, 1.3, 1.9), (.7, .9, .8), 7)))], [("tag_head", (0, 0, 7.8))])
md3("dollhead", [(S("dollcloth"), blob((0, 0, 0), (3.4, 3.5, 3.7), 14)), (S("black"), join(*[rod((2.7, y_ * 1.35, .7), (3.6, y_ * 1.45, .7), .95, .95, 9) for y_ in (-1, 1)])),
                 (S("redthread"), join(*[rod((3.2, y_, -1.5 - .25 * abs(y_)), (3.2, y_ + .1, -2.4 - .25 * abs(y_)), .16, .16, 4) for y_ in (-1.4, -.7, 0, .7, 1.4)], path([(3.0, -1.8, -2), (3.4, 0, -1.8), (3.0, 1.8, -2)], [.2, .2, .2], 4))),
                 (S("goldheap"), join(*[rod((0, 0, 2.8), (rng.uniform(-2.4, 1.6), rng.uniform(-2.4, 2.4), 6 + rng.uniform(-.6, 1.6)), .3, .1, 4) for _ in range(12)]))])
pin_ = lambda x0_, l_, r_: [(S("steel"), rod((x0_, 0, 0), (x0_ + l_, 0, 0), r_, .05, 7)), (S("redthread"), blob((x0_ - .6, 0, 0), (r_ * 3.6,) * 3, 10))]
md3("voodoopin", pin_(-14, 30, .55))
d1_ = blob((-9, 0, -3), (4.0, 2.3, 2.3), 10)
md3("dollgun", [(S("steel"), rod((-6, 0, 0), (26, 0, 1), .7, .05, 8)), (S("redthread"), join(blob((-7, 0, 0), (2.5, 2.5, 2.5), 12), path([(2, 0, .2), (0, 1.6, -3), (-4, 1.2, -5)], [.3, .3, .3], 5), move(tox(hoop(.7, 0, 1.6, .5, 8)), (2, 0, .2)))),
                (S("burlap"), join(blob((-8, 1, -6.2), (4.6, 2.6, 2.4), 10), blob((-2.4, 1, -5.6), (2.6, 2.5, 2.4), 10), *[path([(-6, 1 + y_ * 2, -6), (-6.6, 1 + y_ * 4.6, -7), (-5.8, 1 + y_ * 6.4, -7.6)], [1.2, 1.0, 1.2], 7) for y_ in (-1, 1)], *[path([(-11, 1 + y_ * 1.2, -6.4), (-14, 1 + y_ * 1.8, -7), (-17, 1 + y_ * 2, -7.4)], [1.4, 1.2, 1.4], 7) for y_ in (-1, 1)])),
                (S("black"), join(*[blob((-1.4, 1 + y_ * 1.1, -3.5), (.7, .7, .5), 7) for y_ in (-1, 1)]))], [("tag_flash", (26, 0, 1))])
md3("ammo_pins", [(S("dollcloth"), move(lathe([(.01, -14), (8, -14), (10.4, -10), (9.6, -6), (5, -3.4), (.01, -3)], 14), (0, 0, 0))), (S("steel"), join(*[rod((6 * np.cos(a_) * k_, 6 * np.sin(a_) * k_, -5), (11 * np.cos(a_) * k_, 11 * np.sin(a_) * k_, 8 + 3 * (1 - k_)), .35, .3, 5) for a_, k_ in zip(np.arange(9) * 2.4, (1, .5, .9, .2, .8, .6, 1, .4, .7))])),
                  (S("redthread"), join(hoop(10.2, -9.6, 1, .5, 14), *[blob((11 * np.cos(a_) * k_, 11 * np.sin(a_) * k_, 8.6 + 3 * (1 - k_)), (1.5, 1.5, 1.5), 7) for a_, k_ in zip(np.arange(9) * 2.4, (1, .5, .9, .2, .8, .6, 1, .4, .7))]))])


def splinter_(pts, t_):
    """A flat piece of glass (x, z), t_ thick"""
    a_, b_ = [(x_, -t_, z_) for x_, z_ in pts], [(x_, t_, z_) for x_, z_ in pts]
    v_, n_, st_, tr_ = [], [], [], []
    for side_, nn_ in ((a_, (0, -1, 0)), (b_, (0, 1, 0))):
        k0_ = len(v_)
        v_ += side_; n_ += [nn_] * len(side_); st_ += [(p_[0] / 14, p_[2] / 14) for p_ in side_]
        for i_ in range(1, len(side_) - 1):
            tr_ += [(k0_, k0_ + i_, k0_ + i_ + 1), (k0_, k0_ + i_ + 1, k0_ + i_)]
    for i_ in range(len(pts)):
        j_ = (i_ + 1) % len(pts); k0_ = len(v_)
        d_ = np.array((pts[j_][1] - pts[i_][1], 0, pts[i_][0] - pts[j_][0])); d_ = d_ / np.linalg.norm(d_)
        v_ += [a_[i_], a_[j_], b_[j_], b_[i_]]; n_ += [tuple(d_)] * 4; st_ += [(0, 0), (.3, 0), (.3, .1), (0, .1)]
        tr_ += [(k0_, k0_ + 1, k0_ + 2), (k0_, k0_ + 2, k0_ + 3), (k0_, k0_ + 2, k0_ + 1), (k0_, k0_ + 3, k0_ + 2)]
    return np.array(v_, float), np.array(n_, float), np.array(st_, float), np.array(tr_)


big_ = [(-6, -2.6), (2, -4.4), (12, -3.2), (27, 2.2), (15, 5.2), (5, 6.4), (-5, 3)]
md3("mirrorgun", [(S("glass"), splinter_(big_, .5)), (S("burlap"), join(path([(-17, 0, -3.6), (-10, 0, -1.4), (-3, 0, .2)], [2.3, 2.7, 2.6], 9), path([(-9, 2, -3), (-10, 3, -7), (-8.4, 3.2, -11)], [1.2, .9, .3], 6))),
                  (S("redthread"), join(*[move(tox(hoop(2.6, 0, .7, .3, 10)), (x_, 0, -1.6 + (x_ + 11) * .2)) for x_ in (-13, -10.6, -8.2, -5.6)]))], [("tag_flash", (26, 0, 2))])
md3("ammo_shards", [(S("gold"), join(*[rod((9 * np.cos(a_), 0, 6 + 12 * np.sin(a_)), (9 * np.cos(a_ + .42), 0, 6 + 12 * np.sin(a_ + .42)), 1.3, 1.3, 7) for a_ in np.arange(15) * .419], rod((0, 0, -6), (0, 0, -15), 1.6, 2.2, 8), blob((0, 0, 19), (2, 1.6, 2), 8))),
                    (S("glass"), join(splinter_([(-7, 6), (-1, 0), (1, 9), (-4, 15)], .4), splinter_([(0, -4), (7, 1), (2, 8), (-.4, 0)], .4), move(splinter_([(2, 9), (7.6, 3), (7, 11), (3, 16)], .4), (0, .8, 0))))])
md3("glassbit", [(S("glass"), splinter_([(-6, -2), (1, -3.4), (7, 1), (-1, 3.6)], .3))])
fing_ = []
for i_, (y_, l_) in enumerate(((-5.4, 10), (-1.9, 13), (1.9, 12.4), (5.2, 9))):
    fing_.append(path([(0, y_ * .8, 40), (2, y_, 40 + l_ * .55), (5.5, y_ * 1.1, 40 + l_ * .95), (9.5, y_ * 1.05, 40 + l_ * .8)], [2.1, 1.7, 1.4, .8], 7))
fing_.append(path([(1, -5, 33), (4, -9.4, 37), (8, -10, 41)], [2.2, 1.7, .9], 7))
md3("deadhand", [(S("rotten"), join(path([(0, 0, -12), (1, 0, 4), (-1, 0, 20), (0, 0, 30)], [4.6, 4.0, 3.2, 2.9], 9), blob((.4, 0, 36), (3, 6.6, 6.2), 11), *fing_)), (S("bone"), join(*[blob((9.6, y_ * 1.05, 40 + l_ * .8), (1.6, .8, .7), 6) for y_, l_ in ((-5.4, 10), (-1.9, 13), (1.9, 12.4), (5.2, 9))], *bone((-3.4, 0, 6), (-3, 0, 18), .9)))])


def p_doll(d):
    d.ellipse((92, 18, 164, 92), fill=255)
    d.polygon([(100, 92), (156, 92), (166, 168), (90, 168)], fill=235)
    for s_ in (-1, 1):
        d.line((128 + s_ * 28, 108, 128 + s_ * 84, 92), fill=235, width=26); d.line((128 + s_ * 20, 160, 128 + s_ * 34, 236), fill=235, width=30)
        for e_ in (-1, 1):
            d.line((128 + s_ * 15 - 8, 52 - 8 * e_, 128 + s_ * 15 + 8, 52 + 8 * e_), fill=20, width=5)
    for x_ in range(112, 150, 8):
        d.line((x_, 72, x_, 82), fill=20, width=3)
    d.line((26, 236, 206, 96), fill=0, width=17); d.line((26, 236, 206, 96), fill=255, width=8); d.ellipse((194, 80, 222, 108), fill=255)


def p_mirror(d):
    q_ = [(66, 168), (98, 92), (150, 44), (226, 22), (206, 96), (160, 156), (104, 190)]
    d.polygon(q_, fill=255)
    for a_, b_ in (((98, 92), (160, 156)), ((150, 44), (134, 128)), ((134, 128), (206, 96))):
        d.line((*a_, *b_), fill=70, width=5)
    d.line((90, 176, 28, 236), fill=210, width=34)
    for k_ in (0, .33, .66):
        d.line((66 - 40 * k_, 176 + 38 * k_, 92 - 40 * k_, 206 + 38 * k_), fill=40, width=5)


icon("doll", C(1, .42, .36), p_doll)
icon("mirror", C(.74, .92, 1), p_mirror)


def d_mire(d, n):
    lw = int(n * .008)
    P2 = lambda a_, b_: (IY(b_) * n, IX(a_) * n)
    edge_ = []
    for w_ in np.linspace(0, 2 * np.pi, 90):
        a_, b_ = np.cos(w_), np.sin(w_)
        r_ = 1 / (abs(a_ / 870) ** 3.2 + abs(b_ / 1740) ** 3.2) ** (1 / 3.2) * (1 + .02 * np.sin(w_ * 11))
        edge_.append(P2(a_ * r_, b_ * r_))
    d.line(edge_, fill=255, width=lw, joint="curve")
    for a_, b_, r_ in ((400, 690, 170), (-480, 640, 140), (470, -520, 150), (-400, -400, 165), (-400, 130, 105), (400, 130, 105), (300, 1240, 90)):      # ponds
        (xa_, ya_), (xb_, yb_) = P2(a_ + r_ * .8, b_ - r_ * .8), P2(a_ - r_ * .8, b_ + r_ * .8)
        d.ellipse((min(xa_, xb_), min(ya_, yb_), max(xa_, xb_), max(ya_, yb_)), outline=190, width=int(lw * .8))
        for k_ in (-.3, .25):
            d.line((*P2(a_ + k_ * r_, b_ - r_ * .4), *P2(a_ + k_ * r_, b_ + r_ * .4)), fill=150, width=int(lw * .7))
    trees_ = ((590, 960), (612, 135), (590, -780))
    for s_ in (-1, 1):
        for (xa_, ya_), (xb_, yb_) in zip(trees_, trees_[1:]):
            d.line((*P2(s_ * xa_, ya_), *P2(s_ * xb_, yb_)), fill=225, width=int(lw * 1.3))
        d.line((*P2(s_ * 590, 960), *P2(0, 1430)), fill=225, width=int(lw * 1.3)); d.line((*P2(s_ * 590, -780), *P2(0, -1440)), fill=225, width=int(lw * 1.3))
        for a_, b_ in trees_:
            x_, y_ = P2(s_ * a_, b_); r_ = n * .022
            d.ellipse((x_ - r_, y_ - r_, x_ + r_, y_ + r_), fill=255)
        for y_ in (-105, 375):
            d.line((*P2(s_ * 700, y_), *P2(s_ * 1220, y_)), fill=230, width=int(lw * 1.6))
    x_, y_ = P2(0, 1430)                                                    # the hollow tree
    for w_ in np.arange(12) * np.pi / 6:
        d.line((x_, y_, x_ + np.cos(w_) * n * .062, y_ + np.sin(w_) * n * .062), fill=255, width=int(lw * 1.4))
    d.ellipse((x_ - n * .036, y_ - n * .036, x_ + n * .036, y_ + n * .036), fill=255); d.ellipse((x_ - n * .016, y_ - n * .016, x_ + n * .016, y_ + n * .016), fill=0)
    d.polygon([P2(150, -1610), P2(150, -1275), P2(-150, -1275), P2(-150, -1610)], fill=255)                   # the crypt, the graves, the ring of stones
    for a_ in (300, 390, 480):
        for b_ in (-1170, -1300, -1430, -1560):
            for s_ in (-1, 1):
                x_, y_ = P2(s_ * a_, b_)
                d.line((x_ - n * .012, y_, x_ + n * .012, y_), fill=220, width=lw // 2); d.line((x_ + n * .004, y_ - n * .009, x_ + n * .004, y_ + n * .009), fill=220, width=lw // 2)
    for w_ in np.arange(9) * 2 * np.pi / 9:
        x_, y_ = P2(150 * np.cos(w_), -1055 + 135 * np.sin(w_))
        d.ellipse((x_ - n * .008, y_ - n * .008, x_ + n * .008, y_ + n * .008), fill=255)
    x_, y_ = P2(0, 135); r_ = n * .05                                       # the hut, on its feet
    d.polygon([(x_ - r_, y_), (x_, y_ - r_ * 1.6), (x_ + r_, y_)], fill=255); d.rectangle((x_ - r_ * .7, y_, x_ + r_ * .7, y_ + r_ * .8), fill=255)
    for s_ in (-1, 1):
        d.line((x_ + s_ * r_ * .4, y_ + r_ * .8, x_ + s_ * r_ * .7, y_ + r_ * 1.3, x_ + s_ * r_ * .3, y_ + r_ * 1.8), fill=255, width=int(lw * 1.2))


tga("miremap", mix(paper, C(.22, .11, .05), poly_mask(256, d_mire) * .82), poly_mask(256, d_paper))
squish_ = lambda t_, at__, k_=1.: late(noise(t_, 180, 2400) * np.exp(-t_ * 26) * (.6 + .4 * np.sin(2 * np.pi * 47 * t_)), at__) * k_
t = T(.4)
wav("pinthrow", swish(t, .06, .03, 1200, 8000) + .3 * tone(t, ((2900, .5), (4300, .3)), 22), .6)
t = T(1.1)
wav("pinhit", hall(np.tanh((squish_(t, 0, 1.4) + tone(t, ((110, 1), (166, .7)), 12) + late(voice(t, 360 - 170 * np.clip(t / .7, 0, 1), ((700, 1, 9), (1500, .8, 13), (2800, .4, 17)), .3) * np.exp(-t * 5), .03) * .9) * 1.6), (.11, .35), (.23, .2)), .9)
t = T(.75)
wav("dollstab", np.tanh((squish_(t, 0, 1.9) + squish_(t, .09, 1.1) + noise(t, 60, 400) * np.exp(-t * 20) * 1.2 + late(tone(t, ((1900, .3), (3100, .2)), 26), .0)) * 1.9), .95)
t = T(1.0)
wav("dollfling", np.tanh((swish(t, .16, .1, 120, 1800) * 1.3 + voice(t, 250 + 160 * np.sin(np.clip(t / .8, 0, 1) * np.pi), ((620, 1, 8), (1250, .8, 11), (2500, .4, 15)), .25) * np.exp(-t * 3) * .8) * 1.4), .85)
t = T(.8)
wav("bodyslam", np.tanh((noise(t, 30, 190) * np.exp(-t * 14) * 2 + noise(t, 300, 2600) * np.exp(-t * 34) + squish_(t, .02, 1.3) + sum(late(noise(t, 900, 6000) * np.exp(-t * 130), s_) * .8 for s_ in (.03, .06, .11))) * 1.9), .95)
t = T(1.2)
wav("headtwist", np.tanh((sum(late(noise(t, 700, 6500) * np.exp(-t * 120), s_) * k_ for s_, k_ in ((.02, .7), (.07, .9), (.12, 1), (.18, 1.2), (.30, 1.8))) + squish_(t, .3, 2.2) + squish_(t, .42, 1.5) + late(noise(t, 200, 1500) * np.exp(-t * 7), .34) * .7) * 1.8), .95)
t = T(1.0)
wav("mirrorgun", hall(tone(t, ((1318, .6), (1975, .5), (2637, .4), (3951, .3)), 5) * np.clip(t / .05, 0, 1) + swish(t, .12, .09, 1800, 9000) * .5, (.07, .5), (.15, .4), (.26, .3)), .6)
t = T(1.3)
wav("glassbreak", np.tanh((noise(t, 1800, 10000) * np.exp(-t * 22) * 1.6 + sum(late(tone(t, ((f_, 1), (f_ * 1.51, .6), (f_ * 2.3, .4)), rng.uniform(12, 30)), s_) * rng.uniform(.2, .7) for f_, s_ in zip(rng.uniform(1700, 5200, 24), rng.uniform(0, .6, 24) ** 1.5))) * 1.3), .85)
t = T(2.4)
groan_ = voice(t, 58 + 26 * np.sin(t * 2.2), ((240, 1, 3), (520, .8, 5), (1100, .4, 8)), .2)
cluck_ = lambda at__, f_, l_=.12: late(band(np.sign(np.sin(2 * np.pi * np.cumsum(f_ * (1 + .5 * np.exp(-t * 28))) / RATE)), 500, 3600) * np.exp(-t / l_ * 2) * np.clip(t / .008, 0, 1), at__)
wav("hutrise", np.tanh((groan_ * np.sin(np.clip(t / 2.3, 0, 1) * np.pi) * 1.4 + sum(late(noise(t, 500, 4000) * np.exp(-t * 70), s_) for s_ in np.arange(.1, 1.8, .19)) * .8 + cluck_(.25, 300) * .8 + cluck_(.48, 330) * .8 + cluck_(.70, 520, .5) * 1.0) * 1.3), .95)
t = T(.9)
wav("hutstep", np.tanh((noise(t, 25, 140) * np.exp(-t * 11) * 2.4 + noise(t, 200, 1800) * np.exp(-t * 20) * .7 + late(noise(t, 400, 3000) * np.exp(-t * 50), .1) * .5) * 1.8), .95)
t = T(2.0)
wav("hutsit", np.tanh((noise(t, 25, 160) * np.exp(-t * 6) * 2.6 + noise(t, 300, 4500) * np.exp(-t * 12) * 1.1 + sum(late(tone(t, ((f_, 1), (f_ * 1.6, .5)), 14), s_) * .5 for f_, s_ in ((140, .08), (210, .2), (170, .36))) + cluck_(.75, 290, .16) * .7 + cluck_(1.0, 270, .2) * .7) * 1.6), .95)
t = T(1.2)
wav("deadgrab", np.tanh((noise(t, 80, 900) * np.exp(-((t - .1) / .08) ** 2) * 1.2 + squish_(t, .12, 1.2) + late(voice(t, 72, ((300, 1, 5), (640, .7, 7)), .6) * np.exp(-t * 3), .1) * 1.1) * 1.4), .85)
t = T(9)                                                                    # frogs, crickets, a bird that shouldn't be there (loop)
cric_ = sum(np.sin(2 * np.pi * f_ * t) * np.clip(np.sin(2 * np.pi * r_ * t) * 3 - 1.4, 0, 1) * np.clip(np.sin(2 * np.pi * t / 9 * k_ + k_) * 2 + .8, 0, 1) for f_, r_, k_ in ((4100, 21, 3), (4650, 17, 2), (3700, 26, 4)))
frog_ = sum(late(band(np.sign(np.sin(2 * np.pi * f_ * t)), 180, 1300) * np.exp(-((t - .12) / .07) ** 2) * (.5 + .5 * np.sin(2 * np.pi * 34 * t)), s_) for f_, s_ in ((96, .6), (96, .95), (96, 1.3), (128, 3.2), (128, 3.5), (84, 5.2), (84, 5.6), (110, 7.1), (110, 7.4)))
owl_ = sum(late(np.sin(2 * np.pi * 392 * t + .8 * np.sin(2 * np.pi * 6 * t)) * np.exp(-((t - .25) / .16) ** 2), s_) for s_ in (4.1, 4.6))
wind_ = band(rng.normal(size=len(t)), 90, 420); wind_ /= np.abs(wind_).max()
n = cric_ * .10 + frog_ * .55 + hall(owl_, (.2, .4), (.4, .25)) * .22 + wind_ * .35 * (.6 + .4 * np.sin(2 * np.pi * t / 9))
k = RATE // 2
wav("mire", np.concatenate([n[:k] * np.linspace(0, 1, k) ** .5 + n[-k:] * np.linspace(1, 0, k) ** .5, n[k:-k]]), .5, False)
