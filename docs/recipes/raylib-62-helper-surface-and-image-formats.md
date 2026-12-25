# Recipe: raylib 6.2 2D helper surface and image pixel formats

**When** completing raylib compatibility beyond the core 2D path, or adding CPU image
operations and PNG export.

**Steps**

1. Audit before coding: parse the raylib tag header (`tools/audit_raylib.py <raylib.h>`)
   and your own header; never trust a hand-written list (the draft S10 list had two
   non-existent functions `ColorReplace`/`ColorFromInt`, a wrong `DrawRectangleRoundedLines`
   signature, and missed `GetCollisionRec`, `GetSplinePoint*`, `GetCameraMatrix2D`,
   `GetColor`, random/`Mem*`, codepoint/glyph helpers, `ImageDrawImage*`, `GenImage*`,
   `UpdateTexture*`, `ExportImage*`, window/monitor and file/path helpers — LL-049).
2. Port 6.2 reference formulas, not approximations:
   - collision (`src/core/v2d_collision.c`): point-rect includes left/top and excludes
     right/bottom (`>=`/`<`), `CheckCollisionRecs` strict (`>`/`<`, touching = false),
     circles `<=`, circle-rect corner branch, point-line `fabs(cross) < threshold *
     max(|dx|,|dy|)` inclusive projection, circle-line degenerate p1==p2 point-circle.
   - shapes (`v2d_shapes_ext.c`): 24 spline divisions, B-Spline/Catmull-Rom/Bezier
     formulas, `GetSplinePoint*`, rounded-rect radius clamp `max(roundness,1)` and
     `min(w,h)*roundness/2`; build fills from rects + corner fans and outlines from
     `DrawLineEx`/band quads; no new GXM programs.
   - colour/random/memory (`v2d_color_ext.c`, `v2d_mem.c`): `ColorToInt`/`GetColor`
     0xRRGGBBAA, integer `ColorTint`, `ColorAlphaBlend` formula; xorshift PRNG with
     deterministic `SetRandomSeed` (sequence is ours), `GetRandomValue` inclusive,
     unique `LoadRandomSequence`; `MemAlloc` is calloc-like, `MemRealloc`/`MemFree`.
3. Image pixel-format table (`v2d_image_ops.c`): implement
   `GetPixelColor`/`SetPixelColor`/`GetPixelDataSize` for the 7 8-bit uncompressed
   formats (GRAYSCALE, GRAY_ALPHA, R5G6B5, R8G8B8, R5G5B5A1, R4G4B4A4, R8G8B8A8);
   every image op goes through per-pixel Get/Set so it stays format-generic.
   `ImageFormat` converts among those, warns and leaves the image unchanged for
   16/32-bit/compressed targets. `ImageFromChannel` → GRAYSCALE;
   `ImageColorGrayscale` → `ImageFormat(GRAYSCALE)`.
4. Mipmaps: v2d builds mips at texture upload, so `ImageMipmaps`/`GenTextureMipmaps`
   are logged no-ops (`Image.mipmaps` stays 1). `LoadImageFromTexture` reverses the POT
   swizzle (`v2d_tex_swizzle_index`) and un-premultiplies alpha; `UpdateTexture`
   rebuilds the upload chain and calls `v2d__gpu_pool_sync`; `UpdateTextureRec` is a
   read-modify-write via those.
5. PNG export: vendor `stb_image_write.h` (pin commit, add NOTICE/README); use
   `stbi_write_png_to_func` with a growing memory buffer for `ExportImageToMemory`
   (check extension with `GetFileExtension`, not the whole path) and `SaveFileData` for
   `ExportImage`. Only PNG is supported; other types warn and fail.
6. Verification: host tests for each group (`test_collision`, `test_helpers`,
   `test_image_ops`), including format round-trips, PNG export→`LoadImageFromMemory`
   round-trip, and `tools/check_api_docs.py` for API-reference completeness.

**Verify** — `ctest --preset host` (25/25), `python3 tools/check_api_docs.py` (431
functions documented), `python3 tools/audit_raylib.py` (619/408/384/24/235).

**Pitfalls** — do not add `ColorReplace`/`ColorFromInt` (not in 6.2); `ImageFormat`
must reject 16/32-bit formats rather than silently corrupting; `ExportImage` gets a
path while `ExportImageToMemory` gets a file type (`".png"`); `ImageFromChannel`
returns GRAYSCALE, which `IsImageValid` (RGBA8-only) deliberately rejects — check
`data`/`format` instead; `TextSplit`/`Text*` static buffers are 1024 bytes / 128 splits
(LL-051).
