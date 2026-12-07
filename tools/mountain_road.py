"""The road up to Hotel Panorama: from the northern street of the town, in hairpins up the mountain, to a car park in
front of the hotel's entrance.

usage: python tools/mountain_road.py      (from the project folder; needs numpy; tools/details.py and tools/paths.py
       next to it), then python tools/paths.py, python tools/details.py

  - the way: the cheapest one over a 2 m grid of the terrain (A*, 16 directions), where a step may not climb more than
    MAX_GRADE and costs more the steeper it is: so it winds up the slope in hairpins; then straightened (only the
    corners kept) and rounded (Chaikin), cut every 3 m
  - its height: a little above the highest ground across its width, smoothed along it (no bumps): the road is never
    under the ground; on both sides an embankment from the edge of the road down (or up) to the ground
  - the asphalt, the white lines (a dashed one in the middle, one at each edge), the embankments, the car park
Output: in models/terrain/terrain.obj (objects MountainRoad_*, between the markers, made again at every run),
models/city/mountain_road.txt (the middle line and the car park: details.py puts the guard rails, the lamps, the
benches), parked cars and lamps in models/city/props.txt (between the markers).
"""
import heapq
import math
import os

import numpy as np

import details as D
from paths import clear_trees

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
M = lambda *p: os.path.join(ROOT, "models", *p)
MARK = "# --- MountainRoad: the road up to Hotel Panorama (tools/mountain_road.py) ---"
PROPS_MARK = "# --- mountain_road.py: the car park of Hotel Panorama ---"

START = (-100.0, -335.8)      # at the northern street's edge: over its sidewalk, then northwards
START_Y = 0.42                # (just above the sidewalk)
X0, X1, Z0, Z1, RES = -470.0, 360.0, -650.0, -300.0, 4.0
TURN = 12.0                   # what a turn costs (per radian squared): long straights, wide bends
MAX_GRADE = 0.10              # the ground under the road: steeper than this costs a lot (in the hairpins only)
HARD_GRADE = 0.4
WIDTH = 7.0
BANK = 3.0                    # the embankment's width
PARK = (34.0, 22.0)           # the car park: along its aisle, across
ENTRANCE_WALK = [(-115.0, -541.0), (-123.0, -541.0), (-133.6, -536.5)]   # from the hotel's steps to the car park
WALK_W = 2.4
CELL = 10.0                   # the terrain's grid
SUB = 5                       # its cells along the road cut in SUB x SUB
BLEND = 9.0                   # from the road's edge, the ground goes back to its own height over this
CUT = "#road "                # the terrain's faces under the road: commented out (back at the next run)


def read_place(name, default):
    for line in open(M("layout.txt")):
        p = line.split()
        if p and p[0] == name:
            return tuple(float(a) for a in p[1:5])
    return default


def remove_block(lines, mark):
    """the lines without the block that starts at `mark` (up to the next block of another tool, or the end)"""
    if mark not in lines:
        return lines
    a = lines.index(mark)
    b = a + 1
    while b < len(lines) and not lines[b].startswith("# --- "):
        b += 1
    return lines[:a] + lines[b:]


def refine_terrain(lines, V, H, box, near, target, cut, prefix, vs, ts, ns, add_face):
    """the terrain's 10 m cells where near(cx, cz): their faces commented out (cut + line) in lines, made again cut in
    SUB x SUB, their heights brought to target(x, z) -> (height, weight); on the cells' edges the heights as they were
    (the terrain around them fits). Their vertices / faces added to vs, ts, ns, add_face. -> the cells' materials"""
    X0, X1, Z0, Z1 = box
    cells = set()
    for x in np.arange(math.floor(X0 / CELL) * CELL, X1, CELL):
        for z in np.arange(math.floor(Z0 / CELL) * CELL, Z1, CELL):
            if near(x + CELL / 2, z + CELL / 2):
                cells.add((int(round(x / CELL)), int(round(z / CELL))))
    # the terrain's faces in those cells: out (commented), their material kept for the finer ones
    cell_mtl = {}
    obj = None
    mtl = None
    for k, line in enumerate(lines):
        if line.startswith("o "):
            obj = line[2:].strip()
        elif line.startswith("usemtl"):
            mtl = line.split()[1]
        elif line.startswith("f "):
            if not obj.startswith("Ground_"):
                continue
            ids = [int(q.split("/")[0]) for q in line.split()[1:]]
            c = np.mean([V[i - 1] for i in ids], axis=0)
            key = (int(math.floor(c[0] / CELL)), int(math.floor(c[2] / CELL)))
            if key in cells:
                cell_mtl[key] = mtl
                lines[k] = cut + line

    step = CELL / SUB
    for (ci, cj), mat in sorted(cell_mtl.items()):
        x0, z0 = ci * CELL, cj * CELL
        grid = {}
        for a in range(SUB + 1):
            for b in range(SUB + 1):
                x, z = x0 + a * step, z0 + b * step
                y0 = H(x, z)
                y0 = y0 if y0 is not None else 0.0
                ty, w = target(x, z)
                y = y0 if ty is None else y0 + (ty - y0) * w
                grid[(a, b)] = (x, y, z, abs(y - y0))
        base = len(vs)
        for b in range(SUB + 1):
            for a in range(SUB + 1):
                x, y, z, _ = grid[(a, b)]
                vs.append((x, y, z))
                ts.append((x / 4.0, z / 4.0))
                xa = grid[(max(a - 1, 0), b)]; xb = grid[(min(a + 1, SUB), b)]
                za = grid[(a, max(b - 1, 0))]; zb = grid[(a, min(b + 1, SUB))]
                dx = (xb[1] - xa[1]) / (xb[0] - xa[0])
                dz = (zb[1] - za[1]) / (zb[2] - za[2])
                n = np.array([-dx, 1.0, -dz]); n /= np.linalg.norm(n)
                ns.append(tuple(n))
        I = lambda a, b: base + b * (SUB + 1) + a
        for b in range(SUB):
            for a in range(SUB):
                moved = max(grid[(a, b)][3], grid[(a + 1, b)][3], grid[(a, b + 1)][3], grid[(a + 1, b + 1)][3])
                m = "GGrassRocky" if moved > 0.8 and mat in ("GGrass", "GForest", "GMudLeaves") else mat
                # counter-clockwise from above: (a,b) (a,b+1) (a+1,b+1) (a+1,b) has the normal up when x east, z south
                add_face(prefix + m, m, [I(a, b), I(a, b + 1), I(a + 1, b + 1), I(a + 1, b)])
    print("%d terrain cells cut finer" % len(cell_mtl))
    return cell_mtl


def main():
    lines = open(M("terrain", "terrain.obj"), encoding="utf-8", errors="ignore").read().split("\n")
    lines = remove_block(lines, MARK)
    lines = [l[len(CUT):] if l.startswith(CUT) else l for l in lines]   # the terrain's faces taken out last time
    tmp = M("terrain", "terrain.tmp.obj")
    open(tmp, "w").write("\n".join(lines))
    V, T = D.load_obj(tmp)
    os.remove(tmp)
    ground = D.Ground()
    ground.add(V, [t for t in T if t[0].startswith("Ground_")], only_up=False)
    def H(x, z):
        return ground.query(x, z)[0]

    # the car park: on the hotel's terrace, west of it (in front of it the terrace ends in a cliff); the road comes up
    # the mountain behind and enters it from the north, along its aisle
    px, py, pz, pyaw = read_place("panorama", (-100.0, 70.0, -520.0, 0.0))
    park_c = (px - 45.0, pz - 2.0)
    park_axis = np.array([0.0, 1.0])     # along the aisle (the bays on both sides of it)
    park_depth = np.array([1.0, 0.0])
    goal = np.array(park_c) - park_axis * (PARK[0] / 2 + 1.0)

    # the terrain on the grid
    nx, nz = int((X1 - X0) / RES), int((Z1 - Z0) / RES)
    grid = np.full((nz, nx), np.nan)
    for i in range(nz):
        for j in range(nx):
            h = H(X0 + (j + 0.5) * RES, Z0 + (i + 0.5) * RES)
            if h is not None:
                grid[i, j] = h
    cell = lambda x, z: (int((z - Z0) / RES), int((x - X0) / RES))
    world = lambda i, j: (X0 + (j + 0.5) * RES, Z0 + (i + 0.5) * RES)
    # not through the hotel (nor next to it), nor through the car park
    blocked = np.zeros((nz, nx), bool)
    Vp, Tp = D.load_obj(M("panorama", "panorama.obj"))
    Vp = D.placed(Vp, (px, py, pz, pyaw))
    lo, hi = Vp[:, [0, 2]].min(axis=0) - 4.0, Vp[:, [0, 2]].max(axis=0) + 4.0
    i0, j0 = cell(lo[0], lo[1]); i1, j1 = cell(hi[0], hi[1])
    blocked[max(i0, 0):i1 + 1, max(j0, 0):j1 + 1] = True
    i0, j0 = cell(park_c[0] - PARK[1] / 2 - 1, park_c[1] - PARK[0] / 2 + 1)
    i1, j1 = cell(park_c[0] + PARK[1] / 2 + 1, park_c[1] + PARK[0] / 2 + 1)
    blocked[i0:i1 + 1, j0:j1 + 1] = True
    blocked |= np.isnan(grid)

    # A* over (cell, heading): the steeper, the dearer, not steeper than MAX_GRADE; the heading turns by one step (~25
    # degrees) at most per cell, so a hairpin is a wide bend, its two legs far apart
    moves = sorted([(di, dj) for di in (-2, -1, 0, 1, 2) for dj in (-2, -1, 0, 1, 2)
                    if (di, dj) != (0, 0) and math.gcd(abs(di), abs(dj)) == 1], key=lambda m: math.atan2(m[0], m[1]))
    ang = [math.atan2(m[0], m[1]) for m in moves]
    nd_ = len(moves)
    start, end = cell(*START), cell(*goal)
    north = min(range(nd_), key=lambda k: abs(moves[k][0] + 1) + abs(moves[k][1]))   # -z
    south = min(range(nd_), key=lambda k: abs(moves[k][0] - 1) + abs(moves[k][1]))   # +z: into the car park
    s0 = (start[0], start[1], north)
    dist = {s0: 0.0}
    prev = {}
    gx, gz = world(*end)
    heap = [(0.0, s0)]
    found = None
    while heap:
        f, u = heapq.heappop(heap)
        du = dist[u]
        wx, wz = world(u[0], u[1])
        if f - math.hypot(wx - gx, wz - gz) > du + 1e-6:
            continue
        if (u[0], u[1]) == end and min((u[2] - south) % nd_, (south - u[2]) % nd_) <= 1:
            found = u
            break
        for t in (-1, 0, 1):
            k = (u[2] + t) % nd_
            di, dj = moves[k]
            i, j = u[0] + di, u[1] + dj
            if not (0 <= i < nz and 0 <= j < nx) or blocked[i, j]:
                continue
            L = RES * math.hypot(di, dj)
            grade = abs(grid[i, j] - grid[u[0], u[1]]) / L
            if grade > HARD_GRADE:
                continue
            da = (ang[k] - ang[u[2]] + math.pi) % (2 * math.pi) - math.pi
            nd = du + L * (1.0 + 10.0 * grade * grade + 500.0 * max(grade - MAX_GRADE, 0.0) ** 2) + TURN * da * da
            v = (i, j, k)
            if nd < dist.get(v, 1e18):
                dist[v] = nd
                prev[v] = u
                vx, vz = world(i, j)
                heapq.heappush(heap, (nd + math.hypot(vx - gx, vz - gz), v))
    if found is None:
        top = max(dist, key=lambda c: grid[c[0], c[1]])
        raise SystemExit("no way up to the hotel within the grade limit (got to %.0f m at %s)" % (grid[top[0], top[1]], world(top[0], top[1])))
    path = [found]
    while path[-1] != s0:
        path.append(prev[path[-1]])
    pts = [np.array(world(p[0], p[1])) for p in path[::-1]]
    pts = [np.array(START), np.array([START[0], START[1] - 6.0])] + pts[2:] + [goal + park_axis * 4.0]

    # rounded (Chaikin), then cut every 3 m
    for _ in range(3):
        out = [pts[0]]
        for a, b in zip(pts[:-1], pts[1:]):
            out += [0.75 * a + 0.25 * b, 0.25 * a + 0.75 * b]
        out.append(pts[-1])
        pts = out
    P = np.array(pts)
    s_cum = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=1))])
    total = s_cum[-1]
    n_pts = int(total / 3.0) + 1
    s_new = np.linspace(0, total, n_pts)
    pts = [np.array([np.interp(t, s_cum, P[:, 0]), np.interp(t, s_cum, P[:, 1])]) for t in s_new]
    sides = []
    for k in range(len(pts)):
        a, b = pts[max(k - 1, 0)], pts[min(k + 1, len(pts) - 1)]
        d = (b - a) / (np.linalg.norm(b - a) + 1e-9)
        sides.append(np.array([-d[1], d[0]]))

    # the heights: the ground under the middle, smoothed along the road (cut into the slope here, on a bank there)
    park_y = H(*park_c) + 0.15
    h = np.array([H(*p) for p in pts], float)
    h[0] = START_Y
    h[-1] = park_y
    sig = 5   # samples (15 m)
    kern = np.exp(-0.5 * (np.arange(-3 * sig, 3 * sig + 1) / sig) ** 2)
    kern /= kern.sum()
    for _ in range(2):
        padded = np.concatenate([[h[0]] * 3 * sig, h, [h[-1]] * 3 * sig])
        h = np.convolve(padded, kern, mode="same")[3 * sig:-3 * sig]
        h[0], h[-1] = START_Y, park_y
    # the ends: level with the street and with the car park, eased in
    for k in range(min(8, len(h))):
        t = k / 8.0
        h[k] = START_Y * (1 - t) + h[k] * t
        h[-1 - k] = park_y * (1 - t) + h[-1 - k] * t
    h[:2] = np.maximum(h[:2], START_Y)   # over the sidewalk
    g = np.abs(np.diff(h)) / 3.0
    print("the road: %.0f m, climbs %.0f m, steepest %.0f%%, mean %.0f%%" % (total, park_y, 100 * g.max(), 100 * g.mean()))

    # the ground along the road: its 10 m cells there cut finer, their heights brought to the road's (under it by 30 cm)
    # and back to their own over BLEND m; outside, the terrain as it was (on the cells' edges the same heights)
    dense_s = np.arange(0, total, 1.0)
    D2 = np.array([[np.interp(t, s_new, [p[0] for p in pts]), np.interp(t, s_new, [p[1] for p in pts])] for t in dense_s])
    DH = np.interp(dense_s, s_new, h)
    corners = [np.array(park_c) + park_axis * u * PARK[0] / 2 + park_depth * v * PARK[1] / 2
               for (u, v) in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    from scipy.spatial import cKDTree
    tree = cKDTree(D2)
    reach = WIDTH / 2 + 0.5 + BLEND
    def target(x, z):
        """-> (the height the ground must have under the road or the car park, how much of it: 1 .. 0)"""
        best = (None, 0.0)
        r, k = tree.query((x, z))
        if r < reach:
            w = 1.0 - min(max((r - WIDTH / 2 - 0.5) / BLEND, 0.0), 1.0)
            best = (DH[k] - 0.3, w * w * (3 - 2 * w))
        u = abs(np.dot(np.array([x, z]) - park_c, park_axis)) - PARK[0] / 2 - 0.5
        v = abs(np.dot(np.array([x, z]) - park_c, park_depth)) - PARK[1] / 2 - 0.5
        rp = math.hypot(max(u, 0), max(v, 0))
        if rp < BLEND:
            w = 1.0 - rp / BLEND
            w = w * w * (3 - 2 * w)
            if w > best[1]:
                best = (park_y - 0.3, w)
        return best

    def near(cx, cz):
        u = abs(np.dot(np.array([cx, cz]) - park_c, park_axis)) - PARK[0] / 2
        v = abs(np.dot(np.array([cx, cz]) - park_c, park_depth)) - PARK[1] / 2
        return tree.query((cx, cz))[0] < reach + CELL * 0.75 or math.hypot(max(u, 0), max(v, 0)) < BLEND + CELL * 0.75
    out = [MARK]
    vs, ts, ns, faces = [], [], [], {}
    def add_face(obj, mat, idx):
        faces.setdefault((obj, mat), []).append(idx)
    cell_mtl = refine_terrain(lines, V, H, (X0, X1, Z0, Z1), near, target, CUT, "MountainRoad_Ground_", vs, ts, ns, add_face)


    def quad(obj, mat, a, b, c_, d, uv=None):
        base = len(vs)
        for q in (a, b, c_, d):
            vs.append(q)
            ns.append((0.0, 1.0, 0.0))
        if uv is None:
            uv = [(q[0] / 4.0, q[2] / 4.0) for q in (a, b, c_, d)]
        ts.extend(uv)
        A, B, C = (np.array(q) for q in (a, b, c_))
        order = [0, 1, 2, 3] if np.cross(B - A, C - A)[1] > 0 else [3, 2, 1, 0]
        add_face(obj, mat, [base + o for o in order])
    def P3(p, y):
        return (float(p[0]), float(y), float(p[1]))
    s_along = 0.0
    for k in range(len(pts) - 1):
        a, b = pts[k], pts[k + 1]
        na, nb = sides[k], sides[k + 1]
        ya, yb = h[k], h[k + 1]
        L = np.linalg.norm(b - a)
        uv = [(0, s_along / 4), (WIDTH / 4, s_along / 4), (WIDTH / 4, (s_along + L) / 4), (0, (s_along + L) / 4)]
        quad("MountainRoad_GAsphalt", "GAsphalt", P3(a - na * WIDTH / 2, ya), P3(a + na * WIDTH / 2, ya),
             P3(b + nb * WIDTH / 2, yb), P3(b - nb * WIDTH / 2, yb), uv)
        # a gravel shoulder on both sides, down to the ground
        for sgn in (-1, 1):
            quad("MountainRoad_GDirt", "GDirt", P3(a + na * sgn * WIDTH / 2, ya), P3(a + na * sgn * (WIDTH / 2 + 0.8), ya - 0.3),
                 P3(b + nb * sgn * (WIDTH / 2 + 0.8), yb - 0.3), P3(b + nb * sgn * WIDTH / 2, yb))
        # the lines: the edges, and a dash in the middle every other 3 m
        for off, w, on in ((-WIDTH / 2 + 0.35, 0.12, True), (WIDTH / 2 - 0.35, 0.12, True), (0.0, 0.14, k % 2 == 0)):
            if on and 3 < k < len(pts) - 4:
                quad("MountainRoad_RoadPaint", "RoadPaint", P3(a + na * (off - w / 2), ya + 0.012),
                     P3(a + na * (off + w / 2), ya + 0.012), P3(b + nb * (off + w / 2), yb + 0.012),
                     P3(b + nb * (off - w / 2), yb + 0.012))
        s_along += L
    # the car park
    quad("MountainRoad_GAsphalt", "GAsphalt", *[P3(q, park_y) for q in corners])
    for k in range(4):
        a, b = corners[k], corners[(k + 1) % 4]
        o = (a + b) / 2 - np.array(park_c)
        o /= np.linalg.norm(o)
        quad("MountainRoad_GDirt", "GDirt", P3(a, park_y), P3(a + o * 0.8, park_y - 0.3), P3(b + o * 0.8, park_y - 0.3),
             P3(b, park_y))
    # the footpath from the hotel's entrance (its steps, on its west side) to the car park's edge
    def final_ground(x, z):
        y0 = H(x, z)
        ty, w = target(x, z)
        return y0 if ty is None else y0 + (ty - y0) * w
    walk = [np.array(p) for p in ENTRANCE_WALK]
    walk_d = []
    for a, b in zip(walk[:-1], walk[1:]):
        L = np.linalg.norm(b - a)
        n = max(int(L), 1)
        walk_d += [a + (b - a) * k / n for k in range(n)]
    walk_d.append(walk[-1])
    for k in range(len(walk_d) - 1):
        a, b = walk_d[k], walk_d[k + 1]
        def side(i):
            p = walk_d[i]
            d = walk_d[min(i + 1, len(walk_d) - 1)] - walk_d[max(i - 1, 0)]
            d /= np.linalg.norm(d)
            return np.array([-d[1], d[0]])
        na, nb = side(k), side(k + 1)
        ya, yb = final_ground(*a) + 0.06, final_ground(*b) + 0.06
        quad("MountainRoad_PConcrete", "PConcrete", P3(a - na * WALK_W / 2, ya), P3(a + na * WALK_W / 2, ya),
             P3(b + nb * WALK_W / 2, yb), P3(b - nb * WALK_W / 2, yb))
        for sgn in (-1, 1):   # a low edge down to the ground
            quad("MountainRoad_PConcrete", "PConcrete", P3(a + na * sgn * WALK_W / 2, ya),
                 P3(a + na * sgn * (WALK_W / 2 + 0.15), ya - 0.1), P3(b + nb * sgn * (WALK_W / 2 + 0.15), yb - 0.1),
                 P3(b + nb * sgn * WALK_W / 2, yb))

    # the bays: white lines across, on both sides of the aisle
    for v in (-1, 1):
        for u in np.arange(-PARK[0] / 2 + 1.0, PARK[0] / 2 - 0.5, 2.6):
            a = np.array(park_c) + park_axis * u + park_depth * v * (PARK[1] / 2 - 5.0)
            b = np.array(park_c) + park_axis * u + park_depth * v * (PARK[1] / 2 - 0.2)
            quad("MountainRoad_RoadPaint", "RoadPaint", P3(a - park_axis * 0.06, park_y + 0.012),
                 P3(a + park_axis * 0.06, park_y + 0.012), P3(b + park_axis * 0.06, park_y + 0.012),
                 P3(b - park_axis * 0.06, park_y + 0.012))

    while lines and lines[-1] == "":
        lines.pop()
    for v in vs:
        out.append("v %.3f %.3f %.3f" % v)
    for t in ts:
        out.append("vt %.4f %.4f" % tuple(t))
    for n in ns:
        out.append("vn %.4f %.4f %.4f" % n)
    # relative indices (counted back from the last vertex written): the block stays right wherever it is in the file,
    # whatever the other tools add or take out before it
    for (obj, mat), fs in faces.items():
        out += ["o " + obj, "usemtl " + mat]
        for f in fs:
            out.append("f " + " ".join("%d/%d/%d" % (i - len(vs), i - len(ts), i - len(ns)) for i in f))
    lines = lines + out
    open(M("terrain", "terrain.obj"), "w", encoding="utf-8").write("\n".join(lines) + "\n")

    # the middle line and the car park, for details.py
    with open(M("city", "mountain_road.txt"), "w") as f:
        f.write("# tools/mountain_road.py: point x y z (the middle of the road); park x y z ax az dx dz length depth\n")
        for p, y in zip(pts, h):
            f.write("point %.2f %.2f %.2f\n" % (p[0], y, p[1]))
        f.write("park %.2f %.2f %.2f %.4f %.4f %.4f %.4f %.1f %.1f\n" % (park_c[0], park_y, park_c[1], park_axis[0],
                park_axis[1], park_depth[0], park_depth[1], PARK[0], PARK[1]))
        f.write("walk %.1f %s\n" % (WALK_W, " ".join("%.2f %.2f" % tuple(p) for p in ENTRANCE_WALK)))
    # parked cars and lamps in the car park
    props = open(M("city", "props.txt")).read().split("\n")
    props = remove_block(props, PROPS_MARK)
    while props and props[-1] == "":
        props.pop()
    props.append(PROPS_MARK)
    rng = np.random.default_rng(4)
    yaw_of = lambda d: math.degrees(math.atan2(-d[1], d[0]))   # a car's length is its local x
    for row, v in ((0, -1), (1, 1)):
        for u in np.arange(-PARK[0] / 2 + 2.3, PARK[0] / 2 - 1.0, 2.6):
            if rng.random() < 0.45:
                continue
            q = np.array(park_c) + park_axis * u + park_depth * v * (PARK[1] / 2 - 2.6)
            d = park_depth * -v
            props.append("car %d %.2f %.2f %.2f %.1f" % (rng.integers(0, 4), q[0], park_y, q[1], yaw_of(d)))
    for u in (-1, 1):
        q = np.array(park_c) + park_axis * u * (PARK[0] / 2 + 1.0)
        props.append("lamp %.2f %.2f %.2f %.1f" % (q[0], park_y, q[1], 0.0))
    for k in range(0, len(pts), 14):   # street lamps up the road, on its side
        q = pts[k] + sides[k] * (WIDTH / 2 + 0.8)
        props.append("lamp %.2f %.2f %.2f %.1f" % (q[0], h[k], q[1], yaw_of(-sides[k])))
    open(M("city", "props.txt"), "w").write("\n".join(props) + "\n")
    # no tree on the road
    clear_trees([[tuple(p) for p in pts]], WIDTH / 2 + 6.0)
    clear_trees([[tuple(np.array(park_c) - park_axis * PARK[0] / 2), tuple(np.array(park_c) + park_axis * PARK[0] / 2)]],
                PARK[1] / 2 + 5.0)
    print("wrote the road, %d points" % len(pts))


if __name__ == "__main__":
    main()
