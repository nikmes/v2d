# Sprint 14 — 2D surface gaps: shapes texture, image operations and font data

> Status: done (2026-12-26) · Depends on: S13 (v1.2.0, ledger D-053) · Deliverable:
> the 22 remaining raylib 6.5-dev functions in the 2D drawing/shapes/camera,
> textures/images/color and text/fonts ledger areas, host tests + hardware evidence,
> ledger regenerated (422/630 implemented, 208 absent), v1.3.0 release

## Goal

Close the three 2D surface areas in `docs/raylib-compat-ledger.md`:

- **2D drawing / shapes / camera — 3:** `GetShapesTexture`, `GetShapesTextureRectangle`,
  `SetShapesTexture`.
- **Textures / images / color — 14:** `ImageDrawText`, `ImageDrawTextEx`,
  `ImageDrawTextPro`, `ImageText`, `ImageTextEx`, `GenImageText`, `LoadImageRaw`,
  `LoadImageAnim`, `LoadImageAnimFromMemory`, `LoadTextureCubemap`,
  `ImageBlurGaussian`, `ImageDither`, `ImageKernelConvolution`, `ExportImageAsCode`.
- **Text / fonts — 5:** `LoadFontData`, `UnloadFontData`, `LoadFontFromImage`,
  `GenImageFontAtlas`, `ExportFontAsCode`.

All are declared with the exact raylib 6.5-dev signatures from
`third_party/raylib_ref/raylib-6.5-dev.h`; behaviour follows raylib 6.5-dev sources
(zlib/libpng) with v2d's documented limits (RGBA8/8-bit images, A8 font pages, no
shaders).

## Scope / non-goals

- In scope: the 22 functions above, adding the missing `FontType`, `TextureCubemap` and
  `CubemapLayout` types/enums to `include/raylib.h`, host tests, a hardware verification
  example, ledger regeneration, docs, v1.3.0 release, lessons/recipes/skill.
- Non-goals: 3D models/shaders (cubemap sampling needs shaders, absent), SDF **screen**
  rendering (only `LoadFontData(FONT_SDF)` image generation), compressing font exports
  (`CompressData` is still absent; export uncompressed), enabling 16/32-bit/compressed
  image formats in `ImageFormat`/textures (still rejected with a warning), 3D/file
  system/window areas in the ledger.

## Baseline and verified survey (2026-12-26)

- Ledger: 400/630 implemented, 230 absent; the three areas above hold 3 + 14 + 5 = 22
  of the absent functions.
- **Shapes** (`src/core/v2d_shapes.c`): every primitive calls `ensure_solid` (sets
  `V2D_PROG_SOLID`) and emits vertices with UV 0; `V2dShapes` has no texture state.
  raylib rshapes.c keeps `texShapes`/`texShapesRec` (default white 1×1 `id=1`,
  `format=7`; rec `{0,0,1,1}`), `SetShapesTexture` resets the default when `id==0` or
  rec width/height is 0, and every primitive draws a textured quad/fan with UVs from
  the shapes rect divided by the texture size.
- **Images** (`src/core/v2d_image.c`, `v2d_image_ops.c`, `v2d_image_draw.c`): decode is
  RGBA8 via stb_image v2.34 (GIF enabled; `stbi_load_gif_from_memory` is available);
  `ImageFormat` supports the 7 8-bit formats; `GetPixelDataSize`, `ImageCopy`,
  `ImageResize`, `ImageResizeNN`, `ImageDrawImagePro`, `LoadImageColors`,
  `SaveFileText`/`LoadFileText` exist; export is PNG-only. `LoadImageFromTexture` is
  declared and implemented. No filters/raw/anim/cubemap functions exist.
- **Fonts** (`src/core/v2d_font.c`): `V2dFontData` rasterizes TTF glyphs with
  stb_truetype at `baseSize` into A8 1024×1024 pages, packs them, uploads A8 page
  textures, then frees the CPU pages (D-032/D-035). `Font.glyphs[i].image` is zeroed
  (public `GlyphInfo`/`Font` structs already match raylib); default font is the
  embedded DejaVu Sans subset (`baseSize=10`, 197 codepoints); `ImageResize` is bilinear
  and `ImageResizeNN` exists. No `LoadFontData`/atlas/from-image/export functions.
- **Raylib reference semantics checked in `/tmp/nikmes-check/raylib/src`**:
  `rtextures.c` `ImageTextEx` renders glyphs at `font.baseSize` using
  `font.glyphs[i].image` (GRAYSCALE) and scales the text image if `fontSize !=
  baseSize` (NN for the default font, `ImageResize` otherwise); `GenImageText` is not
  text rendering — it copies raw text bytes into a GRAYSCALE image; `LoadImageAnim`
  uses `stbi_load_gif_from_memory` for `.gif` and single-frame load otherwise;
  `ImageBlurGaussian` is 3 box-blur passes after alpha premultiply;
  `ImageKernelConvolution` repeats edge pixels, accepts square odd/even kernels;
  `ImageDither` converts to R5G6B5 / R5G5B5A1 / R4G4B4A4 with Floyd–Steinberg;
  `LoadImageRaw` copies `GetPixelDataSize` bytes after `headerSize`; `LoadTextureCubemap`
  auto-detects layouts (line vertical/horizontal, 3×4 / 4×3 crosses, 2:1 panorama) and
  builds 6 square faces; `ExportImageAsCode` writes the `ImageAsCode exporter v1.0`
  text header. GXM has `sceGxmTextureInitCube` and `SCE_GXM_TEXTURE_CUBE` layouts.
  `rtext.c`: `LoadFontData` (FONT_DEFAULT antialiased, FONT_BITMAP threshold 80;
  only codepoints found in the TTF; defaults to 95 codepoints from 32), `GenImageFontAtlas`
  (pow2 GRAYSCALE atlas, packMethod 0 row packing / 1 stb_rect_pack skyline, expands
  height doubling when full), `LoadFontFromImage` (XNA grid keyed by a key colour),
  `ExportFontAsCode` (`FontAsCode exporter v1.0`, compressed DEFLATE atlas by default,
  uncompressed GRAYSCALE branch available).

## Pinned decisions (2026-12-26)

### S14-T0 — Shapes texture state (3 functions)

- Add the raylib state: `GetShapesTexture()` returns an internal 1×1 opaque white RGBA8
  `Texture2D` (`id` = valid v2d texture handle, `width=height=mipmaps=1`,
  `format=PIXELFORMAT_UNCOMPRESSED_R8G8B8A8`), created lazily through the normal texture
  path and never owned by the user; `GetShapesTextureRectangle()` returns the current
  rec (default `{0,0,1,1}`). `SetShapesTexture(texture, rec)` resets to the default when
  `texture.id == 0`, rec width/height ≤ 0, or the handle is invalid/stale (warn);
  otherwise stores the custom texture and rec.
- Rendering: default (white) keeps the existing `V2D_PROG_SOLID` fast path unchanged.
  With a custom valid shape texture, shape primitives route through the textured
  program with that texture handle and per-vertex UVs mapping the shapes rectangle
  across each primitive's local bounding box (rect/gradient quads, thick-line quads,
  triangles, circle/ellipse/ring/sector fans, polygons, splines), preserving painter's
  order and blend state.
- Tests: host batch/state assertions (default returns the white texture + solid path;
  custom 2×2 texture + rec produces textured runs with expected UV corners for
  rectangle, line and circle); invalid/stale reset; hardware screenshot with a 2×2
  checker shapes texture on a rectangle/circle and pixel probes.

### S14-T1 — CPU glyph bitmaps, `GenImageText`, image text (6 functions)

- Retain compact per-glyph A8 bitmaps in the font entry when `v2d_font_build` runs
  (copy each rasterized glyph, release with `UnloadFont`); populate
  `Font.glyphs[i].image` as a GRAYSCALE `Image` (`width/height` glyph bitmap,
  `mipmaps=1`) owned by the font entry. D-032's "`glyphs[i].image` zeroed" note and
  `docs/api.md` are updated; memory counters include glyph bitmaps. Default DejaVu
  subset at base 10 stays small (~tens of KiB).
- `ImageTextEx(font, text, fontSize, spacing, tint)`: render at `font.baseSize` into a
  transparent RGBA8 image using `MeasureTextEx` metrics and `ImageDrawImagePro` per
  glyph (skip spaces/tabs/newlines like raylib), then scale to `fontSize` when
  `fontSize != baseSize` (nearest-neighbour for the default font, `ImageResize`
  otherwise). `ImageText(text, fontSize, color)` = default font + spacing 1 (raylib
  semantics); `GenImageText(width, height, text)` = grayscale image filled with the raw
  text bytes (not rendered text, raylib 6.5-dev semantics); `ImageDrawText` =
  `ImageDrawTextEx(dst, defaultFont, …, (float)fontSize, 1, color)`;
  `ImageDrawTextEx` = `ImageDrawTextPro` with zero origin/rotation;
  `ImageDrawTextPro` renders the text image then composites with
  `ImageDrawImagePro(dst, imText, …, origin, rotation, WHITE)` and frees the temp image.
- Tests: default-font `ImageText` golden pixels/bbox and scaling; loaded-font bilinear
  scaling; newline handling; `GenImageText` raw byte copy; `ImageDrawTextPro` rotation;
  unload releases glyph bitmaps; zero leaks.

### S14-T2 — Font data/atlas/from-image/export (5 functions)

- Add `FontType` enum (`FONT_DEFAULT=0`, `FONT_BITMAP`, `FONT_SDF`) to
  `include/raylib.h` for source compatibility. `LoadFontData(fileData, dataSize,
  fontSize, codepoints, codepointCount, type, glyphCount)`: TTF only via stb_truetype,
  same metrics/filtering as `v2d_font_build` (only codepoints with glyph index > 0;
  default 95 codepoints 32..126 when codepoints NULL/count≤0); `FONT_DEFAULT` and
  `FONT_BITMAP` (alpha threshold 80) produce GRAYSCALE glyph images; `FONT_SDF` uses
  `stbtt_GetCodepointSDF` with raylib's default constants (4 padding, 128 on-edge, 64
  scale) and is image-generation only (DrawText SDF rendering is not claimed).
  `UnloadFontData` frees every glyph image and the array.
- `GenImageFontAtlas(glyphs, &recs, glyphCount, fontSize, padding, packMethod)`:
  pow2 atlas sized like raylib (1.2 × total width × padded size, halve height when
  < half), packMethod 0 row packing and 1 skyline via the vendored `stb_rect_pack`,
  height doubles when full, writes `recs` (allocated, caller frees) and copies glyph
  pixels; returns `PIXELFORMAT_UNCOMPRESSED_GRAY_ALPHA` (2 bytes/pixel: white gray
  channel + glyph coverage as alpha, matching raylib's conversion) and writes the
  raylib 3×3 white block in the bottom-right corner (for `SetShapesTexture` usage).
- `LoadFontFromImage(image, key, firstChar)`: XNA-style grid scan (spacing from key
  colour, rows of glyphs, `firstChar` onwards, cap 256 glyphs) per raylib rtext.c;
  build a v2d font entry whose page is an A8 alpha texture derived from the keyed-out
  image (white glyph font expected; alpha from the cleared pixel alpha/coverage) plus
  recs/glyphs arrays; valid for DrawText/MeasureText/ImageDrawText. Document the A8
  mask limitation (coloured glyph pixels are flattened to alpha; baseSize = rec[0]
  height; offsets/advance = 0 like raylib XNA fonts).
- `ExportFontAsCode(font, fileName)`: write the raylib `FontAsCode exporter v1.0` text
  file (`SaveFileText`) with the uncompressed GRAYSCALE atlas branch
  (`fontImageData_*`, `fontRecs_*`, `fontGlyphs_*`, `LoadFont_*` with
  `font.baseSize`/`glyphCount`/`glyphPadding`), because `CompressData`/`DecompressData`
  remain absent (the baseline's default DEFLATE path is not used); atlas pixels come
  from the font's A8 page (`LoadImageFromTexture`/page retention). Document that the
  generated loader is a raylib-style code artifact: it does not round-trip into v2d's
  A8 font registry for DrawText. Tests verify header markers, array lengths and that
  byte extraction matches the atlas.

### S14-T3 — Image loading: raw, animated GIF and cubemap (4 functions)

- `LoadImageRaw(fileName, width, height, format, headerSize)`: support the 7 8-bit
  uncompressed formats (`GetPixelDataSize`); read via `LoadFileData`, skip `headerSize`,
  require `headerSize + size <= dataSize` (warn + empty image otherwise); reject
  16/32-bit/compressed formats with a warning + empty image (documented v2d limit).
- `LoadImageAnim(fileName, &frames)` / `LoadImageAnimFromMemory(fileType, data,
  dataSize, &frames)`: GIF uses `stbi_load_gif_from_memory(..., req_comp=4)` (stb_image
  2.34, GIF enabled) returning all frames concatenated RGBA8, `frames = frameCount`,
  delays discarded; non-GIF delegates to `LoadImage`/`LoadImageFromMemory` with
  `frames = 1`. Add a tiny deterministic 3-frame GIF fixture under `tests/fixtures/`
  (documented provenance/generated) and test frame count, dimensions, distinct frame
  pixels, and non-GIF `frames=1`.
- `LoadTextureCubemap(image, layout)`: add `TextureCubemap` (`typedef Texture`) and
  `CubemapLayout` enum (6.5-dev values) to `include/raylib.h`; implement auto-detect
  (line vertical/horizontal, cross 3×4 / 4×3, 2:1 panorama) and face extraction exactly
  like raylib rtextures.c (panorama sampling face by face); upload six faces through a
  new GXM cubemap path (`sceGxmTextureInitCube` + `SCE_GXM_TEXTURE_CUBE`, RGBA8) in
  `src/gfx/vita/` + `src/platform/vita/`, registered as a cube texture kind whose
  `UnloadTexture` releases the pool block/mips; `DrawTexture*` on a cube handle warns
  and does nothing (cubemap sampling needs shaders, absent). Host tests cover layout
  extraction/face pixel ordering; hardware test loads a cross image, checks valid
  handle/width/height, unloads and verifies texture memory returns to baseline. Risk:
  if `sceGxmTextureInitCube` cannot allocate on the test unit, record the blocker and
  keep layout/validation host-complete (documented limitation) — do not fake a 2D
  texture.

### S14-T4 — Filters and image export (4 functions)

- Mirror raylib 6.5-dev rtextures.c algorithms (write our own code; tests use expected
  values derived from the same algorithm):
  - `ImageBlurGaussian(image, blurSize)`: premultiply alpha, 3 iterations of separable
    box blur with raylib's sliding window (bounds clamped safely so `blurSize` >
    dimension cannot read out of bounds; document any clamp difference), unpremultiply.
  - `ImageDither(image, rBpp, gBpp, bBpp, aBpp)`: Floyd–Steinberg error diffusion into
    R5G6B5 (5/6/5/0), R5G5B5A1 (5/5/5/1) or R4G4B4A4 (4/4/4/4) matching raylib's
    per-pixel truncation and 7/16, 3/16, 5/16, 1/16 distribution; unsupported bpp sums
    or combinations warn and leave the image unchanged (safer than setting format 0;
    documented).
  - `ImageKernelConvolution(image, kernel, kernelSize)`: square kernel check (warn),
    repeated edge pixels, normalized float accumulation, clamp/round to RGBA8 per
    raylib.
  - `ExportImageAsCode(image, fileName)`: emit raylib `ImageAsCode exporter v1.0`
    header text (WIDTH/HEIGHT/FORMAT defines + `static unsigned char *_DATA[]` bytes,
    20 per line) via `SaveFileText`; all 8-bit formats via `GetPixelDataSize`; relative
    paths resolve to `ux0:data/<TITLE>/`. Tests check header contents/byte round-trip.

### S14-T5–T7 — Tests, hardware verification, v1.3 release

- Host tests in `tests/test_image_ops.c` / `tests/test_text.c` / `tests/test_shapes.c`
  (+ new `test_image_gaps.c` if cleaner), zero-allocation not required for loaders but
  frame-path tests must stay green.
- Hardware verification example `examples/raylib_2d_gaps` (or `v2d_2d_gaps`):
  exercises all 22 functions, logs per-check PASS/FAIL, draws custom shapes texture +
  ImageText + LoadFontFromImage font on screen, saves `ExportImageAsCode` /
  `ExportFontAsCode` under `ux0:data/<TITLE>/`, loads `LoadTextureCubemap` and unloads
  it, logs memory stats and a 960×544 screenshot; manual/visual probe checks.
- Regenerate the ledger (`python3 tools/gen_compat_ledger.py`): expected **422**
  implemented / **208** absent / 0 type mismatches; areas 2D drawing 89/89, Textures
  125/125, Text/fonts 59/59 (100%).
- Release v1.3.0: version bump, `docs/release-notes-v1.3.md`, design D-054 results,
  plan/README/index, `docs/api.md` (remove the 22 from absent, add reference rows,
  update counts 424→? and limits), LL/recipe/skill updates + `install_skill.sh`, green
  `scripts/check_release.sh`, annotated tag `v1.3`.

## Implementation readiness review (2026-12-26)

Checked against tree `bab5fcf` (v1.2.0 + 6.5-dev ledger):
- **Header/protocol:** 22 signatures copied from `third_party/raylib_ref/raylib-6.5-dev.h`;
  missing types `TextureCubemap`, `CubemapLayout`, `FontType` added; `audit_raylib.py`
  reports 446 declarations / 422 shared / 208 missing before implementation.
- **Shapes:** `v2d_shapes.c` funnels primitives through `ensure_solid`/`emit_quad4`/
  `emit_rect`/`emit_tri`; custom texture path can set `V2D_PROG_RGBA` or `V2D_PROG_MASK`
  (`v2d__font_is_page_handle`) and UV from the shapes rect; `GetShapesTexture` white
  1×1 uses weak `LoadTextureFromImage` + stack image so host tests without platform
  texture links stay green.
- **Fonts:** `V2dFontData`/`V2dFontEntry` gives per-glyph rasterized pages; retained A8
  copies + GRAY_ALPHA public images integrate with existing `UnloadFont`/shutdown;
  `ImageTextEx` uses public font fields (GRAY_ALPHA tint via `ImageDrawImagePro`).
  `v2d_font_ext.c` needs `stb_rect_pack.h` v1.02 (vendored, public domain) for skyline
  packing; `v2d_font_image.c` keeps `LoadFontFromImage` out of `v2d_font.c` so sprite-only
  host tests do not pull image objects.
- **Images:** `GetPixelDataSize`/`ImageFormat`/`LoadImageColors`/`ImageResize`/
  `ImageDrawImagePro`/`SaveFileText` exist; `stb_image` 2.34 compiled with GIF enabled
  exposes `stbi_load_gif_from_memory`; host fixtures can add a deterministic 3-frame GIF.
- **Cubemap:** GXM `sceGxmTextureInitCube` exists; host mock needed a cubemap stub
  (`tests/gxm_mock`); face extraction is a pure core helper (`v2d_cubemap.c`) host-tested
  separately from the Vita-only `LoadTextureCubemap` upload. OpenSK-Vita's
  `gfx_resource.c` (reference only) confirms cube face 2 KiB alignment and POT
  requirement.
- **Hardware loop:** console reachable (PCH-1000 fw 3.70, 192.168.0.109); example shares
  `VITD00001` data dir convention; probes must avoid the top-left FPS plugin overlay
  `(5..88,5..24)`.

## Tasks

| Id | Task | Acceptance | Status |
|---|---|---|---|
| S14-T0 | Shapes texture state + custom texture UV rendering (3 functions) | host batch/UV tests green; default white texture solid fast path unchanged; hardware checker probe matches | done — lazy 1×1 white RGBA8 default, `SetShapesTexture` reset on id 0/zero/stale, custom texture routes shapes via RGBA/mask (font page) with rec-mapped bbox UVs; `test_2d_gaps` checks program/texture/UV/curvature; hardware `shapes_default`/`shapes_custom` PASS + checker probes RED(102,102)/GREEN(140,102)/BLUE(102,140) |
| S14-T1 | Retained CPU glyph bitmaps + `ImageText*`/`ImageDrawText*`/`GenImageText` (6 functions) | ImageText/ImageDrawTextPro golden pixel tests; GenImageText raw copy; unload frees bitmaps; no leaks | done — per-glyph A8 copies retained, public `GlyphInfo.image` GRAY_ALPHA white+coverage owned by font, `ImageText/ImageTextEx/ImageDrawText*` render at baseSize + scale, `GenImageText` raw bytes; host tests + hardware `image_text`, `image_text_ex`, `gen_image_text`, `image_draw_text` PASS |
| S14-T2 | `LoadFontData`/`UnloadFontData`/`GenImageFontAtlas`/`LoadFontFromImage`/`ExportFontAsCode` (5 functions) | TTF glyph/atlas tests both pack methods; XNA font image loads and draws; export header checks; `FontType`/structs compile | done — `LoadFontData` default/bitmap/SDF, atlas GRAY_ALPHA + 3×3 white corner both pack methods (stb_rect_pack v1.02), XNA `LoadFontFromImage` → A8 page, uncompressed GRAYSCALE FontAsCode export; host tests + hardware `font_data`, `font_atlas0`, `font_atlas1`, `font_from_image`, `export_font_code` PASS |
| S14-T3 | `LoadImageRaw`, `LoadImageAnim`, `LoadImageAnimFromMemory`, `LoadTextureCubemap` (4 functions) | raw formats + bounds tests; 3-frame GIF fixture frames/pixels; cubemap layouts host-tested; device load/unload memory check | done — 7 8-bit raw formats + bounds, GIF frames via `stbi_load_gif_from_memory`, cubemap layouts + GXM cube (POT square, 1 mip, 2 KiB face stride per OpenSK reference); host tests + hardware `image_raw`, `image_raw_bad`, `image_anim_gif`, `image_anim_mem`, `texture_cubemap` (16×16, 12,288 B), `cubemap_unload` PASS |
| S14-T4 | `ImageBlurGaussian`, `ImageDither`, `ImageKernelConvolution`, `ExportImageAsCode` (4 functions) | algorithm golden tests (blur/kernel/dither 3 formats); image-as-code header/bytes round-trip | done — blur/kernel/dither mirror raylib 6.5-dev (blurSize clamped, unsupported dither unchanged), ImageAsCode v1.0 via SaveFileText; host tests + hardware `image_blur`, `image_kernel`, `image_dither`, `export_image_code` PASS |
| S14-T5 | Host tests + docs/ledger: api.md rows/counts, design notes, regenerate ledger | `ctest --preset host` green; `gen_compat_ledger.py --check` green with 422/208, 100% in the three 2D areas | done — 27/27 host tests (`test_2d_gaps`), API docs 469, ledger 422/630 (208 absent; 2D drawing 89/89, textures 125/125, text/fonts 59/59 = 100%; 4 param-name-only, 0 type mismatch) |
| S14-T6 | Hardware verification example on PCH-1000 fw 3.70: all 22 functions, probes/screenshot, cubemap load/unload, exports to ux0:data | log PASS lines + probes/screenshot 960×544; memory returns; no crashes/warnings unexpected | done — `examples/raylib_2d_gaps` (VITD00001): 25/25 PASS, checker probes RED/GREEN/BLUE, `readback_size` 960×544, `2d_gaps.png` 960×544, exports raw.bin/image_code.h/font_code.h in `ux0:data/VITD00001/`, cube 12,288 B load/unload, textures live=1 (default white 4 B) after unloads, clean `shutdown: complete` |
| S14-T7 | Release v1.3.0: version bump, release notes, D-054 results, LL/recipe/skill, `check_release.sh`, tag `v1.3` | `check_release.sh` green; tag on verified tree; skill diff empty; docs current | done — v1.3.0, `docs/release-notes-v1.3.md`, D-056 results, LL-075..LL-078, recipe `raylib-2d-image-font-gaps.md`, skill refs updated + installed, `check_release.sh` green, annotated tag `v1.3` |

## Implementation order

1. **S14-T1 + T2** (font bitmaps + font/image text, shared infrastructure), then
   **T0** (shapes texture), **T3** (image loaders), **T4** (filters/export).
2. **S14-T5** host tests/docs/ledger; fix regressions; check `scripts/check_no_gl.sh`.
3. **S14-T6** hardware verification example on the console; capture screenshot/probes.
4. **S14-T7** release v1.3.0 + docs/lessons/recipes/skill; commit and tag `v1.3`.

## Exit criteria

- [x] All 22 functions declared with exact raylib 6.5-dev signatures and implemented;
      `FontType`, `TextureCubemap`, `CubemapLayout` types added.
- [x] Host tests green (new glyph/atlas/image-text/shapes-texture/raw/GIF/cubemap/filter/
      export cases), `scripts/check_release.sh` green, ledger 422/208 and 100% coverage
      in 2D drawing, textures/images/color and text/fonts.
- [x] Hardware verification example passes on PCH-1000 fw 3.70 with PASS log, 960×544
      screenshot/probes, cubemap load/unload and exports under `ux0:data/<TITLE>/`.
- [x] v1.3.0 release: release notes, api.md, design D-054, plan/README/index, LL,
      recipe, skill updated + installed (diff empty), annotated tag `v1.3`.

## Lessons and recipes

- LL entries for retained glyph bitmap memory/lifetime, A8 font limitations for
  `LoadFontFromImage`, GXM cubemap creation/limits, `GenImageText` semantics trap
  (raw bytes, not rendered text), dither/convolution edge behaviour.
- Recipe `raylib-2d-image-font-gaps.md` (glyph bitmap retention, XNA font conversion,
  cubemap layouts/GXM, shapes texture UV mapping, image export code headers); update
  `docs/recipes/README.md`.
- Skill: update `docs/skill/psvitadeveloper/references/{raylib-compat-and-testing,
  gxm-renderer}.md`; re-run `scripts/install_skill.sh` and verify diff is empty.

## Notes

- Created from the 6.5-dev ledger (`docs/raylib-compat-ledger.md`) and a survey of
  `v2d_*` and raylib 6.5-dev reference sources; no implementation started.
- Sprints 14 (this) and 15 (audio gaps) complete the four 2D/audio areas requested;
  after both the ledger is expected to read 436 implemented / 194 absent (after S14: 422/208) (remaining:
  3D/shaders/VR 106, PSP platform 9, window/input/desktop 46, core/files/system 33).
