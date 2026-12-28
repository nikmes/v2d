# v2d recipes

How to do a specific thing in this codebase, with the verification that proves it works.
Add or update a recipe whenever a sprint establishes a reusable technique or a hardware
gotcha (pair it with a `LL-NNN` entry in [lessons-learned.md](../lessons-learned.md)).

| Recipe | Use when |
|---|---|
| [vita-gxm-clear-bringup.md](vita-gxm-clear-bringup.md) | Initialising SceGxm, display buffers, context, patcher and a clear pass |
| [shacccg-runtime-shader-cache.md](shacccg-runtime-shader-cache.md) | Compiling Cg on device with `SceShaccCg` and caching GXP |
| [vitacompanion-deploy-log.md](vitacompanion-deploy-log.md) | Building, deploying to a real Vita and collecting log/pixel evidence |
| [frame-fences-and-deferred-frees.md](frame-fences-and-deferred-frees.md) | Reusing per-frame GPU memory and freeing GPU blocks without `sceGxmFinish` |
| [vita-tracelog-and-file-io.md](vita-tracelog-and-file-io.md) | TraceLog, file helpers, path policy, weak heap defaults and clean exit |
| [gxm-2d-quad-pipeline.md](gxm-2d-quad-pipeline.md) | Packed 12-byte vertices, static quad IB, command/vertex rings and submit order |
| [gxm-host-mock-test.md](gxm-host-mock-test.md) | Compile the real GXM-only gfx files on the host against a shadow `psp2/gxm.h` |
| [gxm-stencil-scissor.md](gxm-stencil-scissor.md) | Pixel-exact scissor clipping via the stencil buffer |
| [gxm-shapes-and-camera.md](gxm-shapes-and-camera.md) | Raylib-style 2D shapes and Camera2D on the batcher |
| [gxm-texture-upload-and-sprites.md](gxm-texture-upload-and-sprites.md) | Image decode, GXM texture layout/pool/handles, textured program and sprites |
| [gxm-render-targets-and-blend-modes.md](gxm-render-targets-and-blend-modes.md) | Offscreen RTs, multi-scene frames and raylib blend mode factors |
| [vita-linker-headroom.md](vita-linker-headroom.md) | Fix `vita-elf-create` text/data segment overlap when text passes 64 KiB |
| [raylib-62-compatibility-audit.md](raylib-62-compatibility-audit.md) | Check/align our API and behaviour against a raylib release (6.2 baseline, outline/colour/FPS deltas) |
| [gxm-a8-glyph-atlases-and-mask-shader.md](gxm-a8-glyph-atlases-and-mask-shader.md) | A8 single-channel textures (U8_R111), linear glyph atlas upload and the mask shader |
| [vita-font-loading-and-ttf-subset.md](vita-font-loading-and-ttf-subset.md) | Embedded default TTF subset, load-time glyph atlas, font registry and lifetime |
| [raylib-text-metrics-and-probes.md](raylib-text-metrics-and-probes.md) | raylib 6.2 text metrics and host-computed hardware text probes |
| [vita-pad-and-touch-mapping.md](vita-pad-and-touch-mapping.md) | Vita pad/stick/touch hardware mapping (Ext2 bits, panel info, deadzone, touch scaling) |
| [input-snapshot-edges-and-host-tests.md](input-snapshot-edges-and-host-tests.md) | Portable input snapshot, frame-guarded edges, key queue and host raw injection tests |
| [vita-audioout-device-and-mixer-thread.md](vita-audioout-device-and-mixer-thread.md) | Vita `sceAudioOut` port, blocking pacing, pinned mixer thread and shutdown drain |
| [audio-sound-registry-and-golden-mixer-tests.md](audio-sound-registry-and-golden-mixer-tests.md) | Sound registry/command ring, WAV storage, golden PCM mixing tests and zero-alloc check |
| [audio-music-decoders-and-fixtures.md](audio-music-decoders-and-fixtures.md) | OGG/MP3/QOA/WAV memory decoders, deterministic fixtures and cross-platform checksums |
| [audio-stream-ring-and-decode-thread.md](audio-stream-ring-and-decode-thread.md) | 64 KiB music ring, lock-free epoch seek, decode thread and per-buffer mixer hoisting |
| [audio-five-minute-soak.md](audio-five-minute-soak.md) | 300 s music+SFX soak on a real console and how to read the log |
| [raylib-62-helper-surface-and-image-formats.md](raylib-62-helper-surface-and-image-formats.md) | raylib 6.2 2D helper completion, image pixel formats, generators and PNG export |
| [vita-template-and-cmake-embedding.md](vita-template-and-cmake-embedding.md) | Template project and embedding a Vita library with `add_subdirectory` |
| [vita-screenshot-readback.md](vita-screenshot-readback.md) | Screenshot/readback via display-queue finish and VMD sync |
| [vita-benchmark-and-bottleneck-measurement.md](vita-benchmark-and-bottleneck-measurement.md) | Benchmark suite, clock/pacing probe and CPU-vs-fill attribution without a GPU timer |
| [vita-release-and-skill-promotion.md](vita-release-and-skill-promotion.md) | Release gate, version/tag procedure, soaks and skill install/validation |
| [vita-audio-stream-tracker-port.md](vita-audio-stream-tracker-port.md) | AudioStream push-ring API, tracker/generator-to-Vita port, native 960×544 re-layout and capture tour (LL-072..LL-074) |
| [raylib-2d-image-font-gaps.md](raylib-2d-image-font-gaps.md) | Glyph bitmaps/ImageText, font data/atlas/XNA/export, shapes texture, raw/GIF/cubemap images, filters (LL-075..LL-078) |
| [raylib-audio-wave-stream-extras.md](raylib-audio-wave-stream-extras.md) | Wave copy/crop/format/samples/WAV+code export, UpdateSound stop-copy, 8/16/32 stream formats, callbacks and processor chains (LL-079..LL-083) |
| [raylib-core-file-system-gaps.md](raylib-core-file-system-gaps.md) | Data utilities (hash/DEFLATE/Base64/DataAsCode), virtual cwd, file callbacks, directory scanning, modtime, platform stubs (LL-084..LL-088) |
| [raylib-window-input-desktop-gaps.md](raylib-window-input-desktop-gaps.md) | Input helpers, virtual mouse/cursor, in-process clipboard, touch gestures and fixed-display window stubs (LL-089..LL-093) |
| [vita-profiling-and-hud-workflow.md](vita-profiling-and-hud-workflow.md) | In-library profiling spans/HUD, bench runner/report/compare, profiling/gprof builds and tool/HUD detection (S18) |
| [gxm-fast-2d-record-path.md](gxm-fast-2d-record-path.md) | Direct packed-vertex ring writes, cached state/trig, fast shape/sprite/text record paths and byte-equivalence tests (S19) |
| [sdl2-to-v2d-port.md](sdl2-to-v2d-port.md) | Porting an SDL2 2D game to v2d: API mapping, native 2× layout, generated Wave audio, save/exit-key rules, autoplay/soak verification (S20) |
| [gxm-2d-effect-shader.md](gxm-2d-effect-shader.md) | Native 2D effect shader pass (scanlines/vignette/CRT/desaturate/pixelate), uniform branches, texel-space math, NONE parity, Galaga mapping, fill-cost/chain verification (S21/S22) |
| [gxm-2d-transition-and-grade.md](gxm-2d-transition-and-grade.md) | Two-texture transitions (FADE/DISSOLVE/WIPE), colour grading, GXM texture unit 1/state/mock, low-res CRT bench and focused hardware runs (S23) |
| [gxm-2d-transitions-in-ports.md](gxm-2d-transitions-in-ports.md) | Wiring S23 transitions/grading into ports: change-only snapshot RT, composite before CRT/upscale, pause/hit grade, screenshot probes and A/B toggles (S24) |
| [gxm-custom-2d-shaders.md](gxm-custom-2d-shaders.md) | User 2D Cg shaders: raylib shader API subset, SceShaccCg compile/GXP cache, uniform packing/ring, samplers, probes and pitfalls (S25) |
| [playos-polish-to-v2d-vita.md](playos-polish-to-v2d-vita.md) | Port desktop/PlayOS visual polish (HD backdrop, lightmap, glow, fog/vignette/dust, post RT pass) to a v2d Vita build via widened guards, fill-rate tuning and boot/probe measurement (LL-134..LL-137) |

## Recipe format

- **When** — the situation that calls for it.
- **Prerequisites** — files, modules, tools.
- **Steps** — the concrete calls/edits, with repo paths.
- **Verify** — how to prove it worked (log line, test, pixel value, measurement).
- **Pitfalls** — what failed and why (link the lesson).
- [raylib-compat-port-gaps-and-playos-shim.md](raylib-compat-port-gaps-and-playos-shim.md) — closing raylib 2D gaps found by a real port (font-page `DrawTexturePro`, shared-PCM sound aliases, music stream cap), PlayOS-style Vita shim + exit-key trap, RT ordering/frame-cap/native 2x output, verification checklist (LL-060..LL-065).
- [psp-sample-to-v2d-port.md](psp-sample-to-v2d-port.md) — port a raylib-psp 2D game to v2d from one shared source tree (CAVE_VITA guards, compat shims, 2x Camera2D scaling, lightmap RT, XM→OGG, input/save; LL-130..LL-133).
- [playos-polish-to-v2d-vita.md](playos-polish-to-v2d-vita.md) — reuse another platform's visual polish on the v2d Vita build: widened guards, v2d post-pass RT sequencing (no nested BeginTextureMode), SGX543 fill-rate tuning with uncapped PROF spans, NPOT boot cost, deterministic probes (LL-134..LL-137).
