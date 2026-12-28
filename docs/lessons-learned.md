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

## Sprint 04 — Textures, images and sprites (2026-12-25)

### LL-023 — GXM swizzled POT texture layout is Morton order with 4×4 tiles; POT only

For 32 bpp RGBA8 (`SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ABGR`, memory bytes R,G,B,A) the
swizzled layout stores pixels in Morton order with **x in odd bits and y in even bits**
(the 4×4 tile order is `(0,0),(0,1),(1,0),(1,1),(0,2),(0,3),(1,2),(1,3),(2,0),(2,1),
(3,0),(3,1),(2,2),(2,3),(3,2),(3,3)`); non-square POT dimensions are a row/column of
`min(w,h)²` Morton squares. `sceGxmTextureInitSwizzled` requires power-of-two width and
height (mock rejects NPOT too) and mip levels are packed back-to-back with no padding
(64×64 × 7 mips = 21,844 B). `sceGxmTextureValidate` accepts the descriptor.
**Evidence:** hardware `textures_basic` probes with a POT 64×64 quadrant texture:
`pixel0=0xFF0000FF` (red TL), `center=0xFFFF0000` (blue BL), proving channel order and
V orientation; host `test_texture` checks the 4×4 tile order and 8×4/4×8 indices.
**Action:** `src/core/v2d_texload.c`, `src/gfx/vita/v2d_gfx_texture.c`,
`tests/test_texture.c`; recipe `gxm-texture-upload-and-sprites.md`.

### LL-024 — GXM linear textures pad rows to 8 pixels; mip levels use POT-rounded layout offsets

For linear (`sceGxmTextureInitLinear`) textures the row stride is `align(width, 8)`
pixels, and when mipmaps are present the **level offsets** follow power-of-two-rounded
layout dimensions (`next_pot(w) × next_pot(h)`, halving) even for NPOT textures, while
each mip level's content still uses `align(level_width, 8)` row stride. A 40×24 RGBA8
texture with 5 mips therefore needs `8192 + 2048 + 512 + 128 + 64 = 10,944` B, not the
naive `3840 + 960 + 240 + 60 + 8 = 5,108` B. The naive layout made minified NPOT sampling
read unwritten/transparent memory (probe fell back to background) and the 40×24 chain
reported 5,108 B before the fix.
**Evidence:** after the fix `TEXTURES: uploaded 40x24 (linear, 5 mips, 10944 bytes)` and
the minified NPOT probe reads `0xFF2090DF`, matching the expected orange/cyan blend near
the quadrant boundary; host `test_texture` asserts the 10,944 B chain and 8-pixel stride.
**Action:** `src/core/v2d_texload.c` (`layout_dims`/`layout_level`), `tests/test_texture.c`.

### LL-025 — GXM sampler is min/mag filter + separate mip filter; descriptors copy at bind

GXM filtering is `sceGxmTextureSetMinFilter`/`SetMagFilter` with `POINT`/`LINEAR` plus
`sceGxmTextureSetMipFilter(ENABLED)` for trilinear or `DISABLED` for nearest mip; the
`SCE_GXM_TEXTURE_FILTER_MIPMAP_*` min-filter enum values were not used. The `mipCount`
argument of `sceGxmTextureInitSwizzled/Linear` is the level count (descriptor stores
levels−1). `sceGxmSetFragmentTexture` copies the descriptor into the command stream, so
editing it after binding requires a re-bind: `SetTextureFilter`/`SetTextureWrap` flush
the open batch run, edit the descriptor and bump the texture epoch; the state cache keys
on `(descriptor pointer, epoch)` and re-binds on change. Defaults: LINEAR min/mag, mip
filter ENABLED when mips > 1, REPEAT wrap. Filter mapping: POINT→POINT/mip off,
BILINEAR→LINEAR/mip off, TRILINEAR→LINEAR/mip on, anisotropic→TRILINEAR + log once.
**Evidence:** host `test_gxm_mock` asserts defaults, filter/wrap setters and that a bind
happens once, not on repeated submits, and again after an epoch bump; hardware
`textures_basic` minified mipdot probe reads `0xFF323232` (averaged mips) instead of
level-0 white; `textures_sprite_animation` tint probe `0xFF0080FF` matches.
**Action:** `src/gfx/vita/v2d_gfx_texture.c`, `v2d_gfx_state.c`, `tests/gxm_mock/`.

### LL-026 — Textured program + texture-keyed batching

`rgba_f.cg` (`half4 main(half4 vColor : COLOR0, float2 vUV : TEXCOORD0, uniform sampler2D
uTex : TEXUNIT0) : COLOR { return (half4)tex2D(uTex, vUV) * vColor; }`) compiles to 268 B
GXP and multiplies premultiplied texture × premultiplied vertex tint. The sampler
parameter's resource index must be 0 (validated at program init; `set_texture` binds unit
0). `V2D_PROG_RGBA` joins the program cache (quad_v + rgba_f, blens none/normal); the
RUN command's 16-byte union carries the texture handle, the batcher key is
`(program, blend, texture)`, `v2d_batch_set_texture` closes the run on change and solid
runs record texture 0. `DrawTexture*`/NPatch go through `v2d_batch_add_quad_verts` so
Camera2D and scissor apply.
**Evidence:** `test_gxm_mock` creates 5 programs (2 VP, 3 no-blend, 2 blend), binds once
for two consecutive same-texture quads and skips stale handles; hardware
`textures_npatch_drawing` `draws=1200 vertices=45000` (9+9 quads batched into one run
per frame).
**Action:** `shaders/rgba_f.cg`, `src/core/v2d_batch.*`, `src/core/v2d_sprites.c`,
`src/gfx/vita/v2d_gfx_program.c`, `v2d_gfx_submit.c`, `tests/test_sprites.c`.

### LL-027 — GPU pool + generation handles + deferred texture unload

Texture data allocates from a CDRAM pool block (32 MiB, best-fit sub-allocator, 16-byte
alignment) with an 8 MiB uncached-MAIN fallback; this avoids the 256 KiB CDRAM memblock
granularity for small textures. `Texture2D.id` is `(generation<<16)|(slot+1)` in a
512-entry table; `UnloadTexture` marks the handle dead immediately and queues the block
+ slot for return to the pool after the frame fence (separate `tex_defer` queue, retired
at `BeginFrame`; shutdown drains it). Slot generation is preserved across retire so
stale handles never alias reused slots. Shutdown logs
`textures: live=%u bytes=%u peak=%u created=%u freed=%u` and frees live textures.
**Evidence:** hardware examples all log `textures: live=0 bytes=0 peak=… created=N
freed=N`; `test_gxm_mock` checks stale-handle rejection, generation change on slot
reuse, and shutdown freeing 2 live textures.
**Action:** `src/core/v2d_pool.*`, `src/platform/vita/v2d_vita_gxm.c`,
`src/platform/vita/v2d_vita_texture.c`, `src/gfx/vita/v2d_gfx_texture.c`.

### LL-028 — Testing mipmaps on hardware needs a non-self-similar pattern; assets need install mode

A quadrant texture is self-similar across mip levels, so sampling it cannot distinguish
mip level 0 from level 2. `mipdot64.png` (black with a 2×2 white block at (33,33)) drawn
4× minified at fractional dest `(231.875,411.875,16,16)` samples a level-0 texel centre
(white 255) without mips vs averaged mips (~50 grey); hardware read `0xFF323232`,
proving mip selection. Two extra shutdown probes (`framebuffer extra: probe_240_420=…
probe_760_150=…`) were added alongside the original four. Also, the fast deploy loop
uploads only `eboot.bin`: VPKs with `assets/` need `./scripts/deploy.sh install` once
(the first `textures_basic` run logged `IMAGE: Failed to read file:
app0:assets/quadrants64.png` until installed).
**Evidence:** `framebuffer extra: probe_240_420=0xFF323232`; install-mode run logged
`IMAGE: Loaded .png image: 64x64` and the expected probes.
**Action:** `src/platform/vita/v2d_vita_gxm.c` (extra probes), examples' `assets/`,
recipe `vitacompanion-deploy-log.md`.

## Sprint 05 — Render targets and blend modes (2026-12-25)

### LL-029 — Offscreen RT layout and same-frame sampling

An offscreen GXM render target uses a LINEAR `A8B8G8R8` color surface with
`strideInPixels = align(w, 8)` (even, ≥ w) and a linear `U8U8U8U8_ABGR` texture
descriptor over the same color buffer (1 mip, LINEAR, CLAMP). It needs an internal
tiled S8D24 depth/stencil surface (stride and height aligned to 32, background depth 1.0
/ stencil 0) for scene begin and the stencil scissor. Sampling the RT texture in a later
scene of the **same frame** works after `sceGxmEndScene` with a NULL fragment sync object
and no `SCE_GXM_SCENE_*` flags; the sampled image is upright (V=0 is the top row, no flip
needed) and the RT pixels are premultiplied, so drawing the RT over a background with
`BLEND_ALPHA` composites transparent areas correctly. Odd sizes work: 101×63 uses color
stride 104 (26,208 B) and depth stride 128 (32,768 B) and samples 1:1 at the expected
texel.
**Evidence:** `core_render_texture`: `RT: created 320x180 ... 101x63 ... 200x120`;
`probe_700_400=0xFFFFFFFF` (odd RT-B 1:1), `probe_760_150=0xFFFFFFFF` (transparent RT-C
over white), `probe_100_100=0xFF0000FF`/`center=0xFF30E400` (RT-A orientation).
**Action:** `src/gfx/vita/v2d_gfx_rt.c`, `v2d_gfx_texture.c` (external textures),
`src/platform/vita/v2d_vita_rt.c`; recipe `gxm-render-targets-and-blend-modes.md`.

### LL-030 — Multi-scene frames: switch scenes at Begin/EndTextureMode, share the frame rings

The engine's single GXM scene per frame could not render to an RT. S05 switches scenes
immediately: `BeginTextureMode` flushes and submits the current scene's command slice
(`cmd[scene_cmd_start..]`), ends the scene (`sceGxmEndScene(ctx, NULL, NULL)`), begins a
scene on the RT render target (NULL fragment sync, RT color + S8D24 depth) and resets gfx
state + batch run state; `EndTextureMode` submits/ends the RT scene and begins a new
display scene with the same display buffer sync object. The per-frame vertex/command
rings are **not reset** between scenes — all scenes of a frame share the 1 MiB/64 KiB
segment (`v2d_batch_new_scene` resets run/camera/scissor/target size only). Camera and
scissor reset on switch; the active blend mode is preserved; `EndDrawing` auto-closes an
open RT mode with a warning. GXM accepts `scenesPerFrame` 1..8; the display render target
uses 8 (driver memory measured 1:180K, 2:284K, 4:504K, 8:944K) allowing up to 7 RT
switches per frame, each RT target uses 2. `stats: frames=` logs `g.frame_count` because
`v2d__gfx_submit` now runs once per scene.
**Evidence:** `core_render_texture` 4 scenes/frame: `stats: draws=6600 vertices=28800
commands=6600 frames=600`, 59.76 fps, `render targets: live=0`; `test_gxm_mock` verifies
display→RT→display scene ordering; `test_batch` verifies ring preservation and the
clamped scissor on a smaller target.
**Action:** `v2d_vita_gxm.c` (`gxm_scene_submit`, begin/end texture mode),
`src/core/v2d_batch.c` (`v2d_batch_new_scene`); `v2d_gfx_scene.c`.

### LL-031 — Blend-mode factors for premultiplied v2d; SUBTRACT keeps alpha additive

raylib 5.5 `rlSetBlendMode` factors are ALPHA `SRC_ALPHA, ONE_MINUS_SRC_ALPHA`, ADDITIVE
`SRC_ALPHA, ONE`, MULTIPLIED `DST_COLOR, ONE_MINUS_SRC_ALPHA`, ADD_COLORS `ONE, ONE`,
SUBTRACT_COLORS `ONE, ONE, SUBTRACT`, ALPHA_PREMULTIPLY `ONE, ONE_MINUS_SRC_ALPHA`. v2d
vertices/textures are premultiplied, so the equivalent GXM `SceGxmBlendInfo` is ALPHA and
ALPHA_PREMULTIPLY `ONE, ONE_MINUS_SRC_ALPHA` (they collapse to one state); ADDITIVE
`ONE, ONE`; MULTIPLIED `DST_COLOR, ONE_MINUS_SRC_ALPHA` (alpha `DST_ALPHA,
ONE_MINUS_SRC_ALPHA`); ADD_COLORS `ONE, ONE`; SUBTRACT_COLORS colour `ONE, ONE` with
`SUBTRACT` (confirmed `src − dst`) — but its alpha must use `ADD` (not `SUBTRACT`):
subtracting alpha too left the framebuffer alpha at 0 (`0x001E5A96`), while `ADD` gives
the expected opaque `0xFF1E5A96` and keeps RT substrates valid. Active blend lives in
`v2d_draw.c`; shapes/sprites/`v2d_draw_quad` use it; a mode change closes the batch run;
`EndBlendMode` and `BeginDrawing` reset ALPHA; CUSTOM modes log once and fall back to
ALPHA. 13 fragment programs are created (clear 1 + solid 6 + rgba 6; 128 KiB patcher
buffer).
**Evidence:** `shapes_blend_modes`: `pixel0=0xFF98B1E3`, `probe_100_100=0xFF98B1E3`,
`center=0xFF7D96C8`, `probe_700_400=0xFF193264`, `probe_240_420=0xFFAAA096`,
`probe_760_150=0xFF1E5A96`; `test_blend`; mock blend-info assertions per FP.
**Action:** `src/gfx/vita/v2d_gfx_program.c`, `src/core/v2d_draw.c`, `v2d_shapes.c`,
`v2d_sprites.c`; recipe `gxm-render-targets-and-blend-modes.md`.

### LL-032 — Mock records blend info, RT creation and scene ordering

The GXM mock now copies each created fragment program's `SceGxmBlendInfo` (queryable by
FP handle), validates render-target creation (`scenesPerFrame` 1..8, size 1..4096), color
surface init (A8B8G8R8 LINEAR, even stride ≥ width, 4-byte-aligned data), depth surface
init (S8D24 TILED, stride multiple of 32, background depth/stencil), and scene
begin/end order (no nested begin, no end without begin, depth present). `v2d__gfx_rt.c`
and `v2d__gfx_scene.c` compile against the mock, so RT handle generation/stale rejection,
non-owned texture unload rejection (`-2`), deferred destroy and display→RT→display
ordering are host-tested.
**Evidence:** `test_gxm_mock` asserts 13 FPs with the exact blend table, `fp_count`,
`gxm_mock_fp_blend`, RT create/surface args, slots/retire, scene targets and depth flags;
host suite 17/17.
**Action:** `tests/gxm_mock/`, `tests/test_gxm_mock.c`, `tests/test_blend.c`.

### LL-033 — Vita linker 64 KiB text page: add `__sce_headroom`

`core_render_texture` failed `vita-elf-create` with `Cannot allocate 1972 bytes for SCE
data at end of segment 0; segment 1 overlaps` once its text+rodata grew to 0xfd24 at
0x81000000 (only 732 bytes before the next 64 KiB boundary at 0x81010000 where `.data`
starts). The VitaSDK `armvita.x` linker script (inside `DATA_SEGMENT_ALIGN(0x10000,
0x10000)` → `. += DEFINED(__sce_headroom) ? __sce_headroom : 0` → `ALIGN(0x10000)`)
shifts `.data` to the next 64 KiB page when the symbol is defined. Adding
`-Wl,--defsym=__sce_headroom=0x1000` to the Vita link options moved `.data` from
0x81010000 to 0x81020000 (text up to 128 KiB) and the build/hardware run succeeded.
**Evidence:** before: velf overlap; after: `readelf -l` LOAD RW at `0x81020000`, all 10
examples build, `core_render_texture` runs 600 frames at 59.76 fps.
**Action:** root `CMakeLists.txt` `add_link_options`; recipe `vita-linker-headroom.md`.

### LL-034 — raylib 6.2 compatibility audit: the 5.5 baseline was stale

The design named raylib 5.5, but the latest release is 6.2 (2026-10-15; 6.0 in
2026-04). A scripted comparison of `include/raylib.h` against raylib 6.2 showed that the
implemented subset was already 6.2-shaped: all 7 enums (`PixelFormat` 24, `BlendMode` 8,
`TextureFilter` 6, `TextureWrap` 4, `NPatchLayout` 3, `ConfigFlags` 16, `TraceLogLevel` 8),
all 26 colour macros, the struct field lists and all 99 shared signatures match 6.2.
`Vector2*`/`Clamp`/`Lerp` live in `raymath.h` in 6.2 and `GetTextureWidth/Height` were
removed; v2d keeps them in `raylib.h` as a 5.5 superset. The audit did find behaviour
deltas, fixed here:
- `Draw*LinesEx` outline shapes support **negative `thick`** (expands outward) and fall
  back to filled shapes when the stroke covers the shape: `DrawTriangleLinesEx` uses the
  incenter scale `1 - thick/inradius`, `DrawEllipseLinesEx` swaps inner/outer radii,
  `DrawRingLinesEx` delegates to `DrawCircleSectorLinesEx` when `innerRadius <= 0`,
  `DrawCircleLinesEx` just calls `DrawRing(radius-thick, radius)`. `DrawRingLines` with
  `innerRadius <= 0` draws sector lines. `DrawRing` no longer clamps negative inner radius.
- `ColorFromHSV` truncates `(value - value*saturation*k)*255` (no `+0.5` rounding);
  `ColorToHSV` matches 6.2 (black is hue 0 via the `delta < 1e-5` branch).
- `SetConfigFlags` ORs flags and warns if called after `InitWindow`.
- `GetFPS` is 6.2's 30-sample rolling average of frame times (one sample per ~16.67 ms,
  `fps = round(captured/(average*30))`, zero frame time → 0) instead of a 1-second frame
  counter; `v2d_fps_tick(c, now_us, frame_time)`.
- Camera uses raw `zoom` (0 collapses to offset, matching the 6.2 matrix).
- raylib 6.2 `LoadFontData` stores only codepoints present in the font (`glyphCount` =
  found glyphs) and takes `const int *codepoints`; `LoadRenderTexture` wraps
  `LoadRenderTextureEx(width, height, RGBA8)`.
**Evidence:** `test_time` (60/30 fps, zero frame time → 0, long frame dips, clock reset),
`test_math_color` (`ColorFromHSV(30,0.3,0.7) = {178,151,124}`), `test_shapes` (10 new
assertions for outline thickness/fill fallbacks/raw zoom), `ctest` 17/17; Vita build,
`check_no_gl.sh`; hardware `shapes_basic_shapes` probes unchanged
(`0xFFF5F5F5/0xFFF5F5F5/0xFF1B76DF/0xFF4F6A7F`) and `shapes_blend_modes` probes unchanged
(`0xFF98B1E3/0xFF98B1E3/0xFF7D96C8/0xFF193264/0xFFAAA096/0xFF1E5A96`), both 600 frames
~60 fps.
**Action:** `src/core/v2d_shapes.c`, `v2d_color.c`, `v2d_camera.c`, `v2d_time.c/.h`,
`src/platform/vita/v2d_vita_window.c`; tests `test_time.c`, `test_math_color.c`,
`test_shapes.c`; design D-031/D-034; recipe `raylib-62-compatibility-audit.md`.

### LL-035 — GXM A8 format naming + linear glyph atlas verified on hardware

GXM single-channel formats use suffix order A,B,G,R: `A8 = U8_R000` (byte in `.a`,
rgb 0), `R8 = U8_000R` (byte in `.r`), `U8_R111` (rgb 1, byte in `.a`). The S06-T0
`text_spike` example drew the same 256×256 quadrant coverage pattern (255/128/64)
with `U8_R111` and `U8_R000`, linearly laid out (row-major, POT, no swizzle) at
POINT/CLAMP through `mask_f` (`half4(vColor.rgb * t.a, vColor.a * t.a)`). Both formats
put the byte in alpha on hardware and every probe matched: `0xFF000080` (premultiplied
red alpha-128 × 255 coverage), `0xFF000020` (× 64), `0xFF404040` (white × 64),
`0xFF808080` (white × 128). v2d uses `U8_R111` for glyph atlases. Linear POT removes
the need for an 8bpp swizzle formula; 1024×1024 = 1 MiB per page.
**Evidence:** `text_spike` log `framebuffer check: pixel0=0xFF000080
probe_100_100=0xFF000080 center=0xFF404040 probe_700_400=0xFF404040`;
`framebuffer extra: probe_240_420=0xFF000020 probe_760_150=0xFF808080`;
`textures: live=0 bytes=0 peak=1179648 created=3 freed=3`; `test_gxm_mock` checks the
`U8_R111`/`U8_R000` descriptor formats and mask run.
**Action:** `src/gfx/vita/v2d_gfx_texture.c` (`gxm_format_for`), `shaders/mask_f.cg`,
`src/core/v2d_texload.c` (`v2d_tex_build_a8`); recipe `gxm-a8-glyph-atlases-and-mask-shader.md`.

### LL-036 — Fonts are rasterized at load time; default font costs 1 MiB in every app

Text follows raylib 6.2 semantics without lazy rasterization: `LoadFontEx`/`LoadFont`/
`LoadFontFromMemory` rasterize the requested codepoints once at `baseSize` (STB
metrics: `scale = stbtt_ScaleForPixelHeight`, `advance = (int)(adv*scale)`,
`offsetY = box_y0 + (int)(ascent*scale)`, found-only glyphs), pack them into
1024×1024 linear A8 pages (`padding = 4`, shelf packer, cap 8 pages) and upload them
before returning. Draw/measure only read the glyph table, so the frame path never
allocates or uploads (D-014). The embedded DejaVu Sans subset (197 codepoints,
26,892 B, Bitstream Vera licence) builds the default font at `InitWindow` into one
1 MiB page; every example now shows `textures: created/freed` +1 and `peak` ≥ 1 MiB
even when it draws no text. Whitespace glyphs carry advance only (no atlas cell).
`IsFontValid` stays field-based (raylib semantics) after `UnloadFont`; stale handles
are rejected by the registry lookup and fall back to the default font (logged once).
**Evidence:** `test_font` (metrics/bitmap vs direct stb_truetype, padding rings zero,
no cell overlap, multi-page + cap overflow), `test_text` (load/unload/stats, multi-page
run split), hardware `text_font_loading` (`64 px | 197 glyphs | 1 page`,
`128 px | 1 glyph`, `32 px | 95 glyphs`, peak 4 MiB, live 0) and `text_soak`
(`fonts=2 glyphs=292 pages=2 bytes=2097152` stable for 3600 frames, after unload
`fonts=1 ... bytes=1048576`, shutdown `text: fonts=0 ...`).
**Action:** `src/core/v2d_font.c/.h`, `src/platform/vita/v2d_vita_text.c`,
`tools/subset_font.py`, `tools/embed_blob.py`, `third_party/fonts/`;
recipe `vita-font-loading-and-ttf-subset.md`.

### LL-037 — Text pipeline, host-computed probes and soak stability

The 19-program pipeline (clear 1 + solid 6 + rgba 6 + mask 6, patcher buffer 256 KiB)
draws glyphs as `mask` runs keyed by the page texture handle (runs split on page/page
change, order preserved). Probe positions for examples were computed on the host from
the stb_truetype reference instead of guessed: a U+2588 block centred on a probe at
128 px (default font) or 64 px (loaded font) gives 255 coverage, and a loaded-font
'F' (base 128, drawn 256 at (660,200)) puts 255 coverage on probe_700_400 while a
vertical flip would leave it background — that is the orientation check. Alpha-128
tint over bg (20,20,30) gives premultiplied 128 + bg·(127/255) = `0xFF8F8A8A`.
Hardware results: `text_simple` 60.08 fps, `text_unicode` 60.04 fps (measure
`92.0x72.0` = fontSize + 2·(fontSize+6)), `text_font_loading` 58.94 fps avg with asset
load, `text_soak` 3600 frames / 60.111 s / 59.89 fps avg with stable counters; all
probes matched the host-computed words. Regressions (`hello_pipeline`,
`core_render_texture`, `textures_basic`) kept their previous probes.
**Evidence:** `test_text` (quad layout/UV/tint, measure vs advances, DrawFPS colours),
`test_gxm_mock` (19 FPs), hardware probe table and soak log in the S06 sprint notes.
**Action:** `src/core/v2d_text.c/.h`, `src/gfx/vita/v2d_gfx_program.c`,
`src/gfx/vita/v2d_gfx_submit.c`, `examples/text_*`; recipe
`raylib-text-metrics-and-probes.md`.

### LL-038 — Vita input hardware facts from the S07-T0 probe

On physical Vita (model 0x10000, fw 3.70) the input init probe logged:
`sceCtrlGetControllerPortInfo` ports `1,0,0,0,0` (port 0 = physical, 1..4 unpaired);
`sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG_WIDE)` returns 0;
`sceCtrlPeekBufferPositiveExt2(0, &d, 1)` returns 1 (buffer count, not just >=0) and
is the path to use; sticks rest at `lx=ly=rx=ry=128`, `lt=rt=0`; touch sampling
front START / rear STOP both return 0; front panel info
`aa=(0..1919,0..1087) disp=(0..1919,0..1087)`, rear panel
`aa=(0..1919,108..889) disp=(0..1919,0..1087)` — the rear active area differs from
the display, so panel info must be stored **per panel**. `sceTouchPeek` returns 1 with
`reportNum=0` when untouched. Not verified automatically (VitaCompanion cannot inject
input): physical button bits under Ext2 (whether L/R appear on L1/R1 as the header
says), stick deflection extremes, real touches, START exit-key press, and PS TV
controllers; `input_spike` stays in the tree for a manual pass.
**Evidence:** `input_spike` log lines quoted in the S07 sprint notes; `test_input`
covers the mapping paths for both Ext2 and plain layouts.
**Action:** `src/platform/vita/v2d_vita_input.c`, `examples/input_spike`;
recipe `vita-pad-and-touch-mapping.md`.

### LL-039 — Input snapshot model: frame-guarded edges, initial poll, host raw injection

The portable core (`src/core/v2d_input.c`) keeps `cur`/`prev` per port, maps canonical
`V2D_PAD_*` bits to both `KEY_*` and `GAMEPAD_BUTTON_*`, and rebuilds the 16-entry key
queue per poll. Frame guard: `BeginDrawing` calls `v2d__input_frame_begin()` (which
moves `prev = cur` only when no frame is open) and polls only if the snapshot was not
already fetched by a between-frame `PollInputEvents()`; an in-frame `PollInputEvents`
re-polls against the same `prev` so pressed/released edges survive; `EndDrawing` ends
the frame. `v2d__vita_input_init()` takes one poll so `IsGamepadAvailable(0)` is true
immediately after `InitWindow` (the first `core_input_gamepad` run logged
`available(0)=0` before the first `BeginDrawing` — fixed by polling at init).
Stick normalisation is asymmetric (`raw<128 ? (raw-128)/128 : (raw-128)/127`) so 0 →
-1 and 255 → +1 exactly; deadzone zeroes without rescale. Touch mapping uses the
inclusive active-area span (`(raw-min)*screen/(max-min+1)`, clamp) and resets inactive
slots to `(0,0)`/id -1. Platform polling builds a `V2dInputRaw` (canonical bits, sticks,
lt/rt, touch reports) and the host tests inject the same raw struct directly — no
platform calls in queries or tests.
**Evidence:** `test_input` covers mapping both ways, edges across frames, in-frame and
between-frame re-poll, queue order/cap, deadzone/clamp/signs, triggers, multi-gamepad,
touch mapping/skew/rear/cap/reset, exit key and extension snapshot; hardware
`core_input_gamepad` (`available(0)=1 name=PS Vita axisCount=6`, 59.99 fps) and
`core_input_touch` (count=0, 59.99 fps); `text_simple` regression probes unchanged.
**Action:** `src/core/v2d_input.c/.h`, `src/platform/vita/v2d_vita_input.c`,
`src/platform/vita/v2d_vita_window.c`, `include/v2d.h`; recipe
`input-snapshot-edges-and-host-tests.md`.

### LL-040 — raylib 6.2 input surface: IsTouchDown is absent; exit key is START (KEY_ESCAPE)

raylib 6.2 has no `IsTouchDown` (nor 5.5); touch presence is `GetTouchPointCount() > 0`,
with `GetTouchX/Y`, `GetTouchPosition`, `GetTouchPointId` (returns -1 out of range).
6.2 input functions implemented: key queries + `GetKeyPressed` + `SetExitKey` +
`PollInputEvents`, `IsGamepadAvailable`, `GetGamepadName`, `IsGamepadButton*`
(including `Up`), `GetGamepadButtonPressed`, `GetGamepadAxisCount`,
`GetGamepadAxisMovement`, touch queries. Absent and documented: `IsKeyPressedRepeat`,
`GetKeyName`, `GetCharPressed`, `SetGamepadMappings`, mouse/gestures. Mapping pinned:
CROSS = `KEY_SPACE`/`RIGHT_FACE_DOWN` (Space is the action key of raylib examples),
CIRCLE = `KEY_BACKSPACE`, SQUARE = `KEY_Z`, TRIANGLE = `KEY_X`, D-pad arrows, L/R =
`KEY_Q`/`KEY_E`/`TRIGGER_1`, SELECT/START = `KEY_TAB`/`KEY_ESCAPE`/`MIDDLE_*`, PS TV
L2/R2/L3/R3 = shift/ctrl/thumb. `WindowShouldClose()` = `!ready || close_requested ||
(exit_key != 0 && IsKeyPressed(exit_key))`; default `KEY_ESCAPE` means START exits,
`SetExitKey(KEY_NULL)` disables; PS button is system-intercepted and unmapped.
**Evidence:** `test_input` enum-value checks and mapping table; header compared against
raylib 6.2; `WindowShouldClose` logic unit-tested via `v2d__input_exit_requested()`
(physical START press is a manual check item).
**Action:** `include/raylib.h`, `include/v2d.h`, `src/core/v2d_input.c`,
`docs/design.md` §7 / D-036.

### LL-041 — Vita audio port facts: open/config, blocking cadence, drain, pinning

`audio_spike` on physical Vita (fw 3.70) logged:
`sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_MAIN, grain, 48000,
SCE_AUDIO_OUT_MODE_STEREO)` returns port handle 7 for grain 512 and 1024 (non-negative
= success); `sceAudioOutGetConfig` reads back len 512/1024, freq 48000, mode 1
(stereo); `sceAudioOutGetAdopt(MAIN)` = 1. The **first** `sceAudioOutOutput(port, buf)`
returns almost immediately (0.14–0.18 ms — it queues the buffer), then each call
blocks for one buffer period: 512 frames ≈ 10.4 ms (94 blocks took 1001.93 ms wall),
1024 frames ≈ 20.3 ms (47 blocks = 1002.22 ms). `sceAudioOutGetRestSample` = 256
(512-grain) / 768 (1024-grain) with the last buffer still pending, 0 after
`sceAudioOutOutput(port, NULL)`; `NULL` drain and `sceAudioOutReleasePort` return 0.
A thread created with priority `0x10000100`, stack 64 KiB and pinned via
`sceKernelChangeThreadCpuAffinityMask(tid, SCE_KERNEL_CPU_MASK_USER_1)` reads back
mask `0x20000` with `sceKernelGetThreadCpuAffinityMask`. Audibility cannot be verified
by tooling (manual listen note).
**Evidence:** `audio_spike` log lines in the S08 sprint notes; `audio_sound_loading`
`AUDIO: mixer thread ... mask=0x20000`, `AUDIO: port=7 grain=512 ...`.
**Action:** `src/platform/vita/v2d_vita_audio.c`, `examples/audio_spike`; recipe
`vita-audioout-device-and-mixer-thread.md`.

### LL-042 — Mixer thread pattern + weak-symbol archive gotcha + sync control flags

The audio core is portable (`v2d_mixer.c`, `v2d_audio.c`) with the platform providing
a 4 MiB MAIN block, the `v2d_audio` mixer thread and the port. Platform ops are fetched
by `InitAudioDevice` through `v2d__platform_audio_ops()`. **Pitfall:** when that
reference was declared `__attribute__((weak))`, the host/Vita link succeeded but the
platform object was never extracted from `libv2d.a` (nothing strong referenced it),
so `InitAudioDevice` logged `AUDIO: no platform audio device available`. Making the
reference strong pulls `v2d_vita_audio.o` (and its strong definition) from the
archive; host tests provide their own stub returning NULL. The thread loop does
`process_commands → render 512 frames → record mix time → sceAudioOutOutput`; no
logging/allocation/locks in the thread (diagnostics through atomics, main logs at
close: `audio: sounds_live=... loaded=... voices_peak=... buffers=... mix_us
avg/max=... xruns=... errors=... reopens=... stolen=... mem=...`). `UnloadSound`
kills the handle immediately, enqueues `FREE_SOUND` and waits (inline drain when no
thread; bounded 50 ms ack wait with the platform sleep hook when threaded) before
freeing the block. `PlaySound`/`StopSound`/`PauseSound`/`ResumeSound` update the
slot's volatile playing/paused flags before enqueueing so `IsSoundPlaying()` matches
raylib immediately (the first hardware run logged `playing=0` right after `PlaySound`
because only the async mixer updated the flag). Device start/stop is idempotent and
works before or after `InitWindow`.
**Evidence:** `test_audio` (registry, ring full/empty/ordering via raw push/pop,
inline lifecycle, zero-alloc wrap, stats), hardware `audio_sound_loading`: thread
mask 0x20000, port 7, 948 buffers in 10.154 s, mix avg 364 µs / max 1631 µs, 0
xruns/errors/reopens/stolen, `sounds_live=0 loaded=3`, mem 0/70192; `text_simple`
regression unchanged (60.08 fps).
**Action:** `src/core/v2d_audio.c/.h`, `src/core/v2d_mixer.c/.h`,
`src/platform/vita/v2d_vita_audio.c`, `include/v2d.h`; recipe
`vita-audioout-device-and-mixer-thread.md`.

### LL-043 — WAV storage and golden mixer tests

`Sound` stores the WAV's native S16 mono/stereo at the source sample rate (unlike
raylib, which converts to device f32 stereo at load); `Sound.stream.sampleRate/
sampleSize=16/channels` and `frameCount` report the stored data; the mixer resamples
(`rate * pitch / 48000`, linear interpolation), upmixes mono→stereo, applies
equal-power pan `cos/sin((pan+1)π/4)`, a 32-frame linear attack/release ramp, volume ×
master, and rounds/saturates to S16. dr_wav's `drwav_read_pcm_frames_s16` converts
u8→s16 as `(v-128)*256` (255 → 32512), and `drwav_init_memory` silently clamps a
truncated `data` chunk to the available frames — `LoadWaveFromMemory` pre-checks the
RIFF `data` size against the file length to reject truncated files. Host tests build
`Wave` views over stack arrays for exact golden vectors (attack ramp formula,
pan/volume endpoints, pitch 2.0/0.5 duration, 22050→48000 interpolation 18.375 →
18375, mono/stereo, clipping at ±32767/-32768, pause/resume at pos 40, whole/range
loop patterns, 33-sound voice steal, 64-slot limit, stale handle) and use
`-Wl,--wrap=malloc/calloc/realloc/free` to prove zero allocator calls around
`process_commands + render`. Hardware numbers are log/timing-verifiable; audible
quality is a manual listen checklist.
**Evidence:** `test_audio` 21/21 suite; `tools/gen_wav_fixtures.py` fixtures; hardware
`audio_sound_loading` stats above; `check_vpk`/`check_no_gl` green.
**Action:** `src/core/v2d_audio.c`, `src/core/v2d_drwav.c`, `third_party/dr_wav/`,
`tools/gen_wav_fixtures.py`, `tests/test_audio.c`; recipe
`audio-sound-registry-and-golden-mixer-tests.md`.

### LL-044 — Decoder determinism and measured decode speed (WAV/OGG/MP3/QOA)

dr_mp3 v0.7.5's SIMD `f32→s16` conversion rounds differently on x86 (SSE
`_mm_cvtps_epi32`, round-to-nearest-even) and ARM (NEON adds 0.5 before converting),
so the same MP3 produced a different FNV-1a PCM checksum on the Vita (`0x19823324`)
than on the host (`0x5BFBD541`) while the first samples and high bytes matched.
`-ffp-contract=off` on the dr_mp3 TU did not change it; the fix is defining
**`DR_MP3_NO_SIMD`** in `src/core/v2d_drmp3.c`, which selects the scalar
"away from zero" conversion on both platforms. New checksums (host + device match):
`tone48k_s16_mono.mp3` `0x2BD0E548`, `tone44k_s16_stereo.mp3` `0xEA5FDC7D`; WAV, OGG
and QOA checksums were identical on both platforms already.
Measured on PCH-1000 (model 0x10000), fw 3.70, arm 333 MHz, build
`v2d-ba4ff04-20261225T194704Z` (`audio_music_spike`, decode thread pinned USER_2):
1024-frame chunk decode avg/max µs and RTF (decode time / audio time) over 3 passes:
WAV 7/15 µs, RTF 0.0004; OGG (`stb_vorbis`) 606/1115 µs, RTF 0.0291; MP3 (`dr_mp3`
scalar) 944/2265 µs, RTF 0.0453; QOA 288/1271 µs, RTF 0.0138. Full 6 s of audio
decoded across the four formats in 254.7 ms, all checksums matched (`errors=0`),
seek-to-half + rewind succeeded, and the main loop stayed 60 fps with the mixer
thread and decode thread active (3 threads).
**Evidence:** `/tmp/ev_spike3.log` run: `audio_music_spike: tone… match=1`,
`decode thread done us=254720 errors=0`; host `test_music` (fixture checksums).
**Action:** `src/core/v2d_drmp3.c`, `tests/test_music.c`,
`examples/audio_music_spike`; recipe `audio-music-decoders-and-fixtures.md`.

### LL-045 — Music ring/epoch protocol, Music semantics and stream example

Streaming music uses a 64 KiB ring per stream (power-of-two frame capacity: 16384
stereo / 32768 mono) from the 4 MiB audio block, max 4 streams (≤256 KiB), and a
lock-free `epoch`/`epoch_ack` seek handshake: decode seeks, publishes
`write_pos = seek_pos`, increments `epoch`, waits for the mixer ack before writing;
the mixer switches epoch at buffer start (resets `read_pos`, resampler and
`frames_played`). Looping is performed by the decoder (`decoder.seek(0)` at EOF,
seamless ring); non-loop EOF stops the voice and zeroes time. `primed` gates
underrun counting until the first fill, so startup silence is not an underrun.
`SeekMusicStream` stores `frames_played` immediately (seen in the first stream run:
the log right after seek showed the old 0.463 s while the next 60-frame line showed
0.250 s; the synchronous store fixes that). `Music.looping` is synced in
`UpdateMusicStream`; there is no `SetMusicLooping` in raylib 6.2.
Measured (`audio_music_stream`, same device/build, 900 frames, 15.258 s): four
streams loaded (OGG/MP3/WAV/QOA; frames 24000/22050/24000/11025, rates
48000/44100/48000/22050, channels 1/2/1/1, size 16, length 0.5 s each); 1426 buffers;
mix_us avg/max 1220/1945 µs with up to 3 music voices; 0 xruns, 0 output errors, 0
stolen, 0 music underruns, 0 decode errors; memory 0/262272 (audio block) and
0/131802 (music heap) after unload; 58.98 fps overall (60 steady). Transitions
logged: play OGG → seek 0.25 → pause (playing=0, 0.242) → resume → vol/pan/pitch →
WAV + click SFX (voices=2) → stop WAV + QOA seek 0.25 → played 0.232 (5120/22050, QOA frame
quantization) → MP3 `looping=false` plays 0.5 s then `playing=0 played=0` →
OGG seek 0.49 wraps to 0.0 → restart non-loop MP3 ends `playing=0 played=0` → unload
all (`valid=0`, `music_live=0`, mem 0).
**Evidence:** `/tmp/ev_stream.log`; `test_music` host suite; recipe
`audio-stream-ring-and-decode-thread.md`.
**Action:** `src/core/v2d_audio.c`, `src/core/v2d_music.h`, `src/core/v2d_mixer.c`,
`src/platform/vita/v2d_vita_audio.c`, `examples/audio_music_stream`.

### LL-046 — Mixer per-buffer hoisting (measured ~27% cut in music mix time)

The first music spike showed mix_us avg 1393 µs (max 1642 µs) for a single music
voice per 512-frame buffer. The sample loop was calling `cosf`/`sinf` per sample per
voice, recomputing the double `step = rate*pitch/48000` per sample, and doing 64-bit
atomic loads/stores (`write_pos`, `eof`, `looping`, `frames_played`, `read_pos`)
per sample. Hoisting all of those to per-buffer pre/post loops (pan gains
`cos*vol`, `sin*vol`; `step`; music state snapshot; publish `frames_played` and
`read_pos` once after the buffer, `r->write_pos` fixed for the buffer, underrun
counted once per render buffer) reduced it to avg 1019 µs / max 1201 µs with the
same 0 xruns and 60 fps; golden host tests stayed bit-identical because the gain
formula order `((cos*vol)*fade)*master` was preserved. The remaining ~1 ms per
buffer with one continuous voice is the existing per-sample 32-voice loop + double
math/`lrintf` (S08 max was 1631 µs with two `Sound` voices), i.e. ~10% of the
10.67 ms audio period on the dedicated USER_1 core; acceptable for S09, with the
inner-loop restructure (per-voice outer loop) left as a possible S10 optimization.
**Evidence:** `/tmp/ev_spike.log` (before: 1393/1642 µs) vs `/tmp/ev_spike3.log`
(after: 1019/1201 µs), `ctest --preset host` 22/22 after the change.
**Action:** `src/core/v2d_mixer.c`; recipe `audio-stream-ring-and-decode-thread.md`.

### LL-047 — Thread pinning: pass the mask to `sceKernelCreateThread`, not a pre-start change (fw 3.70)

`sceKernelChangeThreadCpuAffinityMask(tid, mask)` on a **dormant** thread reports
success and `sceKernelGetThreadCpuAffinityMask(tid)` reads back the new mask before
start, but **`sceKernelStartThread` discards that change** and resets the thread to
the affinity passed to `sceKernelCreateThread` (whose 6th argument is
`cpuAffinityMask`; passing 0 gives the default/inherited mask, which reads back as
`0x00000`). A controlled probe in `audio_music_spike` (two 0.15 s threads) showed:
- create_mask=0, change→USER_2 before start: before=`0x40000`, after start=`0x00000`,
  running=`0x00000`, thread self read=`0x00000`; changing the *running* thread to
  USER_1 then reads back `0x20000` (change while running works; the change call
  returns the previous mask).
- create_mask=USER_2: before=`0x40000`, after start=`0x40000`, running=`0x40000`,
  thread self read=`0x40000`; change to USER_1 while running reads back `0x20000`.

Consequence: v2d's S08 mixer thread (created with mask 0, changed before start) was
never actually pinned; the first S09 spike showed the same for the decode thread.
Fixed by passing the mask in `sceKernelCreateThread` (`USER_1` `0x20000` mixer,
`USER_2` `0x40000` decode) and logging `mask` read back **after** `sceKernelStartThread`.
Re-measured: `AUDIO: mixer thread … create_mask=0x20000 mask=0x20000`,
`AUDIO: decode thread … create_mask=0x40000 mask=0x40000`,
`audio_music_spike: decode thread running self=0x4001013F self_mask=0x40000 main_read_mask=0x40000`.
With pinning truly applied, the spike's own decode thread ran 6 s of audio in 249 ms
(RTF unchanged) and the main loop stayed 60 fps.
**Evidence:** `/tmp/ev_spike4.log` (probe + unpinned), `/tmp/ev_spike5.log` (fixed);
`audio_music_stream`/`audio_soak` logs after the fix show the create-mask lines.
**Action:** `src/platform/vita/v2d_vita_audio.c`, `examples/audio_music_spike`;
recipes `audio-stream-ring-and-decode-thread.md` and
`vita-audioout-device-and-mixer-thread.md` (note added).

### LL-048 — 300 s music + SFX soak result (fw 3.70)

`audio_soak` (18000 frames, looped 48 kHz mono OGG + click SFX every 240 frames +
`UpdateMusicStream` every frame) ran on PCH-1000 (model 0x10000), fw 3.70, arm 333
MHz, build `v2d-ba4ff04-20261225T194704Z` + the create-mask pinning fix (thread
lines `create_mask=0x20000 mask=0x20000`, `create_mask=0x40000 mask=0x40000`):
`CloseWindow: frames=18000 elapsed=300.439 s avg=59.91 fps`; 28162 buffers rendered;
every one of the 31 periodic samples (600 frames / 10 s) logged `xruns=0 errors=0
reopens=0 stolen=0 music_live=1 underruns=0 decode_errors=0 mem=65664/65664
music_mem=20896/20896`, `voices=1`, `mix_us avg/max=1025/1264` (stable; avg within
0.5% across the run), and
`GetMusicTimePlayed` wrapped 0.0–0.5 s continuously; `fps=60` in each sample. Final:
`unloaded (valid music=0 click=0)`, `final … music_live=0 underruns=0 decode_errors=0
mem=0/65664 music_mem=0/20896`, `audio: … buffers=28162 mix_us avg/max=1025/1264
xruns=0 errors=0 reopens=0 stolen=0 mem=0/65664`, `music: live=0 underruns=0
decode_errors=0 mem=0/20896`, `AUDIO: Device closed successfully`, `shutdown:
complete`, exit 0, no core dump. Memory usage is flat (no allocation in the loop
path), confirming the 64 KiB ring + 4 MiB block design.
**Evidence:** `/tmp/ev_soak2.log` (31 samples, final pinned build; an earlier
`/tmp/ev_soak.log` run on the same audio code before pinning gave 300.460 s, 28163
buffers, 1029/1251 µs, same zero counters); recipe `audio-five-minute-soak.md`.
**Action:** `examples/audio_soak`; sprint notes S09-T5.

### LL-049 — raylib 6.2 2D helper surface: audit first, then implement

Auditing the draft S10 list against the raylib 6.2 tag header found two functions that do
not exist in 6.2 (`ColorReplace`, `ColorFromInt` — hex parsing is `GetColor`, colour
replacement is `ImageColorReplace`), a wrong signature assumption (`DrawRectangleRoundedLines`
takes 4 args in 6.2, no `thick`; `DrawRectangleRoundedLinesEx` has the thickness), and
several omitted helpers: `GetCollisionRec`, five `GetSplinePoint*`, `GetCameraMatrix2D`,
`GetColor`, `SetRandomSeed`/`GetRandomValue`/`LoadRandomSequence`/`UnloadRandomSequence`,
`MemAlloc/MemRealloc/MemFree`, codepoint/UTF-8/glyph queries, `GetTextBetween`,
`LoadTextLines`, `ImageDrawImage*`, `GenImage*`, `UpdateTexture/Rec`,
`LoadImageFromTexture`, `GenTextureMipmaps`, `GetPixelColor/SetPixelColor/GetPixelDataSize`,
`ExportImage/ToMemory`, window/monitor stubs and file/path helpers. After implementation:
raylib 619 functions, v2d 408 raylib functions (384 shared + 24 superset helpers), 235
deliberately absent (categorized by `tools/audit_raylib.py`). `tools/check_api_docs.py`
enforces that every public function in `include/raylib.h` + `include/v2d.h` appears in
`docs/api.md` (431 functions). Host tests grew from 22 to 25 (`test_collision`,
`test_helpers`, `test_image_ops`).
**Evidence:** `python3 tools/audit_raylib.py /tmp/raylib62.h`; `ctest --preset host` 25/25;
`python3 tools/check_api_docs.py` ok.
**Action:** `include/raylib.h`, `include/v2d.h`, `src/core/v2d_collision.c`,
`v2d_shapes_ext.c`, `v2d_color_ext.c`, `v2d_mem.c`, `v2d_text_helpers.c`,
`v2d_image_ops.c`, `v2d_image_draw.c`, `src/platform/vita/v2d_vita_stats.c`,
`v2d_vita_rt.c`, `v2d_vita_window.c`; recipe
`raylib-62-helper-surface-and-image-formats.md`.

### LL-050 — Image pixel formats, generators and PNG export

v2d stores loaded images as RGBA8 and uploads only RGBA8, but the 6.2 image ops were
specified for the 7 8-bit uncompressed formats (`GRAYSCALE`, `GRAY_ALPHA`, `R5G6B5`,
`R8G8B8`, `R5G5B5A1`, `R4G4B4A4`, `R8G8B8A8`). Implementing a single normalized
`GetPixelColor`/`SetPixelColor`/`GetPixelDataSize` table makes every op format-generic;
`ImageFormat` converts among those formats and warns for 16/32-bit or compressed targets
(left unchanged, matching the LoadTextureFromImage policy). `ImageFromChannel` returns
GRAYSCALE (6.2 behavior); `ImageColorGrayscale` calls `ImageFormat(GRAYSCALE)`.
`ImageMipmaps`/`GenTextureMipmaps` are documented no-ops because v2d builds the mip chain
at upload; `LoadImageFromTexture` reverses the POT swizzle via `v2d_tex_swizzle_index`
and un-premultiplies alpha; `UpdateTexture` rebuilds the upload chain and syncs the GPU
pool, `UpdateTextureRec` is a read-modify-write through those two. PNG export uses
`stb_image_write.h` v1.19 (pinned same stb commit `21866938…`, NOTICE/README updated),
memory callback for `ExportImageToMemory`; `ExportImage` takes the file extension rather
than the whole path (`GetFileExtension`) before delegating. Test evidence: pixel format
round-trips, crop/resize/flip/rotate/colour/alpha ops, generators, and a PNG export →
`LoadImageFromMemory` round-trip verifying pixel values.
**Evidence:** `test_image_ops` (host), `python3 tools/check_api_docs.py`.
**Action:** `third_party/stb/stb_image_write.h`, `src/core/v2d_image_ops.c`,
`v2d_image_draw.c`, `v2d_vita_texture.c`; recipe
`raylib-62-helper-surface-and-image-formats.md`.

### LL-051 — Text helper memory contract and rotated text drawing

Raylib 6.2 text helpers were pinned to the 6.2 source: non-Alloc helpers return static
1024-byte buffers (and `TextSplit` returns 128 static pointers into a static 1024-byte
buffer); `TextReplaceAlloc`/`TextReplaceBetweenAlloc`/`TextInsertAlloc` allocate with
`MemAlloc` (zero-initialised, like raylib's `RL_CALLOC`) and callers free with `MemFree`;
`GetTextBetween` also returns a static buffer. Implementing `MemAlloc/MemRealloc/MemFree`
in `raylib.h` keeps the ownership contract honest and allows unchanged examples using
`TextSplit`/`TextToPascal` etc. `DrawTextPro` rotates glyph quads through
`v2d_batch_add_quad_verts` using the existing `mask` program (no new shader) with the
same 6.2 transform (`translate(position) * rotate * translate(-origin)` around the text
origin); `DrawTextCodepoints`/`MeasureTextCodepoints` loop the codepoint array using the
same metrics as `DrawTextEx`/`MeasureTextEx`. `GetGlyphInfo` returns zeroed `image` (no
CPU glyph bitmap kept; D-032) and `GetGlyphAtlasRec` returns the page-0 rect (zero for
glyphs on later atlas pages).
**Evidence:** `test_helpers` (string/UTF-8/codepoint/glyph cases), `native_text_layout`
hardware log `measure text=52.0x32.0 codepoints=52.0x32.0 len=3` + rotated text and
codepoint draws at 60 fps; verbatim `raylib_text_words_alignment` at 60.3 fps.
**Action:** `src/core/v2d_text_helpers.c`, `src/core/v2d_text.c`, `src/core/v2d_mem.c`.

### LL-052 — CMake embedding: `V2D_SOURCE_DIR`, title ID and data directory

`add_subdirectory(v2d)` from a separate template project broke because v2d's CMake used
`${CMAKE_SOURCE_DIR}` (points at the embedding project) for include paths, generated
font, git rev and example asset paths. Fix: define `V2D_SOURCE_DIR` (cache path default
`${CMAKE_CURRENT_SOURCE_DIR}`) in the root `CMakeLists.txt` and replace all internal
`${CMAKE_SOURCE_DIR}` uses in `src/CMakeLists.txt`, `cmake/v2d_vita.cmake`, tests and
examples. Directory-scoped compile options (`-mcpu=cortex-a9 ...`) added inside v2d do
not propagate to targets defined in the parent template, so the template sets its own
Vita flags and link stubs; it also sets `V2D_BUILD_EXAMPLES=OFF`/`V2D_BUILD_TESTS=OFF`
before `add_subdirectory`. Title ID coupling: `v2d_user_dir()` and log paths use the
compile-time `V2D_TITLE_ID` (`ux0:data/<ID>`); the template's `GAME_TITLE_ID`
(`VDGA00001`, 4 letters + 5 digits; `V2DT00001` triggered `check_vpk.py`'s title-ID
warning) is passed both to `v2d_add_vpk(TITLEID ...)` and as a `V2D_TITLE_ID` compile
definition (`#ifndef`-guarded in `v2d_vita_internal.h`), so VPK title, writable data
dir and deploy log lookup agree (using the old hard-coded `VITD00001` made the deploy
script fail to fetch `ux0:/data/VDGA00001/log.txt`). Fresh-copy evidence:
`/tmp/v2dtpl2` built with `-DV2D_DIR=<v2d>` (exit 0), `check_vpk.py` 0 errors/0
warnings, hardware `my_game` 600 frames 60.07 fps clean shutdown.
**Evidence:** `/tmp/ev_template.log`; template build logs; `check_vpk.py`.
**Action:** `CMakeLists.txt`, `src/CMakeLists.txt`, `cmake/v2d_vita.cmake`,
`templates/v2d_game/*`, `src/platform/vita/v2d_vita_internal.h`; recipe
`vita-template-and-cmake-embedding.md`.

### LL-053 — Screenshot/readback on Vita: display-queue finish + VMD sync

The working readback sequence outside a frame is: `sceGxmDisplayQueueFinish()` (drains
pending flips; blocking up to ~2 frames), `sceKernelSyncVMDomain(front_uid, data, size)`
on the front display buffer (same sequence the shutdown probe already used), then copy
960×544 RGBA8 rows from the stride-1024 CDRAM display surface. Calling it inside
`BeginDrawing`/`EndDrawing` is rejected (returns error) because it blocks. `TakeScreenshot`
resolves relative names under `v2d_user_dir()` and writes PNG via `stb_image_write`;
`LoadImageFromScreen` returns the same readback as an RGBA8 `Image`. Hardware evidence:
`native_text_layout` readback `960x544 center=(0,128,255,255) bg=(18,20,30,255)`;
`SCREENSHOT: saved [ux0:data/VITD00001/screenshot.png] (960x544)`; the PNG fetched over
FTP decodes to matching `p(0,0)=(18,20,30,255)`, `p(480,272)=(0,128,255,255)`,
`p(700,400)=(18,20,30,255)`. Note for measurements: a user-enabled console FPS plugin
overlay is written into the display buffer at `(5..88,5..24)` (present in untouched
`hello_clear` too) and therefore appears in screenshots/readback; probe pixels outside
that region.
**Evidence:** `/tmp/ev_textlayout2.log`, fetched `screenshot.png`; `hello_clear` shutdown
probe comparison.
**Action:** `src/platform/vita/v2d_vita_gxm.c` (`v2d__gxm_read_screen_rgba`),
`v2d_vita_window.c` (`TakeScreenshot`/`LoadImageFromScreen`/`v2d_screenshot`),
`src/core/v2d_image_ops.c`; recipe `vita-screenshot-readback.md`.

### LL-054 — Verbatim raylib examples: raymath shadow header, resource paths, limits

Three findings from porting 12 raylib 6.2 examples unchanged:
1. **`"raymath.h"`** — raylib examples include `raymath.h` (for `Lerp`, `Vector2*`),
   which the VitaSDK ships with conflicting `Vector2`/`Vector3`/`Vector4`/`Matrix`
   definitions. Adding a tiny v2d `include/raymath.h` that just includes `raylib.h`
   shadows the SDK header (since `-I v2d/include` is searched before system paths) and
   keeps the example source verbatim.
2. **`resources/...` paths** — raylib examples load assets with relative paths. On the
   Vita `sceIo*` relative paths did not resolve to the VPK, so `resources/country.mp3`
   failed (`WARNING: MUSIC: [resources/country.mp3] failed to read file`) even though it
   was packed at `resources/country.mp3`. Fixed with a read→`app0:` / write→
   `ux0:data/<TITLE>` relative-path rule in `v2d_vita_file.c` (device paths pass
   verbatim); re-running `raylib_audio_music_stream` loaded `type=4 rate=44100 ch=2
   frames=22050 compressed=9214 bytes` and met its 30 fps target.
3. **Not every example can be verbatim** — `shapes_rounded_rectangle_drawing` includes
   `raygui.h` and uses `rlgl`/`GetShapesTexture`, impossible unchanged on the fixed
   pipeline; it was replaced with `shapes_logo_raylib` in the pinned set. No raylib
   binary resources are redistributed: `resources/...` assets are v2d fixtures /
   `tools/gen_example_assets.py` PNGs mapped via `APP_FILES`; source files keep the
   raylib zlib/libpng headers and sha256 hashes are recorded in the sprint notes.
   Hardware: `raylib_core_basic_window` 60.2 fps, `raylib_text_words_alignment` 60.3 fps,
   `raylib_audio_music_stream` 30 fps.
**Evidence:** `/tmp/ev_rl_music.log` (failure) vs `/tmp/ev_rl_music2.log` (success);
`/tmp/ev_rl_basic.log`, `/tmp/ev_rl_text.log`.
**Action:** `include/raymath.h`, `src/platform/vita/v2d_vita_file.c`,
`examples/raylib_*`, `tools/gen_example_assets.py`.

### LL-055 — Clock and pacing probe facts on the S11 test unit

`BENCH probe` on the PCH-1000 (fw 3.70): default clocks read `333/222/111/111`
(GPU/xbar 111 here; earlier boots logged `333/222/0/111` — record raw readback).
`scePowerSetArmClockFrequency(444)`, `scePowerSetBusClockFrequency(222)`,
`scePowerSetGpuClockFrequency(222)`, `scePowerSetGpuXbarClockFrequency(166)` all returned 0
and read back `444/222/222/166`; the benchmark sets them opt-in and the library itself
never changes clocks. Pacing probe (120-frame trivial frame): `vblank_interval=1` →
cpu_avg 16.682 ms, wall 16.683 ms (59.9 fps); `vblank_interval=0` → 0.888–1.444 ms
(691–1123 fps) in a short burst. However **sustained uncapped runs stalled** on this unit
around frames 1,020–1,140 in two long benchmark attempts (both 333 and 444 MHz; app
stopped logging, required VitaCompanion quit, no core dump). Benchmarks therefore run
capped at `SetTargetFPS(60)`/vblank 1 and use the CPU record time (`draw_avg_us`, timed
around the route draw calls inside `BeginDrawing..EndDrawing`) as the headroom metric;
sustained test/benchmark loops should not use `vblank_interval=0`.
**Evidence:** `/tmp/ev_bench_base_333.log`, `/tmp/ev_bench_base_444.log`,
`/tmp/ev_bench_final_333.log`, `/tmp/ev_bench_final_444.log` probe/pacing lines.
**Action:** `examples/bench_suite`, `docs/hardware.md`, recipe
`vita-benchmark-and-bottleneck-measurement.md`.

### LL-056 — Vertex record path: uncached ring + per-vertex conversion, and the 8,192-quad cap

S11 baseline showed the CPU record path dominated every heavy route: 5,000 rotating
sprites took 17.0 ms draw time @333 MHz (18.3 ms/frame, 54.6 fps capped), shapes (500
36-segment circles etc, ~84,800 vertices/frame) 60.8 ms, 20k sprites 68.2 ms; `blit`
routes took only 4–7 µs of draw time (GPU/display bound). The batcher writes 48 bytes per
quad to an uncached MAIN frame ring and packs each vertex (s16.4 x/y, f16 u/v,
premultiplied colour); at baseline the symbol had ~500 instructions/quad with per-vertex
camera/colour/UV branches. Optimisations implemented and measured:
- inlined vertex helpers in `v2d_vertex.h` (f16 fast path for 0/1, premultiply fast path
  for alpha 255/0), per-quad single colour premultiply, identity-camera separate fast path,
  `_Alignas(16)` local staging + 3 NEON 128-bit stores to the ring (ring alloc align 16);
- `v2d_draw_sprites` skips `sinf/cosf` when `rotation == 0`;
- `DrawCircleSector` incremental rotation (2 trig calls per circle instead of 2 per segment).
Result (draw_avg_us, baseline → after): 5k rot1 17,022 → 13,312 @333 (-22%) and 12,584 →
9,937 @444 (-21%); 5k rot0 14,756 → 9,932 (-33%); 10k 34,009 → 26,807 (-21%); 20k 68,232
→ 53,808 (-21%); shapes 60,821 → 36,519 (-40%); text 5,457 → 4,734 (-13%); capped 5k fps
54.6 → 59.9 @333, 59.9 @444 (9.9 ms draw headroom). The NEON store change alone gave no
measurable gain (compute/instruction count dominated); the fast-path restructuring and
trig removal are the wins. **Hang found:** a 20,000-quad frame split into a 16,000-quad
(96,000-index) run + 4,000-quad run hung the GPU/app at the 16k run; lowering
`V2D_BATCH_MAX_QUADS` from 16,000 to 8,192 (49,152 indices, 32,768 vertices, 98,304 B IB)
made 20k stable and tests use the macro, so all 26 host tests pass.
**Evidence:** `/tmp/ev_bench_base_333.log` vs `/tmp/ev_bench_final_333.log`,
`/tmp/ev_bench_base_444.log` vs `/tmp/ev_bench_final_444.log`; `src/core/v2d_batch.c`,
`v2d_vertex.h`, `v2d_sprites.c`, `v2d_shapes.c`, `v2d_batch.h`.
**Action:** those files + `docs/hardware.md`; recipes
`vita-benchmark-and-bottleneck-measurement.md`.

### LL-057 — Benchmark suite protocol and metrics without a GPU timer

`examples/bench_suite` builds two VPKs from one source (`BENCH_SET_CLOCKS=1` for opt-in
444 MHz, `0` for default 333 MHz), probes clocks/pacing, then runs nine 300-frame windows
(60 warm-up) with routes bunnymark 1k/5k/10k/20k (rot=1), bunnymark 5k rot=0, shapes
(900), text (20 lines), blit opaque and blit alpha (1024×1024 → 960×544). Each `BENCH`
line records route/count/rot/capped/clocks/frames, `cpu_avg_us` (`BeginDrawing`→
`EndDrawing`), `cpu_min/max_us`, `draw_avg_us` (clear + route draw calls, before
`EndDrawing`), wall avg ms/fps, `v2d_stats` deltas (draws, vertices, texture/program
switches), live textures/bytes, pool used/total and build id. Public GXM has no GPU
timer, so attribution is: CPU record ms (`draw_avg_us`) vs capped wall fps + counters;
full-screen blit routes have ~5 µs draw time but 59.9 fps capped, i.e. display/GPU bound;
CPU-heavy sprite/shape/text routes are record-bound (draw ≈ wall minus pacing when over
16.7 ms). Results at 444 MHz (after): 5k 59.9 fps capped (draw 9.9 ms), 10k 46.3 fps,
20k 23.0 fps, shapes 36.6 fps, text/blit 59.9 fps; at 333: 5k 59.9 fps (draw 13.3 ms),
10k 34.5 fps, shapes 27.1 fps. Every number is tied to device/fw/clocks/build in logs.
**Evidence:** `/tmp/ev_bench_final_333.log`, `/tmp/ev_bench_final_444.log`.
**Action:** `examples/bench_suite`, `docs/release-notes-v1.0.md`, `docs/hardware.md`.

### LL-058 — Release commit/tag and skill promotion mechanics

Release ordering that keeps evidence honest: bump `V2D_VERSION_STRING`/CMake version to
1.0.0 first, build host+Vita, run `scripts/check_release.sh` (host `ctest` 26/26 including
zero-alloc `test_frame_alloc`, `check_no_gl.sh`, `check_api_docs.py` 431 functions,
`check_vpk.py` 42 VPKs, `sceGxmFinish` only inside `v2d__gxm_shutdown`), run hardware
soaks on that build, write evidence into the sprint/release notes, commit the release
tree, rebuild so the build id shows the release commit, then create the annotated tag
`v1.0` (`git tag -a v1.0 -m "v2d 1.0.0"`). Skill promotion: `docs/skill/psvitadeveloper/`
was restructured into self-contained `SKILL.md` + six `references/*.md` (no repo-relative
links/`..`/TODO; frontmatter `name: psvitadeveloper` + description), installed with
`scripts/install_skill.sh` which validates frontmatter/links/references, copies to
`~/.kimi-code/skills/psvitadeveloper/` and `diff -r`s repo vs installed (empty). Load
confirmation: after installing, the session's skill catalog listed `psvitadeveloper`
(with a system note that the catalog changed) — promotion verified in-session.
**Evidence:** `bash scripts/check_release.sh` OK; `bash scripts/install_skill.sh` →
`install_skill: validation OK (6 references)` + `installed ... (repo and installed copies
match)`; skill catalog update.
**Action:** `scripts/check_release.sh`, `scripts/install_skill.sh`,
`docs/skill/psvitadeveloper/`, `docs/release-notes-v1.0.md`, `docs/skill/README.md`.

### LL-059 — 300 s release soaks: music+SFX and mixed sprite/text/resource churn

On the v1.0.0 build (PCH-1000 fw 3.70, build `v2d-8a1454d-20261225T212935Z`):
- `stress_soak` (new, 18,000 frames / 300 s): 1,500 animated sprites + 15 text lines + a
  128×128 texture, 128×128 render texture and 16 px font created at frame%600==100 and
  unloaded at frame%600==400 (exercising deferred texture/RT/font frees through fences).
  Logged 31 samples (every 600 frames), all at baseline: `tex_live=2 tex_bytes=1054036
  tex_peak=2189992 fonts=1 glyphs=197 pages=1 text_bytes=1048576 cdram=1054036/33554432
  main=0/8388608`, `sprites=1500`, 6 draws/frame, 10,008 vertices/frame, `fps=61`;
  `CloseWindow: frames=18000 elapsed=301.919 s avg=59.62 fps`, `shutdown: complete`, 0
  warnings/errors, final `tex_live=1` after unloading the base sprite texture. The first
  run exposed an example bug: `BeginTextureMode` called outside `BeginDrawing` produced
  per-frame warnings (`RT: BeginTextureMode outside BeginDrawing/EndDrawing ignored`,
  `ClearBackground: record failed`); moving the RT scene inside `BeginDrawing` fixed it —
  record render-target work inside the frame like any other scene.
- `audio_soak` (existing, 300 s, looped OGG + click SFX every 240 frames): 18,000 frames / 300.457 s, avg 59.91 fps, 31 samples all `xruns=0 errors=0 reopens=0 stolen=0 music_live=1 underruns=0 decode_errors=0 mem=65664/65664 music_mem=20896/20896`, `mix_us avg/max=1024/1317`, 28,163 buffers, clean close/shutdown, 0 warnings/errors.
Release gate: `scripts/check_release.sh` green (host 26/26, no-GL, API docs 431, 42 VPKs,
`sceGxmFinish` only in shutdown).
**Evidence:** `/tmp/ev_stress_soak.log`, `/tmp/ev_audio_soak_v1.log`; sprint 11 notes.
**Action:** `examples/stress_soak`, `scripts/check_release.sh`; recipe
`vita-release-and-skill-promotion.md`.

### LL-060 — Font atlas drawn through `DrawTexturePro` (A8 page → mask program)

raylib's `Font.texture` is an RGBA atlas, so game code can draw glyphs manually with
`DrawTexturePro(font.texture, rec, dst, …)`. v2d's glyph pages are A8 mask textures and
only `DrawText*` picked `V2D_PROG_MASK`; `DrawTexturePro` always used `V2D_PROG_RGBA`,
so manual text rendered wrong (Galaga's `Renderer::drawText1` does exactly this).
Fix: `v2d__font_is_page_handle(id)` scans live font entries' `page_handles`; `sprite_begin`
selects `V2D_PROG_MASK` for those handles. Colour packing is already shared (straight
tint premultiplied once in `v2d_batch_add_quad_verts`). The host `test_text` registers a
font through the fake page provider and asserts `DrawTexturePro(font.texture, glyph rec,
tint)` records one `V2D_PROG_MASK` run with the page handle and premultiplied tint, while
an RGBA texture stays `V2D_PROG_RGBA`. Sprite-only host tests pull `v2d_font.o` through
this query, so `GetFontDefault` is now a weak reference with an empty-font fallback
(`font_default_or_empty()`) — without it `test_sprites`/`test_blend` failed to link.
**Evidence:** host 26/26; Galaga title/gameplay captures show PressStart2P glyphs at
8 px base scaled 2× with correct colours/tints on hardware.
**Action:** `src/core/v2d_sprites.c`, `src/core/v2d_font.c/.h`, `tests/test_text.c`,
`docs/api.md`.

### LL-061 — Sound aliases share PCM; registry and heap-chunk limits

Galaga loads 17 sounds × (1 base + 4 aliases) = 85 sound instances; the S08 registry held
64, and copying PCM per alias would need ~12 MiB against a 4 MiB audio block. Rule:
`LoadSoundAlias` allocates a new slot (own playing/paused/volume/pitch/pan, own mixer
voice because the mixer keys voices by slot → real polyphony) that points at the same
PCM through a small `V2dAudioPcmGroup {used, pcm, refs}` table in the audio state; free
the PCM only when the last reference unloads (either unload order works). No dynamic
allocation for the refcount. Raise `V2D_AUDIO_MAX_SOUNDS` to 128 and the block
allocator's `V2D_AUDIO_MAX_CHUNKS` to 256: N distinct allocations need N+1 chunks in the
first-fit list, so 128 sounds fail at the 128th load with 128 chunks.
**Evidence:** `test_audio` alias block (independent voices mix 1414 = 2×707, per-alias
volume, both unload orders, stale handles, 128-slot limit, mem stays one PCM); hardware
log `AUDIO: 17 sounds + 6 tracks` and `sounds_live=0 loaded=85`; audio heap
`mem=0/3477888` with 44.1k PCM (3.32 MiB) and `0/3750704` with 48k PCM (3.58 MiB) of
the 4 MiB block.
**Action:** `src/core/v2d_audio.c/.h`, `include/raylib.h`, `tests/test_audio.c`,
`docs/api.md`.

### LL-062 — Music load-all pattern vs the stream cap

Games often load every track at init even though one plays at a time: Galaga loads 6
`Music` streams; v2d's 4-stream cap silently returned empty handles for streams 5–6
(`game_over`, `hiscore`). Raise `V2D_AUDIO_MAX_MUSIC` to 8 (rings 8 × 64 KiB = 512 KiB;
worst case 8 rings + 3.58 MiB 48k sounds = ~4.08 MiB > 4 MiB block — watch the budget
if both are maximised; Galaga loads 6 rings = 3.58 + 0.375 = 3.96 MiB < 4 MiB). Update
`test_music` to fill 8, assert the 9th fails, unload one and reuse. When budgeting,
count rings + sound PCM + chunk alignment, not just compressed sizes (compressed WAVs
are ~7 MB in malloc but that is not the audio block).
**Evidence:** `test_music` registry case; hardware log shows 6 `MUSIC: loaded type=1
rate=48000` lines and final `music: live=0 underruns=0 decode_errors=0
mem=0/4576676`, `amem=.../3750704` inside the 4 MiB block.
**Action:** `src/core/v2d_music.h`, `tests/test_music.c`, `docs/api.md`, `docs/design.md`.

### LL-063 — PlayOS-style shim on Vita: exit key, saves before InitWindow, no overwrite rename

- v2d's default exit key is `KEY_ESCAPE`, which the pad map assigns to **Start** — the
  same button Galaga uses to pause. A port with its own lifecycle/quit menu must call
  `SetExitKey(KEY_NULL)` after `InitWindow`, or Start quits the app. (Raylib-compatible
  behaviour, but a port with custom input handling has to remember it.)
- `ol::loadSaveData()` ran **before** `InitWindow`; the shim's saves path
  (`v2d_user_dir()` = `ux0:data/VLGA00001`) is a constant string, so the shim must
  create `ux0:data` and the title dir with `sceIoMkdir` itself; newlib `fopen`/`mkdir`/
  `access`/`unlink` work on `ux0:` paths (verified: `options`, `hiscore`, `continue`,
  `capture.png` all written/read).
- `sceIoRename` does **not** overwrite an existing target (returns error); an atomic
  write helper must `sceIoRemove(path)` before `sceIoRename(tmp, path)`. Without it the
  logs showed `WARNING: playos: rename ux0:data/VLGA00001/hiscore.tmp -> ... failed`
  and updates never replaced the file.
**Evidence:** hardware logs with/without the fix; `hiscore`/`continue`/`options` persisted
across runs; 0 playos warnings after the fix.
**Action:** Galaga port `platform/playos/playos_vita.c`, `Game.cpp` (`SetExitKey`).

### LL-064 — Render-target orientation and the legacy stretch trap

- v2d RT textures are **top-down** (row 0 is the top row; no sync flags); OpenGL/raylib
  render targets are bottom-up, so a raylib game's `DrawTexturePro(rt.texture, {0,0,w,-h})`
  flip makes the image **upside down** on v2d. Use the positive-height source rect on
  v2d. The first Galaga capture proved it (credits at top, title at bottom).
- PlayOS Galaga's `Util.hpp` widens the world to `SCREEN_WIDTH = 480` (paths convert
  224→480 internally), but `PortConfig.hpp` still has the PSP-era `GALAGA_STRETCH` gate:
  when the build defines `GALAGA_STRETCH=1`, `Renderer` multiplies every X by
  `480/224 = 2.14` on top of the 480-wide world → content ~1,024 px wide on the 480 px
  canvas/960 px display ("half the screen missing"). Keep `GALAGA_STRETCH=0`; the
  Makefile's `?= 1` default is a stale PSP leftover.
- Native 960×544: canvas 480×272 → integer 2× (min of screen ratios), `dst=0,0,960,544`,
  all textures point-filtered, screen-space overlays in 960×544 coords, shake snapped to
  whole physical pixels. Hardware captures were 960×544 with 0 mismatched 2×2 blocks
  outside the native HUD. Perf HUD using v2d's default 10 px font at 56 px size looks
  soft (linear-sampled mask); acceptable for a debug overlay.
**Evidence:** `/tmp/galaga_capture.png` (flipped), `/tmp/galaga_game.png` (flipped,
stretched), `/tmp/galaga_game2.png` (upright, full width; 2×2 mismatch 0 outside HUD);
log `screen=960x544 logical=480x272 scale=2 dst=960x544 offset=0,0`.
**Action:** Galaga `Game.cpp`, `CMakeLists.txt` (`GALAGA_STRETCH=0`).

### LL-065 — `GetFrameTime` must measure the wall interval between frames

`v2d`'s `EndDrawing` computed `dt = now - BeginDrawing start`. That excludes everything
between `EndDrawing` and the next `BeginDrawing` (game update, file polling, input,
audio update). Galaga's loop spent ~1.4 ms outside the measured window, so `GetFrameTime`
reported 15.2 ms while wall frames were 16.6 ms (60.2 fps) — the game's fixed 60 Hz
accumulator ran ~9% slow (game time 13.4 s over 18.2 s wall) and v2d logged 66 fps.
Fix: measure `EndDrawing`-to-`EndDrawing` wall time (`s_frame_prev_us` updated each
`EndDrawing`), matching raylib. After the fix the port logged `frame 60: 16.710 ms
(59.8 fps)`, `FRAME frames=300 fps=60.4 … t=5.0`, `DONE frames=2708 fps=60.0`; game
time tracks wall time. Two related costs measured on the port: a blocking screenshot
(`LoadImageFromScreen` + `ExportImage`) took ~1.6 s (one 300-frame window's `post`
average rose 1.4→6.8 ms), and polling a save-dir `capture.request` with `saveDir()` +
`access()` every frame cost ~1.4 ms/frame; caching the path and polling every 15 frames
cut `post` to 0.08 ms.
**Evidence:** `/tmp/galaga_45.log`, `/tmp/galaga_short.log` (before/after), `/tmp/galaga_48k.log`.
**Action:** `src/platform/vita/v2d_vita_window.c`, Galaga `Game.cpp` (`captureFileRequested`).

### LL-066 — Audio fidelity: 48 kHz MAIN port and 44.1 kHz assets

- `sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_MAIN, …, 44100, …)` fails with
  `0x80260008` (`INVALID_SAMPLE_FREQ`); the SDK header notes freq must be 48000 for
  MAIN. A temporary v2d output-rate option was removed; `V2D_AUDIO_SAMPLE_RATE` stays
  48000.
- v2d resamples other rates linearly: on Galaga's 44.1 kHz chiptune music, host
  comparison vs `scipy.signal.resample_poly(…,160,147)` measured **47.7 dB SNR**
  (sounds 43 dB); the PSP port played the same assets at native 44.1 kHz. Linear
  resampling was audible as roughness ("distorted"). Fix for the port: resample the 23
  WAVs offline once with `ffmpeg -af aresample=resampler=soxr:precision=28 -ar 48000`
  into `res/audio/format48k/` (23 files, PCM 7.47 MiB including music; sound PCM
  3.20 MiB) and load from there — v2d's mixer step is 1.0, bit-exact. Keep
  `format44k/` for the PSP build.
- Objective playback checks on device: `clip=0` in a 45 s autoplay (voices peak 9),
  `xruns=0`, `music underruns=0`, `decode_errors=0`, `mix_us avg/max=764/2034`,
  `amem=3477888/3477888` flat (44.1k) / `3750704` (48k), 60 fps. Audibility is still a
  manual listen item; with 48k assets the mixer no longer interpolates.
**Evidence:** `/tmp/galaga_45.log` (44.1k linear, clip=0/0 drops — resampling was the
audible cause), `/tmp/galaga_48k.log` (48k assets, port 48000, no warnings), host sims
`/tmp/audio_sim*`, `tests/test_audio` (golden resampling tests unchanged).
**Action:** Galaga `AudioPlayer.cpp` (format48k path), `res/audio/format48k/`, port
`CMakeLists.txt`; v2d `docs/api.md` (48 kHz requirement and resampling note).

### LL-067 — Audio crackle: pin the main thread off the audio cores; measure output cadence

Symptom: with all audio stats clean (`xruns=0`, `underruns=0`, `clipped=0`, mix
avg 0.6 ms/10.67 ms), Galaga still crackled continuously ("like old vinyl"). Instrumenting
the platform output path exposed it: the mixer thread measures the gap between
successive `sceAudioOutOutput` submission starts (nominal 10.67 ms at 512 frames/48 kHz).
The 30 s pre-fix run logged `calls=3042 late(>12ms)=34 max_gap_us=127883` — i.e. missed
buffer deadlines with up to 128 ms gaps. Cause: the main thread runs at priority `0xA0`
with affinity `0x70000` (all three user cores), the same effective priority as the audio
threads (`0x10000100` clamps/reads back as `0xA0`); during startup WAV decode, frame
work and the 1.6 s PNG screenshot the main thread landed on USER_1/USER_2 and preempted
the mixer/decode threads. Fix: pin the main thread to USER_0 in `InitWindow`
(`sceKernelChangeThreadCpuAffinityMask(tid, SCE_KERNEL_CPU_MASK_USER_0)`; return value
is the previous mask `0x70000`, not an error) — placement is now deliberate: main
USER_0, mixer USER_1, decode USER_2. Result: 30 s run `late=0 max_gap_us=10758`; 15 s
run with a blocking screenshot mid-run `late=0 max_gap_us=10748`; stats still
`xruns=0 underruns=0 clipped=0`. Lesson: `xrun` only counts mixer render time, not
thread-scheduling delays — publish an output-cadence gap counter in the audio platform
thread (and log thread priorities/affinity readbacks) whenever a port reports crackle.
**Evidence:** `/tmp/galaga_ev30.log` (34 late, 127883 µs), `/tmp/galaga_ev30b.log` and
`/tmp/galaga_finaltest.log` (0 late, ~10.75 ms max gap), `/tmp/galaga_soak300.log`.
**Action:** `src/platform/vita/v2d_vita_window.c` (main pin + log),
`src/platform/vita/v2d_vita_audio.c` (cadence counters + thread prio/mask log).

### LL-068 — Analog stick axes: `PeekBufferPositiveExt2` returns centered values on fw 3.70

Galaga moved with D-pad but not the left stick. A diagnostic build logged raw
`SceCtrl` data from three APIs and v2d's normalized axes at 1 Hz:
`ext2=1/128,128 p2=1/127,133 p1=1/127,133 btn=0x0 mode=2/0` — with sampling mode read
back as `ANALOG_WIDE` (2), `sceCtrlPeekBufferPositiveExt2` kept `lx/ly/rx/ry` at 128
(centered) while `sceCtrlPeekBufferPositive2` and `PeekBufferPositive` reported the
real values (rest drift 127,133). v2d had selected Ext2 for port 0 (buttons worked,
axes were dead). Fix in `v2d_vita_input.c`: keep Ext2 for port-0 buttons (preserves the
ext2 L/R mapping) and take only `lx/ly/rx/ry` from `SceCtrlData` returned by
`PeekBufferPositive2` (fallback `PeekBufferPositive`). Also verify the mode with
`sceCtrlGetSamplingMode` and fall back to `SCE_CTRL_MODE_ANALOG` if `ANALOG_WIDE` is not
active (`sceCtrlSetSamplingMode` returns the previous mode, not 0); log both API
readings and `axes_api=`. Note: stick deflection is not injectable by VitaCompanion —
a diagnostic build with raw+normalized logging is the way to verify it.
**Evidence:** `/tmp/galaga_inputdiag_fetch.log` (Ext2 128 while events), 
`/tmp/galaga_inputdiag3.log` / `/tmp/galaga_axesfix.log`
(`sticks ext2=128,128,128,128 positive2=128,133,129,127 (axes_api=1)`); v1.1.1 patch
`src/platform/vita/v2d_vita_input.c`; host tests unchanged 26/26.
**Action:** `src/platform/vita/v2d_vita_input.c`, `docs/design.md` D-050.


### LL-069 — Porting: one-frame ghost sprites from uninitialised positions and spawn+destroy dummies

Galaga showed random enemy ships for a single frame. Two port-side causes in the inherited
code: (1) `Vec2()` was an empty constructor (x/y uninitialised), and `Actor::move()` only
assigned `position_` inside the `advance` loop — the first challenging-stage ship is
spawned with `advance = 0`, so it was drawn once at garbage coordinates before its first
update; `moveToFormation` had already been fixed the same way (`position_ = path_.getPoint(0)`
before the loop) but `move` was missed. (2) Dummy `Enemy` objects spawned to model a dive
path are destroyed in the same update, but `Stage::update` inserted every `entitiesAdd_`
entry without checking `isDestroyed()`, drawing a one-frame duplicate. Fixes: value-init
`Vec2` to 0, set `position_ = path_.getPoint(pathT_)` at the start of `Actor::move`, and
skip destroyed entities when flushing `entitiesAdd_`. Also for handheld autofire: map the
right shoulder R1 (and R2 when present) to full `triggerPressure` in the port's input
poll. **Evidence:** port rebuild `v2d-54ff06b-20261225T230234Z`, 60 fps log, 0 warnings.
**Action:** Galaga port `Vec2.hpp`, `Actor.cpp`, `Stage.cpp`, `Game.cpp`.

### LL-070 — Interpolated entities must reset on teleports (ghost sprites while many enemies dive)

Galaga drew a one-frame "ghost" enemy at a wrong position whenever many enemies were
flying/diving. Cause: positions are interpolated for rendering (`snapshotPosition` before
each fixed update, `drawInterpolated` between previous/current when `renderAlpha` is
0..1). `Actor::startDiving`'s finish path teleported with a raw
`position_.y = -100.0f` (and `Fighter::allowPlaying` set y directly), and followers
(`Actor::follow`) copy their leader's position; a raw teleport plus interpolation draws
the sprite part-way between the old bottom position and the new top respawn. Fixes:
use `setPosition()` for teleports (resets `prevPosition_`/`hasPrevPosition_`), and in
`drawInterpolated` skip interpolation when the per-step displacement exceeds 64 px
(covers followers/morphs). Same rule applies to any entity with render interpolation:
never assign `position_` directly when the change is a teleport.
**Evidence:** port rebuild `v2d-6f4acf0-20261225T232837Z`, 60 fps log, 0 warnings.
**Action:** Galaga port `Actor.cpp`, `Fighter.cpp`, `Entity.hpp`.

### LL-071 — Re-triggering a playing sound cut the waveform (crackle) — release-tail voices

Galaga still crackled with clean latency/cadence/underrun counters. The cause was
`v2d__mixer_start_voice`: when a sound slot was re-triggered while still playing (Galaga
dual-ship + R1 autofire: 2 bullets per shot → 2 `FIGHTER_SHOT` sounds at ~11/s, 4
aliases cycling every ~0.37 s against 0.47 s sounds; long `ENEMY_DIVING` also overlaps),
the mixer `memset` the active voice and restarted at frame 0 with an attack ramp — an
abrupt cut of the old waveform = click/pop at the retrigger rate. Fix: move the active
voice to a free voice slot as a short release tail (`slot=-1`, `owner_playing=NULL`,
`fade=RELEASE`, preserving its fade phase), then start the new voice as before. The tail
fades out over 32 frames while the new voice ramps in, so a constant 1000-amplitude tone
restarted at steady state yields 707 → ~707 (tail 31/32 + attack 1/32) instead of jumping
to 22. Tails hold a raw PCM pointer, so `kill_slot` clears them on sound unload (after
the mixer ack). `test_audio` adds a restart-continuity check (700..714 after re-trigger);
all 26 host tests pass. The port's FRAME log now also carries audio telemetry
(`clip/vpeak/mix/xruns/under/decerr`) every 5 s so any remaining clipping is visible.
**Evidence:** /tmp/galaga_clickfix.log (FRAME lines clip=0 vpeak=0 xruns=0 under=0),
host 26/26; `tests/test_audio.c` restart-continuity block.
**Action:** `src/core/v2d_mixer.c`, `tests/test_audio.c`, Galaga `Game.cpp` telemetry.

### LL-072 — v2d audio output must double-buffer `sceAudioOutOutput` grains (continuous noise/crackle with clean counters)

Both the Galaga port and METracker sounded noisy/glitchy on high frequencies while every
v2d audio counter looked clean (0 xruns, 0 underruns, 0 clipped, cadence `late=0`,
`max_gap_us≈10.7 ms`, host stream pass-through exact to ±1 LSB). The cause was the mixer
thread reusing one static output buffer `s_mix_buf[512*2]`: on Vita `sceAudioOutOutput`
returns while the submitted grain is still being played (the first call returns
immediately; later calls block only until the *previous* grain finishes), so the next
`v2d__audio_render` overwrote the grain the hardware was reading. Mixing ~1 ms after
submit leaves ~9.7 ms of every 10.67 ms grain corrupted; the corrupt samples are
in-band, so xrun/underrun/clipped counters stay zero and the signal sounds like harsh
high-frequency hiss/crackle (worse for bright content). Fix: two 64-byte-aligned static
grains, render into `s_mix_buf[buf_idx]`, submit it, toggle `buf_idx` (the submit then
waits for the buffer from the previous iteration); reset index 0 after a port reopen.
The same single-buffer pattern is a known Vita pitfall (SDL's Vita backend and
VitaKotor2's `AUDIO_DOUBLE_BUFFER` use two buffers for this reason).
**Evidence:** host `test_audio` stream pass-through / 26/26 green; device METracker log
`under=0 vclip=0 xr=0 mixmax=1243` before and after (counters cannot detect the race);
Galaga + METracker both affected; fix in `src/platform/vita/v2d_vita_audio.c` deployed
to both ports (user listen test: "much better!!! perfect" — METracker and Galaga).
**Action:** `src/platform/vita/v2d_vita_audio.c`, recipe
`vita-audioout-device-and-mixer-thread.md`, skill audio notes.


### LL-073 — Newlib POSIX file APIs work on `app0:` and `ux0:` for a game file browser

METracker's file browser uses `opendir`/`readdir`/`closedir`, `stat`, `access` and
`open`/`read`/`close`, and `jar_mod_load_file` uses `fopen(path, "rb")` with paths like
`app0:/resources/mods/demo.mod` and `ux0:data/VMTR00001/mods/...`. All worked unchanged
on hardware: boot log `root bundled app0:/resources/mods: 3 entries`, `root saves
ux0:data/VMTR00001/mods: 1 entries`; bundled `demo.mod`, `axelf.mod`,
`the_cure_for_sanity.mod` listed and loaded from `app0:`; a module copied over FTP to
`ux0:data/VMTR00001/mods/` appeared in the Saves listing. No `sceIo*` shim was needed
(v2d's relative-path policy keeps absolute device paths verbatim). Note the Saves mods
directory must exist (`sceIoMkdir` in the PlayOS shim) and `install`/promote leaves
`app0:/resources/mods/...` readable at runtime. **Evidence:** METracker port logs
(build v2d-ccdfdb0, PCH-1000 fw 3.70); full 960×544 File captures `cap_file_bundled.png`
(3 rows) and `cap_file_saves.png` (1 row). **Action:** `metracker-vita` PlayOS shim,
recipe `vita-audio-stream-tracker-port.md`.

### LL-074 — Blocking `TakeScreenshot` (~1.6 s) starves audio streams in capture builds

`TakeScreenshot` waits for the display queue + VMD sync; on the test unit it blocks the
main thread for ~1.6 s. With an AudioStream ring of 4096 frames (~85 ms) fed from the
main loop, the buffer drains and the stream underruns for the rest of the stall
(METracker capture tour logs showed `under=155` after one frame-90 capture, `under=317`
after two, etc., and `window 14 fps`). Normal play is unaffected (`under=0`, `vclip=0`,
`xr=0`, 60 fps). Keep screenshot capture behind debug build switches, expect underrun
counters during capture runs, and do not treat those underruns as playback defects.
**Evidence:** METracker tour logs `perf ... under=311/476/...` around each capture vs
normal 20 s run `under=0`; frame-time log `window 14 fps` after capture. **Action:**
METracker `METRACKER_CAPTURE_TOUR` build option, recipe
`vita-audio-stream-tracker-port.md`.


### LL-075 — Retain per-glyph bitmap copies so Font.glyphs[i].image works (raylib image text / font data)

v2d's font build rasterized glyphs into A8 atlas pages and freed the CPU pages after upload,
leaving public `GlyphInfo.image` zeroed (D-032). raylib's `ImageTextEx`/`ImageDrawText*` render
from `font.glyphs[i].image` (GRAY_ALPHA after `LoadFontEx`: white gray channel + coverage
alpha), and `LoadFontData` returns GRAYSCALE glyph images. Fix: keep a compact per-glyph
A8 copy in `V2dFontData` (tens of KiB for the default subset), build the public entry's
`GlyphInfo.image` as GRAY_ALPHA (2 bytes/pixel `{255, coverage}`) owned by the font and
freed by `UnloadFont`/shutdown; spaces keep no bitmap (smaller than raylib's zeroed space
image); `ImageTextEx` renders at `baseSize` using `ImageDrawImagePro` (which multiplies
GRAY_ALPHA by tint correctly) and scales the resulting picture (`ImageResizeNN` for the
default font, `ImageResize` otherwise). `LoadFontFromImage` (XNA grid scan by key colour)
converts the keyed-out picture to an A8 alpha page (white glyphs expected; coloured glyph
pixels flattened, offsets/advance 0, `baseSize = rec[0].height`). **Evidence:** host
`test_2d_gaps` (glyph image format/pixels, ImageText/ImageDrawTextPro/XNA font) and
hardware `v2d_2d_gaps` `image_text`, `image_text_ex`, `image_draw_text`, `font_from_image`
PASS (PCH-1000 fw 3.70). **Action:** `v2d_font.c/.h`, `v2d_font_image.c`, `v2d_font_ext.c`.

### LL-076 — raylib font-data quirks: GenImageFontAtlas is GRAY_ALPHA + 3×3 white corner; GenImageText is raw bytes

Two raylib 6.5-dev behaviours that are easy to get wrong: `GenImageFontAtlas` converts the
packed GRAYSCALE mask atlas to `PIXELFORMAT_UNCOMPRESSED_GRAY_ALPHA` (white gray + coverage
alpha) and writes a 3×3 white block in the bottom-right corner (designed to feed
`SetShapesTexture`); `LoadFontData` defaults to 95 codepoints from 32, keeps only codepoints
present in the TTF, uses `FONT_BITMAP` threshold 80 and `FONT_SDF` via
`stbtt_GetCodepointSDF` (padding 4, on-edge 128, pixel-dist-scale 64). `GenImageText` does
*not* render text — it copies the text bytes into a GRAYSCALE image. v2d adds
`stb_rect_pack.h` v1.02 for `packMethod 1` (skyline) and matches `packMethod 0` row packing;
`recs` are caller-freed and `UnloadImage` frees the atlas. `ExportFontAsCode` writes the
`FontAsCode exporter v1.0` header with the uncompressed GRAYSCALE branch (`CompressData`
absent in v2d); generated code is a data-exchange artifact, not a v2d DrawText round-trip.
**Evidence:** host `test_2d_gaps` atlas pixels/recs/3×3 corner/export markers; hardware
`font_data`, `font_atlas0`, `font_atlas1`, `gen_image_text`, `export_font_code` PASS.
**Action:** `v2d_font_ext.c`, `v2d_stbrp.c`, `third_party/stb/stb_rect_pack.h`.

### LL-077 — GXM cubemaps: POT square, 2 KiB face alignment; OpenSK-Vita reference

v2d `LoadTextureCubemap` detects raylib layouts (vertical/horizontal line, 3×4 / 4×3 cross,
2:1 panorama — note raylib 6.5-dev's auto-detect panorama branch is unreachable; v2d checks
`width == height*2` inside the width>height case), extracts faces +X,-X,+Y,-Y,+Z,-Z and uploads
with `sceGxmTextureInitCube`. GXM constraints confirmed against OpenSK-Vita's texture loader
(reference only): faces must be square POT, and for faces ≥16 px each face's data must start at
a 2 KiB-aligned offset (OpenSK's `cube_faces` repacks faces for this reason — packed faces
sampled the wrong face); v2d builds each face swizzled RGBA8 (1 mip) and pads the face stride
to 2048 bytes; `sceGxmTextureValidate` checks the descriptor. Cube handles live in the normal
texture registry/pool (fence-deferred free); `DrawTexture*` warns and ignores cube handles
(sampling needs shaders, absent) and `LoadImageFromTexture` rejects them. **Evidence:**
hardware `texture_cubemap` + `cubemap_unload` PASS (16×16 strip, 12,288 bytes pool, upload +
unload), host layout/face tests. **Action:** `v2d_cubemap.c`, `v2d_gfx_texture.c`,
`v2d_vita_texture.c`.

### LL-078 — Image filter/export limits and the console FPS overlay probe region

`ImageKernelConvolution`/`ImageBlurGaussian`/`ImageDither` mirror raylib 6.5-dev semantics
(square-kernel check and edge repeat; premultiply + 3 box passes with overlapping-window
behaviour and blurSize clamped to the smaller dimension to avoid raylib's out-of-bounds read;
Floyd–Steinberg into R5G6B5/R5G5B5A1/R4G4B4A4 with 7/3/5/1-16 distribution). Unsupported dither
bpp combinations leave the image unchanged (raylib sets format 0 then still writes data — v2d
does not). `LoadImageRaw` supports the 7 8-bit formats only; `LoadImageAnim*` flattens GIF frames
via `stbi_load_gif_from_memory` (non-GIF → 1 frame); `ExportImageAsCode`/`ExportWaveAsCode`/
`ExportFontAsCode` write raylib-style header text via `SaveFileText` (uncompressed branches).
Hardware verification example note: the test console's user FPS plugin overlay covers
`(5..88, 5..24)`; pixel probes/readback must avoid that region (LL-053) or the probe reads the
plugin's glyphs instead of the scene. **Evidence:** host `test_2d_gaps` filter/dither/export
tests; hardware `image_blur`, `image_kernel`, `image_dither`, `export_image_code`,
`readback_size`, `probe_shapes_checker`, `probe_bg` PASS after moving probes out of the overlay.
**Action:** `v2d_image_ext.c`, `examples/raylib_2d_gaps`.

### LL-079 — Audio processors without locks: command ring + static caps + ack

Stream and mixed processors are published from the main thread through the existing SPSC audio
command ring (`V2dAudioCmd` extended with a `uintptr_t ptr` field so callback pointers work on
both 32-bit Vita and the 64-bit host). The mixer thread owns `procs[source][8]` and
`mixed_procs[8]` arrays in static BSS (`V2D_MIX_MAX_PROCESSORS` 8 per source, 8 mixed; attach
fails with a warning when full, duplicate attach allowed, detach removes all matching entries
in order). `Attach/Detach*` queue the command, increment `ctrl_pending`, and wait on
`ctrl_ack` (1 ms sleeps, 50 ms bound) so a detach guarantees the callback cannot run after it
returns. Source ids are derived from the tagged handle: sounds 0..127, music 128..135,
streams 136..139; `AttachAudioStreamProcessor` accepts `AudioStream`, `Music.stream` and
`Sound.stream` handles. **Pitfall:** processor chains are indexed by source slot, so they must
be cleared when that slot is freed (`v2d__mixer_clear_processor_source` on sound/music/stream
free) or a reused slot inherits stale callbacks. When no processors are present and all active
music/stream voices are S16, the direct int16 mixer path stays bit-identical; otherwise
`mixer_ext_chunk` renders each voice into a static float32 stereo buffer (max 512 frames),
runs its processor chain, accumulates with pan/volume/master, runs mixed processors on the
final mix and clamps to S16. **Evidence:** host `test_audio` order/gain/detach/mixed/music.stream/
slot-reuse/zero-alloc tests; hardware `audio_gaps` stream/mixed/music processor PASS.
**Action:** `v2d_mixer.c`, `v2d_audio.c`.

### LL-080 — Raylib `SetAudioStreamCallback` fills native stream format on the mixer thread

`SetAudioStreamCallback(stream, cb)` affects AudioStream slots only; the command handler stores
the pointer and toggles `has_callback`. On each `v2d__audio_render` call (mixer thread, after
command processing, before mixer rendering) the core fills the stream ring in chunks of at
most 512 frames using the stream's native format/channels (U8/S16/F32) and the requested
length `ceil(frames * rate * pitch / 48000)` capped by free space. Callbacks run on the audio
mixer thread and must not allocate, lock, block or log. Setting `cb == NULL` resumes push-ring
playback (`IsAudioStreamProcessed`/`UpdateAudioStream` work again); `UpdateAudioStream` is a
no-op while a callback is set. Enabling a callback while the stream is STOPPED resets
write/read/frames_played/primed; switching callbacks while PLAYING keeps the ring and voice
position (no re-attack). **Evidence:** host `test_audio` 32-bit float mono sine callback
(expected sample within 4), 8-bit/16-bit callbacks, NULL toggle, playing-switch no-reset;
hardware `callback_ran`/`callback_detached` PASS with the 440 Hz tone audible (manual listen
checklist). **Action:** `v2d_audio.c` (`stream_fill_callbacks`), `v2d_music.h` `format`.

### LL-081 — Interpolation lookahead counted false stream underruns at ring boundaries

Both mixer paths (direct fast and extended float) counted an underrun when the interpolation
lookahead `idx + 1` was not yet written, even when the current frame `idx` existed and the
ring was about to be refilled next render. A callback stream filled with exactly `frames`
samples per render hits that boundary at the last sample of every buffer, and a push stream
with exactly one buffer's data does the same — the hardware example reported
`stream_underruns=289` while the audio was clean (one per render per playing stream). Fix:
count an underrun only when the current frame is missing (`idx >= write_pos`); linear
interpolation holds the last available sample when `idx+1` is absent. **Evidence:** host
`test_audio` callback block asserts `stream_underruns == 0` over two 64-frame renders and
genuine starvation tests still count; hardware rerun `stats_zero_underruns` PASS with
`stream_underruns=0`. **Action:** `v2d_mixer.c`.

### LL-082 — `UpdateSound` must stop the voice before overwriting shared PCM

`UpdateSound(sound, data, frameCount)` clamps `frameCount` to the sound's frame count (warn),
sets playing/paused false on the slot, queues `CMD_SOUND_STOP_SYNC` to kill the mixer voice
immediately and waits for the bounded mixer ack (`ctrl_ack`), then copies S16 frames into the
sound's shared PCM group pointer. Aliases see the update because they share the same group
PCM; format and frame count stay unchanged; invalid handles and NULL data are ignored. The
stop/ack ordering prevents the mixer thread from reading torn PCM during the copy. With no
callbacks/processors the mixer fast path still handles the updated data exactly.
`SetAudioPoolSize(bytes)` logs once and is a no-op: the 4 MiB audio block is fixed at init,
matching raylib 6.5-dev's documented no-op off PSP. **Evidence:** host `test_audio`
UpdateSound stops/clamps/alias tests and stats-unchanged pool test; hardware `update_sound`
PASS. **Action:** `v2d_audio.c` (`UpdateSound`, `SetAudioPoolSize`,
`v2d__mixer_stop_slot_immediate`).

### LL-083 — Wave conversion follows the raylib PSP reference rounding; S16-only sound load

`Wave` layouts are 8u/16s/32f for the S15 utilities; `WaveFormat` uses the raylib 6.5-dev
PSP-host algorithm (linear interpolation, `outFrames = ceil(frameCount * newRate / oldRate)`,
8-bit `v*127+128`, 16-bit `v*32767`, float clamped, stereo→mono keeps the left channel,
mono→stereo duplicates). Consequence: 16-bit conversions truncate (`/32768` in, `*32767` out),
so a 16→16 `WaveFormat` is not bit-identical (1000 → 999); tests must compare normalized
values or account for truncation. `ExportWave` writes `.wav` with PCM 8/16 or IEEE float 32
(`fmt` tag 3) and `.raw` via `SaveFileData`; `ExportWaveAsCode` writes `WaveAsCode exporter
v1.1` text via `SaveFileText`. `LoadSoundFromWave`/`IsWaveValid` remain S16-only (documented);
`LoadWaveSamples` returns `(u-128)/128`, `s/32768`, f32 raw. **Evidence:** host wave golden
tests (copy/crop bounds, 8→16 rate/channel conversion, float 48k↔24k/96k, WAV parse-back,
float WAV header, raw, code text) and hardware export PASS. **Action:** `v2d_audio_wave.c`.


### LL-084 — Virtual working directory over PS Vita device paths

PS Vita SCE I/O has no process current directory (`chdir`), so `ChangeDirectory` is a
virtual cwd stored in `v2d_path.c` (core, main-thread only). Keeping it in the core path
resolver rather than the platform file layer let host tests exercise resolution:
- Default (never set): legacy policy stays byte-identical — relative reads →
  `app0:<path>`, relative writes → `ux0:data/<TITLE>/<path>` (leading `./` stripped),
  explicit device/absolute paths verbatim.
- `GetWorkingDirectory()` returns the stored cwd or `"app0:/"`; `GetApplicationDirectory()`
  returns `"app0:/"`.
- `ChangeDirectory(path)` resolves a relative path against the current/default cwd,
  requires `DirectoryExists` on the resolved target, strips trailing separators (keeping
  `device:/` roots), stores up to 1023 bytes and returns 0; failure leaves the previous
  cwd. Once set, **all** relative file paths (read and write) join the cwd and pass
  verbatim, so a cwd on `ux0:` makes relative writes work there and a cwd on `app0:`
  makes relative writes fail; explicit device paths are never rewritten.
The platform file layer replaced its private `resolve_read/write_path` with
`v2d_path_resolve_read/write`; `v2d_path.c` uses a weak `v2d_user_dir()` with fallback
`"ux0:data/V2D"` so host tests link without the platform layer. **Evidence:** host
`test_core_gaps` cwd/resolution tests and `test_path` resolution helpers; hardware
`cd_valid`, `cd_working_dir`, `cd_relative_save/exists/load/text/text_read`,
`cd_missing_fails`, `cd_unchanged` PASS. **Action:** `v2d_path.c`, `v2d_vita_file.c`.

### LL-085 — Directory scanning and modtime with Vita newlib POSIX calls

Newlib on VitaSDK provides `opendir`/`readdir`/`closedir` (`<dirent.h>`, `d_name`) that
work on both `app0:` and `ux0:` device paths (extends LL-073), so directory APIs live in
portable core code (`v2d_file_utils.c`) and are host-tested against real temp directories
with test-local stdio file implementations. Pin raylib 6.5-dev semantics exactly:
entries classified with `IsPathFile` (file) vs directory; skip `.`/`..`; filters `*.*`
(files+dirs), `FILES*` (files only), `DIRS*` (dirs only), custom `.ext;...` (files
matching `IsFileExtension`); `NULL`/empty filter includes all files but does not list
directories while still recursing into them when `scanSubdirs`; count and list use the
same traversal and two-pass allocation (`MemAlloc` count array, exact-length strings),
`MemFree` in `UnloadDirectoryFiles` (safe on `{0,NULL}`); output paths use the caller's
`basePath` prefix (normalized single separator), while scanning uses resolved device
paths; missing directory warns and returns 0/`{0,NULL}`. Caps: path 1024 bytes
(`V2D_PATH_MAX`), recursion depth 16; overlong entries are skipped with a warning.
Modification time: `sceIoGetstat` returns `SceIoStat.st_mtime` as an `SceDateTime`
(`year/month/day/hour/minute/second`); `v2d_datetime_to_unix` converts it with the
civil-date algorithm (UTC assumption) and `GetFileModTime` returns 0 on failure. **Evidence:**
host `test_core_gaps` temp-dir counts/lists for every filter/recursion and datetime golden
tests; hardware `dir_count_app0`, `dir_list_app0`, `dir_count_ux0`, `dir_count_files/dirs/ext`,
`dir_list_recursive`, `dir_list_dirs`, `dir_missing`, `dir_missing_list`, `modtime_value`,
`modtime_missing` PASS. **Action:** `v2d_file_utils.c`, `v2d_vita_file.c`, `v2d_time.c`.

### LL-086 — Raw DEFLATE helpers: heap `sdefl`, bounded `sinfl`, no checksum

Vendored `sdefl.h`/`sinfl.h` (dual MIT/public domain, from raylib external, pinned in
`third_party/NOTICE`) supply raw RFC 1951 DEFLATE matching raylib. `CompressData` uses
`sdeflate` quality 8 and `sdefl_bound`; `struct sdefl` is about 1 MB so it is heap
allocated with `MemAlloc` rather than put on the stack (especially on the Vita stack).
`DecompressData` retries `sinflate` with a growing zeroed buffer (64 KiB or
`compDataSize*4` up to raylib's 64 MiB `MAX_DECOMPRESSION_SIZE`), copies the exact result
with `MemAlloc`, and wipes/frees the temporary buffer; invalid args or allocation/cap
failure return NULL. Important limit: raw DEFLATE has no checksum and `sinflate` reports
malformed streams by stopping and returning the bytes produced so far (often 0), so
`DecompressData` can return a partial/empty buffer for corrupt input instead of NULL —
do not treat it as an integrity check. `CompressData` rejects NULL/empty input. **Evidence:**
host `test_core_gaps` 4096-byte roundtrip, bad-input behavior, RFC/hash vectors; hardware
`deflate_roundtrip` PASS. **Action:** `v2d_data_utils.c`, `third_party/sdefl/`.

### LL-087 — Raylib hash word layout, Base64 sizes and exporter naming

Hash outputs follow raylib's static word arrays exactly: `ComputeMD5` returns four
32-bit state words (little-endian MD5 words; on a little-endian host/Vita their memory
bytes equal the standard digest), while `ComputeSHA1`/`ComputeSHA256` return the state
words as big-endian-value integers (memory bytes on little-endian are byte-swapped
relative to the standard hex digest). Tests must compare word values, not raw digest
bytes, and remember the static arrays are overwritten by the next call; NULL input with
positive size returns zeroed words. CRC32 is the reflected IEEE polynomial (`0xCBF43926`
for "123456789"). Base64 follows raylib quirks: `EncodeDataBase64`'s `outputSize` includes
the trailing NUL (`"Man"` → `"TWFu"`, size 5), empty input returns `""` size 1;
`DecodeDataBase64` allocates `3*(len/4)` bytes, maps unknown characters to 0 via its
table, and reports `3*(len/4) - padding` as `outputSize` (the buffer may hold one extra
decoded byte beyond that size). Code-export names come from `GetFileNameWithoutExt`
sanitized (uppercase, `. - ? ! +` → `_`), and raylib appends `_DATA_SIZE`/`_DATA`, so a
file named `test-data.h` yields `TEST_DATA_DATA_SIZE`/`TEST_DATA_DATA`; `ExportDataAsCode`
rejects empty data (avoids raylib's `data[-1]` read). **Evidence:** host `test_core_gaps`
hash vectors (empty/`abc`/64-byte block), Base64 RFC/roundtrip, DataAsCode golden text;
hardware `crc32`, `md5`, `sha1`, `sha256`, `base64`, `export_data_code`,
`export_data_code_readback` PASS. **Action:** `v2d_data_utils.c`.

### LL-088 — File I/O callback hooks must bypass the other built-in hook

`SetLoadFileDataCallback`/`SetSaveFileDataCallback`/`SetLoadFileTextCallback`/
`SetSaveFileTextCallback` store main-thread function pointers; when `fileName != NULL` they
are consulted before built-in I/O and `NULL` clears them (raylib order; callbacks bypass
`app0:`/`ux0:` resolution and the virtual cwd). A subtlety found while splitting the
platform file: built-in `LoadFileText` previously called public `LoadFileData` and
`SaveFileText` called public `SaveFileData`, so setting only the binary callback would
also hijack text I/O. Fix: keep static `load_file_data_builtin`/`save_file_data_builtin`
helpers used by the public functions and have text built-ins call those directly, giving
each callback independent precedence. Callback buffers freed by `UnloadFileData`/
`UnloadFileText`/`MemFree` must be `MemAlloc`/malloc-compatible. Platform stubs are
explicit: dropped files always false/empty, `OpenURL` rejects `'` and logs unsupported on
PS Vita (no browser), `SwapScreenBuffer` is a logged no-op because `EndDrawing` flips.
**Evidence:** host tests not applicable (Vita-only layer); hardware `callback_load_data`,
`callback_save_data`, `callback_load_text`, `callback_save_text`, `callback_clear`,
`callback_cleared_builtin`, `dropped_files`, `dropped_list`, `platform_stubs` PASS, and the
example log shows the OpenURL warning and one SwapScreenBuffer INFO. **Action:**
`v2d_vita_file.c`, `v2d_file_utils.c`.

### LL-089 — Virtual mouse from front touch on a pad-only handheld

Raylib maps touch points to mouse buttons by touch index; v2d follows the same rule on the
front panel: touch index 0/1/2 → `MOUSE_BUTTON_LEFT`/`RIGHT`/`MIDDLE`, front touch 0 drives
`mouse_pos` in 960×544 coordinates, and rear touches are excluded. When no front touch is
active the last position is retained (initial `{0,0}`); `SetMousePosition` sets current and
previous together so delta is 0. `GetMousePosition` is `(current + offset) * scale`,
`GetMouseDelta` is `(current - previous) * scale` (offset cancels), and the wheel always
reports 0. Mouse button/previous-button state is snapshotted at frame begin (like key
edges) so repeated polls in one frame keep edges stable. Invalid button indices return
false for Down/Pressed/Released/Up. Cursor APIs are state-only because no OS pointer is
drawn: `Show/HideCursor` toggle hidden, `DisableCursor` hides+locks, `EnableCursor`
unlocks+shows, `IsCursorOnScreen` tests the reported position against `0..959 × 0..543`,
and `SetMouseCursor` stores the clamped enum. **Evidence:** host `test_input_extras`
virtual-mouse/cursor block (touch position/delta/edges, 3-finger buttons, release retain,
offset/scale, SetMousePosition, cursor states); hardware `mouse_*`, `cursor_*` PASS.
**Action:** `v2d_input.c`.

### LL-090 — Touch gesture state machine: thresholds, timestamps and touch-up position

`v2d_gestures.c` implements raylib 6.5-dev's `rgestures.h` state machine over the first two
front touch points (normalized by 960×544) with time supplied from `raw.timestamp_us / 1e6`
so host tests can feed synthetic frame times; default `enabledFlags` is `0x3FF` (all
gestures). Thresholds are copied verbatim: tap/hold 0.3/0.6 s, double-tap 0.3 s & 0.03
range, drag 0.3 s & 0.005 movement/0.015 distance, swipe 0.2 intensity, pinch 0.005.
`IsGestureDetected(g)` uses raylib's equality quirk `(enabled & current) == g`, while
`GetGestureDetected` returns `enabled & current`; TAP/DOUBLETAP/SWIPE reset on the next
frame, DRAG/HOLD/PINCH persist until touch up. **Pitfall found in testing:** on the touch-up
frame the live touch arrays are empty; zeroing gesture positions there makes the up
position `(0,0)` and every tap look like a swipe. Keep the last positions when
`pointCount == 0` (raylib's `currentPosition` likewise retains its last value). Pinch
tracks the two-point positions from pinch start (no per-frame `previousPosition` update,
matching the reference) and requires ≥0.005 movement before reporting IN/OUT.
**Evidence:** host `test_input_extras` gesture block (tap, double-tap, hold duration, drag
vector, swipe right/up, pinch in/out, flags gating, next-frame reset); hardware
`gesture_*` PASS with live HUD/manual touch checklist. **Action:** `v2d_gestures.c`.

### LL-091 — Key repeat, char queue and key names on a pad-only device

`IsKeyPressedRepeat` uses deterministic core state: on initial key press set
`next = timestamp + 500 ms`; while held fire a frame-edge repeat flag when
`timestamp >= next` and set `next = timestamp + 100 ms`; release resets. Flags clear every
input update, like `IsKeyPressed`. `GetCharPressed` fills a separate 16-entry char queue
from key-press events (space, lowercase `A–Z`, digits; controls ignored; no repeat chars)
and pops one char per call; because both key and char queues rebuild per poll, callers must
consume them before the next poll. `GetKeyName` is a static lowercase lookup table
(`"space"`, `"a"`, `"left shift"`, `"kp 1"`, ...) returning `""` for `KEY_NULL`/unknown,
with no logging. `SetGamepadMappings` ignores mappings with one DEBUG log and returns 0
(fixed Vita mapping). There is no on-screen keyboard; full text entry needs custom UI or
future `sceIme`. **Evidence:** host `test_input_extras` repeat timing/char/key-name block;
hardware `key_name`, `key_repeat_idle`, `char_empty`, `gamepad_mappings` PASS.
**Action:** `v2d_input.c`.

### LL-092 — In-process clipboard: caps, deep copies and ownership

VitaSDK has no public system clipboard API, so `v2d_clipboard.c` keeps an in-process
clipboard (main-thread only). `SetClipboardText` copies into `MemAlloc`, caps at 64 KiB
(truncates with a warning), NULL/empty clears; `GetClipboardText` returns a stable pointer
or `""` (never NULL) until the next set. `SetClipboardImage` validates `IsImageValid`
(RGBA8), rejects pixel data over 16 MiB via `GetPixelDataSize` without copying, and stores
an `ImageCopy`; `GetClipboardImage` returns a fresh `ImageCopy` (zero `Image` when empty)
that the caller frees with `UnloadImage`. Deep copies on both sides make mutations of the
source or returned image independent. **Evidence:** host `test_input_extras` clipboard
block (text copy/clear/64 KiB clamp, image valid/empty/copy independence/oversize
rejection); hardware `clipboard_*` PASS. **Action:** `v2d_clipboard.c`.

### LL-093 — Vibration via paired controllers and fixed-display window stubs

`SetGamepadVibration` clamps motors 0..1; gamepad 0 (internal pad, no actuator) is a no-op;
paired gamepads 1..3 call weak `v2d__platform_set_vibration(port, small, large)`, which the
Vita input layer implements with `sceCtrlSetActuator` (left→large, right→small, 0..255).
Duration > 0 stores an expiry checked in `v2d__input_update` (sends 0,0 once elapsed);
duration <= 0 stops immediately; invalid gamepads are ignored. The weak hook lets host
tests capture calls. Window/event APIs on the fixed 960×544 display are documented no-ops
using `window_noop_log` (`SetWindowSize/Position/MinSize/MaxSize/Monitor/Opacity`,
`Enable/DisableEventWaiting`); `SetWindowFocused` clears `FLAG_WINDOW_UNFOCUSED` so
`IsWindowFocused` reflects it. Physical vibration on PS TV + DualShock is untested on the
PCH-1000; the internal pad cannot vibrate. **Evidence:** host `test_input_extras` vibration
hook capture/clamp/expiry; hardware `vibration_callable`, `window_fixed_screen` PASS and
single `WINDOW: SetWindowSize is a no-op on the fixed 960x544 PS Vita screen` log.
**Action:** `v2d_input.c`, `v2d_vita_input.c`, `v2d_vita_window.c`.

### LL-094 — Compile-out profiling spans: atomic accumulators, split HUD, span semantics

`v2d_profiling.c` keeps one accumulator per span (`samples`, 64-bit `sum_us`, `min/max`,
`last_us`) updated with relaxed atomics; no allocation, locks or logging in
`v2d_prof_begin/end`, so the audio/decode threads can record `AUDIO_MIX`/`AUDIO_DECODE`
while main reads `v2d_prof_get_stats`/`log`/`draw_hud`. Start times are per-span (one
active interval per span; spans do not nest with themselves). Internal call sites use
`V2D_PROF_BEGIN/END` macros compiled to `((void)0)` unless the library is built with
`-DV2D_PROFILING=ON` (CMake `V2D_PROFILING` propagates `V2D_PROFILING=1` PUBLIC so app
macros activate too); the API functions themselves are always exported and a release
build reports `enabled=0`. Frame spans in the Vita window layer: `FRAME` = BeginDrawing →
EndDrawing return, `WAIT` = `v2d__gxm_begin` (GPU/frame-sync wait + begin scene),
`RECORD` = BeginDrawing return → EndDrawing entry, `SUBMIT` = `v2d__gxm_end` (flush,
scene end, display-queue enqueue). **Host-test link pitfall:** `v2d_prof_draw_hud` pulls
raylib draw/text/font symbols; putting it in the same object as the core API made
`test_profiling` require window/font stubs. Split HUD into `v2d_profiling_hud.c`; the host
test now links only the core profiler/version objects. **Evidence:** host `test_profiling`
+ 30/30 default and `build/host-prof` (`V2D_PROFILING=ON`) builds; hardware profiling
build emits `PROF ... enabled=1` lines with non-zero spans and `bench_hud.png`. **Action:**
`v2d_profiling.c`, `v2d_profiling_hud.c`, `v2d_vita_window.c`, `v2d_audio.c`,
`v2d_input.c`.

### LL-095 — Bench suite feature routes: isolate audio lifecycle and load-time work

The S18 bench suite adds three workloads without perturbing the renderer routes:
`audio_mix` initializes the audio device around the window, loads four 0.25 s sounds plus
a 16-bit stereo callback stream with one stream processor and one mixed processor, plays
sounds every 8 frames and logs audio stats (mix avg/max, xruns, stream underruns, clipped)
before stopping/unloading/closing the device; `input_queries` runs 1000 iterations of
`GetMousePosition`/`IsMouseButtonDown`/`GetGestureDetected`/`IsKeyDown`/`GetKeyName`
inside the `d0..d1` draw span; `core_load` runs outside any frame window and logs
`BENCH load op=... bytes=... iter=10 avg/min/max_us` for hashes, raw DEFLATE, Base64,
directory listing, file save/load and `ExportDataAsCode`, with `BENCH loadcheck ok=1`
only after roundtrip verification. HUD drawing happens after the `d1` timestamp so
`draw_avg_us` excludes it while `cpu_avg`/wall include it; the HUD screenshot is taken
only during route-0 warm-up (a blocking readback inside measured frames would stall ~1.6 s
and starve audio). Release build without `V2D_PROFILING` keeps the default 46 VPKs; HUD
variants exist only in the profiling build. **Evidence:** hardware release333 x3: all 10
routes + 12 load ops parsed, `audio_mix` mix_avg 1329 µs / max 1599 µs,
xruns=0/underruns=0/clipped=0, `BENCH loadcheck ok=1`, clean shutdown; full suite ~95-100 s
at 333 MHz. **Action:** `examples/bench_suite/src/main.c`, `examples/bench_suite/CMakeLists.txt`.

### LL-096 — Device bench runner polling and condition-checked reports

`scripts/bench_run.sh` calls `deploy.sh --log-wait 0` (quit/upload/launch only), then
polls `ux0:/data/<TITLE>/log.txt` every 5 s until its hash differs from the pre-run log and
it contains `shutdown: complete` (or `--log-wait` safety limit, default 180 s). This avoids
both stale logs and fixed sleeps longer than the run (measured ~95 s release / ~100 s
profiling at 333 MHz); logs and `meta.txt` (variant, VPK sha256, title ID, date) are saved
per repeat and the script never sends VitaCompanion `destroy`/`reboot`.
`tools/bench_report.py` parses `BENCH route/load/probe/pacing/final/loadcheck` and `PROF`
lines, computes median/min/max per route/load op, renders table/json/csv and compares
baseline/candidate. Comparison validates route set, count, rot, frames, capped, clocks, hud
and profiling (build ids intentionally excluded because source changes alter them) and
exits non-zero on mismatch unless `--allow-condition-differences` is given (used only when
the differing condition is what is being measured, e.g. HUD/span overhead); replay parser
regressions are caught by `--self-test` wired into `scripts/check_release.sh`.
**Evidence:** 3-repeat release333 logs parsed with median/range; self-test green; parser
ignores logs without PROF (release `enabled=0` still logged per window). **Action:**
`scripts/bench_run.sh`, `tools/bench_report.py`, `scripts/check_release.sh`.

### LL-097 — Profiling/gprof builds and read-only optional tool/HUD boundaries

`scripts/profile_build.sh` configures a separate `build/vita-prof` with
`-DV2D_PROFILING=ON` and builds only `examples/bench_suite/v2d_bench_prof333.vpk` and
`v2d_bench_prof.vpk` (Ninja target paths are `examples/bench_suite/<name>.vpk`, not bare
names); the release `build/vita` tree is untouched. Optional `--gprof` requires the user's
`vitagprof.h`/`libvitagprof.a` in `$VITASDK` (build Aztorius/vita-gprof first), creates
`libc_p.a -> libc.a` only with explicit `--link-libc-p`, enables CMake `V2D_VITAGPROF=ON`
(`-pg`, links `vitagprof`, NOASLR SELF via `vita_create_self(... NOASLR)`) and calls
`gprof_stop("ux0:/data/<TITLE>/gmon.out", 1)` in bench main before `CloseWindow`, then
`--gprof-report` fetches `gmon.out` and runs `arm-vita-eabi-gprof` against the matching
ELF. On the test workstation vitagprof is not installed, so the missing-library path prints
setup instructions and returns 1 (gprof path unverified). `scripts/vita_tools_check.sh` is
strictly read-only: it checks host tools and reads the console tai config over FTP to list
Vitacompanion/psp2shell/udcd_uvc/net_logging_mgr and optional ViBeS/Framecounter/FPS
entries, notes 3.65-only psp2-tooling/vita-agent-use, and prints manual installation steps.
Scripts never edit tai config, download plugin binaries or reboot the console; external
HUD plugins (ViBeS GPL-3.0, Framecounter no licence file) stay user-managed while the
built-in HUD is the fw 3.70 default. **Evidence:** `profile_build.sh` builds two valid
profiling VPKs; `vita_tools_check.sh --host-only` and full console run recorded; `--gprof`
missing-library message verified. **Action:** `scripts/profile_build.sh`,
`scripts/vita_tools_check.sh`, `CMakeLists.txt`, `cmake/v2d_vita.cmake`,
`templates/v2d_game/`.

### LL-098 — Measured profiling/HUD overhead and span semantics on hardware

Three-repeat comparisons on PCH-1000 fw 3.70 (default 333/222/111/111 clocks; release
`v2d_bench333` vs profiling build `v2d_bench333` spans-only vs `v2d_bench_prof333`
spans+HUD; logs under `/tmp/v2d-bench/`):
- **Spans ON, HUD off**: CPU average overhead is ≤~2.5% on CPU-bound routes (bunnymark 5k
  +0.6%, 10k +2.4%, 20k +2.5%, shapes +0.2%, text/audio/input ~0%). Draw-span deltas
  (+0.1-4.8%) include build layout/run variation because span calls sit outside the
  `d0..d1` draw span; report the measured deltas rather than claiming zero cost.
- **HUD on**: drawing `v2d_prof_draw_hud` adds ~0.48-0.55 ms RECORD CPU per frame
  (RECORD span avg: audio_mix 12→550 µs, input_queries 309→842 µs, bunnymark 1000
  3015→3497 µs, shapes 38395→38930 µs). At 5k bunnymark this drops capped fps 59.7→59.0
  and shapes 25.7→25.3; HUD is Grade D/dev only and must stay out of Grade A windows.
  HUD drawn after `d1` is excluded from `draw_avg_us` but included in `cpu_avg`/RECORD.
- **Span meaning:** `WAIT` (wrapped around `v2d__gxm_begin`) measures ~40 µs; the main
  thread's display-queue pacing backpressure happens inside `v2d__gxm_end` and therefore
  shows in `SUBMIT` (e.g. bunnymark 1k record 3015 µs / submit 13147 µs; text record 12 µs
  / submit 16376 µs; heavy routes record~=total, submit ~250 µs). Read record/submit/wait
  together, not as disjoint CPU phases; `PROF` has one line per bench window with 300
  samples and `enabled=1`.
- **HUD screenshot:** captured during route-0 warm-up (`bench_hud.png` 960×544); HUD box
  `(96,8)-(436,86)` had 26,520 non-background pixels and stays clear of the console
  Framecounter overlay `(5..88,5..24)`. `scripts/vita_tools_check.sh` detected
  Framecounter listed in `ur0:/tai/config.txt` (it is the console FPS overlay); ViBeS not
  listed, vitagprof not installed, udcd `/dev/video0` absent, psp2-tooling/vita-agent-use
  fw 3.65-only.
- **Report hygiene:** `bench_run.sh` deploy logs are `.deploy.txt` (not `.log`); the
  report parser now ignores logs with no BENCH/PROF records; compare mode rejects
  route/clock/hud/profiling condition mismatches unless `--allow-condition-differences`.
  **Evidence:** `/tmp/v2d-bench/{release333,prof_noHUD333,prof_HUD333}/run-*.log` medians
  from `tools/bench_report.py`; `/tmp/bench_hud.png`; release notes v1.7.0.
  **Action:** `examples/bench_suite`, `v2d_profiling.c`, `bench_run.sh`, `bench_report.py`.

### LL-099 — Primitive-split bench routes localise shape cost before optimising

S19 added `shapes_circle` (500), `shapes_line` (200), `shapes_rrect` (100) and
`shapes_tri` (100) routes sharing the exact combined `shapes` geometry (extracted
helpers so they cannot drift). The 3-repeat Grade A baseline on PCH-1000 fw 3.70
(333/222/111/111, `v2d_bench333`) measured: combined `shapes` 38,414 µs; `shapes_circle`
30,889 µs (80.4% of the total), `shapes_rrect` 6,995 µs, `shapes_line` 415 µs,
`shapes_tri` 200 µs. Vertex counts matched the geometry (84,803 vertices/frame combined;
72,000/frame for the 500 circles = 18,000 triangles expanded to 4-vertex quads). The
four sub-routes add ~14 s to the suite (baseline 120–125 s, optimized build ~95–100 s at
333 MHz; still below the 180 s runner limit). **Lesson:** add primitive-split routes and
record the baseline *after* adding them so `bench_report.py` compares identical route
sets; optimisation effort then goes to the 80% contributor instead of guessing.
**Evidence:** `/tmp/v2d-bench/s19-baseline` (3 runs, build
`v2d-3b22589-20261226T104928Z`), `/tmp/s19_baseline.json`, `/tmp/s19_baseline_report.txt`.
**Action:** `examples/bench_suite/src/main.c`, `scripts/bench_run.sh`.

### LL-100 — Direct packed-vertex ring writes with byte-exact equivalence

The generic `v2d_batch_add_quad_verts` path allocated each quad through
`v2d_ring_used`/`v2d_ring_alloc`, converted every vertex into an `_Alignas(16)
V2dVertex tmp[4]` stack array and NEON-copied it into the uncached ring. The fast emitter
writes each 12-byte vertex directly as three 32-bit words through a `may_alias` pointer
(`xy = x|y<<16`, `uv = u|v<<16`, `color = r|g<<8|b<<16|a<<24`) and allocates the 48-byte
quad inline (`used += 48` after a capacity check). That shortcut is valid only because
every vertex allocation in `v2d_batch.c` is a 48-byte aligned quad (direct path and
`batch_append_raw_quad`), so `used` remains a multiple of 48/16; mixed-size vertex
allocations must keep `v2d_ring_alloc`. Two compiler details mattered: (1) a local
`V2dPackedVertex` + `memcpy` was spilled to the stack and reloaded — the may-alias
32-bit stores avoid that; (2) `batch_emit_*` needed `always_inline` or GCC kept an extra
call and re-fetched ring fields. `tests/test_batch_fast.c` proves byte-for-byte equality
with the generic path over random coordinates/UVs/colours, Camera2D rotation/zoom,
alpha 0/partial/255, 8,192-quad run splitting and ring-full errors; `test_frame_alloc`
still proves zero frame allocations. **Lesson:** keep the generic path as the reference
and gate every fast path on a byte-equivalence test before measuring.
**Evidence:** host 31/31 default and `V2D_PROFILING=ON`; hardware candidate build
`v2d-3b22589-20261226T104959Z` with identical `draws`/`vertices` on every bench route.
**Action:** `src/core/v2d_batch.c`, `src/core/v2d_batch.h`, `tests/test_batch_fast.c`.

### LL-101 — Hoist state, colour and trig out of per-primitive loops

Three loop-hoisting changes accounted for the shapes win: `DrawCircleSector` sets solid
state and premultiplies the colour word once before its 36-segment loop and calls
`v2d_batch_add_tri_color`; `ensure_solid` reads the current blend from the global
`v2d__blend_state` (no cross-object call) and early-returns when the batch already has an
open matching solid run; the triangle fast path transforms three corners and duplicates
the third vertex word for the fourth (6 instead of 8 position conversions).
`DrawTriangleGradient` gets the same uniform-colour branch. `v2d_batch_set_camera` caches
`cam_c`/`cam_s` in `V2dBatch` so generic and fast paths no longer compute `cosf/sinf`
per quad. Combined `shapes` fell 38,414 → 14,765 µs (-61.6%; 25.7 → 59.9 capped fps);
`shapes_circle` fell 30,889 → 10,095 µs (-67.3%); `shapes_rrect` 6,995 → 4,358 µs. No
geometry, segment count, draw/vertex count or visible output changed. **Lesson:** in a
CPU record loop, the largest win is usually removing repeated state/colour/trig work and
intermediate copies, not finding a faster instruction.
**Evidence:** `/tmp/s19_compare_3runs.txt` routes `shapes*`; host `test_shapes`/
`test_batch_fast`; hardware `hello_clear` 600-frame probes clean.
**Action:** `src/core/v2d_shapes.c`, `src/core/v2d_batch.c`, `src/core/v2d_draw.c`.

### LL-102 — Sprite UV caching and newlib `sincosf` on the PS Vita

`v2d_draw_sprites` re-divided source coordinates per sprite; caching the four UVs when
consecutive sprites share the same source rect/flip removes repeated divisions for sprite
sheets (bunnymark uses one 32×32 source for every bunny). Splitting the rotation-zero path
from the rotated path and replacing separate `sinf`/`cosf` calls with newlib `sincosf`
(shared range reduction/polynomial) cut the rotated sprite cost further: first hardware
pass (direct ring writes + cached UVs, still separate sinf/cosf) measured 5k draw 8,709 µs
and 10k 17,832 µs; with `sincosf` + full-texture UV fast case the 3-run medians became
5k 7,305 µs and 10k 15,013 µs. Newlib `math.h` declares `sincosf(float, float*, float*)`
only with `_GNU_SOURCE`; under Vita C11 the build failed until `v2d_sprites.c` added an
`#if defined(__vita__) extern void sincosf(float, float *, float *);` declaration (libm
already has the symbol). **Lesson:** check newlib/libm symbol availability and header
visibility; keep host tests green and verify rotated geometry on hardware.
**Evidence:** candidate try1 vs try2 logs; `/tmp/s19_compare_3runs.txt` `bunnymark*`;
`test_sprites` near-tolerance rotation checks pass; `hello_clear` hardware clean.
**Action:** `src/core/v2d_sprites.c`, `src/core/v2d_batch.c` (UV fast cases).

### LL-103 — A CPU draw-target win can expose GPU/display backpressure

After S19, bunnymark 5k is capped at 59.9 fps with `draw_avg_us` 7,305 µs (headroom
below 16.67 ms). For 10k, `draw_avg_us` is 15,013 µs (below the 16.67 ms budget) but
the shipped frame is 21.09 ms/47.4 fps: `cpu_avg_us` is 19,048 µs while `cpu_min_us` is
15,179 µs (≈ draw + 0.17 ms submit on favorable frames), and 20k shows the same pattern
(draw 29,938 µs, cpu_avg 36,844 µs, wall 41.23 ms/24.3 fps). The extra average CPU time
is spent waiting in `EndDrawing`/submit/display queue when the GPU/display cannot keep
up; `draw_avg_us` alone no longer predicts shipped fps. The `v2d_bench_prof333` PROF run
confirmed it: 10k total 19,275 / record 15,392 / submit 3,611 avg (14,055 max) / wait
40 µs, 20k total 36,993 / record 30,297 / submit 6,404 (14,211 max) / wait 45 µs
(HUD adds ~0.4–0.5 ms to RECORD vs release draw_avg). **Lesson:** report
`draw_avg_us`, `cpu_avg_us`, `cpu_min_us`, wall ms and fps together, and after lowering
record cost re-check whether fill/GPU/display is now the bottleneck before claiming
60 fps. A `PROF` RECORD/SUBMIT/WAIT breakdown is the right confirmation when the console
is stable; here the inferential trap was visible in CPU min vs avg and is documented.
**Evidence:** `/tmp/s19_compare_3runs.txt` `bunnymark/10000/1/*` and `20000/1/*`;
`/tmp/v2d-bench/s19-candidate/run-1.log`; `/tmp/v2d-bench/s19-prof/run-1.log` PROFs.
**Action:** release notes v1.8 bottleneck note, sprint 19 notes.

### LL-104 — Bench runner and console hygiene during repeated hardware runs

`scripts/bench_run.sh` default builds used bare `v2d_bench.vpk`/`v2d_bench333.vpk`
targets, but Ninja targets in this tree are `examples/bench_suite/v2d_bench.vpk` and
`examples/bench_suite/v2d_bench333.vpk`; fixed. Editing a shell script while a background
`bench_run.sh` is executing corrupted bash's next read: baseline run 3 saved its log but
the script exited 127 at the next line; finish or stop a background run before editing
scripts. During the S19 session, after four clean candidate runs, later attempts stalled
mid-frame during sprite routes (candidate 20k frame ~1560, candidate 5k frame 720, and a
pre-S19 baseline VPK frame 720) with no core dump; VitaCompanion `quit` worked,
`hello_clear` ran 600 frames cleanly, and `screen on`/`nosleep on` did not clear the
state (a later `v2d_bench_prof333` run completed cleanly in 100 s after short examples
passed). This matches LL-055's display/GPU wait stall rather than a crash or an S19
regression; the three clean runs per build (exact VPK sha256 `4ea70c88…`) are the
measurement evidence. **Lesson:** record VPK sha256 and build ids, check for new
`psp2core-*` files, keep clean repeats when available, and if a stall appears verify
with a pre-change binary before blaming new code; never reboot/destroy the console via
VitaCompanion.
**Evidence:** baseline run 3 log + line-139 exit; `/tmp/v2d-bench/s19-oldcheck` (pre-S19
baseline stalled at frame 720); `hello_clear` deploy log (`shutdown: complete`); no
Dec-26 core dumps in `ux0:/data/`.
**Action:** `scripts/bench_run.sh`, sprint 19 notes, recipe pitfalls.

### LL-105 — SDL2 → v2d port mapping and native 960×544 presentation

S20 ported `~/vita-work/space-invaders` (693-line SDL2 game, no external assets) to
`~/vita-work/space-invaders-v2d` (`VINV00001`, 903 lines) using only public raylib/v2d
APIs: `SDL_RenderClear`/`SDL_RenderFillRect` → `ClearBackground`/`DrawRectangle`;
`SDL_RenderPresent` → `EndDrawing` inside `BeginDrawing`; `SDL_GetTicks`/`SDL_Delay` →
`GetTime`/`GetFrameTime` + `SetTargetFPS(60)`; SDL keyboard/controller →
`IsKeyDown`/`IsKeyPressed`, `IsGamepadButtonDown`, `GetGamepadAxisMovement`; SDL audio
callback → generated 48 kHz `Wave` + `LoadSoundFromWave`; `fopen` log → `TraceLog`.
All SDL includes/libs and `vita_runtime_init` were removed; `arm-vita-eabi-nm` finds no
SDL/GL/EGL symbols. Presentation keeps the original 480×272 logical coordinates
through a `rect_px` helper that multiplies by 2 into the fixed 960×544 framebuffer (no
render target, no letterbox); invader pixel rows are run-length merged into rectangles;
bitmap font replaced by `DrawTextEx(GetFontDefault(), ...)` at native 14–64 px with
`MeasureTextEx` centering/right alignment; top bar (title/hint/high score), bottom HUD
(score/wave/lives) and translucent title/pause/game-over overlays. Hardware: 60 fps,
960×544 screenshots (`si_title.png`, `si_gameplay.png`, `si_paused.png`), title/gameplay
text pixels and 234 yellow paused-text pixels probe-checked; gameplay player green
bbox 474..505 native x. **Lesson:** a small SDL_Renderer/SDL_audio game maps directly
to the public 2D surface; keeping logical coords with a 2× helper gives native 960×544
pixel art without an RT or shader work. **Evidence:** port `src/main.c`, README,
`/tmp/si_normal_test.log`, `/tmp/si_title.png` etc. **Action:** `space-invaders-v2d`,
recipe `docs/recipes/sdl2-to-v2d-port.md`.

### LL-106 — Testing normal input paths with VitaCompanion synthetic input

VitaCompanion 1.11 on fw 3.70 supports synthetic input from the host command port:
`press cross`/`release cross`, button names `select/start/up/right/down/left/l/r/l1/r1/
l2/r2/l3/r3/triangle/circle/x/square`, sticks `press left-stick 0 128` (`0..255`, 128
centre) + `release left-stick`, touches `press front-touch 0 x y` (1920×1088) +
`release front-touch 0`, and `release all`. Use short single-line connections
(`printf 'press cross\n' | nc ... -q 0 -w 2`); a long semicolon chain returned
`Error: Too many chained commands.` and did not execute, while `nc -q 2` blocks ~2 s
before closing so the synthetic press lasts longer than the following shell sleep
suggests. Verified the normal (non-autoplay) game path end-to-end: title→playing via
`press cross`/`release cross`; each press produced one `event=fire` (a >1 s hold did
not auto-fire; a press while the bullet was active was ignored, matching the original
single-bullet rule); `press left-stick 0 128` for 0.8 s moved the player from centered
native x 464..495 to 203..234 (bbox in screenshot; −130 logical px ≈ 150 px/s ×
0.87 s); `press start` paused (`state=2`) and resumed (`state=1`); `press triangle`
wrote `si_manual_0.png` 960×544; `press select` called `v2d_request_close()` and shut
down cleanly. **Lesson:** synthetic input lets an agent exercise the real input path
(not just autoplay), and screenshot pixel bboxes prove steering numerically.
**Evidence:** `/tmp/si_normal_test.log`, `/tmp/si_input_test.log`,
`/tmp/si_input_shot.png`. **Action:** getting-started §7, recipe, skill
`audio-and-input.md`.

### LL-107 — SDL audio callback to generated 48 kHz Wave sounds

The SDL audio callback's square-wave tones became nine boot-generated 48 kHz S16 mono
`Wave` buffers loaded with `LoadSoundFromWave`: fire 880 Hz/40 ms/amp 0.10, step
90 Hz/30 ms/0.05, hit 70 Hz/260 ms/0.14, game over 120 Hz/350 ms/0.12, and five kill
tones 300+row*60 Hz/70 ms/0.12 (rows 0..4). One static `int16_t` scratch buffer (max
48,000 frames) is reused because `LoadSoundFromWave` copies PCM into the audio heap;
sample formula is `±amp*7000` matching the original callback; mono is upmixed by the
mixer. All nine sounds loaded valid (`AUDIO: ready sounds=9 rate=48000 format=S16
channels=1`), and hardware runs showed `audio_xruns=0 stream_underruns=0 clipped=0`
with `mix_us_avg/max` 517/905 µs (normal) and 541/1009 µs (60 s autoplay).
`GAME_EXIT` logged `sounds_live=9` at shutdown before unload; every sound is unloaded
before `CloseAudioDevice()`. Audibility remains a manual listen check. **Evidence:**
port logs `/tmp/si_normal_test.log`, `/tmp/si_autoplay60.log`; source `init_audio` in
the port. **Action:** port `src/main.c`, getting-started §6, skill `audio-and-input.md`.

### LL-108 — Exit key, absolute save paths and lifecycle details found by the port

Three small game-level requirements surfaced: (1) `SetExitKey(KEY_NULL)` must be called
after `InitWindow` when START is pause, otherwise pressing START quits the app; SELECT
(`KEY_TAB`, edge) calls `v2d_request_close()` and `CloseWindow()` logs
`shutdown: complete`. (2) The high score lives at `ux0:data/VINV00001/highscore.txt`;
because an unset cwd resolves relative `LoadFileText` to `app0:`, the path is built as
an absolute string from `v2d_user_dir()`. Loading at boot logged
`HIGHSCORE: no save ... (starting at 0)` on first launch; game over/exit saved only
when improved (`event=highscore score=70 saved=1`), the next launch logged
`HIGHSCORE: loaded 70`, and the autoplay run then saved 510. (3) The original SDL
`spawn_wave` left invaders at (0,0) until the first grid step; the port calls
`set_grid_positions()` at wave spawn. **Lesson:** document the exit-key/pause conflict
and the absolute-save-path rule in every game template/port; a saved score round-trip
across app launches is the proof. **Evidence:** `/tmp/si_normal_test.log`,
`/tmp/si_autoplay60.log`, FTP `ux0:/data/VINV00001/highscore.txt`. **Action:** port
`src/main.c`, getting-started §4/§5/§8, template README, skill `toolchain-and-deploy.md`.

### LL-109 — Deterministic autoplay, state screenshots and 300 s soak for a game

The port adds compile-time `SPACE_INVADERS_AUTOPLAY`, `SPACE_INVADERS_AUTOPLAY_SECONDS`
and `SPACE_INVADERS_SHOTS` options: fixed random seed (`0x5EA1`), synthetic one-frame
`fire`/`start` pulses (never held), movement toward the nearest alive invader, one
pause/resume cycle at ~15 s, restart after game over, clean exit at the configured
duration (`v2d_request_close` + `event=autoplay_done`), one `GAME` line per second and
optional state screenshots taken after `EndDrawing` at state-frame thresholds
(`si_title.png` at 30, `si_gameplay.png` at 60, `si_paused.png` at 30, `si_gameover.png`
at 30). The 60 s shots run completed at score 510, wave 1, lives 1, 0 audio errors and
saved high score; `si_title/gameplay/paused` 960×544 screenshots verified (non-bg
pixels, 234 yellow paused-text pixels, player bbox 474..505). The 110 s shots run
reached real `event=gameover score=500 wave=1 reason=lives` at frame 3222, captured
`si_gameover.png` 960×544 (904 red-ish GAME OVER pixels), restarted, and ended
`autoplay_done t=110.01 frames=6172` at 60.00 fps average, 0 audio errors, clean
shutdown. Automatic screenshots block ~1.6 s: the 60 s run logged `fps=13.0` at the
title-shot second, so the soak build uses `SPACE_INVADERS_SHOTS=OFF`.
**300 s soak result:** retried `build-soak` (`SPACE_INVADERS_SHOTS=OFF`, build `v2d-ab3f04e-20261226T122402Z`) completed cleanly: 299 per-second `GAME` lines (t=1..299), `autoplay_done t=300.01 frames=17979 score=480`, `GAME_EXIT frames=17979 elapsed=300.04 fps=60.00 high_score=910 sounds_live=9 xruns/underruns/clipped=0 mix_us_avg=546/max=1163`; per-second fps 59.0–60.0 and frame_ms 16.59–16.76; CDRAM 1,048,576/33,554,432, MAIN 0/8,388,608 and tex_live=1 constant; 2 gameovers + 2 restarts, wave 2, 1 pause/resume, high score 910 saved; clean shutdown, no new core dumps. The first 300 s attempt stalled mid-frame at t=160 s/frame 9300 with no core dump (LL-055 display/GPU wait symptom); quit worked, shorter runs passed, and the retry completed, so the first attempt is recorded as a console/display-state stall rather than a game bug.
**Evidence:** `/tmp/si_autoplay60.log`, `/tmp/si_shots_go.log`, `/tmp/si_prof20.log`,
`space-invaders-v2d/captures/`. **Action:** port `CMakeLists.txt`/`src/main.c`, README,
getting-started, recipe, skill refs.

### LL-110 — S20 developer workflow friction: sibling deploy and fresh template

Two workflow issues surfaced while building and deploying the sibling game and
documenting a fresh project. (1) `scripts/deploy.sh` derives the title ID from
`$BUILD_DIR/CMakeCache.txt`; running it for a sibling project without
`BUILD_DIR=$PWD/build` uses v2d's `VITD00001` and fails to quit/upload/launch the new
app. Setting `BUILD_DIR=$PWD/build` fixed install/launch of `VINV00001`; the first
install must use `deploy.sh ... install` to promote the app directory, while later
builds use the fast eboot-only loop unless `APP_FILES` changes. (2) A fresh copy of
`templates/v2d_game` built with the exact getting-started commands
(`cmake -S . -B build -G Ninja -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake
-DV2D_DIR=/home/psvita/vita-work/v2d && cmake --build build`) produced a valid
`my_game.vpk` (`check_vpk.py` 0 errors/0 warnings), confirming the guide and template
README match the tree. No v2d API/library fix was required for the port; runtime save
reads need an absolute `v2d_user_dir()` path (relative reads go to `app0:`), and
`SetExitKey(KEY_NULL)` is needed when START pauses. **Lesson:** test a guide by
following its commands on a fresh copy and record the exact `BUILD_DIR` requirement in
the template/getting-started docs. **Evidence:** `/tmp/si_install.log`,
`/tmp/fresh-template-build.log`, `space-invaders-v2d/README.md`,
`docs/getting-started.md`. **Action:** template README, getting-started, recipe,
skill `toolchain-and-deploy.md`.

### LL-111 — SceShaccCg reserved keywords and a uniform-branch effect shader

`shaders/effect_f.cg` initially used `float row = floor(...)` twice for scanline row
parity. On hardware the first compile logged `diagnostic level=2 line=17: expected an
identifier but found keyword 'row'`, `ignoring invalid declaration`, `found unexpected
'row'`, `compilation produced no program data`, then `shaders: failed to obtain
effect_f` / `GXM: shader provider init failed` and the app shut down cleanly (no core
dump). Renaming the local to `srow` compiled the shader on the next run: `shader
effect_f: compiled 1844 bytes`, cached `ux0:data/VITD00001/shaders/effect_f_CF55D4F4.gxp`;
later launches log `shader effect_f: cache hit ... (1844 bytes)`. One fragment program
with `uniform float4 uEffect` (kind,strength,time) and `uniform float4 uTexSize`
selecting five effects via uniform `if/else` works on the USSE and keeps the program
count to one (7 embedded shaders total, 25 fragment programs across 5 program kinds ×
6 blends). **Lesson:** treat Cg keywords (`row`, etc.) as compile-time landmines; test
new shader sources on hardware before relying on them, and record the exact diagnostic.
**Evidence:** `/tmp/s21-fx-run1.log`, `/tmp/s21-fx-run2.log` (compiled 1844 bytes),
`/tmp/s21-fx-run3.log`/`run4.log` (cache hit). **Action:** shader, recipe
`gxm-2d-effect-shader.md`, skill `gxm-renderer.md`.

### LL-112 — Effect texel-space math: pixelate snapping and NONE parity

PIXELATE originally sampled `q = (floor(px/block) + 0.5) * block`, which for even blocks
(e.g. 16) lands on the continuous boundary between texel centers (104.0 between texels
103 and 104) and bilinear sampling mixes neighbouring texels, so a block is not uniform.
Snapping to a real texel centre inside each block,
`cell = floor(px/block); q = cell*block + float2(floor(block*0.5) + 0.5)`, makes the
16-texel block sample texel 104 cleanly: hardware probes `(98,196)`, `(110,196)` and
`(104,196)` all read `(252,253,253)` at strength 1 (source white line) while the
previous block `(90,196)` stays background `(64,96,128)`; at strength 0.5 (block 8) the
2-px line disappears and all three read background. `block == 1` at strength 0
reproduces the source exactly (`pix_s0_passthrough` and all `s0` probes pass), and
`V2D_EFFECT_NONE` delegating to `DrawTexturePro` gives an identical 960×544 image:
hardware full-image FNV-1a hash equal (`none_parity_hash`) plus exact probe equality.
**Lesson:** in texel-space effects, distinguish continuous UV coordinates (`k+0.5` is a
texel centre) from integer texel indices; verify effects with a strength-0 passthrough
and an exact NONE parity hash. **Evidence:** `/tmp/s21-fx-run4.log` (38 PASS / 0 FAIL),
`/tmp/s21-fx/fx_none.png`..`fx_pixelate.png`, `tests/test_effect.c`. **Action:**
`effect_f.cg`, `test_effect.c`, recipe.

### LL-113 — Effect example hardware verification gotchas

Three environment/behavior traps cost a run each while validating S21. (1)
`BeginTextureMode` must be called inside `BeginDrawing`/`EndDrawing` in v2d: calling it
before `BeginDrawing` logged `RT: BeginTextureMode outside BeginDrawing/EndDrawing
ignored`/`EndTextureMode without BeginTextureMode ignored`, `ClearBackground: record
failed`, and readback returned mostly zeros; moving the RT pass inside the frame fixed
the scene. (2) A console FPS overlay plugin writes white/black pixels at the top-left of
the display buffer: a corner probe at `(8,8)` returned `(255,255,255)` in every case,
while the bottom-left `(8,536)` followed the effect exactly (vignette 1.0
`(13,19,26)`, CRT `(0,0,0)`, reference `(64,96,128)`). (3) CRT barrel warp moves the
red/green bar boundary at x=160 to ~x=186 at strength 1, so a split probe there saw
only warped source; probing a centered red|green strip at `(480,390)` (warp≈1) shows the
channel split clearly: reference `(4,251,0)`, CRT 0.5 `(157,207,0)`, CRT 1.0
`(240,236,0)`; CRT time 0 vs 3.0 shifts the gray patch 128→136. Final hardware run:
PCH-1000 fw 3.70, default clocks, `FX SUMMARY pass=38 fail=0`, `draws=312
vertices=19656 tex_live=2 tex_bytes=1048576 cdram=5226496/33554432 main=0/8388608`,
record cost min/avg 5/5 µs over 17 single-call samples (CPU record only, grade D),
`shutdown: complete`, no new core dumps, 7 screenshots 960×544. **Lesson:** build
example scenes inside the frame contract, avoid overlay regions for probes, choose
probe positions in the warped coordinate space, and always keep a strength-0/NONE
reference. **Evidence:** `/tmp/s21-fx-run2.log` (RT ordering), `run3.log` (corner
overlay), `run4.log` (all pass), `/tmp/s21-fx/`. **Action:** example probes,
`docs/api.md` notes, recipe.

### LL-114 — v2.0 API freeze, semver and ABI policy

v2.0 freezes the public surface as `include/raylib.h` (539 functions: 515 shared with
raylib 6.5-dev + 24 helpers) plus `include/v2d.h` (30 extensions: S21 adds
`v2d_effect_draw` + `V2dEffect`/`V2dEffectParams`), documented in
`docs/api-stability.md`: semver (major = breaking public change, minor = additive,
patch = fixes), static-library/no-cross-toolchain-ABI note, deprecation (document +
one-time warning for at least one minor before removal), and the explicit out-of-scope
list (106 3D/shader/VR/automation + 9 PSP platform functions and raylib `Shader`
APIs remain absent; arbitrary user shader uploads are out of scope). Post-S21 counts:
raylib ledger 515/630 implemented / 115 absent (0 type mismatch), v2d extensions 30,
documented public functions 569, host tests 32, default example VPKs 47. The check
gate (`check_api_docs.py`, `gen_compat_ledger.py --check`, `check_no_gl.sh`,
`check_release.sh`) enforces these counts. **Lesson:** freeze the API explicitly with a
written policy and machine-checked ledger rather than implying stability from the
version number. **Evidence:** `docs/api-stability.md`, `docs/raylib-compat-ledger.md`,
`tools/check_api_docs.py` output (`569 public functions`), `scripts/check_release.sh`.
**Action:** docs/skill release checklist.

### LL-115 — Galaga native CRT mapping and hardware style verification

The Galaga Vita port (`~/vita-work/galaga-vita`, title `VLGA00001`) still carried the
S12-deferred GLSL CRT path (`GALAGA_CRT=0`, `LoadShaderFromMemory`/`SetShaderValue`/
`BeginShaderMode`), so the menu's CRT STYLE option did nothing on Vita. S22 replaces
it with the S21 native effect pass: OFF keeps the existing `DrawTexturePro` blit;
SOFT uses `V2D_EFFECT_SCANLINES` with strength `clamp(scanlineIntensity/35, 0, 1)`;
ARCADE uses `V2D_EFFECT_CRT` with strength
`clamp(0.80*(scanlineIntensity/35)*(0.80+0.20*(fx/100)), 0, 1)` and `time=GetTime()`;
the same source/dest rects preserve power on/off height scaling and shake. `GALAGA_CRT`
defaults to 1 (the existing build cache had 0, so reconfigure with `-DGALAGA_CRT=1`),
and the boot log now prints `crt=/int=/fx=`. Hardware verification used a separate
capture build (`GALAGA_CAPTURE_FRAME`, `GALAGA_FRAMES`, title screen with autoplay off
so frame-timing differences between styles cannot change the scene): with device
options `crt_style=0/1/2`, `scanline_intensity=40`, `fx=105`, the three captures all
completed `DONE frames=120 ... stage=0` with `shutdown: complete` and no core dumps.
OFF and SOFT have identical 27,536 nonblack pixels/bbox `(34,2)-(805,543)`; SOFT
darkens alternate 2-screen-row (source-texel) bands by exactly 0.650 (e.g. 51.4→51.4,
49.2→32.0, 43.3→43.3, 26.9 vs 36.6 style0), 11→22 colours. ARCADE has 1,159 colours,
bbox `(71,18)-(795,527)` (barrel warp shrinks toward centre), row brightness pairs
modulated by scanline+vignette, and per-channel split differences (mean abs diff vs OFF
9.36 vs SOFT's 1.45). The device options file was backed up and restored after the
3 runs. **Lesson:** map existing desktop visual options onto the fixed effect
strength/time parameters explicitly, test all styles against the same captured scene
(avoid frame-rate-dependent animation drift), and keep a separate capture build so the
release VPK stays clean. **Evidence:** `/tmp/s22-galaga/title2-style{0,1,2}.png` +
`title2-style{0,1,2}.log`, `options.orig`; release `build/galaga.vpk` check_vpk
57 entries 0 errors/0 warnings. **Action:** Galaga Game.cpp/CMakeLists/README, recipe,
skill `gxm-renderer.md`.

### LL-116 — 2D effect fill cost: record vs GPU, and the console stall workaround

S22 measured all 7 effect routes at 960×544 (full-screen `v2d_effect_draw`, strength
1.0, CRT `time=t`, chain = DESATURATE into RT2 then CRT at 0.8; `bench_suite`
warm-up 0 focused mode, measure 300 frames, capped 1 vblank, PCH-1000 fw 3.70,
default clocks 333/222/111/111, build `v2d-cfd1c7d-20261226T135136Z`, PCH-1000,
3 repeats per route, same VPK sha256, clean shutdown, no core dumps): CPU record
`draw_avg_us` is 6–9 µs for single-pass effects (chain 359 µs for two passes + RT
switch) — matching S21's 5 µs Grade D record call. Fill separates the routes:
NONE/SCANLINES/VIGNETTE/DESATURATE/PIXELATE are single-tap and stay capped 60 fps
(`wall_avg_ms` 16.59–16.61, `cpu_avg_us` ~16.6 ms); full-screen **CRT** (3 texture taps
+ warp) misses vblank: `wall_avg_ms` 24.28, `fps` 41.2, `cpu_avg_us` 24,249 µs despite
6 µs record; **chain** (1-tap + 3-tap + RT switch) is `wall_avg_ms` 30.97, `fps` 32.3,
`cpu_avg_us` 30,964 µs, `draw_avg_us` 359 µs, draws 1200/vertices 4200/tex_sw 600/
prog_sw 1200. **Lesson:** measure fill/frame wall (`cpu_avg`, `wall_ms`, `fps`) as well
as record time for shader passes; a 6 µs record can still cost 7.6 ms of GPU time. On
a 480×272 game blown up to 960×544 the fragment cost is the same screen pixel count.
**Console stall:** the full 22-route suite and multi-route focused build stalled
mid-frame in the documented LL-055 display/GPU wait signature (no core dump, ends at
frame 660–720, `hello_clear` clean, `quit` works) on multiple attempts. Workaround
added to `bench_suite`: `-DBENCH_EFFECT_ONLY=ON` + optional
`ux0:data/<TITLE>/bench_route.txt` runs one route per app launch (11–17; warm-up 0,
probe pacing/load skipped, 300 measured frames, same `BENCH` format); 21 single-route
launches (~7–10 s each) completed cleanly and their logs were concatenated into
run-1/2/3.log for `bench_report.py`. The default release VPK keeps all 22 routes.
**Evidence:** `/tmp/v2d-bench/s22-effects-focused/`, `/tmp/s22-focused-report.txt`,
`/tmp/v2d-bench/s22-effects-stall1`; build `build/vita-effect` (focused). **Action:**
`bench_suite`, `profiling-and-benchmarking.md`, `hardware.md`, recipe.

### LL-117 — Chained 2D effects verified on hardware

The two-pass chain in `examples/raylib_effects` (rt scene → DESATURATE strength 1 into
rt2 → CRT strength 1, time 0 → screen) passed 6/6 checks in a focused chain-only build
(`-DV2D_EFFECTS_CHAIN_ONLY=ON`, build `v2d-cfd1c7d-20261226T140444Z`, PCH-1000 fw 3.70):
red bar `(80,60)` became `(39,39,39)` (grayscale, max−min ≤6, pass 1), bottom-left
corner `(8,536)` became `(0,0,0)` (CRT warp/vignette, pass 2), centre gray patch stayed
`(128,128,128)`, screenshot `fx_chain.png` 960×544 saved, `FX SUMMARY pass=6 fail=0`,
`shutdown: complete`, no core dumps. A full `raylib_effects` sweep on the same console
state passed all existing cases through `desat_s05` with no failures but stalled mid-run
at ~28 s (console LL-055 state); the chain-only mode isolates the new check. The
focused chain bench route logged `draw=359 µs`, `wall=30.97 ms`, `fps=32.3` (2 full-screen
passes at 333 MHz, LL-116). **Lesson:** verify chained passes with per-pass probes and a
focused short build when long multi-screenshot examples hit the console stall window;
keep both the focused and default example paths compiling. **Evidence:**
`/tmp/s22-fx/log-chain-only.txt`, `/tmp/s22-fx/fx_chain.png`,
`/tmp/s22-fx-chain-only.log`. **Action:** `raylib_effects`, recipe, skill.

### LL-118 — Low-resolution CRT target keeps 3-tap effect at 60 fps

Direct full-screen 960×544 `V2D_EFFECT_CRT` in Galaga ran at 39.3 fps (`draw=24.7 ms`,
`pre=0.6 ms`, audio clean; matches S22's 24.28 ms/41.2 fps bench). Cause: the 3-tap
fragment pass processed 522k screen pixels even though the game canvas is 480×272.
Fix in the port: allocate a second 480×272 RT (`crtTarget`, point-filtered), render
the ARCADE `V2D_EFFECT_CRT` at 480×272 (1/4 of the fragments), then 2× point-upscale
`crtTarget` to the screen with a single-tap `DrawTexturePro`. Same source/dest
transforms for power-scale/shake; SOFT stays direct scanlines and OFF plain blit.
Hardware PCH-1000 fw 3.70, default clocks: live log `style=2 ... target=480x272-rt`,
`FRAME frames=300/600/900/1200 fps=60.2/60.1/60.0/60.0 draw=16.46–16.58 ms`, audio
`xruns/underruns=0`; capture layout keeps the warped bbox `(72,18)-(795,527)` vs old
direct `(71,18)-(795,527)` with half-res quantization (734 vs 1,159 colours, mean diff
3.1 vs 8.7 from OFF). **Lesson:** for multi-tap post effects on a scaled 2D canvas,
run the effect at the canvas resolution into an RT and upscale with a cheap point blit;
budget by screen pixels, not canvas size. **Evidence:** `/tmp/s23-galaga-arcade-release.log`,
`/tmp/s23-galaga-capture-style2.png`, `/tmp/s22-bench-focused/`. **Action:** Galaga
`Game.cpp`/README, recipe `gxm-2d-effect-shader.md`, skill `gxm-renderer.md`.

### LL-119 — Digital fire must be immediate; edge vs hold autofire and READY gating

Galaga's fire path had two responsiveness bugs. (1) `Fighter` called
`isKeyPressedOnce(Key::FIRE)` and then checked `elapsed - fireLastTime_ >= interval`
(`0.20 - 0.14*triggerPressure`) for **all** inputs, so a digital press inside 0.2 s of
the last shot was consumed and dropped (the code comment already said every press
fires with no cooldown). (2) `isFireEnabled_` stayed false for the whole 3 s READY
window even though `allowPlaying()` had already made the ship controllable, and a
press consumed by the title/START prompt left `keysDownConsumed[FIRE]` true so a held
button did not fire when control began. Fix: fresh press edge always calls `fire()`
immediately; only the analog R1/R2 hold branch checks the pressure-based interval;
`allowPlaying()` enables fire and calls `resetKeyConsumed(Key::FIRE)`; rebuild/deploy
log shows ARCADE 60 fps after the fix (`FRAME ... fps=60.2/60.1/60.0 draw=16.52–16.58`).
**Lesson:** separate edge-triggered digital fire (immediate, never consume on a failed
cooldown) from level-triggered analog hold autofire; enable gameplay actions when the
entity becomes controllable and clear stale consumed edges at that transition.
**Evidence:** `galaga-vita/src/entity/Fighter.cpp`, `src/infra/Keyboard.*`,
`/tmp/s24-galaga-deploy.log`. **Action:** Galaga `Fighter.cpp`, `Keyboard.*`, README,
recipe `sdl2-to-v2d-port.md`, skill `audio-and-input.md`.

### LL-120 — GXM two-sampler transition pipeline and shader-table growth

S23 adds `transition_f.cg` using two fragment samplers (`uTex : TEXUNIT0` from,
`uTex2 : TEXUNIT1` to) plus `uTransition`/`uTexSize` default uniforms and
`grade_f.cg` (single tap, `uGrade`). The GXM pipeline needed a second texture-unit
state cache (`V2dGfxState.texture2/texture2_epoch`, `v2d__gfx_state_set_texture2`
calling `sceGxmSetFragmentTexture(ctx, 1, ...)`, counting binds in
`texture_switches`) and program registration validating `uTex` sampler resource 0 and
`uTex2` resource 1. The GXM mock had rejected non-zero texture indices; it now accepts
index 1 with separate bind counters/getters and knows `uTex2`/`uTransition`/`uGrade`,
and its fragment-program table was enlarged from 32 to 64 entries for 37 programs.
Shader table `V2D_SHADER_COUNT 7→9`, program kinds 5→7 (TRANSITION/GRADE), fragment
programs 25→37 (1 clear + 6 texture kinds × 6 blends). The 32-byte `V2dDrawCmd` had
no room for five transition fields, so the transition kind lives in the existing
`reserved` byte while `u.trans` holds `{texture, texture2, progress, time}` (still 16
bytes; static assert holds); grade uses `u.grade {texture, brightness, contrast,
saturation}`. Host tests grew 32→34 (`test_transition`, `test_grade`) and GXM mock
expects `without_blend=7`, `with_blend=30`, `fp_count=37`. On hardware the new shaders
compiled first try: `transition_f` 1868 bytes
(`transition_f_E3E6DA39.gxp`), `grade_f` 400 bytes (`grade_f_40C483F3.gxp`), cached
and re-used. **Lesson:** count bytes before adding a command variant; reuse an unused
header byte before growing the command; extend the mock's capacity alongside new
programs; validate sampler resource indices 0/1 explicitly. **Evidence:**
`/tmp/s23-fxv21-run.log`, host `ctest` 34/34, `test_gxm_mock`. **Action:**
`src/core/v2d_batch.*`, `src/core/v2d_draw.c`, `src/gfx/vita/*`, mock/tests, recipe.

### LL-121 — Transition/grade math and hardware pixel probes

`examples/raylib_effects` focused `-DV2D_EFFECTS_V21_ONLY=ON` run (PCH-1000 fw 3.70,
default clocks, build `v2d-824309a-20261226T151304Z`) passed **16/16** checks and saved
4 screenshots (`fx_transition_fade/dissolve/wipe.png`, `fx_grade.png`):
FADE start center `(128,128,128)`, mid `(164,104,84)` (expected half of 128→200/80/40),
end `(200,80,40)`; DISSOLVE start/end exact and mid count `to=4050/8160` (~49.6% of
sampled pixels); WIPE_LEFT mid `(240,300)=(200,80,40)` `(720,300)=(64,96,128)`,
WIPE_RIGHT opposite, WIPE_UP/DOWN top/bottom swapped correctly; grade identity
matches the scene, saturation 0 gives red `(76,76,76)`, yellow `(226,226,226)`,
background `(90,90,90)`; brightness 0.5 gives center 64 and red 128; contrast 1.5
gives background `(32,80,128)` and keeps center 128. Soft wipe edges (`±0.01` UV) and
explicit `progress<=0/>=1` branches keep 0/1 exact; deterministic dissolve hashes
source texels (`floor(uv*uTexSize)`) so the mask is repeatable. **Lesson:** verify
transition math at 0, 0.5 and 1 with flat proxy textures and scan-count for
dissolve; grade probes against known flat colours; keep a focused build for short
hardware runs. **Evidence:** `/tmp/s23-fx/v21-run.log`, `/tmp/s23-fx/fx_*.png`.
**Action:** `transition_f.cg`, `grade_f.cg`, `raylib_effects` V21 checks, recipe.

### LL-122 — S23 fill cost: low-res CRT, grade and transitions fit 60 fps

Focused single-route bench (`-DBENCH_EFFECT_ONLY=ON`, routes 18–22 via
`bench_route.txt`, warm-up 0, 300 measured frames, capped 1 vblank, PCH-1000 fw 3.70,
default clocks 333/222/111/111, same VPK sha256, build `v2d-824309a-20261226T151304Z`,
3 clean repeats each; logs `/tmp/v2d-bench/s23-effects-focused/run-{1,2,3}.log`):
- `effect_crt_lowres` (480×272 CRT target + 2× point blit): `draw_avg_us=366 µs`,
  `cpu_avg_us=16,584`, `wall_avg_ms=16.61`, `fps=60.2`, draws 1,200/vertices 4,200/
  `tex_sw=600`/`prog_sw=1,200` — restores the 60 fps CRT path in the standard benchmark
  (vs full-screen `effect_crt` 24.28 ms/41.2 fps in S22), matching the Galaga port fix;
- `grade`: `draw_avg_us=7`, `cpu_avg_us=16,577`, `wall=16.59`, `fps=60.3`;
- `transition_fade/dissolve/wipe`: `draw_avg_us=8` each, `cpu_avg_us=16,577/16,593/
  16,597`, `wall=16.60/16.61/16.61`, `fps=60.2`, draws 600/vertices 2,100,
  `tex_sw=600` (2 texture-unit binds/frame), `prog_sw=600`.
Default bench suite is now **27 route windows** (15 base + 7 effect + 5 S23); focused
mode accepts routes 11–22. **Lesson:** measure a new full-screen shader route on its
own (focused mode) and compare against the 16.67 ms budget; two-texture transitions
cost one extra texture switch per frame but remain single-tap; low-res target is the
right pattern for 3-tap effects on scaled canvases. **Evidence:**
`/tmp/s23-focused-report.txt`, `/tmp/v2d-bench/s23-effects-focused/`. **Action:**
`bench_suite`, `hardware.md`, `profiling-and-benchmarking.md`, recipe.

### LL-123 — Snapshot the previous scene only on change; composite before CRT

Both ports keep the S23 transition/grade passes out of the existing CRT/upscale path:
- Galaga keeps the 480×272 `canvas` as the only scene target. On a `SceneManager` id
  change it copies the *previous* `canvas` into a point-filtered 480×272 `prevCanvas`
  once, then each transition frame composites `prevCanvas → canvas` into `transCanvas`
  with `v2d_transition_draw` (DISSOLVE title→stage/endless, FADE elsewhere, 0.35 s)
  and feeds `transCanvas` to the S22 CRT/SOFT/OFF blit. Grading runs on `present`
  into a 480×272 `gradeTarget` before the CRT pass (`{0.95,1.0,0.35}` for pause;
  hit flash brightness `1.0+0.35*flash` decaying over 0.15 s triggered from
  `onFighterHit`/`onFighterCaptured`). The old full-black fade overlay is only drawn
  before the first transition starts.
- No per-frame snapshot: steady frames pay one extra RT only while paused/flashing or
  transitioning; clean release log shows `FRAME frames=1800 … draw=16.56ms`, 60 fps,
  0 audio errors, `shutdown: complete`.
- Hardware capture (PCH-1000 fw 3.70, default clocks, capture build
  `v2d-50165ff-20261226T160249Z`, `/tmp/s24-galaga-cap2-run.log`): transition 2→3
  kind=2 (DISSOLVE), `TRANSITION_CAPTURE frame=69 kind=2 progress=0.52`; hit flash
  `FLASH_CAPTURE frame=1265 flash=0.89`; captures `/tmp/s24-galaga-transition.png`
  and `/tmp/s24-galaga-flash.png` (960×544). Paused gameplay capture
  `/tmp/s24-galaga-pause-clean.png` shows graded menu colours exactly matching the
  shader: cyan `(110,195,195)` and yellow `(224,224,139)` = luma blend at saturation
  0.35 × brightness 0.95 (ungraded source is `(0,255,255)`/`(255,255,0)` after the
  2× scale); `/tmp/s24-galaga-pause-clean.log` has `[galaga] paused`, `CAPTURE`, and
  steady 60 fps.
**Lesson:** snapshot only on scene change; composite and grade at the game's logical
canvas resolution before any CRT/upscale pass; keep the old fade disabled while the
transition runs; prove pause grade by probing menu-colour pixels against the shader
formula. **Evidence:** `/tmp/s24-galaga-cap2-run.log`, `/tmp/s24-galaga-transition.png`,
`/tmp/s24-galaga-flash.png`, `/tmp/s24-galaga-pause-clean.png`,
`/tmp/s24-galaga-pause-clean.log`. **Action:** `galaga-vita` `Game.cpp`/`CMakeLists.txt`,
recipe `gxm-2d-transitions-in-ports.md`.

### LL-124 — Space Invaders scene RT, state transitions and autoplay screenshot timing

Space Invaders renders gameplay/HUD/overlays into a 960×544 `s_scene_rt`, transitions
with `v2d_transition_draw` from a `s_prev_rt` snapshot taken only on state changes
(TITLE→PLAYING FADE 0.35 s, PLAYING→GAMEOVER DISSOLVE; pausing cancels an active
transition and is handled by grade) and grades the paused frame with
`{0.95,1.0,0.35}` (hit flash brightness up to 1.35). `SPACE_INVADERS_TRANSITION_SHOTS`
captures at `s_transition_time >= 0.175 s` from the state-entry timer, so it lands
near progress 0.5; settled state screenshots still fire at `state_frames == 30/60`.
Hardware runs (PCH-1000 fw 3.70, default clocks):
- 30 s autoplay+shots build `v2d-50165ff-20261226T161308Z` (`/tmp/s24-si-run.log`):
  `TRANSITIONS active`, `GRADE active`, `event=transition from=0 to=1 kind=1`,
  `si_transition_title_playing.png` at frame 70, `si_title.png` at 30,
  `si_gameplay.png` at 120, `si_paused.png` at 990, `GAME_EXIT frames=1370
  elapsed=30.03 fps=60.00 score=190 xruns=0 stream_underruns=0 clipped=0,
  tex_live=4`, `shutdown: complete`.
- Captures show the composite is real: mid-FADE mean RGB `(8.78,9.52,18.56)` matches
  the mean of title `(8.43,9.14,17.29)` and gameplay `(8.44,10.01,19.95)`
  (`(8.44,9.58,18.62)`); `si_paused.png` bright-pixel relative chroma `0.160` vs
  gameplay `0.441` (≈0.36× ≈ saturation 0.35) with mean max 11.2 vs 20.8.
- 60 s autoplay+shots build `v2d-50165ff-20261226T161603Z`
  (`/tmp/s24-si-go-run.log`): `GAME_EXIT frames=3171 elapsed=60.03 fps=60.00 score=550
  xruns=0 … tex_live=4`, `shutdown: complete`; blocking screenshot readback only
  dips the fps value printed in the window containing the shot (`GAME t=24 … fps=13`)
  while steady lines before/after are 60.0.
**Lesson:** move the whole frame into an RT first, keep state-entry timers for both
transitions and screenshots, and read the steady `GAME`/`GAME_EXIT` fps rather than
the single window that contains a blocking readback; verify a FADE numerically by
comparing frame means. **Evidence:** `/tmp/s24-si-run.log`, `/tmp/s24-si-go-run.log`,
`/tmp/s24-si_title.png`, `/tmp/s24-si_transition_title_playing.png`,
`/tmp/s24-si_gameplay.png`, `/tmp/s24-si_paused.png`. **Action:**
`space-invaders-v2d` `src/main.c`/`CMakeLists.txt`, recipe.

### LL-125 — Verify the deployed binary and probe pixels, not just a log line

During S24, a pause capture initially showed ungraded pure cyan/yellow menu text even
though the log printed `GRADE active`. Probing the drawn texture IDs with a temporary
`GRADE draw frame=… present=… target=… sat=…` log confirmed the branch ran
(`present=0x10002(480x272) target=0x10006 sat=0.35 br=0.95`), and after rebuilding
the VPK and redeploying the clean release the same pause capture produced exact
graded colours `(110,195,195)`/`(224,224,139)`. Note the CMake configure-time build
id (`v2d-50165ff-20261226T155811Z`) did not change on the incremental rebuild, so a
log line alone cannot prove which binary is running.
**Lesson:** treat a screenshot as evidence only after probing pixels against the
expected shader math; rebuild/redeploy and re-verify rather than trusting an earlier
deployment or matching build id; keep the temporary texture-ID log for diagnosing
RT-to-RT pass ordering. **Evidence:** `/tmp/s24-galaga-pause-debug.log` (probe),
`/tmp/s24-galaga-pause-clean.png` and `/tmp/s24-galaga-pause-clean.log` (clean
rebuild). **Action:** Galaga rebuild, recipe pitfalls, skill `raylib-compat-and-testing`.

### LL-126 — User Cg compile/cache and GXM parameter metadata (S25 T0)

The T0 spike compiled custom Cg through the same `SceShaccCg` path as the built-ins
on PCH-1000 fw 3.70: `fs_uniforms` 488 B, `fs_matrix` 396 B, `vs_custom` 400 B
(`sceGxmProgramCheck=0`). Enumerating GXP parameters (`sceGxmProgramGetParameterCount`/
`GetParameter`, category/type/componentCount/arraySize/resourceIndex/containerIndex)
gave the layout used by the backend: `uTint` res2 comp4; `uTime` res6 comp1;
`uWeights[2]` res0 comp1 arr2; `uMode` res7 comp1 (type 4=int);
`texture0 : TEXUNIT0` sampler res0; `uMat` comp4 arr4 (16 floats); custom VS attributes
`aPos`/`aUV`/`aColor` res0/4/8 and default uniforms `uScreen` res0 / `uOffset` res4
(container 14 for uniforms, 0 for samplers/attributes). Default uniform resource index
is the start component in the default uniform buffer; `sceGxmSetUniformDataF` accepts
componentCount up to the parameter's component*array count (e.g. 16 for `float4x4`).
User sources compile to `user_f_<hash>.gxp` / `user_v_<hash>.gxp` under the user
shader directory (FNV-1a of source+user tag+stage type, 64 KiB cap); repeat boots log
cache hits. A direct spike call to `SceShaccCg` before the module was loaded hung and
left a core dump — call `sceKernelLoadStartModule` (or let v2d load it on a cache miss)
first; `libshacccg.suprx` is still required. **Lesson:** enumerate GXP metadata on the
device before wiring uniforms; treat resource indices as component offsets; cache user
GXP blobs by content hash. **Evidence:** `/tmp/spike-deploy.log`/`/tmp/spike-device3.log`,
`docs/hardware.md` S25 table. **Action:** `v2d_vita_shader.c`, recipe
`gxm-custom-2d-shaders.md`.

### LL-127 — `sceGxmSetUniformDataF` converts integer/uint uniform inputs

The first hardware example run passed identity/tint/float/array/matrix probes but the
int-controlled scalar shader always behaved as `uMode == 0`: an `intprobe` shader
outputting `uVal/255` was black for `uVal=255` and `uVal=64`. Passing raw 32-bit int
bits through `SetShaderValue` stored them as tiny denormal floats; GXM's
`SetUniformDataF` converts float inputs to the parameter's declared type, so the GPU
received 0. Changing core uniform storage to convert INT/IVEC/UINT/UIVEC inputs to
numeric floats (`(float)(int32_t)` / `(float)(uint32_t)`) made `intprobe` produce
`255→255` and `64→64` and all scalar tests pass. Exact integer range is therefore
2^24 (float mantissa); document this for users. **Lesson:** GXM DataF is typed by the
parameter — float/vec inputs copy floats, int/uint parameters need numeric floats;
verify typed uniforms with a dedicated pixel probe. **Evidence:**
`/tmp/shaders-run2.log` (pure bits fail) vs `/tmp/shaders-run4.log` (conversion passes),
`test_shader` expected float `7.0f`. **Action:** `src/core/v2d_shader.c`, recipe, skill.

### LL-128 — 32-byte custom command, 16 KiB uniform ring and per-run snapshots

S25 kept `V2dDrawCmd` at 32 bytes: `V2D_PROG_CUSTOM=7` (`V2D_PROG_COUNT=8`),
`reserved = custom slot`, union `u.custom {texture, texture2, uniform_offset,
uniform_count}`; fixed program/fragment counts stay 7/30/37. Uniform values are packed
only for non-sampler locations (`align4(component*array)` floats per location) into a
16 KiB per-frame uniform ring when a custom run closes; `v2d_gfx_submit` resolves the
slot's parameters (vertex/fragment), uploads via `sceGxmSetUniformDataF` into the
reserved VUB/FUB, binds primary/secondary samplers, and lazily creates fragment
programs per blend. Changing a value/matrix/texture/location while the shader is
active must close/flush the current run **before** mutating the stored snapshot;
otherwise an earlier run picks up the new value. `test_shader` covers handles/limits,
uniform packing, run splitting, sampler rules, ring overflow, and `test_frame_alloc`
proves 0 allocator calls with custom texture/shape/text draws; `test_gxm_mock` checks
custom registration, uniform metadata/upload, unit-1 bind, lazy blends, stale-slot
skip and deferred retire. **Lesson:** snapshot uniforms at run close, flush before
mutating active shader state, and keep the fixed 32-byte command by reusing header
bytes + a side ring. **Evidence:** host 35/35, mock test, `examples/raylib_shaders`
40/40 hardware probes. **Action:** `v2d_shader.*`, `v2d_batch.*`, `v2d_gfx_program.c`,
`v2d_gfx_submit.c`, recipe.

### LL-129 — Custom shader fill cost, readback budget and port validation

Focused bench route 23 `custom_shader` (full-screen 960×544 single-tap user Cg with a
`uTint` uniform, `BENCH_EFFECT_ONLY` route file 23, 300 frames, default clocks
333/222/111/111, build `v2d-fe23a10-20261226T175838Z`, 3 repeats): `draw_avg_us`
10/8/9 (median 9), `cpu_avg_us` 16602/16607/16574, `wall_avg_ms`
16.625/16.630/16.606, `fps` 60.1/60.1/60.2, draws 600 / vertices 2100 / tex_sw 300 /
prog_sw 600; at 444/222/222/166 clocks it ran 5/6/6 µs draw and 60.2 fps. The
`raylib_shaders` probe app initially did ~18 blocking `LoadImageFromScreen` reads plus
`TakeScreenshot`; it passed all shader math but hit the console LL-055 stall after
~16 s. Restructuring into 8 probe frames (multi-tile grid) and saving PNGs from the
already-captured `Image` via `ExportImage` gave a 10.06 s run with **40/40 PASS**, 4
screenshots 960×544, cache hits and clean shutdown. Space Invaders
`SPACE_INVADERS_CUSTOM_SHADER=ON` (build `v2d-fe23a10-20261226T180204Z`) logged
`CUSTOM_SHADER active (Cg pause/flash)`, ran 30 s autoplay at `GAME_EXIT … fps=60.00
xruns=0 … tex_live=4`, `shutdown: complete`, and `si_paused.png` probed relative chroma
0.160 vs gameplay 0.441 / bright max 113.1 vs 175.3 (matches built-in grade); A/B
`SPACE_INVADERS_CUSTOM_SHADER=OFF` (`…T180348Z`) logged `GRADE active` only and also
ran 60.00 fps. **Lesson:** a single-tap custom shader is fill-cost equivalent to
grade; keep probe runs short by batching reads and exporting from captured images; count
core dumps before/after and remove old spike dumps. **Evidence:**
`/tmp/s25-bench333-run{1,2,3}.log`, `/tmp/shaders-run5.log`, `/tmp/s25-si-run.log`,
`/tmp/s25-si-ab-run.log`, `/tmp/s25-si_paused.png`, `/tmp/s25-si_gameplay.png`.
**Action:** `examples/raylib_shaders`, bench route 23, Space Invaders port, hardware doc.

### LL-130 — One raylib-psp sample source builds for PSP and PS Vita (`CAVE_VITA` guards)

The 4712-line single-file raylib-psp game `psp_2d_jungle_cave` (Creepy Cavern Crawl) was
ported to PS Vita inside the same sample directory: the PSP `Makefile` stays the PSP build
and a new `vita/CMakeLists.txt` compiles the **same `main.c`** against v2d 2.2.0. Every
raylib/2D call, type, enum and constant the game uses already exists in v2d headers; a host
`gcc -fsyntax-only -Wall` against v2d headers plus a PSP-shim header reported **0 errors /
0 warnings** before any guard was added. The compatibility layer is small and mechanical:
`PSP_SetVsync` → `v2d_set_vblank_interval`; `PSP_SetTextureFormat` + `PSP_TEXTURE_*` no-ops
(v2d uploads RGBA8 with mips; whole texture set ~2.05 MB); `PSP_TextCacheCreate/Replay` → a
parameter table replayed with `DrawTextEx` (same clamp rule as PSP raylib: size < 10 → 10,
spacing = size/10); `rlpsp_light2d` reimplemented on a 240x136 RT (LL-132); `psp_counters`
reimplemented on `v2d_stats`/`v2d_texture_get_stats`/`v2d_audio_stats`/`v2d_memory_stats`;
`vita_save_path()` → `v2d_user_dir()/intothecaves.sav`. Build gotchas fixed during bring-up:
file-scope `PSP_MODULE_INFO`/`PSP_MAIN_THREAD_ATTR` stubs must expand to a declaration
(`extern int cave_vita_..._dummy`), not `((void)0)`, or C rejects the statement at file
scope; the shared `psp_counters.h` needs `#include <GL/gl.h>` guarded by
`#if defined(PLATFORM_PSP)` (the PSP CFLAGS define it); the profile header include from
`vita/` is `../../../../profile` (4 levels, not 3); `V2D_TITLE_ID` is compiled into v2d
itself (log/`v2d_user_dir()` paths), so `add_compile_definitions(V2D_VITA=1
V2D_TITLE_ID="${GAME_TITLE_ID}")` must be directory-scope **before**
`add_subdirectory(v2d)` while `CAVE_*`/`FRAMES`/`VSYNC` stay target-scoped. PSP regression:
default, `CAVE_TEST` and `TITLE_TEST` builds compile with **0 warnings**; PSP-preprocessed
`main.c` contains **0** `CAVE_VITA`/`vita_`/`v2d_` tokens; the default PSP `EBOOT.PBP`
(`efa63504…`) is byte-identical across rebuilds. On PCH-1000 fw 3.70 the VPK boots the title
screen at 60 fps, synthetic Cross starts a run (`CAVE start run seed=…`), Square breaks pots,
D-pad/left-stick move and collect, Start does not exit, Circle on the title screen quits
through `CAVE quit requested` → `DONE` → `shutdown: complete` with `render targets: live=0`
and `textures: live=0`. **Lesson:** a raylib-psp 2D game shares one `main.c` cleanly with
v2d when PSP-only APIs are shimmed behind a `CAVE_VITA` define, the title ID is defined
before the v2d subdirectory, and each platform's loader macros have valid syntax at file
scope. **Evidence:** `/home/psvita/vita-work/cave-vita-evidence/` (`title_run.log`,
`capture_clean_run.log`, `interactive_a.log`, `quit_run.log`, `save_roundtrip.log`,
`psp_build_default.log`, `screenshots/`). **Action:** `vita/` + `docs/sprint-001-psvita-port.md`
in the sample, recipe `psp-sample-to-v2d-port.md`, skill.

### LL-131 — 480×272 → 960×544 on v2d via two Camera2D projections (no canvas RT)

v2d's framebuffer is fixed at 960×544, which is exactly 2× the game's 480×272 logical
screen (`VW 240 × S 2`, world `ZOOM 2.25`). Instead of rendering to a 480×272 RT and
blitting (which would collide with the non-nested `BeginTextureMode` rule when the lightmap
pass runs), both projections were doubled in place: all screen-space drawing
(`drawBackdrop`, `drawLighting`, `drawHud`, `drawTitleScreen`, credits) runs under a
`Camera2D { offset=(0,0), target=(0,0), zoom=2 }`, and `makeCaveCam()` uses
`offset=(VW*S, VH*S)=(480,272)` and `zoom=ZOOM*2=4.5` — for the same `camTX/camTY` every
world vertex maps to exactly 2× its PSP position. `v2d_batch_add_quad_fast()` →
`batch_emit_quad_prepared()` applies the active camera to every fast quad (solid rects,
sprites, `DrawTexturePro`, text glyphs) and gradients use the same camera path in
`v2d_batch_add_quad_verts()`, so no draw call coordinates were edited; camera logic
(dead-zone margins as view fractions, clamping, snapping, culling, `buildFrameLights`)
stays in logical units. At `ZOOM 2.25` a world art texel (12/18 logical px) becomes exactly
3 physical px, a tile 54×54, the player 54×72; `floorf` sprite placement and the 1/ZOOM camera
snap carry over (snap steps are 2 physical px, texel pattern stays stable). Probe on a
gameplay screenshot: the HUD panel's 1-logical-px border is 2 physical px thick
(rows y=12 and y=13 identical, y=11/14 different); all 14 screenshots are 960×544 with
~99% non-black coverage (full-screen fill, no letterbox). v2d's `v2d_batch_new_scene()`
(called by `gxm_apply_scene_state()` on both `BeginTextureMode` and `EndTextureMode`)
clears the batch camera and batch blend — the lightmap shim re-applies the 2× screen camera
after `EndTextureMode` (LL-132). **Lesson:** double Camera2D projections beat a canvas RT
for integer 2× pixel-art upscales on v2d when a mid-frame RT pass is needed; verify the
scale with a 1-px logical border probe and a world texel/tile measurement. **Evidence:**
`capture_clean_run.log` (`STATS avg_ms=16.656 fps=60.04`, frame ms 16.61–16.76,
`COUNT … draws=14384 verts=996384 commands=14384 tex_switches=4800 tex_bytes=2053444`),
`screenshots/cave_gp_000.png`, `cave_title_005.png`, probes in the sprint doc. **Action:**
`main.c` (`makeCaveCam`, frame draw block), `vita/vita_compat.c` (`vita_screen_camera`),
recipe, skill.

### LL-132 — PSP `rlpsp_light2d` semantics on a v2d render target (premultiplied additive + multiply)

The PSP lightmap helper was reimplemented behind the same API/struct fields
(`PspLight2DTarget`, `PspLight2D`, `rlpspLoadLight2DTarget`/`Begin`/`Draw`/`End`/`Unload`)
so the game's lighting code stayed untouched: `LoadRenderTexture(240,136)` (downscale 2 of
the 480×272 logical screen; 130,560 B colour + 163,840 B depth), a 64×64 white-RGB texture
with alpha `(1-d)^2` (bilinear, clamp), `Begin` = `BeginTextureMode` +
`ClearBackground(ambient)` (alpha 255) + `BLEND_ADDITIVE`, `Draw` = falloff quads at
`(pos-r)/downscale`, size `2r/downscale`, tinted `light.color`, `End` = `EndTextureMode` →
re-apply the 2× screen camera → `BeginBlendMode(BLEND_MULTIPLIED)` → full logical
`(0,0,480,272)` draw of the RT → `EndBlendMode`. Two v2d facts make this exact without
shaders: (a) uploaded RGBA8 textures are premultiplied (`premultiply_rgba()`), and ADDITIVE
is `(ONE, ONE)`, so the alpha-falloff texture adds `alpha*color` — equivalent to raylib's
additive `(SRC_ALPHA, ONE)`; (b) ambient alpha 255 keeps the lightmap opaque through
desired ONE/ONE additive accumulation, so `BLEND_MULTIPLIED` (`DST_COLOR, 1-SRC_ALPHA`)
computes `src*dst`, matching PSP's `glBlendFunc(GL_ZERO, GL_SRC_COLOR)`. Only one RT switch
per frame is used (display scenes limit 8, max 7 switches; RT `scenesPerFrame=2`); never
nest `BeginTextureMode`. Boot log:
`LIGHT2D target 240x136 downscale=2 ready=1 fallback=0` and
`CAVE lights ready=1 240x136 downscale=2 fallback=0 lights=44 glow=65540`; pixel probes on
`cave_gp_000.png`: lamp pool centre luminance 237 vs dark bottom 19 (~12.7×), torch 204,
title torch glow 97 vs dark background 25 (~3.8×). `CAVE_LIGHTS=0` builds/runs cleanly (control
arm). **Lesson:** v2d's premultiplied pipeline makes alpha-ramp additivity and opaque
multiply compositing map 1:1 to raylib/PSP lightmap math; the only extra work is restoring
the camera after the RT scene switch. **Evidence:**
`/home/psvita/vita-work/cave-vita-evidence/capture_run.log`,
`capture_clean_run.log`, `screenshots/cave_gp_000.png`, `cave_title_005.png`. **Action:**
`vita/rlpsp_light2d_vita.c`, `vita/include/platforms/rlpsp_light2d.h`, recipe, skill.

### LL-133 — Input polling, exit key, title-ID save dir and synthetic press timing

v2d polls input once per frame inside `BeginDrawing`, but `PollInputEvents()` called at loop
top (before the game's `readInput()`, outside any open frame) is the supported zero-latency
pattern: `v2d__input_update()` opens the frame's poll slot (`prev←cur`, edges computed,
`polled=1`), `v2d__input_frame_begin()` then returns 0 so `BeginDrawing` skips its own poll,
and `EndDrawing` closes the frame. `InitWindow` polls once at init. The game calls
`PollInputEvents()` before `readInput()` (guarded `CAVE_VITA`) and
`v2d_set_input_deadzone(0.0f)` after `InitWindow` (accepted, clamped 0..0.9, disables v2d's
0.2 zeroing so the game's own 0.30 deadzone + rescale runs unchanged; analog stick
`press left-stick 255 128` moved and collected pickups). `SetExitKey(KEY_NULL)` is
mandatory when START is a game button: v2d's default exit key is `KEY_ESCAPE`, mapped from
`V2D_PAD_START`/`GAMEPAD_BUTTON_MIDDLE_RIGHT`, and `WindowShouldClose()` includes
`v2d__input_exit_requested()`. `SetTargetFPS(0)` sets vblank interval 0 (uncapped) and
undoes `PSP_SetVsync`; keep `v2d_set_vblank_interval(1)` only. Saves go under
`v2d_user_dir()` = `ux0:data/<V2D_TITLE_ID>` (created by `v2d__ensure_data_dir()` in
`v2d__log_init()` at `InitWindow`); the title ID must be compiled into v2d
(`V2D_TITLE_ID` before `add_subdirectory`). Round-trip check: FTP-seeded
`intothecaves.sav` (ints 1234,7) → boot log `CAVE highscore loaded score=1234 cave=7`, title
screenshot `BEST 001234`, high-score screen `001234 / BEST CAVE 07`, clean exit
`CAVE highscore saved score=1234 cave=7`. Synthetic input via VitaCompanion: a `press
square` + `release square` pair with a 0.12 s hold was missed once while a 0.6 s hold fired
two shots and broke two pots — use ≥0.3–0.6 s holds for action buttons and verify through
logged game events (not just "Input pressed"); `press circle` on the title screen produced
`CAVE quit requested` → `close requested` → stats → `DONE` → `shutdown: complete` and the
companion then reported the app not running. **Lesson:** put `PollInputEvents()` in front
of the game's input read, disable the duplicate deadzone, clear the exit key, seed test
saves via FTP, and hold synthetic presses long enough to be sampled. **Evidence:**
`interactive_a.log`, `interactive_b.log`, `quit_run.log`, `save_roundtrip.log`,
`screenshots/cave_highscore_115_saved.png`, `cave_title_005_saved.png`. **Action:**
`vita/vita_compat.c`, `main.c` guards, recipe, skill.

### LL-134 — Reusing PlayOS visual polish for PS Vita: guard widening and v2d post-pass RT sequencing

The PlayOS sprint's polish blocks (512x272 backdrop with design-space `bgDx/bgDy`, 128 falloff,
128 glow, vignette, dust motes, 256x96 fog, `cave_playos_post_*`) were reused on Vita without a
second implementation: every `#if defined(CAVE_PLAYOS)` guard was widened to
`#if defined(CAVE_PLAYOS) || defined(CAVE_VITA)` (backdrop definition + log, `GLOW_TEX_N`,
`FOG_W/H`, vignette/dust block, init/unload/call sites) and the existing `CAVE_HD_BACKDROP` /
`CAVE_LIGHT_DOWNSCALE` / `CAVE_POST` switches were kept (Vita CMake defaults HD ON, downscale 1
validated 1..3, post OFF). `drawPlayosVignette` needed a `CAVE_VITA` branch because
`cave_playos_screen_bounds()` is PlayOS-only (Vita bounds are exactly logical 0,0,480,272). PSP
preprocess of `main.c` contains 0 `CAVE_VITA`/`vita_`/`v2d_`/`cave_playos_` tokens and PlayOS's
default expansion is unchanged (all 39 `CAVE_VITA` mentions sit in `|| defined(CAVE_VITA)`,
`#if/#elif defined(CAVE_VITA)` or `!defined(CAVE_VITA)` positions). **v2d post-pass sequencing:**
unlike PlayOS raylib (where `BeginTextureMode` switches targets), v2d rejects a nested
`BeginTextureMode` ("RT: nested BeginTextureMode ignored"). The Vita post pass therefore renders
into a 480x272 scene RT, and `rlpspBeginLight2D` calls `EndTextureMode()` before binding the
lightmap RT while `rlpspEndLight2D` resumes the scene RT via `vita_post_resume_scene()`; this is
legal because a v2d RT has one shared color buffer (`scenesPerFrame=2` is only the GXM scene
ring), so contents persist across the switch. Frame budget: scene RT begun twice (RT limit 2),
light RT once, 3 `rt_switches` (max 7), 4 display scenes (max 8). Cameras must be post-aware:
while `vita_post_active()`, `vita_screen_camera()` returns zoom 1 and `makeCaveCam()` uses the
PSP branch (`offset=(240,136)`, `zoom=2.25`); the final `EndTextureMode` + `v2d_grade_draw`
blits 480x272 -> 960x544 at 2x with identity camera (source rect `{0,0,480,272}`, no PlayOS V
flip because v2d RTs are top-down). Logs: `POST scene 480x272 ready=1`, `RT: created 480x272
... color 522240 + depth 552960`, `RT: unloaded ...`, `render targets: live=0`,
`STATS frames=600 avg_ms=16.667 fps=60.00`, `COUNT cdram=8201996`. `CAVE_POST=OFF` (the
default) is the unchanged direct 2x path. **Lesson:** widening existing platform guards is
cheaper and safer than a second polish implementation, but v2d's single-level RT rule means a
resume-scene post pass must end the current RT before the light pass. **Evidence:**
`/home/psvita/vita-work/cave-vita-evidence/polish/post/`, `polish/perf/post_on_vsync_profile.log`,
`polish/final/psp_preprocess_tokens.txt`, `polish/final/playos_guard_diff.txt`. **Action:**
`main.c` (widened guards, post-aware cameras), `vita/vita_post.c/.h`, `vita/vita_compat.c`,
`vita/rlpsp_light2d_vita.c`, recipe, skill.

### LL-135 — SGX543 fill-rate: the PlayOS glow ring does not fit on Vita; measure uncapped

A vsync-locked `STATS avg_ms=16.65` hides the real GPU load. Building with `CAVE_VSYNC=0` and
`CAVE_PROFILE=ON` (v2d spans `PROF frame_ms/wait_ms/record_ms/submit_ms`) exposed it: pre-polish
`main.c` took 11.335 ms uncapped (88 fps), nolights with HD backdrop 6.330 ms (158 fps) — i.e.
the old lit path already spent ~5 ms on lightmap + 2-ring 64x64 glow with only ~5 ms headroom,
and the PlayOS 3-ring 128x128 glow (third ring 1.15r, alpha 0.16) + downscale-1 lightmap pushed
the frame to 18.764 ms (53 fps): +6.5 ms was the glow alone (ds2 vs ds1 lightmap difference
only 0.94 ms). On Vita, keeping `GLOW_TEX_N 128` but two rings (0.40r and a slightly wider
`GLOW_OUTER_R 0.90f` at `GLOW_OUTER_A 0.28f`; PlayOS keeps its 1.15r third ring) brought the
default to 14.337 ms uncapped (69.8 fps) and 16.663 ms vsynced (60.01 fps); title screen 12.478
ms uncapped (80 fps). The larger additive quads at 2x physical resolution cost roughly 1-2 ms
per full-screen pass on SGX543. **Lesson:** never infer headroom from a vsync-locked average;
run `CAVE_VSYNC=0` + `CAVE_PROFILE=ON` and treat the PROF submit span as GPU work, then adapt
decorative fill per platform. **Evidence:** `polish/perf/old_baseline_uncapped.log`,
`nolights_hd_uncapped.log`, `lit_playos_glow_ds1_uncapped.log`, `lit_playos_glow_ds2_uncapped.log`,
`lit_vita2ring_ds1_uncapped.log`, `lit_vita2ring_ds1_vsync_profile.log`, `title_uncapped.log`.
**Action:** `main.c` `GLOW_OUTER_R/A`, `vita/psp_counters_vita.c` `PROF` line, recipe, skill.

### LL-136 — Boot cost of 512x272 NPOT backdrop textures on Vita (linear upload + CPU mips)

`STAT - STATS` times `frames` gives boot-to-first-frame (frame 0's `GetFrameTime` includes the
post-`InitWindow` init): baseline 466 ms, polished default 1112 ms (+646 ms). Instrumented
`BOOT` lines showed: backdrop bake 355 ms (layer 0 paints two design layers: 234.5 ms; layers
1/2: 80.2/40.7 ms at 333 MHz), backdrop upload 337 ms (three `512x272` images are NPOT, so v2d
uploads them as **linear** textures padded to 512x512 with a 9-level CPU mip chain,
1,398,208 B and ~112 ms each, vs 174,760 B / ~39 ms for swizzled 256x128), lights RT/glow/
falloff 75 ms, rest (atlas/title/fog/vignette/hud/audio) ~360 ms, level gen 11 ms. `-DCAVE_HD_
BACKDROP=0` boots in 627 ms; the 1.15 MB extra RT/falloff in the light path is minor. Accepted
for the Vita default because the visual gain is the sprint's goal and boot-to-title stays ~1.1 s
before frame 0; `CAVE_HD_BACKDROP=0` remains the fast-boot rollback. **Lesson:** NPOT textures
cost ~2.5x the CPU mip work and ~8x the memory of a POT swizzled upload in v2d; time boot
phases with a `GetTime()` log and record `STAT − STATS` as the boot metric. **Evidence:**
`polish/perf/boot_hd_on_60f.log`, `boot_hd_off_60f.log`, `polish/final/capture_clean_run.log`.
**Action:** `main.c` `BOOT` timings, `vita/CMakeLists.txt` options, recipe, skill.

### LL-137 — Deterministic screenshot probes and fallback parity checks

`const float t = (float)frame/60.0f` in the main loop plus `CAVE_FIXED_SEED` makes gameplay AND
title screenshots deterministic at a fixed frame, so baseline and polished captures can be
compared pixel-for-pixel without animation noise (an earlier title campfire probe looked dimmer
only because of a different flicker phase before the frame-indexed `t` was used). Probes that
worked at 960x544: backdrop texel grid (edge-step counts in a dark wall region: baseline/hdoff
mostly 4-px steps with 5 two-px steps; HD 87 two-px steps, plus zoomed crops), vignette corner
mean luminance (title corners 60.4/30.9/33.9 -> 56.1/22.7/25.6), glow halo radial profile (lamp
at r=80 physical: 57.0 -> 64.1 lum), HUD glyph luminance ratio 0.988 (unchanged). **Lesson:** a
frame-indexed animation clock turns screenshot probes into hard numbers; always capture the
fallback arm (`-DCAVE_HD_BACKDROP=0`) at the same frame and compare its edge-step distribution
to the baseline. **Evidence:** `polish/probes/probes.txt`, `polish/probes/backdrop_*_zoom.png`,
`polish/hd/hdoff/cave_gp_000.png`. **Action:** `polish/probes/probe.py`, recipe, skill.
