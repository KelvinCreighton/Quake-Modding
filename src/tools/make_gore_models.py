#!/usr/bin/env python3
"""Makes the gore models (mm_gore): skeleton, heart, eyeball, ... and their textures.

    python3 src/tools/make_gore_models.py          (needs numpy)

Everything is computed here, nothing comes from id's files. The results in
src/shatteredvoid/models/gore/ are committed, so this only has to run again to
change them. Directions: x = forward, y = left, z = up. Units: a player is 56 high.

Most shapes are "distance fields" (a function that says how far any point is
from the surface: easy to melt together and to cut holes in), turned into
triangles by surface_nets(). Ribs and other thin things are tubes.
"""
import os
import struct
import numpy as np

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../shatteredvoid/models/gore")
MAX_VERTS = 900      # the engine's limit is 1000 per surface
rng = np.random.default_rng(3)


# ---- distance fields -------------------------------------------------------

def ellipsoid(p, c, r):
    r = np.asarray(r, float)
    q = (p - np.asarray(c, float)) / r
    return (np.linalg.norm(q, axis=-1) - 1) * r.min()


def capsule(p, a, b, ra, rb=None):
    a, b = np.asarray(a, float), np.asarray(b, float)
    rb = ra if rb is None else rb
    t = np.clip(((p - a) @ (b - a)) / ((b - a) @ (b - a)), 0, 1)
    return np.linalg.norm(p - a - t[..., None] * (b - a), axis=-1) - (ra + t * (rb - ra))


def box(p, c, h, r=0.0):
    q = np.abs(p - np.asarray(c, float)) - np.asarray(h, float) + r
    return np.linalg.norm(np.maximum(q, 0), axis=-1) + np.minimum(q.max(-1), 0) - r


def join(a, b, k=0.0):
    if k <= 0:
        return np.minimum(a, b)
    h = np.clip(0.5 + 0.5 * (b - a) / k, 0, 1)
    return b + (a - b) * h - k * h * (1 - h)


def cut(a, b, k=0.0):
    return -join(-a, b, k)


def surface_nets(f, lo, hi, res):
    """triangles of f = 0. Vertices in the cells, one quad per crossed edge"""
    lo, hi = np.asarray(lo, float), np.asarray(hi, float)
    n = np.ceil((hi - lo) / res).astype(int) + 1
    g = np.stack(np.meshgrid(*[lo[i] + res * np.arange(n[i]) for i in range(3)], indexing="ij"), -1)
    v = f(g)
    inside = v < 0
    corners = np.array([[i, j, k] for i in (0, 1) for j in (0, 1) for k in (0, 1)])
    edges = [(a, b) for a in range(8) for b in range(a + 1, 8) if np.abs(corners[a] - corners[b]).sum() == 1]
    m = n - 1
    total, count = np.zeros((*m, 3)), np.zeros(m)
    cell = lambda arr, c: arr[c[0]:c[0] + m[0], c[1]:c[1] + m[1], c[2]:c[2] + m[2]]
    for a, b in edges:
        va, vb = cell(v, corners[a]), cell(v, corners[b])
        x = (va < 0) != (vb < 0)
        t = np.where(x, va / np.where(x, va - vb, 1), 0)
        total += np.where(x[..., None], corners[a] + t[..., None] * (corners[b] - corners[a]), 0)
        count += x
    used = count > 0
    index = np.full(m, -1)
    index[used] = np.arange(used.sum())
    verts = lo + res * (np.argwhere(used) + total[used] / count[used][:, None])
    tris = []
    for ax in range(3):
        u, w = (ax + 1) % 3, (ax + 2) % 3
        a = np.take(inside, range(n[ax] - 1), ax)
        b = np.take(inside, range(1, n[ax]), ax)
        for c in np.argwhere(a != b):
            if c[u] == 0 or c[w] == 0 or c[u] >= m[u] or c[w] >= m[w]:
                continue
            q = []
            for du, dw in ((0, 0), (1, 0), (1, 1), (0, 1)):
                e = c.copy()
                e[u] -= du
                e[w] -= dw
                q.append(index[tuple(e)])
            if not a[tuple(c)]:
                q.reverse()
            tris += [(q[0], q[1], q[2]), (q[0], q[2], q[3])]
    tris = np.array(tris)
    # smooth normals from the field itself
    e = res * 0.3
    nrm = np.stack([f(verts + e * np.eye(3)[i]) - f(verts - e * np.eye(3)[i]) for i in range(3)], -1)
    nrm /= np.linalg.norm(nrm, axis=1, keepdims=True) + 1e-9
    # make sure the triangles face the same way as the normals
    p = verts[tris]
    fn = np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0])
    flip = (fn * nrm[tris].sum(1)).sum(1) < 0
    tris[flip] = tris[flip][:, ::-1]
    # how open is it here? dark in holes and folds
    ao = np.ones(len(verts))
    for d in (0.6, 1.3, 2.4):
        ao = np.minimum(ao, np.clip(f(verts + nrm * d) / d, 0, 1) * 0.75 + 0.25)
    return verts, nrm, tris, ao


# ---- meshes: (verts, normals, triangles, shade 0-1) --------------------------

def tube(points, radii, sides=6, shade=0.85, caps=True):
    pts = np.asarray(points, float)
    radii = np.broadcast_to(np.asarray(radii, float), (len(pts),))
    tan = np.gradient(pts, axis=0)
    tan /= np.linalg.norm(tan, axis=1, keepdims=True)
    ref = np.array([0, 0, 1.0]) if abs(tan[0][2]) < 0.8 else np.array([1.0, 0, 0])
    v, nr, t = [], [], []
    for i, (p, d, r) in enumerate(zip(pts, tan, radii)):
        a = ref - d * (ref @ d)
        a /= np.linalg.norm(a)
        ref = a
        b = np.cross(d, a)
        for s in range(sides):
            w = 2 * np.pi * s / sides
            q = a * np.cos(w) + b * np.sin(w)
            v.append(p + q * r)
            nr.append(q)
    for i in range(len(pts) - 1):
        for s in range(sides):
            a, b = i * sides + s, i * sides + (s + 1) % sides
            t += [(a, b, b + sides), (a, b + sides, a + sides)]
    if caps:
        for i, d in ((0, -tan[0]), (len(pts) - 1, tan[-1])):
            c = len(v)
            v.append(pts[i] + d * radii[i] * 0.5)
            nr.append(d)
            for s in range(sides):
                a, b = i * sides + s, i * sides + (s + 1) % sides
                t.append((c, b, a) if i == 0 else (c, a, b))
    v = np.array(v)
    sh = shade + rng.uniform(-0.08, 0.08, len(v))
    return v, np.array(nr), np.array(t), sh


def merge(*ms):
    v, n, t, s, o = [], [], [], [], 0
    for m in ms:
        v.append(m[0]); n.append(m[1]); t.append(np.asarray(m[2]) + o); s.append(m[3])
        o += len(m[0])
    return np.concatenate(v), np.concatenate(n), np.concatenate(t), np.concatenate(s)


def move(m, d=(0, 0, 0), scale=1.0):
    return m[0] * scale + np.asarray(d, float), m[1], m[2], m[3]


def bloody(m, amount=0.35, size=0.45):
    """patches of blood: darker shade where a smooth noise is high"""
    v = m[0]
    k = rng.normal(size=(5, 3)) * size
    ph = rng.uniform(0, 6.28, 5)
    w = np.sin(v @ k.T + ph).sum(1) / 5
    return m[0], m[1], m[2], np.clip(m[3] - amount * np.clip(w * 2.2, 0, 1), 0.02, 0.98)


def shade_uv(m):
    """u = a random column of grain, v = how light"""
    v = m[0]
    u = (v[:, 0] * 0.13 + v[:, 1] * 0.17 + v[:, 2] * 0.11)
    return np.stack([u, 1 - np.clip(m[3], 0.02, 0.98)], 1)


# ---- .md3 ------------------------------------------------------------------

def split(m, uv):
    """pieces of at most MAX_VERTS vertices"""
    out, cur, ids, tr = [], {}, [], []
    for t in m[2]:
        if len(cur) + 3 > MAX_VERTS:
            out.append((ids, tr))
            cur, ids, tr = {}, [], []
        row = []
        for i in t:
            if i not in cur:
                cur[i] = len(ids)
                ids.append(i)
            row.append(cur[i])
        tr.append(row)
    out.append((ids, tr))
    return [(m[0][i], m[1][i], np.array(t), uv[i]) for i, t in out]


def write_md3(name, parts):
    """parts: [(mesh, uv, shader name)]"""
    surfs, all_v = [], []
    for m, uv, shader in parts:
        for v, n, t, st in split(m, uv):
            all_v.append(v)
            lat = np.arctan2(n[:, 1], n[:, 0])
            lng = np.arccos(np.clip(n[:, 2], -1, 1))
            ab = (np.round(lat * 255 / (2 * np.pi)).astype(int) & 255, np.round(lng * 255 / (2 * np.pi)).astype(int) & 255)
            tri = b"".join(struct.pack("<3i", c, b, a) for a, b, c in t)          # Quake 3: clockwise
            sh = struct.pack("<64si", shader.encode(), 0)
            tex = st.astype("<f4").tobytes()
            xyz = b"".join(struct.pack("<3h2B", *[int(round(c * 64)) for c in p], b_, a_)
                           for p, a_, b_ in zip(v, ab[0], ab[1]))
            o_tri = 108
            o_sh = o_tri + len(tri)
            o_st = o_sh + len(sh)
            o_xyz = o_st + len(tex)
            end = o_xyz + len(xyz)
            surfs.append(struct.pack("<4s64s10i", b"IDP3", ("s%d" % len(surfs)).encode(), 0, 1, 1, len(v), len(t),
                                     o_tri, o_sh, o_st, o_xyz, end) + tri + sh + tex + xyz)
    a = np.concatenate(all_v)
    lo, hi = a.min(0), a.max(0)
    frame = struct.pack("<10f16s", *lo, *hi, 0, 0, 0, float(np.linalg.norm(a, axis=1).max()), b"gore")
    body = frame + b"".join(surfs)
    head = struct.pack("<4si64s9i", b"IDP3", 15, name.encode(), 0, 1, 0, len(surfs), 0, 108, 108 + 56, 108 + 56, 108 + len(body))
    with open(os.path.join(OUT, name + ".md3"), "wb") as f:
        f.write(head + body)
    print("%-10s %5d vertices %5d triangles, %d surfaces, z %.1f to %.1f" % (
        name, len(a), sum(len(p[0][2]) for p in parts), len(surfs), lo[2], hi[2]))


def write_tga(name, rgb):
    h, w = rgb.shape[:2]
    data = np.clip(rgb, 0, 255).astype(np.uint8)[::-1, :, ::-1]      # bottom row first, BGR
    with open(os.path.join(OUT, name + ".tga"), "wb") as f:
        f.write(struct.pack("<3B2HB4H2B", 0, 0, 2, 0, 0, 0, 0, 0, w, h, 24, 0) + data.tobytes())


# ---- textures: left-right is grain, top is light and bottom is dark ----------

def noise(h, w, cells):
    out = np.zeros((h, w))
    for c in cells:
        g = rng.uniform(-1, 1, (c, c))
        y, x = np.meshgrid(np.arange(h) * c / h, np.arange(w) * c / w, indexing="ij")
        i, j = y.astype(int), x.astype(int)
        fy, fx = y - i, x - j
        fy, fx = fy * fy * (3 - 2 * fy), fx * fx * (3 - 2 * fx)
        q = lambda a, b: g[(i + a) % c, (j + b) % c]
        out += ((q(0, 0) * (1 - fx) + q(0, 1) * fx) * (1 - fy) + (q(1, 0) * (1 - fx) + q(1, 1) * fx) * fy) / len(cells) ** 0.5
    return out


def ramp(stops, h=64, w=64, grain=12, wobble=0.06):
    n = noise(h, w, (4, 8, 16))
    t = np.clip(1 - np.arange(h)[:, None] / (h - 1) + n * wobble, 0, 1)
    xs = [s[0] for s in stops]
    rgb = np.stack([np.interp(t, xs, [s[1][i] for s in stops]) for i in range(3)], -1)
    return rgb + (noise(h, w, (16, 32)) * grain)[..., None]


def textures():
    write_tga("bone", ramp([(0, (38, 6, 4)), (0.28, (98, 16, 10)), (0.5, (150, 84, 52)), (0.72, (206, 180, 134)), (1, (238, 226, 194))]))
    write_tga("flesh", ramp([(0, (30, 2, 4)), (0.4, (112, 10, 14)), (0.75, (178, 34, 36)), (1, (226, 104, 92))], grain=16))
    # a piece of gut, seen from the side: light in the middle, dark at the edges
    h, w = 32, 64
    y = np.abs(np.arange(h) - (h - 1) / 2)[:, None] / (h / 2)
    x = np.arange(w)[None, :]
    k = np.sqrt(np.clip(1 - y ** 2, 0, 1)) * (0.92 + 0.08 * np.cos(x * 2 * np.pi / 32 + noise(h, w, (4,)) * 1.5)) + noise(h, w, (4, 8, 16)) * 0.12
    write_tga("gut", np.stack([60 + 165 * k, 12 + 92 * k ** 1.6, 14 + 84 * k ** 1.6], -1))
    # eyeball: top row = the middle of the iris
    h, w = 128, 64
    d = np.arange(h)[:, None] / h * 180.0 + noise(h, w, (8, 16)) * 0.8
    vein = np.clip(noise(h, w, (8, 16, 32)) * 1.4 - 0.45, 0, 1)
    rgb = np.empty((h, w, 3))
    rgb[:] = (236, 226, 214)
    rgb -= (vein * np.clip((d - 40) / 60, 0, 1))[..., None] * np.array([40, 190, 190])
    iris = (d < 30)[..., None]
    streak = (noise(h, w, (32,)) * 26)[..., None]
    rgb = np.where(iris, np.array([70, 128, 150]) + streak - np.clip(d - 24, 0, 6)[..., None] * 14, rgb)
    rgb = np.where((d < 13)[..., None], 6, rgb)
    rgb = np.where((d > 150)[..., None], np.array([150, 30, 26]), rgb)
    write_tga("eye", rgb)


def other_textures():
    """for blood and meat that isn't red: light grey, the shaders and cg_gore.c colour it"""
    global rng
    keep, rng = rng, np.random.default_rng(11)
    write_tga("meat", ramp([(0, (24, 24, 24)), (0.4, (96, 96, 96)), (0.75, (170, 170, 170)), (1, (240, 240, 240))], grain=22))
    # bare metal, scratched and burnt at the dark end
    m = ramp([(0, (22, 19, 17)), (0.35, (70, 66, 62)), (0.7, (128, 128, 130)), (1, (186, 190, 196))], grain=10)
    write_tga("metal", m + (np.clip(noise(64, 64, (32, 64)), 0.5, 1) - 0.5)[..., None] * 90)
    h, w = 32, 64
    y = np.abs(np.arange(h) - (h - 1) / 2)[:, None] / (h / 2)
    k = np.sqrt(np.clip(1 - y ** 2, 0, 1)) + noise(h, w, (4, 8, 16)) * 0.12
    write_tga("gutgrey", np.repeat((40 + 190 * k)[..., None], 3, -1))
    # a splat: a ragged blot with drops round it. White, only its alpha counts
    n = 128
    yy, xx = np.meshgrid(*[(np.arange(n) + 0.5) / n * 2 - 1] * 2, indexing="ij")
    a, d = np.arctan2(yy, xx), np.hypot(xx, yy)
    edge = 0.5 + sum(rng.uniform(0.015, 0.05) * np.sin(f * a + rng.uniform(0, 6.3)) for f in (2, 3, 4, 5, 7, 9))
    field = np.clip((edge - d) * 9, 0, 1)
    for _ in range(46):
        t, r = rng.uniform(0, 6.3), rng.uniform(0.5, 0.9)
        size = rng.uniform(0.012, 0.055)
        px, py = xx - r * np.cos(t), yy - r * np.sin(t)
        along, across = px * np.cos(t) + py * np.sin(t), -px * np.sin(t) + py * np.cos(t)
        field = np.maximum(field, np.clip((size - np.hypot(along / rng.uniform(1, 2.6), across)) * 45, 0, 1))
    field[[0, -1]] = field[:, [0, -1]] = 0
    # thin (light) in places, thick and dark in others, darkest along the edge
    thick = noise(n, n, (5, 9, 17, 33))
    rim = np.clip(1 - np.abs(edge - d - 0.05) * 11, 0, 1)
    grey = np.clip(172 + thick * 62 - 70 * rim, 40, 255)
    alpha = field * np.clip(222 - thick * 40, 120, 250)
    img = np.stack([grey, grey, grey, alpha], -1).astype(np.uint8)
    with open(os.path.join(OUT, "stain.tga"), "wb") as f:
        f.write(struct.pack("<3B2HB4H2B", 0, 0, 2, 0, 0, 0, 0, 0, n, n, 32, 8) + img[::-1].tobytes())
    rng = keep


# ---- the models ------------------------------------------------------------

BONE, FLESH, EYE, ICE = "minimods/bone", "minimods/flesh", "minimods/eye", "minimods/iceChunk"


def bone_part(m, amount=0.35):
    m = bloody(m, amount)
    return m, shade_uv(m), BONE


def flesh_part(m):
    m = bloody(m, 0.3, 0.9)
    return m, shade_uv(m), FLESH


def skull_mesh():
    def f(p):
        q = p * np.array([1, 1, 1.0])
        d = ellipsoid(q, (-0.9, 0, 1.4), (4.7, 3.7, 3.9))
        d = join(d, box(q, (2.0, 0, -1.4), (1.9, 2.1, 2.3), 0.9), 1.4)                    # face
        d = join(d, capsule(np.abs(q * [0, 1, 0]) + q * [1, 0, 1], (3.1, 0.9, 1.75), (2.7, 2.9, 1.4), 0.75), 0.5)   # brow
        m = np.abs(q * [0, 1, 0]) + q * [1, 0, 1]
        d = join(d, capsule(m, (3.0, 2.2, -1.2), (-0.4, 3.35, -0.7), 0.62), 0.5)          # cheekbone
        d = cut(d, ellipsoid(m, (3.9, 1.65, 0.25), (1.9, 1.25, 1.2)), 0.25)               # eyes
        d = cut(d, ellipsoid(q, (4.0, 0, -1.6), (1.3, 0.62, 0.95)), 0.15)                 # nose
        d = cut(d, ellipsoid(m, (0.4, 3.6, -2.6), (2.2, 1.2, 1.5)), 0.4)                  # hollow cheek
        d = cut(d, ellipsoid(q, (0.2, 0, -4.2), (2.4, 1.6, 1.4)), 0.3)                    # under it
        return d
    sk = surface_nets(f, (-6.4, -4.8, -4.8), (5.2, 4.8, 6), 0.6)
    teeth = [tube([(3.45 - 0.16 * i * i, y * (0.32 + 0.62 * i), -3.4), (3.5 - 0.16 * i * i, y * (0.32 + 0.62 * i), -4.5)],
                  [0.34, 0.24], 4, 0.95) for i in range(4) for y in (-1, 1)]
    return merge(sk, *teeth)


def jaw_mesh():
    path = [(-1.6, 2.7, 2.0), (-1.2, 2.6, 0.2), (0.6, 2.2, -0.5), (2.2, 1.3, -0.7), (2.9, 0, -0.7)]
    path += [(x, -y, z) for x, y, z in path[-2::-1]]
    teeth = [tube([(2.75 - 0.2 * i * i, y * (0.32 + 0.6 * i), 0.0), (2.7 - 0.2 * i * i, y * (0.32 + 0.6 * i), 0.95)],
                  [0.32, 0.22], 4, 0.95) for i in range(4) for y in (-1, 1)]
    return merge(tube(path, [0.4, 0.75, 0.75, 0.8, 0.9, 0.8, 0.75, 0.75, 0.4], 6), *teeth)


def vertebra(c, s=1.0):
    c = np.asarray(c, float)
    r = [tube([c + (0, 0, -0.62 * s), c + (0, 0, -0.45 * s), c + (0, 0, 0.45 * s), c + (0, 0, 0.62 * s)],
              [0.8 * s, 1.15 * s, 1.15 * s, 0.8 * s], 7),
         tube([c + (-0.8 * s, 0, 0), c + (-2.3 * s, 0, -0.7 * s)], [0.5 * s, 0.22 * s], 4),
         tube([c + (-0.5 * s, -2.0 * s, 0), c + (-0.6 * s, 0, 0), c + (-0.5 * s, 2.0 * s, 0)], [0.22 * s, 0.5 * s, 0.22 * s], 4)]
    return merge(*r)


def spine_mesh(n=9, step=1.65):
    z = (np.arange(n) - (n - 1) / 2) * step
    parts = [vertebra((0.9 * np.sin(i / (n - 1) * 5.0), 0, z[i]), 0.95) for i in range(n)]
    parts.append(tube([(0.9 * np.sin(t / (n - 1) * 5.0) - 0.7, 0, (t - (n - 1) / 2) * step) for t in range(n)], 0.4, 4, 0.2))
    return merge(*parts)


def ribcage_mesh():
    parts = [vertebra((-3.4, 0, z), 0.9) for z in np.linspace(-6.4, 6.4, 8)]
    for i, z in enumerate(np.linspace(5.6, -5.4, 7)):
        w = (3.5, 4.6, 5.4, 5.8, 5.9, 5.6, 4.9)[i]
        dp = (2.9, 3.7, 4.1, 4.4, 4.5, 4.3, 3.6)[i]
        end = 1.0 if i < 5 else 0.74 - 0.14 * (i - 5)              # the lowest don't reach the front
        for y in (-1, 1):
            pts = []
            for t in np.linspace(0, end, 9):
                a = np.pi * (1 - t)
                pts.append((0.6 + dp * np.cos(a) - (0.3 if t == 0 else 0), y * w * np.sin(a) ** 0.8 + y * 0.35 * t, z + 0.6 * np.sin(np.pi * t) - 2.6 * t))
            parts.append(tube(pts, [0.5] + [0.46] * 7 + [0.34], 5, 0.86))
    st = tube([(4.6, 0, 4.0), (5.3, 0, 1.5), (5.4, 0, -2.0), (5.0, 0, -3.6)], [0.95, 0.75, 0.7, 0.25], 6)
    st[0][:, 0] = 5.0 + (st[0][:, 0] - 5.0) * 0.55
    parts.append(st)
    for y in (-1, 1):
        parts.append(tube([(4.6, y * 0.6, 5.0), (3.2, y * 3.6, 6.4), (0.4, y * 7.0, 6.6)], [0.5, 0.42, 0.55], 5))        # collar bone
        parts.append(tube([(-3.4, y * 2.6, 5.4), (-3.7, y * 3.8, 2.6), (-3.3, y * 3.4, -0.6)], [0.9, 1.4, 0.4], 5))      # shoulder blade
        parts[-1][0][:, 0] = -3.6 + (parts[-1][0][:, 0] + 3.6) * 0.35
    m = merge(*parts)
    # the inside is darker
    c = np.array([0.6, 0, 0])
    inward = ((c - m[0]) * m[1]).sum(1) > 0
    return m[0], m[1], m[2], np.where(inward, m[3] * 0.55, m[3])


def pelvis_mesh():
    def f(p):
        m = np.abs(p * [0, 1, 0]) + p * [1, 0, 1]
        d = ellipsoid(m, (-0.6, 3.6, 1.4), (1.1, 3.0, 3.2))
        d = join(d, ellipsoid(p, (-1.8, 0, 0.8), (1.2, 1.9, 2.4)), 0.5)
        d = join(d, capsule(m, (0.2, 3.7, -1.4), (2.3, 0.4, -2.4), 0.75), 0.6)
        d = join(d, capsule(m, (-0.4, 3.6, -1.4), (0.2, 2.6, -4.0), 0.7), 0.5)
        d = join(d, capsule(m, (0.2, 2.6, -4.0), (2.2, 0.5, -2.9), 0.5), 0.4)
        return cut(d, ellipsoid(m, (1.4, 3.6, 2.4), (1.5, 2.4, 2.6)), 0.4)
    return surface_nets(f, (-3.6, -7.4, -5.4), (3.8, 7.4, 5.4), 0.62)


def longbone_mesh(length=11.5):
    h = length / 2
    def f(p):
        d = capsule(p, (-h, 0, 0), (h, 0, 0), 0.72)
        d = join(d, ellipsoid(p, (-h, 0.75, 0), (1.15, 1.05, 1.05)), 0.8)
        d = join(d, ellipsoid(p, (-h, -0.75, 0), (1.15, 1.05, 1.05)), 0.8)
        d = join(d, ellipsoid(p, (h, 0.7, 0.2), (1.2, 1.15, 1.15)), 0.8)
        return join(d, ellipsoid(p, (h - 0.5, -0.9, 0), (0.9, 0.8, 0.8)), 0.7)
    return surface_nets(f, (-h - 2, -2.6, -2), (h + 2, 2.6, 2), 0.55)


def forearm_mesh():
    return merge(
        tube([(-5.3, 0.6, 0), (-4.6, 0.7, 0), (0, 1.15, 0.2), (4.4, 0.7, 0), (5.2, 0.7, 0)], [0.75, 0.6, 0.45, 0.6, 0.85], 6),
        tube([(-5.6, -0.6, 0), (-4.7, -0.6, 0), (0, -0.95, 0), (4.4, -0.6, 0), (5.0, -0.6, 0)], [0.95, 0.65, 0.45, 0.45, 0.6], 6))


def hand_mesh():
    parts = [tube([(-2.6, 0.9, 0), (-1.7, 0, 0.1), (-2.6, -0.9, 0)], 0.75, 5)]
    for i, y in enumerate((-1.5, -0.5, 0.5, 1.5)):
        l = (0.85, 1.05, 1.1, 0.95)[i]
        joints = [(-1.6, y * 0.55, 0), (0.8, y, 0.35), (2.5 * l, y * 1.2, 0.1), (3.7 * l, y * 1.3, -0.7), (4.3 * l, y * 1.3, -1.5)]
        for a, b in zip(joints, joints[1:]):
            a, b = np.array(a), np.array(b)
            parts.append(tube([a, a * 0.8 + b * 0.2, a * 0.2 + b * 0.8, b], [0.42, 0.27, 0.27, 0.42], 4))
    for a, b in (((-1.8, 1.0, 0), (-0.3, 2.3, -0.3)), ((-0.3, 2.3, -0.3), (1.1, 2.7, -0.9))):
        a, b = np.array(a), np.array(b)
        parts.append(tube([a, a * 0.8 + b * 0.2, a * 0.2 + b * 0.8, b], [0.45, 0.3, 0.3, 0.42], 4))
    return merge(*parts)


def foot_mesh():
    parts = [tube([(-2.6, 0, -0.4), (-1.4, 0, 0.3), (0, 0, 0.4)], [0.95, 1.1, 0.9], 6)]
    for i, y in enumerate((-1.2, -0.6, 0, 0.6, 1.2)):
        parts.append(tube([(-0.2, y * 0.6, 0.3), (2.4, y, -0.3), (2.8, y, -0.4), (4.2 + 0.2 * i, y * 1.15, -0.7)], [0.45, 0.28, 0.42, 0.28], 4))
    return merge(*parts)


def heart_mesh():
    def f(p):
        d = ellipsoid(p, (0, 0.3, -0.6), (1.7, 1.9, 2.3))
        d = join(d, ellipsoid(p, (0.2, -0.5, -1.9), (1.1, 1.1, 1.5)), 0.9)
        d = join(d, ellipsoid(p, (0, 1.4, 1.0), (1.2, 1.1, 1.1)), 0.5)
        d = join(d, ellipsoid(p, (0.1, -1.1, 0.9), (1.3, 1.2, 1.2)), 0.5)
        d = join(d, capsule(p, (0, 0.2, 1.2), (-0.1, 0.5, 3.0), 0.62), 0.3)
        d = join(d, capsule(p, (0.4, -0.6, 1.2), (0.5, -1.5, 2.8), 0.5), 0.3)
        return cut(d, ellipsoid(p, (-0.1, 0.5, 3.6), (0.4, 0.4, 0.9)), 0.1)
    return surface_nets(f, (-2.8, -3.2, -4.2), (2.8, 3.4, 4.0), 0.42)


def eyeball_parts():
    n_lat, n_lon, r = 12, 14, 1.7
    v, uv, t = [], [], []
    for i in range(n_lat + 1):
        a = np.pi * i / n_lat
        for j in range(n_lon + 1):
            b = 2 * np.pi * j / n_lon
            v.append((np.cos(a), np.sin(a) * np.cos(b), np.sin(a) * np.sin(b)))
            uv.append((j / n_lon, min(max(i / n_lat, 0.01), 0.99)))
    for i in range(n_lat):
        for j in range(n_lon):
            a, b = i * (n_lon + 1) + j, (i + 1) * (n_lon + 1) + j
            t += [(a, b, b + 1), (a, b + 1, a + 1)]
    v = np.array(v)
    ball = (v * r, v, np.array(t), np.ones(len(v)))
    nerve = tube([(-1.4, 0, 0), (-2.6, 0.2, -0.3), (-3.8, -0.4, -0.9), (-5.0, 0.2, -1.3)], [0.55, 0.4, 0.34, 0.16], 5, 0.6)
    return [(ball, np.array(uv), EYE), flesh_part(nerve)]


def meatball_parts():
    bumps = rng.normal(size=(26, 3))
    bumps /= np.linalg.norm(bumps, axis=1, keepdims=True)
    sizes = rng.uniform(1.4, 2.6, 26)
    def f(p):
        d = ellipsoid(p, (0, 0, 0), (5.2, 5.2, 5.0))
        for b, s in zip(bumps, sizes):
            d = join(d, ellipsoid(p, b * 4.4, (s, s, s)), 0.35)
        return d
    lump = surface_nets(f, (-7.6,) * 3, (7.6,) * 3, 1.0)
    out = [flesh_part(lump)]
    bones = []
    for d in ((1, 0.3, 0.8), (-0.8, 0.9, 0.5), (0.1, -1, 0.35), (-0.5, -0.4, 1), (0.6, 0.9, -0.3)):
        d = np.array(d) / np.linalg.norm(d)
        side = np.cross(d, (0.3, 0.2, 1))
        bones.append(tube([d * 4.5, d * 8.2, d * 9.2 + side * 0.3], [0.75, 0.6, 0.95], 6))
    out.append(bone_part(merge(*bones), 0.5))
    sk = skull_mesh()
    out.append(bone_part(move(sk, (3.6, 0, -0.6), 0.75), 0.5))
    return out


def shard_part(seed):
    """a splinter of ice: a few flat faces"""
    r = np.random.default_rng(seed)
    n = 5
    ring = [np.array([r.uniform(-0.6, 0.6), np.cos(a) * r.uniform(1.0, 2.0), np.sin(a) * r.uniform(0.8, 1.5)])
            for a in np.arange(n) * 2 * np.pi / n]
    tips = [np.array([r.uniform(3.0, 4.6), 0.3, 0.2]), np.array([r.uniform(-3.4, -2.0), -0.3, 0])]
    v, nr, t = [], [], []
    for k, tip in enumerate(tips):
        for i in range(n):
            a, b = ring[i], ring[(i + 1) % n]
            tri = [tip, a, b] if k == 0 else [tip, b, a]
            fn = np.cross(tri[1] - tri[0], tri[2] - tri[0])
            fn /= np.linalg.norm(fn)
            t.append((len(v), len(v) + 1, len(v) + 2))
            v += tri
            nr += [fn] * 3
    m = (np.array(v), np.array(nr), np.array(t), r.uniform(0.3, 1, len(v)))
    return m, shade_uv(m), ICE


def main():
    os.makedirs(OUT, exist_ok=True)
    textures()
    other_textures()
    write_md3("skull", [bone_part(skull_mesh(), 0.3)])
    write_md3("jaw", [bone_part(jaw_mesh())])
    write_md3("ribcage", [bone_part(ribcage_mesh())])
    write_md3("spine", [bone_part(spine_mesh())])
    write_md3("pelvis", [bone_part(pelvis_mesh())])
    write_md3("longbone", [bone_part(longbone_mesh())])
    write_md3("forearm", [bone_part(forearm_mesh())])
    write_md3("hand", [bone_part(hand_mesh())])
    write_md3("foot", [bone_part(foot_mesh())])
    write_md3("skullspine", [bone_part(merge(skull_mesh(), move(spine_mesh(11), (-2.2, 0, -11.6))), 0.45)])
    write_md3("heart", [flesh_part(heart_mesh())])
    write_md3("eyeball", eyeball_parts())
    write_md3("meatball", meatball_parts())
    write_md3("shard1", [shard_part(1)])
    write_md3("shard2", [shard_part(5)])


if __name__ == "__main__":
    main()
