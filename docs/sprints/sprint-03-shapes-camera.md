# Sprint 03 — Shapes and camera

> Status: planned · Depends on: S02 · Deliverable: raylib 2D shape functions, scissor
> clipping and Camera2D

## Goal

Implement the raylib 2D drawing primitives on the solid program (vertex colours give
gradients for free), add scissor clipping, and 2D camera transforms.

## Scope / non-goals

In scope: pixel, lines, rectangles (filled, lines, gradient), circles, triangles,
polygons, rings, ellipses; `BeginScissorMode`/`EndScissorMode`; `BeginMode2D`/`EndMode2D`
with `Camera2D`, `GetWorldToScreen2D`/`GetScreenToWorld2D`; colour/math helpers used by
the examples. Not in scope: textures (S04), text (S06).

## Tasks

| Id | Task | Acceptance | Status |
|---|---|---|---|
| S03-T1 | Shape rasterization to quads/triangles: `DrawPixel`, `DrawLine`, `DrawLineEx`, `DrawLineStrip`, `DrawRectangle*` (V, Rec, Lines, LinesEx, GradientV/H, GradientEx), `DrawTriangle*`, `DrawPoly*`, `DrawRing*`, `DrawCircle*`, `DrawEllipse*` | host tests check vertex counts, bounds and winding for each primitive; example looks like raylib `shapes_basic_shapes` | planned |
| S03-T2 | Gradients via per-vertex colours on the solid program (no extra shader) | visual check: `DrawRectangleGradientH/V` matches raylib output | planned |
| S03-T3 | Scissor: `BeginScissorMode(x,y,w,h)`/`EndScissorMode` map to GXM scissor rect; clamp to screen/target; flush on change; nesting behaviour documented (last wins, raylib semantics) | mock test: scissor state set only on change; clipped output correct on hardware | planned |
| S03-T4 | Camera2D: `BeginMode2D`/`EndMode2D` transform vertices by camera matrix (offset/target/rotation/zoom); `GetWorldToScreen2D`/`GetScreenToWorld2D`; integer pixel snapping option | host tests compare transforms against raymath formulas; example matches raylib `2d_camera` | planned |
| S03-T5 | Colour/math helpers and `DrawFPS` placeholder-free: `ColorFromHSV`, `ColorToHSV`, `Fade`, `ColorAlpha`, `ColorBrightness`, `Clamp`, `Lerp`, `Vector2*` used by shapes | host tests reference values | planned |
| S03-T6 | Examples `shapes_basic_shapes`, `shapes_camera_2d`; hardware run and evidence | both examples build to VPK and look correct on hardware | planned |

## Exit criteria

- [ ] All listed shape functions exist with raylib signatures.
- [ ] Scissor and Camera2D tests green; mock validates states.
- [ ] Examples look correct on hardware; note recorded.
- [ ] Host tests and `check_no_gl.sh` pass.

## Notes
