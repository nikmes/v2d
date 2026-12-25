# Recipe: embedded default font, TTF subset and font lifetime on Vita

**When** a native 2D library needs `DrawText` without external files, plus
`LoadFontEx` from VPK assets.

**Prerequisites** — `stb_truetype.h` (pinned stb commit), DejaVu Sans (Bitstream Vera
licence), Python `fonttools` on the dev machine.

**Steps**

1. Generate a subset once with `tools/subset_font.py` (ASCII 0x20–0x7E, Latin-1
   0xA0–0xFF, U+2588/U+2192/U+2665/U+2022/U+2605/U+2713 = 197 codepoints, no hinting,
   no layout features) → `third_party/fonts/DejaVuSans-subset.ttf` (26,892 B). Keep
   `LICENSE`, `PROVENANCE.md` (source/output sha256) and `third_party/NOTICE`.
2. Embed at build time with `tools/embed_blob.py` → `v2d_default_font_ttf[]`; the
   symbol is available to host tests too (same bytes as the runtime default font).
3. `src/core/v2d_font.c`: build the atlas at load time (`stbtt_ScaleForPixelHeight`,
   `GetCodepointBitmapBox` + `MakeCodepointBitmap` directly into the page, shelf packer
   with padding 4, cap 8 pages, found-only codepoints per raylib 6.2, `'?'` fallback).
   Keep `glyphs[i].image` zero; `Font.texture` is page 0; `recs` are page-0 rects.
4. Registry keyed by the page-0 generation handle; provider callbacks
   (`create_page`/`destroy_page`) keep the core host-testable. Vita provider uploads
   pages via `v2d__vita_texture_create_a8(..., point=1, format=1)` and destroys via
   `v2d__vita_texture_unload` (fence-deferred frees).
5. Build the default font in `InitWindow` (10 px, padding 4, 197 glyphs, 1 page) and
   fail init if it cannot load; `UnloadFont` on the default font logs and is ignored.
   Shutdown: unload all fonts first, then log `text: fonts=N glyphs=N pages=N bytes=N`
   (all zero) and let the texture defer drain report `textures: live=0`.
6. `LoadFontEx(file, size, codepoints, count)` reads via `LoadFileData`, default list
   32..126, `baseSize = size`; failures return `GetFontDefault()` with a warning.

**Verify** — `test_font` (metrics vs stb_truetype reference, bitmap equality, packing
gaps zero/no overlap, multi-page + cap), `test_text` (load/unload/stats), hardware
`text_font_loading`/`text_soak` logs (`FONT: [...] loaded successfully`, stable
`soak frame` counters, `textures: live=0`).

**Pitfalls** — every app now owns a 1 MiB default atlas page (expect `created` +1 and
`peak` ≥ 1 MiB in texture stats); `IsFontValid` is field-based and stays true on a
stale `Font` value after `UnloadFont`; request only the glyphs a large font needs
(`LoadFontEx` with a codepoint list) or the 8-page cap drops glyphs; VPK asset examples
need `deploy.sh install` once.
