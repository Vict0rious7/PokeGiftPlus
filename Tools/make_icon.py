#!/usr/bin/env python3
"""PokeGiftPlus icon: a gift box whose ribbon forms the suite's orange "+", in the PokeFinderPlus colours
(orange #F15A24, navy #1B1464). Writes Form/Images/pokegiftplus.svg (source), the PNGs in Form/Images/Icon,
Form/Images/pokegiftplus.ico and pokegiftplus.icns (macOS iconutil). Needs Pillow.
Usage: python3 Tools/make_icon.py   (from the repo root)"""

import os
import shutil
import subprocess
import tempfile

from PIL import Image, ImageDraw

ORANGE, NAVY = "#F15A24", "#1B1464"

# Shapes on a 256 grid: (kind, box, radius or width, colour)
SHAPES = [
    ("ellipse_ring", (64, 18, 132, 88), 17, NAVY),   # bow, left loop
    ("ellipse_ring", (124, 18, 192, 88), 17, NAVY),  # bow, right loop
    ("rrect", (40, 118, 216, 236), 16, NAVY),        # box
    ("rrect", (26, 80, 230, 124), 12, ORANGE),       # lid
    ("rect", (113, 80, 143, 124), 0, NAVY),          # ribbon on the lid
    ("rect", (113, 118, 143, 236), 0, ORANGE),       # ribbon on the box: vertical bar of the +
    ("rect", (40, 162, 216, 192), 0, ORANGE),        # horizontal bar of the +
    ("rrect", (110, 66, 146, 92), 8, NAVY),          # knot
]


def svg():
    parts = ['<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 256 256" width="256" height="256">',
             "  <!-- PokeGiftPlus logo: a gift box whose ribbon forms the suite's orange +.",
             "       Same colours as PokeFinderPlus: orange #F15A24, navy #1B1464. Made by Tools/make_icon.py. -->"]
    for kind, (x0, y0, x1, y1), r, c in SHAPES:
        if kind == "ellipse_ring":
            cx, cy, rx, ry = (x0 + x1) / 2, (y0 + y1) / 2, (x1 - x0) / 2 - r / 2, (y1 - y0) / 2 - r / 2
            parts.append(f'  <ellipse cx="{cx}" cy="{cy}" rx="{rx}" ry="{ry}" fill="none" stroke="{c}" stroke-width="{r}"/>')
        else:
            parts.append(f'  <rect x="{x0}" y="{y0}" width="{x1 - x0}" height="{y1 - y0}" rx="{r}" fill="{c}"/>')
    parts.append("</svg>")
    return "\n".join(parts) + "\n"


def render(size):
    s = 4096 / 256
    img = Image.new("RGBA", (4096, 4096), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    for kind, (x0, y0, x1, y1), r, c in SHAPES:
        box = (x0 * s, y0 * s, x1 * s, y1 * s)
        if kind == "ellipse_ring":
            d.ellipse(box, outline=c, width=int(r * s))
        elif kind == "rrect":
            d.rounded_rectangle(box, radius=r * s, fill=c)
        else:
            d.rectangle(box, fill=c)
    return img.resize((size, size), Image.LANCZOS)


root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
images = os.path.join(root, "Form", "Images")
os.makedirs(os.path.join(images, "Icon"), exist_ok=True)
with open(os.path.join(images, "pokegiftplus.svg"), "w") as f:
    f.write(svg())
for n in (16, 24, 32, 48, 256):
    render(n).save(os.path.join(images, "Icon", f"pokegiftplus_{n}x{n}.png"))
render(256).save(os.path.join(images, "pokegiftplus.ico"), sizes=[(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)])
if shutil.which("iconutil"):
    tmp = tempfile.mkdtemp()
    iconset = os.path.join(tmp, "pokegiftplus.iconset")
    os.makedirs(iconset)
    for n in (16, 32, 128, 256, 512):
        render(n).save(os.path.join(iconset, f"icon_{n}x{n}.png"))
        render(n * 2).save(os.path.join(iconset, f"icon_{n}x{n}@2x.png"))
    subprocess.run(["iconutil", "-c", "icns", iconset, "-o", os.path.join(root, "pokegiftplus.icns")], check=True)
    shutil.rmtree(tmp)
