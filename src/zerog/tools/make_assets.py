"""Makes the pictures, sounds and models of Zero G. Everything is computed here,
nothing comes from id's files. Results in src/zerog/mod/ are committed.

    python3 src/zerog/tools/make_assets.py          (needs numpy and PIL)
    python3 src/zerog/tools/make_assets.py nosky    all but the sky, which is slow"""
import multiprocessing
import os
import struct
import sys
import wave
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../mod")
rng = np.random.default_rng(9)
RATE = 22050
C = lambda *v: np.array(v, float)
# one colour for each way to fall: the same as bg_gravColor in the game
SIDES = {"cyan": C(.15, .85, 1), "orange": C(1, .45, .1), "green": C(.25, 1, .4), "pink": C(1, .2, .65), "yellow": C(1, .85, .2), "violet": C(.55, .4, 1)}


def clouds(h, w, size, power=1.0):
    """Soft noise that repeats, about `size` = (y, x) pixels per blob, 0-1"""
    fy, fx = np.fft.fftfreq(h)[:, None] * size[0], np.fft.rfftfreq(w)[None, :] * size[1]
    a = np.fft.irfft2(np.fft.rfft2(rng.normal(size=(h, w))) * np.exp(-(fy ** 2 + fx ** 2) * 2 * power), (h, w))
    return (a - a.min()) / (a.max() - a.min())


def tga(path, rgb, alpha=None):
    a = rgb if alpha is None else np.concatenate([rgb, alpha[..., None]], -1)
    a = (np.clip(a, 0, 1) * 255).astype("u1")
    path = os.path.join(OUT, path if "/" in path else "textures/zerog/" + path) + ".tga"
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(struct.pack("<BBBHHBHHHHBB", 0, 0, 2, 0, 0, 0, 0, 0, a.shape[1], a.shape[0], 24 if alpha is None else 32,
                            0 if alpha is None else 8))
        f.write(a[::-1][..., [2, 1, 0] + ([] if alpha is None else [3])].tobytes())


def mix(a, b, k):
    return a + (b - a) * np.asarray(k)[..., None]


def flat(c, h, w):
    return np.broadcast_to(c, (h, w, 3)).copy()


def grid(h, w):
    y, x = np.mgrid[0:h, 0:w].astype(float)
    return y, x


def bevel(h, w, step, width=2):
    """Plates of step = (y, x): light on the upper left edges, dark on the lower right ones"""
    y, x = grid(h, w)
    y, x = y % step[0], x % step[1]
    e = np.zeros((h, w))
    e += (y < width) * .5 + (x < width) * .3 - (y >= step[0] - width) * .5 - (x >= step[1] - width) * .3
    return e



def paint(h, w, draw, blur=0, big=4):
    """0-1, drawn at `big` times the size. draw(d, s): s = pixels per pixel"""
    im = Image.new("L", (w * big, h * big), 0)
    draw(ImageDraw.Draw(im), big)
    im = im.resize((w, h), Image.LANCZOS)
    return np.asarray(im.filter(ImageFilter.GaussianBlur(blur)) if blur else im) / 255


def white(h, w, base=C(.60, .62, .65)):
    """Painted metal, a bit used"""
    g = clouds(h, w, (30, 30)) * .6 + clouds(h, w, (3, 60)) * .25 + clouds(h, w, (2, 2)) * .15
    rgb = flat(base, h, w) * (.86 + .26 * g)[..., None]
    scratch = np.clip(clouds(h, w, (1, 26)) * 4 - 3.05, 0, 1) + np.clip(clouds(h, w, (22, 1)) * 4 - 3.2, 0, 1)
    return mix(rgb, C(.32, .33, .36), np.clip(scratch, 0, 1) * .45)


def dark(h, w, base=C(.115, .125, .15)):
    g = clouds(h, w, (24, 24)) * .6 + clouds(h, w, (2, 40)) * .4
    return flat(base, h, w) * (.75 + .55 * g)[..., None]


def bolts(h, w, step, inset, r=2.6):
    y, x = grid(h, w)
    y, x = y % step[0], x % step[1]
    a = np.zeros((h, w))
    for cy in (inset, step[0] - inset):
        for cx in (inset, step[1] - inset):
            d = np.hypot(y - cy, x - cx)
            a -= np.clip(r + .5 - d, 0, 1) * (.25 + .1 * (y - cy) / r)
    return a


N = 256
Y, X = grid(N, N)

# --------------------------------------------------------------------------
# Walls and floors. 256 pixels = 128 units
# --------------------------------------------------------------------------
tga("e128", flat(C(.5, .5, .5), 128, 128))                                      # only for its size (q3map2)
for name, c in SIDES.items():
    # the floor: big tiles, a thin line and a small arrow head in the corner of every second one
    a = white(N, N) + (bevel(N, N, (128, 128), 2) * .16)[..., None]
    seam = ((Y % 128 < 1.5) | (X % 128 < 1.5))
    a = a * np.where(seam, .45, 1)[..., None]
    a *= (1 + bolts(N, N, (128, 128), 12))[..., None]
    grip = ((X % 128 > 34) & (X % 128 < 94) & (Y % 128 > 34) & (Y % 128 < 94) & ((X // 128 + Y // 128) % 2 == 0))
    a *= np.where(grip & (((X + Y) % 12 < 5)), .80, 1)[..., None]
    mark = paint(N, N, lambda d, s: [d.polygon([(int((ox + px) * s), int((oy + py) * s)) for px, py in ((18, 18), (44, 18), (18, 44))], fill=255) for ox, oy in ((0, 128), (128, 0))])
    band = np.clip(1 - np.abs(np.minimum(X % 128, 128 - X % 128) - 6) / 1.6, 0, 1) * ((X // 128 + Y // 128) % 2 == 1)
    a = mix(a, c * .85, np.clip(mark * .9 + band * .55, 0, 1))
    a = a * (1 - .10 * (1 - c / c.max()))                                       # (the paint takes a bit of the colour)
    tga("floor_" + name, a)
    # the curves
    a = white(N, N) * .93
    a += (np.where(Y % 64 < 2, -.25, 0) + np.where((Y % 64 >= 2) & (Y % 64 < 4), .10, 0))[..., None]
    a = mix(a, c * .8, ((X < 7) | (X > N - 8)) * .8)
    a = a * (1 - .10 * (1 - c / c.max()))
    tga("curve_" + name, a)
    # chevrons, the top is where they point
    a = dark(N, N) + (bevel(N, N, (256, 256), 3) * .2)[..., None]
    tga("chev_" + name, a)
    chev = lambda d, s: [d.polygon([(int(px * s), int((py + k * 85.33) * s)) for px, py in ((40, 60), (128, 12), (216, 60), (216, 84), (128, 36), (40, 84))], fill=255) for k in (-1, 0, 1, 2, 3)]
    k = np.clip(paint(N, N, chev) + .75 * paint(N, N, chev, 9), 0, 1)
    side = np.clip(1 - np.abs(np.minimum(X, N - 1 - X) - 14) / 3, 0, 1) * .8
    tga("chevglow_" + name, c * k[..., None])
    tga("chevside_" + name, c * side[..., None])
    # lines of light
    g = np.exp(-((np.arange(32) - 15.5) / 11) ** 2)
    tga("line_" + name, np.clip(mix(flat(c, 32, 32), C(1, 1, 1), np.broadcast_to(g[:, None] * .55, (32, 32))), 0, 1))
PADS = dict(SIDES, white=C(.8, .95, 1))
for name, c in PADS.items():
    r = np.hypot(X - 127.5, Y - 127.5)
    a = dark(N, N) + (np.exp(-((r - 104) / 4) ** 2) * .22)[..., None]
    tga("pad_" + name, a)
    arrow = lambda d, s: [d.polygon([(int(px * s), int((py + k) * s)) for px, py in ((74, 118), (128, 64), (182, 118), (182, 146), (128, 92), (74, 146))], fill=255) for k in (0, 52)]
    k = np.clip(paint(N, N, arrow) + .7 * paint(N, N, arrow, 8), 0, 1) + np.exp(-((r - 98) / 3) ** 2) + .5 * np.exp(-((r - 98) / 14) ** 2)
    tga("padglow_" + name, c * np.clip(k, 0, 1)[..., None])


def hatch_lines(a, width=32):
    return mix(a, C(.95, .62, .05), ((X + Y) % (2 * width) < width) * 1.0)


a = white(N, N, C(.66, .68, .71)) + (bevel(N, N, (128, 256), 3) * .15)[..., None]
a *= (1 + bolts(N, N, (128, 256), 10))[..., None]
vent = (X > 150) & (X < 236) & (Y % 128 > 36) & (Y % 128 < 92) & (Y < 128)
a = np.where((vent & (Y % 10 < 6))[..., None], .13, a)
a = np.where((vent & (Y % 10 >= 6))[..., None], a * .8, a)
tga("wall", a)
a = mix(white(N, N, C(.40, .42, .46)), C(.2, .22, .26), np.clip(clouds(N, N, (50, 50)) * 2 - 1.1, 0, .5)) + (bevel(N, N, (64, 128), 2) * .16)[..., None]
tga("panel", a * (1 + bolts(N, N, (64, 128), 9, 2))[..., None])
a = dark(N, N, C(.24, .26, .30)) + (bevel(N, N, (64, 64), 2) * .13)[..., None]
tga("ceil", a)
a = dark(N, N, C(.19, .205, .235)) + (np.where(X % 64 < 2, -.07, 0) + np.where(X % 64 > 61, .05, 0))[..., None]
tga("frame", a)
a = dark(N, N, C(.27, .29, .33)) + (bevel(N, N, (128, 128), 4) * .2)[..., None]
cross = np.minimum(np.abs(X % 128 - Y % 128), np.abs(X % 128 + Y % 128 - 128))
a += (np.exp(-(cross / 5) ** 2) * .09)[..., None]
tga("cover", a)
a = white(N, N, C(.50, .53, .58)) + (bevel(N, N, (128, 128), 3) * .15)[..., None]
a = np.where(((Y % 128 < 2) | (X % 128 < 2))[..., None], a * .5, a)
tga("shaft", a * (1 + bolts(N, N, (128, 128), 12))[..., None])
# the outside: plates of all sizes, burnt a bit
a = white(512, 512, C(.42, .44, .48))
y5, x5 = grid(512, 512)
e = np.zeros((512, 512))
for step, k in (((128, 256), .18), ((64, 64), .07)):
    e += bevel(512, 512, step, 2) * k
some = np.repeat(np.repeat(rng.random((8, 8)), 64, 0), 64, 1)
a = (a + e[..., None]) * (.72 + .45 * some)[..., None]
a = mix(a, C(.10, .10, .115), np.clip(clouds(512, 512, (60, 20)) * 2 - 1.3, 0, .4))
tga("hull", a)
tga("hatch", hatch_lines(dark(N, N, C(.09, .09, .10))) * (.75 + .25 * clouds(N, N, (9, 9)))[..., None])
a = flat(C(.02, .045, .13), N, N) * (.7 + .8 * clouds(N, N, (60, 60)))[..., None]
a += (((X % 64 < 2) | (Y % 32 < 1.5)) * .22)[..., None] * C(.7, .8, 1)
tga("solar", a)
a = dark(N, N, C(.55, .56, .58)) * np.where(X % 16 < 8, .55, 1.1)[..., None]
tga("radiator", a)
a = flat(C(.20, .21, .24), N, N) * (.45 + .75 * np.sin(np.pi * ((Y % 32) / 32)))[..., None]
tga("pipe", a)
tga("lamp", np.clip(flat(C(.92, .97, 1), 32, 32), 0, 1))
tga("lampwhite", flat(C(1, 1, 1), 32, 32))
# glass: a shine, some dirt in the corners
g = np.clip(1 - np.abs((X + Y * .6) % 256 - 128) / 46, 0, 1) * .05 + np.clip(1 - np.abs((X + Y * .6 + 74) % 256 - 128) / 9, 0, 1) * .06
g += clouds(N, N, (40, 40)) * .035
tga("glass", C(.75, .92, 1) * g[..., None])
arrow = lambda d, s: [d.polygon([(int(px * s), int((py + k) * s)) for px, py in ((44, 104), (128, 20), (212, 104), (212, 146), (128, 62), (44, 146))], fill=255) for k in (0, 84)]
tga("gravarrow", flat(C(1, 1, 1), N, N) * np.clip(paint(N, N, arrow) + .7 * paint(N, N, arrow, 9), 0, 1)[..., None])

# --------------------------------------------------------------------------
# Effects
# --------------------------------------------------------------------------
y, x = grid(128, 128)
r = np.hypot(x - 63.5, y - 63.5) / 63.5
tga("glow", flat(C(1, 1, 1), 128, 128) * (np.clip(1 - r, 0, 1) ** 2.2)[..., None])
tga("spark", flat(C(1, 1, 1), 128, 128) * np.clip(np.exp(-(r / .16) ** 2) + .45 * np.clip(1 - r, 0, 1) ** 3, 0, 1)[..., None])
b = np.abs(np.linspace(-1, 1, 64))[:, None]
tga("beam", np.broadcast_to((np.exp(-(b / .18) ** 2) + .4 * np.clip(1 - b, 0, 1) ** 2)[..., None], (64, 64, 3)) * (.7 + .3 * clouds(64, 64, (64, 6)))[..., None])
a = clouds(N, N, (14, 60))
tga("swirl", flat(C(1, 1, 1), N, N) * (np.clip(a * 2.6 - 1.2, 0, 1) ** 1.5)[..., None])
tga("heart", flat(C(1, 1, 1), N, N) * (.35 + .65 * np.clip(clouds(N, N, (22, 22)) * 2.4 - .8, 0, 1))[..., None])
tga("shell", flat(C(1, 1, 1), 128, 128) * (np.clip(1 - np.abs((y + np.abs(x - 64)) % 32 - 16) / 6, 0, 1))[..., None])

# --------------------------------------------------------------------------
# The sky. Rows of the six pictures as in the engine
# --------------------------------------------------------------------------


def noise3(p, seed, octaves=5, f=1.6):
    """Soft noise in space, for points p (..., 3)"""
    st = np.random.default_rng(seed)
    out, amp, total = np.zeros(p.shape[:-1]), 1.0, 0
    for _ in range(octaves):
        g = st.random((16, 16, 16))
        q = p * f + 50
        i = np.floor(q).astype(int)
        w = q - i
        w = w * w * (3 - 2 * w)
        v = 0
        for a in (0, 1):
            for b in (0, 1):
                for c in (0, 1):
                    k = (w[..., 0] if a else 1 - w[..., 0]) * (w[..., 1] if b else 1 - w[..., 1]) * (w[..., 2] if c else 1 - w[..., 2])
                    v = v + k * g[(i[..., 0] + a) % 16, (i[..., 1] + b) % 16, (i[..., 2] + c) % 16]
        out += v * amp
        total += amp
        amp *= .5
        f *= 2.03
    return out / total


S_ = 1024
AX = {"rt": (3, -1, 2), "lf": (-3, 1, 2), "bk": (1, 3, 2), "ft": (-1, -3, 2), "up": (-2, -1, 3), "dn": (2, -1, -3)}
unit = lambda v: v / np.linalg.norm(v, axis=-1, keepdims=True)
PLANET, SIZE = unit(C(.12, 1, -.10)), np.radians(33)                            # beyond the +Y side: the window of the shaft
SUN = unit(C(-.75, -.35, .55))
star = np.random.default_rng(4)
stars = unit(star.normal(size=(5200, 3)))
power = star.random(5200) ** 7 * 1.0 + .10
tint = C(1, 1, 1) + (star.random((5200, 1)) - .5) * C(.5, .05, -.5)


def sky(face):
    ax = AX[face]
    v, u = np.mgrid[0:S_, 0:S_]
    b = [2 * (u + .5) / S_ - 1, 1 - 2 * (v + .5) / S_, np.ones((S_, S_))]
    dirs = unit(np.stack([b[abs(k) - 1] * np.sign(k) for k in ax], -1))
    # clouds of gas along a slanted band
    band = np.exp(-(np.abs(dirs @ unit(C(.35, .25, 1))) / .38) ** 2)
    n1, n2, n3 = noise3(dirs, 1), noise3(dirs, 2, 6, 2.2), noise3(dirs, 3, 5, 1.2)
    gas = np.clip(n1 * 2.4 - .85, 0, 1) * (.12 + .88 * band)
    rgb = flat(C(.004, .006, .014), S_, S_)
    rgb += (gas * np.clip(n3 * 2.6 - .8, 0, 1))[..., None] * C(.30, .05, .38) * 1.1 + (gas * np.clip(1.7 - n3 * 2.6, 0, 1))[..., None] * C(.02, .20, .34)
    rgb += (np.clip(n2 * 3.4 - 1.95, 0, 1) * band)[..., None] * C(.55, .26, .16) * .75
    rgb *= (1 - .75 * np.clip(n2 * 3 - 1.5, 0, 1) * np.clip(1.1 - n1 * 1.4, 0, 1))[..., None]       # dust in front
    # stars
    k = np.zeros((S_, S_, 3))
    local = np.stack([stars[:, abs(a) - 1] * np.sign(a) for a in ax], -1)
    M = np.zeros((3, 3))
    for d, a in enumerate(ax):
        M[d, abs(a) - 1] = np.sign(a)
    # dirs[abs(a)-1] = b[..] * sign: b = the picture. Find b for each star
    bb = np.zeros((len(stars), 3))
    for d, a in enumerate(ax):
        bb[:, abs(a) - 1] = stars[:, d] * np.sign(a)
    front = bb[:, 2] > .3
    px, py = (bb[front, 0] / bb[front, 2] + 1) / 2 * S_, (1 - bb[front, 1] / bb[front, 2]) / 2 * S_
    for cx, cy, p, t in zip(px, py, power[front], tint[front]):
        if not (-6 < cx < S_ + 6 and -6 < cy < S_ + 6):
            continue
        rr = 2 + int(9 * p)
        x0, x1, y0, y1 = max(0, int(cx) - rr), min(S_, int(cx) + rr + 1), max(0, int(cy) - rr), min(S_, int(cy) + rr + 1)
        if x0 >= x1 or y0 >= y1:
            continue
        yy, xx = np.mgrid[y0:y1, x0:x1] + .5
        d = np.hypot(xx - cx, yy - cy)
        k[y0:y1, x0:x1] += (np.exp(-(d / (.75 + .8 * p)) ** 2) * min(1, .35 + 2 * p) + (p > .45) * .25 * np.exp(-d / 3))[..., None] * t
    rgb += k * (1 - .5 * gas[..., None])
    # the sun
    c = np.clip(dirs @ SUN, -1, 1)
    w = np.arccos(c)
    rgb += np.exp(-(w / .035) ** 2)[..., None] * 1.5 + (np.exp(-w / .10) * .55)[..., None] * C(1, .86, .62) + (np.exp(-w / .45) * .10)[..., None] * C(1, .75, .5)
    # the planet: bands of storm, a thin blue sky round it, and night on one side
    c = dirs @ PLANET
    disc = 1 / np.tan(SIZE)
    dist = 1 / np.sin(SIZE)                                                     # its middle, in its own sizes
    q = c * dist
    h = q ** 2 - dist ** 2 + 1
    hit = (h > 0) & (c > 0)
    p = dirs * (q - np.sqrt(np.maximum(h, 0)))[..., None] - PLANET * dist
    pole = unit(C(.45, .2, 1))
    lat = p @ pole
    wob = noise3(p, 5, 5, 1.5)
    bands = .5 + .5 * np.sin(lat * 17 + wob * 7)
    col = mix(mix(flat(C(.55, .27, .13), S_, S_), C(.90, .68, .42), bands), C(.95, .90, .80), np.clip(noise3(p, 6, 6, 3) * 3 - 1.75, 0, 1))
    spot = np.exp(-((lat + .28) / .10) ** 2 - (np.linalg.norm(p - unit(C(.30, -.88, -.42)), axis=-1) / .34) ** 2)
    col = mix(col, C(.78, .22, .10), np.clip(spot * 1.5, 0, 1))
    day = np.clip((p @ SUN) * 1.5 + .22, .015, 1)
    rim = np.clip(1 + (p * dirs).sum(-1), 0, 1)
    ground = col * day[..., None] + (rim ** 3 * np.clip(day * 1.6, 0, 1))[..., None] * C(.35, .55, .9)
    edge = np.clip(np.sqrt(np.maximum(h, 0)) * 60, 0, 1) * hit
    rgb = mix(rgb, ground, edge)
    out_ = np.arccos(np.clip(c, -1, 1)) - SIZE
    lit = np.clip((unit(dirs - PLANET * c[..., None]) @ SUN) * .7 + .55, 0, 1)
    rgb += (np.exp(-np.maximum(out_, 0) / .022) * (out_ > 0) * lit * .55)[..., None] * C(.4, .65, 1)
    # and a ring round it
    tt = -(PLANET * dist @ -pole) / np.where(np.abs(dirs @ pole) < 1e-4, 1e-4, dirs @ pole)
    pr = dirs * tt[..., None] - PLANET * dist
    rr = np.linalg.norm(pr, axis=-1)
    inring = (rr > 1.35) & (rr < 2.05) & (tt > 0) & ~(hit & (tt > q))
    grain = .5 + .5 * np.sin(rr * 95) * np.sin(rr * 41 + 1)
    gap = np.clip(np.abs(rr - 1.78) / .03, 0, 1)
    shade = np.where((pr @ SUN < 0) & (np.linalg.norm(pr - (pr @ SUN)[..., None] * SUN, axis=-1) < 1), .06, 1)
    rgb = mix(rgb, C(.86, .76, .62), inring * (.18 + .5 * grain) * gap * shade)
    path = os.path.join(OUT, "env/zerog_%s.jpg" % face)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    Image.fromarray((np.clip(rgb, 0, 1) * 255).astype("u1")).save(path, quality=90, subsampling=0)


if "nosky" not in sys.argv:
    with multiprocessing.get_context("fork").Pool(6) as pool:
        pool.map(sky, AX)

# --------------------------------------------------------------------------
# Icons
# --------------------------------------------------------------------------


def icon(name, colour, paint):
    big = Image.new("L", (256, 256), 0)
    paint(ImageDraw.Draw(big))
    k = np.asarray(big.resize((64, 64), Image.LANCZOS)) / 255
    fat = np.asarray(big.filter(ImageFilter.MaxFilter(17)).resize((64, 64), Image.LANCZOS)) / 255
    y, _ = grid(64, 64)
    tga("icons/iconw_" + name, mix(flat(C(.03, .03, .06), 64, 64), colour, k) * (1.15 - y / 64 * .4)[..., None], np.clip(fat, 0, 1))


def p_flip(d):
    d.polygon([(76, 20), (134, 92), (96, 92), (96, 196), (56, 196), (56, 92), (18, 92)], fill=255)
    d.polygon([(180, 236), (238, 164), (200, 164), (200, 60), (160, 60), (160, 164), (122, 164)], fill=255)


def p_well(d):
    d.ellipse((92, 92, 164, 164), fill=255)
    for k in range(3):
        d.arc((22 + 12 * k, 22 + 12 * k, 234 - 12 * k, 234 - 12 * k), k * 120 + 10, k * 120 + 112, fill=255, width=20)


def p_anchor(d):
    d.ellipse((104, 18, 152, 66), outline=255, width=14)
    d.line((128, 62, 128, 228), fill=255, width=22)
    d.line((84, 92, 172, 92), fill=255, width=18)
    d.arc((34, 60, 222, 236), 10, 170, fill=255, width=22)


icon("flip", C(.25, 1, .85), p_flip)
icon("well", C(.70, .42, 1), p_well)
icon("anchor", C(1, .70, .2), p_anchor)
y, x = grid(64, 64)

# --------------------------------------------------------------------------
# Models
# --------------------------------------------------------------------------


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


def plate(outline, t, scale=24):
    """A flat thing, y = -t..t, outline of (x, z) that is star shaped round 0"""
    v, n, st, tri = [], [], [], []
    k = len(outline)
    for side in (-1, 1):
        b = len(v)
        v.append((0, side * t, 0)); n.append((0, side, 0)); st.append((.5, .5))
        for x, z in outline:
            v.append((x, side * t, z)); n.append((0, side, 0)); st.append((x / scale + .5, z / scale + .5))
        for i in range(k):
            q = (b, b + 1 + i, b + 1 + (i + 1) % k)
            tri.append(q if side > 0 else (q[0], q[2], q[1]))
    for i in range(k):
        (x1, z1), (x2, z2) = outline[i], outline[(i + 1) % k]
        l = max(np.hypot(x2 - x1, z2 - z1), .01)
        b = len(v)
        for x, z, yy in ((x1, z1, -t), (x1, z1, t), (x2, z2, -t), (x2, z2, t)):
            v.append((x, yy, z)); n.append(((z2 - z1) / l, 0, -(x2 - x1) / l)); st.append((x / scale, yy / 8))
        tri += [(b, b + 2, b + 1), (b + 1, b + 2, b + 3)]
    v, n, tri = np.array(v, float), np.array(n, float), np.array(tri)
    # the right way round, whatever the outline was: clockwise from outside
    for i, (a, b, c) in enumerate(tri):
        if np.dot(np.cross(v[b] - v[a], v[c] - v[a]), n[a]) > 0:
            tri[i] = (a, c, b)
    return v, n, np.array(st, float), tri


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
    with open(os.path.join(OUT, "models/zerog", name + ".md3"), "wb") as f:
        f.write(struct.pack("<4si64s9i", b"IDP3", 15, name.encode(), 0, 1, 0, len(surfaces), 0, 108, o, o, o + len(body)) + info + body)


os.makedirs(os.path.join(OUT, "models/zerog"), exist_ok=True)
arc = np.linspace(-np.pi / 2, np.pi / 2, 13)
ball = [(16 * np.cos(w), 16 * np.sin(w)) for w in arc]
ball[0], ball[-1] = (.01, -16), (.01, 16)
m = lathe(ball, 24)
md3("ball", [("zerog/heart", (m[0], m[0] / 16, m[2] * [2, 1], m[3]))])
md3("ring", [("zerog/ring", lathe([(15.4, -.45), (16.2, -.45), (16.2, .45), (15.4, .45), (15.4, -.45)], 36))])
for name in ("flip", "well", "anchor"):
    md3("cell_" + name, [("zerog/cellMetal", join(lathe([(0, -14), (9, -14), (9, -9), (6, -8)], 8), lathe([(6, 7), (9, 8), (9, 12), (4, 14), (0, 14)], 8))),
                         ("zerog/cell_" + name, lathe([(6.5, -8), (6.5, 7)], 8))])

# --------------------------------------------------------------------------
# Sounds
# --------------------------------------------------------------------------


def save(name, a, level):
    a = a / np.abs(a).max() * level
    with wave.open(os.path.join(OUT, "sound/zerog", name + ".wav"), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes((a * 32767).astype("<i2").tobytes())


def noise(n, low, high):
    f = np.fft.rfft(rng.normal(size=n))
    hz = np.fft.rfftfreq(n, 1 / RATE)
    a = np.fft.irfft(f / (1 + (low / np.maximum(hz, 1)) ** 4) / (1 + (hz / high) ** 4), n)
    return a / np.abs(a).max()


def loop(a, fade=.12):
    k = int(fade * RATE)
    w = np.linspace(0, 1, k)
    return np.concatenate([a[:k] * np.sqrt(w) + a[-k:] * np.sqrt(1 - w), a[k:-k]])


def T(sec):
    return np.arange(int(sec * RATE)) / RATE


sin = lambda hz, t: np.sin(2 * np.pi * hz * t)
sweep = lambda f0, f1, d, t: np.sin(2 * np.pi * np.cumsum(f0 + (f1 - f0) * np.clip(t / d, 0, 1)) / RATE)
ring = lambda t, parts: sum(sin(hz, t) * np.exp(-t * d) * a for hz, d, a in parts)

os.makedirs(os.path.join(OUT, "sound/zerog"), exist_ok=True)
t = T(.5)
save("fire_flip", (sweep(300, 1500, .16, t) + .6 * sweep(1500, 260, .3, t)) * np.exp(-t * 9) + noise(len(t), 1500, 8000) * np.exp(-t * 45) * .6, .8)
save("fire_well", sweep(120, 45, .3, t) * np.exp(-t * 7) * 1.2 + sweep(700, 90, .22, t) * np.exp(-t * 12) * .6 + noise(len(t), 200, 1800) * np.exp(-t * 28) * .5, .85)
t = T(.9)
save("fire_anchor", noise(len(t), 60, 3500) * np.exp(-t * 18) * 1.2 + ring(t, ((98, 5, 1), (147, 6, .6), (620, 14, .5), (931, 18, .4))), .9)
save("flip", sweep(180, 900, .5, t) * np.exp(-t * 4) * .7 + sweep(1800, 300, .5, t) * np.exp(-t * 5) * .4 + noise(len(t), 400, 3000) * np.exp(-t * 9) * .4, .75)
save("anchor", ring(t, ((311, 5, .9), (466, 6, .7), (743, 8, .6), (1187, 11, .4), (77, 4, 1))) + noise(len(t), 300, 5000) * np.exp(-t * 30), .85)
t = T(1.0)      # the well opens
save("open", sweep(900, 38, .8, t) * np.clip(t * 9, 0, 1) * np.clip((1 - t) * 4, 0, 1) + noise(len(t), 100, 2500) * (t ** 2) * np.clip((1 - t) * 8, 0, 1) * .8, .8)
t = T(1.74)
save("well", loop(sin(46, t) * (.8 + .3 * sin(6.9, t)) + sin(69.5, t) * .5 + noise(len(t), 150, 900) * (.35 + .25 * sin(6.9, t)), .24), .65)
t = T(1.8)
save("burst", noise(len(t), 40, 5000) * np.exp(-t * 6) * 1.4 + sweep(160, 28, .7, t) * np.exp(-t * 2.4) * 1.2 + sweep(2400, 200, .5, t) * np.exp(-t * 8) * .35, .95)
t = T(.42)      # your view turns over
save("roll", noise(len(t), 250, 1600) * np.sin(np.pi * t / .42) ** 2, .3)
t = T(1.4)      # the reactor: something heavy starts to turn
save("warn", sum(np.where((t > k * .34) & (t < k * .34 + .22), sin(440 if k % 2 else 587, t) * .6 + sin(881 if k % 2 else 1175, t) * .25, 0) for k in range(4)) + sweep(40, 160, 1.4, t) * t * .6, .8)
t = T(2.2)
save("turn", sweep(28, 95, 1.6, t) * np.sin(np.pi * t / 2.2) + noise(len(t), 60, 700) * np.sin(np.pi * t / 2.2) ** 2 * .8 + ring(t, ((131, 2, .4), (196, 2.5, .3))), .85)
t = T(.3)
save("adrift", sin(988, t) * np.exp(-t * 14) + sin(494, t) * np.exp(-t * 10) * .5, .6)
