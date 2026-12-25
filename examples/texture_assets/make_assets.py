#!/usr/bin/env python3
"""Generate the test images used by the Sprint 04 texture examples.

Run from the repository root: python3 examples/texture_assets/make_assets.py
All images are generated here (no third-party art) so the examples are reproducible.
"""
import pathlib
from PIL import Image

ROOT = pathlib.Path(__file__).resolve().parents[1]

RED = (255, 0, 0, 255)
GREEN = (0, 228, 48, 255)
BLUE = (0, 0, 255, 255)
WHITE = (255, 255, 255, 255)
YELLOW = (255, 255, 0, 255)
MAGENTA = (255, 0, 255, 255)
CYAN = (0, 255, 255, 255)
ORANGE = (255, 128, 0, 255)


def save(img, rel):
    path = ROOT / rel
    path.parent.mkdir(parents=True, exist_ok=True)
    img.save(path)
    print("wrote", path)


# textures_basic: 64x64 POT (swizzled) quadrants: TL red, TR green, BL blue, BR white.
quad = Image.new("RGBA", (64, 64))
for y in range(64):
    for x in range(64):
        c = RED if x < 32 and y < 32 else GREEN if x >= 32 and y < 32 else BLUE if x < 32 else WHITE
        quad.putpixel((x, y), c)
save(quad, "textures_basic/assets/quadrants64.png")

# textures_basic: 64x64 mip test: black with a white 2x2 block at (33,33).
# Sampling a 4x minified copy at the probe hits texel (34,34) at mip 0 (white, 255) but
# the averaged mip levels (~64 grey) when mipmaps are in use.
mipdot = Image.new("RGBA", (64, 64), (0, 0, 0, 255))
for y in (33, 34):
    for x in (33, 34):
        mipdot.putpixel((x, y), WHITE)
save(mipdot, "textures_basic/assets/mipdot64.png")

# textures_basic: 40x24 NPOT (linear) quadrants: TL magenta, TR cyan, BL yellow, BR orange.
npot = Image.new("RGBA", (40, 24))
for y in range(24):
    for x in range(40):
        c = MAGENTA if x < 20 and y < 12 else CYAN if x >= 20 and y < 12 else YELLOW if x < 20 else ORANGE
        npot.putpixel((x, y), c)
save(npot, "textures_basic/assets/npot40x24.png")

# textures_sprite_animation: 160x32 sheet; frames 0..3 solid red/green/blue/yellow, frame 4 white.
sheet = Image.new("RGBA", (160, 32))
frame_cols = [RED, GREEN, BLUE, YELLOW, WHITE]
for f, c in enumerate(frame_cols):
    for y in range(32):
        for x in range(32):
            sheet.putpixel((f * 32 + x, y), c)
save(sheet, "textures_sprite_animation/assets/sheet160x32.png")

# textures_npatch_drawing: 96x96 9-slice panel, 32 px borders.
# corners red, top/bottom edges green, left/right edges blue, centre white.
panel = Image.new("RGBA", (96, 96))
for y in range(96):
    for x in range(96):
        xb = x < 32 or x >= 64
        yb = y < 32 or y >= 64
        if xb and yb:
            c = RED
        elif yb:
            c = GREEN
        elif xb:
            c = BLUE
        else:
            c = WHITE
        panel.putpixel((x, y), c)
save(panel, "textures_npatch_drawing/assets/panel96x96.png")
