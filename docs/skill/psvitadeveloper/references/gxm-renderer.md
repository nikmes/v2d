# Native SceGxm 2D renderer notes

- Display: three 960×544 RGBA8 buffers (stride 1024) in CDRAM; `sceGxmDisplayQueueAddEntry`
  with sync objects and a display callback that calls `sceDisplaySetFrameBuf(NEXTFRAME)`
  and waits `sceDisplayWaitVblankStartMulti(vblank_interval)`. `maxPendingCount = 2`.
  `SetTargetFPS(60)` = 1 vblank; 30 = 2 vblanks; `vblank_interval=0` is uncapped (short
  probes only; sustained uncapped runs proved unreliable/hung on a test unit — use capped
  runs and CPU record time for headroom).
- Frame start: wait for frame `f-3` via a GXM notification (never `f`), poll fences and
  retire deferred frees, begin display scene with a **depth/stencil surface** (a NULL
  depth surface makes `sceGxmDraw` fail `0x805B001F`). Clear via a small clear program
  (GXM has no clear command).
- Frame end: end scene with a notification; queue the flip; no `sceGxmFinish` in the loop
  (`sceGxmFinish` only at shutdown).
- Shaders: fixed built-in Cg programs plus optional user 2D Cg shaders compiled at runtime with `SceShaccCg`, cached as GXP blobs
  under `ux0:data/<TITLE>/shaders/`; provider interface allows offline `psp2cgc` blobs.
  Blends are baked into fragment programs (one program per kind × blend); state cache
  tracks program/texture/viewport/scissor/stencil; count actual switches for stats.
- Batcher: record draws into frame rings (vertex + command), do not reorder draws (painter's
  order); merge only consecutive draws with identical state (program, blend, texture).
  Packed vertices: `s16.4` subpixel x/y, `f16` u/v, premultiplied u8×4 colour (12 bytes).
  Cap quads per run so both vertices (`quads*4 < 64,000` for 16-bit indices) and index count
  are safe (8,192 quads = 49,152 indices was stable on hardware; 16,000-quad runs with
  96,000 indices were suspected in a benchmark hang — keep the lower cap).
- Ring memory is uncached MAIN (`USER_RW_UNCACHE`): CPU writes to vertex rings are the
  dominant record cost for heavy scenes; count bytes written per frame. Keep camera
  transforms off the per-vertex path when inactive and hoist colour/UV fast paths.
- Textures: upload RGBA8 from a staging buffer in a CDRAM pool (or MAIN fallback);
  premultiply alpha + generate mip levels at upload; POT textures use GXM Morton swizzle,
  NPOT use linear rows padded to 8 px; A8 glyph atlases use `U8_R111` (byte in alpha) with
  a mask program; linear POT 1024×1024 pages, POINT/CLAMP.
- Render targets: RGBA8 only in this library; multi-scene frames share the same per-frame
  ring segment and require `<scene>EndScene` + `<scene>BeginScene` between targets; the
  first display scene must be started before `BeginTextureMode` switches. RT textures are
  top-down (row 0 = top) — raylib/GL ports that flip with a negative source height come
  out upside down; use positive height. `[measured: fw 3.70]`
- Frame timing: `GetFrameTime`/`GetFPS` must be the wall interval between consecutive
  `EndDrawing` calls; measuring `BeginDrawing`→`EndDrawing` excludes post-draw game work
  and makes fixed-timestep games run slow (66 fps logged while wall 60). `[measured]`
- Blocking screenshot (`LoadImageFromScreen` + PNG export) costs ~1.6 s on hardware;
  keep it out of perf/soak windows and poll file-based capture requests sparsely.
  `[measured: fw 3.70]`
- Readback/screenshot: outside a frame, `sceGxmDisplayQueueFinish()` then
  `sceKernelSyncVMDomain(uid, front_data, size)` and copy rows from stride-1024 memory;
  encode PNG with `stb_image_write`. Blocking ≤2 frames; reject calls inside a frame.
  Note: console-side plugin overlays can be written into the display buffer; probe pixels
  away from fixed overlay regions when verifying.


## Cubemap textures on GXM (S14)

- `sceGxmTextureInitCube` needs square power-of-two faces; for faces ≥ 16 px each face's data
  must start on a 2 KiB boundary (OpenSK-Vita repacks faces for this; packed faces sampled the
  wrong face). v2d builds swizzled RGBA8 face data (1 mip) with 2048-aligned stride and
  validates the descriptor. `[measured: v2d S14; design reference: OpenSK-Vita]`
- Register cube textures in the same fence-deferred texture pool/registry; reject them in
  2D draw/readback paths rather than binding them to 2D samplers. `[practice]`

## Fast 2D record path (S19, measured on PCH-1000 fw 3.70)

- The SceGxm vertex ring is in uncached MAIN; per-quad `v2d_ring_used`/`v2d_ring_alloc`
  calls, stack staging (`V2dVertex tmp[4]`) and per-vertex branches dominate CPU record
  cost. Write the 4 packed vertices (`12 B` each) directly into the ring: check capacity
  and advance `used += 48` (every vertex allocation in that batch is a 48-byte quad, so
  16-byte alignment holds), and store `xy`, `uv`, premultiplied `rgba` as three
  `uint32_t` words through a `may_alias` pointer. A local struct + `memcpy` was spilled
  to the stack; `always_inline` on the emitter avoids extra calls. Keep the generic
  `v2d_batch_add_quad_verts` as the byte-exact reference and test the fast path against
  it (random coords/UV/colour, Camera2D, alpha 0/partial/255, 8,192-quad run split,
  ring-full). `[measured: v2d S19, 31 host tests]`
- Cache Camera2D `cos/sin` when `v2d_batch_set_camera` runs (not per quad). Hoist
  `ensure_solid` and the premultiplied colour word out of shape loops
  (`DrawCircleSector` 36-segment fan), read the current blend from a shared variable
  instead of a cross-object call, and fast-case UVs all-zero (solid shapes) and
  `(0,0)-(1,1)` (full texture) so no f16 conversion runs. For triangles, transform 3
  corners and duplicate the 3rd vertex word for the 4th (reference expands `[v0,v1,v2,v2]`).
  `[measured: shapes 900 38.4→14.8 ms, 25.7→59.9 capped fps; circle 30.9→10.1 ms, -67%]`
- Sprites: cache the 4 source UVs when consecutive sprites share source rect/flip, split
  the rotation-zero path, and use newlib `sincosf` (shared range reduction) instead of
  separate `sinf`/`cosf` for rotated sprites. Newlib declares `sincosf` only with
  `_GNU_SOURCE`; add `#if defined(__vita__) extern void sincosf(float, float *, float *);`
  (libm has the symbol). Text glyph/mask/draw quads use the same direct emitter.
  `[measured: bunnymark 5k 14.6→7.3 ms, 10k 29.5→15.0 ms draw]`
- A record-path win can expose the next bottleneck: 10k bunnymark `draw_avg_us` is
  15.0 ms (< 16.67), but `cpu_avg_us` 19.0 ms / wall 21.1 ms / 47.4 fps — submit/
  display-queue/GPU backpressure, not CPU record (`cpu_min_us` 15.1 ms ≈ draw + submit).
  Report draw_avg, cpu_avg, cpu_min, wall and fps together; 5k stays capped 59.9 fps
  with 7.3 ms draw headroom. `[measured: fw 3.70, default 333 MHz]`

## Native 2D effect pass (S21, measured on PCH-1000 fw 3.70)

- Add a single fragment program `effect_f` (reusing the quad vertex program) with
  `uniform sampler2D uTex : TEXUNIT0`, `uniform float4 uEffect = (kind, strength, time,
  unused)` and `uniform float4 uTexSize = (width, height, 0, 0)`. Both uniforms live in
  the GXM **default uniform buffer** (container 14): reserve it with
  `sceGxmReserveFragmentDefaultUniformBuffer` and write each with
  `sceGxmSetUniformDataF` after binding the fragment program and before `sceGxmDraw`.
- One uniform-branch program covers NONE/SCANLINES/VIGNETTE/CRT/DESATURATE/PIXELATE;
  the NONE/unknown branch must return `(half4)tex2D(uTex, uv) * vColor` exactly like the
  RGBA shader. Keep the fixed shader table in sync (6→7 blobs, GXP cache tag unchanged:
  first run compiles/caches, later runs hit). `[measured: 1844-byte GXP, cache hit]`
- **Cg keyword trap:** `row` is reserved in SceShaccCg (`expected an identifier but found
  keyword 'row'`, no program data, clean init failure). Rename locals; test any new
  shader source on hardware before assuming it compiles. `[measured: fw 3.70]`
- Texel-space math: `uv * uTexSize` is in continuous texel coordinates where texel `k`
  has its centre at `k + 0.5`. For pixelate blocks, snap to a real texel centre inside
  the block: `cell = floor(px/block); q = cell*block + floor(block*0.5) + 0.5`
  (block `1 + floor(strength*15)`; `block == 1` is exact passthrough). Sampling at
  `cell*block + block*0.5` for even blocks lands on a texel boundary and bilinear mixes
  neighbours. `[measured: block 16 probes uniform (252,253,253), block 8 drops 2-px line]`
- Batch/command layout: keep the 32-byte `V2dDrawCmd` by naming the three former
  reserved words `effect`, `strength`, `time`; close the run when any effect field
  changes, zero effect fields for non-effect programs, and have `V2D_EFFECT_NONE`
  delegate to the normal textured quad (`DrawTexturePro`) so disabling effects costs
  nothing and is pixel-identical by construction. `[measured: full-image hash equal]`
- Hardware verification: render the RT scene inside `BeginDrawing`/`EndDrawing` (the
  texture-mode begin is ignored outside a frame), read back after `EndDrawing`, probe
  fixed pixels and log PASS/FAIL. Avoid the top-left display region where console FPS
  overlay plugins draw (use bottom-left corner probes); place CRT channel-split probes
  on a centred colour strip because barrel warp moves edge boundaries. Test every effect
  at strength 0 (passthrough), 0.5 and 1.0 plus CRT time change; 38/38 probes passed,
  clean shutdown, 7 screenshots at 960×544. Record cost of one full-screen effect quad
  measured 5 µs min/avg CPU call (grade D, process clock, record only).
  `[measured: fw 3.70, build f801be9]`

## Using the effect pass in a real game (S22, Galaga Vita)

- Map existing visual options explicitly onto the fixed `(effect, strength, time)` API:
  OFF = plain `DrawTexturePro`; SOFT (scanlines only) = `V2D_EFFECT_SCANLINES`,
  strength `clamp(scanlineIntensity/35,0,1)`; ARCADE = `V2D_EFFECT_CRT`, strength
  `clamp(0.80*(scanlineIntensity/35)*(0.80+0.20*fx/100),0,1)` with `time=GetTime()`,
  keeping source/dest rects identical so power-scale/shake transforms still apply.
  `[measured: fw 3.70, Galaga Vita]`
- Remove the desktop GLSL path fully (no `LoadShaderFromMemory`/`SetShaderValue`/
  `BeginShaderMode`); keep a compile-time `GALAGA_CRT` switch defaulting to 1 as an
  A/B escape hatch, and log the option values at boot. Remember an existing CMake cache
  keeps the old `GALAGA_CRT=0`; reconfigure with `-DGALAGA_CRT=1`. `[practice]`
- Verify styles with a separate capture build (`GALAGA_CAPTURE_FRAME`/`GALAGA_FRAMES`)
  and autoplay disabled on the title screen so slower styles cannot drift into a
  different animation frame. With device options style 0/1/2, SOFT darkened alternate
  2-screen-row source-texel bands by exactly 0.650 (27,536 nonblack pixels identical
  bbox), while ARCADE produced 1,159 colours with a shrunken warped bbox and channel
  split; all runs ended `shutdown: complete` with no new core dumps. Back up and restore
  the device options file around style tests. `[measured: PCH-1000 fw 3.70]`

- Effect fill cost measured on hardware (S22, 960×544 full screen, default clocks):
  single-tap effects stay 60 fps (16.59–16.61 ms wall), CRT's 3 taps + warp run
  24.28 ms/41.2 fps, and a DESATURATE→RT2→CRT chain runs 30.97 ms/32.3 fps. CPU record
  is only 6–9 µs (359 µs for the chain with RT switch); budget the fragment fill, not
  the record call. `[measured: v2d S22]`
- Chained passes: draw the RT scene, `BeginTextureMode(rt2)` inside the frame, draw
  DESATURATE into `rt2`, `EndTextureMode()`, then draw CRT from `rt2` to the screen.
  Verify each pass with its own probe (red bar grayscale for pass 1, black/warped
  corner for pass 2, centre gray unchanged) and a screenshot; a focused chain-only
  compile switch keeps the hardware run short enough to avoid long-run stall windows.
  `[measured: v2d S22, red (39,39,39), corner (0,0,0), centre (128,128,128)]`

## Low-resolution effect target for scaled 2D games

- Full-screen 960×544 `V2D_EFFECT_CRT` is fill-bound (~24 ms, 39–41 fps at default
  clocks) because its 3 texture taps run over 522k pixels. For a 480×272 game canvas,
  render the effect at 480×272 into a second point-filtered RT, then 2× point-upscale
  with a single-tap blit; keep the same screen-space power/shake dest rect on the final
  blit. Galaga ARCADE went from 24.7 ms/39.3 fps to 16.46–16.58 ms/60.0–60.2 fps with
  the same warped layout (bbox `(72,18)-(795,527)`), audio clean. `[measured: fw 3.70]`
- This needs no new API (`LoadRenderTexture` + `BeginTextureMode` + `v2d_effect_draw`);
  document it as the standard pattern for multi-tap effects on a fractional/small
  canvas. `[practice]`

## Two-sampler transitions and colour grading (S23, measured on PCH-1000 fw 3.70)

- A second fragment sampler needs a second texture-unit state entry:
  `V2dGfxState.texture2/texture2_epoch`, `sceGxmSetFragmentTexture(ctx, 1, texture)`,
  counted in texture switches; validate `uTex` sampler resource 0 and `uTex2` resource
  1 when registering the program, and extend the GXM mock to accept index 1 with its
  own bind count. `uTex`/`uTex2`/`uTransition`/`uTexSize` compiled first try:
  `transition_f` 1868 B and `grade_f` 400 B GXP, cached and re-used. `[measured: S23]`
- The 32-byte `V2dDrawCmd` has room for 4 values per union member; transitions need
  kind + 2 textures + progress + time, so keep the kind in the existing `reserved`
  byte and put `{texture, texture2, progress, time}` in the union (grade uses
  `{texture, brightness, contrast, saturation}`). Growing the command would break the
  S21/S22 layout/invariants. `[practice]`
- Transition shader formulas: FADE `lerp(from,to,progress)`; DISSOLVE deterministic
  `hash(floor(uv*uTexSize))` threshold with exact 0/1 branches; WIPE directions with
  `±0.01` soft edge and exact 0/1 clamping; mix premultiplied RGB/alpha and apply
  `vColor` once. Grade: contrast around 0.5, brightness multiply, luma saturation
  `(0.299,0.587,0.114)`; identity defaults `(1,1,1)`, clamp `[0,2]`, NaN→1. Hardware
  V21 probes: FADE `(128,128,128)→(164,104,84)→(200,80,40)`; dissolve mid
  `4050/8160`; WIPE_LEFT probes `(240,300)=to`, `(720,300)=from`; grade sat0 red
  `(76,76,76)` yellow `(226,226,226)` bg `(90,90,90)`, brightness 0.5 center 64/red
  128, contrast 1.5 bg `(32,80,128)`. `[measured: S23]`
- Fill cost (focused routes 18–22, 300 frames, 3 repeats, default clocks): low-res
  480×272 CRT target + 2× blit `60.2 fps` (`wall` 16.61 ms, `draw` 366 µs incl. RT
  switch, 1,200 draws/4,200 verts); grade `60.3 fps`; transitions `60.2 fps` each
  (`draw` 8 µs, `tex_sw` 600 = 2 unit binds/frame). Full-screen CRT remains ~24 ms;
  use the low-res target pattern for scaled canvases. `[measured: S23]`

## Transitions and grading inside a port (S24)

- Snapshot only on change. Copy the previous scene RT into a point-filtered
  `prevCanvas`/`prev_rt` inside the frame only when the scene/state id changes, then
  composite `prev → current` into a transition RT with `v2d_transition_draw` for the
  0.35 s timer and select that as the presented texture. Steady frames pay nothing;
  Galaga's release log stays `FRAME frames=1800 … draw=16.56 ms` at 60 fps with
  transitions/grade enabled. `[measured: Galaga/Space Invaders, fw 3.70]`
- Composite and grade at the game's logical resolution before CRT/upscale: Galaga
  grades/composites the 480×272 canvas and then runs its S22 low-res CRT; Space
  Invaders composites/grades 960×544 scene RTs. Grade into a separate RT
  (`v2d_grade_draw(present, …, {0.95,1.0,0.35})`) and keep the hit-flash brightness
  pulse separate from pause saturation. Disable the legacy full-black scene fade
  once transitions start so it does not cover the dissolve/fade. `[measured: S24]`
- In Space Invaders the scene RT holds gameplay+HUD+overlays; `set_state()` starts a
  transition snapshot except for pause-related changes (pause cancels an active
  transition and uses grade), and the transition composite is graded if both apply.
  `[measured: S24]`


## User 2D Cg shaders (S25)

- Register a user fragment (and optional vertex) program per slot, lazily create
  fragment programs per blend, and validate the fixed quad vertex contract
  (`aPos`/`aUV`/`aColor`, `uScreen`; fragment `vColor`/`vUV`, samplers `uTex`/`texture0`
  unit 0 and `uTex2`/`texture1` unit 1). Cache compiled stages as
  `user_f_<hash>.gxp`/`user_v_<hash>.gxp` (64 KiB cap); `libshacccg.suprx` must be
  loaded before any direct `SceShaccCg` call. `[measured: S25]`
- Uniform uploads: resolve each named uniform in the fragment/vertex GXP, upload the
  packed non-sampler block with `sceGxmSetUniformDataF` to the reserved VUB/FUB; a
  `float4x4` is one parameter with comp4/arraySize4 (16 floats) and `SetUniformDataF`
  accepts the full component count. Because DataF converts float inputs to the declared
  parameter type, integer/uint uniforms must be stored as numeric floats (exact to
  2^24). `[measured: S25, LL-126/LL-127]`
- Keep the 32-byte draw command by putting the shader slot in `reserved` and
  `{texture, texture2, uniform_offset, uniform_count}` in the union; snapshot uniforms
  at run close into a 16 KiB frame uniform ring, and flush the active run before a
  uniform/texture/location change. Defer program release via the frame fence. `[measured:
  S25, LL-128]`

## 2x logical scaling and PSP lightmaps on v2d RTs (jungle cave port)

- Fixed 960x544 screen with a 480x272 logical game: use a screen-space Camera2D
  (`offset=0, target=0, zoom=2`) for HUD/backdrop/title/lightmap composite and a world
  Camera2D with `offset=(VW*S,VH*S)` and `zoom=ZOOM*2` (e.g. 4.5 at ZOOM 2.25); every
  world point maps to exactly 2x its PSP position. Camera2D transforms all quads
  (sprites, rotated sprites, `DrawTexturePro`, gradients, text glyphs); `floorf` sprite
  placement and 1/ZOOM camera snap stay logical. Verified: 1-logical-px HUD border = 2
  physical px; tile 12 logical = 54 px; art texel 3 px; 60 fps. `[measured: PCH-1000 fw
  3.70, LL-131]`
- `v2d_batch_new_scene()` is called by `gxm_apply_scene_state()` on both
  `BeginTextureMode` and `EndTextureMode`: it zeroes the batch camera/scissor/run and
  resets batch blend to ALPHA (global blend state survives and re-applies on next draw).
  Re-apply the screen camera after `EndTextureMode`; set blends explicitly. `[measured:
  fw 3.70]`
- Premultiplied uploads + ADDITIVE `(ONE, ONE)`: a white-RGB texture with alpha ramp adds
  `alpha*color` (raylib `SRC_ALPHA, ONE` equivalent). Clearing an RT to an opaque ambient
  (alpha 255) keeps it opaque under ONE/ONE additive, so MULTIPLIED (`DST_COLOR,
  1-SRC_ALPHA`) computes `src*dst`. This reproduces the PSP lightmap exactly: 240x136 RT
  (logical/downscale), 64x64 falloff `(1-d)^2`, falloff quads at logical/downscale,
  composite back at (0,0,480,272) logical. One RT switch per frame (display 8 scenes, max
  7 switches; RT scenesPerFrame 2); never nest. Probe: lamp pool lum 237 vs dark 19,
  title torch glow 97 vs dark 25. `[measured: fw 3.70, LL-132]`

## Post-pass scene RT + lightmap RT on v2d (jungle cave polish)

- v2d rejects nested `BeginTextureMode` ("RT: nested BeginTextureMode ignored"): a post
  pass that composites a lightmap mid-scene must call `EndTextureMode()` before binding the
  light RT and resume the scene RT after `EndTextureMode`; the RT's single shared color
  buffer (`scenesPerFrame=2` = GXM scene ring) keeps its contents. `[measured: fw 3.70,
  LL-134]`
- Budget: scene RT begun twice per frame (RT limit 2), light RT once, 3 `rt_switches`
  (limit 7), 4 display scenes (limit 8). While post is active, draw with logical cameras
  (screen zoom 1, world `offset=(VW*S/2,VH*S/2)`, `zoom=ZOOM`); blit 480x272 -> 960x544 at
  2x with `v2d_grade_draw`/`v2d_effect_draw` after `EndTextureMode` (identity camera,
  top-down source rect, no V flip). `STATS avg_ms=16.667 fps=60.00`, `render targets:
  live=0`. `[measured: fw 3.70, LL-134]`
- Additive glow rings at 2x physical resolution are main fill-rate consumers on SGX543:
  the desktop 1.15r third ring + 128x128 texture cost ~6.5 ms and dropped a 60 fps game to
  53 fps; two rings (0.40r, 0.90r@0.28) with the 128 texture fit at 14.34 ms uncapped. A
  vsync-locked `STATS` hides this — build `CAVE_VSYNC=0` + profiling spans. `[measured:
  fw 3.70, LL-135]`
