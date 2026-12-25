# v2d — native SceGxm 2D game library for PS Vita

A small, fast, native-2D game library for PlayStation Vita homebrew. It renders directly
on SceGxm (no OpenGL, no vitaGL, no SDL graphics) and exposes the 2D subset of raylib's
API, so 2D raylib examples and game code compile with the same function names. Textures,
text, audio and input are first-class and built for the console.

**Status:** Sprint 00 complete — native SceGxm bring-up, runtime shader compilation with
GXP cache, clear pass and the first hardware-verified VPK. The design and sprint plans are
in [`docs/`](docs/index.md).

## Documentation

| Document | Purpose |
|---|---|
| [`docs/design.md`](docs/design.md) | Architecture, renderer, audio, API and conventions |
| [`docs/plan.md`](docs/plan.md) | Milestones, sprint map, verification and risks |
| [`docs/hardware.md`](docs/hardware.md) | PS Vita hardware limits and measured costs that drive the design |
| [`docs/sprints/`](docs/sprints/README.md) | Sprint plan (S00–S11) |

## Build

```sh
# host: portable core unit tests
cmake --preset host && cmake --build --preset host && ctest --preset host

# Vita: library + examples VPK (VitaSDK in $VITASDK)
cmake --preset vita && cmake --build --preset vita
```

The Sprint 00 example VPK is `build/vita/examples/hello_clear/v2d_hello.vpk`
(title id `VITD00001`). On the console it writes
`ux0:data/VITD00001/log.txt` (GXM init, shader compile/cache, frame timing, framebuffer
check).

## Run on hardware

The Vita needs `libshacccg.suprx` — the user's own copy, placed at
`ur0:data/external/libshacccg.suprx` or `ur0:data/libshacccg.suprx` (never bundled).
The first run compiles the shaders and caches GXP files under
`ux0:data/VITD00001/shaders/`; later runs load the cache and do not need the compiler
module.

With VitaCompanion reachable on the network (defaults in `scripts/deploy.sh`):

```sh
./scripts/deploy.sh install     # first install: stage, promote, launch, fetch log
./scripts/deploy.sh --no-build  # fast loop: upload eboot.bin, launch, fetch log
./scripts/check_no_gl.sh        # fail on any GL/EGL/vitaGL/Piglet symbol
python3 scripts/check_vpk.py build/vita/examples/hello_clear/v2d_hello.vpk
```

The Vita build links only system libraries (`SceGxm`, `SceCtrl`, `SceTouch`,
`SceAudioOut`, `SceDisplay`, `SceKernel`, `SceIofilemgr`, `SceShaccCg`). No OpenGL layer
is used or allowed; `scripts/check_no_gl.sh` enforces this.

## What v2d is not

- Not a 3D engine, model loader or shader framework.
- Not a GL/GLES/vitaGL compatibility layer.
- It does not redistribute Sony modules (such as `libshacccg.suprx`) or game assets.

## Licence

zlib. Third-party components keep their own permissive/public-domain licences
(stb, dr_*, qoa). See `LICENSE`.
