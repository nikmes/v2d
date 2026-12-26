# Sprint 25 — Native custom 2D shaders (raylib-compatible subset)

> Status: done (2026-12-26) · Depends on: S24 (v2.1.1) · Deliverable:
> user-defined 2D Cg shaders through a raylib-compatible `Shader` /
> `BeginShaderMode` / `SetShaderValue` subset on native SceGxm, runtime-compiled with
> GXP cache, verified by host/mock tests and hardware pixel probes, integrated in the
> Space Invaders port, and released as additive minor v2.2.0

## Goal

Close the last major 2D capability gap: today v2d ships only its fixed built-in
programs (`effect_f`/`transition_f`/`grade_f` etc.), with no way for a game to supply
its own shader. Add a native SceGxm custom-shader path with a **raylib-compatible
function signature subset**:

- `LoadShader` / `LoadShaderFromMemory` compile user **Cg** vertex/fragment programs
  with `SceShaccCg` (the same runtime compiler already used for built-ins), cache the
  GXP blobs under the user data directory, and fall back cleanly when compilation or
  `libshacccg.suprx` is unavailable.
- `BeginShaderMode` / `EndShaderMode` apply a custom shader to subsequent 2D draws
  (shapes, textures, text, render-target draws); `GetShaderLocation` /
  `SetShaderValue` / `SetShaderValueV` / `SetShaderValueMatrix` /
  `SetShaderValueTexture` bind uniforms and a second sampler; `IsShaderValid` /
  `UnloadShader` manage lifetime.
- Keep the 32-byte `V2dDrawCmd`, frame-path no-allocation rule, painter's order and
  the existing fixed shader table intact; extend the batch with a custom run whose
  uniform values are snapshotted per run from a fixed per-frame uniform ring.
- Prove the feature with a focused host/GXM-mock test suite, a new `raylib_shaders`
  example with deterministic pixel probes + screenshots, a new bench route, and a real
  port integration (Space Invaders pause/flash grade rendered by a user Cg shader).
- Release as additive minor **v2.2.0** with recipe/LL/skill updates.

## Scope / non-goals

- **In scope:** public types/enums/constant (`Shader`, `ShaderLocationIndex`,
  `ShaderUniformDataType`, `ShaderAttributeDataType`, `RL_MAX_SHADER_LOCATIONS`) and the
  12 raylib shader functions listed above in `include/raylib.h`; a portable custom
  shader registry/uniform state, Vita Cg compile + user GXP cache, GXM custom program
  registration (fixed quad vertex layout, fragment programs per blend), custom submit
  with uniform upload and sampler unit 1, invalid-shader/uniform fallback; host tests
  and GXM mock extensions; `examples/raylib_shaders` (+1 default VPK); bench route 23;
  Space Invaders `SPACE_INVADERS_CUSTOM_SHADER` integration; docs/api/ledger/stability,
  recipe, LL, skill, release notes v2.2.0.
- **Non-goals:** GLSL/OpenGL/GLES shader source compatibility (raylib desktop GLSL
  shaders do not compile unchanged — v2d shaders are Cg for `SceShaccCg`); 3D
  shaders/materials/models/VR/automation; arbitrary vertex formats or attribute
  layouts beyond the fixed 2D quad stream (`aPos`/`aUV`/`aColor`); multiple render
  targets, geometry/tessellation/compute; per-draw material maps; extra built-in
  shader blobs or changing the pixel output of existing effect/transition/grade paths;
  replacing Galaga's S23/S24 grade; public API for offline shader compilation; solving
  the console LL-055 stall state; new `v2d.h` extensions beyond the raylib subset.
- **Scope guard:** additive minor **2.2.0**; host tests 34→35 (new `test_shader` plus
  mock/frame-alloc extensions, no other test count changes); documented public
  functions 571→583 (+12); raylib ledger implemented 515/630→527/630, absent 115→103
  (3D/shaders/VR/automation category 106→94), absent types 23→19; v2d native
  extensions stay 32; default VPKs 47→48; bench route windows 27→28; fixed shader
  blobs stay 9 and fixed fragment programs stay 37; `V2dDrawCmd` stays 32 bytes.

## Baseline and verified survey (2026-12-26, tag v2.1.1)

- **v2.1.1 state:** 34 host tests, 571 documented public functions, ledger 515/630 +
  32 v2d extensions, 47 default VPKs, 27 bench route windows, 9 fixed shader blobs /
  7 fixed program kinds / 37 fragment programs; API freeze policy in
  `docs/api-stability.md` allows additive minor releases.
- **Headers:** `include/raylib.h` has no `Shader` type and none of the shader API
  functions; `include/v2d.h` has 32 native extensions only. `Matrix` already exists in
  `include/raylib.h`. Gap: the ledger lists the 12 shader functions absent
  (`LoadShader`, `LoadShaderFromMemory`, `IsShaderValid`, `UnloadShader`,
  `BeginShaderMode`, `EndShaderMode`, `GetShaderLocation`, `GetShaderLocationAttrib`,
  `SetShaderValue`, `SetShaderValueV`, `SetShaderValueMatrix`,
  `SetShaderValueTexture`) plus types `Shader`, `ShaderLocationIndex`,
  `ShaderUniformDataType`, `ShaderAttributeDataType`; `RL_MAX_SHADER_LOCATIONS` is
  only referenced in the baseline comment (`Shader.locs` is `int *` length 32 in the
  32-entry `ShaderLocationIndex` baseline).
- **Shader provider (`src/platform/vita/v2d_vita_shader.c`, 355 lines):** fixed
  `V2dShaderDesc k_shaders[9]` table compiled at boot through `SceShaccCg` (module
  loaded from `ur0:data/external/libshacccg.suprx` / `ur0:data/libshacccg.suprx`,
  `sceShaccCgCompileProgram`, `SCE_SHACCCG_PROFILE_VP/FP`, entry `main`, cache tag
  `V2D_SHADER_CACHE_TAG 0x76326431` ("v2d1"), GXP max 64 KiB, cache under
  `V2D_SHADER_DIR` = `<user dir>/shaders/<name>_<fnv1a(src+tag)>.gxp`, type/size
  validation, cache hit/miss logs). `v2d__shaders_init()` fails boot if any built-in
  blob is missing; nothing dynamic is exposed. `v2d_vita_gxm.c` passes the 9 blobs
  through `V2dGfxShaderSet` to `v2d__gfx_programs_init()`.
- **GXM program layer (`src/gfx/vita/v2d_gfx_program.c`, 462 lines):**
  `V2dGfxShaderSet` has 9 fixed pointers; `s_ids[9]` are patcher registrations;
  `s_programs[V2D_PROG_COUNT][V2D_BLEND_COUNT]` holds patched vertex/fragment
  programs and named parameters (`u_screen`, `u_clear_color`, `u_tex`, `u_tex2`,
  `u_effect`, `u_transition`, `u_grade`, `u_tex_size`); every fixed fragment program
  is created for all 6 blends (37 total). `v2d_gfx_submit.c` dispatches by
  `V2dProgramKind` and reserves vertex/fragment default uniform buffers
  (`sceGxmReserve*DefaultUniformBuffer` + `sceGxmSetUniformDataF`); `V2dGfxState`
  caches one program and two texture units (`texture` unit 0, `texture2` unit 1 via
  `v2d__gfx_state_set_texture2`).
- **2D vertex/fragment contract:** `shaders/quad_v.cg` takes `aPos` (S16x4 fixed
  point pixels), `aUV` (F16), `aColor` (U8x4 premultiplied), uniform
  `float4 uScreen = (2/w, -2/h, -1, 1)`, and outputs `vPosition`, `vUV : TEXCOORD0`,
  `vColor : COLOR0`. `k_quad_attrs` binds offsets 0/4/8, stride 12. Fragment programs
  take `half4 vColor : COLOR0`, `float2 vUV : TEXCOORD0`, `half4 main(...) : COLOR`;
  built-in `rgba_f` samples `uTex : TEXUNIT0`, `mask_f` uses `t.a` for A8 glyph
  atlases, `transition_f` binds `uTex2 : TEXUNIT1`.
- **Batch/command (`src/core/v2d_batch.{h,c}`, 672 lines):** `V2dProgramKind` 0–6
  (SOLID/CLEAR/RGBA/MASK/EFFECT/TRANSITION/GRADE, count 7); `V2D_BLEND_COUNT 6`;
  `V2dDrawCmd` is 32 bytes (header 16 bytes + 16-byte union: `clear_color`,
  `scissor`, `run`, `trans`, `grade`; `reserved` byte currently only used for
  transition kind; `_Static_assert(sizeof==32)`). `V2dBatch` keeps the active
  program/texture/effect/transition/grade fields and closes runs on state change;
  ring reset per frame; `program_uses_texture()` gates texture binding.
  `v2d_draw.c` has `v2d__blend_state` and no shader-mode state.
- **Tests/tools:** 34 host tests including `test_gxm_mock` (702 lines; expects
  `vp_count=2`, `without_blend=7`, `with_blend=30`, `fp_count=37`, checks uniforms,
  texture unit 1, transition/grade submits); GXM mock (`tests/gxm_mock/`, 1016 lines)
  knows fixed programs, `uEffect`/`uTransition`/`uGrade`/`uTex2`, sampler resource 0/1
  and default uniform containers (14); `tests/test_frame_alloc.c` checks zero frame
  allocations. `examples/bench_suite` default 27 route windows; focused
  `-DBENCH_EFFECT_ONLY=ON` accepts routes 11–22 via `bench_route.txt`. Hardware tools:
  PCH-1000 fw 3.70 at `192.168.0.109`, VitaCompanion FTP 1337 / cmd 1338; long loops
  can hit the LL-055 stall state, so use focused runs; never reboot/destroy; the
  console currently has the 2.1.1 release VPKs installed (Galaga running).

## Pinned decisions (2026-12-26, D-076)

### S25-T0 — `SceShaccCg` custom-shader spike (go/no-go first)

- Build a throwaway focused probe (reuse `examples/raylib_effects` skeleton or a
  temporary `examples/raylib_shaders` shell) that compiles a minimal custom Cg pair on
  PCH-1000 using the existing provider code path:
  - fragment: `half4 main(half4 vColor : COLOR0, float2 vUV : TEXCOORD0, uniform
    sampler2D uTex : TEXUNIT0, uniform float4 uTint) : COLOR` multiplying the texture
    sample by `vColor` and `uTint`;
  - vertex: the pass-through `quad_v` contract (throws in a custom `vs.cg` with a
    second uniform such as `float4 uOffset` and/or a matrix uniform and array uniform
    to inspect layout).
- Enumerate the resulting GXP parameters with `sceGxmProgramGetParameterCount` /
  `sceGxmProgramGetParameter` / `...GetCategory/GetType/GetComponentCount/GetArraySize/
  GetResourceIndex/GetContainerIndex`; record how Cg scalar/vec4/mat4/array uniforms
  appear in the fragment and vertex default uniform buffers, and verify uploads with
  `sceGxmReserveFragmentDefaultUniformBuffer` / `...VertexDefaultUniformBuffer` +
  `sceGxmSetUniformDataF(fub, param, 0, count, values)` for multiple uniforms in one
  draw. Verify `sceGxmShaderPatcherRegisterProgram` + `CreateVertexProgram` with the
  fixed `aPos`/`aUV`/`aColor` descriptors + `CreateFragmentProgram` for a custom vs
  and all 6 blends; verify a textured quad/shape draw and an A8 text draw under the
  custom fragment program; verify compile failure (bad Cg) and missing
  `libshacccg.suprx` return invalid without crashing; verify cache hit on second boot.
- Record the exact parameter/upload rules and any Cg subset limits in the recipe
  draft. **Go/no-go:** if arbitrary user Cg cannot be runtime-compiled/uploaded as
  needed, stop and revise T1–T4 to an offline-GXP-blob workflow before writing the
  public API (same raylib signatures, source inputs treated as precompiled blobs where
  needed); otherwise continue with runtime Cg as primary.
- Acceptance: focused hardware run clean (no core dumps, `shutdown: complete`), probe
  pixels match `texture * vColor * uTint`, parameter table and GXP sizes logged; no
  public API changes required to finish the spike.

### S25-T1 — Public API, portable shader registry and batch command

- Add to `include/raylib.h` (signatures exactly matching the 6.5-dev baseline):
  - types `Shader { unsigned int id; int *locs; }`, `ShaderLocationIndex` (32 entries,
    same order/values as baseline), `ShaderUniformDataType` (13 entries),
    `ShaderAttributeDataType` (4 entries), and `#define RL_MAX_SHADER_LOCATIONS 32`;
  - functions `LoadShader`, `LoadShaderFromMemory`, `IsShaderValid`, `UnloadShader`,
    `BeginShaderMode`, `EndShaderMode`, `GetShaderLocation`,
    `GetShaderLocationAttrib`, `SetShaderValue`, `SetShaderValueV`,
    `SetShaderValueMatrix`, `SetShaderValueTexture`.
- Semantics:
  - `Shader.id` is a nonzero generation handle into a fixed table of **16** live custom
    shaders (`{0,NULL}` = invalid, safe everywhere); `Shader.locs` is a heap array of 32
    ints initialized to -1 (freed by `UnloadShader`; layout matches raylib).
  - `LoadShader(fsFileName)` / `LoadShader(vsFileName, fsFileName)`: fragment source is
    required; `vsFileName == NULL` or `""` uses the built-in `quad_v`; file sources are
    read through the existing file helpers (max 32 KiB per stage); failure logs one
    clear message and returns `{0,NULL}`. `LoadShaderFromMemory(vsCode, fsCode)` reads
    source strings with the same limits/rules (NULL/empty `vsCode` = default `quad_v`).
    Both mint a live handle on success (same source may be loaded more than once;
    GXP cache is shared by content hash); >16 live shaders returns invalid with one
    warning.
  - Source contract is **Cg**: fragment entry `main` with `vColor : COLOR0`,
    `vUV : TEXCOORD0`, optional primary sampler named `uTex` or `texture0` bound to
    TEXUNIT0 (current draw texture), optional secondary sampler named `uTex2` or
    `texture1` bound to TEXUNIT1, returning `half4`; optional vertex shader entry
    `main` with attributes `aPos`, `aUV`, `aColor`, uniform `float4 uScreen`, outputs
    `vPosition : POSITION`, `vUV : TEXCOORD0`, `vColor : COLOR0`. A supplied fragment
    without a primary sampler is allowed (untextured); a supplied custom vertex shader
    missing a required attribute/output is rejected. Document that A8 glyph atlases
    sample alpha via `t.a` (text under a custom shader must use the alpha channel).
  - `GetShaderLocation(shader, uniformName)`: returns a stable location index 0..31
    and records it in `locs`/internal map, or -1 for invalid handle/NULL/unknown name.
    Up to **16** named uniforms per shader; a 17th returns -1 with one warning.
    `GetShaderLocationAttrib(shader, attribName)` recognizes the fixed attributes
    `aPos`/`aUV`/`aColor` (and returns their `SHADER_LOC_VERTEX_*` slot) and -1
    otherwise; there is no user attribute layout.
  - Uniform storage: per shader, 16 slots of `float4` (components beyond the declared
    type are zeroed); types map `FLOAT/VEC2/VEC3/VEC4/INT/IVEC*/UINT/UIVEC*` to 1–4
    components, `SAMPLER2D` to a texture handle for the secondary sampler, and
    `SetShaderValueMatrix` writes 16 floats (4 float4 rows) to a mat4 uniform.
    `SetShaderValue` validates handle/loc/type against the Cg parameter (mismatch logs
    once and is ignored); `SetShaderValueV` accepts `count` 1..arraySize (clamped/
    rejected with one warning), `SetShaderValueTexture` stores the secondary texture
    handle (id 0 clears it; caller owns lifetime; stale handles are skipped like the
    existing texture lookup). `SetShaderValue*` on an active custom shader closes the
    current batch run so the snapshot is consistent.
  - `BeginShaderMode(shader)` sets the active custom shader for subsequent 2D quad
    draws (shapes, textures, text, render-target draws; `ClearBackground` stays
    unaffected); invalid/zero shader logs once and leaves the default path;
    `BeginShaderMode` replaces any active custom shader (not stacked);
    `EndShaderMode()` resets to the default path; the active shader resets at frame
    end. `UnloadShader` invalidates the handle, frees `locs`, and releases GPU
    resources via the existing frame-fence/deferred-free path; invalid or double
    unload is a safe no-op. `IsShaderValid` returns false for invalid/stale handles.
- Portable core `src/core/v2d_shader.{h,c}` owns handles, generation checks, location
  map, uniform values and active-shader state; `src/core/v2d_batch.*` gains
  `V2D_PROG_CUSTOM = 7` (so `V2D_PROG_COUNT = 8`; fixed programs remain 0–6 and the
  fixed program/fragment counts stay 37). Keep `V2dDrawCmd` at 32 bytes:
  `program = V2D_PROG_CUSTOM`, `reserved = custom shader slot (0..15)`, union member
  `u.custom { uint32_t texture; uint32_t texture2; uint32_t uniform_offset;
  uint32_t uniform_count; }` (16 bytes). `program_uses_texture()` includes CUSTOM.
  Uniform snapshots are written to a fixed **16 KiB per-frame uniform ring** (from the
  frame arena) when a custom run closes; layout is `float4 uniform_count` values in
  shader uniform-slot order (all active slots, default 0); ring overflow closes the
  run/skips the custom draw with one warning and never allocates in the frame path.
  `v2d_batch_set_custom_shader(slot, texture2)` / `v2d_batch_set_state(CUSTOM, blend)`
  integrate with existing run splitting; `v2d_draw.c` exposes the active custom shader
  to all draw entry points.
- Acceptance: headers compile in host/Vita builds; public API docs completeness updated
  to 583 functions; ledger recomputed (527 implemented, 103 absent, types absent 19);
  `test_shader` covers handles/locs/uniform validation/run splitting; `test_frame_alloc`
  zero allocations with custom draws; no fixed shader/behavior change.

### S25-T2 — GXM custom programs, submit, samplers and fallback

- Platform compile/cache (`src/platform/vita/v2d_vita_shader.c`): refactor the Cg
  compile path so it accepts a stage name/source/type instead of only the fixed table.
  User cache files `user_v_<hash>.gxp` / `user_f_<hash>.gxp` under `V2D_SHADER_DIR`,
  keyed by FNV-1a of stage source + type + a separate user cache tag; max 64 KiB and
  GXM type validation; cache hit logged without compiling. Missing `libshacccg.suprx`
  or compile diagnostics return NULL (invalid shader), never crash; cache write
  failures are non-fatal. Fixed `k_shaders[9]` init path is unchanged and still boot-
  critical.
- GXM program layer (`src/gfx/vita/v2d_gfx_program.c`, `v2d_gfx_submit.c`,
  `v2d_gfx.h`): add a dynamic custom table (16 slots, generation checked) holding:
  - registered vertex program: reuse `s_quad_vp` when the shader uses default `quad_v`,
    otherwise create from the custom VS GXP with the fixed `k_quad_attrs` descriptors
    (stride 12) after verifying `aPos`/`aUV`/`aColor` exist;
  - fragment programs lazily created per used blend (up to 6, using the matching VS
    GXP) and released on unload; program lookup for `V2D_PROG_CUSTOM` takes slot+blend;
  - resolved parameter pointers for `uScreen` (vertex), primary sampler (`uTex`/
    `texture0`), secondary sampler (`uTex2`/`texture1`), and up to 16 uniform
    parameters with their stage (vertex/fragment), component count and array size
    determined by the T0 rules; uniform names/values stay in the portable registry.
  - Submit custom draw: set program, reserve VUB/FUB once, write `uScreen` for vertex
    programs, upload the snapshot's `float4` values for each resolved uniform to the
    correct stage buffer(s) (`sceGxmSetUniformDataF`), bind primary texture at unit 0
    and secondary texture at unit 1 (when declared and set), draw with the active blend;
    invalid/stale slots skip the draw with one warning. Native SceGxm only, no GL/GLES
    or vitaGL symbols.
  - GXM state cache: reuse program/texture/texture2 caching; count program/texture
    switches in existing stats (custom draws count as draws/vertices).
- Unload path releases patched fragment programs/vertex programs and patcher
  registrations after the GPU fence (deferred-free), clears the slot/generation; no
  `sceGxmFinish` added to the frame path.
- Acceptance: GXM mock extended and `test_gxm_mock` green (fixed counts unchanged:
  `vp_count=2`, `without_blend=7`, `with_blend=30`, `fp_count=37`; new custom counters
  verify registration, 6-blend lazy creation, uniform upload order/offsets, unit-1
  sampler bind, program/texture switch counts, invalid-slot fallback); a focused
  hardware smoke draws a tinted textured quad and an A8 text run through a custom
  shader with expected probe pixels; unload/fallback clean, no core dumps.

### S25-T3 — Example, pixel probes and benchmark route

- Add `examples/raylib_shaders` (new default VPK; title allocated like other examples,
  e.g. `V2DS00001`; 48 default VPKs) with embedded Cg source strings and a deterministic
  scene (procedural textures + shapes + text) and focused
  `-DV2D_SHADERS_ONLY=ON` mode for short hardware runs (like S23's V21 mode):
  - probes: default rendering vs identity custom shader (identical pixels); vec4 tint
    uniform expected channel multiplication; float uniform threshold/step; array
    uniform via `SetShaderValueV(count=2)`; matrix uniform via `SetShaderValueMatrix`
    (e.g. UV/colour transform with known result); secondary texture via
    `SetShaderValueTexture` + `texture1`/`uTex2` sampler; custom vertex shader
    (pass-through equivalence with `quad_v`, and a known transform uniform); A8 text
    drawn under a mask-style custom fragment (alpha probe); `LoadShader` from a Cg
    file written under the user dir; invalid Cg source returns invalid shader and
    `BeginShaderMode` fallback draws identical default pixels; unload/double-unload
    and `IsShaderValid`; `EndShaderMode` restores the default path; shader switching
    mid-frame (default → custom → default) produces expected probes.
  - screenshots (`fx_shader_identity.png`, `fx_shader_tint.png`,
    `fx_shader_texture2.png`, `fx_shader_text.png`, etc.) 960×544; log
    `SHADER PASS <name>` / `SHADER FAIL <name>` lines; clean shutdown; no new core
    dumps; second boot logs cache hits for user GXP files.
- Add bench route **23** `custom_shader`: full-screen 960×544 single-tap custom Cg
  shader (tint/mix over a deterministic source RT, equivalent cost class to `grade`)
  to the default suite (27→28 route windows); focused `-DBENCH_EFFECT_ONLY=ON` accepts
  routes 11–23; run 3 clean repeats on PCH-1000 default clocks, record
  `draw_avg_us`/`cpu_avg_us`/`wall_avg_ms`/`fps`/draws/vertices/`prog_sw`/`tex_sw`
  (expected single-tap ~60 fps; document any program-switch difference vs grade).
- Acceptance: host `ctest` 35/35; hardware example focused probes all PASS +
  screenshots 960×544; bench 3-repeat medians recorded; clean shutdown, no new core
  dumps; `check_vpk.py` 0/0 for the new example.

### S25-T4 — Space Invaders custom-shader integration

- Add `SPACE_INVADERS_CUSTOM_SHADER` (default ON) to `space-invaders-v2d`: embed a
  Cg fragment shader equivalent to the S24 pause/flash grade (uniforms
  `uParams = {brightness, saturation, mix?}` or separate `uBrightness`,
  `uSaturation`, `uFlash`; `texture0` primary sampler; optional gamma/warm flash),
  load once at boot with `LoadShaderFromMemory(NULL, fs)`; when valid, render the
  paused/flash frame into the existing scene/fx RT using `BeginShaderMode(shader)` +
  `DrawTexturePro(present, full, full, ...)` + `EndShaderMode()` instead of
  `v2d_grade_draw`; if invalid fall back to the existing `v2d_grade_draw` path.
  Boot log `CUSTOM_SHADER active (Cg pause/flash)` or `CUSTOM_SHADER unavailable;
  using GRADE`; optional compile-time OFF restores `v2d_grade_draw` for A/B.
- Keep autoplay/per-second `GAME` lines/state screenshots (`si_paused.png` etc.),
  transitions, SFX and high-score intact. Acceptance: hardware 30 s autoplay+shots
  run (and 60 s if clean) at 60 fps, `xruns/underruns/clipped=0`, `tex_live` flat,
  `shutdown: complete`, no core dumps; `si_paused.png` probes show desaturation
  matching the built-in grade (relative chroma ≈0.16 vs gameplay ≈0.44; brightness
  ≈11 vs ≈21) with identical layout; log confirms the custom shader path; A/B
  `SPACE_INVADERS_CUSTOM_SHADER=OFF` still 60 fps; release VPK `check_vpk.py` 0/0.

### S25-T5 — Docs, recipe, lessons, skill and v2.2.0 release

- Add recipe `docs/recipes/gxm-custom-2d-shaders.md` (Cg 2D contract, SceShaccCg
  compile/cache workflow, uniform layout/upload rules from T0, 32-byte custom command
  + uniform-ring snapshot pattern, sampler unit 0/1 contract, fallback, probes and
  pitfalls) and link it from the recipes README.
- Add LL entries for the spike's parameter/upload findings, the custom-run/uniform
  ring and fixed command layout, the A8 text alpha sampling contract, user GXP cache
  behavior and any hardware probe/bench result; update `docs/skill/psvitadeveloper`
  (`SKILL.md` + `gxm-renderer`, `raylib-compat-and-testing`, `profiling-and-benchmarking`,
  `release-and-publish`) and run `scripts/install_skill.sh` (validation OK, repo and
  installed copies match).
- Update `docs/api.md` (583 functions, types, shader contract/limits), `docs/api-stability.md`
  (v2.2 additive minor note), ledger regenerated (`527/630` implemented, 103 absent,
  types absent 19, v2d extensions 32), `docs/hardware.md` (custom shader bench and
  port results), `docs/release-notes-v2.2.md`, design D-077 results, README/index/
  plan/sprints statuses, sprint file tasks/exit criteria/results; bump
  `V2D_VERSION_STRING` and CMake project version to `2.2.0`; rebuild host/Vita
  defaults, run `scripts/check_release.sh` (expect 35 tests, 583 docs, ledger 527/630,
  48 VPKs, 28 bench routes), rebuild Galaga/Space Invaders release VPKs (0/0), commit
  and tag annotated `v2.2`.

## Tasks

| Id | Task | Acceptance | Status |
|---|---|---|---|
| S25-T0 | Cg/SceShaccCg custom shader spike; parameter/uniform/upload + patcher probe | hardware probe pixels, parameter table, clean shutdown; go/no-go recorded | done |
| S25-T1 | raylib shader types + 12 functions, portable registry, batch `V2D_PROG_CUSTOM` + uniform ring | headers/docs counts, `test_shader`, frame-alloc 0, fixed programs unchanged | done |
| S25-T2 | Vita user shader compile/cache + GXM custom program/submit/samplers/fallback/unload | mock custom counters + hardware smoke + fallback clean | done |
| S25-T3 | `examples/raylib_shaders` probes/screenshots, bench route 23, hardware runs | focused hardware PASS, 3-repeat bench, 48 VPKs / 28 routes, clean shutdown | done |
| S25-T4 | Space Invaders `SPACE_INVADERS_CUSTOM_SHADER` pause/flash integration + hardware validation | 30 s/60 s run 60 fps/0 audio, `si_paused` probes, A/B OFF, VPK 0/0 | done |
| S25-T5 | Recipe/LL/skill, API/ledger/stability/hardware/release notes, v2.2.0 + tag `v2.2` | `check_release.sh` green, tag `v2.2`, clean tree | done |

## Implementation order

1. **S25-T0** spike first — do not write public API before the go/no-go and parameter
   table are confirmed on hardware.
2. **S25-T1** public types/functions + portable registry/uniform state + batch custom
   command and uniform ring (host tests).
3. **S25-T2** Vita compile/cache + GXM custom program registration/submit/fallback
   (mock + focused hardware smoke).
4. **S25-T3** `raylib_shaders` example/probes/screenshots + bench route 23 + hardware
   runs.
5. **S25-T4** Space Invaders custom shader integration + hardware validation.
6. **S25-T5** docs/recipe/LL/skill, counts, v2.2.0 release and tag `v2.2`.

## Exit criteria

- [x] T0 go/no-go documented: custom Cg compiles/patches on PCH-1000, uniform
      parameter/upload table recorded, fallback/missing-sharccg behavior verified; no
      public API frozen before this check.
- [x] `Shader`/enums/`RL_MAX_SHADER_LOCATIONS` + 12 raylib shader functions declared
      with baseline signatures; 16-live-shader limit, 32-int `locs`, 16 uniforms per
      shader, 16 KiB uniform ring; `V2dDrawCmd` 32 bytes, fixed shader/program counts
      unchanged; frame path zero allocations and no locks/file I/O.
- [x] User Cg compile/cache (`user_v_<hash>.gxp`/`user_f_<hash>.gxp`, 64 KiB cap,
      validation, cache hits on second boot) and native SceGxm submit with vertex/
      fragment uniforms, primary/secondary samplers and blend modes; unload deferred
      safely; invalid shader/uniform never crashes and falls back to default drawing.
- [x] Host tests 35/35 incl. `test_shader` + extended GXM mock/frame-alloc; hardware
      `raylib_shaders` focused probes all PASS + screenshots 960×544 + bench route 23
      3-repeat medians at 60 fps; clean shutdown, no new core dumps; 48 default VPKs
      (0/0), 28 bench route windows.
- [x] Space Invaders `SPACE_INVADERS_CUSTOM_SHADER=ON` hardware 30 s (and 60 s if
      clean) autoplay+shots: `CUSTOM_SHADER active`, 60 fps, 0 audio errors, flat
      `tex_live`, `si_paused.png` probes matching built-in grade, clean shutdown, no
      core dumps; A/B OFF 60 fps; release VPK 0/0.
- [x] Recipe `gxm-custom-2d-shaders.md`, LL entries, skill updated/installed,
      `docs/api.md` 583 functions, ledger 527/630 + 32 extensions, types absent 19,
      `docs/api-stability.md`, `docs/hardware.md`, D-077 results, release notes
      v2.2.0, README/index/plan/sprints updated; version 2.2.0; `check_release.sh`
      green; commit + annotated tag `v2.2`.

## Notes

- **Shader source language:** Cg (`SceShaccCg`), not GLSL; this is an explicit
  documented difference from raylib desktop shaders while keeping the C function
  signatures compatible.
- **Contract limits:** fixed vertex stream (`aPos`/`aUV`/`aColor`, stride 12), fragment
  `vColor/vUV` + up to two samplers (`uTex`/`texture0`, `uTex2`/`texture1`), entry
  `main`, A8 text is alpha-sampled; custom vertex shaders must match the `quad_v`
  contract. Uniform count 16, component/array sizes validated against the compiled GXP.
- **Console/device:** PCH-1000 fw 3.70 at `192.168.0.109`; VitaCompanion FTP 1337/cmd
  1338; `deploy.sh`/`bench_run.sh`; LL-055 long-loop stall still applies — use focused
  example/bench modes and short autoplay runs; never send `destroy`/`reboot`; back up
  and restore device option/high-score files touched. The console currently has the
  S24 2.1.1 releases installed (Galaga release running).
- **No Sony files:** user shaders are compiled on device; no GXP blobs or
  `libshacccg.suprx` are committed. Fixed built-in shader table, GXP cache tag `v2d1`
  and existing API/behavior must remain unchanged.

## Results (2026-12-26)

- **S25-T0 spike (go/no-go: GO):** device build compiled custom Cg through SceShaccCg:
  `fs_uniforms` 488 B, `fs_matrix` 396 B, `vs_custom` 400 B, all
  `sceGxmProgramCheck=0`. Parameter table recorded: `uTint` res2 comp4; `uTime` res6
  comp1; `uWeights[2]` res0 comp1 arr2; `uMode` res7 comp1 int (type 4);
  `texture0 : TEXUNIT0` sampler res0; `uMat` res0 comp4 arr4; custom VS
  `aPos/aUV/aColor` res0/4/8, `uScreen` res0, `uOffset` res4 (container 14 uniforms,
  0 samplers/attrs). A direct SceShaccCg call before loading `libshacccg.suprx` hung
  and left one core dump (removed); loading the module first (or using the provider's
  compile path) worked. Evidence: `/tmp/spike-deploy.log`, `/tmp/spike-device3.log`.
- **S25-T1/T2 API + core + GXM:** `include/raylib.h` adds `RL_MAX_SHADER_LOCATIONS`,
  `Shader`, `ShaderLocationIndex` (32), `ShaderUniformDataType`, `ShaderAttributeDataType`
  and the 12 baseline functions; `v2d_shader.c` implements 16 live shaders, 32-int
  `locs`, 16 uniform locations, 16 floats/loc (matrix 4x4), sampler2d rules, warnings
  once, active shader reset at frame end, deferred unload; `V2D_PROG_CUSTOM=7`
  (`V2D_PROG_COUNT=8`) keeps `V2dDrawCmd` 32 bytes, `reserved`=slot, union
  `u.custom {texture,texture2,uniform_offset,uniform_count}`, 16 KiB uniform ring
  snapshots per run; `SetShaderValue*` flushes the active run before mutating; draw
  paths cover sprites/shapes/text/A8/v2d_draw_quad/mask_quad, explicit
  effect/transition/grade keep built-ins. Integer/uint uniforms convert to numeric
  floats because `sceGxmSetUniformDataF` converts float inputs to the declared type
  (raw bits read as 0). Vita platform compiles/caches `user_{v,f}_<hash>.gxp` (64 KiB
  cap, cache hits on repeat); gfx custom slots use default `quad_v` or custom VS with
  fixed attrs, lazy blend fragment programs, vertex/fragment uniform upload, unit-1
  sampler, deferred release. Host: 35/35 tests (`test_shader`, extended `test_gxm_mock`
  with custom metadata/upload/fallback/retire and `test_frame_alloc` 0 allocator calls
  with custom draws); fixed program counts stay 2/7/30/37.
- **S25-T3 example/bench:** `examples/raylib_shaders` (new default VPK, 48 total)
  focused hardware run build `v2d-fe23a10-20261226T175059Z`: **40/40 PASS**
  (`SHADERS DONE pass=40 fail=0`) — identity hash, tint `(255,128,64)`, scalar float /
  array / int (`255→255`, `64→64`), matrix `(64,128,0)`, secondary sampler
  `(128,128,255)`, shape tint red, file-loaded shader hash, invalid-shader fallback
  hash, mid-frame default→custom→default, custom VS offset old/new, A8 text hash;
  screenshots 960×544 `fx_shader_identity/tint/grid/text.png`; 8 frames / 10.06 s
  (blocking readbacks), cache-hit logs, clean shutdown, no new core dumps. An earlier
  probe version with ~18 blocking readbacks stalled after ~16 s (LL-055); batching
  probes into few frames + `ExportImage` fixed it. Bench focused `BENCH_EFFECT_ONLY`
  route 23 `custom_shader` at default clocks 333/222/111/111 (3 repeats, build
  `v2d-fe23a10-20261226T175838Z`): `draw_avg_us` 10/8/9 (median 9), `cpu_avg_us`
  16602/16607/16574, `wall_ms` 16.625/16.630/16.606, `fps` 60.1/60.1/60.2, draws 600 /
  vertices 2100 / tex_sw 300 / prog_sw 600 (444 clocks: 5/6/6 µs, 60.2 fps); default
  suite now 28 route windows.
- **S25-T4 Space Invaders:** `SPACE_INVADERS_CUSTOM_SHADER` default ON embeds a Cg
  pause/flash fragment (`texture0`, `uGrade`), loads via `LoadShaderFromMemory(NULL, fs)`
  after window init, logs `CUSTOM_SHADER active (Cg pause/flash)` or falls back to
  `v2d_grade_draw`. 30 s autoplay+shots build `v2d-fe23a10-20261226T180204Z`:
  `GAME_EXIT frames=1367 elapsed=30.02 fps=60.00 score=190 xruns=0 stream_underruns=0
  clipped=0 tex_live=4`, `shutdown: complete`; `si_paused.png` relative chroma 0.160
  vs gameplay 0.441, bright max 113.1 vs 175.3 (matches built-in grade). A/B OFF build
  `…T180348Z`: `GRADE active` only, `GAME_EXIT frames=1476 elapsed=30.03 fps=60.00`,
  clean shutdown. Release VPK rebuilt with ON (0/0).
- **S25-T5 docs/release:** recipe `gxm-custom-2d-shaders.md` + recipes README row;
  LL-126..LL-129; skill `SKILL.md` + refs updated/installed; `docs/api.md` 583
  functions (Shaders section, ledger 527/630, absent 103, 94 3D/VR/automation),
  `docs/api-stability.md` v2.2 additive surface, ledger regenerated, hardware S25
  table, D-077, release notes v2.2, README/index/plan/sprints, version 2.2.0,
  `check_release.sh` green (35 tests, 583 docs, 48 VPKs), port release VPKs rebuilt
  (0/0), commit + annotated tag `v2.2`.
- **Deviations from pinned plan:** uniform storage supports up to 16 floats per
  location so `float4x4` matrices work (packed variable-size non-sampler uniform block
  in the 16 KiB ring, not a fixed 16-float4 block); integer/uint uniforms use
  numeric-float conversion (exact to 2^24) due GXM DataF semantics; the focused example
  option `V2D_SHADERS_ONLY` defaults ON because the example's whole purpose is the
  probe suite; Space Invaders release default changed to ON with fallback.
