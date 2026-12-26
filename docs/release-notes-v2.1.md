# v2d 2.1.0 release notes

**Effects 2.1 — additive transitions, colour grading and a benchmarked low-resolution
CRT path** (Sprint 23, 2026-12-26). Minor release: the v2.0 public API remains
backwards compatible; two new native extensions are added, the shader table grows
7→9 and the default bench suite gains 5 effect/FX routes.

## Highlights

### Two-texture transitions (`v2d_transition_draw`)

- New additive API in `include/v2d.h`:
  ```c
  typedef enum V2dTransition {
      V2D_TRANSITION_NONE = 0, V2D_TRANSITION_FADE, V2D_TRANSITION_DISSOLVE,
      V2D_TRANSITION_WIPE_LEFT, V2D_TRANSITION_WIPE_RIGHT,
      V2D_TRANSITION_WIPE_UP, V2D_TRANSITION_WIPE_DOWN, V2D_TRANSITION_COUNT
  } V2dTransition;
  typedef struct V2dTransitionParams { float progress; float time; } V2dTransitionParams;
  void v2d_transition_draw(Texture2D from, Texture2D to, Rectangle source, Rectangle dest,
                           V2dTransition transition, const V2dTransitionParams *params);
  ```
- Semantics: `params == NULL` → `{progress=1,time=0}`; progress clamped `[0,1]`
  (NaN→0), time NaN→0; `NONE` draws plain `to`; unknown warns once and acts as NONE;
  invalid/zero-size/cubemap handles warn once and skip; WHITE tint, current blend,
  painter's order, `DrawTexturePro` source/dest flip rules; no frame-path alloc/lock/log.
  FADE cross-fades, DISSOLVE uses a deterministic per-source-texel hash threshold,
  WIPE_LEFT/RIGHT/UP/DOWN reveal `to` with a 0.01 UV soft edge (exact at progress 0/1).
- Pipeline: `transition_f.cg` reuses `quad_v` with two samplers (`uTex` TEXUNIT0 from,
  `uTex2` TEXUNIT1 to) and default uniforms `uTransition`/`uTexSize`. GXM state gains a
  second texture-unit cache (`texture2/texture2_epoch`, `sceGxmSetFragmentTexture(ctx,
  1, ...)`), the mock accepts unit 1, and `V2D_PROG_TRANSITION` records the transition
  kind in the command's existing `reserved` byte with `u.trans {texture, texture2,
  progress, time}` so the 32-byte `V2dDrawCmd` stays unchanged.

### Colour grading (`v2d_grade_draw`)

- New additive API:
  ```c
  typedef struct V2dGradeParams {
      float brightness; /* 0..2, 1 = identity */
      float contrast;   /* 0..2 around 0.5, 1 = identity */
      float saturation; /* 0..2, 1 = identity */
  } V2dGradeParams;
  void v2d_grade_draw(Texture2D texture, Rectangle source, Rectangle dest,
                      const V2dGradeParams *params);
  ```
- `params == NULL` → `{1,1,1}`; each clamped `[0,2]` (NaN→1); single-tap `grade_f.cg`
  applies contrast around 0.5, brightness multiply and luma-based saturation
  `(0.299,0.587,0.114)`, preserving alpha; current blend/painter order; invalid/cube
  warns once and skips.
- `V2D_PROG_GRADE` (program kinds 5→7) reuses the 32-byte command union with
  `u.grade {texture, brightness, contrast, saturation}`; `V2dGfxShaderSet`/program
  tables add `transition_f`/`grade_f` (shader blobs 7→9, 37 fragment programs, GXP
  cache tag `v2d1` unchanged).

### Low-resolution CRT path + bench routes

- `examples/bench_suite` gains routes 18–22: `effect_crt_lowres` (render 3-tap CRT at
  480×272 into an RT, then 2× point blit — the Galaga LL-118 pattern, now measured),
  `grade`, `transition_fade`, `transition_dissolve`, `transition_wipe`. Default suite
  is **27 route windows**; focused `-DBENCH_EFFECT_ONLY=ON` single-route mode accepts
  routes 11–22 (warm-up 0, 300 frames, same `BENCH` format) for the stalled-console
  workaround.
- Focused 3-repeat hardware medians (PCH-1000 fw 3.70, default clocks 333/222/111/111,
  build `v2d-824309a-20261226T151304Z`, same VPK sha, clean shutdown):

| Route | draw_avg_us | cpu_avg_us | wall_avg_ms | fps | draws / vertices / tex_sw |
|---|---:|---:|---:|---:|---|
| effect_crt_lowres | 366 | 16,584 | 16.61 | 60.2 | 1200 / 4200 / 600 |
| grade | 7 | 16,577 | 16.59 | 60.3 | 600 / 2100 / 300 |
| transition_fade | 8 | 16,577 | 16.60 | 60.2 | 600 / 2100 / 600 |
| transition_dissolve | 8 | 16,593 | 16.61 | 60.2 | 600 / 2100 / 600 |
| transition_wipe | 8 | 16,597 | 16.61 | 60.2 | 600 / 2100 / 600 |

  Low-res CRT holds 60 fps (vs full-screen CRT 24.28 ms/41.2 fps in S22); transitions
  are single-tap with two texture binds/frame; grade is single-tap.

### Hardware verification (`examples/raylib_effects`)

- Added transition/grade section and focused `-DV2D_EFFECTS_V21_ONLY=ON` mode.
- Hardware run (PCH-1000 fw 3.70, default clocks, build
  `v2d-824309a-20261226T151304Z`): new shaders compiled/cached first try
  (`transition_f` 1868 B `transition_f_E3E6DA39.gxp`, `grade_f` 400 B
  `grade_f_40C483F3.gxp`); **FX SUMMARY pass=16 fail=0**; FADE center
  `(128,128,128)→(164,104,84)→(200,80,40)`; DISSOLVE midpoint `to=4050/8160` (~49.6%);
  WIPE_LEFT/RIGHT/UP/DOWN probes correct; grade saturation 0 red `(76,76,76)`, yellow
  `(226,226,226)`, background `(90,90,90)`, brightness 0.5 center 64/red 128, contrast
  1.5 background `(32,80,128)`; screenshots `fx_transition_fade.png`,
  `fx_transition_dissolve.png`, `fx_transition_wipe.png`, `fx_grade.png` 960×544;
  `shutdown: complete`, no core dumps.

## Validation

- Host tests **34/34** (new `test_transition`, `test_grade`; `test_frame_alloc` now
  includes transition + grade draws with 0 allocations; `test_gxm_mock` expects
  `without_blend=7`, `with_blend=30`, `fp_count=37` and checks unit-1 binds/uniforms).
- Release gate `scripts/check_release.sh` green: 34 host tests, no-GL, **571**
  documented public functions, ledger **515/630** raylib (0 type mismatch) + **32**
  v2d native extensions, `bench_report.py --self-test`, **47** example VPKs, frame
  invariants.
- Final 2.1.0 rebuild smoke (version string `2.1.0`, build
  `v2d-824309a-20261226T152010Z`): focused V21 re-run passed 16/16 on the PCH-1000
  with both new shaders loading from cache (`transition_f` 1868 B, `grade_f` 400 B),
  `shutdown: complete`, no core dumps; logs/screenshots in `/tmp/s23-fx/`, focused
  bench in `/tmp/v2d-bench/s23-effects-focused/` (`/tmp/s23-focused-report.txt`).

## Known limitations / notes

- Transitions are a single fixed pass; multi-pass/stacked transitions use separate
  render targets as before. `time` is currently reserved (dissolve hashing is
  deterministic from source texels); progress drives all animations.
- The `transition_f`/`grade_f` shader constants and formulas are documented; arbitrary
  user shader uploads remain out of scope.
- The 32-byte `V2dDrawCmd` keeps its size; transition kind uses the command `reserved`
  byte (no new public struct layout changes to raylib types).
- Low-res CRT is a documented/benchmarked pattern (no new public helper API); use
  `LoadRenderTexture` + `BeginTextureMode` + `v2d_effect_draw` then point upscale.
- Console LL-055 mid-frame stalls still affect long multi-route/full-example runs; the
  focused V21/chain/bench modes and 3-repeat single-route logs are the S23 evidence.
