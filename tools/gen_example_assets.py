#!/usr/bin/env python3
"""Generate deterministic placeholder PNG assets for the S10 native examples."""
import os
import struct
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def write_png(path, w, h, pixel_fn):
    raw = bytearray()
    for y in range(h):
        raw.append(0)
        for x in range(w):
            raw.extend(pixel_fn(x, y))
    def chunk(tag, data):
        c = struct.pack(">I", len(data)) + tag + data
        return c + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)
    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(bytes(raw), 9))
    png += chunk(b"IEND", b"")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(png)
    print(f"wrote {os.path.relpath(path, ROOT)} ({w}x{h})")


def logo_pixel(x, y):
    cx, cy = x - 63.5, y - 63.5
    r = (cx * cx + cy * cy) ** 0.5
    if r < 34:
        return (253, 249, 0, 255) if y < 64 else (255, 161, 0, 255)
    if 44 < r < 52:
        return (230, 41, 55, 255)
    if abs(cx) < 8 and abs(cy) < 44:
        return (200, 122, 255, 255)
    return (0, 0, 0, 0)


def bunny_pixel(x, y):
    cx, cy = x - 15.5, y - 15.5
    if abs(x - 11) < 2 and 2 <= y < 12:
        return (245, 245, 245, 255)
    if abs(x - 20) < 2 and 2 <= y < 12:
        return (245, 245, 245, 255)
    if (cx / 10.0) ** 2 + (cy / 9.0) ** 2 <= 1.0:
        return (245, 245, 245, 255)
    if (x - 12) ** 2 + (y - 14) ** 2 <= 2 and (x - 19) ** 2 + (y - 14) ** 2 <= 2:
        return (230, 41, 55, 255)
    return (0, 0, 0, 0)


write_png(os.path.join(ROOT, "examples/raylib_textures_logo_raylib/assets/raylib_logo.png"), 128, 128, logo_pixel)
write_png(os.path.join(ROOT, "examples/native_bunnymark/assets/bunny.png"), 32, 32, bunny_pixel)
