# Recipe — Raylib-style 2D shapes and Camera2D on the v2d batcher

**When:** implementing raylib 2D primitives (pixels, lines, rects, triangles, polygons,
circles/ellipses/rings, gradients) and `BeginMode2D` without adding new shaders.

## Steps

1. **Active batch hook** (`src/core/v2d_draw.c`): `v2d__draw_set_batch(batch)` at
   `BeginDrawing`, `v2d__draw_set_batch(NULL)` at `EndDrawing`; `v2d__draw_batch()`
   returns it. Every shape calls `v2d_batch_set_state(b, V2D_PROG_SOLID,
   V2D_BLEND_NORMAL)` then `v2d_batch_add_quad_verts` / `v2d_batch_add_triangle_verts`.
   No active batch is a safe no-op.
2. **Vertices** (`V2dBatchVert { float x,y,u,v; uint32_t rgba; }`): pack colour as
   `(r<<24)|(g<<16)|(b<<8)|a`; the batcher premultiplies and applies the camera transform
   at record time. Quad order is TL,TR,BL,BR. A triangle duplicates the 3rd vertex as the
   4th (`v2d_batch_add_triangle_verts`), reusing the shared quad IB; the 4th triangle is
   degenerate.
3. **Camera2D** (`src/core/v2d_camera.c`): `BeginMode2D` stores
   `{offset, target, rotation_deg, zoom}` in the batch; `EndMode2D` clears it to identity
   (single level, raylib semantics). Transform:
   `screen = offset + rotate((world - target) * zoom, rotation)`, `zoom <= 0 → 1.0`,
   rotation in degrees → radians. `GetScreenToWorld2D` is the exact inverse;
   `GetWorldToScreen2D` applies the forward transform. The transform is applied for
   quads/triangles in `v2d_batch_add_quad_verts`; raw scissor helper quads bypass it.
4. **Shapes** (`src/core/v2d_shapes.c`): lines are 1 px/thick quads (`DrawLineEx`
   computes perpendicular half-width from `thick/2`); rectangles; `DrawRectanglePro`
   rotates corners around `origin`; gradients assign per-vertex colours (raylib order:
   GradientEx col1 TL, col2 BL, col3 BR, col4 TR); circles/ellipses/rings tessellate
   with raylib's segment rule (min segments from angle span; smoothing rule
   `acos(2*t*t-1)` with `SMOOTH_CIRCLE_ERROR_RATE 0.5`, default 36 segments), angles in
   degrees, `sides<3 → 3`, non-positive radius/thick guarded. `DrawTriangleLinesEx` is
   three thick edges; ring line caps use radial `DrawLineEx`.
5. **Raylib signatures:** keep the exact public names — e.g. `DrawCircle(int,int,float,
   Color)` and `DrawCircleV(Vector2,float,Color)` are distinct overloads. `Color`
   helpers live in `src/core/v2d_color.c`; math helpers in `src/core/v2d_math.c`.

## Verify

- Host: `test_shapes` (vertex/command counts, bounds, gradients, tessellation, camera
  transforms, scissor command ordering), `test_math_color`, `test_batch`.
- Hardware: `shapes_camera_2d` → `center=0xFF0000FF`, `draws=1200 vertices=196200
  commands=1200 frames=600`, 60 fps; `shapes_basic_shapes` → 60 fps, 839 vertices/frame
  (`draws=1200 vertices=503400 commands=1200`), clean shutdown.

## Pitfalls

- Check the quad IB pattern: with the wrong diagonal, wedges of every rect/circle are
  missing (LL-018).
- Keep camera transform out of screen-space helpers (scissor masks, clears) — those are
  recorded raw.
- `DrawFPS` needs text and is deferred to S06; `Matrix`/`GetCameraMatrix2D` are out of
  scope for v1 2D.
- Batching merges all consecutive solid draws with the same state into one run; per-frame
  vertex counts grow with tessellation — 839 vertices/frame for the full shapes demo is
  normal.
