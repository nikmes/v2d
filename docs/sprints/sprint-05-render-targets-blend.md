# Sprint 05 — Render targets and blend modes

> Status: planned · Depends on: S04 · Deliverable: `LoadRenderTexture`,
> `BeginTextureMode`/`EndTextureMode` and raylib blend modes

## Goal

Render into offscreen textures and composite them, and expose raylib's blend mode API
mapped to GXM's baked fragment-program blend states.

## Scope / non-goals

In scope: `RenderTexture2D`, `LoadRenderTexture`, `UnloadRenderTexture`,
`BeginTextureMode`, `EndTextureMode`, depth option, sampling of the finished target,
`BeginBlendMode`/`EndBlendMode` (alpha, additive, multiplied, premultiplied, none),
blit program, screen Y-flip consistency. Not in scope: multi-target, MSAA, post-effect
library.

## Tasks

| Id | Task | Acceptance | Status |
|---|---|---|---|
| S05-T1 | Render-target resource: `SceGxmRenderTarget` per size, colour surface in GPU pool, optional depth, backing texture descriptor; fence so the next scene can sample; unload deferred | host mock validates create/bind/end/fence order; no GPU faults in log | planned |
| S05-T2 | `BeginTextureMode`/`EndTextureMode`: switch target, set viewport/scissor, end scene with fence, restore display target and frame state; nested calls rejected with log; `RenderTexture2D` raylib fields | drawing to RT then screen works on hardware; RT orientation matches raylib (`texture` not flipped) | planned |
| S05-T3 | Blend modes: `BLEND_ALPHA` (premultiplied normal), `BLEND_ADDITIVE`, `BLEND_MULTIPLIED`, `BLEND_ALPHA_PREMULTIPLY`, `BLEND_NONE`; unsupported raylib modes map to the closest or log; program cache gains blend key | host mock: blend program selected, blend state baked per program; visual check of additive/multiply examples | planned |
| S05-T4 | Blit program for RT → target and full-screen transitions; ensure premultiplied pipeline matches raylib's alpha appearance | pixel checks on hardware screenshots for alpha/additive/multiply | planned |
| S05-T5 | Example `core_render_texture` (draw shapes into RT, scale/rotate to screen) and `shapes_blend_modes`; hardware evidence | examples correct on hardware; note recorded | planned |

## Exit criteria

- [ ] Render-to-texture works for at least two sizes, with/without depth, and survives
      repeated frames without leaks.
- [ ] Blend modes visually correct on hardware; mock validates program selection.
- [ ] Examples build and run; host tests green.

## Notes
