"""shattered_void: q3tourney6 ("The Very End of You") rebuilt from your pak0, to mod.

Changes so far: mirrored across the crusher, so there are 4 bases; guns and
health are set in THEMES and HEALTH below; the moving platforms run in a tunnel
(tunnel()).

The map itself is id Software's and is NOT in this repo. This script takes
q3tourney6 out of your own game/baseq3/pak0.pk3, turns it back into an
editable .map with q3map2, and applies our changes (see EDITS below).
src/build.sh then compiles it into mods/shatteredvoid/shattered_void.pk3, which git
ignores. Friends who join your game download that pk3 from you.

Run by src/build.sh as:  python3 shattered_void.py OUT.map OUT.levelshot
with the environment variables Q3MAP2 (q3map2 binary) and Q3FS (fs_basepath).
"""
import os
import struct
import re
import shutil
import subprocess
import sys
import tempfile
import zipfile

NAME = "shattered_void"
TITLE = "Shattered Void"
SOURCE = "q3tourney6"
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.dont_write_bytecode = True
from breakable import Brush, breakable  # noqa: E402

PAK0 = os.path.join(HERE, "..", "..", "game", "baseq3", "pak0.pk3")


# The skull lamp hangs on the east side of the crusher in id's map. Here it's not a part
# of the map: there are two, and they turn and repair the map (misc_repairskull, see
# g_skull.c). The light it gives stays, with a twin on the west.
LAMP_BOX = ((1000, 200, 460), (1110, 470, 720))


def in_lamp_box(points):
    return all(LAMP_BOX[0][k] <= p[k] <= LAMP_BOX[1][k] for p in points for k in range(3))


SKULL_MIDDLE = (1070, 343, 640)         # what it turns around, in id's map
SKULLS = ((1100, 343, 640, 180), (564, 343, 640, 0))    # where they are now (a bit further from the crusher), and yaw


def write_skull(path, surfaces):
    """For cg_skull.c: number of surfaces, then for each its shader (64 bytes), number of
    corners and of indexes; the corners (place, texture, color), looking along x; the indexes."""
    assert len(surfaces) == 5, "where is the skull lamp?"
    with open(path, "wb") as f:
        f.write(struct.pack("<i", len(surfaces)))
        for sh, vs, idx in surfaces:
            f.write(struct.pack("<64s2i", sh.split("/")[-1].encode(), len(vs), len(idx)))
            for v in vs:
                c = v[10:13]                    # as bright as the engine makes it: 4 times, but keep the color
                scale = min(4, 255 / max(1, *c))
                f.write(struct.pack("<5f4B", SKULL_MIDDLE[0] - v[0], SKULL_MIDDLE[1] - v[1], v[2] - SKULL_MIDDLE[2],
                                    v[3], v[4], *(int(x * scale) for x in c), 255))
            f.write(struct.pack("<%di" % len(idx), *idx))


def write_obj(path, surfaces):
    lines, nv = ["# id's q3tourney6 decorations, rebuilt from your pak0 (never commit)"], 0
    for sh, verts, idx in surfaces:
        lines.append("usemtl " + sh)
        # the .obj loader treats y as up and turns (x, y, z) into (x, -z, y),
        # so write (x, z, -y) to get the original orientation back
        for v in verts:
            lines.append("v %f %f %f" % (v[0], v[2], -v[1]))
            lines.append("vt %f %f" % (v[3], 1.0 - v[4]))
            lines.append("vn %f %f %f" % (v[7], v[9], -v[8]))
        for k in range(0, len(idx), 3):
            a, b, c = (nv + idx[k + j] + 1 for j in range(3))
            lines.append("f %d/%d/%d %d/%d/%d %d/%d/%d" % (a, a, a, c, c, c, b, b, b))
        nv += len(verts)
    open(path, "w").write("\n".join(lines) + "\n")


def portal_discs():
    """The teleporters of q3ctf4: a square with id's spinning disc on it. See portals()"""
    out = []
    h = PORTAL_SIZE / 2
    for shader, y, way in (("textures/ctf/blue_telep", PORTAL_Y, 1), ("textures/ctf/red_telep", 2 * GAP_MIDDLE - PORTAL_Y, -1)):
        out.append((shader, [(PORTAL_X + way * dx * h, y, LEVEL_TOP + 3 + h + dz * h, (1 - dx) / 2, (1 - dz) / 2, 0, 0, 0, way, 0)
                             for dx, dz in ((1, 1), (-1, 1), (-1, -1), (1, -1))], (0, 1, 2, 0, 2, 3)))
    return out


def bake_models(bsp, text):
    """id's decorations (lamps, spotlights, teleporter, jets) only exist baked
    into the original map: the .md3 files were never shipped. Take those
    triangles out of the original map into an .obj in the build folder and
    put one misc_model in place of the 12 that can't be found."""
    d = bsp
    lump = lambda i: struct.unpack_from("<ii", d, 8 + i * 8)
    o, l = lump(1)
    shaders = [d[o + i * 72:o + i * 72 + 64].split(b"\0")[0].decode() for i in range(l // 72)]
    vo, _ = lump(10)
    io_, _ = lump(11)
    mo, _ = lump(7)
    first_surf, num_surf = struct.unpack_from("<2i", d, mo + 24)       # world model only
    so, _ = lump(13)
    surfaces, skull = [], []
    for i in range(first_surf, first_surf + num_surf):
        f = struct.unpack_from("<12i", d, so + i * 104)
        shader, typ, fv, nverts, fi, nidx = f[0], f[2], f[3], f[4], f[5], f[6]
        if typ != 3 or not shaders[shader].lower().startswith("models/"):
            continue
        verts = [struct.unpack_from("<10f", d, vo + (fv + k) * 44) for k in range(nverts)]
        idx = struct.unpack_from("<%di" % nidx, d, io_ + fi * 4)
        if in_lamp_box(verts):
            skull.append((shaders[shader], [struct.unpack_from("<10f4B", d, vo + (fv + k) * 44) for k in range(nverts)], idx))
        else:
            if in_room(verts):
                verts = [(v[0] - ROOM_OUT,) + v[1:] for v in verts]
            surfaces.append((shaders[shader], verts, idx))
    # mirrored twins of the decorations, unless the twin is already there
    centre = lambda vs: tuple(round(sum(v[a] for v in vs) / len(vs)) for a in range(3))
    have = {(sh, len(vs), centre(vs)) for sh, vs, ix in surfaces}
    for sh, vs, ix in list(surfaces):
        mv = [(mx(v[0]),) + tuple(v[1:7]) + (-v[7],) + tuple(v[8:10]) for v in vs]
        if max(v[0] for v in vs) <= MIRROR_X and (sh, len(mv), centre(mv)) not in have:
            surfaces.append((sh, mv, tuple(ix[k + j] for k in range(0, len(ix), 3) for j in (0, 2, 1))))
    folder = os.path.join(os.environ["Q3FS"], "shatteredvoid", "models", NAME)
    os.makedirs(folder, exist_ok=True)
    write_skull(os.path.join(folder, "skull.dat"), skull)
    write_obj(os.path.join(folder, "decorations.obj"), surfaces)
    write_obj(os.path.join(folder, "portals.obj"), portal_discs())
    # drop the misc_models whose files don't exist, add one for the .obj
    text = re.sub(r'// entity \d+\n\{[^{}]*"classname" "misc_model"[^{}]*\}\n', "", text)
    return text + '{\n"classname" "misc_model"\n"origin" "0 0 0"\n"model" "models/%s/decorations.obj"\n}\n' % NAME


# ---------------------------------------------------------------------------
# Mirror: everything west of the crusher gets a mirrored twin on the east, so
# the crusher (centred on x = MIRROR_X) becomes the centre of the map.
# ---------------------------------------------------------------------------
MIRROR_X = 832.0
SUFFIX = "_m"                      # added to target names/teams of the twins
# ---------------------------------------------------------------------------
# What is where. Each base has 3 rows of 8 pillars; a position is a row (letter)
# and the gap between two pillars (number, 1 = west end):
#   north base: A (back wall), B, C (front)    south base: D (front), E, F (back)
# So C1 is straight across from D1. A4 and F4 are where the teleporters come out.
# ---------------------------------------------------------------------------
COLUMN_X = [80, 326, 576, 832, 1088, 1338, 1584]
ROW_Y = {"A": 1856, "B": 1620, "C": 1392, "D": -688, "E": -908, "F": -1152}
# id's own gun spots are a bit in front of or behind the middle of the row
SPOT_Y = {"C1": 1296, "C7": 1296, "D1": -592, "D7": -592,
          "C3": 1464, "C5": 1464, "D3": -760, "D5": -760}

# The lower level under each base has 10 spots, spread out so that they aren't in a line:
# G under the south base (these numbers), H the same under the north one. Spots 1-5 make a
# W from west to east round the middle, 6-10 are in between. Not near the railings.
# Keep clear of the pillars (x 416 and 1248, y -1056 and -720) and the portal (832, -1128).
LOWER_XY = [(540, -740), (680, -950), (832, -780), (984, -950), (1124, -740),
            (520, -900), (700, -690), (832, -640), (964, -690), (1144, -900)]
LOWER_Z = -176

# ---------------------------------------------------------------------------
# Every kind of gun has its own part of the map, and every gun its own spot there
# that never changes. A NEW GUN: just add it to the end of a theme, the rest goes
# by itself (the build stops if a gun is in no theme):
#  - it gets the next free spot on the list of that theme, on both bases
#  - no free spot left: the last guns take turns in the spots there are
#  - the first `always` spots are never empty: too few guns, and they repeat
# The north list goes the other way round, so that the bases are equally good.
# ---------------------------------------------------------------------------
THEMES = [
    {"name": "explosives, at the ends of each base",
     "guns": "weapon_rocketlauncher weapon_mirv",
     "south": "D1 D7 E2 E6", "north": "C7 C1 B6 B2", "always": 2},
    {"name": "aiming, in the middle of each base",
     "guns": "weapon_railgun",
     "south": "D3 D5 E4", "north": "C5 C3 B4", "always": 2},
    {"name": "gadgets, on the lower levels",
     "guns": "weapon_grapplinghook weapon_freezegun weapon_swapgun weapon_smokelauncher weapon_mines",
     "south": "G1 G2 G3 G4 G5 G6 G7 G8 G9 G10", "north": "H5 H4 H3 H2 H1 H10 H9 H8 H7 H6", "always": 0},
]
# not in a theme: the BFG and lightning gun are on the crusher (CRUSHER), the others aren't on this map
NO_THEME = """weapon_bfg weapon_gauntlet weapon_machinegun weapon_shotgun weapon_grenadelauncher
    weapon_lightning weapon_plasmagun weapon_nailgun weapon_prox_launcher weapon_chaingun""".split()


def deal_guns():
    """-> {spot: "gun" or "gun gun ..." (those take turns)}"""
    out = {}
    for theme in THEMES:
        guns = theme["guns"].split()
        for base in ("south", "north"):
            spots = theme[base].split()
            for i in range(max(len(guns), theme["always"])):
                spot, gun = spots[i % len(spots)], guns[i % len(guns)]
                out[spot] = out[spot] + " " + gun if spot in out else gun
    themed = " ".join(t["guns"] for t in THEMES).split()
    with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "../ioq3/code/game/bg_misc.c"), encoding="latin1") as f:
        every = set(re.findall(r'^\s*"(weapon_\w+)"', f.read(), re.M))
    lost = sorted(every - set(themed) - set(NO_THEME))
    wrong = sorted(set(themed) - every)
    if lost or wrong or len(themed) != len(set(themed)):
        sys.exit("shattered_void.py, THEMES: " + (
            "put these new guns in a theme (or in NO_THEME): " + " ".join(lost) if lost else
            "there is no gun called " + " ".join(wrong) if wrong else "a gun is in there twice"))
    return out


SPOTS = deal_guns()
CRUSHER = "weapon_bfg weapon_lightning"  # these take turns on the crusher
MEGA = "item_health_mega item_quad"     # the walled rooms halfway take turns between these
BACK = "holdable_medkit item_haste"     # behind the portal of each lower level these take turns
BACK_Y = -1390                          # (south one)
BACK_HEALTH = 80                        # a health on either side of it, this far away
HEALTH = "A1 A7 F1 F7"             # two small healths each, like id's in A3
# id's items that are taken out (the guns are put back by SPOTS)
REMOVE = {"weapon_railgun", "weapon_rocketlauncher", "ammo_bfg", "ammo_rockets", "ammo_bullets"}


def spot_xyz(spot):
    n = int(spot[1:]) - 1
    if spot[0] in "GH":
        x, y = LOWER_XY[n]
        return x, y if spot[0] == "G" else 2 * GAP_MIDDLE - y, LOWER_Z
    return (*spot_xy(spot), 24)


def spot_xy(spot):
    return COLUMN_X[int(spot[1]) - 1], SPOT_Y.get(spot, ROW_Y[spot[0]])


def mx(x):
    return 2 * MIRROR_X - x


PT = re.compile(r"\(\s*([-\d.e]+)\s+([-\d.e]+)\s+([-\d.e]+)\s*\)")
NUM = r"([-\d.e]+)"
FACE = re.compile(r"^(\s*)\(([^)]*)\)\s*\(([^)]*)\)\s*\(([^)]*)\)\s+(\S+)\s+" + r"\s+".join([NUM] * 5) + r"(.*)$")


def parse(text):
    """-> list of entities [{"keys": [(k, v)], "brushes": [[lines]]}]"""
    ents, depth, cur, buf = [], 0, None, []
    for ln in text.split("\n"):
        st = ln.strip()
        if not st or st.startswith("//"):
            continue
        if st == "{":
            depth += 1
            if depth == 1:
                cur = {"keys": [], "brushes": []}
            elif depth == 2:
                buf = []
            else:
                buf.append(ln)
        elif st == "}":
            depth -= 1
            if depth == 0:
                ents.append(cur)
            elif depth == 1:
                cur["brushes"].append(buf)
            else:
                buf.append(ln)
        elif depth == 1:
            m = re.match(r'"([^"]*)"\s+"([^"]*)"', st)
            cur["keys"].append((m.group(1), m.group(2)))
        else:
            buf.append(ln)
    return ents


def write(ents):
    out = []
    for i, e in enumerate(ents):
        out += ["// entity %d" % i, "{"] + ['"%s" "%s"' % kv for kv in e["keys"]]
        for b in e["brushes"]:
            out += ["{"] + b + ["}"]
        out.append("}")
    return "\n".join(out) + "\n"


def xrange_(brush):
    pts = re.findall(r"\(\s*([-\d.e]+)\s+[-\d.e]+\s+[-\d.e]+", "\n".join(brush))
    xs = [float(x) for x in pts]
    return min(xs), max(xs)


def plane_key(brush):
    """brush -> frozenset of its planes, to spot a brush that is already there"""
    if any("patchDef" in ln for ln in brush):
        return ("patch", frozenset(tuple(round(float(v)) for v in m) for m in
                                   re.findall(r"\(\s*([-\d.e]+)\s+([-\d.e]+)\s+([-\d.e]+)\s+[-\d.e]+\s+[-\d.e]+\s*\)",
                                              "\n".join(brush))))
    planes = set()
    for ln in brush:
        p = [tuple(float(v) for v in m.groups()) for m in PT.finditer(ln)][:3]
        if len(p) < 3:
            continue
        a = [p[0][k] - p[1][k] for k in range(3)]
        b = [p[2][k] - p[1][k] for k in range(3)]
        n = [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]
        ln_ = sum(v * v for v in n) ** 0.5
        n = [v / ln_ for v in n]
        planes.add(tuple(round(v, 2) for v in n) + (round(sum(n[k] * p[1][k] for k in range(3)), 0),))
    return frozenset(planes)


def tex_axis(normal):
    """Quake 3's TextureAxisFromPlane: 0 = floor/ceiling, 1 = x wall, 2 = y wall"""
    axes = [((0, 0, 1), 0), ((0, 0, -1), 0), ((1, 0, 0), 1), ((-1, 0, 0), 1), ((0, 1, 0), 2), ((0, -1, 0), 2)]
    best, kind = 0, 0
    for a, k in axes:
        dot = sum(a[i] * normal[i] for i in range(3))
        if dot > best:
            best, kind = dot, k
    return kind


def mirror_face(ln):
    m = FACE.match(ln)
    if not m:
        return ln
    ind, p1, p2, p3, tex = m.group(1), m.group(2), m.group(3), m.group(4), m.group(5)
    ss, st, rot, sx, sy = (float(m.group(i)) for i in range(6, 11))
    rest = m.group(11)
    pts = [[float(v) for v in q.split()] for q in (p1, p2, p3)]
    a = [pts[0][k] - pts[1][k] for k in range(3)]
    b = [pts[2][k] - pts[1][k] for k in range(3)]
    n = [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]
    if tex_axis(n) != 1:
        # the texture's s axis runs along x: flip it so the twin is a true mirror image
        import math
        th = math.radians(rot)
        ss = ss + 2 * MIRROR_X * math.cos(th) / sx if sx else ss
        st = st + 2 * MIRROR_X * math.sin(th) / sy if sy else st
        rot, sx = -rot, -sx
    mp = [(mx(q[0]), q[1], q[2]) for q in pts][::-1]      # reversed order keeps it facing out
    f = lambda q: "( %.3f %.3f %.3f )" % q
    return "%s%s %s %s %s %.8f %.8f %.8f %.8f %.8f%s" % (ind, f(mp[0]), f(mp[1]), f(mp[2]), tex, ss, st, rot, sx, sy, rest)


def mirror_brush(brush):
    if any("patchDef" in ln for ln in brush):
        out = []
        for ln in brush:
            cps = re.findall(r"\(\s*[-\d.e]+\s+[-\d.e]+\s+[-\d.e]+\s+[-\d.e]+\s+[-\d.e]+\s*\)", ln)
            if len(cps) > 0 and ln.strip().startswith("( (") or (len(cps) > 1):
                row = []
                for c in cps:
                    v = [float(x) for x in c.strip("() ").split()]
                    row.append("( %.3f %.3f %.3f %.6f %.6f )" % (mx(v[0]), v[1], v[2], v[3], v[4]))
                lead = ln[:len(ln) - len(ln.lstrip())]
                out.append(lead + "( " + " ".join(row[::-1]) + " )")
            else:
                out.append(ln)
        return out
    return [mirror_face(ln) for ln in brush]


def stretch_brush(brush, xmin, xmax):
    """A map-wide brush (sky, floor of the void, death zone): make it reach the
    mirrored edge of the map too."""
    new = 2 * MIRROR_X - xmin
    def fix(m):
        x = float(m.group(1))
        return "( %.3f %s %s )" % (new if abs(x - xmax) < 0.5 else x, m.group(2), m.group(3))
    return [PT.sub(fix, ln) for ln in brush]


def mirror_keys(keys, renamed):
    out = []
    for k, v in keys:
        if k == "origin":
            x, y, z = (float(c) for c in v.split())
            v = "%g %g %g" % (mx(x), y, z)
        elif k == "angle" and float(v) >= 0:
            v = "%g" % ((180 - float(v)) % 360)
        elif k == "angles":
            p, yw, r = (float(c) for c in v.split())
            v = "%g %g %g" % (p, (180 - yw) % 360, -r)
        elif k == "targetname" or (k == "target" and v in renamed) or k == "team":
            v = v + SUFFIX
        elif k == "phase":
            v = "%g" % ((float(v) + 0.5) % 1)
        out.append((k, v))
    cls = dict(keys).get("classname", "")
    flags = int(dict(keys).get("spawnflags", "0"))
    if cls in ("func_bobbing", "func_pendulum") and flags & 1 and "phase" not in dict(keys):
        out.append(("phase", "0.5"))        # x-axis bobbing: move opposite to the original
    return out


def brush_box(brush):
    """[lowest corner, highest corner] of a boxy brush, from its planes that face along x, y, z"""
    lo, hi = [None] * 3, [None] * 3
    for p in plane_key(brush):
        if p == "patch" or p[0] == "patch" or len(p) != 4:
            return None
        for k in range(3):
            if p[k] > 0.99:
                hi[k] = p[3]
            elif p[k] < -0.99:
                lo[k] = -p[3]
    return [lo, hi] if None not in lo + hi else None


def brush_in_lamp_box(brush):
    box = brush_box(brush)
    return box is not None and in_lamp_box(box)


def mirror_map(text):
    ents = parse(text)
    world, rest = ents[0], ents[1:]
    # world brushes
    have = {plane_key(b) for b in world["brushes"]}
    new_world = []
    for b in world["brushes"]:
        lo, hi = xrange_(b)
        sky = any("skies/" in ln for ln in b)
        if lo >= MIRROR_X - 0.5 and sky:
            continue                                   # old east wall of the sky box
        if hi <= MIRROR_X + 0.5:
            new_world.append(b)
            mb = mirror_brush(b)
            if plane_key(mb) not in have:
                new_world.append(mb)
        elif lo < MIRROR_X - 1000:
            new_world.append(stretch_brush(b, lo, hi))
        else:
            new_world.append(b)                        # the crusher area: stays single
            # (3 points per face can lie outside the brush, so look at the box around it)
            if brush_in_lamp_box(b):
                new_world.append(mirror_brush(b))
    world["brushes"] = new_world
    # other entities
    def where(e):
        if e["brushes"]:
            r = [xrange_(b) for b in e["brushes"]]
            return min(a for a, _ in r), max(b for _, b in r)
        o = dict(e["keys"]).get("origin")
        if o is None:
            return None, None
        x = float(o.split()[0])
        return x, x
    to_mirror = []
    for e in rest:
        lo, hi = where(e)
        if lo is None or dict(e["keys"]).get("model", "").startswith("models/%s/" % NAME):
            continue                                   # decorations: mirrored in bake_models
        if e["brushes"]:
            if hi <= MIRROR_X + 0.5:
                to_mirror.append(e)
            elif lo < MIRROR_X - 1000:
                e["brushes"] = [stretch_brush(b, lo, hi) for b in e["brushes"]]
        elif hi < MIRROR_X - 16:
            to_mirror.append(e)
        elif in_lamp_box([[float(c) for c in dict(e["keys"])["origin"].split()]]):
            to_mirror.append(e)                        # the skull lamp's light
    # skip point entities whose twin is already there (decorations round the crusher)
    def twin_exists(e):
        if e["brushes"]:
            return False
        k = dict(e["keys"])
        x, y, z = (float(c) for c in k["origin"].split())
        for o in rest:
            ko = dict(o["keys"])
            if ko.get("classname") == k.get("classname") and "origin" in ko and not o["brushes"]:
                ox, oy, oz = (float(c) for c in ko["origin"].split())
                if abs(ox - mx(x)) < 4 and abs(oy - y) < 4 and abs(oz - z) < 4:
                    return True
        return False
    to_mirror = [e for e in to_mirror if not twin_exists(e)]
    # Trigger links: a name shared with something that stays single (like the
    # crusher's "t180", also used by a relay) is not mirrored, and neither is
    # anything only set off by such things. Twins of buttons then keep firing
    # the one crusher.
    changed = True
    while changed:
        changed = False
        ids = {id(e) for e in to_mirror}
        for e in list(to_mirror):
            tn = dict(e["keys"]).get("targetname")
            if not tn:
                continue
            holders = [o for o in rest if dict(o["keys"]).get("targetname") == tn]
            callers = [o for o in rest if dict(o["keys"]).get("target") == tn]
            if any(id(o) not in ids for o in holders) or (callers and all(id(o) not in ids for o in callers)):
                to_mirror.remove(e)
                changed = True
    renamed = {dict(e["keys"])["targetname"] for e in to_mirror if "targetname" in dict(e["keys"])}
    twins = [{"keys": mirror_keys(e["keys"], renamed), "brushes": [mirror_brush(b) for b in e["brushes"]]}
             for e in to_mirror]
    twins = [e for e in twins if dict(e["keys"])["classname"] not in REMOVE]
    rest = [e for e in rest if dict(e["keys"])["classname"] not in REMOVE]
    print("mirror: %d world brushes, %d entities (%d mirrored)" % (len(new_world), len(rest) + len(twins), len(twins)))
    return write([world] + rest + twins)


# ---------------------------------------------------------------------------
# Tunnel over the moving platforms. They run north-south in a lane next
# to the bases (x -428 to -168) and pass a deck with a mega health and a
# teleporter halfway (id's deck, moved ROOM_OUT to the west). The lane is a tunnel with a door at each end, the deck is
# a closed room. The bottom of the lane stays open, so if you miss the platform
# you fall out of the map, as always. Built on the west side; mirror_map()
# makes the east one.
# ---------------------------------------------------------------------------
T_WALL = "base_wall/metalfloor_wall_15"
T_ROOF = "minimods/slideroof"      # nobody can stand on it (PM_GroundTrace)
T_TRIM = "base_trim/dirty_pewter"
DETAIL = 134217728
ROOF_SLOPE = 1.5                   # rise per unit: 56 degrees, 46 is the most you can walk on


def solid(inside, *faces):
    """A brush: faces are (three points, texture), turned to face away from `inside`."""
    out = ["{"]
    for (p, q, r), tex in faces:
        a = [p[k] - q[k] for k in range(3)]
        b = [r[k] - q[k] for k in range(3)]
        n = [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]
        if sum(n[k] * (inside[k] - q[k]) for k in range(3)) > 0:
            p, r = r, p
        out.append("( %g %g %g ) ( %g %g %g ) ( %g %g %g ) " % (*p, *q, *r) + tex + " 0 0 0 0.5 0.5 %d 0 0" % DETAIL)
    return "\n".join(out + ["}"])


def block(x1, y1, z1, x2, y2, z2, tex=T_WALL):
    mid = ((x1 + x2) / 2, (y1 + y2) / 2, (z1 + z2) / 2)
    return solid(mid,
                 (((x1, y1, z1), (x1, y2, z1), (x1, y1, z2)), tex), (((x2, y1, z1), (x2, y2, z1), (x2, y1, z2)), tex),
                 (((x1, y1, z1), (x2, y1, z1), (x1, y1, z2)), tex), (((x1, y2, z1), (x2, y2, z1), (x1, y2, z2)), tex),
                 (((x1, y1, z1), (x2, y1, z1), (x1, y2, z1)), tex), (((x1, y1, z2), (x2, y1, z2), (x1, y2, z2)), tex))


def roof(x1, y1, x2, y2, z, hips="nsew"):
    """Steep roof on a rectangle; sides not in `hips` are straight walls."""
    top = z + ROOF_SLOPE * min(x2 - x1, y2 - y1) / 2
    run = (top - z) / ROOF_SLOPE
    faces = [(((x1, y1, z), (x2, y1, z), (x1, y2, z)), T_WALL)]
    for side, a, b, dx, dy in (("w", (x1, y1), (x1, y2), run, 0), ("e", (x2, y1), (x2, y2), -run, 0),
                               ("s", (x1, y1), (x2, y1), 0, run), ("n", (x1, y2), (x2, y2), 0, -run)):
        if side not in hips:
            dx = dy = 0
        faces.append((((*a, z), (*b, z), (a[0] + dx, a[1] + dy, top)), T_ROOF if side in hips else T_WALL))
    return solid(((x1 + x2) / 2, (y1 + y2) / 2, z + 1), *faces)


# Two platforms side by side, each as big as id's one: that one stays where it is, the
# other is west of it, and the deck makes room (ROOM_OUT). One is
# always at the other end from its twin. Landings at both ends of the lane reach
# across it, so you can step on whichever is there.
P_MID, P_APART = -298, 66               # middle of the lane, and how far the platforms are from it
ROOM_OUT = 132                          # how far id's deck with the teleporter moves outward
ROOM_BOX = ((-606, 188, -280), (-303, 452, 310))    # everything of id's in here moves along
P_HEIGHT = 1124                         # id's: 1224; stops short of the landings
LANDING = 104


def move_brush(brush, fx):
    return [PT.sub(lambda m: "( %.3f %s %s )" % (fx(float(m.group(1))), m.group(2), m.group(3)), ln) for ln in brush]


def is_platform(ent, height):
    k = dict(ent["keys"])
    return k.get("classname") == "func_bobbing" and k.get("height") == str(height)


def base_platform(ents):
    """id's platform is the one next to the base."""
    for e in ents:
        if is_platform(e, 1224):
            e["keys"] = [(k, str(P_HEIGHT) if k == "height" else v) for k, v in e["keys"]]


def in_room(points):
    return all(ROOM_BOX[0][k] <= p[k] <= ROOM_BOX[1][k] for p in points for k in range(3))


def room_out(ents):
    """The deck halfway, with everything on it, moves outward: the second platform goes there."""
    out = lambda x: x - ROOM_OUT
    moved = 0
    for e in ents:
        for i, b in enumerate(e["brushes"]):
            shape = Brush(b)
            if shape.ok and in_room([shape.lo, shape.hi]):
                e["brushes"][i] = move_brush(b, out)
                moved += 1
        o = dict(e["keys"]).get("origin")
        if o and not e["brushes"]:
            x, y, z = (float(c) for c in o.split())
            if in_room([(x, y, z)]):
                e["keys"] = [(k, "%g %g %g" % (out(x), y, z) if k == "origin" else v) for k, v in e["keys"]]
                moved += 1
    print("room: moved %d brushes and entities" % moved)


def second_platforms(text):
    """The others, on both sides of the map. Last in the file: the live switch
    knows platforms by their number."""
    new = []
    for e in parse(text):
        if is_platform(e, P_HEIGHT):
            west = xrange_(e["brushes"][0])[0] < MIRROR_X
            d = -2 * P_APART if west else 2 * P_APART
            new.append({"keys": e["keys"] + [("phase", "0.5")],
                        "brushes": [move_brush(b, lambda x: x + d) for b in e["brushes"]]})
    assert len(new) == 2
    return text + write(new)


def tunnel():
    """Open-topped walls along the moving platform. -> (world brushes, light entities)"""
    west, east = P_MID - 138, -160                   # inner faces: 8 units from the platform
    south, north = -1008, 1648                # inner ends: 8 units past the platform's stops
    r_south, r_north, r_west = 192, 448, -604 - ROOM_OUT      # the room around the deck
    low, floor, top = -64, 0, 128           # every wall is equally high
    door = 248
    ew, ns = "ns", "we"                       # which sides of a ridge slope: walls running east-west, north-south
    b = [
        # lane: west wall, ends
        block(west - 8, south - 8, low, west, r_south - 8, top), block(west - 8, r_north + 8, low, west, north + 8, top),
        block(west, south - 8, low, east + 8, south, top), block(west, north, low, east + 8, north + 8, top),
        # lane, east wall: stands on the edge of the bases (id's floor is there already), hangs down between them
        block(east, south + door, floor, east + 8, -448, top), block(east, -448, low, east + 8, r_south - 8, top),
        block(east, r_north + 8, low, east + 8, 1152, top), block(east, 1152, floor, east + 8, north - door, top),
        # room: walls, and floor behind the deck
        block(r_west - 8, r_south - 8, low, west, r_south, top), block(r_west - 8, r_north, low, west, r_north + 8, top),
        block(r_west - 8, r_south, low, r_west, r_north, top), block(east, r_south - 8, low, east + 8, r_north + 8, top),
        block(r_west, r_south, low, west - 4, r_north, -13, T_TRIM),
        # landings, level with the platforms
        block(west, south, -48, east, south + LANDING, -8, T_TRIM), block(west, north - LANDING, -48, east, north, -8, T_TRIM),
        # A sharp steep ridge on every wall, so nobody can stand there. One piece
        # per straight wall: you would get stuck in a dip between two.
        roof(west - 8, south - 8, west, r_south - 8, top, ns), roof(west - 8, r_north + 8, west, north + 8, top, ns),
        roof(west - 8, south - 8, east + 8, south, top, ew), roof(west - 8, north, east + 8, north + 8, top, ew),
        roof(east, south + door, east + 8, north - door, top, ns),
        roof(r_west - 8, r_south - 8, west, r_south, top, ew), roof(r_west - 8, r_north, west, r_north + 8, top, ew),
        roof(r_west - 8, r_south - 8, r_west, r_north + 8, top, ns),
    ]
    lights = [(P_MID, y, 104, 150) for y in range(-900, 100, 200)] + [(P_MID, y, 104, 150) for y in range(540, 1600, 200)]
    lights += [(P_MID, 320, 270, 220), (-420 - ROOM_OUT, 320, 270, 220)]
    return b, ['{\n"classname" "light"\n"origin" "%d %d %d"\n"light" "%d"\n"_color" "1 0.85 0.65"\n}' % l for l in lights]


def add_tunnel(text):
    ents = parse(text)
    base_platform(ents)
    room_out(ents)
    brushes, lights = tunnel()
    ents[0]["brushes"] += parse("{\n" + "\n".join(brushes) + "\n}\n")[0]["brushes"]
    return write(ents) + "\n".join(lights) + "\n"


# ---------------------------------------------------------------------------
# A lower level under each base, sticking out behind it, as high as id's platforms with
# the jump pads in the middle. It joins on to those: you walk across, and their
# pads bring you up again. Made for the south base; the north one is mirrored.
# ---------------------------------------------------------------------------
LEVEL_X, LEVEL_Y, LEVEL_TOP = (272, 1392), (-1600, -532), -200   # the base ends at y -1184: you can drop onto the back
BASE_BOTTOM = -64
GAP_MIDDLE = 352                        # halfway between the bases
LEVEL_FLOOR = "base_floor/diamond2c"
LEVEL_PILLAR = "base_wall/metalfloor_wall_15"
T_RAIL = "base_trim/pewter_shiney"


RAIL_HEIGHT = 34                        # a jump reaches 45, a step 18


def railing(x1, y1, x2, y2, z):
    """Posts and two bars from one point to another, along x or y. -> boxes"""
    out = []
    for low, high, half in ((14, 18, 2), (RAIL_HEIGHT - 5, RAIL_HEIGHT, 4)):
        dx, dy = (0, half) if y1 == y2 else (half, 0)
        out.append((x1 - dx, y1 - dy, z + low, x2 + dx, y2 + dy, z + high, T_RAIL))
    n = max(1, round((x2 - x1 + y2 - y1) / 112))
    for i in range(n + 1):
        x, y = x1 + (x2 - x1) * i / n, y1 + (y2 - y1) * i / n
        out.append((x - 5, y - 5, z, x + 5, y + 5, z + RAIL_HEIGHT + 2, T_TRIM))
    return out


def lower_levels(text):
    ents = parse(text)
    (x1, x2), (y1, y2), z = LEVEL_X, LEVEL_Y, LEVEL_TOP
    boxes = [(x1 + 16, y1 + 16, z - 16, x2 - 16, y2, z, LEVEL_FLOOR),
             (x1, y1, z - 24, x1 + 16, y2, z, T_TRIM), (x2 - 16, y1, z - 24, x2, y2, z, T_TRIM),
             (x1 + 16, y1, z - 24, x2 - 16, y1 + 16, z, T_TRIM),
             (x1 + 64, y1 + 64, z - 40, x2 - 64, y2 - 64, z - 16, T_TRIM)]
    # it hangs from the base by these
    for x in (416, 1248):
        for y in (-1056, -720):             # (the back sticks out from under the base)
            boxes.append((x - 24, y - 24, z, x + 24, y + 24, BASE_BOTTOM, LEVEL_PILLAR))
            boxes.append((x - 32, y - 32, z, x + 32, y + 32, z + 12, T_TRIM))
    # all round, except where the platforms with the jump pads join on (x 444-708, 956-1220)
    w, e, s, n = x1 + 8, x2 - 8, y1 + 8, y2 - 8
    for a in ((w, s, w, n), (e, s, e, n), (w, s, e, s), (w, n, 439, n), (713, n, 951, n), (1225, n, e, n)):
        boxes += railing(*a, z)
    lights = [(x, y) for x in (336, 584, 832, 1080, 1328) for y in (-1480, -1300, -1100, -880, -620)]
    new, more = [], ""
    for flip in (False, True):
        fy = (lambda y: 2 * GAP_MIDDLE - y) if flip else (lambda y: y)
        for bx1, by1, bz1, bx2, by2, bz2, tex in boxes:
            new.append(block(bx1, min(fy(by1), fy(by2)), bz1, bx2, max(fy(by1), fy(by2)), bz2, tex))
        for x, y in lights:
            more += '{\n"classname" "light"\n"origin" "%d %d %d"\n"light" "110"\n"_color" "1 0.85 0.65"\n}\n' % (x, fy(y), z + 100)
    ents[0]["brushes"] += parse("{\n" + "\n".join(new) + "\n}\n")[0]["brushes"]
    return write(ents) + more


# A teleporter at the back of each lower level, under the edge of the base, to the one of the other
# base, like in q3ctf4: blue in the south, red in the north (portal_discs()). You come out in
# front of it, facing the level. The disc isn't a part of any section, so it can't break.
PORTAL_X, PORTAL_Y = 832, -1128
PORTAL_SIZE = 128                       # twice that in q3ctf4: this fits under the base


def portals(text):
    more = '{\n"classname" "misc_model"\n"origin" "0 0 0"\n"model" "models/%s/portals.obj"\n}\n' % NAME
    x, z = PORTAL_X, LEVEL_TOP
    for here, there, way, color in (("lower_s", "lower_n", 1, "0.4 0.6 1"), ("lower_n", "lower_s", -1, "1 0.4 0.3")):
        y = PORTAL_Y if way > 0 else 2 * GAP_MIDDLE - PORTAL_Y
        more += '{\n"classname" "trigger_teleport"\n"target" "%s"\n%s\n}\n' % (
            there, block(x - 46, y - 8, z, x + 46, y + 8, z + 120, "common/trigger"))
        more += '{\n"classname" "misc_teleporter_dest"\n"targetname" "%s"\n"origin" "%d %d %d"\n"angle" "%d"\n}\n' % (
            here, x, y + way * 80, z + 25, way * 90 % 360)
        more += '{\n"classname" "light"\n"origin" "%d %d %d"\n"light" "150"\n"_color" "%s"\n}\n' % (x, y + way * 60, z + 70, color)
    return text + more


def edits(text):
    """Our changes to the map."""
    text = mirror_map(add_tunnel(text))
    mega = '"classname" "item_health_mega"'
    text = text.replace(mega, mega + '\n"items" "%s"' % MEGA)
    bfg = '"classname" "weapon_bfg"'
    assert text.count(bfg) == 1
    text = text.replace(bfg, bfg + '\n"guns" "%s"' % CRUSHER)
    for spot, guns in SPOTS.items():
        text += '{\n"classname" "%s"\n"origin" "%d %d %d"\n' % (guns.split()[0], *spot_xyz(spot))
        text += '"guns" "%s"\n}\n' % guns if " " in guns else "}\n"
    for spot in HEALTH.split():
        x, y = spot_xy(spot)
        for dx in (-32, 32):
            text += '{\n"classname" "item_health"\n"origin" "%d %d 24"\n}\n' % (x + dx, y)
    for y in (BACK_Y, 2 * GAP_MIDDLE - BACK_Y):
        text += '{\n"classname" "%s"\n"items" "%s"\n"origin" "%d %d %d"\n}\n' % (BACK.split()[0], BACK, PORTAL_X, y, LOWER_Z)
        for dx in (-BACK_HEALTH, BACK_HEALTH):
            text += '{\n"classname" "item_health"\n"origin" "%d %d %d"\n}\n' % (PORTAL_X + dx, y, LOWER_Z)
    for s in SKULLS:
        text += '{\n"classname" "misc_repairskull"\n"origin" "%d %d %d"\n"angle" "%d"\n}\n' % s
    return second_platforms(portals(lower_levels(text)))


out_map, out_shot = sys.argv[1], sys.argv[2]
tmp = tempfile.mkdtemp()
try:
    with zipfile.ZipFile(PAK0) as z:
        with open(os.path.join(tmp, SOURCE + ".bsp"), "wb") as f:
            f.write(z.read("maps/%s.bsp" % SOURCE))
        with open(out_shot, "wb") as f:
            shot = [n for n in z.namelist() if n.lower() == "levelshots/%s.jpg" % SOURCE]
            f.write(z.read(shot[0]))
    subprocess.run([os.environ["Q3MAP2"], "-game", "quake3", "-fs_basepath", os.environ["Q3FS"],
                    "-convert", "-format", "map", os.path.join(tmp, SOURCE + ".bsp")],
                   check=True, stdout=subprocess.DEVNULL)
    text = open(os.path.join(tmp, SOURCE + "_converted.map"), encoding="latin1").read()
    text = bake_models(open(os.path.join(tmp, SOURCE + ".bsp"), "rb").read(), text)
finally:
    shutil.rmtree(tmp)
assert '"message" "The Very End of You"' in text
text = text.replace('"message" "The Very End of You"', '"message" "%s"' % TITLE)     # on the loading screen
text = edits(text)
# the bots' navigation is made from the map in one piece (see src/build.sh)
open(out_map[:-4] + "_whole.map", "w", encoding="latin1").write(text)
ents = parse(text)
breakable(ents, os.path.join(os.environ["Q3FS"], "shatteredvoid", "models", NAME), NAME)
open(out_map, "w", encoding="latin1").write(write(ents))
