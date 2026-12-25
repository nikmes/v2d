# Sprint 01 — Platform services and frame loop

> Status: ready (reviewed 2026-12-25) · Depends on: S00 · Deliverable: complete frame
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
| S01-T1 | Window lifecycle: keep the S00 API; add `SetConfigFlags` (stores/flags, logs unsupported), `v2d_request_close()` (public, sets the close flag) and `WindowShouldClose() = !ready \|\| close_requested`; `CloseWindow` performs full cleanup then `sceKernelExitProcess(0)` (the VitaSDK has no `sceKernelRegisterExitCallback`; do not use the internal `_sceKernelExitCallback` NID) | host test for close-flag logic; hardware log shows `CloseWindow` + `shutdown: complete` before exit | planned |
| S01-T2 | Display and pacing: expose `v2d_set_vblank_interval(int)` in `v2d.h`; move the FPS→vblank mapping into portable `src/core/` (`60→1`, `30→2`, `0→0`, otherwise `ceil(60/fps)`); `SetTargetFPS` uses it; measure both 60 Hz and 30 Hz | host test for the mapping; log shows ~16.7 ms at 60 fps and ~33.3 ms at 30 fps | planned |
| S01-T3 | Frame fences: use `sceGxmGetNotificationRegion()` (8 × u32 slots); frame ids start at 1; `EndDrawing` ends the scene with `SceGxmNotification{ &slots[id % 8], id }` as the **fragment** notification; at `BeginDrawing` for frame `f`, wait for frame `f-3` (if `f > 3`) with `sceGxmNotificationWait` on that frame's notification (or poll the slot), and advance `completed` in order when slots match; no `sceGxmFinish` in the loop; shutdown waits for all frames before freeing | host tests of the portable tracker in `src/core/v2d_frame_sync.c` (simulated slot writes, wait target, ordering, wrap 8 slots); hardware log shows no stalls and monotonic frame count | planned |
| S01-T4 | Deferred free queue: fixed-capacity static queue (64 entries, no malloc in frame path) in `src/core/v2d_defer.c`; API `v2d_defer_push(tag, item)` and `v2d_defer_poll(completed, cb)`; platform wrapper `v2d__gpu_free_deferred(uid, base)` tags with the current frame id and calls `v2d__gpu_free` when `completed >= tag`; shutdown drains everything; queue-full logs an error and frees immediately (documented) | host test: callback runs only after the tag completes, order preserved, shutdown drains all; no pending blocks after shutdown | planned |
| S01-T5 | Platform services: weak defaults `_newlib_heap_size_user = 32 MiB` and `sceUserMainThreadStackSize = 1 MiB` in a runtime object, overridable by the executable (verify override); raylib-compatible logging: `TraceLogLevel` (`LOG_ALL..LOG_NONE`), `TraceLog(int, const char*, ...)`, `SetTraceLogLevel`, `SetTraceLogCallback(TraceLogCallback)` with `typedef void (*TraceLogCallback)(int, const char*, va_list)`, default level `LOG_INFO`, default sink = file + `sceClibPrintf`; file helpers with raylib signatures: `LoadFileData` (malloc, `*dataSize=0` on failure), `UnloadFileData`, `SaveFileData` (create/truncate), `FileExists` (regular file), `DirectoryExists` (dir), `GetFileLength` (0 on failure) over `sceIo*` + `sceIoGetstat` (`SCE_S_ISREG`/`SCE_S_ISDIR`); paths are passed verbatim to `sceIo*` (device paths like `app0:`/`ux0:data:`; relative paths use cwd = `app0:`); `v2d__ensure_data_dir()` creates `ux0:data/VITD00001/` and `shaders/`; `v2d_user_dir()` returns `ux0:data/VITD00001`; portable path join/validate helper in `src/core/v2d_path.c`; no generic module-loader helper (SceShaccCg stays in the shader module) | host tests for path helper + close/log-level filtering; hardware save→read roundtrip logs sizes and bytes; `TraceLog` lines appear in log.txt | planned |
| S01-T6 | Tests and example: compile portable `src/core/` modules in both host and Vita builds; host tests for frame sync, defer queue, pacing/FPS math (`GetFPS` = frames in the last 1 s window, `GetFrameTime` = last frame; pure helper tested), close flag, path helpers; `examples/hello_frame`: own CMake + `sce_sys` (shares title id `VITD00001`; deploys replace `hello_clear`), runs 3600 frames at 60 fps (~60 s) then 300 frames at 30 fps (~10 s), logs timing every 60 frames and final averages, exercises `SaveFileData`/`LoadFileData`/`FileExists`/`GetFileLength`/`DirectoryExists` on `ux0:data/VITD00001/`, calls `v2d_request_close()`; update `scripts/deploy.sh` to accept `VPK=` (or `--vpk PATH`) because two VPKs now exist | all host tests green; example VPK builds and runs | planned |
| S01-T7 | Hardware evidence: deploy `hello_frame`, wait ~75 s for the log, verify 60 fps (16.7 ms) then 30 fps (33.3 ms) segments, 60 s stability, file roundtrip lines, `shutdown: complete`, no new core dump; record device/firmware/clocks/build id; update `docs/lessons-learned.md` and `docs/recipes/` (or record none) | note added to this file | planned |

## Exit criteria

- [ ] `BeginDrawing`/`EndDrawing` loop runs at 60 fps with 3 buffers and no GPU finish;
      frame fences and deferred frees pass host tests.
- [ ] 60 Hz and 30 Hz frame pacing measured on hardware; `v2d_set_vblank_interval` public.
- [ ] File helpers, `TraceLog` and heap defaults work on Vita; save/read roundtrip passes.
- [ ] `hello_frame` builds and runs; `scripts/deploy.sh` selects the intended VPK.
- [ ] All host tests green; `check_no_gl.sh` and `check_vpk.py` pass.
- [ ] Hardware note recorded; lessons/recipes updated (or "none").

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

## Notes
