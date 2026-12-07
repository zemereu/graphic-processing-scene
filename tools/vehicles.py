"""Converts the downloaded vehicles (glTF from Sketchfab) to the OBJ models of models/vehicles/<name>/.

usage: python tools/vehicles.py <folder with the unzipped downloads>
       (needs numpy, Pillow, trimesh and pymeshlab; one sub-folder per download, as unzipped from Sketchfab)

For every vehicle:
  - only the outside is kept (the interior is behind opaque windows), and the mesh is simplified to a triangle budget
  - it is turned to face +X (like the Dacia, Scene.cpp: carMatrix), scaled to its real length, centered, wheels at y = 0
  - <name>.obj       the vehicle
    <name>_lights.obj the head- and taillights, a separate model so they can glow at night
  - the body paint is light grey: the program colors it per vehicle (materials named "...Paint", Mesh.paint)
  - the textures are made smaller (1024 px at most), the materials without one get a small one of their color
"""
import os
import re
import shutil
import sys

import numpy as np
import pymeshlab
import trimesh
from PIL import Image

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
OUT = os.path.join(ROOT, "models", "vehicles")

# source folder, which of its parts (regex on the node name, None = all), where its front is (+z / -z), real length,
# triangle budgets, which materials are removed / are paint / glass / lights (regex on the material name)
RIVA = dict(src="lada_zhiguli_riva", front="-z", budget=7000, drop=r"jig_focus",
            paint=r"_paint$", glass=r"winglass|jig_mirror", head=r"hl_glass|hl_light$|hl_lightbeam",
            tail=r"hl_backglass|hl_stop|hl_reverse",
            title="Lada Zhiguli Riva (VAZ 2103 / 2104 / 2105 / 2106 / 2107, VIS-2345)")
VEHICLES = {
    "vaz2103": dict(RIVA, part=r"03_", length=4.116),
    "vaz2104": dict(RIVA, part=r"04_", length=4.115),
    "vaz2105": dict(RIVA, part=r"05_", length=4.13),
    "vaz2106": dict(RIVA, part=r"06_", length=4.166),
    "vaz2107": dict(RIVA, part=r"07_", length=4.145),
    "vis2345": dict(RIVA, part=r"2345_", length=4.4, paint=r"2345_paint$"),
    "vaz2101": dict(src="vaz-2101_1970-1980", front="+z", length=4.073, budget=7000,
                    drop=r"^Interior|^Frame$", drop_node=r"^Object_96$|^Object_58$|^Object_94$",
                    paint=r"^Paint_body$", glass=r"^Windows_glass$", head=r"^Light$", tail=r"^Light$"),
    "vaz2107_taxi": dict(src="lada_vaz_2107", front="+z", length=4.145, budget=8000,
                         drop=r"^Interior$|^initialShadingGroup$", paint=None, glass=r"^Windows$",
                         head=r"^Details_Transparent$", tail=r"^Details_Transparent$"),
    "moskvich2141": dict(src="moskvich_2141_triangelated", front="+z", length=4.35, budget=7000,
                         drop=None, paint=r"^material$", glass=r"^\.005$", head=r"^\.009$", tail=r"^\.009$|^\.017$"),
    "gaz52": dict(src="gaz-52_base", front="-z", length=6.395, budget=7000, drop=None,
                  drop_node=r"steering|KPP|^Stop_|^Gas_|^Connect_|^Brush", paint=None, glass=None,
                  head_node=r"Front_light"),
    "ural4320": dict(src="ural_4320_cargo_truck", front="+z", length=7.366, budget=8000, drop=None,
                     paint=None, glass=r"^\.008$|^\.005$", head=r"^\.010$|^\.011$", tail=r"^\.021$"),
    "laz699": dict(src="laz-699_soviet_bus", front="?", length=10.2, budget=5000, drop=None,
                   paint=None, glass=None),
}


def load_parts(path):
    scene = trimesh.load(path, force="scene", process=False)
    parts = []
    for node in scene.graph.nodes_geometry:
        T, gname = scene.graph[node]
        g = scene.geometry[gname]
        if not isinstance(g, trimesh.Trimesh) or len(g.faces) == 0:
            continue
        mat = getattr(g.visual, "material", None)
        col = np.array([0.8, 0.8, 0.8, 1.0])
        tex = None
        if mat is not None:
            tex = getattr(mat, "baseColorTexture", None)
            c = getattr(mat, "baseColorFactor", None)
            if c is not None:
                c = np.array(c, dtype=float)
                col = c / 255.0 if c.max() > 1.0 else c
        uv = getattr(g.visual, "uv", None)
        if uv is not None and len(uv) != len(g.vertices):
            uv = None
        if uv is None:
            tex = None
        parts.append(dict(node=node, mat=str(getattr(mat, "name", "default")), v=trimesh.transform_points(g.vertices, T),
                          f=np.array(g.faces), uv=None if uv is None else np.array(uv), tex=tex, col=col))
    return parts


def matches(pattern, text):
    return pattern is not None and re.search(pattern, text) is not None


def corner_normals(v, f, crease_deg=45.0):
    """smooth normals per face corner, but not across edges sharper than crease_deg"""
    fn = np.cross(v[f[:, 1]] - v[f[:, 0]], v[f[:, 2]] - v[f[:, 0]])
    area = np.linalg.norm(fn, axis=1, keepdims=True)
    fnu = fn / np.maximum(area, 1e-12)
    # vertices at the same position are the same corner (the glTF splits them at the seams)
    key = np.round(v / 1e-4).astype(np.int64)
    _, vid = np.unique(key, axis=0, return_inverse=True)
    vid = vid.reshape(-1)
    corners = vid[f]                      # F x 3
    nverts = vid.max() + 1
    out = np.zeros((len(f), 3, 3))
    cos_crease = np.cos(np.radians(crease_deg))
    # for every vertex the list of faces around it
    order = np.argsort(corners.reshape(-1), kind="stable")
    flat = corners.reshape(-1)[order]
    starts = np.searchsorted(flat, np.arange(nverts + 1))
    for vi in range(nverts):
        idx = order[starts[vi]:starts[vi + 1]]
        if len(idx) == 0:
            continue
        faces = idx // 3
        ns = fnu[faces]
        weights = area[faces, 0]
        dots = ns @ ns.T
        acc = (dots >= cos_crease) * weights[None, :]
        sm = acc @ ns
        sm /= np.maximum(np.linalg.norm(sm, axis=1, keepdims=True), 1e-12)
        out[faces, idx % 3] = sm
    return out


def simplify(v, f, uv, target):
    """quadric edge collapse (course 09 - Models, mesh simplification); keeps the texture coordinates"""
    if len(f) <= target:
        return v, f, (uv[f] if uv is not None else None)
    ms = pymeshlab.MeshSet()
    if uv is not None:
        ms.add_mesh(pymeshlab.Mesh(vertex_matrix=v, face_matrix=f, v_tex_coords_matrix=uv))
        ms.compute_texcoord_transfer_vertex_to_wedge()
        ms.meshing_merge_close_vertices(threshold=pymeshlab.PercentageValue(0.01))
        ms.meshing_decimation_quadric_edge_collapse_with_texture(targetfacenum=int(target), preserveboundary=True, boundaryweight=2.0,
                                                                 preservenormal=True, planarquadric=True,
                                                                 optimalplacement=False, qualitythr=0.4)
        m = ms.current_mesh()
        wuv = m.wedge_tex_coord_matrix().reshape(-1, 3, 2)
        return m.vertex_matrix(), m.face_matrix(), wuv
    ms.add_mesh(pymeshlab.Mesh(vertex_matrix=v, face_matrix=f))
    ms.meshing_merge_close_vertices(threshold=pymeshlab.PercentageValue(0.01))
    ms.meshing_decimation_quadric_edge_collapse(targetfacenum=int(target), preserveboundary=True, boundaryweight=2.0,
                                                preservenormal=True, planarquadric=True, autoclean=True,
                                                optimalplacement=False, qualitythr=0.4)
    m = ms.current_mesh()
    return m.vertex_matrix(), m.face_matrix(), None


def simplify_lights(v, f, target):
    """geometry only, the seams welded"""
    ms = pymeshlab.MeshSet()
    ms.add_mesh(pymeshlab.Mesh(vertex_matrix=v, face_matrix=f))
    ms.meshing_merge_close_vertices(threshold=pymeshlab.PercentageValue(0.05))
    ms.meshing_decimation_quadric_edge_collapse(targetfacenum=int(target), preserveboundary=True, boundaryweight=1.5,
                                                preservenormal=True, planarquadric=True, autoclean=True,
                                                optimalplacement=False, qualitythr=0.3)
    m = ms.current_mesh()
    return m.vertex_matrix(), m.face_matrix()


class ObjWriter:
    def __init__(self):
        self.lines = []
        self.nv = self.nt = self.nn = 0

    def add(self, name, mat, v, f, cuv, cnorm):
        """cuv / cnorm: per face corner (F x 3 x 2 / F x 3 x 3)"""
        if len(f) == 0:
            return
        L = self.lines
        L.append(f"o {name}\nusemtl {mat}")
        L.extend(f"v {x:.4f} {y:.4f} {z:.4f}" for x, y, z in v)
        if cuv is None:
            cuv = np.zeros((len(f), 3, 2))
        uv = cuv.reshape(-1, 2)
        L.extend(f"vt {a:.4f} {b:.4f}" for a, b in uv)
        nn = cnorm.reshape(-1, 3)
        L.extend(f"vn {a:.3f} {b:.3f} {c:.3f}" for a, b, c in nn)
        for i, face in enumerate(f):
            L.append("f " + " ".join(f"{self.nv + face[k] + 1}/{self.nt + 3 * i + k + 1}/{self.nn + 3 * i + k + 1}"
                                     for k in range(3)))
        self.nv += len(v)
        self.nt += len(uv)
        self.nn += len(nn)

    def save(self, path, mtl):
        with open(path, "w") as out:
            out.write(f"# made by tools/vehicles.py\nmtllib {mtl}\n")
            out.write("\n".join(self.lines) + "\n")


def solid_texture(folder, color, name):
    path = os.path.join(folder, name)
    rgb = tuple(int(255 * min(1.0, max(0.0, c)) ** (1 / 2.2) + 0.5) for c in color[:3])
    Image.new("RGB", (4, 4), rgb).save(path)
    return name


def convert(name, cfg, src_root):
    src = os.path.join(src_root, cfg["src"])
    parts = load_parts(os.path.join(src, "scene.gltf"))
    if cfg.get("part"):
        parts = [p for p in parts if re.search(cfg["part"], p["node"])]
    parts = [p for p in parts if not matches(cfg.get("drop"), p["mat"]) and not matches(cfg.get("drop_node"), p["node"])]

    # orientation: front -> +X (rotation around Y), scale to the real length, centered, wheels on y = 0
    allv = np.concatenate([p["v"] for p in parts])
    angle = {"+z": np.pi / 2, "-z": -np.pi / 2}.get(cfg["front"], np.pi / 2)
    c, s = np.cos(angle), np.sin(angle)
    R = np.array([[c, 0, s], [0, 1, 0], [-s, 0, c]])
    rv = allv @ R.T
    scale = cfg["length"] / (rv[:, 0].max() - rv[:, 0].min())
    lo, hi = rv.min(0) * scale, rv.max(0) * scale
    shift = np.array([-(lo[0] + hi[0]) / 2, -lo[1], -(lo[2] + hi[2]) / 2])
    for p in parts:
        p["v"] = (p["v"] @ R.T) * scale + shift

    folder = os.path.join(OUT, name)
    if os.path.isdir(folder):
        shutil.rmtree(folder)
    os.makedirs(folder)
    for spec, value in (("spec_low.jpg", 40), ("spec_mid.jpg", 110), ("spec_high.jpg", 200)):
        Image.new("RGB", (4, 4), (value,) * 3).save(os.path.join(folder, spec))

    # one mesh per material (merged parts); the light parts are split off into the lights model
    groups = {}
    lights = {"Headlight": [], "Taillight": []}
    for p in parts:
        is_head = matches(cfg.get("head"), p["mat"]) or matches(cfg.get("head_node"), p["node"])
        is_tail = matches(cfg.get("tail"), p["mat"])
        if is_head or is_tail:
            # each face goes to the head- or the taillights by the end of the vehicle it is on
            front = p["v"][p["f"]].mean(axis=1)[:, 0] > 0
            for kind, sel in (("Headlight", front if is_head else np.zeros(len(front), bool)),
                              ("Taillight", ~front if is_tail else np.zeros(len(front), bool))):
                if sel.any():
                    lights[kind].append(dict(p, f=p["f"][sel]))
            continue
        tex_id = id(p["tex"]) if p["tex"] is not None else None
        key = (p["mat"], tex_id)
        groups.setdefault(key, []).append(p)

    mtl = []
    materials = {}

    def material(key, ps):
        mname, _ = key
        role = "Paint" if matches(cfg.get("paint"), mname) else ("Glass" if matches(cfg.get("glass"), mname) else "")
        safe = re.sub(r"[^A-Za-z0-9]", "", mname) or "m"
        mat = f"{name}_{safe}{role}"
        while mat in materials.values():
            mat += "x"
        p0 = ps[0]
        if role == "Glass":
            tex = solid_texture(folder, (0.02, 0.025, 0.03), f"{mat}.png")
            spec = "spec_high.jpg"
        elif p0["tex"] is not None:
            img = p0["tex"].convert("RGB")
            img.thumbnail((1024, 1024))
            if role == "Paint":
                # light grey with the dirt / details of the original: the program multiplies it by the paint color
                a = np.asarray(img).astype(float) / 255.0
                lum = (0.3 * a[..., 0] + 0.59 * a[..., 1] + 0.11 * a[..., 2]) ** 2.2
                lum = np.clip(lum / max(np.median(lum), 1e-3) * 0.85, 0, 1) ** (1 / 2.2)
                img = Image.fromarray((lum * 255).astype(np.uint8)).convert("RGB")
            tex = f"{mat}.jpg"
            img.save(os.path.join(folder, tex), quality=88)
            spec = "spec_high.jpg" if role == "Paint" else "spec_mid.jpg"
        else:
            col = np.array([0.85, 0.85, 0.85]) if role == "Paint" else p0["col"][:3]
            tex = solid_texture(folder, col, f"{mat}.png")
            bright = col.max()
            spec = "spec_high.jpg" if role == "Paint" or bright > 0.45 else ("spec_mid.jpg" if bright > 0.1 else "spec_low.jpg")
        mtl.append(f"newmtl {mat}\nNs 32\nKa 1 1 1\nKd 1 1 1\nKs 0.5 0.5 0.5\nillum 2\nmap_Kd {tex}\nmap_Ks {spec}\n")
        materials[key] = mat
        return mat

    total = sum(len(p["f"]) for ps in groups.values() for p in ps)
    for out_name, budget in ((name, cfg["budget"]),):   # (one model; a simplified copy was not worth it)
        w = ObjWriter()
        ratio = min(1.0, budget / max(total, 1))
        for key, ps in groups.items():
            mat = materials.get(key) or material(key, ps)
            # each part on its own (a wheel, a door...): the simplification keeps them whole
            vs, fs, uvs, n = [], [], [], 0
            textured = ps[0]["tex"] is not None and all(p["uv"] is not None for p in ps)
            for p in ps:
                target = max(len(p["f"]) * ratio, min(len(p["f"]), 12))
                pv, pf, puv = simplify(p["v"], p["f"], p["uv"] if textured else None, target)
                vs.append(pv)
                fs.append(pf + n)
                uvs.append(puv if puv is not None else np.zeros((len(pf), 3, 2)))
                n += len(pv)
            sv, sf, suv = np.concatenate(vs), np.concatenate(fs), np.concatenate(uvs)
            w.add(mat, mat, sv, sf, suv, corner_normals(sv, sf))
        w.save(os.path.join(folder, out_name + ".obj"), name + ".mtl")

    # the lights: one material each, a plain color (the glow at night is this color)
    w = ObjWriter()
    for kind, color in (("Headlight", (1.0, 0.93, 0.75)), ("Taillight", (0.75, 0.04, 0.02))):
        ps = lights[kind]
        if not ps:
            continue
        mat = f"{name}_{kind}"
        tex = solid_texture(folder, color, f"{mat}.png")
        mtl.append(f"newmtl {mat}\nNs 32\nKa 1 1 1\nKd 1 1 1\nKs 0.5 0.5 0.5\nillum 2\nmap_Kd {tex}\nmap_Ks spec_high.jpg\n")
        v = np.concatenate([p["v"] for p in ps])
        offs = np.cumsum([0] + [len(p["v"]) for p in ps[:-1]])
        f = np.concatenate([p["f"] + o for p, o in zip(ps, offs)])
        if len(f) > 300:
            v, f = simplify_lights(v, f, 300)
        w.add(mat, mat, v, f, None, corner_normals(v, f))
    w.save(os.path.join(folder, name + "_lights.obj"), name + ".mtl")
    with open(os.path.join(folder, name + ".mtl"), "w") as out:
        out.write("# made by tools/vehicles.py\n" + "\n".join(mtl))

    license_text = open(os.path.join(src, "license.txt"), encoding="utf-8", errors="replace").read().strip()
    with open(os.path.join(folder, "CREDITS.txt"), "w", encoding="utf-8") as out:
        out.write(license_text + "\n\nChanges for this project (tools/vehicles.py): converted from glTF to OBJ, "
                  "interior removed, simplified, rescaled to the real length, body paint made grey (colored by the "
                  "program), lights split into a separate model that glows at night, smaller textures\n")
    full = sum(1 for l in open(os.path.join(folder, name + ".obj")) if l.startswith("f "))
    lit = sum(1 for l in open(os.path.join(folder, name + "_lights.obj")) if l.startswith("f "))
    print(f"{name}: {total} -> {full} triangles, lights {lit}, size "
          f"{np.round(hi - lo, 2)}")


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return
    names = sys.argv[2:] or list(VEHICLES)
    for name in names:
        convert(name, VEHICLES[name], sys.argv[1])


if __name__ == "__main__":
    main()
