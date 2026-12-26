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

# --------------------------------------------------------------------------
# The guns: slag MIRV and magnet gun (new things go at the end, so that what's above
# keeps getting the same random numbers)
# --------------------------------------------------------------------------


def tga32(path, rgb, alpha):
    a = (np.clip(np.concatenate([rgb, alpha[..., None]], -1), 0, 1) * 255).astype("u1")
    path = os.path.join(OUT, path)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(struct.pack("<BBBHHBHHHHBB", 0, 0, 2, 0, 0, 0, 0, 0, a.shape[1], a.shape[0], 32, 8))
        f.write(a[::-1][..., [2, 1, 0, 3]].tobytes())


y, x = (np.mgrid[0:128, 0:128] - 63.5) / 63.5
rad, ang = np.hypot(x, y), np.arctan2(y, x)
# a hot blob, black all round
tga("glob", hot(np.clip(1.15 - rad * 1.25, 0, 1) ** 1.3) * np.clip(4 - rad * 4.4, 0, 1)[..., None])
# a puddle: wavy edge. The hot part, and the crust below it
edge = .80 + .05 * np.sin(3 * ang + 1) + .035 * np.sin(5 * ang + 2) + .02 * np.sin(11 * ang)
inside = np.clip((edge - rad) * 9, 0, 1)
skin = 1 - np.abs(clouds(128, 128, (16, 16)) * 2 - 1) * 1.6
tga("puddle", hot(np.clip(skin * .75 + .28 - rad * .25, 0, 1)) * (inside ** 1.5)[..., None])
tga32("textures/slagworks/crust.tga", mix(np.broadcast_to(C(.05, .045, .045), (128, 128, 3)), C(.23, .17, .14), clouds(128, 128, (5, 5))),
      np.clip((edge + .06 - rad) * 12, 0, 1) * .95)
# blue sparks along x (repeats), and a ring of them
y, x = np.mgrid[0:64, 0:256].astype(float)
arc = np.zeros((64, 256))
for a1, a2, p1, p2, w in ((9, 5, 0, 1, 1.5), (7, 9, 2, 4, 1.1), (12, 3, 4, 2, .8)):
    line = 31.5 + a1 * np.sin(2 * np.pi * x / 256 * 2 + p1) + a2 * np.sin(2 * np.pi * x / 256 * 5 + p2) + 2.5 * np.sin(2 * np.pi * x / 256 * 13 + p1)
    arc += w * (np.exp(-((y - line) / 1.6) ** 2) + .35 * np.exp(-np.abs(y - line) / 5))
blue = lambda k: np.stack([k ** 2 * .75, k * .55 + k ** 3 * .4, np.clip(k * 1.3, 0, 1)], -1)
tga("arc", blue(np.clip(arc * np.clip((32 - np.abs(y - 31.5)) / 8, 0, 1), 0, 1)))
y, x = (np.mgrid[0:128, 0:128] - 63.5) / 63.5
wob = .62 + .06 * np.sin(5 * ang) + .04 * np.sin(9 * ang + 1)
tga("magnetglow", blue(np.clip(np.exp(-((rad - wob) / .05) ** 2) + .45 * np.clip(1 - rad, 0, 1) ** 1.5, 0, 1) * np.clip(5 - rad * 5, 0, 1)))
tga("steel", mix(np.broadcast_to(C(.30, .32, .36), (64, 64, 3)), C(.62, .66, .72), clouds(64, 64, (1, 12))))

# icons: a drop, and a horseshoe magnet
y, x = (np.mgrid[0:64, 0:64] - 31.5) / 31.5
r = np.hypot(x, y - .25)
drop = np.maximum(.55 - r, np.where(y < .25, .5 * (y + .95) / 1.2 * .95 - np.abs(x), -1))
edge = lambda d: np.clip(d * 18 + .5, 0, 1)
rgb = mix(np.broadcast_to(C(.12, .05, .02), (64, 64, 3)), hot(np.clip(.95 - np.hypot(x + .05, y - .3) * 1.05, 0, 1)), edge(drop - .07))
tga32("icons/iconw_molten.tga", rgb, edge(drop))
r = np.hypot(x, y + .12)
shoe = np.where(y < -.12, np.minimum(.80 - r, r - .30), np.minimum(np.minimum(.80 - np.abs(x), np.abs(x) - .30), .85 - y))
rgb = np.where((y > .5)[..., None], C(.85, .88, .92), C(.80, .10, .07)) * (1.1 - .35 * (x + 1) / 2)[..., None]
tga32("icons/iconw_magnet.tga", mix(np.broadcast_to(C(.06, .06, .09), (64, 64, 3)), rgb, edge(shoe - .07)), edge(shoe))


# the ammo: things turned on a lathe. profile = (radius, height) from bottom to top
def lathe(profile, sides):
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
    return np.array(v, float), np.array(n, float), np.array(st, float), np.array(tri)


def md3(name, surfaces):
    q = lambda a: np.round(a * 255 / (2 * np.pi)).astype(int) & 255
    body = b""
    for i, (shader, (v, n, st, tri)) in enumerate(surfaces):
        xyz = np.zeros(len(v), np.dtype([("p", "<i2", 3), ("n", "u1", 2)]))
        xyz["p"] = np.round(v * 64)
        xyz["n"][:, 0] = q(np.arccos(np.clip(n[:, 2], -1, 1)))
        xyz["n"][:, 1] = q(np.arctan2(n[:, 1], n[:, 0]))
        parts = [tri.astype("<i4").tobytes(), struct.pack("<64si", shader.encode(), 0), st.astype("<f4").tobytes(), xyz.tobytes()]
        o = np.cumsum([108] + [len(b) for b in parts])
        body += struct.pack("<4s64s10i", b"IDP3", b"part%d" % i, 0, 1, 1, len(v), len(tri), *map(int, o)) + b"".join(parts)
    a = np.concatenate([s[1][0] for s in surfaces])
    info = struct.pack("<10f16s", *a.min(0), *a.max(0), 0, 0, 0, float(np.linalg.norm(a, axis=1).max()), b"made")
    o = 108 + len(info)
    os.makedirs(os.path.join(OUT, "models/slagworks"), exist_ok=True)
    with open(os.path.join(OUT, "models/slagworks", name + ".md3"), "wb") as f:
        f.write(struct.pack("<4si64s9i", b"IDP3", 15, name.encode(), 0, 1, 0, len(surfaces), 0, 108, o, o, o + len(body)) + info + body)


md3("slag_can", [("slagworks/can", lathe([(0, -14), (9, -14), (10, -13), (10, -6), (8, -5)], 12)),
                 ("slagworks/canHot", lathe([(8, -5), (8, 5)], 12)),
                 ("slagworks/can", lathe([(8, 5), (10, 6), (10, 11), (6, 14), (3, 14), (3, 17), (0, 17)], 12))])
md3("magnet_cell", [("slagworks/cell", lathe([(0, -14), (8, -14), (8, -8), (6, -8)], 6)),
                    ("slagworks/cellHot", lathe([(6, -8), (6, 6)], 6)),
                    ("slagworks/cell", lathe([(6, 6), (8, 6), (8, 12), (3, 12), (3, 15), (0, 15)], 6))])


def loop(x, fade=.12):
    """The end runs into the beginning"""
    k = int(fade * RATE)
    w = np.linspace(0, 1, k)
    head = x[:k] * np.sqrt(w) + x[-k:] * np.sqrt(1 - w)
    return np.concatenate([head, x[k:-k]])


n = int(1.12 * RATE)
t = np.arange(n) / RATE
hum = sum(np.sin(2 * np.pi * hz * t) * a for hz, a in ((50, .5), (100, 1), (150, .4), (300, .35), (600, .2)))
save("magnet", loop(hum * (1 + .3 * np.sin(2 * np.pi * 7 * t)) + noise(n, 2500, 8000) * .3), .5)
n = int(.45 * RATE)
t = np.arange(n) / RATE
sweep = lambda f0, f1, d: np.sin(2 * np.pi * np.cumsum(f0 + (f1 - f0) * np.clip(t / d, 0, 1)) / RATE)
save("grab", (sweep(120, 900, .3) + .4 * sweep(240, 1900, .3)) * np.clip(t * 30, 0, 1) * np.exp(-t * 6)
     + np.sin(2 * np.pi * 1730 * t) * np.exp(-((t - .28) * 40) ** 2) * .5, .7)
save("fling", sweep(700, 60, .25) * np.exp(-t * 8) + noise(n, 300, 5000) * np.exp(-t * 12) * .8, .8)
for i in (1, 2):
    save("sizzle%d" % i, noise(n, 1800, 9000) * np.exp(-t * 9) * (.5 + .5 * clouds(1, n, (1, 60))[0]), .4)


# a flap below a ladle: half a disc, 42 wide. It hangs at x = 0 and reaches the middle at x = 42
w = np.linspace(-np.pi / 2, np.pi / 2, 9)
rim = [(42, -42), (42, 42)] + [(42 - 42 * np.cos(a), 42 * np.sin(a)) for a in w[::-1][1:-1]]        # (flat side in the middle)
v, n, st, tri = [], [], [], []
for z, up in ((0, 1), (-4, -1)):
    b = len(v)
    for px, py in rim:
        v.append((px, py, z)); n.append((0, 0, up)); st.append((px / 48, py / 48))
    for i in range(1, len(rim) - 1):
        tri.append((b, b + i + 1, b + i) if up > 0 else (b, b + i, b + i + 1))
for (x1, y1), (x2, y2) in zip(rim, rim[1:] + rim[:1]):
    b = len(v)
    d = np.array((y2 - y1, x1 - x2)) / np.hypot(x2 - x1, y2 - y1)
    for px, py, z in ((x1, y1, 0), (x1, y1, -4), (x2, y2, 0), (x2, y2, -4)):
        v.append((px, py, z)); n.append((*d, 0)); st.append(((px + py) / 48, z / 48))
    tri += [(b, b + 2, b + 1), (b + 1, b + 2, b + 3)]
md3("flap", [("slagworks/can", (np.array(v, float), np.array(n, float), np.array(st, float), np.array(tri)))])

# burnt skin, and the icon of the smoke launcher: a cloud
tga("crust2", mix(np.broadcast_to(C(.05, .045, .045), (128, 128, 3)), C(.20, .15, .13), clouds(128, 128, (5, 5))))
y, x = (np.mgrid[0:64, 0:64] - 31.5) / 31.5
puff = np.max([rr - np.hypot(x - px, y - py) for px, py, rr in ((-.45, .2, .42), (.0, -.15, .52), (.45, .15, .44), (.0, .3, .42))], axis=0)
rgb = mix(np.broadcast_to(C(.10, .10, .12), (64, 64, 3)), C(.80, .82, .86), edge(puff - .07)) * (1.08 - .3 * (y + 1) / 2)[..., None]
tga32("icons/iconw_smoke.tga", rgb, edge(puff))

# a body below a press: a thud, a wet crunch, and what comes out
n = int(.9 * RATE)
t = np.arange(n) / RATE
wet = noise(n, 250, 2600) * (.35 + .65 * clouds(1, n, (1, 45), 1.5)[0])
save("squish", np.sin(2 * np.pi * (48 * t + 3 * np.exp(-t * 25))) * np.exp(-t * 11) * 1.1
     + noise(n, 900, 7000) * np.exp(-t * 28) * .8 + wet * np.interp(t, [0, .05, .2, .9], [0, 1, .55, 0]), .8)
