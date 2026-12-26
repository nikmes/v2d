# Sprint 23 — Effects 2.1: transitions, colour grading and low-res effect path

> Status: done (2026-12-26) · Depends on: S22 (v2.0.1) · Deliverable: additive
> transition and colour-grade APIs on the existing GXM pipeline, a benchmarked
> low-resolution CRT path, hardware verification and v2.1.0

## Goal

Grow the effect family in an **additive v2.1** release without breaking the frozen
v2.0 API:

- add two-transition drawing (`v2d_transition_draw`) with FADE, DISSOLVE and
  directional WIPEs using a two-sampler `transition_f.cg` fragment program;
- add colour grading (`v2d_grade_draw`) with brightness/contrast/saturation using a
  single-tap `grade_f.cg` program;
- promote the Galaga 480×272 CRT-target pattern (LL-118) to a documented, benchmarked
  low-resolution effect path (`effect_crt_lowres` bench route; no new API required);
- extend `examples/raylib_effects` with transition/grade pixel checks and screenshots,
  measure fill cost of each new route on PCH-1000, and keep the default suite healthy.

## Scope / non-goals

- In scope: `V2dTransition`/`V2dTransitionParams`/`v2d_transition_draw`,
  `V2dGradeParams`/`v2d_grade_draw`, one new shader each (`transition_f.cg`,
  `grade_f.cg`), `V2D_PROG_TRANSITION`/`V2D_PROG_GRADE`, second texture unit in the GXM
  state cache + mock, 32-byte command union reuse, host tests/GXM mock, bench routes,
  effects-example probes/screenshots, docs/api/ledger/recipe/LL/skill, release v2.1.0.
- Non-goals: breaking changes to existing `v2d_effect_draw`/`V2dEffect`/`V2dEffectParams`
  or their pixel output; arbitrary user GLSL/Cg shaders or raylib `Shader` compatibility;
  more built-in effects beyond grading/transition (bloom/glow remains future work);
  3D/VR/automation (106 absent functions stay absent); changing the 960×544 screen,
  fixed shader cache tag, 47 default example VPKs or the 32-byte `V2dDrawCmd` size;
  low-res effect helper API (the RT pattern stays in user/porting code and docs);
  Galaga/space-invaders feature work beyond optional re-validation.
- Scope guard: **minor release 2.1.0**, additive only; raylib ledger 515/630 unchanged;
  v2d extensions 30→32; documented public functions 569→571; host tests 32→34; default
  VPKs stay 47; shader table 7→9, program kinds 5→7, fragment programs 25→37.

## Baseline and verified survey (2026-12-26, tag v2.0.1)

- **Public surface at v2.0.1:** `include/v2d.h` has `V2dEffect`/`V2dEffectParams`/
  `v2d_effect_draw` (NONE, SCANLINES, VIGNETTE, CRT, DESATURATE, PIXELATE), 30 native
  extensions total; no transition or colour-grade API. `docs/api-stability.md` freezes
  v2.x additive minor releases; `check_api_docs.py` reports 569 functions; ledger
  515/630 + 30 extensions; host tests 32; default VPKs 47.
- **Batch/command layout (`src/core/v2d_batch.h`):** 32-byte `V2dDrawCmd` with
  `u.run {uint32_t texture; uint32_t effect; float strength; float time;}` (16-byte
  union member); `V2dProgramKind` SOLID/CLEAR/RGBA/MASK/EFFECT (count 5);
  `program_uses_texture()` covers RGBA/MASK/EFFECT; effect state fields in `V2dBatch`;
  `V2D_DRAWCMD_SIZE` static assert.
- **GXM pipeline:** shader table `V2D_SHADER_COUNT 7` (`clear_v/clear_f/quad_v/solid_f/
  rgba_f/mask_f/effect_f`) in `v2d_vita_shader.c` with GXP cache tag `v2d1`;
  `V2dGfxShaderSet` has those 7 pointers; `V2dGfxProgram` stores `u_screen`,
  `u_clear_color`, `u_tex`, `u_effect`, `u_tex_size`; `v2d_gfx_program.c` registers all
  blends (25 fragment programs currently); `v2d_gfx_submit.c` binds one texture per
  textured run and reserves vertex/fragment default uniform buffers; `V2dGfxState`
  caches one texture (`texture`, `texture_epoch`); `v2d__gfx_state_set_texture` calls
  `sceGxmSetFragmentTexture(ctx, 0, texture)`.
- **GXM mock:** shadow `psp2/gxm.h` declares `sceGxmSetFragmentTexture`; mock
  `tests/gxm_mock/gxm_mock.c` currently rejects `textureIndex != 0` and tracks a single
  `last_texture`/bind count; `sceGxmProgramFindParameterByName` knows `uTex` as sampler
  index 0; `test_gxm_mock` expects `vp_count=2`, `without_blend=5`, `with_blend=20`,
  `fp_count=25`.
- **Effect/bench baseline (S22, LL-116):** full-screen 960×544 effect medians at
  default clocks: single-tap effects 60.2–60.3 fps (`draw_avg_us` 7–9, `wall` 16.59–16.61);
  `effect_crt` 41.2 fps (`wall` 24.28, `cpu_avg` 24,249 µs); `effect_chain` 32.3 fps
  (`wall` 30.97, `cpu_avg` 30,964, `draw` 359). Galaga's 480×272 intermediate CRT target
  restored 60.0–60.2 fps live (LL-118). Browser bench has 15 non-effect route windows +
  7 effect routes (22 windows total) and an opt-in `-DBENCH_EFFECT_ONLY=ON` focused
  single-route mode (route file `ux0:data/VITD00001/bench_route.txt`, values 11–17,
  warm-up 0, 300 measured frames) because the console hit LL-055 stalls on long loops.
- **Effects example:** `examples/raylib_effects` checks 38 single-pass cases + 5 chain
  checks (`fx_chain.png`); opt-in `-DV2D_EFFECTS_CHAIN_ONLY=ON` runs the chain only.
  The full sweep on the current console state stalled at ~28 s after passing through
  `desat_s05` (LL-055), so new focused modes are needed for hardware verification.
- **Hardware/tooling:** PCH-1000 fw 3.70 at `192.168.0.109`; VitaCompanion FTP 1337/
  cmd 1338; `deploy.sh`/`bench_run.sh`; never send `destroy`/`reboot`; keep `screen on`/
  `nosleep on`.

## Pinned decisions (2026-12-26, D-072)

### S23-T0 — Transition API and two-sampler pipeline

- Add to `include/v2d.h` (additive native extension; existing types/values unchanged):
  ```c
  typedef enum V2dTransition {
      V2D_TRANSITION_NONE = 0,      /* plain 'to' image */
      V2D_TRANSITION_FADE,          /* cross-fade from -> to */
      V2D_TRANSITION_DISSOLVE,      /* deterministic noise threshold */
      V2D_TRANSITION_WIPE_LEFT,     /* 'to' revealed left of progress edge */
      V2D_TRANSITION_WIPE_RIGHT,    /* 'to' revealed right of progress edge */
      V2D_TRANSITION_WIPE_UP,       /* 'to' revealed above progress edge */
      V2D_TRANSITION_WIPE_DOWN,     /* 'to' revealed below progress edge */
      V2D_TRANSITION_COUNT
  } V2dTransition;
  typedef struct V2dTransitionParams {
      float progress;   /* 0..1 clamped; 0 = from, 1 = to; NULL params = 1.0 */
      float time;       /* seconds; reserved/optional noise phase */
  } V2dTransitionParams;
  void v2d_transition_draw(Texture2D from, Texture2D to, Rectangle source,
                           Rectangle dest, V2dTransition transition,
                           const V2dTransitionParams *params);
  ```
  - `from`/`to` are both sampled with the same `source` rect; `dest`/flip handling mirrors
    `v2d_effect_draw`/`DrawTexturePro`; WHITE tint, current blend, painter's order.
  - `params == NULL` → `{progress = 1.0f, time = 0.0f}`; progress clamped `[0,1]`
    (NaN → 0); `NONE` draws plain `to` (progress ignored); unknown transition warns once
    and behaves as NONE. Invalid/zero-size/cube handles warn once and skip; if one handle
    is invalid, skip the whole draw (consistent with effect validation). No alloc/lock/
    log on the valid frame path.
  - `shaders/transition_f.cg` (fragment, reuses `quad_v`): `sampler2D uTex : TEXUNIT0`
    (from), `sampler2D uTex2 : TEXUNIT1` (to), `float4 uTransition` = (kind, progress,
    time, 0), `float4 uTexSize` = (from width, height, 0, 0). NONE/unknown = to×vColor;
    FADE = `lerp(from,to,progress)`; DISSOLVE = deterministic per-texel hash threshold
    `< progress` (repeatable at fixed progress, vColor applied once); WIPE variants use
    a narrow soft edge around the progress coordinate (pinned in T2).
  - Batch: add `V2D_PROG_TRANSITION` (count 6); the 32-byte `V2dDrawCmd` union `run`
    gains a second layout `{uint32_t texture; uint32_t texture2; uint32_t transition;
    float progress;}` (still 16 bytes; `_Static_assert(sizeof==32)` stays). Add
    `v2d_batch_set_texture2()` and `v2d_batch_set_transition()` closing runs on change;
    non-transition commands write `texture2/transition/progress` zero; `program_uses_texture()`
    includes TRANSITION (primary texture) and submit binds unit 1 for the second.
  - GXM state/mock: add `texture2`/`texture2_epoch` cache + `v2d__gfx_state_set_texture2`
    (`sceGxmSetFragmentTexture(ctx, 1, ...)`); count unit-1 binds in stats
    `texture_switches`; mock accepts texture index 1, tracks `last_texture2`/bind calls
    and validates sampler category/resource index 1 for `uTex2`. Program registration
    validates `uTex` sampler 0 + `uTex2` sampler 1, finds `uTransition`/`uTexSize`
    (container 14), creates all 6 blend variants.
  - Host `tests/test_transition.c`: command/vertices/UVs/progress/clamping/defaults,
    source/dest flips, blend/painter order/run splitting on transition/progress/texture2,
    NONE and unknown-kind behavior, invalid/cube warnings, tiny-ring error path; extend
    `test_frame_alloc` with a transition draw (0 allocator calls). Extend `test_gxm_mock`
    for program counts (without_blend=6? see T1 counts) and unit-1 binding/uniform submit.

### S23-T1 — Colour grading API

- Add to `include/v2d.h`:
  ```c
  typedef struct V2dGradeParams {
      float brightness;   /* 0..2, 1 = identity */
      float contrast;     /* 0..2 around 0.5, 1 = identity */
      float saturation;   /* 0..2, 1 = identity */
  } V2dGradeParams;
  void v2d_grade_draw(Texture2D texture, Rectangle source, Rectangle dest,
                      const V2dGradeParams *params);
  ```
  - `params == NULL` → identity `{1,1,1}`; each value clamped `[0,2]` (NaN → 1);
    invalid/cube handle skips with a one-time warning; current blend, painter's order,
    `DrawTexturePro` geometry semantics, WHITE tint, no frame-path alloc/lock/log.
  - `shaders/grade_f.cg` (reuses `quad_v`): `sampler2D uTex : TEXUNIT0`, `float4 uGrade`
    = (brightness, contrast, saturation, 0); single texture tap; contrast around 0.5,
    brightness multiplier, saturation via luma `(0.299,0.587,0.114)`; result × vColor,
    alpha unchanged; identity params return the source exactly.
  - Batch/program: add `V2D_PROG_GRADE` (count 7); 32-byte union `run` layout
    `{uint32_t texture; float brightness; float contrast; float saturation;}`
    (16 bytes); `v2d_batch_set_grade()` closes runs on change; non-grade commands zero
    grade fields; `program_uses_texture()` includes GRADE; register `grade_f` in
    `V2D_SHADER_COUNT 7→9` / `V2dGfxShaderSet.grade_f` / `V2dGfxProgram.u_grade`;
    submit binds texture, sets vertex `uScreen` + fragment default uniform `uGrade` and
    draws the static quad IB like other textured runs.
  - Host `tests/test_grade.c` + `test_frame_alloc` extension; GXM mock/test checks
    counts: `vp_count=2`, `without_blend=7`, `with_blend=30`, `fp_count=37` (1 clear
    without-blend + 6 texture program kinds × 6 blends), `uGrade` uniform write and
    grade submit.

### S23-T2 — Low-res CRT benchmark and hardware verification

- **No public low-res effect helper API:** document/bench the Galaga pattern (LL-118).
  Extend `examples/bench_suite` with:
  - route 18 `effect_crt_lowres`: a 480×272 source RT (rendered once) + a 480×272
    point-filtered CRT target RT; per frame render `V2D_EFFECT_CRT` from 480 source to
    480 target, then 2× point `DrawTexturePro` to 960×544 (count 960×544, 300 frames);
  - route 19 `grade` (960×544 single-tap grade over the effect source RT);
  - routes 20–22 `transition_fade`, `transition_dissolve`, `transition_wipe` over two
    persistent 960×544 source RTs (from/to rendered once); progress animated with `t`;
  - default suite becomes **27 route windows**; extend the focused single-route option
    (`-DBENCH_EFFECT_ONLY=ON`, `bench_route.txt`) to accept 11–22 with the same 300
    measured frames / warm-up 0 mode and log format.
- Extend `examples/raylib_effects`:
  - add transition cases (two RTs: from = existing scene, to = distinct second scene) at
    progress 1/2/0,0.5,1 with probes (FADE midpoint blend, DISSOLVE deterministic
    mixed/coverage, WIPE_LEFT half reveal, edge/NONE sanity) and screenshots
    `fx_transition_fade.png`, `fx_transition_dissolve.png`, `fx_transition_wipe.png`;
  - add grade cases (identity, saturation 0 grayscale, brightness 0.5, contrast 1.5)
    with probes against expected channel math and `fx_grade.png`;
  - add focused `-DV2D_EFFECTS_V21_ONLY=ON` (runs transition/grade checks + screenshots
    only, like the existing chain-only mode) so the console stall window is avoided;
  - keep the default full example compiling all sections.
- Hardware verification on PCH-1000 fw 3.70: focused transition/grade run PASS +
  screenshots; `effect_crt_lowres` focused 3-repeat bench (expected ~60 fps like
  Galaga), plus `grade`/transition fill-cost medians with conditions; clean shutdown,
  no new core dumps; record logs/screenshots under `/tmp/s23-fx*` and update
  `docs/hardware.md`/recipes/LL.

### S23-T3 — Docs, API freeze update and v2.1.0

- Update `docs/api-stability.md`: v2.1.0 additive minor (no deprecations; list
  transition/grade in stable extensions), `docs/api.md` (569→571 documented functions,
  v2d extensions 30→32, types/notes for transitions/grade, shader family transition/grade,
  27 bench routes, effects example checks), regenerate ledger (raylib 515/630 unchanged;
  extensions 32), update counts in README/plan.
- Recipes: add `docs/recipes/gxm-2d-transition-and-grade.md` (two-sampler GXM setup,
  unit-1 state/mock, transition math, grade formula, low-res CRT benchmark pattern,
  probes) and index; LL entries for two-sampler binding/mock, deterministic dissolve,
  grade math, low-res CRT fill cost, and release/review notes; skill refs
  (`gxm-renderer.md`, `raylib-compat-and-testing.md`, `profiling-and-benchmarking.md`,
  `release-and-publish.md`, `SKILL.md`) + `install_skill.sh`.
- Release notes `docs/release-notes-v2.1.md`; design D-072 pinned / D-073 results;
  version `2.1.0` in `include/v2d.h` and `CMakeLists.txt`; tag `v2.1`; `check_release.sh`
  green (34 host tests, 571 docs, ledger 515/630 + 32 extensions, 47 VPKs, no-GL,
  frame invariants).

## Tasks

| Id | Task | Acceptance | Status |
|---|---|---|---|
| S23-T0 | Transition types/API, `transition_f.cg`, `V2D_PROG_TRANSITION`, second texture unit/state/mock/host tests | host/GXM mock green; transitions verified in example/hardware | done — 34/34 host, mock 7/30/37, hardware 16/16 V21 PASS (FADE/DISSOLVE/WIPE probes + screenshots) |
| S23-T1 | Grade API/types, `grade_f.cg`, `V2D_PROG_GRADE`, shader table 7→9, host tests | host 34; GXM mock counts 7/30/37; grade probes pass | done — `grade_f` compiled 400 B; identity/sat0/brightness/contrast probes PASS |
| S23-T2 | Bench routes 18–22 (low-res CRT, grade, 3 transitions), effects-example transition/grade checks + focused mode, hardware runs | 3-repeat focused medians; PASS + screenshots; clean shutdown | done — 27 default windows; 3-repeat medians low-res CRT 60.2 fps, grade 60.3, transitions 60.2; screenshots 960×544; clean shutdown |
| S23-T3 | API docs/ledger/stability, recipe/LL/skill, release notes/D-072/D-073, v2.1.0 | `check_release.sh` green; tag `v2.1` | done — docs 571, ledger 515/630 + 32 extensions, 34 tests, 47 VPKs; skill installed; tag `v2.1` |

## Implementation order

1. **S23-T0** transition shader/batch/second texture unit + host/mock tests.
2. **S23-T1** grade shader/batch/program + host/mock tests.
3. **S23-T2** bench routes, effects-example checks/focused mode, hardware verification.
4. **S23-T3** docs/API/ledger/recipe/LL/skill, v2.1.0 release and tag `v2.1`.

## Exit criteria

- [x] `v2d_transition_draw` supports NONE/FADE/DISSOLVE/WIPE_LEFT/RIGHT/UP/DOWN with
      progress/time, two textures on units 0/1, current blend, painter's order,
      validation/warnings and no frame-path allocation; host/GXM-mock/hardware verified.
- [x] `v2d_grade_draw` supports brightness/contrast/saturation with identity defaults,
      clamping, validation and single-tap shader; host/GXM-mock/hardware verified.
- [x] Shader table 9 blobs, 7 program kinds, 37 fragment programs; GXP cache first/hot
      run behavior unchanged; `check_no_gl.sh` passes.
- [x] Bench suite has 27 default route windows including `effect_crt_lowres`, `grade`,
      and transitions; focused 3-repeat hardware medians recorded; `effect_crt_lowres`
      reaches ~60 fps at default clocks.
- [x] `raylib_effects` transition/grade checks + screenshots pass on PCH-1000; focused
      build used to stay within console stall window; clean shutdown/no core dumps.
- [x] Host 34 tests, docs 571, ledger 515/630 + 32 extensions, 47 VPKs,
      `check_release.sh` green; API stability/docs/recipe/LL/skill updated; release
      notes v2.1, D-072/D-073, version 2.1.0, annotated tag `v2.1`.

## Lessons and recipes

- LL entries: two texture units on GXM (`sceGxmSetFragmentTexture(ctx,1,...)`, state
  cache, mock); deterministic dissolve/wipe math and per-pass probes; grade formula and
  identity/NaN/clamp tests; low-res CRT 60fps benchmark vs full-res 41fps; effect
  extension test/program count arithmetic.
- Recipe `gxm-2d-transition-and-grade.md` (and cross-links from the effect recipe).
- Skill refs updated + installed (diff empty).

## Results (2026-12-26)

- **Implementation detail vs D-072 pin:** the 32-byte `V2dDrawCmd` couldn't hold five
  transition values; kind is stored in the existing `reserved` byte and `u.trans` holds
  `{texture, texture2, progress, time}` (16 B). Grade uses `u.grade {texture,
  brightness, contrast, saturation}`. `V2dDrawCmd` stays 32 bytes (static assert).
- **Tests:** host 34/34 (`test_transition`, `test_grade`, `test_frame_alloc` includes
  both with 0 allocations); GXM mock accepts texture index 1 (`texture2_binds`),
  `uTex2` resource 1, `uTransition`/`uGrade`, fragment table 64; expected counts
  `vp=2`, `without_blend=7`, `with_blend=30`, `fp=37`.
  Shader table 9 blobs; first hardware compile `transition_f` 1868 B
  (`transition_f_E3E6DA39.gxp`), `grade_f` 400 B (`grade_f_40C483F3.gxp`), cached.
- **V21 example hardware (PCH-1000 fw 3.70, default clocks, build
  `v2d-824309a-20261226T151304Z`):** focused `-DV2D_EFFECTS_V21_ONLY=ON`
  `FX SUMMARY pass=16 fail=0`: FADE center `128→(164,104,84)→(200,80,40)`;
  DISSOLVE mid `to=4050/8160`; WIPE_LEFT `(240,300)=to, (720,300)=from`, WIPE_RIGHT/UP/
  DOWN correct; grade identity, sat0 red `76,76,76` yellow `226,226,226` bg `90,90,90`,
  brightness 0.5 center 64/red 128, contrast 1.5 bg `32,80,128`; screenshots
  `fx_transition_fade/dissolve/wipe.png`, `fx_grade.png` 960×544; clean shutdown, no
  core dumps.
- **Bench (focused single-route, routes 18–22 ×3, same build/VPK sha, clean):**
  `effect_crt_lowres` draw 366 µs/cpu 16,584/wall 16.61/fps 60.2 (draws 1200/verts
  4200/tex_sw 600); `grade` 7/16,577/16.59/60.3 (600/2100/300); `transition_fade`
  8/16,577/16.60/60.2 (600/2100/600); `transition_dissolve` 8/16,593/16.61/60.2;
  `transition_wipe` 8/16,597/16.61/60.2. Default suite now 27 route windows; focused
  route file accepts 11–22.
- **Docs/release:** api 571 functions / 32 extensions, ledger 515/630, api-stability
  v2.1 additive minor, recipe `gxm-2d-transition-and-grade.md`, LL-120..LL-122,
  hardware/profiling tables, skill installed, release notes v2.1, design D-073,
  version 2.1.0, `check_release.sh` green, final 2.1.0 focused V21 smoke 16/16 with
  shader cache hits (build `v2d-824309a-20261226T152010Z`), tag `v2.1`.

## Notes

- Count arithmetic: prior 32 host tests + `test_transition` + `test_grade` = 34;
  documented public functions 569 + 2 = 571; v2d extensions 30 + 2 = 32; raylib ledger
  stays 515/630 (115 absent); default VPKs stay 47 (no new example VPK); bench windows
  22 → 27; shader blobs 7 → 9; program kinds 5 → 7; fragment programs 25 → 37.
- The low-res CRT path is a documented/benchmarked pattern, not a new public API; keep
  `v2d_effect_draw`'s existing pixel output untouched.
- Console LL-055 stall state persists on long multi-route/full-example runs; use the
  existing focused single-route bench mode and add a focused `V2D_EFFECTS_V21_ONLY`
  build for the new example checks; back up/restore any device files you touch.
