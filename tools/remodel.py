"""The town's public buildings modelled again, with more to them (they were plain boxes with a grid on them).

usage: python tools/remodel.py      (from the project folder; needs numpy, Pillow), after tools/memorial_stairs.py and
       before tools/paths.py (it finds their entrances: the PConcrete landings) and tools/details.py

Each keeps its name and its letters (*_Signs, *_SignsBack: they stay where they were; the little plates by the doors
go); the rest of the old one is taken out of city_north.obj / city_south.obj (its faces commented out, "#remodel ",
put back at the next run) with its lit windows in city_lights.obj; the new one is written at the end of the file
(between the markers, made again at every run), its lit windows (groups of hours, like tools/window_groups.py) in
city_lights.obj. New textures: the mosaics, the church's plaster and blue domes, the post office's clock.
  - Hotel "Volga": a glass podium, the slab set back on it (ribbon windows, fins), mosaics on its ends
  - the office block: a glazed ground floor behind pilotis, eight floors in a deep concrete grid, a stair tower
  - the House of Culture: steps, a portico of tall columns, the glazed lobby, a mosaic, the stage's fly tower
  - the church, larger: a churchyard with a railing, the bell tower, the narthex, a cross-in-square with round
    gables, two porches, five onion domes (gold, blue with stars) on drums, the apse
  - the market: a hall under four concrete vaults with glazed ends, open stalls along its sides, a loading dock
  - the post office: two storeys, a glazed entrance pavilion, a clock tower with the radio mast
  - the cinema: a glazed foyer under a cantilevered roof, the ribbed hall behind it with a mosaic, exits
  - the department store: shop windows under a long canopy, fins over the upper floors, letters on steel frames,
    a mosaic, flags in front
  - the kindergarten: two storeys over coloured panels, two wings round a yard with a veranda, a mosaic
  - the filling station: a canopy with lights under it, two islands of pumps, the shop, the price pylon
"""
import math
import os
import random

import numpy as np
from PIL import Image, ImageDraw

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
CITY = os.path.join(ROOT, "models", "city")
MARK = "# --- remodel.py: the public buildings made again with more detail (made again at every run) ---"
CUT = "#remodel "
KEEP = ("Signs", "SignsBack")    # their own letters stay
GROUPS, STRIDE = 16, 128.0       # the lit windows' groups (basic.frag, tools/window_groups.py)
rng = random.Random(1961)


def newell(p):
    """the normal of a polygon (its area's direction), from its corners"""
    n = np.zeros(3)
    for i in range(len(p)):
        a, b = p[i], p[(i + 1) % len(p)]
        n += [(a[1] - b[1]) * (a[2] + b[2]), (a[2] - b[2]) * (a[0] + b[0]), (a[0] - b[0]) * (a[1] + b[1])]
    return n


class Builder:
    def __init__(self, prefix):
        self.prefix = prefix
        self.v, self.t, self.n, self.f = [], [], [], {}
        self.lit = []     # (corners, uv) of the lit windows

    def quad(self, mat, p, n, uv=None, scale=2.5):
        """a flat convex polygon (its corners in order), facing n; uv: given or from the world (scale m)"""
        p = [np.asarray(q, float) for q in p]
        n = np.asarray(n, float)
        if np.dot(newell(p), n) < 0:
            p = p[::-1]
            if uv is not None:
                uv = uv[::-1]
        if uv is None:
            ax = int(np.argmax(np.abs(n)))
            if ax == 1:
                uv = [(q[0] / scale, q[2] / scale) for q in p]
            else:   # along the wall (x or z, whichever the wall runs along), up
                h = abs(n[0]) < abs(n[2])
                uv = [((q[0] if h else q[2]) / scale, q[1] / scale) for q in p]
        base = len(self.v)
        self.v += [tuple(q) for q in p]
        self.t += [tuple(u) for u in uv]
        self.n += [tuple(n / np.linalg.norm(n))] * len(p)
        self.f.setdefault(mat, []).append(list(range(base, base + len(p))))

    def face(self, mat, p, ns, uv):
        """a polygon with a normal per corner (smooth surfaces), turned to face the way its normals point"""
        p = [np.asarray(q, float) for q in p]
        if np.dot(newell(p), np.sum(ns, axis=0)) < 0:
            p, ns, uv = p[::-1], ns[::-1], uv[::-1]
        base = len(self.v)
        self.v += [tuple(q) for q in p]
        self.t += [tuple(u) for u in uv]
        self.n += [tuple(np.asarray(q) / max(np.linalg.norm(q), 1e-9)) for q in ns]
        self.f.setdefault(mat, []).append(list(range(base, base + len(p))))

    def lathe(self, mat, prof, cx, cz, seg=16, a0=0.0, a1=2 * math.pi, vscale=2.5, flat=False):
        """a surface of revolution round the vertical through (cx, cz): prof = [(radius, y)] from the bottom up;
        a0..a1: the part of the turn (from +x towards +z); flat: faceted (a drum with flat sides)"""
        rings = []
        for j, (r, y) in enumerate(prof):
            ra, ya = prof[max(j - 1, 0)]
            rb, yb = prof[min(j + 1, len(prof) - 1)]
            nr = np.array([yb - ya, -(rb - ra)])
            nr /= max(np.linalg.norm(nr), 1e-9)
            ring = []
            for i in range(seg + 1):
                a = a0 + (a1 - a0) * i / seg
                ring.append(((cx + r * math.cos(a), y, cz + r * math.sin(a)),
                             (nr[0] * math.cos(a), nr[1], nr[0] * math.sin(a)), (i / seg * (a1 - a0) * 2.0, y / vscale)))
            rings.append(ring)
        for j in range(len(rings) - 1):
            for i in range(seg):
                q = [rings[j][i], rings[j][i + 1], rings[j + 1][i + 1], rings[j + 1][i]]
                if flat:
                    am = a0 + (a1 - a0) * (i + 0.5) / seg
                    rj, yj = prof[j]
                    rk, yk = prof[j + 1]
                    nr = np.array([yk - yj, -(rk - rj)])
                    nr /= max(np.linalg.norm(nr), 1e-9)
                    nn = (nr[0] * math.cos(am), nr[1], nr[0] * math.sin(am))
                    self.face(mat, [c[0] for c in q], [nn] * 4, [c[2] for c in q])
                else:
                    self.face(mat, [c[0] for c in q], [c[1] for c in q], [c[2] for c in q])

    def box(self, mat, x0, x1, y0, y1, z0, z1, top=None, bottom=False, skip=(), scale=2.5):
        """an axis-aligned box: its sides (not those in skip: "-x", "+x", "-z", "+z"), its top (in `top`, or mat)"""
        if "+y" not in skip:
            self.quad(top or mat, [(x0, y1, z0), (x1, y1, z0), (x1, y1, z1), (x0, y1, z1)], (0, 1, 0), scale=scale)
        if bottom:
            self.quad(mat, [(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)], (0, -1, 0), scale=scale)
        if "-x" not in skip:
            self.quad(mat, [(x0, y0, z0), (x0, y0, z1), (x0, y1, z1), (x0, y1, z0)], (-1, 0, 0), scale=scale)
        if "+x" not in skip:
            self.quad(mat, [(x1, y0, z0), (x1, y0, z1), (x1, y1, z1), (x1, y1, z0)], (1, 0, 0), scale=scale)
        if "-z" not in skip:
            self.quad(mat, [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0)], (0, 0, -1), scale=scale)
        if "+z" not in skip:
            self.quad(mat, [(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)], (0, 0, 1), scale=scale)

    def pane(self, a, b, y0, y1, n, lit=0.3, mullion=1.5):
        """a window: glass from a to b (x, z on the wall) between y0 and y1, facing n; its lit copy 4 cm out"""
        a, b = np.asarray(a, float), np.asarray(b, float)
        n = np.asarray(n, float)
        L = float(np.linalg.norm(b - a))
        corners = [(a[0], y0, a[1]), (b[0], y0, b[1]), (b[0], y1, b[1]), (a[0], y1, a[1])]
        u1 = max(round(L / (4 * mullion) * 4) / 4, 0.25)
        self.quad("Glass", corners, (n[0], 0, n[1]), [(0, 0), (u1, 0), (u1, 1), (0, 1)])
        if lit:
            off = np.array([n[0], 0, n[1]]) * 0.04
            g = rng.randrange(GROUPS) * STRIDE
            k = max(int(round(L / mullion)), 1)
            for i in range(k):   # some of the bays lit, each its own group (not whole floors at once)
                if rng.random() > lit:
                    continue
                g = rng.randrange(GROUPS) * STRIDE
                pa, pb = a + (b - a) * i / k, a + (b - a) * (i + 1) / k
                c = [np.array(q) + off for q in [(pa[0], y0, pa[1]), (pb[0], y0, pb[1]), (pb[0], y1, pb[1]),
                                                   (pa[0], y1, pa[1])]]
                self.lit.append((c, [(g + 0.02, 0.02), (g + 0.98, 0.02), (g + 0.98, 0.98), (g + 0.02, 0.98)],
                                 (n[0], 0, n[1])))

    def lines(self):
        out = ["v %.3f %.3f %.3f" % q for q in self.v]
        out += ["vt %.4f %.4f" % u for u in self.t]
        out += ["vn %.3f %.3f %.3f" % q for q in self.n]
        nv = len(self.v)
        for mat, fl in self.f.items():
            out += ["o %s_%s" % (self.prefix, mat), "usemtl " + mat]
            for f in fl:
                out.append("f " + " ".join("%d/%d/%d" % (i - nv, i - nv, i - nv) for i in f))
        return out

    def lit_quad(self, corners, n):
        g = rng.randrange(GROUPS) * STRIDE
        off = np.asarray(n, float) * 0.04
        self.lit.append(([np.asarray(q, float) + off for q in corners],
                         [(g + 0.02, 0.02), (g + 0.98, 0.02), (g + 0.98, 0.98), (g + 0.02, 0.98)], tuple(n)))

    def lit_lines(self):
        out, vs, ts, ns, fs = [], [], [], [], []
        for c, uv, n in self.lit:
            base = len(vs)
            vs += [tuple(q) for q in c]
            ts += uv
            ns += [n] * 4
            fs.append([base, base + 1, base + 2, base + 3])
        out += ["v %.3f %.3f %.3f" % q for q in vs]
        out += ["vt %.4f %.4f" % u for u in ts]
        out += ["vn %.3f %.3f %.3f" % q for q in ns]
        nv = len(vs)
        out += ["o Lit%s_WindowLit" % self.prefix, "usemtl WindowLit"]
        for f in fs:
            out.append("f " + " ".join("%d/%d/%d" % (i - nv, i - nv, i - nv) for i in f))
        return out


# ----------------------------------------------------------------------------------------------------------------
# the mosaics: abstract, in the colours of the '60s-'70s (no figures: a sun, rays, waves, stars, a dove-like arc)
# ----------------------------------------------------------------------------------------------------------------

def mosaic(path, w, h, seed):
    r = random.Random(seed)
    im = Image.new("RGB", (w, h), (196, 168, 120))
    d = ImageDraw.Draw(im)
    cols = [(178, 52, 40), (214, 150, 52), (46, 84, 140), (232, 214, 170), (80, 120, 90), (140, 40, 50)]
    # the background in bands
    for k in range(0, h, h // 8):
        d.rectangle((0, k, w, k + h // 8), fill=cols[r.randrange(len(cols))])
    # a sun with rays
    cx, cy, R = w * r.uniform(0.25, 0.75), h * 0.35, min(w, h) * 0.18
    for k in range(24):
        a = 2 * math.pi * k / 24
        d.polygon([(cx, cy), (cx + math.cos(a) * R * 2.6, cy + math.sin(a) * R * 2.6),
                   (cx + math.cos(a + 0.12) * R * 2.6, cy + math.sin(a + 0.12) * R * 2.6)], fill=cols[1])
    d.ellipse((cx - R, cy - R, cx + R, cy + R), fill=cols[0], outline=cols[3], width=6)
    # waves
    for k in range(5):
        y = h * (0.62 + 0.07 * k)
        pts = [(x, y + math.sin(x / w * 6 * math.pi + k) * h * 0.025) for x in range(0, w + 8, 8)]
        d.line(pts, fill=cols[2 if k % 2 else 3], width=max(h // 40, 4))
    # stars
    for _ in range(6):
        x, y, s = r.uniform(0.05, 0.95) * w, r.uniform(0.05, 0.3) * h, r.uniform(0.02, 0.05) * h
        pts = []
        for k in range(10):
            a = -math.pi / 2 + k * math.pi / 5
            q = s if k % 2 == 0 else s * 0.42
            pts.append((x + math.cos(a) * q, y + math.sin(a) * q))
        d.polygon(pts, fill=cols[0])
    # the tesserae: a grid of fine lines, a little noise
    px = im.load()
    for y in range(h):
        for x in range(w):
            if x % 8 == 0 or y % 8 == 0:
                c = px[x, y]
                px[x, y] = (c[0] * 3 // 4, c[1] * 3 // 4, c[2] * 3 // 4)
    im.save(path, quality=90)


# ----------------------------------------------------------------------------------------------------------------
# the buildings
# ----------------------------------------------------------------------------------------------------------------

def hotel():
    """Hotel "Volga": x 351.55..408.45, z 101.55..124, the roof at 45 (its letters on it, 45..48.2)"""
    B = Builder("Hotel")
    X0, X1, Z0, Z1 = 351.6, 408.4, 101.6, 124.0
    PH = 7.2                                     # the podium
    # the podium: glass walls between concrete piers, a fascia, its roof
    B.box("ConcreteSMDark", X0, X1, 0.0, 0.6, Z0, Z1, top="ConcreteSMDark")          # the base
    for (a, b, n) in (((X0, Z1), (X1, Z1), (0, 1)), ((X1, Z0), (X0, Z0), (0, -1)), ((X0, Z0), (X0, Z1), (-1, 0)),
                      ((X1, Z1), (X1, Z0), (1, 0))):
        a, b, nn = np.array(a), np.array(b), np.array(n, float)
        L = np.linalg.norm(b - a)
        d = (b - a) / L
        bays = int(L // 6.0)
        for i in range(bays):
            p0, p1 = a + d * (i * L / bays + 0.35), a + d * ((i + 1) * L / bays - 0.35)
            inset = -nn * 0.35
            B.pane(p0 + inset, p1 + inset, 0.6, 3.4, n)
            B.pane(p0 + inset, p1 + inset, 3.8, 6.2, n)
            # the transom between the two floors
            q0, q1 = p0 + inset + nn * 0.02, p1 + inset + nn * 0.02
            B.quad("SteelDark", [(q0[0], 3.4, q0[1]), (q1[0], 3.4, q1[1]), (q1[0], 3.8, q1[1]), (q0[0], 3.8, q0[1])], (n[0], 0, n[1]))
        for i in range(bays + 1):   # the piers
            p = a + d * (i * L / bays)
            lo, hi = np.minimum(p - d * 0.35 - nn * 0.4, p + d * 0.35), np.maximum(p - d * 0.35 - nn * 0.4, p + d * 0.35)
            B.box("ConcreteSM", lo[0], hi[0], 0.6, 6.2, lo[1], hi[1])
    B.box("ConcreteSM", X0 - 0.3, X1 + 0.3, 6.2, PH, Z0 - 0.3, Z1 + 0.3, top="Roofing")          # the fascia
    B.box("ConcreteSMDark", X0 - 0.3, X1 + 0.3, PH, PH + 0.6, Z0 - 0.3, Z1 + 0.3, skip=("+y",))    # its parapet
    # the entrance canopy, on four columns, in the middle of the front (z = Z1)
    cx = (X0 + X1) / 2
    B.box("ConcreteSM", cx - 9, cx + 9, 3.6, 4.0, Z1, Z1 + 5.0, top="Roofing", bottom=True)
    for x in (cx - 8.4, cx - 3, cx + 3, cx + 8.4):
        B.box("Steel", x - 0.15, x + 0.15, 0.0, 3.6, Z1 + 4.4, Z1 + 4.7)
    B.box("PConcrete", cx - 7.5, cx + 7.5, 0.0, 0.15, Z1, Z1 + 4.0)      # the landing (an entrance for paths.py)
    # the slab on top, set back 2.4 m
    x0, x1, z0, z1 = X0 + 2.4, X1 - 2.4, Z0 + 2.4, Z1 - 2.4
    FL, N = 3.1, 12
    top = PH + FL * N                           # 44.4
    for (z, n) in ((z1, 1), (z0, -1)):          # the long sides: ribbons of windows between spandrels
        for k in range(N):
            y = PH + FL * k
            B.box("PanelCream", x0, x1, y, y + 1.0, min(z, z + n * 0.15), max(z, z + n * 0.15), skip=("+y",) if k else ())
            B.box("PanelCream", x0, x1, y + 0.95, y + 1.05, min(z, z + n * 0.3), max(z, z + n * 0.3))   # a sill line
            B.pane((x0, z - n * 0.2), (x1, z - n * 0.2), y + 1.0, y + FL, (0, n), mullion=1.8)
            # the window's head and the mullions
            for xm in np.arange(x0, x1 + 0.01, 1.8):
                B.box("SteelDark", xm - 0.04, xm + 0.04, y + 1.0, y + FL, min(z - n * 0.2, z), max(z - n * 0.2, z))
        for xf in np.arange(x0 + 3.0, x1 - 1.0, 6.0):   # the fins, full height
            B.box("ConcreteSM", xf - 0.15, xf + 0.15, PH, top + 0.6, min(z, z + n * 0.6), max(z, z + n * 0.6))
        B.box("PanelCream", x0, x1, top - 0.1, top + 0.9, min(z, z + n * 0.15), max(z, z + n * 0.15))   # the attic
    # the core behind the glass (so the windows aren't see-through)
    B.box("PanelGrey", x0, x1, PH, top, z0 + 0.25, z1 - 0.25, top="Roofing")
    for (x, n) in ((x0, -1), (x1, 1)):   # the end walls: blank, a mosaic, a strip of small windows
        B.box("PanelCream", min(x, x + n * 0.2), max(x, x + n * 0.2), PH, top + 0.9, z0, z1)
        xm = x + n * 0.21
        B.quad("MosaicHotel", [(xm, PH + 4, z0 + 1.5), (xm, PH + 4, z1 - 7), (xm, top - 3, z1 - 7), (xm, top - 3, z0 + 1.5)],
               (n, 0, 0), [(0, 0), (1, 0), (1, 1), (0, 1)])
        for k in range(N):
            y = PH + FL * k
            B.pane((xm, z1 - 4.6), (xm, z1 - 2.6), y + 1.2, y + 2.4, (n, 0), mullion=1.0)
    # the roof: parapet, the machine room, a stair exit
    B.box("ConcreteSMDark", x0 - 0.2, x1 + 0.2, top + 0.9, top + 1.4, z0 - 0.2, z1 + 0.2, skip=("+y",))
    B.quad("Roofing", [(x0, top + 0.05, z0), (x1, top + 0.05, z0), (x1, top + 0.05, z1), (x0, top + 0.05, z1)], (0, 1, 0))
    B.box("PanelGrey", x0 + 1, x0 + 8, top, top + 3.6, z0 + 3, z1 - 4, top="Roofing")    # clear of the letters
    B.box("PanelGrey", x1 - 6, x1 - 2, top, top + 3.0, z0 + 2, z0 + 6, top="Roofing")
    return B


def office():
    """the office block: x 494.55..545.45, z 141.55..164.04, 39.9 high; its letters at z 158.05, y 4.6..5.8"""
    B = Builder("Office")
    X0, X1, Z0, Z1 = 494.6, 545.4, 141.6, 164.0
    GF = 6.4
    # the glazed ground floor, set back (its front at z 158: the letters on it)
    gx0, gx1, gz0, gz1 = X0 + 3.0, X1 - 3.0, Z0 + 3.0, 158.0
    B.box("ConcreteSMDark", gx0, gx1, 0.0, 0.4, gz0, gz1, top="ConcreteSMDark")
    for (a, b, n) in (((gx0, gz1), (gx1, gz1), (0, 1)), ((gx1, gz0), (gx0, gz0), (0, -1)), ((gx0, gz0), (gx0, gz1), (-1, 0)),
                      ((gx1, gz1), (gx1, gz0), (1, 0))):
        a, b = np.array(a), np.array(b)
        L = np.linalg.norm(b - a)
        d = (b - a) / L
        for i in range(int(L // 4.0)):
            p0, p1 = a + d * (i * 4.0 + 0.1), a + d * min((i + 1) * 4.0 - 0.1, L)
            B.pane(p0, p1, 0.4, 4.2, n, mullion=2.0)
            B.box("SteelDark", min(p1[0], p1[0] + d[0] * 0.2), max(p1[0], p1[0] + d[0] * 0.2), 0.4, 4.2,
                  min(p1[1], p1[1] + d[1] * 0.2) - 0.05, max(p1[1], p1[1] + d[1] * 0.2) + 0.05)
        q0, q1 = a, b
        B.quad("PanelGrey", [(q0[0], 4.2, q0[1]), (q1[0], 4.2, q1[1]), (q1[0], GF, q1[1]), (q0[0], GF, q0[1])], (n[0], 0, n[1]))
    # the pilotis round it
    for x in np.linspace(X0 + 0.5, X1 - 0.5, 8):   # an even number: none in front of the letters
        for z in (Z0 + 0.5, Z1 - 0.5):
            B.box("ConcreteSM", x - 0.45, x + 0.45, 0.0, GF, z - 0.45, z + 0.45)
    for z in np.linspace(Z0 + 0.5, Z1 - 0.5, 5)[1:-1]:
        for x in (X0 + 0.5, X1 - 0.5):
            B.box("ConcreteSM", x - 0.45, x + 0.45, 0.0, GF, z - 0.45, z + 0.45)
    # the canopy over the entrance (under the letters)
    cx = (X0 + X1) / 2
    B.box("ConcreteSM", cx - 7, cx + 7, 3.8, 4.15, gz1, gz1 + 4.5, top="Roofing", bottom=True)
    for x in (cx - 6.5, cx + 6.5):
        B.box("Steel", x - 0.1, x + 0.1, 0.0, 3.8, gz1 + 4.1, gz1 + 4.3)
    B.box("PConcrete", cx - 6.0, cx + 6.0, 0.0, 0.15, gz1, gz1 + 4.0)
    # the eight floors: glass set back 1.2 m behind a deep grid (the floor slabs and the fins stand out)
    FL, N = 3.7, 8
    top = GF + FL * N          # 36
    B.box("ConcreteSM", X0, X1, GF - 0.5, GF, Z0, Z1, top="ConcreteSM", bottom=True)   # the first floor's slab
    B.box("PanelGrey", X0 + 1.2, X1 - 1.2, GF, top, Z0 + 1.2, Z1 - 1.2, top="Roofing")  # behind the glass
    for (a, b, n) in (((X0 + 1.15, Z1 - 1.15), (X1 - 1.15, Z1 - 1.15), (0, 1)), ((X1 - 1.15, Z0 + 1.15), (X0 + 1.15, Z0 + 1.15), (0, -1)),
                      ((X0 + 1.15, Z0 + 1.15), (X0 + 1.15, Z1 - 1.15), (-1, 0)), ((X1 - 1.15, Z1 - 1.15), (X1 - 1.15, Z0 + 1.15), (1, 0))):
        if n == (-1, 0):
            continue   # the west end: the stair tower
        for k in range(N):
            B.pane(a, b, GF + FL * k + 0.9, GF + FL * (k + 1) - 0.3, n, mullion=1.6)
            p, q = np.array(a), np.array(b)
            B.quad("PanelGrey", [(p[0], GF + FL * k, p[1]), (q[0], GF + FL * k, q[1]), (q[0], GF + FL * k + 0.9, q[1]),
                                 (p[0], GF + FL * k + 0.9, p[1])], (n[0], 0, n[1]))
    for k in range(1, N + 1):   # the slabs, out to the face of the grid
        y = GF + FL * k
        B.box("ConcreteSM", X0, X1, y - 0.3, y, Z0, Z1, bottom=True, skip=("+y",) if k < N else ())
    for x in np.arange(X0, X1 + 0.01, (X1 - X0) / 14):   # the fins on the long sides
        for (z0, z1) in ((Z0, Z0 + 1.2), (Z1 - 1.2, Z1)):
            B.box("ConcreteSM", x - 0.15, x + 0.15, GF, top, z0, z1, skip=("+y",))
    for z in np.arange(Z0, Z1 + 0.01, (Z1 - Z0) / 6):   # on the east end
        B.box("ConcreteSM", X1 - 1.2, X1, GF, top, z - 0.15, z + 0.15, skip=("+y",))
    # the stair tower against the west end: solid, a vertical slot of glass
    B.box("PanelCream", X0 - 3.5, X0 + 1.2, 0.0, top + 3.5, 147.0, 158.6, top="Roofing")
    for k in range(N + 1):
        y = 1.5 + FL * k
        B.pane((X0 - 3.52, 151.0), (X0 - 3.52, 154.6), y, y + 2.2, (-1, 0), mullion=1.2)
    B.box("ConcreteSMDark", X0 - 0.1, X1 + 0.1, top, top + 1.0, Z0 - 0.1, Z1 + 0.1, skip=("+y",))   # the parapet
    B.quad("Roofing", [(X0, top + 0.05, Z0), (X1, top + 0.05, Z0), (X1, top + 0.05, Z1), (X0, top + 0.05, Z1)], (0, 1, 0))
    B.box("PanelGrey", cx - 6, cx + 8, top, top + 3.6, Z0 + 5, Z1 - 6, top="Roofing")      # the penthouse
    return B


def culture_house():
    """the House of Culture: x 167.75..232.25, z 99.75..151, 24 high; its letters at z 143.05, y 13..15.6"""
    B = Builder("CultureHouse")
    X0, X1, Z0, ZF = 170.0, 230.0, 102.0, 143.0     # the hall; its front at z 143 (the letters' wall)
    H, PL = 18.0, 1.2                                 # the cornice's top; the podium under the portico
    # the steps and the platform of the portico (z 143..151)
    B.box("PConcrete", 167.8, 232.2, 0.0, PL, ZF, 147.6, top="PConcrete")
    for k in range(4):
        y = PL - 0.3 * (k + 1)
        B.box("ConcreteSM", 167.8, 232.2, 0.0, y + 0.3, 147.6 + 0.85 * k, 147.6 + 0.85 * (k + 1), top="ConcreteSM",
              skip=("-z",))
    # the front: the glazed lobby, the solid band with the letters above it
    for i in range(14):
        x0, x1 = X0 + i * (X1 - X0) / 14 + 0.25, X0 + (i + 1) * (X1 - X0) / 14 - 0.25
        B.pane((x0, ZF), (x1, ZF), PL, PL + 4.0, (0, 1), mullion=1.4)
        B.pane((x0, ZF), (x1, ZF), PL + 4.4, 12.0, (0, 1), lit=0.5, mullion=1.4)
        B.box("SteelDark", x1, x1 + 0.5, PL, 12.0, ZF - 0.1, ZF + 0.1)
    B.box("SteelDark", X0, X1, PL + 4.0, PL + 4.4, ZF - 0.1, ZF + 0.12)
    B.quad("PanelCream", [(X0, 12.0, ZF), (X1, 12.0, ZF), (X1, 16.5, ZF), (X0, 16.5, ZF)], (0, 0, 1))
    # the columns of the portico, and the cornice on them
    for x in np.linspace(171.5, 228.5, 15):
        B.box("ConcreteSM", x - 0.55, x + 0.55, PL, 16.5, 146.4, 147.5, skip=("+y",))
    B.box("ConcreteSM", 168.6, 231.4, 16.5, H, Z0 - 0.6, 148.2, top="Roofing", bottom=True)
    B.box("ConcreteSMDark", 168.4, 231.6, H, H + 0.5, Z0 - 0.8, 148.4, skip=("+y",))
    # the hall: its walls; the sides with slit windows, the mosaic on the east
    B.box("PanelCream", X0, X1, 0.0, 16.5, Z0, ZF, skip=("+z", "+y"))
    for (x, n) in ((X0, -1), (X1, 1)):
        for z in np.arange(Z0 + 3.0, ZF - 2.0, 4.0):
            if n == 1 and 112 < z < 136:
                continue   # the mosaic
            B.pane((x + n * 0.03, z), (x + n * 0.03, z + 1.2), 2.0, 14.5, (n, 0), mullion=1.2)
            B.box("ConcreteSM", min(x, x + n * 0.5), max(x, x + n * 0.5), 1.0, 16.0, z - 0.4, z - 0.1)
            B.box("ConcreteSM", min(x, x + n * 0.5), max(x, x + n * 0.5), 1.0, 16.0, z + 1.3, z + 1.6)
    B.quad("MosaicDK", [(X1 + 0.03, 3.0, 136.0), (X1 + 0.03, 3.0, 112.0), (X1 + 0.03, 14.0, 112.0), (X1 + 0.03, 14.0, 136.0)],
           (1, 0, 0), [(0, 0), (1, 0), (1, 1), (0, 1)])
    B.box("ConcreteSMDark", X1, X1 + 0.3, 2.6, 14.4, 111.6, 136.4, skip=("+x",))   # its frame
    B.box("ConcreteSMDark", X0, X1, 0.0, 0.8, Z0 - 0.1, ZF, skip=("+z", "+y"))    # the base
    # the stage's fly tower at the back, above the roof
    B.box("PanelCream", 186.0, 214.0, H, 24.0, Z0 + 1.0, 118.0, top="Roofing")
    B.box("ConcreteSMDark", 185.8, 214.2, 23.6, 24.0, Z0 + 0.8, 118.2, skip=("+y",))
    B.box("PanelGrey", 216.0, 222.0, H, H + 3.0, 125.0, 131.0, top="Roofing")      # a machine room
    return B


# ----------------------------------------------------------------------------------------------------------------
# the south of the town
# ----------------------------------------------------------------------------------------------------------------

class Wall:
    """a wall of an axis-aligned building: o (x, z) its start, d along it, n out of it; p(s, y, t) = o + d s + n t"""
    def __init__(self, B, o, d, n):
        self.B, self.o, self.d, self.n = B, np.array(o, float), np.array(d, float), np.array(n, float)
        self.n3 = (self.n[0], 0.0, self.n[1])

    def p(self, s, y, t=0.0):
        q = self.o + self.d * s + self.n * t
        return (q[0], y, q[1])

    def p2(self, s, t=0.0):
        return tuple(self.o + self.d * s + self.n * t)

    def box(self, mat, s0, s1, y0, y1, t0, t1, **kw):
        a, b = self.p(s0, y0, t0), self.p(s1, y1, t1)
        self.B.box(mat, min(a[0], b[0]), max(a[0], b[0]), y0, y1, min(a[2], b[2]), max(a[2], b[2]), **kw)

    def quad(self, mat, s0, s1, y0, y1, t=0.0, uv=None, back=False):
        n = tuple(-c for c in self.n3) if back else self.n3
        self.B.quad(mat, [self.p(s0, y0, t), self.p(s1, y0, t), self.p(s1, y1, t), self.p(s0, y1, t)], n, uv)

    def pane(self, s0, s1, y0, y1, t=0.03, lit=0.3, mullion=1.5):
        self.B.pane(self.p2(s0, t), self.p2(s1, t), y0, y1, tuple(self.n), lit=lit, mullion=mullion)

    def arch_pts(self, s0, s1, y0, y1, t, k=8):
        r = (s1 - s0) / 2
        sc, ys = (s0 + s1) / 2, y1 - r
        pts = [self.p(s0, y0, t), self.p(s1, y0, t)]
        pts += [self.p(sc + r * math.cos(math.pi * i / k), ys + r * math.sin(math.pi * i / k), t) for i in range(k + 1)]
        return pts

    def arch(self, mat, s0, s1, y0, y1, t=0.03):
        self.B.quad(mat, self.arch_pts(s0, s1, y0, y1, t), self.n3, scale=2.0)

    def arch_window(self, s0, s1, y0, y1, trim="PaintWhite", lit=0.4, glass="Glass", frame=0.22):
        """a window with a round head, in a frame (its sides, its sill, its arched brow standing out of the wall)"""
        r = (s1 - s0) / 2
        sc, ys = (s0 + s1) / 2, y1 - r
        self.arch(glass, s0, s1, y0, y1, 0.03)
        if lit and rng.random() < lit:
            self.B.lit_quad([self.p(s0, y0, 0.03), self.p(s1, y0, 0.03), self.p(s1, ys, 0.03), self.p(s0, ys, 0.03)],
                            self.n3)
        if trim:
            self.box(trim, s0 - frame, s0, y0, ys, 0.0, 0.1)
            self.box(trim, s1, s1 + frame, y0, ys, 0.0, 0.1)
            self.box(trim, s0 - frame - 0.1, s1 + frame + 0.1, y0 - 0.18, y0, 0.0, 0.16)     # the sill
            k = 8
            for i in range(k):      # the brow
                a, b = math.pi * i / k, math.pi * (i + 1) / k
                q = [self.p(sc + (r + frame) * math.cos(a), ys + (r + frame) * math.sin(a), 0.1),
                     self.p(sc + (r + frame) * math.cos(b), ys + (r + frame) * math.sin(b), 0.1),
                     self.p(sc + r * math.cos(b), ys + r * math.sin(b), 0.1),
                     self.p(sc + r * math.cos(a), ys + r * math.sin(a), 0.1)]
                self.B.quad(trim, q, self.n3)
                m = (a + b) / 2   # its upper edge, seen from above
                q2 = [self.p(sc + (r + frame) * math.cos(a), ys + (r + frame) * math.sin(a), 0.0),
                      self.p(sc + (r + frame) * math.cos(b), ys + (r + frame) * math.sin(b), 0.0),
                      self.p(sc + (r + frame) * math.cos(b), ys + (r + frame) * math.sin(b), 0.1),
                      self.p(sc + (r + frame) * math.cos(a), ys + (r + frame) * math.sin(a), 0.1)]
                up = np.array(self.p(sc + math.cos(m), ys + math.sin(m), 0)) - np.array(self.p(sc, ys, 0))
                self.B.quad(trim, q2, tuple(up))

    def gable(self, sc, r, y0, wall, roof, depth=0.9):
        """a round gable (zakomara) standing on the cornice: its face, its back, the curved roof over it"""
        k = 10
        arc = lambda t: [self.p(sc + r * math.cos(math.pi * i / k), y0 + r * math.sin(math.pi * i / k), t)
                         for i in range(k + 1)]
        self.B.quad(wall, arc(0.0), self.n3, scale=2.5)
        self.B.quad(wall, arc(-0.3), tuple(-c for c in self.n3), scale=2.5)
        for i in range(k):
            a, b = math.pi * i / k, math.pi * (i + 1) / k
            m = (a + b) / 2
            P = lambda ang, rr, t: self.p(sc + rr * math.cos(ang), y0 + rr * math.sin(ang), t)
            up = np.array(P(m, 1.0, 0)) - np.array(P(m, 0.0, 0))
            self.B.quad(roof, [P(a, r + 0.12, 0.3), P(b, r + 0.12, 0.3), P(b, r + 0.12, -depth), P(a, r + 0.12, -depth)],
                        tuple(up), scale=1.5)
            self.B.quad(roof, [P(a, r, 0.3), P(b, r, 0.3), P(b, r + 0.12, 0.3), P(a, r + 0.12, 0.3)], self.n3)


def walls(B, x0, x1, z0, z1):
    """the four walls of a box, each from its left end seen from outside: -z, +x, +z, -x"""
    return {"-z": Wall(B, (x1, z0), (-1, 0), (0, -1)), "+x": Wall(B, (x1, z1), (0, -1), (1, 0)),
            "+z": Wall(B, (x0, z1), (1, 0), (0, 1)), "-x": Wall(B, (x0, z0), (0, 1), (-1, 0))}


def onion(B, mat, cx, cz, y0, R, H, seg=18):
    prof = [(R * 0.92, y0), (R * 1.12, y0 + 0.12 * H), (R * 1.24, y0 + 0.3 * H), (R * 1.18, y0 + 0.46 * H),
            (R * 0.95, y0 + 0.6 * H), (R * 0.62, y0 + 0.73 * H), (R * 0.34, y0 + 0.84 * H), (R * 0.15, y0 + 0.93 * H),
            (R * 0.06, y0 + H)]
    B.lathe(mat, prof, cx, cz, seg)


def cross(B, cx, cz, y0, h):
    w = max(h * 0.06, 0.06)
    B.box("Gold", cx - w, cx + w, y0, y0 + h, cz - w, cz + w)
    B.box("Gold", cx - h * 0.3, cx + h * 0.3, y0 + h * 0.62, y0 + h * 0.62 + 2 * w, cz - w, cz + w)
    B.box("Gold", cx - h * 0.16, cx + h * 0.16, y0 + h * 0.82, y0 + h * 0.82 + 1.6 * w, cz - w, cz + w)
    B.box("Gold", cx - h * 0.2, cx + h * 0.2, y0 + h * 0.3, y0 + h * 0.3 + 1.6 * w, cz - w, cz + w)
    B.lathe("Gold", [(0.0, y0 - 0.25), (w * 3, y0 - 0.1), (w * 2.2, y0 + 0.1), (0.0, y0 + 0.2)], cx, cz, 10)


def drum(B, cx, cz, r, y0, y1, n_win, wall="ChurchWall", trim="PaintWhite"):
    """a drum under a dome: flat sides, a round-headed window on every other one, a cornice"""
    seg = 2 * n_win
    B.lathe(wall, [(r, y0), (r, y1)], cx, cz, seg, flat=True)
    rc = r * math.cos(math.pi / seg)
    for i in range(seg):
        a = 2 * math.pi * (i + 0.5) / seg
        o = (cx + rc * math.cos(a), cz + rc * math.sin(a))
        d = (-math.sin(a), math.cos(a))
        w = Wall(B, o, d, (math.cos(a), math.sin(a)))
        half = rc * math.tan(math.pi / seg)
        if i % 2 == 0:
            ww = min(half * 0.55, 0.8)
            w.arch("Glass", -ww, ww, y0 + (y1 - y0) * 0.22, y1 - (y1 - y0) * 0.18, 0.03)
            if rng.random() < 0.5:
                yb, yt = y0 + (y1 - y0) * 0.22, y1 - (y1 - y0) * 0.18 - ww
                B.lit_quad([w.p(-ww, yb, 0.03), w.p(ww, yb, 0.03), w.p(ww, yt, 0.03), w.p(-ww, yt, 0.03)], w.n3)
        else:   # a pilaster
            B.quad(trim, [w.p(-0.22, y0, 0.12), w.p(0.22, y0, 0.12), w.p(0.22, y1, 0.12), w.p(-0.22, y1, 0.12)], w.n3)
    B.lathe(trim, [(r * 0.98, y1), (r + 0.25, y1 + 0.05), (r + 0.3, y1 + 0.3), (r * 0.9, y1 + 0.42)], cx, cz, seg * 2)


def church():
    """the church, larger: a bell tower, the narthex, a five-domed cross-in-square, the apse (old: x -176.9..-143.2)"""
    B = Builder("Church")
    W, T, R = "ChurchWall", "PaintWhite", "Copper"
    # the churchyard: paving, kerbs, a low railing with two gates
    PX0, PX1, PZ0, PZ1 = -190.0, -134.6, 744.0, 784.0
    B.quad("Paving", [(PX0, 0.05, PZ0), (PX1, 0.05, PZ0), (PX1, 0.05, PZ1), (PX0, 0.05, PZ1)], (0, 1, 0), scale=3.0)
    B.box("ConcreteSM", PX0 - 0.3, PX0, 0.0, 0.2, PZ0 - 0.3, PZ1 + 0.3)
    for z in (PZ0 - 0.3, PZ1):
        B.box("ConcreteSM", PX0, PX1, 0.0, 0.2, z, z + 0.3)
    for (a, b, z) in ((PX0, -164.0, PZ0 - 0.15), (-160.0, PX1 - 1.0, PZ0 - 0.15), (PX0, -164.0, PZ1 + 0.15),
                      (-160.0, PX1 - 1.0, PZ1 + 0.15)):
        for x in np.arange(a, b + 0.01, (b - a) / max(round((b - a) / 2.4), 1)):
            B.box("SteelDark", x - 0.06, x + 0.06, 0.2, 1.35, z - 0.06, z + 0.06)
        B.box("SteelDark", a, b, 1.15, 1.22, z - 0.03, z + 0.03)
        B.box("SteelDark", a, b, 0.35, 0.4, z - 0.03, z + 0.03)
        for x in (a, b):
            B.box(T, x - 0.3, x + 0.3, 0.0, 1.7, z - 0.3, z + 0.3, top=R)      # the gate piers
    for z in np.arange(PZ0, PZ1 + 0.01, (PZ1 - PZ0) / 16):
        B.box("SteelDark", PX0 - 0.21, PX0 - 0.09, 0.2, 1.35, z - 0.06, z + 0.06)
    B.box("SteelDark", PX0 - 0.18, PX0 - 0.12, 1.15, 1.22, PZ0, PZ1)
    B.box("SteelDark", PX0 - 0.18, PX0 - 0.12, 0.35, 0.4, PZ0, PZ1)
    # the plinth under everything
    B.box("ConcreteSMDark", -183.3, -142.7, 0.0, 0.6, 753.2, 774.8)

    # --- the main body: x -166..-143, z 753.5..774.5, the walls to 13, the cornice
    X0, X1, Z0, Z1, H = -166.0, -143.0, 753.5, 774.5, 13.0
    B.box(W, X0, X1, 0.6, H, Z0, Z1, skip=("+y",))
    B.box(T, X0 - 0.35, X1 + 0.35, H - 0.2, H + 0.5, Z0 - 0.35, Z1 + 0.35, skip=("+y",), bottom=True)
    B.box(T, X0 - 0.15, X1 + 0.15, 0.6, 1.1, Z0 - 0.15, Z1 + 0.15, skip=("+y",))
    ws = walls(B, X0, X1, Z0, Z1)
    for key, w in ws.items():
        L = (X1 - X0) if key in ("-z", "+z") else (Z1 - Z0)
        for s in np.linspace(0, L, 4):          # pilasters
            w.box(T, s - 0.4, s + 0.4, 0.6, H - 0.2, 0.0, 0.22)
        for k in range(3):                      # the round gables over the three bays
            w.gable(L / 6 * (2 * k + 1), L / 6 - 0.2, H + 0.5, W, R)
        if key == "-x":
            continue                            # the narthex against it
        for k in range(3):
            sc = L / 6 * (2 * k + 1)
            if k == 1 and key in ("-z", "+z"):   # the porch's door
                w.arch("Wood", sc - 1.1, sc + 1.1, 0.6, 4.3)
                w.box(T, sc - 1.4, sc - 1.1, 0.6, 3.2, 0.0, 0.12)
                w.box(T, sc + 1.1, sc + 1.4, 0.6, 3.2, 0.0, 0.12)
            elif not (key == "+x" and k == 1):
                w.arch_window(sc - 0.8, sc + 0.8, 2.4, 6.8, T)
            w.arch_window(sc - 0.65, sc + 0.65, 8.2, 11.6, T)
    # the porches north and south: two columns, a pediment, a roof
    for key in ("-z", "+z"):
        w = ws[key]
        sc = 11.5
        w.box("ConcreteSMDark", sc - 3.6, sc + 3.6, 0.0, 0.6, 0.0, 3.8)
        w.box("ConcreteSM", sc - 3.0, sc + 3.0, 0.0, 0.3, 3.8, 4.6)
        for s in (sc - 2.6, sc + 2.6):
            B.lathe(T, [(0.28, 0.6), (0.28, 4.6)], *w.p2(s, 3.2), 12)
            w.box(T, s - 0.4, s + 0.4, 0.6, 0.9, 2.8, 3.6)
            w.box(T, s - 0.4, s + 0.4, 4.6, 4.9, 2.8, 3.6)
        w.box(T, sc - 3.2, sc + 3.2, 4.9, 5.6, 0.0, 3.7, bottom=True, skip=("+y",))
        tri = [w.p(sc - 3.2, 5.6, 3.7), w.p(sc + 3.2, 5.6, 3.7), w.p(sc, 7.4, 3.7)]
        B.quad(W, tri, w.n3)
        for sg in (-1, 1):
            q = [w.p(sc, 7.55, 3.9), w.p(sc + sg * 3.45, 5.5, 3.9), w.p(sc + sg * 3.45, 5.5, -0.2), w.p(sc, 7.55, -0.2)]
            up = np.array(w.p(sc + sg * 1.8, 3.0, 0)) - np.array(w.p(sc, 0, 0))
            B.quad(R, q, (up[0], 3.45, up[2]), scale=1.5)
    # the roof: a low hipped roof up to the drums
    cx, cz = (X0 + X1) / 2, (Z0 + Z1) / 2
    ex0, ex1, ez0, ez1, ey = X0 - 0.4, X1 + 0.4, Z0 - 0.4, Z1 + 0.4, H + 0.5
    tx0, tx1, tz0, tz1, ty = cx - 7.0, cx + 7.0, cz - 6.0, cz + 6.0, 17.2
    B.quad(R, [(ex0, ey, ez0), (ex1, ey, ez0), (tx1, ty, tz0), (tx0, ty, tz0)], (0, 1.2, -1))
    B.quad(R, [(ex0, ey, ez1), (ex1, ey, ez1), (tx1, ty, tz1), (tx0, ty, tz1)], (0, 1.2, 1))
    B.quad(R, [(ex0, ey, ez0), (ex0, ey, ez1), (tx0, ty, tz1), (tx0, ty, tz0)], (-1, 1.2, 0))
    B.quad(R, [(ex1, ey, ez0), (ex1, ey, ez1), (tx1, ty, tz1), (tx1, ty, tz0)], (1, 1.2, 0))
    B.quad(R, [(tx0, ty, tz0), (tx1, ty, tz0), (tx1, ty, tz1), (tx0, ty, tz1)], (0, 1, 0))
    # the five domes: a gold one in the middle, four blue ones with stars
    drum(B, cx, cz, 4.0, 16.0, 22.4, 6)
    onion(B, "Gold", cx, cz, 22.8, 4.1, 8.6, 22)
    cross(B, cx, cz, 31.3, 3.2)
    for sx in (-1, 1):
        for sz in (-1, 1):
            x, z = cx + sx * 5.8, cz + sz * 4.9
            drum(B, x, z, 2.0, 15.5, 20.4, 4)
            onion(B, "DomeBlue", x, z, 20.8, 2.05, 4.6, 16)
            cross(B, x, z, 25.3, 1.8)
    # the apse, east: half a drum, its half-cone roof
    B.lathe(W, [(5.6, 0.6), (5.6, 10.8)], X1, cz, 10, -math.pi / 2, math.pi / 2, flat=True)
    B.lathe(T, [(5.65, 10.6), (5.95, 10.7), (5.95, 11.2), (5.6, 11.3)], X1, cz, 10, -math.pi / 2, math.pi / 2)
    B.lathe(R, [(6.0, 11.2), (0.05, 13.6)], X1, cz, 10, -math.pi / 2, math.pi / 2)
    B.lathe("ConcreteSMDark", [(5.9, 0.0), (5.9, 0.6)], X1, cz, 10, -math.pi / 2, math.pi / 2, flat=True)
    rc = 5.6 * math.cos(math.pi / 20)
    for i in (2, 5, 8):
        a = -math.pi / 2 + math.pi * (i + 0.5) / 10
        w = Wall(B, (X1 + rc * math.cos(a), cz + rc * math.sin(a)), (-math.sin(a), math.cos(a)), (math.cos(a), math.sin(a)))
        w.arch_window(-0.6, 0.6, 3.0, 8.2, T)
    # --- the narthex: x -176..-166, a pitched roof
    NX0, NX1, NZ0, NZ1, NH = -176.0, X0, 758.0, 770.0, 9.0
    B.box(W, NX0, NX1, 0.6, NH, NZ0, NZ1, skip=("+y", "+x"))
    B.box("ConcreteSMDark", NX0, NX1, 0.0, 0.6, NZ0 - 0.2, NZ1 + 0.2, skip=("+x",))
    B.box(T, NX0, NX1, NH - 0.2, NH + 0.4, NZ0 - 0.3, NZ1 + 0.3, skip=("+y", "+x"), bottom=True)
    for (z, sg) in ((NZ0 - 0.4, -1), (NZ1 + 0.4, 1)):
        B.quad(R, [(NX0, NH + 0.4, z), (NX1, NH + 0.4, z), (NX1, 12.0, (NZ0 + NZ1) / 2), (NX0, 12.0, (NZ0 + NZ1) / 2)],
               (0, 1, sg), scale=1.5)
    nw = walls(B, NX0, NX1, NZ0, NZ1)
    for key in ("-z", "+z"):
        for sc in (3.0, 7.0):
            nw[key].arch_window(sc - 0.75, sc + 0.75, 2.6, 7.0, T)
        for s in (0.0, 10.0):
            nw[key].box(T, s - 0.35, s + 0.35, 0.6, NH - 0.2, 0.0, 0.2)
    # --- the bell tower, west: three tiers, a tent roof, a small gold dome
    TX0, TX1, TZ0, TZ1 = -183.0, NX0, 760.5, 767.5
    tiers = [(TX0, TX1, TZ0, TZ1, 0.6, 11.0), (TX0 + 0.6, TX1 - 0.6, TZ0 + 0.6, TZ1 - 0.6, 11.6, 17.4),
             (TX0 + 1.2, TX1 - 1.2, TZ0 + 1.2, TZ1 - 1.2, 18.0, 21.4)]
    B.box("ConcreteSMDark", TX0 - 0.2, TX1, 0.0, 0.6, TZ0 - 0.2, TZ1 + 0.2, skip=("+x",))
    for k, (x0, x1, z0, z1, y0, y1) in enumerate(tiers):
        B.box(W, x0, x1, y0, y1, z0, z1, skip=("+y",))
        B.box(T, x0 - 0.35, x1 + 0.35, y1, y1 + 0.6, z0 - 0.35, z1 + 0.35, bottom=True, top=R)
        tw = walls(B, x0, x1, z0, z1)
        L = x1 - x0
        for key, w in tw.items():
            for s in (0.0, L):
                w.box(T, s - 0.35, s + 0.35, y0, y1, 0.0, 0.18)
            if k == 0:
                if key == "-x":   # the west door
                    w.arch("Wood", L / 2 - 1.2, L / 2 + 1.2, 0.6, 4.6)
                    w.box(T, L / 2 - 1.7, L / 2 - 1.2, 0.6, 4.0, 0.0, 0.25)
                    w.box(T, L / 2 + 1.2, L / 2 + 1.7, 0.6, 4.0, 0.0, 0.25)
                    w.box(T, L / 2 - 1.9, L / 2 + 1.9, 5.0, 5.4, 0.0, 0.6, bottom=True, top=R)
                    w.arch_window(L / 2 - 0.6, L / 2 + 0.6, 6.8, 9.6, T)
                elif key != "+x":
                    w.arch_window(L / 2 - 0.6, L / 2 + 0.6, 4.0, 8.6, T)
            elif k == 1:   # the bells: open arches (dark), a balustrade
                for s0 in (L / 2 - 1.9, L / 2 + 0.3):
                    w.arch("SteelDark", s0, s0 + 1.6, y0 + 0.9, y1 - 0.6)
                w.box(T, L / 2 - 0.3, L / 2 + 0.3, y0 + 0.9, y1 - 0.4, 0.0, 0.18)
                w.box(T, 0.3, L - 0.3, y0 + 0.8, y0 + 0.95, 0.0, 0.3)
            else:
                w.arch("SteelDark", L / 2 - 0.55, L / 2 + 0.55, y0 + 0.6, y1 - 0.5)
    hx = (TX0 + TX1) / 2
    hz = (TZ0 + TZ1) / 2
    half = (TX1 - TX0 - 2.4) / 2 + 0.2
    B.lathe(R, [(half * math.sqrt(2), 22.0), (0.25, 28.6)], hx, hz, 4, math.pi / 4, math.pi / 4 + 2 * math.pi, flat=True)
    B.lathe(T, [(0.25, 28.4), (0.42, 28.6), (0.42, 28.9), (0.3, 29.0)], hx, hz, 10)
    onion(B, "Gold", hx, hz, 28.9, 0.6, 1.9, 14)
    cross(B, hx, hz, 30.7, 1.8)
    return B


def market():
    """the kolkhoz market: a hall under four concrete vaults, glazed ends, open stalls along its sides; its letters at
    z 322.1, y 6..7.6 (x -225..-195)"""
    B = Builder("Market")
    X0, X1, Z0, Z1 = -238.0, -182.0, 282.0, 318.0
    SP, RISE = 6.4, 3.0
    B.box("ConcreteSMDark", X0 - 0.3, X1 + 0.3, 0.0, 0.5, Z0 - 0.3, Z1 + 0.3)
    hw = walls(B, X0, X1, Z0, Z1)
    for key, w in hw.items():
        L = (X1 - X0) if key in ("-z", "+z") else (Z1 - Z0)
        w.quad("ConcreteSM", 0, L, 0.5, 3.4)
        w.quad("ConcreteSM", 0, L, 3.4, SP, -0.3)
        bays = int(round(L / 4.0))
        for i in range(bays):
            s0, s1 = i * L / bays + 0.35, (i + 1) * L / bays - 0.35
            w.pane(s0, s1, 3.7, SP - 0.3, -0.27, lit=0.25, mullion=1.1)
            if key in ("-x", "+x") and i % 3 == 1:
                w.box("SteelDark", s0 + 0.3, s1 - 0.3, 0.5, 2.6, 0.0, 0.05)       # side doors
        for i in range(bays + 1):
            w.box("ConcreteSM", i * L / bays - 0.35, i * L / bays + 0.35, 0.5, SP, 0.0, 0.3)
        w.box("ConcreteSM", -0.3, L + 0.3, SP - 0.2, SP + 0.25, -0.3, 0.45, bottom=True)    # the ring beam
    # the vaults along z, their curved edge beams, the glazed lunettes at both ends
    n = 4
    span = (X1 - X0) / n
    r = (span * span / 4 + RISE * RISE) / (2 * RISE)          # a segment of a circle: span, rise
    a_half = math.asin(span / 2 / r)
    k = 12
    for v in range(n):
        xc = X0 + span * (v + 0.5)
        yc = SP + 0.25 + RISE - r
        pts = [(xc + r * math.sin(-a_half + 2 * a_half * i / k), yc + r * math.cos(-a_half + 2 * a_half * i / k)) for i in range(k + 1)]
        for i in range(k):
            (xa, ya), (xb, yb) = pts[i], pts[i + 1]
            nm = ((xa + xb) / 2 - xc, (ya + yb) / 2 - yc)
            B.quad("MetalRoof", [(xa, ya, Z0 - 0.6), (xb, yb, Z0 - 0.6), (xb, yb, Z1 + 0.6), (xa, ya, Z1 + 0.6)],
                   (nm[0], nm[1], 0), scale=2.0)
            for (z, sg) in ((Z0 - 0.6, -1), (Z1 + 0.6, 1)):
                B.quad("ConcreteSM", [(xa, ya, z), (xb, yb, z), (xb, yb + 0.5, z), (xa, ya + 0.5, z)], (0, 0, sg))
                B.quad("ConcreteSM", [(xa, ya + 0.5, z - sg * 0.6), (xb, yb + 0.5, z - sg * 0.6), (xb, yb + 0.5, z), (xa, ya + 0.5, z)],
                       (nm[0], nm[1], 0))
                B.quad("ConcreteSM", [(xa, ya - 0.02, z), (xb, yb - 0.02, z), (xb, yb + 0.5, z), (xa, ya + 0.5, z)], (0, 0, sg))
        for (z, sg) in ((Z0 - 0.2, -1), (Z1 + 0.2, 1)):    # the lunette: glass, its mullions
            lun = [(X0 + span * v, SP + 0.25, z)] + [(x, y, z) for (x, y) in pts] + [(X0 + span * (v + 1), SP + 0.25, z)]
            B.quad("Glass", lun, (0, 0, sg), scale=2.0)
            for i in range(1, 6):
                xm = X0 + span * v + span * i / 6
                ytop = yc + math.sqrt(max(r * r - (xm - xc) ** 2, 0))
                B.box("SteelDark", xm - 0.06, xm + 0.06, SP + 0.25, ytop, min(z, z + sg * 0.08), max(z, z + sg * 0.08))
            if rng.random() < 0.5:
                B.lit_quad([(X0 + span * v + 1, SP + 0.4, z), (X0 + span * (v + 1) - 1, SP + 0.4, z),
                            (X0 + span * (v + 1) - 1, SP + 2.0, z), (X0 + span * v + 1, SP + 2.0, z)], (0, 0, sg))
    for v in range(1, n):       # the gutters between the vaults
        x = X0 + span * v
        B.box("ConcreteSM", x - 0.5, x + 0.5, SP + 0.25, SP + 0.75, Z0 - 0.6, Z1 + 0.6)
    # the front: the entrance under a canopy, the attic board with the letters on it
    cx = (X0 + X1) / 2
    B.box("ConcreteSM", cx - 16, cx + 16, 4.6, 5.2, Z1, 322.0, top="Roofing", bottom=True)
    for x in np.linspace(cx - 15.4, cx + 15.4, 6):
        B.box("ConcreteSM", x - 0.25, x + 0.25, 0.0, 4.6, 321.2, 321.7)
    B.box("ConcreteSMDark", -226.0, -194.0, 5.2, 7.9, 321.7, 322.05)
    B.box("ConcreteSMDark", -226.2, -193.8, 7.9, 8.1, 321.6, 322.15)
    for x in (-218.0, -202.0):
        B.box("ConcreteSM", x - 0.4, x + 0.4, 5.2, 7.9, 320.6, 321.7)
    fw = hw["+z"]
    for s0 in (cx - 9 - X0, cx + 3 - X0):
        fw.pane(s0, s0 + 6, 0.5, 3.3, 0.04, lit=0.6, mullion=1.0)
    B.box("PConcrete", cx - 12, cx + 12, 0.0, 0.15, Z1, 321.2)
    # the open stalls along the sides: posts, a sloping roof, counters
    for (xw, sg) in ((X0, -1), (X1, 1)):
        xo = xw + sg * 6.6
        for z in np.arange(Z0 + 1.0, Z1 - 0.9, 3.4):
            B.box("Steel", min(xo, xo - sg * 0.15), max(xo, xo - sg * 0.15), 0.0, 3.0, z - 0.08, z + 0.08)
        q = [(xw + sg * 0.3, 3.7, Z0 + 0.5), (xw + sg * 0.3, 3.7, Z1 - 0.5), (xo + sg * 0.4, 3.0, Z1 - 0.5), (xo + sg * 0.4, 3.0, Z0 + 0.5)]
        B.quad("MetalRoof", q, (sg * 0.7, 6.6, 0), scale=2.0)
        B.quad("MetalRoof", q, (-sg * 0.7, -6.6, 0), scale=2.0)
        B.box("PaintGreen", min(xo + sg * 0.4, xo + sg * 0.5), max(xo + sg * 0.4, xo + sg * 0.5), 2.6, 3.05, Z0 + 0.5, Z1 - 0.5)
        cols = ["PaintRed", "PaintYellow", "PaintBlue", "PaintGreen"]
        z = Z0 + 1.4
        i = 0
        while z + 2.6 < Z1 - 1.0:
            xa, xb = sorted((xo - sg * 1.3, xo - sg * 0.3))
            B.box("Wood", xa, xb, 0.0, 0.95, z, z + 2.6, top="Wood")
            B.quad(cols[i % 4], [(xb if sg > 0 else xa, 0.1, z + 0.05), (xb if sg > 0 else xa, 0.1, z + 2.55),
                                 (xb if sg > 0 else xa, 0.85, z + 2.55), (xb if sg > 0 else xa, 0.85, z + 0.05)],
                   (sg, 0, 0))
            z += 3.4
            i += 1
    # the back: a loading dock, its doors
    B.box("ConcreteSMDark", cx - 10, cx + 10, 0.0, 1.2, Z0 - 3.0, Z0)
    bw = hw["-z"]
    for s in (X1 - cx - 7, X1 - cx - 1, X1 - cx + 5):
        bw.box("SteelDark", s - 2.2, s + 2.2, 1.2, 4.0, 0.0, 0.06)
    return B


def post_office():
    """the post office: two storeys, a glazed entrance pavilion with the letters on it (z 588.5, y 3.5..4.6), a clock
    tower on the corner with the radio mast"""
    B = Builder("PostOffice")
    X0, X1, Z0, Z1, H = 47.0, 77.0, 591.0, 609.0, 8.4
    B.box("PanelCream", X0, X1, 0.0, H, Z0, Z1, top="Roofing")
    B.box("ConcreteSMDark", X0 - 0.1, X1 + 0.1, 0.0, 0.7, Z0 - 0.1, Z1 + 0.1, skip=("+y",))
    B.box("ConcreteSM", X0 - 0.4, X1 + 0.4, H, H + 0.6, Z0 - 0.4, Z1 + 0.4, bottom=True, skip=("+y",))   # the cornice
    B.quad("Roofing", [(X0, H + 0.4, Z0), (X1, H + 0.4, Z0), (X1, H + 0.4, Z1), (X0, H + 0.4, Z1)], (0, 1, 0))
    ws = walls(B, X0, X1, Z0, Z1)
    for key, w in ws.items():
        L = (X1 - X0) if key in ("-z", "+z") else (Z1 - Z0)
        bays = int(round(L / 3.0))
        for i in range(bays):
            s0, s1 = i * L / bays, (i + 1) * L / bays
            if key == "-z" and s0 < X1 - 70.2:
                continue   # behind the tower
            behind = key == "-z" and s0 > X1 - 68.4 and s1 < X1 - 55.6     # behind the pavilion: no ground floor
            if behind:
                pass
            elif key == "+z" and i in (2, 3):
                w.box("SteelDark", s0 + 0.3, s1 - 0.3, 0.0, 3.0, 0.0, 0.05)     # the parcels' doors
            else:
                w.pane(s0 + 0.35, s1 - 0.35, 1.0, 3.4, 0.03, lit=0.3, mullion=1.2)
            w.pane(s0 + 0.35, s1 - 0.35, 5.0, 7.4, 0.03, lit=0.3, mullion=1.2)
            w.box("ConcreteSM", s0 + 0.2, s1 - 0.2, 0.85, 1.0, 0.0, 0.2)
            w.box("ConcreteSM", s0 + 0.2, s1 - 0.2, 4.85, 5.0, 0.0, 0.2)
        for i in range(bays + 1):
            w.box("ConcreteSM", i * L / bays - 0.25, i * L / bays + 0.25, 0.7, H, 0.0, 0.3)
        w.box("ConcreteSM", 0, L, 3.9, 4.3, 0.0, 0.25)
    # the entrance pavilion: glass, the fascia with the letters, the landing
    B.box("ConcreteSM", 56.0, 68.0, 3.3, 4.8, 588.55, Z0, top="Roofing", bottom=True)
    pw = Wall(B, (56.0, 588.6), (1, 0), (0, -1))
    for i in range(4):
        pw.pane(i * 3 + 0.12, (i + 1) * 3 - 0.12, 0.2, 3.3, 0.0, lit=0.7, mullion=1.0)
        pw.box("SteelDark", i * 3 - 0.12, i * 3 + 0.12, 0.2, 3.3, -0.05, 0.05)
    pw.box("SteelDark", 12 - 0.12, 12 + 0.12, 0.2, 3.3, -0.05, 0.05)
    for x in (56.0, 68.0):
        Wall(B, (x, 588.6), (0, 1), (-1 if x < 60 else 1, 0)).pane(0.1, 2.3, 0.2, 3.3, 0.0, lit=0.5, mullion=1.1)
    B.box("ConcreteSMDark", 55.8, 68.2, 0.0, 0.2, 588.4, Z0)
    B.box("PConcrete", 56.5, 67.5, 0.0, 0.15, 586.3, 588.4)
    # the clock tower at the east corner, the radio mast on it
    TX0, TX1, TZ0, TZ1, TH = 70.4, 76.6, 588.8, 595.0, 16.0
    B.box("PanelCream", TX0, TX1, 0.0, TH, TZ0, TZ1, skip=("+y",))
    B.box("ConcreteSM", TX0 - 0.35, TX1 + 0.35, TH, TH + 0.5, TZ0 - 0.35, TZ1 + 0.35, bottom=True, top="Roofing")
    B.box("ConcreteSMDark", TX0 - 0.1, TX1 + 0.1, 0.0, 0.7, TZ0 - 0.1, TZ1 + 0.1, skip=("+y",))
    tw = walls(B, TX0, TX1, TZ0, TZ1)
    for key, w in tw.items():
        L = 6.2
        w.box("ConcreteSM", -0.1, 0.4, 0.7, TH, 0.0, 0.25)
        w.box("ConcreteSM", L - 0.4, L + 0.1, 0.7, TH, 0.0, 0.25)
        if key in ("-z", "+x"):
            w.pane(2.4, 3.8, 1.4, 11.0, 0.03, lit=0.4, mullion=1.4)
        w.box("ConcreteSM", 0.4, L - 0.4, 11.4, 15.6, 0.0, 0.08)
        w.quad("Clock", 1.3, 4.9, 11.7, 15.3, 0.1, uv=[(0, 0), (1, 0), (1, 1), (0, 1)])
    mx, mz = (TX0 + TX1) / 2, (TZ0 + TZ1) / 2
    for (dx, dz) in ((-0.6, -0.6), (0.6, -0.6), (0.6, 0.6), (-0.6, 0.6)):
        B.box("Steel", mx + dx - 0.05, mx + dx + 0.05, TH + 0.5, TH + 9.0, mz + dz - 0.05, mz + dz + 0.05)
    for y in np.arange(TH + 1.5, TH + 9.0, 1.5):
        B.box("Steel", mx - 0.65, mx + 0.65, y, y + 0.06, mz - 0.65, mz + 0.65, top="Steel")
    B.box("Steel", mx - 0.04, mx + 0.04, TH + 9.0, TH + 12.0, mz - 0.04, mz + 0.04)
    for y in (TH + 7.0, TH + 10.0):
        B.box("SteelDark", mx - 1.4, mx + 1.4, y, y + 0.08, mz - 0.04, mz + 0.04)
        B.box("SteelDark", mx - 0.04, mx + 0.04, y, y + 0.08, mz - 1.4, mz + 1.4)
    # on the roof: a skylight, vents
    B.box("Glass", 52.0, 64.0, H + 0.4, H + 1.2, 598.0, 604.0, top="Glass")
    for x in (49.5, 66.0):
        B.box("Steel", x, x + 1.2, H + 0.4, H + 1.4, 605.5, 606.7)
    return B


def cinema():
    """the cinema "Pobeda": the glazed foyer under a cantilevered roof with the letters hanging from it (z 593.5,
    y 8.2..10.3), the hall behind with ribbed walls, a mosaic, its own letters (z 605, y 12.2..13.7)"""
    B = Builder("Cinema")
    # the foyer
    FX0, FX1, FZ0, FZ1, FH = -18.0, 18.0, 597.0, 605.05, 10.6
    B.box("PanelGrey", FX0 + 0.2, FX1 - 0.2, 0.0, FH, FZ0 + 0.2, FZ1, skip=("+y",))
    fw = Wall(B, (FX0, FZ0), (1, 0), (0, -1))
    for i in range(24):
        fw.pane(i * 1.5, (i + 1) * 1.5, 0.3, 3.2, 0.0, lit=0.5, mullion=1.5)
        fw.pane(i * 1.5, (i + 1) * 1.5, 3.4, 6.6, 0.0, lit=0.5, mullion=1.5)
        fw.pane(i * 1.5, (i + 1) * 1.5, 6.8, 10.1, 0.0, lit=0.4, mullion=1.5)
    for i in range(25):
        fw.box("SteelDark", i * 1.5 - 0.07, i * 1.5 + 0.07, 0.3, 10.1, -0.02, 0.18)
    for y in (3.2, 6.6):
        fw.box("SteelDark", 0, 36, y, y + 0.2, -0.02, 0.15)
    fw.box("SteelDark", 0, 36, 10.1, FH, -0.02, 0.1)
    for i in (11, 12):   # the doors
        fw.box("Steel", i * 1.5 + 0.1, (i + 1) * 1.5 - 0.1, 0.3, 2.6, 0.02, 0.06)
    for x in (FX0, FX1):   # the ends of the foyer: solid, a poster case each
        sg = -1 if x < 0 else 1
        B.box("ConcreteSM", min(x, x + sg * 0.4), max(x, x + sg * 0.4), 0.0, FH, FZ0, FZ1)
        ew = Wall(B, (x + sg * 0.4, FZ0 if sg > 0 else FZ1), (0, 1) if sg > 0 else (0, -1), (sg, 0))
        for k, col in enumerate(("PaintRed", "PaintBlue")):
            ew.box("SteelDark", 1.0 + k * 3.4, 3.8 + k * 3.4, 1.0, 4.6, 0.0, 0.12)
            ew.quad(col, 1.15 + k * 3.4, 3.65 + k * 3.4, 1.15, 4.45, 0.13)
            ew.quad("PaintYellow", 1.35 + k * 3.4, 3.45 + k * 3.4, 3.4, 4.1, 0.14)
    # the cantilevered roof, the board with the letters, its pylons
    B.box("ConcreteSM", -20.0, 20.0, FH, FH + 0.6, 593.8, FZ1, bottom=True, top="Roofing")
    B.box("ConcreteSMDark", -13.0, 13.0, 8.0, FH, 593.56, 594.1)
    for x in (-16.0, 16.0):
        B.box("ConcreteSM", x - 0.45, x + 0.45, 0.0, FH, 594.2, 595.1)
    # the steps, the landing
    B.box("ConcreteSM", -17.0, 17.0, 0.0, 0.15, 593.8, 595.4)
    B.box("PConcrete", -17.0, 17.0, 0.0, 0.3, 595.4, FZ0)
    # the hall: x -20..20, z 605..627.5, 16 high; ribs; the front wall above the foyer with the letters
    HX0, HX1, HZ0, HZ1, HH = -20.0, 20.0, FZ1, 627.5, 16.0
    B.box("PanelGrey", HX0, HX1, 0.0, HH, HZ0, HZ1, top="Roofing")
    B.box("PanelCream", -8.0, 8.0, FH + 0.6, HH - 0.3, HZ0 - 0.05, HZ0)
    B.box("ConcreteSM", HX0 - 0.3, HX1 + 0.3, HH, HH + 0.7, HZ0 - 0.3, HZ1 + 0.3, skip=("+y",), bottom=True)
    B.quad("Roofing", [(HX0, HH + 0.4, HZ0), (HX1, HH + 0.4, HZ0), (HX1, HH + 0.4, HZ1), (HX0, HH + 0.4, HZ1)], (0, 1, 0))
    hw = walls(B, HX0, HX1, HZ0, HZ1)
    for key in ("-x", "+x", "+z"):
        w = hw[key]
        L = (HZ1 - HZ0) if key != "+z" else (HX1 - HX0)
        for s in np.arange(1.25, L, 2.5):
            if key == "-x" and 5.0 < s < 18.5:
                continue   # the mosaic
            w.box("ConcreteSM", s - 0.2, s + 0.2, 0.0, HH, 0.0, 0.55)
        w.box("ConcreteSMDark", 0, L, 0.0, 0.5, 0.0, 0.6)
        if key != "+z":    # the exits, with small canopies
            for s in (L - 9.4, L - 17.4):
                if key == "-x":
                    s = L - s
                w.box("SteelDark", s - 0.9, s + 0.9, 0.5, 2.7, 0.0, 0.05)
                w.box("ConcreteSM", s - 1.3, s + 1.3, 2.9, 3.15, 0.0, 1.4, bottom=True)
    mw = hw["-x"]
    mw.box("ConcreteSMDark", 5.4, 18.1, 2.6, 14.4, 0.0, 0.12)
    mw.quad("MosaicCinema", 5.6, 17.9, 2.8, 14.2, 0.13, uv=[(0, 0), (1, 0), (1, 1), (0, 1)])
    # on the roof: the projection room's vents, a ventilation box
    B.box("PanelGrey", -6.0, 6.0, HH + 0.4, HH + 2.4, 608.0, 612.0, top="Roofing")
    for x in (-12.0, 10.0):
        B.box("Steel", x, x + 2.0, HH + 0.4, HH + 1.6, 618.0, 620.0)
    return B


def universal():
    """the department store: a shop window all along the ground floor under a long canopy, two floors behind a
    screen of aluminium fins, a mosaic on its west end, the letters on the roof on steel frames (z 586.9 and 607.1,
    y 14.6..18.2), flags in front"""
    B = Builder("Universal")
    X0, X1, Z0, Z1, GF, H = 133.0, 197.0, 586.0, 608.0, 4.7, 13.5
    B.box("PanelCream", X0, X1, GF, H, Z0, Z1, skip=("+y",))
    B.box("PanelGrey", X0 + 0.4, X1 - 0.4, 0.0, GF, Z0 + 0.4, Z1, skip=("+y",))
    B.box("ConcreteSM", X0 - 0.25, X1 + 0.25, H, H + 0.7, Z0 - 0.25, Z1 + 0.25, skip=("+y",), bottom=True)
    B.quad("Roofing", [(X0, H + 0.4, Z0), (X1, H + 0.4, Z0), (X1, H + 0.4, Z1), (X0, H + 0.4, Z1)], (0, 1, 0))
    ws = walls(B, X0, X1, Z0, Z1)
    # the shop windows, the doors in the middle, the landing
    gw = Wall(B, (X1 - 0.4, Z0 + 0.4), (-1, 0), (0, -1))
    L = X1 - X0 - 0.8
    for i in range(int(L // 3.0)):
        s0, s1 = i * 3.0 + 0.1, (i + 1) * 3.0 - 0.1
        gw.pane(s0, s1, 0.5, 3.9, 0.0, lit=0.6, mullion=1.5)
        gw.box("SteelDark", s1, s1 + 0.2, 0.0, GF, -0.05, 0.08)
    gw.box("ConcreteSMDark", 0, L, 0.0, 0.5, 0.0, 0.1)
    gw.box("SteelDark", 0, L, 3.9, GF, -0.02, 0.06)
    for x in (159.0, 163.0, 167.0):
        B.box("Steel", x + 0.2, x + 3.8, 0.5, 2.7, Z0 + 0.25, Z0 + 0.32)
    B.box("PConcrete", 157.0, 173.0, 0.0, 0.15, 582.8, Z0 + 0.4)
    # the long canopy on columns
    B.box("ConcreteSM", X0 - 0.5, X1 + 0.5, GF - 0.45, GF, 581.0, Z0, bottom=True, top="Roofing")
    B.box("PaintRed", X0 - 0.5, X1 + 0.5, GF - 0.45, GF - 0.3, 580.95, 581.0)
    for x in np.arange(X0 + 1.0, X1 - 0.9, 8.0):
        B.box("Steel", x - 0.15, x + 0.15, 0.0, GF - 0.45, 581.5, 581.8)
    # the upper floors: two ribbons of windows behind the fins
    fw = ws["-z"]
    L = X1 - X0
    for (y0, y1) in ((5.6, 8.4), (9.6, 12.4)):
        fw.pane(1.0, L - 1.0, y0, y1, 0.02, lit=0.3, mullion=2.0)
    for s in np.arange(1.0, L - 0.9, 1.2):
        fw.box("Steel", s - 0.05, s + 0.05, GF + 0.4, H - 0.3, 0.3, 0.95)
    fw.box("Steel", 0.6, L - 0.6, GF + 0.3, GF + 0.42, 0.25, 1.0)
    fw.box("Steel", 0.6, L - 0.6, H - 0.42, H - 0.3, 0.25, 1.0)
    bw = ws["+z"]
    for (y0, y1) in ((5.6, 8.4), (9.6, 12.4)):
        for i in range(10):
            bw.pane(2 + i * 6.2, 6.2 + i * 6.2, y0, y1, 0.02, lit=0.2, mullion=1.4)
    for key in ("-x", "+x"):
        w = ws[key]
        w.box("ConcreteSM", -0.3, 0.4, 0.0, H, 0.0, 0.3)
        w.box("ConcreteSM", Z1 - Z0 - 0.4, Z1 - Z0 + 0.3, 0.0, H, 0.0, 0.3)
        if key == "-x":
            w.box("ConcreteSMDark", 2.6, 19.4, 5.6, 12.9, 0.0, 0.1)
            w.quad("MosaicUniv", 2.8, 19.2, 5.8, 12.7, 0.11, uv=[(0, 0), (1, 0), (1, 1), (0, 1)])
        else:
            w.pane(3.0, 6.0, 1.0, 12.4, 0.02, lit=0.4, mullion=1.5)      # the staircase
        w.pane(8.0, 14.0, 0.8, 3.6, 0.02, lit=0.4, mullion=1.5)
    # the back: the loading docks
    B.box("ConcreteSMDark", 150.0, 180.0, 0.0, 1.2, Z1, 611.0)
    for x in (154.0, 162.0, 170.0):
        bw.box("SteelDark", x - X0, x - X0 + 5.0, 1.2, 4.2, 0.0, 0.06)
    B.box("ConcreteSM", 150.0, 180.0, 4.6, 4.9, Z1, 611.0, bottom=True)
    # the letters' frames on the roof: posts, rails, struts
    for (zl, sg) in ((586.9, 1), (607.1, -1)):
        zr = zl + sg * 0.05
        B.box("Steel", 155.0, 175.0, 14.75, 14.9, min(zr, zr + sg * 0.12), max(zr, zr + sg * 0.12))
        B.box("Steel", 155.0, 175.0, 17.9, 18.05, min(zr, zr + sg * 0.12), max(zr, zr + sg * 0.12))
        for x in np.linspace(155.5, 174.5, 9):
            B.box("Steel", x - 0.06, x + 0.06, H + 0.4, 18.3, min(zr + sg * 0.12, zr + sg * 0.26), max(zr + sg * 0.12, zr + sg * 0.26))
            B.box("Steel", x - 0.05, x + 0.05, H + 0.4, 16.0, min(zr + sg * 1.4, zr + sg * 1.5), max(zr + sg * 1.4, zr + sg * 1.5))
            B.box("Steel", x - 0.04, x + 0.04, 15.9, 16.0, min(zr + sg * 0.2, zr + sg * 1.5), max(zr + sg * 0.2, zr + sg * 1.5))
    # machine rooms
    B.box("PanelGrey", 138.0, 146.0, H + 0.4, H + 3.0, 595.0, 603.0, top="Roofing")
    B.box("PanelGrey", 186.0, 192.0, H + 0.4, H + 2.6, 594.0, 600.0, top="Roofing")
    # the flags in front
    cols = ["PaintRed", "PaintBlue", "PaintYellow", "PaintGreen", "PaintRed", "PaintWhite", "PaintBlue", "PaintRed"]
    for i, x in enumerate(np.linspace(143.5, 186.5, 8)):
        B.lathe("Steel", [(0.07, 0.0), (0.05, 10.0)], x, 577.4, 8)
        B.lathe("Gold", [(0.0, 9.95), (0.12, 10.05), (0.0, 10.2)], x, 577.4, 8)
        for sg in (-1, 1):
            B.quad(cols[i], [(x + 0.06, 8.0, 577.4 + sg * 0.01), (x + 1.9, 8.0, 577.4 + sg * 0.01),
                             (x + 1.9, 9.3, 577.4 + sg * 0.01), (x + 0.06, 9.3, 577.4 + sg * 0.01)], (0, 0, sg))
        B.box("ConcreteSM", x - 0.3, x + 0.3, 0.0, 0.3, 577.1, 577.7)
    return B


def kindergarten():
    """the kindergarten: two storeys of big windows over coloured panels, its letters on the fascia (z 430.1,
    y 6..7), two one-storey wings behind round a yard with a sleeping veranda, a mosaic for the children"""
    B = Builder("Kindergarten")
    X0, X1, Z0, Z1, H = 350.0, 390.0, 418.0, 430.0, 5.9
    B.box("PanelCream", X0, X1, 0.0, H, Z0, Z1, skip=("+y",))
    B.box("PanelCream", X0 - 0.2, X1 + 0.2, H, 7.45, Z0 - 0.2, 430.05, skip=("+y",), bottom=True)   # the fascia
    B.box("ConcreteSM", X0 - 0.3, X1 + 0.3, 7.45, 7.7, Z0 - 0.3, 430.15, top="Roofing", bottom=True)
    B.box("ConcreteSMDark", X0 - 0.1, X1 + 0.1, 0.0, 0.5, Z0 - 0.1, Z1 + 0.1, skip=("+y",))
    cols = ["PaintRed", "PaintYellow", "PaintBlue", "PaintGreen"]
    ws = walls(B, X0, X1, Z0, Z1)
    for key, w in ws.items():
        L = (X1 - X0) if key in ("-z", "+z") else (Z1 - Z0)
        bays = int(round(L / 3.4))
        for i in range(bays):
            s0, s1 = i * L / bays + 0.25, (i + 1) * L / bays - 0.25
            c = cols[(i + (2 if key in ("-x", "+x") else 0)) % 4]
            for (yb, y0, y1) in ((0.5, 1.0, 2.9), (3.3, 3.9, 5.6)):
                if key == "+z" and abs((s0 + s1) / 2 - L / 2) < 2.0 and yb < 1:
                    continue   # the door
                w.quad(c, s0, s1, yb, y0, 0.06)
                w.pane(s0, s1, y0, y1, 0.03, lit=0.35, mullion=0.9)
            w.box("ConcreteSM", s0 - 0.05, s1 + 0.05, 2.9, 3.3, 0.0, 0.35, bottom=True)
        for i in range(bays + 1):
            w.box("ConcreteSM", i * L / bays - 0.25, i * L / bays + 0.25, 0.5, H, 0.0, 0.15)
    # the entrance: a canopy on two round columns, the door, the landing
    cx = (X0 + X1) / 2
    B.box("SteelDark", cx - 1.4, cx + 1.4, 0.5, 2.7, Z1, Z1 + 0.05)
    B.box("ConcreteSM", cx - 4.0, cx + 4.0, 2.9, 3.2, Z1, 432.4, bottom=True, top="Roofing")
    B.box("PaintYellow", cx - 4.0, cx + 4.0, 2.95, 3.15, 432.38, 432.42)
    for x in (cx - 3.4, cx + 3.4):
        B.lathe("PaintWhite", [(0.15, 0.15), (0.15, 2.9)], x, 431.8, 10)
    B.box("PConcrete", cx - 4.0, cx + 4.0, 0.0, 0.15, Z1, 432.4)
    # the wings and the veranda round the yard behind
    for (a, b) in ((X0, X0 + 12.0), (X1 - 12.0, X1)):
        B.box("PanelCream", a, b, 0.0, 3.6, 410.0, Z0, skip=("+z",), top="Roofing")
        B.box("ConcreteSM", a - 0.25, b + 0.25, 3.6, 3.9, 409.75, Z0, bottom=True, top="Roofing")
        B.box("ConcreteSMDark", a - 0.1, b + 0.1, 0.0, 0.5, 409.9, Z0, skip=("+y", "+z"))
        for w in walls(B, a, b, 410.0, Z0).values():
            if abs(w.n[1]) > 0.5 and w.n[1] > 0:
                continue
            L2 = 12.0 if abs(w.n[1]) > 0.5 else Z0 - 410.0
            for i in range(int(L2 // 3.0)):
                s0 = i * L2 / int(L2 // 3.0) + 0.4
                s1 = (i + 1) * L2 / int(L2 // 3.0) - 0.4
                w.quad(cols[i % 4], s0, s1, 0.5, 1.0, 0.06)
                w.pane(s0, s1, 1.0, 2.9, 0.03, lit=0.3, mullion=0.9)
    B.box("Wood", 362.5, 377.5, 0.0, 0.4, 410.0, 414.0, top="Wood")
    for x in np.linspace(363.0, 377.0, 6):
        B.box("PaintWhite", x - 0.1, x + 0.1, 0.4, 3.0, 410.2, 410.4)
    B.box("ConcreteSM", 362.3, 377.7, 3.0, 3.25, 409.8, 414.2, bottom=True, top="Roofing")
    B.box("PaintGreen", 362.3, 377.7, 2.8, 3.0, 409.8, 409.85)
    # the mosaic on the east end
    ew = ws["+x"]
    ew.box("ConcreteSMDark", 1.3, 10.7, 0.9, 5.6, 0.15, 0.25)
    ew.quad("MosaicKids", 1.5, 10.5, 1.1, 5.4, 0.26, uv=[(0, 0), (1, 0), (1, 1), (0, 1)])
    return B


def petrom():
    """the filling station: the canopy over two islands of pumps (its letters on the fascia at x 118.9 / 131.1,
    y 5.5..6.1), lights under it, the shop with its letters (x 133.4, y 2.7..3.5), the price pylon"""
    B = Builder("Petrom")
    CX0, CX1, CZ0, CZ1 = 118.93, 131.07, 845.0, 869.0
    B.box("PaintBlue", CX0, CX1, 5.3, 6.3, CZ0, CZ1, top="Roofing", bottom=False)
    B.quad("PaintWhite", [(CX0, 5.3, CZ0), (CX1, 5.3, CZ0), (CX1, 5.3, CZ1), (CX0, 5.3, CZ1)], (0, -1, 0))
    B.box("PaintRed", CX0 - 0.02, CX1 + 0.02, 5.3, 5.42, CZ0 - 0.02, CZ1 + 0.02, skip=("+y",))
    for z in np.arange(CZ0 + 2.0, CZ1 - 1.9, 4.0):
        for x in (CX0 + 2.0, CX1 - 4.0):
            q = [(x, 5.28, z), (x + 2.0, 5.28, z), (x + 2.0, 5.28, z + 1.2), (x, 5.28, z + 1.2)]
            B.quad("PaintWhite", q, (0, -1, 0))
            B.lit_quad(q, (0, -1, 0))
    for x in (122.0, 128.0):
        B.box("ConcreteSM", x - 0.8, x + 0.8, 0.0, 0.2, 849.0, 865.0, top="ConcreteSM")
        B.box("PaintYellow", x - 0.82, x + 0.82, 0.0, 0.2, 848.95, 849.05)
        B.box("PaintYellow", x - 0.82, x + 0.82, 0.0, 0.2, 864.95, 865.05)
        for z in (851.0, 863.0):
            B.box("PaintWhite", x - 0.25, x + 0.25, 0.2, 5.3, z - 0.25, z + 0.25)
            B.box("PaintRed", x - 0.27, x + 0.27, 0.2, 0.8, z - 0.27, z + 0.27)
        for z in (855.0, 859.0):       # the pumps
            B.box("PaintWhite", x - 0.3, x + 0.3, 0.2, 1.9, z - 0.55, z + 0.55, top="PaintBlue")
            B.box("PaintBlue", x - 0.32, x + 0.32, 1.55, 1.95, z - 0.57, z + 0.57)
            for sg in (-1, 1):
                B.quad("Glass", [(x + sg * 0.31, 1.15, z - 0.35), (x + sg * 0.31, 1.15, z + 0.35),
                                 (x + sg * 0.31, 1.45, z + 0.35), (x + sg * 0.31, 1.45, z - 0.35)], (sg, 0, 0))
                B.box("SteelDark", min(x + sg * 0.3, x + sg * 0.42), max(x + sg * 0.3, x + sg * 0.42), 0.8, 1.05, z - 0.3, z - 0.15)
                B.box("SteelDark", min(x + sg * 0.3, x + sg * 0.42), max(x + sg * 0.3, x + sg * 0.42), 0.8, 1.05, z + 0.15, z + 0.3)
    # the shop: its front to the pumps, glass under a blue fascia with the letters
    SX0, SX1, SZ0, SZ1 = 133.5, 140.5, 842.0, 865.0
    B.box("PanelGrey", SX0 + 0.15, SX1, 0.0, 3.7, SZ0, SZ1, skip=("+y",))
    B.box("PaintBlue", SX0 - 0.05, SX1 + 0.1, 2.55, 3.7, SZ0 - 0.1, SZ1 + 0.1, skip=("+y",))
    B.box("ConcreteSM", SX0 - 0.6, SX1 + 0.3, 3.7, 4.05, SZ0 - 0.4, SZ1 + 0.4, bottom=True, top="Roofing")
    sw = Wall(B, (SX0 + 0.15, SZ1), (0, -1), (-1, 0))
    for i in range(int((SZ1 - SZ0) // 2.3)):
        s0, s1 = i * 2.3 + 0.08, (i + 1) * 2.3 - 0.08
        sw.pane(s0, s1, 0.25, 2.5, 0.0, lit=0.8, mullion=1.15)
        sw.box("SteelDark", s1, s1 + 0.16, 0.0, 2.55, -0.04, 0.06)
    sw.box("Steel", 7.4, 9.6, 0.25, 2.4, 0.02, 0.06)
    B.box("ConcreteSMDark", SX0, SX1, 0.0, 0.25, SZ0, SZ1)
    B.box("Steel", 137.0, 139.0, 4.05, 5.0, 846.0, 848.0)
    # the price pylon
    B.box("PaintBlue", 115.53, 116.07, 0.0, 7.2, 841.0, 844.0, top="PaintRed")
    B.box("PaintRed", 115.5, 116.1, 7.2, 7.45, 840.97, 844.03)
    for (x, sg) in ((115.52, -1), (116.08, 1)):
        B.quad("PaintWhite", [(x, 2.6, 841.25), (x, 2.6, 843.75), (x, 5.8, 843.75), (x, 5.8, 841.25)], (sg, 0, 0))
        for k in range(4):
            y = 2.85 + k * 0.75
            B.quad("SteelDark", [(x + sg * 0.005, y, 842.4), (x + sg * 0.005, y, 843.55), (x + sg * 0.005, y + 0.5, 843.55),
                                 (x + sg * 0.005, y + 0.5, 842.4)], (sg, 0, 0))
    B.box("ConcreteSM", 115.2, 116.4, 0.0, 0.3, 840.7, 844.3)
    return B


def textures():
    """the textures of the new materials (the south's mosaics, the church's walls and domes, the clock)"""
    C = lambda f: os.path.join(CITY, f)
    mosaic(C("mosaic_hotel.jpg"), 512, 768, 3)
    mosaic(C("mosaic_dk.jpg"), 1024, 480, 7)
    mosaic(C("mosaic_cinema.jpg"), 768, 768, 11)
    mosaic(C("mosaic_univ.jpg"), 1024, 448, 19)
    mosaic(C("mosaic_kids.jpg"), 1024, 512, 23)
    r = random.Random(5)
    # the church's plaster: a warm pale yellow, a little uneven
    a = np.full((512, 512, 3), (236, 214, 150), np.float32)
    a += np.random.RandomState(1).normal(0, 6, (512, 512, 1))
    blur = Image.fromarray(np.clip(a, 0, 255).astype(np.uint8))
    blur.save(C("church_wall.jpg"), quality=90)
    # the blue domes with gold stars
    im = Image.new("RGB", (512, 512), (36, 66, 140))
    d = ImageDraw.Draw(im)
    for _ in range(26):
        x, y, s = r.uniform(0, 512), r.uniform(0, 512), r.uniform(9, 14)
        pts = []
        for k in range(10):
            ang = -math.pi / 2 + k * math.pi / 5
            q = s if k % 2 == 0 else s * 0.42
            pts.append((x + math.cos(ang) * q, y + math.sin(ang) * q))
        d.polygon(pts, fill=(222, 182, 70))
    im.save(C("dome_blue.jpg"), quality=90)
    # the clock's face
    im = Image.new("RGB", (512, 512), (40, 44, 52))
    d = ImageDraw.Draw(im)
    d.ellipse((24, 24, 488, 488), fill=(236, 232, 218), outline=(190, 160, 70), width=14)
    for k in range(12):
        ang = k * math.pi / 6
        r0, r1 = 180, 215
        d.line((256 + math.sin(ang) * r0, 256 - math.cos(ang) * r0, 256 + math.sin(ang) * r1, 256 - math.cos(ang) * r1),
               fill=(30, 30, 30), width=12 if k % 3 == 0 else 6)
    d.line((256, 256, 256 + 120 * math.sin(4.2), 256 - 120 * math.cos(4.2)), fill=(20, 20, 20), width=12)
    d.line((256, 256, 256 + 170 * math.sin(0.5), 256 - 170 * math.cos(0.5)), fill=(20, 20, 20), width=7)
    d.ellipse((244, 244, 268, 268), fill=(20, 20, 20))
    im.save(C("clock.jpg"), quality=90)


NEW_MATERIALS = {"city_north.mtl": [("MosaicHotel", "mosaic_hotel.jpg"), ("MosaicDK", "mosaic_dk.jpg")],
                 "city_south.mtl": [("MosaicCinema", "mosaic_cinema.jpg"), ("MosaicUniv", "mosaic_univ.jpg"),
                                    ("MosaicKids", "mosaic_kids.jpg"), ("ChurchWall", "church_wall.jpg"),
                                    ("DomeBlue", "dome_blue.jpg"), ("Clock", "clock.jpg"), ("Paving", "p_square_diff.jpg")]}
PARTS = {"city_north.obj": [hotel, office, culture_house],
         "city_south.obj": [church, market, post_office, cinema, universal, kindergarten, petrom]}


def strip_marked(lines):
    marks = [k for k, l in enumerate(lines) if l.startswith("# --- remodel.py")]
    if marks:
        a = marks[0]
        b = a + 1
        while b < len(lines) and not lines[b].startswith("# --- "):
            b += 1
        lines = lines[:a] + lines[b:]
    while lines and lines[-1] == "":
        lines.pop()
    return lines


def main():
    textures()
    for mtl, mats in NEW_MATERIALS.items():
        path = os.path.join(CITY, mtl)
        text = open(path).read()
        for name, tex in mats:
            if "newmtl %s\n" % name not in text:
                text += ("\nnewmtl %s\nNs 16\nKa 1 1 1\nKd 1 1 1\nKs 0.2 0.2 0.2\nillum 2\nmap_Kd %s\nmap_Ks spec_low.jpg\n"
                         % (name, tex))
        open(path, "w").write(text)
    boxes = []     # the old buildings' boxes (their lit windows go)
    for part, makers in PARTS.items():
        builders = [m() for m in makers]
        names = {b.prefix for b in builders}
        path = os.path.join(CITY, part)
        lines = strip_marked(open(path, encoding="utf-8", errors="ignore").read().split("\n"))
        lines = [l[len(CUT):] if l.startswith(CUT) else l for l in lines]
        V, obj, gone, ext = [], None, 0, {}
        for k, l in enumerate(lines):
            if l.startswith("v "):
                V.append([float(a) for a in l.split()[1:4]])
            elif l.startswith("o "):
                obj = l[2:].strip()
            elif l.startswith("f ") and obj and obj.rsplit("_", 1)[0] in names:
                idx = [int(t.split("/")[0]) for t in l.split()[1:]]
                P = np.array([V[i - 1] if i > 0 else V[len(V) + i] for i in idx])
                if obj.rsplit("_", 1)[1] in KEEP:
                    area = np.linalg.norm(newell(P)) / 2
                    if area >= 1.5:
                        continue        # the letters stay (not the little plates by the doors)
                e = ext.setdefault(obj.rsplit("_", 1)[0], [P.min(axis=0), P.max(axis=0)])
                e[0], e[1] = np.minimum(e[0], P.min(axis=0)), np.maximum(e[1], P.max(axis=0))
                lines[k] = CUT + l
                gone += 1
        boxes += [(e[0][0] - 0.5, e[1][0] + 0.5, e[0][2] - 0.5, e[1][2] + 0.5) for e in ext.values()]
        out = [MARK]
        for b in builders:
            out += b.lines()
        open(path, "w", encoding="utf-8").write("\n".join(lines + out) + "\n")
        print("%s: %d old faces out, %d buildings in (%d faces)" % (part, gone, len(builders),
                                                                   sum(sum(len(f) for f in b.f.values()) for b in builders)))
        PARTS[part] = builders
    # city_lights.obj: their old lit windows out, the new ones in
    path = os.path.join(CITY, "city_lights.obj")
    lines = strip_marked(open(path, encoding="utf-8", errors="ignore").read().split("\n"))
    lines = [l[len(CUT):] if l.startswith(CUT) else l for l in lines]
    V = []
    gone = 0
    for k, l in enumerate(lines):
        if l.startswith("v "):
            V.append([float(a) for a in l.split()[1:4]])
        elif l.startswith("f "):
            idx = []
            for t in l.split()[1:]:
                i = int(t.split("/")[0])
                idx.append(i - 1 if i > 0 else len(V) + i)
            c = np.mean([V[i] for i in idx], axis=0)
            if any(x0 < c[0] < x1 and z0 < c[2] < z1 for (x0, x1, z0, z1) in boxes):
                lines[k] = CUT + l
                gone += 1
    out = [MARK]
    builders = [b for bs in PARTS.values() for b in bs]
    for b in builders:
        if b.lit:
            out += b.lit_lines()
    open(path, "w", encoding="utf-8").write("\n".join(lines + out) + "\n")
    print("city_lights.obj: %d old lit faces out, %d lit windows in" % (gone, sum(len(b.lit) for b in builders)))


if __name__ == "__main__":
    main()
