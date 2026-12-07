"""The stairs up to the Motherland: from the street at the foot of the hill (west of it) straight up to the paved ring
round the mound, in flights with landings between them, a concrete parapet on both sides, lamps on the landings.
They take the place of the old dirt path (Paths_GDirt, taken out of the terrain).

usage: python tools/memorial_stairs.py     (from the project folder; needs numpy, scipy; mountain_road.py and
       details.py next to it); before tools/paths.py and tools/details.py
Output: in models/terrain/terrain.obj (objects MemorialStairs_*, between the markers, made again at every run; the
terrain's cells under the stairs made finer and brought to them), lamps in models/city/props.txt (between markers).
"""
import math
import os

import numpy as np

import details as D
from mountain_road import M, remove_block, refine_terrain
from paths import clear_trees

MARK = "# --- MemorialStairs: the stairs up to the Motherland (tools/memorial_stairs.py) ---"
PROPS_MARK = "# --- memorial_stairs.py: the lamps of the stairs ---"
CUT = "#stairs "

Z = -150.0            # the stairs' middle line (east-west), the mound's middle
X_STREET = 311.0      # the sidewalk's edge
X_FOOT = 316.0        # a small square at the foot, then the first step
X_TOP = 398.0         # the last step (on the top of the hill)
X_RING = 404.5        # the paved ring round the mound
Y_FOOT = 0.42         # (just above the sidewalk)
WIDTH = 6.0
FLIGHTS = 6
LANDING = 3.0
RISE = 0.16
BLEND = 8.0


def main():
    lines = open(M("terrain", "terrain.obj"), encoding="utf-8", errors="ignore").read().split("\n")
    lines = remove_block(lines, MARK)
    lines = [l[len(CUT):] if l.startswith(CUT) else l for l in lines]
    tmp = M("terrain", "terrain.tmp.obj")
    open(tmp, "w").write("\n".join(lines))
    V, T = D.load_obj(tmp)
    os.remove(tmp)
    ground = D.Ground()
    ground.add(V, [t for t in T if t[0].startswith("Ground_")], only_up=False)
    H = lambda x, z: ground.query(x, z)[0]
    y_top = max(H(X_TOP, Z), H(X_RING, Z)) + 0.04

    # the old dirt path: out
    obj = None
    for k, line in enumerate(lines):
        if line.startswith("o "):
            obj = line[2:].strip()
        elif line.startswith("f ") and obj == "Paths_GDirt":
            lines[k] = CUT + line

    # the steps: FLIGHTS flights of the same number of steps, LANDING m between them
    n = int(round((y_top - Y_FOOT) / RISE))
    n -= n % FLIGHTS
    rise = (y_top - Y_FOOT) / n
    per = n // FLIGHTS
    tread = (X_TOP - X_FOOT - (FLIGHTS - 1) * LANDING) / n
    steps = []     # (x0, x1, top): each step's tread
    x, y = X_FOOT, Y_FOOT
    landings = []
    for f in range(FLIGHTS):
        for k in range(per):
            y += rise
            steps.append((x, x + tread, y))
            x += tread
        if f < FLIGHTS - 1:
            landings.append((x, x + LANDING, y))
            x += LANDING
    print("%d steps of %.2f x %.2f m, %d landings; from %.2f to %.2f m" % (n, rise, tread, len(landings), Y_FOOT, y))
    # the line under them (through the steps' front edges), for the ground
    prof_x = [X_STREET - 1.0, X_FOOT] + [s[0] for s in steps] + [X_TOP, X_RING + 1.0]
    prof_y = [Y_FOOT - rise, Y_FOOT - rise] + [s[2] - rise for s in steps] + [y_top - rise, y_top - rise]
    for (a, b, yy) in landings:   # flat under the landings
        prof_x += [a + 0.01, b - 0.01]
        prof_y += [yy - rise, yy - rise]
    order = np.argsort(prof_x)
    prof_x, prof_y = np.array(prof_x)[order], np.array(prof_y)[order]
    line_y = lambda x: float(np.interp(x, prof_x, prof_y))

    def target(x, z):
        if x < X_STREET - BLEND or x > X_RING + BLEND:
            return (None, 0.0)
        r = max(abs(z - Z) - WIDTH / 2 - 1.0, 0.0, X_STREET - x, x - X_RING)
        if r >= BLEND:
            return (None, 0.0)
        w = 1.0 - r / BLEND
        return (line_y(min(max(x, X_STREET), X_RING)) - 0.3, w * w * (3 - 2 * w))

    def near(cx, cz):
        return (X_STREET - BLEND - 7.5 < cx < X_RING + BLEND + 7.5) and abs(cz - Z) < WIDTH / 2 + 1.0 + BLEND + 7.5

    out = [MARK]
    vs, ts, ns, faces = [], [], [], {}
    def add_face(obj, mat, idx):
        faces.setdefault((obj, mat), []).append(idx)
    refine_terrain(lines, V, H, (X_STREET - 30, X_RING + 30, Z - 30, Z + 30), near, target, CUT,
                   "MemorialStairs_Ground_", vs, ts, ns, add_face)

    def quad(obj, mat, p, normal, uv=None):
        """p: 4 points; turned so that their normal is `normal`"""
        p = [np.asarray(q, float) for q in p]
        if np.dot(np.cross(p[1] - p[0], p[2] - p[0]), normal) < 0:
            p = p[::-1]
        base = len(vs)
        nn = np.asarray(normal, float) / np.linalg.norm(normal)
        for q in p:
            vs.append(tuple(q))
            ns.append(tuple(nn))
        if uv is None:   # projected along the normal's main axis, 2 m per tile
            ax = int(np.argmax(np.abs(nn)))
            keep = [i for i in range(3) if i != ax]
            uv = [(q[keep[0]] / 2.0, q[keep[1]] / 2.0) for q in p]
        ts.extend(uv)
        add_face(obj, mat, list(range(base, base + 4)))

    def block(obj, mat, x0, x1, z0, z1, y0, y1, top=True):
        """an axis-aligned box: its top and four sides"""
        if top:
            quad(obj, mat, [(x0, y1, z0), (x1, y1, z0), (x1, y1, z1), (x0, y1, z1)], (0, 1, 0))
        quad(obj, mat, [(x0, y0, z0), (x0, y1, z0), (x0, y1, z1), (x0, y0, z1)], (-1, 0, 0))
        quad(obj, mat, [(x1, y0, z0), (x1, y1, z0), (x1, y1, z1), (x1, y0, z1)], (1, 0, 0))
        quad(obj, mat, [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0)], (0, 0, -1))
        quad(obj, mat, [(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)], (0, 0, 1))

    z0, z1 = Z - WIDTH / 2, Z + WIDTH / 2
    # the square at the foot, the steps, the landings, the walk on the top to the ring
    block("MemorialStairs_PConcrete", "PConcrete", X_STREET, X_FOOT, z0 - 1.5, z1 + 1.5, Y_FOOT - 0.8, Y_FOOT)
    for (a, b, top) in steps:
        block("MemorialStairs_PConcrete", "PConcrete", a, b + 0.02, z0, z1, top - 0.8, top)
    for (a, b, top) in landings:
        block("MemorialStairs_PConcrete", "PConcrete", a, b, z0, z1, top - 0.8, top)
    block("MemorialStairs_PConcrete", "PConcrete", X_TOP, X_RING, z0, z1, y_top - 0.8, y_top)
    # the parapets: concrete, 0.4 m thick, 0.9 m over the steps, sloped along the flights, level along the landings
    walls = []
    for f in range(FLIGHTS):
        a = steps[f * per][0]
        b = steps[(f + 1) * per - 1][1]
        walls.append((a, b, steps[f * per][2] - rise, steps[(f + 1) * per - 1][2]))
        if f < FLIGHTS - 1:
            la, lb, ly = landings[f]
            walls.append((la, lb, ly, ly))
    for side in (z0 - 0.4, z1):
        for (a, b, ya, yb) in walls:
            za, zb = side, side + 0.4
            top_a, top_b = ya + 0.9, yb + 0.9
            bot_a, bot_b = ya - 1.2, yb - 1.2
            # top (sloped), outer and inner faces, ends
            quad("MemorialStairs_ConcreteSM", "ConcreteSM", [(a, top_a, za), (b, top_b, za), (b, top_b, zb), (a, top_a, zb)],
                 (-(top_b - top_a), b - a, 0))
            for zz, nz in ((za, -1), (zb, 1)):
                quad("MemorialStairs_ConcreteSM", "ConcreteSM", [(a, bot_a, zz), (b, bot_b, zz), (b, top_b, zz), (a, top_a, zz)],
                     (0, 0, nz))
            quad("MemorialStairs_ConcreteSM", "ConcreteSM", [(a, bot_a, za), (a, top_a, za), (a, top_a, zb), (a, bot_a, zb)],
                 (-1, 0, 0))
            quad("MemorialStairs_ConcreteSM", "ConcreteSM", [(b, bot_b, za), (b, top_b, za), (b, top_b, zb), (b, bot_b, zb)],
                 (1, 0, 0))

    while lines and lines[-1] == "":
        lines.pop()
    for v in vs:
        out.append("v %.3f %.3f %.3f" % v)
    for t in ts:
        out.append("vt %.4f %.4f" % tuple(t))
    for nn in ns:
        out.append("vn %.4f %.4f %.4f" % nn)
    for (obj, mat), fs in faces.items():   # relative indices (see mountain_road.py)
        out += ["o " + obj, "usemtl " + mat]
        for f in fs:
            out.append("f " + " ".join("%d/%d/%d" % (i - len(vs), i - len(ts), i - len(ns)) for i in f))
    open(M("terrain", "terrain.obj"), "w", encoding="utf-8").write("\n".join(lines + out) + "\n")

    # lamps on the landings (both sides), at the foot and at the top
    props = remove_block(open(M("city", "props.txt")).read().split("\n"), PROPS_MARK)
    while props and props[-1] == "":
        props.pop()
    props.append(PROPS_MARK)
    spots = [(X_FOOT - 1.0, Y_FOOT)] + [((a + b) / 2, yy) for (a, b, yy) in landings] + [(X_TOP + 2.0, y_top)]
    for (x, yy) in spots:
        for zz, yaw in ((z0 - 0.2, 90.0), (z1 + 0.2, -90.0)):
            props.append("lamp %.2f %.2f %.2f %.1f" % (x, yy + 0.9, zz, yaw))
    open(M("city", "props.txt"), "w").write("\n".join(props) + "\n")
    clear_trees([[(X_STREET - 2, Z), (X_RING, Z)]], WIDTH / 2 + 4.0)
    print("wrote the stairs")


if __name__ == "__main__":
    main()
