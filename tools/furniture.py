"""Turns the benches and the bus stops of the town's props (models/city/city_props.obj) the right way.

usage: python tools/furniture.py      (from the project folder; needs numpy, Pillow and scipy; tools/paths.py next to
       it), after tools/paths.py and before tools/details.py

  - a bench faces where there is something to look at or people walking: the water (a quay, the lake), a sidewalk,
    a path, a plaza; its back to a wall, to the grass; a bench facing the wrong side is turned around (180 degrees,
    in place)
  - a bus stop has its open side towards the road (else it is turned around)
  - the old benches and bins left inside a bus stop (the procedural shelter had them) are taken out, and so are
    those left in the grass, far from any pavement (their path was taken out by tools/paths.py)
Running it again changes nothing (everything is turned only when it faces the wrong way).
"""
import math
import os
from collections import defaultdict

import numpy as np

from scipy import ndimage

from paths import M, PAVE, ROAD, RES, NX, NZ, Raster, TerrainHeight, cell, read_layout, read_obj

PROPS = M("city", "city_props.obj")


def components(V, faces, eps=0.3):
    """groups of faces (indices into `faces`) that share vertices or have vertices closer than eps (x, z)"""
    parent = {}
    def find(a):
        while parent.setdefault(a, a) != a:
            parent[a] = parent[parent[a]]
            a = parent[a]
        return a
    verts = set()
    for (k, idx) in faces:
        for v in idx[1:]:
            parent[find(v)] = find(idx[0])
        verts.update(idx)
    grid = defaultdict(list)
    for v in verts:
        grid[(int(V[v, 0] // eps), int(V[v, 2] // eps))].append(v)
    for (gx, gz), vs in grid.items():
        for dx in (-1, 0, 1):
            for dz in (-1, 0, 1):
                for w in grid.get((gx + dx, gz + dz), ()):
                    for v in vs:
                        if math.hypot(V[v, 0] - V[w, 0], V[v, 2] - V[w, 2]) < eps:
                            parent[find(v)] = find(w)
    out = defaultdict(list)
    for (k, idx) in faces:
        out[find(idx[0])].append(k)
    return list(out.values())


def main():
    print("reading...")
    tV, tF = read_obj(M("terrain", "terrain.obj"))
    ground = TerrainHeight(tV, tF)
    road, pave, wall = Raster(), Raster(), Raster()
    for (o, m, idx) in tF:
        for k in range(1, len(idx) - 1):
            P = tV[[idx[0], idx[k], idx[k + 1]]]
            if m in ROAD or o.startswith("Parking_GAsphalt"):
                road.tri(P, 1)
            elif m in PAVE:
                pave.tri(P, 1)
    for part in ("city_north", "city_south"):
        V, F = read_obj(M("city", part + ".obj"))
        for (o, m, idx) in F:
            if m != "PConcrete":
                for k in range(1, len(idx) - 1):
                    wall.tri(V[[idx[0], idx[k], idx[k + 1]]], 1)
    places, _ = read_layout()
    for name, path in (("satu_mare", "satu_mare/satu_mare.obj"), ("genex", "genex/genex.obj"),
                       ("telefoane", "telefoane/telefoane.obj"), ("romanita", "romanita/romanita.obj")):
        if name in places:
            V, F = read_obj(M(path), places[name])
            for (o, m, idx) in F:
                for k in range(1, len(idx) - 1):
                    P = V[[idx[0], idx[k], idx[k + 1]]]
                    n = np.cross(P[1] - P[0], P[2] - P[0])
                    if abs(n[1]) > 0.7 * np.linalg.norm(n) and P[:, 1].max() < 0.8:
                        pave.tri(P, 1)
                    else:
                        wall.tri(P, 1)
    road, pave, wall = road.array().astype(bool), pave.array().astype(bool), wall.array().astype(bool)
    water = ground.h < -1.2
    pave_dist = ndimage.distance_transform_edt(~pave) * RES
    def lonely(c):
        i, j = cell(*c)
        return 0 <= i < NZ and 0 <= j < NX and pave_dist[i, j] > 3.0

    def look(c, f):
        """how good it is to face f from c (x, z)"""
        score = 0.0
        for t in np.arange(0.75, 7.0, 0.25):
            i, j = cell(c[0] + f[0] * t, c[1] + f[1] * t)
            if not (0 <= i < NZ and 0 <= j < NX):
                continue
            w = 1.0 / (1.0 + 0.3 * t)
            if wall[i, j]:
                score -= (4.0 if t < 3.0 else 1.0) * w
                break
            if water[i, j]:
                score += 2.5 * w
            elif road[i, j]:
                score += 0.8 * w
            elif pave[i, j]:
                score += 1.0 * w
        return score

    lines = open(PROPS, encoding="utf-8", errors="ignore").read().split("\n")
    pV, pF = read_obj(PROPS)
    by_obj = defaultdict(list)
    for k, (o, m, idx) in enumerate(pF):
        by_obj[o].append((k, idx))
    flip = {}        # face index -> center (x, z) of the 180 degree turn
    drop = set()     # face indices taken out

    # the bus stops: open side (where the model has more vertices: benches, posts) towards the road
    stops = []
    turned_stops = 0
    for o, faces in by_obj.items():
        if not o.startswith("BusStopM"):
            continue
        vs = sorted({v for (k, idx) in faces for v in idx})
        P = pV[vs][:, [0, 2]]
        c0 = P.mean(axis=0)
        w, vec = np.linalg.eigh(np.cov((P - c0).T))
        d = vec[:, 0]                      # across the shelter
        a = vec[:, 1]                      # along it
        u, v = (P - c0) @ a, (P - c0) @ d
        c = c0 + a * (u.max() + u.min()) / 2 + d * (v.max() + v.min()) / 2
        v = (P - c) @ d
        front = d if (v > 0).sum() > (v < 0).sum() else -d
        stops.append((c, a, front, (u.max() - u.min()) / 2, (v.max() - v.min()) / 2))
        def road_near(f):
            for t in np.arange(0.5, 9.0, 0.25):
                i, j = cell(c[0] + f[0] * t, c[1] + f[1] * t)
                if 0 <= i < NZ and 0 <= j < NX and road[i, j]:
                    return t
            return None
        ahead, behind = road_near(front), road_near(-front)
        if behind is not None and (ahead is None or behind < ahead):
            for (k, idx) in faces:
                flip[k] = c
            turned_stops += 1
            stops[-1] = (c, a, -front, stops[-1][3], stops[-1][4])

    # the benches (Furniture_Wood + Furniture_Steel) and the bins (Furniture_SteelGreen)
    bench_faces = by_obj.get("Furniture_Wood", []) + by_obj.get("Furniture_Steel", [])
    benches = components(pV, bench_faces)
    bins = components(pV, by_obj.get("Furniture_SteelGreen", []))
    face_idx = {k: idx for (k, idx) in bench_faces + by_obj.get("Furniture_SteelGreen", [])}
    def in_stop(c):
        for (sc, a, f, hl, hd) in stops:
            r = c - sc
            if abs(r @ a) < hl + 0.3 and abs(r @ f) < hd + 0.5:
                return True
        return False
    turned = removed = 0
    for comp in benches:
        P = pV[sorted({v for k in comp for v in face_idx[k]})]
        c = (P[:, [0, 2]].min(axis=0) + P[:, [0, 2]].max(axis=0)) / 2
        if in_stop(c) or lonely(c):
            drop.update(comp)
            removed += 1
            continue
        back = P[P[:, 1] > 0.5][:, [0, 2]]
        seat = P[(P[:, 1] > 0.38) & (P[:, 1] < 0.5)][:, [0, 2]]
        if len(back) == 0 or len(seat) == 0:
            continue
        f = seat.mean(axis=0) - back.mean(axis=0)
        if np.linalg.norm(f) < 1e-3:
            continue
        f /= np.linalg.norm(f)
        if look(c, -f) > look(c, f) + 0.3:
            for k in comp:
                flip[k] = c
            turned += 1
    for comp in bins:
        P = pV[sorted({v for k in comp for v in face_idx[k]})]
        c = (P[:, [0, 2]].min(axis=0) + P[:, [0, 2]].max(axis=0)) / 2
        if in_stop(c) or lonely(c):
            drop.update(comp)
            removed += 1
    print(f"  {len(benches)} benches: {turned} turned around; {turned_stops} of {len(stops)} bus stops turned; "
          f"{removed} benches / bins taken out (in a bus stop, or far from any pavement)")

    # rewrite: the turned faces get their own (turned) vertices and normals, appended at the end
    nv = sum(1 for l in lines if l.startswith("v "))
    nvn = sum(1 for l in lines if l.startswith("vn "))
    vn = [[float(a) for a in l.split()[1:4]] for l in lines if l.startswith("vn ")]
    new_v, new_vn = [], []
    vmap, nmap = {}, {}
    out = []
    fi = -1
    for line in lines:
        if line.startswith("f "):
            fi += 1
            if fi in drop:
                continue
            if fi in flip:
                c = flip[fi]
                parts = []
                for t in line.split()[1:]:
                    a = t.split("/")
                    v = int(a[0]) - 1
                    key = (v, round(c[0], 3), round(c[1], 3))
                    if key not in vmap:
                        p = pV[v]
                        new_v.append((2 * c[0] - p[0], p[1], 2 * c[1] - p[2]))
                        vmap[key] = nv + len(new_v)
                    a[0] = str(vmap[key])
                    if len(a) > 2 and a[2]:
                        n = int(a[2]) - 1
                        if n not in nmap:
                            q = vn[n]
                            new_vn.append((-q[0], q[1], -q[2]))
                            nmap[n] = nvn + len(new_vn)
                        a[2] = str(nmap[n])
                    parts.append("/".join(a))
                line = "f " + " ".join(parts)
        out.append(line)
    # every v / vt / vn first (the old ones in their order, then the new ones: the old indices stay right), then the
    # objects and their faces (a face never refers to a vertex written after it)
    vs = [l for l in out if l.startswith("v ")] + ["v %.4f %.4f %.4f" % p for p in new_v]
    vts = [l for l in out if l.startswith("vt ")]
    vns = [l for l in out if l.startswith("vn ")] + ["vn %.4f %.4f %.4f" % p for p in new_vn]
    head = [l for l in out if l.startswith("mtllib") or l.startswith("#")]
    body = [l for l in out if l and not l.startswith(("v ", "vt ", "vn ", "mtllib", "#"))]
    out = head + vs + vts + vns + body
    open(PROPS, "w", encoding="utf-8").write("\n".join(out) + "\n")
    print("wrote", PROPS)


if __name__ == "__main__":
    main()
