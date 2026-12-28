# v2d API stability policy (v2.0)

Status: **v2.0.0 API freeze** (2026-12-26, Sprint 21, design D-066/D-069); v2.0.1 and
v2.1.1 are patches with no API changes; v2.1.0 added transition/grade extensions;
v2.2.0 is an additive minor adding the raylib-compatible 2D Cg shader subset/types.
**Planned (2026-12-28):** S26–S29 (v2.3–v2.6) add the raylib 6.5-dev 3D, automation,
VR and `PSP_*` surfaces as additive minors; see `plan.md` and `sprints/`.

This document defines what "public API" means for v2d, how it is versioned, and what
is intentionally outside the compatibility promise. The goal is that a game or library
built against v2.0 keeps compiling and behaving the same through v2.x.

## Public surface

The public surface is exactly the declarations in the two installed headers:

- `include/raylib.h` — the raylib 6.2 2D subset (551 functions: 527 shared with the
  raylib 6.5-dev baseline + 24 superset helpers), plus raylib 2D types, enums, colours
  and constants it uses. v2.2 adds `Shader`, `ShaderLocationIndex`,
  `ShaderUniformDataType`, `ShaderAttributeDataType`, `RL_MAX_SHADER_LOCATIONS` and 12
  raylib shader functions for the 2D Cg subset (source compiled by `SceShaccCg`).
- `include/v2d.h` — native extensions (32 functions in v2.1) and their types/enums:
  `V2dStats`, `V2dTextureStats`, `V2dMemoryStats`, `V2dSprite`, `V2dAtlas`, `V2dEffect`,
  `V2dEffectParams`, `V2dTransition`, `V2dTransitionParams`, `V2dGradeParams`,
  `V2dProf*`, `V2dInputState`, `V2dAudioStats`.

Everything prefixed `v2d__` (double underscore), all headers under `src/`, internal
structs, shader sources and CMake internals are **private** and may change in any
release. Including or linking against them is unsupported.

The per-function compatibility state against raylib 6.5-dev is tracked in the generated
[`raylib-compat-ledger.md`](raylib-compat-ledger.md) and checked by
`scripts/check_release.sh`.

## Versioning (semantic versioning)

v2d reports its version through `v2d_version()` (`V2D_VERSION_STRING` in `include/v2d.h`)
and the build identity through `v2d_build_id()`; the CMake project version matches the
header.

- **Major** (`3.0`): a breaking change to the public surface — removing or renaming a
  public function, type, enum value or struct field; changing a signature, parameter
  meaning, return type or observable contract; changing the fixed framebuffer/asset
  format contract in an incompatible way.
- **Minor** (`2.x`): backwards-compatible additions — new functions, types, enum values
  appended before `*_COUNT`, new optional extensions. Existing signatures and behaviour
  remain valid.
- **Patch** (`2.x.y`): bug fixes and documentation/performance work with no public API
  change. Behavioural bug fixes may change pixels where the previous output was wrong
  (for example a broken blend factor); such fixes are listed in the release notes.

`V2D_EFFECT_COUNT` and other `*_COUNT` sentinels may grow in a minor release; callers
must treat unknown values conservatively (for example clamp or fall back as
`v2d_effect_draw` does with a one-time warning).

## ABI note

v2d is a **static library** (`libv2d.a`) compiled by the application with the same
VitaSDK toolchain and flags. There is no stable binary ABI across different compilers,
optimisation levels, struct-packing flags or SDK versions; rebuild the library together
with the app. Within one build, struct layouts and calling conventions of the public
headers are fixed for the whole v2.x line. The VPK/title packaging (title ID, app
version `01.00`, `sce_sys` assets) is app-owned and unchanged by library updates.

## What is stable in v2.x

- All 2D functions currently present in `include/raylib.h` (shapes, textures/images,
  render targets, text/fonts, colour/palette, audio sounds/music/streams, input, files,
  timing, core utilities, window stubs) and their documented raylib 6.2 semantics.
- All 32 native extensions declared in `include/v2d.h`, including:
  - lifecycle/stats: `v2d_version`, `v2d_build_id`, `v2d_user_dir`, `v2d_request_close`,
    `v2d_set_vblank_interval`, `v2d_stats`, `v2d_texture_get_stats`,
    `v2d_memory_stats`, `v2d_last_error`, `v2d_screenshot`;
  - record-path helpers: `v2d_flush`, `v2d_draw_quad`, `v2d_draw_sprites`;
  - atlas packer: `v2d_atlas_*`;
  - input extensions: `v2d_input`, `v2d_set_input_deadzone`, `v2d_set_rear_touch`;
  - audio stats: `v2d_audio_stats`;
  - profiling extensions: `v2d_prof_*` + `V2dProfSpan`/`V2dProfSpanStats`/`V2dProfStats`;
  - **S21 effect extension:** `v2d_effect_draw` + `V2dEffect` + `V2dEffectParams`
    (NONE, SCANLINES, VIGNETTE, CRT, DESATURATE, PIXELATE). The built-in effects'
    parameter semantics (strength 0..1, time in seconds, current blend, painter's
    order, `V2D_EFFECT_NONE` = plain textured quad) are stable. Exact pixel output of
    effect constants may improve in a patch/minor release only when the previous value
    was a defect; defaults are documented in `docs/api.md`.
  - **S23 additive extensions (v2.1):** `v2d_transition_draw` + `V2dTransition` +
    `V2dTransitionParams` (NONE, FADE, DISSOLVE, WIPE_LEFT/RIGHT/UP/DOWN) and
    `v2d_grade_draw` + `V2dGradeParams` (brightness/contrast/saturation). Progress and
    grade parameter clamping/defaults, WHITE tint, current blend and painter's order
    are stable v2.x semantics.
  - **S25 additive raylib surface (v2.2):** `Shader` + `LoadShader`,
    `LoadShaderFromMemory`, `IsShaderValid`, `UnloadShader`, `BeginShaderMode`,
    `EndShaderMode`, `GetShaderLocation`, `GetShaderLocationAttrib`, `SetShaderValue`,
    `SetShaderValueV`, `SetShaderValueMatrix`, `SetShaderValueTexture`, plus
    `ShaderLocationIndex`, `ShaderUniformDataType`, `ShaderAttributeDataType`,
    `RL_MAX_SHADER_LOCATIONS`. The 2D Cg contract (fixed quad vertex attributes/screen
    uniform, primary/secondary sampler names, A8 text alpha, 16 live shaders, 16
    uniforms/locations, GXP cache and invalid-shader fallback) is stable within v2.x;
    exact compiled GXP bytes may change with toolchain/SDK updates.
- Compile-out profiling macros (`V2D_PROF_BEGIN/END`) remain safe to call in builds with
  or without `V2D_PROFILING`.

## Out of scope (current v2.2.0; planned in S26–S29 for v2.3–v2.6)

- **94 raylib 3D/VR/automation functions** and the **9 `PSP_*` platform functions**
  from raylib 6.5-dev are currently absent in v2.2.0 (ledger: 527/630 implemented,
  103 absent; 19 baseline types absent). They are planned as an additive four-sprint
  track: S26 3D pipeline/camera/primitives (v2.3), S27 meshes/materials/3D collision
  (v2.4), S28 models/loaders/skeletal animation (v2.5), S29 automation/VR/`PSP_*`
  parity (v2.6). Each sprint updates this document when its surface ships.
- GLSL/OpenGL shader source compatibility, GLSL reflection, compute/geometry/
  tessellation shaders, custom vertex stream layouts, and custom user 3D shader
  source. S25's shader API is a 2D Cg subset on SceGxm; 3D material shaders are
  built-in Cg programs, and `v2d_effect_draw` remains a fixed set of native effects.
  The 9 `PSP_*` functions get documented Vita mappings/compatibility stubs (PSP-only
  hardware formats such as PSPTCK1 are not native Vita formats).
- OpenGL/GLES/EGL/vitaGL/SDL graphics backends and dynamic resolution/window resizing
  (the screen is fixed at 960×544; window-state calls are tracked no-ops).
- Binary ABI compatibility across different compilers/SDKs (see ABI note).
- Performance numbers as a contract; they are measured and reported per release.

## Deprecation process

If an API needs to be replaced during v2.x:

1. Document the replacement in `docs/api.md` and this file and mark the old entry
   *deprecated* in a minor release.
2. Emit a one-time `TraceLog(LOG_WARNING, ...)` from the deprecated function (or
   document the warning for compile-time macros).
3. Keep the deprecated symbol working with the same behaviour for at least one minor
   release (a full minor cycle), and keep it in the compatibility ledger.
4. Remove or break it only in the next major release, listed in the release notes and
   `docs/design.md` decisions.

There are no deprecated public symbols in v2.2.0.

## Release checklist for API changes

Before tagging a release:

- `python3 tools/check_api_docs.py` reports every public function documented.
- `python3 tools/gen_compat_ledger.py --check` is green (raylib baseline and v2d
  extension counts match `docs/api.md`).
- `scripts/check_no_gl.sh` passes for the Vita build.
- `bash scripts/check_release.sh` passes (host tests, no-GL, docs, ledger, bench
  self-test, all example VPKs, frame-path invariants).
- Header changes that add public symbols update `docs/api.md`, this file (if the
  policy/list changes), the sprint/design decision rows and the release notes.
- Version bump in `include/v2d.h` and `CMakeLists.txt`; tag `v<major>.<minor>` on the
  release commit.
