"""The pedestrians: their body parts (moved by the program as they walk) and the ways they walk along.

usage: python tools/pedestrians.py      (from the project folder; needs numpy, Pillow; tools/paths.py next to it)

  - models/pedestrians/body_<kind>.obj (the torso in its clothes, the neck, the head, the hair or the headwear: six
    kinds of people), thigh.obj, shin.obj (with the shoe), arm.obj (with the hand): a person 1.75 m tall facing +x
    (like the vehicles), y up, smooth; a thigh hangs from the hip, a shin from the knee, an arm from the shoulder (each
    at its origin), so the program swings them by turning them around z; the clothes ("...Paint" materials) get their
    color per person (uniform paintColor)
  - models/pedestrians/walks.txt: the ways: the middle of the sidewalks along the traffic lanes (the right-hand side
    of each lane) and the footpaths of tools/paths.py (models/city/entrances.txt), each as a polyline on the ground;
    a person walks one of them to its end and back
"""
import math
import os

import numpy as np
from PIL import Image

from paths import M, PAVE, ROAD, NX, NZ, Raster, cell, read_obj

OUT = M("pedestrians")
TOWN = (-450.0, 650.0, -400.0, 880.0)   # x0 x1 z0 z1: the walks only in the town


class Mesh:
    """a smooth mesh: one normal per vertex; F: (material, [v0, v1, v2])"""
    def __init__(self):
        self.V, self.N, self.F = [], [], []

    def vert(self, p, n):
        n = np.asarray(n, float)
        ln = np.linalg.norm(n)
        self.V.append(np.asarray(p, float))
        self.N.append(n / ln if ln > 1e-9 else np.array([0.0, 1.0, 0.0]))
        return len(self.V) - 1

    def face(self, mat, a, b, c, outward=None):
        """outward: a point the face looks away from (its winding is fixed so)"""
        if outward is not None:
            P = [self.V[a], self.V[b], self.V[c]]
            n = np.cross(P[1] - P[0], P[2] - P[0])
            if np.dot(n, np.mean(P, axis=0) - np.asarray(outward)) < 0:
                b, c = c, b
        self.F.append((mat, [a, b, c]))

    def add(self, other):
        off = len(self.V)
        self.V += other.V
        self.N += other.N
        self.F += [(m, [v + off for v in f]) for m, f in other.F]

    def write(self, name, mats):
        used = sorted({m for m, f in self.F})
        with open(os.path.join(OUT, name + ".obj"), "w") as f:
            f.write("# tools/pedestrians.py\nmtllib %s.mtl\n" % name)
            for v in self.V:
                f.write("v %.4f %.4f %.4f\n" % tuple(v))
            f.write("vt 0.5 0.5\n")
            for n in self.N:
                f.write("vn %.4f %.4f %.4f\n" % tuple(n))
            for mat in used:
                f.write("o %s_%s\nusemtl %s\n" % (name, mat, mat))
                for (m, fc) in self.F:
                    if m == mat:
                        f.write("f " + " ".join("%d/1/%d" % (v + 1, v + 1) for v in fc) + "\n")
        with open(os.path.join(OUT, name + ".mtl"), "w") as f:
            for mat in used:
                # a dark specular map: cloth and skin are matte (without one the shader takes whatever was bound)
                f.write("newmtl %s\nKa 1 1 1\nKd 1 1 1\nKs 0.05 0.05 0.05\nNs 8\nmap_Kd %s\nmap_Ks spec.png\n\n"
                        % (mat, mats[mat]))


SEG = 14   # around a limb / the torso


def loft(mesh, mat, rings, axis_pts=None, cap_top=True, cap_bottom=True):
    """a tube through elliptic rings (y, x, z, rx, rz): its middle at (x, y, z), radii rx (front-back) and rz (sides);
    the normals smooth (from the ellipse and the slope between the rings); the ends closed by a point"""
    idx = []
    for k, (y, cx, cz, rx, rz) in enumerate(rings):
        # the slope of the surface here: radius change along the axis
        ka, kb = max(k - 1, 0), min(k + 1, len(rings) - 1)
        dy = rings[kb][0] - rings[ka][0]
        drx = (rings[kb][3] - rings[ka][3]) / (dy if abs(dy) > 1e-6 else 1e-6)
        drz = (rings[kb][4] - rings[ka][4]) / (dy if abs(dy) > 1e-6 else 1e-6)
        row = []
        for i in range(SEG):
            t = 2 * math.pi * i / SEG
            c, s_ = math.cos(t), math.sin(t)
            p = (cx + rx * c, y, cz + rz * s_)
            # a surface of revolution r(y): its normal (cos, -dr/dy, sin), the ellipse taken into account
            rm = (rx + rz) / 2
            n = (c * rm / max(rx, 1e-4), -(drx * c * c + drz * s_ * s_), s_ * rm / max(rz, 1e-4))
            row.append(mesh.vert(p, n))
        idx.append(row)
    centre = np.mean([[r[1], r[0], r[2]] for r in rings], axis=0)
    for k in range(len(rings) - 1):
        for i in range(SEG):
            a, b = idx[k][i], idx[k][(i + 1) % SEG]
            c, d = idx[k + 1][(i + 1) % SEG], idx[k + 1][i]
            mid = np.array([rings[k][1], (rings[k][0] + rings[k + 1][0]) / 2, rings[k][2]])
            mesh.face(mat, a, b, c, mid)
            mesh.face(mat, a, c, d, mid)
    for end, sign in ((0, -1), (len(rings) - 1, 1)):
        if (end == 0 and not cap_bottom) or (end > 0 and not cap_top):
            continue
        y, cx, cz, rx, rz = rings[end]
        tip = mesh.vert((cx, y + sign * 0.35 * min(rx, rz), cz), (0, sign, 0))
        inside = (cx, y - sign * 0.05, cz)
        for i in range(SEG):
            mesh.face(mat, idx[end][i], idx[end][(i + 1) % SEG], tip, inside)


def ellipsoid(mesh, mat, c, r, keep=None, n=16, m=10):
    """an ellipsoid (radii r: x, y, z); keep(dx, dy, dz) on the unit sphere: which faces stay (all three corners)"""
    pts = {}
    def p(i, j):
        if (i % n, j) not in pts:
            th, ph = math.pi * j / m, 2 * math.pi * i / n
            u = (math.sin(th) * math.cos(ph), math.cos(th), math.sin(th) * math.sin(ph))
            pos = (c[0] + r[0] * u[0], c[1] + r[1] * u[1], c[2] + r[2] * u[2])
            pts[(i % n, j)] = (mesh.vert(pos, (u[0] / r[0], u[1] / r[1], u[2] / r[2])), u)
        return pts[(i % n, j)]
    for j in range(m):
        for i in range(n):
            q = [p(i, j), p(i + 1, j), p(i + 1, j + 1), p(i, j + 1)]
            if keep and not all(keep(*u) for _, u in q):
                continue
            a, b, cc, d = (v for v, _ in q)
            mesh.face(mat, a, b, cc, c)
            mesh.face(mat, a, cc, d, c)


def box(mesh, mat, x0, x1, y0, y1, z0, z1):
    c = ((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2)
    corners = lambda: None
    for axis in range(3):
        for side in (0, 1):
            lo, hi = (x0, y0, z0), (x1, y1, z1)
            n = [0, 0, 0]
            n[axis] = 1 if side else -1
            o = [i for i in range(3) if i != axis]
            quad = []
            for (u, v) in ((0, 0), (1, 0), (1, 1), (0, 1)):
                q = [0, 0, 0]
                q[axis] = (hi if side else lo)[axis]
                q[o[0]] = (lo, hi)[u][o[0]]
                q[o[1]] = (lo, hi)[v][o[1]]
                quad.append(mesh.vert(q, n))
            mesh.face(mat, quad[0], quad[1], quad[2], c)
            mesh.face(mat, quad[0], quad[2], quad[3], c)


# the joints (the program moves the limbs around them: Scene.cpp, pedestrianPose)
HIP_Y, HIP_Z = 0.92, 0.095
KNEE = 0.44               # from the hip down
SHOULDER_Y, SHOULDER_Z = 1.42, 0.2

# the kinds of people: (name, hair / headwear, clothes on the torso: how far down, how wide at the bottom)
KINDS = [
    ("man", "short_dark", 0.80, 0.0),        # a jacket
    ("man_old", "short_grey", 0.60, 0.03),   # an overcoat
    ("man_cap", "cap", 0.80, 0.0),           # a jacket and a flat cap
    ("woman", "long_brown", 0.50, 0.07),     # a dress
    ("woman_bun", "bun_blond", 0.55, 0.05),  # a coat
    ("babushka", "scarf", 0.48, 0.07),       # an overcoat and a headscarf
]
COLORS = {"skin.png": (210, 165, 135), "white.png": (255, 255, 255), "shoes.png": (32, 28, 26),
          "hair_dark.png": (45, 32, 24), "hair_grey.png": (150, 146, 140), "hair_brown.png": (92, 58, 34),
          "hair_blond.png": (196, 164, 108), "cap.png": (58, 56, 54), "scarf.png": (150, 40, 40),
          "eyes.png": (25, 22, 20), "lips.png": (170, 95, 85), "spec.png": (18, 18, 18)}


def head(mesh, style):
    hc = (0.012, 1.655, 0.0)
    hr = (0.098, 0.118, 0.082)
    ellipsoid(mesh, "Skin", hc, hr)
    for s in (-1, 1):   # the eyes, the ears
        ellipsoid(mesh, "Eyes", (hc[0] + 0.083, 1.675, s * 0.031), (0.012, 0.009, 0.012), n=8, m=5)
        ellipsoid(mesh, "Skin", (hc[0] - 0.005, 1.66, s * 0.082), (0.02, 0.03, 0.012), n=8, m=5)
    ellipsoid(mesh, "Skin", (hc[0] + 0.1, 1.645, 0.0), (0.022, 0.03, 0.014), n=8, m=5)        # the nose
    ellipsoid(mesh, "Lips", (hc[0] + 0.088, 1.6, 0.0), (0.012, 0.007, 0.026), n=8, m=5)
    big = (hr[0] + 0.012, hr[1] + 0.01, hr[2] + 0.012)
    hairc = (hc[0] - 0.006, hc[1] + 0.006, 0.0)
    if style in ("short_dark", "short_grey"):
        mat = "HairDark" if style == "short_dark" else "HairGrey"
        ellipsoid(mesh, mat, hairc, big, keep=lambda x, y, z: y > 0.2 + 0.5 * x - 0.15 * (1 - abs(z)))
    elif style == "cap":
        ellipsoid(mesh, "HairDark", hairc, big, keep=lambda x, y, z: y > 0.1 + 0.6 * x)
        ellipsoid(mesh, "Cap", (hc[0] - 0.005, hc[1] + 0.05, 0.0), (big[0] + 0.012, 0.085, big[2] + 0.012),
                  keep=lambda x, y, z: y > 0.0)
        ellipsoid(mesh, "Cap", (hc[0] + 0.09, hc[1] + 0.055, 0.0), (0.07, 0.008, 0.075), n=12, m=4)   # the peak
    elif style == "long_brown":
        ellipsoid(mesh, "HairBrown", hairc, big, keep=lambda x, y, z: y > 0.05 + 0.75 * x)
        # down the back to the shoulders
        loft(mesh, "HairBrown", [(1.40, -0.035, 0.0, 0.07, 0.1), (1.50, -0.04, 0.0, 0.085, 0.105),
                                 (1.62, -0.035, 0.0, 0.09, 0.095), (1.70, -0.02, 0.0, 0.07, 0.07)])
    elif style == "bun_blond":
        ellipsoid(mesh, "HairBlond", hairc, big, keep=lambda x, y, z: y > 0.1 + 0.6 * x)
        ellipsoid(mesh, "HairBlond", (hc[0] - 0.1, 1.71, 0.0), (0.045, 0.045, 0.05))
    elif style == "scarf":
        # the headscarf: round the head, open at the face, down to the chin; its knot under the chin
        ellipsoid(mesh, "Scarf", (hc[0] - 0.004, hc[1] + 0.003, 0.0), (big[0] + 0.004, big[1] + 0.006, big[2] + 0.01),
                  keep=lambda x, y, z: x < 0.35 or y > 0.55)
        loft(mesh, "Scarf", [(1.47, -0.02, 0.0, 0.1, 0.12), (1.53, -0.01, 0.0, 0.1, 0.1), (1.6, 0.0, 0.0, 0.09, 0.09)],
             cap_top=False)


def torso(mesh, kind):
    name, style, hem, flare = kind
    woman = name.startswith(("woman", "babushka"))
    # the rings from the bottom of the clothes up to the shoulders (y, x, z, rx, rz)
    shoulders = 0.19 if woman else 0.205
    rings = []
    if hem < 0.78:   # a dress / a long coat: wider down to the hem
        for y in np.linspace(hem, 0.86, 4):
            t = (0.86 - y) / max(0.86 - hem, 1e-6)
            rings.append((y, -0.005, 0.0, 0.125 + flare * t, 0.175 + flare * 1.2 * t))
    else:
        rings.append((hem, 0.0, 0.0, 0.12, 0.17))
    rings += [(0.93, 0.0, 0.0, 0.125, 0.175), (1.04, 0.005, 0.0, 0.11 if not woman else 0.1, 0.155 if not woman else 0.14),
              (1.18, 0.01, 0.0, 0.125 if not woman else 0.13, 0.17 if not woman else 0.16),
              (1.31, 0.005, 0.0, 0.12, 0.185 if not woman else 0.17), (1.39, 0.0, 0.0, 0.098, shoulders - 0.01),
              (1.45, -0.005, 0.0, 0.075, 0.14), (1.49, -0.005, 0.0, 0.055, 0.07)]
    loft(mesh, "CoatPaint", rings)
    loft(mesh, "Skin", [(1.46, 0.0, 0.0, 0.046, 0.048), (1.58, 0.005, 0.0, 0.045, 0.046)])   # the neck
    if not woman:   # a collar
        loft(mesh, "CoatPaint", [(1.45, 0.0, 0.0, 0.07, 0.075), (1.52, -0.01, 0.0, 0.065, 0.068)], cap_top=False,
             cap_bottom=False)


def write_models():
    os.makedirs(OUT, exist_ok=True)
    for name, color in COLORS.items():
        Image.new("RGB", (4, 4), color).save(os.path.join(OUT, name))
    for old in ("hair.png",):
        if os.path.exists(os.path.join(OUT, old)):
            os.remove(os.path.join(OUT, old))
    mats = {"CoatPaint": "white.png", "TrousersPaint": "white.png", "SleevePaint": "white.png", "Skin": "skin.png",
            "Shoes": "shoes.png", "HairDark": "hair_dark.png", "HairGrey": "hair_grey.png",
            "HairBrown": "hair_brown.png", "HairBlond": "hair_blond.png", "Cap": "cap.png", "Scarf": "scarf.png",
            "Eyes": "eyes.png", "Lips": "lips.png"}
    for kind in KINDS:
        body = Mesh()
        torso(body, kind)
        head(body, kind[1])
        body.write("body_" + kind[0], mats)
    # the thigh: from the hip (the origin) down to the knee
    thigh = Mesh()
    loft(thigh, "TrousersPaint", [(0.05, 0.0, 0.0, 0.095, 0.09), (-0.04, 0.005, 0.0, 0.095, 0.088),
                                  (-0.22, 0.01, 0.0, 0.08, 0.075), (-0.40, 0.005, 0.0, 0.064, 0.06),
                                  (-KNEE - 0.02, 0.0, 0.0, 0.06, 0.058)])
    thigh.write("thigh", mats)
    # the shin and the shoe: from the knee (the origin) down; the sole at -(0.92 - KNEE)
    shin = Mesh()
    foot = -(HIP_Y - KNEE)
    loft(shin, "TrousersPaint", [(0.03, 0.0, 0.0, 0.06, 0.058), (-0.1, -0.01, 0.0, 0.066, 0.06),
                                 (-0.26, -0.005, 0.0, 0.054, 0.05), (foot + 0.08, 0.0, 0.0, 0.047, 0.045),
                                 (foot + 0.05, 0.0, 0.0, 0.045, 0.043)])
    ellipsoid(shin, "Shoes", (0.045, foot + 0.04, 0.0), (0.135, 0.05, 0.052), keep=lambda x, y, z: y > -0.82)
    shin.write("shin", mats)
    # the arm: from the shoulder (the origin) down, the forearm a little forward, the hand
    arm = Mesh()
    elbow = -0.29
    fwd = math.tan(math.radians(12))
    loft(arm, "SleevePaint", [(0.05, 0.0, 0.0, 0.05, 0.05), (0.02, 0.0, 0.0, 0.064, 0.062), (-0.04, 0.0, 0.0, 0.063, 0.06),
                              (-0.18, 0.0, 0.0, 0.054, 0.05), (elbow, 0.0, 0.0, 0.048, 0.046),
                              (elbow - 0.13, 0.13 * fwd, 0.0, 0.045, 0.042), (elbow - 0.24, 0.24 * fwd, 0.0, 0.038, 0.035)])
    hy = elbow - 0.31
    ellipsoid(arm, "Skin", (0.26 * fwd + 0.008, hy, 0.0), (0.038, 0.07, 0.026))
    arm.write("arm", mats)
    for old in ("body.obj", "body.mtl", "leg.obj", "leg.mtl"):
        if os.path.exists(os.path.join(OUT, old)):
            os.remove(os.path.join(OUT, old))


def write_walks():
    tV, tF = read_obj(M("terrain", "terrain.obj"))
    road, pave = Raster(), Raster()
    height = Raster("F", -100.0)
    rows = []
    for (o, m, idx) in tF:
        for k in range(1, len(idx) - 1):
            P = tV[[idx[0], idx[k], idx[k + 1]]]
            if P[:, 0].max() < TOWN[0] or P[:, 0].min() > TOWN[1] or P[:, 2].max() < TOWN[2] or P[:, 2].min() > TOWN[3]:
                continue
            if m in ROAD or o.startswith("Parking_GAsphalt"):
                road.tri(P, 1)
            elif m in PAVE:
                pave.tri(P, 1)
            rows.append((P[:, 1].max(), P))
    rows.sort(key=lambda r: r[0])
    for y, P in rows:
        height.tri(P, float(P[:, 1].mean()))
    road, pave, height = road.array().astype(bool), pave.array().astype(bool), height.array()
    def get(grid, x, z):
        i, j = cell(x, z)
        return grid[i, j] if 0 <= i < NZ and 0 <= j < NX else 0
    walks = []
    # the sidewalks: along every lane, on its right, the middle of the first pavement past the road
    lanes = []
    for line in open(M("city", "traffic.txt")):
        p = line.split()
        if p and p[0] == "lane" and int(p[2]) < 0:
            n = int(p[4])
            lanes.append(np.array([float(a) for a in p[5:5 + 3 * n]]).reshape(-1, 3))
    for P in lanes:
        cur = []
        d_all = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=1))])
        for s in np.arange(0.0, d_all[-1], 3.0):
            k = int(np.clip(np.searchsorted(d_all, s) - 1, 0, len(P) - 2))
            t = (s - d_all[k]) / max(d_all[k + 1] - d_all[k], 1e-6)
            q = P[k] + (P[k + 1] - P[k]) * t
            d = (P[k + 1] - P[k])[[0, 2]]
            d /= max(np.linalg.norm(d), 1e-9)
            right = np.array([-d[1], d[0]])
            x, z = q[0], q[2]
            if not (TOWN[0] < x < TOWN[1] and TOWN[2] < z < TOWN[3]):
                found = None
            else:
                found = None
                t0 = None
                left_road = False
                for k2 in range(2, 40):
                    a = np.array([x, z]) + right * k2 * 0.5
                    if get(road, *a):
                        left_road = True
                    elif get(pave, *a) and left_road:
                        if t0 is None:
                            t0 = k2 * 0.5
                    elif t0 is not None:
                        found = (t0 + k2 * 0.5) / 2
                        break
                    elif left_road and k2 * 0.5 > 6.0:
                        break
            if found is None or found > 18.0:
                if len(cur) >= 8:
                    walks.append(cur)
                cur = []
                continue
            a = np.array([x, z]) + right * found
            cur.append((a[0], get(height, *a) + 0.02, a[1]))
        if len(cur) >= 8:
            walks.append(cur)
    n_side = len(walks)
    # the footpaths
    for line in open(M("city", "entrances.txt")):
        p = line.split()
        if p and p[0] == "path":
            c = [float(a) for a in p[3:]]
            pts = [(c[k], c[k + 1]) for k in range(0, len(c), 2)]
            dense = []
            for (ax, az), (bx, bz) in zip(pts[:-1], pts[1:]):
                L = math.hypot(bx - ax, bz - az)
                for k in range(int(L / 2.0) + 1):
                    t = k / max(int(L / 2.0), 1)
                    x, z = ax + (bx - ax) * t, az + (bz - az) * t
                    if not dense or math.hypot(x - dense[-1][0], z - dense[-1][2]) > 0.5:
                        dense.append((x, get(height, x, z) + 0.02, z))
            if len(dense) >= 4 and sum(math.hypot(b[0] - a[0], b[2] - a[2]) for a, b in zip(dense[:-1], dense[1:])) > 12:
                walks.append(dense)
    with open(os.path.join(OUT, "walks.txt"), "w") as f:
        f.write("# tools/pedestrians.py: walk <n> <x y z> ...: the middle of a sidewalk or a footpath\n")
        for w in walks:
            f.write("walk %d " % len(w) + " ".join("%.2f %.2f %.2f" % p for p in w) + "\n")
    print("%d walks (%d sidewalks, %d footpaths)" % (len(walks), n_side, len(walks) - n_side))


if __name__ == "__main__":
    write_models()
    write_walks()
