"""Footpaths: every entrance of the town's buildings linked to the sidewalks.

usage: python tools/paths.py        (from the project folder; needs numpy, Pillow, scipy and scikit-image)
       then: python tools/details.py

Reads the terrain (its sidewalks, plazas and paths), the town's buildings (models/city/city_north.obj,
city_south.obj), the props (city_props.obj), the trees and the big models of models/layout.txt, and:
  1. finds the entrances: the landings of the procedural blocks, the canopies of the panel blocks, the porches of the
     voxel blocks, the door of the 16-storey block, the end of a path at a wall (the towers), the middle of the front
     of the school and of the polyclinic; a building with none of these and no pavement next to it gets one in the
     middle of the side nearest to a sidewalk
  2. removes the old paths that lead to a side of a building with no entrance (the buildings replaced by
     tools/buildings.py have their doors elsewhere)
  3. links every entrance not yet on a sidewalk: a walk along the front when a side has several entrances, then the
     shortest way to a sidewalk / plaza / path (a 0.5 m grid) around the buildings, the props, the trees and the
     water, never across a road; the way is straightened into a few straight segments
Output: the paths in models/terrain/terrain.obj (object Walks_PConcrete, made again at every run, at the end of
the file) and models/city/entrances.txt (the entrances and the paths: details.py puts canopies over the entrances
of the procedural blocks and keeps the benches, the hedges, the bushes... off the paths).
"""
import math
import os
from collections import defaultdict

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage
from skimage.graph import MCP_Geometric

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
M = lambda *p: os.path.join(ROOT, "models", *p)
TERRAIN = M("terrain", "terrain.obj")
MARK = "# --- Walks_PConcrete: the footpaths of tools/paths.py (made again at every run) ---"

# the grid: 0.5 m, over the town
RES = 0.5
X0, Z0, X1, Z1 = -480.0, -430.0, 680.0, 900.0
NX, NZ = int((X1 - X0) / RES), int((Z1 - Z0) / RES)
WIDTH = 2.4                 # the new paths
WALK_OFFSET = 4.2           # a walk along a front: its middle, from the wall
CLEAR = WIDTH / 2 + 0.4     # how far a path keeps from walls, trees, props

ROAD = {"GAsphalt", "GRoad", "RoadPaint"}
PAVE = {"PConcrete", "PSquare", "PHex", "PPatterned", "PCobbleColor", "PCobbleGrey", "ConcreteSM", "ConcreteSMDark",
        "Concrete"}
FRONT = {"School": (0.0, 1.0), "Polyclinic": (0.0, -1.0)}    # the side with the entrance
SKIP = ("Garages", "Monument")                              # no footpath to these
# old paths drawn again here (x0, x1, z0, z1): the park around the lake and the block of Romanita (paths from the
# corners to the circle in the middle), the yard with the playground (a path from it to the nearest sidewalk)
REDO = [(-300.0, -120.0, 365.0, 560.0), (5.0, 95.0, 465.0, 525.0), (105.0, 290.0, 180.0, 385.0)]
PARK_WIDTH = 3.0
YARD_MIN = 10.0             # a square in an empty piece of grass this far (m) from anything


# ----------------------------------------------------------------------------------------------------------------
# reading
# ----------------------------------------------------------------------------------------------------------------

def read_obj(path, place=None):
    """-> V (n x 3), list of (object, material, [vertex indices]) ; place = (x, y, z, yaw degrees) applied"""
    V, F = [], []
    obj, mtl = "?", "?"
    with open(path, encoding="utf-8", errors="ignore") as f:
        for line in f:
            if line.startswith("v "):
                V.append([float(a) for a in line.split()[1:4]])
            elif line.startswith("f "):
                idx = [int(t.split("/")[0]) for t in line.split()[1:]]
                F.append((obj, mtl, [i - 1 if i > 0 else len(V) + i for i in idx]))
            elif line.startswith("o ") or line.startswith("g "):
                obj = line[2:].strip()
            elif line.startswith("usemtl"):
                mtl = line.split()[1]
    V = np.array(V, dtype=np.float64)
    if place is not None:
        x, y, z, yaw = place
        c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))   # glm::rotate around +Y
        V = np.stack([V[:, 0] * c + V[:, 2] * s + x, V[:, 1] + y, -V[:, 0] * s + V[:, 2] * c + z], axis=1)
    return V, F


def read_layout():
    places = {}
    lamps = []
    for line in open(M("layout.txt")):
        p = line.split()
        if not p or p[0].startswith("#"):
            continue
        if p[0] == "lamp":
            lamps.append((float(p[1]), float(p[3])))
        elif p[0] != "floodlight" and len(p) >= 5:
            places[p[0]] = tuple(float(a) for a in p[1:5])
    return places, lamps


def cell(x, z):
    return int((z - Z0) / RES), int((x - X0) / RES)


def world(i, j):
    return X0 + (j + 0.5) * RES, Z0 + (i + 0.5) * RES


class Raster:
    def __init__(self, mode="L", fill=0):
        self.img = Image.new(mode, (NX, NZ), fill)
        self.d = ImageDraw.Draw(self.img)

    def tri(self, P, value):
        pts = [((p[0] - X0) / RES, (p[2] - Z0) / RES) for p in P]
        self.d.polygon(pts, fill=value, outline=value)

    def disk(self, x, z, r, value):
        cx, cz = (x - X0) / RES, (z - Z0) / RES
        rr = r / RES
        self.d.ellipse((cx - rr, cz - rr, cx + rr, cz + rr), fill=value)

    def array(self):
        return np.array(self.img)


# ----------------------------------------------------------------------------------------------------------------
# the terrain's path strips (to keep or remove)
# ----------------------------------------------------------------------------------------------------------------

def path_strips(V, F):
    """the strips of Paths_PConcrete: lists of face indices (into F) connected by shared vertices, with their
    centerline (the middle of each quad)"""
    faces = [k for k, (o, m, idx) in enumerate(F) if o == "Paths_PConcrete"]
    parent = {}
    def find(a):
        while parent.setdefault(a, a) != a:
            parent[a] = parent[parent[a]]
            a = parent[a]
        return a
    for k in faces:
        idx = F[k][2]
        for v in idx[1:]:
            parent[find(v)] = find(idx[0])
    groups = defaultdict(list)
    for k in faces:
        groups[find(F[k][2][0])].append(k)
    strips = []
    for ks in groups.values():
        pts = np.array([V[F[k][2]].mean(axis=0) for k in ks])
        strips.append({"faces": ks, "pts": pts})
    return strips


# ----------------------------------------------------------------------------------------------------------------
# the buildings and their entrances
# ----------------------------------------------------------------------------------------------------------------

class Building:
    def __init__(self, name):
        self.name = name
        self.tris = []      # (material, 3 x 3)
        self.doors = []     # dict(p (x, z) on the wall, n (nx, nz), depth, kind)

    def box(self):
        P = np.concatenate([t for m, t in self.tris if m != "PConcrete"])
        return P[:, [0, 2]].min(axis=0), P[:, [0, 2]].max(axis=0)

    def nearest_side(self, p):
        (x0, z0), (x1, z1) = self.box()
        d = {(-1, 0): abs(p[0] - x0), (1, 0): abs(p[0] - x1), (0, -1): abs(p[1] - z0), (0, 1): abs(p[1] - z1)}
        return min(d, key=d.get)

    def on_wall(self, p, n):
        """p moved onto the wall of side n"""
        (x0, z0), (x1, z1) = self.box()
        x, z = p
        if n == (-1, 0): x = x0
        elif n == (1, 0): x = x1
        elif n == (0, -1): z = z0
        else: z = z1
        return (x, z)

    def side_middle(self, n):
        (x0, z0), (x1, z1) = self.box()
        return self.on_wall(((x0 + x1) / 2, (z0 + z1) / 2), n)

    def walls(self):
        """the walls at street level, seen from above: segments (x0, z0, x1, z1)"""
        if not hasattr(self, "_walls"):
            self._walls = []
            for m, t in self.tris:
                n = np.cross(t[1] - t[0], t[2] - t[0])
                ln = np.linalg.norm(n)
                if m == "PConcrete" or ln < 1e-9 or abs(n[1]) / ln > 0.2:
                    continue
                if t[:, 1].min() < 1.5 and t[:, 1].max() > 2.0:
                    xz = t[:, [0, 2]]
                    i, j = max(((0, 1), (1, 2), (0, 2)), key=lambda p_: np.sum((xz[p_[0]] - xz[p_[1]]) ** 2))
                    self._walls.append((xz[i][0], xz[i][1], xz[j][0], xz[j][1]))
        return self._walls

    def door_at(self, c, n, pts=None, kind="", default_depth=1.0):
        """the door behind a feature (landing, canopy, porch) whose middle is c (x, z), facing n: the wall it stands
        on (the first wall from c going back into the building) and how far the feature stands out of it"""
        cx, cz = c[0] + n[0] * 3.0, c[1] + n[1] * 3.0
        best = None
        for (x0, z0, x1, z1) in self.walls():
            ex, ez = x1 - x0, z1 - z0
            den = -n[0] * ez + n[1] * ex
            if abs(den) < 1e-9:
                continue
            t = ((x0 - cx) * ez - (z0 - cz) * ex) / den
            u = ((x0 - cx) * (-n[1]) - (z0 - cz) * (-n[0])) / den
            if 0 <= u <= 1 and 0 < t < 12.0 and (best is None or t < best):
                # a wall facing n (not the side of a porch, nor a post seen edge-on)
                if abs(ex * n[0] + ez * n[1]) < 0.2 * math.hypot(ex, ez) and math.hypot(ex, ez) > 0.8:
                    best = t
        p = self.on_wall(c, n) if best is None else (cx - n[0] * best, cz - n[1] * best)
        depth = default_depth
        if pts is not None and len(pts):
            depth = max(0.5, float(np.max((np.asarray(pts) - np.asarray(p)) @ np.asarray(n, float))))
        return dict(p=p, n=n, depth=depth, kind=kind)


def clusters(points, eps):
    """points (x, z) grouped: a point within eps of a group joins it"""
    groups = []
    for p in points:
        for g in groups:
            if min(math.hypot(p[0] - q[0], p[1] - q[1]) for q in g) < eps:
                g.append(p)
                break
        else:
            groups.append([p])
    # merge groups that ended up close
    merged = True
    while merged:
        merged = False
        for a in range(len(groups)):
            for b in range(a + 1, len(groups)):
                if min(math.hypot(p[0] - q[0], p[1] - q[1]) for p in groups[a] for q in groups[b]) < eps:
                    groups[a] += groups.pop(b)
                    merged = True
                    break
            if merged:
                break
    return groups


def find_doors(b):
    tris = b.tris
    up = lambda t: abs(np.cross(t[1] - t[0], t[2] - t[0])[1]) > 0.9 * np.linalg.norm(np.cross(t[1] - t[0], t[2] - t[0]))
    # landings of the procedural blocks (concrete steps in front of the doors)
    land = [t for m, t in tris if m == "PConcrete"]
    if land:
        # one landing = the triangles that share corners
        parent = {}
        def find(a):
            while parent.setdefault(a, a) != a:
                a = parent[a]
            return a
        keys = [[tuple(np.round(p, 2)) for p in t] for t in land]
        for ks in keys:
            for k in ks[1:]:
                parent[find(k)] = find(ks[0])
        groups = defaultdict(list)
        for t, ks in zip(land, keys):
            groups[find(ks[0])] += [tuple(p) for p in t[:, [0, 2]]]
        for g in groups.values():
            g = np.array(g)
            c = (g.min(axis=0) + g.max(axis=0)) / 2
            n = b.nearest_side(c)
            if float(abs(np.dot(g.max(axis=0) - g.min(axis=0), n))) < 0.5:
                continue
            d = b.door_at(c, n, g, "landing")
            # a canopy of its own over the landing (a slab at 2.3 - 3.3 m above it)?
            lo_, hi_ = g.min(axis=0) - 0.3, g.max(axis=0) + 0.3
            for m, t in tris:
                tc = t.mean(axis=0)
                if m != "PConcrete" and up(t) and 2.3 < tc[1] < 3.3 and lo_[0] < tc[0] < hi_[0] and lo_[1] < tc[2] < hi_[1]:
                    d["kind"] = "landing_canopy"
                    break
            b.doors.append(d)
        return
    mats = {m for m, t in tris}
    # the panel blocks (Pnl9*): the canopy over each entrance, at 3 m
    if any(m.startswith("Pnl9") for m in mats):
        (x0, z0), (x1, z1) = b.box()
        pts, corners = [], []
        for m, t in tris:
            c = t.mean(axis=0)
            if up(t) and 2.6 < c[1] < 3.8 and min(c[0] - x0, x1 - c[0], c[2] - z0, z1 - c[2]) < 3.0:
                pts.append((c[0], c[2]))
                corners += [tuple(q) for q in t[:, [0, 2]]]
        for g in clusters(pts, 3.0):
            c = np.mean(g, axis=0)
            n = b.nearest_side(c)
            near = [q for q in corners if math.hypot(q[0] - c[0], q[1] - c[1]) < 3.5]
            b.doors.append(b.door_at(c, n, near, "canopy"))
        return
    # the voxel blocks (Vox*): the porches (Vox1 / Vox2 faces, many in one place)
    if any(m.startswith("Vox") for m in mats):
        porch = [t for m, t in tris if m in ("Vox1", "Vox2")]
        pts = [(t.mean(axis=0)[0], t.mean(axis=0)[2]) for t in porch]
        corners = [tuple(q) for t in porch for q in t[:, [0, 2]]]
        for g in clusters(pts, 1.5):
            if len(g) < 30:
                continue
            c = np.mean(g, axis=0)
            n = b.nearest_side(c)
            near = [q for q in corners if math.hypot(q[0] - c[0], q[1] - c[1]) < 3.0]
            b.doors.append(b.door_at(c, n, near, "porch"))
        return
    # a door material (the 16-storey block)
    door = [t for m, t in tris if "damofon" in m]
    if door:
        for g in clusters([(t.mean(axis=0)[0], t.mean(axis=0)[2]) for t in door], 5.0):
            c = np.mean(g, axis=0)
            n = b.nearest_side(c)
            b.doors.append(b.door_at(c, n, None, "door", 1.0))
        return
    base = b.name.split("x")[0] if b.name.startswith("Garages") else b.name
    if base in FRONT:
        n = FRONT[base]
        b.doors.append(b.door_at(b.side_middle(n), n, None, "front", 1.5))


# ----------------------------------------------------------------------------------------------------------------
# geometry of the new paths
# ----------------------------------------------------------------------------------------------------------------

def line_free(free, a, b, step=0.25):
    """every cell along the segment a -> b (world x, z) is free"""
    L = math.hypot(b[0] - a[0], b[1] - a[1])
    n = max(int(L / step), 1)
    for k in range(n + 1):
        t = k / n
        i, j = cell(a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t)
        if not (0 <= i < NZ and 0 <= j < NX) or not free[i, j]:
            return False
    return True


def straighten(points, free):
    """the fewest segments through the grid path that stay on free cells (string pulling)"""
    out = [points[0]]
    k = 0
    while k < len(points) - 1:
        far = k + 1
        for m in range(len(points) - 1, k, -1):
            if line_free(free, points[k], points[m]):
                far = m
                break
        out.append(points[far])
        k = far
    return out


class TerrainHeight:
    """the height of the terrain (its ground, not the paths on it) on the grid"""
    def __init__(self, V, F):
        r = Raster("F", -100.0)
        rows = []
        for (o, m, idx) in F:
            if o.startswith(("Ground_", "Island_", "LakeEdge_")):
                for k in range(1, len(idx) - 1):
                    P = V[[idx[0], idx[k], idx[k + 1]]]
                    rows.append((P[:, 1].max(), P))
        rows.sort(key=lambda r_: r_[0])
        for y, P in rows:
            # the height of the triangle's middle is enough: the town is nearly flat, the paths are drawn 5 cm above
            r.tri(P, float(P[:, 1].mean()))
        self.h = r.array()

    def at(self, x, z):
        i, j = cell(x, z)
        if 0 <= i < NZ and 0 <= j < NX and self.h[i, j] > -50:
            return float(self.h[i, j])
        return 0.0


def strip(poly, width, height):
    """a strip of quads along the polyline (mitred corners), cut every 2 m (it follows the ground)
    -> vertices, uvs, quads (indices)"""
    pts = [np.array(poly[0], float)]
    for a, b in zip(poly[:-1], poly[1:]):
        L = math.hypot(b[0] - a[0], b[1] - a[1])
        n = max(int(math.ceil(L / 2.0)), 1)
        for k in range(1, n + 1):
            pts.append(np.array(a, float) + (np.array(b, float) - np.array(a, float)) * k / n)
    # drop repeated points
    clean = [pts[0]]
    for p in pts[1:]:
        if np.linalg.norm(p - clean[-1]) > 0.05:
            clean.append(p)
    pts = clean
    hw = width / 2
    V, UV, Q = [], [], []
    for k, p in enumerate(pts):
        d0 = pts[k] - pts[k - 1] if k > 0 else pts[1] - pts[0]
        d1 = pts[k + 1] - pts[k] if k < len(pts) - 1 else d0
        d0 /= np.linalg.norm(d0)
        d1 /= np.linalg.norm(d1)
        t = d0 + d1
        t /= np.linalg.norm(t)
        side = np.array([-t[1], t[0]])
        miter = hw / max(np.dot(side, np.array([-d1[1], d1[0]])), 0.5)
        for s in (-1, 1):
            q = p + side * miter * s
            V.append((q[0], height(q[0], q[1]), q[1]))
            # the texture laid out in world space: where two paths overlap (a path joining a walk), both show the same
            # texels, so no flicker between them
            UV.append((q[0] / 2.5, q[1] / 2.5))
    for k in range(len(pts) - 1):
        a, b, c, d = 2 * k, 2 * k + 1, 2 * k + 3, 2 * k + 2
        Q.append((a, b, c, d))
    return V, UV, Q


def clear_trees(polys, radius):
    """takes out of models/trees/trees.obj the far trees (billboards) standing on these paths"""
    path = M("trees", "trees.obj")
    V, F = read_obj(path)
    parent = {}
    def find(a):
        while parent.setdefault(a, a) != a:
            parent[a] = parent[parent[a]]
            a = parent[a]
        return a
    keys = [tuple(np.round(p, 2)) for p in V]
    for (o, m, idx) in F:
        for v in idx[1:]:
            parent[find(keys[v])] = find(keys[idx[0]])
    trees = defaultdict(list)
    for k, (o, m, idx) in enumerate(F):
        trees[find(keys[idx[0]])].append(k)
    def dist(q, poly):
        best = 1e9
        for a, b in zip(poly[:-1], poly[1:]):
            a, b = np.array(a), np.array(b)
            t = np.clip(np.dot(q - a, b - a) / max(np.dot(b - a, b - a), 1e-9), 0, 1)
            best = min(best, np.linalg.norm(q - (a + (b - a) * t)))
        return best
    drop = set()
    feet = set()
    for faces in trees.values():
        P = np.concatenate([V[F[k][2]] for k in faces])
        foot = P[P[:, 1] < P[:, 1].min() + 0.5][:, [0, 2]].mean(axis=0)
        if any(dist(foot, poly) < radius for poly in polys):
            drop.update(faces)
            feet.add((round(foot[0] / 2), round(foot[1] / 2)))
    # the near trees (models/trees/trees_near.txt: "species x y z ...")
    near = M("trees", "trees_near.txt")
    kept, gone = [], 0
    for line in open(near):
        p = line.split()
        if len(p) >= 4 and not line.startswith("#"):
            if any(dist(np.array([float(p[1]), float(p[3])]), poly) < radius for poly in polys):
                gone += 1
                continue
        kept.append(line)
    if gone:
        open(near, "w").write("".join(kept))
        print("  %d near tree(s) taken off the paths" % gone)
    if not drop:
        return
    out, fi = [], -1
    for line in open(path, encoding="utf-8", errors="ignore").read().split("\n"):
        if line.startswith("f "):
            fi += 1
            if fi in drop:
                continue
        out.append(line)
    open(path, "w", encoding="utf-8").write("\n".join(out))
    print("  the far trees standing on the park paths taken out")


# ----------------------------------------------------------------------------------------------------------------

def main():
    print("reading...")
    lines = open(TERRAIN, encoding="utf-8", errors="ignore").read().split("\n")
    if MARK in lines:   # its own block only (up to the block of another tool, or the end)
        a = lines.index(MARK)
        b = a + 1
        while b < len(lines) and not lines[b].startswith("# --- "):
            b += 1
        lines = lines[:a] + lines[b:]
    while lines and lines[-1] == "":
        lines.pop()
    tmp = TERRAIN + ".tmp"
    open(tmp, "w", encoding="utf-8").write("\n".join(lines) + "\n")
    tV, tF = read_obj(tmp)
    os.remove(tmp)
    ground = TerrainHeight(tV, tF)

    buildings = {}
    for part in ("city_north", "city_south"):
        V, F = read_obj(M("city", part + ".obj"))
        for (o, m, idx) in F:
            name = o.rsplit("_", 1)[0]
            if name.startswith("Panel16"):
                name = "_".join(o.split("_")[:2])
            for k in range(1, len(idx) - 1):
                buildings.setdefault(name, Building(name)).tris.append((m, V[[idx[0], idx[k], idx[k + 1]]]))
    places, layout_lamps = read_layout()
    landmarks = []
    for name, path in (("satu_mare", "satu_mare/satu_mare.obj"), ("genex", "genex/genex.obj"),
                       ("telefoane", "telefoane/telefoane.obj"), ("romanita", "romanita/romanita.obj")):
        if name in places:
            landmarks.append(read_obj(M(path), places[name]))
    pV, pF = read_obj(M("city", "city_props.obj"))

    # --- the rasters --------------------------------------------------------------------------------------------
    print("rasters...")
    goal = Raster()       # 1: pavement a path may end on
    block = Raster()      # 1: walls, props, trees...
    road = Raster()       # 1: roads (never crossed)
    lawn = Raster()       # 1: the flat grass of the town (the yards)
    for (o, m, idx) in tF:
        for k in range(1, len(idx) - 1):
            P = tV[[idx[0], idx[k], idx[k + 1]]]
            if P[:, 0].max() < X0 or P[:, 0].min() > X1 or P[:, 2].max() < Z0 or P[:, 2].min() > Z1:
                continue
            if o.startswith("Ground_"):
                if m in ("GGrass", "GForest", "GMudLeaves") and abs(P[:, 1].mean()) < 1.0:
                    lawn.tri(P, 1)
                continue
            if m in ROAD or o.startswith("Parking_GAsphalt"):
                road.tri(P, 1)
            elif m in PAVE and not o.startswith("QuayWall"):
                goal.tri(P, 1)
    for b in buildings.values():
        for m, t in b.tris:
            if m == "PConcrete":
                continue
            if t[:, 1].min() > 2.0 and t[:, 1].max() < 4.5:
                continue   # a canopy, the roof of a porch, a balcony slab: one walks under it
            block.tri(t, 1)
    for V, F in landmarks:
        for (o, m, idx) in F:
            for k in range(1, len(idx) - 1):
                P = V[[idx[0], idx[k], idx[k + 1]]]
                n = np.cross(P[1] - P[0], P[2] - P[0])
                low_up = abs(n[1]) > 0.7 * np.linalg.norm(n) and P[:, 1].max() < 0.8
                (goal if low_up else block).tri(P, 1)
    for (o, m, idx) in pF:
        for k in range(1, len(idx) - 1):
            P = pV[[idx[0], idx[k], idx[k + 1]]]
            n = np.cross(P[1] - P[0], P[2] - P[0])
            ln = np.linalg.norm(n)
            if ln < 1e-9:
                continue
            g = ground.at(P[:, 0].mean(), P[:, 2].mean())
            if abs(n[1]) > 0.7 * ln and P[:, 1].max() < g + 0.6:
                if m in PAVE:
                    goal.tri(P, 1)
                elif m in ROAD:
                    road.tri(P, 1)
            elif P[:, 1].min() < g + 2.0:
                block.tri(P, 1)
    for line in open(M("trees", "trees_near.txt")):
        p = line.split()
        if len(p) >= 4 and not line.startswith("#"):
            block.disk(float(p[1]), float(p[3]), 0.8, 1)
    for line in open(M("city", "props.txt")):
        p = line.split()
        if p and p[0] == "lamp":
            block.disk(float(p[1]), float(p[3]), 0.3, 1)
    for (x, z) in layout_lamps:
        block.disk(x, z, 0.3, 1)
    # the far trees (billboards): their foot
    trV, trF = read_obj(M("trees", "trees.obj"))
    feet = defaultdict(list)
    for (o, m, idx) in trF:
        P = trV[idx]
        low = P[P[:, 1] < P[:, 1].min() + 0.2]
        if len(low):
            c = low.mean(axis=0)
            feet[(round(c[0], 0), round(c[2], 0))].append(c)
    for c in feet.values():
        c = np.mean(c, axis=0)
        block.disk(c[0], c[2], 0.8, 1)

    goal_a = goal.array().astype(bool)
    block_a = block.array().astype(bool)
    road_a = road.array().astype(bool)
    water = ground.h < -1.2
    hard = block_a | road_a | water
    yy, xx = np.mgrid[-4:5, -4:5]
    near = ndimage.binary_dilation(hard, structure=(xx ** 2 + yy ** 2) * RES * RES <= CLEAR ** 2)
    # closer than that only where there is no other way (a tree in front of a door): the path's edge still off the walls
    tight = ndimage.binary_dilation(hard, structure=(xx ** 2 + yy ** 2) * RES * RES <= 0.75 ** 2)
    goal_a &= ~block_a & ~road_a

    # --- the old paths -------------------------------------------------------------------------------------------
    strips = path_strips(tV, tF)
    print(len(strips), "old path strips,", len(buildings), "buildings")
    for b in buildings.values():
        find_doors(b)
    # the end of an old path at a wall: the entrance of a building with no other one (the towers)
    def touching(b, p, margin=3.5):
        (x0, z0), (x1, z1) = b.box()
        return x0 - margin < p[0] < x1 + margin and z0 - margin < p[2] < z1 + margin
    for s in strips:
        for end in (s["pts"][0], s["pts"][-1]):
            for b in buildings.values():
                if b.doors or b.name.startswith(SKIP) or not touching(b, end):
                    continue
                n = b.nearest_side((end[0], end[2]))
                b.doors.append(dict(b.door_at(b.on_wall((end[0], end[2]), n), n, None, "stub", 0.5), linked=True))
    # old paths that lead to a side with no entrance: (mostly) in front of such sides, nowhere in front of a door
    bands = []    # (building box, side, has a door)
    for b in buildings.values():
        if b.name.startswith(SKIP) or not b.doors:
            continue
        for n in ((-1, 0), (1, 0), (0, -1), (0, 1)):
            bands.append((b.box(), n, any(d["n"] == n for d in b.doors)))
    def in_band(pts, box, n, far=14.0):
        (x0, z0), (x1, z1) = box
        if n[0]:
            dist = (pts[:, 0] - (x0 if n[0] < 0 else x1)) * n[0]
            along = (pts[:, 2] > z0 - 3) & (pts[:, 2] < z1 + 3)
        else:
            dist = (pts[:, 2] - (z0 if n[1] < 0 else z1)) * n[1]
            along = (pts[:, 0] > x0 - 3) & (pts[:, 0] < x1 + 3)
        return (dist > -0.5) & (dist < far) & along
    remove = []
    for si, s in enumerate(strips):
        pts = s["pts"]
        bad = np.zeros(len(pts), bool)
        good = np.zeros(len(pts), bool)
        for box, n, door in bands:
            inside = in_band(pts, box, n)
            if door:
                good |= inside
            else:
                bad |= inside
        if bad.sum() > 0.6 * len(pts) and not good.any():
            remove.append(si)
    redo = [si for si, s in enumerate(strips) if si not in remove and any(
        np.mean((s["pts"][:, 0] > x0) & (s["pts"][:, 0] < x1) & (s["pts"][:, 2] > z0) & (s["pts"][:, 2] < z1)) > 0.8
        for (x0, x1, z0, z1) in REDO)]
    print(len(redo), "old paths of the park / the playground yard drawn again")
    remove += redo
    removed_faces = set()
    for si in remove:
        removed_faces.update(strips[si]["faces"])
    print(len(remove) - len(redo), "old paths removed (they led to a side with no entrance)")
    # rebuild the goal raster without them
    goal = Raster()
    for k, (o, m, idx) in enumerate(tF):
        if k in removed_faces or m not in PAVE or o.startswith("QuayWall") or m in ROAD:
            continue
        for kk in range(1, len(idx) - 1):
            P = tV[[idx[0], idx[kk], idx[kk + 1]]]
            if P[:, 0].max() < X0 or P[:, 0].min() > X1 or P[:, 2].max() < Z0 or P[:, 2].min() > Z1:
                continue
            goal.tri(P, 1)
    for V, F in landmarks:
        for (o, m, idx) in F:
            for k in range(1, len(idx) - 1):
                P = V[[idx[0], idx[k], idx[k + 1]]]
                n = np.cross(P[1] - P[0], P[2] - P[0])
                if abs(n[1]) > 0.7 * np.linalg.norm(n) and P[:, 1].max() < 0.8:
                    goal.tri(P, 1)
    for (o, m, idx) in pF:
        for k in range(1, len(idx) - 1):
            P = pV[[idx[0], idx[k], idx[k + 1]]]
            n = np.cross(P[1] - P[0], P[2] - P[0])
            ln = np.linalg.norm(n)
            if ln > 1e-9 and abs(n[1]) > 0.7 * ln and m in PAVE and P[:, 1].max() < ground.at(*P[0, [0, 2]]) + 0.6:
                goal.tri(P, 1)
    goal_a = goal.array().astype(bool) & ~block_a & ~road_a

    # buildings with no entrance found and no pavement along them: one in the middle of the side nearest a sidewalk
    goal_dist = ndimage.distance_transform_edt(~goal_a) * RES
    for b in buildings.values():
        if b.doors or b.name.startswith(SKIP):
            continue
        best = None
        for n in ((-1, 0), (1, 0), (0, -1), (0, 1)):
            p = b.side_middle(n)
            i, j = cell(p[0] + n[0] * 1.0, p[1] + n[1] * 1.0)
            if 0 <= i < NZ and 0 <= j < NX:
                d = goal_dist[i, j]
                if best is None or d < best[0]:
                    best = (d, n, p)
        if best and best[0] > 2.5:
            b.doors.append(b.door_at(best[2], best[1], None, "side", 1.0))

    # --- linking the entrances -----------------------------------------------------------------------------------
    doors = [dict(d, building=b.name) for b in buildings.values() for d in b.doors]
    print(len(doors), "entrances")
    free = ~near
    new_paths = []
    def start_of(d):
        """the first free point in front of the entrance (out of the landing / porch / canopy, away from the wall)"""
        p, n = np.array(d["p"]), np.array(d["n"], float)
        for ok in (free, ~tight):
            s = d["depth"]
            while s < 8.0:
                q = p + n * s
                i, j = cell(*q)
                if 0 <= i < NZ and 0 <= j < NX and ok[i, j]:
                    return q, s
                s += 0.25
        return p + n * d["depth"], d["depth"]
    def on_goal(q, n, ahead=1.5):
        for s in np.arange(0.0, ahead + 0.01, 0.25):
            i, j = cell(q[0] + n[0] * s, q[1] + n[1] * s)
            if 0 <= i < NZ and 0 <= j < NX and goal_a[i, j]:
                return True
        return False
    def mark_goal(poly, width):
        r = Image.fromarray(goal_a.astype(np.uint8))
        dr = ImageDraw.Draw(r)
        for a, b in zip(poly[:-1], poly[1:]):
            dr.line([((a[0] - X0) / RES, (a[1] - Z0) / RES), ((b[0] - X0) / RES, (b[1] - Z0) / RES)], fill=1,
                    width=max(int(width / RES), 1))
        return np.array(r).astype(bool)
    def clear_cells(a, b):
        L = math.hypot(b[0] - a[0], b[1] - a[1])
        for k in range(int(L / 0.25) + 1):
            t = k / max(int(L / 0.25), 1)
            i, j = cell(a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t)
            if 0 <= i < NZ and 0 <= j < NX:
                free[i, j] = True

    # the entrances that need a path, by side of the same street front (the panel blocks come in pairs)
    todo = []
    for d in doors:
        if d.get("linked"):
            continue
        d["start"], d["s"] = start_of(d)
        if on_goal(d["p"], d["n"], d["depth"] + 2.0):
            continue
        todo.append(d)
    fronts = defaultdict(list)
    for d in todo:
        n = d["n"]
        wall = d["p"][0] if n[0] else d["p"][1]
        fronts[(n, round(wall / 2.0))].append(d)
    groups = []
    for key, ds in fronts.items():
        n = key[0]
        along = (lambda d: d["p"][1]) if n[0] else (lambda d: d["p"][0])
        ds.sort(key=along)
        cur = [ds[0]]
        for d in ds[1:]:
            if along(d) - along(cur[-1]) < 36.0:
                cur.append(d)
            else:
                groups.append(cur)
                cur = [d]
        groups.append(cur)

    def route(sources, what, kind="entrance", exclude=None):
        """the shortest way from the source polylines to the pavement (not inside the box `exclude`); adds the sources
        and the way to the paths"""
        nonlocal goal_a
        src_pts = np.array([p for s in sources for p in s])
        lo, hi = src_pts.min(axis=0) - 90, src_pts.max(axis=0) + 90
        i0, j0 = cell(max(lo[0], X0), max(lo[1], Z0))
        i1, j1 = cell(min(hi[0], X1 - 1), min(hi[1], Z1 - 1))
        sub_free = free[i0:i1, j0:j1]
        sub_ok = sub_free | ~tight[i0:i1, j0:j1]
        sub_goal = goal_a[i0:i1, j0:j1] & sub_ok
        if exclude is not None:
            (ex0, ez0), (ex1, ez1) = exclude
            a0, b0 = cell(ex0, ez0)
            a1, b1 = cell(ex1, ez1)
            sub_goal = sub_goal.copy()
            sub_goal[max(a0 - i0, 0):max(a1 - i0 + 1, 0), max(b0 - j0, 0):max(b1 - j0 + 1, 0)] = False
        costs = np.where(sub_free, 1.0, np.where(sub_ok, 6.0, np.inf))
        starts = []
        for s in sources:
            for a, b in (zip(s[:-1], s[1:]) if len(s) > 1 else [(s[0], s[0])]):
                L = math.hypot(b[0] - a[0], b[1] - a[1])
                for k in range(int(L / 0.5) + 1):
                    t = k / max(int(L / 0.5), 1)
                    i, j = cell(a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t)
                    if i0 <= i < i1 and j0 <= j < j1 and sub_ok[i - i0, j - j0]:
                        starts.append((i - i0, j - j0))
        ends = np.argwhere(sub_goal)
        if not starts or len(ends) == 0:
            print("  no way from", what)
            return False
        mcp = MCP_Geometric(costs, fully_connected=True)
        cum, _ = mcp.find_costs(starts, [tuple(e) for e in ends], find_all_ends=False)
        cost = np.where(np.isfinite(cum) & sub_goal, cum, np.inf)
        if not np.isfinite(cost).any():
            print("  no way from", what)
            return False
        end = np.unravel_index(np.argmin(cost), cum.shape)
        pts = [world(i + i0, j + j0) for (i, j) in mcp.traceback(end)]
        pts = straighten(pts, free | goal_a)
        if len(pts) >= 2:   # into the pavement a little (no gap at the joint)
            a, b = np.array(pts[-2]), np.array(pts[-1])
            dd = b - a
            if np.linalg.norm(dd) > 1e-6:
                pts[-1] = tuple(b + dd / np.linalg.norm(dd) * 0.8)
        polys = [s for s in sources if len(s) > 1 and math.hypot(s[1][0] - s[0][0], s[1][1] - s[0][1]) > 0.3]
        if len(pts) >= 2:
            polys.append([tuple(p) for p in pts])
        for poly in polys:
            new_paths.append((WIDTH, kind, poly))
            goal_a = mark_goal(poly, WIDTH)
        return True

    # the park (the paved ring around the lake) and the plaza of Romanita: a straight path from each corner of their
    # block to the circle
    circles = []
    ring = np.array([tV[idx].mean(axis=0) for (o, m, idx) in tF if o == "LakeEdge_PHex"])
    if len(ring):
        lo_, hi_ = ring[:, [0, 2]].min(axis=0), ring[:, [0, 2]].max(axis=0)
        # the outer edge of the ring (the triangles' middles are inside)
        circles.append(("the park", (lo_ + hi_) / 2, float(np.mean(hi_ - lo_) / 2) + 1.0))
    if "romanita" in places:
        V, F = read_obj(M("romanita", "romanita.obj"), places["romanita"])
        c = np.array([places["romanita"][0], places["romanita"][2]])
        r = 0.0
        for (o, m, idx) in F:
            Q = V[idx]
            n = np.cross(Q[1] - Q[0], Q[2] - Q[0])
            if abs(n[1]) > 0.9 * np.linalg.norm(n) and Q[:, 1].max() < places["romanita"][1] + 0.6:
                r = max(r, float(np.max(np.hypot(Q[:, 0] - c[0], Q[:, 2] - c[1]))))
        if r > 0:
            circles.append(("Romanita", c, r))
    for (what, c, R) in circles:
        edges = {}
        for n in ((-1, 0), (1, 0), (0, -1), (0, 1)):
            t = R + 2.0
            while t < 150.0:
                i, j = cell(c[0] + n[0] * t, c[1] + n[1] * t)
                if goal_a[i, j] or road_a[i, j]:
                    break
                t += 0.5
            edges[n] = t
        for sx in (-1, 1):
            for sz in (-1, 1):
                corner = np.array([c[0] + sx * edges[(sx, 0)], c[1] + sz * edges[(0, sz)]])
                d = (corner - c) / np.linalg.norm(corner - c)
                a = corner + d * 1.0                  # into the sidewalk's corner
                b = c + d * (R - 1.5)                 # onto the circle
                new_paths.append((PARK_WIDTH, "park", [tuple(a), tuple(b)]))
                goal_a = mark_goal([tuple(a), tuple(b)], PARK_WIDTH)
        print("  %s: 4 paths from the corners of the block" % what)
    clear_trees([poly for (w, k, poly) in new_paths if k == "park"], PARK_WIDTH / 2 + 1.0)
    # the playground: from its side nearest to a sidewalk
    play = np.array([tV[idx].mean(axis=0) for (o, m, idx) in tF if o.startswith("Playground_")])
    if len(play):
        P_ = np.array([tV[v] for (o, m, idx) in tF if o.startswith("Playground_") for v in idx])
        (x0, z0), (x1, z1) = P_[:, [0, 2]].min(axis=0), P_[:, [0, 2]].max(axis=0)
        mid = ((x0 + x1) / 2, (z0 + z1) / 2)
        best = None
        for n in ((-1, 0), (1, 0), (0, -1), (0, 1)):
            q = (x0 if n[0] < 0 else x1 if n[0] > 0 else mid[0], z0 if n[1] < 0 else z1 if n[1] > 0 else mid[1])
            dd = 1e9   # straight out of that side, to the first pavement
            for t in np.arange(1.5, 80.0, 0.5):
                i, j = cell(q[0] + n[0] * t, q[1] + n[1] * t)
                if goal_a[i, j]:
                    dd = t
                    break
                if block_a[i, j] or road_a[i, j]:
                    break
            if best is None or dd < best[0]:
                best = (dd, n, q)
        _, n, q = best
        a = (q[0] - n[0] * 0.5, q[1] - n[1] * 0.5)
        b = (q[0] + n[0] * 2.0, q[1] + n[1] * 2.0)
        clear_cells(a, b)
        route([[a, b]], "the playground", "playground", ((x0 - 1, z0 - 1), (x1 + 1, z1 + 1)))

    linked = 0
    for g in groups:
        n = np.array(g[0]["n"], float)
        if len(g) >= 2:
            # a walk along the front, beyond the deepest porch / landing, with a short path from each door to it
            off = max(d["depth"] for d in g) + WIDTH / 2 + 0.6
            a = np.array(g[0]["p"]) + n * off
            b = np.array(g[-1]["p"]) + n * off
            if line_free(free, a, b):
                sources = []
                for d in g:
                    stub = [tuple(np.array(d["p"]) + n * d["depth"]), tuple(np.array(d["p"]) + n * (off + 0.2))]
                    sources.append(stub)
                    clear_cells(stub[0], stub[1])
                clear_cells(tuple(a), tuple(b))
                sources.append([tuple(a), tuple(b)])
                if route(sources, g[0]["building"]):
                    linked += len(g)
                continue
        for d in g:
            first = [tuple(np.array(d["p"]) + n * d["depth"]), tuple(d["start"])]
            if math.hypot(first[1][0] - first[0][0], first[1][1] - first[0][1]) > 0.3:
                clear_cells(first[0], first[1])
            else:
                first = [tuple(d["start"])]
            if route([first], d["building"]):
                linked += 1
    print(linked, "entrances linked by", len(new_paths), "new path pieces")

    # --- the yards: a small round square in every big empty piece of grass, straight paths from it to the pavement --
    lawn_a = lawn.array().astype(bool)
    squares = []
    def enclosed(i, j, far=520):
        for di, dj in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            hit = False
            for s_ in range(1, far):
                ii, jj = i + di * s_, j + dj * s_
                if not (0 <= ii < NZ and 0 <= jj < NX):
                    break
                if road_a[ii, jj]:
                    hit = True
                    break
            if not hit:
                return False
        return True
    used = np.zeros_like(lawn_a)
    busy = ndimage.binary_dilation(goal_a | hard, iterations=int(5.0 / RES))
    for _ in range(400):
        dist = ndimage.distance_transform_edt(lawn_a & ~busy & ~used) * RES
        i, j = np.unravel_index(np.argmax(dist), dist.shape)
        d = dist[i, j]
        if d < YARD_MIN:
            break
        rr_ = int(d * 1.15 / RES) + 2
        i0_, i1_, j0_, j1_ = max(i - rr_, 0), min(i + rr_ + 1, NZ), max(j - rr_, 0), min(j + rr_ + 1, NX)
        yy_, xx_ = np.ogrid[i0_:i1_, j0_:j1_]
        used[i0_:i1_, j0_:j1_] |= (yy_ - i) ** 2 + (xx_ - j) ** 2 <= (d * 1.15 / RES) ** 2
        if not enclosed(i, j):
            continue
        c = np.array(world(i, j))
        rr = float(np.clip(d * 0.32, 4.0, 8.0))
        # the spokes: out of the ring every 45 degrees, straight to the first pavement (nothing in the way)
        spokes = []
        for k in range(8):
            a_ = k * math.pi / 4
            u = np.array([math.cos(a_), math.sin(a_)])
            t = rr + 1.0
            hit = None
            while t < 95.0:
                q = c + u * t
                ii, jj = cell(*q)
                if not (0 <= ii < NZ and 0 <= jj < NX) or road_a[ii, jj] or water[ii, jj] or block_a[ii, jj]:
                    break
                if goal_a[ii, jj]:
                    hit = t
                    break
                if not free[ii, jj] and t > rr + 2.0:
                    break
                t += 0.5
            if hit:
                spokes.append((hit, a_, u))
        if not spokes:
            continue
        spokes.sort()
        chosen = [spokes[0]]
        for sp in spokes[1:]:
            if len(chosen) >= 3 or sp[0] > 1.6 * spokes[0][0] + 25.0:
                continue
            if all(abs((sp[1] - ch[1] + math.pi) % (2 * math.pi) - math.pi) > math.pi / 2 - 0.01 for ch in chosen):
                chosen.append(sp)
        ring = [tuple(c + rr * np.array([math.cos(t_), math.sin(t_)])) for t_ in np.linspace(0, 2 * math.pi, 33)]
        new_paths.append((WIDTH, "square", ring))
        goal_a = mark_goal(ring, WIDTH)
        for (t, a_, u) in chosen:
            seg = [tuple(c + u * (rr - 0.6)), tuple(c + u * (t + 0.8))]
            new_paths.append((WIDTH, "yard", seg))
            goal_a = mark_goal(seg, WIDTH)
            clear_cells(seg[0], seg[1])
        squares.append((c, rr, d))
    print(len(squares), "squares in the yards")
    clear_trees([poly for (w, k, poly) in new_paths if k in ("square", "yard")], WIDTH / 2 + 1.0)

    # --- writing ---------------------------------------------------------------------------------------------------
    height = lambda x, z: ground.at(x, z) + 0.05
    out = []
    for k, line in enumerate(lines):
        out.append(line)
    # remove the faces of the old paths taken out: they are lines "f ..." of Paths_PConcrete, in order
    if removed_faces:
        kept = []
        fi = -1
        for line in out:
            if line.startswith("f "):
                fi += 1
                if fi in removed_faces:
                    continue
            kept.append(line)
        out = kept
    nv = sum(1 for l in out if l.startswith("v "))
    nt = sum(1 for l in out if l.startswith("vt "))
    nn = sum(1 for l in out if l.startswith("vn "))
    vs, ts, fs = [], [], []
    for (width, kind, poly) in new_paths:
        V, UV, Q = strip(poly, width, height)
        base = nv + len(vs)
        tbase = nt + len(ts)
        vs += V
        ts += UV
        for (a, b, c, d) in Q:
            fs.append((base + a + 1, base + b + 1, base + c + 1, tbase + a + 1, tbase + b + 1, tbase + c + 1))
            fs.append((base + a + 1, base + c + 1, base + d + 1, tbase + a + 1, tbase + c + 1, tbase + d + 1))
    out.append(MARK)
    for v in vs:
        out.append("v %.4f %.4f %.4f" % v)
    for t in ts:
        out.append("vt %.4f %.4f" % t)
    out.append("vn 0.000 1.000 0.000")
    out.append("o Walks_PConcrete")
    out.append("usemtl PConcrete")
    for (a, b, c, ta, tb, tc) in fs:
        # counter-clockwise seen from above (the normal up)
        A, B, C = (np.array(vs[k - nv - 1]) for k in (a, b, c))
        if np.cross(B - A, C - A)[1] < 0:
            b, c, tb, tc = c, b, tc, tb
        # relative indices (counted back from the last vertex written): the block stays right wherever it is
        rv = lambda k: k - nv - 1 - len(vs)
        rt = lambda k: k - nt - 1 - len(ts)
        out.append("f %d/%d/-1 %d/%d/-1 %d/%d/-1" % (rv(a), rt(ta), rv(b), rt(tb), rv(c), rt(tc)))
    open(TERRAIN, "w", encoding="utf-8").write("\n".join(out) + "\n")

    with open(M("city", "entrances.txt"), "w") as f:
        f.write("# tools/paths.py: the entrances of the town's buildings and the footpaths made to them (details.py)\n")
        f.write("# door x z nx nz depth kind building   (kind: landing / canopy / porch / door / stub / front / side)\n")
        f.write("# path width kind x z x z ...   (kind: entrance / park / playground / square / yard)\n")
        for d in doors:
            f.write("door %.2f %.2f %d %d %.2f %s %s\n" % (d["p"][0], d["p"][1], d["n"][0], d["n"][1], d["depth"],
                                                         d["kind"], d["building"]))
        for (width, kind, poly) in new_paths:
            f.write("path %.1f %s " % (width, kind) + " ".join("%.2f %.2f" % p for p in poly) + "\n")
    print("wrote terrain.obj (Walks_PConcrete:", len(fs), "triangles) and entrances.txt")


if __name__ == "__main__":
    main()
