"""Draws the launcher banner and the Steam artwork for Rabbits Gone.

All of it is our own design (the gold cart-and-ears emblem from make_icon.py on a dark,
warm background) and does not use anyone's characters, logos or key art. Needs Pillow.

    python3 recomp/tools/make_artwork.py

Writes assets/steam/*.png (sizes Steam's library expects) and the launcher's banner,
recomp/runtime/win/banner.bmp.
"""
import math
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter, ImageFont

sys.path.insert(0, str(Path(__file__).resolve().parent))
import make_icon  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
STEAM = ROOT / "assets" / "steam"
BANNER = ROOT / "recomp" / "runtime" / "win" / "banner.bmp"

GOLD, DEEP, BACK = (232, 181, 58), (185, 138, 28), (21, 21, 28)
FONT_BLACK, FONT_BOLD = "C:/Windows/Fonts/seguibl.ttf", "C:/Windows/Fonts/segoeuib.ttf"


def font(path, size):
    try:
        return ImageFont.truetype(path, size)
    except OSError:
        return ImageFont.load_default()


def emblem(size):
    """The cart-and-ears mark without its badge, sized to fit a square of `size`."""
    # Without the badge; the dark cut-outs (inner ears, slats) become see-through.
    big = make_icon.render(scale=6, shapes=make_icon.SHAPES[2:])
    pixels = big.load()
    for y in range(big.height):
        for x in range(big.width):
            r, g, b, a = pixels[x, y]
            if a and r < 60 and g < 60 and b < 70:
                pixels[x, y] = (0, 0, 0, 0)
    cropped = big.crop(big.getbbox())
    scale = size / max(cropped.size)
    return cropped.resize((int(cropped.width * scale), int(cropped.height * scale)), Image.LANCZOS)


def background(width, height, glow_at=(0.5, 0.45)):
    image = Image.new("RGB", (width, height), BACK)
    top, bottom = (26, 20, 16), (12, 12, 18)
    draw = ImageDraw.Draw(image)
    for y in range(height):
        t = y / max(1, height - 1)
        draw.line([(0, y), (width, y)], fill=tuple(int(top[i] + (bottom[i] - top[i]) * t) for i in range(3)))
    glow = Image.new("RGB", (width, height), (0, 0, 0))
    gd = ImageDraw.Draw(glow)
    cx, cy = int(width * glow_at[0]), int(height * glow_at[1])
    radius = int(max(width, height) * 0.45)
    gd.ellipse([cx - radius, cy - radius, cx + radius, cy + radius], fill=(120, 76, 14))
    glow = glow.filter(ImageFilter.GaussianBlur(radius * 0.55))
    image = Image.blend(image, Image.composite(glow, image, Image.new("L", (width, height), 255)), 0.0)
    from PIL import ImageChops
    image = ImageChops.add(image, glow)
    # Fine diagonal stripes, like a shop's wrapping, very faint.
    stripes = Image.new("RGBA", (width, height), (0, 0, 0, 0))
    sd = ImageDraw.Draw(stripes)
    step = max(24, width // 40)
    for x in range(-height, width, step):
        sd.line([(x, height), (x + height, 0)], fill=(232, 181, 58, 9), width=max(2, step // 6))
    image = Image.alpha_composite(image.convert("RGBA"), stripes)
    return image


def paste_center(base, layer, cx, cy):
    base.alpha_composite(layer, (int(cx - layer.width / 2), int(cy - layer.height / 2)))


def shadowed(layer, blur=18, opacity=150):
    shadow = Image.new("RGBA", layer.size, (0, 0, 0, 0))
    shadow.putalpha(layer.getchannel("A").point(lambda v: v * opacity // 255))
    return shadow.filter(ImageFilter.GaussianBlur(blur))


def draw_title(base, cx, cy, size, tagline_size, spread=0):
    draw = ImageDraw.Draw(base)
    f = font(FONT_BLACK, size)
    lines = [("RABBITS", GOLD), ("GONE", (245, 240, 228))]
    y = cy
    for text, colour in lines:
        w = draw.textlength(text, font=f)
        draw.text((cx - w / 2 + 3, y + 4), text, font=f, fill=(0, 0, 0, 160))
        draw.text((cx - w / 2, y), text, font=f, fill=colour)
        y += int(size * 1.0)
    if tagline_size:
        t = font(FONT_BOLD, tagline_size)
        text = "A NATIVE PC PORT  -  BRING YOUR OWN DISC"
        w = draw.textlength(text, font=t)
        draw.text((cx - w / 2, y + int(size * 0.22)), text, font=t, fill=(190, 170, 130))


def save(image, name):
    STEAM.mkdir(parents=True, exist_ok=True)
    image.convert("RGB").save(STEAM / name)
    print("wrote", STEAM / name)


def grid_portrait():
    w, h = 600, 900
    img = background(w, h, (0.5, 0.36))
    mark = emblem(380)
    layer = Image.new("RGBA", img.size, (0, 0, 0, 0))
    paste_center(layer, mark, w / 2, 290)
    img.alpha_composite(shadowed(layer))
    img.alpha_composite(layer)
    draw_title(img, w / 2, 520, 128, 24)
    ImageDraw.Draw(img).rectangle([0, h - 14, w, h], fill=GOLD)
    save(img, "grid_portrait_600x900.png")


def grid_landscape():
    w, h = 920, 430
    img = background(w, h, (0.28, 0.5))
    mark = emblem(270)
    layer = Image.new("RGBA", img.size, (0, 0, 0, 0))
    paste_center(layer, mark, 210, h / 2)
    img.alpha_composite(shadowed(layer))
    img.alpha_composite(layer)
    draw_title(img, 640, 100, 112, 21)
    ImageDraw.Draw(img).rectangle([0, h - 10, w, h], fill=GOLD)
    save(img, "grid_landscape_920x430.png")


def hero():
    w, h = 1920, 620
    img = background(w, h, (0.72, 0.5))
    mark = emblem(520)
    layer = Image.new("RGBA", img.size, (0, 0, 0, 0))
    paste_center(layer, mark, w * 0.76, h / 2)
    img.alpha_composite(shadowed(layer, 30))
    img.alpha_composite(layer)
    save(img, "hero_1920x620.png")


def logo():
    w, h = 1280, 720
    img = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    draw_title(img, w / 2, 200, 230, 40)
    save_rgba(img, "logo_1280x720.png")


def save_rgba(image, name):
    STEAM.mkdir(parents=True, exist_ok=True)
    image.save(STEAM / name)
    print("wrote", STEAM / name)


def icons():
    badge = make_icon.render()
    save_rgba(badge, "icon_256.png")
    save_rgba(badge.resize((184, 184), Image.LANCZOS), "capsule_icon_184.png")


def banner():
    """The strip across the top of the launcher: 1040x230, shown at 520x115 on any display scale."""
    w, h = 1040, 230
    img = background(w, h, (0.82, 0.5))
    mark = emblem(190)
    layer = Image.new("RGBA", img.size, (0, 0, 0, 0))
    paste_center(layer, mark, w - 150, h / 2)
    img.alpha_composite(shadowed(layer, 12))
    img.alpha_composite(layer)
    draw = ImageDraw.Draw(img)
    f = font(FONT_BLACK, 84)
    draw.text((43, 33), "RABBITS", font=f, fill=(0, 0, 0))
    draw.text((40, 30), "RABBITS", font=f, fill=GOLD)
    width = draw.textlength("RABBITS ", font=f)
    draw.text((40 + width + 3, 33), "GONE", font=f, fill=(0, 0, 0))
    draw.text((40 + width, 30), "GONE", font=f, fill=(245, 240, 228))
    draw.text((44, 134), "A NATIVE PC PORT OF A WII GAME  -  BRING YOUR OWN DISC", font=font(FONT_BOLD, 24), fill=(190, 170, 130))
    draw.rectangle([0, h - 6, w, h], fill=GOLD)
    img.convert("RGB").save(BANNER)
    print("wrote", BANNER)


if __name__ == "__main__":
    grid_portrait()
    grid_landscape()
    hero()
    logo()
    icons()
    banner()
