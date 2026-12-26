# Custom 2D Cg shaders on SceGxm (S25)

**When** a 2D game/library on v2d needs a user-defined shader (tint, palette, wave,
mix, mask, etc.) on the native SceGxm path with the raylib shader API subset added in
v2.2.0.

**Prerequisites**

- v2d 2.2.0+ (`Shader`, `LoadShader*`, `BeginShaderMode`, `SetShaderValue*`).
- The user's own `libshacccg.suprx` at `ur0:data/external/libshacccg.suprx` or
  `ur0:data/libshacccg.suprx` for runtime Cg compilation. If it is missing, shaders
  fail to load and `BeginShaderMode` falls back to the default program (no crash).
- Shader source is **Cg** (not GLSL). An existing desktop GLSL raylib shader must be
  rewritten to the contract below.

**Steps**

1. Write a fragment shader with entry `main` (and optional vertex shader):
   ```cg
   half4 main(half4 vColor : COLOR0, float2 vUV : TEXCOORD0,
              uniform sampler2D texture0 : TEXUNIT0,
              uniform float4 uTint) : COLOR
   {
       half4 c = (half4)tex2D(texture0, vUV);
       return c * vColor * (half4)uTint;
   }
   ```
   - Primary sampler must be named `uTex` or `texture0` (`TEXUNIT0`); it receives the
     current draw texture (a sprite/RT, or the 1×1 white shapes texture for shapes).
     A8 glyph pages sample coverage in `.a`; a text-compatible shader must use
     `t.a` (for example `half4(vColor.rgb * t.a, vColor.a * t.a)`).
   - Secondary sampler (optional) must be `uTex2` or `texture1` (`TEXUNIT1`) and is set
     with `SetShaderValueTexture`.
   - Optional custom vertex shader must declare `aPos`/`aColor` (and optionally `aUV`)
     plus `uniform float4 uScreen`, and output `vPosition : POSITION`,
     `vUV : TEXCOORD0`, `vColor : COLOR0`; otherwise pass `NULL`/empty vertex source to
     use the built-in `quad_v`.
2. Load it:
   ```c
   Shader sh = LoadShaderFromMemory(NULL, fs_cg);
   // or Shader sh = LoadShader("game_vs.cg", "game_fs.cg");
   if (!IsShaderValid(sh)) { /* fallback path */ }
   ```
   User GXP blobs are cached as `<user dir>/shaders/user_f_<hash>.gxp` (and
   `user_v_<hash>.gxp`), max 64 KiB; second boot logs cache hits without compiling.
3. Bind uniform locations and values before drawing:
   ```c
   int loc = GetShaderLocation(sh, "uTint");
   float tint[4] = { 1.0f, 0.5f, 0.25f, 1.0f };
   SetShaderValue(sh, loc, tint, SHADER_UNIFORM_VEC4);
   ```
   Types: `FLOAT/VEC2/VEC3/VEC4`, `INT/IVEC2/IVEC3/IVEC4`,
   `UINT/UIVEC2/UIVEC3/UIVEC4`, plus `SetShaderValueMatrix` for `float4x4` and
   `SetShaderValueTexture` for the secondary sampler. `SetShaderValueV` writes array
   elements (`float uWeights[2]` with count 2). Integer/uint inputs are converted to
   numeric floats internally and become exact ints in the shader up to 2^24.
4. Wrap standard 2D draws in the shader mode:
   ```c
   BeginShaderMode(sh);
   DrawTexturePro(tex, src, dst, (Vector2){0,0}, 0.0f, WHITE);
   DrawRectangle(10, 10, 100, 50, WHITE);
   DrawText("TEXT", 20, 20, 32, WHITE);
   EndShaderMode();
   ```
   `ClearBackground` and the explicit `v2d_effect_draw`/`v2d_transition_draw`/
   `v2d_grade_draw` helpers keep their built-in programs. The active shader resets at
   frame end. `UnloadShader` flushes the batch and defers GPU program release through
   the frame fence.
5. Limits: 16 live shaders, 16 named uniforms per shader, max 16 components per uniform
   (e.g. `float4x4` or 4×vec4), 32 KiB source per stage; 17th location or oversized
   uniform logs once and fails. Uniforms are snapshotted per custom run into the
   16 KiB per-frame uniform ring.

**Verify**

- `examples/raylib_shaders` focused run on PCH-1000 fw 3.70 (build
  `v2d-fe23a10-20261226T175059Z`): **40/40 PASS** (`SHADERS DONE pass=40 fail=0`) —
  default vs identity hash, tint `(255,128,64)`, scalar/array/int updates, int
  `255→255` / `64→64`, matrix `(64,128,0)`, secondary texture `(128,128,255)`, shape
  tint red, file-loaded shader hash, invalid-shader fallback hash, mid-frame
  default→custom→default, custom VS offset old/new probes, A8 text hash; 4 screenshots
  960×544 (`fx_shader_identity/tint/grid/text.png`), cache-hit logs on repeat runs,
  `shutdown: complete`, no new core dumps.
- Bench route 23 `custom_shader` (focused `BENCH_EFFECT_ONLY`, default clocks
  333/222/111/111, 300 frames, 3 repeats): `draw_avg_us` 10/8/9 (median 9),
  `cpu_avg_us` 16602/16607/16574, `wall_avg_ms` 16.625/16.630/16.606, `fps`
  60.1/60.1/60.2, draws 600 / vertices 2100 / tex_sw 300 / prog_sw 600.
- Space Invaders `SPACE_INVADERS_CUSTOM_SHADER=ON`: boot logs `CUSTOM_SHADER active
  (Cg pause/flash)`, 30 s autoplay 60.00 fps, 0 audio errors, clean shutdown;
  `si_paused.png` relative chroma 0.160 vs gameplay 0.441 (matches built-in
  `v2d_grade_draw`). A/B OFF logs `GRADE active` only and also runs 60.00 fps.

**Pitfalls**

- `sceGxmSetUniformDataF` converts float inputs to the declared parameter type; raw
  int bits read as ~0. Store integer/uint uniforms as numeric floats (LL-127).
- Changing a uniform/matrix/texture/location while a shader is active must close the
  current run before mutating the snapshot (LL-128).
- Cg is stricter than GLSL: `row` is reserved; `lerp(half3, half3, float)` is
  ambiguous — cast to `float3`/`half`. Inspect compile diagnostics in the log.
- A8 text under a custom shader needs `.a` coverage; sampling `.rgb` renders black.
- Load/compile custom shaders after `InitWindow`; if you call `SceShaccCg` directly,
  load `libshacccg.suprx` yourself (v2d loads it lazily only when a shader cache miss
  needs compiling). Calling the stubs without the module hangs/aborts (T0 spike).
- Probe example reads: each `LoadImageFromScreen` is a blocking readback. Keep the
  focused run to a few frames (combine tiles per frame and use `ExportImage` on an
  already-captured `Image`) or the console's LL-055 stall state can appear after ~15
  blocking captures (LL-129).
- Don't grade after CRT or add a second CRT pass; custom shader draws follow the
  existing blend/painter order and screen resolution.
