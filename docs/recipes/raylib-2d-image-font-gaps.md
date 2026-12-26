# Recipe: raylib 2D image / font / shapes-texture gaps

**When** a raylib 2D app needs `ImageText*`/`ImageDrawText*`, `LoadFontData`/`GenImageFontAtlas`/
`LoadFontFromImage`/`ExportFontAsCode`, `LoadImageRaw`/`LoadImageAnim*`/`LoadTextureCubemap`,
image filters/`ExportImageAsCode`, or `SetShapesTexture` (S14, LL-075..LL-078).

**Prerequisites** — v2d 1.3+, vendored `stb_rect_pack.h` v1.02, `stb_image` v2.34 with GIF
enabled, GXM `sceGxmTextureInitCube`. Host tests need `GetFontDefault` + a fake page provider.

**Steps**

1. **Glyph data:** retain a per-glyph A8 copy during `v2d_font_build`; at font registration
   build `Font.glyphs[i].image` as GRAY_ALPHA `{255, coverage}` owned by the font (free in
   `UnloadFont`/shutdown). `ImageTextEx` renders glyphs at `font.baseSize` from those images
   with `ImageDrawImagePro` + tint, advances with `MeasureTextEx` rules, then scales the whole
   text image (`ImageResizeNN` for default, `ImageResize` otherwise). `GenImageText` is a raw
   byte copy into GRAYSCALE — not text rendering.
2. **Font data/atlas/XNA/export:** `LoadFontData` (TTF via stb_truetype, FONT_DEFAULT/BITMAP
   threshold 80/SDF `stbtt_GetCodepointSDF(4,128,64)`, default 95 codepoints 32..126,
   found-only); `GenImageFontAtlas` pow2 atlas, packMethod 0/1 (stb_rect_pack), converts to
   GRAY_ALPHA + writes the 3×3 white block bottom-right; `LoadFontFromImage` scans the XNA key
   grid, converts to an A8 page (colours flattened), baseSize = glyph height; `ExportFontAsCode`
   writes uncompressed GRAYSCALE `FontAsCode exporter v1.0` text.
3. **Shapes texture:** default is a lazily created 1×1 white RGBA8 texture + rec `{0,0,1,1}`;
   `SetShapesTexture` resets on id 0/zero rec/stale handle; custom shapes route through the
   textured program (or MASK if the handle is a font page) with UVs mapping the rec over each
   primitive's bounding box; default keeps the solid fast path bit-exact.
4. **Images:** `LoadImageRaw` (7 8-bit formats, headerSize, size checks); `LoadImageAnim*`
   (`stbi_load_gif_from_memory` flattened frames, frames=1 otherwise); filters mirror raylib
   (blur: premultiply + 3 box passes, clamp blurSize; kernel: square, edge repeat, clamp;
   dither: FS into R5G6B5/R5G5B5A1/R4G4B4A4, leave image unchanged for unsupported combos);
   `ExportImageAsCode` via `SaveFileText`.
5. **Cubemap:** resolve layout (include panorama on 2:1), build vertical 6-face RGBA8 stack,
   require square POT face for GXM, build each face swizzled (1 mip) with a 2 KiB-aligned face
   stride when ≥16 px (OpenSK reference), `sceGxmTextureInitCube`, register in the texture pool;
   unload via `UnloadTexture`; guard `DrawTexture*`/`LoadImageFromTexture` against cube handles.

**Verify** — host `test_2d_gaps` + full ctest (27/27); `tools/gen_compat_ledger.py --check`
(422/208, 2D drawing/textures/text fonts 100%); hardware example `examples/raylib_2d_gaps`
(`VITD00001`, 25/25 PASS, checker probes outside the (5..88,5..24) FPS plugin region, 960×544
screenshot, exports under `ux0:data/VITD00001/`, clean shutdown).

**Pitfalls** — `GenImageText` trap; GRAY_ALPHA + 3×3 white corner; GXM cube POT + 2 KiB face
alignment (packed faces sample wrong face); `LoadFontFromImage` A8 flattening; stb_truetype
bitmap memory freed with `free`; probe/readback must avoid the console FPS overlay.
