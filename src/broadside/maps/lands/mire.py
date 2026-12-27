# The Hag's Mire: a swamp at night, under a green moon. (broadside.py runs this after shore.py, with everything the
# others have: wedge, net, corners, stone, put, winding ...) Made far in front of the shore.
#
#   the hut    stands on two giant chicken legs: g_mire.c makes it get up, walk and sit down somewhere else. It's a
#              thing of its own (func_hut). Nothing else may stand where it goes: x -330 to 330, y -900 to 1080
#   planks     from tree to tree along both sides, from the giant hollow tree in the north to the roof of the crypt
#   ponds      the sea stands in them. It slows you down, and there's somebody in there
ix, iy = 0, 26600                                               # LAND 3 in g_ships.c
me = 5
into = mire = []
M_MUD, M_BARK, M_STONE, M_THATCH, M_BREW, M_MOSS, M_SWAMP, M_CANDLE = (T + n for n in ("m_mud", "m_bark", "m_stone", "m_thatch", "m_brew", "m_moss", "m_swamp", "m_candle"))
taken, lying = [], []
WIDE, LONG = 990, 1950
CELL = 90
SITES = ((0, 135), (-70, 850), (70, -660))                      # (HUT_SITES in bg_public.h)
PONDS = ((400, 690, 170), (-480, 640, 140), (470, -520, 150), (-400, -400, 165), (-400, 130, 105), (400, 130, 105), (300, 1240, 90), (-260, -1010, 60))
OAK, CRYPT = (0, 1430), (0, -1440)
UPTHERE = 190                                                   # the planks between the trees


def shape(x, y):
    return (abs(x / WIDE) ** 3.2 + abs(y / LONG) ** 3.2) ** (1 / 3.2) * (1 + .035 * math.sin(4 * math.atan2(y, abs(x) + 1) + 2))


def ground(x, y):
    r = shape(x, y)
    z = 45 if r < .80 else 45 - 115 * (r - .80) / .20 if r < 1 else -70 - 2200 * (r - 1)
    if r < 1:
        z += (4 * math.sin(x / 90 + 2) * math.cos(y / 75) + 2.5 * math.sin(x / 41 + y / 57)) * min(1, (1 - r) * 5)
        for px, py, pr in PONDS:
            d = math.hypot(x - px, y - py) / pr * (1 + .1 * math.sin(3 * math.atan2(y - py, x - px) + px))
            if d < 1.35:
                z += (-21 - z) * ease((1.35 - d) / .62)
    return z


low = net(ground, CELL)
up = low
for i in range(-13, 13):
    for j in range(-26, 26):
        for t in corners(CELL, i, j):
            z = [ground(*p) for p in t]
            if max(z) > -330:
                wedge(t, z, [min(-335, min(z) - 40)] * 3, M_MUD, CAULK, [CAULK] * 3)
for px, py, pr in PONDS:                                        # green water: only something to see, on the real one
    poly([(ix + px + pr * 1.34 * math.cos(k * math.pi / 8), iy + py + pr * 1.34 * math.sin(k * math.pi / 8)) for k in range(16)], 2, 5, NODRAW, M_SWAMP, NODRAW)
rings = []
for k, (z, far) in enumerate(((-170, 1.03), (-330, 1.17), (-680, 1.32), (-1150, 1.29), (-1700, 1.4), (BOTTOM + 2, 1.6))):
    ring = []
    for i in range(AROUND):
        w = 2 * math.pi * i / AROUND
        x, y = WIDE * math.cos(w), LONG * math.sin(w)
        g = far * (1 + (.035 * math.sin(5 * w + 1.3 * k) + .025 * math.sin(11 * w + 2.2 * k) if k > 1 else 0)) / shape(x, y)
        ring.append((ix + x * g, iy + y * g, z + (50 * math.sin(7 * w + k) if 1 < k < 5 else 0)))
    rings.append(ring)
for a, b in zip(rings, rings[1:]):
    for i in range(AROUND):
        j = (i + 1) % AROUND
        reefs(a[i], a[j], b[i]); reefs(a[j], b[j], b[i])

NODE = lambda x, y, z: NODES.append("%d %d %d 5 0" % (ix + x, iy + y, z + 26))
GREEN, PALE = "0.45 1 0.35", "0.55 0.95 0.68"
for s in (-1, 1):                                               # the piers, as at the other places
    for y in PIERS:
        for x in range(610, 1220, 90):
            taken.append((s * x, y, 60, "a pier"))
        yy = iy + y
        box(ix + s * (EDGE - 240), yy - 45, 230, ix + s * EDGE, yy + 45, 246, BEAM, DECK)
        for x in (EDGE - 26, EDGE - 100, EDGE - 218):
            for d in (-38, 38):
                rod((ix + s * x, yy + d, -700), (ix + s * x, yy + d, 230 if x != EDGE - 218 else 290), 7, 6, M_BARK)
        n, x0 = 26, EDGE - 240
        for k in range(n):
            z = 246 - 8 * (k + 1)
            if z > low(s * (x0 - 14 * k - 7), y) + 1:
                box(ix + s * (x0 - 14 * k), yy - 45, z - 5, ix + s * (x0 - 14 * (k + 1) - 3), yy + 45, z, BEAM, DECK)
        end = (x0 - 14 * n - 4, 246 - 8 * n)
        for d in (-1, 1):
            prism_y(yy + d * 45, yy + d * 51, [(ix + s * (x0 + 4), 249), (ix + s * (x0 + 4), 222), (ix + s * (end[0] + 22), end[1] - 34), (ix + s * end[0], end[1] - 34), (ix + s * end[0], end[1] + 5)], BEAM)
            q = x0 - 14 * 13
            rod((ix + s * q, yy + d * 40, low(s * q, y) - 40), (ix + s * q, yy + d * 40, 246 - 8 * 14 - 4), 7, 6, M_BARK)
            model("pumpkin", ix + s * (EDGE - 220), yy + d * 38, 290, 90 + 90 * s, .8)
        light(ix + s * (EDGE - 230), yy, 330, 170, "1 0.55 0.2")
        for x, z in [(EDGE - 25, 246), (EDGE - 100, 246), (EDGE - 170, 246), (EDGE - 230, 246)] + [(EDGE - 240 - 14 * k, 246 - 8 * k) for k in range(4, 27, 4)]:
            if z > low(s * x, y):
                NODE(s * x, y, z)

# --------------------------------------------------------------------------
# The hut. Everything is made where it sits first
# --------------------------------------------------------------------------
hx, hy = SITES[0]
HFLOOR, HWALL, HOUT = 54, 132, 146
into = hutparts = []
eight = lambda r, off=.5: [(ix + hx + r / math.cos(math.pi / 8) * math.cos((k + off) * math.pi / 4), iy + hy + r / math.cos(math.pi / 8) * math.sin((k + off) * math.pi / 4)) for k in range(8)]
poly(eight(HOUT + 8), HFLOOR - 9, HFLOOR, BEAM, DECK, INSIDE)
poly(eight(112), HFLOOR - 24, HFLOOR - 9, BEAM, BEAM, INSIDE)
for k in range(8):
    w = (k + 1) * math.pi / 4                                   # (the middle of this side)
    ux, uy, vx, vy = math.cos(w), math.sin(w), -math.sin(w), math.cos(w)
    half = HOUT * math.tan(math.pi / 8)

    def panel(a, b, z1, z2, tex=WALL, r1=HOUT - 9, r2=HOUT):
        poly([(ix + hx + r * ux + q * vx, iy + hy + r * uy + q * vy) for r, q in ((r1, a), (r2, a), (r2, b), (r1, b))], z1, z2, tex, scale=.5)
    z0, z1 = HFLOOR, HFLOOR + HWALL
    if k in (3, 7):                                             # doors, to both sides where the ships are
        panel(-half, -37, z0, z1); panel(37, half, z0, z1); panel(-37, 37, z0 + 102, z1)
        for d in (-1, 1):
            panel(d * 40 - 4, d * 40 + 4, z0, z0 + 106, M_BARK, HOUT - 12, HOUT + 4)
        panel(-46, 46, z0 + 102, z0 + 111, M_BARK, HOUT - 12, HOUT + 5)
    elif k in (1, 5):                                           # a window with a cross in it
        panel(-half, half, z0, z0 + 44); panel(-half, half, z0 + 96, z1); panel(-half, -24, z0 + 44, z0 + 96); panel(24, half, z0 + 44, z0 + 96)
        panel(-2, 2, z0 + 44, z0 + 96, BEAM, HOUT - 7, HOUT - 2); panel(-24, 24, z0 + 68, z0 + 72, BEAM, HOUT - 7, HOUT - 2)
        panel(-30, 30, z0 + 39, z0 + 45, M_BARK, HOUT - 13, HOUT + 7)
    else:
        panel(-half, half, z0, z1)
    x, y = eight(HOUT)[k]
    rod((x, y, z0 - 16), (x + 3 * math.sin(k), y + 3 * math.cos(k), z1 + 2), 9, 7, M_BARK, 7)
hz = HFLOOR + HWALL                                             # its roof is a hat, and the point of it hangs over
rod((ix + hx, iy + hy, hz), (ix + hx, iy + hy, hz + 16), 206, 198, M_THATCH, 12, .5)
rod((ix + hx, iy + hy, hz + 16), (ix + hx + 4, iy + hy + 3, hz + 96), 186, 104, M_THATCH, 12, .5)
rod((ix + hx + 4, iy + hy + 3, hz + 92), (ix + hx + 16, iy + hy + 12, hz + 170), 106, 56, M_THATCH, 11, .5)
rod((ix + hx + 16, iy + hy + 12, hz + 166), (ix + hx + 46, iy + hy + 30, hz + 226), 57, 27, M_THATCH, 10, .5)
rod((ix + hx + 45, iy + hy + 29, hz + 223), (ix + hx + 92, iy + hy + 52, hz + 246), 28, 5, M_THATCH, 9, .5)
rod((ix + hx - 78, iy + hy + 70, hz + 60), (ix + hx - 84, iy + hy + 78, hz + 176), 17, 14, M_STONE, 8, .5)      # (smoke: HUT_CHIMNEY in cg_mire.c)
rod((ix + hx - 84, iy + hy + 78, hz + 172), (ix + hx - 84, iy + hy + 78, hz + 182), 19, 19, IRON, 8)
hutmodel = lambda name, x, y, z, yaw=0, scale=1.0: ent("misc_model", origin="%g %g %g" % (ix + hx + x, iy + hy + y, z), angle=yaw, modelscale=scale, model="models/broadside/%s.md3" % name, target="hut",
                                                        **{"_remap%d" % i: "%s;%s" % ("broadside/" + s, "broadside/map_" + s) for i, s in enumerate(MAPPED)})
hutmodel("cauldron", 0, 0, HFLOOR)
poly([(ix + hx + 29 * math.cos((k + .5) * math.pi / 4), iy + hy + 29 * math.sin((k + .5) * math.pi / 4)) for k in range(8)], HFLOOR, HFLOOR + 40, CLIP)
for x, y, r in ((-96, 72, 0), (96, 72, 180), (88, -80, 90), (-90, -78, 40)):
    hutmodel("candles", x, y, HFLOOR, r)
for x, y, z, s in ((60, 100, hz - 2, .8), (-66, -98, hz - 2, .9), (-100, 30, hz - 2, .7)):
    hutmodel("charm", x, y, z, 20, s)
for y in (-1, 1):                                               # at the doors
    for x in (-1, 1):
        hutmodel("pumpkin", x * 164, y * 66, HFLOOR - 8, 90 - 90 * x, .7)
        hutmodel("charm", x * 172, y * 62, hz + 2, 90, .9)
light(ix + hx, iy + hy, HFLOOR + 78, 260, GREEN); light(ix + hx - 70, iy + hy + 60, HFLOOR + 60, 110, "1 0.6 0.25"); light(ix + hx + 70, iy + hy - 60, HFLOOR + 60, 110, "1 0.6 0.25")
for s in (-1, 1):
    light(ix + hx + s * 196, iy + hy, HFLOOR + 70, 130, "1 0.55 0.2")
into = mire
for x, y in SITES:
    taken.append((x, y, 215, "the hut"))


# --------------------------------------------------------------------------
# Trees
# --------------------------------------------------------------------------
def moss(x, y, z, w, h, turn_):
    """Hangs down from a branch"""
    c, s = math.cos(turn_), math.sin(turn_)
    patch([[(ix + x + c * w * k + s * 4 * t, iy + y + s * w * k - c * 4 * t, z - h * t) for k in (-1, 0, 1)] for t in (0, .5, 1)], M_MOSS)


def branch(p, d, l, r, q, deep, made):
    """From p into direction d, and smaller ones from there"""
    pts = [p]
    for k in range(3 if deep else 2):
        d = unit([d[0] + q.uniform(-.42, .42), d[1] + q.uniform(-.42, .42), d[2] + q.uniform(-.18, .34)])
        e = tuple(pts[-1][i] + d[i] * l / 3 for i in range(3))
        r2 = r * .68
        rod(pts[-1], e, r, r2, M_BARK, 6 if r > 6 else 5 if r > 3 else 4, .5, CAULK)
        pts.append(e)
        r = r2
        if deep and k < 2:
            for _ in range(1 + (q.random() < .4)):
                w = q.uniform(0, 2 * math.pi)
                branch(e, unit((d[0] + math.cos(w), d[1] + math.sin(w), d[2] + q.uniform(-.1, .5))), l * .55, r * .72, q, deep - 1, made)
        elif deep:
            made.append(e)


def deadtree(x, y, h, r, seed, lean=0.0, many=5, what="a tree"):
    """A crooked one: bends, forks, and nothing green on it but what hangs down"""
    q = random.Random(seed)
    g = low(x, y)
    w = q.uniform(0, 2 * math.pi)
    p, d = (ix + x, iy + y, g - 30), unit((lean * math.cos(w), lean * math.sin(w), 1))
    for k in range(5):                                          # roots
        a = w + k * 2 * math.pi / 5 + q.uniform(-.3, .3)
        rod((ix + x + r * .4 * math.cos(a), iy + y + r * .4 * math.sin(a), g + r * 1.5), (ix + x + r * 2.5 * math.cos(a), iy + y + r * 2.5 * math.sin(a), g - 8), r * .55, r * .22, M_BARK, 5, .5, CAULK)
    tips = []
    for k in range(5):
        e = tuple(p[i] + d[i] * (h + 30) / 5 for i in range(3))
        r2 = r * (1 - .14 * (k + 1))
        rod(p, e, r * (1 - .14 * k), r2, M_BARK, 8, .5, CAULK)
        if k >= 2:
            for _ in range((many + k) // 4):
                a = q.uniform(0, 2 * math.pi)
                branch(e, unit((math.cos(a), math.sin(a), q.uniform(.1, .7))), h * q.uniform(.34, .52), r2 * .62, q, 1, tips)
        p = e
        d = unit([d[0] + q.uniform(-.24, .24), d[1] + q.uniform(-.24, .24), 1])
    for i, (a, b, c) in enumerate(tips):
        if i % 3 == 0 and c > g + 150:
            moss(a - ix, b - iy, c + 2, q.uniform(16, 30), q.uniform(50, 100), q.uniform(0, 3))
        elif i % 7 == 1 and c > g + 190:
            model("charm", a, b, c, q.uniform(0, 360), q.uniform(.9, 1.4))
    claim(x, y, r + 6, what)


def span(a, b, sag, half=30, rope=True):
    """Boards on ropes, whichever way it goes"""
    l = math.hypot(b[0] - a[0], b[1] - a[1])
    e = ((b[0] - a[0]) / l, (b[1] - a[1]) / l)
    s = (-e[1], e[0])
    n = round(l / 18)
    p = lambda k: tuple(a[i] + (b[i] - a[i]) * k - (4 * sag * k * (1 - k) if i == 2 else 0) for i in range(3))
    q = random.Random(int(l))
    for k in range(n):
        x, y, z = p((k + .5) / n)
        h, t = half + q.uniform(-4, 4), q.uniform(-.05, .05)
        poly([(ix + x + e[0] * u * 7.6 + s[0] * v * h + e[0] * v * t * h, iy + y + e[1] * u * 7.6 + s[1] * v * h + e[1] * v * t * h) for u, v in ((-1, -1), (1, -1), (1, 1), (-1, 1))], z - 4, z, BEAM, DECK)
    if rope:
        for d in (-half, half):
            o = lambda v, h: (ix + v[0] + s[0] * d, iy + v[1] + s[1] * d, v[2] + h)
            for h in (-2, 36):
                c = [p(k / 8) for k in range(9)]
                for u, v in zip(c, c[1:]):
                    rod(o(u, h), o(v, h), 1.8, 1.8, ROPET, 5)
            for k in range(1, 8):
                rod(o(p(k / 8), -2), o(p(k / 8), 35), 1, 1, ROPET, 4)
            for v in (a, b):
                rod(o(v, -26), o(v, 46), 5, 4, M_BARK)
    m = int(l / 62)
    for k in range(m + 1):
        NODE(*p(k / m))


def rim(x, y, z, r, gaps, n=8):
    """A rail round a platform, open where the ways are (degrees)"""
    c = [(ix + x + r * math.cos((k + .5) * 2 * math.pi / n), iy + y + r * math.sin((k + .5) * 2 * math.pi / n)) for k in range(n)]
    for k in range(n):
        a, b = c[k], c[(k + 1) % n]
        rod((*a, z), (*a, z + 34), 3.6, 3, M_BARK, 5)
        if not any(abs(((k + 1) * 360 / n - g + 180) % 360 - 180) < 24 for g in gaps):
            rod((*a, z + 32), (*b, z + 32), 2.4, 2.4, M_BARK, 5)


TREES = ((590, 960), (612, 135), (590, -780))                   # those with a platform round them, on both sides
for s in (-1, 1):
    for m, (x, y) in enumerate(TREES):
        x *= s
        g = low(x, y)
        r = 92
        poly([(ix + x + r * math.cos((k + .5) * math.pi / 4), iy + y + r * math.sin((k + .5) * math.pi / 4)) for k in range(8)], UPTHERE - 9, UPTHERE, BEAM, DECK)
        for k in range(5):
            a = k * 2 * math.pi / 5 + m
            rod((ix + x + 14 * math.cos(a), iy + y + 14 * math.sin(a), UPTHERE - 70), (ix + x + 74 * math.cos(a), iy + y + 74 * math.sin(a), UPTHERE - 9), 6, 5, M_BARK)
        deadtree(x, y, 430 + 30 * m, 26, 50 + 7 * m + s, 0, 6, "a tree with a platform")
        out = {0: [270, 90, 220 if s > 0 else 320], 1: [90, 270], 2: [90, 270, 315 if s < 0 else 225]}[m]
        rim(x, y, UPTHERE, r - 5, out if m else [270, 90, 140 if s > 0 else 40])
        model("pumpkin", ix + x + s * 60, iy + y + 20, UPTHERE, 90 + 90 * s, .9); light(ix + x + s * 50, iy + y + 24, UPTHERE + 44, 190, "1 0.55 0.2")
        for k in range(8):
            NODE(x + 62 * math.cos(k * math.pi / 4), y + 62 * math.sin(k * math.pi / 4), UPTHERE)
    for (xa, ya), (xb, yb) in zip(TREES, TREES[1:]):
        d = 84
        span((s * xa, ya - d, UPTHERE), (s * xb, yb + d, UPTHERE), 14)
    for y, far, d in ((TREES[0][1], 420, 1), (TREES[2][1], -420, -1)):      # and up from the ground
        a, b = (s * 584, y + far, low(s * 584, y + far) + 1), (s * 590, y + d * 84, UPTHERE - 2)
        walk(a, b, 30)
        for k in (.4, .75):
            p = [a[i] + (b[i] - a[i]) * k for i in range(3)]
            for e in (-25, 25):
                rod((ix + p[0] + e, iy + p[1], low(p[0], p[1]) - 30), (ix + p[0] + e, iy + p[1], p[2] - 7), 6, 5, M_BARK)
        for k in range(6):
            taken.append((s * 587, y + d * 84 + (far - d * 84) * k / 5, 48, "a gangway"))

# the giant one is hollow. Stairs in it, a door half way up, and a place to shoot from on top
tx, ty = OAK
tz = low(tx, ty - 60) + 3
TALL, STEPS, SIDES = 330, 24, 12
ring_ = lambda r, n=SIDES, off=.5: [(ix + tx + r * math.cos((k + off) * 2 * math.pi / n), iy + ty + r * math.sin((k + off) * 2 * math.pi / n)) for k in range(n)]
poly(ring_(150), tz - 70, tz, M_MUD, scale=.5)
W0 = 60                                                         # the stairs start there; at 220 degrees they are as high as the planks
last = winding(tx, ty, tz, STEPS, 13, 101, TALL / STEPS, W0, DECK)
MID = tz + TALL / STEPS * 10.5
i_, o_ = ring_(101), ring_(128)
for k in range(SIDES):
    w = (k + 1) * 30
    q = [i_[k], i_[(k + 1) % SIDES], o_[(k + 1) % SIDES], o_[k]]
    holes = []
    if w in (270,):
        holes = [(tz, tz + 112)]                                # the way in: a crack between the roots
    if w == 210:
        holes = [(MID - 8, MID + 96)]
    if w in (30, 120, 330):
        holes = [(tz + 150 + w / 6, tz + 200 + w / 6)]          # knotholes
    z = tz - 20
    for a, b in holes + [(tz + TALL - 10, None)]:
        if a > z + 1:
            poly(q, z, a, M_BARK, scale=.5)
        z = b
for k in range(11):                                             # roots, as thick as a man
    w = math.radians(k * 360 / 11 + 9)
    if abs(math.degrees(w) - 270) < 24:
        continue
    c, s = math.cos(w), math.sin(w)
    r = (150 + 36 * ((k * 7) % 5) / 4) * 1.25
    rod((ix + tx + 116 * c, iy + ty + 116 * s, tz + 118 + 20 * (k % 3)), (ix + tx + r * .92 * c, iy + ty + r * .92 * s, tz + 26), 28, 24, M_BARK, 7, .5)
    rod((ix + tx + r * .88 * c, iy + ty + r * .88 * s, tz + 32), (ix + tx + r * 1.35 * c, iy + ty + r * 1.35 * s, tz - 22), 24, 9, M_BARK, 7, .5)
for k in range(9):                                              # knots and ridges on it
    w = math.radians(k * 40 + 17)
    if min(abs(math.degrees(w) - 270), abs(math.degrees(w) - 214)) < 20:
        continue
    rod((ix + tx + 121 * math.cos(w), iy + ty + 121 * math.sin(w), tz + 60), (ix + tx + 126 * math.cos(w + .12), iy + ty + 126 * math.sin(w + .12), tz + TALL + 34), 16, 11, M_BARK, 6, .5)
poly(ring_(14, 8), tz, tz + TALL, M_BARK, scale=.5)
gone = [(last - 15 * k - 7.5) % 360 for k in range(8)]
for k in range(24):
    w = k * 15 + 7.5
    a, b = math.radians(w - 7.6), math.radians(w + 7.6)
    r0 = 101 if any(abs((w - g + 180) % 360 - 180) < 7 for g in gone) else 13
    poly([(ix + tx + r * math.cos(c), iy + ty + r * math.sin(c)) for r, c in ((r0, a), (150, a), (150, b), (r0, b))], tz + TALL - 10, tz + TALL, M_BARK, DECK, scale=.5)
top_ = tz + TALL
q_ = random.Random(77)
for k, w in enumerate((8, 62, 118, 172, 232, 292)):              # its crown: broken arms all round
    c, s = math.cos(math.radians(w)), math.sin(math.radians(w))
    a, b = (ix + tx + 132 * c, iy + ty + 132 * s, top_ - 60), (ix + tx + 178 * c, iy + ty + 178 * s, top_ + 78)
    rod(a, b, 26, 19, M_BARK, 8, .5)
    tips = []
    branch(b, unit((c, s, 1.0)), 240, 17, q_, 2, tips)
    for i, (x, y, z) in enumerate(tips):
        if i % 2 == 0:
            moss(x - ix, y - iy, z + 2, 26, 95, w)
        elif i % 3 == 0:
            model("charm", x, y, z, w, 1.5)
rail = ring_(144, 16)
for k in range(16):
    w = (k + 1) * 22.5
    if abs((w - 315 + 180) % 360 - 180) > 24:
        rod((*rail[k], top_), (*rail[k], top_ + 34), 3.4, 3, M_BARK, 5); rod((*rail[k], top_ + 32), (*rail[(k + 1) % 16], top_ + 32), 2.4, 2.4, M_BARK, 5)
a = TREES[0]
span((-a[0] + 66, a[1] + 56, UPTHERE), (tx - 98, ty - 66, MID + 1), 16)
span((a[0] - 66, a[1] + 56, UPTHERE), (tx + 100, ty - 100, top_), 12)
for w in range(0, 360, 40):
    if not any(abs((w - g + 180) % 360 - 180) < 16 for g in gone):
        NODE(tx + 60 * math.cos(math.radians(w)), ty + 60 * math.sin(math.radians(w)), top_)
    NODE(tx + 122 * math.cos(math.radians(w)), ty + 122 * math.sin(math.radians(w)), top_)
for y in (-60, -90, -118, -150, -190):
    NODE(tx, ty + y, tz)
for k, z in enumerate((60, 170, 280)):
    light(ix + tx + 50 * math.cos(k * 2.2), iy + ty + 50 * math.sin(k * 2.2), tz + z, 190, GREEN if k % 2 else "1 0.6 0.25")
light(ix + tx + 60, iy + ty - 80, top_ + 80, 260, GREEN); light(ix + tx, iy + ty - 200, tz + 70, 220, GREEN)
for w in (200, 340, 25):
    model("glowcap", ix + tx + 178 * math.cos(math.radians(w)), iy + ty + 178 * math.sin(math.radians(w)), low(tx + 178 * math.cos(math.radians(w)), ty + 178 * math.sin(math.radians(w))) - 2, w, 1.3)
taken.append((tx, ty, 205, "the hollow tree"))

# --------------------------------------------------------------------------
# The graveyard, and the crypt in the middle of it
# --------------------------------------------------------------------------
cx_, cy_ = CRYPT
cz = low(cx_, cy_) + 4
CW, CL, CH = 150, 165, UPTHERE - cz                             # half its size, and how high its roof is
X = lambda x1, y1, z1, x2, y2, z2, *t, **k: box(ix + cx_ + x1, iy + cy_ + y1, z1, ix + cx_ + x2, iy + cy_ + y2, z2, *t, **k)
X(-CW, -CL, cz - 60, CW, CL, cz, M_STONE)
for s in (-1, 1):
    X(s * CW, -CL, cz, s * (CW - 16), -40, UPTHERE - 14, M_STONE); X(s * CW, 40, cz, s * (CW - 16), CL, UPTHERE - 14, M_STONE)     # with a gap in both sides
    X(s * CW, -40, cz, s * (CW - 16), 40, cz + 34, M_STONE); X(s * CW, -40, cz + 92, s * (CW - 16), 40, UPTHERE - 14, M_STONE)
    X(-CW + 16, s * CL, cz, -38, s * (CL - 16), UPTHERE - 14, M_STONE); X(38, s * CL, cz, CW - 16, s * (CL - 16), UPTHERE - 14, M_STONE); X(-38, s * CL, cz + 104, 38, s * (CL - 16), UPTHERE - 14, M_STONE)
    for x in (-54, 54):                                         # columns beside the doors
        rod((ix + cx_ + x, iy + cy_ + s * (CL + 16), cz - 30), (ix + cx_ + x, iy + cy_ + s * (CL + 16), UPTHERE - 14), 11, 9, M_STONE, 8)
    X(-74, s * CL, UPTHERE - 14, 74, s * (CL + 32), UPTHERE, M_STONE)
    X(-60, s * CL, cz - 50, 60, s * (CL + 26), cz - 1, M_STONE); X(-70, s * (CL + 26), cz - 50, 70, s * (CL + 48), cz - 7, M_STONE)
    prism_y(iy + cy_ + s * (CL + 4), iy + cy_ + s * (CL + 30), [(ix - 72, UPTHERE), (ix + 72, UPTHERE), (ix, UPTHERE + 44)], M_STONE)
X(-CW - 8, -CL - 4, UPTHERE - 14, CW + 8, CL + 4, UPTHERE, M_STONE)
for x in (-1, 1):
    for y in (-1, 1):
        model("stoneskull", ix + cx_ + x * (CW - 14), iy + cy_ + y * (CL - 16), UPTHERE, math.degrees(math.atan2(y, x)), 1)
X(-26, -52, cz, 26, 52, cz + 30, M_STONE); X(-31, -57, cz + 30, 31, 57, cz + 37, M_STONE)                                          # a coffin of stone
model("candles", ix + cx_ - 100, iy + cy_ + 100, cz, 30); model("candles", ix + cx_ + 100, iy + cy_ - 100, cz, 200); model("candles", ix + cx_ + 104, iy + cy_ + 110, cz, 80)
model("skeleton2", ix + cx_ - 126, iy + cy_ - 96, cz, 0, 1)
light(ix + cx_ - 80, iy + cy_ + 80, cz + 60, 190, "1 0.6 0.25"); light(ix + cx_ + 80, iy + cy_ - 80, cz + 60, 190, GREEN)
for s in (-1, 1):
    a = TREES[2]
    span((s * (a[0] - 64), a[1] - 58, UPTHERE), (s * 128, cy_ + CL - 26, UPTHERE + 1), 16)
    light(ix + s * 90, iy + cy_ + s * 90, UPTHERE + 70, 170, GREEN)
for x in (-90, 0, 90):
    for y in (-110, -30, 50, 130):
        NODE(x, cy_ + y, UPTHERE)
for x, y in ((0, 105), (0, 165), (0, 205), (0, -105), (0, -165), (0, -205), (72, 0), (-72, 0), (72, 90), (-72, -90), (-72, 80), (72, -80), (108, 118), (108, -118), (-108, 118), (-108, -118)):
    NODE(x, cy_ + y, cz)
taken.append((cx_, cy_ + 60, 215, "the crypt")); taken.append((cx_, cy_ - 60, 215, "the crypt"))


def tomb(x, y, kind, turn_, seed):
    q = random.Random(seed)
    g = low(x, y)
    w = math.radians(turn_ + q.uniform(-9, 9))
    c, s = math.cos(w), math.sin(w)
    lean = q.uniform(-.12, .12)
    P = lambda a, b, z: (ix + x + a * c - b * s + lean * z, iy + y + a * s + b * c + .06 * z, g + z)
    if kind == 0:                                               # a stone with a round top
        h = q.uniform(42, 60)
        board((P(0, 0, -20), P(0, 0, h)), (-s, c, 0), 17, 5, M_STONE); board((P(0, 0, h - 1), P(0, 0, h + 8)), (-s, c, 0), 11, 5, M_STONE)
    elif kind == 1:                                             # a cross
        h = q.uniform(62, 82)
        board((P(0, 0, -20), P(0, 0, h)), (-s, c, 0), 6, 4.5, M_STONE); board((P(-22, 0, h * .68), P(22, 0, h * .68)), (-s, c, 0), 6, 4, M_STONE)
    elif kind == 2:                                             # a wooden one, half rotten
        board((P(0, 0, -20), P(0, 0, 50)), (-s, c, 0), 4, 2.5, BEAM); board((P(-17, 0, 30), P(17, 0, 38)), (-s, c, 0), 4, 2, BEAM)
    else:                                                       # a pointed pillar
        rod(P(0, 0, -20), P(0, 0, 70), 13, 10, M_STONE, 4, .5); rod(P(0, 0, 70), P(0, 0, 88), 11, 1, M_STONE, 4, .5)
    if kind != 3:                                               # and a mound in front
        rod((*P(0, 14, 0)[:2], g - 14), (*P(0, 72, 0)[:2], g - 14), 20, 18, M_MUD, 8, .5)
    claim(x, y, 15, "a grave")


for k, (x, y) in enumerate(((-300, -1170), (-385, -1190), (-470, -1165), (-300, -1290), (-390, -1300), (-480, -1290), (-310, -1420), (-400, -1430), (-490, -1410), (-300, -1560), (-390, -1570), (-470, -1550),
                            (300, -1170), (390, -1185), (470, -1170), (310, -1300), (400, -1290), (485, -1300), (300, -1430), (395, -1420), (480, -1430), (300, -1560), (385, -1555), (465, -1565), (-150, -1700), (-70, -1735), (75, -1730), (150, -1700))):
    tomb(x, y, (0, 1, 0, 2, 3, 0, 1, 2, 0)[k % 9], 180 if y > cy_ else 0, k)
for x in (-545, 545):                                           # an iron fence, with holes
    for y in range(-1540, -1240, 22):
        if (y // 22) % 7:
            g = low(x, y)
            rod((ix + x, iy + y, g - 12), (ix + x + 2 * math.sin(y), iy + y, g + 50), 1.5, 1.5, IRON, 4); rod((ix + x + 2 * math.sin(y), iy + y, g + 50), (ix + x + 2 * math.sin(y), iy + y, g + 60), 3, .4, IRON, 4)
    box(ix + x - 1, iy - 1545, low(x, -1500) + 36, ix + x + 1, iy - 1250, low(x, -1500) + 39, IRON)

# --------------------------------------------------------------------------
# A ring of stones, with an altar
# --------------------------------------------------------------------------
sx_, sy_ = 0, -1055
for k in range(9):
    w = math.radians(k * 40 + 10)
    x, y = sx_ + 158 * math.cos(w), sy_ + 138 * math.sin(w)
    g, h = low(x, y), 88 + 26 * ((k * 5) % 4)
    c, s = math.cos(w), math.sin(w)
    if k == 6:                                                  # (one has fallen over)
        board(((ix + x - 60, iy + y - 14, g + 12), (ix + x + 52, iy + y + 6, g + 14)), (0, 0, 1), 20, 14, M_STONE); continue
    lx, ly = 7 * math.sin(k * 2.1), 7 * math.cos(k * 1.7)
    board(((ix + x, iy + y, g - 30), (ix + x + lx, iy + y + ly, g + h)), (c, s, 0), 21, 12, M_STONE)
    if k in (0, 3):                                             # and two still carry one
        w2 = math.radians((k + 1) * 40 + 10)
        x2, y2 = sx_ + 158 * math.cos(w2), sy_ + 138 * math.sin(w2)
        z = g + max(h, 88 + 26 * (((k + 1) * 5) % 4)) + 8
        board(((ix + x - 10 * (x2 - x) / 100, iy + y - 10 * (y2 - y) / 100, z), (ix + x2 + 10 * (x2 - x) / 100, iy + y2 + 10 * (y2 - y) / 100, z)), (0, 0, 1), 15, 10, M_STONE)
    claim(x, y, 24, "a stone")
sz = low(sx_, sy_)
poly([(ix + sx_ + 46 * math.cos(k * math.pi / 3), iy + sy_ + 30 * math.sin(k * math.pi / 3)) for k in range(6)], sz - 20, sz + 26, M_STONE)
for x, y, r in ((-34, 0, 0), (34, 4, 120)):
    model("candles", ix + sx_ + x, iy + sy_ + y, sz + 26, r, .8)
light(ix + sx_, iy + sy_, sz + 90, 260, GREEN)
claim(sx_, sy_, 44, "the altar")

# --------------------------------------------------------------------------
# More of them, and what lies around
# --------------------------------------------------------------------------
for k, (x, y, h, r, lean) in enumerate(((-360, 330, 330, 18, .1), (365, 370, 350, 19, .1), (390, -160, 320, 18, .12), (-375, -130, 340, 19, .1), (-700, 640, 420, 24, .15), (720, 620, 400, 23, .12), (-720, -430, 410, 23, .12), (715, -440, 430, 24, .15),
                                        (-330, 1100, 340, 19, .1), (340, 1010, 330, 18, .14), (-330, 1640, 400, 22, .1), (330, 1650, 420, 23, .1), (-340, -720, 330, 18, .1), (350, -800, 350, 19, .12), (-660, -1500, 360, 21, .2), (660, -1480, 380, 22, .2),
                                        (-230, -1650, 300, 17, .15), (232, -1215, 330, 18, .1), (-790, 200, 300, 18, .2), (800, 240, 330, 19, .2), (420, 1480, 300, 17, .15), (-440, 1440, 320, 18, .12))):
    deadtree(x, y, h, r, 200 + 13 * k, lean, 5 if h < 400 else 6)
for x, y, r, h in ((-250, 480, 44, 52), (255, 500, 42, 50), (270, -330, 44, 54), (-270, -230, 42, 50), (-640, -230, 40, 46), (690, -230, 42, 50), (680, 480, 40, 46), (-690, 480, 40, 44), (250, 1060, 38, 46), (-230, 1230, 40, 50), (560, -1080, 0, 0), (-250, -870, 40, 48), (260, -960, 38, 46)):
    if r:
        stone(x, y, r, h, int(1900 + x + y), sink=50, tex=M_STONE)
        claim(x, y, r, "a rock")
for x, y, a, l, r in ((-520, 330, 30, 150, 17), (330, -950 + 640, 80, 0, 0), (640, -600, 100, 140, 16), (-120, 1180, 0, 0, 0)):       # fallen trunks
    if l:
        c, s = math.cos(math.radians(a)), math.sin(math.radians(a))
        rod((ix + x - c * l / 2, iy + y - s * l / 2, low(x - c * l / 2, y - s * l / 2) + r * .5), (ix + x + c * l / 2, iy + y + s * l / 2, low(x + c * l / 2, y + s * l / 2) + r * .6), r, r * .75, M_BARK, 9, .5)
        for d in (-l / 3, 0, l / 3):
            taken.append((x + c * d, y + s * d, r + 6, "a fallen tree"))
for k, (x, y, s) in enumerate(((-520, 480, 1), (300, 880, .9), (560, -340, 1), (-250, -540, 1), (-270, 60, .8), (285, 210, .8), (-560, 790, 1.1), (190, 1230, 1), (330, -620, .9), (-560, -560, 1), (690, 780, 1.1), (-420, 1230, 1), (520, 1330, .9), (-180, -1290, .8))):
    model("glowcap", ix + x, iy + y, low(x, y) - 2, k * 70, s); light(ix + x, iy + y, low(x, y) + 40, 120, "0.4 0.9 1" if k % 3 == 0 else GREEN)
for k, (x, y) in enumerate(((-240, 330), (235, 330), (-230, -60), (240, -80), (-160, 1080), (240, 600), (-300, 620), (-210, -420), (190, -900), (470, 880), (-480, -640), (100, 1200), (-100, 1200), (-480, 1290), (560, -1330))):
    if low(x, y) > 20:
        model("pumpkin", ix + x, iy + y, low(x, y) - 2, math.degrees(math.atan2(-y, -x)), 1 + .25 * (k % 3)); light(ix + x, iy + y, low(x, y) + 40, 170, "1 0.5 0.16"); claim(x, y, 12, "a pumpkin")
for x, y, yaw, n in ((-655, 300, 0, 1), (650, 480 + 300, 180, 3)):
    model("skeleton%d" % n, ix + x, iy + y, low(x, y), yaw)
for x, y, p in ((-2300, 900, 62000), (-1900, -1700, 42000), (2300, 200, 22000), (0, 0, 9000)):                    # the light of the moon, from one side
    light(ix + x, iy + y, 2300, p, PALE)
for px, py, pr in PONDS:                                        # it glows in there
    light(ix + px, iy + py, 60, pr * 1.1, "0.3 0.9 0.35")

for name, spots in (("ammo_pins", ((-250, 230, low), (250, -20, low), (-420, -640, low), (190, 940, low), (0, -1130 + 160, low), (0, cy_ + 110, "crypt"), (590, 890, "planks"), (-480, -1230, low))),
                    ("ammo_shards", ((250, 250, low), (-255, 0, low), (-265, 1000, low), (330, -700, low), (0, 1190, low), (-590, -700, "planks"), (500, -1010, low), (390, -1360, low)))):
    for x, y, where in spots:
        put(name, x, y, {"crypt": lambda *_: cz, "planks": lambda *_: UPTHERE}.get(where, where))
TOPS = {"crypt": lambda *_: cz, "planks": lambda *_: UPTHERE, "oak": lambda *_: top_}
ent("item_health_mega", origin="%d %d %d" % (ix + hx, iy + hy, HFLOOR + 44 + 18), spawnflags=1)
for name, x, y, where in (("item_armor_body", 58, cy_, "crypt"), ("item_armor_combat", 0, sy_ + 78, low), ("weapon_railgun", tx + 30, ty - 116, "oak"), ("ammo_slugs", tx - 116, ty + 20, "oak"), ("ammo_slugs", 0, cy_ + 20, "planks"),
                          ("item_health_large", tx + 84, ty - 34, "oak"), ("weapon_harpoon", 620, 60, "planks"), ("weapon_rocketlauncher", -590, 1020, "planks"), ("weapon_rocketlauncher", 0, cy_ - 90, "planks"), ("ammo_rockets", -190, -330, low), ("ammo_rockets", 460, 460, low),
                          ("weapon_blunderbuss", -290, 420, low), ("weapon_blunderbuss", 270, -440, low), ("ammo_blunderbuss", 590, -720, "planks"), ("ammo_blunderbuss", -60, cy_ + 30, "crypt"), ("weapon_kegs", 300, 440, low), ("weapon_kegs", -300, -1360, low),
                          ("ammo_kegs", -560, 220, low), ("ammo_kegs", 480, -1240, low), ("ammo_bullets", -620, 200, "planks"), ("ammo_bullets", 500, -260, low), ("ammo_bullets", -150, 1160, low), ("item_health", 480, 300, low), ("item_health", 505, 320, low),
                          ("item_health", -500, -230, low), ("item_health", -475, -210, low), ("item_health_large", -620, 60, "planks"), ("item_health_large", 170, 1060, low), ("item_armor_shard", -585, 540, "span"), ("item_armor_shard", -585, 580, "span"),
                          ("item_armor_shard", 602, -330, "span"), ("item_armor_shard", 602, -370, "span"), ("item_armor_shard", -190, -1140, low), ("item_armor_shard", -165, -1160, low)):
    put(name, x, y, (lambda *_: UPTHERE - 10) if where == "span" else TOPS.get(where, where))
for x, y, where in ((-240, 560, low), (250, -180, low), (560, 420, low), (-620, -330, low), (-480, 1180, low), (490, 1190, low), (-230, -1210, low), (430, -960, low), (0, cy_ - 105, "crypt"), (110, 1130, low)):
    ent("info_treasure", origin="%d %d %d" % (ix + x, iy + y, TOPS.get(where, where)(x, y)), ship=2, land=3); lying.append((x, y, "an X", where))
for kind, x, y, where in (("crate", -610, 460, low), ("barrel", -590, 490, low), ("red", 540, 490, low), ("crate", 520, -200, low), ("red", -560, -160, low), ("barrel", -535, -190, low), ("crate", 250, 420, low), ("red", -230, 640, low), ("barrel", 280, 930, low),
                          ("crate", -440, 1090, low), ("red", 430, 1080, low), ("barrel", -240, -680, low), ("red", 300, -790, low), ("crate", -480, -900, low), ("barrel", 480, -900, low), ("red", -245, -1350, low), ("crate", 245, -1390, low), ("barrel", -110, cy_ + 20, "crypt"),
                          ("red", -640, 1000, "planks"), ("barrel", 640, -830, "planks"), ("crate", 655, 170, "planks"), ("barrel", 100, 1650, low), ("crate", -110, 1660, low)):
    ent("misc_breakable", origin="%d %d %d" % (ix + x, iy + y, TOPS.get(where, where)(x, y) - 1), angle=(x + y) % 90, kind=kind, ship=2, land=3)
    claim(x, y, 14, "a " + kind) if callable(where) else None
for x, y, where in ((-600, 330, low), (520, 540, low), (-480, -190, low), (560, -300, low), (-250, 1000, low), (180, 1130, low), (-430, -1010, low), (430, -1060, low), (-240, -1480, low), (250, -1510, low), (590, 1030, "planks"), (-590, -840, "planks"), (-330, 1440, low), (90, cy_ + 60, "crypt")):
    ent("info_player_deathmatch", origin="%d %d %d" % (ix + x, iy + y, TOPS.get(where, where)(x, y) + 28), angle=int(math.degrees(math.atan2(100 - y, -x))) % 360); lying.append((x, y, "a start", where))
for x, y, name, where in lying:
    if where is low:
        for a, b, r, other in taken:
            if math.hypot(x - a, y - b) < r + 18 and other != "a pier":
                print("mire: %s at %d %d near %s at %d %d" % (name, x, y, other, a, b))
        if low(x, y) < 20:
            print("mire: %s at %d %d is in the water" % (name, x, y))


ent("func_ship", [nearest(b, 31800) for b in mire], ship=2, land=3, part="isle", targetname="ship5", origin="0 31800 0", _cs=1, _rs=1)
ent("func_hut", [nearest(b, 31800) for b in hutparts], land=3, targetname="hut", origin="0 31800 0", _cs=1, _rs=1)
print("mire: the top of the hollow tree is at", tx, ty, round(top_), "its door at", round(MID), "-", len(mire), "brushes, the hut", len(hutparts))
into = world
for a in ((-3400, -3900, 2900, 3400, 3900, 2916), (-3416, -3900, -300, -3400, 3900, 2916), (3400, -3900, -300, 3416, 3900, 2916), (-3400, -3916, -300, 3400, -3900, 2916), (-3400, 3900, -300, 3400, 3916, 2916)):
    box(ix + a[0], iy + a[1], a[2], ix + a[3], iy + a[4], a[5], T + "stormshade")
for i in range(-8, 9):                                          # places for the bots: not where the hut can come down
    for j in range(-17, 18):
        x, y = i * 95, j * 100
        if low(x, y) > 12 and not any(math.hypot(x - a, y - b) < r + (22 if r < 100 else 0) for a, b, r, other in taken if other != "a pier"):
            NODE(x, y, low(x, y))
