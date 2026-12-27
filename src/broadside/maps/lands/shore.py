# Wreckers' Shore: black cliffs in a storm, and what's left of the ships that came too close. (broadside.py runs this
# after cave.py, with everything those two have: wedge, net, corners, stone, put ...) Made far in front of the cave.
#
#   low    the beach, and the floor of the two tunnels
#   high   the two cliffs. N (+y) has the lighthouse on it, S the bow of a ship that stands upright
#   ROOF   the big wreck between them lies on its side, in two halves: you walk through it, and on it
# The way over the top: lighthouse - rope bridge - wreck - broken mast over the gap - wreck - rope bridge - bow
ix, iy = 0, 16000                                               # LAND 2 in g_ships.c
me = 4
into = shore = []
S_ROCK, S_SAND, S_WHITE, S_RED, S_WET = (T + n for n in ("s_rock", "s_sand", "s_white", "s_red", "s_wet"))
taken, lying = [], []
WIDE, LONG = 990, 1950
CELL = 100
NTOP, STOP, NY, SY = 272, 240, 1330, -1290                      # heights of the cliffs, and where they are
TOWER, BOWAT = (0, 1450), (0, -1370)                            # (SHORE_TIP in bg_public.h)
POOLS = ((-300, 105, 95), (330, 120, 105), (-560, 640, 100), (570, -560, 105), (-250, 850, 70), (260, -760, 70))


def shape(x, y):
    return (abs(x / WIDE) ** 3.2 + abs(y / LONG) ** 3.2) ** (1 / 3.2) * (1 + .04 * math.sin(3 * math.atan2(y, abs(x) + 1) + 1))


def ground(x, y):
    r = shape(x, y)
    z = 48 if r < .66 else 48 - 118 * (r - .66) / .34 if r < 1 else -70 - 2200 * (r - 1)
    if r < 1:
        z += (6 * math.sin(x / 70 + 1) * math.cos(y / 85) + 4 * math.sin(x / 37 + y / 51)) * min(1, (1 - r) * 5)
        for px, py, pr in POOLS:                                # tide pools: the sea stands in them
            d = math.hypot(x - px, y - py) / pr
            if d < 1.5:
                k = ease((1.5 - d) / 1.0)
                z += (-30 - z) * k
    return z


def cliff(x, y, cy, top):
    w = math.atan2(y - cy, x)
    d = ((abs(x) / 490) ** 2.6 + (abs(y - cy) / 345) ** 2.6) ** (1 / 2.6) * (1 + .045 * math.sin(5 * w + cy) + .03 * math.sin(9 * w))
    z = -90 + (top + 90) * ease((1.17 - d) / .17)
    s = 1 if cy > 0 else -1                                     # a way up on each side, on a ridge of rock
    for sx in (-1, 1):
        a, b = (sx * 520, cy - s * 640), (sx * 395, cy - s * 150)
        dx, dy = b[0] - a[0], b[1] - a[1]
        k = ((x - a[0]) * dx + (y - a[1]) * dy) / (dx * dx + dy * dy)
        if k > -.12:
            q = min(1, max(0, k))
            far = math.hypot(x - a[0] - q * dx, y - a[1] - q * dy)
            h = 30 + (top - 30) * q
            z = max(z, h - (h + 90) * ease((far - 92) / 62)) if k < 1 else z
    return z


def above(x, y):
    z = max(cliff(x, y, NY, NTOP), cliff(x, y, SY, STOP))
    return z + (7 * math.sin(x / 71 + 1) * math.sin(y / 93) if z > 60 else 0)


WAYS = [((-860, NY + 10), (860, NY + 10)), ((-860, SY - 10), (860, SY - 10))]      # the smugglers' tunnels


def below(x, y):
    z = lambda d, half, high: high - max(0, d - half) / 62 * 190
    top = -400
    for (a, b), h in zip(WAYS, (214, 192)):
        top = max(top, z(off(x, y + 26 * math.sin(x / 150), a, b), 80, h + 6 * math.sin(x / 90)), z(math.hypot(x, y - a[1]), 170, h + 8))
    return top


FINE = 80
low, high, roof = net(ground, CELL), net(above, FINE), net(below, FINE)
up = low
for i in range(-12, 12):                                        # the beach
    for j in range(-23, 23):
        for t in corners(CELL, i, j):
            z = [ground(*p) for p in t]
            if max(z) > -330:
                wedge(t, z, [min(-335, min(z) - 40)] * 3, S_WET if max(z) < -8 else S_SAND, CAULK, [CAULK] * 3)
rock = {}                                                       # the cliffs on it
for i in range(-10, 10):
    for j in range(-23, 23):
        for t in corners(FINE, i, j):
            a, b, g = [above(*p) for p in t], [below(*p) for p in t], [ground(*p) for p in t]
            if max(p - q for p, q in zip(a, g)) < 2:
                continue
            tunnel = any(q > h - 5 for q, h in zip(b, g))
            if tunnel and any(p - max(q, -90) < 22 for p, q in zip(a, b)):
                continue
            rock[tuple(sorted(t))] = (t, a, [max(q, -90) for q in b] if tunnel else [-90] * 3, tunnel)
edges = {}
for t, _, _, _ in rock.values():
    for k in range(3):
        e = tuple(sorted((t[k], t[(k + 1) % 3])))
        edges[e] = edges.get(e, 0) + 1
for t, a, b, tunnel in rock.values():
    wedge(t, [max(p, q + 1) for p, q in zip(a, b)], b, S_ROCK, S_ROCK if tunnel else CAULK, [CAULK if edges[tuple(sorted((t[k], t[(k + 1) % 3])))] > 1 else S_ROCK for k in range(3)])


def roofed(x, y):
    return abs(x) < 780 and 700 < abs(y) < 1760 and high(x, y) > -20 and high(x, y) - max(roof(x, y), -90) > 22 and high(x, y) > low(x, y) + 2


def reefs(a, b, c):
    """A piece of what it stands on: this triangle, and 90 behind it"""
    mid = [sum(p[k] for p in (a, b, c)) / 3 for k in range(3)]
    back = unit((ix - mid[0], iy - mid[1], 0))
    n = unit(cross([b[k] - a[k] for k in range(3)], [c[k] - a[k] for k in range(3)]))
    n = n if dot(n, back) < 0 else tuple(-v for v in n)
    f = [face(a, n, REEF, 1), face(tuple(a[k] + 90 * back[k] for k in range(3)), tuple(-v for v in n), CAULK)]
    for p, q in ((a, b), (b, c), (c, a)):
        m = unit(cross([q[k] - p[k] for k in range(3)], back))
        f.append(face(p, m if dot(m, [mid[k] - p[k] for k in range(3)]) < 0 else tuple(-v for v in m), CAULK))
    add(brush(f))


rings = []
for k, (z, far) in enumerate(((-170, 1.03), (-330, 1.17), (-680, 1.32), (-1150, 1.29), (-1700, 1.4), (BOTTOM + 2, 1.6))):
    ring = []
    for i in range(AROUND):
        w = 2 * math.pi * i / AROUND
        x, y = WIDE * math.cos(w), LONG * math.sin(w)
        g = far * (1 + (.035 * math.sin(5 * w + 1.9 * k) + .025 * math.sin(11 * w + 2.6 * k) if k > 1 else 0)) / shape(x, y)
        ring.append((ix + x * g, iy + y * g, z + (50 * math.sin(7 * w + k) if 1 < k < 5 else 0)))
    rings.append(ring)
for a, b in zip(rings, rings[1:]):
    for i in range(AROUND):
        j = (i + 1) % AROUND
        reefs(a[i], a[j], b[i]); reefs(a[j], b[j], b[i])

NODE = lambda x, y, z: NODES.append("%d %d %d 4 0" % (ix + x, iy + y, z + 26))
for s in (-1, 1):                                               # the piers, as at the other places
    for y in PIERS:
        for x in range(580, 1220, 90):
            taken.append((s * x, y, 62, "a pier"))
        yy = iy + y
        box(ix + s * (EDGE - 240), yy - 45, 230, ix + s * EDGE, yy + 45, 246, BEAM, DECK)
        for x in (EDGE - 26, EDGE - 100, EDGE - 218):
            for d in (-38, 38):
                rod((ix + s * x, yy + d, -700), (ix + s * x, yy + d, 230 if x != EDGE - 218 else 290), 7, 6, MAST)
        n, x0 = 26, EDGE - 240
        for k in range(n):
            z = 246 - 8 * (k + 1)
            if z > low(s * (x0 - 14 * k - 7), y) + 1:
                box(ix + s * (x0 - 14 * k), yy - 45, z - 5, ix + s * (x0 - 14 * (k + 1) - 3), yy + 45, z, BEAM, DECK)
        end = (x0 - 14 * n - 4, 246 - 8 * n)
        for d in (-1, 1):
            prism_y(yy + d * 45, yy + d * 51, [(ix + s * (x0 + 4), 249), (ix + s * (x0 + 4), 222), (ix + s * (end[0] + 22), end[1] - 34), (ix + s * end[0], end[1] - 34), (ix + s * end[0], end[1] + 5)], BEAM)
            q = x0 - 14 * 13
            rod((ix + s * q, yy + d * 40, low(s * q, y) - 40), (ix + s * q, yy + d * 40, 246 - 8 * 14 - 4), 7, 6, MAST)
        for a, b in ((-38, 38), (38, -38)):
            rod((ix + s * (EDGE - 100), yy + a, 60), (ix + s * (EDGE - 100), yy + b, 214), 4, 4, BEAM, 4)
        for d in (-38, 38):
            model("lantern", ix + s * (EDGE - 220), yy + d, 305)
        light(ix + s * (EDGE - 230), yy, 300, 170)
        for x, z in [(EDGE - 25, 246), (EDGE - 100, 246), (EDGE - 170, 246), (EDGE - 230, 246)] + [(EDGE - 240 - 14 * k, 246 - 8 * k) for k in range(4, 27, 4)]:
            if z > low(s * x, y):
                NODE(s * x, y, z)

# --------------------------------------------------------------------------
# The big wreck. It lies on its side: its deck is a wall (+x), its keel looks to -x. The planks between the
# ribs are things of their own that break (g_shore.c)
# --------------------------------------------------------------------------
F0, ROOF = 40, 288                                              # where it lies, and its upper side
HULLX = [(130, F0), (-60, F0), (-138, F0 + 30), (-176, F0 + 110), (-160, F0 + 190), (-62, ROOF), (130, ROOF)]     # outside, from the deck round the keel to the deck
HALVES = ((-600, 6, -14), (236, 5, 16))                         # y of the first rib, how many bays, how far aside
BAY = 97
wreck = []                                                      # (brushes)


@contextlib.contextmanager
def piece():
    global into
    was, into = into, []
    yield
    wreck.append(into)
    into = was


def skin(y1, y2, k, dx, tex, thick=9):
    """The planks on side k of the hull, from rib to rib"""
    (xa, za), (xb, zb) = HULLX[k], HULLX[k + 1]
    n = unit((zb - za, 0, xa - xb))
    m = ((xa + xb) / 2 + 20, 0, (za + zb) / 2 - 160)
    n = n if n[0] * m[0] + n[2] * m[2] > 0 else tuple(-c for c in n)
    prism_y(iy + y1, iy + y2, [(ix + dx + x - q * thick * n[0], z - q * thick * n[2]) for x, z, q in ((xa, za, 0), (xb, zb, 0), (xb, zb, 1), (xa, za, 1))], tex, .5)


DOORS = {(0, 1), (0, 4), (1, 1), (1, 3)}
for h, (y0, bays, dx) in enumerate(HALVES):
    for b in range(bays + 1):                                   # ribs
        y = y0 + b * BAY
        for (xa, za), (xb, zb) in zip(HULLX, HULLX[1:]):
            if (xa, za) == HULLX[0]:
                continue                                        # (nothing to stumble over)
            inn = lambda x, z: (x * .93 + (3 if x < 0 else -5), z - 12 if z > 160 else z + 8)
            (xc, zc), (xd, zd) = inn(xa, za), inn(xb, zb)
            rod((ix + dx + xc, iy + y, zc), (ix + dx + xd, iy + y, zd), 8, 8, BEAM, 6)
        rod((ix + dx + 122, iy + y, F0 - 20), (ix + dx + 122, iy + y, ROOF - 4), 8, 8, BEAM, 6)
        if b % 2 == 0:                                          # and a stay across
            rod((ix + dx - 148, iy + y, F0 + 170), (ix + dx + 120, iy + y, F0 + 170), 6, 6, BEAM, 6)
    box(ix + dx - 190, iy + y0 - 34, F0 + 100, ix + dx - 172, iy + y0 + bays * BAY + 26, F0 + 122, BEAM)       # the keel
    for b in range(bays):
        y1, y2 = y0 + b * BAY, y0 + (b + 1) * BAY
        skin(y1, y2, 0, dx, WALL)
        skin(y1, y2, 1, dx, WALL)
        for k in (2, 3, 4):
            if (h, b, k) in ((0, 2, 2), (0, 2, 3), (1, 2, 2), (1, 2, 3), (0, 5, 4), (1, 0, 3), (0, 0, 2)):
                continue                                        # holes: ways in
            with piece():
                skin(y1, y2, k, dx, WALL)
        with piece():
            skin(y1, y2, 5, dx, WALL)                           # what you walk on, up there
        x1, x2, m = ix + dx + 121, ix + dx + 130, (y1 + y2) / 2
        if (h, b) in DOORS:                                     # a hatch in the deck: a door now
            box(x1, iy + y1, F0, x2, iy + m - 33, ROOF - 9, DECK); box(x1, iy + m + 33, F0, x2, iy + y2, ROOF - 9, DECK)
            box(x1, iy + m - 33, F0 + 104, x2, iy + m + 33, ROOF - 9, DECK)
            for d in (-1, 1):
                box(x1 - 4, iy + m + d * 35 - 4, F0, x2 + 5, iy + m + d * 35 + 4, F0 + 108, BEAM)
            box(x1 - 4, iy + m - 39, F0 + 104, x2 + 5, iy + m + 39, F0 + 112, BEAM)
        else:
            for z1, z2 in ((F0, F0 + 118), (F0 + 118, ROOF - 9)):
                with piece():
                    box(x1, iy + y1, z1, x2, iy + y2, z2, DECK)
    q = random.Random(h + 3)                                    # splintered ends
    for y, s in ((y0, -1), (y0 + bays * BAY, 1)):
        for k in (1, 2, 3, 4, 5, 5):
            (xa, za), (xb, zb) = HULLX[k], HULLX[k + 1]
            t = q.uniform(.2, .8)
            x, z = xa + (xb - xa) * t, za + (zb - za) * t
            board(((ix + dx + x * .97, iy + y - s * 6, z - 6 * (z > 200)), (ix + dx + x * .97 + q.uniform(-8, 8), iy + y + s * q.uniform(24, 62), z - 6 * (z > 200) + q.uniform(-9, 5))), (x, 0, z - 160), q.uniform(6, 13), 2.5, WALL)
    for b in range(bays):
        for x in (-20, 80) if b % 2 else (30,):
            NODE(dx + x, y0 + (b + .5) * BAY, F0); NODE(dx + x + 5, y0 + (b + .5) * BAY, ROOF)
        if (h, b) in DOORS:
            NODE(dx + 122, y0 + (b + .5) * BAY, F0); NODE(dx + 175, y0 + (b + .5) * BAY, low(dx + 175, y0 + (b + .5) * BAY))
    for b in range(0, bays, 2):
        model("lantern", ix + dx + 30, iy + y0 + (b + .5) * BAY, F0 + 186); light(ix + dx + 30, iy + y0 + (b + .5) * BAY, F0 + 150, 210)
        box(ix + dx + 29, iy + y0 + (b + .5) * BAY - 1, F0 + 202, ix + dx + 31, iy + y0 + (b + .5) * BAY + 1, ROOF - 9, IRON)
for y in range(-600, 760, 70):
    if not 0 < y < 220:
        for x in (-90, 40):
            taken.append((x, y, 92, "the wreck"))
S1, N0 = HALVES[0][0] + HALVES[0][1] * BAY, HALVES[1][0]         # both sides of the gap
S0, N1 = HALVES[0][0], N0 + HALVES[1][1] * BAY


def walk(a, b, half, tex=DECK, thick=4):
    """A gangway from a to b"""
    board(((ix + a[0], iy + a[1], a[2] - thick), (ix + b[0], iy + b[1], b[2] - thick)), (0, 0, 1), half, thick, tex)
    n = max(2, round(math.dist(a, b) / 58))
    for k in range(n + 1):
        NODE(*(a[i] + (b[i] - a[i]) * k / n for i in range(3)))


walk((25, S1 - 44, ROOF + 7), (38, N0 + 44, ROOF + 7), 21, MAST, 5)                       # the mast over the gap
for a, b in (((-575, 440, low(-575, 440) + 2), (-46, 440, ROOF + 6)), ((585, -360, low(585, -360) + 2), (112, -360, ROOF + 6))):   # and up from the beach
    walk(a, b, 30)
    for k in (.35, .7):
        x, y, z = (a[i] + (b[i] - a[i]) * k for i in range(3))
        for d in (-24, 24):
            rod((ix + x, iy + y + d, low(x, y) - 30), (ix + x, iy + y + d, z - 7), 6, 5, MAST)
    for k in range(5):
        x = a[0] + (b[0] - a[0]) * k / 4
        taken.append((x, a[1], 60, "a gangway"))


def bridge(a, b, sag):
    """Ropes, and boards between them"""
    l = math.dist(a, b)
    n = round(l / 17)
    p = lambda k: tuple(a[i] + (b[i] - a[i]) * k - (4 * sag * k * (1 - k) if i == 2 else 0) for i in range(3))
    for k in range(n):
        x, y, z = p((k + .5) / n)
        box(ix + x - 31, iy + y - 7, z - 4, ix + x + 31, iy + y + 7, z, BEAM, DECK)
    for d in (-31, 31):
        for h, r in ((0, 1.8), (36, 1.8)):
            q = [p(k / 8) for k in range(9)]
            for u, v in zip(q, q[1:]):
                rod((ix + u[0] + d, iy + u[1], u[2] + h - 2), (ix + v[0] + d, iy + v[1], v[2] + h - 2), r, r, ROPET, 5)
        for k in range(1, 8):
            x, y, z = p(k / 8)
            rod((ix + x + d, iy + y, z - 2), (ix + x + d, iy + y, z + 34), 1, 1, ROPET, 4)
        for x, y, z in (a, b):
            rod((ix + x + d, iy + y, z - 30), (ix + x + d, iy + y, z + 46), 5, 4, MAST)
    for k in range(int(l / 62) + 1):
        NODE(*p(k / int(l / 62)))


bridge((26, N1 - 14, ROOF + 2), (10, 1062, high(10, 1062) + 3), 16)
bridge((16, S0 + 14, ROOF + 2), (0, -1020, high(0, -1020) + 3), 20)

# --------------------------------------------------------------------------
# The lighthouse, and stairs that go round and round
# --------------------------------------------------------------------------


def winding(cx, cy, z, steps, r0, r1, rise, w0, tex=ROCK, per=15, nodes=True):
    """Stairs round a column. The angle after the last step"""
    for k in range(steps):
        a, b = math.radians(w0 + k * per), math.radians(w0 + (k + 1) * per + 2)
        top = z + rise * (k + 1)
        poly([(ix + cx + r * math.cos(w), iy + cy + r * math.sin(w)) for r, w in ((r0, a), (r1, a), (r1, b), (r0, b))], top - 9, top, tex, scale=.35)
        if nodes and k % 2:
            m = (a + b) / 2
            NODE(cx + (r0 + r1) * .53 * math.cos(m), cy + (r0 + r1) * .53 * math.sin(m), top)
    return w0 + steps * per


tx, ty = TOWER
tz = high(tx, ty) + 6
SIDES, TALL, STEPS = 10, 392, 28
circle = lambda r, n=SIDES, off=.5: [(ix + tx + r * math.cos((k + off) * 2 * math.pi / n), iy + ty + r * math.sin((k + off) * 2 * math.pi / n)) for k in range(n)]
poly(circle(136, 12), tz - 90, tz, S_ROCK, scale=.5)            # what it stands on
for x, y, d in ((0, -152, 0), (0, -174, 7)):
    box(ix + tx - 44, iy + ty + y - 18, tz - 60, ix + tx + 44, iy + ty + y + 24, tz - 2 - d, S_ROCK)
inside_, outside_ = circle(98), circle(118)
for k in range(SIDES):                                          # its wall. The door looks to the wreck
    j = (k + 1) % SIDES
    q = [inside_[k], inside_[j], outside_[j], outside_[k]]
    south = k == 7 - 1 or k == 7
    mid = ((inside_[k][1] + inside_[j][1]) / 2 - iy - ty)
    door = mid < -90
    window = {1: 150, 4: 250, 7: 210, 9: 300, 2: 330}.get(k)
    z = tz + (104 if door else 0)
    for a, b, tex in ((0, 78, S_WHITE), (78, 156, S_RED), (156, 234, S_WHITE), (234, 312, S_RED), (312, TALL - 10, S_WHITE)):
        a, b = max(tz + a, z), tz + b
        parts = [(a, b)]
        if window:
            w1, w2 = tz + window, tz + window + 62
            parts = [(p1, p2) for p1, p2 in ((a, min(b, w1)), (max(a, w2), b)) if p2 - p1 > 1]
        for p1, p2 in parts:
            if p2 > p1:
                poly(q, p1, p2, [S_WHITE, tex, tex, tex], tex, tex, scale=.5)
poly(circle(15, 8), tz, tz + TALL + 34, S_WHITE, scale=.5)      # the column
last = winding(tx, ty, tz, STEPS, 13, 99, TALL / STEPS, -30)
gone = [(last - 15 * k - 7.5) % 360 for k in range(8)]          # where the stairs come through the floor up there
for k in range(24):
    w = k * 15 + 7.5
    a, b = math.radians(w - 7.6), math.radians(w + 7.6)
    r0 = 98 if any(abs((w - g + 180) % 360 - 180) < 7 for g in gone) else 13
    poly([(ix + tx + r * math.cos(c), iy + ty + r * math.sin(c)) for r, c in ((r0, a), (158, a), (158, b), (r0, b))], tz + TALL - 10, tz + TALL, DECK, scale=.5)
rail = circle(152, 16)
for k in range(16):
    a, b = rail[k], rail[(k + 1) % 16]
    rod((*a, tz + TALL), (*a, tz + TALL + 32), 2.6, 2.2, IRON, 5); rod((*a, tz + TALL + 31), (*b, tz + TALL + 31), 2, 2, IRON, 5); rod((*a, tz + TALL + 17), (*b, tz + TALL + 17), 1.3, 1.3, IRON, 4)
for k in range(6):                                              # its head: posts, a roof, the light
    x, y = circle(96, 6)[k]
    rod((x, y, tz + TALL), (x, y, tz + TALL + 124), 5, 5, IRON, 6)
rod((ix + tx, iy + ty, tz + TALL + 122), (ix + tx, iy + ty, tz + TALL + 184), 116, 14, S_RED, 10, .5)
rod((ix + tx, iy + ty, tz + TALL + 184), (ix + tx, iy + ty, tz + TALL + 270), 5, 1.5, IRON, 6)       # (lightning likes that)
poly(circle(21, 8), tz + TALL + 34, tz + TALL + 40, IRON); poly(circle(17, 8), tz + TALL + 40, tz + TALL + 84, T + "s_lamp"); poly(circle(21, 8), tz + TALL + 84, tz + TALL + 90, IRON)
light(ix + tx + 60, iy + ty - 60, tz + TALL + 70, 420, "1 0.85 0.5"); light(ix + tx - 60, iy + ty + 60, tz + TALL + 70, 420, "1 0.85 0.5")
for k, z in enumerate((70, 190, 310)):
    light(ix + tx + 50 * math.cos(k * 2.2), iy + ty + 50 * math.sin(k * 2.2), tz + z, 190)
for w in range(0, 360, 40):
    if not any(abs((w - g + 180) % 360 - 180) < 16 for g in gone):
        NODE(tx + 60 * math.cos(math.radians(w)), ty + 60 * math.sin(math.radians(w)), tz + TALL)
    NODE(tx + 124 * math.cos(math.radians(w)), ty + 124 * math.sin(math.radians(w)), tz + TALL)
for y in (-60, -90, -118, -155, -190):
    NODE(tx, ty + y, tz)
print("shore: the lamp of the lighthouse is at", tx, ty, round(tz + TALL + 62), "its point", round(tz + TALL + 270))

# --------------------------------------------------------------------------
# The bow of a ship, upright in the rocks. Its deck looks to the wreck (+y)
# --------------------------------------------------------------------------
bx, by = BOWAT
bz = high(bx, by + 60) + 2
BOWH, PERCH = 520, 252


def section(h):
    """Its outline up there: from the deck round the keel"""
    k = min(1, max(0, h / BOWH))
    w, d, back = 136 * (1 - k ** 2.4) + 5, 236 * (1 - k ** 2.2) + 10, 70 * k ** 1.7
    y = by + 96 + back * .15
    return [(ix + bx + sx * w, iy + y + sy * d, bz + h) for sx, sy in ((1, 0), (1, -.42), (.78, -.7), (.36, -.92), (0, -1), (-.36, -.92), (-.78, -.7), (-1, -.42), (-1, 0))]


def plate(pts, thick, tex, scale=.5):
    """A board with three corners, the same on both sides"""
    a, b, c = pts
    n = unit(cross([b[k] - a[k] for k in range(3)], [c[k] - a[k] for k in range(3)]))
    f = [face(a, n, tex, scale), face(tuple(a[k] - thick * n[k] for k in range(3)), tuple(-q for q in n), tex, scale)]
    m = [sum(p[k] for p in pts) / 3 for k in range(3)]
    for p, q in ((a, b), (b, c), (c, a)):
        e = unit(cross([q[k] - p[k] for k in range(3)], n))
        if dot(e, [m[k] - p[k] for k in range(3)]) > 0:
            e = tuple(-w for w in e)
        f.append(face(p, e, tex, scale))
    add(brush(f))


LEVELS = (-40, 60, 150, 240, 330, 410, 470, 508)
rows = [section(h) for h in LEVELS]
for m, (a, b) in enumerate(zip(rows, rows[1:])):
    for k in range(8):
        tex = RED if m == 1 else WALL
        for t in ((a[k], a[k + 1], b[k + 1]), (a[k], b[k + 1], b[k])):
            c = [ix + bx, iy + by, t[0][2]]                     # (its thickness goes inwards)
            n = cross([t[1][i] - t[0][i] for i in range(3)], [t[2][i] - t[0][i] for i in range(3)])
            plate(t if dot(n, [t[0][i] - c[i] for i in range(3)]) > 0 else (t[0], t[2], t[1]), 9, tex)
    # the deck, which is a wall now: a door at the bottom, a big hole up at the perch
    (xl, yl, zl), (xr, yr, zr), (xl2, yl2, zl2), (xr2, yr2, zr2) = a[8], a[0], b[8], b[0]
    flat = lambda x1, x2, z1, z2: box(x1, min(yl, yl2) - 9, z1, x2, min(yl, yl2), z2, DECK)
    if zl2 <= bz + 61:
        flat(xl2, ix + bx - 36, zl, zl2); flat(ix + bx + 36, xr2, zl, zl2)
    elif zl < bz + 110:
        flat(xl2, ix + bx - 36, zl, bz + 106); flat(ix + bx + 36, xr2, zl, bz + 106); flat(xl2, xr2, bz + 106, zl2)
    elif abs(zl - bz - 240) < 1:
        flat(xl2, ix + bx - 62, zl, zl2); flat(ix + bx + 62, xr2, zl, zl2)
    else:
        flat(xl2, xr2, zl, zl2)
for y, z in ((96, 0),):
    for d in (-1, 1):
        box(ix + bx + d * 38 - 5, iy + by + y - 13, bz - 20, ix + bx + d * 38 + 5, iy + by + y + 6, bz + 110, BEAM)
    box(ix + bx - 44, iy + by + y - 13, bz + 104, ix + bx + 44, iy + by + y + 6, bz + 114, BEAM)
poly([(p[0], p[1]) for p in section(0)], bz - 60, bz, S_ROCK, DECK)
cx_, cy_ = bx, by - 8
poly([(ix + cx_ + 11 * math.cos(k * math.pi / 4 + .39), iy + cy_ + 11 * math.sin(k * math.pi / 4 + .39)) for k in range(8)], bz, bz + BOWH - 60, MAST)
last = winding(cx_, cy_, bz, 18, 9, 84, PERCH / 18, 60, DECK)
gone = [(last - 15 * k - 7.5) % 360 for k in range(8)]
for k in range(24):
    w = k * 15 + 7.5
    a, b = math.radians(w - 7.6), math.radians(w + 7.6)
    if any(abs((w - g + 180) % 360 - 180) < 7 for g in gone):
        continue
    poly([(ix + cx_ + r * math.cos(c), iy + cy_ + r * math.sin(c)) for r, c in ((9, a), (94, a), (94, b), (9, b))], bz + PERCH - 9, bz + PERCH, DECK, scale=.5)
box(ix + bx - 60, iy + by + 70, bz + PERCH - 9, ix + bx + 60, iy + by + 172, bz + PERCH, BEAM, DECK)       # a balcony
for d in (-54, 54):
    rod((ix + bx + d, iy + by + 98, bz + PERCH - 78), (ix + bx + d, iy + by + 166, bz + PERCH - 10), 5, 5, BEAM, 6)
    for y in (104, 168):
        rod((ix + bx + d, iy + by + y, bz + PERCH), (ix + bx + d, iy + by + y, bz + PERCH + 34), 3, 3, BEAM, 6)
    rod((ix + bx + d, iy + by + 100, bz + PERCH + 32), (ix + bx + d, iy + by + 170, bz + PERCH + 32), 2.6, 2.6, BEAM, 6)
rod((ix + bx, iy + by + 60, bz + 430), (ix + bx, iy + by + 240, bz + 690), 13, 4, MAST, 8)                   # the bowsprit, against the sky
for y in (20, 55, 80, 125, 160):
    NODE(bx + (30 if y < 60 else 0), by + y, bz + PERCH)
for y in (40, 70, 96, 140):
    NODE(bx, by + y, bz)
model("lantern", ix + bx + 52, iy + by + 60, bz + 84); light(ix + bx + 40, iy + by + 40, bz + 80, 200); light(ix + bx, iy + by + 50, bz + PERCH + 80, 220)
print("shore: the point of the bow is at", bx, by + 240, round(bz + 690), "its perch", round(bz + PERCH))
for x, y, r, name in ((tx, ty, 150, "the lighthouse"), (bx, by - 10, 158, "the bow")):
    taken.append((x, y, r, name))

# --------------------------------------------------------------------------
# What else the sea has left there
# --------------------------------------------------------------------------
rng = random.Random(31)


def ribs_of(wx, wy, lean, n=6, side=(1, 1)):
    """The bones of a small ship"""
    rod(dry(wx, wy - 40, low(wx, wy) + 4), dry(wx + lean * n * 56, wy + n * 56, low(wx + lean * n * 56, wy + n * 56) + 4), 9, 8, BEAM, 6)
    for k in range(n):
        y, w = wy + 10 + k * 56, (54, 78, 92, 92, 80, 56, 40)[k]
        x = wx + lean * k * 56
        z = low(x, y)
        for s in (-1, 1):
            t = (0, 30, 12, 44, 5, 24)[(k + (s > 0) * 2) % 6]
            p = [(x, z - 6), (x + s * w * .62, z + 10), (x + s * w * .97, z + 52), (x + s * w, z + 122 - t)]
            for m, (a, b) in enumerate(zip(p, p[1:])):
                rod(dry(a[0], y, a[1]), dry(b[0], y, b[1]), 6.5 - m, 6 - m, BEAM, 6)
        taken.append((x, y, w + 12, "old ribs"))


ribs_of(-600, -640, .08); ribs_of(560, 560, -.05)
for x, y, r, h in ((-420, -110, 52, 66), (400, 330, 50, 62), (-430, 270, 44, 54), (420, -140, 46, 58), (-690, 130, 46, 50), (700, 140, 46, 52), (300, 640, 46, 60), (-330, -480, 48, 62),
                   (330, -560, 40, 50), (-330, 700, 40, 50), (640, 960, 60, 90), (-660, 960, 58, 84), (650, -930, 60, 86), (-640, -960, 56, 80), (0, 118, 34, 38)):
    stone(x, y, r, h, int(700 + x + y), sink=60, tex=S_ROCK)
    claim(x, y, r, "a rock")
up = high
for x, y, r, h in ((-250, 1230, 44, 58), (270, 1240, 42, 54), (250, 1560, 40, 50), (-260, 1570, 44, 56), (260, -1190, 42, 54), (-270, -1200, 44, 58), (280, -1500, 40, 52), (-280, -1490, 40, 52)):
    stone(x, y, r, h, int(300 + x + y), sink=40, tex=S_ROCK)
    claim(x, y, r, "a rock on top")
up = low
for x, y, h, r in ((-560, 2230, 620, 150), (120, 2480, 820, 190), (640, 2260, 500, 135), (-640, -2260, 560, 145), (60, -2520, 760, 180), (620, -2300, 640, 150), (-180, 2130, 300, 90), (260, -2160, 280, 90)):       # towers of rock in the sea
    p = [(-420, r * 1.5), (-20, r * 1.12), (h * .35, r * .84), (h * .7, r * .66), (h * .94, r * .42), (h, r * .12)]
    ox = 0
    for m, ((za, ra), (zb, rb)) in enumerate(zip(p, p[1:])):
        nx = ox + rng.uniform(-22, 22)
        rod(dry(x + ox, y + ox * .6, za), dry(x + nx, y + nx * .6, zb), ra, rb, S_ROCK, 9, .5)
        ox = nx
model("anchor", *dry(-470, 0, low(-470, 0) + 26), 30, 1.5, (26, 40)); claim(-470, 0, 40, "an anchor")
model("treasure", *dry(-150, NY + 60, low(-150, NY + 60) - 2), 110, .75)
model("treasure", *dry(160, SY - 65, low(160, SY - 65) - 2), 60, .75)
for x, y in ((-430, NY + 5), (0, NY + 10), (430, NY + 10), (-430, SY - 5), (0, SY - 10), (430, SY - 10)):          # lanterns in the tunnels
    z = roof(x, y)
    box(ix + x - 1, iy + y - 1, z - 26, ix + x + 1, iy + y + 1, z + 12, IRON)
    model("lantern", ix + x, iy + y, z - 46); light(ix + x, iy + y, z - 74, 200)
for x, y in ((-105, 110), (135, 140), (-560, 260), (560, 60), (-200, 930), (190, -890)):                             # fires that brought them here
    g = low(x, y)
    rod(dry(x, y, g - 20), dry(x, y, g + 84), 5, 4, MAST, 6); rod(dry(x, y, g + 80), dry(x, y, g + 94), 5, 10, IRON, 8)
    flame(ix + x, iy + y, g + 90, 15, 46); light(ix + x, iy + y, g + 112, 280, "1 0.5 0.18"); claim(x, y, 10, "a torch")
for x, y, p in ((-2300, 800, 60000), (-1900, -1700, 42000), (2300, 0, 26000), (0, 0, 9000)):                      # the light of a storm: grey, and from one side
    light(ix + x, iy + y, 2300, p, "0.62 0.74 0.95")

for name, spots in (("ammo_plank", ((-60, 70, low), (470, 60, low), (-480, -330, low), (30, -290, None), (-210, NY + 10, low), (250, 1330, high), (-240, -1330, high), (640, 330, low))),
                    ("ammo_whip", ((62, 122, low), (-520, 60, low), (470, -240, low), (30, 480, None), (210, SY - 10, low), (-250, 1400, high), (240, -1330, high), (-640, 330, low)))):
    for x, y, where in spots:
        put(name, x, y, where or (lambda *_: F0))
TOPS = {"tower": lambda *_: tz + TALL, "perch": lambda *_: bz + PERCH, "roof": lambda *_: ROOF, "hull": lambda *_: F0}
for name, x, y, where in (("item_health_mega", 30, 112, "gap"), ("item_armor_body", 0, NY + 10, low), ("item_armor_combat", 0, SY - 10, low), ("weapon_railgun", tx, ty - 122, "tower"), ("ammo_slugs", tx + 118, ty - 20, "tower"),
                          ("ammo_slugs", bx + 34, by + 130, "perch"), ("item_health_large", bx - 34, by + 130, "perch"), ("weapon_harpoon", -330, -40, low), ("weapon_rocketlauncher", 20, 390, "roof"), ("weapon_rocketlauncher", 380, -640, low),
                          ("ammo_rockets", 20, -200, "roof"), ("ammo_rockets", -420, 560, low), ("weapon_blunderbuss", 20, -420, "hull"), ("ammo_blunderbuss", 40, 620, "hull"), ("ammo_blunderbuss", -60, -160, "hull"),
                          ("weapon_kegs", -440, 345, low), ("weapon_kegs", 370, SY - 10, low), ("ammo_kegs", -400, NY + 10, low), ("ammo_kegs", 0, 1130, high), ("ammo_bullets", 520, 470, low), ("ammo_bullets", -430, -570, low),
                          ("ammo_bullets", 0, -1090, high), ("item_health", 380, 720, low), ("item_health", 350, 740, low), ("item_health", -390, -640, low), ("item_health", -360, -660, low), ("item_health_large", 20, -520, "roof"), ("item_health_large", 40, 570, "hull"),
                          ("item_armor_shard", -20, 810, low), ("item_armor_shard", 10, 800, low), ("item_armor_shard", -20, -740, low), ("item_armor_shard", 10, -750, low), ("item_armor_shard", 26, 560, "roof"), ("item_armor_shard", 26, 600, "roof")):
    put(name, x, y, (lambda *_: ROOF + 7) if where == "gap" else TOPS.get(where, where))
for x, y, where in ((-560, -170, low), (520, 230, low), (100, 830, low), (-110, -760, low), (330, NY + 10, low), (-330, SY - 10, low), (-120, 1180, high), (130, -1160, high), (-60, -480, "hull"), (60, 330, "hull")):
    ent("info_treasure", origin="%d %d %d" % (ix + x, iy + y, TOPS.get(where, where)(x, y)), ship=2, land=2); lying.append((x, y, "an X", where))
for kind, x, y, where in (("crate", 60, -560, "hull"), ("barrel", -80, -330, "hull"), ("red", 70, -120, "hull"), ("barrel", -70, 280, "hull"), ("crate", 90, 560, "hull"), ("red", -60, 660, "hull"), ("barrel", 80, 250, "roof"), ("red", 90, -480, "roof"),
                          ("crate", -540, NY + 60, low), ("barrel", 530, NY - 50, low), ("red", 230, NY + 70, low), ("crate", 540, SY - 60, low), ("barrel", -540, SY + 40, low), ("red", -210, SY + 55, low), ("crate", -520, -260, low), ("barrel", -495, -290, low),
                          ("red", 470, 255, low), ("crate", 330, 860, low), ("barrel", -340, -850, low), ("crate", 180, 1300, high), ("red", -190, 1500, high), ("barrel", 190, -1240, high), ("crate", -200, -1420, high)):
    ent("misc_breakable", origin="%d %d %d" % (ix + x, iy + y, TOPS.get(where, where)(x, y) - 1), angle=(x + y) % 90, kind=kind, ship=2, land=2)
    claim(x, y, 14, "a " + kind) if callable(where) else None
for x, y, where in ((-380, -330, low), (420, 560, low), (-400, 640, low), (420, -230, low), (230, NY + 5, low), (-230, SY - 5, low), (-300, NY + 10, low), (290, SY - 10, low), (130, 1130, high), (-130, -1110, high), (20, -340, "hull"), (30, 420, "hull"), (-180, 150, low), (190, 90, low)):
    ent("info_player_deathmatch", origin="%d %d %d" % (ix + x, iy + y, TOPS.get(where, where)(x, y) + 28), angle=int(math.degrees(math.atan2(100 - y, -x))) % 360); lying.append((x, y, "a start", where))
for x, y, name, where in lying:
    for a, b, r, other in taken:
        if where in (low, high) and math.hypot(x - a, y - b) < r + 18 and other != "a pier" and not (where is low and (other in ("the lighthouse", "the bow", "a rock on top") or roofed(x, y))) and not (where is high and other in ("gold",)):
            print("shore: %s at %d %d near %s at %d %d (%s)" % (name, x, y, other, a, b, "low" if where is low else "high"))
    if where is low and (roofed(x, y) and roof(x, y) < low(x, y) + 60 or low(x, y) < -4 or not roofed(x, y) and high(x, y) > low(x, y) + 4) or where is high and high(x, y) < 200:
        print("shore: %s at %d %d is in the rock, in the water, or over nothing (%s)" % (name, x, y, "low" if where is low else "high"))


def nearest(b, by_=21200):
    """(as nearer in cave.py) q3map2 moves the models of a func_ship by its "origin", but not its brushes and patches"""
    three, five = r"\( (\S+) (\S+) (\S+) \)", r"\( (\S+) (\S+) (\S+ \S+ \S+) \)"
    return "\n".join(re.sub(three if "( (" not in l else five, lambda m: "( %s %.6g %s )" % (m[1], float(m[2]) - by_, m[3]), l) if l.count("(") > 1 else l for l in b.split("\n"))


ent("func_ship", [nearest(b) for b in shore], ship=2, land=2, part="isle", targetname="ship4", origin="0 21200 0", _cs=1, _rs=1)
for i, b in enumerate(wreck):
    ent("func_wreck", [nearest(q) for q in b], count=i, land=2, origin="0 21200 0", _cs=1, _rs=1)
print("shore:", len(wreck), "pieces that break")
into = world
# clouds nobody sees: they keep the evening sun away from here (q3map2 only)
for a in ((-3400, -3900, 2900, 3400, 3900, 2916), (-3416, -3900, -300, -3400, 3900, 2916), (3400, -3900, -300, 3416, 3900, 2916), (-3400, -3916, -300, 3400, -3900, 2916), (-3400, 3900, -300, 3400, 3916, 2916)):
    box(ix + a[0], iy + a[1], a[2], ix + a[3], iy + a[4], a[5], T + "stormshade")
for i in range(-9, 10):                                         # places for the bots
    for j in range(-18, 19):
        x, y = i * 100, j * 100
        inside = any(S0 - 10 < y < S1 + 10 or N0 - 10 < y < N1 + 10 for _ in (0,)) and -205 < x < 160
        if low(x, y) > -16 and not inside and (not (high(x, y) > low(x, y) + 4) or roofed(x, y) and roof(x, y) > low(x, y) + 74):
            NODE(x, y, low(x, y))
        if high(x, y) > low(x, y) + 12 and math.hypot(x - tx, y - ty) > 130 and math.hypot(x - bx, y - by) > 165:
            NODE(x, y, high(x, y))
for a, b in WAYS:
    for k in range(29):
        x = a[0] + (b[0] - a[0]) * k / 28
        if abs(x) < 700:
            NODE(x, a[1] - 26 * math.sin(x / 150), low(x, a[1]))
for cy, top in ((NY, NTOP), (SY, STOP)):                         # and up the ridges
    s = 1 if cy > 0 else -1
    for sx in (-1, 1):
        for k in range(11):
            x, y = sx * (520 - 125 * k / 10), cy - s * (640 - 490 * k / 10)
            NODE(x, y, max(high(x, y), low(x, y)))
