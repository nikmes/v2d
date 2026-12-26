# v2d 2.2.0 release notes

**Native custom 2D shaders — raylib-compatible shader API subset on SceGxm**
(Sprint 25, 2026-12-26). Additive minor release: existing v2.1.1 API and behavior are
unchanged; 4 raylib types and 12 raylib shader functions are added to `include/raylib.h`
for a 2D **Cg** shader subset compiled at runtime by `SceShaccCg`.

- **Surface:** 34→35 host tests, 571→583 documented public functions, raylib ledger
  515/630→527/630 (103 absent, 19 types absent), v2d native extensions unchanged at
  32, default VPKs 47→48 (`examples/raylib_shaders`), bench route windows 27→28
  (route 23 `custom_shader`).
- **Not GLSL:** shader source is Cg for `SceShaccCg`; existing desktop GLSL raylib
  shaders must be rewritten to the 2D Cg contract (`docs/recipes/gxm-custom-2d-shaders.md`).

## Highlights

### Public shader API (`include/raylib.h`)

- Types: `Shader { unsigned int id; int *locs; }`, `ShaderLocationIndex` (32 entries),
  `ShaderUniformDataType`, `ShaderAttributeDataType`, `RL_MAX_SHADER_LOCATIONS` (32).
- Functions with baseline signatures: `LoadShader`, `LoadShaderFromMemory`,
  `IsShaderValid`, `UnloadShader`, `BeginShaderMode`, `EndShaderMode`,
  `GetShaderLocation`, `GetShaderLocationAttrib`, `SetShaderValue`, `SetShaderValueV`,
  `SetShaderValueMatrix`, `SetShaderValueTexture`.
- Lifecycle/limits: 16 live shaders; `Shader.locs` is a 32-int heap array initialized
  to -1 (freed by `UnloadShader`); 16 named uniform locations per shader; up to 16
  scalar components per uniform (arrays, `float4x4` matrices via
  `SetShaderValueMatrix`); 32 KiB source per stage; 64 KiB GXP cache blob. Invalid
  handles/locations/types warn once and are ignored; `BeginShaderMode` with an invalid
  shader falls back to the default program; double/invalid unload is safe.
- `BeginShaderMode` applies to standard 2D quad draws (shapes, `DrawTexture*`,
  `DrawText*`, render-target draws) and resets at `EndShaderMode` or frame end;
  `ClearBackground` and the explicit `v2d_effect_draw`/`v2d_transition_draw`/
  `v2d_grade_draw` helpers keep their own programs. `EndShaderMode`/invalid shader
  restores the default path; mid-frame default→custom→default switching is verified.
- `SetShaderValueTexture` binds the secondary sampler (`uTex2`/`texture1 : TEXUNIT1`);
  the primary sampler (`uTex`/`texture0 : TEXUNIT0`) is always the current draw texture.

### Cg contract and runtime compilation

- Fragment entry `main(half4 vColor : COLOR0, float2 vUV : TEXCOORD0, ...) : COLOR`;
  optional custom vertex shader must declare `aPos`/`aColor` (and optionally `aUV`),
  `uniform float4 uScreen`, and output `vPosition`/`vUV`/`vColor`; omit/NULL vertex
  uses built-in `quad_v`. A8 glyph pages sample coverage in `.a` (mask-style shader
  `half4(vColor.rgb*t.a, vColor.a*t.a)` matches the default text output hash).
- User GXP blobs are cached under the user shader directory as
  `user_f_<hash>.gxp` / `user_v_<hash>.gxp` (FNV-1a of source + user tag + stage type);
  repeat boots log `cache hit` and skip compilation. Missing `libshacccg.suprx` or
  compile errors return an invalid shader (diagnostics logged), affecting only that
  shader; built-in initialization stays unchanged.
- Integer/uint uniforms are converted to numeric floats in core because GXM's
  `sceGxmSetUniformDataF` converts float inputs to the declared parameter type (raw
  int bits would read as 0); exact up to 2^24.

### Pipeline and performance

- `V2D_PROG_CUSTOM = 7` (`V2D_PROG_COUNT = 8`) keeps `V2dDrawCmd` at 32 bytes:
  `reserved` = custom slot and union `u.custom { texture, texture2, uniform_offset,
  uniform_count }`. Uniforms are packed per run (non-sampler locations, align-4
  floats) into a 16 KiB per-frame uniform ring; fixed program/fragment counts stay
  7/30/37. Changing a uniform/matrix/texture/location while active flushes the current
  run before mutating the snapshot. No allocation, locks or file I/O in the frame path
  (`test_frame_alloc`: 0 allocator calls with custom texture/shape/text draws).
- GXM layer: 16 custom program slots, default `quad_v` or custom vertex program with
  the fixed stride-12 attributes, lazy fragment programs per blend, resolved
  vertex/fragment uniform parameters, unit-0/1 sampler binds, deferred program release
  via the frame fence (no `sceGxmFinish` in the frame path).
- Bench route 23 `custom_shader` (full-screen 960×544 single-tap Cg shader with
  `uTint`; focused `BENCH_EFFECT_ONLY`, 300 frames, default clocks 333/222/111/111,
  build `v2d-fe23a10-20261226T175838Z`, 3 clean repeats): `draw_avg_us` 10/8/9
  (median 9), `cpu_avg_us` 16602/16607/16574, `wall_avg_ms` 16.625/16.630/16.606,
  `fps` 60.1/60.1/60.2, draws 600 / vertices 2100 / tex_sw 300 / prog_sw 600; at
  444/222/222/166 clocks 5/6/6 µs and 60.2 fps.

### Hardware validation (PCH-1000 fw 3.70, default clocks unless noted)

- `examples/raylib_shaders` focused run (build `v2d-fe23a10-20261226T175059Z`):
  **40/40 probes PASS** (`SHADERS DONE pass=40 fail=0`) — identity vs default hash,
  tint `(255,128,64)`, scalar float/array/int, int `255→255` and `64→64`, matrix
  `(64,128,0)`, secondary texture `(128,128,255)`, shape tint red, file-loaded shader
  hash, invalid-shader fallback hash, mid-frame switching, custom VS offset old/new,
  A8 text hash. 4 screenshots 960×544 (`fx_shader_identity.png`, `fx_shader_tint.png`,
  `fx_shader_grid.png`, `fx_shader_text.png`), 8 frames / 10.06 s (blocking readback),
  cache-hit logs on repeat runs, `shutdown: complete`, no new core dumps.
- Space Invaders (`~/vita-work/space-invaders-v2d`, `VINV00001`) default
  `SPACE_INVADERS_CUSTOM_SHADER=ON` (build `v2d-fe23a10-20261226T180204Z`): boot log
  `CUSTOM_SHADER active (Cg pause/flash)`, 30 s autoplay+shots `GAME_EXIT frames=1367
  elapsed=30.02 fps=60.00 score=190 xruns=0 stream_underruns=0 clipped=0 tex_live=4`,
  `shutdown: complete`; `si_paused.png` relative chroma 0.160 vs gameplay 0.441,
  bright max 113.1 vs 175.3 (matches built-in grade). A/B
  `SPACE_INVADERS_CUSTOM_SHADER=OFF` (build `…T180348Z`) logs `GRADE active` only and
  runs `GAME_EXIT frames=1476 elapsed=30.03 fps=60.00`, clean shutdown.
- Release gate: `check_release.sh` green (35 tests, 583 documented functions, ledger
  527/630 + 32 extensions, 48 VPKs, bench self-test); Galaga/Space Invaders release
  VPKs rebuilt against v2.2.0 (`check_vpk.py` 0 errors/0 warnings); tag `v2.2`.

### Docs, recipe, lessons and skill

- Recipe `docs/recipes/gxm-custom-2d-shaders.md` (Cg contract, compile/cache, uniforms,
  samplers, probes, pitfalls); LL-126..LL-129 (GXP metadata/cache, DataF int conversion,
  32-byte command + uniform ring, readback budget/fill cost/port validation).
- `docs/api.md` (`Shaders` section, counts 527/630, absent 103/94, 583 functions),
  `docs/api-stability.md` (S25 additive raylib surface), regenerated ledger
  (`docs/raylib-compat-ledger.md`), `docs/hardware.md` S25 section, `docs/design.md`
  D-076/D-077, README/index/plan/sprints, Space Invaders README option row.
- `psvitadeveloper` skill (`SKILL.md` + `gxm-renderer`, `raylib-compat-and-testing`,
  `profiling-and-benchmarking`, `release-and-publish`) updated and installed
  (`scripts/install_skill.sh`, repo and installed copies match).

## Known limitations / not verified

- Shader source is Cg, not GLSL; 2D contract only (fixed vertex stream, two samplers,
  no arbitrary attributes/3D materials/compute/geometry/tessellation). Integer uniform
  values are float-converted (exact to 2^24). Arrays/matrices are limited to 16
  components per uniform and 16 uniform locations per shader.
- `libshacccg.suprx` remains required for compiling new user shaders (cached GXP blobs
  work only for previously compiled sources). Calling `SceShaccCg` before loading the
  module hangs; use the public API after `InitWindow`.
- Long screenshot-heavy probe runs can hit the console's LL-055 stall state; the
  focused example batches probes into 8 frames and exports screenshots from already
  captured images. The hardware evidence was collected on the PCH-1000 (fw 3.70);
  Vita3K was not used for speed/pixel claims.
