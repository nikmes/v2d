# Sprint 01 — Platform services and frame loop

> Status: **done** (2026-12-25) · Depends on: S00 · Deliverable: complete frame
> lifecycle, timing, pacing, fences, files and logging behind the window API

## Goal

Turn the S00 bring-up into the frame loop every later sprint builds on: window
lifecycle, 3-buffer display with queue and vblank pacing, fragment-notification frame
fences, deferred frees, timing, file helpers and `TraceLog`.

## Scope / non-goals

In scope: window lifecycle, `BeginDrawing`/`EndDrawing` (clear only), `ClearBackground`,
`SetTargetFPS`/`GetFPS`/`GetFrameTime`/`GetTime`, platform init/heap defaults, files,
`TraceLog`, frame fence and deferred-free infrastructure, host tests, `hello_frame`.
Not in scope: shapes, textures, input (S07), audio (S08), the full GXM call-order mock
(S02-T7).

## Starting state from S00 (verify/extend, do not rewrite)

Already working in the tree and covered by S00's hardware run:

- `InitWindow`, `CloseWindow`, `WindowShouldClose`, `IsWindowReady`, `BeginDrawing`,
  `EndDrawing`, `ClearBackground`, `SetTargetFPS`, `GetFPS`, `GetFrameTime`, `GetTime`,
  `GetScreenWidth/Height` (`src/platform/vita/v2d_vita_window.c`).
- 3 CDRAM display buffers, display queue pending 2, display callback with
  `sceDisplayWaitVblankStartMulti`, 60 Hz pacing (16.65 ms measured), GXM init/shutdown.
- File log `ux0:data/VITD00001/log.txt` + `sceClibPrintf` (`v2d_vita_log.c`), data dirs
  created at init, `v2d_version`/`v2d_build_id`.

Sprint 01 adds the missing pieces: fences, deferred frees, public pacing/close
extensions, `TraceLog`, file helpers, heap defaults, portable core modules + host tests,
`hello_frame`, and 30 Hz evidence.

## Tasks

| Id | Task | Acceptance | Status |
|---|---|---|---|
| S01-T1 | Window lifecycle: keep the S00 API; add `SetConfigFlags` (stores/flags, logs unsupported), `v2d_request_close()` (public, sets the close flag) and `WindowShouldClose() = !ready \|\| close_requested`; `CloseWindow` performs full cleanup then `sceKernelExitProcess(0)` | host test for close-flag logic; hardware log shows `CloseWindow` + `shutdown: complete` before exit | **done** |
| S01-T2 | Display and pacing: expose `v2d_set_vblank_interval(int)` in `v2d.h`; move the FPS→vblank mapping into portable `src/core/` (`60→1`, `30→2`, `0→0`, otherwise `ceil(60/fps)`); `SetTargetFPS` uses it; measure both 60 Hz and 30 Hz | host test for the mapping; log shows ~16.7 ms at 60 fps and ~33.3 ms at 30 fps | **done** |
| S01-T3 | Frame fences: use `sceGxmGetNotificationRegion()` (8 × u32 slots); frame ids start at 1; `EndDrawing` ends the scene with `SceGxmNotification{ &slots[id % 8], id }` as the **fragment** notification; at `BeginDrawing` for frame `f`, wait for frame `f-3` (if `f > 3`) with `sceGxmNotificationWait` on that frame's notification, and advance `completed` in order when slots match; no `sceGxmFinish` in the loop; shutdown waits for all frames before freeing | host tests of the portable tracker in `src/core/v2d_frame_sync.c`; hardware log shows no stalls and monotonic frame count | **done** |
| S01-T4 | Deferred free queue: fixed-capacity static queue (64 entries, no malloc in frame path) in `src/core/v2d_defer.c`; API `v2d_defer_push(tag, item)` and `v2d_defer_retire(completed, cb)` / `v2d_defer_drain`; platform wrapper `v2d__gpu_free_deferred(uid, base)` tags with the current frame id and calls `v2d__gpu_free` when `completed >= tag`; shutdown drains everything; queue-full logs an error and frees immediately | host test: callback runs only after the tag completes, order preserved, shutdown drains all; no pending blocks after shutdown | **done** |
| S01-T5 | Platform services: weak defaults `_newlib_heap_size_user = 32 MiB` and `sceUserMainThreadStackSize = 1 MiB` in `v2d_vita_runtime.c`, overridable by the executable; raylib-compatible logging: `TraceLogLevel` (`LOG_ALL..LOG_NONE`), `TraceLog(int, const char*, ...)`, `SetTraceLogLevel`, `SetTraceLogCallback(TraceLogCallback)` with `typedef void (*TraceLogCallback)(int, const char*, va_list)`, default level `LOG_INFO`, default sink = file + `sceClibPrintf`; file helpers with raylib signatures: `LoadFileData`, `UnloadFileData`, `SaveFileData`, `FileExists` (regular file), `DirectoryExists` (dir), `GetFileLength` over `sceIo*` + `sceIoGetstat` (`SCE_S_ISREG`/`SCE_S_ISDIR`); paths passed verbatim to `sceIo*`; `v2d__ensure_data_dir()` creates `ux0:data/VITD00001/` and `shaders/`; `v2d_user_dir()`; portable path helpers in `src/core/v2d_path.c` | host tests for path helper + log-level filtering; hardware save→read roundtrip logs sizes and bytes; `TraceLog` lines appear in log.txt | **done** |
| S01-T6 | Tests and example: portable `src/core/` modules compiled in both host and Vita builds; host tests for frame sync, defer queue, pacing/FPS math, close flag, path helpers, log filter; `examples/hello_frame` (3600 frames at 60 fps + 300 frames at 30 fps, file roundtrip, `v2d_request_close`); `scripts/deploy.sh` accepts `VPK=`/`--vpk` and `--log-wait` because two VPKs now exist | all host tests green; example VPK builds and runs | **done** |
| S01-T7 | Hardware evidence: deploy `hello_frame`, verify 60/30 fps segments, 60 s stability, file roundtrip, `shutdown: complete`, no new core dump; record device/firmware/clocks/build id; update lessons/recipes | note added to this file | **done** |

## Exit criteria

- [x] `BeginDrawing`/`EndDrawing` loop runs at 60 fps with 3 buffers and no GPU finish;
      frame fences and deferred frees pass host tests.
- [x] 60 Hz and 30 Hz frame pacing measured on hardware; `v2d_set_vblank_interval` public.
- [x] File helpers, `TraceLog` and heap defaults work on Vita; save/read roundtrip passes.
- [x] `hello_frame` builds and runs; `scripts/deploy.sh` selects the intended VPK.
- [x] All host tests green (7/7); `check_no_gl.sh` and `check_vpk.py` pass.
- [x] Hardware note recorded; lessons/recipes updated.

## Review findings applied (2026-12-25)

- **Exit callback is not a Vita API:** VitaSDK has no `sceKernelRegisterExitCallback`
  (PSP-only); the only related symbol is the internal `_sceKernelExitCallback` NID. The
  task now uses `v2d_request_close()` + `WindowShouldClose()` and `CloseWindow` →
  `sceKernelExitProcess(0)`.
- **S00 overlap:** window API, display/pacing, logging already exist; the sprint now
  lists the starting state and scopes only the missing pieces.
- **Host tests had no core code and depended on S02's GXM mock:** S01 adds portable
  `src/core/` modules compiled in both builds; the harness is host unit tests, and the
  full GXM call-order mock stays in S02-T7.
- **Vague APIs pinned down:** notification slot/value/wait rule, deferred-queue API and
  capacity, `TraceLog`/file-helper signatures and path policy, FPS window definition.
- **Two VPKs break `deploy.sh`:** the script gains `VPK=`/`--vpk` selection.
- **`hello_frame` timing:** 60 s at 60 fps + ~10 s at 30 fps; `LOG_WAIT=75` when deploying.

## Evidence (physical Vita, 2026-12-25)

- Console: model `0x10000`, firmware `3.70`; clocks ARM 333 / bus 222 / GPU 0 / crossbar
  111 MHz; build `v2d 0.1.0 (v2d-1df69a9-20261225T152344Z)`.
- `v2d_frame.vpk` installed (stage + promote) and launched via `scripts/deploy.sh --vpk`.
- `InitWindow(960, 544, "v2d hello_frame")`, config flags `0x00000002` logged, shaders
  loaded from cache, `InitWindow: ready`.
- File roundtrip: `file roundtrip: save=1 exists=1 len=30 dir=1 load=30 content=1`;
  `user dir: ux0:data/VITD00001`.
- 60 fps segment (3600 frames): per-frame 16.64–16.72 ms, window 60 fps; 60 s stable.
- 30 fps segment (300 frames): `SetTargetFPS(30): 2 vblank(s) per frame`, per-frame
  33.34–33.41 ms, window 30 fps.
- `DEBUG` line absent at default `LOG_INFO` (level filter works); `INFO:` lines appear in
  the log and on stdout.
- `v2d_request_close()` → `close requested`; `CloseWindow: frames=3900 elapsed=70.052 s
  avg=55.67 fps` (mixed 60/30 rate); shutdown log ends with `shutdown: complete`; no new
  `psp2core` dump.
- `hello_clear` regression: 600 frames, 9.984 s, avg 60.10 fps, clean `shutdown: complete`.
- Link check: `v2d_frame` has weak `_newlib_heap_size_user` (`nm` shows `w`) and runs;
  `hello_clear` keeps its strong definitions and also runs — override path works.
- Host: `ctest --preset host` 7/7 passed; `check_vpk.py` 0 errors/0 warnings on both
  VPKs; `check_no_gl.sh` scans both example ELFs + `libv2d.a` and passes.

### Lessons and recipes

- Lessons: `LL-009` … `LL-013` in `docs/lessons-learned.md`.
- Recipes: `recipes/frame-fences-and-deferred-frees.md`,
  `recipes/vita-tracelog-and-file-io.md`.

## Notes

- Frame fences use `sceGxmNotificationWait` on frame `f-3`; the 8-slot region comes from
  `sceGxmGetNotificationRegion()` and is zeroed at init. Shutdown still does
  `sceGxmDisplayQueueFinish` + `sceGxmFinish` and then drains the deferred queue.
- `CloseWindow` calls `sceKernelExitProcess(0)` after closing the log; the example's
  return statement is never reached, so all cleanup happens before exit.
