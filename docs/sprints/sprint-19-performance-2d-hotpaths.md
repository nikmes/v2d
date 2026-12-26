# Sprint 19 — Performance pass: 2D renderer CPU hot paths (shapes, batcher, sprites)

> Status: done (2026-12-26) · Depends on: S18 (v1.7.0) · Deliverable: primitive-split
> shape diagnostics, a faster batch / vertex / shape / sprite record path justified by
> S18 measurements, hardware A/B evidence with `bench_report.py`, v1.8.0 release

## Goal

Use the S18 profiling and benchmarking infrastructure to remove the CPU cost that
dominates the 2D record path on the test console at its **default clocks
(333/222/111/111 MHz)**. S18 measured the baseline; S19 must make the CPU-bound routes
materially faster without changing visible output, public API or frame-path rules.

Targets on PCH-1000 fw 3.70, default clocks, Release Grade A (`v2d_bench333`, 3 repeats,
same route set with the new diagnostic routes in both baseline and candidate):

| Route | S18 median `draw_avg_us` | S19 target | Minimum acceptance |
|---|---:|---:|---:|
| `shapes` 900 | 38,403 (25.7 fps) | ≤ 16,600 (60 fps) | ≥ 40% reduction |
| `bunnymark` 5,000 rot=1 | 14,540 (capped 59.7 fps) | ≤ 10,000 | ≥ 25% reduction |
| `bunnymark` 10,000 rot=1 | 29,469 | ≤ 16,600 (60 fps) | ≥ 30% reduction |
| `bunnymark` 20,000 rot=1 | 58,928 | measured/reported | no regression |
| `bunnymark_rot0` 5,000 | 11,152 | measured/reported | improve with 5k rot=1 |
| `text` 20 lines | 5,088 | ≤ baseline | no regression |
| `blit_opaque` / `blit_alpha` | 8 | GPU-bound | within run spread |
| `audio_mix`, `input_queries`, load ops | 1,329/307 µs, load lines | healthy | no regression; audio 0 errors |

If a target is missed, record the measured median, the localised bottleneck and the
rejected experiments; keep only changes that beat run-to-run spread and do not regress
another route (same discipline as `docs/profiling-and-benchmarking.md`).

## Scope / non-goals

- In scope: new primitive-split shape bench routes; an internal fast quad emitter and
  vertex-conversion cleanup; shape emit/tessellation overhead removal; sprite/text/draw
  call routing through the fast emitter; conditional triangle-list batch support if the
  measurements justify it; host equivalence tests; hardware A/B baseline/candidate runs;
  docs/lessons/recipes/skill; v1.8.0 release.
- Non-goals: changing the fixed 960×544 display or render-target scene model; public
  API/header changes (raylib ledger stays 515/630, v2d extensions stay 29, documented
  public functions stay 568); GPU/fill optimisation (the 8 µs blit route is already
  fill/GPU-bound and there is no public GPU timer); changing shader programs; changing
  default clocks (the library never changes clocks; 444 MHz may be reported separately
  but never mixed into a claim); audio/input/file/load optimisation; 3D/shaders/VR.
- Correctness invariants stay: painter's order, no allocation/locks/file I/O in the
  frame path, no `sceGxmFinish`, no GL/EGL/vitaGL, `V2D_PROFILING=OFF` release build has
  no span calls, and rendered pixels match the baseline for the same inputs.

## Baseline and verified survey (2026-12-26)

- **S18 baseline** (PCH-1000 fw 3.70, default clocks 333/222/111/111, Grade A
  `release333`, 3 repeats, recorded in `docs/release-notes-v1.7.md` and
  `docs/sprints/sprint-18-profiling-benchmarking-infrastructure.md`):
  bunnymark 1k/5k/10k/20k/5k-rot0 `draw_avg_us` = 2,970 / 14,540 / 29,469 / 58,928 /
  11,152; shapes 900 = 38,403 (25.7 fps); text 20 = 5,088; blit opaque/alpha = 8;
  audio_mix mix avg/max = 1,329/1,599 µs with 0 xruns/underruns/clipped; input_queries =
  307 µs; load ops logged. Span overhead is ≤~2.5% CPU; built-in HUD adds ~0.48–0.55 ms
  RECORD/frame and is Grade D only.
- **What the `shapes` route draws** (`examples/bench_suite/src/main.c` `route_draw`):
  500 `DrawCircleV` (radius 6–12, 36 segments each = 18,000 triangles), 200 `DrawLineEx`
  (thickness 1–4, one quad each), 100 `DrawRectangleRounded` (0.4 radius, 6 segments
  corners), 100 `DrawTriangle`. Every triangle is expanded to a 4-vertex quad slot by
  `v2d_batch_add_triangle_verts` (`src/core/v2d_batch.c`), so the combined route emits
  roughly 20–22k quad slots (≈1.0 MB of vertices per frame), close to the 1 MiB
  per-frame vertex ring segment (`V2D_RING_VERTEX_BYTES` in
  `src/platform/vita/v2d_vita_gxm.c`, 3 frame segments in flight) and above the
  8,192-quad run cap (`V2D_BATCH_MAX_QUADS`), which splits the frame into extra runs.
- **Record path today**:
  - `v2d_batch_add_quad_verts` (in `v2d_batch.c`) does one ring allocation per quad,
    computes `cosf/sinf` per quad whenever a Camera2D is active, computes
    `same_color`/premultiply per quad, converts every vertex with
    `v2d_s16_subpixel` (`float*16` + round + clamp) and `v2d_f16_from_float` (branchy
    float→half conversion), writes a temporary `V2dBatchVert tmp[4]` (20-byte structs)
    and then copies/NEON-stores it into the 12-byte `V2dVertex` ring. The 12-byte vertex
    layout is `s16.4 x,y`, `f16 u,v`, premultiplied `u8x4` color (`v2d_vertex.h`).
  - `v2d_batch_add_triangle_verts` expands a triangle to a quad with the third vertex
    duplicated.
  - `src/core/v2d_shapes.c` `emit_tri`/`emit_quad4` call `ensure_solid`, `apply_shape_uv`
    and `pack_color` per primitive; `DrawCircleSector` already uses a trig recurrence
    for the 36 segments.
  - `src/core/v2d_sprites.c` `v2d_draw_sprites` computes per-sprite source/UV math,
    `cosf/sinf` for rotation, corner arrays and a `V2dBatchVert v[4]`, then calls the
    generic quad path; `DrawTexturePro` and text glyphs (`v2d_text_draw_glyph_data`) do
    the same per quad.
  - `src/core/v2d_draw.c` `v2d_draw_quad` / `v2d__draw_mask_quad` use the generic quad
    path.
- **Existing tests**: `tests/test_batch.c` (quad/index/ring/state/scene), `test_vertex.c`
  (conversion edge cases), `test_shapes.c`, `test_sprites.c`, `test_text.c`,
  `test_frame_alloc.c` (zero allocation in frame record), `test_gxm_mock.c` (programs,
  state, submit). Host tests total 30 at v1.7.0. Release gate
  (`scripts/check_release.sh`) checks host tests, no-GL, API docs (568), ledger
  (515/630, 29 extensions), 46 VPKs and frame invariants.
- **Tooling limits**: vitagprof is not installed; psp2-tooling/vita-agent-use need fw
  3.65; the console is PCH-1000 fw 3.70. Localisation therefore uses Grade A
  primitive-split bench routes, `v2d_stats` draws/vertices deltas, the compile-out
  `PROF` spans (RECORD/SUBMIT/WAIT) in `build/vita-prof`, and existing examples/pixel
  checks; no GPU hardware counters are assumed.
- **Constraints from prior sprints**: `docs/lessons-learned.md` LL-056 records the
  per-vertex branch/uncached-ring write concerns; release builds compile profiling out;
  hardware evidence requires device/firmware/clocks/build id; benchmark comparisons must
  use identical route sets and clocks.

## Pinned decisions (2026-12-26, D-064)

### S19-T0 — Primitive-split shape bench routes and pre-optimisation baseline

- Split the `shapes` route geometry into four deterministic sub-routes in
  `examples/bench_suite/src/main.c`, sharing the exact same coordinates/colors/counts as
  the combined route (extract helpers so the combined and split routes cannot drift):
  - `shapes_circle` count 500 (`DrawCircleV`, radius `6 + (i % 7)`),
  - `shapes_line` count 200 (`DrawLineEx`, thickness `1 + (i % 4)`),
  - `shapes_rrect` count 100 (`DrawRectangleRounded`, 0.4, 6),
  - `shapes_tri` count 100 (`DrawTriangle`).
  Keep the existing `shapes` (900), `bunnymark`, `text`, `blit_*`, `audio_mix`,
  `input_queries`, `core_load` routes and log format unchanged. New `s_route` values
  7–10; all use the same `WARMUP_FRAMES` + `MEASURE_FRAMES` + `SetTargetFPS(60)`/vblank
  protocol. Expected added suite time ≈14 s (the four sub-routes together cost about
  one combined shapes route); default VPK count stays 46. `bench_report.py` parses routes
  generically; extend its self-test only if needed for the new names.
- Build and install the release333 VPK **before** any library change, run
  `scripts/bench_run.sh --variant release333 --repeats 3 --out /tmp/v2d-bench/s19-baseline`
  and record the baseline `BENCH` medians/ranges (including per-route `draws`/`vertices`)
  in the sprint notes and `docs/profiling-and-benchmarking.md`/release notes. This is
  the Grade A A/B baseline used later by `bench_report.py --baseline ... --candidate`.
- Acceptance: four new routes log valid `BENCH` lines; combined `shapes` median remains
  within run spread of S18; baseline report saved outside the repo (bench-results is
  gitignored).

### S19-T1 — Fast internal quad emitter and vertex conversion cleanup

- Add an internal fast quad emitter in `src/core/v2d_batch.h/.c` (not public API) that
  takes 4 precomputed float corners (TL, TR, BL, BR order), UVs, and an already-uniform
  RGBA color, writes `V2dVertex` records **directly** into the vertex ring (one ring
  allocation per quad, no `V2dBatchVert tmp[4]` staging copy) and produces bytes
  identical to `v2d_batch_add_quad_verts` for the same inputs. Keep the generic
  `v2d_batch_add_quad_verts`/`v2d_batch_add_triangle_verts` behavior for non-uniform
  colors (gradients) and existing callers.
- Hoist per-quad invariant work out of the emitter:
  - cache Camera2D `cos/sin` in `V2dBatch` when `v2d_batch_set_camera` is called instead
    of recomputing `cosf/sinf` per quad;
  - premultiply a uniform tint once per quad/draw call (not once per vertex);
  - allow callers to pass precomputed `f16` UVs for constant UVs (shapes: 0,0; sprites:
    four precomputed values per sprite) while keeping exact conversion semantics;
  - write `s16.4` positions with the same rounding/clamping as `v2d_s16_subpixel` and
    clamp to the same limits; any NEON conversion must be proven bit-identical to the
    scalar path on host (ties/rounding included) or be rejected.
- Preserve ring-full/error behavior (`b->error`), 8,192-quad run splitting, state
  splitting (`set_state`/`set_texture`), scene switches, command layout (32-byte
  `V2dDrawCmd`), and zero allocation/locks in the frame path.
- Host test: new/extended test (expected `tests/test_batch_fast.c`, host total 31)
  comparing fast emitter output byte-for-byte against the reference path over
  randomized quads (identity and Camera2D, uniform/premultiplied/alpha colors, UV
  ranges, negative/large coordinates, ring near-full), plus run-split and scene-switch
  checks; `test_vertex` edge values stay green; `test_frame_alloc` zero-alloc stays
  green.
- Acceptance: byte-identical vertices and command streams for equivalent calls; no new
  public symbol; all host tests and `test_gxm_mock` pass.

### S19-T2 — Shape record path

- Update `src/core/v2d_shapes.c` so shape primitives use the fast emitter and hoist
  per-primitive/loop work:
  - call `ensure_solid` and color packing once per public draw call rather than per
    emitted triangle/quad where the state cannot change inside the call;
  - skip `apply_shape_uv` work entirely on the default solid path (it already returns
    early, but keep the branch out of the hot loop and retain custom `SetShapesTexture`
    behavior exactly);
  - emit `DrawCircleSector`/arc/rrect/line/triangle/rect quads through the direct
    emitter without constructing temporary `V2dBatchVert` arrays;
  - keep segment counts, angle stepping, vertex order, winding, colors and pixel output
    identical (no visual change in the raylib examples/pixel probes).
- Host tests: existing `test_shapes` plus vertex-byte/golden checks for representative
  primitives (circle sector, ring/arc, rounded rect, thick line, triangle) on identity
  and Camera2D; hardware pixel probes for the same primitives must match the baseline
  tolerance.
- Acceptance: shapes route drops to target or the remaining gap is localised to a
  specific sub-primitive/sub-phase; no visual regression in examples.

### S19-T3 — Sprite, texture and text quad paths

- `v2d_draw_sprites` (`src/core/v2d_sprites.c`): hoist inverse texture size and constant
  source math, compute each sprite's four UVs and premultiplied packed tint once,
  split the `rotation == 0` and rotated loops (no corner-array/`Vector2[4]` temporaries),
  and call the fast emitter; preserve `flipX`, negative source height, `scale <= 0`
  skip, and exact output. `DrawTexturePro` and the other texture draw entry points route
  through the fast emitter where they carry a uniform tint.
- Text: `v2d_text_draw_glyph_data` (`src/core/v2d_text.c`) routes glyph quads through
  the fast emitter with UVs computed once per glyph; keep glyph metrics, padding,
  atlases and mask-program selection unchanged. `v2d__draw_mask_quad` / `v2d_draw_quad`
  use the fast path for constant UV/color.
- Host tests: `test_sprites`, `test_text` plus byte-equivalence cases for rotated/flipped
  sprites and glyph quads; hardware captures for sprites/text examples to confirm no
  visual change.
- Acceptance: bunnymark 5k/10k targets met or gap localised; `text` no regression; no
  change to `v2d_stats` draw/vertex counts for the same scene.

### S19-T4 — Conditional triangle-list batch runs (measurement-gated)

- Only if T1–T3 leave `shapes` above the 16,600 µs target and the profile shows the
  4th vertex / quad-expansion overhead is a material share: add triangle runs (3
  vertices per triangle, a static triangle index buffer and a command/index-mode flag)
  so `DrawTriangle`/circle/arc fans do not expand each triangle to a 4-vertex quad.
  Keep the 32-byte command or extend it deliberately with updated tests; update
  `src/gfx/vita/v2d_gfx_submit.c`, `v2d_gfx_program.c`, the GXM mock and host tests.
- If the measurements do not justify it, record the measured reason (per-primitive
  share, expected vertex saving) in the sprint notes as a rejected experiment and leave
  the quad-expansion path unchanged.
- Acceptance: either implemented with byte/pixel parity, GXM mock and host tests green
  plus measured win, or rejected with numbers; no new GL or unverified shader path.

### S19-T5 — Hardware A/B, docs, v1.8.0 release

- Build the candidate `v2d_bench333` (Grade A, no HUD/profiling), run
  `bench_run.sh --variant release333 --repeats 3 --out /tmp/v2d-bench/s19-candidate`
  on the same console at default clocks, and compare with the T0 baseline via
  `python3 tools/bench_report.py --baseline ... --candidate ...` (conditions must
  match: routes/counts/clocks/frames/hud/profiling). Record median/min/max table and
  per-route deltas in the sprint notes and release notes; also record
  `v2d_stats` draws/vertices and audio stats (0 xruns/underruns/clipped).
- Build `build/vita-prof` and run the profiling bench once (HUD off) to confirm
  `PROF` RECORD/SUBMIT/WAIT spans and clean shutdown; optional 444 MHz A/B reported
  separately and never mixed with the 333 MHz claim.
- Correctness gate: host tests (expected 31 with the new test) default and
  `V2D_PROFILING=ON` builds; `test_gxm_mock`; `test_frame_alloc`; `check_no_gl.sh`;
  raylib shape/text/sprite examples on hardware with screenshots/pixel checks;
  `shutdown: complete`; no new `psp2core-*`.
- Docs/release: update `docs/profiling-and-benchmarking.md` baseline/optimisation
  results, `docs/recipes/vita-benchmark-and-bottleneck-measurement.md` (+ new recipe for
  the fast vertex/shape path), `docs/lessons-learned.md` (LL-099+), design D-064 pinned
  / D-067 results, `docs/release-notes-v1.8.md`, plan/README/index/sprints README,
  skill refs + `install_skill.sh` diff empty; bump version to 1.8.0 in `include/v2d.h`
  and `CMakeLists.txt`; `scripts/check_release.sh` green (host tests 31, 46 VPKs,
  documented 568, ledger 515/630 with 29 extensions unchanged); commit and annotated
  tag `v1.8`.

## Implementation readiness review (2026-12-26)

Checked against tree `3b22589` (v1.7.0 + S19–S21 plans):
- **Measurement plan:** S18 baseline is valid only for the original routes; the
  pre-optimisation baseline must be captured after adding the four primitive-split
  routes so `bench_report.py` compares identical route sets. Baseline was run on the
  same PCH-1000 fw 3.70 at default clocks (333/222/111/111), Grade A `v2d_bench333`,
  3 repeats; run time grew to 120–125 s (still under the 180 s runner poll limit).
- **Key technical facts verified in source:** shapes route = 500 circles × 36 = 18,000
  triangles + 200 lines + 100 rounded rects + 100 triangles; baseline split confirmed
  circles are 30,889 µs of 38,414 µs. `V2dVertex` is 12 bytes; vertex ring allocations
  in `v2d_batch.c` are always 48-byte quads (`batch_begin_quad` and
  `batch_append_raw_quad`), so a direct `used += 48` path preserves the 16-byte alignment
  the generic ring allocator supplied; all other allocations stay on `v2d_ring_alloc`.
  The generic `v2d_batch_add_quad_verts` remains the byte-exact reference.
- **Deviations/risks found during implementation:** `batch_emit_*` needed
  `always_inline` and direct 32-bit may-alias stores to avoid stack spill and
  `v2d_ring_*` calls; newlib exposes `sincosf` only under `_GNU_SOURCE`, so
  `v2d_sprites.c` declares it under `__vita__`; `scripts/bench_run.sh` had wrong Ninja
  target names (`examples/bench_suite/…` required) and was fixed; editing a running
  shell script corrupted its next read, so script edits must wait for background runs.
- **No public API change:** header/ledger/API docs counts stay 515/630, 29 extensions,
  568 documented functions; host tests 30→31 with `test_batch_fast`; default VPKs 46.
- **Hardware/tooling:** 3 clean repeats per build were obtained; later stability
  retries (including the pre-S19 baseline VPK) stalled mid-frame with no core dump while
  `hello_clear` passed, matching the LL-055 display/GPU wait symptom rather than a crash
  or code regression; the measured results use the three clean runs of the exact VPK.

## Tasks

| Id | Task | Acceptance | Status |
|---|---|---|---|
| S19-T0 | Primitive-split shape bench routes (`shapes_circle/line/rrect/tri`) + 3-repeat Grade A baseline | new routes log valid BENCH lines; combined shapes unchanged; baseline report saved and recorded | done — shared-helper routes added (`examples/bench_suite/src/main.c`); baseline 3-repeat medians: shapes 38,414 µs (circle 30,889, line 415, rrect 6,995, tri 200); build `v2d-3b22589-20261226T104928Z`; logs `/tmp/v2d-bench/s19-baseline` |
| S19-T1 | Fast internal quad emitter + cached camera trig + vertex conversion cleanup; host byte-equivalence test | fast path byte-identical to reference; run splitting/errors preserved; host tests (31) + frame-alloc + GXM mock green | done — `v2d_batch_add_quad_fast`/`_tri_solid`/`_tri_color`, `v2d_batch_color_word`, direct 48-byte ring alloc + word stores, cached `cam_c/cam_s`, zero/full-UV fast cases, triangle duplicate reuse; `tests/test_batch_fast.c` fuzz/camera/alpha/ring-split/full-ring equivalence; host 31/31 default and `V2D_PROFILING=ON` build 31/31, `test_frame_alloc`/`test_gxm_mock` green |
| S19-T2 | Shape record path (`v2d_shapes.c`) on fast emitter, state/color/UV work hoisted | shapes target met or gap localised; pixel/vertex parity; examples pass | done — `DrawCircleSector` hoists solid/colour word, `DrawTriangleGradient`/`emit_tri`/`emit_quad4` uniform fast paths, `ensure_solid` reads global `v2d__blend_state` + early return; shapes 38,414→14,765 µs (-61.6%, 59.9 fps), circle 10,095, rrect 4,358, line 331, tri 116; host `test_shapes`/`test_batch_fast` green |
| S19-T3 | Sprite/texture/text quad paths on fast emitter (`v2d_sprites.c`, `v2d_text.c`, `v2d_draw.c`) | bunnymark targets/gap localised; text no regression; sprite/text parity | done — `sprite_quad`/text glyph/`v2d__draw_mask_quad`/`v2d_draw_quad` fast; source-UV cache, rot0 split, newlib `sincosf`; bunnymark 5k 14,554→7,305 (-49.8%), 10k 29,499→15,013 (-49.1%), 20k 59,025→29,938 (-49.3%), rot0 11,171→5,264; text 5,134→3,933 (-23.4%); draws/vertices unchanged |
| S19-T4 | Measurement-gated triangle-list batch runs | implemented with parity + tests + measured win, or rejected with numbers | dropped/rejected — shapes target met without it (14,765 µs vs 16,600 target; circle 10,095 µs, rrect 4,358 µs); no triangle index-buffer/command mode added |
| S19-T5 | Hardware A/B report, correctness/pixel checks, docs/LL/recipes/skill, v1.8.0 release | `bench_report.py` compare passes with equal conditions; `check_release.sh` green; tag `v1.8` | done — 3 clean repeats each, compare conditions equal (3 runs × 15 routes, `loadcheck ok=1`, audio 0 errors, clean shutdown, no new core dumps); `v2d_bench_prof333` PROF run 100 s clean (10k record 15,392/submit 3,611/max 14,055 µs; 20k 30,297/6,404/14,211; shapes 15,021/1,368; audio mix 1,340/1,578); `hello_clear` 600 frames + `raylib_2d_gaps` 25/25 PASS pixel probes clean at 1.8.0; docs/release notes/D-067/LL-099..LL-104/recipe/skill installed; version 1.8.0; `check_release.sh` green; tag `v1.8` |

## Implementation order

1. **S19-T0** add diagnostic routes, build/run baseline (enables A/B for everything).
2. **S19-T1** fast emitter + vertex cleanup + host equivalence test.
3. **S19-T2** shapes path against the shape sub-routes; **S19-T3** sprites/text.
4. **S19-T4** only if the remaining shapes gap needs triangle runs.
5. **S19-T5** hardware A/B, correctness gate, docs/lessons/recipes/skill, v1.8.0.

## Exit criteria

- [x] Four primitive-split shape routes exist and the pre-optimisation baseline is
      recorded (3 repeats, default clocks, Grade A).
- [x] Fast emitter is byte-identical to the reference path (host tests, run splitting,
      scene/camera/alpha/UV edge cases, zero frame allocations); no public API change
      (header/ledger/docs counts unchanged: 515/630, 29 extensions, 568 documented).
- [x] Shapes 900 `draw_avg_us` 14,765 µs (target ≤16,600/60 fps met), bunnymark 5k 7,305
      µs (target ≤10,000 met), bunnymark 10k 15,013 µs (draw target ≤16,600 met; shipped
      47.4 fps due to submit/display/GPU backpressure, documented in release notes).
- [x] Text (-23.4%), blit, audio_mix (0 errors), input_queries (noise) and load routes
      show no regression; draws/vertices unchanged; hardware `hello_clear` pixel probes
      pass; release gate + host parity tests cover shape/sprite/text paths.
- [x] `check_release.sh` green (host tests 31, no-GL, 46 VPKs, API docs 568, ledger
      515/630, frame invariants) and three clean hardware repeats per build (no new core
      dumps, `shutdown: complete`); later console stalls documented and reproduced on the
      pre-S19 baseline VPK.
- [x] v1.8.0 release: D-064/D-067, release notes, plan/README/index/sprints,
      LL/recipes/skill installed, annotated tag `v1.8`.

## Lessons and recipes

- LL entries for: localising a CPU record bottleneck with primitive-split routes and
  vertex counts; byte-identical fast-path replacement; hoisting state/color/UV
  conversion out of the quad loop; `cosf/sinf` per quad under Camera2D; why quad
  expansion costs and when triangle runs are justified; keeping measured claims to the
  same clock/route condition.
- Recipe update `vita-benchmark-and-bottleneck-measurement.md` (primitive-split routes,
  A/B workflow) and new recipe (working title `gxm-fast-2d-record-path.md`) covering
  the fast emitter, conversion rules and equivalence tests.
- Skill: update `references/profiling-and-benchmarking.md`,
  `references/gxm-renderer.md`, `references/raylib-compat-and-testing.md`;
  re-run `scripts/install_skill.sh`, verify diff empty.

## Notes

- Created from v1.7.0 (tag `v1.7`, commit `030140f`), the S18 baseline in
  `docs/release-notes-v1.7.md`, and the `bench_suite`/batch/shape/sprite/text sources;
  no implementation started.
- Expected docs counts after implementation: host tests 31, documented public functions
  568, v2d extensions 29, raylib ledger 515/630 (115 absent), default VPKs 46
  (profiling build adds bench variants).
- Measurement caveat: `draw_avg_us` is CPU record time (BeginDrawing→before EndDrawing
  draw), independent of 60 Hz pacing; capped wall fps hides headroom. The 8 µs blit
  route is fill/GPU-bound and is not a CPU target. `bench_report.py` requires identical
  route sets, so the pre-optimisation baseline must be captured after T0 adds the four
  routes.
- Implementation notes (2026-12-26): baseline run time with the four new sub-routes was
  120–125 s (3 runs, `/tmp/v2d-bench/s19-baseline`); candidate suite ~95–100 s
  (`/tmp/v2d-bench/s19-cand-try2/run-1.log` + `/tmp/v2d-bench/s19-candidate/run-1..2.log`,
  same VPK sha256 `4ea70c88…`; compare `/tmp/s19_compare_3runs.txt`). `v2d_batch.c`
  uses direct ring writes via `batch_begin_quad` (used/capacity check + `used += 48`)
  and three `uint32_t` may-alias stores per vertex; `batch_emit_*` is `always_inline`
  to avoid stack spills/ring calls. `v2d_batch_add_quad_fast` fast-cases UVs all-zero
  and `(0,0)-(1,1)`; triangles reuse the third vertex for the fourth; camera trig is
  cached on `v2d_batch_set_camera`. `v2d_shapes.c` hoists `ensure_solid` and the colour
  word in `DrawCircleSector`; `ensure_solid` uses `v2d__blend_state`. `v2d_sprites.c`
  caches source UVs across consecutive identical source/flip sprites and uses newlib
  `sincosf` (declared under `__vita__` because newlib's header needs `_GNU_SOURCE`).
  `scripts/bench_run.sh` build targets fixed to `examples/bench_suite/v2d_bench*.vpk`.
  `v2d_bench_prof333.vpk` built with `scripts/profile_build.sh` and ran cleanly in 100 s
  (15 `PROF` lines, `/tmp/v2d-bench/s19-prof/run-1.log`): 10k bunnymark total 19,275 /
  record 15,392 / submit 3,611 (max 14,055) / wait 40 µs (draw 14,973); 20k 36,993 /
  30,297 / 6,404 (max 14,211) / 45 µs (draw 29,860); shapes 16,679 / 15,021 / 1,368 /
  39 µs; audio_mix record 432 µs, mix 1,340/1,578 µs; HUD adds ~0.4–0.5 ms to RECORD.
  During the session, two late candidate retries and a pre-S19 baseline VPK stalled
  mid-frame at frame 720 with no core dump while `hello_clear` and `raylib_2d_gaps`
  passed and a later profiling run completed; this matches LL-055's display/GPU wait
  symptom and is not attributed to S19 code. Three clean runs per build are the A/B
  evidence; `raylib_2d_gaps` passed 25/25 pixel probes at 1.8.0. `10k` bunnymark `draw_avg_us` is
  15,013 µs but shipped wall is 21.09 ms/47.4 fps (`cpu_avg` 19,048 µs, `cpu_min`
  15,179 µs); the remaining time is in submit/display-queue/GPU backpressure, not the
  record path. S19-T4 triangle runs were rejected as unnecessary (shapes met target).
  No public API/header function changes; version 1.8.0 and tag `v1.8`.
