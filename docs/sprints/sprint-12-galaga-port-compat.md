# Sprint 12 — Galaga port and raylib compatibility closeout

> Status: planned (2026-12-25) · Depends on: S11 (v1.0.0) · Deliverable: the local
> Galaga PSP port running on a physical Vita through v2d with the four compat gaps
> fixed, hardware evidence, v1.1 release

## Goal

Port the local CppGalaga v3 port in `/tmp/galaga-psp` (PlayOS + raylib backend, PSP
phase 14) to PS Vita on v2d, fixing the raylib-compatibility gaps the survey found on
the way. The port is a real-world compatibility test: every gap it forces is closed in
v2d (not papered over in game code) where that matches raylib 6.2 semantics, and the
port itself stays a thin platform layer.

## Baseline and verified survey (2026-12-25)

Read from `/tmp/galaga-psp` (sources, CMakeLists, Makefile, README); no code was
changed yet.

- **Game**: `src/entity` + `src/scene` + `src/infra` are plain C++14 (no PSP/GL APIs).
  Platform touch points: `src/infra/raylib_impl/{Game,Renderer,AudioPlayer}.cpp`,
  `src/infra/SaveStore.cpp` + `src/infra/raylib_impl/Game.cpp` (PlayOS calls),
  `include/infra/PortConfig.hpp` (asset root `""`), `include/infra/Util.hpp`
  (logical 480×272). `include/olcPixelGameEngine.h` / `olcPGEX_Sound.h` are unused
  leftovers (not included by any compiled file).
- **raylib surface**: 69 distinct raylib functions called; **61 already in v2d**.
  Working today: window/frame loop, `LoadRenderTexture(480,272)` canvas scaled 2×
  (`GetScreenWidth()` = 960 → `scale = 2`, `dstX=dstY=0`) with `SetTextureFilter(POINT)`,
  `DrawTexturePro` incl. rotation and the negative-height source flip, shapes +
  `DrawRectangleLinesEx` + `DrawCircleGradient` under `BLEND_ADDITIVE`, image
  load/format/`GenImageColor` atlas build (v2d `Image` is packed RGBA8), WAV
  `LoadSound` + streaming `LoadMusicStream`, `LoadFontEx` + `GetGlyphIndex` /
  `GetGlyphAtlasRec`, `GetScreenWidth/Height`, `GetFPS/GetFrameTime/GetTime`,
  `TextFormat`, `TraceLog`, `LoadImageFromScreen` + `ExportImage`, input
  (`IsKeyDown/Pressed`, `IsGamepadButtonDown/Pressed`, `GetGamepadAxisMovement`;
  trigger axis rests at `-1.0` in v2d, matching the game's `(rt+1)*0.5` pressure
  formula; Cross/Circle/Start/D-pad/left stick all mapped).
- **Gaps found (8 absent raylib functions + PlayOS + semantics)**:
  1. **Font glyphs drawn via `DrawTexturePro(font1.texture, rec, …)`**
     (`Renderer::drawText1`). v2d font pages are A8 and only `DrawText*` selects
     `V2D_PROG_MASK`; `DrawTexturePro` always uses `V2D_PROG_RGBA`. This is a
     correctness gap (raylib's font atlas is RGBA and drawable through
     `DrawTexturePro(font.texture, …)`).
  2. **`LoadSoundAlias` / `UnloadSoundAlias` absent**. Game loads 17 sounds and
     4 aliases each = **85 sound slots** vs `V2D_AUDIO_MAX_SOUNDS` 64. Decoded PCM is
     **2.94 MiB**; copying PCM 4× (≈12 MiB) would not fit the 4 MiB audio block, so
     aliases must share the base PCM.
  3. **Music stream cap 4** (`V2D_AUDIO_MAX_MUSIC 4`); game loads **6** `Music`
     streams at init (`game_over`, `hiscore` would return empty). 6 rings = 0.375 MiB
     of the 4 MiB block; sounds + 6 rings = **3.32 MiB** (fits, ~0.68 MiB headroom);
     8 streams = 3.44 MiB.
  4. **Shader API absent** (`LoadShaderFromMemory`, `IsShaderValid`,
     `GetShaderLocation`, `SetShaderValue`, `BeginShaderMode`, `EndShaderMode`,
     `Shader` type, `SHADER_UNIFORM_FLOAT`). CRT scanline effect is **enabled by
     default** (`crtStyle = 2`, arcade: curvature + fringing + glow + scanlines). The
     code already tolerates an invalid shader (`crtValid = false` → plain canvas blit).
  5. **`BeginTextureMode` ordering**: game calls it *before* `BeginDrawing`
     (`BeginTextureMode(canvas) … EndTextureMode(); BeginDrawing() … EndDrawing();`);
     v2d requires it inside the frame (documented deviation D-033; S11 `stress_soak`
     hit the same thing, LL-059).
  6. **PlayOS layer** (4 symbols + enum + log macro): `playos_lifecycle_poll/wait`,
     `playos_storage_get_saves_path`, `playos_storage_atomic_write`, `PLAYOS_LOG_I`
     in `Game.cpp` and `SaveStore.cpp`. No PlayOS header is on disk; the enum values
     are only compared symbolically in `Game.cpp`. `SaveStore` also uses
     `mkdir`/`fopen`/`access`/`unlink` on that directory.
  7. **Frame-cap trap**: the options menu's FRAME CAP = 120 calls `SetTargetFPS(0)`,
     which in v2d means 0 vblanks (uncapped) and has the LL-055 sustained stall risk.
  8. **Small port tweaks**: perf HUD rect/fonts are hardcoded for 480×272 (called in
     screen space, so 2× scale needed for readability on 960×544; `DrawText` uses the
     default 10 px font scaled); assets are loaded with relative paths
     (`GALAGA_ASSET_ROOT ""`) → `app0:res/...` works as-is if packed; payload
     ≈ 7.3 MB (28 PNG, `PressStart2P.ttf`, 23 WAVs under `res/audio/format44k/`);
     `Res/audio` also has unused lower-rate copies (not needed in the VPK).
- **Vita native resolution**: v2d's display is fixed at the PS Vita native
  **960×544** RGBA8 framebuffer (`V2D_SCREEN_WIDTH/HEIGHT`; `GetScreenWidth()/Height()`
  return 960/544; `InitWindow(1280,720,…)` logs "screen is fixed at 960×544" and uses
  it). The game's 480×272 logical canvas maps **exactly 2×** at point filtering
  (`scale = 960/480 = 2`, `dstW=960`, `dstH=544`, `dstX=dstY=0`) — full-screen native
  output with no letterboxing, every logical pixel = one 2×2 physical-pixel block.
  Overlays drawn in screen space (LOADING, perf HUD, power line) use
  `GetScreenWidth()/Height()` (960×544); readback/screenshots are 960×544. The sprint
  pins this native output and verifies it on hardware.
- **Memory budget check**: audio block 4 MiB (fixed `V2D_AUDIO_BLOCK_BYTES`):
  sounds PCM 2.94 MiB + 6 music rings 0.375 MiB = 3.32 MiB (fits, shared-PCM aliases
  add no PCM). Fonts: default page + `PressStart2P` at 8 px (1024² A8 = 1 MiB each).
  Textures: 512×256 atlas + 4 tall textures + 480×272 RT color/depth (CDRAM/MAIN
  pools). All within S11 headroom; record `v2d_memory_stats` on hardware.
- **Not verified by the survey**: 8 px `PressStart2P` glyph offsets/recs and 2×
  upscale look, premultiplied-alpha atlas look, additive glow, 4-alias audio
  polyphony/music continuity, 8-bit font-atlas texture sampling through
  `DrawTexturePro` path, frame rate on hardware.

## Pinned decisions (2026-12-25 review)

### S12-T0 — Draw A8 glyph-page textures through the mask program

- `DrawTexturePro` (and the family routed through `sprite_begin`) must detect a
  texture that is an A8 font page and select `V2D_PROG_MASK` with the tint colour;
  regular RGBA textures stay on `V2D_PROG_RGBA`. Needs the texture registry/format
  lookup to expose A8 kind (no new public API; internal query).
- Padding: `GetGlyphAtlasRec` returns the unpadded glyph rect; mask sampling is fine
  with point filtering (Galaga uses `TEXTURE_FILTER_POINT`). Keep `DrawTextEx`'s
  padded path unchanged.
- Host test: register a fake A8 font page, call `DrawTexturePro` with a glyph rec and
  tint, assert the recorded state is `V2D_PROG_MASK`, texture handle and tint colour,
  and that an RGBA texture still records `V2D_PROG_RGBA`.
- Fallback if the routing proves awkward: port-side `drawText1` uses
  `DrawTextCodepoint(font1, ch, …)` (mask path already exists). Pin route A (library
  fix) first; record the fallback only if needed.
- Update `docs/api.md` text note ("font textures are A8; `DrawTexturePro` on
  `Font.texture` works via the mask program").

### S12-T1 — Sound aliases (shared PCM) and 128 sound slots

- Implement `LoadSoundAlias(Sound source)` / `UnloadSoundAlias(Sound alias)` in
  raylib 6.2 semantics: an alias is an independent sound instance (own slot, own
  playing/paused/volume/pitch/pan state) sharing the source's decoded PCM; no PCM
  copy. Refcount/owner in `V2dAudioSound`; `UnloadSound`/`UnloadSoundAlias` free PCM
  only when the last reference goes (source unload with live aliases must not free;
  alias unload with source alive must not free). Invalid source/alias → warning + zero
  `Sound`.
- Raise `V2D_AUDIO_MAX_SOUNDS` 64 → **128** (Galaga needs 17 + 68 = 85 slots; struct
  slots only, no audio-block memory change). `LoadSound`/`LoadSoundAlias` report
  registry-full cleanly.
- Host tests (`tests/test_audio.c`): alias of a loaded sound plays independently
  (two aliases concurrently → active voices 2 / mixer output), volume/pitch per alias,
  unload orders (alias then source, source then alias), PCM memory (`v2d_audio_stats`
  mem unchanged by aliases), stale-handle rejection, registry limit at 128.
- `docs/api.md`: move `LoadSoundAlias`/`UnloadSoundAlias` out of the absent list into
  the audio section; note PCM sharing and the 128-slot cap; update D-041/D-042 notes.

### S12-T2 — Music streams: 4 → 8

- Raise `V2D_AUDIO_MAX_MUSIC` 4 → **8** (game loads 6 at init; 8 leaves room for two
  more). Memory: +4 × 64 KiB rings from the 4 MiB block (worst case 8 × 64 KiB =
  0.5 MiB rings + 2.94 MiB sounds = 3.44 MiB < 4 MiB); compressed copies stay in
  malloc (`music_mem` accounting already exists).
- Update `tests/test_music.c` registry-limit case: fill 8 slots, assert the 9th fails,
  unload one and reuse (the current test fills 4 and asserts the 5th fails).
- `docs/api.md` + `docs/design.md` D-042/D-047: document max 8 streams and the ring
  memory.

### S12-T3 — Port scaffold (`/home/psvita/vita-work/galaga-vita`, local only)

- Copy `/tmp/galaga-psp/src` and `include` into a new local directory
  `/home/psvita/vita-work/galaga-vita`, excluding `*.o`, `*.prx`, `*.elf`,
  `EBOOT.PBP`, `build-*`, `manifest.json`, `PARAM.SFO`, and the unused
  `include/olcPixelGameEngine.h` / `olcPGEX_Sound.h`.
- Assets stay local (Namco art/audio, no licence): copy `res/graphic/*.png`,
  `res/font/PressStart2P.ttf`, `res/audio/format44k/*.wav` (plus the font's license
  text). Nothing from `res/` or the VPK is committed to v2d or published; the port
  directory is a local-only working tree (optional local git with `res/` and build
  outputs ignored).
- `CMakeLists.txt` modeled on `templates/v2d_game`: C++14, `V2D_DIR` pointing at
  `/home/psvita/vita-work/v2d`, `GAME_TITLE_ID=VLGA00001` (4 letters + 5 digits,
  9 chars) + `V2D_VITA=1`/`V2D_TITLE_ID`, template `sce_sys` (copy
  `templates/v2d_game/sce_sys`, placeholder icon/livearea), `v2d_add_vpk` with
  `APP_FILES` packing the 28 PNGs → `res/graphic/<name>`, `PressStart2P.ttf` →
  `res/font/PressStart2P.ttf`, 23 WAVs → `res/audio/format44k/<name>` (CMake `file(GLOB)`
  loops; fail configure if any missing).
- Translate the Makefile compile-time switches to CMake cache options with the same
  defaults: `START_SCENE=0`, `AUTOPLAY=0`, `RUN_SECONDS=0`, `FRAMES=0`, `DIAG=0`,
  `SEED=0`, `NOATLAS=0`, `AUDIO=1`, `MUSIC=1`, `VSYNC=1`, `STRETCH=1` (build flags
  `-DGALAGA_*`). Keep `-O2 -g -fno-exceptions` only if libstdc++ links cleanly; else
  default exceptions.
- Build command: `cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake
  -DV2D_DIR=/home/psvita/vita-work/v2d` (or the v2d `vita` preset CMake toolchain),
  then `cmake --build build`; check the VPK with
  `python3 ~/vita-work/v2d/scripts/check_vpk.py build/*.vpk`.
- README in the port dir: provenance (CppGalaga v3 PSP port, local only, no licence
  for assets), build/deploy commands, controls, options, known limitations.

### S12-T4 — PlayOS Vita shim (`platform/playos/playos.h` + `playos_vita.c`)

- Implement only the subset the game uses, in a local header on the port include
  path (`<playos/playos.h>` stays in the game includes unchanged):
  - `PlayOSLifecycleEvent` enum with `TERMINATE`, `BACKGROUND`, `SUSPEND`,
    `FOREGROUND`, `RESUME` (values only compared symbolically in `Game.cpp`).
  - `playos_lifecycle_poll(ev)` → returns `1` with `TERMINATE` when
    `v2d_lifecycle_close_requested()`/`WindowShouldClose()`; otherwise `0`.
    `playos_lifecycle_wait(ev, -1)` → poll with a short sleep loop (or `poll` once);
    must not block forever on the render thread. On Vita the OS handles home
    suspend/resume; no `BACKGROUND/SUSPEND` events are generated (document that the
    game's own pause menu covers suspend).
  - **Exit-key trap**: v2d's default exit key is `KEY_ESCAPE`, which the pad map
    assigns to **Start**; that is also Galaga's pause button. The shim/`main` must
    call `SetExitKey(KEY_NULL)` so Start never closes the window; the only clean quit
    paths are the pause-menu QUIT (`quit = true` → `CloseWindow`) and
    `v2d_lifecycle_close_requested()`.
  - `playos_storage_get_saves_path()` → `v2d_user_dir()` (`ux0:data/VLGA00001`,
    created by `InitWindow`/`v2d__ensure_data_dir`; shim also calls `sceIoMkdir`
    defensively); `SaveStore` still does `mkdir`/`fopen`/`access`/`unlink` on that
    device path (verify newlib behaviour on hardware; if `mkdir`/`access` fail, route
    through `sceIoMkdir`/`sceIoOpen` in the shim or patch `SaveStore`).
  - `playos_storage_atomic_write(path, data, size)` → write `<path>.tmp` then rename
    (fallback: direct write) with `FILE*`/`sceIo*`; returns 0/1 like the callers
    expect (return value is ignored, failures logged).
  - `PLAYOS_LOG_I(tag, fmt, ...)` → `TraceLog(LOG_INFO, "[%s] " fmt, tag, ...)`.
- Acceptance: port compiles with the shim and no changes to `Game.cpp`/`SaveStore.cpp`
  PlayOS call sites (except T5 items); saves/options/hiscore/continue/screenshot files
  are written under `ux0:data/VLGA00001/` and survive a quit/relaunch.

### S12-T5 — Port source adaptations

- **Render target ordering** (`Game.cpp` loop): move the canvas pass inside
  `BeginDrawing`: `BeginDrawing(); ClearBackground(black);
  BeginTextureMode(canvas); ClearBackground(black); sceneManager.draw(renderer);
  [fade rect]; [pause menu]; EndTextureMode(); [draw canvas + HUD/perf]; EndDrawing();`.
  Keep the existing v2d-canvas composite (canvas texture flipped via negative source
  height) and the integer 2× scale math. No v2d change for this (D-033 stays).
- **Shader/CRT**: compile the GLSL `LoadShaderFromMemory` path out with a
  `GALAGA_CRT` switch (default 0) so the game builds without the absent raylib
  shader symbols; CRT-off uses the game's existing fallback (plain canvas blit).
  Options menu CRT entries stay functional as state (persisted) and are wired to
  S12-T6 if that task lands; otherwise note "CRT filter off on Vita" in the README.
- **Frame cap**: map options FRAME CAP 120 to `SetTargetFPS(60)` on Vita (never
  `SetTargetFPS(0)`; LL-055 uncapped stall); FRAME CAP 60 keeps `SetTargetFPS(62)`
  (v2d maps ≥60 to 1 vblank = 60 Hz).
- **Perf HUD / LOADING text**: draw screen-space overlays in native 960×544
  coordinates scaled ×2 from the 480×272 layout: rect `0,0,920,216`, font sizes
  28→56 / 24→48, positions ×2 (LOADING at ×2 position/size); or draw them in logical
  coordinates through the canvas. Keep `DrawText`/`TextFormat` usage.
- **Native 960×544 output** (see pinned section above): `InitWindow(960, 544,
  "Galaga")`; integer 2× scale computed from `GetScreenWidth()/Height()` and logged
  (`screen=960x544 logical=480x272 scale=2 dst=960x544 offset=0,0`); canvas + atlas +
  sprites + font all `TEXTURE_FILTER_POINT`; snap screen-shake offsets to whole
  physical pixels (`dstX + floorf(shakeX*scale + 0.5f)`, same Y); the canvas present
  fills the full 960×544 display (`dstX=dstY=0`, `dstW=960`, `dstH=544`).
- **Misc**: keep `GALAGA_ASSET_ROOT ""` (assets load from `app0:res/...` via v2d's
  relative-read policy); keep `ol::SCREEN_WIDTH/HEIGHT` 480×272 as the logical canvas;
  confirm `ol::saveDir()`-relative screenshots (`ExportImage` to
  `ux0:data/VLGA00001/capture.png`) work after `EndDrawing` and produce 960×544 PNGs;
  keep `DIAG`/`printf` log lines and `TraceLog` calls; `Util.cpp` (`TraceLog`)
  unchanged.

### Native 960×544 output (S12-T3/T5/T7)

- **The Vita framebuffer is 960×544; the port must fill it natively.** Keep the
  game's logical 480×272 coordinate space and rasterise the canvas at 480×272, then
  present it at an **integer 2× scale** to the full 960×544 display with
  `TEXTURE_FILTER_POINT` (pixel art stays sharp; no bilinear, no fractional scale, no
  black bars). No v2d change is needed: v2d is already fixed at 960×544.
- Port setup: call `InitWindow(960, 544, "Galaga")` (matches native; avoids the
  "fixed at 960×544" notice), and compute the destination from the actual screen:
  `scale = min(screenWidth / GALAGA_SCREEN_W, screenHeight / GALAGA_SCREEN_H)` (= 2),
  `dstW = 480*scale = 960`, `dstH = 272*scale = 544`, centered `dstX = dstY = 0`; log
  one line at startup `screen=960x544 logical=480x272 scale=2 dst=960x544 offset=0,0`
  (and warn if the screen is not 960×544 or scale < 1).
- Crispness: all sprite/atlas/font/canvas textures use `TEXTURE_FILTER_POINT`
  (Galaga already sets point for the atlas, tall sprites and font; keep the canvas
  point). Snap the screen-shake offset (`shakeX*scale`, `shakeY*scale`) to whole
  physical pixels before `DrawTexturePro` so the 2× pixel grid never shifts to
  half-texels during shake/hit-stop.
- Native-space overlays: perf HUD, LOADING text and the power-on/off line draw in
  native 960×544 coordinates scaled ×2 from the PSP 480×272 layout (font sizes
  56/48, rect 920×216, position ×2), not the old 460×108/28/24 constants. In-canvas
  UI (pause/options menus, HUD, fades) stays in logical 480×272 and is upscaled 2× by
  the canvas present.
- Verification (S12-T7): log `GetScreenWidth()/Height()` = 960×544; capture a 960×544
  screenshot and assert it is 960×544; probe corners/edges to confirm full coverage
  (no black borders — sample away from the console's top-left FPS overlay, LL-053);
  confirm each logical pixel spans a 2×2 block (no blurry intermediate pixels) and
  text/edges are crisp; confirm shake still moves in whole-pixel steps.

### S12-T6 — Native CRT post-process (stretch, droppable)

- Goal: keep the game's default CRT arcade look (`crtStyle=2`) without GLSL. Add a
  fixed native GXM program in v2d (Cg fragment shader compiled by the existing
  `SceShaccCg` path, one texture + float uniforms) implementing curvature,
  scanlines (intensity/period), vignette, additive glow and chromatic fringing, as a
  v2d extension (e.g. `v2d_draw_crt(Texture2D src, Rectangle dst, const V2dCrtParams*)`
  in `v2d.h`, documented; no raylib shader API). Wire the six `gameOptions` values in
  `Game.cpp`; keep the CRT-off path.
- Acceptance: hardware screenshot of the stage with CRT on vs off (scanlines visible,
  no horizontal streaks), 60 fps maintained, option changes take effect, host test for
  the param packing/clamping if the packing is in core code; `docs/api.md` updated.
- If dropped (time/risk), record it as v1.1 backlog and ship CRT off; the sprint can
  close without it.

### S12-T7 — Hardware validation and evidence

Device: PCH-1000, fw 3.70 (same test unit; record device/fw/clocks/build id with every
run). Deploy with `./scripts/deploy.sh install --vpk <vpk> --log-wait=...` from v2d.

1. **Boot/title + native resolution**: log shows
   `screen=960x544 logical=480x272 scale=2 dst=960x544 offset=0,0`; title screen
   renders full-screen with PressStart2P text (glyph positions, point-sampled 2×
   upscale), sprite atlas, no missing-asset log errors; no black bars or blur; attract demo
   starts after 20 s idle (or `START_SCENE=2` to go straight to stage 1); cross starts
   the game and fires; D-pad + left stick move; pause via Start/Circle opens the menu;
   Resume/Options/Screenshot/Restart/Quit work; options persist across relaunch
   (`ux0:data/VLGA00001/options`, `hiscore`, `scores`, `continue`); Quit closes cleanly
   (`shutdown: complete`, no crash dump).
2. **60 s autoplay with DIAG**: build `START_SCENE=2 AUTOPLAY=1 RUN_SECONDS=60 DIAG=1`
   and record the `[DIAG]` zones/hitches/entity trace plus `STATE` lines; verify the
   workload assertion (entity counts/stage/score/lives) and frame timing (mean/p95/max
   vs 16.67 ms; the PSP-1000 measured ~60 fps, the Vita should have large headroom).
3. **Autoplay soak**: `AUTOPLAY=1 RUN_SECONDS=300 DIAG=1` (5 min) — no crash, stable
   entity counts, `v2d_stats`/`v2d_memory_stats`/`v2d_audio_stats` sampled via added
   log lines in `DIAG` mode (xruns, underruns, decode errors, tex/font/pool bytes);
   compare against the PSP port's known item (10 audio underruns / 10 min; one per
   minute at boot) and record whether v2d shows underruns.
4. **Audio**: all 17 sounds + 6 music tracks log loaded (`AUDIO: 17 sounds + 6
   tracks`), polyphonic rapid fire (4 aliases) does not cut off, pause/resume music
   works, volume option works; audibility/loop/suspend-resume is a manual listen
   checklist item (state it as manual).
5. **Screenshots + native framing**: pause-menu SCREENSHOT and the perf-auto capture
   write PNGs to `ux0:data/VLGA00001/capture.png`; assert PNG dimensions are
   **960×544**; probe corners/edges for full coverage (no black borders, avoiding the
   console's top-left FPS-overlay region, LL-053) and confirm 2×2 physical-pixel
   blocks / crisp edges (no bilinear blur); compare title/stage/hud against the
   PSP/desktop reference visually; check `NOATLAS=1` build parity (PSP port saw a
   4-pixel glyph sub-texel difference; record whether it reproduces).
6. **Perf check**: default clocks, `SetTargetFPS(62)` 60 Hz; verify `GetFPS` near 60
   in stage play and option frame cap toggling does not trigger uncapped stalls;
   screen shake/hit-stop keeps whole-pixel steps at 960×544 (no shimmer).
7. Record: build id, clocks, VPK check output, raw log excerpts (`DIAG`, `STATE`,
   `AUDIO`, `CloseWindow`, `shutdown`), screenshot paths, any warnings/errors.

### S12-T8 — Release v1.1 and docs close

- Library changes are additive (aliases, 8 music streams, A8 `DrawTexturePro` fix):
  bump `V2D_VERSION_STRING`/`project(VERSION)` to **1.1.0** (port itself stays local,
  not versioned/published). Add `docs/release-notes-v1.1.md`: compat fixes, updated
  "absent" list, port validation results, known limitations (no CRT unless T6 lands;
  manual audio checklist; local-only game assets). Annotated tag `v1.1` on the
  verified release commit (same procedure as S11-T5; only with green checks and
  hardware evidence).
- `docs/api.md`: add `LoadSoundAlias`/`UnloadSoundAlias`, update music cap, A8
  `DrawTexturePro`, version/limits; `tools/check_api_docs.py` must pass.
- `docs/design.md`: D-047 pinned decisions, D-048 results (aliases/DrawTexturePro/
  music cap/partial CRT if done/port lessons).
- `docs/plan.md`, `docs/sprints/README.md`, README status.
- Lessons (`docs/lessons-learned.md`, new `LL-060…`): font atlas drawn via
  `DrawTexturePro` trap; sound alias PCM sharing vs 4 MiB audio block; music
  load-all vs stream cap; `SetExitKey` default = Start trap with PlayOS-style
  lifecycle; `SetTargetFPS(0)` in a ported options menu; RT ordering + 480×272 canvas
  2× mapping; port acceptance evidence.
- Recipes (`docs/recipes/`): e.g. `raylib-compat-port-gaps-and-playos-shim.md`
  (checklist of the 4 gaps, shim, exit key, RT ordering, frame-cap clamp, asset
  packing, validation steps) linked to the new LLs; update `docs/recipes/README.md`.
- Skill: fold the generalizable findings into
  `docs/skill/psvitadeveloper/references/{raylib-compat-and-testing,audio-and-input}.md`
  and re-run `scripts/install_skill.sh` (diff repo vs installed must be empty).

## Implementation readiness review (2026-12-25)

Checked against the current tree (`59687a4`) before implementation; all three
library tasks are pinned enough to implement, with these verified details:

- **T0 facts**: `src/core/v2d_sprites.c` has one state entry point (`sprite_begin`,
  used by `DrawTexturePro`/`Ex`/`Rec`/`V` and NPatch). Core has no texture-format
  registry, but font page handles live in the font registry
  (`V2dFontData.page_handles` in `s_entries`), so add
  `int v2d__font_is_page_handle(uint32_t)` in `v2d_font.c/.h` and select
  `V2D_PROG_MASK` there. Colour packing is consistent: both `v2d_sprites.c`
  (`sprite_pack_color`) and `v2d_text.c` (`pack_color`) pass straight RGBA and
  `v2d_batch_add_quad_verts` premultiplies once, so routing a sprite quad to the mask
  program needs no extra colour work. Host test goes in `tests/test_text.c` after a
  font is registered with the fake page provider (`0x7000+n` handles): `DrawTexturePro`
  with `font.texture` + a glyph rec records one `V2D_PROG_MASK` run with the page
  handle; a fake RGBA texture stays `V2D_PROG_RGBA`; stale/unknown handles stay RGBA.
  `test_sprites.c` has no font registry (unchanged expectations).
- **T1 facts**: the mixer keys voices by sound slot (`v2d__mixer_start_voice` with
  `slot`), and `PlaySound` restarts the slot's voice — so one slot per alias is
  sufficient for real polyphony (no mixer change). Add `int32_t *pcm_refs` to
  `V2dAudioSound`, `calloc` it in `LoadSoundFromWave`, share PCM + refs in
  `LoadSoundAlias` (defaults volume 1 / pitch 1 / pan 0, own playing/paused/loop
  state), and refcount in one internal unload shared by `UnloadSound` and
  `UnloadSoundAlias` (free PCM via `heap_free` + `free(pcm_refs)` only when the count
  hits 0, after the mixer ack). Alias creation allocates no PCM, so `mem_used` stays
  flat. 128 slots fits `(gen<<16)|(slot+1)` handles; `sounds_live` includes alias
  slots (document in the stats note). Tests: independent play (2 aliases → active
  voices 2 and mixed output), per-alias volume/pitch, both unload orders, mem
  unchanged, stale handles, 128-slot limit (host `--wrap=malloc` counter only wraps
  render in existing tests, loads may allocate).
- **T2 facts**: `V2D_AUDIO_MAX_MUSIC` lives in `src/core/v2d_music.h`; state arrays in
  `v2d_audio.c` and `V2dAudioStats` loops use the macro. 8 rings = 512 KiB; worst case
  8 streams + Galaga sounds = 3.44 MiB < 4 MiB block. `test_music.c` registry case
  fills 4 then asserts the 5th fails; change to fill 8, 9th fails, unload one, reuse.
- **Port facts for T3–T5**: `main` calls `ol::loadSaveData()` **before**
  `InitWindow`, so the PlayOS shim's saves path must work before v2d init
  (`v2d_user_dir()` is a constant `ux0:data/VLGA00001`; create `ux0:data` +
  `ux0:data/VLGA00001` with `sceIoMkdir` in the shim and verify newlib
  `mkdir`/`fopen`/`access`/`unlink` on `ux0:` on hardware). PlayOS signatures from
  usage: `int playos_lifecycle_wait(PlayOSLifecycleEvent*, int)`, `int
  playos_lifecycle_poll(PlayOSLifecycleEvent*)`,
  `const char *playos_storage_get_saves_path(void)`, `int
  playos_storage_atomic_write(const char*, const void*, size_t)`,
  `PLAYOS_LOG_I(tag, fmt, ...)`; enum only compared symbolically. `applyFrameCap()`
  maps option 120 to `SetTargetFPS(0)` → change to `SetTargetFPS(60)` (60 keeps 62).
  GLSL path is `CRT_ES`/`CRT_CORE` + `Shader` locals + the `crtValid` block; guard
  with `#if GALAGA_CRT` (default 0). Only three asset roots exist
  (`res/graphic/`, `res/font/PressStart2P.ttf`, `res/audio/format44k/`) — pack
  exactly those. Deploy: `BUILD_DIR=<port>/build ./scripts/deploy.sh install --vpk
  <port>/build/*.vpk` (script reads `VITA_TITLEID` from `BUILD_DIR/CMakeCache.txt`).
- **Environment verified**: `$VITASDK` = `/home/psvita/vitasdk` (gcc, toolchain
  file present); console `192.168.0.109` answers ping, FTP 1337 and command 1338
  are open (fw 3.70, PCH-1000); deploy source interface `wlo1` `192.168.0.139`.
- **T8 facts**: `scripts/check_release.sh` runs host ctest (26 tests), no-GL, API
  docs, all example VPKs, frame invariants; `test_version` compares
  `v2d_version()` to `V2D_VERSION_STRING`; version bump touches `include/v2d.h`
  (`V2D_VERSION_STRING`) and `CMakeLists.txt` (`project(VERSION)`).

## Tasks

| Id | Task | Acceptance | Status |
|---|---|---|---|
| S12-T0 | `DrawTexturePro` routes A8/font-page textures to the mask program (internal format lookup); host test; api.md note | mask program selected for A8 font page with tint, RGBA unchanged; host test green; hardware glyphs render correctly | planned |
| S12-T1 | `LoadSoundAlias`/`UnloadSoundAlias` sharing base PCM with refcounting; `V2D_AUDIO_MAX_SOUNDS` 64→128; host tests; docs | 85 slots load; alias plays independently; unload orders free PCM correctly; audio block mem unchanged; tests green | planned |
| S12-T2 | `V2D_AUDIO_MAX_MUSIC` 4→8; update `test_music` registry-limit test; docs | 6 music streams load; unit test updated; memory accounting documented | planned |
| S12-T3 | Port scaffold `/home/psvita/vita-work/galaga-vita`: sources, CMake+v2d, title `VLGA00001`, `sce_sys`, `APP_FILES` packing, CMake switches, README, local-only assets | VPK builds and `check_vpk.py` 0 errors/warnings; assets resolve from `app0:res/` | planned |
| S12-T4 | PlayOS Vita shim (`playos/playos.h` + `playos_vita.c`): lifecycle, saves dir, atomic write, log; `SetExitKey(KEY_NULL)` | port compiles with shim; saves/options/hiscore/continue write under `ux0:data/VLGA00001` and persist; Start never exits | planned |
| S12-T5 | Port source edits: RT inside `BeginDrawing`; `GALAGA_CRT=0` compile-out; frame cap 120→60 Hz; perf HUD 2× scale in native 960×544; `InitWindow(960,544)` + integer 2× full-screen scale log; point filters + shake pixel snap; asset root/log/screenshot checks | builds cleanly; no shader symbols needed; logs `screen=960x544 logical=480x272 scale=2 dst=960x544 offset=0,0`; menu/HUD readable; full-screen native output; screenshot path works | planned |
| S12-T6 | (stretch) Native CRT post-process extension in v2d + `Game.cpp` wiring | CRT on/off screenshots differ as expected, 60 fps, host test if core code; else recorded as v1.1 backlog | planned |
| S12-T7 | Hardware validation: native 960×544 check (log, 960×544 PNG, border probes, 2×2 blocks), boot/title, controls, pause/options/saves, 60 s DIAG autoplay, 300 s autoplay soak (audio/tex/mem stats), screenshots, NOATLAS parity, frame timing | logs + screenshots recorded with device/fw/clocks/build id; native 960×544 full-screen output verified; all functional checks pass; no errors/underruns or documented | planned |
| S12-T8 | Release v1.1: version bump 1.1.0, release notes, api.md/design/plan/README, LLs, recipes, skill update + install, `v1.1` tag after green checks | `check_release.sh` green; tag on verified tree; skill diff empty; docs updated | planned |

## Implementation order

1. **S12-T0 → T1 → T2** (v2d library fixes + host tests, one commit each or grouped;
   `ctest --preset host`, `cmake --preset vita`, `check_no_gl.sh`, `check_api_docs.py`).
2. **S12-T3** scaffold + CMake, build VPK, `check_vpk.py`.
3. **S12-T4** PlayOS shim + `SetExitKey(KEY_NULL)`; first boot to title screen on
   hardware (fix text/asset issues from T0).
4. **S12-T5** source edits; second hardware run through stage + pause menu + saves.
5. **S12-T7** full validation runs (autoplay, soak, screenshots, NOATLAS), collecting
   evidence; optionally **S12-T6** CRT extension before the final soak.
6. **S12-T8** release v1.1 + docs + lessons/recipes/skill; final checks; commit;
   tag `v1.1`.

## Exit criteria

- [ ] S12-T0–T2 merged: font-page `DrawTexturePro` mask routing, shared-PCM sound
      aliases + 128 slots, 8 music streams; host tests green (`ctest --preset host`),
      Vita build green, `check_no_gl.sh` + `check_api_docs.py` pass.
- [ ] `/home/psvita/vita-work/galaga-vita` builds a `VLGA00001` VPK that passes
      `check_vpk.py`; assets load from `app0:res/...`; nothing from `res/` or the VPK
      is committed to v2d.
- [ ] Native **960×544** output confirmed: startup log `screen=960x544 logical=480x272
      scale=2 dst=960x544 offset=0,0`, screenshots 960×544, full coverage with no black
      borders, point-filtered 2×2 block crispness, overlays scaled in native space,
      shake snapped to whole pixels.
- [ ] Physical Vita run: title → stage 1 playable with pad/stick/Cross, pause menu and
      all 5 items work, options/hiscore/continue/screenshot persist under
      `ux0:data/VLGA00001/`, clean quit (`shutdown: complete`), no crash.
- [ ] 60 s `DIAG=1 AUTOPLAY=1` run and 300 s autoplay soak logged with device/fw/
      clocks/build id: workload asserted (entity/stage/score/lives), frame timing
      recorded, audio stats 0 underruns/errors or differences documented, memory flat.
- [ ] Screenshots captured and compared; NOATLAS parity noted; manual audio listen
      checklist listed as manual.
- [ ] v2d 1.1.0 released: release notes, api.md, design D-047/D-048, plan, README,
      LLs, recipe(s), skill references updated and installed (diff empty), annotated
      tag `v1.1` on a green verified commit.
- [ ] S12-T6 CRT outcome recorded (implemented with evidence, or dropped to v1.1
      backlog with CRT off documented).

## Lessons and recipes

- LL-060+ in `docs/lessons-learned.md`: font-atlas-via-`DrawTexturePro`, PCM-sharing
  aliases vs audio block, music load-all vs stream cap, `SetExitKey`/Start lifecycle
  trap, `SetTargetFPS(0)` in ported options, RT ordering + 480×272→960×544 2× canvas,
  port validation evidence.
- Recipe(s): `raylib-compat-port-gaps-and-playos-shim.md` (new) + update
  `raylib-62-compatibility-audit.md` / `gxm-a8-glyph-atlases-and-mask-shader.md`;
  update `docs/recipes/README.md`.
- Skill: update `docs/skill/psvitadeveloper/references/{raylib-compat-and-testing,
  audio-and-input}.md`; run `scripts/install_skill.sh` and verify `diff -r`.

## Notes

### Baseline artifacts (survey, 2026-12-25)

- Source tree `/tmp/galaga-psp` (PSP build artifacts `.o/.prx/.elf/EBOOT.PBP`,
  `build-*`, `manifest.json`, `PARAM.SFO` excluded from the port copy).
- Key files for the port tasks: `src/infra/raylib_impl/Renderer.cpp` (atlas, font
  glyph via `DrawTexturePro`, glow), `src/infra/raylib_impl/Game.cpp` (main loop,
  PlayOS lifecycle, CRT shader, RT canvas, perf HUD, frame cap, screenshot),
  `src/infra/raylib_impl/AudioPlayer.cpp` (17 sounds + 4 aliases, 6 music),
  `src/infra/SaveStore.cpp` (PlayOS storage + files), `include/infra/Util.hpp`
  (480×272), `include/infra/PortConfig.hpp` (`GALAGA_ASSET_ROOT ""`).
- Environment: v2d 1.0.0 at `git rev-parse HEAD` = `39d8f53`, tag `v1.0`;
  VitaSDK `/home/psvita/vitasdk`; console `192.168.0.109` (PCH-1000, fw 3.70).
- Note: after S12 library changes, `v2d` version becomes 1.1.0; the v1.0 tag stays
  untouched.

### Evidence

(fill during implementation: host test names/counts, Vita build output, VPK check,
hardware logs and screenshots with device/fw/clocks/build id)

### Deviations

(record any task dropped/changed, e.g. T6 outcome, shim vs SaveStore edits, font
rendering route, frame-cap mapping)
