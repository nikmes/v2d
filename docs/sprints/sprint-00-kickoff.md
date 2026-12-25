# Sprint 00 — Kickoff and hello GXM

> Status: **done** (2026-12-25) · Depends on: — · Deliverable: repo, build system,
> first VPK that initialises SceGxm and clears the screen

## Goal

Prove the whole toolchain end to end: CMake presets, VitaSDK cross build, SceGxm device
init, a clear pass, display flip, and a valid VPK. Settle the runtime shader compiler
question (`SceShaccCg` vs offline `psp2cgc`) with a real result.

## Scope / non-goals

In scope: project skeleton, presets, library target, GXM bring-up, clear, flip, shutdown,
packaging scripts, hardware run. Not in scope: raylib API beyond window init/close,
input, textures, text, audio, depth/stencil as a feature (a depth surface is bound to the
scene — see Notes).

## Prerequisites (verified 2026-12-25)

- VitaSDK 2026.08 at `/home/psvita/vitasdk` (`VITASDK` set; `arm-vita-eabi-gcc` 15.2.0,
  `vita-elf-create`, `vita_create_vpk`, `vita.toolchain.cmake` present).
- CMake 3.28.3, Ninja 1.11.1, Python 3.
- Test console reachable through VitaCompanion at `192.168.0.109` (FTP 1337, command
  1338; host interface `wlo1`, source IP `192.168.0.139`).
- `libshacccg.suprx` verified on the test console at
  `ur0:/data/external/libshacccg.suprx`. Never copy or commit it; users supply their own.
- No `psp2cgc` and no Wine on the build host; the runtime compiler path was required.

## Tasks

| Id | Task | Acceptance | Status |
|---|---|---|---|
| S00-T1 | Repository skeleton: `CMakeLists.txt`, `CMakePresets.json` (`host` → `build/host`, `vita` → `build/vita`; toolchain from `$VITASDK`, default `/home/psvita/vitasdk`), `cmake/` VPK helper, layout from design §3, placeholder source (`src/v2d_version.c` with `v2d_version()`) so `libv2d.a` is non-empty | `cmake --preset host` + build produce `libv2d.a`; `cmake --preset vita` + build produce the Vita library | **done** |
| S00-T2 | GXM bring-up in `src/platform/vita/`: `sceGxmInitialize` (`displayQueueMaxPendingCount=2`, display callback + data struct, `parameterBufferSize=16 MiB`), context, 960x544 render target, 3 RGBA8 colour surfaces in CDRAM (`USER_CDRAM_RW` + `sceGxmMapMemory`), sync objects, display callback waits `vblank_interval` vblanks then `sceDisplaySetFrameBuf(..., NEXTFRAME)` | process starts on the console with no error code in the log | **done** |
| S00-T3 | Shader compiler spike: load `libshacccg.suprx` with `sceKernelLoadStartModule` (`ur0:data/external/`, then `ur0:data/`; no PIB); `sceShaccCgSetDefaultAllocator`; compile the Cg `clear` vertex+fragment sources (`sceShaccCgCompileProgram`, profiles `VP/FP`), validate with `sceGxmProgramCheck`, cache GXP in `ux0:data/VITD00001/shaders/`, create programs, draw the clear | screen clears to the requested colour; second run loads the cached blob; failure records exact error codes | **done** |
| S00-T4 | Frame flip and shutdown: end scene, display queue entry with old/new sync objects, `sceGxmDisplayQueueFinish` + `sceGxmFinish` only on shutdown, destroy programs/patcher/context/RT/sync/memory in reverse order | clean start and exit with no error codes or dangling resources in the log | **done** |
| S00-T5 | Packaging: `examples/hello_clear` with placeholder `sce_sys` assets, title id `VITD00001`, version `01.00`, VPK `v2d_hello.vpk`; `scripts/check_no_gl.sh`; `scripts/check_vpk.py` | `v2d_hello.vpk` passes `check_vpk.py`; `check_no_gl.sh` passes | **done** |
| S00-T6 | Hardware run: deploy with VitaCompanion (`scripts/deploy.sh`), launch, fetch log from `ux0:data/VITD00001/log.txt`; record device, firmware, clocks, build id | screen clear colour verified from the framebuffer, 60 Hz pacing, clean exit | **done** |

## Exit criteria

- [x] Prerequisites confirmed (SDK, console, `libshacccg.suprx` location).
- [x] Host and Vita presets configure and build; `libv2d.a` non-empty both ways.
- [x] VPK installs and displays the clear colour on a physical Vita (framebuffer check +
      log evidence below).
- [x] `scripts/check_no_gl.sh` and `scripts/check_vpk.py` pass on the VPK/ELF.
- [x] Shader path decision recorded in `docs/design.md` §5.4 (runtime `SceShaccCg` works).
- [x] Build/run instructions in `README.md` are accurate.

## Notes

### Evidence (physical Vita, 2026-12-25)

- Console: model `0x10000`, firmware `3.70`; clocks reported by `scePower*`:
  ARM 333 / bus 222 / GPU 0 / crossbar 111 MHz; build
  `v2d 0.1.0 (v2d-5122d03-20261225T150759Z)`.
- First run: `libshacccg.suprx` loaded from `ur0:data/external/libshacccg.suprx`
  (version `SDK 3.0.0 ... shacc r13225`); compiled `clear_v` to 252 bytes and
  `clear_f` to 232 bytes; cached as
  `ux0:data/VITD00001/shaders/clear_v_6CC2E7A9.gxp` and
  `ux0:data/VITD00001/shaders/clear_f_E417C80B.gxp`.
- Second run: both shaders were loaded from the cache; `libshacccg.suprx` was not
  loaded.
- Run: 600 frames, `CloseWindow: frames=600 elapsed=9.980 s avg=60.12 fps`; per-frame
  log 16.61–16.72 ms (60 Hz vblank pacing); no error codes in the log.
- Framebuffer check after `sceGxmFinish` + `sceKernelSyncVMDomain` on the displayed
  buffer: `pixel0=0xFFA06020 center=0xFFA06020` = A 0xFF, B 0xA0, G 0x60, R 0x20 —
  exactly the requested `(0x20, 0x60, 0xA0, 0xFF)`.
- Shutdown log ends with `shutdown: complete`; no new `psp2core` dump.
- Checks: `check_vpk.py` → 0 errors, 0 warnings; `check_no_gl.sh` → OK;
  host `ctest --preset host` → 1/1 passed.

### Findings to carry into later sprints

- **`SceShaccCg` init sequence:** after `sceKernelLoadStartModule`, call
  `sceShaccCgSetDefaultAllocator(malloc, free)` before compiling. The platform returns
  `0x00000003` from `sceShaccCgInitializeCompileOptions` on firmware 3.70 (same for VP and
  FP); it is informational — the platform's own wrappers ignore it and compilation
  succeeds. Our code logs it and continues.
- **Depth/stencil surface is required for drawing:** with `depthStencil = NULL` in
  `sceGxmBeginScene`, `sceGxmDraw` returned `0x805B001F` (not in the public SDK error
  enum) and nothing was drawn. Binding an S8D24 tiled depth surface (960x544, uncached
  MAIN, background depth 1.0) and setting depth write disabled / depth func ALWAYS /
  stencil ALWAYS made the clear draw succeed (`sceGxmDraw` returns 0).
- **Aligned allocation:** the GXP buffers are 16-byte aligned via a helper that reserves
  room for its bookkeeping word; an earlier version corrupted the heap when `malloc`
  was already aligned (fixed).
- `SceShaccCg` was used at runtime only; `psp2cgc`/Wine were not present or needed.

### Lessons and recipes

- Lessons: `LL-001` … `LL-008` in `docs/lessons-learned.md`.
- Recipes: `recipes/vita-gxm-clear-bringup.md`,
  `recipes/shacccg-runtime-shader-cache.md`, `recipes/vitacompanion-deploy-log.md`.
