"""Makes the pictures and sounds of Grave Moon. Everything is computed here, nothing comes from
id's files. Results in src/gravemoon/mod/ are committed. (Still the plain test look.)

    python3 src/gravemoon/tools/make_assets.py          (needs numpy and PIL)"""
import os
import struct
import wave
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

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
    path = os.path.join(OUT, path + ".tga" if "/" in path else "textures/gravemoon/" + path + ".tga")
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
def wav(name, a, peak=.8, end=True):
    a = a / np.abs(a).max() * peak
    if end:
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


# ------------------------------------------------------------ the guns: pictures
k = np.clip(np.abs(clouds(128, 128, 14) - .5) * 14, 0, 1)
tga("bone", mix(C(.36, .30, .20), C(.86, .82, .68), k * .5 + .5 * clouds(128, 128, 30)))
y, x = np.mgrid[0:128, 0:128].astype(float)
k = .5 + .5 * np.sin(x / 128 * 2 * np.pi * 9 + 5 * clouds(128, 128, 34))
tga("wood", mix(C(.10, .06, .04), C(.34, .22, .13), k * .7 + .3 * clouds(128, 128, 5)))
wart = np.clip(clouds(128, 128, 9) * 4 - 2.4, 0, 1)
tga("toad", mix(mix(C(.12, .26, .06), C(.36, .52, .14), clouds(128, 128, 24)), C(.72, .74, .28), wart))
tga("iron", mix(C(.10, .10, .11), C(.38, .36, .33), clouds(128, 128, 12)))
k = clouds(128, 128, 20)
tga("shine", mix(C(0, .01, 0), C(.45, .60, .50), np.clip(k * 3 - 1.7, 0, 1)))
im = Image.new("L", (128, 128), 0)                                  # a fly
d = ImageDraw.Draw(im)
d.ellipse((48, 40, 80, 104), fill=255); d.ellipse((50, 22, 78, 48), fill=255)
d.polygon([(60, 52), (8, 84), (30, 108)], fill=130); d.polygon([(68, 52), (120, 84), (98, 108)], fill=130)
for s in (-1, 1):
    for yy in (52, 66, 82):
        d.line((64, yy, 64 + s * 40, yy - 14), fill=220, width=5)
a = np.asarray(im.resize((32, 32), Image.LANCZOS)) / 255
tga("fly", np.ones((32, 32, 3)) * C(.02, .025, .02), a)


def icon(name, colour, draw):
    big = Image.new("L", (256, 256), 0)
    draw(ImageDraw.Draw(big))
    k = np.asarray(big.resize((64, 64), Image.LANCZOS)) / 255
    fat = np.asarray(big.filter(ImageFilter.MaxFilter(17)).resize((64, 64), Image.LANCZOS)) / 255
    y = np.mgrid[0:64, 0:64][0]
    tga("icons/iconw_" + name, mix(np.ones((64, 64, 3)) * C(.03, .05, .03), colour, k) * (1.15 - y / 64 * .4)[..., None], np.clip(fat, 0, 1))


def p_staff(d):
    d.line((30, 236, 142, 118), fill=255, width=24)
    d.ellipse((104, 18, 226, 128), fill=255); d.rectangle((132, 108, 200, 154), fill=255)
    d.ellipse((124, 62, 158, 98), fill=0); d.ellipse((174, 62, 208, 98), fill=0)
    for x in (148, 166, 184):
        d.line((x, 130, x, 156), fill=0, width=6)


def p_toad(d):
    d.ellipse((44, 92, 212, 212), fill=255); d.ellipse((58, 52, 116, 112), fill=255); d.ellipse((140, 52, 198, 112), fill=255)
    d.ellipse((76, 68, 100, 94), fill=0); d.ellipse((156, 68, 180, 94), fill=0)
    d.arc((76, 110, 180, 178), 15, 165, fill=0, width=9)
    d.ellipse((14, 176, 92, 226), fill=255); d.ellipse((164, 176, 242, 226), fill=255)


def p_flies(d):
    d.rounded_rectangle((62, 76, 194, 236), 30, outline=255, width=14); d.rectangle((84, 34, 172, 66), fill=255)
    for x, y in ((104, 118), (152, 142), (112, 178), (156, 196)):
        d.ellipse((x - 13, y - 9, x + 13, y + 9), fill=255); d.line((x - 18, y - 16, x + 18, y - 16), fill=255, width=6)


icon("bonestaff", C(.95, .92, .72), p_staff)
icon("toadhex", C(.55, 1, .30), p_toad)
icon("flyjar", C(.75, .95, .55), p_flies)


# ------------------------------------------------------------ models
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
    os.makedirs(os.path.join(OUT, "models/gravemoon"), exist_ok=True)
    with open(os.path.join(OUT, "models/gravemoon", name + ".md3"), "wb") as f:
        f.write(struct.pack("<4si64s9i", b"IDP3", 15, name.encode(), 0, 1, len(tags), len(surfaces), 0, 108, o, o + len(tag), o + len(tag) + len(body)) + info + tag + body)


def toad(s=1.0, at=(0, 0, 0)):
    """It sits on z = 0 and looks along x"""
    skin = [blob((0, 0, 7), (12, 9.5, 7)), blob((8, 0, 9), (7.5, 8.5, 5.5))]
    for y in (-1, 1):
        skin += [blob((9, 5 * y, 14), (3.4, 3.2, 3.4), 10), blob((-6, 9 * y, 5), (8, 4, 5), 10), blob((2, 11.5 * y, 1.4), (7, 3, 1.4), 8),
                 rod((7, 7 * y, 6), (10, 10 * y, .5), 2.2, 1.6, 6), blob((12, 10.5 * y, .9), (3.6, 2.8, .9), 8)]
    eyes = [blob((11, 6 * y, 14.6), (1.9, 1.9, 2.2), 8) for y in (-1, 1)]
    pupils = [blob((12.6, 6.4 * y, 14.7), (.6, 1.3, .7), 6) for y in (-1, 1)]
    belly = [blob((10.5, 0, 6), (5.2, 6.8, 3.6))]
    f = lambda ms: [move((m[0] * s,) + m[1:], at) for m in ms]
    return [("gravemoon/toad", join(*f(skin[:7]))), ("gravemoon/toad", join(*f(skin[7:]))),        # (999 points at most in one part)
            ("gravemoon/bone", join(*f(belly))), ("gravemoon/toadEye", join(*f(eyes))), ("gravemoon/black", join(*f(pupils)))]


def skull(at, s):
    at = np.array(at, float)
    p = lambda x, y, z: at + np.array((x, y, z)) * s
    r = lambda *v: np.array(v) * s
    bone = [blob(p(0, 0, 1), r(4.6, 3.7, 3.9)), blob(p(2.6, 0, -1.6), r(2.4, 2.5, 2.4), 10), blob(p(2.2, 0, -4.2), r(2.4, 2.2, .9), 10)]
    bone += [rod(p(4.3, y, -3), p(4.4, y, -4.2), .28 * s, .22 * s, 5) for y in (-1.2, -.6, 0, .6, 1.2)]
    eyes = [blob(p(3.75, 1.55 * y, .5), r(1.0, 1.05, 1.05), 8) for y in (-1, 1)]
    return bone, eyes


bone, eyes = skull((25, 0, 2.5), 1.0)
claws = [rod((16, 3.2 * np.cos(w), 1 + 3.2 * np.sin(w)), (23, 4.8 * np.cos(w), 2 + 4.8 * np.sin(w)), .9, .25, 6) for w in np.arange(5) * 2 * np.pi / 5 + .3]
stick = [rod((-14, 0, -1.6), (-4, .5, -.6), 1.0, 1.3), rod((-4, .5, -.6), (7, -.4, -.4), 1.3, 1.1), rod((7, -.4, -.4), (17, 0, 1), 1.1, 1.7), blob((-4, .5, -.6), (1.9, 1.7, 1.7), 8), blob((7, -.4, -.4), (1.8, 1.6, 1.6), 8), blob((17, 0, 1), (2.6, 2.9, 2.9), 10)]
FL = [("tag_flash", (30, 0, 2))]
low = lambda m: move((m[0] * .85,) + m[1:], (2, 0, -1.5))                    # so that you can see past it
md3("bonestaff", [("gravemoon/wood", low(join(*stick))), ("gravemoon/bone", low(join(*bone, *claws))), ("gravemoon/glow", low(join(*eyes)))], FL)
bone, eyes = skull((0, 0, 0), 1.5)
md3("skullbolt", [("gravemoon/bone", join(*bone)), ("gravemoon/glow", join(*eyes))])

tube = [rod((-9, 0, -3.5), (-3, 0, -1), 1.6, 2.1), rod((-3, 0, -1), (13, 0, 0), 2.3, 2.7, 12), rod((13, 0, 0), (19, 0, .3), 2.7, 4.6, 12)]
bands = [move((v[:, [2, 0, 1]], n[:, [2, 0, 1]], st, tri), (x, 0, -.4)) for x in (0, 9) for v, n, st, tri in [lathe([(2.9, -.8), (3.3, -.6), (3.3, .6), (2.9, .8)], 12)]]
md3("toadhex", [("gravemoon/wood", join(*tube)), ("gravemoon/iron", join(*bands)), ("gravemoon/goo", blob((19, 0, .3), (.9, 4.0, 4.0)))] + toad(.27, (6, 0, 2.0)), [("tag_flash", (22, 0, .5))])

jar = lathe([(.01, -5), (4.6, -5), (5.2, -4), (5.2, 4), (3.4, 6), (3.4, 7)], 14)
lid = lathe([(3.9, 6.6), (4.1, 7), (4.1, 8.6), (.01, 8.9)], 14)
srng = np.random.default_rng(3)
bugs = [blob(srng.uniform((-3, -3, -4), (3, 3, 4)), (.75, .5, .5), 6) for i in range(16)]
glass = [("gravemoon/fliesIn", join(*bugs)), ("gravemoon/iron", lid), ("gravemoon/glass", jar)]
md3("jar", glass)
cs, sn = np.cos(1.0), np.sin(1.0)                                         # held with the lid forward
tilt = np.array([(cs, 0, -sn), (0, 1, 0), (sn, 0, cs)])
small = lambda m: move((m[0] @ tilt * .55, m[1] @ tilt) + m[2:], (15, 0, .5))
md3("flyjar", [(s, small(m)) for s, m in glass] + [("gravemoon/wood", join(rod((-9, 0, -4), (8, 0, -4), 1.1, 1.3), rod((8, 0, -4), (13, 0, -2.6), 1.3, 2.4)))], [("tag_flash", (17, 0, 1))])
md3("toad", toad())
for name, shader in (("staff", "bone"), ("toad", "toad"), ("flies", "fliesIn")):
    pot = lathe([(.01, -13), (6, -13), (9, -8), (9.5, -2), (7, 4), (5, 6), (6.5, 8)], 12)
    md3("ammo_" + name, [("gravemoon/iron", pot), ("gravemoon/ammo_" + name, blob((0, 0, 6.5), (6, 6, 4.5), 12))])


# ------------------------------------------------------------ sounds
T = lambda sec: np.arange(int(sec * RATE)) / RATE
noise = lambda t, lo, hi: (lambda a: a / np.abs(a).max())(band(rng.normal(size=len(t)), lo, hi))
sweep = lambda f0, f1, d, t: np.sin(2 * np.pi * np.cumsum(f0 + (f1 - f0) * np.clip(t / d, 0, 1)) / RATE)
t = T(.8)
choir = sum(np.sin(2 * np.pi * f * (1 + .006 * np.sin(t * 34 + i)) * t) for i, f in enumerate((220, 262, 311, 440, 523)))
wav("fire_staff", choir * .25 * np.exp(-t * 4) + noise(t, 300, 2600) * np.exp(-t * 11) + sweep(600, 120, .5, t) * np.exp(-t * 6) * .5)
t = T(1.6)
choir = sum(np.sin(2 * np.pi * f * (1 + .008 * np.sin(t * 30 + i)) * t) for i, f in enumerate((147, 175, 208, 294, 349, 415)))
wav("raise", choir * .22 * np.sin(np.clip(t / 1.6, 0, 1) * np.pi) + noise(t, 200, 1400) * np.sin(np.clip(t / 1.6, 0, 1) * np.pi) ** 3 * .5)
t = T(.45)
wav("fire_toad", sweep(180, 760, .14, t) * np.exp(-t * 9) + .6 * sweep(420, 90, .3, t) * np.exp(-t * 7) + noise(t, 400, 2500) * np.exp(-t * 40) * .5)
t = T(.9)
wav("poof", noise(t, 150, 2200) * np.exp(-t * 6) + .7 * sweep(1300, 160, .6, t) * np.exp(-t * 5) * (1 + .6 * np.sin(t * 190)))


def croak(f, n, sec):
    t = T(sec)
    pulse = np.clip(np.sin(2 * np.pi * n * t), 0, 1) ** 2
    return (band(2 * (t * f % 1) - 1, 250, 900) * 1.2 + band(2 * (t * f % 1) - 1, 1100, 1700) * .5) * pulse * np.sin(np.clip(t / sec, 0, 1) * np.pi) ** .5


wav("croak1", croak(118, 34, .42))
wav("croak2", np.concatenate([croak(135, 40, .16), np.zeros(1200), croak(104, 30, .34)]))
t = T(.4)
wav("fire_flies", noise(t, 300, 2000) * np.exp(-((t - .06) / .05) ** 2))
t = T(.9)
wav("glass", noise(t, 2500, 9000) * np.exp(-t * 16) + sum(np.sin(2 * np.pi * f * t) * np.exp(-np.clip(t - s, 0, 9) * 26) * (t > s) * .4 for f, s in zip(rng.uniform(2200, 6500, 14), rng.uniform(0, .35, 14))))
t = T(2.24)
hum = sum((2 * ((np.cumsum(f * (1 + .10 * np.sin(2 * np.pi * r * t / 2.24 * 4 + i))) / RATE) % 1) - 1) * (.6 + .4 * np.sin(2 * np.pi * r * t / 2.24 * 3 + 2 * i)) for i, (f, r) in enumerate(((178, 1), (203, 2), (231, 3), (262, 1), (189, 2))))
k = int(.12 * RATE)
w = np.linspace(0, 1, k)
hum = band(hum, 160, 2600)
wav("buzz", np.concatenate([hum[:k] * np.sqrt(w) + hum[-k:] * np.sqrt(1 - w), hum[k:-k]]), .5, False)


# ------------------------------------------------------------ the swamp
k = clouds(128, 128, 22)
scum = np.clip(clouds(128, 128, 12) * 5 - 2.6, 0, 1)
tga("swamp", mix(mix(C(.02, .05, .03), C(.09, .17, .07), k), C(.26, .36, .08), scum), .72 + .26 * scum)
tga("mud", mix(C(.06, .055, .035), C(.20, .18, .11), clouds(128, 128, 14)))
y, x = np.mgrid[0:128, 0:128].astype(float)
k = np.clip(np.abs(np.sin(x / 128 * 2 * np.pi * 5 + 7 * (clouds(128, 128, 30) - .5))) * 1.5, 0, 1)
tga("bark", mix(C(.05, .045, .045), C(.30, .27, .25), k * (.55 + .45 * clouds(128, 128, 7))))
y, x = np.mgrid[0:128, 0:128].astype(float)
spots = np.zeros((128, 128))
for cx, cy, r in ((22, 20, 13), (80, 14, 9), (104, 58, 14), (54, 62, 11), (18, 92, 10), (74, 104, 14), (118, 112, 8)):
    d = np.hypot((x - cx + 64) % 128 - 64, (y - cy + 64) % 128 - 64)
    spots = np.maximum(spots, np.clip((r - d) / 2.5, 0, 1))
tga("shroom", mix(mix(C(.22, .05, .30), C(.46, .14, .55), clouds(128, 128, 20)), C(.65, 1, .55), spots))
tga("shroomglow", spots[..., None] * C(.45, .9, .35))


# ------------------------------------------------------------ the Strangleroot
def p_root(d):
    for pts in (((60, 246), (74, 170), (52, 110), (84, 52), (70, 14)), ((128, 246), (118, 176), (142, 116), (112, 66), (130, 20)), ((196, 246), (180, 180), (204, 124), (176, 70), (196, 30))):
        d.line(pts, fill=255, width=22, joint="curve")
        for (x1, y1), (x2, y2) in zip(pts, pts[1:]):
            x, y = (x1 + x2) / 2, (y1 + y2) / 2
            d.polygon([(x, y - 14), (x + 32, y - 6), (x, y + 10)], fill=255)


icon("strangleroot", C(1, .42, .16), p_root)


def tentacle(points, r1, r2, thorns, sides=6):
    """A bent root through the points, with thorns"""
    out = []
    n = len(points) - 1
    for i in range(n):
        a, b = r1 + (r2 - r1) * i / n, r1 + (r2 - r1) * (i + 1) / n
        out.append(rod(points[i], points[i + 1], a, b, sides))
    for i in range(thorns):
        k = (i + .5) / thorns * n
        j = int(k)
        p = np.array(points[j]) + (np.array(points[j + 1]) - np.array(points[j])) * (k - j)
        w = i * 2.4
        q = np.array((np.cos(w), np.sin(w), .5))
        out.append(rod(p, p + q * (2.5 + r1 * .9) * (1 - .5 * k / n), .9, .1, 4))
    return out


# it stands on z = 0 (and goes a bit below) and bends towards x
md3("root", [("gravemoon/bark", join(*tentacle([(-4, 0, -8), (-6, 1, 10), (-3, -2, 24), (4, 1, 36), (12, 3, 42), (18, 0, 40)], 4.6, .8, 9)))])
seed = blob((0, 0, 0), (4.6, 3.2, 3.2), 10)
spikes = [rod(np.array(d) * 2, np.array(d) * 5.5, 1.0, .1, 4) for d in ((0, 1, 0), (0, -1, 0), (0, 0, 1), (0, 0, -1), (-1, 0, 0), (.6, .6, .6), (.6, -.6, -.6))]
md3("seed", [("gravemoon/ember", seed), ("gravemoon/bark", join(*spikes))])
arm = tentacle([(-13, 0, -3.5), (-4, .8, -2.6), (5, -.6, -1.8), (13, 0, -1)], 1.9, 2.9, 5, 8)
for i in range(4):                                                      # fingers round the seed
    w = i * np.pi / 2 + .5
    c, s = np.cos(w), np.sin(w)
    arm += tentacle([(12, 1.5 * c, -1 + 1.5 * s), (16, 4.4 * c, -.6 + 4.4 * s), (21, 4.4 * c, -.4 + 4.4 * s), (24.5, 2.0 * c, -.4 + 2.0 * s)], 1.2, .3, 2, 5)
md3("strangleroot", [("gravemoon/bark", join(*arm)), ("gravemoon/ember", blob((18, 0, -.5), (3.6, 2.7, 2.7), 10))], [("tag_flash", (24, 0, 0))])
pot = lathe([(.01, -13), (6, -13), (9, -8), (9.5, -2), (7, 4), (5, 6), (6.5, 8)], 12)
md3("ammo_roots", [("gravemoon/iron", pot), ("gravemoon/ember", blob((0, 0, 7.5), (5, 5, 4.5), 10)), ("gravemoon/bark", join(*tentacle([(4, 0, 5), (7, 1, 12), (4, 0, 17), (0, 1, 19)], 1.3, .3, 3, 5)))])
t = T(.4)
wav("fire_roots", noise(t, 150, 900) * np.exp(-t * 22) + sweep(320, 90, .2, t) * np.exp(-t * 13))
t = T(1.5)
creak = np.sin(2 * np.pi * np.cumsum(70 + 40 * np.sin(t * 5) + 25 * np.sin(t * 23)) / RATE)
crack = sum((t > s) * np.exp(-np.clip(t - s, 0, 9) * 70) * a for s, a in zip(rng.uniform(0, .7, 16), rng.uniform(.3, 1, 16)))
wav("roots", noise(t, 80, 500) * np.exp(-t * 3.5) * .9 + noise(t, 700, 3800) * crack * .8 + np.sign(creak) * np.abs(creak) ** .4 * np.exp(-t * 2) * .22)
t = T(.22)
wav("tug", noise(t, 200, 1500) * np.exp(-t * 26) + sweep(160, 260, .15, t) * np.exp(-t * 16) * .6)
t = T(.5)
wav("snap", noise(t, 500, 5000) * np.exp(-t * 45) + noise(t, 700, 4000) * np.exp(-np.clip(t - .07, 0, 9) * 40) * (t > .07) * .8 + noise(t, 80, 400) * np.exp(-t * 12) * .6)
