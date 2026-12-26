#!/usr/bin/env python3
"""Makes the mechanical spider (mm_spiders): its model, one loose leg, and its sounds.

    python3 src/tools/make_spider.py          (needs numpy)

All computed here, nothing from id's files. The results in src/shatteredvoid/ are committed.
Frames 0-7: walking, 8: leaping. x = forward, y = left, z = up, z 0 = the floor.
"""
import math
import os
import random
import struct
import wave
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
MODELS = os.path.join(HERE, "../shatteredvoid/models/spider")
SOUNDS = os.path.join(HERE, "../shatteredvoid/sound/spider")
WALK = 8


class Mesh:
    def __init__(self):
        self.v, self.n, self.st, self.t = [], [], [], []

    def rings(self, centers, radii, side, up, sides, shade, close=True):
        """a tube with its own fixed way up, so that the frames fit together"""
        base = len(self.v)
        for i, (c, r) in enumerate(zip(centers, radii)):
            r = (r, r) if np.isscalar(r) else r
            for s in range(sides):
                a = 2 * math.pi * (s + 0.5) / sides
                d = np.asarray(side) * math.cos(a) * r[0] + np.asarray(up) * math.sin(a) * r[1]
                self.v.append(np.asarray(c, float) + d)
                self.n.append(d / (np.linalg.norm(d) + 1e-6))
                self.st.append((s / sides * 1.5 + base * 0.13, 1 - shade * (0.75 + 0.25 * math.sin(a))))
        for i in range(len(centers) - 1):
            for s in range(sides):
                a, b = base + i * sides + s, base + i * sides + (s + 1) % sides
                self.t += [(a, b, b + sides), (a, b + sides, a + sides)]
        if close:
            for i, d in ((0, -1), (len(centers) - 1, 1)):
                c = len(self.v)
                ax = np.asarray(centers[-1], float) - np.asarray(centers[0], float)
                self.v.append(np.asarray(centers[i], float))
                self.n.append(d * ax / (np.linalg.norm(ax) + 1e-6))
                self.st.append((0.4, 1 - shade))
                for s in range(sides):
                    a, b = base + i * sides + s, base + i * sides + (s + 1) % sides
                    self.t.append((c, b, a) if d < 0 else (c, a, b))

    def blob(self, c, r, shade, sides=10, steps=7):
        """an egg: r = half sizes along x, y, z"""
        k = [math.pi * (i + 0.35) / (steps - 0.3) for i in range(steps)]
        self.rings([(c[0] - r[0] * math.cos(a), c[1], c[2]) for a in k],
                   [(r[1] * math.sin(a), r[2] * math.sin(a)) for a in k], (0, 1, 0), (0, 0, 1), sides, shade)

    def bar(self, a, b, ra, rb, sides=5, shade=0.7):
        a, b = np.asarray(a, float), np.asarray(b, float)
        d = (b - a) / (np.linalg.norm(b - a) + 1e-6)
        side = np.array((1.0, 0, 0)) - d * d[0]
        side /= np.linalg.norm(side) + 1e-6
        self.rings([a, b], [ra, rb], side, np.cross(d, side), sides, shade)

    def done(self):
        v, n, t = np.array(self.v), np.array(self.n), np.array(self.t)
        fn = np.cross(v[t[:, 1]] - v[t[:, 0]], v[t[:, 2]] - v[t[:, 0]])
        flip = (fn * n[t].sum(1)).sum(1) < 0
        t[flip] = t[flip][:, ::-1]
        return v, n, np.array(self.st), t


def leg(m, hip, knee, foot):
    hip, knee, foot = (np.asarray(p, float) for p in (hip, knee, foot))
    m.bar(hip, knee, 1.15, 0.75)
    m.bar(knee + (0, 0, 0.9), knee - (0, 0, 0.9), 1.15, 1.15, 6, 0.45)        # joint
    ankle = knee * 0.3 + foot * 0.7
    m.bar(knee, ankle, 0.8, 0.5)
    m.bar(ankle, foot, 0.5, 0.06, 4, 0.95)                                   # a point


def spider(frame):
    leap = frame >= WALK
    metal, eyes = Mesh(), Mesh()
    bob = 0 if leap else 0.5 * math.sin(frame / WALK * 4 * math.pi)
    z = 6.5 + bob
    metal.blob((-7.5, 0, z + 2.2), (7.2, 5.4, 4.6), 0.62)                    # abdomen
    metal.blob((2.8, 0, z + 0.4), (5.2, 4.3, 3.0), 0.8)                      # chest
    metal.rings([(-13.5, 0, z + 2.4), (-16.5, 0, z + 3.4)], [1.7, 0.4], (0, 1, 0), (0, 0, 1), 6, 0.4)
    for x in (-11, -8, -5):                                                  # plates
        metal.rings([(x - 0.5, 0, z + 2.2), (x + 0.5, 0, z + 2.2)], [(5.6, 5.0)] * 2, (0, 1, 0), (0, 0, 1), 10, 0.35)
    for y in (-1, 1):
        a = 1.5 if leap else 0.4
        metal.bar((7, 1.6 * y, z - 0.6), (9.8, (1.9 + a) * y, z - 1.6), 0.9, 0.6)      # fangs
        metal.bar((9.8, (1.9 + a) * y, z - 1.6), (11.2, (0.5 + a) * y, z - 4.4), 0.6, 0.05)
        eyes.blob((6.9, 1.35 * y, z + 1.5), (1.2, 1.0, 1.0), 0.9, 6, 5)
        eyes.blob((6.0, 2.9 * y, z + 1.7), (0.7, 0.65, 0.65), 0.9, 5, 4)
        for i in range(4):
            side = 0 if y > 0 else 1
            p = 2 * math.pi * (frame / WALK + 0.5 * ((i + side) % 2) + 0.06 * i)
            along = (1.25, 0.45, -0.4, -1.15)[i]
            hip = np.array((4.6 - 2.3 * i, 3.3 * y, z + 0.2))
            foot = np.array((3 + 12.5 * along, (13.5 - 1.5 * abs(along)) * y, 0.0))
            if leap:
                foot = np.array((9 + 9 * along + (5 if i < 2 else -7), (11 - i) * y, z + (3 if i < 2 else -4)))
            else:
                foot[0] += 4.0 * math.cos(p)
                foot[2] = max(0.0, -math.sin(p)) * 4.5
            knee = hip * 0.45 + foot * 0.55
            knee[2] = max(hip[2], foot[2]) + (3.0 if leap else 6.2)
            leg(metal, hip, knee, foot)
    lamp = Mesh()
    lamp.blob((-8, 0, z + 6.8), (1.5, 1.5, 1.2), 0.9, 6, 5)
    return [("body", "minimods/spiderMetal", metal.done()), ("eyes", "minimods/spiderEye", eyes.done()),
            ("lamp", "minimods/spiderLamp", lamp.done())]


def loose_leg():
    m = Mesh()
    leg(m, (0, -7, 0), (0, -1, 3), (0, 9, -3))
    m.v = [np.asarray(p) * 0.65 for p in m.v]       # SPIDER_SCALE (flying pieces are drawn at size 1)
    return [("leg", "minimods/spiderMetal", m.done())]


def write_md3(name, frames):
    q = lambda a: np.round(a * 255 / (2 * np.pi)).astype(int) & 255
    surfs = []
    for si, (sname, shader, (v0, _, st, tri)) in enumerate(frames[0]):
        xyz = np.zeros((len(frames), len(v0)), np.dtype([("p", "<i2", 3), ("n", "u1", 2)]))
        for f, fr in enumerate(frames):
            v, n = fr[si][2][0], fr[si][2][1]
            assert v.shape == v0.shape and len(v) < 1000
            n = n / (np.linalg.norm(n, axis=1, keepdims=True) + 1e-9)
            xyz[f]["p"] = np.round(v * 64)
            xyz[f]["n"][:, 0] = q(np.arccos(np.clip(n[:, 2], -1, 1)))
            xyz[f]["n"][:, 1] = q(np.arctan2(n[:, 1], n[:, 0]))
        body = [tri[:, ::-1].astype("<i4").tobytes(), struct.pack("<64si", shader.encode(), 0),       # clockwise
                st.astype("<f4").tobytes(), xyz.tobytes()]
        o = np.cumsum([108] + [len(b) for b in body])
        surfs.append(struct.pack("<4s64s10i", b"IDP3", sname.encode(), 0, len(frames), 1, len(v0), len(tri), *map(int, o)) + b"".join(body))
        print("%-10s %-5s %4d vertices %4d triangles" % (name, sname, len(v0), len(tri)))
    info = b""
    for fr in frames:
        a = np.concatenate([s[2][0] for s in fr])
        info += struct.pack("<10f16s", *a.min(0), *a.max(0), 0, 0, 0, float(np.linalg.norm(a, axis=1).max()), b"spider")
    body = b"".join(surfs)
    o = 108 + len(info)
    with open(os.path.join(MODELS, name + ".md3"), "wb") as f:
        f.write(struct.pack("<4si64s9i", b"IDP3", 15, name.encode(), 0, len(frames), 0, len(surfs), 0, 108, o, o, o + len(body)) + info + body)


# ---- sounds ----------------------------------------------------------------

RATE = 22050


def write_wav(name, x, level):
    x = np.asarray(x)
    x = x / np.abs(x).max() * level * 32767
    with wave.open(os.path.join(SOUNDS, name + ".wav"), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(x.astype("<i2").tobytes())


def sounds():
    rng = np.random.default_rng(5)
    random.seed(5)
    # steps: little metal pings, wraps round so it loops
    n = int(RATE * 0.48)
    x = np.zeros(n)
    for k in range(16):
        at = int((k + random.uniform(-0.25, 0.25)) * n / 16) % n
        t = np.arange(int(RATE * 0.05)) / RATE
        f = random.choice((2100, 2650, 3300, 4100)) * random.uniform(0.95, 1.05)
        ping = (np.sin(2 * np.pi * f * t) + 0.6 * np.sin(2 * np.pi * f * 2.76 * t) + rng.uniform(-1, 1, len(t)) * np.exp(-t * 500)) * np.exp(-t * 110)
        np.add.at(x, (at + np.arange(len(t))) % n, ping * random.uniform(0.5, 1))
    write_wav("skitter", x, 0.55)
    # coming out of a wall: stone scrapes and metal creaks at every heave (the same times
    # as heaveAt in cg_spider.c), legs feel around in between, then it clacks down
    long = 3.0
    n = int(RATE * long)
    t = np.arange(n) / RATE
    noise = rng.normal(size=n)
    k = np.exp(-np.arange(60) / 9.0)
    low = np.convolve(noise, k / k.sum(), "same")
    grain = np.repeat(rng.uniform(0.2, 1, n // 90 + 1), 90)[:n]
    env = 0.05 + 0 * t
    for at in (0.18, 0.40, 0.62):
        u = (t / long - at) / 0.13
        env = env + np.clip(u / 0.15, 0, 1) * np.clip((1.35 - u) / 0.5, 0, 1)
    x = low * grain * env * 5
    creak = 2 * np.pi * np.cumsum(70 + 60 * env + 25 * np.sin(2 * np.pi * 5 * t)) / RATE
    x += np.sign(np.sin(creak)) * np.sin(creak * 7.03) * np.clip(env - 0.1, 0, 1) * 0.22
    at = 0.15
    while at < 2.9:
        k = np.arange(int(RATE * 0.05)) / RATE
        a = int(at * RATE)
        f = random.choice((1500, 1900, 2400, 3100))
        x[a:a + len(k)] += np.sin(2 * np.pi * f * k) * np.exp(-k * 130) * random.uniform(0.15, 0.45)
        at += random.uniform(0.03, 0.16) if at < 2.4 else 0.045
    k = np.arange(int(RATE * 0.09)) / RATE
    a = int(2.88 * RATE)
    x[a:a + len(k)] += (np.sin(2 * np.pi * 900 * k) + rng.uniform(-1, 1, len(k))) * np.exp(-k * 60)
    x *= np.minimum(1, (long - t) / 0.02)
    write_wav("hatch", x, 0.9)
    # leap: a rising screech
    n = int(RATE * 0.42)
    t = np.arange(n) / RATE
    ph = 2 * np.pi * np.cumsum(650 + 3800 * t + 260 * np.sin(2 * np.pi * 47 * t)) / RATE
    write_wav("leap", (np.sign(np.sin(ph)) * 0.5 + np.sin(ph * 1.51) + rng.normal(size=n) * 0.25) * np.minimum(t / 0.02, 1) * np.exp(-t * 5), 0.7)


os.makedirs(MODELS, exist_ok=True)
os.makedirs(SOUNDS, exist_ok=True)
write_md3("spider", [spider(f) for f in range(WALK + 1)])
write_md3("leg", [loose_leg()])
sounds()
