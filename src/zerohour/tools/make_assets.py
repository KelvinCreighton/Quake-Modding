"""Makes the pictures, sounds and models of Zero Hour. Everything is computed here,
nothing comes from id's files. Results in src/zerohour/mod/ are committed.

    python3 src/zerohour/tools/make_assets.py          (needs numpy and PIL)"""
import os
import struct
import wave
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../mod")
rng = np.random.default_rng(60)
RATE = 22050
C = lambda *v: np.array(v, float)
CYAN, PINK, AMBER, GREEN = C(.10, .92, 1), C(1, .08, .62), C(1, .55, .08), C(.2, 1, .5)


def clouds(h, w, size, power=1.0):
    """Soft noise that repeats, about `size` = (y, x) pixels per blob, 0-1"""
    fy, fx = np.fft.fftfreq(h)[:, None] * size[0], np.fft.rfftfreq(w)[None, :] * size[1]
    a = np.fft.irfft2(np.fft.rfft2(rng.normal(size=(h, w))) * np.exp(-(fy ** 2 + fx ** 2) * 2 * power), (h, w))
    return (a - a.min()) / (a.max() - a.min())


def tga(path, rgb, alpha=None):
    a = rgb if alpha is None else np.concatenate([rgb, alpha[..., None]], -1)
    a = (np.clip(a, 0, 1) * 255).astype("u1")
    path = os.path.join(OUT, path if "/" in path else "textures/zerohour/" + path) + ".tga"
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


def rivets(h, w, step, inset, r=3):
    y, x = grid(h, w)
    y, x = y % step[0], x % step[1]
    a = np.zeros((h, w))
    for cy in (inset, step[0] - inset):
        for cx in (inset, step[1] - inset):
            d = np.hypot(y - cy, x - cx)
            a += np.clip(r + .5 - d, 0, 1) * (.35 - .13 * (y - cy) - .1 * (x - cx)) - np.clip(1.3 - np.abs(d - r - 1), 0, 1) * .3
    return a


def brass(h, w, dark=.0):
    g = clouds(h, w, (3, 40)) * .5 + clouds(h, w, (1, 14)) * .25 + clouds(h, w, (40, 40)) * .45
    rgb = mix(flat(C(.20, .125, .05), h, w), C(.66, .46, .19), np.clip(g * 1.15 - .2, 0, 1))
    stain = np.clip(clouds(h, w, (18, 18)) * 3 - 1.75, 0, 1)
    return mix(rgb, C(.10, .13, .105), stain * .45) * (1 - dark)


def steel(h, w):
    g = clouds(h, w, (2, 30)) * .45 + clouds(h, w, (28, 28)) * .55
    return mix(flat(C(.055, .06, .075), h, w), C(.20, .21, .245), g)


# --------------------------------------------------------------------------
# Walls and floors
# --------------------------------------------------------------------------
a = brass(256, 256)
tga("brass", a * (1 + bevel(256, 256, (128, 128), 2) + rivets(256, 256, (128, 128), 12))[..., None])
a = brass(256, 256, .25)
y, x = grid(256, 256)
tread = ((x + y) % 32 < 5) & ((x // 32 + y // 32) % 2 == 0) | ((x - y) % 32 < 5) & ((x // 32 + y // 32) % 2 == 1)
tga("gear", a * (1 + tread * .55 + bevel(256, 256, (256, 256), 3))[..., None])
a = steel(256, 256)
tga("steel", a * (1.2 + bevel(256, 256, (128, 64), 2) * 1.2 + rivets(256, 256, (128, 64), 9, 2) * 2)[..., None])
a = steel(128, 128)
y, x = grid(128, 128)
tga("grate", a * (1.5 + bevel(128, 128, (128, 128), 4))[..., None] * np.where((x % 16 < 10) & (y % 32 < 24) & (y % 32 > 3) & (x % 16 > 1), .28, 1)[..., None])
a = steel(256, 256)
tga("floor", mix(a * 1.5, brass(256, 256), np.where(np.minimum((x := grid(256, 256)[1]) % 128, (yy := grid(256, 256)[0]) % 128) < 6, .9, 0))
    * (1 + bevel(256, 256, (64, 64), 1) * .7)[..., None])

# walls: dark plates between brass bands, and in the middle of each a panel of circuits.
# (A second picture has only the light in those)
N = 512
img = Image.new("L", (N, N), 0)
d = ImageDraw.Draw(img)
for i in range(26):
    px, py = 200 + rng.integers(0, 15) * 8, rng.integers(0, 64) * 8
    pts = [(px, py)]
    for k in range(rng.integers(2, 5)):
        n = rng.integers(3, 12) * 8
        dx, dy = [(0, 1), (0, 1), (1, 1), (-1, 1), (0, 1)][rng.integers(0, 5)]
        n = min(n, 40) if dx else n
        if not 196 <= px + dx * n <= 316:
            dx = 0
        px, py = px + dx * n, py + dy * n
        pts.append((px, py))
    for oy in (-N, 0, N):
        q = [(a, b + oy) for a, b in pts]
        d.line(q, fill=255, width=2)
        for a, b in (q[0], q[-1]):
            d.ellipse((a - 4, b - 4, a + 4, b + 4), fill=255)
pad = lambda im, blur: np.asarray(Image.fromarray(np.tile(np.asarray(im), (3, 1))).filter(ImageFilter.GaussianBlur(blur)))[N:2 * N] / 255
soft, line = pad(img, 6), pad(img, .7)
y, x = grid(N, N)
a = np.tile(steel(256, 256), (2, 2, 1)) * (1.35 + bevel(N, N, (128, 128), 2) * 1.1 + rivets(N, N, (128, 128), 11, 3) * 2)[..., None]
panel = (x > 184) & (x < 328)
a = np.where(panel[..., None], steel(N, N) * .55, a)
band = ((x > 172) & (x <= 184)) | ((x >= 328) & (x < 340)) | (y < 14)
a = np.where(band[..., None], brass(N, N) * (.85 + bevel(N, N, (14, 14), 2) * .3)[..., None], a)
line, soft = line * panel * (y >= 14), soft * panel * (y >= 14)
tga("wall", mix(a, C(.02, .04, .05), line * .8))
who = np.clip(clouds(N, N, (130, 60)) * 6 - 2.7, 0, 1)
tga("wall_glow", mix(flat(CYAN, N, N), PINK, who) * np.clip(line * .85 + soft * .55, 0, 1)[..., None])
# the same light everywhere, for what's electric
who = np.clip(clouds(256, 256, (40, 40)) * 6 - 2.7, 0, 1)
k = np.zeros((256, 256))
k[:, 48:208] = (line * .9 + soft * .5)[128:384, 176:336]
tga("circuit_glow", mix(flat(CYAN, 256, 256), PINK, who) * np.clip(k + np.roll(k.T, 77, 0) * .8, 0, 1)[..., None])

# caution, but at night
y, x = grid(128, 128)
stripe = ((x + y) % 64) < 32
rgb = np.where(stripe[..., None], C(.62, .08, .30), C(.05, .05, .06)) * (.6 + .6 * clouds(128, 128, (3, 12)))[..., None]
tga("hazard", rgb)

# neon tubes. Bright in the middle
for name, c in (("cyan", CYAN), ("pink", PINK), ("amber", AMBER)):
    k = clouds(32, 32, (5, 5))
    tga("neon_" + name, np.clip(c * 1.05 + (.30 + .16 * k)[..., None] * (1 - c * .3), 0, 1))
# an axle's skin: rings of light, white, because the game colours it
y, x = grid(128, 128)
k = np.clip(np.abs(((y / 32) % 1) - .5) * -9 + 3.2, 0, 1) * (.75 + .25 * np.sign(np.sin(x / 128 * np.pi * 16)))
tga("axle", np.clip(flat(C(1, 1, 1), 128, 128) * (k + .10)[..., None], 0, 1))
# coil of the mainspring
y, x = grid(64, 64)
tga("spring", hot := mix(brass(64, 64), C(1, .72, .25), np.clip(1 - np.abs(y - 32) / 20, 0, 1) * .8))

# --------------------------------------------------------------------------
# The clock face: glass, 1024 units across, seen from both sides
# --------------------------------------------------------------------------
N = 1024
font = None
for p in ("/usr/share/fonts/truetype/dejavu/DejaVuSerif-Bold.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"):
    if os.path.exists(p):
        font = p
        break
img = Image.new("L", (N, N), 0)
d = ImageDraw.Draw(img)
mid = N / 2
for r, w in ((500, 10), (398, 4), (388, 2), (150, 4)):
    d.ellipse((mid - r, mid - r, mid + r, mid + r), outline=255, width=w)
for i in range(60):
    w = np.pi * 2 * i / 60
    r1, wd = (404, 12) if i % 5 == 0 else (452, 4)
    r1 = 470 if i % 5 == 0 else 478
    d.line([(mid + r1 * np.sin(w), mid - r1 * np.cos(w)), (mid + 494 * np.sin(w), mid - 494 * np.cos(w))], fill=255, width=wd)
f = ImageFont.truetype(font, 74) if font else ImageFont.load_default(74)
for i, t in enumerate(["XII", "I", "II", "III", "IIII", "V", "VI", "VII", "VIII", "IX", "X", "XI"]):
    t_img = Image.new("L", (220, 110), 0)
    ImageDraw.Draw(t_img).text((110, 55), t, font=f, fill=255, anchor="mm")
    t_img = t_img.rotate(-30 * i, expand=True, resample=Image.BICUBIC)
    w = np.pi * 2 * i / 12
    img.paste(255, (int(mid + 433 * np.sin(w) - t_img.width / 2), int(mid - 433 * np.cos(w) - t_img.height / 2)), t_img)
for i in range(12):                                         # thin spokes
    w = np.pi * 2 * (i + .5) / 12
    d.line([(mid + 152 * np.sin(w), mid - 152 * np.cos(w)), (mid + 386 * np.sin(w), mid - 386 * np.cos(w))], fill=90, width=2)
line = np.asarray(img) / 255
soft = np.asarray(img.filter(ImageFilter.GaussianBlur(11))) / 255
y, x = (np.mgrid[0:N, 0:N] - mid + .5) / mid
r = np.hypot(x, y)
rgb = flat(CYAN * .7, N, N) * (line * 1.0 + soft * .75)[..., None] + flat(C(.5, .5, .5), N, N) * (line ** 2)[..., None] * .8
rgb += CYAN * (.035 + .03 * np.clip(1 - r, 0, 1))[..., None]
tga("dial", rgb * (r < .995)[..., None])

# --------------------------------------------------------------------------
# Effects
# --------------------------------------------------------------------------
y, x = (np.mgrid[0:64, 0:64] - 31.5) / 31.5
r = np.hypot(x, y)
g = np.clip(1 - r, 0, 1)
tga("glow", flat(C(1, 1, 1), 64, 64) * (g ** 2.2)[..., None] + (g ** 9)[..., None] * .5)
star = np.clip(.045 / (np.abs(x) + .04) - .05, 0, 1) * np.clip(1 - np.abs(y), 0, 1) ** 3 + np.clip(.045 / (np.abs(y) + .04) - .05, 0, 1) * np.clip(1 - np.abs(x), 0, 1) ** 3
tga("spark", flat(C(1, 1, 1), 64, 64) * np.clip(star + g ** 5, 0, 1)[..., None])
y, x = (np.mgrid[0:128, 0:128] - 63.5) / 63.5
r = np.hypot(x, y)
tga("ring", CYAN * (np.exp(-((r - .72) / .05) ** 2) + .35 * np.exp(-((r - .72) / .16) ** 2))[..., None] * (r < .97)[..., None])
y, x = grid(64, 128)
k = np.exp(-((y - 31.5) / 5) ** 2) + .45 * np.exp(-np.abs(y - 31.5) / 9) * (.6 + .4 * np.sin(x / 128 * 2 * np.pi * 4)) + .5 * np.exp(-((y - 31.5 - 17 * np.sin(x / 128 * 2 * np.pi * 2)) / 2.2) ** 2)
tga("beam", flat(C(1, 1, 1), 64, 128) * np.clip(k * np.clip((32 - np.abs(y - 31.5)) / 6, 0, 1), 0, 1)[..., None])
y, x = grid(64, 16)
tga("rain", C(.42, .55, .72) * (np.sin(np.pi * (x + .5) / 16) * np.clip(y / 40, 0, 1) * .5)[..., None])
y, x = grid(64, 64)
tga("holo", flat(C(1, 1, 1), 64, 64) * (.28 + .72 * (y % 8 < 3))[..., None] * (.6 + .4 * clouds(64, 64, (2, 24)))[..., None])
# the skin of a bubble: rings, like a target of time
y, x = grid(256, 256)
hexes = np.minimum(np.abs(((x + (y // 32 % 2) * 16) % 32) - 16), np.abs((y % 32) - 16))
k = np.clip(1.6 - hexes, 0, 1) * .55 + clouds(256, 256, (30, 30)) ** 2 * .55
tga("bubble", mix(flat(C(.45, .10, .95), 256, 256), C(.95, .45, 1), clouds(256, 256, (20, 20))) * k[..., None])

# --------------------------------------------------------------------------
# The city, all round. Every direction has a colour, so the six pictures fit together
# --------------------------------------------------------------------------
W_, H_ = 6144, 1536                                         # round the horizon, and -60 to 60 degrees


def city():
    """The strip round the horizon: rows of towers, the far ones paler"""
    el = np.linspace(60, -60, H_)[:, None]
    haze = np.exp(-np.abs(el - 2) / 13)
    big = clouds(H_, W_, (120, 300))
    rgb = flat(C(.012, .014, .035), H_, W_)
    rgb += (haze * (.5 + .5 * clouds(H_, W_, (160, 700))))[..., None] * C(.30, .06, .27)
    rgb += (np.exp(-np.abs(el + 4) / 8) * clouds(H_, W_, (100, 500)))[..., None] * C(.03, .25, .34)
    rgb += np.clip(big * 1.5 - .7, 0, 1)[..., None] * C(.05, .035, .085) * (el > 0)[..., None]
    img = Image.fromarray((np.clip(rgb, 0, 1) * 255).astype("u1"))
    deg = W_ / 360
    lights = []
    for row, (n, lo, hi, w1, w2, base, bright) in enumerate(((95, 4, 19, 2, 5, C(.10, .055, .15), .35), (70, 0, 24, 3, 7, C(.055, .04, .10), .6),
                                                             (44, -12, 15, 4, 9, C(.022, .022, .05), 1.0))):
        d = ImageDraw.Draw(img)
        glow = Image.new("RGB", (W_, H_), 0)
        g = ImageDraw.Draw(glow)
        for i in range(n):
            cx = (i + rng.random() * .9) * W_ / n
            w = (w1 + rng.random() * (w2 - w1)) * deg / 2
            top = H_ * (60 - (lo + (hi - lo) * rng.random() ** 1.7)) / 120
            c = tuple(int(255 * v) for v in base * (.8 + .5 * rng.random()))
            neon = (CYAN, PINK, AMBER, C(.45, .3, 1))[rng.choice(4, p=[.37, .33, .12, .18])]
            nc = tuple(int(255 * v * bright) for v in neon)
            shape = rng.integers(0, 4)
            for ox in (-W_, 0, W_):
                if not (-w < cx + ox < W_ + w):
                    continue
                x0, x1 = cx + ox - w, cx + ox + w
                d.rectangle((x0, top, x1, H_), fill=c)
                if shape == 1:
                    d.rectangle((x0 + w * .5, top - w * .7, x1 - w * .5, top), fill=c)
                    d.line((cx + ox, top - w * 2.2, cx + ox, top), fill=c, width=2)
                    g.ellipse((cx + ox - 2, top - w * 2.2 - 2, cx + ox + 2, top - w * 2.2 + 2), fill=(int(255 * bright), 30, 30))
                if shape == 2:
                    d.polygon([(x0, top), (x1, top - w * .9), (x1, top + 2)], fill=c)
            # windows
            state = np.random.default_rng(i * 13 + row)
            step = 3 + row * 2
            on = state.random((int((H_ - top) / step / 1.4) + 1, int(2 * w / step) + 1)) < (.10 + .16 * state.random())
            warm = state.random() < .55
            wc = np.array([1, .75, .4]) if warm else np.array([.45, .8, 1])
            for a, b in zip(*np.nonzero(on)):
                k = bright * (.35 + .65 * state.random())
                px, py = int(cx - w + 2 + b * step), int(top + 3 + a * step * 1.4)
                if px < cx + w - 2 and py < H_:
                    d.rectangle((px % W_, py, px % W_ + row // 2 + 0, py + row), fill=tuple(int(255 * v * k) for v in wc))
            # edges and signs of neon
            if state.random() < .5:
                for ox in (-W_, 0, W_):
                    x0, x1 = cx + ox - w, cx + ox + w
                    kind = state.integers(0, 4)
                    if kind == 0:
                        g.line((x0, top, x1, top), fill=nc, width=1 + row)
                    elif kind == 1:
                        g.line((x0 + 1, top, x0 + 1, top + w * 5), fill=nc, width=1 + row)
                    elif kind == 2:
                        for k in range(3):
                            g.line((x0 + 2, top + 8 + k * 9 * (row + 1), x1 - 2, top + 8 + k * 9 * (row + 1)), fill=nc, width=1 + row // 2)
                    else:
                        hh = w * (1.2 + state.random() * 2.5)
                        g.rectangle((cx + ox - w * .45, top + w * .5, cx + ox + w * .45, top + w * .5 + hh), outline=nc, width=1 + row)
                        for k in range(int(hh / 11)):
                            if state.random() < .8:
                                g.line((cx + ox - w * .25, top + w * .5 + 6 + k * 10, cx + ox + w * .25 * state.random(), top + w * .5 + 6 + k * 10), fill=nc, width=2 + row)
        ga = np.asarray(glow).astype(float)
        soft = np.asarray(glow.filter(ImageFilter.GaussianBlur(7 + 5 * row))).astype(float)
        a = np.asarray(img).astype(float) + ga * .95 + soft * 1.6
        # mist between the rows, more of it lower down
        mist = np.clip((8 - el - row * 7) / 60, 0, .42)
        a = a * (1 - mist[..., None]) + mist[..., None] * C(66, 22, 74)
        img = Image.fromarray(np.clip(a, 0, 255).astype("u1"))
    return np.asarray(img).astype(float) / 255


strip = city()
S_ = 1024
AX = {"rt": (3, -1, 2), "lf": (-3, 1, 2), "bk": (1, 3, 2), "ft": (-1, -3, 2), "up": (-2, -1, 3), "dn": (2, -1, -3)}
for face, ax in AX.items():
    v, u = np.mgrid[0:S_, 0:S_]
    s = 2 * (u + .5) / S_ - 1
    t = 1 - 2 * (v + .5) / S_
    b = [s, t, np.ones_like(s)]
    dirs = np.stack([b[abs(k) - 1] * np.sign(k) for k in ax], -1)
    dirs /= np.linalg.norm(dirs, axis=-1, keepdims=True)
    az = (np.degrees(np.arctan2(dirs[..., 1], dirs[..., 0])) % 360) / 360 * W_
    el = np.degrees(np.arcsin(np.clip(dirs[..., 2], -1, 1)))
    row = np.clip((60 - el) / 120 * H_, 0, H_ - 1.001)
    c0, r0 = az.astype(int) % W_, row.astype(int)
    fx, fy = (az % 1)[..., None], (row % 1)[..., None]
    rgb = (strip[r0, c0] * (1 - fx) + strip[r0, (c0 + 1) % W_] * fx) * (1 - fy) + (strip[r0 + 1, c0] * (1 - fx) + strip[r0 + 1, (c0 + 1) % W_] * fx) * fy
    # looking up: dark clouds. Down: streets of light, far below in the mist
    plain = flat(C(.02, .018, .045), S_, S_)
    rgb = mix(rgb, plain, np.clip((el - 26) / 26, 0, 1))
    down = np.clip(-el, 1, 90)
    k = 1 / np.tan(np.radians(down))
    gx, gy = dirs[..., 0] / np.maximum(-dirs[..., 2], .05) * 7, dirs[..., 1] / np.maximum(-dirs[..., 2], .05) * 7
    # avenues, crooked enough not to look like squared paper, and traffic on them
    gx, gy = gx + .5 * np.sin(gy * .7 + 1) + .2 * np.sin(gx * 1.9), gy + .45 * np.sin(gx * .6) + .2 * np.sin(gy * 2.3)
    road = lambda q, w: np.exp(-(np.abs((q % 1) - .5) / w) ** 2)
    cars = lambda q, along: road(q, .03) * (np.sin(along * 40 + np.floor(q) * 9) > .1) * (.35 + .65 * (np.sin(np.floor(q) * 5.3) > 0))
    ground = C(.035, .014, .045) + (cars(gx, gy)[..., None] * AMBER * .9 + cars(gy, gx)[..., None] * C(.9, .25, .3) * .7) * .55
    ground = ground + ((np.sin(gx * 53) * np.sin(gy * 47) > .8) * .3)[..., None] * C(.4, .45, .6)
    ground = mix(ground, C(.13, .045, .15), np.clip(k * .62, 0, .97))
    rgb = mix(rgb, ground, np.clip((down - 16) / 20, 0, 1) * (el < 0))
    path = os.path.join(OUT, "env/zerohour_%s.jpg" % face)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    Image.fromarray((np.clip(rgb, 0, 1) * 255).astype("u1")).save(path, quality=88, subsampling=0)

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


def p_rewind(d):
    d.arc((40, 40, 216, 216), 215, 150, fill=255, width=26)
    d.polygon([(14, 110), (92, 96), (44, 36)], fill=255)
    d.line((128, 128, 128, 78), fill=255, width=18)
    d.line((128, 128, 168, 146), fill=255, width=18)


def p_cog(d):
    d.polygon([(128 + r * np.cos(w), 128 + r * np.sin(w)) for i in range(10) for r, w in
               ((78, i * np.pi / 5), (78, i * np.pi / 5 + .22), (112, i * np.pi / 5 + .42), (84, i * np.pi / 5 + .5))], fill=255)
    d.ellipse((96, 96, 160, 160), fill=0)


def p_bubble(d):
    d.ellipse((24, 24, 232, 232), outline=255, width=16)
    d.arc((52, 52, 204, 204), 190, 250, fill=255, width=12)
    d.polygon([(92, 76), (164, 76), (92, 180), (164, 180)], fill=255)


icon("rewind", CYAN, p_rewind)
icon("cog", AMBER, p_cog)
icon("bubble", C(.78, .32, 1), p_bubble)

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
    with open(os.path.join(OUT, "models/zerohour", name + ".md3"), "wb") as f:
        f.write(struct.pack("<4si64s9i", b"IDP3", 15, name.encode(), 0, 1, 0, len(surfaces), 0, 108, o, o, o + len(body)) + info + body)


teeth = lambda n, r1, r2: [(r * np.cos(w), r * np.sin(w)) for i in range(n) for r, w in
                           ((r1, 2 * np.pi * i / n), (r2, 2 * np.pi * (i + .55) / n), (r1 * 1.02, 2 * np.pi * (i + .72) / n))]
md3("cog", [("zerohour/cogSteel", plate(teeth(12, 8.5, 12.5), 1.6)), ("zerohour/cogHot", lathe([(0, -2.6), (4.5, -2.6), (4.5, 2.6), (0, 2.6)], 10, axis=1))])
arc = np.linspace(-np.pi / 2, np.pi / 2, 17)
ball = [(64 * np.cos(w), 64 * np.sin(w)) for w in arc]
ball[0], ball[-1] = (.01, -64), (.01, 64)
m = lathe(ball, 28)
md3("ball", [("zerohour/bubble", (m[0], m[0] / 64, m[2] * [2, 1] , m[3]))])
rotors = join(*[move(lathe([(5, -1), (7.5, -1), (7.5, 1), (5, 1), (5, -1)], 10), (a, b, 5)) for a, b in ((11, 11), (-11, 11), (11, -11), (-11, -11))])
arms = join(*[move(plate([(-13, -1), (13, -1), (13, 1), (-13, 1)], 1), (0, 0, 4))])
arms = join(arms, *[(m[0][:, [1, 0, 2]] * [1, 1, 1], m[1][:, [1, 0, 2]], m[2], m[3][:, [0, 2, 1]]) for m in (arms,)])
arms = (np.stack([(arms[0][:, 0] - arms[0][:, 1]) * .85, (arms[0][:, 0] + arms[0][:, 1]) * .85, arms[0][:, 2]], -1), arms[1], arms[2], arms[3])
md3("drone", [("zerohour/brassModel", lathe([(0, -7), (5, -6), (9, -1), (9, 2), (6, 6), (0, 7)], 12)), ("zerohour/steelModel", join(arms, rotors)),
              ("zerohour/droneEye", move(lathe([(.01, -4), (3, -3), (4, 0), (3, 3), (.01, 4)], 10), (8, 0, 0)))])
for name in ("rewind", "cog", "bubble"):
    md3("cell_" + name, [("zerohour/brassModel", join(lathe([(0, -14), (9, -14), (9, -9), (6, -8)], 8), lathe([(6, 7), (9, 8), (9, 12), (4, 14), (0, 14)], 8))),
                         ("zerohour/cell_" + name, lathe([(6.5, -8), (6.5, 7)], 8))])

# --------------------------------------------------------------------------
# Sounds
# --------------------------------------------------------------------------


def save(name, a, level):
    a = a / np.abs(a).max() * level
    with wave.open(os.path.join(OUT, "sound/zerohour", name + ".wav"), "wb") as w:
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

t = T(7)        # the bell: a deep one, whose parts beat against each other
b = ring(t, [(55 * k, d, a) for k, d, a in ((1, .45, .9), (1.007, .45, .7), (2, .6, .9), (2.4, .8, .75), (2.412, .8, .5), (3, 1.1, .6), (4, 1.5, .55), (5.33, 2.4, .4), (6.6, 3.5, .3), (8.9, 5, .22), (11.3, 7, .15))])
save("bell", (b + noise(len(t), 300, 5000) * np.exp(-t * 45) * .8) * np.clip((7 - t) * 1.5, 0, 1), .95)
t = T(.22)
save("tick", ring(t, ((1480, 38, 1), (2370, 50, .7), (610, 30, .6), (3900, 80, .4))) + noise(len(t), 1500, 8000) * np.exp(-t * 180), .85)
t = T(1.5)      # an axle breaks: a bang, glass, everything winds down
save("break", noise(len(t), 100, 6000) * np.exp(-t * 14) * 1.3 + ring(t, ((3120, 9, .3), (4410, 12, .25), (5230, 14, .2), (221, 6, .7), (347, 8, .5)))
     + sweep(420, 28, 1.3, t) * np.exp(-t * 1.6) * .55 * np.clip(t * 10, 0, 1), .9)
t = T(1.3)      # and up again
save("start", sweep(35, 520, 1.1, t) * np.clip(t * 3, 0, 1) * np.clip((1.3 - t) * 4, 0, 1) * .7 + noise(len(t), 200, 3000) * np.exp(-t * 18)
     + ring(t, ((196, 7, .8), (311, 9, .5))), .8)
t = T(1.24)
hiss = noise(len(t), 1800, 7000)
save("mend", loop(sin(880, t) * (sin(13, t) > 0) * .22 + hiss * (.35 + .65 * (clouds(1, len(t), (1, 300))[0] > .55)) * .6 + sin(110, t) * .4), .45)
clack = sum(np.where(t >= k / 8, ring(np.maximum(t - k / 8, 0), ((240, 40, 1), (530, 55, .6), (1220, 80, .35))), 0) for k in range(10))
save("grind", loop(clack * .9 + noise(len(t), 150, 1400) * .22, .24), .5)
t = T(.8)       # back in time: a sound that's played backwards
save("rewind", (sweep(180, 1500, .75, t) + .5 * sweep(363, 3050, .75, t) * (sin(28, t) > 0)) * (t / .8) ** 2 * np.clip((.8 - t) * 60, 0, 1) + noise(len(t), 900, 6000) * (t / .8) ** 4 * .5, .75)
t = T(.6)
save("fire_rewind", (sweep(1600, 210, .3, t) + .5 * sweep(1630, 190, .34, t)) * np.exp(-t * 7) + noise(len(t), 1500, 8000) * np.exp(-t * 40) * .7, .8)
save("fire_cog", ring(t, ((820, 9, .6), (1310, 11, .5), (2140, 14, .4), (3330, 18, .3))) + noise(len(t), 80, 1500) * np.exp(-t * 26) * 1.2, .8)
save("fire_bubble", sweep(130, 480, .25, t) * np.exp(-t * 8) + sweep(90, 60, .3, t) * np.exp(-t * 9) + noise(len(t), 200, 1500) * np.exp(-t * 30) * .5, .8)
t = T(.35)
save("cut", noise(len(t), 1200, 9000) * np.exp(-t * 14) * (.5 + .5 * (sin(95, t) > 0)) + ring(t, ((2750, 16, .5), (3610, 20, .4))), .7)
t = T(.74)
save("cogroll", loop(noise(len(t), 1500, 7000) * (.4 + .6 * (sin(50, t) > 0)) * .6 + sin(1900, t) * .15 + sin(2870, t) * .1), .45)
t = T(1.74)
save("bubble", loop(sin(62, t) * .8 + sin(93.1, t) * .5 * (1 + .5 * sin(2, t)) + sin(311, t) * .1 * (1 + sin(1.35, t)) + noise(len(t), 100, 700) * .12, .24), .5)
t = T(4.24)     # the tower: slow machinery, and a tick in it
tk = sum(np.where(t >= k * .5, ring(np.maximum(t - k * .5, 0), ((900 if k % 2 else 760, 45, .5), (1720, 70, .25))), 0) for k in range(9))
save("tower", loop(tk * .55 + sin(41, t) * .55 + noise(len(t), 40, 260) * .7, .24), .45)
save("rain", loop(noise(len(t), 900, 7000) * (.8 + .2 * clouds(1, len(t), (1, 9000))[0]) + noise(len(t), 60, 300) * .35, .24), .3)
t = T(1.2)      # just before it strikes: everything is sucked in, and stops
save("still", (noise(len(t), 200, 5000) * .7 + sweep(900, 60, 1.1, t) * .5 + sweep(45, 180, 1.1, t) * .7) * (t / 1.2) ** 2.5 * np.clip((1.2 - t) * 25, 0, 1), .85)
t = T(5)        # and the blow: a thunderclap with a long, deep tail
save("boom", (noise(len(t), 30, 900) * np.exp(-t * 2.2) * 1.5 + noise(len(t), 400, 7000) * np.exp(-t * 11) + sweep(95, 26, 1.5, t) * np.exp(-t * 1.1) * 1.3
     + noise(len(t), 25, 180) * np.exp(-t * .8) * .9) * np.clip((5 - t) * 1, 0, 1), .98)
