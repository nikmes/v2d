# v2d design

> Status: agreed · 2026-12-23
> Scope: v1.0 (2D only, native SceGxm, PS Vita homebrew)

## 1. Purpose

v2d is a native 2D game library for PS Vita homebrew that is:

- **easy like raylib** — the public surface is raylib's 2D API (same names, types and
  call order), so 2D raylib code and examples compile with little or no change;
- **native** — SceGxm only, no OpenGL/GLES/vitaGL/SDL graphics, no GL translation layer;
- **complete for 2D** — shapes, sprites, textures, TrueType text, render targets, input
  and audio in one library;
- **fast by default** — recording into a frame buffer, packed vertices, state/program
  caching, mipmapped textures, glyph atlases, lock-free audio mixing;
- **honest** — every performance claim is measured on a physical Vita.

Non-goals for v1.0: 3D models, shaders/GLSL, post-processing frameworks, networking,
video playback, PSP compatibility, Vita3K-only features, GL compatibility layers.

Planned roadmap (2026-12-28): S26–S29 (v2.3–v2.6) add the raylib 6.5-dev 3D surface
on native SceGxm — 3D pipeline/camera/primitives, meshes/materials/3D collision,
models/loaders/skeletal animation, automation/VR and `PSP_*` compatibility — targeting
630/630 functions and 56/56 types. See [plan.md](plan.md) and
[sprints/README.md](sprints/README.md).

## 2. Target and constraints

Facts and measured costs are in [hardware.md](hardware.md). The design choices that
follow from them:

- Draw count matters (~1.7 µs GPU per tiny draw) and switches cost ~2.5 µs CPU each →
  batch consecutive same-state draws; keep text and sprites in atlases.
- Alpha blending is ~16x an opaque layer → premultiplied alpha and no unnecessary
  full-screen blended passes; no full-screen blend in the library itself.
- Minifying textures without mips is ~8x slower → generate a mip chain at upload.
- 3 user cores → main thread renders, mixer runs on one more core, optional IO on the
  third; no more threads are created by the library.
- Memory is plentiful compared with PSP but still pooled: CDRAM for display, textures
  and atlases; uncached MAIN for rings and depth; no malloc in the frame loop.

## 3. Layers and repository layout

```
include/raylib.h        public: raylib-compatible 2D API
include/v2d.h           public: native extensions (stats, batch, atlas, misc)
src/core/               portable C11 engine: frame ring, batcher, math, image,
                        font/text, audio mixer (no platform headers; host-testable)
src/api/                raylib wrappers + v2d extension wrappers (thin, no logic)
src/gfx/vita/           the only SceGxm code: device, display, programs,
                        textures, state cache, submit, render targets
src/platform/vita/      init/heap, display callback, input, files, time,
                        threads, audio output device
src/audio/              decoder glue, stream ring (portable)
shaders/                fixed Cg program sources + build/embed step
examples/               raylib-style 2D examples and native examples
tests/                  host unit tests; tests/gxm_mock (clean-room GXM stand-in)
cmake/                  presets, Vita toolchain, VPK helper
scripts/                check_no_gl.sh, build/measure helpers
tools/                  optional offline tools (atlas, shader cache inspection)
```

Dependency direction is one-way: `api` → `core` → platform interface; `gfx/vita` and
`platform/vita` implement the interface. Portable code never includes a `psp2/*` or
`vita2d`-style header; platform code never reaches into core internals.

## 4. Public API

### 4.1 raylib-compatible 2D subset (`raylib.h`)

Baseline: **raylib 6.2** (latest release, 2026-10-15; verified 2026-12-25). For this 2D
subset the structs and functions are unchanged from 5.5; `Vector2*`/`Clamp`/`Lerp` and
`GetTextureWidth/Height` are kept in `raylib.h` as a superset of 6.2, and font loading
follows 6.2 (only glyphs present in the font are stored). Same names, types and
semantics as raylib for the following groups. Types are raylib's:
`Vector2`, `Rectangle`, `Color`, `Image`, `Texture2D`, `RenderTexture2D`, `Font`,
`Sound`, `Music`, `Camera2D`, `Wave`, `AudioStream`, plus the `KEY_*`, `GAMEPAD_BUTTON_*`,
`GAMEPAD_AXIS_*`, `BLEND_*`, `TEXTURE_FILTER_*`, `TEXTURE_WRAP_*` enums.

| Group | Functions (v1) |
|---|---|
| Window / frame | `InitWindow`, `CloseWindow`, `WindowShouldClose`, `SetTargetFPS`, `GetFPS`, `GetFrameTime`, `GetTime`, `SetConfigFlags`, `IsWindowReady`, `GetScreenWidth`, `GetScreenHeight`, `ToggleFullscreen` (no-op/log) |
| Drawing | `BeginDrawing`, `EndDrawing`, `ClearBackground`, `BeginBlendMode`, `EndBlendMode`, `BeginScissorMode`, `EndScissorMode`, `BeginMode2D`, `EndMode2D` |
| Shapes | `DrawPixel`, `DrawLine*`, `DrawRectangle*` (incl. `V`, `Rec`, `Lines*`, `Gradient*`), `DrawCircle*`, `DrawTriangle*`, `DrawPoly*`, `DrawRing*`, `DrawEllipse*` |
| Textures | `LoadImage*`, `UnloadImage`, `LoadTexture`, `LoadTextureFromImage`, `UnloadTexture`, `DrawTexture*` (`V`, `Ex`, `Rec`, `Pro`), `SetTextureFilter`, `SetTextureWrap`, `GetTextureWidth/Height` |
| Render textures | `LoadRenderTexture`, `UnloadRenderTexture`, `BeginTextureMode`, `EndTextureMode` |
| Text | `LoadFont`, `LoadFontEx`, `LoadFontFromMemory`, `UnloadFont`, `IsFontValid`, `DrawText`, `DrawTextEx`, `DrawTextCodepoint`, `MeasureText`, `MeasureTextEx`, `GetFontDefault`, `DrawFPS`, `SetTextLineSpacing`, `TextFormat` |
| Input | `IsKeyPressed/Down/Released/Up`, `GetKeyPressed`, `PollInputEvents`, `SetExitKey`, `IsGamepadAvailable`, `GetGamepadName`, `IsGamepadButtonPressed/Down/Released/Up`, `GetGamepadButtonPressed`, `GetGamepadAxisCount`, `GetGamepadAxisMovement`, `GetTouchX/Y`, `GetTouchPosition`, `GetTouchPointId`, `GetTouchPointCount` (`IsTouchDown` does not exist in raylib 6.2) |
| Audio | `InitAudioDevice`, `CloseAudioDevice`, `IsAudioDeviceReady`, `SetMasterVolume`, `GetMasterVolume`, `LoadWave`, `LoadWaveFromMemory`, `IsWaveValid`, `UnloadWave`, `LoadSound`, `LoadSoundFromWave`, `IsSoundValid`, `UnloadSound`, `PlaySound`, `StopSound`, `PauseSound`, `ResumeSound`, `IsSoundPlaying`, `SetSoundVolume/Pitch/Pan`, `LoadMusicStream`, `LoadMusicStreamFromMemory`, `IsMusicValid`, `UnloadMusicStream`, `PlayMusicStream`, `UpdateMusicStream`, `StopMusicStream`, `PauseMusicStream`, `ResumeMusicStream`, `IsMusicStreamPlaying`, `SetMusicVolume/Pitch/Pan` (looping is the `Music.looping` field; `SetMusicLooping` is not a raylib 6.2 function), `GetMusicTimeLength`, `GetMusicTimePlayed`, `SeekMusicStream` |
| Files / log | `LoadFileData`, `SaveFileData`, `FileExists`, `DirectoryExists`, `GetFileLength`, `TraceLog`, `SetTraceLogLevel` |
| Math / colour | raymath subset for 2D (`Vector2*`, `Clamp`, `Lerp`), `Color*` helpers (`ColorFromHSV`, `Fade`, `ColorAlpha`, `ColorBrightness`, …) |

S10 completes the remaining raylib 6.2 2D helpers (collision + `GetCollisionRec`,
rounded rects, splines/`GetSplinePoint*`, bezier/dashed lines, colour ops + `GetColor`,
random/memory helpers, image ops/draw/generators/export, codepoint/UTF-8/glyph/string
text helpers, `DrawTextPro`/`DrawTextCodepoints`/`MeasureTextCodepoints`,
`LoadRenderTextureEx`/`GetRenderWidth/Height`, window/monitor state stubs, file/path
helpers). Image ops support the 7 8-bit uncompressed `PixelFormat`s (uploads remain
RGBA8); 16/32-bit formats, text-in-image/font-data APIs, image animations/heavy
filters, audio streams, mouse/gestures/cursors/clipboard/dropped files, 3D and
shaders stay absent (see `docs/sprints/sprint-10-extensions-examples-docs.md`).

### 4.2 Compatibility rules

- `Texture2D`, `Font`, `Sound`, `Music`, `RenderTexture2D` keep raylib's struct fields so
  code compiles, but `id`/internal fields are **opaque generation handles**: callers must
  only pass them back to the library. Writing them is unsupported.
- 2D draw calls are recorded in painter's order. There is no z-buffer or layer sorting:
  overlapping translucent draws appear in call order, exactly as raylib defines.
- `LoadShader`/`SetShaderValue` are not part of the 2D subset; shaders cannot be compiled
  from GLSL on GXM. Shader-like effects are library features selected by name in `v2d.h`
  (e.g. additive blend is `BeginBlendMode(BLEND_ADDITIVE)`).
- 3D, models, lighting and GL-specific calls are absent from `raylib.h` in v2.2.0; a
  program that uses them fails to compile rather than linking an emulation. The 3D
  surface is planned for S26–S29 (v2.3–v2.6, see [plan.md](plan.md)); GL-specific
  shader source compatibility stays out of scope.

### 4.3 Native extensions (`v2d.h`)

Additions that raylib cannot express, all optional for raylib-style code:

- `v2d_stats(V2dStats*)` — cumulative counters since `InitWindow`: frames, draws,
  vertices, commands, actual texture/program switches, live texture bytes/live/peak,
  text fonts/glyphs/pages/bytes, audio buffers/voices/xruns, and pool usage.
  `v2d_texture_get_stats(V2dTextureStats*)` and `v2d_memory_stats(V2dMemoryStats*)`
  expose texture and CDRAM/MAIN/audio-block accounting; detailed audio/music stats
  remain in `v2d_audio_stats()`.
- `v2d_flush()` — close the open batch run without submitting (submission happens at
  scene end/`EndDrawing`).
- `v2d_draw_sprites(Texture2D, const V2dSprite*, int)` — one call for many quads with
  per-sprite source rect, centre position, rotation, uniform scale and tint; recorded
  in order under the current blend/camera/scissor, consecutive same-texture calls merge
  into one RGBA run.
- `v2d_atlas_create/add/finalize/count/entries/free` — runtime shelf/MaxRects atlas
  builder with `V2dAtlasEntry` rects (CPU only, no GPU calls; entries are invalidated
  after free; `add` after `finalize` returns 0).
- `v2d_last_error()` — `const char *` last error message (empty string before any
  error; main-thread only, static buffer).
- Logging uses raylib's `SetTraceLogCallback`/`SetTraceLogLevel` (S01); there is no
  separate `v2d_log_set_callback`.
- `v2d_set_vblank_interval(n)` — 1 (60 Hz), 2 (30 Hz), 0 (uncapped, measurement only).
- `v2d_audio_stats()` — voices, sounds, buffers/frames, mix time, xruns, errors,
  reopens, stolen, memory (added in S08); S09 appends music fields (`music_live`,
  `music_underruns`, `decode_errors`, `music_mem_used`, `music_mem_peak`).
- `v2d_screenshot(const char *fileName)` — screenshot to PNG via the front display
  buffer (S10; raylib `TakeScreenshot` has the same path policy: relative names are
  written under `v2d_user_dir()`); blocking, call outside a frame. `LoadImageFromScreen`
  uses the same readback.
- `v2d_request_close()` — set the close flag so `WindowShouldClose()` returns true (no
  VitaSDK exit callback exists; S07 adds the exit key, S01 adds the flag).
- `v2d_input()` (`const V2dInputState*`, S07) — read the current input snapshot:
  timestamp, pad-0 raw bits down/pressed/released, `axis[6]`, touch count/ids/positions,
  gamepad count/ready mask.
- `v2d_set_input_deadzone(float)` / `v2d_set_rear_touch(int)` — S07 input tuning
  (deadzone clamp 0..0.9; rear touch sampling off by default).
- `v2d_set_vblank_interval(int)` — 1 = 60 Hz, 2 = 30 Hz, 0 = uncapped (measurement only).
- `v2d_user_dir()` — returns the writable data root `ux0:data/VITD00001`.

## 5. Renderer (SceGxm)

### 5.1 Frame lifecycle

- 3 display buffers (960x544 RGBA8) in CDRAM; `sceGxmDisplayQueueAddEntry` with sync
  objects; display queue max pending 2; the display callback waits `vblank_interval`
  vblanks (`sceDisplayWaitVblankStartMulti`).
- `BeginDrawing` begins the first display scene (`sceGxmBeginScene`) with the
  depth/stencil surface bound (S8D24 tiled in uncached MAIN, background depth 1.0; depth
  write and test disabled — a NULL depth surface makes `sceGxmDraw` fail with
  `0x805B001F`), sets the viewport and clears via a clear program (GXM has no clear
  command). `GetFrameTime`/`GetFPS` measure the wall interval between consecutive
`EndDrawing` calls (S12: previously BeginDrawing→EndDrawing, which excluded post-draw
work and made fixed-timestep games run slow; see LL-065). `EndDrawing` ends the final
scene with a fragment notification
  `SceGxmNotification{ &slots[id % 8], id }` (8 u32 slots from
  `sceGxmGetNotificationRegion()`, ids start at 1), queues the flip once, and returns.
- **Multiple scenes per frame (S05):** `BeginTextureMode`/`EndTextureMode` switch targets
  mid-frame: flush and submit the current scene's command slice (`cmd[scene_cmd_start..]`),
  `sceGxmEndScene(ctx, NULL, NULL)`, `sceGxmBeginScene` on the new target (display or RT
  render target, color + depth/stencil surfaces), reset the gfx state and batch run state
  (camera/scissor reset, target size updated) while **keeping the per-frame ring offsets**
  (the ring segment is shared by all scenes of the frame; its budget is 1 MiB vertices +
  64 KiB commands per frame). The display render target is created with
  `scenesPerFrame = 8` (max in GXM 1..8; measured driver memory at 960×544: 1:180K,
  2:284K, 4:504K, 8:944K), allowing up to 7 texture-mode switches per frame; each RT
  render target uses `scenesPerFrame = 2`. Exceeding the switch limit logs and ignores
  the extra `BeginTextureMode`. `EndDrawing` auto-closes a still-open RT mode with a
  warning and logs the actual frame count in `stats: ... frames=`. `BeginTextureMode`
  must be called inside an active `BeginDrawing` frame (deviation from raylib,
  documented).
- No `sceGxmFinish` in the loop. `begin_frame` for frame `f` waits only for the frame
  `f-3` fence (the frame that last used this frame's ring segment) via
  `sceGxmNotificationWait`/slot poll, advances `completed` in order, and retires deferred
  frees from a fixed static queue (capacity 64, no allocation in the frame path) whose
  tag is `<= completed`. Shutdown drains the queue after `sceGxmFinish`.
- Frame ring: per-frame vertex/command segments (`frames-in-flight` segments); CPU
  records frame N while the GPU renders frame N-1. `v2d_flush`/state changes finish the
  current segment's commands.
- Shutdown calls `sceGxmFinish`, drains the display queue, destroys in dependency order.

### 5.2 Memory placement

| Data | Pool | Reason |
|---|---|---|
| Display buffers (3x RGBA8) | CDRAM | scanned out every frame |
| Textures, glyph/atlas pages, RT color buffers | CDRAM (overflow → MAIN GPU pool) | GPU read bandwidth |
| RT depth/stencil (S8D24 tiled) | CDRAM pool (or MAIN fallback), aligned 32 | on-chip depth, background clear |
| Vertex ring, command ring | uncached MAIN, per frame segment (3 × (1 MiB + 64 KiB)) | CPU-written every frame |
| Depth/stencil (optional) | uncached MAIN, tiled, no force load/store | on-chip depth, cleared by background |
| Shader patcher buffer, USSE code | uncached MAIN | required mappings |
| Resource tables / handles | cached CPU heap | CPU must not read GPU memory in the loop |

Pools are `sceKernelAllocMemBlock` blocks mapped once with `sceGxmMapMemory`, sub-
allocated by a best-fit range allocator. Defaults: CDRAM 32 MiB, MAIN GPU 8 MiB,
vertex ring 3 x 1 MiB, command ring 3 x 64 KiB. All are configurable at init and
reported by `v2d_stats()`.

### 5.3 Vertex format and batching

- Vertex (12 bytes): `s16 x,y` (1/16 pixel), `f16 u,v` (normalised), `u8x4 rgba`
  (premultiplied). One layout for shapes, sprites and glyphs.
- Static shared U16 index buffer for quads: vertices are TL,TR,BL,BR and the two
  triangles share the TR–BL diagonal — pattern `(0,1,2, 1,3,2)` per quad (a `(0,1,2,
  2,3,0)` pattern is a bowtie that leaves a wedge uncovered; see LL-018). 8,192 quads max
  (32,768 vertices, 49,152 U16 indices; a 16,000-quad/96,000-index run hung hardware in
  S11 — LL-056), 98,304 bytes in uncached MAIN, built by `v2d_batch_build_quad_ib`. A full
  run is 8,192 × 48 B =
  768,000 B, so the vertex ring segment is 1 MiB.
- Draw recording: the batcher keeps one open run keyed by (fragment program/blend,
  texture handle) and records vertices + a 32-byte `V2dDrawCmd` into the per-frame rings;
  a call with the same key appends vertices; a different key, a clear/scissor command, a
  full run (8,192 quad slots) or `v2d_flush` closes the run. For RUN commands the
  command's 16-byte union carries the `uint32_t` texture generation handle (solid and
  clear runs use handle 0 and ignore it). `ClearBackground` records a CLEAR command in
  order. GXM draw calls happen only in `EndDrawing`, walking the command ring before
  `sceGxmEndScene`.
- Shapes rasterize to triangles/quads: a triangle is a 4-vertex quad (4th vertex duplicates
  the 3rd; the static IB's second triangle is degenerate) and consumes one quad slot /
  48 B. Shapes live in portable `src/core/v2d_shapes.c` and use the active batch hook.
- Camera2D transforms vertices on the CPU at record time:
  `screen = offset + rotate((world - target) * zoom, rotation)`. Draw order is never
  reordered. NEON is used where it matters (S11).
- Scissor (`BeginScissorMode`/`EndScissorMode`, absolute replace, no stack) is pixel-exact
  via the stencil buffer, because `sceGxmSetRegionClip` clips 32×32 tiles: the batch
  records `SCISSOR_SET`/`SCISSOR_OFF` commands (clamped to the screen) and packs two
  helper quads (full screen + scissor rect, colour 0,0,0,0) into the same per-frame
  vertex ring as normal geometry. Submit does: stencil ref 0, `ALWAYS`/`KEEP`/`KEEP`/
  `REPLACE`, draw the full-screen helper quads with the normal premultiplied solid
  program (transparent → colour unchanged); stencil ref 1, same state, draw the rect
  helper; then `EQUAL`/`KEEP` compareMask 0xFF writeMask 0x00 for scissored draws;
  `SCISSOR_OFF` restores `ALWAYS`/`KEEP`. Helper vertices live in the ring (not a shared
  scratch buffer) so they cannot race with another in-flight frame. Clear and solid
  draws respect the active stencil. The helper draws use the normal solid program with
  transparent vertices; a `colorMask = NONE` fragment variant was tried and painted black
  on hardware (LL-019).

### 5.4 Programs and shaders

Fixed program family, all sharing the quad vertex program:

| Program | Fragment | Blend |
|---|---|---|
| `solid` | vertex colour only | none (internal) / alpha / additive / multiplied / add-colors / subtract-colors |
| `rgba` | texture × vertex colour | none (internal) / alpha / additive / multiplied / add-colors / subtract-colors |
| `mask` | A8 glyph coverage in `.a` × vertex colour (`rgb*c`, `a*c`, premultiplied) | none (internal) / alpha / additive / multiplied / add-colors / subtract-colors (S06) |
| `clear` | full-screen colour | none (no blend, no depth) |
| `blit` | (not a separate program; RT textures are drawn by `rgba`; future optimisation) | — |

- Blend state is baked into the GXM fragment program (`SceGxmBlendInfo`), so the program
  cache key is `(fragment kind, blend mode)`. Scissor and viewport are GXM state, not
  variants.
- Uniforms: `quad_v` has a vertex default uniform `uScreen` = (2/width, -2/height, -1,
  1) written per solid run; `clear_f` has a fragment default uniform `uClearColor`
  written per clear draw. GXM default uniform buffers are per-draw ring allocations;
  uniform-buffer blocks (persistent GPU pointers) are deferred until measurements
  justify them. Per-draw data is already in vertices.
- Programs: `clear` (clear_v + clear_f, blend none), `solid` (quad_v + solid_f),
  `rgba` (quad_v + rgba_f) and `mask` (quad_v + mask_f) across blends; S05 creates 13
  fragment programs (clear × 1, solid × 6, rgba × 6); S06 adds `mask` × 6 (S06-T2) for
  19 total (`V2D_PROG_COUNT` 4; clear has no blend), 2 vertex programs; the shader
  patcher buffer is raised 128 → 256 KiB for 19 fragment programs. `quad_v` attributes: `aPos` S16×2 offset 0, `aUV` F16×2 offset 4, `aColor`
  U8N×4 offset 8, stride 12, indexSource U16. Blend NONE (internal clear) passes
  `blendInfo = NULL`; the raylib modes map to `SceGxmBlendInfo` as below (v2d inputs are
  premultiplied), mask ALL, `colorFunc`/`alphaFunc` ADD unless noted:

  | v2d blend (raylib mode) | colorSrc | colorDst | alphaSrc | alphaDst |
  |---|---|---|---|---|
  | `V2D_BLEND_ALPHA` (BLEND_ALPHA, BLEND_ALPHA_PREMULTIPLY) | ONE | ONE_MINUS_SRC_ALPHA | ONE | ONE_MINUS_SRC_ALPHA |
  | `V2D_BLEND_ADDITIVE` (BLEND_ADDITIVE) | ONE | ONE | ONE | ONE |
  | `V2D_BLEND_MULTIPLIED` (BLEND_MULTIPLIED) | DST_COLOR | ONE_MINUS_SRC_ALPHA | DST_ALPHA | ONE_MINUS_SRC_ALPHA |
  | `V2D_BLEND_ADD_COLORS` (BLEND_ADD_COLORS) | ONE | ONE | ONE | ONE |
  | `V2D_BLEND_SUBTRACT_COLORS` (BLEND_SUBTRACT_COLORS) | ONE | ONE (func SUBTRACT) | ONE | ONE (func ADD) |

  raylib 5.5's GL factors (ALPHA `SRC_ALPHA, ONE_MINUS_SRC_ALPHA`; ADDITIVE
  `SRC_ALPHA, ONE`; MULTIPLIED `DST_COLOR, ONE_MINUS_SRC_ALPHA`; ADD_COLORS `ONE, ONE`;
  SUBTRACT_COLORS `ONE, ONE, SUBTRACT`; ALPHA_PREMULTIPLY `ONE, ONE_MINUS_SRC_ALPHA`) are
  equivalent for v2d's premultiplied vertices/textures: ALPHA and ALPHA_PREMULTIPLY
  collapse to the same state in v2d. SUBTRACT_COLORS uses `SUBTRACT` for colour (`src −
  dst` verified on hardware) but `ADD` for alpha so the destination alpha stays valid
  when rendering into an RT (raylib's same GL equation would leave alpha 0). The active
  blend lives in `v2d_draw.c` and every shape/sprite run uses it.
  `BeginBlendMode`/`EndBlendMode` are single-level (End resets ALPHA; BeginDrawing resets
  ALPHA); `BLEND_CUSTOM*` log once and fall back to ALPHA.
  `rgba_f` samples texture unit 0 (`uniform sampler2D uTex : TEXUNIT0`) and returns
  `tex2D * vColor` (premultiplied texture × premultiplied vertex tint); the sampler
  parameter's resource index must be 0 (validated at program init) because
  `sceGxmSetFragmentTexture` binds unit 0. `mask_f` also samples unit 0 and returns
  `half4(vColor.rgb * t.a, vColor.a * t.a)`; since vertex tints are premultiplied, the
  sampled coverage multiplies both colour and alpha. Glyph atlas pages use
  `SCE_GXM_TEXTURE_FORMAT_U8_R111` (byte in alpha, RGB=1; `gxm.h` aliases: `A8 =
  U8_R000`, `R8 = U8_000R`). S06-T0 verified both `U8_R111` and `U8_R000` put coverage
  in `.a` on hardware; `U8_R111` is used. Atlas pages are linear 1024×1024 POT, 1 mip,
  POINT filter, CLAMP wrap.
- **Compilation (v1, verified on hardware in S00):** load `libshacccg.suprx`
  (`ur0:data/external/`, then `ur0:data/`) with `sceKernelLoadStartModule`, call
  `sceShaccCgSetDefaultAllocator(malloc, free)`, then compile the fixed Cg sources with
  `SceShaccCg` (`psp2/shacccg.h`; user supplies the module). Cache GXP blobs in
  `ux0:data/<app>/shaders/<name>_<hash>.gxp` keyed by source hash; validate with
  `sceGxmProgramCheck` before use. `sceShaccCgInitializeCompileOptions` returns a
  non-zero hint (`0x3` on firmware 3.70) that is ignored; compilation succeeds. The
  program layer takes a blob (bytes, size) from a provider, so an offline
  `psp2cgc`→GXP embed can replace or precede the runtime compiler later without changing
  the renderer.
- If `libshacccg.suprx` is absent or compilation fails, init reports the error and the
  library falls back to a clear-only error path (no silent garbage).

### 5.5 Textures, text, render targets

- **Decode**: `stb_image` (vendored under `third_party/stb/`, pinned version + licence,
  one implementation TU restricted to PNG/JPG/BMP/GIF/TGA/PSD) decodes to straight-alpha
  RGBA8 (`Image.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8`, `Image.mipmaps = 1`).
  Missing/corrupt/unsupported input logs and returns an empty image.
- **Upload**: convert to premultiplied alpha `(c*a+127)/255`; generate a full mip chain
  (box filter, `floor(log2(min(w,h)))+1` levels) by default (deviation from raylib, which
  defaults to 1 mip level; needed because minifying without mips is ~8× slower).
  Layout (verified on hardware in S04): **POT** textures use the GXM swizzled Morton
  layout (x in odd bits, y in even bits; non-square POT is a row/column of `min(w,h)²`
  squares; 32 bpp 4×4 tile order; levels packed tightly). **NPOT** textures use the
  linear layout: row stride `align(level_width, 8)` pixels and, with mipmaps, level
  offsets based on power-of-two-rounded layout dimensions `next_pot(w) × next_pot(h)`
  (40×24 × 5 mips = 10,944 B). Create the `SceGxmTexture` descriptor
  (`U8U8U8U8_ABGR`, mip count = level count, `sceGxmTextureValidate`); uploads happen at
  load time or on the main thread, never inside the frame's draw loop. The uploader
  takes a format (`RGBA8` now, `A8` hook for S06 glyph atlases) so atlases reuse the
  same path.
- **GPU memory**: textures allocate from a CDRAM pool block (default 32 MiB, sub-allocated
  best-fit, 16-byte texture alignment) with a MAIN GPU pool (8 MiB) fallback; the pool
  block is mapped once. Frees return sub-blocks to the pool after the frame fence.
- **Handles**: `Texture2D.id` is a generation handle `index | generation<<16` in a fixed
  registry (e.g. 512 entries; `Texture2D` keeps raylib's `id,width,height,mipmaps,format`
  fields). Stale handles are rejected with one log. `UnloadTexture` marks the handle dead
  immediately and defers release of the descriptor + GPU block to the fence of the last
  frame that could use it (current frame if called mid-frame, else next frame). Shutdown
  frees live textures and logs live count/bytes (`textures: live=0`).
- **Sampler**: filter/wrap live in the `SceGxmTexture` descriptor, not global state.
  `SetTextureFilter(Texture2D, int)` / `SetTextureWrap(Texture2D, int)` update the
  descriptor, bump a sampler epoch and flush the open run so the next draw re-binds the
  texture (GXM copies the descriptor when `sceGxmSetFragmentTexture` is called). GXM
  filtering is min/mag `POINT`/`LINEAR` plus a separate `sceGxmTextureSetMipFilter`
  (`ENABLED` = trilinear between mips, `DISABLED` = nearest mip). Default: LINEAR
  min/mag, mip filter ENABLED when mips > 1, wrap REPEAT. Filter mapping:
  POINT→POINT/mip off; BILINEAR→LINEAR/mip off; TRILINEAR→LINEAR/mip on; anisotropic
  maps to TRILINEAR with one log (GXM has no anisotropic filter). Wrap mapping: REPEAT,
  CLAMP, MIRROR_REPEAT→MIRROR, MIRROR_CLAMP→MIRROR_CLAMP.
- **Text (S06)**: raylib 6.2 semantics, pinned in `docs/sprints/sprint-06-text-fonts.md`.
  stb_truetype rasterizes each glyph of the requested codepoint list **once at
  `LoadFontEx` time** (`font.baseSize = fontSize`); only codepoints present in the font
  are stored (`glyphCount` = found glyphs, 6.2 behaviour; default list = 95 codepoints
  from 32). There is no per-draw rasterization: draw/measure only read the glyph table,
  so the frame path never allocates or uploads (D-014). Glyphs pack with
  `glyphPadding = 4` into linear 1024×1024 A8 pages (1 MiB each, CDRAM, POINT/CLAMP, cap
  8 pages computed at load, no eviction; overflow logs and drops glyphs). `Font.texture`
  is the page-0 generation handle; `recs`/`glyphs` are owned by the internal font entry
  keyed by that handle (`glyphs[i].image` zeroed, multi-page glyphs internal-only;
  codepoints not in the list render as `'?'`). `DrawText` uses the default font, size
  ≥ 10, spacing = size/10; `DrawTextEx` scales quads by `fontSize/baseSize`, advances by
  `advanceX*scale + spacing` (or `recs.w*scale + spacing` when `advanceX == 0`), line
  breaks add `fontSize + textLineSpacing` (default 2); glyph quads use the `mask`
  program with the active blend and the glyph's page texture as batch key.
  `MeasureTextEx` uses the same metrics (width of longest line × scale + `(chars-1) *
  spacing`, height = `fontSize` + line steps). UTF-8 decoding matches raylib
  `GetCodepointNext` (invalid bytes → `'?'`, size 1). `DrawFPS` draws
  `TextFormat("%2i FPS", GetFPS())` at size 20 in LIME/ORANGE/RED. Default font: embedded
  DejaVu Sans subset (ASCII + Latin-1 + U+2588/U+2192/U+2665/U+2022/U+2605/U+2713 = 197
  codepoints; Bitstream Vera licence, `third_party/fonts/`, `third_party/NOTICE`),
  baseSize 10, padding 4, pre-rasterized into one 1024×1024 page. `UnloadFont` retires
  atlas pages through the fence-deferred texture path; hardware-verified on Vita (S06: `text_spike`, `text_simple`, `text_font_loading`,
  `text_unicode`, `text_soak`); shutdown unloads all fonts and logs
  `text: fonts=0 glyphs=0 pages=0 bytes=0` before the texture defer drain reports
  `textures: live=0`. Every app owns the default font's 1 MiB page.
- **Render targets (S05)**: `LoadRenderTexture(width, height)` (raylib 5.5 has no depth
  parameter; 1..4096) creates a `SceGxmRenderTarget` (`scenesPerFrame = 2`), a LINEAR
  `A8B8G8R8` color surface (stride `align(width, 8)`, color buffer `stride*h*4` from the
  CDRAM/MAIN pool), an internal tiled S8D24 depth/stencil surface (stride/height aligned
  32, background depth 1.0/stencil 0, buffer from the pool) and a linear
  `U8U8U8U8_ABGR` texture descriptor over the color buffer (1 mip, LINEAR, CLAMP).
  `RenderTexture2D` keeps raylib's `{id, texture, depth}` fields: `id` is a generation
  handle in a 16-entry RT registry; `texture` is registered in the texture registry as
  **non-owned** (`UnloadTexture` on it logs and is ignored; `DrawTexture*`,
  `SetTextureFilter/Wrap` work through the normal epoch path); `depth` is `{0}` (depth
  texture not exposed). RT textures are sampled by the existing `rgba` program (no
  dedicated blit shader in S05). Hardware-verified: 320×180, 101×63 odd (color stride
  104, depth stride 128) and 200×120 sizes; same-frame sampling after `EndTextureMode`
  needs no sync flags and no V flip (RT row 0 is the top row); transparent RT pixels
  composite premultiplied over the destination. `UnloadRenderTexture` kills the RT and
  its texture handle immediately and defers destroy of `SceGxmRenderTarget` + pool frees
  + slot retire until the frame fence (`rt_defer`). `BeginTextureMode` requires an active
  `BeginDrawing` frame (outside → log + ignore), rejects nested calls and invalid
  handles; on entry it switches the scene to the RT (above), sets viewport to the RT
  size, resets camera/scissor and applies scene state. `EndTextureMode` ends and submits
  the RT scene and re-begins the display scene. RT pixels are premultiplied like all v2d
  draws, so sampling the RT with `BLEND_ALPHA` composites correctly. Shutdown drains
  `rt_defer`, frees live RTs and logs `render targets: live=%u`.

### 5.6 State cache

A small cache (reset at the start of each scene) stores the last-set viewport, cull mode,
two-sided, depth write/function, stencil function/ops/masks/ref, scissor bookkeeping,
program pair, vertex stream, texture (descriptor pointer + sampler epoch) and blend;
setters compare first and emit only on change. At the start of every scene (the display
scene at `BeginDrawing`, an RT scene at `BeginTextureMode`, the restored display scene
at `EndTextureMode`) the scene state is set explicitly: viewport enabled for the target
size, cull NONE, two-sided ENABLED with front and back state set identically (depth
write off, depth func ALWAYS, stencil ALWAYS/KEEP, stencil ref 0), so quad winding never
selects an unset back-face state. Every `sceGxm*` state call goes through this cache so
the submit path stays cheap (measured switch cost ~2.5 µs). The program/state/submit
files live in `src/gfx/vita/` and are GXM-only so a host mock can compile the real
code.

## 6. Audio

Baseline raylib 6.2 `Sound`/`Wave` semantics (pinned in
`docs/sprints/sprint-08-audio-core.md`).

- **Device**: `sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_MAIN, 512, 48000,
  SCE_AUDIO_OUT_MODE_STEREO)`; grain 512 frames (multiple of 64; hardware.md: 480
  fails `0x80260006`), 48 kHz stereo S16. Output is paced by the blocking
  `sceAudioOutOutput`; on output error the mixer thread records the code, delays
  ~250 ms, releases and reopens the port. No catch-up logic after suspend/resume.
  Teardown calls `sceAudioOutOutput(port, NULL)` to drain the last buffer before
  release (hardware: rest sample 256/768 → 0). The port is opened inside the mixer
  thread; `InitAudioDevice` waits (bounded) for its ready/error state and works with
  or without `InitWindow`. Measured (S08-T0): port handle 7, config reads back
  len 512/1024, freq 48000, mode 1, adopt 1; first buffer call returns immediately
  (0.14–0.18 ms), then ~10.4 ms per 512-frame block / ~20.3 ms per 1024-frame block
  (94/47 blocks ≈ 1001.9/1002.2 ms); `sceKernelGetThreadCpuAffinityMask` readback
  `0x20000` (pre-start; a dormant-thread change is discarded at start — the mask must
  be passed to `sceKernelCreateThread`, see LL-047).
- **Threads**: one mixer thread `v2d_audio` created in `InitAudioDevice`
  (`sceKernelCreateThread`, priority `0x10000100`, 64 KiB stack) and pinned to
  `SCE_KERNEL_CPU_MASK_USER_1` (0x20000, second user core) via the create-time
  affinity argument (a dormant-thread `sceKernelChangeThreadCpuAffinityMask` is
  discarded at start — LL-047); the mask is read back after start and logged. Main thread talks to it through a lock-free
  SPSC command ring (128 × 16 B: PLAY/STOP/PAUSE/RESUME/SET_VOLUME/SET_PITCH/SET_PAN/
  SET_MASTER/FREE_SOUND/SHUTDOWN; producer = main thread only, ordered drain, ring
  full waits/retries, never dropped). No allocation, locks or logging in the mixer
  thread; diagnostics go through shared atomics. A second thread `v2d_decode`
  (USER_2, 0x40000, same priority/stack) feeds the music stream rings and processes
  decode commands (SEEK/REWIND/UNLOAD); it sleeps 2 ms while work is pending and
  10 ms when idle. `CloseAudioDevice` joins the decode thread first, then the mixer.
- **Mixer** (`src/core/v2d_mixer.c`): 32 voices, one active voice per Sound (re-play
  restarts from frame 0; S12 click-free retrigger: an active voice being restarted is
  moved to a free slot as a 32-frame release tail with `slot=-1`, `owner_playing=NULL`,
  so repeated `PlaySound` on a still-playing sound does not cut the waveform; tails are
  dropped when a sound unloads); linear-interpolation resampling with combined step
  `source_rate * pitch / 48000` (Hermite deferred until measured — S12 measured linear
  44.1k→48k at 47 dB SNR vs polyphase on chiptune music, so 44.1 kHz assets should be
  resampled offline to 48 kHz; the MAIN port only accepts 48 kHz, `0x80260008`); mono→stereo upmix;
  stereo→stereo; equal-power pan `L = cos((pan+1)π/4)`, `R = sin((pan+1)π/4)`; per-voice
  volume × master volume; 32-frame linear attack/release ramp on play/stop (click-free;
  pause freezes); float accumulation then round + saturate to `[-32768, 32767]`; loop
  (whole and start/end) implemented for S09 Music and tested; voice stealing by oldest
  start when all 32 voices are busy. `xrun` = command drain + render > 10.67 ms or an
  output error; mix time measured on the mixer thread. S12 adds a `clipped` counter
  (samples that saturated at full scale) to `V2dAudioStats`; the Galaga 45 s autoplay
  logged 0 clipped samples with up to 9 voices.
- **Sources**: WAV (`dr_wav` v0.14.7, pinned commit) decoded to native S16 mono/stereo
  at the source sample rate (`LoadWave*`, `LoadSound*`); sounds copy PCM into the
  audio block at load; `Sound.stream.sampleRate/sampleSize=16/channels` and
  `frameCount = source frames` describe the stored data (deviation from raylib, which
  converts to device f32 stereo at load). `Music` decodes compressed sources in
  memory on the decode thread into per-stream rings; `UpdateMusicStream` syncs
  `Music.looping` and is otherwise optional (the decode thread keeps playing rings
  topped up).
- **Handles/lifecycle**: `Sound.stream.buffer` carries an opaque generation handle
  `(gen<<16)|(slot+1)` (128-entry registry in S12, up from 64; `processor = NULL`);
  stale handles are rejected, `IsSoundValid` checks the handle. **Sound aliases (S12)**:
  `LoadSoundAlias` allocates a new slot (own playing/paused/volume/pitch/pan state,
  own mixer voice keyed by slot) sharing the source PCM through a
  `V2dAudioPcmGroup {used, pcm, refs}` table; `UnloadSound`/`UnloadSoundAlias` share
  one unload path and free the PCM only when the last reference unloads (either
  order); aliases add no PCM allocation. The audio-block chunk table is 256 entries
  so 128 distinct PCM allocations still fit. `PlaySound` restarts; `StopSound` resets
  if playing; `IsSoundPlaying = playing && !paused`; defaults volume 1/pitch 1/pan 0;
  v2d clamps volume `[0,1]`, pan `[-1,1]`, pitch `[0.01,8]`, ignores pitch <= 0.
  `UnloadSound` kills the handle immediately, enqueues `FREE_SOUND` and waits (bounded
  ~50 ms) for the mixer ack before freeing the PCM block; with no device running,
  commands drain inline and the free is immediate. `CloseAudioDevice` stops the thread,
  frees all sounds/block, logs stats and is idempotent.
- **Budget**: 4 MiB MAIN audio block (`V2D_AUDIO_BLOCK_BYTES`) with a simple 16-byte
  best-fit allocator (OOM → warning + zero Sound; leak report at close); stats via
  `v2d_audio_stats()` (`V2dAudioStats`: sounds live/loaded/freed, voices active/peak,
  clipped, buffers/frames, mix_us avg/max, xruns, output_errors, reopens, stolen, mem
  used/peak, music stats).
- **Hardware note**: port rets, blocking cadence, affinity readback, buffer/xrun
  counters and 60 fps display are log-verifiable; audibility/clicks/pan perception are
  a manual listen checklist (the build machine cannot listen).
- **Music streaming (S09)**: decoders WAV (`dr_wav`), OGG (`stb_vorbis` v1.25),
  MP3 (`dr_mp3` v0.7.5), QOA (`qoa.h` + own S16 frame reader); mono/stereo, S16 at
  source rate (`Music.stream.sampleRate/sampleSize=16/channels`, `frameCount` =
  total source frames, `looping` default true). Compression source is copied into a
  heap buffer at load (sequential read once; 32 MiB cap; memory-only decoders, no
  file I/O during playback). Per-stream 64 KiB ring from the 4 MiB audio block
  (S09: max 4 streams = 256 KiB; **S12: 8 streams = 512 KiB**; power-of-two frame
  capacity). A second thread
  `v2d_decode` (priority `0x10000100`, 64 KiB stack, pinned `USER_2` 0x40000, sleep
  2 ms busy / 10 ms idle) tops up rings and owns decoder contexts; main→decode SPSC
  command ring (32: SEEK/REWIND/UNLOAD) and `MUSIC_*` mixer ops. Seek/rewind uses a
  lock-free `epoch`/`epoch_ack` handshake: decode seeks, sets `seek_pos`/`write_pos`,
  publishes `epoch`, waits for the mixer ack before writing; the mixer at buffer
  start switches epoch, resets `read_pos`/resampler/`frames_played`. Looping is done
  by the decoder (seek(0) at EOF, seamless ring; mixer wraps `frames_played` modulo
  `frameCount`); non-loop EOF stops the stream (state stopped, time 0). Mixer music
  voice: linear resampling `rate*pitch/48000`, mono→stereo, equal-power pan, 32-frame
  ramps, underrun → silence + hold position + `music_underruns`. `Music.stream.buffer`
  carries the generation handle, `ctxType`/`ctxData` are opaque. `PlayMusicStream`
  restarts a stopped stream at 0, resumes paused, no-op while playing;
  `StopMusicStream` stops/rewinds/time 0; `SeekMusicStream` clamps seconds to
  `[0, length]` and sets `frames_played` (QOA quantized to 5120 samples);
  `GetMusicTimePlayed = frames_played/sampleRate` (mixer-updated, modulo while
  looping); `UpdateMusicStream` syncs `Music.looping` and wakes decode (decode thread
  keeps rings full while playing). `SeekMusicStream` also stores `frames_played`
  synchronously so a time query right after seek is correct. **S13 adds the raylib
  `AudioStream` push API** (`LoadAudioStream`/`IsAudioStreamValid`/`UnloadAudioStream`/
  `UpdateAudioStream`/`IsAudioStreamProcessed`/`Play`/`Pause`/`Resume`/`IsPlaying`/`Stop`/
  `SetAudioStreamVolume`/`Pitch`/`Pan`/`SetAudioStreamBufferSizeDefault`): 4 slots
  (`V2D_AUDIO_MAX_STREAMS`), opaque generation handle in `AudioStream.buffer`,
  `processor=NULL`, S16 mono/stereo at any rate (linear resample to 48 kHz in the
  mixer), ring `next_pow2(max(4*chunk, 4096))` frames from the 4 MiB audio block
  (default chunk 1024 → 4096 frames = 16 KiB stereo), `UpdateAudioStream` appends
  `min(frames, free)` frames, `IsAudioStreamProcessed` = free ≥ chunk, mixer voice in
  slots 8..11 with an embedded `V2dMusicShared` (`looping=0`, `eof=0`, `total_frames=0`),
  `CMD_STREAM_*` commands and synchronous state flags; `StopAudioStream` waits for the
  mixer ack then resets ring/read/write/primed so restart begins at frame 0; a starved
  playing stream outputs silence and increments `stream_underruns`
  (`V2dAudioStats.streams_live`/`stream_underruns`). Callbacks/processors, `UpdateSound`
  and wave editing stay absent; FLAC and XM/MOD stay absent in v2d (a port supplies its
  own decoder). Output grains are double-buffered (D-052, LL-072). Measured (S09, PCH-1000
  fw 3.70, arm 333 MHz, build `v2d-ba4ff04-20261225T194704Z`): decode RTF (1024-frame
  chunks) WAV 0.0004, OGG 0.029, MP3 0.045, QOA 0.014; host and device PCM checksums
  match for all four formats after defining `DR_MP3_NO_SIMD` (dr_mp3 SIMD rounds
  differently on SSE vs NEON); decode thread `v2d_decode` mask 0x40000 logged before
  start; 3 threads keep the main loop at 60 fps with 0 xruns; mixer per-buffer
  hoisting (pan gains, resample step, music atomics) cut one-voice mix time from
  1393 to 1019 µs avg per 512-frame buffer; `audio_music_stream` 900 frames: 4
  streams, 0 underruns/decode errors, mem 0/262272 block + 0/131802 heap after unload;
  `audio_soak` 300 s results in the sprint notes.

## 7. Input

Baseline raylib 6.2 (D-031); pinned rules from the S07 review are in
`docs/sprints/sprint-07-input.md`.

- **Snapshot model:** portable core `src/core/v2d_input.c/.h` holds the snapshot
  (`down/pressed/released` masks, mapped key/gamepad bitsets, axes, touch list,
  timestamp) and every public query reads it (no platform calls per query). Platform
  `v2d_vita_input.c` gathers one raw sample per poll and commits it. Polling is
  frame-guarded: `BeginDrawing` polls at frame start; `PollInputEvents()` inside a
  frame re-polls against the same previous state (edges preserved); a between-frame
  `PollInputEvents()` owns the next frame's snapshot; `EndDrawing` clears the frame
  flag. `GetKeyPressed` is a FIFO (max 16) rebuilt per poll, popped per call, 0 when
  empty. `GetGamepadButtonPressed` resets to 0 each poll.
- **Pad:** root `sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG_WIDE)`; poll ports 0..3
  with `sceCtrlPeekBufferPositiveExt2`, falling back to `Positive2` then `Positive`
  (logged once). On hardware (S07-T0): ANALOG_WIDE ret 0, Ext2 ret 1, port 0 type 1
  (physical), ports 1..4 unpaired, sticks rest at 128. Gamepad 0 = internal pad; ports
  1..3 = paired controllers on PS TV (`sceCtrlGetControllerPortInfo` logged; ready
  when a paired controller is reported). One snapshot is taken at `InitWindow` so
  queries work before the first `BeginDrawing`.
  Physical buttons map to both `KEY_*` and `GAMEPAD_BUTTON_*`: CROSS = KEY_SPACE /
  RIGHT_FACE_DOWN, CIRCLE = KEY_BACKSPACE / RIGHT_FACE_RIGHT, SQUARE = KEY_Z /
  RIGHT_FACE_LEFT, TRIANGLE = KEY_X / RIGHT_FACE_UP, D-pad = arrows / LEFT_FACE_*,
  L/R = KEY_Q/KEY_E / TRIGGER_1, SELECT/START = KEY_TAB/KEY_ESCAPE / MIDDLE_LEFT/RIGHT,
  PSTV L2/R2/L3/R3 = KEY_LEFT/RIGHT_SHIFT / LEFT/RIGHT_CONTROL / TRIGGER_2 / THUMB.
  The physical Ext2 bits for L/R/L1/R1/L2/R2 are resolved by the S07-T0 hardware probe.
  PS button is system-intercepted and unmapped.
- **Sticks/axes:** raw 0..255 around 128 → `raw<128 ? (raw-128)/128 : (raw-128)/127`
  (0→-1, 128→0, 255→+1); per-axis deadzone (default 0.2, `v2d_set_input_deadzone`
  clamp 0..0.9, zeroing without rescale); X right positive, Y down positive (raw
  ly=0 up → -1); triggers default -1 (PSTV analog lt/rt mapped [-1..1], unverified);
  `GetGamepadAxisCount` = 6.
- **Touch:** front sampling on at init; `sceTouchGetPanelInfo` is queried per panel
  (hardware: front active area = display 0..1919×0..1087; rear Y 108..889) and maps
  the active area to 960×544 with inclusive span `(raw-minAa)*960/(maxAa-minAa+1)`
  clamped, fallback raw/2; front points first, rear opt-in via `v2d_set_rear_touch(1)`
  appended with id + 16;
  cap 8 (`MAX_TOUCH_POINTS`); inactive slots reset to `(0,0)` / id -1;
  `GetTouchPosition` returns `(-1,-1)` + warning out of range; `GetTouchX/Y` =
  `(int)position[0]`. `IsTouchDown` is not part of raylib 6.2.
- **Exit:** `SetExitKey` default `KEY_ESCAPE` (START), `KEY_NULL` disables;
  `WindowShouldClose()` = `!ready || close_requested || (exit_key != 0 &&
  IsKeyPressed(exit_key))`. `SetExitKey(KEY_NULL)` keeps a START-driven app open;
  `v2d_request_close()` still works. Motion/gestures/remapping are out of scope;
  `IsKeyPressedRepeat`/`GetKeyName`/`GetCharPressed`/`SetGamepadMappings` are absent.

## 8. Platform and files

- `platform/vita` owns: `sceKernelInit`-time setup (weak `_newlib_heap_size_user`,
  optional `scePowerSet*ClockFrequency`), module loading, exit callback, timing
  (`sceKernelGetProcessTimeWide`), files (`sceIo*` wrappers with `app0:`/`ux0:data:`
  paths), threads and sync primitives.
- Writable root: `ux0:data/<title>/` (created at init); shader cache and settings live
  there. `app0:` is read-only.
- Logging: `TraceLog`-compatible levels and formatting; default sink writes to stdout
  and an optional file; callback replaceable via `v2d_log_set_callback`.
- File helpers use `sceIo` directly (one stat + read loop), matching raylib's
  `LoadFileData`/`SaveFileData` semantics.

## 9. Memory and lifetime

- Resource handles are 32-bit generation ids (`index | generation<<16`); a stale handle
  fails validation and logs once instead of dereferencing freed GPU memory.
- Destruction is deferred: GPU memory is released only after the frame fence that
  could still reference it has completed.
- Frame temporaries come from frame rings/arenas reset at `BeginDrawing`.
- `v2d_stats()` reports per-pool used/total, live textures/fonts/sounds, draws/vertices
  per frame, and GPU frame time when the timing flag is on.

## 10. Testing and verification

- **Host tests** (`cmake --preset host`, no Vita headers): batcher order/flush rules,
  vertex/index counts, geometry (transform, clip rect math), image/mip/swizzle reference
  vectors, UTF-8 and glyph metrics, mixer golden PCM (fixed input → expected output),
  stream ring/seek math, input edge mapping.
- **GXM mock** (`tests/gxm_mock`, clean-room): a host implementation of the `sceGxm*`
  functions used by the GXM-only renderer files (`src/gfx/vita/v2d_gfx_program.c`,
  `v2d_gfx_state.c`, `v2d_gfx_submit.c`) with a minimal shadow `<psp2/gxm.h>`; validates
  call order, attribute/layout match, blend info, uniform reserve/set, stream bounds
  (registered rings), draw counts and suppressed duplicate state. Device/display code and
  the `SceShaccCg` provider stay in `src/platform/vita/` and are not mocked in S02; frame
  fences are host-tested through `v2d_frame_sync`. The gfx files compile against the mock
  (`V2D_GXM_MOCK=1`) without a Vita.
- **Vita build**: `scripts/check_no_gl.sh` scans the archive/ELF for GL/GLES/EGL/vitaGL
  symbols; `check_vpk.py` validates title id, SELF and LiveArea files.
- **Hardware**: every sprint with visible output ends with a VPK run on the console
  (screen check + log) and a recorded note (device, firmware, clocks, build id). Speed
  claims only from hardware; Vita3K is used for structure only.

## 11. Build and packaging

- CMake ≥ 3.20; presets `host` (tests) and `vita` (toolchain from `$VITASDK` or
  `/home/psvita/vitasdk`). C11, `-O2 -mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard
  -mthumb`, `-ffunction-sections -fdata-sections -Wl,--gc-sections`.
- Library `v2d` (static) plus example executables; VPK helper in `cmake/` using
  `vita_create_self`/`vita_create_vpk` with placeholder LiveArea assets.
- No link dependency on vitaGL/SDL/pib except the `SceShaccCg` stub (runtime shader
  compile path). `libshacccg.suprx` is never bundled.

## 12. Conventions

- C11, no C++ runtime; `snake_case` functions, `V2d`/`v2d_` internal types, raylib names
  in the public compat header.
- Public header is self-contained and C++-guarded; internal headers are not installed.
- Errors: functions return `0`/`NULL`/`false` and log; `v2d_last_error()` returns the
  last error message (`const char *`, never NULL, empty before any error, main-thread
  only). Init failures log and leave the library disabled.
- One unit per `.c`; no circular includes; platform backends implement headers in
  `src/core/` (platform interface) rather than being called directly.
- Keep the sprint file's status table current; mark items done with evidence.

## 13. Decisions

| Id | Decision |
|---|---|
| D-001 | Native SceGxm only; no OpenGL/GLES/vitaGL/SDL graphics. |
| D-002 | Public API is raylib's 2D subset; extensions live in `v2d.h`. |
| D-003 | Fixed shader family, programs cached by (kind, blend); blend baked into fragment program. S04 adds the `rgba` textured program (quad_v + rgba_f, sampler on TEXUNIT0). S05 adds the raylib blend variants (6 blend keys: internal NONE, ALPHA, ADDITIVE, MULTIPLIED, ADD_COLORS, SUBTRACT_COLORS; 13 fragment programs total; ALPHA_PREMULTIPLY aliases ALPHA; CUSTOM modes log once and fall back to ALPHA). S06 adds the `mask` program × 6 blends (19 fragment programs total). |
| D-004 | Shader compilation at runtime via `SceShaccCg` with a GXP cache; provider abstraction allows offline `psp2cgc` blobs later. |
| D-005 | Painter's order is preserved; only consecutive same-state draws merge; the batch state key is (program, blend, texture handle), and solid/clear runs clear the texture key. |
| D-006 | 12-byte vertex (s16.4 pos, f16 uv, premultiplied u8x4 colour), quad order TL,TR,BL,BR; static U16 index buffer (192,000 B) with triangles `(0,1,2)` and `(1,3,2)` sharing the TR–BL diagonal; 8,192 quads per run (32,768 vertices, 49,152 U16 indices; safe index count — see D-046). |
| D-007 | CDRAM holds display/textures/atlases; uncached MAIN holds rings/depth; pools configurable. |
| D-008 | 3 display buffers, display queue, fragment-notification fences, no `sceGxmFinish` in the loop. |
| D-009 | Audio is a software mixer on `sceAudioOut` (48 kHz stereo S16, grain 512), mixer thread + lock-free command ring. |
| D-010 | One input snapshot per frame with library-computed edges; Ext2 pad for PSTV. |
| D-011 | OpenSK-Vita is a design/measurement reference only; no code is copied (no licence). |
| D-012 | Text uses stb_truetype into A8 glyph atlases (glyphs rasterized at load time, linear 1024×1024 pages, `mask` program); embedded default font = DejaVu Sans subset with the Bitstream Vera licence (D-032). |
| D-013 | raylib structs keep their fields for source compatibility; ids are validated opaque handles. |
| D-014 | No allocation, locks or file I/O in the frame path; audio mixer never allocates or locks. |
| D-015 | The display scene always binds an S8D24 tiled depth surface (uncached MAIN, background depth 1.0, depth write/test off); NULL depth makes `sceGxmDraw` fail `0x805B001F` (S00 hardware). |
| D-016 | Runtime `SceShaccCg` is the v1 shader path: load module, `sceShaccCgSetDefaultAllocator`, compile, cache GXP under `ux0:data/<app>/shaders/`; the initializer's non-zero return hint is ignored. |
| D-017 | No Vita exit callback exists in VitaSDK; `CloseWindow` cleans up then calls `sceKernelExitProcess(0)`, and `WindowShouldClose` is driven by `v2d_request_close()` / init failure (exit key added in S07). |
| D-018 | Logging and files follow raylib's 2D signatures: `TraceLog`/`SetTraceLogLevel`/`SetTraceLogCallback` (levels `LOG_ALL..LOG_NONE`, default `LOG_INFO`, file + stdout sink), `LoadFileData`/`UnloadFileData`/`SaveFileData`/`FileExists`/`DirectoryExists`/`GetFileLength`; paths pass verbatim to `sceIo*`; **S10 update:** relative read paths resolve to `app0:<path>`, relative write paths resolve under the writable root `ux0:data/<TITLE_ID>/`; see D-044. |
| D-019 | Frame fences use 8 u32 GXM notification slots with 1-based frame ids, `slot = id % 8`, `value = id`; `begin_frame(f)` waits for `f-3`; deferred frees retire when `completed >= tag`; both state machines are portable (`src/core/`) and host-tested. |
| D-020 | Frame recording: `ClearBackground` and draws append vertices/commands to per-frame rings (3 × 1 MiB vertex + 64 KiB command, segment `(frame-1) % 3`); GXM draw calls happen only in `EndDrawing` before `sceGxmEndScene`; `v2d_flush()` closes the open run without submitting. |
| D-021 | GXM-only program/state/submit code lives in `src/gfx/vita/` and compiles on host against `tests/gxm_mock` (`V2D_GXM_MOCK=1`); device/display/rings and the `SceShaccCg` provider stay in `src/platform/vita/`. The shader cache key is source hash + cache format tag (compiler version logged), so cache hits never load `libshacccg`. |
| D-022 | Scissor is pixel-exact via the stencil buffer (`SCISSOR_SET`/`SCISSOR_OFF` commands; helper quads packed in the per-frame vertex ring; ref 0 + `ALWAYS`/`REPLACE` full-screen, ref 1 + `ALWAYS`/`REPLACE` rect, then `EQUAL`/`KEEP` compareMask 0xFF writeMask 0x00 while active, `ALWAYS`/`KEEP` when off); `sceGxmSetRegionClip` is tile-granular and not used. |
| D-023 | Shapes rasterize to triangles/quads; a triangle is a 4-vertex degenerate quad on the static IB; shapes are portable (`src/core/v2d_shapes.c`) over an active `VdBatch`; Camera2D transforms vertices on the CPU at record time (`offset + rotate((world-target)*zoom, rotation)`); `DrawFPS` waits for S06 text, `Matrix`/`GetCameraMatrix2D` are out of scope. |
| D-024 | Scene state is explicitly applied at `BeginDrawing` through the state cache (viewport enabled, cull NONE, two-sided ENABLED with front/back state identical, depth write off, depth func ALWAYS, stencil ALWAYS/KEEP, stencil ref 0); S02 had relied on GXM defaults. |
| D-025 | Texture pipeline: stb_image (vendored, pinned, RGBA8 straight alpha) → premultiply → box-filter mip chain by default (`Image.mipmaps=1`, `Texture2D.mipmaps` = generated levels) → POT swizzled Morton layout (x in odd bits, y in even bits) or NPOT linear layout (rows aligned to 8 pixels; with mips, level offsets use `next_pot(w)×next_pot(h)` dims) → `SceGxmTexture` descriptor (`U8U8U8U8_ABGR`, validated); textures allocate from a CDRAM pool (32 MiB, 16 B alignment) with an 8 MiB MAIN fallback and fence-deferred return; `Texture2D.id` is a generation handle `(generation<<16)|(slot+1)` in a 512-entry registry; `UnloadTexture` kills the handle immediately and defers release; shutdown logs `textures: live/bytes/peak/created/freed`. |
| D-026 | Sprites follow raylib 5.5 semantics (`DrawTexture*`, `DrawTexturePro` negative source handling, `DrawTextureEx` origin (0,0), `DrawTextureNPatch` border/small-dest rules, layouts 3×3/1×3/3×1); sprite quads use the existing TL,TR,BL,BR vertex order and camera transform; `V2D_PROG_RGBA` uses `quad_v` + `rgba_f` with the sampler on TEXUNIT0 (resource index 0 validated); the batch/run key is `(program, blend, texture)` with the texture handle in the RUN union; filter/wrap are per-descriptor with a sampler epoch that forces a rebind on change; default sampler LINEAR min/mag, mip filter ENABLED when mips > 1, REPEAT wrap. |
| D-027 | Shutdown logs the original four pixel probes plus `framebuffer extra: probe_240_420=… probe_760_150=…` for texture/mip checks; examples with VPK assets are staged with `deploy.sh install`. |
| D-028 | Render targets use immediate scene switching: `BeginTextureMode` submits/ends the current scene slice and begins a scene on the RT render target; `EndTextureMode` submits/ends the RT scene and re-begins the display scene; the per-frame rings are shared (not reset) across scenes; `scenesPerFrame` is raised on the display target (spike-decided, <= 8) and set on each RT; camera/scissor reset on switch, active blend preserved; `BeginTextureMode` requires an active `BeginDrawing`. RT resources: LINEAR `A8B8G8R8` color (stride align 8) sampled by a linear `U8U8U8U8_ABGR` texture registered non-owned, internal tiled S8D24 depth/stencil, generation RT handles, fence-deferred destroy, `render targets: live=0` at shutdown. |
| D-029 | Blend modes follow raylib 5.5 names but map to GXM factors for v2d's premultiplied pipeline: ALPHA/ALPHA_PREMULTIPLY = ONE/ONE_MINUS_SRC_ALPHA, ADDITIVE = ONE/ONE, MULTIPLIED = DST_COLOR/ONE_MINUS_SRC_ALPHA, ADD_COLORS = ONE/ONE, SUBTRACT_COLORS = ONE/ONE with SUBTRACT (direction verified on hardware); active blend lives in `v2d_draw.c`, shapes/sprites use it, mode change closes the run, `EndBlendMode`/`BeginDrawing` reset ALPHA. A dedicated RT blit shader is deferred; RT textures use `rgba`. |
| D-030 | Vita executables link with `-Wl,--defsym=__sce_headroom=0x1000`: the `armvita.x` script then moves `.data` to the next 64 KiB page (0x81020000), leaving room for `vita-elf-create` SCE metadata after the text segment grows past 62 KiB (LL-033). |
| D-031 | raylib compatibility baseline is **6.2** (latest, 2026-10-15; verified 2026-12-25). The 2D subset's structs and functions are unchanged from 5.5; 6.2 font loading stores only glyphs present in the font; `Vector2*`/`Clamp`/`Lerp` and `GetTextureWidth/Height` stay in `raylib.h` as a 5.5 superset. |
| D-032 | Text pipeline: stb_truetype, glyphs rasterized once at `LoadFontEx`/`LoadFontFromMemory` (`baseSize = fontSize`, `glyphPadding = 4`, raylib 6.2 metrics formulas, only found codepoints stored, default list 32..126); no on-demand rasterization, no allocation/upload in the frame path; glyphs packed at load into linear 1024×1024 A8 pages (cap 8, no eviction), atlas textures POINT/CLAMP, 1 mip; missing codepoint renders as `'?'`; `Font` fields kept with page-0 texture handle as registry key, `recs`/`glyphs` owned by the font entry, `glyphs[i].image` zeroed; default font = embedded DejaVu Sans subset (197 codepoints, baseSize 10, Bitstream Vera licence, `third_party/fonts/` + `NOTICE`); `UnloadFont` fence-defers page release; shutdown logs `text: fonts/glyphs/pages/bytes`. |
| D-033 | Glyph atlas format: `mask` program (`mask_f`, sampler on TEXUNIT0, `rgb*t.a`, `a*t.a`) × 6 blends → 19 fragment programs total (+2 vertex programs), patcher buffer 256 KiB; A8 texture format `SCE_GXM_TEXTURE_FORMAT_U8_R111` (byte in alpha, RGB=1; confirmed on hardware, `U8_R000` also works; `U8_000R` is R8, not A8); atlas layout linear POT 1024×1024, 1 mip, POINT/CLAMP. |
| D-035 | S06 results (2026-12-25): `text_spike` proved linear A8 upload + mask sampling (probes `0xFF000080/0xFF000020/0xFF404040/0xFF808080`) for `U8_R111`/`U8_R000`; default font 197 glyphs = 1 MiB page built at `InitWindow` (every example shows `created/freed` +1, peak ≥ 1 MiB); 60 s soak stable (`fonts=2 glyphs=292 pages=2 bytes=2097152`, after unload `fonts=1`, shutdown all zero, `textures: live=0`); `text_font_loading` proves upright orientation with a 128 px 'F'; remaining detail limits: whitespace has no atlas cell, `glyphs[i].image` zeroed, `recs` page-0 only, only `.ttf`/`.otf`, 8-page cap drops overflow glyphs. |
| D-036 | Input (S07): portable snapshot core + Vita Ext2/Positive2/Positive polling (ports 0..3, gamepad 0 internal, 1..3 PS TV external), frame-guarded poll/edge model (BeginDrawing + in-frame PollInputEvents preserve edges), deadzone 0.2 per axis (raw 0..255 → -1..1, X right/Y down positive, triggers -1, `v2d_set_input_deadzone`), physical → KEY_/GAMEPAD_ mapping table (CROSS=KEY_SPACE, CIRCLE=KEY_BACKSPACE, SQUARE=KEY_Z, TRIANGLE=KEY_X, D-pad arrows, L/R=KEY_Q/E, SELECT/START=KEY_TAB/KEY_ESCAPE, PS TV L2/R2/L3/R3=shift/ctrl/thumb), touch front-only by default with `sceTouchGetPanelInfo` 960×544 mapping (`v2d_set_rear_touch` appends rear id+16, cap 8), exit key default KEY_ESCAPE / `SetExitKey(KEY_NULL)` disables, `WindowShouldClose` = close flag or exit key; `IsTouchDown` absent (not in raylib 6.2), `IsKeyPressedRepeat`/`GetKeyName`/`GetCharPressed`/`SetGamepadMappings` documented absent; `v2d_input()`/`v2d_set_input_deadzone`/`v2d_set_rear_touch` extensions. S07-T0 hardware facts: ANALOG_WIDE ret 0, Ext2 ret 1, port 0 type 1, sticks rest 128, front panel aa=disp 0..1919×0..1087, rear aa Y 108..889, touch sampling ret 0; init takes one snapshot so queries work before first `BeginDrawing`; stick formula asymmetric (`/128` below 128, `/127` above) for exact ±1; touch inclusive span; all host-tested in `test_input`. Physical button bit patterns (Ext2 L/R vs L1/L2), stick extremes, real touches and START-exit press remain a manual hardware checklist (no input injection). |
| D-041 | Audio core (S08): device `sceAudioOutOpenPort(MAIN, 512, 48000, STEREO)` opened in mixer thread `v2d_audio` (priority 0x10000100, 64 KiB stack, pinned to USER_1 0x20000, mask logged); blocking `sceAudioOutOutput` pacing, `NULL` drain before release, reopen after ~250 ms on error; SPSC command ring (128×16 B, main producer, PLAY/STOP/PAUSE/RESUME/SET_VOLUME/SET_PITCH/SET_PAN/SET_MASTER/FREE_SOUND/SHUTDOWN), no alloc/lock/log in thread; 32-voice mixer (linear resampling `rate*pitch/48000`, mono→stereo, equal-power pan, 32-frame attack/release ramp, float accumulate → round+saturate S16, loop + oldest-voice steal), `xrun` = render+drain > 10.67 ms or output error; WAV via dr_wav v0.14.7 (commit dfbebc36) stored native S16 mono/stereo at source rate (Sound fields report stored format, frameCount=source frames), 4 MiB MAIN audio block with 16-byte allocator, 64-slot generation handles in `Sound.stream.buffer`; raylib 6.2 semantics (`PlaySound` restarts, `IsSoundPlaying = playing && !paused`, pan clamp, pitch<=0 ignored, defaults 1/1/0) plus v2d clamps (volume 0..1, pitch 0.01..8) and 32-frame ramps; `UnloadSound` kills handle, FREE_SOUND + bounded ack, inline drain when no device; `v2d_audio_stats()`/`V2dAudioStats` added in `v2d.h`; aliases/UpdateSound/wave editing/AudioStream/Music out of scope (S09/S10); Play/Stop/Pause/Resume update the slot flags synchronously so IsSoundPlaying matches raylib while mixer command application is async; `LoadWaveFromMemory` pre-checks the RIFF data chunk to reject truncated WAVs (dr_wav clamps them); measured S08: port 7 config ok, 512-block cadence ~10.4 ms, mix 364 µs avg / 1631 µs max, 0 xruns/errors, thread mask 0x20000; audibility is a manual listen check. |
| D-042 | Music streaming (S09): WAV/OGG/MP3/QOA decoders pinned (dr_wav 0.14.7, stb_vorbis v1.25, dr_mp3 v0.7.5, qoa.h MIT + own S16 reader; mono/stereo; S16 native rate), compressed source copied once into a heap buffer (32 MiB cap, no file I/O during playback), 64 KiB ring per stream from the 4 MiB block (max 4 streams; **S12: 8 streams**), `v2d_decode` thread on USER_2 (0x40000, priority 0x10000100, 64 KiB stack, 2/10 ms sleep), lock-free seek epoch handshake (decode seek → `epoch` → mixer ack → write), decoder-side seamless looping, mixer music voice (linear resample, pan, ramps, underrun silence), `Music` fields/opaque handles, looping via `Music.looping` field synced in `UpdateMusicStream` (no `SetMusicLooping` in raylib 6.2), Play=restart when stopped/resume when paused, Stop=rewind/time 0, Seek clamps seconds (QOA 5120-frame granularity), `GetMusicTimePlayed = frames_played/sampleRate` (modulo while looping), unload waits mixer+decode acks, stats/`music:` close log extended; AudioStream API/FLAC/XM/MOD absent; 300 s soak + manual listen/suspend checklist. Refined by S09 measurements: dr_mp3 built with `DR_MP3_NO_SIMD` for host/device-identical PCM (checksums match); mixer hoists pan trig/resample step/music atomics per buffer (1393→1019 µs avg per 512-frame buffer); `SeekMusicStream` stores `frames_played` synchronously; decode RTF WAV 0.0004 / OGG 0.029 / MP3 0.045 / QOA 0.014; thread masks 0x20000 mixer, 0x40000 decode passed at create time and read back after start (dormant-thread changes are discarded at start, LL-047); 300 s soak: 18000 frames/300.44 s, 28162 buffers, 0 xruns/underruns/decode errors, memory flat at 65664 block + 20896 heap, 59.91 avg fps, clean close. |
| D-034 | raylib 6.2 compatibility pass (2026-12-25): `Draw*LinesEx` outline shapes support negative `thick` and filled fallbacks (incenter-scaled `DrawTriangleLinesEx`, ellipse/ring/sector rules as 6.2), `DrawRing`/`DrawRingLines`/`DrawCircleLinesEx` pass radii through (`DrawRingLines` falls back to sector lines when `innerRadius <= 0`), `ColorFromHSV` truncates, `SetConfigFlags` ORs flags and warns after init, `GetFPS` uses the 30-sample rolling frame-time average, Camera2D uses raw zoom. Implemented subset matches 6.2 types/enums/signatures; documented subset limits: RGBA8-only `LoadTextureFromImage`, 6 image decoders, default mip chain; the remaining 6.2 2D helpers (`CheckCollision*`, rounded rects, splines, image ops, colour/text extras, `LoadRenderTextureEx`, `GetRenderWidth/Height`, `DrawTextPro`, `DrawTextCodepoints`) are folded into S10-T0; 3D collision, BDF/FNT and heavy image filters stay out. |
| D-043 | S10 pinned decisions (2026-12-25 review): T0 helper surface corrected against the raylib 6.2 header (`ColorReplace`/`ColorFromInt` do not exist; added `GetCollisionRec`, `GetSplinePoint*`, `GetCameraMatrix2D`, `GetColor`, random + `MemAlloc`/`MemRealloc`/`MemFree`, codepoint/UTF-8/glyph/string text helpers, image draw/generator/texture-update/export helpers, window/monitor + file/path helpers); image ops use the 7 8-bit uncompressed formats with RGBA8 uploads, `ImageFormat` rejects 16/32-bit/compressed with a warning, `ImageMipmaps`/`GenTextureMipmaps` are no-ops (mips at upload); text helpers keep 6.2 static 1024-byte/128-split buffers and `*Alloc` variants allocate with zero-initialising `MemAlloc`/free with `MemFree`, glyph queries limited to page 0/no CPU bitmap; `DrawTextPro` uses rotated quads on the existing `mask` program; `LoadRenderTextureEx` supports RGBA8 only (others warn + empty); `GetRenderWidth/Height` return the active RT size inside `BeginTextureMode`; window/monitor getters are fixed 960×544 state stubs; `V2dStats`/`V2dTextureStats`/`V2dMemoryStats`/`V2dSprite`/`V2dAtlas`/`v2d_last_error` signatures pinned in the sprint file; `v2d_log_set_callback` dropped (use `SetTraceLogCallback`); screenshot via `stb_image_write` + `sceGxmDisplayQueueFinish`/`VMD sync` readback of the front display buffer; template via `V2D_SOURCE_DIR` CMake embedding fix + `V2D_DIR` + `V2DT00001`; 12 verbatim raylib 6.2 examples with substituted assets + 3 native examples; `docs/api.md` completeness checked by script; deferred functions (image text/font data, image animations/heavy filters, 16/32-bit formats, audio streams, mouse/gestures, 3D/shaders) listed absent. |
| D-044 | S10 results (2026-12-25): 2D helper surface completed (collision 11, rounded/bezier/dashed/splines + GetSplinePoint* 20, colour/GetColor/GetCameraMatrix2D, random + MemAlloc/Realloc/Free, image ops/generators/export + 8-bit pixel format table, ImageDraw* primitives, text/UTF-8/codepoint/glyph/string helpers + DrawTextPro/Codepoints, LoadRenderTextureEx RGBA8 policy, GetRenderWidth/Height, window/monitor/file/path helpers, relative read→app0:/write→ux0:data/<TITLE> policy); extensions v2d_stats/v2d_texture_get_stats/v2d_memory_stats/v2d_draw_sprites/v2d_atlas_*/v2d_last_error; screenshot/readback via display-queue finish + VMD sync + stb_image_write v1.19 (`TakeScreenshot`, `v2d_screenshot`, `LoadImageFromScreen`); template `templates/v2d_game` with `V2D_SOURCE_DIR` embedding fix and coupled `GAME_TITLE_ID`/`V2D_TITLE_ID` (`VDGA00001`); 12 verbatim raylib 6.2 examples (one replaced: rounded-rect example needs raygui/rlgl) with substituted assets + 3 native examples; `docs/api.md` (431 public functions, `tools/check_api_docs.py`) and compatibility audit (`tools/audit_raylib.py`: 619 raylib functions, 408 v2d, 384 shared, 24 superset, 235 absent); host tests 25/25; hardware: text layout 60 fps + screenshot/readback pixels match, bunnymark 5000 sprites 57 fps, atlas 60 fps, template 60.07 fps, 3 verbatim examples 60/60/30 fps. |
| D-045 | S11 pinned (2026-12-25 review): benchmark protocol = `examples/bench_suite` routes (bunnymark 1k/5k/10k/20k with rotation on/off, shapes, text, blit; warm-up 60 + 300-frame windows; CPU `BeginDrawing..EndDrawing` ms + wall fps + `v2d_stats`/`v2d_memory_stats` deltas; machine-readable `BENCH` log line; recorded with device/fw/clocks/build id); clock changes are benchmark-only opt-in via `scePowerSet*` with readback probe (default 333/222/0/111 logged; 444/222/222/166 target), library never changes clocks; no public GXM GPU timer — bottleneck attribution uses CPU ms vs wall time + controlled count/fill deltas (psp2-tooling GPU Razor optional only); baseline S10 5k bunnymark 57 fps @333 → target ≥60 fps @444; optimisations require before/after hardware numbers; soaks = existing `audio_soak` 300 s + new `stress_soak` 300 s (sprites+text+resource churn), host zero-alloc frame test, `scripts/check_release.sh` (ctest/check_no_gl/check_api_docs/check_vpk/sceGxmFinish-in-shutdown-only); release = version 1.0.0, `docs/release-notes-v1.0.md`, commit then annotated tag `v1.0` only on verified tree; skill promotion = self-contained `docs/skill/psvitadeveloper/{SKILL.md,references/*}` installed to `~/.kimi-code/skills/psvitadeveloper/` via `scripts/install_skill.sh` (frontmatter + no repo-relative links + diff check). |
| D-046 | S11 results (2026-12-25): clocks probe default 333/222/111/111, opt-in set 444/222/222/166 (all `scePowerSet*` return 0, readback matches; GPU readback varied 0/111 on retail); vblank=0 short probe ~0.9–1.4 ms trivial frame but sustained uncapped runs stalled around 1,000–1,200 frames → benchmarks run capped 60 Hz and use CPU record (`draw`) ms for headroom; `examples/bench_suite` routes bunnymark 1k/5k/10k/20k rot on/off + shapes/text/blit with `BENCH` log lines; optimisations: inline vertex helpers + UV 0/1 & alpha 255/0 fast paths, per-quad colour premultiply once, identity-camera fast path, aligned staging + NEON stores to the uncached ring, `v2d_draw_sprites` rotation==0 skips trig, `DrawCircleSector` incremental rotation, `V2D_BATCH_MAX_QUADS` 16,000→8,192 (16k/96k-index run hung the GPU in 20k benchmark; 8,192 stable, tests use macro); results: 5k sprites 17.0→13.3 ms draw @333 (capped 54.6→59.9 fps) and 12.6→9.9 ms @444; shapes 60.8→36.5 ms; text 5.46→4.73 ms; rot0 14.8→9.9 ms; typical 60 fps frames unchanged; release gate `scripts/check_release.sh` (host 26/26 incl zero-alloc `test_frame_alloc`, no-GL, API docs 431, 42 VPKs, `sceGxmFinish` only in shutdown); soaks: `audio_soak` 300 s + new `stress_soak` 300 s (1500 sprites + 15 text lines + texture/RT/font churn every 10 s); version 1.0.0, `docs/release-notes-v1.0.md`, annotated tag `v1.0`; skill promoted self-contained to `~/.kimi-code/skills/psvitadeveloper/` (SKILL.md + 6 references, validated/installed by `scripts/install_skill.sh`, repo/install diff empty, appeared in session catalog). |
| D-047 | S12 pinned (2026-12-25 review): Galaga port (`/tmp/galaga-psp` → local `galaga-vita`) is the compat test. T0: `DrawTexturePro` routes A8/font-page textures to the `mask` program (RGBA unchanged; host test for state/tint; fallback port `DrawTextCodepoint`). T1: `LoadSoundAlias`/`UnloadSoundAlias` share the source PCM with refcounting (own playing/volume/pitch/pan per alias), `V2D_AUDIO_MAX_SOUNDS` 64→128 (85 slots needed; PCM 2.94 MiB, 4× copy rejected >4 MiB block), host tests for independent play/unload orders/mem. T2: `V2D_AUDIO_MAX_MUSIC` 4→8 (game loads 6; rings 8×64 KiB + sounds 3.44 MiB < 4 MiB), `test_music` limit updated. T3–T5: port scaffold `VLGA00001` with assets at `app0:res/...` (`v2d_add_vpk` APP_FILES, local-only art), PlayOS shim (lifecycle via `v2d_lifecycle_close_requested`/`WindowShouldClose`, `SetExitKey(KEY_NULL)` because v2d's default exit key maps to Start, saves=`v2d_user_dir()`, atomic write, `PLAYOS_LOG_I`→TraceLog), RT canvas moved inside `BeginDrawing`, shader GLSL path compiled out (`GALAGA_CRT=0`, existing fallback), option frame cap 120→`SetTargetFPS(60)` (never 0, LL-055), perf HUD 2× scale. T6 stretch: native CRT post-process extension (curvature/scanlines/vignette/glow/fringing, fixed Cg program + uniforms; dropped → CRT off documented). T7: hardware validation (title/stage/pause/options/saves, 60 s DIAG autoplay, 300 s autoplay soak with audio/mem stats, screenshots, NOATLAS parity, frame timing) with device/fw/clocks/build id. T8: v1.1.0 additive release notes, api.md/design/plan/README, LL-060+, recipe `raylib-compat-port-gaps-and-playos-shim.md`, skill update + install, tag `v1.1` on green verified tree. Native resolution: display is fixed at Vita native 960×544; port keeps the 480×272 logical canvas and presents it at exact integer 2× full-screen (`dst=0,0,960,544`, point filter, no letterbox), `InitWindow(960,544)` + logged `screen=960x544 logical=480x272 scale=2 dst=960x544 offset=0,0`, overlays (perf HUD/LOADING/power line) in native 960×544 coords ×2, screen-shake offsets snapped to whole physical pixels, screenshots/readback 960×544 verified with border probes and 2×2 block crispness. |
| D-048 | S12 results (2026-12-25): raylib compat closed for the Galaga port — `DrawTexturePro` routes A8 font pages to the mask program (`v2d__font_is_page_handle`, weak `GetFontDefault` fallback for sprite-only host binaries), `LoadSoundAlias`/`UnloadSoundAlias` with shared-PCM refcount groups + 128 sound slots + 256 heap chunks, `V2D_AUDIO_MAX_MUSIC` 8; `GetFrameTime`/`GetFPS` now measure EndDrawing→EndDrawing wall interval (fixed-timestep port had run ~9% slow); `V2dAudioStats.clipped` counter; MAIN audio port rejects 44.1 kHz (`0x80260008`), linear 44.1→48k resampling is 47 dB SNR vs polyphase, so Galaga assets were resampled offline to 48 kHz with soxr and play bit-exact; port `/home/psvita/vita-work/galaga-vita` (title `VLGA00001`, PlayOS shim with `SetExitKey(KEY_NULL)`, saves under `ux0:data/VLGA00001`, atomic write `sceIoRemove`+`sceIoRename` because `sceIoRename` does not overwrite, RT canvas inside `BeginDrawing`, v2d RT is top-down so the GL negative-height source flip was removed, `GALAGA_STRETCH=0` — the 480-px world already fits, legacy 2.14× stretch pushed half the screen off, GLSL CRT compiled out `GALAGA_CRT=0`, frame cap 120→60 Hz, integer 2× 480×272→960×544 point-scaled full screen, shake snapped to physical pixels, native 960×544 overlays, screenshot request poll cached/15 frames). Hardware (PCH-1000 fw 3.70): title/gameplay captures 960×544, 0 mismatched 2×2 blocks outside native HUD; 45 s autoplay 60.0 fps wall, 9 voices, clip=0, xruns=0, underruns=0, decode_errors=0, audio mem flat 3,750,704; 300 s soak in sprint notes. T6 native CRT post-process dropped to v1.1 backlog (CRT off documented). |
| D-049 | S12 post-validation audio/UX fixes (2026-12-25): audible crackle with clean audio counters was thread placement — main thread priority 0xA0, affinity 0x70000 (all cores) vs audio threads' effective priority 0xA0 (`0x10000100` readback) preempted mixer/decode on USER_1/USER_2 (30 s cadence: 34 gaps >12 ms, max 127,883 µs). `InitWindow` now pins the main thread to USER_0 (`SCE_KERNEL_CPU_MASK_USER_0`; return = previous mask) and logs it; placement is main USER_0, mixer USER_1, decode USER_2; the audio platform thread tracks submission cadence (`late>12ms`, `max_gap_us`, logged at close with mixer/decode prio/mask readbacks) → post-fix 30 s `late=0 max_gap_us=10758`, 15 s with a 1.6 s screenshot `late=0 max_gap_us=10748`. Galaga port: Fighter resting centre y 240→256 (sprite bottom 264, 8 px margin; Endless player/attract 236→256) on user playtest feedback; 300 s soak (pre-pin) 18,093 frames / 305.885 s / 59.6 avg fps, 0 xruns/underruns/decode_errors/clipped, flat memory, 0 warnings. |
| D-050 | S12 input patch (v1.1.1): `sceCtrlPeekBufferPositiveExt2` returned centered axes (`lx=ly=rx=ry=128`) on the internal pad on fw 3.70 with `ANALOG_WIDE` active (readback `active=2`); buttons worked through Ext2 but `GetGamepadAxisMovement` was always 0. `PeekBufferPositive2`/`PeekBufferPositive` returned real values (`127,133` at rest). Port 0 keeps Ext2 for button mapping (`map_sce_buttons` ext2 semantics) and takes only `lx/ly/rx/ry` from `PeekBufferPositive2` (fallback `PeekBufferPositive`); sampling mode is read back with `sceCtrlGetSamplingMode` and falls back to `ANALOG` if `WIDE` is not active; init logs `sticks ext2=… positive2=… (axes_api=…)`. Galaga left-stick movement fixed. |
| D-051 | S13 pinned (2026-12-25 review): METracker port (`/tmp/metracker` → local `metracker-vita`, title `VMTR00001`) forces the raylib AudioStream family (12 functions + optional pitch/pan) — no raylib 3D calls. T0: push-ring AudioStream (`V2D_AUDIO_MAX_STREAMS` 4, opaque generation handle in `AudioStream.buffer`, `processor=NULL`, ring `next_pow2(max(4*chunk,4096))` frames from the 4 MiB audio block, default chunk 1024, `UpdateAudioStream` appends min(frames, free), `IsAudioStreamProcessed` = free ≥ chunk, mixer ring-consumer voice in music slots 8..11 with embedded `V2dMusicShared` (`looping=0`, `eof=0`, underrun counter), linear resample to 48 kHz, 32-frame ramps, `CMD_STREAM_*` commands, synchronous state flags; callbacks/processors/wave editing stay absent; host tests + api.md counts). Port audio at **48000 Hz** S16 stereo (no mixer resample), chunk 1024, telemetry `blocks/max_us/clips` + v2d stats. T1–T2: scaffold + PlayOS Vita shim (lifecycle via `WindowShouldClose`, install=`app0:`, saves=`v2d_user_dir()` under `ux0:data/VMTR00001`, log→TraceLog, `SetExitKey(KEY_NULL)` because Start is play; Select = quit control; verify newlib `opendir/stat/fopen/access` on `app0:`, adapt IO route only if needed). T3: native **960×544** re-layout (not scale/letterbox): SCRW 960, SCRH 544, fonts 20/40, LINE_W 2, VIS_Y 332/VIS_H 140/VIS_PANEL_W 320, GRAPH_Y 358/GRAPH_H 112, tabs 2..36, separator 38, panel 16,44,928,484, pattern grid 4×224 at x=48 rows step 36, file rows 12×32 from y=88, capture-verified. T4: `clock_gettime` fallback, drop signals, 48 kHz, `InitWindow(960,544)`. T5–T6: measure generation/mixer cost, hardware validation (demo.mod load/play, FTP saves `.mod`, tabs, input, 300 s soak, captures, listen checklist). T7: v2d 1.2.0, release notes, D-051/D-052, plan, LL-072+, recipe `vita-audio-stream-tracker-port.md`, skill update + install, annotated tag `v1.2` on green verified tree. |
| D-052 | S13 results (2026-12-26): AudioStream push-ring API implemented (14 raylib 6.2 functions incl. pitch/pan; 4 slots; default chunk 1024; ring 4096 frames/16 KiB at 48 kHz stereo; `UpdateAudioStream` min(frames,free); `IsAudioStreamProcessed` free≥chunk; `Stop` acks then resets; underruns counted; `V2dAudioStats.streams_live`/`stream_underruns`; close log `streams:`); host `test_audio` stream block + 26/26. **Critical audio fix (LL-072):** single output buffer rendered over the grain `sceAudioOutOutput` was still playing, producing continuous high-frequency crackle in every v2d app with clean xruns/underruns/clipped/cadence; fixed with two 64-byte-aligned alternating 512-frame grains in `v2d_vita_audio.c` (index reset on reopen); user-confirmed on hardware in METracker and Galaga ("much better!!! perfect"). METracker port `/home/psvita/vita-work/metracker-vita` (title `VMTR00001`, GPL-2.0-or-later source, WTFPL jar headers, local-only Mod Archive modules): PlayOS Vita shim (`app0:` install root, `ux0:data/VMTR00001/mods` saves with `sceIoMkdir`, `SetExitKey(KEY_NULL)`, Select=quit, lifecycle from `WindowShouldClose`), newlib POSIX IO works on `app0:` and `ux0:` (LL-073), native **960×544** re-layout (SCRW 960/SCRH 544, fonts 20/40, LINE_W 2, VIS_Y 332/VIS_H 140/VIS_PANEL_W 320, GRAPH_Y 358/GRAPH_H 112, panel 16,44,928,484, pattern rows 40+r*36, file rows 12×32 from y=88), 48 kHz jar_mod/jar_xm generation (max_us ~1.3–2.2 ms per 1024-frame chunk), perf telemetry `blocks/max_us/clips/under/vclip/mixmax/xr`, capture/DEBUG build switches + capture tour (off-by-one: capture after `frame_no++` sees the previous drawn view; fixed with target+1); blocking `TakeScreenshot` stalls ~1.6 s and starves streams (LL-074, capture builds only). Hardware (PCH-1000 fw 3.70, 333/222/0/111): boot auto-plays bundled `demo.mod` at 60 fps; log `root bundled app0:/resources/mods: 3 entries`, `root saves ux0:data/VMTR00001/mods: 1 entries` (FTP-copied mod); captures 960×544 for main, File Bundled (3 rows), File Saves (1 row), Song, Status, Help all inside bounds (bright bbox x≤919, y≤523); 30 s soak 0 underruns/0 clipped/0 xruns/mix avg 987 max 1168 µs, clean close `shutdown: complete`; 300 s soak: 17,940 frames logged / 299 windows, `blocks=13,846`, `max_us=1906`, `clips=0`, `under=0`, `vclip=0`, `xr=0`, `mix_us` avg/max 991/1170, 28,139 audio buffers, cadence `late=0 max_gap_us=10810`, `streams: live=0 underruns=0 mem=0/16384`, clean `shutdown: complete`; manual checklist: Select quit (same shutdown path as auto-exit), full listen/loop/restart, XM playback (no bundled .xm). v2d 1.2.0, release notes, plan/README/sprint docs, LL-072..LL-074, recipe `vita-audio-stream-tracker-port.md`, skill refs updated + installed, tag `v1.2`. |
| D-053 | Compatibility ledger (2026-12-26): forward tracking baseline is raylib **6.5-dev** (vendored reference headers under `third_party/raylib_ref/`, zlib/libpng licence, not compiled; 6.2 kept for the stable baseline and delta). Ledger `docs/raylib-compat-ledger.md` is generated by `tools/gen_compat_ledger.py` from `include/raylib.h` + `include/v2d.h` and checked by `scripts/check_release.sh` (fails when stale). Baseline 630 RLAPI functions; v2d declares 424 (400 shared: 397 exact signatures incl. parameter names, 3 type-identical param-name-only `DrawTextureRec`/`DrawTexturePro`/`DrawTextureNPatch`, 0 type mismatches; 24 superset helpers; 23 `v2d.h` extensions; 447 documented public functions); 230 absent by area: 3D/shaders/VR/automation 106, PSP platform 9, window/input/desktop 46, core/files/system 33, audio 14, textures/images/color 14, text/fonts 5, 2D drawing/shapes/camera 3. 6.5-dev delta vs 6.2: +11 functions (9 `PSP_*`, `SetAudioPoolSize`, `SetClipboardImage`), 0 removed, 0 signature changes, 0 of the new ones implemented. Rule: implemented = declared with baseline signature; absent = not declared (compile error). Update the ledger whenever the public header changes. |
| D-054 | S14 pinned (2026-12-26): closes the 22 missing raylib 6.5-dev functions in 2D drawing/shapes/camera (3: `GetShapesTexture`, `GetShapesTextureRectangle`, `SetShapesTexture`), textures/images/color (14: `ImageDrawText*`/`ImageText*`/`GenImageText`, `LoadImageRaw`, `LoadImageAnim*`, `LoadTextureCubemap`, `ImageBlurGaussian`, `ImageDither`, `ImageKernelConvolution`, `ExportImageAsCode`) and text/fonts (5: `LoadFontData`, `UnloadFontData`, `GenImageFontAtlas`, `LoadFontFromImage`, `ExportFontAsCode`). T0: default 1×1 white RGBA8 shapes texture + rec `{0,0,1,1}`; `SetShapesTexture` resets on id 0/zero rec/invalid handle; custom shape texture routes shapes via textured program with rec-mapped UVs (default solid fast path unchanged). T1: retain per-glyph A8 bitmaps in font entries, populate `Font.glyphs[i].image` (GRAYSCALE, font-owned), `ImageTextEx` renders at baseSize and scales (NN default / bilinear loaded), `ImageDrawText*` compose via `ImageDrawImagePro`; `GenImageText` = raw text bytes in a GRAYSCALE image (not rendered text). T2: add `FontType`; `LoadFontData` TTF only, FONT_DEFAULT/BITMAP(+threshold 80)/SDF (stbtt_GetCodepointSDF constants; image-only), default 95 codepoints from 32, found-only filtering; `GenImageFontAtlas` pow2 GRAY_ALPHA (white+alpha) atlas, packMethod 0 basic / 1 skyline (stb_rect_pack), 3×3 white block bottom-right, recs caller-freed; `LoadFontFromImage` XNA grid scan + key→transparent converted to A8 mask font entry (limit: colours flattened); `ExportFontAsCode` FontAsCode v1.0 uncompressed GRAYSCALE branch via `SaveFileText` (CompressData absent; generated loader does not round-trip into v2d DrawText). T3: `LoadImageRaw` 7 8-bit formats + headerSize, reject 16/32/compressed; `LoadImageAnim*` GIF via `stbi_load_gif_from_memory` (flattened RGBA8 frames, frames=1 otherwise); add `TextureCubemap`/`CubemapLayout`; `LoadTextureCubemap` layouts auto/vertical/horizontal/cross3x4/cross4x3/panorama → GXM `sceGxmTextureInitCube` cube texture registered in texture pool, unloadable, not drawable via 2D DrawTexture (shaders absent). T4: `ImageBlurGaussian` (premultiply + 3 box passes), `ImageDither` (FS into R5G6B5/R5G5B5A1/R4G4B4A4; unsupported leaves image unchanged), `ImageKernelConvolution` (square kernel, edge repeat, clamp), `ExportImageAsCode` ImageAsCode v1.0 via `SaveFileText`. T5–T7: host tests, hardware example `examples/raylib_2d_gaps` with probes/screenshot/exports/cubemap, ledger 422/630 (208 absent, three areas 100%), v1.3.0 release + tag `v1.3`. |
| D-055 | S15 pinned (2026-12-26): closes the 14 missing raylib 6.5-dev audio functions — wave utilities (7: `WaveCopy`, `WaveCrop`, `WaveFormat`, `LoadWaveSamples`, `UnloadWaveSamples`, `ExportWave`, `ExportWaveAsCode`), sound/pool (2: `UpdateSound`, `SetAudioPoolSize`) and stream callbacks/processors (5: `SetAudioStreamCallback`, `Attach/DetachAudioStreamProcessor`, `Attach/DetachAudioMixedProcessor`). T0: Wave data 8u/16s/32f, 1–2 channels; `WaveCrop` exact raylib bounds `0<=init<final<=frameCount`; `WaveFormat` linear resample + channel dup/drop + clamp/round (8: v*127+128, 16: v*32767, 32 float); `LoadWaveSamples` scales per raylib; `ExportWave` `.wav` via dr_wav memory write (PCM 8/16, IEEE float 32) + `.raw` via `SaveFileData`; `ExportWaveAsCode` WaveAsCode v1.1 via `SaveFileText`. T1: `UpdateSound` sync stop+ack then copy `frameCount` S16 frames into shared PCM group (clamp > frameCount; aliases see update); `SetAudioPoolSize` documented fixed-pool no-op (matches raylib 6.5-dev non-PSP-ME no-op; 4 MiB block fixed). T2: extend `LoadAudioStream` to sampleSize 8/16/32 (u8/s16/f32) native ring format; `SetAudioStreamCallback` invokes callback on mixer thread with stream-native format/channels into per-stream scratch (ring bypassed; NULL returns to ring; no alloc/lock/log rules); processor chains fixed caps (8/source, 8 mixed) attached via command ring with quiesce/ack (no alloc/lock in mixer), order preserved, detach removes all matching and waits ack; stream processors run on source float32 stereo 512-frame buffer before pan/volume, mixed processors on final float stereo mix before S16 clamp; supports AudioStream slots + `Music.stream` handles (sound.stream preferred, documented fallback if infeasible); direct fast path kept bit-identical when no processors/callbacks active. T3–T5: host tests, hardware example `examples/raylib_audio_gaps`, ledger 436/630 (194 absent; Audio 67/67 = 100%), v1.4.0 release + tag `v1.4`. |
| D-056 | S14 results (2026-12-26): all 22 2D-surface functions implemented with exact raylib 6.5-dev signatures (4 type-identical param-name-only: DrawTextureRec/Pro/NPatch, SetShapesTexture rec vs source; 0 type mismatches). Shapes texture state (lazy 1×1 white RGBA8 default, invalid/zero/stale reset, custom texture routes shapes via RGBA/mask with rec mapped over primitive bbox, default solid fast path unchanged). Fonts retain per-glyph A8 bitmaps; public `Font.glyphs[i].image` is GRAY_ALPHA white+coverage owned by font (D-032 note updated, freed by UnloadFont/shutdown); `ImageText/ImageTextEx/ImageDrawText*` use it; `GenImageText` raw bytes; `LoadFontData` (TTF, FONT_DEFAULT/BITMAP threshold 80/SDF stbtt_GetCodepointSDF 4/128/64 image-only, 95 default codepoints found-only), `UnloadFontData`, `GenImageFontAtlas` (GRAY_ALPHA + 3×3 white block bottom-right, packMethod 0/1 via vendored stb_rect_pack v1.02), `LoadFontFromImage` (XNA scan → A8 mask page, colours flattened, baseSize=glyph height), `ExportFontAsCode` (uncompressed GRAYSCALE FontAsCode v1.0). `LoadImageRaw` 7 8-bit formats + headerSize/bounds; `LoadImageAnim*` GIF via `stbi_load_gif_from_memory` flattened RGBA8 (frames=1 otherwise); `LoadTextureCubemap` layouts auto/vertical/horizontal/cross3x4/cross4x3/panorama (2:1 detection fixed vs raylib unreachable branch), vertical 6-face stack + GXM `sceGxmTextureInitCube` with square POT, 1 mip, swizzled RGBA8, 2048-aligned face stride for faces ≥16 px (OpenSK reference), texture-pool registry + UnloadTexture, blocked from 2D DrawTexture/LoadImageFromTexture via `cube` flag; `ImageBlurGaussian` (premultiply + 3 box passes, blurSize clamped), `ImageKernelConvolution` (square, edge repeat), `ImageDither` (FS into R5G6B5/R5G5B5A1/R4G4B4A4; unsupported unchanged), `ExportImageAsCode` (ImageAsCode v1.0 via SaveFileText). Host tests 27/27 (new `test_2d_gaps`); API docs 469; ledger 422/630 (208 absent; 2D drawing 89/89, textures 125/125, text/fonts 59/59 all 100%); hardware example `examples/raylib_2d_gaps` VITD00001: 25/25 PASS incl. checker readback probes RED/GREEN/BLUE outside FPS overlay, 960×544 screenshot `2d_gaps.png`, exports `raw.bin`/`image_code.h`/`font_code.h` under ux0:data/VITD00001, cubemap 16×16 12,288 B load/unload, clean `shutdown: complete`; v2d 1.3.0, release notes, LL-075..LL-078, recipe `raylib-2d-image-font-gaps.md`, skill refs updated+installed, tag `v1.3`. |
| D-057 | S15 results (2026-12-26): all 14 raylib 6.5-dev audio functions implemented with exact signatures (0 type mismatches; ledger 436/630 implemented, 194 absent; Audio 67/67 = 100%, 4 param-name-only overall). `v2d_audio_wave.c`: `WaveCopy`/`WaveCrop`/`WaveFormat`/`LoadWaveSamples`/`UnloadWaveSamples`/`ExportWave`/`ExportWaveAsCode` (8u/16s/32f waves, raylib PSP-reference linear resample/channel/clamp with 16→16 truncation, normalized samples, dr_wav memory-write WAV PCM 8/16 + IEEE float 32 tag 3 / raw via `SaveFileData`, `WaveAsCode exporter v1.1` via `SaveFileText`); `IsWaveValid`/`LoadSoundFromWave` stay S16-only. `UpdateSound` clamps frameCount, stops the voice immediately via `CMD_SOUND_STOP_SYNC` + bounded `ctrl_ack`, copies S16 frames into the shared PCM group (aliases see update); `SetAudioPoolSize` logs once and no-ops (fixed 4 MiB block). AudioStream supports 8/16/32-bit native ring formats (`V2dMusicShared.format`); `SetAudioStreamCallback` fills rings on the mixer thread in native format/channels (≤512-frame chunks, `ceil(frames*rate*pitch/48000)`, NULL resumes push ring, switching while playing keeps position); source processors (8/source) and mixed processors (8) published through the SPSC command ring (`uintptr_t ptr`, bounded `ctrl_ack`), float32 stereo 512-frame extended mixer path, chains cleared on slot free, handles resolve AudioStream/Music.stream/Sound.stream; direct int16 fast path bit-identical when unused. Fixed interpolation lookahead false underrun counting (only `idx >= write_pos` counts; LL-081). Host 27/27 (`test_audio` S15 block); API docs 483; hardware `examples/raylib_audio_gaps` (`VITD00001`, PCH-1000 fw 3.70): 23/23 PASS, stats buffers=569 frames=291328 xruns=0 stream/music underruns=0 clipped=0, mix_us avg/max 738/1663, cadence late=0 max_gap_us=10725, `audio_gaps.png` 960×544, exports under `ux0:data/VITD00001/`, clean `shutdown: complete`; manual listen checklist recorded (440 Hz callback tone + LPF music + mixed half gain, audible not captured); v2d 1.4.0, release notes, LL-079..LL-083, recipe `raylib-audio-wave-stream-extras.md`, skill refs updated+installed, tag `v1.4`. |
| D-058 | S16 pinned (2026-12-26): closes the 33 remaining **Core / files / system** raylib 6.5-dev functions (ledger target 469/630, 161 absent, Core 72/72, 0 mismatches) and adds `FilePathList` + four file callback typedefs. T0 data utilities (`v2d_data_utils.c`): vendored `sdefl.h`/`sinfl.h` (dual MIT/public domain, pinned in `third_party/NOTICE`) for raw DEFLATE `CompressData` (quality 8, `sdefl_bound`, `MemAlloc`) / `DecompressData` (growing 64 KiB..64 MiB cap, temp wiped, exact copy); CRC32 + static-word MD5/SHA1/SHA256 matching raylib; Base64 encode (`outputSize` includes NUL) / decode (raylib padding/table rules); `ExportDataAsCode` (`DataAsCode exporter v1.0`, 20 bytes/line, name sanitisation, `SaveFileText`, empty data rejected safely). T1 file text/name/path: `UnloadFileText` (`MemFree`), `FileTextFindIndex`/`FileTextReplace` (via `LoadFileText`/`TextReplaceAlloc`/`SaveFileText`), `IsFileNameValid`/`IsFileHidden` exact raylib rules (NULL/empty valid quirk documented), `GetPrevDirectoryPath` (1024 static, raylib algorithm), `GetApplicationDirectory` = `"app0:/"`, `GetFileModTime` via `sceIoGetstat` + UTC civil-date conversion, and a **virtual working directory** (Vita has no `chdir`): default unset keeps legacy read→`app0:`, write→`ux0:data/<TITLE>/`; `GetWorkingDirectory` returns cwd or `"app0:/"`; `ChangeDirectory` validates `DirectoryExists` (relative against current cwd), normalizes trailing slashes, and once set makes all relative file paths join cwd and pass verbatim; shared resolvers move into `v2d_path.c`. T2 callbacks: `SetLoad/SaveFileData/TextCallback` stored main-thread, consulted before built-in I/O when `fileName != NULL` (raylib order), NULL restores built-in; returned buffers freed with `MemFree`/`UnloadFileData`. T3 directory APIs (`v2d_file_utils.c`, newlib POSIX `opendir/readdir/closedir`): `LoadDirectoryFiles`/`Ex`/`UnloadDirectoryFiles` + `GetDirectoryFileCount`/`Ex`, raylib filters (`NULL`/`*.*`/`FILES*`/`DIRS*`/custom extensions), recursion depth 16, 1024 path cap, caller-`basePath`-prefixed output with normalized separators, two-pass count/fill with `MemAlloc`/`MemFree`, count parity, clean unload. T4 stubs: `IsFileDropped` false, `LoadDroppedFiles` `{0,NULL}`, `UnloadDroppedFiles` no-op, `OpenURL` rejects `'` and logs unsupported, `SwapScreenBuffer` no-op (implicit in `EndDrawing`, logged once). T5–T7: host `test_core_gaps` (28/28) + temp-dir directory tests, hardware `examples/raylib_core_gaps` (`VITD00001`) covering all 33 functions incl. app0/ux0 scans, cwd relative I/O, callbacks, modtime, exports, clean shutdown; api.md documented 516 / absent 151 (6.2) / 161 (6.5-dev); LL/recipe `raylib-core-file-system-gaps.md`/skill; v1.5.0 + tag `v1.5`. |
| D-059 | S16 results (2026-12-26): all 33 **Core / files / system** raylib 6.5-dev functions implemented with exact signatures (0 type mismatches; ledger 469/630 implemented, 161 absent; Core 72/72 = 100%, 4 param-name-only overall; header 493 functions, documented 516, raylib 6.2 absent 151, 6.5-dev absent 161). `v2d_data_utils.c`: CRC32 bitwise IEEE, MD5/SHA1/SHA256 streaming with static word arrays matching raylib layout, raw DEFLATE via vendored `third_party/sdefl/{sdefl,sinfl}.h` (dual MIT/public domain, raylib `ea2b90d`, `sdefl` struct heap-allocated, quality 8, decompress retry 64 KiB..64 MiB cap + temp wipe, malformed raw DEFLATE may decode partial/0 bytes because no checksum), Base64 raylib encode (`outputSize` incl NUL)/decode (3*(len/4) alloc, padding-adjusted size), `ExportDataAsCode` DataAsCode v1.0 (empty rejected). `v2d_file_utils.c`: `UnloadFileText` (MemFree), `FileTextFindIndex`/`FileTextReplace` (via existing text helpers), `IsFileNameValid`/`IsFileHidden`/`GetPrevDirectoryPath` exact raylib rules (NULL/empty valid quirk), `GetApplicationDirectory` `"app0:/"`, virtual cwd (`v2d_path.c`: default unset keeps legacy read→`app0:`/write→`ux0:data/<TITLE>/`; `GetWorkingDirectory` default `"app0:/"`; `ChangeDirectory` resolves relative against current/default cwd, validates `DirectoryExists`, strips trailing separators, stores up to 1023 bytes; once set all relative file helpers join cwd and pass verbatim, device paths unchanged), directory APIs via newlib POSIX `opendir/readdir/closedir` with raylib filters (`*.*`, `FILES*`, `DIRS*`, custom ext; NULL filter files-only with dir recursion), depth 16/path 1024 caps, caller-`basePath` display prefix, two-pass `MemAlloc`/`MemFree` with count parity and safe unload, plus stubs (`IsFileDropped` false, `LoadDroppedFiles` `{0,NULL}`, `UnloadDroppedFiles` no-op, `OpenURL` rejects `'` and logs unsupported, `SwapScreenBuffer` no-op logged once). Platform `v2d_vita_file.c`: shared path resolvers, callback hooks consulted before built-in I/O when `fileName != NULL` (NULL restores; text load/save bypass binary callbacks via builtin helpers), `GetFileModTime` via `sceIoGetstat` + `v2d_datetime_to_unix` UTC civil-date conversion. Host 28/28 (`test_core_gaps` + `test_path` additions; temp-dir filter/count/list/unload tests; data vectors/DEFLATE/Base64/DataAsCode; cwd/path/time); API docs 516; hardware `examples/raylib_core_gaps` (`VITD00001`, PCH-1000 fw 3.70): 51/51 PASS covering all 33 functions (app0 2-file listing, ux0 recursive/filter counts, cwd relative binary/text I/O, modtime >0/missing 0, all four callbacks override+clear, stubs), 960×544 `core_gaps.png`, exports under `ux0:data/VITD00001/`, clean `shutdown: complete`; v2d 1.5.0, release notes, LL-084..LL-088, recipe `raylib-core-file-system-gaps.md`, skill refs updated+installed, tag `v1.5`. |
| D-060 | S17 pinned (2026-12-26): closes the 46 remaining **Window / input / desktop** raylib 6.5-dev functions with explicit real-vs-stub tiers (ledger target 515/630, 115 absent, Window/input/desktop 103/103, 0 mismatches; header 539, documented 562, raylib 6.2 absent 106, absent types 26→23 by adding `MouseButton`, `MouseCursor`, `Gesture` enums + `MOUSE_LEFT/RIGHT/MIDDLE_BUTTON` macros). T0 input helpers: deterministic key repeat (0.5 s delay, 0.1 s interval from `raw.timestamp_us`, frame-edge `IsKeyPressedRepeat`), `GetCharPressed` 16-entry char queue mapped from key presses (space, A-Z lowercase, digits; no repeats/controls; no on-screen keyboard), `GetKeyName` static lowercase lookup (unknown/NULL `""`), `SetGamepadMappings` ignores with DEBUG and returns 0, `SetGamepadVibration` clamps 0..1, internal gamepad 0 no-op, paired gamepads 1..3 call weak `v2d__platform_set_vibration(port, small, large)` → `sceCtrlSetActuator` (left→large, right→small; duration expiry checked in input update, 0,0 stop). T1 virtual mouse from front touch: touch index 0/1/2 → LEFT/RIGHT/MIDDLE buttons, position = touch 0 (960×544, retains last when up, initial 0,0, SetMousePosition resets current+previous), `GetMousePosition=(current+offset)*scale`, `GetMouseDelta=(current-prev)*scale`, wheel 0, cursor state hidden/locked (`Show/Hide/Enable/DisableCursor/IsCursorHidden`, `IsCursorOnScreen` = reported position inside 0..959×0..543, `SetMouseCursor` stores enum no visual cursor); rear touch excluded. T2 in-process clipboard (`v2d_clipboard.c`, main-thread): text cap 64 KiB, `GetClipboardText` never NULL (empty when unset), image cap 16 MiB, `ImageCopy` deep copies both ways, caller frees images. T3 touch gestures (`v2d_gestures.c`, raylib `rgestures.h` state machine on front touch 0–2, normalized coords, time from raw timestamp seconds, default enabled flags 0x3FF, equality-based `IsGestureDetected`, TAP/DOUBLETAP/HOLD/DRAG/SWIPE/PINCH thresholds copied, next-frame reset vs persist semantics). T4 fixed-display window stubs in `v2d_vita_window.c` (`SetWindowSize/Position/MinSize/MaxSize/Monitor/Opacity`, `Enable/DisableEventWaiting` no-ops logged once via `window_noop_log`, `SetWindowFocused` clears `FLAG_WINDOW_UNFOCUSED`; screen stays 960×544). T5–T7: host `test_input_extras` (29/29) covering repeat/char/key names/vibration hook/virtual mouse/cursor/clipboard/gestures, hardware `examples/raylib_input_gaps` (`VITD00001`) covering all 46 functions + clipboard + HUD + manual touch/PS TV vibration checklist, api.md documented 562 / absent 106 (6.2) and 115 (6.5-dev), LL/recipe `raylib-window-input-desktop-gaps.md`/skill, v1.6.0 + tag `v1.6`. |
| D-061 | S17 results (2026-12-26): all 46 **Window / input / desktop** raylib 6.5-dev functions implemented with exact signatures (0 type mismatches; ledger 515/630 implemented, 115 absent; Window/input/desktop 103/103 = 100%; header 539, documented 562, raylib 6.2 absent 106, absent types 23 after adding `MouseButton`, `MouseCursor`, `Gesture` + `MOUSE_*` macros). `v2d_input.c`: deterministic key repeat (0.5 s/0.1 s from `raw.timestamp_us`, frame-edge `IsKeyPressedRepeat`), 16-entry `GetCharPressed` queue (space, lowercase A–Z, digits; no repeats/controls), `GetKeyName` lowercase table (`""` unknown/NULL), `SetGamepadMappings` ignores/returns 0, `SetGamepadVibration` clamps 0..1, internal pad 0 no-op, paired 1..3 → weak `v2d__platform_set_vibration` → `sceCtrlSetActuator` (left→large, right→small, duration expiry in input update); virtual mouse from front touch (indices 0/1/2 → left/right/middle, position follows touch 0, retains last on release, `SetMousePosition` resets current+previous, `(current+offset)*scale` position, scaled delta, wheel 0, invalid button indices false, cursor hidden/locked state, `IsCursorOnScreen` inside 960×544, `SetMouseCursor` enum state no visual cursor, rear excluded). `v2d_gestures.c`: raylib `rgestures` state machine over first two front touch points (normalized coords, time from input timestamps, retained last touch position for touch-up, default enabled flags 0x3FF, equality `IsGestureDetected`, TAP/DOUBLETAP/HOLD/DRAG/SWIPE/PINCH thresholds copied). `v2d_clipboard.c`: in-process text (64 KiB cap, NULL clears, `GetClipboardText` never NULL) and image (16 MiB cap, `ImageCopy` deep copies, caller unloads) clipboard. `v2d_vita_window.c`: 9 fixed-display stubs (`SetWindowSize/Position/MinSize/MaxSize/Monitor/Opacity`, `Enable/DisableEventWaiting` no-ops logged once; `SetWindowFocused` clears `FLAG_WINDOW_UNFOCUSED`). Host 29/29 (new `test_input_extras`); API docs 562; hardware `examples/raylib_input_gaps` (`VITD00001`, PCH-1000 fw 3.70): 27/27 PASS covering all 46 functions, screenshot `input_gaps.png` 960×544, single window no-op log, clean `shutdown: complete`; manual touch/gesture HUD and PS TV paired-controller vibration remain manual/unverified (internal pad has no actuator); v2d 1.6.0, release notes, LL-089..LL-093, recipe `raylib-window-input-desktop-gaps.md`, skill refs updated+installed, tag `v1.6`. |
| D-062 | S18 pinned (2026-12-26): profiling/benchmarking infrastructure for v2d/raylib builds on fw 3.70. T0 in-library API in `v2d.h` (6 native extensions `v2d_prof_begin/end/reset/get_stats/log/draw_hud`, enum `V2dProfSpan` FRAME/RECORD/SUBMIT/WAIT/AUDIO_MIX/AUDIO_DECODE/INPUT, structs `V2dProfSpanStats`/`V2dProfStats`); compile-out macros `V2D_PROF_BEGIN/END`; CMake `V2D_PROFILING` OFF default, ON propagates `-DV2D_PROFILING=1` PUBLIC; `v2d_profiling.c` always linked, lock-free atomic accumulators (samples/sum/min/max/last, no allocation/locks/log in begin/end), portable monotonic `now_us`, `v2d_prof_reset/get_stats/log` with fixed `PROF frame=... enabled=... total/record/submit/wait/audio_mix/audio_decode/input_us_avg/max ... build=` format, built-in `v2d_prof_draw_hud(x,y)` overlay using raylib draws (Grade D/dev only); internal spans placed in window frame loop, audio render/decode, input update only when ON. T1 `bench_suite`: keep release `v2d_bench`/`v2d_bench333` (46 default VPKs); when profiling build adds `v2d_bench_prof`/`v2d_bench_prof333` with `BENCH_HUD=1` at origin (96,8) outside FPS overlay; `v2d_prof_reset/log` per window; `BENCH route` adds `hud=/profiling=`; new routes `audio_mix` (sounds+stream+processors, logs mix avg/max/xruns/underruns/clipped), `input_queries` (1000 query loop), one-shot `core_load` BENCH load lines (hashes/DEFLATE/Base64/dir/file/Exported code, roundtrip check); log-wait 110 s. T2 `scripts/bench_run.sh` (variant/vpk, repeats=3, log-wait=110, out /tmp/v2d-bench/<ts>, install flag, no-build, deploy.sh loop, saves logs+meta, no destroy/reboot) and `tools/bench_report.py` (parse BENCH/PROF, median/min/max, table/json/csv, baseline/candidate compare with route/clock/hud/build condition validation, `--self-test` in check_release). T3 `scripts/profile_build.sh` (build/vita-prof with V2D_PROFILING=ON, optional `--gprof` vitagprof `-pg`/non-ASLR/libc_p symlink opt-in, gmon.out fetch+gprof report), `scripts/vita_tools_check.sh` read-only host/console detection (VitaCompanion/psp2shell/udcd_uvc/net_logging_mgr, optional ViBeS/Framecounter entries, psp2-tooling/vita-agent-use 3.65+modules note, vitagprof, gprof, bench_report self-test; no config edits/reboots/downloads), built-in HUD default with manual ViBeS/Framecounter instructions, template `GAME_PROFILING` option + HUD/log example. T4–T6: docs/methodology/recipes/api (568 documented, ledger v2d extensions 29, raylib 515/630 unchanged), hardware baseline PCH-1000 fw 3.70 (3-repeat bench/report, HUD screenshot, ON vs OFF/HUD overhead, tools check, optional gprof status), v1.7.0 + tag `v1.7`. |
| D-063 | S18 results (2026-12-26): profiling/benchmarking infrastructure implemented for v2d/raylib builds (raylib ledger unchanged 515/630, 115 absent; v2d native extensions 23→29, documented public functions 562→568). `v2d_profiling.c`/`v2d_profiling_hud.c` + `v2d.h` add `v2d_prof_begin/end/reset/get_stats/log/draw_hud`, `V2dProfSpan` (FRAME/RECORD/SUBMIT/WAIT/AUDIO_MIX/AUDIO_DECODE/INPUT), `V2dProfSpanStats`/`V2dProfStats`, `V2D_PROF_BEGIN/END`; CMake `V2D_PROFILING` OFF default, ON propagates `-DV2D_PROFILING=1` PUBLIC; lock-free atomic accumulators (no allocation/locks/log in spans), host clock_gettime/Vita `sceKernelGetProcessTimeWide`; spans in window frame loop (WAIT=`v2d__gxm_begin`, RECORD between BeginDrawing/EndDrawing, SUBMIT=`v2d__gxm_end` incl. display-queue backpressure), audio render/decode, input update; HUD split into separate object to keep host tests free of draw/font dependencies. `examples/bench_suite`: release `v2d_bench`/`v2d_bench333` (46 default VPKs unchanged); profiling build adds `v2d_bench_prof`/`v2d_bench_prof333` with HUD at (96,8); new `audio_mix` (4 sounds + callback stream + stream/mixed processors; mix 1329/1599 µs, 0 xruns/underruns/clipped), `input_queries` (1000 query loop, 307 µs), one-shot `core_load` `BENCH load` ops with `loadcheck ok=1`; HUD screenshot in warm-up (`bench_hud.png`). `scripts/bench_run.sh` (variants/vpk, repeats, log-completion polling, `.deploy.txt`, meta), `tools/bench_report.py` (BENCH/PROF parse, median/min/max, table/json/csv, condition-validated compare, `--self-test` in check_release), `scripts/profile_build.sh` (build/vita-prof; optional `--gprof`/`--gprof-report`/`--link-libc-p` vitagprof path; missing lib prints instructions), `scripts/vita_tools_check.sh` (read-only host/console detection incl. optional ViBeS/Framecounter/FPS, fw 3.65 notes), template `GAME_PROFILING` HUD/log integration. Host 30/30 default and 30/30 with `V2D_PROFILING=ON` (`test_profiling`); hardware PCH-1000 fw 3.70 3-repeat baseline recorded (release333 medians: bunnymark 1k/5k/10k/20k/5k-rot0 draw 2970/14540/29469/58928/11152 µs, shapes 38403 µs/25.7 fps, text 5088 µs, blits 8 µs, audio_mix mix 1329/1599 µs 0 errors, input_queries 307 µs; load ops logged); spans-only CPU overhead ≤~2.5% on CPU-bound routes; HUD adds ~0.48-0.55 ms RECORD CPU/frame (5k capped fps 59.7→59.0; Grade D only); Framecounter detected in console tai config, ViBeS not installed, vitagprof missing (setup hint; gprof path build-unverified), udcd `/dev/video0` absent; template profiling VPK valid; v2d 1.7.0, release notes, LL-094..LL-098, recipe `vita-profiling-and-hud-workflow.md`, skill refs updated+installed, tag `v1.7`. |
| D-064 | S19 pinned (2026-12-26): profiling-driven 2D renderer CPU performance pass at 333 MHz default clocks. T0 adds primitive-split shape bench routes (`shapes_circle` 500, `shapes_line` 200, `shapes_rrect` 100, `shapes_tri` 100, same geometry as `shapes`) and captures a 3-repeat Grade A `release333` pre-optimisation baseline after adding routes (same route set for `bench_report.py` compare). T1 internal fast quad emitter in `v2d_batch.c` writing `V2dVertex` directly into the ring (no `V2dBatchVert tmp[4]` staging), cached Camera2D trig, hoisted uniform tint premultiply and f16 UVs, byte-identical to reference; new host `test_batch_fast` (host tests 31); no public API/ledger/docs count changes (515/630, 29 extensions, 568 documented). T2 shapes hoist `ensure_solid`/color/custom-UV work, direct emit, exact geometry/pixels. T3 sprites/text/draw fast paths (rot0/rot split, precomputed UV/tint). T4 measurement-gated triangle-list runs (3 verts/tri, triangle IB/index mode, GXM mock) only if shapes target missed. Targets: shapes 900 `draw_avg_us` ≤16,600 (min ≥40% cut), bunnymark 5k ≤10,000 (min ≥25%), 10k ≤16,600 (min ≥30%), no text/blit/audio/input/load regression; hardware A/B 3 repeats + `PROF` check, correctness/pixel parity, docs/LL/recipes/skill, v1.8.0 + tag `v1.8` (results D-067). |
| D-065 | S20 pinned (2026-12-26): real-world validation by porting local SDL2 game `~/vita-work/space-invaders` (693-line C, no assets, 480×272×2) to sibling `~/vita-work/space-invaders-v2d` (title `VINV00001`) using only public raylib 2D/v2d APIs (no SDL/GL/GXM). T0 scaffold from template, `SetExitKey(KEY_NULL)` (Start pause, SELECT `KEY_TAB` → `v2d_request_close`), TraceLog log, clean shutdown, `check_vpk`/no-GL; T1 native 960×544 layout (rectangle pixel art, `DrawTextEx` default font HUD/menus, no letterbox), screenshots/pixel checks; T2 pad/stick/key input edges, generated 48 kHz S16 square-wave `Wave` sounds via `LoadSoundFromWave` (0 xruns/underruns/clipped), high score `ux0:data/VINV00001/highscore.txt` via LoadFileText/SaveFileText; T3 compile-time `AUTOPLAY` with deterministic input and per-second `GAME` log, 60 s run + 300 s soak + profiling/HUD check on PCH-1000 fw 3.70; T4 `docs/getting-started.md`, template README/example polish, recipe `sdl2-to-v2d-port.md`, LL/skill; T5 library gap fixes only with tests+evidence if found; v1.9.0 + tag `v1.9` (results D-068); expected counts unchanged unless a gap fix adds tests/APIs (31 tests, 568 documented, 29 extensions, 515/630, 46 VPKs). |
| D-066 | S21 pinned (2026-12-26): native 2D post-processing effect pass and v2.0 API freeze. T0 public extension in `v2d.h`: `V2dEffect` (NONE/SCANLINES/VIGNETTE/CRT/DESATURATE/PIXELATE/COUNT), `V2dEffectParams {float strength; float time;}`, `void v2d_effect_draw(Texture2D texture, Rectangle source, Rectangle dest, V2dEffect effect, const V2dEffectParams *params)`; NULL params defaults strength 1/time 0, strength clamped 0..1, NONE = normal textured quad (pixel-identical to DrawTexturePro), current blend, painter order, no frame-path alloc/lock/log; `V2D_PROG_EFFECT` (program count 5) reuses 32-byte `V2dDrawCmd` replacing `run.reserved[3]` with `effect/strength/time`; host `test_effect` (host tests 32). T1 `shaders/effect_f.cg` fragment with `uTex`/`uEffect` (kind,strength,time)/`uTexSize`, reused `quad_v`, uniform branches for 5 effects (CRT warp+scanlines+chromatic+optional time roll), shader table 6→7 with GXP cache, program creation all blends, fragment default uniform binding in `v2d_gfx_submit.c`, GXM mock tests. T2 effects example with deterministic RT/grid/bars/probes, screenshots 960×544 for all effects and strength/time sweeps, NONE parity, visual tuning, clean shutdown. T3 `docs/api-stability.md` semver policy (raylib Shader/3D still out of scope), api/ledger updates (documented 568→569, extensions 29→30, raylib 515/630 unchanged), recipes/LL/skill, `check_release.sh` green (47 VPKs incl. effects example), v2.0.0 + tag `v2.0` (results D-069). |
| D-067 | S19 results (2026-12-26): profiling-driven 2D renderer CPU pass implemented (raylib ledger unchanged 515/630, 115 absent; v2d extensions 29; documented public functions 568; host tests 30→31). `v2d_batch.c`: `v2d_batch_add_quad_fast`/`v2d_batch_add_tri_solid`/`v2d_batch_add_tri_color`/`v2d_batch_color_word`; `batch_begin_quad` allocates 48-byte vertices directly from the vertex ring (checks used/capacity, advances `used`; all vertex allocs are 48-byte quads so 16-byte alignment holds), writes `xy`/`uv`/premultiplied colour as three `uint32_t` words via `may_alias` stores, caches Camera2D `cam_c/cam_s` in `V2dBatch` (`v2d_batch_set_camera`), computes f16 UVs once per quad (all-zero and full-texture `(0,0)-(1,1)` fast cases skip conversion), reuses the third vertex for triangle quad expansion (6 vs 8 position conversions), keeps generic `v2d_batch_add_quad_verts` as byte-exact reference; `tests/test_batch_fast.c` proves byte equivalence (random coords/UV/colours, camera, alpha 0/partial/255, max-quad split, ring-full). Shapes: `DrawCircleSector` hoists `ensure_solid`/colour word and calls `v2d_batch_add_tri_color`; `DrawTriangleGradient` uniform fast branch; `emit_tri`/`emit_quad4` fast uniform/no-custom paths; `ensure_solid` reads `v2d__blend_state` (global in `v2d_draw.c`) and early-returns for an open matching solid run. Sprites/text: `sprite_quad`/text glyph/`v2d__draw_mask_quad`/`v2d_draw_quad` use fast emitter; `v2d_draw_sprites` caches source UVs across identical source/flip, splits rot0, uses newlib `sincosf` (explicit declaration under `__vita__`). Bench: primitive-split `shapes_circle` (500), `shapes_line` (200), `shapes_rrect` (100), `shapes_tri` (100) routes with shared geometry; `bench_run.sh` Ninja target paths fixed (`examples/bench_suite/...`). Hardware PCH-1000 fw 3.70, default clocks 333/222/111/111, Grade A release333, 3 clean repeats per build (baseline build `v2d-3b22589-20261226T104928Z`, candidate `v2d-3b22589-20261226T104959Z`, same VPK sha256 `4ea70c88…`): draw_avg_us medians baseline→candidate: bunnymark 1k 2,973→1,519, 5k 14,554→7,305 (-49.8%), 10k 29,499→15,013 (-49.1%), 20k 59,025→29,938 (-49.3%), 5k rot0 11,171→5,264 (-52.9%); shapes 38,414→14,765 (-61.6%, 25.7→59.9 fps); shapes_circle 30,889→10,095 (-67.3%), shapes_line 415→331, shapes_rrect 6,995→4,358, shapes_tri 200→116; text 5,134→3,933 (-23.4%); blit 9→8; input 311→312 (noise); draws/vertices unchanged on every route; audio_mix mix 1,327→1,328 µs with 0 xruns/underruns/clipped; load medians within noise; loadcheck ok=1; clean shutdown; no new core dumps. 10k draw is under 16.67 ms but wall 21.09 ms/47.4 fps (cpu_avg 19,048 µs; cpu_min 15,179 µs ≈ draw+0.17 ms) and 20k wall 41.23 ms/24.3 fps (cpu_avg 36,844 µs): remaining time is submit/display-queue/GPU backpressure, not record. S19-T4 triangle-list runs not implemented (shapes target met without; rejection recorded). `v2d_bench_prof333` (HUD build) PROF run completed cleanly in 100 s (15 `PROF frame=300 enabled=1` lines, `/tmp/v2d-bench/s19-prof/run-1.log`): bunnymark 10k total 19,275/record 15,392/submit 3,611 (max 14,055)/wait 40 µs (draw 14,973) and 20k total 36,993/record 30,297/submit 6,404 (max 14,211)/wait 45 µs (draw 29,860), confirming the extra wall time is submit/display/GPU backpressure; shapes 900 total 16,679/record 15,021/submit 1,368/wait 39; audio_mix record 432, mix avg/max 1,340/1,578; HUD adds ~0.4-0.5 ms to RECORD vs release draw_avg. `hello_clear` 600 frames and `raylib_2d_gaps` 25/25 PASS (shape pixel probes/readback) clean; two late sprite-route stalls also reproduced on the pre-S19 baseline VPK at frame 720 (no core dump, LL-055 display/GPU wait signature), 3 clean runs per build used. v2d 1.8.0, release notes v1.8, LL-099..LL-104, recipe `gxm-fast-2d-record-path.md`, skill refs updated+installed, tag `v1.8`. |
| D-068 | S20 results (2026-12-26): real-world validation complete — local SDL2 `space-invaders` (693-line `src/main.c`, no assets) ported to sibling `~/vita-work/space-invaders-v2d` (`VINV00001`, 903-line `src/main.c`, own `sce_sys`) using only public raylib/v2d APIs; no v2d source/API gap (ledger unchanged 515/630, 115 absent, 29 extensions, 568 documented functions, host tests 31, default VPKs 46). Port: native 960×544 via 480×272 logical ×2 `rect_px` (no RT/letterbox), run-length invader rectangles, `DrawTextEx(GetFontDefault())` at 14–64 px with top bar (title/hint/`HI 000000`) and bottom HUD (score/wave/lives), TITLE/PAUSED/GAME OVER overlays with `MeasureTextEx` layout; states 0=title,1=playing,2=paused,3=gameover; `SetExitKey(KEY_NULL)`, START pause edge, SELECT `KEY_TAB`→`v2d_request_close()`, CROSS `KEY_SPACE` fire edge + 260 ms cooldown/single bullet, d-pad/left stick `GetGamepadAxisMovement` 0.2 deadzone, TRIANGLE manual screenshot, SQUARE HUD toggle in profiling builds; 9 boot-generated 48 kHz mono S16 square-wave `Wave` sounds via `LoadSoundFromWave` (fire/step/hit/gameover/5 kill rows, original `±amp*7000` scale), unloaded before `CloseAudioDevice`; high score `ux0:data/VINV00001/highscore.txt` via absolute `v2d_user_dir()` path, saved on game over/exit only when improved; original `spawn_wave` initial-position fix (`set_grid_positions`). Compile-time `SPACE_INVADERS_AUTOPLAY`/`_SECONDS`/`_SHOTS`: deterministic seed `0x5EA1`, nearest-target movement, one-frame fire/start pulses, pause/resume cycle, gameover restart, timed exit, per-second `GAME` line, optional blocking state screenshots. Hardware PCH-1000 fw 3.70, default clocks: normal build 60 fps, 9 sounds, `xruns/underruns/clipped=0`, mix 517/905 µs, synthetic VitaCompanion input verified start, fire edge (hold no repeat), left-stick bbox 464..495→203..234 native x, pause/resume, manual screenshot, SELECT quit, highscore 0→70→loaded 70→510; 60 s autoplay+shots clean (score 510, wave1, lives1, 0 errors, highscore saved, `autoplay_done t=60.01`, title/gameplay/paused 960×544); 110 s gameover-capture clean (`si_gameover.png` 960×544, gameover score500 at frame3222, restart, `autoplay_done t=110.01 frames=6172`, 60.00 fps avg, 0 errors, mix 542/1089); 20 s profiling/HUD `PROF frame=986 enabled=1 total 16,202/record 1,494/submit 14,430/wait 44 µs`, audio_mix 539/989, input 28, HUD screenshots; 300 s soak: first attempt stalled at t=160 s (frame 9300) with no core dump; retry completed cleanly with 299 per-second GAME lines, `autoplay_done t=300.01 frames=17979 score=480`, `GAME_EXIT frames=17979 elapsed=300.04 fps=60.00 high_score=910 sounds_live=9 xruns/underruns/clipped=0 mix 546/1163 µs`, per-second fps 59.0–60.0, CDRAM 1 MiB/32 MiB + MAIN 0/8 MiB + tex_live=1 constant, 2 gameovers+restarts, wave 2, pause/resume, high score 910 saved, clean shutdown, no new core dumps (retry build `v2d-ab3f04e-20261226T122402Z`). Docs: `docs/getting-started.md`, template README polish (BUILD_DIR/path/exit/audio/input), recipe `sdl2-to-v2d-port.md`, LL-105..LL-110, skill refs installed; fresh template copy built valid VPK; v2d 1.9.0, release notes v1.9, tag `v1.9`. |
| D-069 | S21 results (2026-12-26): native 2D effects + v2.0 API freeze implemented. `include/v2d.h` adds `V2dEffect` (NONE/SCANLINES/VIGNETTE/CRT/DESATURATE/PIXELATE/COUNT), `V2dEffectParams {strength,time}` and `v2d_effect_draw(texture,source,dest,effect,params)`; public documented functions 568→569, v2d native extensions 29→30, raylib ledger unchanged 515/630 (115 absent, 0 type mismatch). `V2dProgramKind` adds `V2D_PROG_EFFECT` (count 5); the 32-byte `V2dDrawCmd` keeps its size with `run = {texture, effect, strength, time}` (`_Static_assert`); `v2d_batch_set_effect` closes runs on param change, non-effect programs zero effect fields, `program_uses_texture` includes EFFECT. `v2d_effect_draw` mirrors `DrawTexturePro` geometry (negative source/dest flips, WHITE tint), uses current blend and painter's order, defaults NULL params to {1,0}, clamps strength [0,1] (NaN→0), warns once on invalid texture/cubemap/unknown effect, and routes `V2D_EFFECT_NONE` to `DrawTexturePro` (plain RGBA/mask quad, full-image identical). `shaders/effect_f.cg` reuses `quad_v`, takes `uTex`/`uEffect`/`uTexSize` (default uniform container 14) and implements the five effects with uniform branches (scanlines odd source-texel row `strength*0.35`; vignette `smoothstep(0.20,0.95,2*dot(d,d))` up to `strength*0.80`; CRT barrel warp `1+strength*0.36*|cc|²`, scanlines `0.30`, RGB split `1.5*strength` texels, rolling band `0.06*sin((y+time*0.25)*2π)`, edge darkening `0.45`, black outside; desaturate luma `0.299/0.587/0.114`; pixelate block `1+floor(strength*15)` sampled at texel centres `cell*block+floor(block*0.5)+0.5`; NONE/unknown = `tex2D*vColor`). Shader table 6→7 (`V2D_SHADER_COUNT 7`, descriptor `effect_f`, cache tag `v2d1` unchanged), embedded via `embed_shaders.py`; `V2dGfxShaderSet.effect_f`, `V2dGfxProgram.u_effect/u_tex_size`, 6 fragment programs per kind registered for all blends (shutdown unregisters 7 ids); submit binds texture for EFFECT, sets vertex `uScreen` and fragment default uniforms `uEffect`/`uTexSize` from the bound texture, draws static quad IB. GXM mock handles `uEffect`/`uTexSize` on the fragment default buffer; `test_gxm_mock` expects vp=2, without_blend=5, with_blend=20, fp=25 and checks effect submit. Host `tests/test_effect.c` covers NONE command/vertex equality with DrawTexturePro, fields/vertices/UVs, NULL defaults, clamping/NaN, flips, blend/painter order/run splitting, one-time warnings and ring-error paths; `test_frame_alloc` includes an effect draw (0 allocator calls); host tests 31→32. `examples/raylib_effects` (`v2d_effects.vpk`, default VPKs 46→47) renders a deterministic 960×544 RT scene (grid, pure colour bars, gray patch, 2-px line, red/green strip, gradient, text, moving marker), verifies NONE vs DrawTexturePro by full-image FNV-1a hash and probes, every effect at strength 0/0.5/1.0, CRT time 0 vs 3.0 (center 128→136), saves 960×544 screenshots (`fx_none/scanlines/vignette/crt/crt_anim/desaturate/pixelate.png`). Hardware PCH-1000 fw 3.70 default clocks 333/222/111/111, build `v2d-f801be9-20261226T125321Z`: first effect launch compiled/cached `effect_f` 1844 B (`ux0:data/VITD00001/shaders/effect_f_CF55D4F4.gxp`), later runs cache hit; `FX SUMMARY pass=38 fail=0 draws=312 vertices=19656 tex_live=2 tex_bytes=1048576 cdram=5226496/33554432 main=0/8388608`, `shutdown: complete`, no new core dumps; probe values scanline odd 128→106/83, vignette corner (64,96,128)→(38,58,77)/(13,19,26), CRT corner (0,0,0) and split (4,251,0)→(157,207,0)/(240,236,0), desat red (255,0,0)→(165,38,38)/(76,76,76), pixelate block16 white (252,253,253) vs block8 line dropped; record cost full-screen effect quad min/avg 5/5 µs over 17 samples (CPU record only, grade D). Validation pitfalls recorded: `row` is a reserved SceShaccCg keyword (rename `srow`; compile failure produced no GXP and clean init failure), `BeginTextureMode` must be inside `BeginDrawing`/`EndDrawing`, console FPS overlay plugin occupies top-left pixels (corner probe moved to (8,536)), CRT warp moves edge boundaries (split probe on centred strip x=480,y=390). Docs: `docs/api-stability.md` (public surface = both installed headers, semver/ABI/deprecation/out-of-scope policy), `docs/api.md` updated (569 documented, 30 extensions), ledger regenerated 515/630 (115 absent), recipe `gxm-2d-effect-shader.md`, LL-111..LL-114, skill refs installed/validated, getting-started/template mention effects + stability, release notes v2.0, plan/README/index/sprints updated; version 2.0.0; `check_release.sh` green (32 tests, 47 VPKs, no-GL, docs 569, ledger); tag `v2.0`. |
| D-070 | S22 pinned (2026-12-26): effect pass in real ports, fill-cost benchmark and chained passes. T0 Galaga Vita (`~/vita-work/galaga-vita`, `VLGA00001`) replaces its compiled-out GLSL CRT path with `v2d_effect_draw`: OFF plain `DrawTexturePro`; SOFT `V2D_EFFECT_SCANLINES` strength `clamp(scanlineIntensity/35,0,1)`; ARCADE `V2D_EFFECT_CRT` strength `clamp(0.80*(scanlineIntensity/35)*(0.80+0.20*fx/100),0,1)` with `time=GetTime()`; same source/dest rects preserve power-scale/shake; `GALAGA_CRT` default 1; capture-build hardware check OFF/SOFT/ARCADE with device options backed up/restored. T1 `examples/bench_suite` adds routes 11–17 (`effect_none/scanlines/vignette/crt/desaturate/pixelate/chain`) over a deterministic 960×544 source RT rendered once; default VPKs keep 22 routes; console LL-055 stall workaround: opt-in `-DBENCH_EFFECT_ONLY=ON` runs one route per launch (route 11–17 from `ux0:data/<TITLE>/bench_route.txt`, warmup 0, 300 measured frames, same BENCH format), 3 repeats per route, logs concatenated for `bench_report.py`. T2 `examples/raylib_effects` adds two-RT DESATURATE→CRT chain case with probes + `fx_chain.png` and opt-in `-DV2D_EFFECTS_CHAIN_ONLY=ON` focused build; docs/hardware table, profiling doc, recipe, LL, skill, release notes v2.0.1; no public API change (patch release, 32 tests, 569 docs, 515/630 + 30 extensions, 47 VPKs); tag `v2.0.1` (results D-071). |
| D-071 | S22 results (2026-12-26): effect pass integrated and measured; no v2d public API change (patch 2.0.1). Galaga (`~/vita-work/galaga-vita`, local sibling): GLSL strings/`LoadShaderFromMemory`/`SetShaderValue`/`BeginShaderMode` removed, `GALAGA_CRT` default 1, boot log `crt/int/fx`; capture build (`GALAGA_CAPTURE_FRAME=100`, `GALAGA_FRAMES=120`, autoplay off; device options style 0/1/2, int 40, fx 105, original restored) on PCH-1000 fw 3.70 default clocks: OFF/SOFT identical nonblack count/bbox `(34,2)-(805,543)`, SOFT alternates 2-screen-row bands by exact 0.650 (11→22 colours); ARCADE 1,159 colours, warped bbox `(71,18)-(795,527)`, channel split/vignette, diff mean 9.36 vs OFF (SOFT 1.45); all `DONE frames=120 stage=0`, `shutdown: complete`, no core dumps; release `build/galaga.vpk` check_vpk 57 entries 0/0. Bench: routes 11–17 added with deterministic 960×544 source RT; focused `-DBENCH_EFFECT_ONLY=ON` (single route per launch via `bench_route.txt`, warmup 0, 300 frames, same conditions, same VPK sha256, build `v2d-cfd1c7d-20261226T135136Z`) 7 routes × 3 clean repeats after full-suite attempts hit the LL-055 mid-frame stall (no core dump; `hello_clear` clean). Medians `draw_avg_us` 9/7/8/6/7/7/359 µs and `cpu_avg_us` 16,574/16,577/16,587/24,249/16,577/16,585/30,964, `wall_avg_ms` 16.60/16.59/16.61/24.28/16.59/16.61/30.97, `fps` 60.3/60.3/60.2/41.2/60.3/60.2/32.3 for NONE/SCANLINES/VIGNETTE/CRT/DESATURATE/PIXELATE/CHAIN; chain draws 1200/verts 4200/tex_sw 600/prog_sw 1200. Single-tap effects fit 60 Hz; CRT 3-tap misses vblank (~7.6 ms over 16.67); two-pass chain ~31 ms. `examples/raylib_effects` chain: focused `-DV2D_EFFECTS_CHAIN_ONLY=ON` (build `v2d-cfd1c7d-20261226T140444Z`) 6/6 PASS — red `(39,39,39)` grayscale, corner `(0,0,0)`, centre `(128,128,128)`, `fx_chain.png` 960×544, `shutdown: complete`; full example run passed through `desat_s05` then hit the LL-055 stall (~28 s). Docs: `docs/hardware.md` effect table, `docs/profiling-and-benchmarking.md` focused mode + S22 baseline, recipe `gxm-2d-effect-shader.md` S22 section, LL-115..LL-117, skill refs updated/installed, release notes v2.0.1, plan/README/index/sprints updated; version 2.0.1; `check_release.sh` green (32 tests, 569 docs, 515/630 + 30 extensions, 47 VPKs); tag `v2.0.1`. |
| D-072 | S23 pinned (2026-12-26): Effects 2.1 additive minor release. T0 public transition API: `V2dTransition` (NONE/FADE/DISSOLVE/WIPE_LEFT/WIPE_RIGHT/WIPE_UP/WIPE_DOWN/COUNT), `V2dTransitionParams {float progress; float time;}`, `v2d_transition_draw(from,to,source,dest,transition,params)`; NULL params={progress=1,time=0}, progress clamped [0,1] (NaN→0), NONE=plain `to`, unknown warns once and acts as NONE, invalid/cube handles skip with one-time warning, WHITE tint/current blend/painter order, no frame-path alloc/lock/log; `transition_f.cg` with `uTex` (TEXUNIT0 from)/`uTex2` (TEXUNIT1 to), `uTransition` (kind,progress,time), `uTexSize`; batch `V2D_PROG_TRANSITION` (count 6) with 32-byte union run `{texture,texture2,transition,progress}`, `v2d_batch_set_texture2/set_transition`; GXM state cache gains unit-1 texture/epoch (`v2d__gfx_state_set_texture2`, `sceGxmSetFragmentTexture(ctx,1,...)`, stats count), mock/test accept sampler index 1. T1 grade API: `V2dGradeParams {brightness,contrast,saturation}` defaults {1,1,1}, clamped [0,2] (NaN→1), `v2d_grade_draw(texture,source,dest,params)`; `grade_f.cg` single tap `uGrade`; `V2D_PROG_GRADE` (count 7) union run `{texture,brightness,contrast,saturation}`, `v2d_batch_set_grade`; shader table 7→9, 6 blend variants each, GXP cache tag unchanged. T2 bench routes 18–22 (`effect_crt_lowres` 480×272 CRT target + 2× point blit, `grade`, `transition_fade/dissolve/wipe`) → default suite 27 route windows; focused `-DBENCH_EFFECT_ONLY=ON` accepts routes 11–22 (warmup 0, 300 frames, same BENCH format); `examples/raylib_effects` adds transition/grade probes + screenshots and focused `-DV2D_EFFECTS_V21_ONLY=ON`; hardware verification on PCH-1000 fw 3.70. T3 docs/stability (v2.1 additive, 571 documented functions, extensions 30→32, host tests 32→34, ledger 515/630 unchanged, 47 VPKs), recipe/LL/skill, release v2.1.0, plan/README/index/sprints, tag `v2.1` (results D-073). |
| D-073 | S23 results (2026-12-26): Effects 2.1 additive minor implemented (v2.1.0). `include/v2d.h` adds `V2dTransition` (NONE/FADE/DISSOLVE/WIPE_LEFT/RIGHT/UP/DOWN/COUNT), `V2dTransitionParams {progress,time}`, `v2d_transition_draw(from,to,source,dest,transition,params)` (NULL params {1,0}; progress clamp [0,1] NaN→0, time NaN→0; NONE delegates plain `to` after validating both handles; unknown warns once→NONE; invalid/cube warns once and skips; WHITE tint/current blend/painter order; no frame-path alloc/lock/log) and `V2dGradeParams {brightness,contrast,saturation}`, `v2d_grade_draw(texture,source,dest,params)` (NULL {1,1,1}; clamp [0,2] NaN→1; single tap). Shaders: `transition_f.cg` (uTex TEXUNIT0, uTex2 TEXUNIT1, uTransition, uTexSize; FADE lerp, DISSOLVE deterministic source-texel hash with exact 0/1, WIPE directions ±0.01 soft edge clamped 0/1) and `grade_f.cg` (contrast around 0.5, brightness, luma saturation, alpha preserved). Shader table 7→9; GXP cache tag unchanged; first hardware compile `transition_f` 1868 B (`transition_f_E3E6DA39.gxp`), `grade_f` 400 B (`grade_f_40C483F3.gxp`). Program kinds 5→7 (`V2D_PROG_TRANSITION/GRADE`), 37 fragment programs (without_blend=7, with_blend=30). 32-byte `V2dDrawCmd` kept: transition kind stored in existing `reserved` byte, union `u.trans {texture,texture2,progress,time}`, `u.grade {texture,brightness,contrast,saturation}` (deviation from D-072 pinned union layout to fit 16 bytes); `v2d_batch_set_transition/texture2/grade`; GXM state adds `texture2/texture2_epoch` + `v2d__gfx_state_set_texture2` (`sceGxmSetFragmentTexture(ctx,1,...)`, stats count); mock accepts texture index 1 (`texture2_binds`/`last_texture2`), knows `uTex2` resource 1/`uTransition`/`uGrade`, fragment table 32→64. Host tests 32→34 (`test_transition`, `test_grade`; `test_frame_alloc` covers both with 0 allocations); `test_gxm_mock` checks 7/30/37 and unit-1/uniform/submit paths. `examples/bench_suite` adds routes 18–22 (`effect_crt_lowres`, `grade`, `transition_fade/dissolve/wipe`) → default suite 27 route windows; focused `-DBENCH_EFFECT_ONLY=ON` accepts 11–22 (warm-up 0, 300 frames). Focused 3-repeat hardware medians (PCH-1000 fw 3.70, default clocks 333/222/111/111, build `v2d-824309a-20261226T151304Z`, same VPK sha, clean shutdown): effect_crt_lowres draw 366/cpu 16,584/wall 16.61/fps 60.2 (draws 1200/verts 4200/tex_sw 600); grade 7/16,577/16.59/60.3 (600/2100/300); transition_fade 8/16,577/16.60/60.2 (600/2100/600); transition_dissolve 8/16,593/16.61/60.2; transition_wipe 8/16,597/16.61/60.2. `examples/raylib_effects` adds transition/grade checks and `-DV2D_EFFECTS_V21_ONLY=ON`: hardware 16/16 PASS (FADE center 128→164,104,84→200,80,40; DISSOLVE mid 4050/8160; WIPE probes; grade sat0 red 76,76,76/yellow 226,226,226/bg 90,90,90; brightness 0.5 center 64/red 128; contrast 1.5 bg 32,80,128; screenshots fx_transition_fade/dissolve/wipe.png + fx_grade.png 960×544), clean shutdown, no core dumps. Docs: api 569→571 functions, ledger 515/630 + 32 v2d extensions, api-stability v2.1 additive minor, recipe `gxm-2d-transition-and-grade.md`, LL-120..LL-122, skill refs installed, hardware/profiling docs, release notes v2.1, plan/README/index/sprints, version 2.1.0; `check_release.sh` green (34 tests, 571 docs, 515/630 + 32, 47 VPKs); tag `v2.1`. |
| D-074 | S24 pinned (2026-12-26): transitions and colour grading in real ports (v2.1.1 patch, no v2d API change). T0 Galaga (`~/vita-work/galaga-vita`, `VLGA00001`): compile toggles `GALAGA_TRANSITIONS`/`GALAGA_GRADE` default 1; extra 480×272 point RTs `prevCanvas`/`transCanvas`; snapshot previous `canvas` only when `SceneManager` id changes; composite `prevCanvas`→`canvas` with `v2d_transition_draw` (DISSOLVE title→stage/endless, FADE elsewhere, 0.35 s) before the S22 CRT/soft/OFF blit so ARCADE 480×272 CRT applies to transitions; disable black fade overlay while compositing; grade pause `{0.95,1.0,0.35}` and ~0.15 s hit flash brightness 1.35→1.0 on 480×272 before CRT; preserve power/shake/input/audio/options; capture-build mid-transition/pause/hit screenshots + 60 fps ARCADE log, A/B toggle, release VPK 0/0. T1 Space Invaders (`~/vita-work/space-invaders-v2d`, `VINV00001`): scene/prev 960×544 RTs; render gameplay/HUD/overlays into scene RT; snapshot on state change; title→playing FADE 0.35 s, playing→gameover DISSOLVE, gameover→title FADE; pause grade `{0.95,1.0,0.35}`, hit flash ~0.12 s; keep autoplay/GAME lines/screenshots (plus focused mid-transition shots), 60 fps/0 audio errors/clean shutdown, VPK 0/0. T2 recipe `gxm-2d-transitions-in-ports.md`, LL, skill refs installed, docs/hardware, release notes v2.1.1, D-074/D-075, version 2.1.1, counts unchanged (34 tests, 571 docs, 515/630 + 32 extensions, 47 VPKs, 27 bench routes), tag `v2.1.1` (results D-075). |
| D-075 | S24 results (2026-12-26): transitions and colour grading wired into the two real ports (v2.1.1 patch, no v2d API/ABI change; 34 tests, 571 documented functions, 515/630 + 32 extensions, 47 VPKs, 27 bench routes unchanged). Galaga (`~/vita-work/galaga-vita`, `VLGA00001`): `GALAGA_TRANSITIONS`/`GALAGA_GRADE` default 1 plus capture hooks; 480×272 `prevCanvas`/`transCanvas`/`gradeTarget`; previous canvas snapshotted only on `SceneManager` id change; DISSOLVE title→stage/endless / FADE elsewhere 0.35 s composited before the S22 CRT/SOFT/OFF blit; legacy full-black fade only before the first transition; pause grade `{0.95,1.0,0.35}`, fighter hit/capture `hitFlash` brightness up to 1.35 decaying 0.15 s; power/shake/input/audio/options intact. Hardware PCH-1000 fw 3.70 default clocks: capture build `v2d-50165ff-20261226T160249Z` logged transition 2→3 kind=2 frame 61, `TRANSITION_CAPTURE` frame 69 progress 0.52, `FLASH_CAPTURE` frame 1265 flash 0.89, steady draw 16.39–16.56 ms (window averages 50.8–53.7 fps only from blocking screenshot stalls), `DONE frames=1800`, `shutdown: complete`; clean release pause capture probes graded cyan `(110,195,195)`/yellow `(224,224,139)` = saturation 0.35 × brightness 0.95, `FRAME frames=1800 fps=60.0 draw=16.56 ms post=0.06 ms`; A/B `GALAGA_TRANSITIONS=0`/`GALAGA_GRADE=0` logs compiled out and runs 60.1–60.4 fps draw 16.34–16.55 ms; release VPK 57 entries 0/0. Space Invaders (`~/vita-work/space-invaders-v2d`, `VINV00001`): `SPACE_INVADERS_TRANSITIONS`/`GRADE` default ON, `TRANSITION_SHOTS` default OFF; 960×544 `s_scene_rt`/`s_fx_rt`/`s_prev_rt`; state-change snapshot; TITLE→PLAYING FADE, PLAYING→GAMEOVER DISSOLVE, GAMEOVER→PLAYING FADE (restart goes straight to play, so the pinned GAMEOVER→TITLE maps to the actual restart transition); pause cancels a transition and grades `{0.95,1.0,0.35}`, hit flash brightness up to 1.35. Hardware runs `…T161308Z` (30 s), `…T161603Z` (60 s), `…T161822Z` (120 s): title→playing FADE shot frame 70 mean `(8.78,9.52,18.56)` vs title+gameplay average `(8.44,9.58,18.62)`, `si_paused.png` chroma 0.160 vs gameplay 0.441 (≈0.36×), 120 s gameover score 440 + DISSOLVE shot frame 2873 (349 KiB texel mix) + gameover shot frame 2895 + restart FADE shot frame 2955 mean `(8.49,8.50,17.65)` vs average `(8.13,8.49,17.66)`, `GAME_EXIT` frames 1370/3171/6445 elapsed 30.03/60.03/120.03 s fps 60.00 `xruns=0 stream_underruns=0 clipped=0 tex_live=4`, `shutdown: complete`, releases VPK 0/0; screenshot readback dips only the window fps line. Docs: recipe `gxm-2d-transitions-in-ports.md`, LL-123..LL-125, skill `SKILL.md` + references installed, hardware table, release notes v2.1.1, README/index/plan/sprints, version 2.1.1; `check_release.sh` green; tag `v2.1.1`. |
| D-076 | S25 pinned (2026-12-26): native custom 2D shaders, raylib-compatible subset (additive minor v2.2.0). T0 spike first: compile custom Cg vs/fs with SceShaccCg on PCH-1000, record GXP parameter layout/upload rules (category/type/componentCount/arraySize/resourceIndex/containerIndex), patch custom vs/fs with fixed `quad_v` attribute contract, probe texture*vColor*uTint, A8 text alpha, bad-Cg/missing-sharccg fallback and cache hits; go/no-go before API freeze (fallback offline GXP if runtime compile is blocked). T1 public API in `include/raylib.h`: types `Shader {unsigned id; int *locs;}`, `ShaderLocationIndex` (32), `ShaderUniformDataType` (13), `ShaderAttributeDataType` (4), `#define RL_MAX_SHADER_LOCATIONS 32`; 12 baseline functions `LoadShader`, `LoadShaderFromMemory`, `IsShaderValid`, `UnloadShader`, `BeginShaderMode`, `EndShaderMode`, `GetShaderLocation`, `GetShaderLocationAttrib`, `SetShaderValue`, `SetShaderValueV`, `SetShaderValueMatrix`, `SetShaderValueTexture`. Semantics: 16 live shaders, `locs` 32 ints initialized -1, fs required / NULL-or-empty vs = built-in `quad_v`, Cg 2D contract (`aPos`/`aUV`/`aColor`/`screen uScreen`; fragment `vColor`/`vUV` + optional samplers `uTex`/`texture0` unit 0 and `uTex2`/`texture1` unit 1, A8 text uses `t.a`); GetShaderLocation returns stable 0..31 slot (max 16 uniforms, 17th returns -1), GetShaderLocationAttrib only fixed attributes; uniform types float/vec/int/uint/mat4/sampler2d, values float4 slots default 0, SetShaderValue* closes active custom run; BeginShaderMode replaces active shader (invalid = no-op fallback), EndShaderMode/frame end resets, UnloadShader deferred release; core `v2d_shader.*` + batch `V2D_PROG_CUSTOM=7` (`V2D_PROG_COUNT=8`, fixed 0–6/37 fragment programs unchanged), 32-byte `V2dDrawCmd` kept with `reserved`=slot and union `u.custom {texture,texture2,uniform_offset,uniform_count}`, per-frame 16 KiB uniform ring snapshot on run close. T2 Vita user compile/cache (`user_v_<hash>.gxp`/`user_f_<hash>.gxp` under user shaders dir, separate user tag, 64 KiB cap, validate), GXM dynamic custom table (16 slots, reuse `s_quad_vp` or custom vp with fixed attrs stride 12, lazy fragment programs per blend, resolved vertex/fragment uniform parameters, unit-0/1 bindings, deferred unload, no `sceGxmFinish` in frame), mock counters/tests. T3 `examples/raylib_shaders` (new 48th VPK, title e.g. `V2DS00001`) with focused `V2D_SHADERS_ONLY` probes (identity, tint, scalar/array/matrix uniforms, secondary texture, custom vs, A8 text, file LoadShader, invalid fallback, mid-frame switching) + screenshots 960×544; bench route 23 `custom_shader` (27→28 route windows; focused accepts 11–23). T4 Space Invaders `SPACE_INVADERS_CUSTOM_SHADER` default ON: embedded Cg pause/flash fragment via `LoadShaderFromMemory(NULL, fs)`, fallback `v2d_grade_draw`, 30/60 s autoplay+shots 60 fps/0 audio + pause probes + A/B OFF + VPK 0/0. T5 docs/recipe `gxm-custom-2d-shaders.md`, LL, skill installed, api 583 functions, ledger 527/630 + 32 extensions/absent 103/types absent 19, api-stability additive minor, hardware, release notes v2.2.0, D-076/D-077, version 2.2.0, host tests 35, 48 VPKs, 28 bench routes, tag `v2.2` (results D-077). |
| D-077 | S25 results (2026-12-26): native custom 2D shaders implemented as additive minor v2.2.0 (no existing API behavior change). `include/raylib.h` adds `RL_MAX_SHADER_LOCATIONS` 32, `Shader`, `ShaderLocationIndex` (32), `ShaderUniformDataType`, `ShaderAttributeDataType` and 12 baseline functions (`LoadShader`, `LoadShaderFromMemory`, `IsShaderValid`, `UnloadShader`, `BeginShaderMode`, `EndShaderMode`, `GetShaderLocation`, `GetShaderLocationAttrib`, `SetShaderValue`, `SetShaderValueV`, `SetShaderValueMatrix`, `SetShaderValueTexture`). T0 hardware spike compiled custom Cg (`fs_uniforms` 488 B, `fs_matrix` 396 B, `vs_custom` 400 B) and mapped parameters (`uTint` res2 comp4, `uTime` res6 comp1, `uWeights[2]` res0 comp1 arr2, `uMode` res7 int, `texture0` TEXUNIT0, `uMat` comp4 arr4, VS attrs res0/4/8, `uScreen` res0, `uOffset` res4); SceShaccCg requires loading `libshacccg.suprx` first (direct call without module hung). Implementation: `src/core/v2d_shader.c` registry (16 live shaders, 32-int locs, 16 uniform locations, 16 components/loc, type validation, GetShaderLocation/Attrib, Begin/End, deferred unload) with weak backend hooks; integer/uint uniforms converted to numeric floats because `sceGxmSetUniformDataF` converts float inputs to the parameter type (raw int bits read as 0); `V2D_PROG_CUSTOM=7` keeps 32-byte `V2dDrawCmd` (`reserved`=slot, union `u.custom {texture,texture2,uniform_offset,uniform_count}`), 16 KiB per-frame uniform ring snapshots per run, `SetShaderValue*` flushes active run before mutating, no frame-path alloc (`test_frame_alloc` 0 calls); draw paths (sprites, shapes, text/A8, v2d_draw_quad/mask_quad) honor active shader; explicit v2d_effect/transition/grade keep built-ins. Vita platform `v2d_vita_shader.c` compiles/caches user stages (`user_v_<hash>.gxp`, `user_f_<hash>.gxp`, 64 KiB cap, fallback invalid); gfx program layer adds 16 custom slots (default `quad_v` or custom VS with fixed stride-12 attrs, lazy fragment program per blend, vertex/fragment uniform parameter upload, sampler units 0/1, deferred retire via frame fence, `v2d__gfx_custom_retire` in begin, shutdown releases). `examples/raylib_shaders` focused hardware run (build `v2d-fe23a10-20261226T175059Z`): 40/40 probes PASS (identity hash, tint, scalar/array/int including int 255/64, matrix 64/128/0, secondary sampler 128/128/255, shape, file load, invalid fallback, mid-frame switching, custom VS offset, A8 text hash), 4 screenshots 960×544, cache hits, `shutdown: complete`, no new core dumps; focused bench route 23 `custom_shader` default clocks 333/222/111/111 3 repeats (build `…T175838Z`): draw 10/8/9 µs, cpu 16602/16607/16574, wall 16.625/16.630/16.606 ms, fps 60.1/60.1/60.2, draws 600/verts 2100/tex_sw 300/prog_sw 600 (444 clocks 5/6/6 µs, 60.2 fps). Space Invaders `SPACE_INVADERS_CUSTOM_SHADER` default ON (`…T180204Z`): `CUSTOM_SHADER active (Cg pause/flash)`, 30 s autoplay `GAME_EXIT frames=1367 elapsed=30.02 fps=60.00 xruns=0 stream_underruns=0 clipped=0 tex_live=4`, `si_paused.png` chroma 0.160 vs gameplay 0.441 / bright max 113.1 vs 175.3, `shutdown: complete`; A/B OFF (`…T180348Z`) `GRADE active` only, `frames=1476 elapsed=30.03 fps=60.00`, clean shutdown; Space Invaders release VPK rebuilt with ON. Docs: recipe `gxm-custom-2d-shaders.md`, LL-126..LL-129, api 583 functions, ledger 527/630 + 32 extensions (103 absent, 19 types absent), api-stability v2.2 note, hardware table, release notes v2.2, README/index/plan/sprints, skill installed, version 2.2.0, host 35 tests, 48 VPKs, 28 bench routes; `check_release.sh` green; tag `v2.2`. |
