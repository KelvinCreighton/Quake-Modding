#!/usr/bin/env python3
"""Cuts the player models in your own pak0.pk3 into pieces for the gore (cg_gore.c).

    python3 make_body_parts.py game/baseq3 OUTDIR          (needs numpy)

For every player model it writes models/bodies/NAME/PART.md3 (a piece of their own
body; the names of its surfaces are kept, so any skin fits) and PART_cut.md3 (what you
see where it was cut: meat, and the end of the bone). The pieces are made from id's
models: never commit them. build.sh puts them in the local pk3.

Where to cut: points that keep their distance to each other in every animation frame
belong to the same bone. Directions: x = forward, y = left, z = up.
"""
import multiprocessing
import os
import re
import struct
import sys
import zipfile
os.environ.setdefault("OPENBLAS_NUM_THREADS", "1")      # one process per core instead
import numpy as np

GAME, OUT = sys.argv[1], sys.argv[2]
FLAT = 0.35          # how much of a cut bulges out


def read_md3(data):
    h = struct.unpack_from("<4si64s9i", data)
    frames, tags, surfs, o_tag, o_surf = h[4], h[5], h[6], h[9], h[10]
    tag = {}
    for f in range(frames):
        for t in range(tags):
            o = o_tag + 112 * (f * tags + t)
            name = data[o:o + 64].split(b"\0")[0].decode().lower()
            v = np.frombuffer(data, "<f4", 12, o + 64).astype(float)
            tag.setdefault(name, []).append((v[:3], v[3:].reshape(3, 3)))
    out, o = [], o_surf
    for _ in range(surfs):
        s = struct.unpack_from("<4s64s10i", data, o)
        name, nv, nt = s[1].split(b"\0")[0].decode(), s[5], s[6]
        tri = np.frombuffer(data, "<i4", nt * 3, o + s[7]).reshape(-1, 3)
        st = np.frombuffer(data, "<f4", nv * 2, o + s[9]).reshape(-1, 2)
        raw = np.frombuffer(data, np.dtype([("p", "<i2", 3), ("n", "u1", 2)]), nv * frames, o + s[10]).reshape(frames, nv)
        lng, lat = raw["n"][..., 0] * 2 * np.pi / 255, raw["n"][..., 1] * 2 * np.pi / 255
        nrm = np.stack([np.cos(lat) * np.sin(lng), np.sin(lat) * np.sin(lng), np.cos(lng)], -1)
        out.append((name, tri, st, raw["p"] / 64.0, nrm))
        o += s[11]
    return tag, out


def cluster(points, k):
    """points: (frames, n, 3) -> group of each point. Joins the two most alike groups
    until k are left; alike = their distances to each other never change"""
    f, n = points.shape[:2]
    mean, sq = np.zeros((n, n)), np.zeros((n, n))
    for p in points:
        d = np.linalg.norm(p[:, None] - p[None], axis=-1)
        mean += d
        sq += d * d
    var = np.sqrt(np.maximum(sq / f - (mean / f) ** 2, 0)) + 0.012 * mean / f
    size = np.ones(n)
    label = np.arange(n)
    d = var.copy()
    np.fill_diagonal(d, 1e9)
    alive = n
    while alive > k:
        # tiny leftovers may not become a group of their own
        w = d * (1 + 0.25 * np.minimum(size[:, None], size[None]) / n * k)
        if alive <= k + 12:
            small = size < 0.035 * n
            if small.any():
                w = np.where(small[:, None] | small[None], w * 0.02, w)
        i, j = np.unravel_index(np.argmin(w), w.shape)
        i, j = min(i, j), max(i, j)
        new = (d[i] * size[i] + d[j] * size[j]) / (size[i] + size[j])
        d[i], d[:, i] = new, new
        d[i, i] = 1e9
        d[j], d[:, j] = 1e9, 1e9
        size[i] += size[j]
        size[j] = 0
        label[label == j] = i
        alive -= 1
    # then: whose movement does each point really follow?
    ref = points.mean(0)
    ref = points[np.argmin([np.linalg.norm(p - ref) for p in points])]
    ids = np.unique(label)
    for _ in range(6):
        err = []
        for g in ids:
            m = label == g
            e = np.zeros(n)
            if m.sum() < 4:
                err.append(e + 1e9)
                continue
            a = ref[m] - ref[m].mean(0)
            for p in points:
                u, _, vt = np.linalg.svd(a.T @ (p[m] - p[m].mean(0)))
                r = u @ np.diag([1, 1, np.sign(np.linalg.det(u @ vt))]) @ vt
                e += np.linalg.norm((ref - ref[m].mean(0)) @ r + p[m].mean(0) - p, axis=1)
            near = np.linalg.norm(ref[:, None] - ref[m][None], axis=-1).min(1)
            err.append(e / f + near * 0.15)
        label = ids[np.argmin(err, 0)]
    return label


def animations(text):
    return [list(map(int, m)) for m in re.findall(r"^\s*(\d+)\s+(\d+)\s+(\d+)\s+(\d+)", text, re.M)]


def weld(surfs, frame):
    """one number per place, also where two surfaces or two halves of the skin meet"""
    allp = np.concatenate([s[3][frame] for s in surfs])
    _, ids = np.unique(np.round(allp * 8).astype(int), axis=0, return_inverse=True)
    return ids.reshape(-1)


def split_half(surfs, k, frames, stand, middle, *kinds):
    ids = weld(surfs, stand)
    allp = np.concatenate([s[3] for s in surfs], 1)
    first = np.array([np.flatnonzero(ids == i)[0] for i in range(ids.max() + 1)])
    label = cluster(allp[frames][:, first], k)
    names = limb_names(allp[frames][:, first], label, middle, *kinds)
    group = np.array([names[g] for g in label])[ids]
    # triangles go where most of their corners are; a lone one goes with its neighbours
    parts = {}
    base = 0
    tris, src = [], []
    for si, s in enumerate(surfs):
        tris.append(s[1] + base)
        src += [si] * len(s[1])
        base += s[3].shape[1]
    tris, src = np.concatenate(tris), np.array(src)
    tl = []
    for t in tris:
        g = list(group[t])
        tl.append(max(g, key=g.count))
    tl = np.array(tl)
    edge = {}
    w = ids[tris]
    for i, t in enumerate(w):
        for a, b in ((0, 1), (1, 2), (2, 0)):
            edge.setdefault(frozenset((t[a], t[b])), []).append(i)
    for _ in range(4):
        for i, t in enumerate(w):
            near = [tl[j] for a, b in ((0, 1), (1, 2), (2, 0)) for j in edge[frozenset((t[a], t[b]))] if j != i]
            if near and near.count(tl[i]) * 2 < len(near):
                tl[i] = max(near, key=near.count)
    # loose islands of a group join what's around them
    for _ in range(3):
        comp = -np.ones(len(w), int)
        n = 0
        for i in range(len(w)):
            if comp[i] >= 0:
                continue
            todo = [i]
            comp[i] = n
            while todo:
                j = todo.pop()
                for a, b in ((0, 1), (1, 2), (2, 0)):
                    for q in edge[frozenset((w[j][a], w[j][b]))]:
                        if comp[q] < 0 and tl[q] == tl[j]:
                            comp[q] = n
                            todo.append(q)
            n += 1
        for c in range(n):
            m = comp == c
            if m.sum() > 0.3 * (tl == tl[m][0]).sum():
                continue
            around = [tl[q] for j in np.flatnonzero(m) for a, b in ((0, 1), (1, 2), (2, 0))
                      for q in edge[frozenset((w[j][a], w[j][b]))] if comp[q] != c]
            if around:
                tl[m] = max(around, key=around.count)
    return allp[stand], tris, src, tl, w


def cut_loops(w, tl, g):
    """the edges where part g ends (cut off, or always open), as closed loops"""
    owner = {}
    for i, t in enumerate(w):
        for a, b in ((0, 1), (1, 2), (2, 0)):
            owner.setdefault(frozenset((t[a], t[b])), []).append(tl[i])
    nxt = {}
    for i, t in enumerate(w):
        if tl[i] != g:
            continue
        for a, b in ((0, 1), (1, 2), (2, 0)):
            o = owner[frozenset((t[a], t[b]))]
            if t[a] != t[b] and o.count(g) == 1:
                nxt.setdefault(t[a], []).append(t[b])
    loops = []
    while nxt:
        s = next(iter(nxt))
        loop, cur = [s], s
        while cur in nxt:
            b = nxt[cur].pop()
            if not nxt[cur]:
                del nxt[cur]
            cur = b
            if cur == s:
                break
            loop.append(cur)
        if len(loop) >= 3:
            loops.append(loop)
    return loops


def pack_surface(name, shader, v, n, st, tri):
    lat, lng = np.arctan2(n[:, 1], n[:, 0]), np.arccos(np.clip(n[:, 2], -1, 1))
    q = lambda a: np.round(a * 255 / (2 * np.pi)).astype(int) & 255
    xyz = np.zeros(len(v), np.dtype([("p", "<i2", 3), ("n", "u1", 2)]))
    xyz["p"], xyz["n"][:, 0], xyz["n"][:, 1] = np.round(v * 64), q(lng), q(lat)
    body = [np.asarray(tri, "<i4").tobytes(), struct.pack("<64si", shader.encode(), 0), np.asarray(st, "<f4").tobytes(), xyz.tobytes()]
    o = np.cumsum([108] + [len(b) for b in body])
    return struct.pack("<4s64s10i", b"IDP3", name.encode(), 0, 1, 1, len(v), len(tri), *map(int, o)) + b"".join(body)


def write_md3(path, surfs, tags):
    allv = np.concatenate([s[2] for s in surfs])
    frame = struct.pack("<10f16s", *allv.min(0), *allv.max(0), 0, 0, 0, float(np.linalg.norm(allv, axis=1).max()), b"body")
    tag = b"".join(struct.pack("<64s12f", n.encode(), *o, *np.asarray(a).reshape(-1)) for n, o, a in tags)
    body = b"".join(pack_surface(*s) for s in surfs)
    o_tag = 108 + len(frame)
    with open(path, "wb") as f:
        f.write(struct.pack("<4si64s9i", b"IDP3", 15, b"body", 0, 1, len(tags), len(surfs), 0, 108, o_tag, o_tag + len(tag),
                            o_tag + len(tag) + len(body)) + frame + tag + body)


def wounds(pw, w, mine, loops, spots, middle):
    """Rings of points to put meat on: where the part was joined to another part, or to
    the head or the waist (`spots`). Not the open soles of a shoe. A part that is a
    closed shell gets a wound where it touched its neighbour."""
    other = pw[np.unique(w[~mine])]
    rings = []
    for loop in loops:
        q = pw[loop]
        d = np.linalg.norm(q[:, None] - other[None], axis=-1).min(1)
        if np.median(d) < 1.5 or min(np.linalg.norm(q.mean(0) - s) for s in spots) < 5:
            rings.append(q)
    if not rings:
        v = pw[np.unique(w[mine])]
        d = np.linalg.norm(v[:, None] - other[None], axis=-1).min(1)
        c = v[np.argsort(d)[:5]].mean(0)
        n = c - middle
        n /= np.linalg.norm(n) + 1e-9
        a = np.cross(n, (0.3, 0.5, 0.8))
        a /= np.linalg.norm(a)
        b = np.cross(n, a)
        size = np.clip(np.sort(v.max(0) - v.min(0))[0] * 0.3, 0.9, 2.6)
        rings.append(np.array([c + (a * np.cos(t) + b * np.sin(t)) * size for t in np.arange(9) * 2 * np.pi / 9]))
    return rings


def cut_meshes(p, rings, middle):
    """meat over every cut, and a broken bone sticking out of the big ones"""
    rng = np.random.default_rng(len(p))
    meat, bone = [[], [], [], []], [[], [], [], []]

    def add(m, v, n, st, tri):
        base = sum(len(a) for a in m[0])
        for l, a in zip(m, (v, n, st, np.asarray(tri) + base)):
            l.append(np.asarray(a))
    for r in rings:
        c = r.mean(0)
        rad = np.linalg.norm(r - c, axis=1).mean()
        if rad < 0.5:
            continue
        nrm = -sum(np.cross(r[i] - c, r[(i + 1) % len(r)] - c) for i in range(len(r)))   # md3: clockwise
        nrm = nrm / (np.linalg.norm(nrm) + 1e-9)
        if nrm @ (c - middle) < 0:
            nrm = -nrm
        k = len(r)
        inner = c + (r - c) * rng.uniform(0.45, 0.65, (k, 1)) + nrm * rad * FLAT * rng.uniform(0.3, 1.2, (k, 1))
        v = np.concatenate([r, inner, [c + nrm * rad * FLAT * 0.5]])
        n = np.concatenate([(r - c) / (np.linalg.norm(r - c, axis=1, keepdims=True) + 1e-9) * 0.5 + nrm] + [np.tile(nrm, (k + 1, 1))])
        n /= np.linalg.norm(n, axis=1, keepdims=True)
        light = np.concatenate([np.full(k, 0.35), rng.uniform(0.45, 0.95, k), [0.3]])
        st = np.stack([v @ (0.13, 0.17, 0.11), 1 - light], 1)
        tri = []
        for i in range(k):
            j = (i + 1) % k
            tri += [(j, i, k + i), (j, k + i, k + j), (k + j, k + i, 2 * k)]
        tri = [t for t in tri if len(set(t)) == 3]
        add(meat, v, n, st, tri)
        if rad > 1.3:
            side = np.cross(nrm, (0.3, 0.5, 0.8))
            side /= np.linalg.norm(side)
            up = np.cross(nrm, side)
            w = min(0.32 * rad, 1.25)
            rings = [(-0.5, w), (0.75 * rad, w * 0.9), (0.95 * rad, w * 0.55)]
            v, n, st, tri = [], [], [], []
            for a, (h, q) in enumerate(rings):
                for s in range(6):
                    d = side * np.cos(s * np.pi / 3) + up * np.sin(s * np.pi / 3)
                    jag = rng.uniform(-0.25, 0.35) * rad if a else 0
                    v.append(c + nrm * (h + jag) + d * q)
                    n.append(d)
                    st.append((s * 0.2, 0.55 - 0.2 * a))
                    if a:
                        i, j = a * 6 + s, a * 6 + (s + 1) % 6
                        tri += [(i, j, i - 6), (j, j - 6, i - 6)]
            v.append(c + nrm * 0.5 * rad)
            n.append(nrm)
            st.append((0.5, 0.95))
            tri += [(18, 12 + (s + 1) % 6, 12 + s) for s in range(6)]
            # the same way round as the sides, whatever way side/up came out
            v, n = np.array(v), np.array(n)
            fixed = []
            for a, b, d in tri:
                f = np.cross(v[b] - v[a], v[d] - v[a])
                fixed.append((a, b, d) if f @ (n[a] + n[b] + n[d]) < 0 else (b, a, d))
            add(bone, v, n, st, fixed)
    return [(nm, "minimods/" + sh, *[np.concatenate(a) for a in m]) for nm, sh, m in
            (("meat", "flesh", meat), ("bone", "bone", bone)) if m[0]]


def limb_names(points, label, middle, body, upper, lower):
    """The group nearest `middle` is the body. The two that stay closest to it are the
    upper halves of the limbs (left = more to the left), the others hang on those."""
    ids = list(np.unique(label))
    some = points[:: max(1, len(points) // 10)]
    gap = {(a, b): np.mean([np.sort(np.linalg.norm(p[label == a][:, None] - p[label == b][None], axis=-1).min(1))[:4].mean()
                            for p in some]) for a in ids for b in ids if a != b}
    size = {g: (label == g).sum() for g in ids}
    off = {g: np.mean([np.linalg.norm(p[label == g].mean(0) - m) for p, m in zip(points, middle)]) for g in ids}
    main_ = min(ids, key=lambda g: off[g] - 8.0 * size[g] / len(label))
    rest = [g for g in ids if g != main_]
    best = None
    for a in rest:
        for b in rest:
            others = [g for g in rest if g not in (a, b)]
            if a == b or len(others) != 2:
                continue
            for c, d in (others, others[::-1]):
                # a-c and b-d are limbs. Left and right are about as big
                cost = gap[a, main_] + gap[b, main_] + gap[a, c] + gap[b, d] + 0.3 * (off[a] + off[b] - off[c] - off[d]) / 2
                cost += 4 * abs(np.log(size[a] / size[b])) + 4 * abs(np.log(size[c] / size[d]))
                if best is None or cost < best[0]:
                    best = (cost, a, b, c, d)
    _, a, b, c, d = best
    y = lambda g: np.mean([p[label == g][:, 1].mean() for p in points])
    if y(a) < y(b):
        a, b, c, d = b, a, d, c
    return {main_: body, a: upper + "_l", b: upper + "_r", c: lower + "_l", d: lower + "_r"}


def pak_files():
    files = {}
    for i in range(10):
        path = os.path.join(GAME, "pak%d.pk3" % i)
        if os.path.exists(path):
            z = zipfile.ZipFile(path)
            files.update({n.lower(): (z, n) for n in z.namelist()})
    return files


def cut_up(name):
    files = pak_files()
    read = lambda n: files[n][0].read(files[n][1])
    src = "models/players/%s/" % name
    if src + "lower.md3" not in files or src + "animation.cfg" not in files:
        return None
    utag, upper = read_md3(read(src + "upper.md3"))
    ltag, lower = read_md3(read(src + "lower.md3"))
    an = animations(read(src + "animation.cfg").decode("latin1"))
    skip = an[13][0] - an[6][0]
    nu, nl = upper[0][3].shape[0], lower[0][3].shape[0]
    ustand, lstand = min(an[11][0], nu - 1), min(max(an[22][0] - skip, 0), nl - 1)
    pick = lambda n, k: np.unique(np.linspace(0, n - 1, k).astype(int))
    org, axis = ltag["tag_torso"][lstand]
    os.makedirs(os.path.join(OUT, name), exist_ok=True)
    done = []
    spots = [org, utag["tag_head"][ustand][0] @ axis + org]        # waist, neck
    for surfs, frames, stand, middle, kinds, o, ax in (
            (upper, pick(nu, 40), ustand, [utag["tag_head"][f][0] * 0.7 for f in pick(nu, 40)], ("torso", "uarm", "farm"), org, axis),
            (lower, pick(nl, 40), lstand, [ltag["tag_torso"][f][0] for f in pick(nl, 40)], ("pelvis", "thigh", "shin"), np.zeros(3), np.eye(3))):
        p, tris, tsrc, tl, w = split_half(surfs, 5, frames, stand, middle, *kinds)
        st = np.concatenate([s[2] for s in surfs])
        nr = np.concatenate([s[4][stand] for s in surfs]) @ ax
        p = p @ ax + o
        pw = np.zeros((w.max() + 1, 3))
        pw[w.reshape(-1)] = p[tris.reshape(-1)]
        for g in sorted(set(tl)):
            mine = tl == g
            v = p[np.unique(tris[mine])]
            mid = (v.min(0) + v.max(0)) / 2
            # lying down: longest side along x, shortest up
            _, _, r = np.linalg.svd(v - v.mean(0), full_matrices=False)
            if np.linalg.det(r) < 0:
                r[2] = -r[2]
            q = (v - mid) @ r.T
            mid = mid + ((q.min(0) + q.max(0)) / 2) @ r
            q = (v - mid) @ r.T
            out = []
            for si, s in enumerate(surfs):
                t = tris[mine & (tsrc == si)]
                if not len(t):
                    continue
                ids, inv = np.unique(t, return_inverse=True)
                out.append((s[0], "minimods/flesh", (p[ids] - mid) @ r.T, nr[ids] @ r.T, st[ids], inv.reshape(-1, 3)))
            tags = [("tag_home", mid, r), ("tag_rest", (0, 0, q[:, 2].max()), np.eye(3))]
            write_md3(os.path.join(OUT, name, g + ".md3"), out, tags)
            cut = cut_meshes(pw, wounds(pw, w, mine, cut_loops(w, tl, g), spots, mid), mid)
            if cut:
                write_md3(os.path.join(OUT, name, g + "_cut.md3"),
                          [(a, b, (v2 - mid) @ r.T, n2 @ r.T, s2, t2) for a, b, v2, n2, s2, t2 in cut], [])
            done.append("%s %d%s" % (g, mine.sum(), "" if cut else " (no cut)"))
    return "%-10s %s" % (name, ", ".join(done))


if __name__ == "__main__":
    names = sorted(n.split("/")[2] for n in pak_files() if re.fullmatch(r"models/players/[^/]+/upper\.md3", n))
    with multiprocessing.Pool() as pool:
        for line in pool.imap(cut_up, names):
            if line:
                print(line)
