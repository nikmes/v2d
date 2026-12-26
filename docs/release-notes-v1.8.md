# v2d 1.8.0 release notes

Performance release (Sprint 19). Replaces the generic per-quad vertex-conversion path
with a direct packed-vertex emitter, hoists shape/sprite/text state and colour work, and
adds primitive-split shape diagnostics to the benchmark suite. No raylib API coverage
changes (ledger stays **515/630 implemented, 115 absent**, 29 v2d native extensions,
568 documented public functions); host tests grow from 30 to **31**.

## Highlights

- **Direct packed-vertex fast path (`src/core/v2d_batch.c`):**
  `v2d_batch_add_quad_fast` / `v2d_batch_add_tri_solid` / `v2d_batch_add_tri_color`
  write `V2dVertex` records (three `uint32_t` words: `xy`, `uv`, premultiplied colour)
  directly into the per-frame ring. Removes the per-quad `v2d_ring_used`/
  `v2d_ring_alloc` calls and the aligned `V2dVertex tmp[4]` staging copy; checks ring
  capacity once, advances `used` by 48 bytes (every vertex allocation is a 48-byte quad,
  so 16-byte alignment is preserved), and transforms three corners for triangles with
  the fourth vertex duplicated from the third. Camera2D `cos/sin` is cached in `V2dBatch`
  when the camera is set instead of computed per quad. UVs are converted once per quad;
  the all-zero (`solid`) and `(0,0)-(1,1)` full-texture cases skip the half-float
  converter. `v2d_batch_color_word()` premultiplies a packed RGBA once for callers.
  The generic `v2d_batch_add_quad_verts` remains the byte-exact reference path for
  gradients and tests.
- **Shapes (`src/core/v2d_shapes.c`):** `DrawCircleSector` hoists `ensure_solid` and
  the premultiplied colour word out of the 36-segment loop and emits via
  `v2d_batch_add_tri_color`; `DrawTriangleGradient` has the same uniform-colour fast
  branch; `emit_tri`/`emit_quad4` route uniform colours through the fast emitters when
  `SetShapesTexture` is not custom. `ensure_solid` reads the blend from the global
  `v2d__blend_state` (no cross-object call) and returns early when the batch already has
  an open matching solid run.
- **Sprites, textures and text:** `sprite_quad` uses the fast emitter;
  `v2d_draw_sprites` caches source-rect UVs when consecutive sprites share source/flip,
  splits rotation-zero from rotated paths, and uses newlib `sincosf` for rotated sprites
  (declared explicitly on Vita because newlib exposes it only with `_GNU_SOURCE`).
  Text glyph quads, `v2d__draw_mask_quad` and `v2d_draw_quad` use the fast emitter.
- **Bench diagnostics:** `examples/bench_suite` adds deterministic primitive-split routes
  `shapes_circle` (500), `shapes_line` (200), `shapes_rrect` (100) and `shapes_tri`
  (100), sharing the exact combined `shapes` geometry. Default VPK count stays 46.
  `scripts/bench_run.sh` now builds the Ninja target paths
  `examples/bench_suite/v2d_bench*.vpk` correctly.
- **Host tests:** new `tests/test_batch_fast.c` proves fast-path byte equivalence against
  the generic path over random coordinates/UV/colours, Camera2D rotation/zoom, alpha
  0/partial/255, max-quad run splitting and ring-full errors; existing `test_shapes`,
  `test_sprites`, `test_text`, `test_frame_alloc` and `test_gxm_mock` remain green.

## Validation

- Host tests: **31/31** (`ctest --preset host`) and **31/31** in a separate
  `V2D_PROFILING=ON` host build (`build/host-prof`); `test_frame_alloc` confirms zero
  allocations in frame record; `test_gxm_mock` passes.
- Release gate: `scripts/check_release.sh` green — host 31, no-GL, API docs (568),
  ledger check (515/630, 29 extensions), `bench_report.py --self-test`, 46 VPKs,
  frame invariants.
- Hardware (PCH-1000 fw 3.70, default clocks 333/222/111/111, `SetTargetFPS(60)`,
  Grade A Release `v2d_bench333`, 3 repeats of the same VPK
  `4ea70c88…`, candidate build id `v2d-3b22589-20261226T104959Z`; baseline build id
  `v2d-3b22589-20261226T104928Z` after adding the diagnostic routes):

| Route | Draw avg µs baseline → candidate (range) | Δ draw | Shipped FPS baseline → candidate | Draws / vertices |
|---|---:|---:|---:|---|
| bunnymark 1k | 2,973 → 1,519 (1,516..1,524) | -48.9% | 59.9 → 59.9 | 600 / 1,200,900 |
| bunnymark 5k | 14,554 → 7,305 (7,303..7,317) | -49.8% | 59.9 → 59.9 | 600 / 6,000,900 |
| bunnymark 10k | 29,499 → 15,013 (14,996..15,029) | -49.1% | 31.2 → 47.4 | 900 / 12,000,900 |
| bunnymark 20k | 59,025 → 29,938 (29,934..29,972) | -49.3% | 15.6 → 24.3 | 1,200 / 24,000,900 |
| bunnymark 5k rot=0 | 11,171 → 5,264 (5,260..5,275) | -52.9% | 59.9 → 59.9 | 600 / 6,000,900 |
| shapes 900 | 38,414 → 14,765 (14,762..14,767) | -61.6% | 25.7 → 59.9 | 1,200 / 25,440,900 |
| shapes_circle 500 | 30,889 → 10,095 (10,095..10,099) | -67.3% | 31.8 → 59.9 | 1,200 / 21,600,900 |
| shapes_line 200 | 415 → 331 (329..332) | -20.2% | 59.9 → 59.9 | 600 / 240,900 |
| shapes_rrect 100 | 6,995 → 4,358 (4,357..4,370) | -37.7% | 59.9 → 59.9 | 600 / 3,480,900 |
| shapes_tri 100 | 200 → 116 (113..117) | -42.0% | 59.9 → 59.9 | 600 / 120,900 |
| text 20 lines | 5,134 → 3,933 (3,932..3,941) | -23.4% | 59.9 → 59.9 | 600 / 1,593,300 |
| blit opaque / alpha | 9 → 8 / 9 → 8 | -11% | 59.9 → 59.9 | GPU-bound baseline |
| audio_mix | 7 → 7 (mix avg 1,327 → 1,328 µs, max 1,589 → 1,536) | 0% | 59.9 → 59.9 | xruns/underruns/clipped = 0 |
| input_queries | 311 → 312 | noise | 59.9 → 59.9 | 300 / 900 |

All routes kept identical `draws` and `vertices` counts (exact per-window deltas above);
`BENCH load` medians stayed within run noise (crc32 10,657→10,607 µs, md5 4,692→4,714,
sha1 7,136→7,184, sha256 7,728→7,763, deflate_compress 15,132→14,350,
deflate_decompress 7,407→7,843, base64_encode 2,109→2,063, decode 2,688→2,669,
dir_list 30,217→30,287, file_save 14,431→15,287, file_load 7,623→7,657,
export_code 31,756→32,228); `loadcheck ok=1`; clean `shutdown: complete`; no new core
dumps.

### Bottleneck note (10k / 20k bunnymark)

`draw_avg_us` is now below the 16.67 ms 60 Hz budget for 10k sprites (15,013 µs), but
shipped wall time is 21.09 ms (47.4 fps): `cpu_avg_us` is 19,048 µs and the remaining
gap is in submit/display-queue/GPU backpressure, not CPU record. The same applies to
20k (draw 29,938 µs, cpu_avg 36,844 µs, wall 41.23 ms / 24.3 fps). The profiling build
`PROF` spans confirm the split (see below). Reducing CPU record further will not make
10k reach 60 fps without a fill/GPU or display-queue change; 5k stays capped at 59.9 fps
with 7.3 ms draw headroom. S19-T4 (triangle-list batch runs) was not implemented: the
shapes target was met without it (shapes 14.8 ms, 60 fps), so the extra GXM triangle
index buffer/command mode was rejected as unnecessary for this sprint.

### Profiling build check

`scripts/profile_build.sh` built `build/vita-prof`, and the `v2d_bench_prof333` HUD
build ran cleanly in 100 s (`/tmp/v2d-bench/s19-prof/run-1.log`, 15
`PROF frame=300 enabled=1` lines, clean `shutdown: complete`). The HUD is drawn after
`d1` and before `EndDrawing`, so it adds ~0.4–0.5 ms to RECORD relative to the Grade A
release `draw_avg_us` (same effect measured in S18); SUBMIT includes display-queue /
pacing waits:

- bunnymark 5k: total 15,672 / record 7,695 / submit 7,686 / wait 41 µs (draw 7,286;
  capped pacing shows up in submit).
- bunnymark 10k: total 19,275 / record 15,392 / submit 3,611 avg, 14,055 max / wait 40
  µs (draw 14,973).
- bunnymark 20k: total 36,993 / record 30,297 / submit 6,404 avg, 14,211 max / wait 45
  µs (draw 29,860).
- shapes 900: total 16,679 / record 15,021 / submit 1,368 / wait 39 µs (draw 14,610).
- audio_mix: record 432 µs, `audio_mix_us_avg=1,340` max 1,578; input_queries record
  707 µs (draw 300). All other light routes park most of their capped frame in submit
  (e.g. blit record 431 / submit 15,958 µs).

This confirms that the remaining 10k/20k wall time is submit/display-queue/GPU
backpressure, not the CPU record path.

## Known limitations / notes

- Public API and raylib compatibility are unchanged (515/630, 29 extensions, 568
  documented functions); host test count is now 31.
- The fast emitter assumes the ring's vertex allocations are uniform 48-byte quads so
  `used` stays 16-byte aligned; mixed-size vertex allocations must keep using
  `v2d_ring_alloc`. `v2d_batch_add_quad_verts` remains for per-vertex colours and
  gradients.
- `sincosf` is used for rotated sprites; other rotated draw paths (`DrawTexturePro`
  rotation, `DrawTextureNPatch`, `DrawTextPro`) still use `sinf`/`cosf`.
- Full bench suite run time is ~100 s on the optimized build (vs ~120–125 s on the
  baseline with the new shape routes); `bench_run.sh` keeps the 180 s log poll limit.
- During the session two late stability retries stalled mid-frame during sprite routes
  with no core dump; a freshly built pre-S19 baseline VPK with the same bench code also
  stalled at frame 720 during that window, while `hello_clear` (600 frames) and
  `raylib_2d_gaps` (25/25 PASS incl. shape pixel probes/readback) ran cleanly, and a
  later profiling-build run completed in 100 s. This matches LL-055's display/GPU wait
  symptom rather than an S19 regression. Measurements in this note use the three clean
  candidate runs of the exact VPK sha256 above.
