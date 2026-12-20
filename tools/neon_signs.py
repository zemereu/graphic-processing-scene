# the neon signs' letters (Neon.cpp): each text on its own row of an atlas, white where the glass tubes are,
# with their widths in neon.txt. usage: python tools/neon_signs.py (from the project folder)
from PIL import Image, ImageDraw, ImageFilter, ImageFont

TEXTS = ["SATU MARE", "ГЕНЕКС", "ОТЕЛЬ ПАНОРАМА", "ROMANIȚA", "СЛАВА ТРУДУ", "ТЕЛЕФОН"]
ROW = 128
WIDTH = 2048
FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSansCondensed-Bold.ttf"

def main():
    font = ImageFont.truetype(FONT, 96)
    atlas = Image.new("L", (WIDTH, ROW * len(TEXTS)), 0)
    widths = []
    for i, text in enumerate(TEXTS):
        row = Image.new("L", (WIDTH, ROW), 0)
        draw = ImageDraw.Draw(row)
        box = draw.textbbox((0, 0), text, font=font)
        w = box[2] - box[0] + 24
        # a tube: the outline of each letter, a few pixels wide, rounded by a blur
        draw.text((12 - box[0], (ROW - (box[3] - box[1])) // 2 - box[1]), text, font=font, fill=255)
        inner = row.filter(ImageFilter.MinFilter(9))
        tube = Image.eval(Image.composite(Image.new("L", row.size, 0), row, inner), lambda v: v)
        tube = tube.filter(ImageFilter.GaussianBlur(1.2))
        atlas.paste(tube.crop((0, 0, min(w, WIDTH), ROW)), (0, i * ROW))
        widths.append(min(w, WIDTH))
    atlas.save("models/neon/neon.png")
    with open("models/neon/neon.txt", "w") as out:
        out.write("# one line per text of neon.png (rows of %d px): its width in pixels\n" % ROW)
        for t, w in zip(TEXTS, widths):
            out.write("%d %s\n" % (w, t.replace(" ", "_")))
    print("wrote models/neon/neon.png", widths)

if __name__ == "__main__":
    main()
