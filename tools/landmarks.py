"""More details around the landmarks: called by tools/details.py (into the same models/details/objects.obj).

  - the Motherland: a paved ring round the mound and an alley up to the stairs, the eternal flame (a bronze star),
    wreaths at the foot of the stairs, benches, flower beds, lamps
  - the road up to Hotel Panorama (tools/mountain_road.py): guard rails where the ground falls away, a sign at its
    start; benches, planters and bins on the hotel's car park
  - Chernobyl: the concrete fence of the plant with barbed wire on top, radiation signs on it, a power line (concrete
    portals, insulators, sagging wires) towards the north, a transformer yard, concrete blocks, abandoned vehicles,
    dead trees
  - Duga: a mesh fence along the antenna wall, guard huts, wooden poles with wires, "forbidden zone" signs, concrete
    blocks, an abandoned truck, dead trees
  - the squares of the yards (tools/paths.py): a round flower bed, benches round the ring, bins, lamps, a ring of
    leafy trees; lamps and a bench along their paths
  - the yards all over the town: playgrounds (swings, a slide, a climbing frame, a sandpit), poles for drying the
    laundry, carpet-beating racks, benches
  - trees on the empty grass of the town: poplars near the roads, lindens and birches (tools/leafy_trees.py) and some
    conifers elsewhere
Lamps and abandoned vehicles go in models/city/props.txt, trees in models/trees/trees_near.txt (between markers).
"""
import math
import os
import random

import numpy as np
from PIL import Image, ImageDraw, ImageFont

PROPS_MARK = "# --- landmarks.py: lamps and abandoned vehicles ---"
TREES_MARK = "# --- landmarks.py: more trees ---"
MAX_NEW_TREES = 1100
FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"

MATERIALS = {
    "Bark": "../trees/bark.jpg", "Bronze": "../city/bronze.jpg", "Flame": "flame.png", "FenceMesh": "../city/fence_mesh.png",
    "RadSign": "rad_sign.png", "ZoneSign": "zone_sign.jpg", "RoadSign": "road_sign.jpg", "Concrete": "../city/concrete.jpg",
    "Rust": "rust.jpg", "Sand": "sand.png", "Wreath": "wreath.png", "Insulator": "../city/glass.jpg",
}


class Ctx:
    pass


def setup(D, ground_at, occupied, grid):
    """D: the module tools/details.py (its primitives, its mesh)"""
    c = Ctx()
    c.D, c.ground_at, c.occupied, c.grid = D, ground_at, occupied, grid
    c.rng = random.Random(77)
    c.props, c.trees = [], []
    c.tour = np.zeros((0, 3))
    c.counts = {}
    D.MATERIALS.update(MATERIALS)
    return c


def count(c, what, n=1):
    c.counts[what] = c.counts.get(what, 0) + n


# --- geometry ---------------------------------------------------------------------------------------------------

def beam(c, mtl, a, b, w, h=None, uv_scale=1.0):
    """a bar from a to b (3D), w wide, h high (= w), its four sides"""
    a, b = np.asarray(a, float), np.asarray(b, float)
    h = w if h is None else h
    d = b - a
    L = np.linalg.norm(d)
    if L < 1e-6:
        return
    d /= L
    s = np.cross(d, [0.0, 1.0, 0.0])
    if np.linalg.norm(s) < 1e-3:
        s = np.array([1.0, 0.0, 0.0])
    s /= np.linalg.norm(s)
    u = np.cross(s, d)
    corners = [s * w / 2 + u * h / 2, -s * w / 2 + u * h / 2, -s * w / 2 - u * h / 2, s * w / 2 - u * h / 2]
    v = L / uv_scale
    for k in range(4):
        p, q = corners[k], corners[(k + 1) % 4]
        out = (p + q) / 2
        quad = [a + p, a + q, b + q, b + p]
        n = np.cross(quad[1] - quad[0], quad[2] - quad[0])
        if np.dot(n, out) < 0:
            quad = quad[::-1]
        c.D.M.quad("obj", mtl, *quad, uv=((0, 0), (w / uv_scale, 0), (w / uv_scale, v), (0, v)), tile_at=tuple(a))


def wire(c, a, b, sag, w=0.04, mtl="SteelDark", pieces=8):
    a, b = np.asarray(a, float), np.asarray(b, float)
    pts = []
    for k in range(pieces + 1):
        t = k / pieces
        p = a + (b - a) * t
        p[1] -= sag * 4 * t * (1 - t)
        pts.append(p)
    for p, q in zip(pts[:-1], pts[1:]):
        beam(c, mtl, p, q, w)


def plate(c, mtl, center, width, height, yaw, double=True):
    """a flat sign facing yaw's local +z (both sides)"""
    D = c.D
    r = D.rot(yaw)
    x, y, z = center
    dx, dz = r(width / 2, 0.0)
    D.M.quad("obj", mtl, (x - dx, y, z - dz), (x + dx, y, z + dz), (x + dx, y + height, z + dz),
             (x - dx, y + height, z - dz), double=double, tile_at=(x, y, z))


def free(c, x, z, r, margin=0.5):
    return not c.D.inside_any(c.grid, x, z, margin) and c.occupied.free(x, z, r)


def take(c, x, z, r):
    c.occupied.add(x, z, r)


# --- objects ------------------------------------------------------------------------------------------------------

def lamp(c, x, y, z, yaw=0.0):
    c.props.append("lamp %.2f %.2f %.2f %.1f" % (x, y, z, yaw))
    take(c, x, z, 0.6)


def wreck(c, kind, x, y, z, yaw):
    c.props.append("wreck %d %.2f %.2f %.2f %.1f" % (kind, x, y, z, yaw))
    take(c, x, z, 4.0)
    count(c, "abandoned vehicle")


TREE_SIZE = {"linden": (9.0, 3.4), "birch": (11.0, 2.0), "poplar": (16.0, 1.9)}   # height, crown radius (scale 1)


def tour_path(root):
    """the camera tour (Controls.cpp, TOUR): its path sampled (the same Catmull-Rom curve) -> array (x, y, z)"""
    import re
    try:
        src = open(os.path.join(root, "Controls.cpp")).read()
        src = src[src.index("const std::vector<TourKey> TOUR"):src.index("TOUR_SPEED")]
    except (OSError, ValueError):
        return np.zeros((0, 3))
    keys = re.findall(r"\{\{([-\d.f, ]+)\}, \{([-\d.f, ]+)\}\}", src)
    P = np.array([[float(a.strip().rstrip("f")) for a in k[0].split(",")] for k in keys])
    pts = []
    for i in range(len(P) - 1):
        p0, p1, p2, p3 = P[max(i - 1, 0)], P[i], P[i + 1], P[min(i + 2, len(P) - 1)]
        for t in np.linspace(0, 1, 80, endpoint=False):
            pts.append(0.5 * (2 * p1 + (-p0 + p2) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t * t
                              + (-p0 + 3 * p1 - 3 * p2 + p3) * t ** 3))
    return np.array(pts)


def in_tour_way(tour, species, x, y, z, scale):
    """is the tree in the way of the camera tour?"""
    if not len(tour):
        return False
    h, r = TREE_SIZE.get(species, (14.0, 2.5))
    near = tour[(np.abs(tour[:, 0] - x) < r * scale + 3) & (np.abs(tour[:, 2] - z) < r * scale + 3)]
    return bool(len(near) and np.any((np.hypot(near[:, 0] - x, near[:, 2] - z) < r * scale + 2.0)
                                     & (near[:, 1] < y + h * scale + 1.5)))


def tree(c, species, x, y, z, scale):
    """a 3D tree in models/trees/trees_near.txt (the leafy ones are merged into one model by the program when it
    loads them: hundreds of them, few draw calls); none in the way of the camera tour"""
    if in_tour_way(c.tour, species, x, y, z, scale):
        return
    c.trees.append("%s %.2f %.2f %.2f %.1f %.3f" % (species, x, y, z, c.rng.uniform(0, 360), scale))
    take(c, x, z, 2.0)
    count(c, "tree (" + species + ")")


def jersey(c, x, y, z, yaw):
    """a concrete road block"""
    c.D.box("Concrete", (x, y, z), (3.0, 0.3, 0.6), yaw, uv_scale=2.0)
    c.D.box("Concrete", (x, y + 0.3, z), (3.0, 0.5, 0.25), yaw, uv_scale=2.0)
    count(c, "concrete block")


def guard_hut(c, x, y, z, yaw):
    D = c.D
    D.box("Concrete", (x, y, z), (3.0, 2.6, 2.4), yaw, uv_scale=2.0, top_mtl="Roofing")
    D.box("Roofing", (x, y + 2.6, z), (3.4, 0.15, 2.8), yaw)
    r = D.rot(yaw)
    for side in (-0.7, 0.7):   # the windows (dark glass) at the front
        dx, dz = r(side, 1.21)
        D.box("BusGlass", (x + dx, y + 1.1, z + dz), (0.9, 0.8, 0.04), yaw)
    dx, dz = r(1.51, 0.3)
    D.box("SteelDark", (x + dx, y, z + dz), (0.04, 2.0, 0.9), yaw)   # the door, on the side
    take(c, x, z, 2.5)
    count(c, "guard hut")


def wooden_pole(c, x, y, z, height=8.0, yaw=0.0):
    """-> the points where its two wires hang"""
    D = c.D
    D.cylinder("Bark", (x, y, z), 0.13, height, segments=7)
    r = D.rot(yaw)
    dx, dz = r(0.8, 0.0)
    beam(c, "Bark", (x - dx, y + height - 0.4, z - dz), (x + dx, y + height - 0.4, z + dz), 0.12)
    tops = []
    for side in (-0.65, 0.65):
        ax, az = r(side, 0.0)
        D.cylinder("Insulator", (x + ax, y + height - 0.34, z + az), 0.05, 0.16, segments=6)
        tops.append((x + ax, y + height - 0.18, z + az))
    take(c, x, z, 0.5)
    return tops


def concrete_portal(c, x, y, z, yaw):
    """a power line's portal: two concrete columns, a steel cross-arm, three insulator strings -> their ends"""
    D = c.D
    r = D.rot(yaw)
    H = 17.0
    for side in (-2.6, 2.6):
        dx, dz = r(side, 0.0)
        D.cylinder("Concrete", (x + dx, y, z + dz), 0.28, H, segments=8, uv_scale=2.0)
    ax, az = r(5.2, 0.0)
    beam(c, "SteelDark", (x - ax, y + H - 0.6, z - az), (x + ax, y + H - 0.6, z + az), 0.35, 0.5)
    ends = []
    for side in (-4.2, 0.0, 4.2):
        dx, dz = r(side, 0.0)
        top = np.array([x + dx, y + H - 0.85, z + dz])
        bottom = top - [0, 1.6, 0]
        beam(c, "Insulator", top, bottom, 0.18)
        for k in range(5):   # the discs
            D.cylinder("Insulator", (bottom[0], bottom[1] + 0.15 + k * 0.3, bottom[2]), 0.16, 0.06, segments=8)
        ends.append(bottom)
    take(c, x, z, 4.0)
    count(c, "power line portal")
    return ends


def rad_sign(c, x, y, z, yaw, height=1.5):
    plate(c, "RadSign", (x, y + height, z), 0.6, 0.6, yaw)
    count(c, "radiation sign")


def eternal_flame(c, x, y, z):
    """a bronze five-pointed star (flat, a little raised), a flame in its middle"""
    D = c.D
    D.cylinder("Concrete", (x, y, z), 2.6, 0.25, segments=20, uv_scale=2.0)
    for k in range(5):
        a = math.pi / 2 + k * 2 * math.pi / 5
        tip = np.array([x + 2.2 * math.cos(a), y + 0.27, z + 2.2 * math.sin(a)])
        beam(c, "Bronze", (x, y + 0.27, z), tip, 0.9, 0.12)
    D.cylinder("Bronze", (x, y + 0.25, z), 0.55, 0.3, segments=12)
    for k in range(3):
        D.crossed("Flame", x, y + 0.5, z, 0.9 - 0.15 * k, 1.3 - 0.2 * k, k * 0.6)
    take(c, x, z, 3.0)
    count(c, "eternal flame")


def wreath(c, x, y, z, yaw):
    """a wreath on a stand, its face towards yaw's local +z"""
    D = c.D
    r = D.rot(yaw)
    for side in (-0.35, 0.35):   # the stand: two legs, leaning back
        dx, dz = r(side, -0.25)
        fx, fz = r(side * 0.6, 0.05)
        beam(c, "SteelDark", (x + dx, y, z + dz), (x + fx, y + 1.5, z + fz), 0.03)
    bx, bz = r(0.0, 0.08)
    plate(c, "Wreath", (x + bx, y + 0.45, z + bz), 1.1, 1.1, yaw)
    count(c, "wreath")


def guard_rail(c, pts, ys, side):
    """a steel W-beam on posts along the points (x, z) at heights ys, on one side (offset already applied)"""
    D = c.D
    for k, (p, y) in enumerate(zip(pts, ys)):
        if k % 1 == 0:
            beam(c, "SteelDark", (p[0], y - 0.1, p[1]), (p[0], y + 0.6, p[1]), 0.1)
    for (p, y), (q, yq) in zip(zip(pts[:-1], ys[:-1]), zip(pts[1:], ys[1:])):
        beam(c, "Steel", (p[0], y + 0.5, p[1]), (q[0], yq + 0.5, q[1]), 0.06, 0.3)
    count(c, "guard rail post", len(pts))


def swing(c, x, y, z, yaw):
    D = c.D
    r = D.rot(yaw)
    for side in (-1.3, 1.3):
        for lean in (-0.6, 0.6):
            dx, dz = r(side, lean)
            tx, tz = r(side, 0.0)
            beam(c, "PaintBlue", (x + dx, y, z + dz), (x + tx, y + 2.3, z + tz), 0.07)
    ax, az = r(1.3, 0.0)
    beam(c, "PaintBlue", (x - ax, y + 2.3, z - az), (x + ax, y + 2.3, z + az), 0.08)
    for side in (-0.55, 0.55):
        sx, sz = r(side, 0.0)
        for h in (-0.22, 0.22):
            hx, hz = r(side + h, 0.0)
            beam(c, "SteelDark", (x + hx, y + 2.3, z + hz), (x + hx, y + 0.45, z + hz), 0.02)
        D.box("BenchWood", (x + sx, y + 0.42, z + sz), (0.5, 0.05, 0.25), yaw)
    count(c, "swing")


def slide(c, x, y, z, yaw):
    D = c.D
    r = D.rot(yaw)
    D.box("PaintRed", (x, y, z), (1.0, 1.6, 1.0), yaw, top_mtl="BenchWood")
    for k in range(5):   # the ladder's steps at the back
        dx, dz = r(0.0, -0.6 - k * 0.12)
        D.box("SteelDark", (x + dx, y + 0.3 * k, z + dz), (0.6, 0.04, 0.12), yaw)
    a = np.array(r(0.0, 0.5))
    b = np.array(r(0.0, 3.0))
    lo = np.array([x, y, z])
    beam(c, "Steel", lo + [a[0], 1.62, a[1]], lo + [b[0], 0.3, b[1]], 0.6, 0.05)
    count(c, "slide")


def climbing_frame(c, x, y, z, yaw):
    """a dome of steel bars ("the spider")"""
    rings = [(1.6, 0.0), (1.4, 0.8), (1.0, 1.5), (0.4, 2.0)]
    pts = []
    for (rad, h) in rings:
        ring = [(x + rad * math.cos(a), y + h, z + rad * math.sin(a))
                for a in np.linspace(0, 2 * math.pi, 8, endpoint=False) + yaw]
        pts.append(ring)
    mats = ["PaintRed", "PaintYellow", "PaintBlue", "PaintGreen"]
    for i, ring in enumerate(pts):
        for k in range(8):
            if i > 0:
                beam(c, mats[i], ring[k], ring[(k + 1) % 8], 0.04)
            if i + 1 < len(pts):
                beam(c, mats[i], ring[k], pts[i + 1][k], 0.04)
    count(c, "climbing frame")


def sandpit(c, x, y, z, yaw):
    D = c.D
    r = D.rot(yaw)
    for (a, b, sx, sz) in ((0, 1.5, 3.2, 0.15), (0, -1.5, 3.2, 0.15), (1.5, 0, 0.15, 3.0), (-1.5, 0, 0.15, 3.0)):
        dx, dz = r(a, b)
        D.box("BenchWood", (x + dx, y, z + dz), (sx, 0.3, sz), yaw)
    r2 = D.rot(yaw)
    q = [(x + r2(a, b)[0], y + 0.12, z + r2(a, b)[1]) for (a, b) in ((-1.45, 1.45), (1.45, 1.45), (1.45, -1.45), (-1.45, -1.45))]
    D.M.quad("obj", "Sand", *q)
    count(c, "sandpit")


def seesaw(c, x, y, z, yaw):
    D = c.D
    r = D.rot(yaw)
    D.box("PaintRed", (x, y, z), (0.3, 0.55, 0.5), yaw)                      # the pivot's stand
    tilt = c.rng.uniform(-0.12, 0.12)
    a = np.array(r(-1.6, 0.0))
    b = np.array(r(1.6, 0.0))
    beam(c, "BenchWood", (x + a[0], y + 0.55 - 1.6 * tilt, z + a[1]), (x + b[0], y + 0.55 + 1.6 * tilt, z + b[1]), 0.28, 0.06)
    for e, sgn in ((a, -1), (b, 1)):   # the handles
        q = np.array(r(sgn * 1.2, 0.0))
        h = y + 0.55 + sgn * 1.2 * tilt
        beam(c, "SteelDark", (x + q[0], h, z + q[1]), (x + q[0], h + 0.35, z + q[1]), 0.04)
        beam(c, "SteelDark", (x + q[0] + r(0, -0.15)[0], h + 0.35, z + q[1] + r(0, -0.15)[1]),
             (x + q[0] + r(0, 0.15)[0], h + 0.35, z + q[1] + r(0, 0.15)[1]), 0.04)
    count(c, "seesaw")


def carousel(c, x, y, z, yaw):
    D = c.D
    D.cylinder("SteelDark", (x, y, z), 0.12, 0.35, segments=8)
    D.cylinder("PaintBlue", (x, y + 0.3, z), 1.05, 0.07, segments=18)
    D.cylinder("PaintYellow", (x, y + 0.37, z), 0.18, 0.55, segments=8)
    for k in range(4):   # the handles: from the middle out to the rim
        a = yaw + k * math.pi / 2
        q = (x + 0.85 * math.cos(a), z + 0.85 * math.sin(a))
        beam(c, "SteelDark", (q[0], y + 0.37, q[1]), (q[0], y + 0.85, q[1]), 0.035)
        beam(c, "SteelDark", (x, y + 0.85, z), (q[0], y + 0.85, q[1]), 0.035)
    count(c, "carousel")


def bars(c, x, y, z, yaw):
    """horizontal bars at three heights (the "turnik")"""
    D = c.D
    r = D.rot(yaw)
    posts = [-1.6, -0.5, 0.6, 1.7]
    heights = [1.2, 1.7, 2.2]
    for k, a in enumerate(posts):
        dx, dz = r(a, 0.0)
        top = heights[min(k, 2)] if k < 3 else heights[2]
        beam(c, "SteelDark", (x + dx, y, z + dz), (x + dx, y + max(heights[max(k - 1, 0)], top) + 0.05, z + dz), 0.07)
    for k in range(3):
        a0, a1 = np.array(r(posts[k], 0.0)), np.array(r(posts[k + 1], 0.0))
        h = y + heights[k]
        beam(c, "Steel", (x + a0[0], h, z + a0[1]), (x + a1[0], h, z + a1[1]), 0.035)
    count(c, "horizontal bars")


def spring_rider(c, x, y, z, yaw, mtl):
    D = c.D
    D.cylinder("SteelDark", (x, y, z), 0.09, 0.4, segments=8)
    D.box(mtl, (x, y + 0.4, z), (0.7, 0.35, 0.28), yaw)
    r = D.rot(yaw)
    hx, hz = r(0.3, 0.0)
    D.box(mtl, (x + hx, y + 0.75, z + hz), (0.25, 0.3, 0.24), yaw)     # its head
    count(c, "spring rider")


def playhouse(c, x, y, z, yaw):
    """a small wooden house: four walls (an open doorway), a pitched roof"""
    D = c.D
    r = D.rot(yaw)
    W, Dp, H = 1.8, 1.6, 1.3
    for (a, b, sx, sz) in ((0, -Dp / 2, W, 0.06), (-W / 2, 0, 0.06, Dp), (W / 2, 0, 0.06, Dp)):
        dx, dz = r(a, b)
        D.box("BenchWood", (x + dx, y, z + dz), (sx, H, sz), yaw)
    for a in (-0.6, 0.6):   # the front, either side of the doorway
        dx, dz = r(a, Dp / 2)
        D.box("BenchWood", (x + dx, y, z + dz), (0.6, H, 0.06), yaw)
    for sgn in (-1, 1):   # the roof's two slopes
        e0 = np.array(r(sgn * (W / 2 + 0.15), -Dp / 2 - 0.15))
        e1 = np.array(r(sgn * (W / 2 + 0.15), Dp / 2 + 0.15))
        m0 = np.array(r(0.0, -Dp / 2 - 0.15))
        m1 = np.array(r(0.0, Dp / 2 + 0.15))
        p = [(x + e0[0], y + H, z + e0[1]), (x + e1[0], y + H, z + e1[1]), (x + m1[0], y + H + 0.7, z + m1[1]),
             (x + m0[0], y + H + 0.7, z + m0[1])]
        D.M.quad("obj", "PaintRed", *p, double=True, tile_at=(x, y, z))
    count(c, "playhouse")


def fence_line(c, a, b, y, height=1.0, mtl="SteelGreen", gaps=()):
    """a low fence from a to b (x, z): posts every 2 m, two rails; gaps: (from, to) along it left open"""
    a, b = np.asarray(a, float), np.asarray(b, float)
    L = float(np.linalg.norm(b - a))
    if L < 0.5:
        return
    d = (b - a) / L
    n = max(int(L / 2.0), 1)
    ts = [L * k / n for k in range(n + 1)]
    open_ = lambda t: any(g0 <= t <= g1 for (g0, g1) in gaps)
    for t in ts:
        if open_(t):
            continue
        q = a + d * t
        beam(c, mtl, (q[0], y, q[1]), (q[0], y + height, q[1]), 0.05)
    for t0, t1 in zip(ts[:-1], ts[1:]):
        if open_(t0) or open_(t1) or open_((t0 + t1) / 2):
            continue
        q0, q1 = a + d * t0, a + d * t1
        for h in (0.35, height - 0.1):
            beam(c, mtl, (q0[0], y + h, q0[1]), (q1[0], y + h, q1[1]), 0.035)
    count(c, "fence (m)", int(L))


def playground_set(c, x, z, yaw, W, Dp, fence=True, gate_sides=(0,)):
    """a playground in a W x Dp rectangle (centred at (x, z), turned by yaw): the pieces in a grid, two benches,
    a bin, a low fence round it with a gate in the middle of the given sides (0: local -z, 1: +x, 2: +z, 3: -x)"""
    D = c.D
    r = D.rot(yaw)
    gy = c.ground_at(x, z)[0] or 0.0
    at = lambda a, b: (x + r(a, b)[0], z + r(a, b)[1])
    pieces = [swing, slide, climbing_frame, sandpit, seesaw, carousel, bars, playhouse]
    c.rng.shuffle(pieces)
    cols = max(int(W // 5.5), 2)
    rows = max(int(Dp // 5.5), 2)
    k = 0
    for i in range(rows):
        for j in range(cols):
            if k >= len(pieces):
                break
            px, pz = at(-W / 2 + (j + 0.5) * W / cols, -Dp / 2 + (i + 0.5) * Dp / rows + 0.6)
            pieces[k](c, px, c.ground_at(px, pz)[0] or gy, pz, yaw + c.rng.choice((0.0, math.pi / 2)) * 0)
            k += 1
    for j, mtl in enumerate(("PaintRed", "PaintYellow", "PaintGreen")):   # spring riders along the front
        px, pz = at(-W / 2 + 1.2 + j * 1.3, Dp / 2 - 1.0)
        if k < 99:
            spring_rider(c, px, gy, pz, yaw, mtl)
    for sgn in (-1, 1):   # benches inside, facing in, a bin by one
        bx, bz = at(sgn * (W / 2 - 1.0), 0.0)
        D.bench(bx, gy, bz, D.facing(x - bx, z - bz)); count(c, "bench")
    tx, tz = at(W / 2 - 1.0, 1.4)
    D.trash_bin(tx, gy, tz); count(c, "bin")
    if fence:
        corners = [at(-W / 2, -Dp / 2), at(W / 2, -Dp / 2), at(W / 2, Dp / 2), at(-W / 2, Dp / 2)]
        for side in range(4):
            a_, b_ = corners[side], corners[(side + 1) % 4]
            L = math.hypot(b_[0] - a_[0], b_[1] - a_[1])
            gaps = [(L / 2 - 1.0, L / 2 + 1.0)] if side in gate_sides else []
            fence_line(c, a_, b_, gy, 0.9, "SteelGreen", gaps)
    take(c, x, z, max(W, Dp) / 2 + 1.0)
    count(c, "playground")


def big_playground(c, root):
    """the rubber playground of the town (terrain Playground_Rubber): filled, a fence round it, gates where the paths
    come to it"""
    from paths import read_obj, M as PM
    V, F = read_obj(PM("terrain", "terrain.obj"))
    ids = [i for (o, m, idx) in F if o == "Playground_Rubber" for i in idx]
    if not ids:
        return
    P = V[ids]
    (x0, z0), (x1, z1) = P[:, [0, 2]].min(axis=0), P[:, [0, 2]].max(axis=0)
    W, Dp = x1 - x0 - 1.0, z1 - z0 - 1.0
    cx, cz = (x0 + x1) / 2, (z0 + z1) / 2
    gates = []
    for side, (q, nrm) in enumerate((((cx, z0), (0, -1)), ((x1, cz), (1, 0)), ((cx, z1), (0, 1)), ((x0, cz), (-1, 0)))):
        # a path or a pavement just outside the middle of that side: a gate there
        cat = c.ground_at(q[0] + nrm[0] * 2.0, q[1] + nrm[1] * 2.0)[1]
        if cat not in ("grass", None):
            gates.append(side)
    playground_set(c, cx, cz, 0.0, W, Dp, True, tuple(gates) or (0,))
    take(c, cx, cz, max(W, Dp) / 2 + 2.0)


def laundry_poles(c, x, y, z, yaw):
    """two T-shaped poles, four lines between them"""
    D = c.D
    r = D.rot(yaw)
    ends = []
    for along in (-3.5, 3.5):
        px, pz = r(along, 0.0)
        beam(c, "SteelGreen", (x + px, y, z + pz), (x + px, y + 2.1, z + pz), 0.07)
        ax, az = r(along, 0.9)
        bx, bz = r(along, -0.9)
        beam(c, "SteelGreen", (x + ax, y + 2.1, z + az), (x + bx, y + 2.1, z + bz), 0.06)
        ends.append([(x + r(along, t)[0], y + 2.12, z + r(along, t)[1]) for t in (-0.75, -0.25, 0.25, 0.75)])
    for a, b in zip(*ends):
        wire(c, a, b, 0.15, 0.015, "Steel", 4)
    take(c, x, z, 4.0)
    count(c, "laundry poles")


def carpet_rack(c, x, y, z, yaw):
    """a steel frame to beat the carpets on"""
    D = c.D
    r = D.rot(yaw)
    tops = []
    for along in (-1.2, 1.2):
        px, pz = r(along, 0.0)
        beam(c, "SteelDark", (x + px, y, z + pz), (x + px, y + 1.9, z + pz), 0.06)
        tops.append((x + px, y + 1.9, z + pz))
    beam(c, "SteelDark", tops[0], tops[1], 0.06)
    beam(c, "SteelDark", (tops[0][0], y + 1.1, tops[0][2]), (tops[1][0], y + 1.1, tops[1][2]), 0.05)
    take(c, x, z, 1.6)
    count(c, "carpet rack")


# --- the places ---------------------------------------------------------------------------------------------------

def motherland(c, place):
    D = c.D
    ox, oy, oz, _ = place
    y = oy + 0.04   # (objects, not decals: no grass through them)
    # a paved ring round the mound (r 41..46) and the alley from the stairs to the south (towards the town)
    seg = 48
    for k in range(seg):
        a0, a1 = 2 * math.pi * k / seg, 2 * math.pi * (k + 1) / seg
        p = [(ox + r * math.cos(a), y, oz + r * math.sin(a)) for (r, a) in ((46, a0), (46, a1), (41, a1), (41, a0))]
        D.M.quad("obj", "BenchConcrete", p[3], p[2], p[1], p[0], uv=((0, 0), (1, 0), (1, 2), (0, 2)))
    D.M.quad("obj", "BenchConcrete", (ox - 3.5, y, oz + 80), (ox + 3.5, y, oz + 80), (ox + 3.5, y, oz + 46),
             (ox - 3.5, y, oz + 46), uv=((0, 0), (2, 0), (2, 10), (0, 10)))
    eternal_flame(c, ox, oy, oz + 60.0)
    for side in (-1.6, 0.0, 1.6):
        wreath(c, ox + side, oy, oz + 48.3, 0.0)
    take(c, ox, oz + 48.3, 2.5)
    for t in (52.0, 68.0, 76.0):   # benches facing the alley, lamps between
        for s in (-1, 1):
            D.bench(ox + s * 5.0, oy, oz + t, D.facing(-s, 0.0))
            take(c, ox + s * 5.0, oz + t, 1.1)
            count(c, "bench")
    for t in (56.0, 64.0, 72.0):
        for s in (-1, 1):
            lamp(c, ox + s * 4.3, oy, oz + t, 90.0 * s)
    for k in range(16):   # flower beds round the ring, out of the alley's way
        a = 2 * math.pi * (k + 0.5) / 16
        if (abs(math.cos(a)) < 0.2 and math.sin(a) > 0) or (abs(math.sin(a)) < 0.2 and math.cos(a) < 0):
            continue   # the alley (south), the stairs (west)
        fx, fz = ox + 47.5 * math.cos(a), oz + 47.5 * math.sin(a)
        if free(c, fx, fz, 1.3):
            D.flower_bed(fx, oy, fz, -a + math.pi / 2)
            take(c, fx, fz, 1.3)
            count(c, "flower bed")
    for k in range(12):   # lamps round the ring
        a = 2 * math.pi * k / 12 + 0.13
        lamp(c, ox + 46.6 * math.cos(a), oy, oz + 46.6 * math.sin(a), math.degrees(-a) + 90)


def panorama_road(c, path):
    D = c.D
    pts, park = [], None
    for line in open(path):
        p = line.split()
        if p and p[0] == "point":
            pts.append((float(p[1]), float(p[2]), float(p[3])))
        elif p and p[0] == "park":
            park = [float(a) for a in p[1:]]
    if not pts:
        return
    P = np.array(pts)
    # the guard rails: on a side where the ground falls away, in runs (posts every 3 m: every point)
    for side in (-1, 1):
        run = []
        for k in range(2, len(P) - 2):
            d = P[k + 1, [0, 2]] - P[k - 1, [0, 2]]
            d /= np.linalg.norm(d) + 1e-9
            n = np.array([-d[1], d[0]]) * side
            edge = P[k, [0, 2]] + n * 4.1
            far = c.ground_at(*(P[k, [0, 2]] + n * 9.0))[0]
            drop = P[k, 1] - (far if far is not None else P[k, 1])
            if drop > 1.5:
                run.append((edge, P[k, 1]))
            else:
                if len(run) >= 4:
                    guard_rail(c, [q for q, _ in run], [yy for _, yy in run], side)
                run = []
        if len(run) >= 4:
            guard_rail(c, [q for q, _ in run], [yy for _, yy in run], side)
    # a sign where it leaves the town's street: on the right, facing the cars coming
    d = P[3, [0, 2]] - P[0, [0, 2]]
    d /= np.linalg.norm(d)
    n = np.array([-d[1], d[0]])
    sx, sz = P[2, [0, 2]] + n * 5.0
    sy = c.ground_at(sx, sz)[0] or P[2, 1]
    for off in (-0.9, 0.9):   # two posts, across the road's direction (the plate faces along it)
        D.cylinder("Steel", (sx + n[0] * off, sy, sz + n[1] * off), 0.05, 2.9, segments=6)
    plate(c, "RoadSign", (sx, sy + 1.6, sz), 2.6, 1.3, D.facing(-d[0], -d[1]))
    take(c, sx, sz, 1.5)
    count(c, "road sign")
    # the car park: benches, planters and bins on its edge towards the hotel
    if park:
        cx, cy, cz, ax, az, dx, dz, length, depth = park
        ex, ez = cx + dx * (depth / 2 + 2.0), cz + dz * (depth / 2 + 2.0)
        for t in np.arange(-length / 2 + 3, length / 2 - 2, 6.0):
            x, z = ex + ax * t, ez + az * t
            y = c.ground_at(x, z)[0]
            if y is None or not free(c, x, z, 1.0, 0.2):
                continue
            k = int(round(t / 6.0)) % 3
            if k == 0:
                D.bench(x, y, z, D.facing(-dx, -dz)); count(c, "bench")
            elif k == 1:
                D.planter(x, y, z, 0.0); count(c, "planter")
            else:
                D.trash_bin(x, y, z); count(c, "bin")
            take(c, x, z, 1.0)


def plant_footprint(V, T):
    """the cells (2 m) a model covers near the ground"""
    cells = set()
    for (_, _, i0, i1, i2) in T:
        p = V[[i0, i1, i2]]
        if p[:, 1].min() > 5.0:
            continue
        for x in np.arange(p[:, 0].min(), p[:, 0].max() + 2.0, 2.0):
            for z in np.arange(p[:, 2].min(), p[:, 2].max() + 2.0, 2.0):
                cells.add((int(math.floor(x / 2)), int(math.floor(z / 2))))
    return cells


def concrete_fence(c, a, b, gates=()):
    """the plant's fence: concrete panels 4 m x 2.5 m on the ground, barbed wire on posts above; a radiation sign
    every 40 m (on the outside: the left of a -> b). gates: distances from a left open."""
    D = c.D
    a, b = np.asarray(a, float), np.asarray(b, float)
    L = np.linalg.norm(b - a)
    d = (b - a) / L
    out = np.array([-d[1], d[0]])
    yaw = D.facing(out[0], out[1])
    for k in range(int(L / 4.0)):
        t = 2.0 + k * 4.0
        if any(abs(t - g) < 4.0 for g in gates):
            continue
        x, z = a + d * t
        y = c.ground_at(x, z)[0]
        if y is None or D.inside_any(c.grid, x, z, 0.2):
            continue
        D.box("Concrete", (x, y - 0.3, z), (4.0, 2.8, 0.16), yaw, uv_scale=2.5)
        px, pz = a + d * (t - 2.0)
        beam(c, "SteelDark", (px, y + 2.3, pz), (px + out[0] * 0.3, y + 3.0, pz + out[1] * 0.3), 0.04)
        for h in (2.6, 2.8, 3.0):   # three strands, leaning outwards with the posts
            o = (h - 2.3) / 0.7 * 0.3
            beam(c, "SteelDark", (px + out[0] * o, y + h, pz + out[1] * o),
                 (px + d[0] * 4 + out[0] * o, y + h, pz + d[1] * 4 + out[1] * o), 0.015)
        if k % 10 == 5:
            rad_sign(c, x + out[0] * 0.1, y, z + out[1] * 0.1, yaw, 1.3)
        take(c, x, z, 2.1)
    count(c, "fence panel", int(L / 4.0))


def chernobyl(c, plant_cells, place):
    D = c.D
    rng = c.rng
    lo = np.array([-955.0, 2.0])
    hi = np.array([-512.0, 138.0])
    corners = [(lo[0], lo[1]), (hi[0], lo[1]), (hi[0], hi[1]), (lo[0], hi[1])]
    for k in range(4):
        a, b = corners[k], corners[(k + 1) % 4]
        # the corners go round clockwise seen from above (x east, z south): reversed, the outside is on the left
        concrete_fence(c, b, a, gates=(hi[0] - lo[0] - 40.0,) if k == 2 else ())
    # the gate: a guard hut and a barrier, by the gate in the south side (k = 2: from (lo x, hi z) towards ...)
    gx, gz = hi[0] - 40.0, hi[1]
    gy = c.ground_at(gx, gz + 4)[0]
    if gy is not None:
        guard_hut(c, gx - 7.0, gy, gz + 4.0, D.facing(0, 1))
        beam(c, "PaintRed", (gx - 4.0, gy + 1.0, gz + 2.0), (gx + 3.5, gy + 1.0, gz + 2.0), 0.1)
        D.box("PaintRed", (gx - 4.0, gy, gz + 2.0), (0.3, 1.0, 0.3), 0.0)
        for s in (-1, 1):
            jersey(c, gx + s * 6.0, gy, gz + 9.0, 0.0)
    # the power line: north from the plant, over the river, towards Duga
    x = -560.0
    portals = []
    for z in np.arange(-10.0, -300.0, -58.0):
        y = c.ground_at(x, z)[0]
        if y is None:   # in the river: on the bank
            continue
        portals.append(concrete_portal(c, x, y, z, 0.0))
    for A, B in zip(portals[:-1], portals[1:]):
        for a, b in zip(A, B):
            wire(c, a, b, 2.2, 0.05)
    count(c, "power line span", max(len(portals) - 1, 0))
    # a transformer yard, east of the plant, inside the fence
    tx, tz = -540.0, 110.0
    ty = c.ground_at(tx, tz)[0]
    if ty is not None:
        for k in range(3):
            x, z = tx - 12.0 + k * 9.0, tz
            if (int(math.floor(x / 2)), int(math.floor(z / 2))) in plant_cells:
                continue
            D.box("Concrete", (x, ty, z), (4.0, 0.4, 3.0), 0.0)
            D.box("SteelGreen", (x, ty + 0.4, z), (2.8, 2.4, 1.8), 0.0)
            for f in range(6):   # the cooling fins
                D.box("SteelGreen", (x - 1.25 + f * 0.5, ty + 0.6, z + 1.0), (0.06, 1.8, 0.4), 0.0)
            for s in (-0.7, 0.0, 0.7):   # bushings on top
                D.cylinder("Insulator", (x + s, ty + 2.8, z), 0.09, 0.8, segments=6)
            take(c, x, z, 2.5)
            count(c, "transformer")
    # abandoned vehicles and blocks scattered outside the fence, dead trees round it
    spots = [(13, -500.0, 150.0, 30.0), (14, -530.0, 160.0, 75.0), (15, -600.0, 165.0, 10.0), (8, -575.0, 152.0, 140.0),
             (11, -660.0, 158.0, 200.0), (14, -980.0, 60.0, 95.0), (5, -540.0, -12.0, 250.0)]
    for (kind, x, z, yaw) in spots:
        y = c.ground_at(x, z)[0]
        if y is not None and free(c, x, z, 4.0, 1.0):
            wreck(c, kind, x, y, z, yaw)
    for _ in range(30):
        x, z = rng.uniform(lo[0] - 40, hi[0] + 30), rng.uniform(lo[1] - 30, hi[1] + 40)
        if lo[0] - 3 < x < hi[0] + 3 and lo[1] - 3 < z < hi[1] + 3:
            continue
        y = c.ground_at(x, z)[0]
        if y is None or not free(c, x, z, 3.0, 2.0):
            continue
        if rng.random() < 0.3:
            jersey(c, x, y, z, rng.uniform(0, math.pi)); take(c, x, z, 2.0)
        else:
            tree(c, rng.choice(["dead", "dead2"]), x, y, z, rng.uniform(0.7, 1.1))


def duga(c, place):
    D = c.D
    rng = c.rng
    x0, x1 = -830.0, -570.0
    zf = -318.0     # the fence, in front of the antenna (its south)
    # the fence: posts every 3 m, the mesh between, barbed wire on top; a gate in the middle
    gate = -700.0
    xs = np.arange(x0, x1 + 0.1, 3.0)
    for xa, xb in zip(xs[:-1], xs[1:]):
        if abs((xa + xb) / 2 - gate) < 4.0:
            continue
        ya, yb = c.ground_at(xa, zf)[0], c.ground_at(xb, zf)[0]
        if ya is None or yb is None:
            continue
        beam(c, "SteelDark", (xa, ya, zf), (xa, ya + 2.5, zf), 0.06)
        D.M.quad("obj", "FenceMesh", (xa, ya + 0.05, zf), (xb, yb + 0.05, zf), (xb, yb + 2.2, zf), (xa, ya + 2.2, zf),
                 uv=((0, 0), (1.5, 0), (1.5, 1.1), (0, 1.1)), double=True, tile_at=(xa, ya, zf))
        for h in (2.3, 2.45):
            beam(c, "SteelDark", (xa, ya + h, zf), (xb, yb + h, zf), 0.015)
    count(c, "fence section", len(xs) - 1)
    for x in np.arange(x0 + 20, x1, 45.0):   # "forbidden zone" signs on it, facing out
        y = c.ground_at(x, zf + 0.1)[0]
        if y is not None:
            plate(c, "ZoneSign", (x, y + 1.0, zf + 0.06), 1.0, 0.7, 0.0)
            count(c, "zone sign")
    # by the gate: two huts, a barrier, blocks
    gy = c.ground_at(gate, zf + 6.0)[0] or 0.0
    guard_hut(c, gate - 9.0, gy, zf + 5.0, D.facing(0, 1))
    guard_hut(c, gate + 12.0, c.ground_at(gate + 12.0, zf - 12.0)[0] or gy, zf - 12.0, D.facing(0, 1))
    beam(c, "PaintRed", (gate - 4.0, gy + 1.0, zf + 1.5), (gate + 3.5, gy + 1.0, zf + 1.5), 0.1)
    D.box("PaintRed", (gate - 4.0, gy, zf + 1.5), (0.3, 1.0, 0.3), 0.0)
    for s in (-1, 1):
        jersey(c, gate + s * 7.5, gy, zf + 10.0, 0.3 * s)
    # wooden poles with two wires along the fence's outside
    poles = []
    for x in np.arange(x0 + 10, x1, 30.0):
        z = zf + 8.0
        y = c.ground_at(x, z)[0]
        if y is None or not free(c, x, z, 0.6, 0.3):
            continue
        poles.append(wooden_pole(c, x, y, z, 8.0, math.pi / 2))
    for A, B in zip(poles[:-1], poles[1:]):
        for a, b in zip(A, B):
            wire(c, a, b, 0.8, 0.03)
    count(c, "wooden pole", len(poles))
    # abandoned trucks, blocks, dead trees
    for (kind, x, z, yaw) in ((14, -655.0, -305.0, 80.0), (13, -760.0, -300.0, 160.0), (15, -610.0, -296.0, 20.0)):
        y = c.ground_at(x, z)[0]
        if y is not None and free(c, x, z, 4.0, 1.0):
            wreck(c, kind, x, y, z, yaw)
    for _ in range(26):
        x, z = rng.uniform(x0, x1), rng.uniform(zf + 4, zf + 45)
        y = c.ground_at(x, z)[0]
        if y is None or not free(c, x, z, 3.0, 1.0):
            continue
        if rng.random() < 0.3:
            jersey(c, x, y, z, rng.uniform(0, math.pi)); take(c, x, z, 2.0)
        else:
            tree(c, rng.choice(["dead", "dead2"]), x, y, z, rng.uniform(0.7, 1.1))


def round_bed(c, x, y, z, r):
    """a round flower bed: a low concrete rim, the flowers in it"""
    D = c.D
    D.cylinder("BenchConcrete", (x, y, z), r, 0.4, segments=20, uv_scale=1.0)
    D.cylinder("Flowers", (x, y + 0.4, z), r - 0.12, 0.03, segments=20)
    for k in range(int(r * 3)):
        a = c.rng.uniform(0, 2 * math.pi)
        q = c.rng.uniform(0, r - 0.5)
        D.crossed("FlowerClump", x + q * math.cos(a), y + 0.42, z + q * math.sin(a), 0.7, 0.45, c.rng.uniform(0, 3))
    count(c, "round flower bed")


def read_yard_paths(root):
    """the squares and their paths made by tools/paths.py (models/city/entrances.txt)"""
    squares, spokes = [], []
    for line in open(os.path.join(root, "models/city/entrances.txt")):
        p = line.split()
        if not p or p[0] != "path" or p[2] not in ("square", "yard"):
            continue
        pts = np.array([float(a) for a in p[3:]]).reshape(-1, 2)
        if p[2] == "square":
            centre = pts[:-1].mean(axis=0)
            squares.append((centre, float(np.mean(np.linalg.norm(pts[:-1] - centre, axis=1)))))
        else:
            spokes.append(pts)
    return squares, spokes


def yard_squares(c, root):
    """the squares in the yards: a flower bed in the middle, benches round the ring (not on its paths) facing the
    middle, a bin by each, lamps, a ring of leafy trees outside; along the paths to them a lamp every 25 m"""
    D = c.D
    rng = c.rng
    squares, spokes = read_yard_paths(root)
    for (ctr, rr) in squares:
        x, z = ctr
        y = c.ground_at(x, z)[0]
        if y is None:
            continue
        round_bed(c, x, y, z, min(rr - 2.0, 3.0))
        take(c, x, z, rr - 1.0)
        # the angles of its paths
        out = []
        for sp in spokes:
            if np.linalg.norm(sp[0] - ctr) < rr + 1.5:
                d = sp[-1] - sp[0]
                out.append(math.atan2(d[1], d[0]))
        def clear_of_paths(a, margin):
            return all(abs((a - o + math.pi) % (2 * math.pi) - math.pi) > margin for o in out)
        n = 6 if rr > 5.5 else 4
        for k in range(n):
            a = 2 * math.pi * (k + 0.5) / n + 0.2
            if not clear_of_paths(a, 0.45):
                continue
            bx, bz = x + (rr + 2.7) * math.cos(a), z + (rr + 2.7) * math.sin(a)
            by = c.ground_at(bx, bz)[0]
            if by is None or not free(c, bx, bz, 1.0, 0.2):
                continue
            D.bench(bx, by, bz, D.facing(x - bx, z - bz)); take(c, bx, bz, 1.1); count(c, "bench")
            a2 = a + 1.25 / (rr + 2.7)
            tx, tz = x + (rr + 2.7) * math.cos(a2), z + (rr + 2.7) * math.sin(a2)
            if k % 2 == 0 and free(c, tx, tz, 0.4, 0.2):
                D.trash_bin(tx, by, tz); take(c, tx, tz, 0.4); count(c, "bin")
        for k in range(3):
            a = 2 * math.pi * k / 3 + 0.9
            if not clear_of_paths(a, 0.3):
                a += 0.5
            lx, lz = x + (rr + 2.3) * math.cos(a), z + (rr + 2.3) * math.sin(a)
            if free(c, lx, lz, 0.4, 0.2):
                lamp(c, lx, c.ground_at(lx, lz)[0] or y, lz, math.degrees(math.atan2(-(z - lz), x - lx)))
        for k in range(9):   # the trees round it
            a = 2 * math.pi * k / 9 + rng.uniform(-0.15, 0.15)
            if not clear_of_paths(a, 0.35):
                continue
            q = rr + rng.uniform(5.0, 7.0)
            tx, tz = x + q * math.cos(a), z + q * math.sin(a)
            ty, cat = c.ground_at(tx, tz)
            if ty is None or cat != "grass" or not free(c, tx, tz, 2.0, 2.5):
                continue
            tree(c, rng.choice(["linden", "linden", "birch"]), tx, ty, tz, rng.uniform(0.8, 1.05))
    for sp in spokes:
        L = float(np.linalg.norm(sp[-1] - sp[0]))
        d = (sp[-1] - sp[0]) / max(L, 1e-6)
        nrm = np.array([-d[1], d[0]])
        for t in np.arange(12.0, L - 6.0, 25.0):
            q = sp[0] + d * t + nrm * 1.8
            if free(c, q[0], q[1], 0.4, 0.2):
                lamp(c, q[0], c.ground_at(*q)[0] or 0.0, q[1], 0.0)
        if L > 22:   # a bench half way, beside the path
            q = sp[0] + d * (L / 2) - nrm * 2.0
            qy = c.ground_at(*q)[0]
            if qy is not None and free(c, q[0], q[1], 1.0, 0.3):
                D.bench(q[0], qy, q[1], D.facing(nrm[0], nrm[1])); take(c, q[0], q[1], 1.1); count(c, "bench")
    print("  %d squares in the yards furnished" % len(squares))


def town_yards(c, buildings):
    """in the yards between the blocks, all over the town: playgrounds, laundry poles, carpet racks, benches"""
    D = c.D
    rng = c.rng
    blocks = [b for b in buildings if not b.landmark and not b.abandoned and -430 < b.lo[2] and b.hi[2] < 900
              and -480 < b.lo[0] < 680]
    if not blocks:
        return
    lo = np.min([b.lo for b in blocks], axis=0)
    hi = np.max([b.hi for b in blocks], axis=0)

    def near_block(x, z, far=35.0):
        return any(b.lo[0] - far < x < b.hi[0] + far and b.lo[2] - far < z < b.hi[2] + far for b in blocks)

    def yard(x, z, r):
        """grass, a few meters from the blocks, nothing there; not by a road; near a block of flats"""
        y, cat = c.ground_at(x, z)
        if y is None or cat != "grass" or not free(c, x, z, r, 6.0) or not near_block(x, z):
            return None
        for a in np.linspace(0, 2 * math.pi, 8, endpoint=False):
            cat2 = c.ground_at(x + math.cos(a) * (r + 3.0), z + math.sin(a) * (r + 3.0))[1]
            if cat2 in ("road", None):
                return None
        return y
    makers = [("playground", 10.5, 28), ("laundry", 4.5, 34), ("carpet", 2.0, 30), ("bench", 1.2, 50)]
    for (kind, r, n) in makers:
        placed = 0
        for _ in range(n * 60):
            if placed >= n:
                break
            x, z = rng.uniform(lo[0] - 10, hi[0] + 10), rng.uniform(lo[2] - 10, hi[2] + 10)
            y = yard(x, z, r)
            if y is None:
                continue
            yaw = rng.choice([0.0, math.pi / 2]) + rng.uniform(-0.05, 0.05)
            if kind == "playground":
                # its gate on the side towards the nearest pavement
                best = (1e9, 0)
                for side, (a_, b_) in enumerate(((0, -1), (1, 0), (0, 1), (-1, 0))):
                    dx_, dz_ = D.rot(yaw)(a_, b_)
                    for t in np.arange(8.0, 40.0, 1.0):
                        if c.ground_at(x + dx_ * t, z + dz_ * t)[1] not in ("grass", None):
                            best = min(best, (t, side))
                            break
                playground_set(c, x, z, yaw, 16.0, 13.0, True, (best[1],))
            elif kind == "laundry":
                laundry_poles(c, x, y, z, yaw)
            elif kind == "carpet":
                carpet_rack(c, x, y, z, yaw)
            else:
                D.bench(x, y, z, rng.uniform(0, 2 * math.pi)); take(c, x, z, r); count(c, "bench")
            placed += 1


def town_trees(c, road_grid):
    """leafy trees on the empty grass of the town (yards, along the streets, the edges of the town); poplars in rows
    near the roads, lindens and birches elsewhere, some conifers"""
    rng = c.rng
    X0, X1, Z0, Z1 = -470.0, 670.0, -420.0, 890.0
    placed = 0
    pts = [(rng.uniform(X0, X1), rng.uniform(Z0, Z1)) for _ in range(60000)]
    for (x, z) in pts:
        if placed >= MAX_NEW_TREES:
            break
        y, cat = c.ground_at(x, z)
        if y is None or cat != "grass" or abs(y) > 1.5 or not free(c, x, z, 2.5, 4.0):
            continue
        # at least 3.5 m from any road / pavement (the crowns over the sidewalk are fine, the trunks not on it)
        near_road = False
        bad = False
        for a in np.linspace(0, 2 * math.pi, 8, endpoint=False):
            for q in (3.5, 7.0):
                cat2 = c.ground_at(x + math.cos(a) * q, z + math.sin(a) * q)[1]
                if q == 3.5 and cat2 != "grass":
                    bad = True
                if q == 7.0 and cat2 == "road":
                    near_road = True
        if bad:
            continue
        if near_road:
            species = "poplar" if rng.random() < 0.7 else "linden"
        else:
            species = rng.choices(["linden", "birch", "poplar", "fir", "pine", "noble"], [45, 32, 12, 4, 4, 3])[0]
        tree(c, species, x, y, z, rng.uniform(0.75, 1.05))
        take(c, x, z, 7.0 if species in ("linden", "poplar") else 5.0)
        placed += 1
    print("  %d trees on the empty grass" % placed)


# --- textures and the extra files ---------------------------------------------------------------------------------

def write_textures(out):
    font = lambda size: ImageFont.truetype(FONT, size)
    # the flame
    im = Image.new("RGBA", (128, 256), (0, 0, 0, 0))
    px = im.load()
    for y in range(256):
        for x in range(128):
            t = 1.0 - y / 255.0                     # 0 at the bottom, 1 at the top
            w = 0.5 * math.sin(math.pi * min(t * 1.25, 1.0)) * (1.0 - t * 0.85)
            d = abs(x - 64) / 64.0
            if d < w:
                k = 1.0 - d / max(w, 1e-3)
                core = k * (1.0 - t)
                col = (255, int(140 + 115 * core), int(40 + 120 * core * core))
                px[x, y] = col + (int(255 * min(1.0, k * 1.6)),)
    im.save(os.path.join(out, "flame.png"))
    # the radiation sign: a yellow plate, the black trefoil
    im = Image.new("RGBA", (256, 256), (240, 200, 30, 255))
    d = ImageDraw.Draw(im)
    d.rectangle((4, 4, 251, 251), outline=(20, 20, 20, 255), width=8)
    cx, cy = 128, 112
    for k in range(3):
        a = -90 + k * 120
        d.pieslice((cx - 80, cy - 80, cx + 80, cy + 80), a - 30, a + 30, fill=(20, 20, 20, 255))
    d.ellipse((cx - 26, cy - 26, cx + 26, cy + 26), fill=(240, 200, 30, 255))
    d.ellipse((cx - 17, cy - 17, cx + 17, cy + 17), fill=(20, 20, 20, 255))
    d.text((128, 222), "РАДИАЦИЯ", font=font(30), fill=(20, 20, 20, 255), anchor="mm")
    im.save(os.path.join(out, "rad_sign.png"))
    # "forbidden zone"
    im = Image.new("RGB", (512, 360), (235, 235, 230))
    d = ImageDraw.Draw(im)
    d.rectangle((0, 0, 511, 359), outline=(190, 25, 25), width=18)
    d.text((256, 95), "СТОЙ!", font=font(84), fill=(190, 25, 25), anchor="mm")
    d.text((256, 200), "ЗАПРЕТНАЯ ЗОНА", font=font(46), fill=(20, 20, 20), anchor="mm")
    d.text((256, 275), "ПРОХОД ЗАПРЕЩЁН", font=font(34), fill=(20, 20, 20), anchor="mm")
    im.save(os.path.join(out, "zone_sign.jpg"), quality=92)
    # the road sign to the hotel: blue, white letters, an arrow
    im = Image.new("RGB", (512, 256), (25, 70, 150))
    d = ImageDraw.Draw(im)
    d.rectangle((8, 8, 503, 247), outline=(240, 240, 240), width=6)
    d.text((256, 78), "ГОСТИНИЦА", font=font(48), fill=(240, 240, 240), anchor="mm")
    d.text((256, 140), "«ПАНОРАМА»", font=font(50), fill=(240, 240, 240), anchor="mm")
    d.text((180, 205), "1 км", font=font(40), fill=(240, 240, 240), anchor="mm")
    d.polygon([(300, 190), (360, 190), (360, 176), (392, 205), (360, 234), (360, 220), (300, 220)], fill=(240, 240, 240))
    im.save(os.path.join(out, "road_sign.jpg"), quality=92)
    # rust
    r = random.Random(5)
    im = Image.new("RGB", (256, 256), (110, 60, 35))
    d = ImageDraw.Draw(im)
    for _ in range(1600):
        x, y, w = r.uniform(0, 256), r.uniform(0, 256), r.uniform(2, 12)
        col = r.choice([(140, 75, 40), (90, 50, 30), (70, 45, 30), (160, 95, 55), (100, 80, 60)])
        d.ellipse((x - w, y - w, x + w, y + w), fill=col)
    im.save(os.path.join(out, "rust.jpg"), quality=90)
    # sand
    im = Image.new("RGBA", (256, 256), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.rectangle((6, 6, 250, 250), fill=(200, 180, 130, 255))
    for _ in range(4000):
        x, y = r.uniform(6, 250), r.uniform(6, 250)
        g = r.randint(-25, 25)
        d.point((x, y), fill=(200 + g, 180 + g, 130 + g, 255))
    im.save(os.path.join(out, "sand.png"))
    # a wreath: a ring of leaves, red ribbon across
    im = Image.new("RGBA", (256, 256), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    greens = [(40, 80, 30), (55, 95, 35), (30, 60, 22), (70, 105, 40)]
    for _ in range(1500):
        a, rr = r.uniform(0, 2 * math.pi), r.uniform(80, 118)
        x, y, w = 128 + math.cos(a) * rr, 128 + math.sin(a) * rr, r.uniform(5, 10)
        d.ellipse((x - w, y - w * 0.6, x + w, y + w * 0.6), fill=r.choice(greens) + (255,))
    for _ in range(40):   # red carnations
        a, rr = r.uniform(0, 2 * math.pi), r.uniform(90, 110)
        x, y, w = 128 + math.cos(a) * rr, 128 + math.sin(a) * rr, r.uniform(6, 9)
        d.ellipse((x - w, y - w, x + w, y + w), fill=(200, 25, 35, 255))
    d.polygon([(80, 150), (176, 150), (200, 250), (170, 250), (128, 175), (86, 250), (56, 250)], fill=(190, 20, 30, 255))
    im.save(os.path.join(out, "wreath.png"))


def strip_block(lines, mark):
    if mark not in lines:
        return lines
    a = lines.index(mark)
    b = a + 1
    while b < len(lines) and not lines[b].startswith("# --- "):
        b += 1
    return lines[:a] + lines[b:]


def clean(root):
    """takes out what this tool wrote last time (details.py reads these files before placing anything)"""
    for path, mark in ((os.path.join(root, "models/city/props.txt"), PROPS_MARK),
                       (os.path.join(root, "models/trees/trees_near.txt"), TREES_MARK)):
        lines = strip_block(open(path).read().split("\n"), mark)
        while lines and lines[-1] == "":
            lines.pop()
        open(path, "w").write("\n".join(lines) + "\n")


def write_files(c, root):
    # the trees already there (the forest, the other tools): none in the way of the camera tour either
    path = os.path.join(root, "models/trees/trees_near.txt")
    kept, gone = [], 0
    for line in open(path).read().split("\n"):
        p = line.split()
        if len(p) >= 6 and not line.startswith("#") and in_tour_way(c.tour, p[0], float(p[1]), float(p[2]),
                                                                   float(p[3]), float(p[5])):
            gone += 1
            continue
        kept.append(line)
    if gone:
        open(path, "w").write("\n".join(kept))
        print("  %d tree(s) taken out of the way of the camera tour" % gone)
    for path, mark, rows in ((os.path.join(root, "models/city/props.txt"), PROPS_MARK, c.props),
                             (os.path.join(root, "models/trees/trees_near.txt"), TREES_MARK, c.trees)):
        lines = strip_block(open(path).read().split("\n"), mark)
        while lines and lines[-1] == "":
            lines.pop()
        open(path, "w").write("\n".join(lines + [mark] + rows) + "\n")


def run(D, ground_at, occupied, grid, buildings, places, root, load_obj, placed):
    c = setup(D, ground_at, occupied, grid)
    c.tour = tour_path(root)
    motherland(c, places.get("motherland", (450, 35, -150, 0)))
    road = os.path.join(root, "models/city/mountain_road.txt")
    if os.path.exists(road):
        panorama_road(c, road)
    V, T = load_obj(os.path.join(root, "models/power_plant/power_plant.obj"))
    V = placed(V, places.get("power_plant", (-780, 0, 70, 0)))
    chernobyl(c, plant_footprint(V, T), places.get("power_plant"))
    duga(c, places.get("duga", (-700, 0, -330, 0)))
    big_playground(c, root)
    yard_squares(c, root)
    town_yards(c, buildings)
    town_trees(c, None)
    write_textures(D.OUT)
    write_files(c, root)
    for k, v in sorted(c.counts.items()):
        print("  %-24s %d" % (k, v))
