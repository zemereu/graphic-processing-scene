# height maps for the parallax occlusion mapping (shaders/basic/parallax.glsl), written as <name>_height.jpg
# (white = top) next to the textures, plus a "disp" line after the normal map in the materials that use them.
#  - hex and brick pavers: the normal maps match the colors, so the height is the surface whose slopes fit
#    the normals best (Frankot-Chellappa: the slopes integrated in the frequency domain; stays tileable)
#  - the two cobblestones: their normal maps were of other stones than the color textures, so the height comes
#    from the color (the joints are dark) and the normal maps are made again from it, to match the stones
#  - concrete, square and patterned slabs: nearly flat, no parallax
# usage: python tools/height_maps.py   (from the project folder)
import glob
import os
import re

import numpy as np
from PIL import Image

FROM_NORMALS = ["p_hex", "p_brick"]
FROM_COLOR = ["p_cobble_grey", "p_cobble_color"]
SIZE = 1024


def stretch(z, low=1.0, high=99.5):
    lo, hi = np.percentile(z, low), np.percentile(z, high)
    return np.clip((z - lo) / max(hi - lo, 1e-6), 0.0, 1.0)


def height_from_normals(path):
    n = np.asarray(Image.open(path).convert("RGB"), dtype=np.float64) / 255.0 * 2.0 - 1.0
    nz = np.maximum(n[..., 2], 0.2)
    p = -n[..., 0] / nz   # dz/dx
    q = n[..., 1] / nz    # dz/drow: the rows go down, V (green, OpenGL style) goes up
    h, w = p.shape
    U, V = np.meshgrid(np.fft.fftfreq(w) * 2.0 * np.pi, np.fft.fftfreq(h) * 2.0 * np.pi)
    denom = U * U + V * V
    denom[0, 0] = 1.0
    Z = (-1j * U * np.fft.fft2(p) - 1j * V * np.fft.fft2(q)) / denom
    Z[0, 0] = 0.0
    z = np.real(np.fft.ifft2(Z)).astype(np.float32)
    return stretch(z - blur(z, 24.0))   # without the slow drift the integration leaves (tilted tiles)


def blur(a, radius):
    # a Gaussian blur in the frequency domain: it wraps around the edges, so the texture stays tileable
    h, w = a.shape
    U, V = np.meshgrid(np.fft.fftfreq(w), np.fft.fftfreq(h))
    kernel = np.exp(-2.0 * (np.pi * radius) ** 2 * (U * U + V * V))
    return np.real(np.fft.ifft2(np.fft.fft2(a) * kernel)).astype(np.float32)


def height_from_color(path):
    rgb = np.asarray(Image.open(path).convert("RGB").resize((SIZE, SIZE), Image.LANCZOS), dtype=np.float32) / 255.0
    lum = rgb @ np.array([0.299, 0.587, 0.114], dtype=np.float32)
    # dark joints low, stones high: the local brightness against the area around, smoothed into rounded tops
    detail = blur(lum, 2.0) - blur(lum, 28.0)
    stones = blur(np.clip(detail * 6.0 + 0.5, 0.0, 1.0), 4.0)
    z = 0.8 * stones + 0.2 * blur(lum, 1.0)
    return stretch(z, 2.0, 99.0)


def normals_from_height(z, strength=6.0):
    dx = (np.roll(z, -1, axis=1) - np.roll(z, 1, axis=1)) * 0.5 * strength
    drow = (np.roll(z, -1, axis=0) - np.roll(z, 1, axis=0)) * 0.5 * strength
    n = np.stack([-dx, drow, np.ones_like(z)], axis=-1)   # green = +V = up the image
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    return ((n * 0.5 + 0.5) * 255.0 + 0.5).astype(np.uint8)


def save_height(z, path):
    Image.fromarray((z * 255.0 + 0.5).astype(np.uint8), "L").save(path, quality=92)
    print("wrote", path)


def main():
    made = set()
    for name in FROM_NORMALS:
        for normal_map in sorted(glob.glob("models/*/" + name + "_nrm.jpg")):
            save_height(height_from_normals(normal_map), normal_map.replace("_nrm.jpg", "_height.jpg"))
            made.add(name)
    for name in FROM_COLOR:
        for color in sorted(glob.glob("models/*/" + name + "_diff.jpg")):
            z = height_from_color(color)
            save_height(z, color.replace("_diff.jpg", "_height.jpg"))
            Image.fromarray(normals_from_height(blur(z, 1.0)), "RGB").save(color.replace("_diff.jpg", "_nrm.jpg"), quality=92)
            print("wrote", color.replace("_diff.jpg", "_nrm.jpg"))
            made.add(name)
    for mtl in glob.glob("models/*/*.mtl"):
        text = open(mtl).read()
        changed = text
        for name in made:
            if os.path.exists(os.path.join(os.path.dirname(mtl), name + "_height.jpg")):
                pattern = r"(map_bump " + re.escape(name) + r"_nrm\.jpg\n)(?!disp )"
                changed = re.sub(pattern, r"\1disp " + name + "_height.jpg\n", changed)
        if changed != text:
            open(mtl, "w").write(changed)
            print("updated", mtl)


if __name__ == "__main__":
    main()
