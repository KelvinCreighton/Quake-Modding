"""Make a whole map breakable (for the lightning gun).

Quake can't change a map while it's running, but it can hide a "brush entity". So
everything solid in the world is cut into sections of at most MAX_PIECES pieces,
and each section becomes an entity (func_breakchunk). Only the sky box stays.
src/tools/shatter.cpp then works out the pieces, from the finished .bsp.
An unbroken section looks and works like it always did.

Doors, platforms, buttons and other entities are left alone."""
import itertools
import math
import os
import re

MAX_PIECES = 250        # a section can hold 255
MAX_CHUNKS = 214        # Quake can have 256 entities like this, and the map has some already
CAULK = "common/caulk"
FACE = re.compile(r"^\s*\(([^)]*)\)\s*\(([^)]*)\)\s*\(([^)]*)\)\s+(\S+)(.*)$")
KEEP = ("skies/", "common/nodrop")     # these stay in the world


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def plane(ln):
    m = FACE.match(ln)
    a, b, c = (tuple(map(float, m.group(i).split())) for i in (1, 2, 3))
    n = cross([c[i] - a[i] for i in range(3)], [b[i] - a[i] for i in range(3)])
    l = math.sqrt(sum(x * x for x in n))
    n = tuple(x / l for x in n)
    return n, sum(n[i] * a[i] for i in range(3))


def corners(planes):
    out = []
    for (n1, d1), (n2, d2), (n3, d3) in itertools.combinations(planes, 3):
        c23, c31, c12 = cross(n2, n3), cross(n3, n1), cross(n1, n2)
        det = sum(n1[i] * c23[i] for i in range(3))
        if abs(det) < 1e-5:
            continue
        p = [(d1 * c23[i] + d2 * c31[i] + d3 * c12[i]) / det for i in range(3)]
        if all(sum(n[i] * p[i] for i in range(3)) <= d + 0.05 for n, d in planes):
            out.append(p)
    return out


def piece_count(dims):
    """In how many pieces a brush breaks, at most. They are small in pillars, and
    bigger in floors. (The same as in shatter.cpp.)"""
    small = dims[0] * dims[1] * dims[2] < 500000 and max(dims) <= 130
    n = 1
    for d in dims:
        n *= max(1, int(d / (18 if small else 32) + 0.5))
    return n


class Brush:
    def __init__(self, lines):
        self.lines = lines
        self.patch = any("patchDef" in l for l in lines)
        if self.patch:
            pts = [tuple(map(float, p)) for p in re.findall(
                r"\( (-?[\d.]+) (-?[\d.]+) (-?[\d.]+) -?[\d.]+ -?[\d.]+ \)", " ".join(lines[4:]))]
            self.weight = 0
        else:
            pts = corners([plane(l) for l in lines])
        self.ok = len(pts) > 3
        if not self.ok:
            return
        self.lo = [min(p[i] for p in pts) for i in range(3)]
        self.hi = [max(p[i] for p in pts) for i in range(3)]
        dims = [self.hi[i] - self.lo[i] for i in range(3)]
        if not self.patch:
            tex = [FACE.match(l).group(4) for l in lines]
            if all(t in ("common/clip", CAULK) for t in tex):     # (caulk: where it was cut)
                self.weight = 0
            else:
                self.weight = piece_count(dims)

    def cut(self, axis, at):
        """-> the parts below and above a plane"""
        def side(up):
            p = [[0.0] * 3 for _ in range(3)]
            u, v = [(1, 2), (2, 0), (0, 1)][axis]
            for q in p:
                q[axis] = at
            p[1][u if up else v] = 64.0
            p[2][v if up else u] = 64.0
            ln = " ".join("( %g %g %g )" % tuple(q) for q in p)
            return ln + " %s 0 0 0 0.25 0.25 %s 0 0" % (CAULK, self.lines[0].split()[-3])
        out = []
        for up in (False, True):
            b = Brush(self.lines + [side(up)])
            assert b.ok and abs((b.lo if up else b.hi)[axis] - at) < 0.1, (up, axis, at, b.ok and (b.lo, b.hi))
            out.append(b)
        return out


def split(brushes):
    """Divide until every section is small enough"""
    total = sum(b.weight for b in brushes)
    if total <= MAX_PIECES:
        return [brushes]
    lo = [min(b.lo[i] for b in brushes) for i in range(3)]
    hi = [max(b.hi[i] for b in brushes) for i in range(3)]
    best = None
    for axis in range(3):
        for k in range(1, 48):
            at = round(lo[axis] + (hi[axis] - lo[axis]) * k / 48)
            w = [0.0, 0.0]
            cuts = 0
            for b in brushes:
                if big(b, axis) and b.lo[axis] + 12 < at < b.hi[axis] - 12:
                    f = (at - b.lo[axis]) / (b.hi[axis] - b.lo[axis])
                    w[0] += b.weight * f
                    w[1] += b.weight * (1 - f)
                    cuts += b.weight > 0
                else:
                    w[(b.lo[axis] + b.hi[axis]) / 2 >= at] += b.weight
            if min(w) <= 0:
                continue
            # full sections are better than equal ones: there can't be many
            need = sum(math.ceil(x / MAX_PIECES) for x in w)
            size = (hi[axis] - lo[axis]) / (max(hi[i] - lo[i] for i in range(3)))
            score = need * 10 + cuts * 0.4 + abs(w[0] - w[1]) / total * 4 - size * 5
            if best is None or score < best[0]:
                best = (score, axis, at)
    assert best, "a brush that can't be divided"
    _, axis, at = best
    a, b = [], []
    for x in brushes:
        if big(x, axis) and x.lo[axis] + 12 < at < x.hi[axis] - 12:
            p, q = x.cut(axis, at)
            a.append(p)
            b.append(q)
        else:
            (b if (x.lo[axis] + x.hi[axis]) / 2 >= at else a).append(x)
    return split(a) + split(b)


def big(b, axis):
    return not b.patch and b.hi[axis] - b.lo[axis] > 130


def model_parts(path):
    """The lamps and other models: one list of triangles for each loose part.
    -> [(middle, [lines of the .obj])], with their own numbering"""
    v, vt, vn, faces, mat = [], [], [], [], ""
    head = []
    for ln in open(path):
        w = ln.split()
        if not w:
            continue
        if w[0] == "v":
            v.append(ln)
        elif w[0] == "vt":
            vt.append(ln)
        elif w[0] == "vn":
            vn.append(ln)
        elif w[0] == "usemtl":
            mat = ln
        elif w[0] == "f":
            faces.append((mat, [tuple(int(x) for x in c.split("/")) for c in w[1:]]))
        elif w[0] == "mtllib":
            head.append(ln)
    pos = lambda i: tuple(round(float(x)) for x in v[i - 1].split()[1:4])
    up = {}

    def find(a):
        while up.setdefault(a, a) != a:
            a = up[a]
        return a
    for _, f in faces:
        for c in f[1:]:
            up[find(pos(f[0][0]))] = find(pos(c[0]))
    parts = {}
    for mat, f in faces:
        parts.setdefault(find(pos(f[0][0])), []).append((mat, f))
    out = []
    for fs in parts.values():
        ids = {c[0] for _, f in fs for c in f}
        p = [pos(i) for i in ids]
        # an .obj has y up: q3map2 turns it, x y z = x -z y
        mid = [(min(q[i] for q in p) + max(q[i] for q in p)) / 2 for i in range(3)]
        out.append(([mid[0], -mid[2], mid[1]], fs))
    return head, v, vt, vn, out


def distance(b, p):
    return math.sqrt(sum(max(b.lo[i] - p[i], 0, p[i] - b.hi[i]) ** 2 for i in range(3)))


def breakable(ents, models_dir, name):
    """Change the list of entities (parse()): the world becomes sections, last in the list."""
    world = ents[0]
    keep, brushes = [], []
    for lines in world["brushes"]:
        if any(k in l for k in KEEP for l in lines):
            keep.append(lines)
            continue
        b = Brush(lines)
        if b.ok:
            brushes.append(b)
    chunks = split(brushes)
    print("breakable: %d brushes -> %d sections, about %d pieces"
          % (len(brushes), len(chunks), sum(b.weight for b in brushes)))
    assert len(chunks) <= MAX_CHUNKS, "too many sections: make the pieces bigger (piece_count)"
    world["brushes"] = keep

    # the models go with the section they are on
    obj = os.path.join(models_dir, "decorations.obj")
    ents[:] = [e for e in ents if ("model", "models/%s/decorations.obj" % name) not in e["keys"]]
    head, v, vt, vn, parts = model_parts(obj)
    models = {}
    for mid, faces in parts:
        near = min(range(len(chunks)), key=lambda k: min(
            (distance(b, mid) for b in chunks[k] if b.weight > 0), default=1e9))
        models.setdefault(near, []).extend(faces)
    for f in os.listdir(models_dir):
        if f.startswith("part"):
            os.remove(os.path.join(models_dir, f))
    for i, c in enumerate(chunks):
        ents.append({"keys": [("classname", "func_breakchunk"), ("targetname", "chunk%d" % i),
                              ("_castshadows", "1"), ("_receiveshadows", "1")],
                     "brushes": [b.lines for b in c]})
        if i in models:
            with open(os.path.join(models_dir, "part%d.obj" % i), "w") as f:
                f.writelines(head + v + vt + vn)
                mat = None
                for m, face in models[i]:
                    if m != mat:
                        f.write(m)
                        mat = m
                    f.write("f " + " ".join("/".join(map(str, c)) for c in face) + "\n")
    for i in sorted(models):
        ents.append({"keys": [("classname", "misc_model"), ("origin", "0 0 0"), ("target", "chunk%d" % i),
                              ("model", "models/%s/part%d.obj" % (name, i)),
                              ("_castshadows", "1"), ("_receiveshadows", "1")], "brushes": []})
