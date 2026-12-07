"""Leafy trees for the yards and the streets (the 3D trees of the scene were all conifers): a linden, a birch, a poplar.

usage: python tools/leafy_trees.py       (from the project folder; needs numpy, Pillow)

Each: a tapering trunk and a few boughs (Bark), the crown made of branch cards (Branches.png, the texture of the
conifers: a leafy branch, transparent around it) spread over an ellipsoid, each card turned outwards and tilted at
random, drawn from both sides. Origin at the foot of the trunk, y up (like the other trees: models/trees/tree_<name>.obj,
listed in Scene.cpp TREE_SPECIES; placed by models/trees/trees_near.txt).
  - linden: a broad round crown (the yards, the parks)
  - birch: a slim one, white bark, the crown higher and narrower
  - poplar: a tall column (the rows along the streets)
"""
import math
import os
import random

import numpy as np
from PIL import Image, ImageDraw

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
OUT = os.path.join(ROOT, "models", "trees")


class Mesh:
    def __init__(self):
        self.V, self.T, self.N, self.F = [], [], [], []

    def quad(self, mat, p, uv, n):
        base = len(self.V)
        self.V += [tuple(q) for q in p]
        self.T += list(uv)
        self.N += [tuple(n)] * 4
        self.F.append((mat, [base, base + 1, base + 2]))
        self.F.append((mat, [base, base + 2, base + 3]))

    def tube(self, mat, a, b, ra, rb, seg=8, uv_scale=1.0):
        a, b = np.asarray(a, float), np.asarray(b, float)
        d = b - a
        L = np.linalg.norm(d)
        d /= L
        s = np.cross(d, [0.0, 0.0, 1.0]) if abs(d[2]) < 0.9 else np.cross(d, [1.0, 0.0, 0.0])
        s /= np.linalg.norm(s)
        u = np.cross(d, s)
        for i in range(seg):
            t0, t1 = 2 * math.pi * i / seg, 2 * math.pi * (i + 1) / seg
            n0 = s * math.cos(t0) + u * math.sin(t0)
            n1 = s * math.cos(t1) + u * math.sin(t1)
            p = [a + n0 * ra, a + n1 * ra, b + n1 * rb, b + n0 * rb]
            uv = [(i / seg, 0), ((i + 1) / seg, 0), ((i + 1) / seg, L / uv_scale), (i / seg, L / uv_scale)]
            base = len(self.V)
            self.V += [tuple(q) for q in p]
            self.T += uv
            self.N += [tuple(n0), tuple(n1), tuple(n1), tuple(n0)]
            self.F.append((mat, [base, base + 1, base + 2]))
            self.F.append((mat, [base, base + 2, base + 3]))

    def card(self, mat, center, out, size, rng):
        """a branch card at center, facing `out` (both sides), its own up a little towards the outside"""
        out = np.asarray(out, float)
        out /= np.linalg.norm(out)
        up = np.array([0.0, 1.0, 0.0]) + out * rng.uniform(0.2, 0.9)
        up -= out * np.dot(up, out)
        up /= np.linalg.norm(up)
        right = np.cross(up, out)
        # turned a little around its normal and tilted
        ang = rng.uniform(-0.6, 0.6)
        right, up = right * math.cos(ang) + up * math.sin(ang), up * math.cos(ang) - right * math.sin(ang)
        c = np.asarray(center, float) - up * size * 0.35   # the branch's base (the bottom of the texture) inwards
        h = size / 2
        p = [c - right * h - up * h, c + right * h - up * h, c + right * h + up * h, c - right * h + up * h]
        uv = [(0, 0), (1, 0), (1, 1), (0, 1)]
        self.quad(mat, p, uv, out)
        self.quad(mat, p[::-1], uv[::-1], -out * 0.3 + np.array([0, 0.7, 0]))   # the back: lit more from above

    def write(self, name, mats):
        with open(os.path.join(OUT, "tree_%s.obj" % name), "w") as f:
            f.write("# tools/leafy_trees.py\nmtllib tree_%s.mtl\n" % name)
            for v in self.V:
                f.write("v %.4f %.4f %.4f\n" % v)
            for t in self.T:
                f.write("vt %.4f %.4f\n" % t)
            for n in self.N:
                nn = np.asarray(n) / (np.linalg.norm(n) + 1e-9)
                f.write("vn %.4f %.4f %.4f\n" % tuple(nn))
            for mat in sorted({m for m, _ in self.F}):
                f.write("o %s_%s\nusemtl %s\n" % (name.capitalize(), mat, mat))
                for m, fc in self.F:
                    if m == mat:
                        f.write("f " + " ".join("%d/%d/%d" % (v + 1, v + 1, v + 1) for v in fc) + "\n")
        with open(os.path.join(OUT, "tree_%s.mtl" % name), "w") as f:
            for mat, (tex, spec) in mats.items():
                f.write("newmtl %s\nNs 20\nKa 1 1 1\nKd 1 1 1\nKs 0.3 0.3 0.3\nillum 2\nmap_Kd %s\nmap_Ks %s\n\n"
                        % (mat, tex, spec))


def birch_bark():
    rng = random.Random(3)
    im = Image.new("RGB", (256, 512), (226, 224, 214))
    d = ImageDraw.Draw(im)
    for _ in range(3000):
        x, y = rng.uniform(0, 256), rng.uniform(0, 512)
        g = rng.randint(-14, 8)
        d.point((x, y), fill=(222 + g, 220 + g, 210 + g))
    for _ in range(70):   # the black dashes across the trunk
        x, y, w = rng.uniform(0, 256), rng.uniform(0, 512), rng.uniform(12, 60)
        h = rng.uniform(2, 6)
        d.ellipse((x - w / 2, y - h / 2, x + w / 2, y + h / 2), fill=(35, 32, 30))
    im.save(os.path.join(OUT, "birch_bark.jpg"), quality=90)


def crown(m, rng, center, radii, cards, size):
    for _ in range(cards):
        # a point on (and a little inside) the ellipsoid, more on the top half
        while True:
            u = np.array([rng.gauss(0, 1), abs(rng.gauss(0, 1)) * 1.2 - 0.35, rng.gauss(0, 1)])
            u /= np.linalg.norm(u)
            if u[1] > -0.75:
                break
        k = rng.uniform(0.72, 1.0)
        p = np.asarray(center) + u * np.asarray(radii) * k
        m.card("Branches", p, u * np.array([1.0, 0.6, 1.0]), size * rng.uniform(0.8, 1.2), rng)


def boughs(m, rng, base, top, n, spread, r0, mat="Bark"):
    for i in range(n):
        a = 2 * math.pi * (i + rng.uniform(-0.2, 0.2)) / n
        start = np.array([0.0, base + rng.uniform(0, 0.8), 0.0])
        end = np.array([math.cos(a) * spread * rng.uniform(0.7, 1.0), top * rng.uniform(0.85, 1.0),
                        math.sin(a) * spread * rng.uniform(0.7, 1.0)])
        mid = (start + end) / 2 + np.array([0, 0.4, 0])
        m.tube(mat, start, mid, r0, r0 * 0.7, 6)
        m.tube(mat, mid, end, r0 * 0.7, r0 * 0.25, 6)


def main():
    birch_bark()
    bark = ("bark.jpg", "spec_007.png")
    leaves = ("Branches.png", "spec_011.png")
    # the linden: 9 m, a broad round crown
    rng = random.Random(11)
    m = Mesh()
    m.tube("Bark", (0, -0.2, 0), (0, 3.2, 0), 0.24, 0.17, 10, 2.0)
    m.tube("Bark", (0, 3.2, 0), (0.1, 7.5, 0.05), 0.17, 0.06, 8, 2.0)
    boughs(m, rng, 2.6, 7.2, 6, 2.6, 0.1)
    crown(m, rng, (0, 6.3, 0), (3.4, 2.9, 3.4), 70, 2.7)
    m.write("linden", {"Bark": bark, "Branches": leaves})
    # the birch: 11 m, slim, white
    rng = random.Random(12)
    m = Mesh()
    m.tube("BirchBark", (0, -0.2, 0), (0.05, 5.0, 0), 0.15, 0.1, 8, 2.0)
    m.tube("BirchBark", (0.05, 5.0, 0), (0.0, 10.5, 0.1), 0.1, 0.03, 8, 2.0)
    boughs(m, rng, 4.0, 9.5, 5, 1.5, 0.06, "BirchBark")
    crown(m, rng, (0, 7.6, 0), (2.0, 3.3, 2.0), 52, 2.1)
    m.write("birch", {"BirchBark": ("birch_bark.jpg", "spec_007.png"), "Branches": leaves})
    # the poplar: 16 m, a column
    rng = random.Random(13)
    m = Mesh()
    m.tube("Bark", (0, -0.2, 0), (0, 4.0, 0), 0.28, 0.2, 10, 2.0)
    m.tube("Bark", (0, 4.0, 0), (0.05, 15.0, 0), 0.2, 0.05, 8, 2.0)
    boughs(m, rng, 3.5, 13.5, 6, 1.0, 0.08)
    crown(m, rng, (0, 9.8, 0), (1.9, 5.8, 1.9), 80, 2.3)
    m.write("poplar", {"Bark": bark, "Branches": leaves})
    print("wrote tree_linden, tree_birch, tree_poplar")


if __name__ == "__main__":
    main()
