"""New apartment blocks in the biggest empty yards of the town: copies of blocks already there, with their lit windows.

usage: python tools/infill.py        (from the project folder; needs numpy, scipy, Pillow; paths.py next to it)
       before tools/paths.py (it links the new entrances) and tools/details.py

  - the empty ground: grass in the town, nothing on it (the terrain's other surfaces, the buildings, the props, the
    landmarks), inside a block of streets (a road in all four directions); not in the yards of the school, the
    polyclinic, the kindergarten, the church, nor in the parks
  - in the biggest empty spots, one after the other: a 5-storey block (a copy of Auto09, 50 x 16 m) along the longer
    way of the spot, or a 9-storey tower (a copy of Auto04, 26 x 28 m) where the block doesn't fit, 9 m of grass kept
    all round it
  - each copy baked into city_north.obj / city_south.obj (objects Infill<k>_<material>, between the markers, made again
    at every run), its lit windows into city_lights.obj; the trees under it taken out
"""
import math
import os
import re

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage

from paths import read_obj, read_layout, M, clear_trees

MARK = "# --- infill.py: new blocks in the empty yards (made again at every run) ---"
X0, Z0, X1, Z1 = -480.0, -430.0, 680.0, 900.0
R = 1.0
NX, NZ = int((X1 - X0) / R), int((Z1 - Z0) / R)
MARGIN = 9.0
MAX_BLOCKS = 7
TEMPLATES = {"slab": "Auto09", "tower": "Auto04"}
# no new block in these yards (x0, x1, z0, z1): the school, the polyclinic, the kindergarten, the church, the market,
# the park around the lake, the plaza of Romanita, the playground yard, the hotel / culture house / office
KEEP_FREE = [(-90, 40, 260, 420), (160, 260, 670, 770), (330, 410, 395, 450), (-200, -120, 730, 800),
             (-260, -160, 260, 340), (-300, -120, 365, 560), (105, 290, 180, 385), (5, 95, 465, 525),
             (150, 560, 80, 180)]


def strip_marked(lines):
    if MARK in lines:
        a = lines.index(MARK)
        b = a + 1
        while b < len(lines) and not lines[b].startswith("# --- "):
            b += 1
        lines = lines[:a] + lines[b:]
    while lines and lines[-1] == "":
        lines.pop()
    return lines


def to_px(x, z):
    return ((x - X0) / R, (z - Z0) / R)


def occupancy():
    """-> (empty: grass with nothing on it, road)"""
    def raster():
        img = Image.new("L", (NX, NZ), 0)
        return img, ImageDraw.Draw(img)
    def tri(d, T):
        d.polygon([to_px(p[0], p[2]) for p in T], fill=1, outline=1)
    tV, tF = read_obj(M("terrain", "terrain.obj"))
    gimg, gd = raster()
    himg, hd = raster()
    rimg, rd = raster()
    for (o, m, idx) in tF:
        P = tV[idx]
        if P[:, 0].max() < X0 or P[:, 0].min() > X1 or P[:, 2].max() < Z0 or P[:, 2].min() > Z1:
            continue
        for k in range(1, len(idx) - 1):
            T = tV[[idx[0], idx[k], idx[k + 1]]]
            if o.startswith("Ground_"):
                if abs(T[:, 1].mean()) < 1.0 and m in ("GGrass", "GForest", "GMudLeaves"):
                    tri(gd, T)
            else:
                tri(hd, T)
                if m in ("GAsphalt", "GRoad"):
                    tri(rd, T)
    for part in ("city_north", "city_south", "city_props"):
        V, F = read_obj(M("city", part + ".obj"))
        for (o, m, idx) in F:
            for k in range(1, len(idx) - 1):
                T = V[[idx[0], idx[k], idx[k + 1]]]
                if T[:, 1].min() < 4.0:
                    tri(hd, T)
    places, _ = read_layout()
    for name, path in (("satu_mare", "satu_mare/satu_mare.obj"), ("genex", "genex/genex.obj"),
                       ("telefoane", "telefoane/telefoane.obj"), ("romanita", "romanita/romanita.obj"),
                       ("motherland", "motherland/motherland.obj")):
        if name in places:
            V, F = read_obj(M(path), places[name])
            for (o, m, idx) in F:
                for k in range(1, len(idx) - 1):
                    tri(hd, V[[idx[0], idx[k], idx[k + 1]]])
    for (x0, x1, z0, z1) in KEEP_FREE:
        hd.rectangle((to_px(x0, z0), to_px(x1, z1)), fill=1)
    return np.array(gimg).astype(bool) & ~np.array(himg).astype(bool), np.array(rimg).astype(bool)


def enclosed(road, i, j, far=260):
    for di, dj in ((1, 0), (-1, 0), (0, 1), (0, -1)):
        ok = False
        for s in range(1, int(far / R)):
            ii, jj = i + di * s, j + dj * s
            if not (0 <= ii < NZ and 0 <= jj < NX):
                break
            if road[ii, jj]:
                ok = True
                break
        if not ok:
            return False
    return True


def fits(empty, cx, cz, hx, hz):
    """the rectangle (half sizes hx, hz) plus MARGIN all empty?"""
    i0, j0 = int((cz - hz - MARGIN - Z0) / R), int((cx - hx - MARGIN - X0) / R)
    i1, j1 = int((cz + hz + MARGIN - Z0) / R), int((cx + hx + MARGIN - X0) / R)
    if i0 < 0 or j0 < 0 or i1 >= NZ or j1 >= NX:
        return False
    return bool(empty[i0:i1 + 1, j0:j1 + 1].all())


def read_objects(path):
    """-> (lines, v, vt, vn arrays of the lines, objects: name -> [(material, [face tokens])])"""
    lines = open(path, encoding="utf-8", errors="ignore").read().split("\n")
    v, vt, vn, objs = [], [], [], {}
    cur, mat = None, None
    for line in lines:
        if line.startswith("v "):
            v.append([float(a) for a in line.split()[1:4]])
        elif line.startswith("vt "):
            vt.append([float(a) for a in line.split()[1:3]])
        elif line.startswith("vn "):
            vn.append([float(a) for a in line.split()[1:4]])
        elif line.startswith("o "):
            cur = line[2:].strip()
        elif line.startswith("usemtl"):
            mat = line.split()[1]
        elif line.startswith("f ") and cur is not None:
            # absolute indices at this point (negative ones made absolute)
            toks = []
            for t in line.split()[1:]:
                a = t.split("/")
                iv = int(a[0]); iv = iv if iv > 0 else len(v) + iv + 1
                it = int(a[1]) if len(a) > 1 and a[1] else 0
                it = it if it >= 0 else len(vt) + it + 1
                inn = int(a[2]) if len(a) > 2 and a[2] else 0
                inn = inn if inn >= 0 else len(vn) + inn + 1
                toks.append((iv, it, inn))
            objs.setdefault(cur, []).append((mat, toks))
    return lines, np.array(v), np.array(vt) if vt else np.zeros((1, 2)), np.array(vn) if vn else np.zeros((1, 3)), objs


def copy_block(objs_by_name, v, vt, vn, prefix, new_prefix, transform, rot):
    """the faces of the objects named prefix_*: their vertices transformed -> lines (relative indices)"""
    out_v, out_t, out_n, faces = [], [], [], []
    for name, fl in objs_by_name.items():
        if not name.startswith(prefix + "_"):
            continue
        suffix = name[len(prefix):]
        for mat, toks in fl:
            faces.append((new_prefix + suffix, mat, toks))
    vmap, tmap, nmap = {}, {}, {}
    for _, _, toks in faces:
        for (iv, it, inn) in toks:
            if iv not in vmap:
                vmap[iv] = len(out_v)
                out_v.append(transform(v[iv - 1]))
            if it and it not in tmap:
                tmap[it] = len(out_t)
                out_t.append(vt[it - 1])
            if inn and inn not in nmap:
                nmap[inn] = len(out_n)
                out_n.append(rot(vn[inn - 1]))
    lines = ["v %.4f %.4f %.4f" % tuple(p) for p in out_v]
    lines += ["vt %.5f %.5f" % tuple(t) for t in out_t]
    lines += ["vn %.4f %.4f %.4f" % tuple(n) for n in out_n]
    nv, nt, nn = len(out_v), len(out_t), len(out_n)
    by_obj = {}
    for obj, mat, toks in faces:
        by_obj.setdefault((obj, mat), []).append(toks)
    for (obj, mat), fl in by_obj.items():
        lines += ["o " + obj, "usemtl " + mat]
        for toks in fl:
            parts = []
            for (iv, it, inn) in toks:
                s = "%d" % (vmap[iv] - nv)
                s += "/" + ("%d" % (tmap[it] - nt) if it else "")
                if inn:
                    s += "/%d" % (nmap[inn] - nn)
                parts.append(s)
            lines.append("f " + " ".join(parts))
    return lines, len(faces)


def lit_faces(path, box, new_name, transform):
    """the lit windows of the template (city_lights.obj: the faces inside its box), moved -> lines"""
    lines, v, vt, vn, objs = read_objects(path)
    (x0, z0), (x1, z1) = box
    picked = []
    for name, fl in objs.items():
        for mat, toks in fl:
            P = v[[t[0] - 1 for t in toks]]
            c = P.mean(axis=0)
            if x0 - 0.6 < c[0] < x1 + 0.6 and z0 - 0.6 < c[2] < z1 + 0.6:
                picked.append((name, mat, toks))
    return picked, v, vt, vn


def main():
    print("reading...")
    for name in ("city_north", "city_south", "city_lights"):   # what this tool made last time: out first
        path = M("city", name + ".obj")
        lines = open(path, encoding="utf-8", errors="ignore").read().split("\n")
        if MARK in lines:
            open(path, "w", encoding="utf-8").write("\n".join(strip_marked(lines)) + "\n")
    empty, road = occupancy()
    dist = ndimage.distance_transform_edt(empty) * R
    # the templates: where they are, their box
    tmpl = {}
    for part in ("city_north", "city_south"):
        lines, v, vt, vn, objs = read_objects(M("city", part + ".obj"))
        lines = strip_marked(lines)
        for kind, name in TEMPLATES.items():
            ids = [t[0] for o, fl in objs.items() if o.startswith(name + "_") for _, toks in fl for t in toks]
            if ids:
                P = v[np.array(ids) - 1]
                tmpl[kind] = dict(part=part, name=name, lo=P.min(axis=0), hi=P.max(axis=0))
    print("templates:", {k: (t["name"], t["part"], (t["hi"] - t["lo"]).round(1)) for k, t in tmpl.items()})

    placed = []
    d = dist.copy()
    yy, xx = np.ogrid[:NZ, :NX]
    tries = 0
    while len(placed) < MAX_BLOCKS and tries < 60:
        tries += 1
        i, j = np.unravel_index(np.argmax(d), d.shape)
        r = d[i, j]
        if r < 22:
            break
        cx, cz = X0 + j * R, Z0 + i * R
        d[(yy - i) ** 2 + (xx - j) ** 2 <= (r / R) ** 2] = 0
        if not enclosed(road, i, j):
            continue
        choice = None
        for kind in ("slab", "tower"):
            t = tmpl[kind]
            sx, sz = (t["hi"] - t["lo"])[[0, 2]] / 2
            # the way the spot is longer: along x or along z (measured on the empty ground)
            ex = sum(1 for s in range(1, 120) if 0 <= j + s < NX and empty[i, j + s]) + \
                sum(1 for s in range(1, 120) if 0 <= j - s and empty[i, j - s])
            ez = sum(1 for s in range(1, 120) if 0 <= i + s < NZ and empty[i + s, j]) + \
                sum(1 for s in range(1, 120) if 0 <= i - s and empty[i - s, j])
            orders = [0, 90] if ex >= ez else [90, 0]
            for yaw in orders:
                hx, hz = (sx, sz) if yaw == 0 else (sz, sx)
                for (ox, oz) in ((0, 0), (6, 0), (-6, 0), (0, 6), (0, -6)):
                    if fits(empty, cx + ox, cz + oz, hx, hz):
                        choice = (kind, yaw, cx + ox, cz + oz, hx, hz)
                        break
                if choice:
                    break
            if choice:
                break
        if not choice:
            continue
        kind, yaw, cx, cz, hx, hz = choice
        placed.append(choice)
        i0, j0 = int((cz - hz - MARGIN - Z0) / R), int((cx - hx - MARGIN - X0) / R)
        i1, j1 = int((cz + hz + MARGIN - Z0) / R), int((cx + hx + MARGIN - X0) / R)
        empty[i0:i1 + 1, j0:j1 + 1] = False
        d[max(i0 - 20, 0):i1 + 20, max(j0 - 20, 0):j1 + 20] = 0
        print("  %s at (%.0f, %.0f), %d deg (the spot: %.0f m round)" % (kind, cx, cz, yaw, r))

    # writing: each copy into the part of the town it stands in
    adds = {"city_north": [], "city_south": []}
    lit = []
    clear = []
    for k, (kind, yaw, cx, cz, hx, hz) in enumerate(placed):
        t = tmpl[kind]
        c0 = (t["lo"] + t["hi"]) / 2
        a = math.radians(yaw)
        ca, sa = math.cos(a), math.sin(a)
        def transform(p, c0=c0, cx=cx, cz=cz, ca=ca, sa=sa):
            x, z = p[0] - c0[0], p[2] - c0[2]
            return (cx + x * ca + z * sa, p[1], cz - x * sa + z * ca)
        def rot(n, ca=ca, sa=sa):
            return (n[0] * ca + n[2] * sa, n[1], -n[0] * sa + n[2] * ca)
        part = "city_north" if cz < -20 else "city_south"
        lines, v, vt, vn, objs = read_objects(M("city", t["part"] + ".obj"))
        new_lines, nf = copy_block(objs, v, vt, vn, t["name"], "Infill%d" % k, transform, rot)
        adds[part].append((t["part"], new_lines))
        # its lit windows
        picked, lv, lvt, lvn = lit_faces(M("city", "city_lights.obj"), ((t["lo"][0], t["lo"][2]), (t["hi"][0], t["hi"][2])),
                                         "Infill%d" % k, transform)
        lit.append((picked, lv, lvt, lvn, transform, rot, "LitInfill%d" % k))
        clear.append([(cx - hx, cz), (cx + hx, cz)] if hx >= hz else [(cx, cz - hz), (cx, cz + hz)])
    for part in ("city_north", "city_south"):
        path = M("city", part + ".obj")
        lines = strip_marked(open(path, encoding="utf-8", errors="ignore").read().split("\n"))
        out = [MARK]
        for (src_part, new_lines) in adds[part]:
            out += new_lines
        if not adds[part]:
            out = []
        open(path, "w", encoding="utf-8").write("\n".join(lines + out) + "\n")
        # the materials of the copies made in the other part of the town
        mtl = M("city", part + ".mtl")
        have = set(re.findall(r"^newmtl (\S+)", open(mtl).read(), re.M))
        for (src_part, new_lines) in adds[part]:
            if src_part == part:
                continue
            src = open(M("city", src_part + ".mtl")).read()
            blocks = re.split(r"(?=^newmtl )", src, flags=re.M)
            need = {l.split()[1] for l in new_lines if l.startswith("usemtl")}
            extra = [b for b in blocks if b.startswith("newmtl ") and b.split()[1] in need and b.split()[1] not in have]
            if extra:
                with open(mtl, "a") as f:
                    f.write("\n" + "".join(extra))
                have |= {b.split()[1] for b in extra}
    # the lit windows
    path = M("city", "city_lights.obj")
    lines = strip_marked(open(path, encoding="utf-8", errors="ignore").read().split("\n"))
    out = [MARK] if any(p for p, *_ in lit) else []
    for (picked, lv, lvt, lvn, transform, rot, name) in lit:
        objs = {}
        for (o, mat, toks) in picked:
            objs.setdefault(name + "_" + o, []).append((mat, toks))
        new_lines, _ = copy_block({k_.replace(name + "_", "X_", 1): fl for k_, fl in objs.items()}, lv, lvt, lvn, "X",
                                  name, transform, rot)
        out += new_lines
    open(path, "w", encoding="utf-8").write("\n".join(lines + out) + "\n")
    if clear:
        clear_trees(clear, 12.0)
    print("wrote %d new blocks" % len(placed))


if __name__ == "__main__":
    main()
