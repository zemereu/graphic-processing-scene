"""All the text in the scene in Russian, and signs that can be seen from behind.

usage: python tools/russian_signs.py        (needs numpy, scipy and Pillow; a Cyrillic font: DejaVu Sans)

1. Redraws the textures with text, in the same layout and colors, with Russian text:
   - models/city/city_signs.png: the 40 strips of the town's signs (shops, the cinema, the checkpoint of the zone...)
   - Palatul Telefoanelor's sign and graffiti, the signs on Genex, the texts of the Administrative Palace,
     the license plates and the taxi signs of the cars
2. The signs are flat faces drawn from one side only (back-face culling): seen from behind, a freestanding sign
   vanished. Every face of a sign material gets a back face (same vertices, opposite winding and normal) with a
   "back" texture: grey metal, cut out like the front (letters seen from behind are letters' backs); the flags get
   their own picture, mirrored, as real flags do.
"""
import os
import random
import re

import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
M = lambda *p: os.path.join(ROOT, "models", *p)
FONT_DIR = "/usr/share/fonts/truetype/dejavu/"
FONTS = [os.path.join(FONT_DIR, f) for f in ("DejaVuSans-Bold.ttf", "DejaVuSansCondensed-Bold.ttf")]
if not os.path.exists(FONTS[0]):   # Windows
    FONTS = ["C:/Windows/Fonts/arialbd.ttf", "C:/Windows/Fonts/arialbd.ttf"]
rng = random.Random(1986)


def font(size, condensed=False):
    return ImageFont.truetype(FONTS[1 if condensed else 0], size)


def fit_text(draw, text, box_w, box_h, condensed=False):
    """the largest font with which the text fits in box_w x box_h"""
    size = int(box_h * 1.4)
    while size > 6:
        f = font(size, condensed)
        l, t, r, b = draw.textbbox((0, 0), text, font=f)
        if r - l <= box_w and b - t <= box_h:
            return f, (l, t, r, b)
        size -= 2
    return font(6, condensed), draw.textbbox((0, 0), text, font=font(6, condensed))


def centered(img, text, color, box, condensed=False, fill_h=0.62):
    """text centered in box = (x0, y0, x1, y1) of img"""
    d = ImageDraw.Draw(img)
    x0, y0, x1, y1 = box
    f, (l, t, r, b) = fit_text(d, text, (x1 - x0) * 0.92, (y1 - y0) * fill_h, condensed)
    d.text(((x0 + x1) / 2 - (l + r) / 2, (y0 + y1) / 2 - (t + b) / 2), text, font=f, fill=color)


# ----------------------------------------------------------------------------------------------------------------
# 1. the texts
# ----------------------------------------------------------------------------------------------------------------

CITY_SIGNS = [   # the 40 strips of city_signs.png, top to bottom (Romanian -> Russian)
    "ПРОДУКТЫ", "АПТЕКА", "КОНДИТЕРСКАЯ", "КНИГИ", "ДОМ КУЛЬТУРЫ", "ГОСТИНИЦА «ВОЛГА»", "КОЛХОЗНЫЙ РЫНОК",
    "СРЕДНЯЯ ШКОЛА № 5", "ДЕТСКИЙ САД № 12", "СТОП  -  КОНТРОЛЬ", "ЗОНА ОТЧУЖДЕНИЯ", "ОСТАНОВКА",
    "ДОБРО ПОЖАЛОВАТЬ", "ТАБАК", "ЧАСЫ - ЮВЕЛИРТОРГ", "МЯСО", "УНИВЕРМАГ", "КИНОТЕАТР «ПОБЕДА»", "ПОЧТА",
    "ПОЛИКЛИНИКА", "АЗС", "БЕНЗИН  ДИЗЕЛЬ  ГАЗ", "ФИЛЬМ  -  СЕГОДНЯ", "БИБЛИОТЕКА", "ХЛЕБ", "ЦВЕТЫ",
    "НЕДЕЛЯ КИНО", "ПРОМТОВАРЫ", "ОПТИКА", "ПАРИКМАХЕРСКАЯ", "СБЕРКАССА", "СТОЛОВАЯ", "МОРОЖЕНОЕ", "СОЮЗПЕЧАТЬ",
    "СКОРАЯ ПОМОЩЬ", "ВХОД", "ВЫХОД", "АВТОМОЙКА", "КАССА", "РЕГИСТРАТУРА"]


def colors_of(strip):
    """background (RGBA, or None if transparent) and text color of one strip of the original"""
    a = strip.reshape(-1, 4).astype(int)
    opaque = a[a[:, 3] > 128]
    if len(opaque) < 0.5 * len(a):
        bg = None
        text = np.median(opaque[:, :3], axis=0) if len(opaque) else np.array([200, 200, 200])
    else:
        border = np.concatenate([strip[:6].reshape(-1, 4), strip[-6:].reshape(-1, 4),
                                 strip[:, :6].reshape(-1, 4), strip[:, -6:].reshape(-1, 4)])
        bg = np.median(border, axis=0)
        far = opaque[np.abs(opaque[:, :3] - bg[:3]).sum(axis=1) > 120]
        text = np.median(far[:, :3], axis=0) if len(far) else 255 - bg[:3]
    return bg, tuple(int(c) for c in text)


def city_signs(src):
    orig = np.asarray(Image.open(src).convert("RGBA"))
    h, w = orig.shape[:2]
    n = len(CITY_SIGNS)
    sh = h // n
    out = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    for i, text in enumerate(CITY_SIGNS):
        bg, color = colors_of(orig[i * sh:(i + 1) * sh])
        strip = Image.new("RGBA", (w, sh), (0, 0, 0, 0) if bg is None else tuple(int(c) for c in bg))
        centered(strip, text, color + (255,), (0, 0, w, sh), condensed=len(text) > 12)
        out.paste(strip, (0, i * sh))
    return out


def telefoane_sign(src):
    orig = np.asarray(Image.open(src).convert("RGBA"))
    color = tuple(int(c) for c in np.median(orig[orig[..., 3] > 128][:, :3], axis=0)) + (255,)
    img = Image.new("RGBA", (orig.shape[1], orig.shape[0]), (0, 0, 0, 0))
    centered(img, "ТЕЛЕФОНЫ", color, (0, 0, img.width, img.height), fill_h=0.6)
    return img


def graffiti(src):
    """four crossed-out tags, as in the original"""
    w, h = Image.open(src).size
    img = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    tags = [("ХАОС", (215, 30, 50), (255, 255, 255), (40, 90, 220)),
            ("ПАНК", (30, 90, 220), (20, 20, 20), (250, 190, 30)),
            ("ЦОЙ", (250, 200, 30), (20, 20, 20), (30, 160, 60)),
            ("КИНО", (30, 160, 70), (255, 255, 255), (220, 30, 40))]
    for k, (text, fill, outline, scribble) in enumerate(tags):
        cx, cy = (0.25 + 0.5 * (k % 2)) * w, (0.25 + 0.5 * (k // 2)) * h
        f, (l, t, r, b) = fit_text(d, text, w * 0.36, h * 0.22)
        x, y = cx - (l + r) / 2, cy - (t + b) / 2
        d.text((x, y), text, font=f, fill=fill, stroke_width=max(4, int(f.size / 12)), stroke_fill=outline)
        pts = [(cx + rng.uniform(-0.2, 0.2) * w, cy + rng.uniform(-0.17, 0.17) * h) for _ in range(9)]
        d.line(pts, fill=scribble + (255,), width=max(6, w // 220), joint="curve")
    return img


def genex_sign(src):
    """red LED dots"""
    orig = Image.open(src)
    w, h = orig.size
    mask = Image.new("L", (w, h), 0)
    centered(mask, "ГЕНЕКС", 255, (0, 0, w, h), condensed=True, fill_h=0.8)
    m = np.asarray(mask) > 100
    out = np.zeros((h, w, 3), np.uint8)
    out[:] = (40, 12, 10)
    step = max(4, h // 48)
    yy, xx = np.mgrid[0:h, 0:w]
    dots = ((yy % step) < step * 0.6) & ((xx % step) < step * 0.6)
    out[dots] = (70, 18, 15)
    out[dots & m] = (250, 50, 45)
    return Image.fromarray(out)


def letters_sign(src, text, condensed=False):
    """letters on a transparent background, in the color of the original letters"""
    orig = np.asarray(Image.open(src).convert("RGBA"))
    color = tuple(int(c) for c in np.median(orig[orig[..., 3] > 128][:, :3], axis=0)) + (255,)
    img = Image.new("RGBA", (orig.shape[1], orig.shape[0]), (0, 0, 0, 0))
    centered(img, text, color, (0, 0, img.width, img.height), condensed=condensed, fill_h=0.75)
    return img


def vertical_sign(src, text):
    """the bank's vertical sign: its logo kept on top, the letters one under another"""
    orig = Image.open(src).convert("RGBA")
    a = np.asarray(orig)
    color = tuple(int(c) for c in np.median(a[a[..., 3] > 128][:, :3], axis=0)) + (255,)
    w, h = orig.size
    img = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    img.paste(orig.crop((0, 0, w, w)), (0, 0))   # the round logo
    d = ImageDraw.Draw(img)
    slot = (h * 0.75 - w) / len(text)
    f, _ = fit_text(d, "Ж", w * 0.85, slot * 0.8)
    for i, ch in enumerate(text):
        if ch == " ":
            continue
        l, t, r, b = d.textbbox((0, 0), ch, font=f)
        cy = w + slot * (i + 0.5)
        d.text((w / 2 - (l + r) / 2, cy - (t + b) / 2), ch, font=f, fill=color)
    return img


def plate(img, box, text, transform, color=(20, 20, 20)):
    """a license plate painted over: box (x0, y0, x1, y1), the text drawn upright, then turned like the
    original one (transform: a list of PIL transposes)"""
    x0, y0, x1, y1 = box
    region = np.asarray(img.crop(box).convert("RGB")).reshape(-1, 3)
    bg = tuple(int(c) for c in np.percentile(region, 75, axis=0))
    w, h = x1 - x0, y1 - y0
    upright = (w, h) if not any(t in (Image.ROTATE_90, Image.ROTATE_270) for t in transform) else (h, w)
    p = Image.new("RGB", upright, bg)
    ImageDraw.Draw(p).rectangle((1, 1, upright[0] - 2, upright[1] - 2), outline=color, width=max(1, upright[1] // 18))
    centered(p, text, color, (0, 0) + upright, condensed=True, fill_h=0.72)
    for t in transform:
        p = p.transpose(t)
    img.paste(p.resize((w, h)), (x0, y0))


def text_patch(img, box, text, color, transform, bg=None):
    x0, y0, x1, y1 = box
    if bg is None:
        region = np.asarray(img.crop((x0 - 4, y0 - 4, x1 + 4, y1 + 4)).convert("RGB")).reshape(-1, 3)
        bg = tuple(int(c) for c in np.median(region, axis=0))
    p = Image.new("RGB", (x1 - x0, y1 - y0), bg)
    centered(p, text, color, (0, 0, x1 - x0, y1 - y0), fill_h=0.8)
    for t in transform:
        p = p.transpose(t)
    img.paste(p.filter(ImageFilter.GaussianBlur(0.6)), (x0, y0))


def emblem(src):
    """the Administrative Palace's atlas: its texts above and under the coat of arms, redrawn line by line"""
    img = Image.open(src).convert("RGBA")
    a = np.asarray(img)
    w, h = img.size
    rows = (a[..., 3] > 128).any(axis=1)
    # the lines of text: runs of opaque rows, except the coat of arms (the tall one)
    runs, start = [], None
    for y, r in enumerate(list(rows) + [False]):
        if r and start is None:
            start = y
        elif not r and start is not None:
            runs.append((start, y))
            start = None
    merged = []   # the accents (Ă, Ț) are separate runs of a few rows: one line with their letters
    for r in runs:
        if merged and r[0] - merged[-1][1] < 6:
            merged[-1] = (merged[-1][0], r[1])
        else:
            merged.append(r)
    lines = [r for r in merged if r[1] - r[0] < h * 0.15]
    texts = ["ОБЛАСТНОЙ СОВЕТ", "САТУ-МАРЕ", "ПРЕФЕКТУРА", "МЭРИЯ", "ОБЛАСТНОЙ СОВЕТ"]
    for (y0, y1), text in zip(lines, texts):
        band = a[y0:y1]
        color = tuple(int(c) for c in np.median(band[band[..., 3] > 128][:, :3], axis=0)) + (255,)
        img.paste(Image.new("RGBA", (w, y1 - y0 + 4), (0, 0, 0, 0)), (0, y0 - 2))
        centered(img, text, color, (0, y0 - 2, w, y1 + 2), condensed=True, fill_h=0.95)
    return img


def vehicles():
    taxi = M("vehicles", "vaz2107_taxi")
    det = Image.open(os.path.join(taxi, "vaz2107_taxi_Details.jpg")).convert("RGB")
    plate(det, (570, 6, 638, 272), "т 2107 МО", [Image.ROTATE_90])
    plate(det, (10, 154, 70, 438), "т 2107 МО", [Image.ROTATE_90, Image.FLIP_TOP_BOTTOM])
    det.save(os.path.join(taxi, "vaz2107_taxi_Details.jpg"), quality=90)
    body = Image.open(os.path.join(taxi, "vaz2107_taxi_CarBody.jpg")).convert("RGB")
    text_patch(body, (800, 46, 872, 80), "ТАКСИ", (190, 165, 90), [Image.FLIP_LEFT_RIGHT])
    text_patch(body, (122, 930, 208, 970), "ТАКСИ", (230, 230, 120), [Image.FLIP_TOP_BOTTOM], bg=(40, 150, 150))
    body.save(os.path.join(taxi, "vaz2107_taxi_CarBody.jpg"), quality=90)
    dacia = Image.open(M("cars", "black.jpg")).convert("RGB")
    plate(dacia, (282, 942, 396, 962), "м 1300 МО", [Image.FLIP_LEFT_RIGHT])
    dacia.save(M("cars", "black.jpg"), quality=90)
    laz = Image.open(M("vehicles", "laz699", "laz699_laz699.jpg")).convert("RGB")
    plate(laz, (502, 90, 568, 107), "а 0699 КИ", [Image.FLIP_LEFT_RIGHT])
    laz.save(M("vehicles", "laz699", "laz699_laz699.jpg"), quality=90)


def texts():
    city_signs(M("city", "city_signs.png")).save(M("city", "city_signs.png"))
    telefoane_sign(M("telefoane", "sign_telefoane.png")).save(M("telefoane", "sign_telefoane.png"))
    graffiti(M("telefoane", "graffiti.png")).save(M("telefoane", "graffiti.png"))
    genex_sign(M("genex", "sign_genex.jpg")).save(M("genex", "sign_genex.jpg"), quality=92)
    letters_sign(M("genex", "sign_zepter.png"), "цептер").save(M("genex", "sign_zepter.png"))
    vertical_sign(M("genex", "sign_banka.png"), "КОММЕРЧЕСКИЙ БАНК").save(M("genex", "sign_banka.png"))
    emblem(M("satu_mare", "emblem_sm.png")).save(M("satu_mare", "emblem_sm.png"))
    vehicles()


# ----------------------------------------------------------------------------------------------------------------
# 2. the backs of the signs
# ----------------------------------------------------------------------------------------------------------------

# (OBJ file, sign materials, materials whose back shows the same picture)
SIGNS = [
    ("city/city_north.obj", {"Signs"}, set()),
    ("city/city_south.obj", {"Signs"}, set()),
    ("city/city_props.obj", {"Signs"}, set()),
    ("telefoane/telefoane.obj", None, set()),
    ("genex/genex.obj", None, set()),
    ("satu_mare/satu_mare.obj", None, {"flag"}),
]
SIGN_TEXTURE = re.compile(r"sign|flag|emblem|clock|graffiti", re.I)


def back_texture(folder, tex, same):
    """the back of a sign: the same picture (flags) or grey metal with the front's cut-out"""
    if same:
        return tex
    src = Image.open(os.path.join(folder, tex)).convert("RGBA")
    a = np.asarray(src)
    out = np.zeros_like(a)
    out[..., :3] = (88, 90, 94)
    out[..., 3] = a[..., 3]
    name = os.path.splitext(tex)[0] + "_back.png"
    Image.fromarray(out).resize((max(8, src.width // 4), max(8, src.height // 4)), Image.NEAREST).save(
        os.path.join(folder, name))
    return name


def add_backs(rel, only, same_picture):
    path = M(rel)
    folder = os.path.dirname(path)
    lines = open(path, encoding="utf-8", errors="ignore").read().split("\n")
    # out with the backs of an earlier run
    out, skip = [], False
    for line in lines:
        if line.startswith("o ") or line.startswith("g "):
            skip = line.endswith("Back")
        if not skip:
            out.append(line)
    lines = [l for l in out if l.strip()]
    mtl_file = next(l.split(None, 1)[1].strip() for l in lines if l.startswith("mtllib"))
    mtl_path = os.path.join(folder, mtl_file)
    mtl_text = open(mtl_path, encoding="utf-8", errors="ignore").read().split("\n# --- signs' backs ---")[0]
    textures, cur = {}, None
    for l in mtl_text.split("\n"):
        if l.startswith("newmtl"):
            cur = l.split()[1]
        elif l.startswith("map_Kd") and cur:
            textures[cur] = l.split(None, 1)[1].strip()
    signs = {m for m, t in textures.items() if (only is None and SIGN_TEXTURE.search(t)) or (only and m in only)}
    vn = [l for l in lines if l.startswith("vn ")]
    n_vn = len(vn)
    new_vn, new_lines, shape, mat = [], [], None, None
    faces = {}
    for l in lines:
        if l.startswith("o ") or l.startswith("g "):
            shape = l[2:].strip()
        elif l.startswith("usemtl"):
            mat = l.split()[1]
        elif l.startswith("f ") and mat in signs:
            faces.setdefault((shape, mat), []).append(l)
    flipped = {}
    for (shape, mat), fl in faces.items():
        new_lines.append(f"o {shape}Back\nusemtl {mat}Back")
        for l in fl:
            toks = l.split()[1:][::-1]
            res = []
            for t in toks:
                p = t.split("/")
                if len(p) == 3 and p[2]:
                    k = int(p[2])
                    if k not in flipped:
                        x, y, z = (float(c) for c in vn[k - 1].split()[1:4])
                        new_vn.append(f"vn {-x:.4f} {-y:.4f} {-z:.4f}")
                        flipped[k] = n_vn + len(new_vn)
                    p[2] = str(flipped[k])
                res.append("/".join(p))
            new_lines.append("f " + " ".join(res))
    with open(path, "w") as f:
        f.write("\n".join(lines + new_vn + new_lines) + "\n")
    extra = ["", "# --- signs' backs ---"]
    for m in sorted(signs):
        tex = back_texture(folder, textures[m], any(s in textures[m].lower() for s in same_picture))
        extra += [f"newmtl {m}Back", "Ns 16", "Ka 1 1 1", "Kd 1 1 1", "Ks 0.3 0.3 0.3", "illum 2",
                  f"map_Kd {tex}", ""]
    with open(mtl_path, "w") as f:
        f.write(mtl_text.rstrip("\n") + "\n" + "\n".join(extra))
    print(f"  {rel}: {sum(len(v) for v in faces.values())} sign faces got a back ({', '.join(sorted(signs))})")


def main():
    print("texts...")
    texts()
    print("backs...")
    for rel, only, same in SIGNS:
        add_backs(rel, only, same)


if __name__ == "__main__":
    main()
