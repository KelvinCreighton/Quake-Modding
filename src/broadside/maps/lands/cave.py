# Skull Grotto: a mountain with a hole through it, and the ship sails right in. (broadside.py runs this with
# everything it has itself.) It's made far in front of the ships. "origin" of the func_ship says how far from
# where the island is made: in its own numbers it's in the same place, so the game treats both alike.
#
#   low    the floor (ground), and tunnels through the rock in the middle, whose roof is below()
#   high   the top of that rock (above). Its ends go down to the beach
ix, iy = 0, 5400                                                # LAND 1 in g_ships.c: 10600 in front of the island
me = 3
into = cave = []
ROCK, FLOOR, CRYS, CRYS2 = T + "c_rock", T + "c_floor", T + "c_crystal1", T + "c_crystal2"
HALF, HIGH, SQUARE, REACH = 2250, 1900, .6, 2400                # the shell (CAVE in tools/make_assets.py)
MAPPED += ("stonev", "shellv", "shellin", "skullrock", "cliffrock")
TOPZ = 300
ease = lambda k: (lambda c: c * c * (3 - 2 * c))(min(1, max(0, k)))
taken, lying = [], []


def ground(x, y):
    r = math.hypot(x / 950, y / 2200) * (1 + .035 * math.sin(5 * math.atan2(y, abs(x) + 1)))
    z = 56 if r < .66 else 56 - 126 * (r - .66) / .34 if r < 1 else -70 - 2200 * (r - 1)
    return z + (3 * math.sin(x / 70) * math.cos(y / 90) if r < 1 else 0)


def above(x, y):
    """The top of the rock"""
    z = TOPZ - (TOPZ - 34) * ease((abs(y) - 930) / 680)
    z -= 130 * ease((abs(y) - 1390) / 360)                      # and under the beach
    side = ease((abs(x) - 470 - 28 * math.sin(y / 150)) / 120)
    return z - (z + 60) * side + 7 * math.sin(x / 75 + 1) * math.sin(y / 95)


def off(x, y, a, b):
    """How far from the way from a to b"""
    dx, dy = b[0] - a[0], b[1] - a[1]
    k = max(0, min(1, ((x - a[0]) * dx + (y - a[1]) * dy) / (dx * dx + dy * dy)))
    return math.hypot(x - a[0] - k * dx, y - a[1] - k * dy)


bend = lambda y: 55 * math.sin(y / 260) * (1 - ease((230 - abs(y - 135)) / 80))
WAYS = [((-900, -105), (900, -105)), ((-900, 375), (900, 375))]
for s in (-1, 1):
    WAYS += [((s * 330, -105), (s * 330, -620)), ((s * 330, -620), (0, -620)), ((s * 330, 375), (s * 330, 850)), ((s * 330, 850), (0, 850))]
SHAFT = (0, 135, 125)                                           # the hole in its roof


def below(x, y):
    """The roof of the tunnels. Under the floor: there's none"""
    z = lambda d, half, high: high - max(0, d - half) / 62 * 190
    top = z(abs(x - bend(y)), 78, 226 + 12 * math.sin(y / 120))
    for a, b in WAYS:
        top = max(top, z(off(x, y, a, b), 76, 222))
    top = max(top, z(math.hypot(x, y - 135), 232, 262))
    for s in (-1, 1):
        for y0 in (-620, 850):
            top = max(top, z(math.hypot(x - s * 330, y - y0), 112, 240))
    return top


def net(f, size):
    """f as it really is, made of triangles"""
    def z(x, y):
        i, j = math.floor(x / size), math.floor(y / size)
        u, v = x / size - i, y / size - j
        a, b, c, d = (f((i + p) * size, (j + q) * size) for p, q in ((0, 0), (1, 0), (1, 1), (0, 1)))
        if (i >= 0) == (j >= 0):
            return a + (b - a) * u + (c - b) * v if u > v else a + (c - d) * u + (d - a) * v
        return a + (b - a) * u + (d - a) * v if u + v < 1 else c + (d - c) * (1 - u) + (b - c) * (1 - v)
    return z


FINE = 80
low, high, roof = net(ground, CELL), net(above, FINE), net(below, FINE)
up = low                                                        # (what the helpers of the island stand things on)


def corners(size, i, j):
    q = [(i * size, j * size), ((i + 1) * size, j * size), ((i + 1) * size, (j + 1) * size), (i * size, (j + 1) * size)]
    return [[q[k] for k in t] for t in (((0, 1, 2), (0, 2, 3)) if (i >= 0) == (j >= 0) else ((0, 1, 3), (1, 2, 3)))]


def wedge(pts, tops, bottoms, top, bottom, sides, scale=.5):
    """A piece with three corners. tops, bottoms: heights there"""
    p = [(ix + x, iy + y) for x, y in pts]
    f = []
    for z, tex, s in ((tops, top, 1), (bottoms, bottom, -1)):
        a, b, c = ((p[k][0], p[k][1], z[k]) for k in range(3))
        n = unit(cross([b[k] - a[k] for k in range(3)], [c[k] - a[k] for k in range(3)]))
        n = n if n[2] * s > 0 else tuple(-c for c in n)
        f.append(face(a, n, tex, scale))
    mx, my = sum(q[0] for q in p) / 3, sum(q[1] for q in p) / 3
    for k in range(3):
        (x1, y1), (x2, y2) = p[k], p[(k + 1) % 3]
        nx, ny = y2 - y1, x1 - x2
        l = math.hypot(nx, ny)
        if nx * (x1 - mx) + ny * (y1 - my) < 0:
            nx, ny = -nx, -ny
        f.append(face((x1, y1, 0), (nx / l, ny / l, 0), sides[k], scale))
    add(brush(f))


for i in range(-10, 10):                                        # the floor
    for j in range(-20, 20):
        for t in corners(CELL, i, j):
            z = [ground(*p) for p in t]
            if max(z) > -330:
                wedge(t, z, [min(-335, min(z) - 40)] * 3, FLOOR, CAULK, [CAULK] * 3)
rock = {}                                                       # and the rock on it
for i in range(-9, 9):
    for j in range(-22, 22):
        for t in corners(FINE, i, j):
            a, b, g = [above(*p) for p in t], [below(*p) for p in t], [ground(*p) for p in t]
            if max(p - q for p, q in zip(a, g)) < 2 or math.hypot(sum(p[0] for p in t) / 3 - SHAFT[0], sum(p[1] for p in t) / 3 - SHAFT[1]) < SHAFT[2]:
                continue
            tunnel = any(q > h - 5 for q, h in zip(b, g))
            if tunnel and any(p - max(q, -90) < 22 for p, q in zip(a, b)):
                continue                                        # no roof over it any more: a ditch
            rock[tuple(sorted(t))] = (t, a, [max(q, -90) for q in b] if tunnel else [-90] * 3, tunnel)
edges = {}
for t, _, _, _ in rock.values():
    for k in range(3):
        e = tuple(sorted((t[k], t[(k + 1) % 3])))
        edges[e] = edges.get(e, 0) + 1
for t, a, b, tunnel in rock.values():
    wedge(t, [max(p, q + 1) for p, q in zip(a, b)], b, ROCK, ROCK if tunnel else CAULK, [CAULK if edges[tuple(sorted((t[k], t[(k + 1) % 3])))] > 1 else ROCK for k in range(3)])
inside = lambda x, y: any(math.hypot(x - sum(p[0] for p in t) / 3, y - sum(p[1] for p in t) / 3) < 40 for t, _, _, _ in rock.values())


def roofed(x, y):
    """Is there rock over this place on the floor?"""
    return abs(x) < 720 and abs(y) < 1760 and high(x, y) > -20 and high(x, y) - max(roof(x, y), -90) > 22 and high(x, y) > low(x, y) + 2 and math.hypot(x - SHAFT[0], y - SHAFT[1]) > SHAFT[2] + 20


def level(x, y):
    """Where you land from above"""
    return high(x, y) if roofed(x, y) else low(x, y)


# --------------------------------------------------------------------------
# The shell: walls and a vault, and the mountain round it (a model)
# --------------------------------------------------------------------------
def vault(k):
    if k < .04: return HALF, -330 + 330 * k / .04
    if k > .96: return -HALF, -330 + 330 * (1 - k) / .04
    a = (k - .04) / .92 * math.pi
    c = math.cos(a)
    return HALF * math.copysign(abs(c) ** SQUARE, c), HIGH * math.sin(a) ** SQUARE


ALONG, ROUND = 18, 32
SKYHOLE = (0, 135, 330)


def shell(k, j):
    """A point of it. Rough, but not at the two ends, and never into the ways of the ships"""
    x, z = vault(k / ROUND)
    y = -REACH + 2 * REACH * j / ALONG
    if 0 < j < ALONG:
        r = 1 + .045 * math.sin(k * 1.9 + j * 1.3) * math.sin(j * 1.7 + k * .6) + .03
        y += 45 * math.sin(k * 2.7 + j)
        x, z = x * r, z * r if z > 0 else z
        if abs(x) < 900 and z > 1000:                           # over the middle it hangs lower
            z -= 330 * (1 - abs(x) / 900) * (1 - (abs(y) / REACH) ** 4)
    return x, y, z


def slab(pts, thick, tex, scale=1.0):
    """A piece with three corners that you see from the side where they go round clockwise"""
    a, b, c = pts
    n = unit(cross([b[k] - a[k] for k in range(3)], [c[k] - a[k] for k in range(3)]))
    f = [face(a, n, tex, scale), face(tuple(a[k] - thick * n[k] for k in range(3)), tuple(-q for q in n), CAULK)]
    m = [sum(p[k] for p in pts) / 3 for k in range(3)]
    for p, q in ((a, b), (b, c), (c, a)):
        e = unit(cross([q[k] - p[k] for k in range(3)], n))
        if dot(e, [m[k] - p[k] for k in range(3)]) > 0:
            e = tuple(-w for w in e)
        f.append(face(p, e, CAULK))
    add(brush(f))


def seen(pts):
    a, b, c = pts
    n = cross([b[k] - a[k] for k in range(3)], [c[k] - a[k] for k in range(3)])
    to = (ix - a[0], 0, 500 - a[2])
    return pts if dot(n, to) > 0 else [a, c, b]


for k in range(ROUND):
    for j in range(ALONG):
        q = [shell(k, j), shell(k + 1, j), shell(k + 1, j + 1), shell(k, j + 1)]
        q = [(ix + x, iy + y, z) for x, y, z in q]
        mid = [sum(p[m] for p in q) / 4 for m in range(3)]
        if mid[2] > 1000 and math.hypot(mid[0] - ix - SKYHOLE[0], mid[1] - iy - SKYHOLE[1]) < SKYHOLE[2]:
            continue                                            # daylight
        for t in ((0, 1, 2), (0, 2, 3)):
            slab(seen([q[m] for m in t]), 60, ROCK)


def ceiling(x, y):
    """How high the vault is over this place (about)"""
    best = 1e9
    for k in range(4, ROUND - 3):
        for j in range(ALONG + 1):
            p = shell(k, j)
            d = math.hypot(p[0] - x, p[1] - y)
            if d < best:
                best, z = d, p[2]
    return z


model("skullrock", ix, iy, 0, 0, 10)
model("skulleyes", ix, iy, 0, 0, 10)
for k in range(9):                                              # the light that falls through the hole
    w, r = k * math.pi / 9, 150
    c, s = math.cos(w) * r, math.sin(w) * r
    if k % 3 == 0:
        patch([[(ix + m * c * n, iy + 135 + m * s * n, z) for m in (-1, 0, 1)] for z, n in ((1750, 1.5), (900, 1.25), (70, 1.0))], T + "c_ray", (1, 1))

# --------------------------------------------------------------------------
# What's in it
# --------------------------------------------------------------------------
rng = random.Random(23)
dry = lambda x, y, z: (ix + x, iy + y, z)


def spike(x, y, z, to, r, tex, sides=6):
    """A crystal from (x, y, z) along "to" """
    a, b = dry(x, y, z), dry(x + to[0], y + to[1], z + to[2])
    e = unit(to)
    a = tuple(a[k] - 14 * e[k] for k in range(3))
    m = tuple(a[k] + (b[k] - a[k]) * .74 for k in range(3))
    rod(a, m, r * .82, r, tex, sides, .5); rod(m, b, r, .5, tex, sides, .5)


def crystals(x, y, size, tex, many=5, z=None, down=False, power=None):
    z = (level(x, y) if z is None else z)
    s = -1 if down else 1
    spike(x, y, z, (rng.uniform(-.2, .2) * size, rng.uniform(-.2, .2) * size, s * size), size * .15, tex)
    w = rng.uniform(0, 6)
    for k in range(many):
        w += 2 * math.pi / many
        l, t = size * rng.uniform(.38, .72), rng.uniform(.45, .95)
        spike(x + size * .1 * math.cos(w), y + size * .1 * math.sin(w), z, (l * math.sin(t) * math.cos(w), l * math.sin(t) * math.sin(w), s * l * math.cos(t)), size * rng.uniform(.07, .11), tex)
    light(ix + x, iy + y, z + s * size * .7, power or size * 2.4, "0.35 0.9 1" if tex == CRYS else "0.75 0.4 1")
    if not down:
        claim(x, y, size * .3, "a crystal")


for s in (-1, 1):                                               # the piers, as at the island
    for y in PIERS:
        for x in range(580, 1220, 90):
            taken.append((s * x, y, 62, "a pier"))
        yy = iy + y
        box(ix + s * (EDGE - 240), yy - 45, 230, ix + s * EDGE, yy + 45, 246, BEAM, DECK)
        for x in (EDGE - 26, EDGE - 100, EDGE - 218):
            for d in (-38, 38):
                rod((ix + s * x, yy + d, -330), (ix + s * x, yy + d, 230 if x != EDGE - 218 else 290), 7, 6, MAST)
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
            rod((ix + s * (EDGE - 218), yy + d, 214), (ix + s * (EDGE - 102), yy + d, 120), 4, 4, BEAM, 4)
            model("lantern", ix + s * (EDGE - 220), yy + d, 305)
        light(ix + s * (EDGE - 230), yy, 300, 190)

HANG = [(0, -330), (0, -860), (0, 640), (-330, -360), (330, -360), (-330, 620), (330, 620), (-440, -105), (440, -105), (-440, 375), (440, 375), (-170, -620), (170, -620), (-170, 850), (170, 850)]
for x, y in HANG:                                               # lanterns under the roofs of the tunnels
    x += bend(y) if x == 0 else 0
    z = roof(x, y)
    box(ix + x - 1, iy + y - 1, z - 26, ix + x + 1, iy + y + 1, z + 12, IRON)
    model("lantern", ix + x, iy + y, z - 46); light(ix + x, iy + y, z - 74, 150)
for x, y, r, a, b in ((-350, 610, 96, 0, 0), (350, 610, 96, 0, 0), (-350, -400, 104, 0, 0), (350, -400, 104, 0, 0)):      # columns that carry the vault
    h = ceiling(x, y) + 60
    zs = [(high(x, y) - 70, r * 1.25), (high(x, y) + 60, r * .86), (high(x, y) + 330, r * .62), (h - 420, r * .75), (h - 160, r * 1.2), (h, r * 2.1)]
    for (za, ra), (zb, rb) in zip(zs, zs[1:]):
        rod(dry(x, y, za), dry(x, y, zb), ra, rb, ROCK, 9, .5)
    claim(x, y, r * .95, "a column")
for k in range(46):                                             # stone icicles, up there
    x, y = rng.uniform(-1000, 1000), rng.uniform(-2100, 2100)
    if math.hypot(x, y - 135) < 420:
        continue
    z, l, r = ceiling(x, y) + 40, rng.uniform(190, 480), rng.uniform(30, 62)
    rod(dry(x, y, z), dry(x + rng.uniform(-15, 15), y + rng.uniform(-15, 15), z - l), r, 1.5, ROCK, 6, .5)
for x, y, h in ((-790, -520, 210), (770, -560, 180), (-790, 760, 190), (770, 800, 230), (-560, -1130, 150), (560, 1200, 160), (590, -1090, 210), (-585, 1160, 200), (0, -1720, 120), (60, 1710, 130), (-790, 130, 120), (765, 140, 130)):     # and from below
    g = low(x, y)
    if min(math.hypot(x - a, y - b) for a, b, _, _ in taken) < 120:
        x += 0
    rod(dry(x, y, g - 50), dry(x + 6, y - 4, g + h * .55), 54, 25, ROCK, 8, .5); rod(dry(x + 6, y - 4, g + h * .55), dry(x + 2, y + 3, g + h), 25, 2, ROCK, 8, .5)
    rod(dry(x + 52, y + 26, g - 40), dry(x + 54, y + 30, g + h * .42), 24, 1.5, ROCK, 7, .5)
    claim(x, y, 48, "a stone")
for x, y, r, h in ((-300, 80, 58, 66), (300, 170, 56, 64), (-120, 830, 48, 58), (170, -470, 50, 62), (-270, -900, 52, 60), (290, 960, 50, 58)):     # something to hide behind, on top
    up = high
    stone(x, y, r, h, int(500 + x + y), sink=40)
    claim(x, y, r, "a rock")
for x, y, r, h in ((-735, -330, 44, 60), (735, -340, 42, 58), (-735, 600, 44, 62), (735, 610, 46, 60), (380, -1290, 56, 64), (-390, 1320, 56, 62)):
    up = low
    stone(x, y, r, h, int(900 + x + y), sink=60)
    claim(x, y, r, "a rock")
up = low
# crystals
for x, y, size, tex, many in ((-205, 300, 120, CRYS, 6), (205, -28, 120, CRYS, 6), (-200, -35, 90, CRYS2, 5), (200, 305, 92, CRYS2, 5), (-405, -690, 74, CRYS2, 5), (405, -690, 74, CRYS, 5), (-405, 920, 74, CRYS, 5), (405, 920, 74, CRYS2, 5)):
    crystals(x, y, size, tex, many, z=low(x, y))
for x, y, size, tex, many in ((-170, -790, 150, CRYS, 6), (170, -800, 135, CRYS, 6), (-165, -985, 95, CRYS2, 5), (170, -985, 105, CRYS2, 5), (-440, 200, 100, CRYS2, 6), (440, -160, 105, CRYS, 6), (-420, 860, 80, CRYS, 5), (395, 790, 85, CRYS2, 5)):
    crystals(x, y, size, tex, many, z=high(x, y))
for x, y, size, tex in ((-770, -900, 150, CRYS2), (775, 1010, 150, CRYS), (-790, 1060, 130, CRYS), (770, -1010, 140, CRYS2), (-330, -1480, 110, CRYS), (330, 1500, 115, CRYS2)):
    crystals(x, y, size, tex, 6, z=low(x, y))
for k, j, size, tex in ((4, 4, 330, CRYS), (28, 5, 330, CRYS2), (4, 13, 330, CRYS2), (28, 13, 330, CRYS), (12, 3, 300, CRYS2), (20, 15, 300, CRYS), (3, 9, 260, CRYS), (29, 9, 260, CRYS)):      # big ones in the walls
    x, y, z = shell(k, j)
    to = unit((-x, 0, 500 - z))
    for m in range(6):
        l = size * rng.uniform(.5, 1)
        spike(x + rng.uniform(-60, 60) * (z > 1200), y + rng.uniform(-110, 110), z + rng.uniform(-70, 70), (to[0] * l + rng.uniform(-.4, .4) * l, rng.uniform(-.5, .5) * l, to[2] * l + rng.uniform(-.3, .3) * l), size * rng.uniform(.08, .13), tex)
    light(ix + x + to[0] * 330, iy + y, z + to[2] * 330, 900, "0.35 0.85 1" if tex == CRYS else "0.75 0.42 1")
light(ix, iy + 135, 1500, 1500, "1 0.86 0.68"); light(ix, iy + 135, 420, 420, "1 0.86 0.68")
for y in (-1700, -800, 900, 1800):                              # (it's a cave, not a grave)
    light(ix, iy + y, 1050, 1000, "0.55 0.62 0.85")
    for s in (-1, 1):
        light(ix + s * 1500, iy + y, 640, 780, "0.42 0.62 0.85")
for s in (-1, 1):                                               # warm fires at both mouths
    for y in (-1480, 1480):
        x = s * 250
        g = low(x, y)
        rod(dry(x, y, g - 20), dry(x, y, g + 84), 5, 4, MAST, 6); rod(dry(x, y, g + 80), dry(x, y, g + 94), 5, 10, IRON, 8)
        flame(ix + x, iy + y, g + 90, 15, 46); light(ix + x, iy + y, g + 112, 300, "1 0.5 0.18"); claim(x, y, 10, "a torch")
# the siren's place: a shell as big as a boat, between crystals
gz = high(0, -905)
for w, z in ((104, 12), (84, 26)):
    poly([(ix + w * math.cos((k + .5) * math.pi / 4), iy - 915 + w * math.sin((k + .5) * math.pi / 4)) for k in range(8)], gz - 60, gz + z, ROCK, scale=.5)
model("bigshell", ix, iy - 925, gz + 70, 90, 1.25, (44, 78))
claim(0, -915, 84, "the shell")
# a stone in the middle of the hall, where the geode gun lies
gz = low(0, 135)
poly([(ix + 62 * math.cos((k + .5) * math.pi / 4), iy + 135 + 62 * math.sin((k + .5) * math.pi / 4)) for k in range(8)], gz - 30, gz + 15, ROCK, scale=.5)
for x, y in ((-690, -230), (690, 250), (-560, -700), (570, 960), (-470, 1240), (460, -1220), (-250, -1420), (240, 1380), (-60, -250), (70, 560), (-300, -520), (300, 760), (-120, -690), (110, 900)):
    x += bend(y) if abs(x) < 80 else 0
    model("glowcap", ix + x, iy + y, low(x, y) - 1, rng.randrange(360), rng.uniform(.9, 1.7)); light(ix + x, iy + y, low(x, y) + 34, 85, "0.35 0.95 1")
model("treasure", ix + 330, iy - 690, low(330, -690) - 3, 70, .75); claim(330, -690, 50, "gold")


def put(name, x, y, where, h=0, **keys):
    ent(name, origin="%d %d %d" % (ix + x, iy + y, where(x, y) + 24 + h), **keys)
    lying.append((x, y, name, where))


put("weapon_conch", 0, -770, high, wait=30)
put("weapon_geode", 0, 135, low, 16, wait=30)
for name, spots in (("ammo_conch", ((-60, -700, high), (75, -690, high), (-250, 380, high), (260, 420, high), (0, 1130, low), (-620, -760, low), (620, 700, low), (330, -240, low), (-330, 520, low), (0, -1400, low))),
                    ("ammo_geode", ((-70, 90, low), (75, 185, low), (300, -200, high), (-300, -130, high), (0, 480, high), (330, 480, low), (-330, -230, low), (-620, 900, low), (640, -780, low), (0, 1400, low)))):
    for x, y, where in spots:
        put(name, x + (bend(y) if x == 0 and where is low else 0), y, where)
for name, x, y, where in (("item_health_mega", 0, 720, high), ("item_armor_body", -330, -620, low), ("weapon_railgun", 0, 300, high), ("ammo_slugs", 90, 640, high), ("weapon_blunderbuss", -330, 780, low), ("ammo_blunderbuss", -230, -640, low),
                          ("weapon_harpoon", 640, 20, low), ("weapon_kegs", 330, 780, low), ("ammo_kegs", -640, 20, low), ("weapon_rocketlauncher", -200, -300, high), ("ammo_rockets", 200, -640, low), ("item_armor_combat", 200, 850, low),
                          ("item_armor_shard", -25, -1130, low), ("item_armor_shard", 0, -1150, low), ("item_armor_shard", 25, -1130, low), ("item_health_large", 0, -420, low), ("item_health_large", 0, 700, low), ("item_health", 250, -105, low),
                          ("item_health", -250, 375, low), ("item_health", 430, -560, high), ("item_health", -420, 480, high), ("ammo_bullets", -640, 1000, low), ("ammo_bullets", 640, -980, low), ("ammo_bullets", 160, 60, high)):
    put(name, x + (bend(y) if x == 0 and where is low else 0), y, where)
for x, y, where in ((-650, -930, low), (600, -640, low), (-600, 690, low), (650, 1060, low), (0, 1240, low), (240, -130, high), (-230, 560, high), (330, 850, low)):
    ent("info_treasure", origin="%d %d %d" % (ix + x, iy + y, where(x, y)), ship=2, land=1); lying.append((x, y, "an X", where))
for kind, x, y, where in (("crate", -600, -850, low), ("barrel", -632, -872, low), ("crate", 600, 975, low), ("red", 640, 990, low), ("red", -605, 1010, low), ("crate", 605, -450, low), ("barrel", -400, -560, low), ("barrel", 250, 795, low),
                          ("red", 270, -560, low), ("crate", -270, 900, low), ("red", -60, -1230, low), ("barrel", 330, -960, high), ("crate", 160, 380, high), ("red", -170, 200, high), ("barrel", 400, 340, high), ("crate", -400, -120, high),
                          ("crate", -690, 700, low), ("barrel", 690, -420, low)):
    ent("misc_breakable", origin="%d %d %d" % (ix + x, iy + y, where(x, y) - 2), angle=(x + y) % 90, kind=kind, ship=2, land=1)
    claim(x, y, 14, "a " + kind)
for x, y in ((0, -640), (-90, -790), (95, -640), (0, 690), (90, 560), (-230, 400), (250, 250), (-160, -120), (40, 380), (0, 1290), (0, -1330), (-640, -105), (640, -105), (-640, 375), (640, 375), (-320, -680), (300, 720), (-620, 820), (620, -860)):      # loose ones: shoot them down
    z = ceiling(x, y)
    ent("misc_breakable", origin="%d %d %d" % (ix + x, iy + y, z - 30 if abs(x) < 900 else z), angle=(x * 7 + y) % 360, kind="spike", ship=2, land=1, drop=int(z - 30 - level(x, y)))
for x, y, where in ((-230, -480, high), (240, -330, high), (-90, 420, high), (200, 720, high), (-250, 760, high), (0, -470, low), (-330, 640, low), (330, -480, low), (-600, 200, low), (610, 90, low), (-630, -1040, low), (640, 900, low), (90, 1450, low), (-90, -1480, low)):
    ent("info_player_deathmatch", origin="%d %d %d" % (ix + x, iy + y, where(x, y) + 28), angle=int(math.degrees(math.atan2(135 - y, -x))) % 360); lying.append((x, y, "a start", where))
for x, y, name, where in lying:
    for a, b, r, other in taken:
        if math.hypot(x - a, y - b) < r + 18 and other != "a pier" and not (where is low and other == "a column"):
            print("cave: %s at %d %d near %s at %d %d (%s)" % (name, x, y, other, a, b, "low" if where is low else "high"))
    if where is low and roofed(x, y) and roof(x, y) < low(x, y) + 60 or where is high and not roofed(x, y):
        print("cave: %s at %d %d is in the rock, or over nothing (%s)" % (name, x, y, "low" if where is low else "high"))


def nearer(b):
    """q3map2 moves the models of a func_ship by its "origin", but not its brushes and patches: so we do"""
    three, five = r"\( (\S+) (\S+) (\S+) \)", r"\( (\S+) (\S+) (\S+ \S+ \S+) \)"
    return "\n".join(re.sub(three if l.count("(") > 1 and "( (" not in l else five, lambda m: "( %s %.6g %s )" % (m[1], float(m[2]) - 10600, m[3]), l) if l.count("(") > 1 else l
                     for l in b.split("\n"))


cave = [nearer(b) for b in cave]
ent("func_ship", cave, ship=2, land=1, part="isle", targetname="ship3", origin="0 10600 0", _cs=1, _rs=1)
into = world
for i in range(-9, 10):                                         # places for the bots
    for j in range(-18, 19):
        x, y = i * 100, j * 100
        if low(x, y) > -14 and (not roofed(x, y) or roof(x, y) > low(x, y) + 74):
            NODES.append("%d %d %d 3 0" % (ix + x, iy + y, low(x, y) + 26))
        if roofed(x, y) and high(x, y) > low(x, y) + 12:
            NODES.append("%d %d %d 3 0" % (ix + x, iy + y, high(x, y) + 26))
for a, b in WAYS + [((0, -1250), (0, 1250))]:                   # and along the middle of each tunnel
    n = int(math.hypot(b[0] - a[0], b[1] - a[1]) / 60)
    for k in range(n + 1):
        x, y = a[0] + (b[0] - a[0]) * k / n, a[1] + (b[1] - a[1]) * k / n
        x += bend(y) if a[0] == b[0] == 0 else 0
        if abs(x) < 560:
            NODES.append("%d %d %d 3 0" % (ix + x, iy + y, low(x, y) + 26))
for s in (-1, 1):
    for y in PIERS:
        for x, z in [(EDGE - 25, 246), (EDGE - 100, 246), (EDGE - 170, 246), (EDGE - 230, 246)] + [(EDGE - 240 - 14 * k, 246 - 8 * k) for k in range(4, 27, 4)]:
            if z > low(s * x, y):
                NODES.append("%d %d %d 3 0" % (ix + s * x, iy + y, z + 26))
