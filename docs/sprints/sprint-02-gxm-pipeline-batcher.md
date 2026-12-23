# Sprint 02 — GXM pipeline and batcher

> Status: planned · Depends on: S01 · Deliverable: shader/program cache, vertex format,
> frame rings, quad batcher and the clear pass

## Goal

Build the renderer core: fixed program family and cache, state cache, 12-byte vertex
layout with static U16 indices, per-frame command/vertex rings in uncached main, and a
batcher that records quads and flushes runs. Nothing draws yet except clear; the
batcher is exercised through internal tests and a single-quad smoke path.

## Scope / non-goals

In scope: `src/gfx/vita/` device/program/state/submit files, `src/core/` ring and
batcher, shader provider (`SceShaccCg` + GXP cache), `clear`/`solid`/`quad_v`
programs, clear pass, `BeginDrawing`/`EndDrawing` wiring, `tests/gxm_mock` minimal.
Not in scope: public shape functions (S03), textures (S04).

## Tasks

| Id | Task | Acceptance | Status |
|---|---|---|---|
| S02-T1 | Shader provider: Cg sources in `shaders/`; compile with `SceShaccCg`; GXP cache in `ux0:data/<title>/shaders/` keyed by source hash + compiler version; load cached blob; error path if `libshacccg.suprx` missing | first run compiles, second run loads cache; failure logs and disables rendering without crash | planned |
| S02-T2 | Program cache and state cache: cache keyed by `(fragment kind, blend mode)`; cached uniform locations; frame uniform block; compare-before-set for viewport, scissor, program pair, textures, blend | unit/mock test: redundant state emits no second call; cache hit on repeated frame | planned |
| S02-T3 | Vertex format and index buffer: 12-byte vertex (s16.4 xy, f16 uv, premultiplied u8x4), static quad IB (U16), 16,383 quads/run cap; attribute/shader binding by name | GXM mock validates attribute formats, strides, offsets, index bounds | planned |
| S02-T4 | Frame rings: per-frame vertex ring (3 x 512 KiB) and command ring (3 x 64 KiB) in uncached MAIN, arena allocator, reset per frame | no malloc in frame path (allocation counter check); buffers mapped with `sceGxmMapMemory` | planned |
| S02-T5 | Batcher: `v2d__draw_quad` appends 4 vertices/6 indices; run key `(program/blend, texture, scissor)`; flush on key change or cap; strict order; `v2d_flush` | host tests: order preserved, consecutive same-state merged, cap splits correctly, scissor/texture change flushes | planned |
| S02-T6 | Clear pass and frame wiring: full-screen clear program (no depth), viewport set, `ClearBackground`, `EndDrawing` submits clears/runs | host mock test: one clear draw per frame with expected state; hardware VPK clears | planned |
| S02-T7 | GXM mock (`tests/gxm_mock`): clean-room stand-in for `sceGxm*` calls validating scene order, program/attribute match, stream bounds, notification/queue; `V2D_GXM_MOCK=1` build | renderer compiles against mock on host; mock suite green | planned |
| S02-T8 | Hardware check: empty frame and clear-only frame; record stats and frame time | note added to this file | planned |

## Exit criteria

- [ ] Batcher unit tests (order/merge/cap/keys) green.
- [ ] GXM mock validates the clear frame without faults.
- [ ] Second run uses the GXP cache; missing `libshacccg.suprx` degrades cleanly.
- [ ] No allocation in the frame path.
- [ ] `check_no_gl.sh` passes; hardware note recorded.

## Notes
