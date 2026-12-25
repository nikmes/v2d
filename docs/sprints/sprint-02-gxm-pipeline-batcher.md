# Sprint 02 — GXM pipeline and batcher

> Status: **done** (2026-12-25) · Depends on: S01 · Deliverable: shader/program
> cache, vertex format, frame rings, quad batcher and the clear/solid submit path

## Goal

Build the renderer core: fixed program family and cache, state cache, 12-byte vertex
layout with static U16 indices, per-frame command/vertex rings in uncached MAIN, a
batcher that records quads and flushes runs into the command ring, and a submit path that
draws clear + solid quads at `EndDrawing`. No public shape API yet (S03); a small
public extension (`v2d_draw_quad`) and `examples/hello_pipeline` exercise the pipeline.

## Scope / non-goals

In scope: portable ring/vertex/batch modules, GXM-only program/state/submit files in
`src/gfx/vita/`, shader provider split, `clear`/`solid` programs, recorded clear + solid
quads, host tests, minimal GXM mock, `hello_pipeline`, hardware evidence.
Not in scope: public raylib shape functions (S03), textures/rgba/mask/blit (S04/S05),
scissor commands (S03), blend modes beyond none/normal (S05), notification/display mock
(S01 covers fences), full GXM device mock.

## Starting state from S01 (verify/extend, do not duplicate)

- `src/platform/vita/v2d_vita_gxm.c`: GXM init, 3 display buffers, depth surface,
  context, patcher, frame sync/notification fences, defer queue, display queue/pacing,
  shutdown with framebuffer check.
- `src/platform/vita/v2d_vita_shader.c`: loads `SceShaccCg`, compiles/caches
  `clear_v`/`clear_f` GXP, creates the clear VP/FP directly (`v2d__shaders_draw_clear`
  draws immediately with no state cache).
- Portable `src/core/` modules + host tests (`frame_sync`, `defer`, `time`, `path`,
  `lifecycle`, `log`); `hello_frame` and `hello_clear` VPKs; deploy script with `--vpk`.

S02 refactors the clear path: recording happens during the frame, submission happens in
`EndDrawing`, and GXM program/state/submit code moves to `src/gfx/vita/` (host-mockable).

## Tasks

| Id | Task | Acceptance | Status |
|---|---|---|---|
| S02-T1 | Shader provider split: `src/platform/vita/v2d_vita_shader.c` becomes a blob provider (load/compile/cache) for `shaders/clear_v.cg`, `clear_f.cg`, `quad_v.cg`, `solid_f.cg` (`v2d__shader_blob(name, &data, &size)`); cache key = FNV-1a of source + cache format tag (not the compiler version — a cache hit must not load `libshacccg`; log the compiler version and bump the tag on format changes); validate each blob with `sceGxmProgramCheck`, program type and size; missing `libshacccg` or compile failure logs and disables rendering (`InitWindow` fails, `IsWindowReady()` false, process exits cleanly, no crash) | first run compiles 4 shaders and caches them; second run loads cache with no `shacccg` load; missing module with no cache fails cleanly | **done** |
| S02-T2 | Program + state cache in `src/gfx/vita/`: `v2d_gfx_program.c` takes the patcher + blobs and builds the fixed table — `clear` (`clear_v` F32×2 offset 0 stride 8 + `clear_f` `uClearColor`, blend none) and `solid` (`quad_v` + `solid_f`, blend none/normal); `quad_v` attributes: `aPos` S16×2 offset 0, `aUV` F16×2 offset 4, `aColor` U8N×4 offset 8, stride 12, indexSource U16 (bind only attributes present in the GXP, by name); resolve `uScreen`/`uClearColor` by name and log if missing or not default-container (container 14); blend summary: NONE = `blendInfo = NULL`, NORMAL = ADD/ADD, src ONE, dst ONE_MINUS_SRC_ALPHA, alpha src ONE, alpha dst ONE_MINUS_SRC_ALPHA, mask ALL; `v2d_gfx_state.c` caches viewport, scissor (field/test now, used S03), program pair and texture unit (later) with compare-before-set, reset per scene | mock test: program table/attribute layout/blend info correct; consecutive runs with the same program emit no second `sceGxmSetVertexProgram`/`sceGxmSetFragmentProgram`; repeated state set is a no-op | **done** |
| S02-T3 | Vertex format and index buffer: portable `src/core/v2d_vertex.{h,c}` with packed 12-byte `V2dVertex` (`int16 x,y` 1/16 px, `uint16 u,v` f16, `uint8 r,g,b,a` premultiplied; static assert sizeof 12), float→f16 helper, fixed-point coordinate packing (round to nearest, clamp int16), straight-RGBA→premultiplied conversion; static quad index buffer with `V2D_BATCH_MAX_QUADS = 16000` (max index 63,999, under the 64,000 16-bit index-source limit), pattern `(4i,4i+1,4i+2, 4i+2,4i+3,4i)`, 192,000 bytes in uncached MAIN allocated at gfx init; run cap = 16,000 quads (= 768,000 B vertices) | host tests: packing rounding/clamp, premultiply, f16 conversion, index pattern/limits, `sizeof(V2dVertex) == 12`; mock validates attribute formats/offsets/stride | **done** |
| S02-T4 | Frame rings: portable `src/core/v2d_ring.{h,c}` fixed arena (reset, alloc with alignment, overflow → error, no malloc); platform allocates one `USER_RW_UNCACHE` block: 3 segments × (1 MiB vertex ring + 64 KiB command ring) = 3,342,336 B mapped RW; segment index `(frame - 1) % 3` (frame `f` shares with `f-3`, already fenced by `begin_frame`); segment reset at `BeginDrawing` after the `f-3` wait; ring full logs once and drops the quad/command; `V2dDrawCmd` 32 B (`kind` RUN/CLEAR, `program`, `blend`, `first_vertex` index, `vertex_count`, `quad_count`, `clear_color[4]`) → 2048 commands per frame | host tests: arena align/overflow/reset; allocation counter zero in frame path; mock validates stream pointers lie inside the registered segment bounds | **done** |
| S02-T5 | Batcher: portable `src/core/v2d_batch.{h,c}`; `v2d_batch_begin(vertex_mem, 1 MiB, cmd_mem, 64 KiB, width, height)`; state `{program, blend}` (texture/scissor fields fixed to defaults in S02); `v2d_batch_add_quad(x, y, w, h, rgba)` packs 4 premultiplied vertices and merges consecutive same-state quads into one run; flush on state change, 16,000-quad cap, `v2d_batch_flush()`, or before a clear command; `v2d_batch_clear(r,g,b,a)` flushes the open run then appends a CLEAR command; strict order; public extensions `v2d_draw_quad(float x, float y, float w, float h, unsigned int rgba)` (0xRRGGBBAA straight) and `v2d_flush()` in `v2d.h`; `ClearBackground` records a CLEAR command | host tests: order preserved, consecutive same-state merged, state change splits, cap splits at 16,000, clear forces flush, ring/cmd overflow returns error and sets a logged-once flag, empty batch yields no commands | **done** |
| S02-T6 | Submit path and frame wiring: `src/gfx/vita/v2d_gfx_submit.c` walks the command ring at `EndDrawing`: CLEAR → state-cached clear VP/FP, reserve fragment default uniform, `sceGxmSetUniformDataF(uClearColor)`, set static clip-triangle stream, draw 3 indices; RUN (solid) → quad VP + `solid_f` (blend key), reserve vertex default uniform, write `uScreen = (2/w, -2/h, -1, 1)`, set stream to segment vertex pointer + `first_vertex*12`, draw `quad_count*6` indices from the static IB; count draw calls/vertices/commands (stats); `v2d__gxm_begin` resets the segment + batcher and `v2d__gxm_end` flushes/submits **before** `sceGxmEndScene` with the notification; `V2D_GXM_MOCK` build replaces only the psp2 GXM header/library for `src/gfx/vita/*` | mock test: clear frame = 1 draw (3 indices); clear + quad = 2 draws in order; solid vertex stream offset/count correct; uniform reserved before set; stats match; hardware clear/pipeline draws with no error | **done** |
| S02-T7 | GXM mock: `tests/gxm_mock/include/psp2/gxm.h` (minimal declarations) + `gxm_mock.c`; host test target `test_gxm_mock` compiles the real `src/gfx/vita/v2d_gfx_program.c`, `v2d_gfx_state.c`, `v2d_gfx_submit.c` with the mock include dir (`V2D_GXM_MOCK=1`); mock synthesizes shader parameters by name (`aPos/aUV/aColor/uScreen/uClearColor`), records patcher/program/state/draw calls and validates: register/create order, attribute formats/offsets/stride, blend info, no duplicate program sets, uniform reserve before set, stream inside registered ring bounds, index count ≤ static IB size, draw order/counts | `test_gxm_mock` builds and passes on host; no notification/display mocking in S02 | **done** |
| S02-T8 | Hardware check: new `examples/hello_pipeline` (title `VITD00001`, own CMake + `sce_sys`): 600 frames at 60 fps, clear to `(0x20,0x60,0xA0,0xFF)`, record `v2d_draw_quad(380, 200, 200, 150, 0xFF0000FF)` (opaque red, covers screen centre); log per-frame timing and total stats (commands, draws, vertices); shutdown framebuffer check must read `pixel0 = 0xFFA06020` (clear) and `center = 0xFF0000FF` (quad); `hello_clear`/`hello_frame` regression | note added to this file; pixel values and stats recorded | **done** |

## Exit criteria

- [x] Batcher/host tests (vertex packing, ring, order/merge/cap/keys/clear/overflow) green.
- [x] GXM mock validates the clear and clear+quad frames; duplicate program sets suppressed.
- [x] Second run uses the GXP cache; missing `libshacccg.suprx` with no cache fails cleanly.
- [x] No allocation in the frame path; frame fence wait still `f-3`, no `sceGxmFinish`.
- [x] `hello_pipeline` shows clear vs red centre pixels and 60 fps on hardware; regressions pass.
- [x] `check_no_gl.sh` and `check_vpk.py` pass; lessons/recipes updated.

## Review findings applied (2026-12-25)

1. **Quad cap was wrong.** 16,383 quads × 4 = 65,532 vertices exceeds the 16-bit
   index-source limit of 64,000 (max index 63,999). Cap is now **16,000 quads**; static
   IB = 192,000 bytes.
2. **Ring vs cap contradiction.** A 16,000-quad run needs 768,000 B of vertices; a
   3 × 512 KiB vertex ring cannot hold it. Vertex ring segment is now **1 MiB**
   (3 × 1 MiB = 3 MiB uncached MAIN, plus 3 × 64 KiB command rings).
3. **Uniform model fixed.** GXM default uniform buffers are per-draw/ring allocations,
   not a once-per-frame block. S02 writes `uScreen` (vertex default buffer) per solid run
   and `uClearColor` (fragment default buffer) per clear draw; uniform-buffer blocks are
   deferred until measured.
4. **File split pinned down.** Program/state/submit are GXM-only in `src/gfx/vita/`
   (mockable); device/display/rings and the `SceShaccCg` provider stay in
   `src/platform/vita/`. The existing direct clear draw in `v2d_vita_shader.c` is
   replaced by the recorded-command submit path.
5. **Cache key contradiction.** "source hash + compiler version" cannot be used without
   loading the compiler on cache hits; key is source hash + cache format tag, compiler
   version is logged.
6. **Mock scope defined.** Mock covers program/state/submit (with a fake GXP parameter
   lookup and registered ring bounds); notification/display fencing remains covered by
   S01 host tests and hardware.
7. **Hardware check now proves the pipeline.** Clear-only cannot verify vertex format,
   `quad_v`, `solid_f`, blending or submission. `hello_pipeline` draws a solid quad over
   the centre and checks pixel0 vs centre from the framebuffer.
8. **Recording/order semantics.** `ClearBackground` and `v2d_draw_quad` record into the
   command ring; GXM draw calls happen only in `EndDrawing` before `sceGxmEndScene`;
   `v2d_flush()` closes the open run without submitting.

## Evidence (physical Vita, 2026-12-25)

- Host: `ctest --preset host` **11/11** passed (`test_vertex`, `test_ring`,
  `test_batch`, `test_gxm_mock` added). Mock creates 2 vertex programs (clear stride 8,
  quad stride 12 with aPos/aUV/aColor) and 3 fragment programs (1 with blend, 2 without).
- First `hello_pipeline` run compiled and cached `quad_v` (384 B,
  `quad_v_88C87C6E.gxp`) and `solid_f` (204 B, `solid_f_C00A3CBA.gxp`); clear shaders were
  cache hits. Later runs were all cache hits (no `shacccg` load).
- `hello_pipeline`: 600 frames, 9.984 s, avg 60.10 fps, per-frame 16.64–16.73 ms;
  `framebuffer check: ... pixel0=0xFFA06020 center=0xFF0000FF` (clear vs red quad);
  `stats: draws=1200 vertices=4200 commands=1200 frames=600`; clean `shutdown: complete`;
  no new core dump.
- Regressions: `hello_clear` 600 frames, 9.987 s, 60.08 fps,
  `stats: draws=600 vertices=1800 commands=600 frames=600`; `hello_frame` 3900 frames
  (60 fps then 30 fps segments), file roundtrip, `stats: draws=3900 vertices=11700
  commands=3900 frames=3900`, clean shutdown.
- Checks: `check_vpk.py` 0 errors/0 warnings on `v2d_pipeline.vpk`; `check_no_gl.sh`
  scans all three examples + `libv2d.a` and passes.
- Implementation fixes during the sprint: parameter named `g` shadowed the global GXM
  state in `v2d__gxm_record_clear`; mock log call needed `fprintf`; S01's shutdown was
  missing the fence poll / deferred drain / stats log (now added).

### Lessons and recipes

- Lessons: `LL-014` … `LL-017` in `docs/lessons-learned.md`.
- Recipes: `recipes/gxm-2d-quad-pipeline.md`,
  `recipes/gxm-host-mock-test.md`.

## Notes
