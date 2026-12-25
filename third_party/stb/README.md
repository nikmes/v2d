# stb_image

Vendored single-header image decoder used by `src/core/v2d_image.c`.

- Upstream: https://github.com/nothings/stb
- File: `stb_image.h`, version 2.34
- Pinned commit: `21866938dc8288aec83f31bb02e655a0d3847cd7` (2026-12-11)
- Licence: public domain (Unlicense) or MIT, at your option — see the header of
  `stb_image.h` for the full text.

Only PNG, JPEG, BMP, GIF, TGA and PSD decoding is compiled (`STBI_ONLY_*`); the header
is not modified. Do not edit it; update by replacing the file and this pin.

# stb_truetype

Vendored single-header TrueType parser/rasterizer used by `src/core/v2d_font.c`.

- File: `stb_truetype.h`, version 1.28
- Pinned commit: `21866938dc8288aec83f31bb02e655a0d3847cd7` (same as stb_image)
- Licence: public domain (Unlicense) or MIT, at your option — see the header.
- `STB_TRUETYPE_IMPLEMENTATION` is defined in a dedicated TU (`src/core/v2d_stbtt.c`).
  The header is not modified; update by replacing the file and this pin.
