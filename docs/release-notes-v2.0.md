# v2d 2.0.0 release notes

**v2.0 API freeze and native 2D effects** (Sprint 21, 2026-12-26). This milestone adds
one native SceGxm 2D post-processing pass with five built-in effects, verifies it with
hardware pixel probes and screenshots, and freezes the public 2D API for the v2.x line
(see [`api-stability.md`](api-stability.md)).

## What v2d is at v2.0

A native **SceGxm** 2D game library for PS Vita homebrew (no OpenGL/GLES/EGL/vitaGL/SDL
graphics), exposing the 2D subset of the raylib API (`include/raylib.h`) plus native
extensions (`include/v2d.h`):

- **2D rendering:** packed 12-byte vertices, static quad index buffer, per-frame
  command/vertex rings, painter's order, six blend modes, shapes/Camera2D, textures and
  sprites, render targets with multi-scene frames, pixel-exact stencil scissor.
- **Text:** embedded default TrueType font, load-time A8 glyph atlases, UTF-8,
  `DrawText*`/`MeasureText*`, `GetFontDefault`, metrics/helpers.
- **Audio:** software 32-voice mixer on `sceAudioOut` at 48 kHz, `Sound` (WAV),
  streaming `Music` (WAV/OGG/MP3/QOA with a decode thread and 64 KiB rings), the
  `AudioStream` push API, wave editing/export, callbacks and processor chains.
- **Input:** Ext2 pad, analog sticks, front/rear touch, key/gamepad queries, gestures,
  virtual mouse/cursor and clipboard.
- **Platform/core:** `TraceLog`, file/path helpers, hashes/DEFLATE/Base64, data-as-code,
  directory APIs, timing/random/memory, screenshots/readback.
- **Tooling:** project template, 12 verbatim raylib examples, gap-verification examples,
  profiling spans/HUD, benchmark suite with device runner/report/compare, and the
  `psvitadeveloper` skill draft.

## S21 highlights

### Native 2D effects (`v2d_effect_draw`)

- New public extension in `include/v2d.h`:
  ```c
  typedef enum V2dEffect {
      V2D_EFFECT_NONE = 0, V2D_EFFECT_SCANLINES, V2D_EFFECT_VIGNETTE,
      V2D_EFFECT_CRT, V2D_EFFECT_DESATURATE, V2D_EFFECT_PIXELATE,
      V2D_EFFECT_COUNT
  } V2dEffect;
  typedef struct V2dEffectParams { float strength; float time; } V2dEffectParams;
  void v2d_effect_draw(Texture2D texture, Rectangle source, Rectangle dest,
                       V2dEffect effect, const V2dEffectParams *params);
  ```
- Semantics: `params == NULL` → `{ strength = 1.0f, time = 0.0f }`; `strength` clamped
  to `[0,1]` (NaN → 0); `V2D_EFFECT_NONE` is the plain textured quad (identical to
  `DrawTexturePro`); current blend mode, painter's order, source/dest flip rules match
  `DrawTexturePro`; invalid texture/cubemap skips with a one-time warning; unknown
  effect warns once and falls back to NONE; zero allocation/locks/logging on the valid
  frame path.
- Built-in looks: **SCANLINES** (alternate source-texel rows × `1-strength*0.35`),
  **VIGNETTE** (`smoothstep(0.20,0.95,2*dot(uv-0.5,uv-0.5))`, up to `strength*0.80`),
  **CRT** (barrel warp, scanlines `strength*0.30`, horizontal RGB split `1.5*strength`
  source texels, time-driven rolling band `strength*0.06`, edge darkening
  `strength*0.45`, black outside the warp), **DESATURATE** (luma
  `0.299/0.587/0.114` mix), **PIXELATE** (texel-space block `1+floor(strength*15)`,
  sampled at block texel centres).
- Implementation: `shaders/effect_f.cg` reuses `quad_v.cg` and selects effects with
  uniform branches; `uEffect` and `uTexSize` live in the fragment default uniform
  buffer (container 14). `V2D_PROG_EFFECT` reuses the 32-byte `V2dDrawCmd`
  (`run` now `texture/effect/strength/time`), the shader table grows 6→7 with the
  existing GXP cache scheme, and all 6 blend variants are registered. `NONE` routes to
  the normal textured quad path.
- GXM mock tests cover the new program/uniform binding and submit path.

### Example and hardware verification (`examples/raylib_effects`)

- New VPK (`v2d_effects.vpk`, title `VITD00001`, default VPK count 46→47) renders a
  deterministic 960×544 render-target scene (grid, six pure colour bars, gray patch,
  thin white line, red/green split strip, gradient, text, moving marker) and verifies:
  - `V2D_EFFECT_NONE` vs `DrawTexturePro`: **full-image FNV-1a hash equal** plus exact
    probe equality;
  - every effect at strength 0 (passthrough), 0.5 and 1.0 with fixed pixel probes;
  - CRT strength 1 with `time = 3.0` (rolling band changes the center patch 128→136);
  - 960×544 screenshots for NONE/SCANLINES/VIGNETTE/CRT/DESATURATE/PIXELATE plus an
    animated CRT frame.
- Hardware run (PCH-1000, firmware 3.70, default clocks 333/222/111/111, build
  `v2d-f801be9-20261226T125321Z`, default vblank pacing):
  - First effect launch compiled `effect_f` with `SceShaccCg` (**1844 bytes**) and
    cached `ux0:data/VITD00001/shaders/effect_f_CF55D4F4.gxp`; later launches log
    `cache hit ... (1844 bytes)`.
  - `FX SUMMARY pass=38 fail=0 draws=312 vertices=19656 tex_live=2 tex_bytes=1048576
    cdram=5226496/33554432 main=0/8388608`, `shutdown: complete`, no new core dumps.
  - Measured probe values: scanline odd row 128→106 (0.5) / 83 (1.0), even unchanged;
    vignette bottom-left corner `(64,96,128)`→`(38,58,77)` (0.5) / `(13,19,26)` (1.0),
    center unchanged; CRT corner `(0,0,0)`, center split strip `(4,251,0)`→
    `(157,207,0)` (0.5) / `(240,236,0)` (1.0); desaturate red bar
    `(255,0,0)`→`(165,38,38)` (0.5) / `(76,76,76)` (1.0); pixelate block 16 makes the
    2-px white line fill block `[96..111]` (`(252,253,253)`) while block 8 drops it.
  - Record cost of one full-screen effect quad at 960×544: **min 5 µs / avg 5 µs** over
    17 single-call samples (`sceKernelGetProcessTimeWide` around the record call only;
    PCH-1000 fw 3.70; Grade D — submit/GPU fill excluded).
- Notes from validation: `BeginTextureMode` must be inside `BeginDrawing`/`EndDrawing`;
  console FPS-overlay plugin pixels occupy the top-left corner, so corner probes use
  the bottom-left; CRT barrel warp moves edge boundaries, so the channel-split probe is
  on a centred red/green strip.

### API freeze (`docs/api-stability.md`)

- Public surface = `include/raylib.h` (539 functions) + `include/v2d.h` (30 extension
  functions in v2.0); internal `v2d__` symbols are private.
- Semver: major = breaking public change, minor = additive, patch = fixes; static
  library ABI note (rebuild with the app; no cross-toolchain binary promise);
  deprecation = document + one-time warning for at least one minor before removal;
  explicit out-of-scope list (106 raylib 3D/shader/VR/automation + 9 `PSP_*` functions,
  arbitrary user shader compilation, GL backends, dynamic resolution).
- raylib compatibility ledger unchanged in raylib coverage: **515/630 implemented
  (4 parameter-name-only), 115 absent**; v2d native extensions 29→30; documented public
  functions 568→569; host tests 31→32 (new `test_effect`); default VPKs 46→47.

## Validation

- Host tests **32/32** (`ctest --preset host`), including `test_effect` (NONE parity,
  effect command fields/UVs, defaults/clamping, flips, blend/painter order/run
  splitting, one-time warnings, ring-error paths) and `test_frame_alloc` (0 allocator
  calls with an effect draw); `test_gxm_mock` updated for 7 shaders/25 fragment
  programs, `uEffect`/`uTexSize` uniform writes and effect submit.
- Release gate `scripts/check_release.sh` green: host 32, no-GL guard, API docs 569,
  ledger 515/630 + 30 extensions, `bench_report.py --self-test`, 47 example VPKs
  (`check_vpk.py` 0 errors/0 warnings), frame-path invariants.
- Hardware validation on PCH-1000 firmware 3.70, default clocks, default vblank pacing
  (see above); logs and screenshots recorded in `/tmp/s21-fx` (`log.txt`,
  `fx_none.png`, `fx_scanlines.png`, `fx_vignette.png`, `fx_crt.png`, `fx_crt_anim.png`,
  `fx_desaturate.png`, `fx_pixelate.png`).
- Final 2.0.0 rebuild (version string `2.0.0`, build `v2d-f801be9-20261226T130036Z`)
  re-ran `v2d_effects.vpk` on the same PCH-1000: effect GXP cache hit (1844 B),
  `FX SUMMARY pass=38 fail=0`, clean `shutdown: complete`, no new core dumps.
- Prior milestones remain valid: S19 hardware A/B (shapes 38.4→14.8 ms, bunnymark 5k
  14.6→7.3 ms), S20 complete SDL2 game port, 300 s audio soak, v1.x gap suites.

## Known limitations / notes

- Effects are a fixed built-in set; arbitrary GLSL/Cg shaders and raylib `Shader`/
  `LoadShader`/`BeginShaderMode` compatibility remain out of scope. Multi-pass chains
  are possible only by managing your own render targets between passes.
- 3D models/cameras/VR/automation (106 raylib functions) and 9 `PSP_*` functions remain
  absent by design (ledger 515/630).
- The example's screenshots include the console's FPS overlay plugin in the top-left
  corner (environment plugin); probes are placed away from it.
- Fixed 960×544 framebuffer; no resizable window. First run requires the user's own
  `libshacccg.suprx`; GXP cache lives under `ux0:data/<TITLE>/shaders/`.
- Timing numbers are Grade D (CPU record call only) unless marked otherwise; no GPU
  timer exists on the Vita.
- The example VPKs share title ID `VITD00001`; install the one you want to run.
