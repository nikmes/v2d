# Recipe — GXM render targets, scene switching and raylib blend modes

**When:** adding offscreen rendering (`LoadRenderTexture`/`BeginTextureMode`) and
raylib blend modes (S05) on a native GXM renderer.

## Render target resource

1. Size: 1..4096; color stride = `align(w, 8)` px; color bytes = `stride * h * 4`;
   depth stride = `align(w, 32)`; depth bytes = `4 * stride * align(h, 32)`.
2. Allocate color and depth from the GPU pools (16 B alignment, CDRAM preferred, MAIN
   fallback). Create `SceGxmRenderTargetParams { width, height, scenesPerFrame = 2,
   multisample = NONE, driverMemBlock = -1 }` and `sceGxmCreateRenderTarget`.
3. Color surface: `SCE_GXM_COLOR_FORMAT_A8B8G8R8`, `SCE_GXM_COLOR_SURFACE_LINEAR`,
   `SCALE_NONE`, `32BIT`, `width, height, stride_px, color_mem`.
4. Depth/stencil: `SCE_GXM_DEPTH_STENCIL_FORMAT_S8D24`,
   `SCE_GXM_DEPTH_STENCIL_SURFACE_TILED`, `depth_stride`, `depth_mem`, NULL stencil;
   background depth 1.0, stencil 0.
5. Backing texture: `sceGxmTextureInitLinear(&tex, color_mem, U8U8U8U8_ABGR, w, h, 1)`,
   min/mag LINEAR, mip filter DISABLED, U/V CLAMP; register it in the texture registry
   as **non-owned** (external): drawing/filter changes work, `UnloadTexture` logs and
   is ignored (`release` returns `-2`). `RenderTexture2D = { id = rt handle, texture =
   {tex handle,w,h,1,R8G8B8A8}, depth = {0} }`; `IsRenderTextureValid` checks the RT handle.
6. Descriptor `depth` is not exposed (GXM always binds the internal S8D24 surface).
7. `UnloadRenderTexture` kills the RT handle and texture handle immediately, then defers
   `sceGxmDestroyRenderTarget` + pool frees + slot retire until the frame fence.

## Scene switching

1. Display render target `scenesPerFrame = 8` (GXM accepts 1..8; measured driver memory
   at 960×544: 1:180K, 2:284K, 4:504K, 8:944K). Allow at most 7 texture-mode switches per
   frame.
2. `BeginTextureMode` (requires an active `BeginDrawing` frame, no nesting):
   flush batch → submit commands since `scene_cmd_start` with the current target dims →
   `sceGxmEndScene(ctx, NULL, NULL)` → `sceGxmBeginScene(ctx, 0, rt, NULL, NULL, NULL,
   color, depth)` (NULL fragment sync) → reset gfx state + `apply_scene(rt_w, rt_h)` →
   `v2d_batch_new_scene(&batch, rt_w, rt_h)` (keeps ring offsets; resets run, camera,
   scissor) → update target dims.
3. `EndTextureMode`: same submit/end on the RT scene, then begin a display scene with the
   display buffer's sync/color/depth and `apply_scene(960, 544)`.
4. `EndDrawing`: if an RT mode is still open, warn and close it; submit the final display
   scene with the frame notification, then queue the display flip once. `stats: frames=`
   uses the real frame counter, not submit count.
5. Rings are shared across all scenes of a frame: total geometry must fit 1 MiB vertices
   + 64 KiB commands.
6. Sample the RT texture in the same frame after `EndTextureMode` with the normal
   `DrawTexture*`/`rgba` program — no blit shader or sync flags needed; image is upright.

## Blend modes (`BeginBlendMode`/`EndBlendMode`)

v2d is premultiplied; map raylib 5.5 modes to `SceGxmBlendInfo` (colorMask ALL, funcs ADD
unless noted):

| raylib mode | v2d blend | colorSrc | colorDst | alphaSrc | alphaDst |
|---|---|---|---|---|---|
| BLEND_ALPHA / BLEND_ALPHA_PREMULTIPLY | ALPHA | ONE | ONE_MINUS_SRC_ALPHA | ONE | ONE_MINUS_SRC_ALPHA |
| BLEND_ADDITIVE | ADDITIVE | ONE | ONE | ONE | ONE |
| BLEND_MULTIPLIED | MULTIPLIED | DST_COLOR | ONE_MINUS_SRC_ALPHA | DST_ALPHA | ONE_MINUS_SRC_ALPHA |
| BLEND_ADD_COLORS | ADD_COLORS | ONE | ONE | ONE | ONE |
| BLEND_SUBTRACT_COLORS | SUBTRACT_COLORS | ONE | ONE (func SUBTRACT) | ONE | ONE (func ADD) |

- CUSTOM modes log once and fall back to ALPHA.
- Active blend lives in `v2d_draw.c` (reset to ALPHA at `BeginDrawing` and
  `EndBlendMode`); shapes, sprites and `v2d_draw_quad` all use it; a blend change closes
  the current run.
- Program cache: clear × 1 + solid × 6 + rgba × 6 = 13 fragment programs; use a 128 KiB
  shader-patcher buffer.

## Verify

- Host: `test_blend` (mapping, run splitting, sprite/solid), `test_batch` (`new_scene`),
  `test_gxm_mock` (blend info per FP, RT create/surfaces/handles/non-owned unload, scene
  order) — 17/17.
- Hardware `core_render_texture`: `pixel0=0xFF1E1414`, `probe_100_100=0xFF0000FF`,
  `center=0xFF30E400`, `probe_240_420=0xFF30E400`, `probe_700_400=0xFFFFFFFF`,
  `probe_760_150=0xFFFFFFFF`; `render targets: live=0`, `textures: live=0`.
- Hardware `shapes_blend_modes`: `pixel0=0xFF98B1E3`, `probe_100_100=0xFF98B1E3`,
  `center=0xFF7D96C8`, `probe_700_400=0xFF193264`, `probe_240_420=0xFFAAA096`,
  `probe_760_150=0xFF1E5A96`.

## Pitfalls

- Do not reset the per-frame rings on a scene switch; data from earlier scenes is still
  in flight. Use `v2d_batch_new_scene`.
- `sceGxmBeginScene` has 8 args: `(ctx, flags, rt, validRegion, vertexSync, fragmentSync,
  color, depth)`.
- Color surface stride must be even and ≥ width; map it to `align(w, 8)` to match the
  linear texture row-stride rule.
- `SUBTRACT_COLORS` must not subtract alpha (use `alphaFunc = ADD`) or the result becomes
  transparent (LL-031).
- `scenesPerFrame` must cover every scene started on a target in one frame (display 8,
  RT 2 here); exceeding the switch limit logs and ignores.
- `SceGxmColorSurfaceInit`/`BeginScene` prototypes must exist in the host mock or
  implicit declarations corrupt float arguments (background depth).
