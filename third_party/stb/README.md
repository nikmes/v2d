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

# stb_vorbis

Vendored Ogg Vorbis decoder used by `src/core/v2d_decoder.c`.

- File: `stb_vorbis.c`, version 1.25
- Pinned commit: `21866938dc8288aec83f31bb02e655a0d3847cd7` (same as stb_image)
- Licence: public domain — see the header of `stb_vorbis.c`.
- Compiled in one TU (`src/core/v2d_stbvorbis.c`) with `STB_VORBIS_NO_STDIO` (memory
  decode via `stb_vorbis_open_memory` only). The file is not modified.

# stb_image_write

Vendored single-header PNG writer used by `src/core/v2d_image_ops.c` for image export
and screenshots.

- File: `stb_image_write.h`, version 1.19
- Pinned commit: `21866938dc8288aec83f31bb02e655a0d3847cd7` (same as stb_image)
- Licence: public domain (Unlicense) or MIT, at your option — see the header.
- Compiled in one TU (`v2d_image_ops.c`) with `STBI_WRITE_NO_STDIO`; only the in-memory
  PNG writer is used, files are saved through `SaveFileData`.
