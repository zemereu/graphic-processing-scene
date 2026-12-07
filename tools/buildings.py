"""Replaces procedural buildings of the town with downloaded models and prepares the downloaded props for details.py.

usage: python tools/buildings.py <folder with the unzipped downloads>
       then:  python tools/details.py      (the details around the buildings are placed again)
       (needs numpy, Pillow, trimesh and pymeshlab)

Run it once, on the town as tools/city_layout.py made it (it removes the procedural buildings it replaces):
  - the 9-storey blocks (62 m)     -> two "Soviet Panel Apartment House 3D" (GGBotNet, CC0) side by side
  - some 5-storey blocks (62 m)    -> "Soviet Panelki - Voxel Style" (My Name Is This, CC-BY 4.0)
  - the school                     -> "School from Moscow" (Mixazzz, CC0)
  - the polyclinic                 -> "Hospital (Medical Center) from Moscow" (Mixazzz, CC0)
  - the two rows of garages        -> "Soviet Garages Block (PSX)" (edmar_shppts, CC0), six blocks per row
Every copy is baked into city_north.obj / city_south.obj (one shape per building and material, like the rest of the
town: the colliders, the grass map and details.py work with them as with the others). The lit windows of the removed
buildings are taken out of city_lights.obj and the new buildings get their own: a copy of their window faces, a few
centimeters in front, with a texture where only the window panes are opaque (warm light), drawn glowing at night.

For details.py (models/details/<name>/<name>.obj, in a normalized frame):
  - busstop       "Old Soviet Bus Stop" (denlog, free)        length along X, open side towards +Z, ground at 0
  - metal_garage  "Soviet Metal Garage 3D" (GGBotNet, CC0)    width along X, door towards +Z, ground at 0
  - balcony       "Ussr balcony (Low poly)" (DOMNIN, CC-BY)   a unit box: X -0.5..0.5, Y 0..1, Z 0..1 (back at Z = 0)
"""
import math
import os
import random
import re
import shutil
import sys

import numpy as np
import pymeshlab
import trimesh
from PIL import Image

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
CITY = os.path.join(ROOT, "models", "city")
DETAILS = os.path.join(ROOT, "models", "details")
UP = np.array([0.0, 1.0, 0.0])
rng = random.Random(1972)


# ----------------------------------------------------------------------------------------------------------------
# the downloaded models, in a common frame: length along X, entrance towards +Z, centered, ground at y = 0
# ----------------------------------------------------------------------------------------------------------------

class Asset:
    def __init__(self, name, folder):
        self.name = name                 # also the prefix of its materials (no "_": details.py splits on it)
        self.folder = folder             # where its textures go
        self.parts = []                  # dict(mat, tex (file name), v, uv, f, window)
        self.textures = {}               # source path -> file name in folder
        self.lit = {}                    # material -> lit texture file name (only the window panes, opaque)

    def texture(self, img_or_path, key, max_size=1024, nearest=False):
        if key in self.textures:
            return self.textures[key]
        img = img_or_path if isinstance(img_or_path, Image.Image) else Image.open(img_or_path)
        img = img.convert("RGBA")
        if max(img.size) > max_size:
            img.thumbnail((max_size, max_size), Image.NEAREST if nearest else Image.LANCZOS)
        has_alpha = np.asarray(img)[..., 3].min() < 250
        name = f"{self.name.lower()}{len(self.textures)}." + ("png" if has_alpha or nearest else "jpg")
        os.makedirs(self.folder, exist_ok=True)
        (img if has_alpha else img.convert("RGB")).save(os.path.join(self.folder, name), quality=90)
        self.textures[key] = name
        return name

    def bounds(self):
        v = np.concatenate([p["v"] for p in self.parts])
        return v.min(axis=0), v.max(axis=0)


def scene_parts(path, node_filter=None):
    """the meshes of a glTF / OBJ file, world space: dict(node, mat, v, uv, f, img, col)"""
    sc = trimesh.load(path, force="scene", process=False)
    out = []
    for node in sc.graph.nodes_geometry:
        if node_filter and not node_filter(node):
            continue
        T, g = sc.graph[node]
        g = sc.geometry[g]
        if not hasattr(g, "faces") or len(g.faces) == 0:
            continue
        mat = getattr(g.visual, "material", None)
        img = getattr(mat, "baseColorTexture", None)
        if img is None:
            img = getattr(mat, "image", None)
        uv = getattr(g.visual, "uv", None)
        if uv is not None and len(uv) != len(g.vertices):
            uv = None
        col = np.array([0.8, 0.8, 0.8])
        c = getattr(mat, "baseColorFactor", None)
        if c is None:
            c = getattr(mat, "diffuse", None)
        if c is not None:
            c = np.array(c, float)[:3]
            col = c / 255.0 if c.max() > 1.0 else c
        out.append(dict(node=node, mat=str(getattr(mat, "name", "m")), v=trimesh.transform_points(g.vertices, T),
                        uv=None if uv is None else np.array(uv), f=np.array(g.faces), img=img, col=col))
    return out


def solid(color):
    rgb = tuple(int(255 * min(1.0, max(0.0, c)) + 0.5) for c in color)
    return Image.new("RGB", (8, 8), rgb)


def make_asset(name, folder, parts, mapping, scale, center_from=None, ground=None, windows=None, nearest=False):
    """mapping: (x, z) of the source -> (X, Z), one of the four turns: "id", "rot90" (X=-z, Z=x),
    "rot180" (X=-x, Z=-z), "rot270" (X=z, Z=-x); windows: regex of the materials with windows"""
    a = Asset(name, folder)
    turn = {"id": lambda v: v, "rot90": lambda v: np.stack([-v[:, 2], v[:, 1], v[:, 0]], 1),
            "rot180": lambda v: np.stack([-v[:, 0], v[:, 1], -v[:, 2]], 1),
            "rot270": lambda v: np.stack([v[:, 2], v[:, 1], -v[:, 0]], 1)}[mapping]
    for p in parts:
        v = turn(p["v"] * scale)
        if p["img"] is not None and p["uv"] is not None:
            tex = a.texture(p["img"], id(p["img"]) if not isinstance(p["img"], str) else p["img"], nearest=nearest)
            uv = p["uv"]
        else:
            tex = a.texture(solid(p["col"]), tuple(np.round(p["col"], 3)))
            uv = np.zeros((len(v), 2))
        safe = re.sub(r"[^A-Za-z0-9]", "", p["mat"])
        a.parts.append(dict(mat=safe, tex=tex, v=v, uv=uv, f=p["f"],
                            window=bool(windows and re.search(windows, p["mat"]))))
    allv = np.concatenate([p["v"] for p in a.parts])
    sel = allv if center_from is None else allv[center_from(allv)]
    c = (sel.min(axis=0) + sel.max(axis=0)) / 2.0
    y0 = allv[:, 1].min() if ground is None else ground * scale
    for p in a.parts:
        p["v"] = p["v"] - np.array([c[0], y0, c[2]])
    # one material per texture
    names = {}
    for p in a.parts:
        p["mat"] = names.setdefault((p["tex"], p["window"]), f"{name}{len(names)}")
    lo, hi = a.bounds()
    print(f"  {name}: {sum(len(p['f']) for p in a.parts)} triangles, size {np.round(hi - lo, 1)}")
    return a


def lit_texture(asset, tex, dark=0.28, per_pane=None, max_u=1.0):
    """a copy of a texture where only the window panes are kept (warm light, opaque) and the rest is transparent.
    per_pane None: every dark pixel is a pane (flat pixel-art windows); otherwise the panes are found as rectangles
    darker than the wall around them, and each one is lit with that probability"""
    from scipy import ndimage
    src = np.asarray(Image.open(os.path.join(asset.folder, tex)).convert("RGB")).astype(float) / 255.0
    lum = 0.3 * src[..., 0] + 0.59 * src[..., 1] + 0.11 * src[..., 2]
    if per_pane is None:
        pane = lum < dark
    else:
        h, w = lum.shape
        k = max(9, int(min(h, w) / 24) | 1)
        wall = ndimage.median_filter(lum, size=k)
        mask = ndimage.binary_closing(lum < wall - 0.12, structure=np.ones((3, 3)))
        labels, n = ndimage.label(mask)
        pane = np.zeros_like(mask)
        lo_size, hi_size = min(h, w) / 90.0, min(h, w) / 8.0
        for i, sl in enumerate(ndimage.find_objects(labels)):
            if sl is None:
                continue
            ph, pw = sl[0].stop - sl[0].start, sl[1].stop - sl[1].start
            fill = (labels[sl] == i + 1).sum() / float(ph * pw)
            if not (lo_size <= ph <= hi_size and lo_size <= pw <= hi_size and 0.45 < pw / ph < 2.2 and fill > 0.5):
                continue
            c = src[sl].reshape(-1, 3)
            if np.mean(c.max(axis=1) - c.min(axis=1)) > 0.12:   # glass is grey / bluish, not brick red
                continue
            if sl[1].stop > max_u * w:   # a part of the texture without windows (brick, stairwell)
                continue
            if rng.random() < per_pane:
                pane[sl[0].start + 1:sl[0].stop - 1, sl[1].start + 1:sl[1].stop - 1] = True
    shade = 0.8 + 0.2 * np.clip(lum / max(dark, 0.3), 0, 1)[..., None]
    rgba = np.zeros(src.shape[:2] + (4,), np.uint8)
    rgba[..., :3] = (np.array([255, 196, 120]) * shade).astype(np.uint8)
    rgba[..., 3] = pane * 255
    name = tex.rsplit(".", 1)[0] + "_lit.png"
    Image.fromarray(rgba).save(os.path.join(asset.folder, name))
    return name


def simplify_textured(v, f, uv, target):
    ms = pymeshlab.MeshSet()
    ms.add_mesh(pymeshlab.Mesh(vertex_matrix=v, face_matrix=f, v_tex_coords_matrix=uv))
    ms.compute_texcoord_transfer_vertex_to_wedge()
    ms.meshing_decimation_quadric_edge_collapse_with_texture(targetfacenum=int(target), preserveboundary=False,
                                                             preservenormal=True, optimalplacement=False)
    m = ms.current_mesh()
    wuv = m.wedge_tex_coord_matrix().reshape(-1, 3, 2)
    vv, ff = m.vertex_matrix(), m.face_matrix()
    # back to one uv per vertex: a vertex per face corner
    return vv[ff].reshape(-1, 3), np.arange(len(ff) * 3).reshape(-1, 3), wuv.reshape(-1, 2)


# ----------------------------------------------------------------------------------------------------------------
# the town's OBJ files
# ----------------------------------------------------------------------------------------------------------------

def read_objects(path):
    """-> vertices (n x 3), {object name: (material, [face vertex index lists])}"""
    V, objs, name = [], {}, None
    for line in open(path, encoding="utf-8", errors="ignore"):
        if line.startswith("v "):
            V.append([float(x) for x in line.split()[1:4]])
        elif line.startswith("o ") or line.startswith("g "):
            name = line[2:].strip()
            objs.setdefault(name, ["?", []])
        elif line.startswith("usemtl") and name:
            objs[name][0] = line.split()[1]
        elif line.startswith("f ") and name:
            objs[name][1].append([int(t.split("/")[0]) - 1 for t in line.split()[1:]])
    return np.array(V), objs


def footprint(V, faces_by_mtl):
    """center, main direction (unit, xz), length, width, bottom, top, entrance normal of a building"""
    idx = sorted({i for faces in faces_by_mtl.values() for f in faces for i in f})
    P = V[idx]
    xz = P[:, [0, 2]]
    m = xz.mean(axis=0)
    w, vec = np.linalg.eigh(np.cov((xz - m).T))
    d = vec[:, 1]
    e = np.array([-d[1], d[0]])
    u, s = (xz - m) @ d, (xz - m) @ e
    c = m + d * (u.min() + u.max()) / 2 + e * (s.min() + s.max()) / 2
    # the entrances: the painted doors / porches are on one long side
    doors = [V[f].mean(axis=0) for mtl, faces in faces_by_mtl.items() if mtl.startswith("Paint") for f in faces]
    side = 1.0
    if doors:
        side = 1.0 if np.mean([(p[[0, 2]] - c) @ e for p in doors]) >= 0 else -1.0
    n = e * side
    return dict(c=c, d=d, L=u.max() - u.min(), W=s.max() - s.min(), y0=P[:, 1].min(), y1=P[:, 1].max(),
                n=np.array([n[0], 0.0, n[1]]))


class Writer:
    """appends shapes (one material each) to an OBJ file"""

    def __init__(self, base_v, base_vt, base_vn):
        self.lines = []
        self.nv, self.nt, self.nn = base_v, base_vt, base_vn

    def shape(self, name, mtl, v, uv, f):
        if len(f) == 0:
            return
        fn = np.cross(v[f[:, 1]] - v[f[:, 0]], v[f[:, 2]] - v[f[:, 0]])
        fn /= np.maximum(np.linalg.norm(fn, axis=1, keepdims=True), 1e-12)
        L = self.lines
        L.append(f"o {name}\nusemtl {mtl}")
        L.extend(f"v {x:.4f} {y:.4f} {z:.4f}" for x, y, z in v)
        L.extend(f"vt {a:.4f} {b:.4f}" for a, b in uv)
        L.extend(f"vn {a:.3f} {b:.3f} {c:.3f}" for a, b, c in fn)
        for i, (a, b, c) in enumerate(f):
            n = self.nn + i + 1
            L.append(f"f {self.nv + a + 1}/{self.nt + a + 1}/{n} {self.nv + b + 1}/{self.nt + b + 1}/{n} "
                     f"{self.nv + c + 1}/{self.nt + c + 1}/{n}")
        self.nv += len(v)
        self.nt += len(uv)
        self.nn += len(f)


def counts(path):
    nv = nt = nn = 0
    for line in open(path, encoding="utf-8", errors="ignore"):
        if line.startswith("v "):
            nv += 1
        elif line.startswith("vt "):
            nt += 1
        elif line.startswith("vn "):
            nn += 1
    return nv, nt, nn


def rewrite(path, drop, extra_lines):
    """writes the file again without the faces of the objects in `drop` (a function of the object name and the
    face's vertices), followed by extra_lines"""
    out, name = [], None
    V = []
    for line in open(path, encoding="utf-8", errors="ignore"):
        if line.startswith("v "):
            V.append([float(x) for x in line.split()[1:4]])
        elif line.startswith("o ") or line.startswith("g "):
            name = line[2:].strip()
        elif line.startswith("f ") and drop(name, lambda l=line: np.array(
                [V[int(t.split("/")[0]) - 1] for t in l.split()[1:]])):
            continue
        out.append(line.rstrip("\n"))
    with open(path, "w") as f:
        f.write("\n".join(out + extra_lines) + "\n")


def place(asset, at, n, scale=1.0, y=0.0):
    """the asset's parts in world space: its X along cross(up, n), its Z along n"""
    n = n / np.linalg.norm(n)
    d = np.cross(UP, n)
    out = []
    for p in asset.parts:
        v = p["v"] * scale
        w = at[None, :] + v[:, [0]] * d + v[:, [1]] * UP + v[:, [2]] * n
        w[:, 1] += y
        out.append((p, w))
    return out


def lights_of(parts_world, asset, offset=0.04, per_face=None):
    """the window faces, moved a little in front of the wall, for the lit-windows model"""
    out = []
    for p, w in parts_world:
        if not p["window"] or p["mat"] not in asset.lit:
            continue
        f = p["f"]
        fn = np.cross(w[f[:, 1]] - w[f[:, 0]], w[f[:, 2]] - w[f[:, 0]])
        ln = np.linalg.norm(fn, axis=1)
        keep = ln > 1e-9
        fn[keep] /= ln[keep, None]
        keep &= np.abs(fn[:, 1]) < 0.3                       # walls only
        if per_face is not None:
            keep &= np.array([rng.random() < per_face for _ in range(len(f))])
        if not keep.any():
            continue
        ff = f[keep]
        vv = w[ff].reshape(-1, 3) + np.repeat(fn[keep], 3, axis=0) * offset
        uv = p["uv"][ff].reshape(-1, 2)
        out.append((asset.lit[p["mat"]], vv, uv, np.arange(len(vv)).reshape(-1, 3)))
    return out


def mtl_block(asset, folder_rel):
    lines = []
    for p in asset.parts:
        if any(l == f"newmtl {p['mat']}" for l in lines):
            continue
        lines += [f"newmtl {p['mat']}", "Ns 16", "Ka 1 1 1", "Kd 1 1 1", "Ks 0.3 0.3 0.3", "illum 2",
                  f"map_Kd {folder_rel}/{p['tex']}", "map_Ks spec_low.jpg", ""]
    return lines


def write_normalized(asset, path, credits):
    """a model in its normalized frame (details.py places it)"""
    w = Writer(0, 0, 0)
    for p in asset.parts:
        w.shape(p["mat"], p["mat"], p["v"], p["uv"], p["f"])
    name = os.path.splitext(os.path.basename(path))[0]
    with open(path, "w") as f:
        f.write(f"# normalized by tools/buildings.py\nmtllib {name}.mtl\n" + "\n".join(w.lines) + "\n")
    with open(os.path.splitext(path)[0] + ".mtl", "w") as f:
        f.write("\n".join(mtl_block(asset, ".")).replace("map_Ks spec_low.jpg", "map_Ks ../../city/spec_low.jpg"))
    with open(os.path.join(os.path.dirname(path), "CREDITS.txt"), "w") as f:
        f.write(credits)


# ----------------------------------------------------------------------------------------------------------------

def credits_of(src, fallback):
    lic = os.path.join(src, "license.txt")
    text = open(lic, encoding="utf-8", errors="replace").read().strip() if os.path.exists(lic) else fallback
    return text + "\n\nChanges for this project (tools/buildings.py): converted to OBJ, rescaled, turned and placed " \
                  "in the town; textures resized; lit windows made from the window panes.\n"


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return
    S = sys.argv[1]
    print("models:")
    # 9-storey panel block, one entrance (OBJ in decimeters, the window texture path is a Windows one)
    src = os.path.join(S, "Soviet_Panel_Apartment_House_3D")
    parts = scene_parts(os.path.join(src, "spah9lvl.obj"))
    for p in parts:
        p["img"] = os.path.join(src, "spah9lvl.png")
    panel9 = make_asset("Pnl9", os.path.join(CITY, "panel9"), parts, "id", 0.1,
                        center_from=lambda v: v[:, 2] < 0.5, windows=".")
    panel9.lit[panel9.parts[0]["mat"]] = lit_texture(panel9, panel9.parts[0]["tex"], dark=0.33, per_pane=0.4, max_u=0.8)
    for p in panel9.parts:
        panel9.lit[p["mat"]] = panel9.lit[panel9.parts[0]["mat"]]

    # 5-storey voxel-style panel block (only the day version)
    src = os.path.join(S, "soviet_panelki__voxel_style_apartment_buildings")
    parts = scene_parts(os.path.join(src, "scene.gltf"), lambda n: n.startswith("Apartment_"))
    panelki = make_asset("Vox", os.path.join(CITY, "panelki"), parts, "rot90", 1.0, ground=-5.2,
                         windows=r"^\d{3}", nearest=True)
    for p in panelki.parts:
        if p["window"] and p["mat"] not in panelki.lit:
            panelki.lit[p["mat"]] = lit_texture(panelki, p["tex"], dark=0.3)

    # school
    src = os.path.join(S, "school-from-moscow-lowpoly-building", "src")
    parts = scene_parts(os.path.join(src, "school_1195.obj"))
    school = make_asset("Sch", os.path.join(CITY, "school"), parts, "rot180", 1.0, ground=0.0,
                        windows=".")
    for p in school.parts:
        tex_src = p["tex"]
        if p["mat"] not in school.lit:
            school.lit[p["mat"]] = lit_texture(school, tex_src, dark=0.3, per_pane=0.5)

    # medical center (in place of the polyclinic): no lit windows (its panes are light)
    src = os.path.join(S, "hospital-medical-center-from-moscow", "src")
    medical = make_asset("Med", os.path.join(CITY, "medical"), scene_parts(os.path.join(src, "medzlujba.obj")),
                         "id", 1.0, ground=0.0)

    # row of garages
    src = os.path.join(S, "soviet_garages_block_psx")
    garages = make_asset("Gar", os.path.join(CITY, "garages"), scene_parts(os.path.join(src, "scene.gltf")),
                         "rot270", 1.0)

    # --- the props for details.py
    src = os.path.join(S, "old_soviet_bus_stop")
    parts = scene_parts(os.path.join(src, "Busstop310322.obj"))
    for p in parts:
        p["img"] = os.path.join(src, "Busstop310322.jpg")
    busstop = make_asset("BusStopModel", os.path.join(DETAILS, "busstop"), parts, "rot270", 1.0)
    write_normalized(busstop, os.path.join(DETAILS, "busstop", "busstop.obj"),
                     credits_of(src, "Old Soviet Bus Stop 3D Model by Loginovsky Denis (denlog), free model, "
                                     "https://www.renderhub.com/denlog/bus-stop15"))
    src = os.path.join(S, "SMGarage")
    parts = scene_parts(os.path.join(src, "SMGarage.obj"))
    for p in parts:
        p["img"] = os.path.join(src, "SMGarage.tga")
    metal = make_asset("MetalGarage", os.path.join(DETAILS, "metal_garage"), parts, "id", 6.0 / 79.3)
    write_normalized(metal, os.path.join(DETAILS, "metal_garage", "metal_garage.obj"),
                     credits_of(src, "Soviet Metal Garage 3D by GGBotNet, CC0, "
                                     "https://opengameart.org/content/soviet-metal-garage-3d"))
    src = os.path.join(S, "ussr_balcony_low_poly")
    parts = scene_parts(os.path.join(src, "scene.gltf"))
    for p in parts:   # 564 -> ~120 triangles: there are hundreds of them
        p["v"], p["f"], p["uv"] = simplify_textured(p["v"], p["f"], p["uv"], 120)
    balcony = make_asset("BalconyModel", os.path.join(DETAILS, "balcony"), parts, "rot90", 1.0)
    lo, hi = balcony.bounds()
    for p in balcony.parts:   # unit box, back at Z = 0
        p["v"] = (p["v"] - np.array([0.0, 0.0, lo[2]])) / np.array([hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2]])
    write_normalized(balcony, os.path.join(DETAILS, "balcony", "balcony.obj"), credits_of(src, ""))

    # --- the town
    print("town:")
    files = {part: os.path.join(CITY, part + ".obj") for part in ("city_north", "city_south")}
    removed = []                     # footprints whose lit windows go away
    new_lights = []                  # (material, v, uv, f)
    used_assets = {}
    for part, path in files.items():
        V, objs = read_objects(path)
        groups = {}
        for name, (mtl, faces) in objs.items():
            groups.setdefault(name.rsplit("_", 1)[0], {}).setdefault(mtl, []).extend(faces)
        nv, nt, nn = counts(path)
        w = Writer(nv, nt, nn)
        drop_names = set()
        k5 = 0
        for b, faces in sorted(groups.items()):
            fp = footprint(V, faces)
            height = fp["y1"] - fp["y0"]
            new = []
            if (b.startswith("Auto") or b.startswith("Block")) and abs(height - 30.1) < 0.3 and fp["L"] > 60:
                # 9 storeys: two panel blocks with one entrance each
                for s in (-1, 1):
                    at = np.array([fp["c"][0], fp["y0"], fp["c"][1]]) + np.array([fp["d"][0], 0, fp["d"][1]]) * s * 15.6
                    new.append((f"{b}{'ab'[s > 0]}", panel9, place(panel9, at, fp["n"])))
            elif (b.startswith("Auto") or b.startswith("Block")) and abs(height - 18.9) < 0.3 and fp["L"] > 60:
                k5 += 1
                if k5 % 3 == 1:   # one in three 5-storey blocks
                    at = np.array([fp["c"][0], fp["y0"], fp["c"][1]])
                    lo, hi = panelki.bounds()
                    new.append((b, panelki, place(panelki, at, fp["n"], scale=fp["L"] / (hi[0] - lo[0]))))
            elif b == "School":
                new.append((b, school, place(school, np.array([-25.0, 0.0, 320.5]), np.array([0.0, 0.0, 1.0]))))
            elif b == "Polyclinic":
                new.append((b, medical, place(medical, np.array([208.0, 0.0, 718.0]), np.array([0.0, 0.0, -1.0]))))
            elif b in ("Garages1", "Garages2"):
                n = np.array([0.0, 0.0, -1.0 if b == "Garages1" else 1.0])
                for k in range(6):
                    at = np.array([fp["c"][0] + (k - 2.5) * 13.0, fp["y0"], fp["c"][1]])
                    new.append((f"{b}x{k}", garages, place(garages, at, n)))
            if not new:
                continue
            drop_names.add(b)
            removed.append(fp)
            for name, asset, world in new:
                used_assets[asset.name] = asset
                for p, wv in world:
                    w.shape(f"{name}_{p['mat']}", p["mat"], wv, p["uv"], p["f"])
                if asset.lit:
                    new_lights += lights_of(world, asset, per_face=0.35 if asset is panelki else None)
            print(f"  {part}: {b} -> {', '.join(sorted({a.name for _, a, _ in new}))}")
        rewrite(path, lambda name, pts: name is not None and name.rsplit("_", 1)[0] in drop_names, w.lines)

    # their materials, in both .mtl files
    for part in files:
        mtl = os.path.join(CITY, part + ".mtl")
        text = open(mtl).read().split("# --- tools/buildings.py ---")[0].rstrip() + "\n\n# --- tools/buildings.py ---\n"
        for a in used_assets.values():
            text += "\n".join(mtl_block(a, os.path.basename(a.folder))) + "\n"
        open(mtl, "w").write(text)
    for a in used_assets.values():
        with open(os.path.join(a.folder, "CREDITS.txt"), "w") as f:
            f.write({"Pnl9": credits_of(os.path.join(S, "Soviet_Panel_Apartment_House_3D"),
                                        "Soviet Panel Apartment House 3D by GGBotNet, CC0, "
                                        "https://opengameart.org/content/soviet-panel-apartment-house-3d"),
                     "Vox": credits_of(os.path.join(S, "soviet_panelki__voxel_style_apartment_buildings"), ""),
                     "Sch": credits_of(S, "School from Moscow (lowpoly building) by Mixazzz (M. Khludeev), CC0, "
                                          "https://opengameart.org/node/173135"),
                     "Med": credits_of(S, "Hospital (Medical Center) from Moscow by Mixazzz (M. Khludeev), CC0, "
                                          "https://opengameart.org/user/135363"),
                     "Gar": credits_of(os.path.join(S, "soviet_garages_block_psx"), "")}[a.name])

    # the lit windows: out with the removed buildings', in with the new ones'
    def inside(pts):
        c = pts.mean(axis=0)
        for fp in removed:
            r = np.array([c[0], c[2]]) - fp["c"]
            u, s = r @ fp["d"], r @ np.array([-fp["d"][1], fp["d"][0]])
            if abs(u) < fp["L"] / 2 + 2.0 and abs(s) < fp["W"] / 2 + 2.0 and c[1] < fp["y1"] + 1.0:
                return True
        return False
    lpath = os.path.join(CITY, "city_lights.obj")
    w = Writer(*counts(lpath))
    for i, (mat, v, uv, f) in enumerate(new_lights):
        w.shape(f"Lit{i}_{re.sub(r'[^A-Za-z0-9]', '', mat)}", "Lit" + re.sub(r"[^A-Za-z0-9]", "", mat), v, uv, f)
    rewrite(lpath, lambda name, pts: name == "Lit_WindowLit" and inside(pts()), w.lines)
    lmtl = os.path.join(CITY, "city_lights.mtl")
    text = open(lmtl).read().split("# --- tools/buildings.py ---")[0].rstrip() + "\n\n# --- tools/buildings.py ---\n"
    seen = set()
    for a in used_assets.values():
        for tex in set(a.lit.values()):
            name = "Lit" + re.sub(r"[^A-Za-z0-9]", "", tex)
            if name in seen:
                continue
            seen.add(name)
            text += f"newmtl {name}\nNs 16\nKa 1 1 1\nKd 1 1 1\nKs 0.3 0.3 0.3\nillum 2\n" \
                    f"map_Kd {os.path.basename(a.folder)}/{tex}\nmap_Ks spec_low.jpg\n\n"
    open(lmtl, "w").write(text)
    print(len(removed), "buildings replaced,", len(new_lights), "lit window meshes")
    props_bus_stops()


def props_bus_stops():
    """the bus stops of city_props.obj (procedural shelters + an "ОСТАНОВКА" strip of city_signs.png) -> the
    downloaded shelter (models/details/busstop), open towards the road (the side the sign faced)"""
    path = os.path.join(CITY, "city_props.obj")
    V, objs = read_objects(path)
    VT = []
    for line in open(path, encoding="utf-8", errors="ignore"):
        if line.startswith("vt "):
            VT.append([float(x) for x in line.split()[1:3]])
    shelters = [V[i] for name in ("BusStop_Glass", "BusStop_Steel") if name in objs for f in objs[name][1] for i in f]
    if not shelters:
        print("  no procedural bus stops left in city_props.obj")
        return
    shelters = np.array(shelters)
    # the stop signs: faces of Signs whose texture is strip 11 of the 40 (counted from the top of the image)
    stop_signs = []
    face_lines = [l for l in open(path, encoding="utf-8", errors="ignore")]
    cur = None
    for l in face_lines:
        if l.startswith("o "):
            cur = l[2:].strip()
        elif l.startswith("f ") and cur == "Signs_Signs":
            t = [x.split("/") for x in l.split()[1:]]
            vv = np.mean([1.0 - VT[int(a[1]) - 1][1] for a in t])
            if int(vv * 40) == 11:
                P = np.array([V[int(a[0]) - 1] for a in t])
                n = np.cross(P[1] - P[0], P[2] - P[0])
                stop_signs.append((P.mean(axis=0), n / np.linalg.norm(n)))
    # one shelter per group of points (they are 5 m long, the stops are hundreds of meters apart)
    groups = []
    for p in shelters:
        for g in groups:
            if np.linalg.norm(g[0][[0, 2]] - p[[0, 2]]) < 8.0:
                g.append(p)
                break
        else:
            groups.append([p])
    model = scene_parts(os.path.join(DETAILS, "busstop", "busstop.obj"))
    nv, nt, nn = counts(path)
    w = Writer(nv, nt, nn)
    for k, g in enumerate(groups):
        g = np.array(g)
        c = (g.min(axis=0) + g.max(axis=0)) / 2
        sign = min(stop_signs, key=lambda s_: np.linalg.norm(s_[0][[0, 2]] - c[[0, 2]]))
        n = np.array([sign[1][0], 0.0, sign[1][2]])
        n /= np.linalg.norm(n)
        d = np.cross(UP, n)
        at = np.array([c[0], g[:, 1].min(), c[2]])
        for p in model:
            v = at + p["v"][:, [0]] * d + p["v"][:, [1]] * UP + p["v"][:, [2]] * n
            w.shape(f"BusStopM{k}_BusStopModel0", "BusStopModel0", v, p["uv"], p["f"])
    def drop(name, pts):
        if name in ("BusStop_Glass", "BusStop_Steel"):
            return True
        if name == "Signs_Signs":
            c = pts().mean(axis=0)
            return any(np.linalg.norm(c - s_[0]) < 0.6 for s_ in stop_signs)
        return False
    rewrite(path, drop, w.lines)
    mtl = os.path.join(CITY, "city_props.mtl")
    text = open(mtl).read().split("# --- tools/buildings.py ---")[0].rstrip()
    text += "\n\n# --- tools/buildings.py ---\nnewmtl BusStopModel0\nNs 16\nKa 1 1 1\nKd 1 1 1\nKs 0.3 0.3 0.3\n" \
            "illum 2\nmap_Kd ../details/busstop/busstopmodel0.jpg\nmap_Ks spec_low.jpg\n"
    open(mtl, "w").write(text)
    print(f"  city_props: {len(groups)} bus stops -> the downloaded shelter")


if __name__ == "__main__":
    if sys.argv[1:2] == ["--props"]:
        props_bus_stops()
    else:
        main()
