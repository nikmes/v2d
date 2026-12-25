# Sprint 05 — Render targets and blend modes

> Status: done (2026-12-25) · Depends on: S04 · Deliverable:
> `LoadRenderTexture`/`UnloadRenderTexture`/`BeginTextureMode`/`EndTextureMode`,
> raylib blend modes and hardware-verified offscreen rendering + compositing

## Goal

Render into offscreen textures and sample/composite them, and expose raylib's blend
mode API mapped to GXM's baked fragment-program blend states. The offscreen path must
switch GXM scenes mid-frame (display → RT → display) while keeping the per-frame
command/vertex rings and the fence model intact.

## Scope / non-goals

In scope: `RenderTexture`/`RenderTexture2D` raylib fields, `LoadRenderTexture`,
`UnloadRenderTexture`, `IsRenderTextureValid`, `BeginTextureMode`/`EndTextureMode`,
internal S8D24 depth/stencil for RT scenes (raylib 5.5 `LoadRenderTexture(width,height)`
has no depth parameter; `target.depth` is left `{0}` and not exposed), RT texture
registration in the texture registry (sampling through the existing `rgba` program),
`BlendMode` enum and `BeginBlendMode`/`EndBlendMode` (ALPHA, ADDITIVE, MULTIPLIED,
ADD_COLORS, SUBTRACT_COLORS, ALPHA_PREMULTIPLY; CUSTOM modes log once and fall back to
ALPHA), blend variants in the program cache, two examples with probe coverage,
regressions. Not in scope: multi-target, MSAA, depth-texture exposure, a dedicated
full-screen blit shader in S05 (RT textures use `rgba`/quad draws; revisit only if
measurements justify it), `BlendMode` custom factors, render-target mipmaps, post-effect
library, `GetRenderWidth/Height` dynamic FBO size, shader API.

## Starting state from S04 (verify/extend, do not duplicate)

- `src/core/v2d_batch.*`: 12-byte vertices, 32-byte `V2dDrawCmd`, run key
  `(program, blend, texture)`, camera/scissor state, `V2D_PROG_{SOLID,CLEAR,RGBA}`,
  `V2D_BLEND_{NONE,NORMAL}`; `v2d_batch_init` resets both rings and sets 960x544.
- `src/core/v2d_draw.*`: active batch hook; `v2d_shapes.c`/`v2d_sprites.c` hardcode
  `V2D_BLEND_NORMAL`; no `BeginBlendMode`/`EndBlendMode`.
- `src/gfx/vita/`: program cache `[program][blend]`, `clear` (none), `solid`/`rgba`
  (none/normal), shader provider 5 blobs (`quad_v`, `solid_f`, `clear_v`, `clear_f`,
  `rgba_f`), state cache (viewport, texture + epoch, stencil), submit; mock with
  16-byte `SceGxmTexture`, texture functions, sampler param.
- Platform (`src/platform/vita/v2d_vita_gxm.c`): display render target created with
  `scenesPerFrame = 1`, 3 display buffers + sync objects, S8D24 display depth surface
  (960x544 aligned 32), per-frame rings (`(frame-1)%3`, 1 MiB vertex + 64 KiB cmd),
  frame sync/defer queues (`defer`, `tex_defer`), CDRAM/MAIN GPU pools, texture registry
  + deferred unload; `BeginDrawing`/`EndDrawing` begin/end exactly one display scene.
- `include/raylib.h`: no `RenderTexture2D`, `BlendMode`, `BeginTextureMode`,
  `BeginBlendMode` yet.
- Shutdown logs four probes + `framebuffer extra: probe_240_420 / probe_760_150`.

## Tasks

| Id | Task | Acceptance | Status |
|---|---|---|---|
| S05-T0 | **Offscreen/spike (hardware, before the full API):** create render targets at two sizes (e.g. 320×180 and 200×120, plus a non-multiple-of-8 width such as 101×63) with a LINEAR `A8B8G8R8` color surface (stride = `align(w,8)`, buffer from the CDRAM/MAIN pool), an S8D24 tiled depth/stencil surface (stride/height aligned to 32, background depth 1.0/stencil 0) and a linear `U8U8U8U8_ABGR` texture descriptor over the color buffer (mips 1, LINEAR, CLAMP); verify: RT scene draws/clear, sampling the RT texture in a later scene in the **same frame** (no sync flags first; try `SCE_GXM_SCENE_*` flags only if artifacts), orientation (asymmetric pattern top/bottom/left/right — decides whether a V flip is needed), premultiplied alpha (transparent RT clear over a display background), `scenesPerFrame` values 1/2/4/8 accepted by `sceGxmCreateRenderTarget` and `sceGxmGetRenderTargetMemSize` cost for 960×544 (pick display scene count, e.g. 4–8; RT count e.g. 2), and whether `sceGxmBeginScene` with a NULL fragment sync object is accepted for RT scenes | hardware probes prove RT create/render/sample/orientation/alpha; log records accepted sizes, strides, scenesPerFrame and memory sizes; written policy for stride, depth, scenesPerFrame, orientation and sync; no full API yet | done |
| S05-T1 | **Render-target resource + registry (mockable):** `src/gfx/vita/v2d_gfx_rt.c/.h`: RT handle table (e.g. 16 entries, generation handles like textures) storing `SceGxmRenderTarget *`, `SceGxmColorSurface`, `SceGxmDepthStencilSurface`, color/depth pool ids, width/height, stride (`align(w,8)`), a texture-registry entry (non-owned: `UnloadTexture` on it logs and does nothing; `IsTextureValid(rt.texture)` works; default sampler LINEAR/CLAMP) and a `SceGxmTexture` descriptor (linear, `U8U8U8U8_ABGR`, width/height, 1 mip); `LoadRenderTexture(width,height)` validates 1..4096, allocates color (`stride_px*h*4`) + depth (`4*align(w,32)*align(h,32)`) from the pools, creates surfaces + render target (`scenesPerFrame` from T0) and registers; `UnloadRenderTexture` kills the handle immediately and defers destroy of the render target + pool frees + texture-entry retire + RT-slot retire until the frame fence (dedicated `rt_defer` queue); `IsRenderTextureValid`; shutdown drains queues, frees live RTs, logs `render targets: live=%u`; thin mockable scene wrappers in `src/gfx/vita/v2d_gfx_scene.c` (`v2d__gfx_scene_begin/end` around `sceGxmBeginScene/EndScene`) used by the platform | mock (`test_gxm_mock` compiles `v2d_gfx_rt.c` + `v2d_gfx_scene.c`): create/destroy, surface init args (format/type/stride/size/bg), descriptor format/width/height/mips, handle generation/stale/retire, scene begin/end call order, non-owned texture rejection; host `test_batch`: `v2d_batch_new_scene` keeps ring usage and resets run/camera/scissor and target size | done |
| S05-T2 | **`BeginTextureMode`/`EndTextureMode` scene switching:** platform scene switch: require an active `BeginDrawing` frame (outside frame → log warning + ignore); nested `BeginTextureMode` → log + ignore; invalid RT handle → log + ignore; `EndTextureMode` without RT mode → log + ignore; on `BeginTextureMode`: flush batch, submit commands recorded since the last scene start (`cmds + scene_cmd_start`, count delta) using the current target's dims, `sceGxmEndScene(ctx, NULL, NULL)`, `sceGxmBeginScene` on the RT render target with RT color + RT depth surfaces (NULL frag sync per T0 and NULL valid region), reset gfx state + `apply_scene(rt_w, rt_h)`, restart batch run state keeping ring offsets and set batch target size to RT dims, set current target; on `EndTextureMode`: flush/submit RT scene, end scene, begin display scene again with the display buffer sync/surfaces/depth, reset state + `apply_scene(960,544)`, restart batch at display size; `EndDrawing` auto-closes an open RT mode with a warning then submits the final display scene, queues the flip once; display render target `scenesPerFrame` raised per T0 (e.g. 4–8) so extra display scenes are valid; camera and scissor reset on scene switch (documented, matches raylib matrix reset), active blend mode preserved; rings are shared across scenes in a frame (document per-frame vertex/command budget); deferred free/texture queues unchanged | host/mock: scene begin/end wrapper order helper; hardware: drawing to two RT sizes then screen works, orientation matches raylib (`texture` upright), transparent RT composites over background with premultiplied alpha, no GPU faults, 60 fps, clean shutdown | done |
| S05-T3 | **Blend modes:** add raylib 5.5 `BlendMode` enum to `include/raylib.h` and `BeginBlendMode(int)`/`EndBlendMode()`; internal `V2dBlendMode`: `NONE=0` (internal clear), `ALPHA=1` (alias `V2D_BLEND_NORMAL`), `ADDITIVE=2`, `MULTIPLIED=3`, `ADD_COLORS=4`, `SUBTRACT_COLORS=5`, `COUNT=6`; active blend state in `src/core/v2d_draw.c` (default ALPHA, reset at `BeginDrawing`, `EndBlendMode` resets ALPHA, unknown/CUSTOM modes log once and fall back to ALPHA); shapes/sprites/`v2d_draw_quad` set program state with the active blend instead of hardcoded NORMAL; `v2d_batch` run key already includes blend (state change closes the run); fragment program cache creates `solid` and `rgba` × 6 blends (13 fragment programs total: clear 1 + 6 + 6) and 2 vertex programs; GXM `SceGxmBlendInfo` mapping for premultiplied v2d inputs: ALPHA/ALPHA_PREMULTIPLY = ONE, ONE_MINUS_SRC_ALPHA (ADD, alpha same); ADDITIVE = ONE, ONE; MULTIPLIED = DST_COLOR, ONE_MINUS_SRC_ALPHA (alpha DST_ALPHA, ONE_MINUS_SRC_ALPHA); ADD_COLORS = ONE, ONE; SUBTRACT_COLORS = ONE, ONE with SUBTRACT (verify GXM SUBTRACT direction on hardware; use REVERSE_SUBTRACT if it is dst−src); clear stays NONE (NULL blend); check shader-patcher buffer usage and enlarge the 64 KiB patcher buffer (e.g. 128 KiB) if program creation fails | host `test_blend`: active blend mapping (all raylib modes + CUSTOM fallback), shapes/sprites runs carry the active blend, mode change splits runs, `EndBlendMode` restores ALPHA, `BeginDrawing` resets; mock: 13 fragment programs with recorded blend info matching the mapping table, submitting runs selects the right FP per blend; hardware `shapes_blend_modes` probes below | done |
| S05-T4 | **RT sampling + premultiplied compositing:** RT textures are sampled through the existing `rgba` program (no dedicated blit shader in S05; document the design `blit` row as "future optimisation"); verify hardware: drawing an RT texture with `DrawTexture`/`DrawTexturePro` under `BLEND_ALPHA` and `BLEND_ALPHA_PREMULTIPLY` composites correctly (transparent RT background shows the display background; opaque RT content covers it), tint/scale/rotation work, `SetTextureFilter`/`SetTextureWrap` on `rt.texture` re-bind via epoch; `UnloadTexture(rt.texture)` rejected; `RenderTexture2D.depth` is `{0}`; document premultiplied semantics for RT pixels | hardware probes in `core_render_texture` (orientation, two sizes, transparent composite) and blend example; mock: RT texture descriptor binds via unit 0, non-owned unload rejected | done |
| S05-T5 | **Examples + probes:** add `examples/core_render_texture` and `examples/shapes_blend_modes` (no assets needed): `core_render_texture` draws into a 320×180 RT (green fill; red rect (0,0,120,45); white rect (200,120,120,60)), a 101×63 odd-sized RT (green fill; white block (30,15,70,47)) and a 200×120 RT (BLANK clear; magenta rect (0,0,100,60); cyan rect (0,60,100,60)); on screen: (20,20,30) background, RT-A scaled to (80,80,800,344), RT-B drawn 1:1 at (650,368), a white rect (640,40,200,120) with RT-C drawn at (640,40) over it (transparent right half composites premultiplied) → expected probes: `pixel0=0xFF1E1414`, `probe_100_100=0xFF0000FF` (red, RT-A TL), `center=0xFF30E400` (green, RT-A mid), `probe_240_420=0xFF30E400` (RT-A bottom), `probe_700_400=0xFFFFFFFF` (white, odd-size RT-B 1:1), `probe_760_150=0xFFFFFFFF` (RT-C transparent over the white screen rect — proves premultiplied alpha); `shapes_blend_modes` draws six 50×50 cells at the six probes with base + overlay per mode (ALPHA: base white + overlay (200,100,50,128) → `pixel0=0xFF98B1E3`; ALPHA_PREMULTIPLY same → `probe_100_100=0xFF98B1E3`; ADDITIVE: base (100,100,100) + (100,50,25) → `center=0xFF7D96C8`; MULTIPLIED: base (200,100,50) + (128,128,128) → `probe_700_400=0xFF193264`; ADD_COLORS: base (100,100,100) + (50,60,70) → `probe_240_420=0xFFAAA096`; SUBTRACT_COLORS: base (50,60,70) + (200,150,100) → `probe_760_150=0xFF1E5A96`); record actual measured words if rounding differs by ±1 (adjust colours/expectations, not tolerance); run S02/S03/S04 regressions (`hello_pipeline`, `hello_scissor`, `shapes_camera_2d`, `textures_basic`) | examples build, `check_vpk.py` clean (no assets, 6 entries), hardware probes match, 60 fps, clean shutdown, `render targets: live=0` | done |
| S05-T6 | **Hardware evidence + docs close:** record device/firmware/clocks/build id, probes/stats/60 fps for both examples + regressions + shutdown logs (`render targets: live=0`, `textures: live=0`); add `LL-NNN` entries (RT stride/depth/scenesPerFrame/orientation, scene switching within rings, blend factor mapping incl. premultiplied equivalence and subtract direction, non-owned RT texture/deferred destroy), recipe `gxm-render-targets-and-blend-modes.md`, update `docs/recipes/README.md`, design (`blit` note, D-028/D-029), skill, plan/README; commit | sprint note added; lessons/recipes/skill updated per AGENTS.md | done |

## Exit criteria

- [x] T0 spike proved RT create/render/sample (two sizes + odd width), orientation,
      premultiplied alpha, scene counts and sync policy before the API was built.
- [x] `LoadRenderTexture`/`UnloadRenderTexture`/`IsRenderTextureValid` and
      `BeginTextureMode`/`EndTextureMode` work for at least two sizes, nested/outside-frame
      misuse logs cleanly, deferred destroy has no leaks (`render targets: live=0`).
- [x] Blend modes: all six raylib modes mapped and verified by mock blend info + hardware
      probes; `BeginBlendMode`/`EndBlendMode` semantics and run splitting tested on host.
- [x] Premultiplied RT compositing verified on hardware (transparent RT over background).
- [x] Examples and S02–S04 regressions pass at 60 fps with expected probes; host tests
      green; `check_no_gl.sh` and `check_vpk.py` pass.
- [x] Lessons learned, recipes and the `psvitadeveloper` skill updated with S05 findings.

## Review findings applied (2026-12-25)

1. **Scene switching was not designed.** The engine currently wraps the whole frame in
   one GXM scene begun at `BeginDrawing`; rendering to an RT needs display → RT → display
   scenes within one frame. Pinned: immediate scene switch at `BeginTextureMode`/
   `EndTextureMode` (flush + submit current scene’s command slice, `EndScene`, `BeginScene`
   on the new target, reset gfx state + `apply_scene(target_w, target_h)`, restart batch
   state **without resetting the per-frame rings**), a `scene_cmd_start` command index,
   display render target `scenesPerFrame` raised per spike (GXM accepts 1..8; OpenSK uses
   2–3), RT `scenesPerFrame` per spike, and `EndDrawing` auto-closing an open RT mode.
2. **RT texture layout and stride needed a spike.** Offscreen RTs use a LINEAR
   `A8B8G8R8` color surface with `stride = align(w, 8)` and a linear
   `U8U8U8U8_ABGR` texture descriptor over the same memory; arbitrary RT sizes (not
   multiples of 8/32) and sampling orientation/alpha are unverified on hardware. Added
   **S05-T0** to prove two sizes + odd width, orientation (flip or not), premultiplied
   compositing, `scenesPerFrame`/driver memory and RT-scene sync (NULL sync object/valid
   region; `SCE_GXM_SCENE_*` flags only if needed).
3. **Depth option removed / clarified.** raylib 5.5 `LoadRenderTexture(width,height)`
   has no depth parameter and `RenderTexture2D.depth` is a texture handle; GXM always
   needs an S8D24 depth/stencil surface for scenes and scissor, so every RT gets an
   internal tiled S8D24 surface (aligned 32) and `target.depth` stays `{0}` (documented).
   `IsRenderTextureValid` added.
4. **RT/texture ownership and lifetime were unspecified.** RT textures register in the
   texture registry as **non-owned**: `DrawTexture*`/filter/wrap work, `UnloadTexture`
   on an RT texture logs and is ignored; `UnloadRenderTexture` kills the RT handle and
   defers destroy of `SceGxmRenderTarget` + color/depth pool blocks + texture entry +
   RT slot until the frame fence (separate `rt_defer` queue); shutdown logs
   `render targets: live=0`.
5. **Blend mapping needed precision, not just “BLEND_ADDITIVE”.** raylib 5.5 factors
   (rlgl `rlSetBlendMode`): ALPHA `SRC_ALPHA, ONE_MINUS_SRC_ALPHA`; ADDITIVE
   `SRC_ALPHA, ONE`; MULTIPLIED `DST_COLOR, ONE_MINUS_SRC_ALPHA`; ADD_COLORS `ONE, ONE`;
   SUBTRACT_COLORS `ONE, ONE, SUBTRACT`; ALPHA_PREMULTIPLY `ONE, ONE_MINUS_SRC_ALPHA`.
   Because v2d vertices/textures are premultiplied, the equivalent GXM factors are
   ALPHA/ALPHA_PREMULTIPLY `ONE, ONE_MINUS_SRC_ALPHA`, ADDITIVE `ONE, ONE`, MULTIPLIED
   `DST_COLOR, ONE_MINUS_SRC_ALPHA`, ADD_COLORS `ONE, ONE`, SUBTRACT `ONE, ONE, SUBTRACT`;
   clear stays internal `NONE`. `BeginBlendMode`/`EndBlendMode` are single-level
   (End resets ALPHA), CUSTOM modes log once and fall back to ALPHA; GXM SUBTRACT
   direction is verified on hardware (use REVERSE_SUBTRACT if needed).
6. **Program/blend cache growth and shader patcher budget.** solid/rgba × 6 blends +
   clear = 13 fragment programs + 2 vertex programs; mock must record blend info per
   fragment program and check the mapping; the 64 KiB patcher buffer may need to grow
   (128 KiB) if creation fails.
7. **Blit program deferred.** A separate RT→screen blit shader is not needed for raylib
   API correctness in S05; RT textures sample through the existing `rgba`/`quad_v`
   path. The design's `blit` program is marked a future optimisation (S10/S11).
8. **Missing sprint-close task and host/mock split.** Added S05-T6 (hardware evidence,
   lessons, recipe, skill/design/plan updates, commit). Added mockable modules
   `v2d_gfx_rt.c` (registry/surfaces/descriptor) and `v2d_gfx_scene.c` (begin/end
   wrappers) so the mock can validate RT creation and scene call order, plus
   `v2d_batch_new_scene`/target-size host tests.
9. **Probes pinned.** Examples are laid out so the six shutdown probes (4 original + 2
   extra) hit distinct RT/blend results, with exact expected words (see T5); any ±1
   hardware rounding is resolved by choosing round-safe colours, not tolerance.

## Notes

- Per-frame ring budget is shared by all scenes in a frame (1 MiB vertices ≈ 21,845
  quads; 64 KiB commands ≈ 2,048 commands); `EndTextureMode` does not reset rings.
- Scene switches reset Camera2D and scissor state (raylib resets matrices on FBO
  switch); the active blend mode is preserved until `EndBlendMode`/next `BeginDrawing`.
- `BeginTextureMode` requires an active `BeginDrawing` frame in v2d (raylib also allows
  it outside; document as a v2d deviation).
- CFW/console facts: `sceGxmCreateRenderTarget` accepts width/height 1..4096 and
  `scenesPerFrame` 1..8; `sceGxmColorSurfaceInit` requires even `strideInPixels >=
  width` and 4-byte-aligned data (Vita3K validation; re-check on hardware in T0).
- Reference behaviour: OpenSK-Vita offscreen targets use LINEAR `A8B8G8R8` color with
  stride = width, linear texture sampling, `scenesPerFrame` 1–3 and no explicit sync
  flags between scenes (design reference only — no code copied).

## Evidence (2026-12-25)

Device model `0x10000`, firmware 3.70, clocks `arm=333 bus=222 gpu=0 xbar=111 MHz`, build
`v2d 0.1.0 (v2d-29c253e-20261225T170944Z)` (log `ux0:/data/VITD00001/log.txt`).

Host: `ctest --preset host` **17/17 passed** (`test_blend` added; `test_batch`
`new_scene`; `test_gxm_mock` 13 fragment programs with blend-info checks, RT registry /
surfaces / ownership / deferred destroy, scene-begin/end ordering). `check_no_gl.sh` OK;
`check_vpk.py` 0 errors / 0 warnings on `v2d_rendertarget.vpk` and `v2d_blendmodes.vpk`.

### S05-T0 spike + S05-T2 (`core_render_texture`, 600 frames)

Init log: `GXM: display render target driver mem (scenes=size): 1:180K 2:284K 4:504K 8:944K`
(display target uses `scenesPerFrame = 8`; RT targets use `scenesPerFrame = 2`).

```
RT: created 320x180 (handle 0x00010001, texture 0x00010001, color 230400 + depth 245760 bytes)
RT: created 101x63 (handle 0x00010002, texture 0x00010002, color 26208 + depth 32768 bytes)
RT: created 200x120 (handle 0x00010003, texture 0x00010003, color 96000 + depth 114688 bytes)
core_render_texture: rtA=1(320x180) rtB=1(101x63) rtC=1(200x120) texA=1 texB=1 texC=1
RT: unloaded handle 0x00010001 / 0x00010002 / 0x00010003
core_render_texture: unloaded (rtA=0 rtB=0 rtC=0 texA=0 texB=0 texC=0)
framebuffer check: pixel0=0xFF1E1414 probe_100_100=0xFF0000FF center=0xFF30E400 probe_700_400=0xFFFFFFFF
framebuffer extra: probe_240_420=0xFF30E400 probe_760_150=0xFFFFFFFF
stats: draws=6600 vertices=28800 commands=6600 frames=600
render targets: live=0
textures: live=0 bytes=0 peak=0 created=3 freed=3
CloseWindow: frames=600 elapsed=10.041 s avg=59.76 fps; shutdown: complete
```

Findings recorded from the spike: color stride = `align(w,8)` in pixels (101→104, giving
26,208 B color), depth stride = `align(w,32)` (101→128, giving 32,768 B S8D24 depth);
RT scenes with a NULL fragment sync object and no `SCE_GXM_SCENE_*` flags work and the RT
texture can be sampled in a later scene of the same frame; the sampled image is upright
(no V flip needed); the transparent RT-C composites correctly over the white display
rect (premultiplied alpha); the odd 101×63 RT-B sampled 1:1 at `probe_700_400` reads the
expected white texel (row stride aligned to 8 works).

### S05-T3/T4 (`shapes_blend_modes`, 600 frames)

```
framebuffer check: pixel0=0xFF98B1E3 probe_100_100=0xFF98B1E3 center=0xFF7D96C8 probe_700_400=0xFF193264
framebuffer extra: probe_240_420=0xFFAAA096 probe_760_150=0xFF1E5A96
stats: draws=6000 vertices=33000 commands=6000 frames=600
render targets: live=0
textures: live=0 bytes=0 peak=0 created=0 freed=0
CloseWindow: frames=600 elapsed=9.989 s avg=60.07 fps; shutdown: complete
```

All six cells match the expected words exactly (ALPHA and ALPHA_PREMULTIPLY `0xFF98B1E3`,
ADDITIVE `0xFF7D96C8`, MULTIPLIED `0xFF193264`, ADD_COLORS `0xFFAAA096`, SUBTRACT_COLORS
`0xFF1E5A96`). RT texture sampling used the existing `rgba` program (no blit shader); RT
compositing with transparent pixels verified in `core_render_texture`.

### Regressions (600 frames each, all unchanged)

| Example | Probes / stats | Result |
|---|---|---|
| `hello_pipeline` (S02) | `pixel0=0xFFA06020 probe_100_100=0xFFA06020 center=0xFF0000FF probe_700_400=0xFFA06020`; `draws=1200 vertices=4200 commands=1200 frames=600` | 60.04 fps, `render targets: live=0`, clean shutdown |
| `hello_scissor` (S03) | `pixel0=0xFF0000FF probe_100_100=0xFF0000FF center=0xFFFF0000 probe_700_400=0xFF0000FF`; `draws=3000 vertices=11400 commands=3000 frames=600` | 60.03 fps, clean shutdown |
| `shapes_camera_2d` (S03) | `center=0xFF0000FF`; `draws=1200 vertices=196200 commands=1200 frames=600` | 60.07 fps, clean shutdown |
| `textures_basic` (S04) | `pixel0=0xFF0000FF probe_100_100=0xFFFF00FF center=0xFFFF0000 probe_700_400=0xFF0080FF`, extra `0xFF323232`/`0xFF2090DF`; `draws=4200 vertices=16200 commands=4200 frames=600` | 59.66 fps, `textures: live=0 ... created=3 freed=3`, clean shutdown |

## Deviations from the review

1. **RT sampling needs no Y flip** — verified upright orientation on hardware (T0
   spike), so no descriptor/UV flip was added.
2. **`scenesPerFrame`:** display render target set to **8** (max accepted, driver memory
   944 KiB vs 180 KiB at 1), giving up to 7 texture-mode switches per frame
   (`V2D_MAX_TEX_MODE_SWITCHES`); each RT render target uses **2** scenes. Exceeding the
   switch limit logs and ignores the extra `BeginTextureMode`.
3. **SUBTRACT_COLORS alpha:** mapping colour `ONE/ONE` with `SCE_GXM_BLEND_FUNC_SUBTRACT`
   also subtracted the alpha channel on hardware (RGB correct, `A=0`). Alpha now uses
   `SCE_GXM_BLEND_FUNC_ADD` with `ONE/ONE` so the result stays opaque (`0xFF1E5A96`);
   colour subtract direction is confirmed as `src − dst` (GXM `SUBTRACT`).
4. **Blit program:** no dedicated blit shader; RT textures are sampled through `rgba`
   and drawn with `DrawTexture*`. The design table row is marked future optimisation.
5. **Final example layout** (`core_render_texture`): three RTs — 320×180 scaled,
   101×63 odd size drawn 1:1 (probe 700,400), 200×120 transparent over white (probe
   760,150) — instead of the two-RT layout in the review; probes cover scaling, 1:1
   sampling, odd stride and premultiplied compositing.
6. **Stats `frames`:** `v2d__gfx_submit` counts calls (now one per scene), so the
   shutdown `stats: ... frames=` line logs `g.frame_count` (actual frames) to keep
   `frames=600`; mock tests still check submit's own counter.
7. **Patcher buffer** raised from 64 KiB to 128 KiB for 13 fragment programs (init
   succeeded; no failure observed).
8. **Linker headroom:** `core_render_texture` initially failed `vita-elf-create` with
   "Cannot allocate 1972 bytes for SCE data at end of segment 0; segment 1 overlaps"
   when text reached ~64 KiB before `.data`. Added
   `-Wl,--defsym=__sce_headroom=0x1000` to the Vita link options (the `armvita.x` linker
   script shifts `.data` to the next 64 KiB page; data vaddr 0x81010000 → 0x81020000).
   All examples and the library still build (LL-033).
9. **RT external textures** are counted in `textures: created/freed` with 0 bytes
   (`peak=0` when only RTs are created); `UnloadTexture(rt.texture)` returns the rejected
   path (`-2`) and logs a warning (mock-tested; not exercised in the examples).

## Lessons and recipes

- `LL-029` (RT layout/strides/same-frame sampling/orientation/premultiplied composite),
  `LL-030` (multi-scene frames, `scenesPerFrame`, scene switching, rings, stats frames),
  `LL-031` (blend factor mapping incl. premultiplied equivalence and subtract alpha),
  `LL-032` (mock blend-info + RT/scene validation), `LL-033` (linker `__sce_headroom`)
  in `docs/lessons-learned.md`.
- Recipes added: `gxm-render-targets-and-blend-modes.md`,
  `vita-linker-headroom.md`; updated `docs/recipes/README.md`.
- `docs/skill/psvitadeveloper/SKILL.md` updated to Sprints 00–05.
