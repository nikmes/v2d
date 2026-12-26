# v2d 1.3.0 release notes

Additive 2D-surface release (Sprint 14) closing the remaining raylib 6.5-dev functions in
the shapes texture, image/texture and font-data areas. No breaking API changes.

## Highlights (22 new raylib 6.5-dev functions)

- **Shapes texture:** `GetShapesTexture`, `GetShapesTextureRectangle`, `SetShapesTexture`
  — default lazily created 1×1 white RGBA8 texture + rec `{0,0,1,1}`; invalid/zero/stale
  input resets to default; custom textures route shapes through the textured program
  (mask program for A8 font-page handles, enabling the raygui white-pixel optimization)
  with the rec mapped over each primitive's bounding box; default keeps the solid fast
  path unchanged.
- **Text in images:** `ImageText`, `ImageTextEx`, `ImageDrawText`, `ImageDrawTextEx`,
  `ImageDrawTextPro`, `GenImageText` — fonts now retain compact per-glyph A8 bitmaps and
  expose `Font.glyphs[i].image` as GRAY_ALPHA `{255, coverage}` (owned by the font,
  freed by `UnloadFont`); `ImageTextEx` renders at `baseSize` and scales (NN default /
  bilinear loaded). `GenImageText` is raylib's raw-byte GRAYSCALE copy, not text rendering.
- **Font data/atlas/XNA/export:** `LoadFontData` (TTF, `FONT_DEFAULT`/`FONT_BITMAP`
  threshold 80/`FONT_SDF` via `stbtt_GetCodepointSDF` image-only, default 95 codepoints
  from 32, found-only), `UnloadFontData`, `GenImageFontAtlas` (pow2 GRAY_ALPHA atlas,
  packMethod 0 row / 1 skyline via vendored `stb_rect_pack.h` v1.02, 3×3 white block
  bottom-right), `LoadFontFromImage` (XNA key-colour grid, converted to an A8 mask page;
  coloured glyph pixels flattened), `ExportFontAsCode` (uncompressed GRAYSCALE
  `FontAsCode exporter v1.0`; `CompressData` still absent).
- **Image loading:** `LoadImageRaw` (7 8-bit formats, header offset, bounds checks),
  `LoadImageAnim`/`LoadImageAnimFromMemory` (GIF frames flattened RGBA8 via
  `stbi_load_gif_from_memory`, non-GIF = 1 frame), `LoadTextureCubemap` (vertical/
  horizontal/cross 3×4 / 4×3 / 2:1 panorama layouts -> GXM `sceGxmTextureInitCube`,
  square POT, 1 mip, 2 KiB face stride for faces ≥16 px, texture-pool managed/unloadable;
  cube handles cannot be drawn through `DrawTexture*` without shaders).
- **Filters/export:** `ImageBlurGaussian`, `ImageDither`, `ImageKernelConvolution`
  (raylib 6.5-dev semantics; unsupported dither bpp combinations leave the image
  unchanged) and `ExportImageAsCode` (`ImageAsCode exporter v1.0` via `SaveFileText`).
- Added types/enums `TextureCubemap`, `CubemapLayout`, `FontType` for source
  compatibility.

## Compatibility

- raylib 6.2: **446** `include/raylib.h` functions (422 shared + 24 superset helpers);
  deliberately absent **197** (was 219); documented public functions **469**.
- Forward ledger vs raylib 6.5-dev: **422/630 (67.0%)**, 208 absent, 0 type mismatches
  (4 type-identical with parameter-name-only differences), 24 superset helpers, 23
  `v2d.h` extensions.
- Coverage by area: 2D drawing/shapes/camera **89/89 (100%)**, textures/images/color
  **125/125 (100%)**, text/fonts **59/59 (100%)**; remaining absent: 3D/shaders/VR/
  automation 106, PSP platform 9, window/input/desktop 46, core/files/system 33, audio 14.

## Validation

- Host tests: **27/27** (`ctest --preset host`), including new `test_2d_gaps` (shapes
  texture state/UVs, glyph images/ImageText/ImageDrawTextPro, LoadFontData default/
  bitmap/SDF, GenImageFontAtlas both pack methods + 3×3 white corner, LoadFontFromImage,
  ExportFontAsCode, raw/GIF loading, blur/kernel/dither/ExportImageAsCode, cubemap layout
  and face extraction).
- Release gate: `scripts/check_release.sh` green — host tests, no-GL, API docs (469),
  compat ledger check (422/208), 43 VPKs, frame invariants.
- Hardware (PCH-1000 fw 3.70, clocks 333/222/0/111): new example `examples/raylib_2d_gaps`
  (`VITD00001`) — **25/25 PASS**, including shapes checker readback probes (RED/GREEN/BLUE
  at (102,102)/(140,102)/(102,140), clear of the console FPS plugin overlay), 960×544
  screenshot `2d_gaps.png`, exports `raw.bin`/`image_code.h`/`font_code.h` under
  `ux0:data/VITD00001/`, cubemap 16×16 upload (12,288 bytes) and unload, clean
  `shutdown: complete`; 100 frames 4.13 s (one-time LoadImageFromScreen/TakeScreenshot
  readbacks account for the average fps drop).

## Known limitations

- `LoadTextureCubemap` is GXM-limited to square POT faces with 1 mip; cube textures are
  resources for future shader work and cannot be sampled through v2d's 2D programs.
- `LoadImageRaw` supports the 7 8-bit uncompressed formats only; 16/32-bit and compressed
  formats are rejected with an empty image. `LoadImageAnim*` decodes GIF animations only;
  other formats load one frame.
- `LoadFontFromImage` flattens glyph colours to an A8 coverage mask; `LoadFontData`
  handles TTF/OTF only and `FONT_SDF` is image-generation only (v2d's text renderer uses
  the mask path). `GenImageFontAtlas` packMethod 1 uses stb_rect_pack (recs can differ
  from raylib's packer while remaining valid). `ExportFontAsCode` uses the uncompressed
  GRAYSCALE branch and its generated loader is not a v2d `DrawText` round-trip.
- `ImageDither` leaves the image unchanged for unsupported bpp combinations; custom
  shapes-texture UVs map the shapes rect across each primitive's bounding box (identical
  to raylib for the common uniform white-pixel rec; curved primitives differ slightly).
- The hardware verification example shares the `VITD00001` title/data directory used by
  other v2d examples.
