# v2d — native SceGxm 2D game library for PS Vita

A small, fast, native-2D game library for PlayStation Vita homebrew. It renders directly
on SceGxm (no OpenGL, no vitaGL, no SDL graphics) and exposes the 2D subset of raylib's
API, so 2D raylib examples and game code compile with the same function names. Textures,
text, audio and input are first-class and built for the console.

**Status:** v2.2.0 — sprints 00–25 complete (custom 2D Cg shaders added); v2.x API frozen — native SceGxm bring-up, runtime shader compilation
with GXP cache, frame fences, deferred frees, `TraceLog`, file helpers, the recorded 2D
pipeline (packed 12-byte vertices, static quad IB, batcher/command ring, clear + solid
quad submit), raylib 2D shapes, Camera2D, math/colour helpers, pixel-exact stencil
scissor, textures/sprites (stb_image decode, swizzled POT / linear NPOT upload with
mips, GPU pool + generation handles, `DrawTexture*`/9-slice), and offscreen render
targets with multi-scene frames plus raylib blend modes, and TrueType text (embedded default
font, load-time A8 glyph atlases, UTF-8, measuring, `DrawFPS`) and PS Vita input (Ext2 pad,
sticks, touch, key/gamepad queries) and audio (software 32-voice mixer on
`sceAudioOut`, WAV `Sound` API, lock-free mixer thread), streaming `Music` (OGG/MP3/QOA/WAV decoders, 64 KiB stream rings, lock-free seek epoch handshake, dedicated decode thread on USER_2, 300 s music+SFX soak), and the raylib 6.2 2D helper surface (collision, rounded shapes/splines, colour/random/memory, image ops/generators/PNG export, text/string/UTF-8 helpers, `DrawTextPro`), native extensions (`v2d_stats`, `v2d_draw_sprites`, atlas packer, `v2d_last_error`), screenshots/readback, a project template and verbatim raylib examples — all verified on hardware. Release notes and the measured performance table are in [`docs/release-notes-v1.0.md`](docs/release-notes-v1.0.md); the v1.1 compat fixes (font-page `DrawTexturePro`, sound aliases, 8 music streams, wall frame time) are in [`docs/release-notes-v1.1.md`](docs/release-notes-v1.1.md); v1.2 adds the raylib `AudioStream` push API, the double-buffered `sceAudioOut` output fix and the METracker port in [`docs/release-notes-v1.2.md`](docs/release-notes-v1.2.md); v1.3 closes the 22 remaining shapes-texture, image/texture and font-data functions in [`docs/release-notes-v1.3.md`](docs/release-notes-v1.3.md); v1.4 closes the 14 remaining audio functions (wave editing/export, `UpdateSound`, 8/16/32-bit streams, callbacks and processor chains) and the stream-underflow lookahead fix in [`docs/release-notes-v1.4.md`](docs/release-notes-v1.4.md); v1.5 closes the 33 core/files/system functions (hashes/DEFLATE/Base64, data-as-code, file text/path helpers, virtual working directory, file callbacks, directory APIs, modtime, platform stubs) in [`docs/release-notes-v1.5.md`](docs/release-notes-v1.5.md); v1.6 closes the 46 window/input/desktop functions (input helpers, virtual mouse/cursor, in-process clipboard, touch gestures, fixed-display window stubs) in [`docs/release-notes-v1.6.md`](docs/release-notes-v1.6.md); v1.7 adds the profiling/benchmarking infrastructure (in-library spans/HUD, extended bench suite, repeatable device runner/report/compare, profiling build and tool/plugin detection) in [`docs/release-notes-v1.7.md`](docs/release-notes-v1.7.md). v1.8 adds the 2D CPU record-path performance pass (direct packed-vertex emitter, faster shapes/sprites/text, primitive-split bench routes) in [`docs/release-notes-v1.8.md`](docs/release-notes-v1.8.md). v1.9 validates a complete SDL2 game port (`space-invaders-v2d`), adds the getting-started guide and SDL2→v2d recipe in [`docs/release-notes-v1.9.md`](docs/release-notes-v1.9.md). v2.0 adds the native 2D effect pass (`v2d_effect_draw`: scanlines/vignette/CRT/desaturate/pixelate), hardware pixel verification, and the frozen v2.x API policy in [`docs/api-stability.md`](docs/api-stability.md) — see [`docs/release-notes-v2.0.md`](docs/release-notes-v2.0.md); v2.0.1 wires the native CRT into the Galaga port, adds effect fill-cost benchmark routes and verifies chained passes in [`docs/release-notes-v2.0.1.md`](docs/release-notes-v2.0.1.md); v2.1 adds additive transitions (FADE/DISSOLVE/WIPE), colour grading and the benchmarked low-res CRT path in [`docs/release-notes-v2.1.md`](docs/release-notes-v2.1.md). v2.1.1 wires transitions and grading into the Galaga and Space Invaders ports with hardware verification in [`docs/release-notes-v2.1.1.md`](docs/release-notes-v2.1.1.md). v2.2 adds native custom 2D shaders (raylib-compatible Cg subset, runtime SceShaccCg compile/GXP cache, uniform ring, secondary sampler) in [`docs/release-notes-v2.2.md`](docs/release-notes-v2.2.md). See [`docs/api.md`](docs/api.md) for the API/absent list. The design
and sprint plans are in [`docs/`](docs/index.md).

## Documentation

| Document | Purpose |
|---|---|
| [`docs/design.md`](docs/design.md) | Architecture, renderer, audio, API and conventions |
| [`docs/getting-started.md`](docs/getting-started.md) | End-to-end guide: template → VPK → console, assets, audio, input, logging, debugging, profiling |
| [`docs/api.md`](docs/api.md) | Public API reference, quick start, raylib 6.2 compatibility/absent list |
| [`docs/api-stability.md`](docs/api-stability.md) | v2.0 API freeze: public surface, semver, ABI and deprecation policy |
| [`docs/raylib-compat-ledger.md`](docs/raylib-compat-ledger.md) | Generated per-function compatibility ledger vs raylib 6.5-dev (progress tracking) |
| [`docs/plan.md`](docs/plan.md) | Milestones, sprint map, verification and risks |
| [`docs/release-notes-v1.0.md`](docs/release-notes-v1.0.md) | v1.0 highlights, measured performance, limitations |
| [`docs/release-notes-v1.1.md`](docs/release-notes-v1.1.md) | v1.1 compat fixes and port validation |
| [`docs/release-notes-v1.2.md`](docs/release-notes-v1.2.md) | v1.2 AudioStream API, audio output fix and METracker port |
| [`docs/release-notes-v1.3.md`](docs/release-notes-v1.3.md) | v1.3 2D shapes texture, image and font-data gaps |
| [`docs/release-notes-v1.4.md`](docs/release-notes-v1.4.md) | v1.4 audio wave/stream/processor gaps and underrun fix |
| [`docs/release-notes-v1.5.md`](docs/release-notes-v1.5.md) | v1.5 core/files/system gaps and stubs |
| [`docs/release-notes-v1.6.md`](docs/release-notes-v1.6.md) | v1.6 window/input/desktop gaps (gestures, mouse, clipboard, stubs) |
| [`docs/release-notes-v1.7.md`](docs/release-notes-v1.7.md) | v1.7 profiling/benchmarking infrastructure and HUD workflow |
| [`docs/release-notes-v1.8.md`](docs/release-notes-v1.8.md) | v1.8 2D renderer CPU performance (fast record path, shapes/sprites/text) |
| [`docs/release-notes-v1.9.md`](docs/release-notes-v1.9.md) | v1.9 real-world validation: space-invaders port, getting-started, SDL2→v2d recipe |
| [`docs/release-notes-v2.0.md`](docs/release-notes-v2.0.md) | v2.0 native 2D effects, hardware pixel verification and API freeze |
| [`docs/release-notes-v2.0.1.md`](docs/release-notes-v2.0.1.md) | v2.0.1 Galaga native CRT, effect fill-cost benchmark and chained-pass verification |
| [`docs/release-notes-v2.1.md`](docs/release-notes-v2.1.md) | v2.1 transitions, colour grading and low-res CRT benchmark |
| [`docs/release-notes-v2.1.1.md`](docs/release-notes-v2.1.1.md) | v2.1.1 transitions/grading in the Galaga and Space Invaders ports |
| [`docs/release-notes-v2.2.md`](docs/release-notes-v2.2.md) | v2.2 custom 2D shaders (Cg subset, compile/cache, uniform ring, example/bench, Space Invaders) |
| [`docs/hardware.md`](docs/hardware.md) | PS Vita hardware limits and measured costs that drive the design |
| [`docs/profiling-and-benchmarking.md`](docs/profiling-and-benchmarking.md) | Profiling/benchmarking methodology and PS Vita tools/plugins catalog |
| [`docs/sprints/`](docs/sprints/README.md) | Sprint plan (S00–S25; all done) |

## Build

```sh
# host: portable core unit tests
cmake --preset host && cmake --build --preset host && ctest --preset host

# Vita: library + examples VPK (VitaSDK in $VITASDK)
cmake --preset vita && cmake --build --preset vita

# new project from the template (v2d as a sibling or -DV2D_DIR=...)
cp -r templates/v2d_game ~/my_game && cd ~/my_game
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake -DV2D_DIR=/path/to/v2d
cmake --build build
```

Examples:

- `build/vita/examples/hello_clear/v2d_hello.vpk` — 600 frames, clear colour, 60 fps.
- `build/vita/examples/hello_frame/v2d_frame.vpk` — 60 s @ 60 fps + 10 s @ 30 fps, file
  roundtrip, timing log (about 70 s; use `--log-wait=78`).
- `build/vita/examples/hello_pipeline/v2d_pipeline.vpk` — clear + solid red quad through
  the batcher; framebuffer check shows `pixel0=0xFFA06020`, `center=0xFF0000FF`, and
  `stats: draws=1200 vertices=4200 commands=1200 frames=600`.
- `build/vita/examples/hello_scissor/v2d_scissor.vpk` — red screen with a blue
  `BeginScissorMode(200,100,300,200)` region; probes `pixel0=0xFF0000FF`,
  `probe_100_100=0xFF0000FF`, `center=0xFFFF0000`, `probe_700_400=0xFF0000FF`.
- `build/vita/examples/shapes_basic_shapes/v2d_shapes.vpk` — circle/ellipse/rect/
  triangle/poly/line/gradient demo (`center` probe and 60 fps).
- `build/vita/examples/shapes_camera_2d/v2d_camera.vpk` — Camera2D grid + rotating,
  zooming red quad (`center=0xFF0000FF`).
- `build/vita/examples/textures_basic/v2d_textures.vpk` — POT swizzled + NPOT linear
  textures, colour/orientation and mip probes; assets packed under `assets/`
  (`pixel0=0xFF0000FF`, `probe_100_100=0xFFFF00FF`, `center=0xFFFF0000`,
  `probe_700_400=0xFF0080FF`).
- `build/vita/examples/textures_sprite_animation/v2d_spritesheet.vpk` — sprite-sheet
  animation, rotation and tint.
- `build/vita/examples/textures_npatch_drawing/v2d_npatch.vpk` — 9-slice panel.
- `build/vita/examples/core_render_texture/v2d_rendertarget.vpk` — three render targets
  (320×180 scaled, 101×63 odd 1:1, 200×120 transparent composite) drawn to screen.
- `build/vita/examples/shapes_blend_modes/v2d_blendmodes.vpk` — all six raylib blend
  modes in probe cells.

- `build/vita/examples/audio_sound_loading/v2d_audioload.vpk` — WAV sounds, pause/resume,
  pitch/pan, overlap and master volume (600 frames).
- `build/vita/examples/audio_music_stream/v2d_musicstream.vpk` — Music API across
  OGG/MP3/QOA/WAV: seek, pause/resume, pitch/pan, loop toggle, music + SFX (900 frames).
- `build/vita/examples/audio_soak/v2d_audiosoak.vpk` — 300 s (18000 frames) looped OGG +
  periodic click SFX, stats every 10 s (use `--log-wait=312`).
- `build/vita/examples/audio_music_spike/v2d_musicspike.vpk` — decode-thread probe:
  per-format decode µs/RTF/checksum, 3 threads, 60 fps (300 frames).
- `templates/v2d_game/` — starter project (title ID `VDGA00001`, 60 fps, own
  `sce_sys`, `GAME_TITLE_ID` sets the VPK id and `ux0:data/<ID>`).
- `build/vita/examples/raylib_effects/v2d_effects.vpk` — native 2D effect pass
  (NONE/SCANLINES/VIGNETTE/CRT/DESATURATE/PIXELATE) over a 960×544 RT scene with
  strength/time sweep, pixel probes (`FX PASS/FAIL`), `FX SUMMARY` and 960×544
  screenshots (`fx_*.png`); log-wait ~25 s.
- `build/vita/examples/raylib_*/` — 12 verbatim raylib 6.2 examples (shapes, textures,
  text, input, render texture, camera, audio; sources keep their licence headers; assets
  are v2d fixtures/generated PNGs at `resources/...`).
- `build/vita/examples/native_bunnymark/v2d_bunnymark.vpk` — 5k sprites with
  `v2d_draw_sprites` + `v2d_stats` (SPACE/touch cycles 1k/5k/10k/20k).
- `build/vita/examples/native_atlas/v2d_atlas.vpk` — `v2d_atlas_*` packing + sprites.
- `build/vita/examples/native_text_layout/v2d_textlayout.vpk` — word wrap, `DrawTextPro`,
  `DrawTextCodepoints`, `MeasureTextCodepoints`, readback and `TakeScreenshot`.
- `build/vita/examples/bench_suite/v2d_bench.vpk` / `v2d_bench333.vpk` — clock/pacing
  probe + bunnymark 1k/5k/10k/20k, shapes, text, blit, effect pass/chain, low-res CRT,
  grade and transition routes (`effect_crt_lowres`, `grade`, `transition_fade/
  dissolve/wipe`) with `BENCH` log lines (444 MHz opt-in / default clocks);
  `-DBENCH_EFFECT_ONLY=ON` focuses one route per launch for stalled-console diagnostics.
- `build/vita/examples/stress_soak/v2d_stresssoak.vpk` — 300 s sprite + text + texture/RT/
  font churn soak (`--log-wait=315`).

Examples with `assets/` need `./scripts/deploy.sh install` once (the fast loop uploads
only `eboot.bin`).

Both use title id `VITD00001` (installing one replaces the other) and write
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
./scripts/deploy.sh install --vpk build/vita/examples/hello_frame/v2d_frame.vpk --log-wait=78
./scripts/deploy.sh --no-build --vpk build/vita/examples/hello_frame/v2d_frame.vpk
./scripts/check_no_gl.sh        # fail on any GL/EGL/vitaGL/Piglet symbol
python3 scripts/check_vpk.py build/vita/examples/hello_frame/v2d_frame.vpk
bash scripts/check_release.sh    # host tests, no-GL, API docs, VPKs, frame invariants
bash scripts/install_skill.sh    # install the psvitadeveloper skill locally
```

With more than one VPK in `build/vita`, pass `--vpk PATH` (or set `VPK=...`).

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
