# Sprint 03 — Shapes and camera

> Status: ready (reviewed 2026-12-25) · Depends on: S02 · Deliverable: raylib 2D shape
> functions, stencil scissor clipping, Camera2D, colour/math helpers and three examples

## Goal

Implement the raylib 2D drawing primitives on the solid program (vertex colours give
gradients for free), add pixel-exact scissor clipping via the stencil buffer, and 2D
camera transforms. Shapes rasterize to triangles/quads through the existing batcher;
host tests inspect recorded vertices/commands; hardware examples verify pixels.

## Scope / non-goals

In scope: listed raylib shape functions, scissor, Camera2D + two conversion functions,
colour/math helpers, three examples. Not in scope: textures (S04), text/`DrawFPS` (S06),
rounded rectangles, splines/bezier/dashed lines, collision helpers, `Matrix`/
`GetCameraMatrix2D`, shapes-texture paths.

## Starting state from S02 (verify/extend, do not duplicate)

- `src/core/v2d_batch.c`: 12-byte vertices, 16,000-quad runs, 32-byte `V2dDrawCmd`
  (`RUN`/`CLEAR`), `v2d_batch_add_quad` (TL,TR,BL,BR), `v2d_batch_clear`, merge/flush/error.
- `src/gfx/vita/`: program cache (`clear`, `solid` none/normal), state cache (program,
  stream, viewport, scissor bookkeeping, texture), submit (clear + solid runs).
- Platform: frame rings, static quad IB (16,000 quads), clear geometry (4 KiB, offsets
  0..69 used), `v2d_draw_quad`/`v2d_flush`, stats, mock test (11 host tests).
- **Known S02 gap:** submit relies on default cull/depth/stencil state; no explicit
  scene-state setup and no stencil/cull/depth calls in the state cache yet.

## Tasks

| Id | Task | Acceptance | Status |
|---|---|---|---|
| S03-T1 | Public types + math/colour core: add `Vector2`, `Vector3` (for `ColorToHSV`), `Rectangle`, `Camera2D`, `PI`/`DEG2RAD`/`RAD2DEG` and declarations to `include/raylib.h`; portable `src/core/v2d_math.c` (`Clamp`, `Lerp`, `Vector2Add`, `AddValue`, `Subtract`, `SubtractValue`, `Length`, `LengthSqr`, `DotProduct`, `Distance`, `DistanceSqr`, `Scale`, `Multiply`, `Negate`, `Divide`, `Normalize`, `Rotate`, `Lerp`, `Min`, `Max`, `Invert`, `MoveTowards`) and `src/core/v2d_color.c` (`Fade`, `ColorAlpha`, `ColorBrightness`, `ColorFromHSV`, `ColorToHSV`) matching raylib semantics; `DrawFPS` deferred to S06 (needs text) | host `test_math_color`: reference values for vectors, rotation/normalize, HSV round-trip, Fade/Alpha/Brightness, Clamp/Lerp | planned |
| S03-T2 | Batch extensions: `V2dBatchVert { float x,y,u,v; uint32_t rgba; }`; `v2d_batch_add_triangle(b, v[3])` (4th vertex duplicates v[2], static quad IB's second triangle is degenerate) and `v2d_batch_add_quad(b, v[4])` (order TL,TR,BL,BR) applying the active CPU camera transform (`V2dCamera {offset,target,rotation_deg,zoom,active}` in batch; identity by default) before packing; existing `v2d_batch_add_quad(x,y,w,h,rgba)` keeps behaviour; portable active-batch hook (`src/core/v2d_draw.c/h`: `v2d__draw_set_batch`, `v2d__draw_batch`; platform sets at `BeginDrawing`, clears at `EndDrawing`); move `v2d_draw_quad` into shapes/core using the active batch (so it respects camera) | host tests: triangle=4 verts/1 quad slot with degenerate 4th vertex, quad vertex/colour packing, camera transform at record time (identity/zoom/rotation/offset/target), commands/counts, no active batch is a safe no-op | planned |
| S03-T3 | Scissor via stencil (GXM has no pixel-exact scissor; region clip is tile-granular): extend `V2dDrawCmd` union to hold `clear_color[4]` or `scissor[4]` (still 32 B), add `V2D_CMD_SCISSOR_SET`/`SCISSOR_OFF`; batch scissor state clamps to screen (top-left y-down), suppresses repeated identical `BeginScissorMode`, flushes the open run then appends the command; `BeginScissorMode` = absolute replace, `EndScissorMode` disables (raylib semantics, no stack); submit handles scissor: scene state sets stencil ref 1; `SCISSOR_SET`: stencil `NEVER`/`ZERO` fail op, draw full-screen transparent solid quad, stencil `NEVER`/`REPLACE`, draw rect transparent quad, then `EQUAL`/`KEEP`; `SCISSOR_OFF`: `ALWAYS`/`KEEP`; helper quads packed into `clear_geom+128` scratch (2×4 verts, colour 0, uScreen uniform, static IB 6 indices each); clear/solid draws respect the active stencil; stats count helper draws | host mock: scissor sequence state calls/draws in order, identical rect suppressed, OFF restores ALWAYS; mock supports stencil/cull/depth functions; hardware scissor example probes | planned |
| S03-T4 | Camera2D: `BeginMode2D(Camera2D)`/`EndMode2D()` set/clear the batch camera (single level, End resets identity); `GetWorldToScreen2D`/`GetScreenToWorld2D`; pixel mapping: `screen = offset + rotate((world - target) * zoom, rotation)` (degrees → radians), zoom ≤ 0 treated as 1.0; `GetCameraMatrix2D`/`Matrix` out of scope, no pixel-snapping flag (not raylib) | host tests compare transform and inverse: identity, offset/target, zoom 2, rotation 90°, round-trip; batch records transformed vertices at BeginMode2D | planned |
| S03-T5 | Shapes (`src/core/v2d_shapes.c`, public raylib signatures) over the active batch: Pixel (`DrawPixel`, `DrawPixelV`); Lines (`DrawLine`, `DrawLineV`, `DrawLineEx`, `DrawLineStrip`) as 1px/thick quads; Rect (`DrawRectangle`, `V`, `Rec`, `Pro`, `GradientV`, `GradientH`, `GradientEx` order col1 TL/col2 BL/col3 BR/col4 TR, `Lines`, `LinesEx`); Triangles (`DrawTriangle`, `DrawTriangleGradient`, `DrawTriangleLines`, `DrawTriangleLinesEx`, `DrawTriangleFan`, `DrawTriangleStrip`); Polys (`DrawPoly`, `DrawPolyLines`, `DrawPolyLinesEx`); Circle (`DrawCircle`, `V`, `Gradient`, `Sector`, `SectorLines`, `SectorLinesEx`, `Lines`, `LinesV`, `LinesEx`); Ellipse (`DrawEllipse`, `V`, `Lines`, `LinesV`, `LinesEx`); Ring (`DrawRing`, `DrawRingLines`, `DrawRingLinesEx`); raylib tessellation defaults (circle/ellipse 36 segments, sector/ring min-segment rule, angles in degrees, `sides<3` → 3, radius/thick ≤ 0 guards) | host `test_shapes`: vertex/command counts, bounds and vertex order per primitive, gradients per-vertex colours, camera-transformed bounds, scissor command ordering | planned |
| S03-T6 | Examples + probes: extend `v2d__gxm_shutdown` framebuffer check to log `pixel0`, `probe_100_100`, `center`, `probe_700_400` (keep old labels); `examples/shapes_basic_shapes` (adapted raylib example: no `DrawText`, no input; animated `DrawPoly` rotation; uses circles/ellipses/rects/triangles/poly/lines/gradients); `examples/shapes_camera_2d` (adapted: no input/mouse/text/GetRandomValue; camera target/offset/zoom/rotation animated; player centered at `camera.target`, 200×200 red → `center` probe red); `examples/hello_scissor`: clear black, red full-screen rect, `BeginScissorMode(200,100,300,200)`, blue full-screen rect, `EndScissorMode`; 600 frames each; shared title id `VITD00001` | examples build/run; `hello_scissor` probes: `pixel0=0xFF0000FF` (red), `probe_100_100=0xFF0000FF` (red, outside), `center=0xFFFF0000` (blue, inside), `probe_700_400=0xFF0000FF`; `shapes_camera_2d` `center=0xFF0000FF`; no draw errors | planned |
| S03-T7 | Hardware evidence: run all three examples (upload eboot with `--vpk`, wait ~13 s), record probes/stats/60 fps, no core dump; regressions `hello_pipeline`/`hello_clear`; update lessons/recipes/skill | note added to this file | planned |

## Exit criteria

- [ ] All listed shape functions exist with raylib signatures; `test_shapes`,
      `test_math_color`, `test_gxm_mock` and batcher tests green.
- [ ] Scissor stencil state/command sequence validated by mock and by `hello_scissor`
      pixels; repeated identical scissor is suppressed.
- [ ] Camera transform tests green; camera example centre pixel red.
- [ ] Scene state (cull none, depth off, stencil setup) is explicitly set at BeginDrawing.
- [ ] `check_no_gl.sh` and `check_vpk.py` pass; examples run at 60 fps; lessons/recipes updated.

## Review findings applied (2026-12-25)

1. **Scissor is not a GXM rect.** `sceGxmSetRegionClip` clips tiles (32×32), not arbitrary
   pixels; vita2d uses the stencil buffer. S03 now specifies a stencil pass (two
   transparent solid quads: clear stencil full screen, set scissor rect, draw with
   `EQUAL`; OFF restores `ALWAYS`) plus `SCISSOR_SET`/`SCISSOR_OFF` commands in order.
2. **Shapes need more than the S02 batcher.** The batcher only emitted axis-aligned quads
   and had no camera/scissor/active handle. S03 adds `V2dBatchVert`, triangle-as-
   degenerate-quad (uses the existing static IB), CPU camera transform, scissor commands
   and a portable active-batch hook; shapes live in `src/core/v2d_shapes.c` so host tests
   exercise the public functions.
3. **Missing public types/helpers** (`Vector2`, `Vector3`, `Rectangle`, `Camera2D`, math
   and colour helpers) were not listed; added with an exact function list and host tests.
   `DrawFPS` needs text and moves to S06.
4. **Camera task was ambiguous** ("integer pixel snapping option" is not raylib). Pinned
   the exact transform formula, zoom ≤ 0 fallback, single-level Begin/EndMode2D, and
   excluded `Matrix`/`GetCameraMatrix2D`.
5. **"DrawTriangle*" and friends were too broad.** Pinned the exact S03 function list and
   explicitly excluded rounded rectangles, splines, bezier/dashed lines and collision
   helpers.
6. **Raylib examples cannot be copied verbatim** (they use `DrawText`, input/mouse,
   `GetRandomValue`, `GetRenderWidth`). The two examples are adapted to S03 API only.
7. **S02 left scene state implicit** (cull/depth/stencil defaults). S03 adds explicit
   scene state through the state cache at `BeginDrawing` (viewport, cull NONE, two-sided
   off, depth write off, depth func ALWAYS, stencil ALWAYS/keep, stencil ref 1), and the
   mock validates the new calls.
8. **Hardware verification needed scissor/camera probes:** shutdown logs four pixel
   probes; `hello_scissor` and `shapes_camera_2d` have expected colours; scissor draw
   order/state is checked by the mock.

## Notes
