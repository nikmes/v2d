---
name: psvitadeveloper
description: >-
  Develop native PlayStation Vita (PSVita / PS TV) homebrew and 2D game libraries
  directly on SceGxm with VitaSDK: toolchain and console setup, GXM device/display/frame
  loop, runtime Cg shader compilation and GXP caching, memory budgets, audio through
  sceAudioOut and streaming audio, input, VPK packaging, deployment, raylib-compat
  auditing, host testing/mocks, hardware-verified benchmarking and release checks.
---

# PS Vita developer (native SceGxm)

Knowledge for building native PS Vita applications and libraries that run well **on real
hardware**. Seeded from the v2d project (native SceGxm 2D library); standalone skill with
`references/` for the longer checklists (see the end of this file).

Source tags: `[measured: device, context]` (our hardware), `[public: source]` (SDK header /
documentation), `[derived]` (arithmetic from tagged facts), `[practice]`. Keep the
discipline when adding to this skill.

## First run on a new machine or project

1. Check the toolchain: `VITASDK` set (e.g. `/home/psvita/vitasdk`), `arm-vita-eabi-gcc`,
   `vita-elf-create`, `vita-make-fself`, `vita-pack-vpk`, `vita.toolchain.cmake`,
   `vita.cmake`, `cmake`, `ninja`, `python3`. The vita-port skill's `check_env.sh` prints
   the same list.
2. Confirm the console deploy path: VitaCompanion FTP (1337) + command (1338), console
   awake and on the same network segment; interface and source IP may need to be set.
3. Confirm `libshacccg.suprx` is on the console (`ur0:data/external/libshacccg.suprx`, then
   `ur0:data/libshacccg.suprx`) — the user's own copy, never bundled. If it is absent, plan
   for offline `psp2cgc` GXP files instead.
4. Ask/record: console model and firmware, clocks reported by `scePower*`, whether a
   physical Vita is available (emulators do not prove speed or capacity).
5. Decide the route: native SceGxm (no GL) vs vitaGL/SDL2. Native SceGxm means owning the
   shader set and the pipeline; use it when you want a small dependency-free renderer.

## The golden rule: the emulator answers yes/no, the device gives the numbers

Vita3K verifies structure (boots, draws in the right place, logs a line); it does not prove
memory limits, permissions, shader-compiler behaviour or speed. Every performance claim
needs a physical-Vita measurement with device, firmware, clocks and build id recorded.
Take pixel evidence from the framebuffer/readback, not from a filename.

## Workflow for a native SceGxm project

1. **Build skeleton first:** CMake presets (`host` for portable tests, `vita` with
   `$VITASDK/share/vita.toolchain.cmake`), a static library, an example, placeholder
   LiveArea assets, `vita_create_self` + `vita_create_vpk`. A clear-colour VPK that installs
   proves the toolchain, title id and stubs before any real code.
2. **Title id and packaging:** 9 characters `XXXXYYYYY` (4 uppercase letters + 5 digits);
   version `NN.NN`; indexed PNG LiveArea assets; check with `check_vpk.py`.
3. **GXM bring-up:** `sceGxmInitialize` (display callback, `displayQueueMaxPendingCount=2`,
   16 MiB parameter buffer), 3 CDRAM display buffers + sync objects, render target, context
   with rings (VDM 128 KiB / vertex 2 MiB / fragment 512 KiB default, fragment-USSE 16 KiB),
   shader patcher (64 KiB buffer + 64 KiB vertex/fragment USSE).
4. **Always bind a depth/stencil surface:** `[measured: Vita 0x10000 fw 3.70, 2026-12-25]`
   `sceGxmBeginScene(..., depthStencil = NULL)` + `sceGxmDraw` returns `0x805B001F` and draws
   nothing. Use S8D24 tiled (960x544, uncached MAIN, background depth 1.0) with depth write
   disabled / depth func ALWAYS / stencil ALWAYS for 2D clear.
5. **Shaders:** fixed built-in Cg family plus optional user 2D Cg shaders (raylib
   `LoadShader*`/`BeginShaderMode`/`SetShaderValue*` subset, v2d 2.2+); compile with
   `SceShaccCg` at runtime or embed `psp2cgc` GXP offline. Runtime sequence: load `libshacccg.suprx` with
   `sceKernelLoadStartModule`, `sceShaccCgSetDefaultAllocator(malloc, free)`, then
   `sceShaccCgCompileProgram`. `[measured: fw 3.70]` `sceShaccCgInitializeCompileOptions`
   returns `0x3` — informational, do not abort. Cache GXP under `ux0:data/<app>/shaders/` by
   source hash, validate with `sceGxmProgramCheck` + program type + size; later runs need no
   compiler module. Do not load PIB for this (it also loads Piglet/GL).
6. **Frame loop:** no `sceGxmFinish` in the loop. Use the 8 u32 slots from
   `sceGxmGetNotificationRegion()`; frame ids start at 1; `sceGxmEndScene(ctx, NULL,
   &(SceGxmNotification){ &slots[id % 8], id })`; at the start of frame `f > 3` wait for
   `f-3` with `sceGxmNotificationWait`, then advance `completed` in order. Deferred frees
   sit in a static queue keyed by frame tag and retire when `completed >= tag`. Display
   queue entry with old/new sync objects; display callback calls `sceDisplaySetFrameBuf(...,
   NEXTFRAME)` then `sceDisplayWaitVblankStartMulti(n)` for 60/30 Hz pacing.
7. **Shutdown:** end scene, `sceGxmDisplayQueueFinish`, `sceGxmFinish`, drain deferred
   frees, release programs, unregister, destroy patcher, destroy render target/context,
   unmap/free all blocks, destroy sync objects, `sceGxmTerminate`.
8. **Deploy and evidence:** `deploy.sh` (stage/promote first time, `eboot.bin` fast loop),
   app log at `ux0:data/<title>/log.txt`, compare `psp2core-*` count before/after (older dumps
   exist), verify pixels after `sceGxmFinish` + `sceKernelSyncVMDomain`. Static checks:
   `check_no_gl.sh`, `check_vpk.py`.

## Recording, batching and 2D pipeline

- Fixed 12-byte vertex: S16×2 position (1/16 px, unnormalised), F16×2 uv, U8N×4
  premultiplied colour; stride 12; quad order TL,TR,BL,BR and index pattern
  `(4i,4i+1,4i+2, 4i+1,4i+3,4i+2)` (shared TR–BL diagonal). `[measured: Vita 0x10000 fw
  3.70, 2026-12-25]` `(4i,4i+1,4i+2, 4i+2,4i+3,4i)` is a bowtie that leaves the
  right-middle wedge of every quad uncovered — four fixed probes happened to hit covered
  pixels and hid it. GXM's 16-bit index source is capped at 64,000 vertices; a 16,000-quad
  run (96,000 indices) hung the test unit in S11, so cap runs at **8,192 quads** (32,768
  vertices, 49,152 indices); the static IB is 98,304 B.
- Per-frame rings in uncached MAIN: 3 segments × (1 MiB vertex + 64 KiB command), segment
  `(frame-1) % 3`; a full run is 8,192 × 48 B = 393,216 B.
- Record during the frame (`v2d_draw_quad`, clear), submit once in `EndDrawing` before
  `sceGxmEndScene` — GXM draw calls belong in the submit phase, not in draw calls.
- `quad_v` vertex shader takes pixel positions (divide by 16), applies
  `uScreen = (2/w, -2/h, -1, 1)` from the vertex default uniform (written per run) and
  passes vertex colour; `solid_f` returns it; blend NORMAL = ADD/ADD, ONE,
  ONE_MINUS_SRC_ALPHA (premultiplied), NONE passes `blendInfo = NULL`.
- `[measured: Vita 0x10000 fw 3.70, 2026-12-25]` the layout, `uScreen`, quad/solid
  programs and submit order draw correctly (red 200×150 quad at screen centre; 60 fps;
  2 draws / 7 vertices / 2 commands per frame).
- **Scene state for 2D:** set explicitly at scene start (never rely on GXM defaults):
  viewport enabled, cull NONE, `TWO_SIDED_ENABLED`, front **and** back depth write off,
  depth func ALWAYS, front and back stencil `ALWAYS/KEEP` (compare 0xFF, write 0xFF),
  stencil ref 0. Every later depth/stencil change updates both faces identically. A
  depth/stencil surface (S8D24 tiled) must be bound to `sceGxmBeginScene`.
- **Pixel-exact scissor without a scissor rect** (`[measured: Vita fw 3.70]`,
  `sceGxmSetRegionClip` only clips 32×32 tiles): use the stencil buffer. Record two
  helper quads (full screen + clipped rect) as transparent `(0,0,0,0)` vertices on the
  normal premultiplied solid program: ref 0 + `ALWAYS,KEEP,KEEP,REPLACE` draw full
  screen; ref 1 + same draw the rect; then `EQUAL,KEEP,KEEP,KEEP` compare 0xFF write
  0x00 for scissored draws; restore `ALWAYS,KEEP,KEEP,KEEP` when off. Do **not** use a
  `colorMask = NONE` fragment variant for helpers: it painted opaque black on hardware.
  Helper quads belong in the same per-frame vertex ring as other geometry.
- **Textures on SceGxm** (`[measured: Vita fw 3.70, 2026-12-25]`):
  - Decode with `stb_image` to straight RGBA8, premultiply, generate a box-filter mip
    chain (levels = `floor(log2(min(w,h)))+1`), then lay out per GXM rules.
  - **POT**: swizzled Morton layout, x in odd bits and y in even bits; non-square POT is
    a row/column of `min(w,h)²` Morton squares; 32 bpp 4×4 tile order
    `(0,0),(0,1),(1,0),(1,1),(0,2),(0,3),(1,2),(1,3),(2,0),(2,1),(3,0),(3,1),(2,2),
    (2,3),(3,2),(3,3)`; levels packed tightly, no padding. `sceGxmTextureInitSwizzled`
    rejects NPOT.
  - **NPOT (linear)**: row stride `align(level_width, 8)` pixels; with mipmaps the
    *level offsets* use `next_pot(w) × next_pot(h)` layout dimensions halving per level
    (40×24 × 5 mips = 10,944 B), while each level's content uses its actual width
    aligned to 8. Do not pack NPOT mips naively — sampling reads garbage/transparent.
  - Format `SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ABGR` matches memory bytes R,G,B,A; texture
    V=0 is the top row (no flip needed). Call `sceGxmTextureValidate` after setting
    filters.
  - Sampler: `sceGxmTextureSetMinFilter`/`SetMagFilter` (`POINT`/`LINEAR`) plus
    `sceGxmTextureSetMipFilter(ENABLED)` for trilinear (not the combined `MIPMAP_*` min
    filter values). The descriptor is copied at `sceGxmSetFragmentTexture`, so editing
    filter/wrap requires bumping a version/epoch and re-binding.
  - Textured fragment program: `uniform sampler2D uTex : TEXUNIT0;` and
    `(half4)tex2D(uTex, vUV) * vColor` (premultiplied texture × tint); the sampler
    parameter's resource index must be 0 for `sceGxmSetFragmentTexture(ctx, 0, …)`.
  - Small textures: do not allocate one `sceKernelAllocMemBlock` each (CDRAM granularity
    256 KiB) — use a CDRAM pool (sub-alloc, 16-byte alignment) with a MAIN fallback and
    fence-deferred returns. `Texture2D.id` = generation handle
    `(generation<<16)|(slot+1)`; stale handles are rejected.
  - Mip testing: a self-similar pattern (quadrants) cannot distinguish mip levels; use a
    white 2×2 dot on black and sample minified at a fractional dest (level 0 = 255,
    averaged mips ≈ 50).
- **Render targets and multi-scene frames** (`[measured: Vita fw 3.70, 2026-12-25]`):
  - GXM render targets accept sizes 1..4096 and `scenesPerFrame` 1..8. For a 960×544
    display target, driver memory measured 1:180K, 2:284K, 4:504K, 8:944K — using 8
    allows up to 7 RT switches per frame.
  - Offscreen RT: LINEAR `A8B8G8R8` color surface with `strideInPixels = align(w, 8)`
    (even, ≥ w), internal tiled S8D24 depth/stencil (stride/height aligned 32, background
    depth 1.0/stencil 0), and a linear `U8U8U8U8_ABGR` texture descriptor over the color
    buffer (1 mip, LINEAR, CLAMP). Odd sizes work (101×63 → color stride 104, depth
    stride 128; bytes 26,208 / 32,768).
  - Render → sample in the same frame works after `sceGxmEndScene` with a NULL fragment
    sync object and no `SCE_GXM_SCENE_*` flags; the image is upright (no V flip) and RT
    pixels are premultiplied, so drawing the RT over a background with ALPHA blending
    composites transparent areas correctly.
  - Switch scenes at `BeginTextureMode`/`EndTextureMode`: flush and submit the current
    scene's command slice, end the scene, begin the new one, reset gfx/batch run state
    while keeping the per-frame vertex/command rings (never reset rings mid-frame).
    `sceGxmBeginScene` has 8 args: `(ctx, flags, rt, validRegion, vertexSync,
    fragmentSync, color, depth)`. Display target uses `scenesPerFrame = 8`, RT target 2;
    camera/scissor reset on switch, active blend preserved; close an open RT mode in
    `EndDrawing`. Stats `frames` should count frames, not per-scene submits.
  - RT textures are registered in the texture registry as non-owned (`UnloadTexture`
    rejected); `UnloadRenderTexture` defers `sceGxmDestroyRenderTarget` + pool frees to
    the frame fence and shutdown logs `render targets: live=0`.
- **Blend modes** (`[measured: Vita fw 3.70, 2026-12-25]`): raylib's GL factors map to
  premultiplied GXM state as ALPHA/ALPHA_PREMULTIPLY `ONE, ONE_MINUS_SRC_ALPHA`;
  ADDITIVE `ONE, ONE`; MULTIPLIED `DST_COLOR, ONE_MINUS_SRC_ALPHA` (alpha `DST_ALPHA,
  ONE_MINUS_SRC_ALPHA`); ADD_COLORS `ONE, ONE`; SUBTRACT_COLORS `ONE, ONE` with
  `SUBTRACT` for colour (`src − dst`) but `ADD` for alpha — otherwise alpha becomes 0
  and breaks RT compositing. 6 blend variants × solid/rgba + clear = 13 fragment
  programs; use a 128 KiB shader patcher buffer. Active blend in `v2d_draw.c`; mode
  change closes the batch run; `EndBlendMode`/`BeginDrawing` reset ALPHA; CUSTOM falls
  back to ALPHA with one log.
- **Linker headroom** (`[measured: VitaSDK series 2026.08]`): `vita-elf-create` fails
  with "Cannot allocate N bytes for SCE data at end of segment 0; segment 1 overlaps"
  when text+rodata nears the 64 KiB page before `.data` (0x81010000). Add
  `-Wl,--defsym=__sce_headroom=0x1000` to link options; `armvita.x` then moves `.data`
  to the next 64 KiB page (0x81020000) and text can reach ~128 KiB.
- **2D shapes/camera:** shapes rasterize to quads/triangles on the batcher (a triangle is
  a 4-vertex quad with vertex 3 duplicated; the second triangle is degenerate). Camera2D
  transforms vertices on the CPU at record time:
  `screen = offset + rotate((world - target) * zoom, rotation)` (degrees, zoom≤0→1);
  inverse for `GetScreenToWorld2D`. All shapes with the same state merge into one run
  (a full shapes demo: 839 vertices/frame, 60 fps; camera demo: 327 vertices/frame).
- **Debugging pixels:** four fixed probes can miss a wedge/shape bug; when a pixel
  expectation fails, dump a coarse row/column of the front buffer after
  `sceGxmFinish` + `sceKernelSyncVMDomain` (A8B8G8R8 words) before changing code.

## Testing the GXM layer on the host

- Keep program/state/submit free of Vita-only headers; compile the real files with
  `tests/gxm_mock/include` first and a mock `sceGxm*` implementation (`V2D_GXM_MOCK=1`).
- A shadow `psp2/gxm.h` avoids needing the real SDK on the host; synthesize shader
  parameters by name, validate attribute formats/offsets vs stride, blend presence,
  uniform reserve/set, stream/index pointers inside registered buffers, draw counts and
  duplicate-state suppression.

## Memory and threads

- Budgets: MAIN 256 MiB default (365 with `ATTRIBUTE2=12`); CDRAM ~110 MiB; `_newlib_heap_size_user`
  sizes the newlib heap block at startup; main stack `sceUserMainThreadStackSize`. Weak
  defaults in the library plus strong overrides in an executable both link and run
  `[measured: fw 3.70, 2026-12-25]`.
- Placement: display buffers/textures in CDRAM; CPU-written rings/depth in uncached MAIN;
  CPU-only tables in cached heap.
- Cores: 3 usable (`USER_0..2`); pin threads deliberately and report the mask; do not assume
  a 4th core (CapUnlocker is a plugin).
- Audio: `sceAudioOut`, 48 kHz stereo S16, grain multiple of 64; blocking write paces the
  mixer; mixer thread should allocate/lock nothing.

## Logging, files and lifecycle

- `TraceLog`/`SetTraceLogLevel`/`SetTraceLogCallback` follow raylib (levels `LOG_ALL..LOG_NONE`,
  default `LOG_INFO`; callback gets `(level, format, va_list)`); keep the level filter in
  portable code. Default sink: file under `ux0:data/<title>/` + `sceClibPrintf`.
- File helpers use `sceIoGetstat` with `SCE_S_ISREG`/`SCE_S_ISDIR` (not POSIX mode bits);
  paths go verbatim to `sceIo*`; relative paths resolve in cwd `app0:`; write only under
  `ux0:data/<title>/`.
- There is no Vita exit callback in VitaSDK (`sceKernelRegisterExitCallback` is PSP-only).
  Drive `WindowShouldClose` from your own request flag/exit key; `CloseWindow` cleans up,
  closes logs, then calls `sceKernelExitProcess(0)`. The default exit key maps to START
  — call `SetExitKey(KEY_NULL)` when START is a game button/pause. `sceIoRename` does not
  overwrite: remove the target first in atomic-write helpers. `[measured: fw 3.70]`

## API compatibility baseline

When a library mirrors another project's API (raylib here), pin the release you target
and re-check it instead of trusting an old design note. Latest raylib is 6.2 (2026-10-15).
Compare types programmatically (strip comments, parse enums/values, colour macros, struct
fields and signatures) and diff the upstream function bodies of what you implement; then
run one host assertion per behavioural delta. `[measured: v2d audit 2026-12-25]`

Deltas 5.5→6.2 worth knowing: `Draw*LinesEx` outlines accept negative `thick` (grow
outward) and fall back to filled shapes when the stroke covers the shape;
`DrawTriangleLinesEx` scales about the incenter (`1 - thick/inradius`); `ColorFromHSV`
truncates; `SetConfigFlags` ORs flags and warns after init; `GetFPS` is a 30-sample
rolling frame-time average (one sample per ~16.7 ms); Camera2D uses raw zoom;
`LoadFontData` stores only glyphs present in the font; `Vector2*` math moved to
`raymath.h`; `GetTextureWidth/Height` were removed. Keep removed/moved helpers in your
header as a superset if old code uses them. `[public: raylib 6.2 src, 2026-12-25]`

GXM single-channel texture formats use A,B,G,R suffix order: `A8 = U8_R000`,
`R8 = U8_000R`, `U8_R111` samples `(1,1,1,coverage)` (byte in alpha) — the format a glyph
atlas needs for `t.a`-based mask shaders. `[public: gxm.h; derived]`

## Text and fonts on GXM (from v2d Sprint 06)

- Single-channel GXM textures use A,B,G,R suffix order: `A8 = U8_R000`, `R8 = U8_000R`,
  `U8_R111` = rgb 1 with byte in `.a`. Both `U8_R000` and `U8_R111` sample coverage in
  `.a` on hardware (verified); a mask shader `half4(vColor.rgb*t.a, vColor.a*t.a)`
  works for premultiplied tints. `[measured: fw 3.70]`
- Linear POT A8 pages (row-major, 1 mip, POINT/CLAMP) need no 8bpp swizzle formula and
  sample upright 1:1; 1024×1024 = 1 MiB per page. `[measured: fw 3.70]`
- Rasterize glyphs at **load time** (stb_truetype into A8 pages), never on first draw:
  on-demand rasterization allocates and uploads inside the frame loop. Draw/measure
  must be pure table lookups; whitespace needs no atlas cell. `[derived]`
- An embedded default font costs one 1 MiB atlas page in every app from `InitWindow`;
  expect texture stats `created/freed` +1 and `peak` ≥ 1 MiB even for non-text
  examples. Unload fonts before shutdown texture reporting. `[measured: fw 3.70]`
- Compute text probe positions on the host from stb_truetype metrics (centre a U+2588
  block on the probe; use a big 'F' for orientation where a vertical flip changes the
  probe from 255 to 0), and predict premultiplied blend words (white alpha 128 over
  bg (20,20,30) → `0xFF8F8A8A`). `[measured: fw 3.70]`
- raylib 6.2 font semantics: found-only glyphs, `baseSize = fontSize`, glyph padding 4,
  advance `advanceX*scale + spacing` (spacing unscaled), line step
  `fontSize + textLineSpacing` (default 2), `DrawFPS` `"%2i FPS"` size 20 LIME/ORANGE/
  RED; `IsFontValid` stays true on a stale `Font` value after unload. `[public: raylib 6.2]`

## Input on PS Vita (from v2d Sprint 07)

- Measured facts (PCH-1000 fw 3.70): `sceCtrlGetControllerPortInfo` ports
  `1,0,0,0,0`; `sceCtrlSetSamplingMode(ANALOG_WIDE)` ret 0;
  `sceCtrlPeekBufferPositiveExt2(0,&d,1)` returns 1 and is the usable path; sticks rest
  at 128; touch sampling ret 0; front panel active area = display `0..1919×0..1087`,
  **rear active area Y is 108..889** — store panel info per panel. `[measured: fw 3.70]`
- Ext2 vs plain button bits: the SDK header says Ext2 reports Vita L/R on `L1/R1`
  (0x400/0x800) and `LTRIGGER/RTRIGGER` (0x100/0x200) as L2/R2 for paired controllers;
  plain `PeekBufferPositive` reports Vita L/R on `LTRIGGER/RTRIGGER`. Confirm with an
  `input_spike` press pass — VitaCompanion cannot inject input. `[public: ctrl.h; derived]`
- raylib 6.2 has **no `IsTouchDown`** (nor 5.5): touch presence is
  `GetTouchPointCount() > 0`; `GetTouchPosition(index>=8)` returns `(-1,-1)` + warning;
  `GetTouchPointId` returns -1 out of range. `[public: raylib 6.2]`
- Poll once per frame with a frame guard: in-frame `PollInputEvents` must recompute
  edges against the previous *frame* state (not resets), and take one snapshot at
  `InitWindow` so `IsGamepadAvailable(0)` works before the first `BeginDrawing`.
  `[measured: fw 3.70]`
- Host-test input by injecting a portable raw struct (`pad` bits + axes + touch
  reports) into the core; keep all query logic portable and platform polling thin.
  `[practice]`
- Stick normalisation `raw<128 ? (raw-128)/128 : (raw-128)/127` hits exact ±1; apply a
  per-axis deadzone (0.2) by zeroing, Y down positive, triggers -1 released.
  `[derived]`
- Map physical buttons to both `KEY_*` and `GAMEPAD_BUTTON_*` (CROSS = `KEY_SPACE` for
  raylib examples, START = `KEY_ESCAPE` default exit key, `SetExitKey(KEY_NULL)`
  disables); `WindowShouldClose` = close flag or exit key press. `[practice]`

## Audio on PS Vita (from v2d Sprint 08)

- Measured (PCH-1000 fw 3.70): `sceAudioOutOpenPort(MAIN, 512|1024, 48000, STEREO)`
  returns the port (7); `GetConfig` reads len/freq 48000/mode 1; `GetAdopt(MAIN)` = 1;
  the first `sceAudioOutOutput` returns immediately (0.15 ms), later calls block
  ~10.4 ms (512) / ~20.3 ms (1024) per buffer; `GetRestSample` 256/768 before a
  `NULL` drain, 0 after; a thread pinned to `SCE_KERNEL_CPU_MASK_USER_1` reads back
  `0x20000`. `[measured: fw 3.70]`
- Mixer thread pattern: blocking `sceAudioOutOutput` paces the loop; render into one
  of **two** static 512-frame S16 stereo buffers (double-buffer; `sceAudioOutOutput`
  returns while the submitted grain is still playing — single-buffering corrupts the
  playing grain and sounds like high-frequency crackle with clean counters, LL-072),
  no logging/allocation/locks in the thread, publish counters via atomics and log from
  the main thread at close. `[measured: fw 3.70]`
- A `__attribute__((weak))` platform-ops reference does **not** extract the platform
  object from a static archive: the link succeeds and audio silently reports "no
  device". Use a strong reference and give host tests a stub. `[measured: fw 3.70]`
- Update the sound's volatile playing/paused flags synchronously in Play/Stop/Pause/
  Resume so `IsSoundPlaying` matches raylib immediately while the mixer applies the
  command asynchronously (~10 ms). `[measured: fw 3.70]`
- Store WAV PCM native S16 mono/stereo at source rate; resample linearly
  (`rate*pitch/48000`), upmix mono→stereo, equal-power pan, 32-frame attack/release
  ramps, round+saturate S16. raylib instead converts to device f32 stereo at load.
  `[public: raudio.c; derived]`
- dr_wav `drwav_init_memory` clamps truncated data chunks to the available frames
  (no error) — pre-check the RIFF `data` size to reject truncated WAVs; u8→s16 is
  `(v-128)*256`. `[measured: host test]`
- Golden mixer tests: compare frames after the 32-frame attack ramp, test pitch/rate
  interpolation with hand-computed positions, and wrap `malloc/calloc/realloc/free`
  with `-Wl,--wrap=` to prove the render path never allocates. `[practice]`
- Audio audibility cannot be automated: verify port/config/cadence/stats by log and
  leave tone/pan/pitch perception as a recorded manual listen checklist. `[practice]`
- Crackle with clean audio counters is usually scheduling: log output cadence gaps
  (>12 ms late submissions, max gap) and pin the main thread to USER_0 — main runs at
  priority 0xA0 on all cores, same as audio threads, and preempts them on USER_1/2
  (34 late gaps / 128 ms max in 30 s before pinning; 0 late after). `[measured]`
- MAIN audio port is 48000 Hz only (44100 → `0x80260008`); linear 44.1→48 kHz resampling
  measured 47.7 dB SNR and was audible as roughness — resample 44.1 kHz assets offline
  with soxr to 48 kHz (step 1.0) for clean playback. `[measured: fw 3.70]`
- `LoadSoundAlias` should share PCM (own slot/voice, refcounted group), not copy it;
  check the game's load-all counts against slot caps and the audio-block budget
  (aliases add no PCM; music rings + sound PCM must fit the 4 MiB block). `[measured]`
- Report a `clipped` sample counter in audio stats; mix diagnostics (clipped/xruns/
  underruns/mix_us/mem) caught that distortion was resampling, not clipping. `[measured]`

## Pitfalls (seeded from v2d)

- Aligned buffer helper must reserve room for its bookkeeping word — writing at `p[-1]` of a
  naturally aligned `malloc` corrupts the heap when freed. `[measured: fw 3.70]`
- `scePowerGetGpuClockFrequency` can read 0 on a retail unit — log raw clocks, don't compute
  budgets from 0. `[measured: model 0x10000 fw 3.70]`
- Check `libshacccg.suprx` presence and log its load failure code; list both search paths.
- Verify exit: a clean log ends with a shutdown-complete line and no new core dump.
- Frame fence: wait only for `f-3`, never `f` (serializes CPU/GPU); drain deferred frees
  after `sceGxmFinish` in shutdown.
- Weak heap defaults in a static library work, but test the strong-override executable too.
- Vertex index limit: 16-bit indices must be < 64,000 AND keep per-draw index count safe — 8,192 quads/run (49,152 indices) was stable on hardware; a 16,000-quad run (96,000 indices) hung.
- Shutdown must poll frame fences, drain deferred frees after `sceGxmFinish`, and log the
  stats line; verify it in the log, not just in unit tests.
- Quad IB: wrong diagonal = bowtie with a missing wedge; fixed probes may not catch it.
- Linear NPOT mip offsets use POT-rounded layout dims and 8-pixel row strides; naive
  packed NPOT mips sample transparent/garbage data.
- `sceGxmSetFragmentTexture` copies the descriptor; filter/wrap edits need a re-bind
  (epoch/version in the state cache).
- VPK examples with `assets/` need `deploy.sh install` once; the fast loop only uploads
  `eboot.bin`.
- Multi-scene frames share one per-frame ring segment; never reset the rings on a target
  switch. RT depth/stencil is always required (GXM scenes/scissor) even though raylib
  has no depth parameter.
- `SceGxmColorSurfaceInit` requires even stride ≥ width and 4-byte-aligned data; map
  stride to `align(w, 8)` to match linear texture sampling.
- SUBTRACT_COLORS must keep alpha additive (LL-031); subtracting alpha yields A=0.
- Host mock prototypes matter: a missing `SceGxm*` prototype in the shadow header makes
  implicit declarations corrupt float arguments (background depth).
- Add `--defsym=__sce_headroom=0x1000` before your Vita executables pass ~60 KiB of
  text, or `vita-elf-create` fails with segment overlap.
- `SceGxmBlendInfo.colorMask = NONE` did not prevent colour writes on hardware; use
  transparent premultiplied vertices for stencil/helper quads instead.
- Always set front and back depth/stencil state (two-sided enabled) so winding cannot
  select an unset back-face state.
- An old compatibility baseline in the design doc is a bug waiting to happen: check the
  upstream release list and audit behaviour, not just signatures (LL-034).
- A 1-second frame counter for `GetFPS` diverges from raylib's 30-sample rolling average;
  `DrawFPS` numbers differ between the two algorithms.
- `DrawTextureNPatch`/`DrawRectangleLinesEx` edge rules changed between raylib versions;
  re-read the current body before calling a port "compatible".
- A8 format names are easy to invert: `U8_000R` is R8 (red), `A8` is `U8_R000`; for a
  white-plus-coverage mask texture use `U8_R111` (LL-035).
- Font pages drawn with `DrawTexturePro(font.texture, …)` need the mask program (raylib's
  atlas is RGBA; A8 pages must route to the mask program or render wrong). `[measured]`
- Render targets are top-down: remove raylib/GL's negative-source-height V flip, or the
  whole frame renders upside down. `[measured: fw 3.70]`
- `GetFrameTime`/`GetFPS` must measure EndDrawing→EndDrawing wall time; Begin→End timing
  hides post-draw work and makes fixed-timestep games ~9% slow. `[measured]`
- A blocking screenshot costs ~1.6 s; per-frame `access`/mkdir polling costs ~1.4 ms —
  cache paths, poll sparsely, never screenshot inside perf/soak windows. `[measured]`
- Port code may carry a stale `STRETCH` flag on top of an already 480-px world: half the
  frame goes off-screen. Check framing with a 960×544 capture. `[measured]`
- Glyph atlas pages are owned textures: if you unload a font, free its pages through the
  fence-deferred texture path or `textures: live` will never reach 0.
- Input: `IsTouchDown` does not exist in raylib 6.2; use `GetTouchPointCount()`.
- Input: poll once at `InitWindow` and guard per-frame polls so `PollInputEvents()`
  cannot erase press/release edges; front and rear touch panels have different panel
  info (rear active area Y differs).
- Input: on fw 3.70 `PeekBufferPositiveExt2` returned centered stick axes (128) while
  `PeekBufferPositive2`/`PeekBufferPositive` carried the real `lx/ly/rx/ry`; read axes
  from Positive2 (fallback Positive), keep Ext2 for buttons; `SetSamplingMode` returns
  the previous mode, verify with `GetSamplingMode`. `[measured]`
- Audio: the first `sceAudioOutOutput` does not block; the second and later calls pace
  at one buffer (~10.4 ms for 512 frames at 48 kHz). Drain with `NULL` before release.
- Audio: weak platform-ops references in a static lib silently disable the device;
  make them strong and stub them in host tests.

- raylib-psp -> v2d shared source: file-scope PSP module macros stubbed as `((void)0)`
  fail C syntax; use declarations. Also set `V2D_TITLE_ID` before `add_subdirectory(v2d)`
  or logs/saves go to the default title ID. `[measured: fw 3.70, LL-130]`
- v2d Camera2D scales text glyphs too, so a 2x screen camera scales HUD/title text
  without changing draw calls; remember RT scene switches clear the camera. `[measured:
  fw 3.70, LL-131]`
- Synthetic press/release shorter than ~0.3 s can be missed by the frame poll; hold
  action buttons and check game-event logs. `[measured: fw 3.70, LL-133]`

## Reference files

- [references/hardware.md](references/hardware.md) — Vita CPU/memory/GPU/audio limits and
  measured planning costs
- [references/toolchain-and-deploy.md](references/toolchain-and-deploy.md) — VitaSDK,
  CMake/template embedding, VPK packaging, deploy/log/evidence loop
- [references/gxm-renderer.md](references/gxm-renderer.md) — native SceGxm display/frame
  loop, shader cache, batcher/rings, textures, render targets, readback
- [references/audio-and-input.md](references/audio-and-input.md) — sceAudioOut device,
  mixer and streaming decode threads, input/touch mapping
- [references/raylib-compat-and-testing.md](references/raylib-compat-and-testing.md) —
  API audit, semantics pins, host tests/mocks, measurement discipline
- [references/release-and-publish.md](references/release-and-publish.md) — versioning,
  release notes, release gate, tag and skill promotion
- [references/profiling-and-benchmarking.md](references/profiling-and-benchmarking.md) —
  measurement grades, metrics, PS Vita tool/plugin catalog (Vitacompanion, udcd_uvc, ViBeS,
  PSVbench, vitagprof, psp2-tooling, vita-agent-use, Vita3K) and reporting rules

## Final report checklist

State: the route (native GXM vs vitaGL/SDL2); what was built and with which VitaSDK
version; what was never run on a console; memory settings and their basis; what the user
must supply (`libshacccg.suprx`, any plugins with minimum version/firmware); thread/core
placement if threads were touched; measured numbers with device/firmware/clocks/build id.

## Music streaming on PS Vita (from v2d Sprint 09)

- Decoder stack with permissive licences: `stb_vorbis` v1.25 (OGG), `dr_mp3` v0.7.5
  (MP3), `qoa.h` (QOA, own S16 frame reader) and `dr_wav` (WAV), all memory-only
  (`*_NO_STDIO`); copy the compressed file into memory once (sequential read) and
  decode on a thread — never do small file reads during playback. `[practice]`
- dr_mp3 SIMD rounding differs between SSE (round-to-nearest) and NEON (add 0.5):
  define `DR_MP3_NO_SIMD` for cross-platform bit-identical PCM checksums (host tests
  can then assert exact FNV values; `-ffp-contract=off` does not fix it).
  `[measured: host vs fw 3.70]`
- Measured decode speed on PCH-1000 fw 3.70 at arm 333 MHz (1024-frame chunks, RTF):
  WAV 0.0004 (~7 µs), OGG 0.029 (~606 µs), MP3 scalar 0.045 (~944 µs), QOA 0.014
  (~288 µs); all <5% of realtime, decode thread on USER_2 alongside a USER_1 mixer
  thread leaves the main loop at 60 fps. `[measured: fw 3.70]`
- Stream ring: 64 KiB per stream (power-of-two frame capacity), 4 streams max from a
  4 MiB audio block; publish `write_pos`/`read_pos` as atomics and gate underrun
  counting with a `primed` flag after the first fill. `[practice]`
- Seek without locks: decode seeks, publishes `seek_pos`/`write_pos` + `epoch++` and
  waits for `epoch_ack`; mixer switches epoch at buffer start (resets read pos,
  resampler, `frames_played`) and acks. Store `frames_played = target` synchronously
  in `SeekMusicStream` so a time query right after seek is correct. `[practice]`
- Loop in the decoder (`seek(0)` at EOF, seamless ring), let the mixer wrap
  `frames_played % frameCount`; non-loop EOF stops the voice and resets time to 0.
  `[practice]`
- raylib 6.2 has **no `SetMusicLooping`**: `Music.looping` is a public field, default
  true, synced in `UpdateMusicStream`. `SeekMusicStream` clamps seconds; QOA seek is
  frame-granular (5120 samples). `[public: raylib 6.2]`
- Hoist per-buffer invariants out of the mixer sample loop: `cosf`/`sinf` pan gains,
  resample `step` (double division), and music atomics (`write_pos`, `eof`,
  `looping`, `frames_played`, `read_pos`) — one music voice dropped from ~1393 µs to
  ~1019 µs per 512-frame buffer (27%); keep gain multiply order `((cos*vol)*fade)*master`
  for bit-identical golden tests. `[measured: fw 3.70]`
- Thread affinity (fw 3.70): `sceKernelChangeThreadCpuAffinityMask` on a **dormant**
  thread is discarded by `sceKernelStartThread` (readback goes 0x40000 → 0x00000);
  pass the mask as `sceKernelCreateThread`'s 6th argument instead, then read back
  with `sceKernelGetThreadCpuAffinityMask` after start (USER_1 0x20000 / USER_2
  0x40000 persist, including the in-thread self read). Changing a *running* thread's
  mask works (returns the previous mask). `[measured: fw 3.70]`
- 300 s music + SFX soak: 18000 frames at 60 fps, log stats every 600 frames; expect
  0 xruns/underruns/decode errors, constant memory, clean close, and treat audibility
  / loop seamlessness / suspend-resume as a manual listen checklist. `[measured: fw 3.70]`

## Completing a raylib-compatible 2D surface on PS Vita (from v2d Sprint 10)

- Audit the upstream header with a script before writing functions; a hand-written list
  drifts (raylib 6.2 lacks `ColorReplace`/`ColorFromInt`, `DrawRectangleRoundedLines` has
  4 args, and ~20 helpers were missing from a hand-written list). Track implemented/shared/superset/
  absent counts and generate the API doc index from the headers; enforce it with a
  script (`tools/check_api_docs.py`). `[measured: v2d S10]`
- Image ops on a single-format renderer: implement `GetPixelColor`/`SetPixelColor`/
  `GetPixelDataSize` for the 7 8-bit uncompressed formats and route every op through
  them; keep uploads RGBA8; reject 16/32-bit/compressed `ImageFormat` with a warning;
  mip helpers are no-ops when uploads generate mips. `[derived]`
- Text helpers from raylib use static 1024-byte buffers (128 splits); the `*Alloc`
  variants allocate (raylib `RL_CALLOC` → implement zero-init `MemAlloc`) and are freed
  with `MemFree`; document static-buffer overwrite and call `free`/`MemFree` correctly.
  `[public: rtext.c 6.2]`
- Rotated text (`DrawTextPro`) needs no new shader: transform the glyph quad corners on
  the CPU and feed them to the existing mask-program quad path. `[derived]`
- Readback for screenshots: outside a frame, `sceGxmDisplayQueueFinish()` then
  `sceKernelSyncVMDomain` on the front display buffer, then copy rows from the
  stride-1024 CDRAM surface; `stb_image_write` PNG export; relative names go to the
  writable `ux0:data/<TITLE_ID>/`. Blocking ≤2 frames; reject inside-frame calls.
  `[measured: fw 3.70: 960x544 PNG pixels matched framebuffer probes]`
- A console-side FPS/plugin overlay is written into the app display buffer at a fixed
  top-left box on some consoles (it appeared in untouched `hello_clear` and in every
  readback). Probe pixels outside it when verifying screenshots. `[measured: fw 3.70]`
- Embedding a library with `add_subdirectory`: never use `${CMAKE_SOURCE_DIR}` inside
  the library (use a `V2D_SOURCE_DIR`/`PROJECT_SOURCE_DIR`-style variable); remember
  compile/link flags set in the library directory do not propagate to parent targets;
  tie the compile-time data-dir title ID to the VPK title ID so `ux0:data/<ID>` matches.
  `[measured: template fresh-copy build + 60 fps on fw 3.70]`
- Verbatim raylib examples: provide an `include/raymath.h` that just includes
  `raylib.h` to shadow the SDK's conflicting raymath types; resolve relative asset
  paths to `app0:` for reads (and to `ux0:data/<TITLE>/` for writes) so
  `resources/...` works from a VPK; skip examples that need `raygui`/`rlgl`/
  `GetShapesTexture`. Never redistribute raylib binary resources — map v2d fixtures or
  generated PNGs via `APP_FILES` and keep the example licence headers + source hashes.
  `[measured: 12 examples build; 3 run on fw 3.70 at 60/30 fps]`

## 2D record performance on PS Vita (from v2d Sprint 19)

- Write packed vertices directly into the uncached frame ring (48-byte quads, `used += 48`
  after a capacity check; three `uint32_t` `xy`/`uv`/premultiplied-colour stores through
  a `may_alias` pointer) and keep the generic path as a byte-equivalence reference. Cache
  Camera2D trig in the batch, hoist state/colour/UV conversion out of shape loops, fast-case
  all-zero and `(0,0)-(1,1)` UVs, and duplicate the 3rd triangle vertex for the 4th.
  `[measured: v2d S19; shapes 900 38.4→14.8 ms, 25.7→59.9 capped fps; bunnymark 5k 14.6→7.3 ms]`
- Cache sprite source UVs for consecutive identical source rects and use newlib
  `sincosf` for rotated sprites (declare it manually under `__vita__`; newlib exposes it
  only with `_GNU_SOURCE`). `[measured: bunnymark 10k draw 29.5→15.0 ms]`
- After a record-path win, check the next bottleneck with `draw_avg_us` + `cpu_avg_us` +
  `cpu_min_us` + wall/fps together: 10k bunnymark draws in 15.0 ms but runs 47.4 fps
  because submit/display-queue/GPU backpressure takes the rest. `[measured: fw 3.70]`
- Split CPU-bound bench routes by primitive; capture baselines after adding sub-routes so
  comparisons have identical route sets. Bench runner Ninja targets are
  the bench_suite example target's full relative path (`bench_suite/<name>.vpk`); don't edit a shell script while it runs. If apps stall
  mid-frame with no core dump, test a pre-change binary and `hello_clear` first; never
  reboot/destroy the console from scripts. `[measured: v2d S19]`

## Real-game 2D port validation and developer workflow (from v2d Sprint 20)

- SDL2 2D games port cleanly to the public raylib/v2d 2D surface: map renderer/shapes,
  timing to `GetTime`/`GetFrameTime` + `SetTargetFPS(60)`, input to keys/gamepad/stick,
  SDL audio callbacks to generated 48 kHz `Wave`+`LoadSoundFromWave`, logging to
  `TraceLog`; remove SDL and `vita_runtime_init`. Keep logical 2× coordinates and draw
  native rectangles at 960×544; replace bitmap fonts with `DrawTextEx(GetFontDefault())`
  and use `MeasureTextEx` for layout. `[measured: v2d S20 space-invaders]`
- Use an absolute path from `v2d_user_dir()` for runtime saves/loads: relative reads
  resolve to `app0:`. Set `SetExitKey(KEY_NULL)` when START is pause and quit via
  `v2d_request_close()` on SELECT. Log one `GAME` line per second in autoplay builds
  (fixed seed, compile-time duration, optional blocking screenshots disabled for soak),
  and verify normal input with VitaCompanion synthetic `press`/`release` (sticks use
  0..255, centre 128; short commands, `release all`). `[measured: fw 3.70]`
- Deploying a sibling game project: pass `BUILD_DIR=$PWD/build` to `scripts/deploy.sh`
  (it reads the title ID from that cache); run `install` after asset changes. Fresh
  template copies must build a valid VPK via the getting-started commands.
  `[measured: v2d S20]`

## Native 2D effects and API freeze (from v2d Sprint 21)

- Built-in 2D post-processing is one fragment program with uniform branches (kind,
  strength, time) and a `uTexSize` uniform, using the fragment default uniform buffer
  alongside the vertex `uScreen`; NONE/unknown returns the plain texture×vertex colour.
  Reserve the fragment default uniform buffer after binding the program, write both
  uniforms, then draw the static quad. `[measured: v2d S21, 38/38 hardware probes]`
- Cg keywords bite: `row` is reserved in SceShaccCg and produces a clean shader-compile
  init failure (`compilation produced no program data`). Rename locals and test new
  shader sources on hardware. `[measured: fw 3.70]`
- Texel-space effects need real texel centres: `cell = floor(px/block); q = cell*block +
  floor(block*0.5) + 0.5` for pixelate blocks (`block = 1 + floor(strength*15)`); a
  continuous block centre lands on a texel boundary and bilinear filtering mixes pixels.
  Prove strength-0 passthrough, an exact NONE-vs-plain-texture full-image hash, and
  per-effect pixel probes at 0.5/1.0 + a time-varying CRT probe. `[measured: v2d S21]`
- Hardware-probe hygiene: call `BeginTextureMode` inside `BeginDrawing`/`EndDrawing` (it
  is ignored outside a frame), and avoid the top-left display region where console FPS
  overlay plugins draw — probe the bottom-left corner and centred strips (CRT barrel
  warp moves edge boundaries). See the effect-shader recipe and LL-111..LL-114.
  `[measured: fw 3.70]`
- API freeze practice: define the public surface (the two installed headers), semver
  rules, static-library ABI note, deprecation window and out-of-scope list in a written
  stability doc; machine-check documented function count, raylib ledger and native
  extension count in the release gate (v2.0: 569 documented, 515/630 raylib, 30
  extensions, 32 host tests, 47 VPKs). `[measured: v2d S21]`

## Effect pass in real ports, fill cost and chained passes (from v2d Sprint 22)

- Wire an existing desktop CRT/scanline option to the fixed effect pass explicitly:
  OFF plain blit, SOFT `SCANLINES`, ARCADE `CRT` with strength/time mapped from the
  old intensity/glow options; keep source/dest rects so power/shake transforms still
  apply, remove the GLSL shader path, and verify OFF/SOFT/ARCADE against the same
  captured scene (settled animation, input/autoplay off) with the device options file
  backed up and restored. `[measured: Galaga Vita, PCH-1000 fw 3.70]`
- Budget fragment fill, not record time: full-screen 960×544 effect routes measured
  7–9 µs CPU record and 60 fps for single-tap effects, but CRT (3 taps + warp) ran
  24.28 ms/41.2 fps and a two-pass DESATURATE→RT2→CRT chain ran 30.97 ms/32.3 fps at
  333/222/111/111 clocks. Chained passes need per-pass probes and a screenshot; use an
  opt-in focused single-route mode when a console state stalls long multi-route loops
  mid-frame (~10–12 s) so measurements stay clean without changing the default VPKs.
  `[measured: v2d S22]`

## Real-port follow-ups (Galaga CRT and fire)

- 3-tap CRT at full 960×544 is fill-bound (24 ms, ~40 fps); for a 480×272 game canvas
  render the effect at 480×272 into a second RT and 2× point-upscale with a single-tap
  blit → 60 fps with the same warped layout. `[measured: Galaga Vita, LL-118]`
- Digital fire presses must fire immediately: never apply the hold-autofire interval
  to a fresh press edge (and never consume a rejected edge); enable fire when the ship
  becomes controllable, reset stale consumed edges, and keep R1/R2 hold on the
  pressure-based repeat interval. `[measured: Galaga Vita, LL-119]`

## Effects 2.1: transitions, grading and low-res CRT bench (from v2d Sprint 23)

- Two-sampler transitions: `uTex : TEXUNIT0`, `uTex2 : TEXUNIT1`, validate sampler
  resource indices 0/1, add a unit-1 texture state cache (`sceGxmSetFragmentTexture(ctx,
  1, ...)`) + mock support/counters, and use the command `reserved` byte for the
  transition kind to keep the 32-byte `V2dDrawCmd` (union holds texture, texture2,
  progress, time). Grade reuses a single tap with `{brightness, contrast, saturation}`.
  `transition_f` compiled 1868 B, `grade_f` 400 B first try. `[measured: v2d S23]`
- Transition math: FADE lerp; DISSOLVE deterministic source-texel hash with exact 0/1;
  WIPE directions with ±0.01 soft edge clamped at 0/1; grade contrast around 0.5,
  brightness multiply, luma saturation. Verify at 0/0.5/1 with flat proxy textures and
  known-colour probes; V21 focused hardware run passed 16/16 with 4 screenshots.
  `[measured: fw 3.70]`
- Low-res CRT target benchmark: 480×272 CRT pass + 2× point blit holds 60.2 fps
  (`wall` 16.61 ms, `draw` 366 µs incl. RT switch) vs full-screen CRT 24.28 ms/41.2
  fps; grade 60.3 fps; transitions 60.2 fps with two texture binds/frame. Default
  bench suite is 27 route windows; focused single-route mode accepts 11–22.
  `[measured: v2d S23]`

## Transitions and grading inside real ports (from v2d Sprint 24)

- Snapshot the previous scene render target only when the state/scene id changes; each
  transition frame composites previous→current with `v2d_transition_draw` at the
  game's logical resolution (480×272 Galaga, 960×544 Space Invaders) before the CRT
  or upscale blit, and feeds that texture to the existing output path. Disable any
  legacy full-black fade while the composite is active. `[measured: Galaga and Space
  Invaders ports, PCH-1000 fw 3.70]`
- Grade pause with `{brightness 0.95, contrast 1.0, saturation 0.35}` and hit flash
  with brightness `1.0 + 0.35*flash` decaying ~0.12–0.15 s, rendered into a spare RT
  before CRT/upscale. Verify by probing pixels against the shader formula (graded
  cyan `(110,195,195)`, yellow `(224,224,139)` on 480×272 scaled 2×) and a mid-FADE
  frame whose mean RGB is the average of the old and new frames. `[measured: S24]`
- Keep compile-time A/B switches for transitions/grading. A blocking screenshot
  readback only lowers the fps value printed in that one window; read steady
  `GAME`/`FRAME` lines and `GAME_EXIT` for 60 fps claims. `[measured: S24]`
- Verify the binary you captured: a build id generated at CMake configure time can
  stay the same across incremental rebuilds, so rebuild/redeploy the VPK and check
  pixel probes instead of trusting a matching log line. `[practice, LL-125]`


## Custom 2D Cg shaders on SceGxm (from v2d Sprint 25)

- Runtime user Cg compiles cleanly through `SceShaccCg`: minimal sources compiled to
  272–488 B GXP (tint, scalar/array/int, mat4, custom VS) and `sceGxmProgramCheck=0`.
  GXP parameters report uniform `resourceIndex` as the starting component in the
  default uniform buffer; `componentCount`/`arraySize` describe vec/matrix/array size
  (`float4x4` = comp4 arr4), samplers carry TEXUNIT resource 0/1, and custom vertex
  attributes use the fixed `aPos/aUV/aColor` names plus `uScreen`. Cache user stages by
  content hash (`user_f_<hash>.gxp`, `user_v_<hash>.gxp`, 64 KiB cap). `[measured:
  PCH-1000 fw 3.70, v2d S25]`
- `sceGxmSetUniformDataF` converts float inputs to the parameter's declared type:
  raw int bits arrive as ~0 at an `int` uniform. Store integer/uint uniforms as numeric
  floats (exact to 2^24) and verify with a pixel probe. `[measured: v2d S25, LL-127]`
- Keep the 32-byte command and a side uniform ring: `V2D_PROG_CUSTOM=7`, `reserved` =
  shader slot, union `{texture, texture2, uniform_offset, uniform_count}`; snapshot
  non-sampler uniforms per run into a 16 KiB per-frame ring and flush the active run
  before mutating a value/matrix/texture/location. Primary sampler is the draw texture
  (`uTex`/`texture0`, unit 0), secondary is set by `SetShaderValueTexture`
  (`uTex2`/`texture1`, unit 1); A8 text needs `.a` sampling. `[measured: v2d S25]`
- Single-tap custom shader costs ~9 µs draw CPU at 960×544 and holds 60.1–60.2 fps
  (600 draws/2,100 verts/300 tex_sw per window); invalid shader falls back to the
  default program. Keep probe apps to a few batched frames + `ExportImage` from captured
  images — ~18 blocking `LoadImageFromScreen` reads can hit the console stall. `[measured:
  PCH-1000 fw 3.70, v2d S25, LL-129]`

## Sharing one raylib-psp game source between PSP and PS Vita (from the jungle cave port)

- One checkout, two builds: leave the PSP `Makefile` untouched and add a `vita/` CMake
  project that compiles the same `main.c` against v2d. Guard every shared-file edit with
  `#if defined(CAVE_VITA)` (`#if defined(PLATFORM_PSP)` for PSP-only includes/blocks); the
  PSP preprocessed source must contain no Vita tokens and the PSP build must stay
  0-warning. `[measured: psp_2d_jungle_cave port, PCH-1000 fw 3.70]`
- Survey first: a host `gcc -fsyntax-only -Wall` of the game against v2d headers plus a
  PSP-symbol shim reported 0 errors/0 warnings for a 4712-line raylib-psp 2D game; the
  port needed only shims (`PSP_SetVsync` -> `v2d_set_vblank_interval`, no-op
  `PSP_SetTextureFormat`, text-cache table -> `DrawTextEx`, `rlpsp_light2d` and
  `psp_counters` reimplemented on v2d stats), no gameplay or draw-call edits.
  `[measured: fw 3.70]`
- Shim pitfalls: file-scope PSP module macros must expand to declarations
  (`extern int ...`), not `((void)0)` (invalid C at file scope); guard `<GL/gl.h>` in
  shared headers with `PLATFORM_PSP`; `V2D_TITLE_ID` compiles into v2d's
  `v2d_user_dir()`/log paths, so define it directory-scope **before**
  `add_subdirectory(v2d)`, and keep `CAVE_*`/`FRAMES`/`VSYNC` target-scoped.
  `[measured: fw 3.70, LL-130]`
- 480x272 logical -> 960x544 on v2d without a canvas RT: double both Camera2D
  projections — screen-space draws under `{offset=(0,0),target=(0,0),zoom=2}`, world
  camera `offset=(VW*S,VH*S)`, `zoom=ZOOM*2`. v2d's Camera2D transforms every quad
  (sprites, gradients, `DrawTexturePro`, text glyphs), so no draw coordinates change; a
  1-logical-px HUD border rendered 2 physical px, world art texels 3 px, steady 60 fps
  (`STATS avg_ms=16.656`). `[measured: fw 3.70, LL-131]`
- `BeginTextureMode`/`EndTextureMode` call `v2d_batch_new_scene()`, clearing the batch
  camera and batch blend; a lightmap shim must re-`BeginMode2D(screen_camera)` after
  `EndTextureMode` and set blends explicitly. `[measured: fw 3.70]`
- PSP `rlpsp_light2d` on a v2d RT: 240x136 RT, white-RGB alpha `(1-d)^2` falloff, opaque
  `ClearBackground(ambient)` + ADDITIVE `(ONE, ONE)` (v2d premultiplied textures make it
  alpha-weighted, equivalent to raylib `SRC_ALPHA, ONE`), then MULTIPLIED
  `(DST_COLOR, 1-SRC_ALPHA)` = `src*dst`; one RT switch per frame; pixel probes: lamp
  pool luminance 237 vs dark 19, title torch glow 97 vs dark 25. `[measured: fw 3.70,
  LL-132]`
- Input/save/lifecycle: `PollInputEvents()` immediately before the game's input read is
  the frame's single poll (`BeginDrawing` then skips its own; edges fresh,
  zero-latency); `v2d_set_input_deadzone(0)` when the game has its own deadzone;
  `SetExitKey(KEY_NULL)` when START is a game button (default exit key is START);
  compile out `SetTargetFPS(0)` (v2d treats 0 as uncapped) and keep
  `v2d_set_vblank_interval(1)`; saves use `v2d_user_dir()/...` (directory created at
  `InitWindow`). `[measured: fw 3.70, LL-133]`
- Tracker music: v2d decodes OGG/MP3/WAV/QOA only (no XM/MOD); render the module to OGG,
  embed it with `embed_blob.py` and keep the PSP XM branch under the guard. The
  compressed copy + 16 KiB decode scratch are newlib-heap malloc; the 64 KiB stream ring
  and sound PCM live in the 4 MiB audio block. `[measured: fw 3.70]`
- Synthetic input: hold action presses >=0.3-0.6 s and verify through logged game events
  (a 0.12 s press/release pair was missed once; a 0.6 s hold fired two shots and broke
  two pots). Circle on the title screen as a guarded quit path produced `close
  requested` -> `DONE` -> `shutdown: complete`. `[measured: fw 3.70]`

## Porting another platform's visual polish to the v2d Vita build (jungle cave sprint-004)

- Reuse the authored polish blocks behind widened guards (`#if defined(CAVE_PLAYOS) ||
  defined(CAVE_VITA)`) and keep the existing switches (`CAVE_HD_BACKDROP`,
  `CAVE_LIGHT_DOWNSCALE`, `CAVE_POST`); add own-platform branches only where a helper is
  other-platform-only. PSP preprocessed source had 0 `CAVE_VITA`/`vita_`/`v2d_` tokens.
  `[measured: PCH-1000 fw 3.70, LL-134]`
- **Post pass on v2d:** `BeginTextureMode` cannot nest — end the current RT before the
  lightmap RT and resume the scene RT after `EndTextureMode` (`vita_post_resume_scene()`);
  a v2d RT has one shared color buffer (`scenesPerFrame=2` is the GXM scene ring), so
  contents persist; 2 begins/frame of the scene RT, 3 `rt_switches`, 4 display scenes.
  While post is active the screen camera is 1:1 and the world camera is PSP-style
  (`offset=(240,136)`, `zoom=2.25`); final `v2d_grade_draw` blits 480x272 -> 960x544 at
  2x (source `{0,0,480,272}`, RTs are top-down). Measured 60.00 fps, RT/textures
  `live=0`, cdram 8.2 MB. `[measured: fw 3.70, LL-134]`
- **Fill-rate:** a vsync-locked `STATS avg_ms=16.65` hides real GPU load. Build
  `CAVE_VSYNC=0` + `CAVE_PROFILE=ON` and read the `PROF` spans (`submit_ms` = GPU work,
  `record_ms` = CPU); the old lit path was 11.34 ms uncapped (not "near 16"), nolights
  6.33 ms, and the desktop 3-ring 128x128 glow (1.15r third ring) pushed it to 18.76 ms
  (53 fps). Two rings (0.40r, 0.90r@0.28) with the 128 texture + same lightmap = 14.34 ms
  uncapped (69.8 fps), 16.66 ms vsynced. `[measured: fw 3.70, LL-135]`
- **Boot cost:** `boot_ms = (STAT_avg - STATS_avg) × frames`; instrument init phases with
  `GetTime()`. Three 512x272 NPOT backdrop textures cost 355 ms CPU bake + 337 ms upload
  (linear, padded 512x512, CPU mips: 1.4 MB / ~112 ms each vs 175 KB / ~39 ms for swizzled
  256x128); default boot 466 -> 1112 ms, HD-off 627 ms, lights init 75 ms. Keep the HD-off
  switch as fast-boot rollback. `[measured: fw 3.70, LL-136]`
- **Probes:** with a frame-indexed clock (`t = frame/60.0f`) and fixed seed, screenshots
  at the same frame are comparable across builds: backdrop edge-step grid (4-px vs 2-px
  texels), vignette corner means (title 60.4/30.9/33.9 -> 56.1/22.7/25.6), lamp halo at
  r=80 physical (57.0 -> 64.1 lum), HUD glyph luminance ratio 0.988. `[measured: fw 3.70,
  LL-137]`
