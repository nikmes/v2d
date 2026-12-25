#!/usr/bin/env python3
"""Produce the embedded default font subset (DejaVu Sans, Bitstream Vera licence).

Requires fontTools (`pip install fonttools`). Source and output sha256 are printed so
they can be recorded in third_party/fonts/PROVENANCE.md.
"""
import argparse
import hashlib
import pathlib

DEFAULT_RANGES = [(0x20, 0x7E), (0xA0, 0xFF)]
DEFAULT_EXTRA = [0x2588, 0x2192, 0x2665, 0x2022, 0x2605, 0x2713]


def codepoints():
    cps = []
    for lo, hi in DEFAULT_RANGES:
        cps.extend(range(lo, hi + 1))
    cps.extend(DEFAULT_EXTRA)
    return cps


def main() -> int:
    from fontTools import subset
    from fontTools.ttLib import TTFont

    ap = argparse.ArgumentParser()
    ap.add_argument("--source", default="/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf")
    ap.add_argument("--out", default="third_party/fonts/DejaVuSans-subset.ttf")
    args = ap.parse_args()

    src = pathlib.Path(args.source)
    out = pathlib.Path(args.out)
    out.parent.mkdir(parents=True, exist_ok=True)

    opts = subset.Options()
    opts.layout_features = []
    opts.hinting = False
    opts.notdef_outline = True
    opts.name_IDs = ["*"]
    opts.recalc_bounds = True

    font = TTFont(str(src))
    sub = subset.Subsetter(options=opts)
    sub.populate(unicodes=codepoints())
    sub.subset(font)
    font.save(str(out))

    data = out.read_bytes()
    print(f"source: {src}")
    print(f"source sha256: {hashlib.sha256(src.read_bytes()).hexdigest()}")
    print(f"out: {out} ({len(data)} bytes)")
    print(f"out sha256: {hashlib.sha256(data).hexdigest()}")
    print(f"codepoints: {len(codepoints())}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
