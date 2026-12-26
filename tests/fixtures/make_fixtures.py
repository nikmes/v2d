#!/usr/bin/env python3
"""Generate the small image fixtures used by tests/test_image.c.

Run from the repository root: python3 tests/fixtures/make_fixtures.py
"""
import pathlib
import struct
from PIL import Image

HERE = pathlib.Path(__file__).resolve().parent

RGBA = [
    (255, 0, 0, 255), (0, 255, 0, 128), (0, 0, 255, 0), (255, 255, 255, 255),
    (10, 20, 30, 255), (40, 50, 60, 128), (70, 80, 90, 64), (100, 110, 120, 255),
    (0, 0, 0, 0), (255, 255, 0, 255), (0, 255, 255, 255), (255, 0, 255, 255),
]
OPAQUE = [
    (255, 0, 0, 255), (0, 255, 0, 255), (0, 0, 255, 255), (255, 255, 255, 255),
    (10, 20, 30, 255), (40, 50, 60, 255), (70, 80, 90, 255), (100, 110, 120, 255),
    (0, 0, 0, 255), (255, 255, 0, 255), (0, 255, 255, 255), (255, 0, 255, 255),
]


def new_img(pixels):
    out = Image.new("RGBA", (4, 3))
    out.putdata(pixels)
    return out


new_img(RGBA).save(HERE / "rgba4x3.png")
new_img(RGBA).save(HERE / "rgba4x3.tga")
new_img(OPAQUE).save(HERE / "opaque4x3.bmp")
new_img(OPAQUE).convert("RGB").save(HERE / "opaque4x3.jpg", quality=95)

palette = sorted(set(p[:3] for p in OPAQUE))
index = {c: i for i, c in enumerate(palette)}
gif = Image.new("P", (4, 3))
flat = []
for c in palette:
    flat += list(c)
while len(flat) < 256 * 3:
    flat.append(0)
gif.putpalette(flat)
gif.putdata([index[p[:3]] for p in OPAQUE])
gif.save(HERE / "opaque4x3.gif")

# PSD with 4 channels; stb_image un-mattes partially transparent PSD pixels
# assuming a white matte, so the PSD fixture is opaque.
w, h = 4, 3
psd = bytearray()
psd += b"8BPS" + struct.pack(">H", 1) + b"\x00" * 6
psd += struct.pack(">HIIHH", 4, h, w, 8, 3)
psd += struct.pack(">III", 0, 0, 0)
psd += struct.pack(">H", 0)
for c in range(4):
    psd += bytes(p[c] for p in OPAQUE)
(HERE / "opaque4x3.psd").write_bytes(psd)

# Animated GIF: 3 frames, 8x8, distinct background colours + white marker pixels.
anim_frames = []
for rgb in ((255, 0, 0), (0, 255, 0), (0, 0, 255)):
    im = Image.new("RGB", (8, 8), rgb)
    for p in range(2):
        im.putpixel((p, p), (255, 255, 255))
    anim_frames.append(im)
anim_frames[0].save(HERE / "anim3.gif", save_all=True, append_images=anim_frames[1:],
                    duration=100, loop=0)

(HERE / "corrupt.png").write_bytes(b"not a png file at all\x00\x01\x02")
(HERE / "empty.png").write_bytes(b"")
print("fixtures written to", HERE)
