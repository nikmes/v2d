# Recipe — frame fences and deferred GPU frees

**When:** a renderer must reuse per-frame GPU memory (rings, uniform buffers, dynamic
vertices) and free GPU blocks safely without `sceGxmFinish` in the loop.

**Prerequisites:** GXM initialized (S00 recipe); `sceGxmGetNotificationRegion()`
available after `sceGxmInitialize`.

## Steps

1. **Notification region:** `slots = sceGxmGetNotificationRegion()` → 8 × u32; zero them
   at init and create `V2dFrameSync` with `v2d_frame_sync_init(&fs, slots)`.
2. **Frame ids:** 1-based. `v2d_frame_sync_peek_next()` gives the frame id `f` about to
   start; `v2d_frame_sync_begin()` makes it current and increments the next id;
   `v2d_frame_sync_end()` clears current after `sceGxmEndScene`.
3. **End of frame:** build `SceGxmNotification n = { &slots[f % 8], f }` and pass it as
   the **fragment** notification to `sceGxmEndScene(ctx, NULL, &n)`. Queue the display
   flip with the old/new sync objects as usual.
4. **Start of frame `f`:** if `f > 3`, wait for frame `f-3` (the frame that last used
   this frame's ring segment) via `sceGxmNotificationWait(&(SceGxmNotification){
   &slots[(f-3)%8], f-3 })`; then `v2d_frame_sync_poll(&fs)` advances `completed` in
   order while `slots[(completed+1)%8] == completed+1`.
5. **Deferred frees:** push `(tag = current frame id, ptr, aux)` into a static
   `V2dDeferQueue` (`V2D_DEFER_CAPACITY` 64, no malloc); at the next `begin`, call
   `v2d_defer_retire(&defer, completed, free_cb)`; queue-full logs and frees immediately.
   On shutdown after `sceGxmFinish`, call `v2d_defer_drain(&defer, free_cb)`, then release
   the remaining resources.
6. **Host tests:** the state machine lives in `src/core/v2d_frame_sync.c` and
   `src/core/v2d_defer.c`; tests write the slot array directly to simulate GPU
   completions (in order, out of order, slot wrap, queue capacity, retirement order).

## Verify

- `ctest --preset host` covers `test_frame_sync` and `test_defer`.
- Hardware run logs monotonic frames with no `wait for frame ... failed` lines; 60 fps
  pacing holds (16.6–16.7 ms), shutdown reaches `shutdown: complete` with no core dump.
- No `sceGxmFinish` appears in the frame loop (only in `v2d__gxm_shutdown`).

## Pitfalls

- Do not wait for frame `f` itself — that would serialize CPU and GPU. Wait only `f-3`.
- `SceGxmNotification.address` must point inside the notification region, and
  `value` must be the frame id written by the GPU.
- In shutdown, drain deferred frees **after** `sceGxmFinish`; freeing before the GPU is
  done unmaps memory still in use.
- `sceGxmBeginScene` must receive the depth surface (S00, LL-002) even for clear.

## Code

`src/core/v2d_frame_sync.{h,c}`, `src/core/v2d_defer.{h,c}`,
`src/platform/vita/v2d_vita_gxm.c`; tests `tests/test_frame_sync.c`,
`tests/test_defer.c`.
