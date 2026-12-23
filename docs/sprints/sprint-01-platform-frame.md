# Sprint 01 — Platform services and frame loop

> Status: planned · Depends on: S00 · Deliverable: complete frame lifecycle, timing,
> pacing, fences, files and logging behind the window API

## Goal

Turn the S00 bring-up into the frame loop every later sprint builds on: window
lifecycle, 3-buffer display with queue and vblank pacing, fragment-notification frame
fences, deferred frees, timing, file helpers and `TraceLog`.

## Scope / non-goals

In scope: `InitWindow`/`CloseWindow`/`WindowShouldClose`, `BeginDrawing`/`EndDrawing`
(no draws yet), `ClearBackground`, `SetTargetFPS`/`GetFPS`/`GetFrameTime`/`GetTime`,
platform init/heap, files, logging, fence/defer infrastructure. Not in scope: shapes,
textures, input (S07), audio (S08).

## Tasks

| Id | Task | Acceptance | Status |
|---|---|---|---|
| S01-T1 | Window API: `InitWindow`, `CloseWindow`, `WindowShouldClose`, `IsWindowReady`, `GetScreenWidth/Height`, `SetConfigFlags`, exit callback registration | host build links; Vita process exits through the callback cleanly | planned |
| S01-T2 | Display and pacing: 3 display buffers (CDRAM), display queue with pending count 2, display callback waits `vblank_interval` vblanks (`sceDisplayWaitVblankStartMulti`), flip entry per frame | frame pacing measured at 60 Hz (16.7 ms) and 30 Hz (33.3 ms); `v2d_set_vblank_interval` works | planned |
| S01-T3 | Frame fences: fragment notification writing `frame % 8` into 8 slots, `EndDrawing` queues notification, `begin_frame` waits only for `f-3`, completion polling advances `completed` | no `sceGxmFinish` in loop; host mock verifies slot/order logic; no stall on empty frames | planned |
| S01-T4 | Deferred free queue: API to queue GPU blocks with a frame tag; released once `completed >= tag`; shutdown drains | host unit test: block freed only after fence; no pending blocks after shutdown | planned |
| S01-T5 | Platform services: weak `_newlib_heap_size_user`, module loading helper (if needed), timing via `sceKernelGetProcessTimeWide`; `TraceLog`/`SetTraceLogLevel`/log callback; `LoadFileData`, `SaveFileData`, `FileExists`, `DirectoryExists`, `GetFileLength` over `sceIo` with `app0:`/`ux0:data:` paths; create writable root `ux0:data/<title>/` | host tests for file helpers (path mapping); hardware save+read roundtrip | planned |
| S01-T6 | Tests and example: host unit tests for pacing/FPS math and time conversion; GXM mock test for queue/fence call order; `examples/hello_frame` logs frame time and FPS | tests green; VPK shows stable 60 fps log over 60 s | planned |
| S01-T7 | Hardware evidence: run example, record frame pacing, log, device/firmware/clocks | note added to this file | planned |

## Exit criteria

- [ ] `BeginDrawing`/`EndDrawing` loop runs at 60 fps with 3 buffers and no GPU finish.
- [ ] Frame fences and deferred frees pass host mock tests.
- [ ] File helpers and logging work on Vita.
- [ ] All host tests green; `check_no_gl.sh` passes.
- [ ] Hardware note recorded.

## Notes
