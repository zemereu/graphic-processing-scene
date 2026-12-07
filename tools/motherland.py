"""The Motherland's mound: a plinth under the statue and the stairs from the ground to the first terrace.

usage: python tools/motherland.py      (from the project folder; needs numpy)

The statue (a scan) stands on a slab that is not level and is square, larger than the round top terrace: its corners
hung in the air. A plinth of dark concrete under it (from the second terrace up to just under the top of the slab)
carries it. The stairs of the mound started on the first terrace, 4 m above the ground: a flight from the ground up to
it. Both are added to motherland.obj and motherland_lod.obj (objects Plinth_* / GroundStairs_*, made again at every
run).
"""
import os

import numpy as np

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
FILES = [os.path.join(ROOT, "models", "motherland", f) for f in ("motherland.obj", "motherland_lod.obj")]
MARK = "# --- tools/motherland.py: the plinth under the statue, the stairs from the ground ---"


def boxes():
    """(object, material, (x0, y0, z0), (x1, y1, z1))"""
    out = [("Plinth_ConcreteDark", "ConcreteDark", (-17.6, 8.0, -17.9), (15.8, 16.95, 14.4))]
    # a cornice round the top of the plinth
    out.append(("Plinth_Concrete", "Concrete", (-17.9, 16.6, -18.2), (16.1, 16.95, 14.7)))
    # the flight from the ground (y = 0, at z = 47.5) to the first terrace (y = 4, at z = 40): 15 steps
    n, z0, z1, h = 15, 40.0, 47.5, 4.0
    for k in range(n):
        za = z1 - (k + 1) * (z1 - z0) / n
        out.append(("GroundStairs_ConcreteDark", "ConcreteDark", (-4.0, -0.5, za), (4.0, (k + 1) * h / n, z1 - k * (z1 - z0) / n)))
    # the walls on both sides of the flight
    for x0, x1 in ((-4.6, -4.0), (4.0, 4.6)):
        for k in range(n):
            za = z1 - (k + 1) * (z1 - z0) / n
            out.append(("GroundStairs_Concrete", "Concrete", (x0, -0.5, za), (x1, (k + 1) * h / n + 0.5, z1 - k * (z1 - z0) / n)))
    return out


def write(path):
    lines = open(path, encoding="utf-8", errors="ignore").read().split("\n")
    if MARK in lines:
        lines = lines[:lines.index(MARK)]
    while lines and lines[-1] == "":
        lines.pop()
    nv = sum(1 for l in lines if l.startswith("v "))
    nt = sum(1 for l in lines if l.startswith("vt "))
    nn = sum(1 for l in lines if l.startswith("vn "))
    out = [MARK]
    faces = {}
    vs, ts = [], []
    normals = [(0, 0, -1), (0, 0, 1), (-1, 0, 0), (1, 0, 0), (0, -1, 0), (0, 1, 0)]
    for (obj, mat, a, b) in boxes():
        (x0, y0, z0), (x1, y1, z1) = a, b
        quads = [  # (corners counter-clockwise from outside, normal index, the two axes of the texture)
            ([(x1, y0, z0), (x0, y0, z0), (x0, y1, z0), (x1, y1, z0)], 0),
            ([(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)], 1),
            ([(x0, y0, z0), (x0, y0, z1), (x0, y1, z1), (x0, y1, z0)], 2),
            ([(x1, y0, z1), (x1, y0, z0), (x1, y1, z0), (x1, y1, z1)], 3),
            ([(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)], 4),
            ([(x0, y1, z1), (x1, y1, z1), (x1, y1, z0), (x0, y1, z0)], 5),
        ]
        for corners, ni in quads:
            idx = []
            for (x, y, z) in corners:
                vs.append((x, y, z))
                n = normals[ni]
                # the texture in world units / 4 m, on the plane of the face
                u, v = (z, y) if n[0] else ((x, z) if n[1] else (x, y))
                ts.append((u / 4.0, v / 4.0))
                idx.append((nv + len(vs), nt + len(ts), nn + ni + 1))
            faces.setdefault((obj, mat), []).append(idx)
    for v in vs:
        out.append("v %.3f %.3f %.3f" % v)
    for t in ts:
        out.append("vt %.4f %.4f" % t)
    for n in normals:
        out.append("vn %d %d %d" % n)
    for (obj, mat), fs in faces.items():
        out.append("o %s" % obj)
        out.append("usemtl %s" % mat)
        for idx in fs:
            out.append("f " + " ".join("%d/%d/%d" % c for c in idx))
    open(path, "w", encoding="utf-8").write("\n".join(lines + out) + "\n")
    print("wrote", os.path.relpath(path, ROOT))


if __name__ == "__main__":
    for f in FILES:
        write(f)
