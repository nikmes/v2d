# Sprint 04 — Textures, images and sprites

> Status: planned · Depends on: S02 · Deliverable: image decoding, texture upload with
> mipmaps/swizzle, and the raylib `DrawTexture*` family

## Goal

Load images, upload them as GXM textures with premultiplied alpha, mip chains and
Morton swizzle, and draw them as sprites with source rectangles, rotation and tint.

## Scope / non-goals

In scope: `Image` struct and minimal image API, `LoadTexture`/`LoadTextureFromImage`,
unload, `DrawTexture`, `DrawTextureV`, `DrawTextureEx`, `DrawTextureRec`,
`DrawTexturePro`, `DrawTextureNPatch` (9-slice), `SetTextureFilter`, `SetTextureWrap`,
texture handles/validation, deferred unload, decode via `stb_image`. Not in scope:
render targets (S05), fonts (S06), atlas tools (S10).

## Tasks

| Id | Task | Acceptance | Status |
|---|---|---|---|
| S04-T1 | Image decode: `LoadImage`, `LoadImageFromMemory`, `UnloadImage`, `Image` layout; `stb_image` for PNG/JPG/BMP/GIF/TGA/PSD; failure returns empty image + log | host tests decode fixture files; unsupported path logs cleanly | planned |
| S04-T2 | Upload path: RGBA8 → premultiplied alpha → mip chain (box filter) → Morton swizzle; GXM texture descriptor; filter (point/bilinear/trilinear) and wrap (clamp/repeat/mirror); mips enabled by default | host tests compare swizzle/mip output against reference vectors; visual check no minify shimmer | planned |
| S04-T3 | Texture registry: generation handles; `LoadTexture`, `LoadTextureFromImage`, `UnloadTexture` (deferred via fence); `GetTextureWidth/Height`; texture count/bytes stats; `Image` → `Texture2D` keeps raylib struct fields | stale handle is rejected with one log; unload frees after fence (mock test) | planned |
| S04-T4 | Sprite draws: quad source rect/dest rect, origin, rotation, scale, tint colour; `DrawTexture*` family; 9-slice `DrawTextureNPatch`; batching with texture key | host tests: vertex positions/uvs for rotation+origin match expected; batcher merges consecutive same-texture sprites | planned |
| S04-T5 | Texture cache and sampler state: bind texture only when key changes; filter/wrap changes flush the run | mock test: no duplicate `sceGxmSetFragmentTexture`; state cache hits | planned |
| S04-T6 | Examples `textures_logo_raylib`-style, `textures_sprite_animation`, `textures_npatch_drawing`; hardware run and evidence | examples build and render correctly on hardware | planned |

## Exit criteria

- [ ] Image/texture/swizzle/mip unit tests green.
- [ ] GXM mock validates texture binding, formats and attribute usage.
- [ ] Sprites, rotation/origin and 9-slice correct on hardware.
- [ ] No texture leaks after examples close; `check_no_gl.sh` passes.

## Notes
