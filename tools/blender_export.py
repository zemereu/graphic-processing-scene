"""Writes the positions of the objects moved in Blender back into the files the program reads.

In Blender, after tools/blender_import.py and your changes: Scripting tab -> Open -> tools/blender_export.py ->
Run Script. It writes:
  models/layout.txt           the big models, the street lamps that light the scene, the floodlights
  models/city/props.txt       the parked cars and the glowing lamps
  models/trees/trees_near.txt the 3D trees near the tour path
Only the objects the import made are written (custom properties "layout", "prop", "tree"); a copy made with
Shift+D (or Alt+D) keeps them, so it is written too, and a deleted one is left out. The models turn only around the
vertical axis (Z in Blender): a tilt is ignored. The program reads the files at start.
"""
import math
import os

import bpy

PROJECT = r""   # the project folder (the one with models/); empty: the folder above this script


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


def program(o):
    """position (program axes: y up) and yaw (degrees) of an object, in the world"""
    w = o.matrix_world
    x, y, z = w.translation
    yaw = math.degrees(w.to_euler("XYZ").z)
    return (x, z, -y), yaw


def fmt(v):
    return " ".join(f"{c:.2f}" for c in v)


def main():
    bpy.context.view_layer.update()   # the world matrices of what was just moved
    objects = sorted(bpy.data.objects, key=lambda o: o.name)

    # models/layout.txt
    lines = ["# Where the big models stand (Scene.cpp: loadLayout). Coordinates of the program: y up, meters.",
             "#   <name> x y z yaw                 a model (yaw: degrees around the vertical axis)",
             "#   lamp x y z                       a street lamp that lights the scene at night (max 16)",
             "#   floodlight x y z  tx ty tz       a floodlight (its head) and the point it is aimed at (max 4)",
             "# tools/blender_import.py shows them in Blender, tools/blender_export.py writes this file back."]
    targets = {o["of"]: o for o in objects if o.get("layout") == "floodlight_target"}
    models, lamps, floods = [], [], []
    for o in objects:
        kind = o.get("layout")
        if kind is None or kind == "floodlight_target":
            continue
        pos, yaw = program(o)
        if kind == "lamp":
            lamps.append(f"lamp {fmt(pos)}")
        elif kind == "floodlight":
            t = targets.get(o.name)
            target = program(t)[0] if t else (pos[0], pos[1] + 30.0, pos[2])
            floods.append(f"floodlight {fmt(pos)}  {fmt(target)}")
        else:
            models.append(f"{kind} {fmt(pos)} {yaw:.1f}")
    if len(lamps) > 16:
        print("warning: more than 16 lamps; the shader lights only 16")
    if len(floods) > 4:
        print("warning: more than 4 floodlights; the shader lights only 4")
    with open(M("layout.txt"), "w") as f:
        f.write("\n".join(lines + models + lamps + floods) + "\n")

    # models/city/props.txt
    lines = ["# lamp x y z yaw | car <model 0-3> x y z yaw  -  street lamps (glow only) and parked cars "
             "(Scene.cpp: loadCityProps)"]
    for o in objects:
        kind = o.get("prop")
        if kind is None:
            continue
        pos, yaw = program(o)
        if kind == "lamp":
            lines.append(f"lamp {fmt(pos)} {yaw:.1f}")
        else:
            lines.append(f"car {int(o.get('model', 0))} {fmt(pos)} {yaw:.1f}")
    with open(M("city", "props.txt"), "w") as f:
        f.write("\n".join(lines) + "\n")

    # models/trees/trees_near.txt
    lines = ["# species x y z yaw(deg) scale  -  full 3D trees near the tour path (Scene.cpp: loadNearTrees)"]
    for o in objects:
        species = o.get("tree")
        if species is None:
            continue
        pos, yaw = program(o)
        lines.append(f"{species} {fmt(pos)} {yaw % 360.0:.1f} {o.matrix_world.to_scale().x:.3f}")
    with open(M("trees", "trees_near.txt"), "w") as f:
        f.write("\n".join(lines) + "\n")
    print(f"written: {len(models)} models, {len(lamps)} lamps, {len(floods)} floodlights, "
          f"{len(lines) - 1} trees (models/layout.txt, city/props.txt, trees/trees_near.txt)")


main()
