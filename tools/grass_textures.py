"""Generates the texture atlas of the grass tufts (models/grass/tufts.png).

usage: python tools/grass_textures.py      (needs numpy and Pillow)

Four tiles of 256 x 256, side by side, drawn as seen from the side (transparent background):
  0 - a tuft of grass          1 - grass with dandelions
  2 - grass with daisies and clover flowers          3 - a tall weed with seed heads
"""
import math
import os
import random

from PIL import Image, ImageDraw

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
OUT = os.path.join(ROOT, "models", "grass")
S = 256


def blades(d, r, count, height, spread, colors, width=(2, 4)):
    """thin curved blades growing from the bottom middle"""
    for _ in range(count):
        x0 = S / 2 + r.gauss(0, spread * 0.25)
        h = height * r.uniform(0.5, 1.0)
        lean = r.uniform(-1, 1) * spread
        col = r.choice(colors)
        shade = r.uniform(0.75, 1.15)
        col = tuple(int(min(255, c * shade)) for c in col) + (255,)
        w = r.uniform(*width)
        pts = []
        for i in range(9):
            t = i / 8.0
            pts.append((x0 + lean * t * t, S - 2 - h * t))
        for i in range(8):
            ww = max(1, int(w * (1 - i / 8.0)))
            d.line((pts[i], pts[i + 1]), fill=col, width=ww)


# the same greens as the 3D blades (grass.vert), converted from linear to sRGB: the atlas is loaded as sRGB
GREENS = [(111, 140, 63), (149, 173, 84), (125, 152, 70), (135, 160, 75), (118, 145, 60), (173, 166, 111)]


def tile_grass(seed):
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    r = random.Random(seed)
    d = ImageDraw.Draw(img)
    blades(d, r, 90, 200, 90, GREENS)
    return img


def flower(d, x, y, radius, petals, center):
    if petals is None:   # a dandelion: a fluffy yellow ball
        for _ in range(90):
            a, rr = random.uniform(0, 2 * math.pi), random.uniform(0, radius)
            d.ellipse((x + math.cos(a) * rr - 2, y + math.sin(a) * rr - 2, x + math.cos(a) * rr + 2,
                       y + math.sin(a) * rr + 2), fill=center)
        return
    for k in range(10):   # a daisy: white petals around a yellow middle
        a = 2 * math.pi * k / 10
        px, py = x + math.cos(a) * radius * 0.7, y + math.sin(a) * radius * 0.45
        d.ellipse((px - radius * 0.35, py - radius * 0.2, px + radius * 0.35, py + radius * 0.2), fill=petals)
    d.ellipse((x - radius * 0.3, y - radius * 0.25, x + radius * 0.3, y + radius * 0.25), fill=center)


def tile_dandelions(seed):
    img = tile_grass(seed)
    r = random.Random(seed + 100)
    random.seed(seed + 200)
    d = ImageDraw.Draw(img)
    for _ in range(r.randint(4, 6)):
        x, top = r.uniform(50, 206), r.uniform(70, 140)
        d.line((x, S - 2, x + r.uniform(-12, 12), top), fill=(118, 145, 60, 255), width=3)
        flower(d, x, top, r.uniform(16, 22), None, (245, 200, 30, 255))
    return img


def tile_daisies(seed):
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    r = random.Random(seed)
    random.seed(seed + 300)
    d = ImageDraw.Draw(img)
    blades(d, r, 70, 140, 100, GREENS)
    for _ in range(r.randint(6, 9)):
        x, top = r.uniform(40, 216), r.uniform(120, 190)
        d.line((x, S - 2, x + r.uniform(-8, 8), top), fill=(125, 152, 70, 255), width=2)
        if r.random() < 0.6:
            flower(d, x, top, r.uniform(15, 20), (225, 225, 215, 255), (235, 190, 40, 255))
        else:   # clover: a round pink-white head
            d.ellipse((x - 12, top - 12, x + 12, top + 12), fill=(215, 175, 190, 255))
    return img


def tile_weed(seed):
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    r = random.Random(seed)
    d = ImageDraw.Draw(img)
    blades(d, r, 40, 250, 70, [(120, 135, 70), (140, 150, 80), (110, 125, 60)], width=(3, 7))
    for _ in range(r.randint(3, 5)):   # seed heads at the top of tall stems
        x, top = r.uniform(70, 186), r.uniform(5, 40)
        d.line((x, S - 2, x + r.uniform(-15, 15), top), fill=(140, 140, 85, 255), width=3)
        for k in range(8):
            d.ellipse((x - 4, top + k * 5 - 3, x + 4, top + k * 5 + 3), fill=(165, 145, 95, 255))
    return img


def main():
    os.makedirs(OUT, exist_ok=True)
    atlas = Image.new("RGBA", (4 * S, S), (0, 0, 0, 0))
    for i, tile in enumerate([tile_grass(1), tile_dandelions(2), tile_daisies(3), tile_weed(4)]):
        atlas.alpha_composite(tile, (i * S, 0))
    # the transparent pixels get the average color of their tile: the mipmaps blend the edges of the blades with them,
    # with black they would get dark outlines
    for i in range(4):
        tile = atlas.crop((i * S, 0, (i + 1) * S, S))
        px = tile.load()
        opaque = [px[x, y] for y in range(S) for x in range(S) if px[x, y][3] > 128]
        avg = tuple(sum(c[k] for c in opaque) // len(opaque) for k in range(3))
        for y in range(S):
            for x in range(S):
                if px[x, y][3] == 0:
                    px[x, y] = avg + (0,)
        atlas.paste(tile, (i * S, 0))
    atlas.save(os.path.join(OUT, "tufts.png"))
    print("wrote", os.path.join(OUT, "tufts.png"))


if __name__ == "__main__":
    main()
