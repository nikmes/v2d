# Sprint 00 — Kickoff and hello GXM

> Status: ready (reviewed 2026-12-25) · Depends on: — · Deliverable: repo, build
> system, first VPK that initialises SceGxm and clears the screen

## Goal

Prove the whole toolchain end to end: CMake presets, VitaSDK cross build, SceGxm device
init, a clear pass, display flip, and a valid VPK. Settle the runtime shader compiler
question (`SceShaccCg` vs offline `psp2cgc`) with a real result.

## Scope / non-goals

In scope: project skeleton, presets, library target, GXM bring-up, clear, flip, shutdown,
packaging scripts, hardware run. Not in scope: raylib API beyond window init/close,
input, textures, text, audio, depth/stencil (added when a feature needs it).

## Prerequisites (verified 2026-12-25)

- VitaSDK 2026.08 at `/home/psvita/vitasdk` (`VITASDK` set; `arm-vita-eabi-gcc` 15.2.0,
  `vita-elf-create`, `vita_create_vpk`, `vita.toolchain.cmake` present).
- CMake 3.28.3, Ninja 1.11.1, Python 3.
- Test console reachable through VitaCompanion at `192.168.0.109` (FTP 1337, command
  1338; host interface `wlo1`, source IP `192.168.0.139`).
  `/home/psvita/vita-work/raylib-test/deploy.sh` is the reference deploy script.
- `libshacccg.suprx` verified on the test console at
  `ur0:/data/external/libshacccg.suprx`. Never copy or commit it; users supply their own.
- No `psp2cgc` and no Wine on the build host. The offline compiler path is not a local
  fallback; if `SceShaccCg` fails, record a blocker instead.

## Tasks

| Id | Task | Acceptance | Status |
|---|---|---|---|
| S00-T1 | Repository skeleton: `CMakeLists.txt`, `CMakePresets.json` (`host` → `build/host`, `vita` → `build/vita`; toolchain from `$VITASDK`, default `/home/psvita/vitasdk`), `cmake/` VPK helper, layout from design §3, one placeholder source (e.g. `src/v2d_version.c` with `v2d_version()`) so `libv2d.a` is non-empty | `cmake --preset host` and `cmake --build --preset host` produce `libv2d.a`; `cmake --preset vita` and `cmake --build --preset vita` produce the Vita library | planned |
| S00-T2 | GXM bring-up in `src/platform/vita/`: `sceGxmInitialize` (`displayQueueMaxPendingCount=2`, display callback + data struct, `parameterBufferSize=16 MiB`), context, 960x544 render target, 3 RGBA8 colour surfaces in CDRAM (`USER_CDRAM_RW` + `sceGxmMapMemory`), sync objects, display callback waits `vblank_interval` vblanks then `sceDisplaySetFrameBuf(..., NEXTFRAME)`. No depth surface in S00 | process starts on the console with no error code in the log | planned |
| S00-T3 | Shader compiler spike: load `libshacccg.suprx` with `sceKernelLoadStartModule` (search `ur0:data/external/`, then `ur0:data/`; do not use PIB — it also loads Piglet/GL); compile the Cg `clear` vertex+fragment sources (`sceShaccCgCompileProgram`, profiles `SCE_SHACCCG_PROFILE_VP/FP`), validate with `sceGxmProgramCheck`, create and cache the GXP blob in `ux0:data/VITD00001/shaders/`; draw the clear | screen clears to the requested colour; second run loads the cached blob; if the compiler is unusable, record the exact error codes/logs and mark the sprint blocked (do not claim the `psp2cgc` fallback) | planned |
| S00-T4 | Frame flip and shutdown: end scene, display queue entry with old/new sync objects, `sceGxmDisplayQueueFinish` + `sceGxmFinish` only on shutdown, destroy context/RT/surfaces/sync in reverse order, module cleanup | clean start and exit with no error codes or dangling resources in the log | planned |
| S00-T5 | Packaging: `examples/hello_clear` with placeholder `sce_sys` assets (`make_placeholder_assets.py` pattern), title id `VITD00001` (4 letters + 5 digits), version `01.00`, VPK `v2d_hello.vpk`; `scripts/check_no_gl.sh` (fail on `gl*`/`egl*`/vitaGL symbols in the ELF or archive; `SceGxm`/`SceShaccCg` allowed); `scripts/check_vpk.py` | `v2d_hello.vpk` passes `check_vpk.py`; `check_no_gl.sh` passes | planned |
| S00-T6 | Hardware run: deploy with VitaCompanion (adapt the reference `deploy.sh`), launch, capture screen and write a log to `ux0:data/VITD00001/log.txt` (state, GXM init result, shader result, frame count); record device, firmware, clocks, build id | screen is the clear colour at 60 Hz, process exits cleanly, evidence in this file | planned |

## Exit criteria

- [ ] Prerequisites confirmed (SDK, console, `libshacccg.suprx` location).
- [ ] Host and Vita presets configure and build; `libv2d.a` non-empty both ways.
- [ ] VPK installs and displays a clear colour on a physical Vita (screen + log evidence).
- [ ] `scripts/check_no_gl.sh` and `scripts/check_vpk.py` pass on the VPK/ELF.
- [ ] Shader path decision recorded in `docs/design.md` §5.4, or the blocker written in
      this file's Notes with the exact error codes.
- [ ] Build/run instructions in `README.md` are accurate.

## Notes

- Reference only: OpenSK-Vita's `gfx_gxm.c` describes the display/fence pattern; no
  code is copied (no licence).
- `SceShaccCg` needs the user's `libshacccg.suprx`; never bundle it.
- The `SceShaccCg` module is loaded at runtime; if `sceKernelLoadStartModule` cannot
  resolve the stub after loading, record the failure before considering PIB.
- Title id was changed from `V2D000001` (fails the 4 letters + 5 digits rule) to
  `VITD00001`.
