"""Draws the RabbidsGone icon: two original bunny mascots and a shopping cart.

One list of shapes makes both the SVG (recomp/runtime/win/rabbidsgone.svg) and the
Windows icon (rabbidsgone.ico, which needs Pillow: pip install pillow). The mascots are
our own design and aren't meant to look like anyone else's characters.

    python3 recomp/tools/make_icon.py
"""
from pathlib import Path

OUT = Path(__file__).resolve().parents[1] / "runtime" / "win"
SIZE = 256

# (kind, fill or stroke colour, numbers...)
SHAPES = [
    ("round_rect", "#2b2f4a", 8, 8, 248, 248, 48),
    # Left bunny: mint, tall ears, sleepy.
    ("ellipse", "#7fe0b0", 96, 62, 11, 38),
    ("ellipse", "#7fe0b0", 126, 56, 11, 38),
    ("ellipse", "#ffb3c7", 96, 66, 5, 24),
    ("ellipse", "#ffb3c7", 126, 60, 5, 24),
    ("ellipse", "#7fe0b0", 111, 112, 38, 34),
    ("ellipse", "#ffffff", 100, 108, 7, 8),
    ("ellipse", "#ffffff", 122, 108, 7, 8),
    ("ellipse", "#1c1c2e", 101, 110, 4, 5),
    ("ellipse", "#1c1c2e", 121, 110, 4, 5),
    ("ellipse", "#ff7fa3", 111, 121, 4, 3),
    ("line", "#1c1c2e", 4, [(103, 127), (111, 132), (119, 127)]),
    # Right bunny: lavender, round ears, a bow tie.
    ("ellipse", "#b79cff", 152, 82, 15, 15),
    ("ellipse", "#b79cff", 196, 82, 15, 15),
    ("ellipse", "#ffb3c7", 152, 84, 8, 8),
    ("ellipse", "#ffb3c7", 196, 84, 8, 8),
    ("ellipse", "#b79cff", 174, 116, 34, 30),
    ("ellipse", "#ffffff", 163, 111, 7, 8),
    ("ellipse", "#ffffff", 185, 111, 7, 8),
    ("ellipse", "#1c1c2e", 164, 113, 4, 5),
    ("ellipse", "#1c1c2e", 184, 113, 4, 5),
    ("ellipse", "#ff7fa3", 174, 123, 4, 3),
    ("rect", "#ffffff", 169, 128, 179, 138),
    ("polygon", "#ff5a5a", [(174, 146), (156, 136), (156, 156)]),
    ("polygon", "#ff5a5a", [(174, 146), (192, 136), (192, 156)]),
    # The cart.
    ("polygon", "#f2b632", [(58, 140), (218, 140), (198, 196), (78, 196)]),
    ("line", "#d98e1a", 4, [(98, 146), (104, 190)]),
    ("line", "#d98e1a", 4, [(138, 146), (138, 190)]),
    ("line", "#d98e1a", 4, [(178, 146), (172, 190)]),
    ("line", "#e8e8f0", 10, [(24, 100), (50, 100), (80, 206), (200, 206)]),
    ("ellipse", "#e8e8f0", 100, 226, 13, 13),
    ("ellipse", "#e8e8f0", 180, 226, 13, 13),
    ("ellipse", "#2b2f4a", 100, 226, 5, 5),
    ("ellipse", "#2b2f4a", 180, 226, 5, 5),
]


def svg():
    parts = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{SIZE}" height="{SIZE}" viewBox="0 0 {SIZE} {SIZE}">']
    for shape in SHAPES:
        kind, colour = shape[0], shape[1]
        if kind == "round_rect":
            x0, y0, x1, y1, r = shape[2:]
            parts.append(f'<rect x="{x0}" y="{y0}" width="{x1 - x0}" height="{y1 - y0}" rx="{r}" fill="{colour}"/>')
        elif kind == "rect":
            x0, y0, x1, y1 = shape[2:]
            parts.append(f'<rect x="{x0}" y="{y0}" width="{x1 - x0}" height="{y1 - y0}" fill="{colour}"/>')
        elif kind == "ellipse":
            cx, cy, rx, ry = shape[2:]
            parts.append(f'<ellipse cx="{cx}" cy="{cy}" rx="{rx}" ry="{ry}" fill="{colour}"/>')
        elif kind == "polygon":
            points = " ".join(f"{x},{y}" for x, y in shape[2])
            parts.append(f'<polygon points="{points}" fill="{colour}"/>')
        elif kind == "line":
            points = " ".join(f"{x},{y}" for x, y in shape[3])
            parts.append(f'<polyline points="{points}" fill="none" stroke="{colour}" stroke-width="{shape[2]}" '
                         'stroke-linecap="round" stroke-linejoin="round"/>')
    parts.append("</svg>")
    return "\n".join(parts) + "\n"


def render(scale=4):
    from PIL import Image, ImageDraw
    big = SIZE * scale
    image = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    draw = ImageDraw.Draw(image)
    s = lambda v: v * scale
    for shape in SHAPES:
        kind, colour = shape[0], shape[1]
        if kind == "round_rect":
            x0, y0, x1, y1, r = shape[2:]
            draw.rounded_rectangle([s(x0), s(y0), s(x1), s(y1)], s(r), fill=colour)
        elif kind == "rect":
            x0, y0, x1, y1 = shape[2:]
            draw.rectangle([s(x0), s(y0), s(x1), s(y1)], fill=colour)
        elif kind == "ellipse":
            cx, cy, rx, ry = shape[2:]
            draw.ellipse([s(cx - rx), s(cy - ry), s(cx + rx), s(cy + ry)], fill=colour)
        elif kind == "polygon":
            draw.polygon([(s(x), s(y)) for x, y in shape[2]], fill=colour)
        elif kind == "line":
            points = [(s(x), s(y)) for x, y in shape[3]]
            draw.line(points, fill=colour, width=s(shape[2]), joint="curve")
            for x, y in points:
                r = s(shape[2]) / 2
                draw.ellipse([x - r, y - r, x + r, y + r], fill=colour)
    return image.resize((SIZE, SIZE), Image.LANCZOS)


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    (OUT / "rabbidsgone.svg").write_text(svg())
    image = render()
    image.save(OUT / "rabbidsgone.ico", sizes=[(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)])
    image.save(OUT / "rabbidsgone_preview.png")
    print("wrote", OUT / "rabbidsgone.ico")


if __name__ == "__main__":
    main()
