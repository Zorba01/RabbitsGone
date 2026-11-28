"""Draws the Rabbits Gone icon: a gold shopping cart with bunny-ear silhouettes on a dark badge.

One list of shapes makes both the SVG (recomp/runtime/win/rabbitsgone.svg) and the
Windows icon (rabbitsgone.ico, which needs Pillow: pip install pillow). The design is
our own and isn't meant to look like anyone else's characters.

    python3 recomp/tools/make_icon.py
"""
from pathlib import Path

OUT = Path(__file__).resolve().parents[1] / "runtime" / "win"
SIZE = 256

GOLD, DARK, GOLD_DEEP = "#e8b53a", "#15151c", "#b98a1c"


def tilted_ellipse(cx, cy, rx, ry, degrees, steps=48):
    """An ellipse turned by some degrees, as polygon points."""
    import math
    turn = math.radians(degrees)
    points = []
    for i in range(steps):
        a = 2 * math.pi * i / steps
        x, y = rx * math.cos(a), ry * math.sin(a)
        points.append((round(cx + x * math.cos(turn) - y * math.sin(turn), 1),
                       round(cy + x * math.sin(turn) + y * math.cos(turn), 1)))
    return points


# (kind, fill or stroke colour, numbers...)
# A flat badge: a shopping cart with two tall bunny-ear silhouettes rising out of the basket.
SHAPES = [
    ("round_rect", GOLD, 6, 6, 250, 250, 56),
    ("round_rect", DARK, 16, 16, 240, 240, 47),
    ("polygon", GOLD, tilted_ellipse(100, 84, 17, 56, -13)),
    ("polygon", GOLD, tilted_ellipse(156, 84, 17, 56, 13)),
    ("polygon", DARK, tilted_ellipse(100, 88, 6, 36, -13)),
    ("polygon", DARK, tilted_ellipse(156, 88, 6, 36, 13)),
    ("polygon", GOLD, [(52, 130), (206, 130), (182, 188), (76, 188)]),
    ("line", DARK, 6, [(86, 148), (172, 148)]),
    ("line", DARK, 6, [(80, 166), (176, 166)]),
    ("line", GOLD, 12, [(30, 100), (56, 100), (80, 204), (190, 204)]),
    ("ellipse", GOLD, 100, 224, 12, 12),
    ("ellipse", GOLD, 172, 224, 12, 12),
    ("ellipse", DARK, 100, 224, 4, 4),
    ("ellipse", DARK, 172, 224, 4, 4),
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


def render(scale=4, shapes=None):
    from PIL import Image, ImageDraw
    big = SIZE * scale
    image = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    draw = ImageDraw.Draw(image)
    s = lambda v: v * scale
    for shape in shapes or SHAPES:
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
    (OUT / "rabbitsgone.svg").write_text(svg())
    image = render()
    image.save(OUT / "rabbitsgone.ico", sizes=[(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)])
    image.save(OUT / "rabbitsgone_preview.png")
    print("wrote", OUT / "rabbitsgone.ico")


if __name__ == "__main__":
    main()
