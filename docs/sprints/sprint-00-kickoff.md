# Sprint 00 — Kickoff and hello GXM

> Status: planned · Depends on: — · Deliverable: repo, build system, first VPK that
> initialises SceGxm and clears the screen

## Goal

Prove the whole toolchain end to end: CMake presets, VitaSDK cross build, SceGxm device
init, a clear pass, display flip, and a valid VPK. Settle the runtime shader compiler
question (`SceShaccCg` vs offline `psp2cgc`) with a real result.

## Scope / non-goals

In scope: project skeleton, presets, library target, GXM bring-up, clear, flip, shutdown,
packaging scripts, hardware run. Not in scope: raylib API beyond window init/close,
input, textures, text, audio.

## Tasks

| Id | Task | Acceptance | Status |
|---|---|---|---|
| S00-T1 | Repository skeleton: `CMakeLists.txt`, `CMakePresets.json` (`host`, `vita`), `cmake/` toolchain + VPK helper, directory layout from design §3 | `cmake --preset host` and `--preset vita` configure; empty `libv2d.a` builds both ways | planned |
| S00-T2 | GXM bring-up in `src/platform/vita/`: `sceGxmInitialize` (16 MiB parameter buffer), context, 960x544 render target, depth surface, 3 display buffers in CDRAM, sync objects, display queue, vblank callback | process starts on hardware, no error codes in log | planned |
| S00-T3 | Shader compiler spike: compile one Cg `clear` program with `SceShaccCg` at init (`libshacccg.suprx` from user), cache GXP, create fragment program; draw clear | screen clears to requested colour; if `SceShaccCg` is unusable, record the failure and switch to offline `psp2cgc` embed | planned |
| S00-T4 | Frame flip and shutdown: end scene, display queue entry, `sceGxmDisplayQueueFinish` on shutdown, module cleanup order | clean start/exit, no leak errors in log | planned |
| S00-T5 | Packaging: example `examples/hello_clear` with `sce_sys` placeholder assets, title id `V2D000001`, VPK output; `scripts/check_vpk.py`; `scripts/check_no_gl.sh` | `v2d_hello.vpk` passes `check_vpk.py`; no GL/EGL symbols in the ELF | planned |
| S00-T6 | Hardware run: install VPK, run, screenshot/log; record device, firmware, clocks, build id | screen is the clear colour at 60 Hz, process exits cleanly | planned |

## Exit criteria

- [ ] Host and Vita presets configure and build.
- [ ] VPK installs and displays a clear colour on a physical Vita.
- [ ] `scripts/check_no_gl.sh` passes.
- [ ] Shader path decision recorded in `docs/design.md` §5.4 (and the failed option's
      evidence in this file).
- [ ] Build/run instructions in `README.md` are accurate.

## Notes

- Reference only: OpenSK-Vita's `gfx_gxm.c` describes the display/fence pattern; no
  code is copied (no licence).
- `SceShaccCg` needs the user's `libshacccg.suprx`; never bundle it.
