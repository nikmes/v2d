# Recipe — Fast 2D record path (direct vertex ring writes, cached state, fast shapes/sprites)

**When** — a 2D SceGxm renderer records thousands of vertices per frame into an uncached
per-frame ring and the CPU record span (`draw_avg_us`) dominates the frame. In S19 the
v2d 900-shape route went from 38.4 ms to 14.8 ms and bunnymark 5k from 14.6 ms to 7.3 ms
(PCH-1000 fw 3.70, default 333/222/111/111 MHz, Grade A release build) by replacing the
generic per-quad conversion path with a direct packed-vertex emitter.

**Prerequisites** — fixed `V2dVertex` layout (`s16.4 x,y`, `f16 u,v`, premultiplied
`u8x4`), 12-byte stride, 1 MiB per-frame vertex ring segments (uncached MAIN) and the
static quad index buffer (`TL,TR,BL,BR`, diagonal `TR-BL`). Keep the generic
`v2d_batch_add_quad_verts` path as the byte-exact reference for gradients and tests.

**Steps**

1. **Measure the primitive split first.** Add deterministic bench sub-routes for each
   primitive family (`shapes_circle/line/rrect/tri` in `examples/bench_suite/src/main.c`,
   sharing the exact combined-route geometry). In S19 the 500 circles were 30.9 ms of the
   38.4 ms shapes route, so optimising circles was the priority. Record a 3-repeat
   `release333` baseline with `scripts/bench_run.sh` after adding the routes so the A/B
   tool compares identical route sets.
2. **Write vertices directly into the ring.** In `src/core/v2d_batch.c`,
   `batch_begin_quad` checks `b->vertex_ring.used + 48 <= capacity`, returns
   `base + used` and advances `used` by 48; it removes the `v2d_ring_used` /
   `v2d_ring_alloc` calls and the `_Alignas(16) V2dVertex tmp[4]` staging copy per quad.
   Allocate 48 bytes (4 vertices × 12) so every quad starts 16-byte aligned; `used` stays
   a multiple of 48.
3. **Store packed 32-bit words with a `may_alias` pointer.** Build
   `xy = (uint16_t)x | ((uint16_t)y << 16)`, `uv = u | (v << 16)`,
   `color = r | (g << 8) | (b << 16) | (a << 24)` (premultiplied once per quad) and write
   three `uint32_t`s at offsets 0/4/8 (`batch_store_vertex`). Avoid a local
   `V2dPackedVertex` + `memcpy`: GCC spilled it to the stack in the first version. Any
   `uint32_t` store path must keep the destination 4-byte aligned (production rings are
   16-aligned).
4. **Hoist work out of the per-vertex loop.** Cache Camera2D `cos/sin` in `V2dBatch`
   (`v2d_batch_set_camera`, cleared in `v2d_batch_clear_camera`/reset/new_scene) instead
   of calling `cosf/sinf` per quad. Convert rectangle UVs once per quad
   (`u0,v0,u1,v1`) and replicate the packed words for the four corners. Special-case the
   common UVs all-zero (solid shapes) and `(0,0)-(1,1)` (full texture) without calling
   the half-float converter. For triangles (`v2d_batch_add_tri_color`), transform three
   corners and duplicate the third vertex word for the fourth — the generic triangle
   path expands `[v0,v1,v2,v2]`, so the bytes stay identical.
5. **Give callers a precomputed color word.** `v2d_batch_color_word(rgba)` converts an
   RGBA pack to the premultiplied little-endian vertex word once; hot loops call
   `v2d_batch_add_tri_color(..., color_word)` instead of repacking per triangle.
6. **Hoist shape state and colour out of the circle loop.** In `v2d_shapes.c`
   `DrawCircleSector` calls `ensure_solid` and packs the colour word once before the
   segment loop, then emits via `v2d_batch_add_tri_color`. `ensure_solid` reads the
   current blend from the global `v2d__blend_state` (no cross-object call) and returns
   early when the batch already has an open `SOLID` run with that blend.
   `DrawTriangleGradient` has the same uniform fast branch; `emit_tri`/`emit_quad4` use
   the fast emitters only when colours are uniform and `sShapesTexture` is not custom
   (custom shapes need `apply_shape_uv`).
7. **Sprites and text.** `sprite_quad` calls `v2d_batch_add_quad_fast`; `v2d_draw_sprites`
   caches the source-rect UVs when consecutive sprites use the same source/flip, splits
   the rotation-zero path from the rotated path, and uses newlib `sincosf`
   (`void sincosf(float, float*, float*)`; declare it under `#if defined(__vita__)`
   because newlib `math.h` exposes it only with `_GNU_SOURCE`). Text glyph quads and
   `v2d__draw_mask_quad` use the fast quad emitter with UVs computed once per glyph.
8. **Prove byte equivalence before measuring.** `tests/test_batch_fast.c` compares fast
   output against the generic reference with random coordinates/UV/colours, Camera2D
   rotation/zoom, alpha 0/partial/255, max-quad run splitting and ring-full errors; add
   it to `tests/CMakeLists.txt`. `test_shapes`, `test_sprites`, `test_text`,
   `test_frame_alloc` and `test_gxm_mock` stay green (31 host tests after S19).
9. **Measure again with the same conditions.** Run `bench_run.sh --variant release333
   --repeats 3` for baseline and candidate and compare with `tools/bench_report.py
   --baseline ... --candidate ...` (same routes/counts/clocks/frames/hud/profiling).
   Check the shipped wall fps separately from `draw_avg_us`: once CPU record drops below
   16.67 ms, GPU fill/display backpressure can become the new bottleneck (S19 10k
   bunnymark: draw 15.0 ms, cpu_avg 19.0 ms, wall 21.0 ms / 47.5 fps). Use the profiling
   build (`profile_build.sh`, `PROF` RECORD/SUBMIT/WAIT spans) to confirm where the
   remaining time goes; never judge a CPU change only from capped wall fps.

**Verify**

- `ctest --preset host` 31/31 (default and `V2D_PROFILING=ON` host build);
  `test_frame_alloc` shows no allocations in frame record; `check_no_gl.sh` passes.
- S19 hardware (PCH-1000 fw 3.70, default clocks, Grade A release333, 3 repeats):
  `shapes` 38,414 → 14,762 µs (-61.6%, 59.9 fps capped); `shapes_circle` 30,889 → 10,099
  µs; `shapes_rrect` 6,995 → 4,370 µs; `bunnymark` 5k 14,554 → 7,317 µs (-49.7%),
  10k 29,499 → 15,029 µs (-49.1% draw; wall 47.5 fps, see bottleneck note),
  20k 59,025 → 29,972 µs (-49.2%); `bunnymark_rot0` 5k 11,171 → 5,275 µs;
  `text` 5,134 → 3,933 µs (-23.4%); draw counts/vertices unchanged; audio errors 0.
- Hardware visual checks: raylib 2D gap example/pixel probes and shape/text/sprite
  examples still pass; no new GL symbols or frame allocations.

**Pitfalls**

- Do not use `memcpy` from a local packed struct for 12-byte vertices without checking
  the assembly: GCC spilled the struct to stack then reloaded it; the may-alias
  `uint32_t` stores are directly emitted.
- The ring allocator aligns to 16; a direct `used += 48` shortcut is valid only because
  every vertex allocation in this batch is a 48-byte quad (`used` stays 16-aligned).
  Mixed or variable-size vertex allocations need the general `v2d_ring_alloc` path.
- `v2d_f16_from_float` rounds with the reference algorithm; any UV shortcut must match
  it bit-for-bit (the all-zero and full-texture cases are exact).
- `sincosf` is a GNU extension in newlib headers; declare it explicitly on Vita or the
  build fails under C11 without `_GNU_SOURCE`.
- Editing a shell script while a background `bench_run.sh` is executing can corrupt its
  next read (bash reads scripts incrementally): the S18 baseline run 3 saved its log but
  exited 127 after an unrelated line due to this. Finish the run before editing scripts.
- After the CPU win, measure the next bottleneck: 10k bunnymark still runs ~47.5 fps
  because submit/GPU/display backpressure now dominates; reducing CPU further does not
  make it 60 fps without a fill/GPU change.
