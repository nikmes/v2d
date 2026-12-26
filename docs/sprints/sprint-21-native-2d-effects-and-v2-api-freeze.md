# Sprint 21 — Native 2D post-processing effects and v2.0 API freeze

> Status: done (2026-12-26) · Depends on: S20 (v1.9.0) · Deliverable: a native
> SceGxm 2D effect pass with built-in effects (scanlines, vignette, CRT, desaturate,
> pixelate) on render-target textures, host/GXM-mock/hardware verification, API stability
> policy and v2.0.0 release

## Goal

Close the last known 2D presentation gap (the CRT/filter post-process that was deferred
from the Galaga port) with a small, **native** 2D effect pass and then freeze the public
API for v2.0:

- add one public extension, `v2d_effect_draw`, which draws a texture (typically a
  `RenderTexture2D` scene) through an effect fragment shader with a kind, strength and
  time; built-in effects: scanlines, vignette, CRT (warp + scanlines + chromatic split),
  desaturate and pixelate;
- keep raylib's `Shader`/3D/shader APIs absent (the raylib ledger stays 515/630,
  115 absent); this is a native v2d extension, not a GLSL layer;
- validate pixel output on hardware for every effect and prove the existing 2D paths
  are unchanged when effects are not used;
- document an API stability/versioning policy and release v2.0.0 with the public 2D
  surface frozen for v2.x.

## Scope / non-goals

- In scope: `effect_f.cg` fragment shader, shader-cache/embedding/program plumbing,
  effect batch state/command fields, `v2d_effect_draw` + `V2dEffect` + `V2dEffectParams`
  in `include/v2d.h`, host tests + GXM mock tests, an effects example VPK, hardware
  screenshots/pixel probes, API stability doc (`docs/api-stability.md`), API docs/ledger
  updates (raylib counts unchanged; v2d extensions 29→30, documented 568→569), recipe/
  lessons/skill, v2.0.0 release.
- Non-goals: arbitrary user-supplied Cg/GLSL shaders or raylib `LoadShader`/
  `BeginShaderMode` compatibility (SceGxm/Cg runtime compilation and a generic uniform/
  sampler API are out of scope); 3D/VR/automation (106 absent functions remain absent);
  multi-pass effect chains (a game can call `v2d_effect_draw` per pass if it manages its
  own render targets, but no new chain engine); changing the fixed shader family's
  existing programs or the 2D batch vertex format; changing 960×544 or clocks.
- Scope guard: one effect program with uniform branch selection, one public function,
  no public struct size/layout changes to existing raylib types; no GL/EGL/vitaGL code,
  no Sony module redistribution.

## Baseline and verified survey (2026-12-26)

- **Ledger/API at v1.9**: raylib 515/630 implemented (all 2D-relevant areas 100%),
  115 absent (106 3D/shaders/VR/automation + 9 PSP platform); documented public
  functions 568 (515 raylib + 24 superset helpers + 29 v2d extensions). `include/v2d.h`
  has no effect/shader extension; raylib `Shader` types/functions remain absent.
- **Renderer/shader architecture**:
  - fixed shader set in `shaders/`: `clear_v.cg`, `clear_f.cg`, `quad_v.cg`,
    `solid_f.cg`, `rgba_f.cg`, `mask_f.cg`; embedded by `tools/embed_shaders.py` into
    `${V2D_GEN_DIR}/v2d_builtin_shaders.{c,h}` (`src/CMakeLists.txt` lists
    `V2D_CG_FILES` and passes the filenames), compiled at runtime by
    `src/platform/vita/v2d_vita_shader.c` through `SceShaccCg` with GXP cache files
    under `ux0:data/<TITLE>/shaders/` (7-slot shader descriptor table
    `V2D_SHADER_COUNT`, `V2D_SHADER_CACHE_TAG`).
  - `src/gfx/vita/v2d_gfx_program.c` registers each program with
    `SceGxmShaderPatcher`, creates vertex/fragment programs for every blend mode and
    stores uniform parameter pointers (`u_screen`, `u_clear_color`, `u_tex`) in
    `V2dGfxProgram`; `v2d_gfx_submit.c` sets vertex/fragment default uniforms with
    `sceGxmReserve*DefaultUniformBuffer` and dispatches `V2D_CMD_CLEAR`,
    `V2D_CMD_RUN`, `V2D_CMD_SCISSOR_*`.
  - batch state in `src/core/v2d_batch.h`: `V2dProgramKind` = SOLID, CLEAR, RGBA, MASK
    (count 4); 32-byte `V2dDrawCmd` with `u.run.texture` and three reserved words;
    `V2D_BATCH_MAX_QUADS 8192`; `V2dBatch` caches program/blend/texture and closes a
    run on state changes; painter order preserved.
  - render targets (`BeginTextureMode`/`EndTextureMode`) already sample RT textures
    through the `rgba` program with linear `U8U8U8U8_ABGR` textures; the Galaga port
    renders its 480×272 canvas to an RT and blits with `DrawTexturePro`.
  - `quad_v.cg` takes `s16.4` positions, `f16` UV, `u8x4` color and `uScreen`; fragment
    programs receive `vColor`/`vUV` and optional `sampler2D uTex`.
- **GXM mock/host tests**: `tests/gxm_mock` fakes GXM programs/state/submit; host tests
  total 31 (after S19) include `test_batch`, `test_gxm_mock`, `test_sprites`,
  `test_frame_alloc`. New shader/program/pipeline changes must extend the mock and
  remain zero-allocation in the frame path.
- **Galaga backlog**: native CRT post-process for the Galaga port was deferred from S12
  (release notes v1.1/v1.2 known limitations), with `GALAGA_CRT=0` compiled out. S21
  supplies the library-level post-process primitive; wiring it into Galaga is optional
  follow-up in the sibling project.
- **Hardware**: PCH-1000 fw 3.70; `examples/` has patterns for screenshot/pixel-probe
  examples (`raylib_2d_gaps`, `raylib_core_gaps`, `text_spike`) and
  `scripts/deploy.sh`; shader cache first-run/hot-run behavior is covered by recipes
  `shacccg-runtime-shader-cache.md` / LL entries.

## Pinned decisions (2026-12-26, D-066)

### S21-T0 — Public effect API and batch command layout

- Add to `include/v2d.h` (native extension; raylib header untouched):
  ```c
  typedef enum V2dEffect {
      V2D_EFFECT_NONE = 0,
      V2D_EFFECT_SCANLINES,
      V2D_EFFECT_VIGNETTE,
      V2D_EFFECT_CRT,
      V2D_EFFECT_DESATURATE,
      V2D_EFFECT_PIXELATE,
      V2D_EFFECT_COUNT
  } V2dEffect;

  typedef struct V2dEffectParams {
      float strength;   /* 0.0..1.0; clamped; 0 = passthrough; NULL params = defaults */
      float time;       /* seconds; optional animation (CRT flicker/roll) */
  } V2dEffectParams;

  void v2d_effect_draw(Texture2D texture, Rectangle source, Rectangle dest,
                       V2dEffect effect, const V2dEffectParams *params);
  ```
  - `params == NULL` uses `{ strength = 1.0f, time = 0.0f }`; `strength` is clamped to
    `[0,1]`; `V2D_EFFECT_NONE` records a normal textured quad (blend current mode) so
    callers can disable effects without branching; invalid texture handle (`id == 0`,
    zero size, invalid/cube handle) and out-of-range effect fall back to no draw /
    `V2D_EFFECT_NONE` with a one-time warning through the existing warning path.
  - Must be called between `BeginDrawing` and `EndDrawing`; can be called inside
    `BeginTextureMode`; uses the current blend mode (reset to ALPHA each frame as
    existing `BeginDrawing` does). Does not allocate/lock/log in the frame path.
  - Add `V2D_PROG_EFFECT` to `V2dProgramKind` (program count 5). Reuse the existing
    32-byte `V2dDrawCmd` layout: replace `run.reserved[3]` with named fields
    `uint32_t effect; float strength; float time;` (still 16 bytes for the union;
    `_Static_assert(sizeof(V2dDrawCmd) == 32)` stays). `v2d_batch_set_state` compares
    program/blend/texture; add an effect-state setter so consecutive draws with
    different effect/params close the run; non-effect commands write effect=0 and
    zero strength/time.
- Host tests (new `tests/test_effect.c`, host total 32) cover: valid quad vertices/UV/
  texture/program/effect/strength/time in the recorded batch command; `params==NULL`
  defaults; strength clamping; `V2D_EFFECT_NONE` behavior; invalid texture/effect
  no-op/warning; blend and painter order; run splitting on effect change; zero frame
  allocation; batch error/ring-full path. No new allocator use.
- Acceptance: host tests and existing `test_batch`/`test_gxm_mock` pass; header API
  docs updated (one function, two types) and `check_api_docs` green.

### S21-T1 — Effect shader, program plumbing and GXM submit

- Add `shaders/effect_f.cg` (fragment only; reuse `quad_v.cg` vertex program):
  uniforms `sampler2D uTex : TEXUNIT0`, `float4 uEffect` (x = effect kind, y = strength,
  z = time, w = unused), `float4 uTexSize` (source texture width/height in x/y, for
  texel-space effects), plus `vColor`/`vUV` inputs; output premultiplied half4 color.
  Implement the five effects in one program using uniform branches:
  - SCANLINES: darken every other source-texel row by `strength * 0.35` (crisp 2-step
    or soft cosine; pinned visually in T2);
  - VIGNETTE: radial darken with `smoothstep` around the centered UV, scaled by
    `strength`;
  - CRT: slight barrel remap of UV (clamped/dark outside), scanline modulation,
    horizontal RGB channel split (chromatic aberration) scaled by `strength`, optional
    small `time`-driven rolling/flicker term;
  - DESATURATE: blend texture color toward luminance by `strength`;
  - PIXELATE: quantize UV in source-texel space with block size
    `1 + floor(strength * 15)`; sample at block centers.
  NONE/unknown: sample `uTex * vColor`.
- Wire the shader end to end:
  - add `shaders/effect_f.cg` to `V2D_CG_FILES`/embed command and the shader
    descriptor table (`V2D_SHADER_COUNT` 6→7, name `effect_f`), preserving the GXP
    cache key/tag scheme (first run compiles/caches, later runs load cache);
  - add `effect_f` to `V2dGfxShaderSet`, register it in
    `v2d__gfx_programs_init` (all blend modes like the other texture programs), and
    store `u_effect`/`u_tex_size` uniform pointers in `V2dGfxProgram`; release/reg
    ordering in shutdown updated;
  - in `v2d_gfx_submit.c` handle `V2D_PROG_EFFECT`: bind the program and texture like
    RGBA, set vertex `uScreen`, reserve fragment default uniform buffer and write
    `uEffect` {kind, strength, time, 0} and `uTexSize` from the bound texture's
    dimensions, then draw with the existing quad static index buffer; stats
    (`draw_calls`/`vertices`/switches) count it like a normal textured run;
  - make `program_uses_texture()` include `V2D_PROG_EFFECT` so texture state changes
    close runs correctly; ensure stale texture handles skip drawing as RGBA does.
- Extend the GXM mock for fragment uniform buffers/fragment programs as needed; host
  `test_gxm_mock` verifies program registration pointers, `V2D_PROG_EFFECT` path issues
  the expected vertex/fragment uniforms, texture binding and draw call; no real
  shader compilation on host.
- Acceptance: Vita build compiles/embeds/link the new shader; hardware first run logs
  shader cache compile and second run loads cached GXP; `check_no_gl.sh` passes;
  GXM mock test green.

### S21-T2 — Effects example, visual tuning and hardware pixel verification

- Add a hardware example (name pinned at implementation; e.g.
  `examples/raylib_effects`, title `VITD00001`/shared template sce_sys) that:
  - renders a deterministic 480×272 (or 960×544) RT with a high-contrast grid,
    color bars, gradient, text and moving marker; draws it to the screen once with
    `V2D_EFFECT_NONE` and once per effect (side-by-side or sequential frames), with a
    parameter sweep of `strength` 0.0/0.5/1.0 and a moving `time` for CRT;
  - captures screenshots to `ux0:data/VITD00001/` (outside any timing claims) and logs
    probe results at fixed coordinates (e.g. `FX effect=%d strength=%.2f probe=...`
    and a PASS/summary line) so pixel changes are objectively verified against
    `V2D_EFFECT_NONE` (e.g. scanlines alternate rows darker, vignette corners darker
    than center, desaturate channels equal at strength 1, pixelate blocks uniform,
    CRT shifts channels/darkens edges, NONE equals the normal `DrawTexturePro` output);
  - runs a short multi-frame loop to verify no crashes/leaks and clean shutdown.
- Tune effect constants visually on the PCH-1000 screen using the screenshot cycle;
  the expected default look is documented in `docs/api.md`/recipe. `v2d_effect_draw`
  with `V2D_EFFECT_NONE` must be pixel-identical to `DrawTexturePro` on the same
  source/dest.
- Hardware verification: install the example VPK, run on PCH-1000 fw 3.70, collect
  screenshots (960×544) and probe log, verify all effect kinds and strength/time
  changes; verify `shutdown: complete` and no new core dumps; check `v2d_stats`
  texture/program switch counts and memory flat over the run.
- Performance sanity (Grade B/D only, not a quoted Grade A claim): measure record cost
  of one full-screen effect quad at 960×544 and note it in the recipe; ensure no
  frame-path allocations or `sceGxmFinish`.
- Acceptance: every effect verified by hardware pixels and logs; NONE bit-identical to
  plain blit; no GL; clean shutdown.

### S21-T3 — API freeze, docs and v2.0.0 release

- Add `docs/api-stability.md` (or a clearly linked section in `docs/api.md`) defining:
  - public surface = `include/raylib.h` 2D subset + `include/v2d.h`; semver policy
    (`v2.x` adds functions/types compatibly; breaking removals/signature changes require
    a major version; raylib baseline tracked in the ledger); ABI note (static library
    built by app, no binary ABI promise across compiler flags); what is stable
    (all v2d native extensions including `v2d_prof_*`/`v2d_effect_draw`, structs/enums);
    what is out of scope (106 3D/shader/VR/automation functions, 9 PSP platform
    functions, raylib `Shader` APIs); deprecation process (document + warning one
    minor before removal); version/build-id reporting (`v2d_version`,
    `v2d_build_id`).
  - Update `docs/api.md` with `v2d_effect_draw`/`V2dEffect`/`V2dEffectParams` rows and
    notes; regenerate ledger: raylib 515/630 unchanged, v2d extensions 29→30,
    documented public functions 568→569, types list updated; `check_api_docs` and
    `gen_compat_ledger.py --check` green.
- Final API audit before freeze: ensure every public header symbol is documented or
  intentionally internal (`v2d__`), no accidental exports, `include/raylib.h` 2D
  signatures match the 6.5-dev baseline (0 type mismatches, 4 param-name-only),
  `check_no_gl.sh` passes, release gate includes 47 VPKs (new effects example; record
  the actual count) and host tests 32.
- Update template/getting-started: mention `v2d_effect_draw` in the rendering section
  and API stability note; add a recipe (working title `gxm-2d-effect-shader.md`) for
  the effect pass, shader cache and pixel verification; update `docs/lessons-learned.md`
  (LL-* for uniform branch effect shader, texel-space effects, fragment uniform
  buffers, NONE parity), recipe index, skill refs, re-run `install_skill.sh` (diff
  empty).
- Release v2.0.0: bump `include/v2d.h`/`CMakeLists.txt` to 2.0.0; `docs/release-notes-v2.0.md`
  summarizing the 2D library, measured performance (S19), real-world validation (S20),
  effects + API stability; design D-066 pinned / D-069 results; plan/README/index/sprints
  README updated (S00–S21 done, v2.0.0); `scripts/check_release.sh` green; commit and
  annotated tag `v2.0`.

## Tasks

| Id | Task | Acceptance | Status |
|---|---|---|---|
| S21-T0 | `v2d_effect_draw` API/types, `V2D_PROG_EFFECT`, 32-byte command effect fields, host `test_effect` | host tests 32 + batch/gxm mock green; no alloc; api docs updated | done — `test_effect` + `test_frame_alloc` pass, `test_gxm_mock` green, `check_api_docs` 569 |
| S21-T1 | `effect_f.cg` shader, embedding/cache/program/uniform plumbing, `quad_v` reuse, GXM mock | Vita builds; GXP cache first/hot run; `check_no_gl`; mock test green | done — compiled/cached 1844 B (`effect_f_CF55D4F4.gxp`), later cache hits; mock expects 7 shaders/25 FPs |
| S21-T2 | Effects example + hardware screenshots/pixel probes + NONE parity/visual tuning | all effects verified on PCH-1000; NONE equals `DrawTexturePro`; clean shutdown | done — PCH-1000 fw 3.70 `FX SUMMARY pass=38 fail=0`, hash parity, 7 screenshots 960×544, record 5 µs (grade D), `shutdown: complete` |
| S21-T3 | `docs/api-stability.md`, API/ledger counts, recipes/LL/skill, v2.0.0 release | docs/ledger checks green; `check_release.sh` green; tag `v2.0` | done — docs 569, ledger 515/630 + 30 extensions, 47 VPKs, LL-111..LL-114, recipe, skill installed, tag `v2.0` |

## Implementation order

1. **S21-T0** API/batch command fields + host tests.
2. **S21-T1** shader + program/uniform plumbing + GXM mock.
3. **S21-T2** effects example, visual tuning, hardware pixel verification.
4. **S21-T3** API stability/API docs/ledger/recipes/LL/skill, v2.0.0 release.

## Exit criteria

- [x] `v2d_effect_draw` supports NONE, SCANLINES, VIGNETTE, CRT, DESATURATE, PIXELATE
      with strength/time semantics, current blend, painter order, no frame-path
      allocation/locks/logging, and `V2D_EFFECT_NONE` matches `DrawTexturePro` at the
      pixel level on hardware.
- [x] New `effect_f.cg` compiles through `SceShaccCg` on hardware, caches GXP (first/hot
      run verified), links with no GL and keeps the 32-byte `V2dDrawCmd`; GXM mock tests
      cover the effect submit path.
- [x] Host tests (32) and GXM mock pass; `check_no_gl.sh` passes; `check_release.sh`
      green with updated VPK count (47 with the effects example) and docs counts (569
      documented functions, extensions 30, raylib 515/630, 115 absent).
- [x] Hardware screenshots/probes for every effect on PCH-1000 fw 3.70 recorded with
      device/firmware/clocks/build id; clean `shutdown: complete`; no core dumps.
- [x] `docs/api-stability.md` published, API docs/ledger regenerated and checked; recipe/
      LL/skill installed; v2.0.0 release notes, D-066/D-069, plan/README/index/sprints
      updated, annotated tag `v2.0`.

## Lessons and recipes

- LL entries for: uniform-branch single fragment shader for multiple effects (Cg
  uniform branching/compile limits), texel-space effect coordinates from bound texture
  size, fragment default uniform buffers alongside vertex uniforms, GXP cache/descriptor
  table extension (6→7 shaders), NONE parity verification, pixel-probe verification of
  effects on hardware, API freeze/semver practice.
- Recipe `gxm-2d-effect-shader.md` (effect pass, shader embedding/cache, uniform
  binding, hardware probes); update `docs/recipes/README.md` and
  `vita-screenshot-readback.md`/`shacccg-runtime-shader-cache.md` links if needed.
- Skill: update `references/gxm-renderer.md`, `references/raylib-compat-and-testing.md`,
  `references/release-and-publish.md`; re-run `scripts/install_skill.sh`, verify diff
  empty.

## Results (2026-12-26)

- **Code:** `include/v2d.h` adds `V2dEffect`/`V2dEffectParams`/`v2d_effect_draw`;
  `V2D_PROG_EFFECT` and 32-byte `V2dDrawCmd` effect fields in `src/core/v2d_batch.*`;
  `v2d_effect_draw` in `src/core/v2d_draw.c` (NONE delegates to `DrawTexturePro`,
  validation one-time warnings, clamping); `shaders/effect_f.cg`; shader table 6→7,
  program registration for all blends with `u_effect`/`u_tex_size`, fragment default
  uniform binding in submit; GXM mock `uEffect`/`uTexSize` support.
- **Tests:** host 32/32 (`test_effect` new, `test_frame_alloc` includes an effect draw,
  `test_gxm_mock` expects 5 without-blend / 20 with-blend / 25 fragment programs).
- **Example/hardware:** `examples/raylib_effects` (`v2d_effects.vpk`, default VPKs 47);
  PCH-1000 fw 3.70, default clocks 333/222/111/111, build
  `v2d-f801be9-20261226T125321Z`: first run compiled/cached `effect_f` (1844 bytes,
  `effect_f_CF55D4F4.gxp`), later runs cache hit; `FX SUMMARY pass=38 fail=0 draws=312
  vertices=19656 tex_live=2 tex_bytes=1048576 cdram=5226496/33554432 main=0/8388608`;
  NONE/DrawTexturePro full-image hash equal; all effect strength 0/0.5/1.0 probes pass;
  CRT time 0 vs 3.0 center 128→136; record cost min/avg 5/5 µs over 17 samples (CPU
  record only, grade D); `shutdown: complete`, no core dumps; screenshots
  `fx_none/scanlines/vignette/crt/crt_anim/desaturate/pixelate.png` 960×544 saved in
  `/tmp/s21-fx` and on device `ux0:/data/VITD00001/`.
- **Known environment notes:** example `BeginTextureMode` must run inside
  `BeginDrawing`/`EndDrawing`; FPS overlay plugin occupies top-left display pixels
  (corner probes moved to bottom-left); CRT warp moves edge boundaries (split probe on a
  centred strip). Captured in LL-111..LL-113 and the recipe.
- **Docs/release:** `docs/api-stability.md`, `docs/api.md` (569 documented, 30
  extensions), regenerated ledger (515/630, 115 absent), recipe
  `docs/recipes/gxm-2d-effect-shader.md`, LL-111..LL-114, skill updated/installed,
  release notes v2.0, design D-069, versions `2.0.0`, `check_release.sh` green, tag
  `v2.0`.

## Notes

- Created from v2d v1.7 state (S18 results and current `src/gfx/vita`, shader sources,
  batch layout, render-target paths, test layout); assumes S19/S20 deliver v1.8/v1.9
  with host tests 31 and v2d extensions 29 before S21 starts.
- Expected counts after implementation: host tests 32 (new `test_effect`), documented
  public functions 569, v2d extensions 30, raylib ledger 515/630 (115 absent), default
  VPKs 47 (new effects example; confirm at implementation), profiling/HUD VPKs only in
  `build/vita-prof`.
- Scope boundary: this is a fixed set of native built-in effects; arbitrary user shader
  uploads/GLSL/raylib `Shader` compat remain out of scope and documented in
  `docs/api-stability.md`. `v2d_effect_draw` draws the source texture through a single
  effect pass; callers can chain passes using their own render targets if needed.
