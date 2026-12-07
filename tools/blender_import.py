"""Imports the whole map into Blender, every object where the program draws it.

In Blender: Scripting tab -> Open -> tools/blender_import.py -> Run Script (a new, empty scene is best; the import
takes a minute or two). Move / turn the objects of the collections "layout", "props" and "trees", then run
tools/blender_export.py: it writes their positions back into the files the program reads.

  layout  the big models (models/layout.txt): Genex, Satu Mare, Panorama, Motherland, Romanita, the power plant,
          Duga, Pripyat, the ferris wheel, Palatul Telefoanelor; the 16 street lamps that light the scene at night
          and the floodlights (each with its target, an empty under it). Move the empty that holds a model (its
          name), not the meshes inside it; turn it around the vertical axis only (Z in Blender).
  props   the parked cars and the street lamps that only glow (models/city/props.txt)
  trees   the 3D trees near the tour path (models/trees/trees_near.txt)
  static  the terrain, the water, the town's buildings and streets, the far trees: shown for reference, but they are
          baked in their files (moving them changes nothing); tools/details.py places the details around the
          buildings (ivy, garages, bus stops...) where the buildings were
The ground was flattened where the buildings stood first (tools/gen_world.py): a building moved far away stands on
uneven ground. Blender is Z up, the program Y up: a point (x, y, z) of the program is (x, -z, y) in Blender.
"""
import math
import os

import bpy

PROJECT = r""            # the project folder (the one with models/); empty: the folder above this script
IMPORT_DETAILS = False   # models/details (benches, garages, balconies...): 37 MB, slow; for reference only
USE_LOD = True           # the simplified models of Motherland, the power plant, Duga, Pripyat (lighter in Blender)


def project_dir():
    """PROJECT if set, else the first folder with models/layout.txt going up from this script's folder"""
    if PROJECT:
        return PROJECT
    starts = []
    space = getattr(bpy.context, "space_data", None)
    text = getattr(space, "text", None)   # the script run from Blender's text editor
    if text is not None and text.filepath:
        starts.append(bpy.path.abspath(text.filepath))
    starts += [bpy.path.abspath(t.filepath) for t in bpy.data.texts if t.filepath]
    starts.append(os.path.abspath(__file__))
    for s in starts:
        d = os.path.dirname(s)
        while True:
            if os.path.isfile(os.path.join(d, "models", "layout.txt")):
                return d
            up = os.path.dirname(d)
            if up == d:
                break
            d = up
    raise RuntimeError("models/layout.txt not found: set PROJECT at the top of the script to the project folder")


ROOT = project_dir()
M = lambda *p: os.path.join(ROOT, "models", *p)


def to_blender(x, y, z):
    return (x, -z, y)


def collection(name):
    c = bpy.data.collections.get(name)
    if c is None:
        c = bpy.data.collections.new(name)
        bpy.context.scene.collection.children.link(c)
    return c


def import_obj(path, coll):
    """the objects of an OBJ file (Y up, -Z forward: the program's axes), moved into coll"""
    before = set(bpy.data.objects)
    if hasattr(bpy.ops.wm, "obj_import"):
        bpy.ops.wm.obj_import(filepath=path, forward_axis="NEGATIVE_Z", up_axis="Y")
    else:   # Blender < 3.3
        bpy.ops.import_scene.obj(filepath=path, axis_forward="-Z", axis_up="Y")
    new = [o for o in bpy.data.objects if o not in before]
    for o in new:
        for c in list(o.users_collection):
            c.objects.unlink(o)
        coll.objects.link(o)
    return new


def joined(objects, name):
    """one object from the objects of an OBJ file (for the copies of a prop)"""
    if len(objects) == 1:
        objects[0].name = name
        return objects[0]
    bpy.ops.object.select_all(action="DESELECT")
    for o in objects:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objects[0]
    bpy.ops.object.join()
    objects[0].name = name
    return objects[0]


def empty(name, coll, display="PLAIN_AXES", size=5.0):
    e = bpy.data.objects.new(name, None)
    e.empty_display_type = display
    e.empty_display_size = size
    coll.objects.link(e)
    return e


def parent(children, to, offset=(0.0, 0.0, 0.0)):
    for o in children:
        o.parent = to
        o.matrix_parent_inverse.identity()
        o.location = offset


def read_lines(path):
    out = []
    for line in open(path, encoding="utf-8"):
        line = line.strip()
        if line and not line.startswith("#"):
            out.append(line.split())
    return out


def main():
    print("importing the map from", ROOT)
    static, layout, props, trees = collection("static"), collection("layout"), collection("props"), collection("trees")
    hidden = collection("templates")   # the meshes the props and the trees share (hidden at the end)

    # --- baked in place
    for path in [M("terrain", "terrain.obj"), M("terrain", "water.obj"), M("city", "city_north.obj"),
                 M("city", "city_south.obj"), M("city", "city_props.obj"), M("trees", "trees.obj")] + \
            ([M("details", "objects.obj"), M("details", "decals.obj")] if IMPORT_DETAILS else []):
        print(" ", path)
        import_obj(path, static)

    # --- the big models: an empty each, the meshes under it
    files = {
        "satu_mare": [("satu_mare", "satu_mare.obj")],
        "genex": [("genex", "genex.obj")],
        "panorama": [("panorama", "panorama.obj")],
        "motherland": [("motherland", "motherland_lod.obj" if USE_LOD else "motherland.obj")],
        "romanita": [("romanita", "romanita.obj")],
        "power_plant": [("power_plant", "power_plant_lod.obj" if USE_LOD else "power_plant.obj")],
        "duga": [("duga", "duga_lod.obj" if USE_LOD else "duga.obj")],
        "pripyat": [("pripyat", "pripyat_blocks_lod.obj" if USE_LOD else "pripyat_blocks.obj")],
        "ferris_wheel": [("ferris_wheel", "ferris_support.obj")],
        "telefoane": [("telefoane", "telefoane.obj")],
    }
    lamps, floods = [], []
    for row in read_lines(M("layout.txt")):
        kind, v = row[0], [float(x) for x in row[1:]]
        if kind == "lamp":
            lamps.append(v)
        elif kind == "floodlight":
            floods.append(v)
        elif kind in files:
            e = empty(kind, layout, "ARROWS", 20.0)
            e["layout"] = kind
            for folder, name in files[kind]:
                print(" ", folder, name)
                parent(import_obj(M(folder, name), layout), e)
            if kind == "genex":   # the restaurant on top (it turns in the program)
                parent(import_obj(M("genex", "genex_restaurant.obj"), layout), e, to_blender(-8.23, 107.88, 26.86))
            if kind == "ferris_wheel":
                parent(import_obj(M("ferris_wheel", "ferris_wheel.obj"), layout), e, to_blender(0.0, 14.63, 0.0))
            e.location = to_blender(*v[:3])
            e.rotation_euler = (0.0, 0.0, math.radians(v[3]))

    # --- street lamps (light) and floodlights
    lamp_template = joined(import_obj(M("lamp_post", "lamp_post.obj"), hidden), "lamp_post")
    for i, v in enumerate(lamps):
        o = lamp_template.copy()
        o.name = f"light_lamp.{i:03d}"
        o["layout"] = "lamp"
        layout.objects.link(o)
        o.location = to_blender(*v)
    flood_template = joined(import_obj(M("floodlight", "floodlight.obj"), hidden), "floodlight")
    for i, v in enumerate(floods):
        o = flood_template.copy()
        o.name = f"floodlight.{i:03d}"
        o["layout"] = "floodlight"
        layout.objects.link(o)
        o.location = to_blender(*v[:3])
        t = empty(f"floodlight_target.{i:03d}", layout, "SPHERE", 1.5)
        t["layout"] = "floodlight_target"
        t["of"] = o.name
        t.location = to_blender(*v[3:6])

    # --- props: parked cars and glowing lamps (copies that share one mesh)
    car_template = joined(import_obj(M("cars", "car_white.obj"), hidden), "car")
    for i, row in enumerate(read_lines(M("city", "props.txt"))):
        if row[0] == "lamp":
            o, (x, y, z, yaw) = lamp_template.copy(), [float(a) for a in row[1:5]]
            o["model"] = -1
        else:
            o, (x, y, z, yaw) = car_template.copy(), [float(a) for a in row[2:6]]
            o["model"] = int(row[1])
        o.name = f"{row[0]}.{i:03d}"
        o["prop"] = row[0]
        props.objects.link(o)
        o.location = to_blender(x, y, z)
        o.rotation_euler = (0.0, 0.0, math.radians(yaw))

    # --- the 3D trees near the tour path
    templates = {}
    for i, row in enumerate(read_lines(M("trees", "trees_near.txt"))):
        species = row[0]
        if species not in templates:
            templates[species] = joined(import_obj(M("trees", f"tree_{species}.obj"), hidden), f"tree_{species}")
        x, y, z, yaw, scale = [float(a) for a in row[1:6]]
        o = templates[species].copy()
        o.name = f"tree_{species}.{i:03d}"
        o["tree"] = species
        trees.objects.link(o)
        o.location = to_blender(x, y, z)
        o.rotation_euler = (0.0, 0.0, math.radians(yaw))
        o.scale = (scale, scale, scale)

    hidden.hide_viewport = True
    hidden.hide_render = True
    # the map is 2 km wide: see all of it
    for area in (bpy.context.screen.areas if bpy.context.screen else []):
        if area.type == "VIEW_3D":
            area.spaces[0].clip_end = 5000.0
    print("done")


main()
