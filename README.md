# v2d — native SceGxm 2D game library for PS Vita

A small, fast, native-2D game library for PlayStation Vita homebrew. It renders directly
on SceGxm (no OpenGL, no vitaGL, no SDL graphics) and exposes the 2D subset of raylib's
API, so 2D raylib examples and game code compile with the same function names. Textures,
text, audio and input are first-class and built for the console.

**Status:** planning. No implementation code yet. The design and sprint plans are in
[`docs/`](docs/index.md).

## Documentation

| Document | Purpose |
|---|---|
| [`docs/design.md`](docs/design.md) | Architecture, renderer, audio, API and conventions |
| [`docs/plan.md`](docs/plan.md) | Milestones, sprint map, verification and risks |
| [`docs/hardware.md`](docs/hardware.md) | PS Vita hardware limits and measured costs that drive the design |
| [`docs/sprints/`](docs/sprints/README.md) | Sprint plan (S00–S11) |

## Planned build

```sh
# host: portable core unit tests
cmake --preset host && cmake --build --preset host && ctest --preset host

# Vita: library + examples VPK (VitaSDK in $VITASDK)
cmake --preset vita && cmake --build --preset vita
```

The Vita build links only system libraries (`SceGxm`, `SceCtrl`, `SceTouch`,
`SceAudioOut`, `SceDisplay`, `SceKernel`, `SceIofilemgr`). No OpenGL layer is used or
allowed; `scripts/check_no_gl.sh` enforces this once implementation starts.

## What v2d is not

- Not a 3D engine, model loader or shader framework.
- Not a GL/GLES/vitaGL compatibility layer.
- It does not redistribute Sony modules (such as `libshacccg.suprx`) or game assets.

## Licence

zlib. Third-party components keep their own permissive/public-domain licences
(stb, dr_*, qoa). See `LICENSE`.
