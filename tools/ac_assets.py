"""The air conditioning units for details.py, from "AC Air Conditioning Low Poly props" (Savy, CC-BY 4.0).

usage: python tools/ac_assets.py <folder of the unzipped download>      (needs numpy, Pillow, trimesh, pymeshlab;
       tools/buildings.py next to it), then python tools/details.py

  - ac_wall: the outdoor unit hung on a facade (under a window): a plain box 0.82 x 0.58 x 0.28 m (its front a crop of
    the download's photo texture), its back at Z = 0, the front towards +Z, its bottom at y = 0
  - ac_box: a condenser on the flat roofs, lying down, its fans on top (a crop of the download's photo of one), on two
    rails: 2.2 x 0.97 x 0.95 m, its back at Z = 0, standing at y = 0
Written to models/details/ac_wall/ and models/details/ac_box/ (normalized like the other downloaded details).
"""
import os
import sys

import numpy as np

from buildings import DETAILS, credits_of, make_asset, scene_parts, write_normalized


def wall_unit(src, credits):
    """the unit on the facades: a plain box (10 triangles: there are hundreds of them), its front one of the units of
    the download's photo texture, its sides the plain panel of that unit"""
    from PIL import Image
    folder = os.path.join(DETAILS, "ac_wall")
    os.makedirs(folder, exist_ok=True)
    atlas = Image.open(os.path.join(src, "textures", "TCom_Aircos0061_M_baseColor.jpeg")).convert("RGB")
    front = atlas.crop((447, 197, 638, 323)).resize((192, 128), Image.LANCZOS)
    side = atlas.crop((585, 205, 630, 315)).resize((64, 128), Image.LANCZOS)
    tex = Image.new("RGB", (256, 128))
    tex.paste(front, (0, 0))
    tex.paste(side, (192, 0))
    tex.save(os.path.join(folder, "acwall0.jpg"), quality=90)
    W, H, D = 0.82, 0.58, 0.28
    x0, x1 = -W / 2, W / 2
    fu, su = 0.75, (0.76, 0.99)    # the front's part of the texture, the side's
    quads = [  # (corners, uv)
        ([(x0, 0, D), (x1, 0, D), (x1, H, D), (x0, H, D)], [(0, 0), (fu, 0), (fu, 1), (0, 1)]),            # front
        ([(x1, 0, D), (x1, 0, 0), (x1, H, 0), (x1, H, D)], [(su[0], 0), (su[1], 0), (su[1], 1), (su[0], 1)]),  # right
        ([(x0, 0, 0), (x0, 0, D), (x0, H, D), (x0, H, 0)], [(su[0], 0), (su[1], 0), (su[1], 1), (su[0], 1)]),  # left
        ([(x0, H, D), (x1, H, D), (x1, H, 0), (x0, H, 0)], [(su[0], 0), (su[1], 0), (su[1], 1), (su[0], 1)]),  # top
        ([(x0, 0, 0), (x1, 0, 0), (x1, 0, D), (x0, 0, D)], [(su[0], 0), (su[1], 0), (su[1], 1), (su[0], 1)]),  # bottom
    ]
    lines = ["# tools/ac_assets.py: a box with a photo of a unit", "mtllib ac_wall.mtl"]
    for q, uv in quads:
        lines += ["v %.4f %.4f %.4f" % p for p in q]
    for q, uv in quads:
        lines += ["vt %.4f %.4f" % t for t in uv]
    lines += ["o ACWall", "usemtl ACWall0"]
    for k in range(len(quads)):
        a = 4 * k + 1
        lines.append("f %d/%d %d/%d %d/%d" % (a, a, a + 1, a + 1, a + 2, a + 2))
        lines.append("f %d/%d %d/%d %d/%d" % (a, a, a + 2, a + 2, a + 3, a + 3))
    open(os.path.join(folder, "ac_wall.obj"), "w").write("\n".join(lines) + "\n")
    open(os.path.join(folder, "ac_wall.mtl"), "w").write(
        "newmtl ACWall0\nNs 16\nKa 1 1 1\nKd 1 1 1\nKs 0.3 0.3 0.3\nillum 2\nmap_Kd ./acwall0.jpg\n"
        "map_Ks ../../city/spec_low.jpg\n")
    open(os.path.join(folder, "CREDITS.txt"), "w").write(credits)
    print("wrote ac_wall (a box, 10 triangles)")


def roof_unit(src, credits):
    """the unit on the flat roofs: a condenser lying down, its three fans on top (a crop of the download's photo of
    one), plain panels round it, on two steel rails that stand on the roof (18 triangles + the rails)"""
    from PIL import Image
    folder = os.path.join(DETAILS, "ac_box")
    os.makedirs(folder, exist_ok=True)
    photo = Image.open(os.path.join(src, "textures", "TCom_Aircos0137_M_baseColor.jpeg")).convert("RGB")
    fans = photo.crop((48, 222, 982, 468)).resize((512, 128), Image.LANCZOS)
    plain = photo.crop((120, 236, 300, 300)).resize((512, 96), Image.LANCZOS)
    rail = Image.new("RGB", (512, 32), (70, 72, 74))
    tex = Image.new("RGB", (512, 256))
    tex.paste(fans, (0, 0))
    tex.paste(plain, (0, 128))
    tex.paste(rail, (0, 224))
    tex.save(os.path.join(folder, "acbox0.jpg"), quality=90)
    L, D, H, F = 2.2, 0.95, 0.75, 0.22     # length (X), depth (Z), height of the box, of the rails under it
    v_fan, v_plain, v_rail = (1.0, 0.5), (0.48, 0.14), (0.11, 0.01)
    def box(x0, x1, y0, y1, z0, z1, top_v, side_v):
        q = []
        u = lambda a, b: [(0, a), (1, a), (1, b), (0, b)]
        q.append(([(x0, y1, z1), (x1, y1, z1), (x1, y1, z0), (x0, y1, z0)], u(top_v[1], top_v[0])))   # top
        q.append(([(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)], u(side_v[1], side_v[0])))  # front
        q.append(([(x1, y0, z0), (x0, y0, z0), (x0, y1, z0), (x1, y1, z0)], u(side_v[1], side_v[0])))  # back
        q.append(([(x1, y0, z1), (x1, y0, z0), (x1, y1, z0), (x1, y1, z1)], u(side_v[1], side_v[0])))  # right
        q.append(([(x0, y0, z0), (x0, y0, z1), (x0, y1, z1), (x0, y1, z0)], u(side_v[1], side_v[0])))  # left
        return q
    quads = box(-L / 2, L / 2, F, F + H, 0.0, D, v_fan, v_plain)
    for z in (0.12, D - 0.12):   # the two rails, the length of the box, on the roof
        quads += box(-L / 2 - 0.1, L / 2 + 0.1, 0.0, F, z - 0.05, z + 0.05, v_rail, v_rail)
    lines = ["# tools/ac_assets.py: a rooftop condenser", "mtllib ac_box.mtl"]
    for q, uv in quads:
        lines += ["v %.4f %.4f %.4f" % p for p in q]
    for q, uv in quads:
        lines += ["vt %.4f %.4f" % t for t in uv]
    lines += ["o ACBox", "usemtl ACBox0"]
    for k in range(len(quads)):
        a = 4 * k + 1
        lines.append("f %d/%d %d/%d %d/%d" % (a, a, a + 1, a + 1, a + 2, a + 2))
        lines.append("f %d/%d %d/%d %d/%d" % (a, a, a + 2, a + 2, a + 3, a + 3))
    open(os.path.join(folder, "ac_box.obj"), "w").write("\n".join(lines) + "\n")
    open(os.path.join(folder, "ac_box.mtl"), "w").write(
        "newmtl ACBox0\nNs 16\nKa 1 1 1\nKd 1 1 1\nKs 0.3 0.3 0.3\nillum 2\nmap_Kd ./acbox0.jpg\n"
        "map_Ks ../../city/spec_low.jpg\n")
    open(os.path.join(folder, "CREDITS.txt"), "w").write(credits)
    print("wrote ac_box (a condenser on rails, %d triangles)" % (2 * len(quads)))


def main():
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    src = sys.argv[1]
    gltf = os.path.join(src, "scene.gltf")
    credits = credits_of(src, "AC Air Conditioning Low Poly props, by Savy (sketchfab.com/SavyTheCreator), CC-BY 4.0")
    box = lambda node: "Aircos0137" in node
    wall_unit(src, credits)
    roof_unit(src, credits)
    for name, mat, keep, width in ():
        parts = scene_parts(gltf, keep)
        allv = np.concatenate([p["v"] for p in parts])
        scale = width / (allv[:, 0].max() - allv[:, 0].min())
        folder = os.path.join(DETAILS, name)
        os.makedirs(folder, exist_ok=True)
        asset = make_asset(mat, folder, parts, "id", scale)   # (its materials: no "_" in their names)
        # the back at Z = 0 (make_asset centers it in Z)
        zmin = min(p["v"][:, 2].min() for p in asset.parts)
        for p in asset.parts:
            p["v"] = p["v"] - np.array([0.0, 0.0, zmin])
        write_normalized(asset, os.path.join(folder, name + ".obj"), credits)
        print("wrote", name)


if __name__ == "__main__":
    main()
