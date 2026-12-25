# Lessons learned

Durable findings from v2d development. Every sprint adds entries here when a result
changes how we build, verify or measure. Use the id `LL-NNN` and state the evidence.

## Sprint 00 — GXM bring-up and shader path (2026-12-25)

### LL-001 — `SceShaccCg` needs its allocator before compiling; its option initializer returns a hint, not an error

Load the module with `sceKernelLoadStartModule` (`ur0:data/external/libshacccg.suprx`,
then `ur0:data/libshacccg.suprx`), call `sceShaccCgSetDefaultAllocator(malloc, free)`,
then compile. On firmware 3.70 `sceShaccCgInitializeCompileOptions` returns `0x00000003`
for both VP and FP; compilation still succeeds. Treat the return as informational (log
it), do not abort on it.
**Evidence:** S00 log "InitializeCompileOptions ret=0x00000003" followed by
"compiled 252 bytes" / "compiled 232 bytes"; allocator ret 0.
**Action:** `src/platform/vita/v2d_vita_shader.c`; recipe
`recipes/shacccg-runtime-shader-cache.md`.

### LL-002 — GXM needs a depth/stencil surface bound even for a full-screen clear

`sceGxmBeginScene(..., depthStencil = NULL)` followed by `sceGxmDraw` returned
`0x805B001F` (not in the public SDK error enum) and drew nothing. Binding an S8D24 tiled
depth surface (960x544, uncached MAIN, background depth 1.0) with depth write disabled,
depth func ALWAYS and stencil ALWAYS made the draw succeed.
**Evidence:** clear draw failed `0x805B001F` without depth; after adding depth surface no
draw errors and framebuffer readback gave the requested colour.
**Action:** D-015 in `docs/design.md`; recipe `recipes/vita-gxm-clear-bringup.md`.

### LL-003 — An aligned allocator must reserve room for its own bookkeeping

Storing the raw `malloc` pointer at `aligned_ptr[-1]` corrupts the heap when `malloc`
already returns an aligned pointer. Allocate `size + align + sizeof(void *)` and align
past the header word.
**Evidence:** S00 crashed in `free()` during shader blob teardown
(`shaders_shutdown: geometry freed` → crash); adding the header offset fixed it and
shutdown reaches `shutdown: complete`.
**Action:** `alloc_aligned` in `v2d_vita_shader.c`.

### LL-004 — Cache GXP before loading the compiler module

Trying the cached GXP first means later runs do not need `libshacccg.suprx` at all. Key
the cache file on a hash of the Cg source; validate the blob with `sceGxmProgramCheck`,
its type, and its declared size before use; fall back to compiling if any check fails.
**Evidence:** second S00 run logged `cache hit ... (252 bytes)` / `(232 bytes)` and no
`shacccg` load line.
**Action:** `shaders/clear_{v,f}.cg`, cache under `ux0:data/VITD00001/shaders/`.

### LL-005 — Verify pixels from the framebuffer; do not rely on screen-only evidence

After `sceGxmFinish`, `sceKernelSyncVMDomain(block_uid, data, size)` makes GPU-written
CDRAM visible to the CPU, so the displayed buffer can be read and checked in the log.
**Evidence:** `framebuffer check: front=0 ... pixel0=0xFFA06020 center=0xFFA06020`
matches clear colour `(0x20, 0x60, 0xA0, 0xFF)` in A8B8G8R8 (`AABBGGRR` word).
**Action:** shutdown check in `v2d_vita_gxm.c`; recipe
`recipes/vitacompanion-deploy-log.md`.

### LL-006 — Deploy scripts must diff crash dumps, not count them

The console already holds older `psp2core-*` files from other work. Record the dump
count before launch and compare after; a non-incrementing count proves no new crash.
**Evidence:** the S00 script reported the earlier crash correctly and later reported no
new dump once the bug was fixed.
**Action:** `scripts/deploy.sh` `crash_dumps()` baseline.

### LL-007 — Platform clock queries can return 0; log, do not assume

On the test unit (model `0x10000`, firmware 3.70) clocks read ARM 333 / bus 222 /
GPU 0 / crossbar 111 MHz. Log the raw values; do not compute a frame budget from a
clock that reads 0.
**Evidence:** S00 log `clocks: arm=333 bus=222 gpu=0 xbar=111 MHz`.
**Action:** `log_platform_info()` in `v2d_vita_window.c`.

### LL-008 — Title IDs need 4 letters + 5 digits

`V2D000001` triggers a `check_vpk.py` warning (digit in the letter part). Use a
9-character id of the form `XXXXYYYYY`; v2d uses `VITD00001`.
**Evidence:** `check_vpk.py` rule `[A-Z]{4}\d{5}`; VPK check passes with `VITD00001`.
**Action:** `cmake/v2d_vita.cmake`, `examples/hello_clear/CMakeLists.txt`.

## Sprint 01 — Platform services and frame loop (2026-12-25)

### LL-009 — GXM notification fences work with 8 slots and `sceGxmNotificationWait` on frame `f-3`

`sceGxmGetNotificationRegion()` returns a pointer to 8 × u32 slots (zero them at init).
1-based frame ids: `EndScene` gets `SceGxmNotification{ &slots[id % 8], id }` as the
fragment notification; at the start of frame `f > 3`, wait for `f-3` with
`sceGxmNotificationWait`, then advance `completed` in order while
`slots[(completed+1) % 8] == completed+1`. No per-frame `sceGxmFinish`.
**Evidence:** 3900-frame hardware run (3600 @ 60 fps + 300 @ 30 fps) with no wait
failures or stalls; host tests cover ordering, out-of-order slots and slot wrap.
**Action:** `src/core/v2d_frame_sync.c`, `src/platform/vita/v2d_vita_gxm.c`; recipe
`recipes/frame-fences-and-deferred-frees.md`.

### LL-010 — Frame sync and deferred frees are portable state machines; test them on the host

`V2dFrameSync` reads a `volatile uint32_t *slots` array and `V2dDeferQueue` is a static
64-entry array of `{tag, ptr, aux}`. Both compile on host and Vita; tests drive the slot
array directly and verify retirement order, capacity and drain. This is enough for S01
without a GXM mock (that arrives in S02).
**Evidence:** `test_frame_sync`, `test_defer` pass; queue-full counts `dropped` and the
platform frees immediately.
**Action:** `src/core/v2d_frame_sync.c`, `src/core/v2d_defer.c`.

### LL-011 — Weak `_newlib_heap_size_user` / `sceUserMainThreadStackSize` defaults in the static library work

Putting weak definitions in `v2d_vita_runtime.c` gives a linked default (`nm` shows
`w _newlib_heap_size_user`) and the app runs. An example with strong definitions still
links and runs, so per-app overrides work.
**Evidence:** `v2d_frame` (no definitions) ran 70 s; `v2d_hello` (strong definitions)
ran 10 s; no duplicate-symbol link errors.
**Action:** `src/platform/vita/v2d_vita_runtime.c`; recipe
`recipes/vita-tracelog-and-file-io.md`.

### LL-012 — There is no Vita exit callback; cleanup + `sceKernelExitProcess(0)` is the exit path

VitaSDK has no `sceKernelRegisterExitCallback` (PSP-only) and only the internal
`_sceKernelExitCallback` NID; do not call it. `WindowShouldClose()` is driven by
`v2d_request_close()` (and init failure); `CloseWindow()` cleans up, logs
`shutdown: complete`, closes the log file, then calls `sceKernelExitProcess(0)`.
**Evidence:** hardware log ends `close requested` → `CloseWindow` → `shutdown: complete`,
no core dump; host `test_lifecycle` covers the flag.
**Action:** `src/core/v2d_lifecycle.c`, `v2d_vita_window.c`; D-017.

### LL-013 — TraceLog/file helpers: filter levels in portable code; use `SceIoStat` type bits, not POSIX

`TraceLog` uses raylib levels (`LOG_ALL..LOG_NONE`, default `LOG_INFO`), a callback
receiving `(level, format, va_list)`, and a default sink writing `LEVEL: msg` to
`ux0:data/VITD00001/log.txt` + `sceClibPrintf`. File helpers use `sceIoGetstat` and
`SCE_S_ISREG`/`SCE_S_ISDIR` (a directory is not a file); paths pass verbatim to `sceIo*`
with relative = cwd `app0:`; the writable root is created at init.
**Evidence:** `file roundtrip: save=1 exists=1 len=30 dir=1 load=30 content=1`; the
`LOG_DEBUG` line was absent at default `LOG_INFO`; host `test_log`/`test_path` pass.
**Action:** `src/core/v2d_log.c`, `src/core/v2d_path.c`, `v2d_vita_log.c`,
`v2d_vita_file.c`; recipe `recipes/vita-tracelog-and-file-io.md`.

## Sprint 02 — GXM pipeline and batcher (2026-12-25)

### LL-014 — The 12-byte vertex layout and `quad_v` screen transform work on GXM

`aPos` S16×2 (unnormalised, 1/16 px) at offset 0, `aUV` F16×2 at offset 4, `aColor` U8N×4
at offset 8, stride 12, stream indexSource U16; the vertex shader divides positions by
16 and applies `uScreen = (2/w, -2/h, -1, 1)` from the vertex default uniform buffer.
`quad_v` compiled to 384 B and `solid_f` to 204 B; a red quad at (380,200,200,150) drew
exactly at the screen centre.
**Evidence:** `pixel0=0xFFA06020` (clear) and `center=0xFF0000FF` (red) on hardware;
stats `draws=1200 vertices=4200 commands=1200 frames=600`.
**Action:** `shaders/quad_v.cg`, `shaders/solid_f.cg`, `src/core/v2d_vertex.c`,
`src/gfx/vita/v2d_gfx_program.c`; recipe `recipes/gxm-2d-quad-pipeline.md`.

### LL-015 — Record into per-frame rings, submit once in `EndDrawing`

`ClearBackground` and `v2d_draw_quad` append vertices (48 B per quad) and 32-byte
`V2dDrawCmd`s into the frame segment `(frame-1)%3`; the batcher merges consecutive
same-state quads (max 16,000/run) and flushes on state change/clear/cap/`v2d_flush`.
`EndDrawing` walks commands — clear uses `clear_v/clear_f` + fragment default
`uClearColor`; solid runs use `quad_v/solid_f` + vertex default `uScreen` — then ends the
scene with the notification. GXM draw calls happen only in `EndDrawing`.
**Evidence:** same run as LL-014; host `test_batch` covers merge/split/clear/cap/overflow.
**Action:** `src/core/v2d_batch.c`, `src/core/v2d_ring.c`,
`src/gfx/vita/v2d_gfx_submit.c`; D-020.

### LL-016 — A shadow `psp2/gxm.h` mock lets the real GXM-only gfx files run on the host

Keep program/state/submit free of Vita-only headers and compile them with
`tests/gxm_mock/include` first (`V2D_GXM_MOCK=1`). The mock synthesises shader parameters
by name, validates attribute formats/offsets vs stride, blend presence, duplicate program
suppression, uniform reserve/set, stream/index pointers inside registered buffers and
draw counts/order.
**Evidence:** `test_gxm_mock` passes (11/11 host tests overall); program init creates 2
vertex programs (clear stride 8, quad stride 12 with 3 attrs) and 3 fragment programs (1
with blend, 2 without).
**Action:** `tests/gxm_mock/`, `tests/test_gxm_mock.c`; recipe `recipes/gxm-host-mock-test.md`.

### LL-017 — Shutdown must poll fences, drain deferred frees and log stats

S01's platform integration did not actually call `v2d_frame_sync_poll` /
`v2d_defer_drain` in shutdown (only the portable queue was tested). S02 added them after
`sceGxmFinish`, plus the `stats:` line; no pending blocks and correct counters now appear.
**Evidence:** hardware shutdown log `framebuffer check ...`, `stats: draws=...`, then
`shutdown: complete`.
**Action:** `v2d__gxm_shutdown` in `v2d_vita_gxm.c`; future sprints that add deferred
frees must re-check this path.

## Sprint 03 — Shapes, camera and scissor (2026-12-25)

### LL-018 — Quad triangulation must share one diagonal; `(0,1,2, 2,3,0)` is a bowtie

With quad vertices TL,TR,BL,BR, indices `(0,1,2)` and `(2,3,0)` use different diagonals
(TR–BL and TL–BR), so the two triangles overlap on the left and leave the right-middle
wedge of every quad uncovered. The correct pattern is `(0,1,2)` and `(1,3,2)` (shared
TR–BL diagonal). The S02 static IB had the bowtie; the four fixed probes (`pixel0`,
`100,100`, `center`, `700,400`) all happened to lie in the covered area of a 960×544
quad, so the bug went unnoticed until S03's scissor and band tests.
**Evidence:** hardware row dump at `y=150`/`y=250` showed blue only from x=240..420 for a
(200,100,300,200) mask (bowtie edge at x=425); after fixing the pattern, `hello_scissor`
probes became `pixel0=0xFF0000FF probe_100_100=0xFF0000FF center=0xFFFF0000
probe_700_400=0xFF0000FF`; `test_batch` now asserts the IB pattern via
`v2d_batch_build_quad_ib`.
**Action:** `src/core/v2d_batch.c`, `src/platform/vita/v2d_vita_gxm.c`, `tests/test_batch.c`;
recipes `gxm-2d-quad-pipeline.md`, `gxm-stencil-scissor.md`.

### LL-019 — Pixel-exact scissor on GXM: stencil `ALWAYS`/`REPLACE` with ref toggle, transparent helper quads

GXM has no pixel-rect scissor (`sceGxmSetRegionClip` is 32×32 tiles). The working
sequence over an S8D24 tiled depth/stencil surface: stencil ref 0 + front/back
`ALWAYS,KEEP,KEEP,REPLACE` (compare 0xFF, write 0xFF) draw a full-screen helper quad;
ref 1 + same state draw the scissor-rect helper quad; then `EQUAL,KEEP,KEEP,KEEP`
(compare 0xFF, write 0x00) while the scissor is active; `SCISSOR_OFF` restores
`ALWAYS,KEEP,KEEP,KEEP`. Helper quads are the normal premultiplied solid program with
vertex colour `(0,0,0,0)` — blending `(ONE, ONE_MINUS_SRC_ALPHA)` leaves colour
untouched while depth/stencil still update.
**Evidence:** `hello_scissor` hardware probes above; stats increase by 2 draws / 8
vertices per scissor set (`draws=3000 vertices=11400 commands=3000 frames=600`).
A fragment-program variant with `SceGxmBlendInfo.colorMask = SCE_GXM_COLOR_MASK_NONE`
was tried for helper draws and painted opaque black in the covered region on hardware
(`0xFF000000`); it was removed. `NEVER` + stencil-fail ops was not relied on.
**Action:** `src/gfx/vita/v2d_gfx_submit.c`, `src/gfx/vita/v2d_gfx_state.c`,
`src/core/v2d_batch.c` (helper vertices appended to the per-frame vertex ring);
recipe `recipes/gxm-stencil-scissor.md`.

### LL-020 — Set both front and back depth/stencil state at `BeginDrawing`

S02 relied on GXM defaults. S03 explicitly sets at scene start: viewport, cull NONE,
two-sided ENABLED, front+back depth write DISABLED, front+back depth func ALWAYS,
front+back stencil `ALWAYS/KEEP` compare 0xFF write 0xFF, front+back stencil ref 0.
Every subsequent stencil change (`set_stencil`, `set_stencil_ref`) updates both faces
identically through the state cache, so quad winding never selects an unset back state
(this matches vitaGL, which enables two-sided globally, and OpenSK-Vita, which sets both
front/back stencil state for its stencil passes). The cache stores func/ops/masks and
ref separately.
**Evidence:** host `test_gxm_mock` asserts the call order (`ALWAYS/KEEP` ref 0 →
`ALWAYS/REPLACE` ref 0 → ref 1 → `EQUAL/KEEP` ref 1 → `ALWAYS/KEEP` ref 1) and
front+back depth write/func counts (2 each); hardware examples run with no errors.
**Action:** `src/gfx/vita/v2d_gfx_state.c`, `tests/gxm_mock/`, `tests/test_gxm_mock.c`.

### LL-021 — Fixed probes can hide rasterisation bugs; dump a row/column when pixels disagree

Four fixed shutdown probes only sample four points; a full-screen quad rendered as a
bowtie still passed every pre-existing probe. When a pixel expectation fails, log a
coarse row/column (e.g. every 40–60 px) from the same front buffer before changing the
renderer; it immediately shows the shape/boundary of the problem.
**Evidence:** the `fb row y=150` dump exposed the exact uncovered wedge (blue stopped at
x≈425 instead of 500); the fix was a one-line index-pattern correction.
**Action:** keep the 4-probe line for regressions; use temporary row/column dumps (not
committed) for diagnosis; recipe `vitacompanion-deploy-log.md` updated.

### LL-022 — Shapes and Camera2D: CPU transform at record time, triangle = degenerate quad

All S03 shapes (`src/core/v2d_shapes.c`) rasterise to quads/triangles on the existing
batcher; a triangle appends 4 vertices with the 4th duplicating the 3rd (the static IB's
second triangle is degenerate). Camera2D transforms vertices on the CPU at record time
(`offset + rotate((world-target)*zoom, rotation)`, zoom≤0→1); `GetScreenToWorld2D` is
the exact inverse. Host tests (`test_shapes`, `test_math_color`) cover counts, bounds,
gradients, tessellation and camera transforms.
**Evidence:** `shapes_camera_2d` hardware `center=0xFF0000FF` with 60.02 fps, 327
vertices/frame batched into one run (`draws=1200 vertices=196200 commands=1200`);
`shapes_basic_shapes` 60.09 fps, 839 vertices/frame (`draws=1200 vertices=503400
commands=1200`), clean shutdown.
**Action:** `src/core/v2d_shapes.c`, `v2d_camera.c`, `v2d_math.c`, `v2d_color.c`,
`v2d_draw.c`; recipe `recipes/gxm-shapes-and-camera.md`.
