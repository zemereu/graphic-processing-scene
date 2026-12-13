"""Writes the traffic light models: models/traffic_light/traffic_light.obj (the pole and the box of the lights,
facing +X) and traffic_lamp.obj (one round lamp facing +X, drawn three times: red, amber, green).

usage: python traffic_light.py [folder]
"""
import math
import os
import sys


def box(x0, x1, y0, y1, z0, z1):
    """6 faces, each with its own normal and 0..1 texture coordinates"""
    faces = []
    c = [(x, y, z) for x in (x0, x1) for y in (y0, y1) for z in (z0, z1)]
    quads = [((0, 1, 3, 2), (-1, 0, 0)), ((4, 6, 7, 5), (1, 0, 0)), ((0, 4, 5, 1), (0, -1, 0)),
             ((2, 3, 7, 6), (0, 1, 0)), ((0, 2, 6, 4), (0, 0, -1)), ((1, 5, 7, 3), (0, 0, 1))]
    for q, n in quads:
        faces.append(([c[i] for i in q], n))
    return faces


def write(path, mtl, groups):
    lines = ["mtllib %s" % mtl]
    v = vt = vn = 0
    for name, material, faces in groups:
        lines += ["o %s" % name, "usemtl %s" % material]
        for corners, normal in faces:
            for p in corners:
                lines.append("v %.4f %.4f %.4f" % p)
            for uv in ((0, 0), (1, 0), (1, 1), (0, 1))[:len(corners)] if len(corners) == 4 else []:
                lines.append("vt %d %d" % uv)
            if len(corners) != 4:
                for p in corners:
                    lines.append("vt %.4f %.4f" % (0.5 + p[2] * 4, 0.5 + p[1] * 4))
            lines.append("vn %d %d %d" % normal)
            idx = [(v + i + 1, vt + i + 1, vn + 1) for i in range(len(corners))]
            for i in range(1, len(corners) - 1):   # a fan of triangles
                tri = (idx[0], idx[i], idx[i + 1])
                lines.append("f " + " ".join("%d/%d/%d" % t for t in tri))
            v += len(corners)
            vt += len(corners)
            vn += 1
    open(path, "w").write("\n".join(lines) + "\n")


def main():
    folder = sys.argv[1] if len(sys.argv) > 1 else "models/traffic_light"
    os.makedirs(folder, exist_ok=True)
    open(os.path.join(folder, "traffic_light.mtl"), "w").write(
        "newmtl Steel\nNs 32\nKa 1 1 1\nKd 0.35 0.37 0.35\nKs 0.4 0.4 0.4\nillum 2\nmap_Kd steel.jpg\n")
    pole = box(-0.07, 0.07, 0.0, 3.4, -0.07, 0.07)
    head = box(0.08, 0.4, 2.45, 3.35, -0.17, 0.17)
    write(os.path.join(folder, "traffic_light.obj"), "traffic_light.mtl", [("Pole", "Steel", pole + head)])

    # the lamp: an octagon in the YZ plane, facing +X; LampPaint so each instance gets its own color
    open(os.path.join(folder, "traffic_lamp.mtl"), "w").write(
        "newmtl LampPaint\nNs 64\nKa 1 1 1\nKd 1 1 1\nKs 0.8 0.8 0.8\nillum 2\nmap_Kd lamp.jpg\n")
    ring = [(0.0, 0.1 * math.sin(a * math.pi / 4), 0.1 * math.cos(a * math.pi / 4)) for a in range(8)][::-1]   # counter-clockwise seen from +X
    write(os.path.join(folder, "traffic_lamp.obj"), "traffic_lamp.mtl", [("Lamp", "LampPaint", [(ring, (1, 0, 0))])])
    print("wrote", folder)


if __name__ == "__main__":
    main()
