# GXM 2D effect shader and pixel verification (S21)

**When** you need a native SceGxm post-processing pass for 2D (CRT/scanlines/vignette/
desaturate/pixelate) over a render-target scene, or you are adding a new built-in
fragment program to v2d's fixed shader family and want it verified on hardware.

**Related lessons:** [LL-111](../lessons-learned.md#ll-111--sceshacccg-reserved-keywords-and-uniform-branch-effect-shader),
[LL-112](../lessons-learned.md#ll-112--effect-texel-space-math-pixelate-snapping-and-none-parity),
[LL-113](../lessons-learned.md#ll-113--effect-example-hardware-verification-gotchas),
[LL-114](../lessons-learned.md#ll-114--v20-api-freeze-semver-and-abi-policy).
**Related recipes:** [shacccg-runtime-shader-cache.md](shacccg-runtime-shader-cache.md),
[gxm-render-targets-and-blend-modes.md](gxm-render-targets-and-blend-modes.md),
[vita-screenshot-readback.md](vita-screenshot-readback.md).

## Prerequisites

- A `RenderTexture2D` scene (960×544 RGBA8 here) drawn inside `BeginDrawing`/`EndDrawing`
  and sampled through `v2d_effect_draw` (public) or the internal batch/submit path.
- User-supplied `libshacccg.suprx` for the first run (runtime Cg compile); GXP cache
  lives in `ux0:data/<TITLE>/shaders/`.
- Hardware pixel probes and screenshots (Vita3K can check structure only).

## Steps

### 1. One fragment program with uniform branches (`shaders/effect_f.cg`)

Reuse `quad_v.cg` (positions/UV/colour/`uScreen`) and add a fragment-only program:

```cg
half4 main(half4 vColor : COLOR0, float2 vUV : TEXCOORD0,
           uniform sampler2D uTex : TEXUNIT0,
           uniform float4 uEffect, uniform float4 uTexSize) : COLOR
```

- `uEffect = (kind, strength, time, unused)`; `uTexSize = (source width, height, 0, 0)`.
- Both uniforms are declared in the fragment parameter list and land in the GXM
  **default uniform buffer** (container 14), so `find_default_uniform()` finds them and
  the submit path writes them with `sceGxmReserveFragmentDefaultUniformBuffer` +
  `sceGxmSetUniformDataF(fub, p->u_effect, 0, 4, ...)`.
- Use an if/else chain over `kind` (NONE/SCANLINES/VIGNETTE/CRT/DESATURATE/PIXELATE);
  `NONE`/unknown falls through to `(half4)tex2D(uTex, uv) * vColor`, identical to
  `rgba_f.cg`.
- Do **not** use `row` as an identifier — it is a reserved Cg keyword in SceShaccCg
  (LL-111). Keep math in `float`/`float3` locals and convert once at the end.
- Effect constants used on hardware:
  - SCANLINES: `srow = floor(uv.y * uTexSize.y); odd = step(0.5, frac(srow*0.5)); rgb *= 1 - strength*0.35*odd`.
  - VIGNETTE: `d = uv - 0.5; vig = smoothstep(0.20, 0.95, dot(d,d)*2); rgb *= 1 - strength*0.80*vig`.
  - CRT: barrel `warp = 1 + strength*0.36*dot(cc,cc)` (`cc = uv-0.5`), `inside` via
    `step` on the warped UV, scanlines `strength*0.30`, RGB split
    `split = strength*1.5 / uTexSize.x` (sample R left, G centre, B right), rolling band
    `1 + strength*0.06*sin((suv.y + time*0.25)*6.2831853)`, vignette `strength*0.45`,
    multiply rgb/alpha by `inside`.
  - DESATURATE: `luma = dot(rgb, float3(0.299,0.587,0.114)); rgb = lerp(rgb, float3(luma), strength)`.
  - PIXELATE: `block = 1 + floor(strength*15); cell = floor(px/block)` with `px = uv * uTexSize.xy`;
    snap to a **texel centre** inside the block:
    `q = cell*block + float2(floor(block*0.5) + 0.5)`; clamp `q` to `uTexSize - 0.5`
    and sample `q / uTexSize` (LL-112). `block == 1` reproduces the source exactly.

### 2. Embed and cache the shader

- Add `shaders/effect_f.cg` to `V2D_CG_FILES` and the `tools/embed_shaders.py` argv in
  `src/CMakeLists.txt`; the generated `v2d_builtin_shaders.{c,h}` supplies
  `v2d_cg_effect_f`/`v2d_cg_effect_f_size`.
- Extend the descriptor table in `src/platform/vita/v2d_vita_shader.c`
  (`V2D_SHADER_COUNT` 6→7, entry `{ "effect_f", "effect_f.cg", ..., SCE_GXM_FRAGMENT_PROGRAM }`).
  The existing cache path/hash/tag (`v2d1`) needs no change: first run compiles and
  writes `effect_f_<hash>.gxp`, later runs log `cache hit`.
- Fill the new `V2dGfxShaderSet.effect_f` blob in `v2d__gxm_init` and include it in the
  missing-blob check.

### 3. Register programs and uniforms

In `src/gfx/vita/v2d_gfx_program.c`:

- Extend `s_ids` to 7 and register `effect_f` as id 6; shutdown unregisters
  `sizeof(s_ids)/sizeof(s_ids[0])` entries.
- Validate `uTex` is a sampler at resource index 0 (same as `rgba_f`/`mask_f`), find
  `uEffect`/`uTexSize` with `find_default_uniform` (container 14), and create a fragment
  program for every blend in `k_blend_infos` (all 6 variants, including NONE), storing
  `vp = s_quad_vp`, `u_screen`, `u_tex`, `u_effect`, `u_tex_size`.

### 4. Submit path (`src/gfx/vita/v2d_gfx_submit.c`)

- Treat `V2D_PROG_EFFECT` as a texture program: look up the texture handle and bind it
  (stale handles skip the draw and log once, like RGBA).
- `submit_effect_draw()` sets the program, reserves the **vertex** default uniform
  buffer and writes `uScreen`, reserves the **fragment** default uniform buffer and
  writes `uEffect = {effect, strength, time, 0}` and `uTexSize = {t->width, t->height,
  0, 0}` from the bound `V2dGfxTexture`, sets the vertex stream and draws with the
  static quad IB; counts `draw_calls`/`vertices` like a normal textured run.
- No `sceGxmFinish`, allocation, lock or log on the valid path.

### 5. Batch/API layout (`src/core/v2d_batch.*`, `src/core/v2d_draw.c`)

- `V2dProgramKind` gains `V2D_PROG_EFFECT` (count 5); `program_uses_texture()` includes it.
- Keep the 32-byte `V2dDrawCmd` (`_Static_assert`): `run` becomes
  `{uint32_t texture; uint32_t effect; float strength; float time;}`.
- Add `v2d_batch_set_effect(b, effect, strength, time)`: closes the run when any effect
  field changes; `v2d_batch_set_state` zeroes effect fields when switching to a
  non-effect program; `batch_close_run` writes effect fields only for `V2D_PROG_EFFECT`;
  non-effect commands stay zeroed.
- `v2d_effect_draw()` validates the handle (one-time warnings for invalid/cube), clamps
  `strength` to `[0,1]` (NaN→0), defaults `params == NULL` to `{1,0}`, warns once on an
  out-of-range effect and uses `V2D_EFFECT_NONE`. `NONE` delegates to `DrawTexturePro`
  (normal RGBA/mask textured quad) so callers can disable effects without branching and
  parity is guaranteed by construction. Non-NONE mirrors `DrawTexturePro` geometry
  (source flip/negative sizes, dest sign) with WHITE tint, current blend, painter order,
  and three batch calls: `set_effect` → `set_state` → `set_texture` → fast quad.

### 6. Host and GXM-mock tests

- `tests/test_effect.c` (host total 32): NONE command/vertex byte equality with
  `DrawTexturePro`; effect command fields/vertices/UVs; NULL defaults; strength clamp and
  NaN; float source flips; blend changes; painter order and run splitting on effect,
  params, texture and blend; one-time validation warnings (invalid/cube/unknown effect);
  batch error/tiny ring paths.
- `tests/test_gxm_mock.c`: add `g_effect_f`, expect `without_blend=5`, `with_blend=20`,
  `fp_count=25`; check `u_effect`/`u_tex_size` pointers and container 14; blend info loop
  covers 4 programs; effect run submits and mock getters
  (`gxm_mock_last_effect_uniform`, `gxm_mock_last_tex_size_uniform`) confirm
  `{kind,strength,time,0}` / `{32,32,0,0}` and the effect fragment program.
- Extend `test_frame_alloc` with a `v2d_effect_draw(..., V2D_EFFECT_CRT, &params)` call
  (0 allocator calls).

### 7. Example and hardware verification (`examples/raylib_effects`)

- Build a deterministic 960×544 RT scene: `C_BG` background, 64-px grid, 6 pure colour
  bars (0..159 red, 160..319 green, ...), gray patch (440,240,80,64), 2-px white line
  at x=104..105/y=184..215, red/green split strip at x=420..539/y=360..419, horizontal
  gradient, text, and a moving marker at y=510.
- **Call `BeginTextureMode` inside `BeginDrawing`/`EndDrawing`** (v2d ignores it outside
  a frame; LL-113). Warm up 4 frames, then render one case per frame:
  `DrawTexturePro` reference, `V2D_EFFECT_NONE` (compare full-image FNV-1a hash and
  probes for exact parity), every effect at strength `0/0.5/1.0`, and CRT strength 1
  with `time = 3.0` (roll band +6% at the center patch).
- Read back with `LoadImageFromScreen()` after `EndDrawing()`; probe RGB at fixed
  coordinates and log `FX effect=... strength=... time=... ...`; track PASS/FAIL. Take
  960×544 screenshots with `TakeScreenshot("fx_<effect>.png")` at strength 1.
- Probe map used and measured results (PCH-1000 fw 3.70, default clocks, build
  `v2d-f801be9-20261226T125321Z`, RT texture 960×544; values are R,G,B):
  - center gray patch `(480,272)` and scanline rows `(480,250)` even / `(480,251)` odd:
    scanlines 128 → odd 106 at 0.5, 83 at 1.0 (even unchanged); CRT 0.5/1.0 even
    129/130, odd 110/91.
  - bottom-left corner `(8,536)` background `(64,96,128)` (avoid the top-left FPS plugin
    overlay): vignette 0.5 `(38,58,77)`, 1.0 `(13,19,26)`; CRT both strengths `(0,0,0)`.
  - red bar `(80,60)`: desaturate 0.5 `(165,38,38)`, 1.0 `(76,76,76)`.
  - CRT split strip `(480,390)` (source green, boundary at x=480): 0.5
    `(157,207,0)`, 1.0 `(240,236,0)`; reference `(4,251,0)`.
  - pixelate `(98,196)` / `(110,196)` in block [96..111] and line `(104,196)`
    (background `(64,96,128)`, line white): 0.5 block 8 → all background; 1.0 block 16 →
    A/B/line `(252,253,253)`, previous block `(90,196)` unchanged.
  - CRT time 0 vs 3.0 center patch 128 → 136 (`crt_time_varies`).
- Hardware run results: shader first run compiled **1844 bytes** and wrote
  `ux0:data/VITD00001/shaders/effect_f_CF55D4F4.gxp`; later runs `cache hit ... (1844
  bytes)`. `FX SUMMARY pass=38 fail=0`, `draws=312 vertices=19656 tex_live=2
  tex_bytes=1048576 cdram=5226496/33554432 main=0/8388608`, `shutdown: complete`, no
  new core dumps. Screenshots `fx_none/scanlines/vignette/crt/crt_anim/desaturate/
  pixelate.png` are 960×544.

## Verify

```sh
~/.kimi-code/skills/... # or repo scripts
cmake --preset host && cmake --build --preset host && ctest --preset host
cmake --preset vita && cmake --build --preset vita
python3 scripts/check_vpk.py build/vita/examples/raylib_effects/v2d_effects.vpk
bash scripts/check_release.sh
# deploy: BUILD_DIR=build/vita ./scripts/deploy.sh --no-build \
#   --vpk build/vita/examples/raylib_effects/v2d_effects.vpk --log-wait=25 install
# then grep the log for "FX SUMMARY pass=38 fail=0" and "shutdown: complete"
```

Host evidence at S21: 32/32 tests, including `test_effect` and `test_frame_alloc`
(0 allocator calls with an effect draw); `check_api_docs` 569; ledger 515/630, 30
extensions; 47 VPKs.

## Pitfalls

- `row` is a reserved keyword in SceShaccCg: `expected an identifier but found keyword
  'row'`, `compilation produced no program data`, then GXM init failed and the app
  exited cleanly. Rename to `srow` (LL-111).
- Use a texel **centre** (`+ 0.5`) when snapping pixelate blocks; block centers at
  integer coordinates land on bilinear texel boundaries and blur/mix neighbours
  (LL-112).
- `BEGIN`/`END` texture mode must be inside `BeginDrawing`/`EndDrawing`; calling it
  before `BeginDrawing` logs `BeginTextureMode outside BeginDrawing/EndDrawing ignored`
  and the frame records garbage/zeros (LL-113).
- Probe pixels away from console-side overlays: an FPS plugin writes a white/black
  overlay at the top-left of the display buffer; a corner probe at `(8,8)` read
  `(255,255,255)` in every frame. Use the bottom-left corner `(8,536)` instead.
- CRT barrel warp moves an edge boundary (e.g. red/green bar boundary at x=160) to a
  different screen x at strength 1; put the channel-split probe on a centred strip
  where warp is ~1 (x=480, y=390) rather than on a warped edge.
- `LoadImageFromScreen`/`TakeScreenshot` are blocking and must be called after
  `EndDrawing`; screenshots cost ~1.6 s, so keep them out of timing windows.
- Record cost of one full-screen effect quad: measured `min=5 us avg=5 us` over 17
  calls with `sceKernelGetProcessTimeWide` around the single `v2d_effect_draw` call
  (PCH-1000 fw 3.70, CPU record call only, grade D — submit/GPU fill is separate; the
  effect pass is a single full-screen fragment pass when submitted).
