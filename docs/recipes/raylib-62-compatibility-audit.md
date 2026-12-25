# Recipe: raylib 6.2 compatibility audit

**When** the library claims "raylib-compatible" and upstream may have moved on, or before
a feature sprint that implements raylib semantics (text, input, audio).

**Prerequisites** — curl, python3; a local checkout of v2d (`include/raylib.h`, `src/`).

**Steps**

1. Find the latest release:
   `curl -s https://api.github.com/repos/raysan5/raylib/releases?per_page=5 | python3 -c "import sys,json; print([(r['tag_name'], r['published_at']) for r in json.load(sys.stdin)])"`.
2. Fetch the tag's sources into `/tmp` (`raylib.h`, `rtext.c`, `rshapes.c`, `rtextures.c`,
   `rcore.c`, `raymath.h`).
3. Compare types programmatically, not by eye: strip comments, parse every `typedef enum`
   (names + values), colour macros, struct field lists and function signatures from
   `include/raylib.h` and the upstream `raylib.h`; report any diff. Run this after every
   header edit. Baseline 2026-12-25: raylib 6.2, all 7 enums, 26 colours, struct fields
   and 99 shared signatures equal; extras kept as a 5.5 superset (`Vector2*`, `Clamp`,
   `Lerp`, `GetTextureWidth/Height`).
4. Diff 5.5→6.2 function bodies for the functions v2d implements (normalise comments and
   whitespace, rename only parameter differences) and read the changed bodies. Do not
   assume unchanged: the 5.5→6.2 pass found negative `thick` outline semantics, filled
   fallbacks (`DrawTriangleLinesEx`, `DrawRingLinesEx`, `DrawEllipseLinesEx`,
   `DrawCircleSectorLinesEx`), `ColorFromHSV` truncation, `SetConfigFlags` OR+warn, the
   `GetFPS` rolling-average algorithm, `GetCameraMatrix2D` raw zoom, `LoadFontData`
   found-only glyphs, `LoadRenderTextureEx`, and `raymath.h` moves.
5. Implement the deltas in our own code (keep raylib zlib code out of the tree unless
   the licence notice is added) and add one host assertion per delta.
6. Verify: `ctest --preset host`, `cmake --build --preset vita`,
   `scripts/check_no_gl.sh`, then re-run an example that exercises shapes/blend on
   hardware and confirm the existing pixel probes are unchanged.

**Verify** — `ctest --preset host --output-on-failure` green, check_no_gl OK, hardware
probes equal to the last sprint's evidence.

**Pitfalls**

- A release tag may not be the newest branch; check `/releases` and `/tags` (6.2 vs
  master).
- raylib supports `thick < 0` in several `*LinesEx` shapes (outline grows outward) and
  fills the shape when `thick` covers it; early-returning on `thick <= 0` is a silent
  incompatibility.
- `ColorFromHSV` truncates, never rounds; black `ColorToHSV` hue is 0 (the `max == 0`
  branch is unreachable for valid colours).
- GXM texture format suffix order is A,B,G,R: `A8 = SCE_GXM_TEXTURE_FORMAT_U8_R000`,
  `R8 = U8_000R`, and `U8_R111` samples `(1,1,1,coverage)` (byte in alpha) — relevant to
  the S06 glyph atlas (needed for mask sampling); `U8_000R` is R8, not A8.
- Do not claim "fully compatible": record what is a superset, what is a documented subset
  limitation (image formats, mip defaults, texture format conversion), and what is not
  implemented yet.
