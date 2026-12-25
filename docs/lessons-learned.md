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
