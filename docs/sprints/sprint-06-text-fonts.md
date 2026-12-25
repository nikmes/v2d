# Sprint 06 — Text and fonts

> Status: ready (reviewed 2026-12-25) · Depends on: S04, S05 · Deliverable: TrueType
> font loading, A8 glyph atlases, raylib `DrawText`/`DrawTextEx`/`MeasureText*`/
> `DrawFPS`, embedded default font

## Goal

Make text a first-class batched primitive: load TrueType fonts into A8 atlas pages,
draw UTF-8 strings with raylib's `DrawText`/`DrawTextEx` and measure them with the same
metrics, with a small embedded default font so `DrawText` works without files.

## Baseline and pinned raylib semantics

**Baseline: raylib 6.2** (latest release, 2026-10-15; verified against `src/raylib.h`,
`src/rtext.c`, `src/rcore.c` on 2026-12-25). For the subset v2d implements, 6.2's
structs (`Image`, `Texture`, `RenderTexture`, `GlyphInfo`, `Font`, `NPatchInfo`) and
2D/text functions are identical to 5.5; differences are noted in Review finding 1.
Behaviour pinned from the 6.2 sources (not approximated):

- Structs: `GlyphInfo { int value; int offsetX; int offsetY; int advanceX; Image image; }`;
  `Font { int baseSize; int glyphCount; int glyphPadding; Texture2D texture;
  Rectangle *recs; GlyphInfo *glyphs; }`.
- `LoadFont(file)` → `LoadFontEx(file, 32, NULL, 95)` for `.ttf`/`.otf`
  (`FONT_TTF_DEFAULT_SIZE 32`, `FONT_TTF_DEFAULT_NUMCHARS 95`,
  `FONT_TTF_DEFAULT_CHARS_PADDING 4`); on GPU-ready, sets the atlas texture to
  `TEXTURE_FILTER_POINT`. `LoadFontEx` reads the file, calls
  `LoadFontFromMemory(ext, data, size, fontSize, codepoints, count)`, frees the file data.
- `LoadFontFromMemory`: `baseSize = fontSize`; `glyphPadding = 4`; glyphs come from
  `LoadFontData` over the requested codepoint list (default 95 codepoints starting at 32);
  **6.2 stores only codepoints present in the font** (`stbtt_FindGlyphIndex > 0`), so
  `font.glyphCount` = number of found glyphs (6.5 stored one entry per requested codepoint).
  Load failure/no glyphs → warning and `GetFontDefault()`.
- Per-glyph rasterization (`LoadFontData`, `FONT_DEFAULT`):
  `scale = stbtt_ScaleForPixelHeight(&info, fontSize)`; `stbtt_GetFontVMetrics` for
  `ascent`; `stbtt_GetCodepointBitmap(&info, scale, scale, ch, &w, &h, &ox, &oy)`;
  `advanceX = (int)(advance * scale)` (truncated); `offsetY = oy + (int)(ascent * scale)`.
  Space (32) gets an empty image of width `advanceX`, height `fontSize` (advance only).
  Glyph coverage is 8-bit antialiased.
- Atlas: glyphs packed with `glyphPadding` on all sides; `recs[i]` is the **inner**
  glyph rectangle in the atlas page; `DrawTextCodepoint` expands by padding on both
  src and dst (`src = rec - padding`, `dst = pos + offset*scale - padding*scale`,
  `dst size = (rec.w + 2*padding)*scale`).
- `GetGlyphIndex(font, cp)`: linear scan of `font.glyphs`; if not found falls back to
  the index of `'?'` (63), or index 0 if no `'?'`; fallback is index 0 when the first
  glyph value differs.
- `DrawText(text, x, y, fontSize, color)`: requires `GetFontDefault().texture.id != 0`;
  clamps `fontSize` to at least 10; `spacing = fontSize / 10`; calls
  `DrawTextEx(GetFontDefault(), text, (x, y), fontSize, spacing, color)`.
- `DrawTextEx(font, text, position, fontSize, spacing, tint)`: `font.texture.id == 0`
  → fall back to `GetFontDefault()`; `scale = fontSize / font.baseSize`; per UTF-8
  codepoint: `\n` → `textOffsetY += fontSize + textLineSpacing`, `textOffsetX = 0`;
  otherwise draw the glyph unless codepoint is `' '` or `'\t'`, and advance by
  `glyphs[index].advanceX == 0 ? recs[index].width*scale + spacing :
  glyphs[index].advanceX*scale + spacing` (spacing is **not** scaled). Glyph quads
  are drawn in codepoint order through the batcher (`mask` program, active blend).
- `MeasureTextEx(font, text, fontSize, spacing)`: `{0,0}` if `texture.id == 0`, text
  NULL/empty; `textHeight = fontSize`; `scale = fontSize / baseSize`; per codepoint
  (newlines split lines): line width += `advanceX > 0 ? advanceX :
  recs.width + offsetX`; on `\n` record max width, reset and `textHeight +=
  fontSize + textLineSpacing`; result `x = maxWidth*scale + (maxLineChars-1)*spacing`
  (codepoints per longest line), `y = textHeight`.
- `MeasureText(text, fontSize)`: default font, clamps size ≥ 10, spacing = size/10,
  returns `(int)MeasureTextEx(...).x`.
- `textLineSpacing` default **2**; `SetTextLineSpacing(int)` sets it globally.
- `DrawFPS(x, y)`: colour LIME, ORANGE when `15 <= fps < 30`, RED when `fps < 15`;
  draws `TextFormat("%2i FPS", GetFPS())` at default font size **20** via `DrawText`.
- UTF-8 (`GetCodepointNext`): 1/2/3/4-byte sequences with continuation-byte checks;
  invalid lead/continuation bytes return `'?'` with size 1; codepoints > U+10FFFF are
  not produced by this decoder.

## Scope / non-goals

In scope: `GlyphInfo`/`Font` struct compatibility; `GetFontDefault`, `LoadFont`,
`LoadFontEx`, `LoadFontFromMemory`, `UnloadFont`, `IsFontValid`, `DrawText`,
`DrawTextEx`, `DrawTextCodepoint`, `MeasureText`, `MeasureTextEx`, `DrawFPS`,
`SetTextLineSpacing`, `TextFormat`; vendored stb_truetype; A8 atlas pages; `mask`
fragment program; UTF-8 decoding; embedded default TTF with licence notice.

Not in scope: SDF fonts, shaping/kerning/ligatures/RTL (documented unsupported),
`LoadFontFromImage`, `LoadFontData`/`UnloadFontData` public API, `ImageDrawText*`,
BDF/FNT, `DrawTextPro`/`DrawTextCodepoints`/`ExportFontAsCode`, per-codepoint lazy
rasterization (see Review finding 3), mipmaps for atlases, swizzled 8bpp layout.

## Starting state from S05 (verify/extend, do not duplicate)

- `include/raylib.h`: no `Font`/`GlyphInfo`/text API; has `LoadFileData`/`UnloadFileData`,
  `TraceLog`, `Texture2D`, `DrawTexturePro`, blend modes, RTs.
- `src/core/`: `v2d_batch` (32 B `V2dDrawCmd`, run key `(program, blend, texture)`,
  `V2D_PROG_{SOLID=0,CLEAR=1,RGBA=2,COUNT=3}`, `V2dBlendMode` 6 modes),
  `v2d_draw` (active batch/blend, `v2d__draw_blend`), `v2d_texload` (`V2dTexFormat`
  `{RGBA8, A8}`, size/offset/chain hooks; **no `v2d_tex_build_a8` yet**; A8 layout
  unverified), `v2d_pool` (CDRAM 32 MiB + MAIN 8 MiB).
- `src/gfx/vita/`: 13 fragment programs (clear 1 + solid 6 + rgba 6), 2 vertex programs;
  `v2d_gfx_texture` registry (512 entries, generation handles, external non-owned
  entries with `v2d__gfx_texture_create_external`, `v2d__gfx_texture_release_external`,
  `v2d__gfx_texture_retire`, stats); format `1` maps to `SCE_GXM_TEXTURE_FORMAT_U8_000R`
  placeholder (that is legacy **R8**, not A8 — see Review finding 4);
  `v2d_gfx_state`/`submit`/`scene`/`rt`; mock with 16-byte `SceGxmTexture`, texture
  init/filter/wrap/mip, sampler param, blend-info recording, RT/scene functions.
- `shaders/`: `quad_v`, `solid_f`, `clear_v`, `clear_f`, `rgba_f` (5 blobs, embedded
  via `tools/embed_shaders.py`); patcher buffer 128 KiB; 17/17 host tests pass.
- Examples: 12 examples at 60 fps, probe evidence in S04/S05 notes.
- `third_party/stb/`: only `stb_image.h` (v2.34, pinned commit
  `21866938dc8288aec83f31bb02e655a0d3847cd7`); no `stb_truetype.h`, no `NOTICE` yet.

## Tasks

| Id | Task | Acceptance | Status |
|---|---|---|---|
| S06-T0 | **A8 atlas + mask spike (hardware, before the API):** create a small POT linear A8 texture (e.g. 256×256, 64 KiB) using the legacy A8 format `SCE_GXM_TEXTURE_FORMAT_U8_R000` (byte in alpha; confirmed from `gxm.h` aliases: `A8 = U8_R000`, `R8 = U8_000R`) and `U8_R111` (sampled RGB=1, A=coverage), linear layout, no mips; upload an asymmetric coverage pattern (distinct blocks: 0, 64, 128, 255, plus a top-left L-shape) and draw it full-screen with the new `mask_f` shader (`half4(vColor.rgb*t.a, vColor.a*t.a)`) under `BLEND_ALPHA`; probe expected pixels for both formats at 4+ positions (orientation, coverage → premultiplied tint, alpha-tint 128 case); confirm `U8_R111` samples as (1,1,1,coverage) and `U8_R000` as (0,0,0,coverage), POINT vs LINEAR filter on a 1:1 draw, and `sceGxmTextureValidate` acceptance; log probe words and chosen format/layout | hardware probes match expected premultiplied words for the chosen format; log records format, layout, filter, probe words; decision written into review notes; no full text API yet | planned |
| S06-T1 | **Vendor stb_truetype + portable font core:** add `third_party/stb/stb_truetype.h` (same pinned stb commit as stb_image, licence kept, README updated, `STB_TRUETYPE_IMPLEMENTATION` in one TU); `third_party/NOTICE` (stb + DejaVu licence/provenance); `src/core/v2d_font.c/.h`: parse TTF from memory (`stbtt_InitFont`), resolve codepoint list → glyph table (6.2 semantics: only `stbtt_FindGlyphIndex > 0` glyphs stored, `glyphCount = found`; default list 32..126 when `codepoints == NULL`/count 0); rasterize each glyph once at `baseSize` with the raylib formulas (scale, advance truncation, `offsetY += (int)(ascent*scale)`, space = empty image with advance); `'?'` fallback index lookup; UTF-8 decoder matching `GetCodepointNext` (invalid byte → `'?'`, size 1); shelf atlas packer over 1024×1024 A8 pages with `padding = 4` cells (rec = inner glyph rect; padding rows/cols zero), page count computed from glyph set at load, cap 8 pages (log + skip overflow); texture-provider callback (`create_page(data,w,h)` / `destroy_page`) so host tests use a fake provider; no allocation outside load/unload | `tests/test_font.c`: metrics (advance/offset/size/ascent) equal a direct stb_truetype reference for known glyphs; 6.2 found-only glyph count; space handling; `'?'` fallback; UTF-8 valid/invalid/2–4 byte cases; atlas pages have no overlapping padded cells and stay in bounds; padding cells are zero; a glyph set large enough to overflow 1024² allocates page 2; cap/overflow logs; deterministic layout for a fixed input | planned |
| S06-T2 | **A8 texture path + `mask` fragment program + mock:** implement `v2d_tex_build_a8` (linear POT row-major copy, row stride = width since 1024 POT; validate size = w*h) and A8 layout tests; map `V2D_TEX_A8` → `SCE_GXM_TEXTURE_FORMAT_U8_111R`-or-`U8_R111` per T0 (fix the placeholder: legacy A8 is `U8_R000`, legacy R8 is `U8_000R`); `v2d__gfx_texture_create` for A8 accepts filter/wrap (atlas pages: POINT, CLAMP) and 1 mip; add `shaders/mask_f.cg` (`uniform sampler2D uTex : TEXUNIT0`; returns `half4(vColor.rgb * t.a, vColor.a * t.a)`), add `V2D_PROG_MASK = 3` (`V2D_PROG_COUNT = 4`), create `mask` × 6 blends like solid/rgba (total fragment programs 19: clear 1 + solid 6 + rgba 6 + mask 6; vertex programs 2); validate sampler resource index 0; raise patcher buffer 128 → 256 KiB and log the allocation; extend mock (`U8_R000`/`U8_R111` constants, mask FP blend-info recording, `uTex` sampler param, expected FP count 19) | `test_gxm_mock`: 19 fragment programs with correct blend info (mask × 6 matches the D-029 mapping), mask sampler param validation, A8 texture descriptor format/filter/wrap/mips, external A8 create/retire; `test_texture`: `v2d_tex_build_a8` copies rows, rejects size mismatch, `v2d_tex_level_size/chain_size` for A8 linear; Vita build + `check_no_gl.sh` pass | planned |
| S06-T3 | **Font registry, load/unload, embedded default font:** vendor `third_party/fonts/DejaVuSans-subset.ttf` (DejaVu Sans subset: ASCII 0x20–0x7E, Latin-1 0xA0–0xFF, U+2588, U+2192, U+2665, U+2022, U+2605, U+2713 — all 197 codepoints verified present; subset 26,892 bytes, 229 glyphs via fontTools 4.46.0) with `third_party/fonts/LICENSE` (Bitstream Vera licence + DejaVu provenance), `PROVENANCE.md` (source file sha256, tool version, codepoint list) and committed `tools/subset_font.py` reproducing the subset; public `Font`/`GlyphInfo` in `include/raylib.h` and `GetFontDefault`, `LoadFont`, `LoadFontEx`, `LoadFontFromMemory`, `UnloadFont`, `IsFontValid`, `TextFormat`; `src/platform/vita/v2d_vita_text.c`: font registry keyed by the page-0 texture handle (generation handle; internal entry holds glyph table, page handles, `V2dFontTex` provider); `LoadFontEx` allocates recs/glyphs arrays (`glyphCount` entries, `IS_FONT_VALID`-compatible; `glyphs[i].image` zeroed — images are not kept in RAM, documented), creates pages via the CDRAM pool + texture registry (A8, POINT, CLAMP, 1 mip); `font.texture` = page 0; glyphs on pages > 0 are addressed internally by page index (`recs`/`glyphs` expose page-0 coordinates; multi-page glyph `recs` are zero, documented); missing file/invalid TTF → warning + `GetFontDefault()`; `UnloadFont` kills the handle immediately, retires atlas pages through the existing fence-deferred texture path (new font-defer queue if needed), frees recs/glyphs; `GetFontDefault` returns the embedded font (baseSize 10, padding 4, POINT, all 197 glyphs, 1024×1024 page), created once on first use after `InitWindow` (and at `InitWindow` to log at startup); `fonts:`/`text:` counters | host/mock: font registry create/resolve/unload/stale-handle; default font loads with no files and logs glyph/page counts; `IsFontValid`; LoadFont default parameters (32, 95, padding 4); LoadFontEx codepoint subset and found-only glyphCount; deferred page release; shutdown leaves `textures: live=0` | planned |
| S06-T4 | **Text drawing and measuring:** `src/core/v2d_text.c` (portable layout/draw over the batcher + font glyph table): `DrawText`, `DrawTextEx`, `DrawTextCodepoint`, `MeasureText`, `MeasureTextEx`, `SetTextLineSpacing`, `TextFormat`, `DrawFPS` with the exact 6.2 formulas pinned above; glyph quads reuse the sprite quad path with the `mask` program and the active blend (premultiplied vertex tint × coverage); each glyph records src/dst rects with `glyphPadding` expansion and samples the glyph's atlas page (batch key texture = page handle; draws consecutive same-page glyphs without splitting, page change splits the run); UTF-8 decode in the core; line breaks and line spacing; `DrawFPS` uses default font size 20 and `TextFormat("%2i FPS", GetFPS())` with LIME/ORANGE/RED; no allocation, no file I/O and no lock in draw/measure | `tests/test_text.c`: quad order, dst positions, src rects/UVs, tint for ASCII and UTF-8 strings; `MeasureTextEx` equals drawn extents for single/multi-line and spacing cases; `SetTextLineSpacing` affects both draw and measure; `DrawText` min-size 10 and spacing rule; default-font fallback when `texture.id == 0`; invalid UTF-8 → `'?'`; `DrawFPS` emits the formatted string; strided glyphs across two pages split runs and keep order; `TextFormat` basic formatting/truncation | planned |
| S06-T5 | **Lifetime, stats and soak:** shutdown log `text: fonts=%u glyphs=%u pages=%u bytes=%u` (live fonts, total glyphs, live atlas pages, atlas bytes) alongside `textures: live=...`; `v2d_font` stats accessor; verify `UnloadFont` while drawing (deferred page release, handle dead immediately, subsequent draws fall back/log); 60 s text-heavy soak example (`text_soak`, 3600 frames) using default font + one loaded font, drawing many strings per frame, logging `text:` counters every 600 frames and at shutdown; counters stable after warmup, no packet/heap growth (`textures: live=0`, `text: fonts=0 ... pages=0 bytes=0` after unload) | mock test: font unload retires pages via fence and frees recs/glyphs once; soak on hardware: log shows stable glyph/page/bytes and counts, clean shutdown; host test: no allocations in draw path (fake allocator counter) | planned |
| S06-T6 | **Examples and hardware evidence:** `examples/text_simple` (default font: `DrawText` sample lines, `DrawFPS(10,10)`, large U+2588 block tinted (255,0,0,255) over a known background + a second block tinted (255,255,255,128) over black, large "L" orientation markers — probe coordinates/expected words computed from the host reference test, not guessed); `examples/text_font_loading` (load `assets/DejaVuSans-subset.ttf` via `APP_FILES` at size 64 with `LoadFontEx` and via `LoadFont`; draw; log glyph/page counts and `IsFontValid`; unload both and log `textures: live=0`; `deploy.sh install` once); `examples/text_unicode` (UTF-8 Latin-1 + symbols → × ÷ ± ° © ½ ♥ █, newline + `SetTextLineSpacing`, `MeasureTextEx` logged and compared to drawn extents; probes on a block glyph tint); `examples/text_soak` (60 s, `--log-wait=70`); run S02–S05 regressions; record device/firmware/clocks/build id + probe words + `text:`/`textures:` lines | all examples build and pass `check_vpk.py`; probes match expected words on hardware; 60 fps; clean shutdown; regressions unchanged; evidence in sprint notes | planned |
| S06-T7 | **Docs close:** `docs/design.md` (5.4 mask program/19 FPs/patcher, 5.5 text pipeline, D-031..D-033), `docs/sprints/README.md`/`plan.md` status, `docs/lessons-learned.md` entries with evidence, `docs/recipes/` (A8 glyph atlases + mask shader; font loading/unload lifecycle; raylib text metrics/probe recipe), recipe index, `docs/skill/psvitadeveloper/SKILL.md` Sprint 06 section; commit | sprint note + lessons + recipes + skill updated; commit clean | planned |

## Exit criteria

- [ ] T0 spike proves A8 format (`U8_R111` vs `U8_R000`), linear layout upload,
      orientation and mask-shader sampling on hardware.
- [ ] `LoadFont`/`LoadFontEx`/`LoadFontFromMemory`/`GetFontDefault`/`UnloadFont`/
      `IsFontValid` and embedded default font work without external files; licence and
      provenance committed.
- [ ] Text draws through the batcher with the `mask` program, active blend and per-page
      texture keys; UTF-8, padding expansion, line breaks and spacing follow raylib 6.2.
- [ ] `MeasureText`/`MeasureTextEx` match drawn extents; `SetTextLineSpacing` affects
      both; `DrawFPS` matches 6.2 (`"%2i FPS"`, size 20, colour thresholds).
- [ ] No allocation/locks/file I/O in the draw or measure path (host allocator counter +
      code review).
- [ ] 60 s soak shows stable glyph/page/byte counters; unload retires atlas pages;
      shutdown logs `text: fonts=0 ... pages=0 bytes=0` and `textures: live=0`.
- [ ] Examples build and match hardware probes/fps; S02–S05 regressions green; host
      tests, `check_no_gl.sh` and `check_vpk.py` pass.
- [ ] Lessons learned, recipes and `psvitadeveloper` skill updated.

## Lessons and recipes

- LL-NNN entries (A8 format naming `U8_R000` vs `U8_000R` vs `U8_R111`; linear A8 atlas
  sampling/mask math; pre-rasterized glyph tables vs frame-path rule; default font
  subset/licence; raylib 6.2 text metrics/probes) in `docs/lessons-learned.md`.
- Recipes: `gxm-a8-glyph-atlases-and-mask-shader.md`, `vita-font-loading-and-ttf-subset.md`,
  `raylib-text-metrics-and-probes.md`; update `docs/recipes/README.md`.
- `docs/skill/psvitadeveloper/SKILL.md` Sprint 06 section.

## Review findings applied (2026-12-25)

1. **Baseline moved to raylib 6.2 (latest).** Verified on 2026-12-25: latest release is
   6.2 (2026-10-15; 6.0 2026-04-23; 5.5 2024-11-18). The 2D subset's structs and text
   functions are unchanged from 5.5 (same `DrawText`/`DrawTextEx`/`MeasureTextEx`/
   `DrawFPS`/`SetTextLineSpacing`, `textLineSpacing=2`, `LoadFont` defaults 32/95/4,
   `DrawFPS` = `"%2i FPS"` size 20 LIME/ORANGE/RED). 6.2 changes folded in:
   `LoadFontEx`/`LoadFontFromMemory`/`LoadFontData` take `const int *codepoints`;
   `LoadFontData` gained `int *glyphCount` and **stores only glyphs present in the
   font** (`glyphCount` = found glyphs; 5.5 stored one entry per requested codepoint);
   `Vector2*`/`Lerp`/`Clamp` moved to `raymath.h` (kept in `raylib.h` as a superset);
   `GetTextureWidth/Height` removed in 6.2 (kept as a superset). No S01–S05 code changes
   are required; the docs name 6.2 as the baseline.
2. **Font semantics pinned to base-size rasterization.** `LoadFontEx` rasterizes every
   listed glyph once at `fontSize` (`baseSize = fontSize`), `DrawTextEx`/`DrawText` scale
   quads by `fontSize/baseSize` — no re-rasterization per draw size. A different display
   size uses the same font; a different rasterization size is a different `LoadFontEx`
   call/font entry. The old "glyph cache keyed by (font, size, codepoint)" wording is
   removed.
3. **No lazy per-codepoint rasterization (fixes a hard-rule violation).** The original
   T2/T5 design rasterized glyphs on first draw, which would allocate (stb_truetype
   bitmap) and upload textures inside the frame loop — forbidden by AGENTS.md and
   D-014. Pinned: the glyph set is fixed at load time (raylib's own model); all glyphs
   are rasterized and packed into atlas pages outside the frame path, before
   `InitWindow`/`LoadFontEx` returns. Drawing/measuring only read the glyph table and
   record quads. Codepoints not in the font's list render as `'?'` (raylib
   `GetGlyphIndex` fallback). This also makes the multibyte/missing-glyph and cache
   "eviction" cases disappear: page count is computed at load; there is no eviction;
   overflow past the 8-page cap logs and drops glyphs (recs zeroed → draw nothing).
4. **A8 format naming was wrong in the placeholder.** In `gxm.h` the legacy aliases are
   `SCE_GXM_TEXTURE_FORMAT_A8 = SCE_GXM_TEXTURE_FORMAT_U8_R000` and
   `SCE_GXM_TEXTURE_FORMAT_R8 = SCE_GXM_TEXTURE_FORMAT_U8_000R` (suffix order is
   A,B,G,R). `U8_000R` puts the byte in red (R8), not alpha. `U8_R111` samples the byte
   in alpha with RGB = 1 (matches OpenSK's "1,1,1,R swizzle, U8 → alpha" note).
   Pinned: A8 atlas uses `U8_R111` (or `U8_R000` if the mask shader works identically)
   — decided by T0 on hardware; the placeholder mapping in `v2d_gfx_texture.c` is fixed.
5. **Atlas layout: linear POT, 1 mip.** The 8bpp swizzle layout is unverified and
   unnecessary for small glyph quads sampled ~1:1; use a plain linear 1024×1024 A8 page
   (row stride 1024, 1 MiB, 16 B aligned, from the CDRAM pool) with `U8_R111`, POINT,
   CLAMP. No mips (minification of text is unsupported; document). Swizzled 8bpp is a
   later optimisation if measurements justify it. `v2d_tex_build_a8` becomes a row copy.
6. **Mask program math and program count.** `mask_f` samples unit 0 and returns
   `half4(vColor.rgb * t.a, vColor.a * t.a)`; vertex tints are premultiplied (D-029), so
   coverage multiplies both colour and alpha. Create mask × 6 blends like solid/rgba:
   19 fragment programs (1 clear + 6 solid + 6 rgba + 6 mask), 2 vertex programs;
   patcher buffer raised 128 → 256 KiB with allocation logged; mock checks 19 FPs and
   the mask blend table. Glyph atlas textures default to POINT/CLAMP (raylib `LoadFont`
   sets POINT), unlike other textures (LINEAR/REPEAT).
7. **Default font decided.** Embedded DejaVu Sans subset (Bitstream Vera licence, DejaVu
   changes public domain — permissive, licence text + provenance committed):
   ASCII 0x20–0x7E + Latin-1 0xA0–0xFF + U+2588, U+2192, U+2665, U+2022, U+2605, U+2713
   = 197 codepoints (all present; measured subset 26,892 B, 229 glyphs with fontTools
   4.46.0); C1 controls 0x7F–0x9F are omitted (raylib's bitmap default covers 224
   U+0020–U+00FF glyphs; those render as `'?'` here — documented difference).
   `baseSize = 10`, `glyphPadding = 4`, POINT/CLAMP, glyphs pre-rasterized at init,
   one 1024×1024 A8 page (1 MiB). `DrawFPS` size-20 text scales ×2 from the 10 px base.
   `tools/subset_font.py` reproduces the file; `third_party/NOTICE` lists stb + DejaVu.
8. **Font representation and registry pinned.** raylib fields kept; `Font.texture` is
   the page-0 generation handle; `recs`/`glyphs` arrays are owned by the internal font
   entry and exposed by pointer (`glyphs[i].image` zeroed — RAM images not kept;
   documented deviation); internal side table maps page-0 handle → entry (glyph table,
   all page handles, provider state); `recs` reflect page-0 rects; multi-page glyphs
   are internal-only (documented). `IsFontValid` = baseSize>0, glyphCount>0, recs and
   glyphs non-NULL. `LoadFontEx` failure returns `GetFontDefault()` with a warning.
   `UnloadFont` kills the handle, defers page release through the texture fence path
   (new font-defer queue if the existing one cannot retire handles), frees arrays.
   Drawing with an invalid/stale font handle falls back to default (raylib checks
   `texture.id == 0`; our stale handle check logs once and uses default).
9. **`TextFormat` added to scope** (raylib helper, one static buffer, documented) because
   `DrawFPS` and examples use it; `DrawTextPro`/`DrawTextCodepoints`/`DrawFontFromImage`
   etc. stay out of scope.
10. **DrawFPS corrected.** 6.2 implementation is `"%2i FPS"` at size 20 with
    LIME/ORANGE/RED thresholds (`fps < 15` red, `15 <= fps < 30` orange), not
    `"FPS: %d"` at 10. Pinned in the review and sprint.
11. **Sprint structure fixed.** Added T0 (A8/mask hardware spike), T1/T2 (split portable
    font core from the GXM texture/mask path), T5 (stats/soak), T7 (docs/lessons/
    recipes/skill close; the original file had no close task). Dependencies updated to
    S04 and S05.
12. **Verification design.** Host tests `test_font`, `test_text`, extended
    `test_gxm_mock`/`test_texture`; examples `text_simple`, `text_font_loading`,
    `text_unicode`, `text_soak`; probe coordinates/expected words come from the host
    reference (stb_truetype + committed font) so they are not guessed; S02–S05
    regressions re-run; `deploy.sh install` once for `text_font_loading` assets.

## Notes
