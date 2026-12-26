# raylib compatibility, testing and measurements

## API compatibility

- Pin a raylib release and audit with scripts: parse the upstream header (619 functions in
  6.2) vs your header; record shared / superset / absent counts and categorize absences
  (3D/shaders, desktop/mouse/window-manager, audio streams, font-data/text-in-image,
  image animations/filters). Generate `api.md` function tables from the header and enforce
  completeness with `check_api_docs.py` (every public function must be listed).
- **Forward ledger (6.5-dev):** keep a vendored reference header and a generated
  compatibility ledger categorized by area; add implemented rows with exact
  signatures, params named as upstream when trivial, and a check that fails when the ledger
  is stale (v2d: 630 baseline, 436 implemented / 194 absent after S15, Audio 67/67 = 100%,
  24 superset helpers, 4 param-name-only differences). Treat the PSP-only additions
  (`PSP_*`, `SetAudioPoolSize`) as absent/no-op rather than porting PSP APIs.
  `[measured: v2d S14/S15]`
- Wave/audio extras semantic traps: `WaveFormat` truncates 16-bit by 1 LSB, `GenImageText`
  copies raw bytes, `SetAudioPoolSize` is a no-op off PSP, `UpdateSound` stops playback
  then copies into shared PCM. Read the upstream source body, not only the signature,
  before writing golden tests. `[measured: v2d S14/S15]`
- Semantics come from the pinned source bodies, not signatures: e.g. raylib 6.2 has no
  `SetMusicLooping`, `ColorReplace`/`ColorFromInt` don't exist, `DrawRectangleRoundedLines`
  is 4-arg, collision point-rect includes left/top and excludes right/bottom, rect-rect
  touching edges do not collide, text non-Alloc helpers use static 1024-byte buffers
  (`TextSplit` 128) and `*Alloc` variants use zero-init `MemAlloc`/`MemFree`.
- Image ops: implement a normalized pixel table for the 7 8-bit uncompressed formats;
  uploads stay RGBA8; reject 16/32-bit `ImageFormat` targets with a warning; mips generated
  at texture upload (mip helpers no-op). PNG export through `stb_image_write` only.
- Text: `.ttf`/`.otf` only; A8 glyph pages; glyph queries/atlas rects limited to page 0;
  `GlyphInfo.image` zeroed; rotated text uses CPU-transformed quads on the mask program.
- Verbatim raylib examples: provide `include/raymath.h` that just includes `raylib.h`
  (shadows VitaSDK raymath's conflicting types); resolve relative read paths to `app0:`
  (and relative writes to `ux0:data/<TITLE>/`) so `resources/...` loads from the VPK; skip
  examples requiring `raygui`/`rlgl`/`GetShapesTexture`; substitute assets with generated
  PNGs/fixtures via VPK packing and record source sha256; never redistribute raylib binary
  resources.

## Host testing

- Keep the portable core free of platform headers. Host tests: batcher order/flush/cap,
  vertex/f16/subpixel conversion, shapes/camera/scissor, image ops/pixel formats, font
  metrics/UTF-8/string helpers, mixer golden PCM, decoders/fixtures checksums, input
  snapshot edges/mapping, stats/pointer handles, `--wrap=malloc/calloc/realloc/free` for
  zero-allocation frame-record/mixer/service paths. A clean-room GXM mock (`tests/gxm_mock`)
  compiles the real gfx files with a shadow `psp2/gxm.h` and checks call order/bindings.
- Keep `check_no_gl.sh` scanning the archive/ELF for GL/EGL/vitaGL symbols; `check_vpk.py`
  validating title ID (4 letters + 5 digits), SELF, LiveArea files and PNG types.

## Measurement discipline

- Only a physical console proves speed; an emulator (Vita3K) verifies structure only and
  cannot resolve 1–2 ms timing differences.
- Record device model, firmware, clocks (raw `scePowerGet*`), build id and config with every
  number. Clock changes are opt-in for benchmarks (e.g. 444/222/222/166 via
  `scePowerSet*`, return codes 0 and readback on test unit); the library should not silently
  change clocks. GPU clock may read 0 or vary on retail units.
- Public GXM has no performance-counter API: report CPU record time (`BeginDrawing` →
  draw calls → end of `DrawRecording` before `EndDrawing`), total CPU frame ms, wall frame
  ms/fps at capped pacing, counters (`v2d_stats` deltas: draws, vertices, texture/program
  switches, texture bytes, pools) and controlled count/fill comparisons; derive CPU vs
  GPU/fill bounds from those deltas. `psp2-tooling` GPU Razor metrics need user-supplied
  DevKit modules (optional).
- Sustained uncapped runs (`vblank_interval=0`) can stall on hardware; prefer capped 60 Hz
  windows + CPU record time for headroom (`record_ms < 16.67` means 60 fps headroom) and
  use uncapped only for short probes.
- 300 s soaks: looped music + SFX (expect 0 xruns/underruns/decode errors, flat memory) and
  mixed sprites/text/resource churn (expect stable texture/font/pool counters); log every
  10 s and verify clean shutdown, no core dump. Audibility and suspend/resume remain a
  manual checklist.

## Porting a real raylib 2D game (S12 Galaga port evidence)

- Survey first: list every raylib call the game makes against your header. The gaps
  are usually few and specific (Galaga: 69 calls, 61 already implemented, 4 shader
  calls + 2 sound-alias calls missing + platform layer).
- Font atlases drawn with `DrawTexturePro(font.texture, rec, …)`: raylib's atlas is
  RGBA, yours may be A8 mask pages. Either route A8/font-page handles to the mask
  program inside `DrawTexturePro` (tracked against live font page handles) or use
  `DrawTextCodepoint`. `[measured: v2d S12 host test + hardware captures]`
- Sound aliases: `LoadSoundAlias` needs its own slot/voice (own playing/volume/pitch/
  pan) sharing the source PCM; refcount the PCM in a small table and free it on the
  last unload. Check registries and block budgets against the game's load-all
  patterns (17 sounds × 5 instances = 85 slots; 6 music streams loaded at init).
- Frame time semantics matter: `GetFrameTime`/`GetFPS` must measure the wall interval
  between consecutive `EndDrawing` calls. Measuring `BeginDrawing`→`EndDrawing`
  excludes game update/file/audio work; a fixed-60-Hz accumulator then runs ~9% slow
  while the engine log claims 66 fps. `[measured: fw 3.70 Galaga, 15.2 ms measured vs
  16.6 ms wall → 13.4 s game time over 18.2 s wall; 16.68 ms after fix]`
- Render target orientation: native GXM RT textures are top-down; raylib/GL games
  draw them with a negative source height to flip, which makes them upside down on
  GXM. Use the positive-height source rect. `[measured: fw 3.70 capture]`
- Check legacy resolution/stretch flags in a ported codebase: a `STRETCH` flag that
  multiplies X by 480/224 on top of an already 480-px world pushes half the frame
  off-screen ("needs two screens"). `[measured: fw 3.70]`
- Native 960×544: keep the logical canvas (e.g. 480×272), compute integer
  `scale = min(screenW/canvasW, screenH/canvasH)`, derive destination/offset from it,
  point-filter all textures, snap shake offsets to whole physical pixels, and draw
  overlays in native coordinates. Verify captures are 960×544 and 2×2 blocks match
  (except native overlays).
- Per-frame file polling (`access` + mkdir) cost ~1.4 ms/frame; cache the path and
  poll every ~15 frames. A blocking screenshot (`LoadImageFromScreen` + `ExportImage`)
  costs ~1.6 s on hardware — keep it out of perf/soak windows.
- Custom lifecycle shims: call `SetExitKey(KEY_NULL)` after init when the platform
  default exit key is also a pause button (START=KEY_ESCAPE). `sceIoRename` does not
  overwrite an existing file: remove the target first in atomic-write helpers.


## File IO on device paths (S13)

- Newlib POSIX calls (`opendir`/`readdir`/`stat`/`access`/`open`/`read`/`fopen`) work on
  both `app0:/...` (promoted VPK files) and `ux0:data/<TITLE>/...` without an `sceIo*`
  shim; keep absolute device paths verbatim in the raylib-compat layer (relative reads
  resolve to `app0:`). Create app-managed subdirectories (`<saves>/mods`) with
  `sceIoMkdir` at startup. `[measured: fw 3.70]`
- Native 960×544 layout for ports designed at 1920×1080: halve coordinates and fonts
  (20/40, 2 px lines) and distribute the 4 extra rows vertically rather than rendering
  a 1920×1080 RT; verify with 960×544 captures of every view and check the bright-pixel
  bounding box stays inside the panel/screen. `[measured: v2d S13]`
- Capture-tour trick: switch UI state at frame N and call `TakeScreenshot` after the
  frame that was drawn with the new state; remember `frame_no` increments after
  `EndDrawing`, so testing `frame_no == N` there captures frame N−1 (previous view).
  `[practice]`


## 2D image/font/shapes gaps (S14)

- Keep per-glyph A8 bitmaps so `Font.glyphs[i].image` is GRAY_ALPHA `{255, coverage}` and
  `ImageTextEx`/`ImageDrawText*` work; `GenImageFontAtlas` returns GRAY_ALPHA with a 3×3 white
  corner (raylib quirk); `GenImageText` copies raw text bytes (not rendered text). `[measured: v2d S14]`
- XNA `LoadFontFromImage`: scan cells by key colour; v2d converts to an A8 alpha page (coloured
  glyph pixels flattened). `ExportFontAsCode` emits uncompressed GRAYSCALE FontAsCode v1.0 code
  (CompressData absent; not a DrawText round-trip). `[measured: v2d S14]`
- `GetShapesTexture` default is a 1×1 white RGBA8 texture + rec `{0,0,1,1}`; custom shape
  textures route shapes via the textured program (MASK if the handle is a font page) with rec
  mapped over each primitive bbox; default keeps the solid fast path. `[measured: v2d S14]`
- GXM cubemap (`LoadTextureCubemap`): square POT faces, 2 KiB-aligned face stride for faces
  ≥16 px (OpenSK reference), swizzled RGBA8 1 mip, `sceGxmTextureInitCube`; cube handles live in
  the texture pool, cannot be drawn via 2D `DrawTexture*` (needs shaders). `[measured: v2d S14]`
- Hardware example caveat: avoid probes in the console's top-left FPS plugin overlay
  `(5..88, 5..24)`. `[measured: fw 3.70]`

## Core / file / system gaps (S16)

- Virtual working directory: Vita has no `chdir`; keep cwd state in the portable path
  resolver. Default (never set) preserves read→`app0:` / write→`ux0:data/<TITLE>/`;
  `ChangeDirectory` validates `DirectoryExists`, normalizes trailing separators, and once
  set makes all relative file paths join cwd (device paths untouched). `GetApplicationDirectory`
  returns `"app0:/"`. `[measured: v2d S16]`
- Directory APIs: VitaSDK newlib `opendir`/`readdir`/`closedir` work on `app0:` and `ux0:`
  paths, so scan logic can be portable core code host-tested against temp dirs. Match
  raylib filters (`*.*`, `FILES*`, `DIRS*`, custom extensions; NULL filter lists files
  only but still recurses), two-pass count/fill with `MemAlloc`/`MemFree`, output prefix =
  caller `basePath`, caps 1024 path / depth 16. `[measured: host + fw 3.70]`
- Modtime: `sceIoGetstat` `SceIoStat.st_mtime` is an `SceDateTime`; convert with a
  civil-date→Unix helper (UTC); return 0 on failure. `[measured: fw 3.70]`
- Raw DEFLATE via vendored `sdefl`/`sinfl` (dual MIT/public domain): heap-allocate the
  ~1 MB `struct sdefl`; cap decompression at 64 MiB with a grow loop; raw DEFLATE has no
  checksum, so malformed input can return partial/0 bytes. `[measured: v2d S16]`
- Hash/Base64/DataAsCode quirks: MD5 returns little-endian state words, SHA1/SHA256
  return big-endian-value integers (compare words, not digest bytes); static arrays are
  overwritten per call; Base64 encode `outputSize` includes NUL, decode reports
  `3*(len/4) - padding`; `ExportDataAsCode` appends `_DATA_SIZE`/`_DATA` to the sanitized
  basename and rejects empty data. `[measured: v2d S16]`
- File callbacks: consult `Set*File*Callback` before built-in I/O when `fileName != NULL`;
  keep builtin loaders separate so binary callbacks never hijack text I/O; returned
  buffers must be MemAlloc/malloc-compatible for MemFree/Unload*. `[measured: fw 3.70]`
- Desktop-behaviour stubs: dropped files false/empty/no-op; `OpenURL` logs unsupported
  (reject `'`); `SwapScreenBuffer` no-op because `EndDrawing` flips. `[measured: fw 3.70]`

## Window / input / desktop gaps (S17)

- Split the 46 desktop-ish raylib functions into real support (input helpers, virtual
  touch mouse, in-process clipboard, gesture state machine) and documented no-op stubs
  (fixed-display window/event setters, cursor visuals, gamepad mapping table). Declare all
  with exact signatures and document limits in api/conventions so source compatibility is
  honest. `[measured: v2d S17]`
- Ledger after S17: 515/630 implemented, 115 absent (3D 106 + PSP 9), six 2D/audio/core/
  input areas at 100%; adding `MouseButton`, `MouseCursor`, `Gesture` brings absent types
  to 23. Host suite grows to 29 tests; hardware example covers all 46 functions with a
  single window no-op log; touch interaction and paired-controller vibration stay manual.
  `[measured: v2d S17]`
- Host tests for clipboard images need `ImageCopy` dependencies (`TraceLog`,
  `UnloadFileData` stubs when linking the image objects without the platform layer), and
  a weak vibration hook lets tests capture `SetGamepadVibration` calls/clamping/expiry
  without hardware. `[measured: v2d S17]`

## Fast-path equivalence tests and primitive-split benchmarks (S19)

- When replacing a generic vertex path with a fast one, keep the generic path callable
  and add a byte-equivalence test (compare raw ring bytes and command bytes, not just
  counts) over randomized inputs, Camera2D transforms, alpha 0/partial/255, UV
  extremes, max-quad run splitting and ring-full error behavior. Also keep
  `test_frame_alloc` (zero allocations in record) and `test_gxm_mock` green.
  `[measured: v2d S19 test_batch_fast]`
- Before optimizing a CPU-bound route, split it into deterministic per-primitive
  sub-routes that share the same geometry helpers and capture a 3-repeat Grade A
  baseline *after* adding the routes (so compare checks identical route sets). S19's
  shape route was 80% circles (`shapes_circle` 30.9 of 38.4 ms), which directed the
  work to triangle emission rather than guesswork. `[measured: fw 3.70, 333 MHz]`
- Keep draw/vertex counts identical across an optimization and check that text, blit,
  audio, input and load routes stay within run spread; audio errors must remain 0.
  A CPU record win may leave shipped fps below 60 when the remaining time is
  submit/GPU/display backpressure — check `cpu_avg_us`, `cpu_min_us` and wall ms
  before equating `draw_avg_us < 16.67 ms` with 60 fps. `[measured: bunnymark 10k]`
- Bench runner hygiene: Ninja VPK targets in an embedded tree are
  the bench_suite example target's full relative path (`bench_suite/<name>.vpk`); do not edit a shell script while a background run
  is executing (bash reads it incrementally and can exit on a garbled line). If runs
  stall mid-frame with no core dump, test a pre-change binary and a trivial example
  (`hello_clear`) before blaming new code; check for new `psp2core-*` files; never reboot
  or destroy the console via VitaCompanion. `[measured: v2d S19]`

## Real-world 2D game port validation: SDL2 → v2d (S20)

- SDL2→raylib mapping used for `space-invaders`: `SDL_RenderClear/FillRect` →
  `ClearBackground`/`DrawRectangle`; `SDL_RenderPresent` → `EndDrawing` (wrap in
  `BeginDrawing`); `SDL_GetTicks/SDL_Delay` → `GetTime`/`GetFrameTime` +
  `SetTargetFPS(60)`; `SDL_GetKeyboardState`/GameController → `IsKeyDown/IsKeyPressed`,
  `IsGamepadButtonDown`, `GetGamepadAxisMovement`; SDL audio callback → generated 48 kHz
  `Wave` + `LoadSoundFromWave`/`PlaySound`; `fopen` log → `TraceLog`. Remove all SDL
  includes/libs and `vita_runtime_init`. `[measured: v2d S20]`
- Native layout: a game authored for 480×272 at 2× can keep logical coordinates and
  draw through a `rect_px` helper multiplying by 2 into the fixed 960×544 framebuffer
  (no RT/letterbox); replace bitmap fonts with `DrawTextEx(GetFontDefault(), ...)` at
  native 20–64 px, use `MeasureTextEx` for centering/right alignment, run-length
  horizontal sprite pixels into rectangles, and draw translucent overlays for
  title/pause/game-over. Verified 960×544 screenshots and pixel bounding boxes.
  `[measured: fw 3.70]`
- Save/path rule found by the port: an absolute `v2d_user_dir()` path is required to
  read back a file written at runtime; a relative `LoadFileText("highscore.txt")`
  resolves to `app0:` and fails. Save on game over/exit only when improved; log
  `HIGHSCORE: loaded N` at boot and `event=highscore score=N saved=1` on write; verified
  0→70→loaded 70→510 across normal/autoplay launches. `[measured: v2d S20]`
- Set `SetExitKey(KEY_NULL)` when START is pause; SELECT (`KEY_TAB`) calls
  `v2d_request_close()`. Synthetic VitaCompanion input (`press`/`release`) verifies the
  normal input path: start/fire edges (held fire = one shot), left-stick movement,
  pause/resume, manual screenshot, SELECT quit and clean `shutdown: complete`.
  `[measured: v2d S20]`
- Deterministic autoplay mode: fixed seed, one-frame fire/start pulses, move toward
  nearest alive target, pause/resume injection, restart on game over, clean exit at a
  compile-time duration, and one machine-readable `GAME` line per second (state, wave,
  score, lives, alive, fps, frame_ms, audio xruns/underruns/clipped, cdram/main,
  tex_live, build). 60 s run (shots on): score 510, wave 1, lives 1, 0 audio errors,
  high score saved, clean shutdown. `[measured: v2d S20]`

## Native effects and the v2.0 API freeze (S21)

- Effect API/type additions are native extensions in the second public header, not
  raylib `Shader` compatibility: `V2dEffect` (NONE/SCANLINES/VIGNETTE/CRT/DESATURATE/
  PIXELATE/COUNT), `V2dEffectParams {strength, time}` and
  `v2d_effect_draw(texture, source, dest, effect, params)`. Validate handles with the
  same one-time-warning policy as sprites (invalid size/id, cubemap), clamp strength to
  `[0,1]` (NaN→0), default NULL params to `{1,0}`, warn once on unknown kinds and treat
  them as NONE. NONE = normal textured quad (`DrawTexturePro`), current blend, painter
  order, zero allocation/locks/logging on the valid path. `[measured: v2d S21]`
- Host tests to add for a new batch state: exact command/vertex equality against the
  existing path (NONE vs `DrawTexturePro`), fields/UVs/colour, NULL defaults, clamping
  and NaN, negative source/dest flips, blend changes, painter order and run splitting on
  effect/params/texture/blend, one-time warnings, tiny-ring/error paths, plus an effect
  draw inside the zero-allocation frame test. Extend the GXM shadow mock for the new
  fragment uniforms (`uEffect`, `uTexSize`) and expected program counts
  (`without_blend=5`, `with_blend=20`, `fp_count=25`). `[measured: 32 host tests]`
- Freeze the API with a written policy: public surface = both installed headers; semver
  (major = breaking, minor = additive, patch = fixes); static-library ABI note (no
  cross-toolchain binary promise); deprecation = document + one-time warning for at
  least one minor before removal; explicit out-of-scope list (3D/shaders/VR/automation,
  PSP platform calls, GL/GLSL shader compatibility, 3D shader/material APIs, GL backends, dynamic resolution. The S25 2D Cg shader subset is raylib-signature-compatible but uses Cg, not GLSL).
  Keep counts machine-checked (raylib ledger 515/630, 115 absent; v2d extensions 30;
  documented functions 569; default VPKs 47). `[measured: v2d S21]`

## Chained effect passes (S22)

- `v2d_effect_draw` is single-pass; chain passes with two render targets inside one
  frame: render the scene to `rt`, `BeginTextureMode(rt2)` and draw `rt` through
  DESATURATE, `EndTextureMode()`, then draw `rt2` through CRT to the screen. Probe one
  property per pass (red bar becomes grayscale from pass 1; bottom-left corner goes
  black/edge-warped from pass 2; centre gray unchanged) and save a chain screenshot.
  Hardware result (PCH-1000 fw 3.70): red `(39,39,39)` grayscale, corner `(0,0,0)`,
  centre `(128,128,128)`, 6/6 checks, `fx_chain.png` 960×544, clean shutdown. Run it on
  hardware; a frame-time-only benchmark route does not prove composition. An opt-in
  chain-only compile switch runs this check alone when a full multi-screenshot sweep
  exceeds the console's stall window. `[measured: v2d S22 raylib_effects chain]`

## Additive transition/grade tests and mock growth (S23)

- Host tests now 34 (`test_transition`, `test_grade`; `test_frame_alloc` covers both
  with 0 allocations). `test_gxm_mock` expects `vp_count=2`, `without_blend=7`,
  `with_blend=30`, `fp_count=37` (1 clear + 6 program kinds × 6 blends) and checks
  unit-1 texture binding caching, `uTransition {kind,progress,time,0}`, `uTexSize`,
  `uGrade {b,c,s,0}` and the effect/chain/transition/grade submit paths. Enlarge the
  mock fragment-program table (32→64) when adding programs or later programs fail
  `gxm_mock_fp_blend` lookups. `[measured: v2d S23, 34/34]`
- Focused `raylib_effects -DV2D_EFFECTS_V21_ONLY=ON` verifies transitions and grade in
  a short hardware run: **16/16 PASS** (FADE/DISSOLVE/WIPE probes, grade identity/
  saturation/brightness/contrast), 4 screenshots 960×544, clean shutdown, no core
  dumps. Keep focused modes for the console stall state; the default example compiles
  all sections. `[measured: S23]`

## Port-level transition/grade probes (S24)

- Prove a mid-transition frame numerically: at progress 0.5 a FADE composite's mean
  RGB should be the average of the old-only and new-only frames. Space Invaders:
  `(8.78,9.52,18.56)` vs average `(8.44,9.58,18.62)`. Prove pause desaturation by
  comparing bright-pixel relative chroma of `si_paused.png` (`0.160`) with
  `si_gameplay.png` (`0.441`, ≈0.35×) and by probing menu-colour pixels in Galaga
  (graded cyan `(110,195,195)`, yellow `(224,224,139)` match saturation 0.35 ×
  brightness 0.95). `[measured: S24]`
- A screenshot showing ungraded pure colours despite a `GRADE active` log means you
  are not looking at the rebuilt binary; CMake configure-time build ids can repeat
  across incremental builds. Rebuild the VPK, redeploy, and re-probe; a temporary
  one-shot log of present/target texture ids and sat/brightness confirms the branch.
  `[practice, LL-125]`
- Automatic state screenshots timed off `state_frames` stay settled; dedicated
  mid-transition shots at ~0.175 s of a 0.35 s transition land near 50% and must be
  triggered independently of the settled-state flags. Blocking readback dips only the
  fps printed in that window (`GAME t=24 … fps=13`) while steady lines and
  `GAME_EXIT` report 60.00 fps and zero audio errors. `[measured: S24]`


## Custom shader API tests and probes (S25)

- Host tests now 35 (`test_shader`: handles/limits, location lookup, uniform type/count
  swaps, run splitting, sampler rules, ring overflow, unload; extended
  `test_gxm_mock`: custom create/metadata/upload/unit-1/sampler flags/stale slot/deferred
  retire; `test_frame_alloc`: 0 allocator calls with custom texture/shape/text draws).
  Mock custom blobs use first-byte `F`/`V` markers so `FindParameterByName` can enforce
  fragment vs vertex roles; fixed mock counts stay 2/7/30/37. `[measured: v2d S25]`
- Hardware probes (`raylib_shaders`, 40/40): identity hash, vec4 tint `(255,128,64)`,
  scalar float/array/int, int `255→255` and `64→64`, matrix `(64,128,0)`, secondary
  sampler `(128,128,255)`, shape tint red, file-loaded hash, invalid fallback hash,
  mid-frame default→custom→default, custom VS offset old/new, A8 text hash. `[measured:
  PCH-1000 fw 3.70]`
- Batch probe frames: combine multiple shader tiles per captured frame and save PNGs
  with `ExportImage` on the already captured `Image`; ~18 blocking reads stalled after
  ~16 s, 8 batched frames completed in 10 s. `[measured: S25, LL-129]`

## PSP raylib sample -> v2d with one shared source tree (jungle cave port)

- Keep the PSP `Makefile` untouched; add `vita/` with a CMake project compiling the same
  `main.c` against v2d (`V2D_BUILD_EXAMPLES/TESTS OFF`, `V2D_TITLE_ID` directory-scope
  before `add_subdirectory(v2d)`, `CAVE_VITA=1` + game options target-scope, `v2d_add_vpk`).
  Guard every shared edit with `#if defined(CAVE_VITA)`/`#if defined(PLATFORM_PSP)`.
  `[measured: PCH-1000 fw 3.70]`
- Host API probe: `gcc -fsyntax-only -std=c11 -Wall -Wno-unused-function -I<v2d>/include
  -I<sample> -include <shim.h> main.c` -> 0 errors/0 warnings before touching the source.
  Shim list: vsync -> `v2d_set_vblank_interval`, no-op texture format + constants,
  text-cache create/replay -> `DrawTextEx` table, empty module macros as declarations,
  light2d API on an RT, counters from `v2d_stats`/`v2d_audio_stats`/`v2d_memory_stats`,
  save path from `v2d_user_dir()`. `[measured: fw 3.70]`
- PSP regression evidence: default + scripted builds 0 warnings; PSP-preprocessed source
  contains 0 Vita tokens (`CAVE_VITA`/`vita_`/`v2d_`); default PSP `EBOOT.PBP` hash
  unchanged across rebuilds. `[measured: psp_2d_jungle_cave]`
- Deterministic cross-device check: add a guarded fixed-seed definition (`CAVE_FIXED_SEED`)
  replacing the time/address boot seed, build scripted test variants on both platforms
  with the same seed and diff the per-frame gameplay/light log lines; time-derived stats
  differ. Optional `v2d_screenshot` hooks at pinned frames run after `EndDrawing()`,
  block for readback, save under `v2d_user_dir()` and must stay out of timing/soak builds.
  `[measured: fw 3.70]`
- Verification numbers on PCH-1000: 600-frame fixed-seed run `STATS avg_ms=16.656
  fps=60.04`, frame logs 16.61-16.76 ms, `COUNT` draws 14384 / verts 996384 / commands
  14384 / tex_switches 4800 / tex_bytes 2053444, `audio_xruns=0`, `shutdown: complete`,
  `render targets: live=0`, `textures: live=0`; screenshots 960x544 ~99% non-black.
  `[measured: fw 3.70, LL-130..LL-132]`
