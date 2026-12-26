# Sprint 20 — Real-world validation: `space-invaders` on v2d, showcase and getting-started

> Status: done (2026-12-26) · Depends on: S19 (v1.8.0) · Deliverable: a complete
> existing 2D game ported to v2d using only public raylib/v2d APIs, native 960×544
> layout, procedural art/audio, save/log, deterministic autoplay/soak, developer
> getting-started guide + template polish, hardware evidence, v1.9.0 release

## Goal

Validate v2d from a **game developer's seat**, not another API-gap sprint. Port the
existing local SDL2 game `~/vita-work/space-invaders` (693 lines of C, no external
assets, procedural 5×7 bitmap font and square-wave audio, 480×272 logical frame scaled
2× to 960×544) to a sibling v2d project `~/vita-work/space-invaders-v2d` using only the
public raylib 2D API and v2d native extensions, with no SDL, OpenGL or direct GXM calls.
Use the port to find and close developer-experience gaps, then document the complete
fresh-project workflow in `docs/getting-started.md` and the game template.

The port must run natively at **960×544**, reach 60 fps under `SetTargetFPS(60)`, play
audio through v2d with zero audio errors, support pad/stick/keyboard input, persist a
high score under `ux0:data/<TITLE>`, and produce deterministic autoplay logs and
screenshots for hardware validation.

## Scope / non-goals

- In scope: sibling port `/home/psvita/vita-work/space-invaders-v2d` (title
  `VINV00001`, own `sce_sys` assets), SDL2→v2d rewrite of rendering/input/audio/timing,
  native 960×544 layout, generated `Wave` sound effects, high-score file, autoplay +
  long-soak modes, optional profiling/HUD build, hardware validation; in-repo
  `docs/getting-started.md`, template/README polish, SDL2→v2d port recipe, any small
  library fixes with tests if the port uncovers a real gap, lessons/recipes/skill,
  v1.9.0 release.
- Non-goals: changing v2d's public raylib API or ledger (515/630, 115 absent; native
  extensions only if a genuine gap needs one), 3D/shaders/VR, game ports requiring
  commercial assets, SDL/GL/VitaGL layers, networked features, changing the original
  SDL2 project in place, C++ rewrite (keep the port in plain C like v2d), pixel-perfect
  preservation of the old 480×272 look at the expense of native 960×544 readability.
- Scope guard: the port stays a thin game using public APIs. If it needs engine changes,
  stop and record the gap; fix it in v2d only with host tests + sprint evidence (S12
  precedent) or defer it as a backlog entry.

## Baseline and verified survey (2026-12-26)

- **Source game** (`/home/psvita/vita-work/space-invaders`): single `src/main.c`
  (693 lines), C11, CMake + VitaSDK + SDL2. Features: 8×5 invader grid, player/bullet/
  bombs, waves, score/lives, 3 states (playing/paused/game over), 40 stars, 8×8 pixel
  invader sprites, 5×7 authored bitmap font (`Glyph font[]`), square-wave tone
  generator in an SDL audio callback (`play_tone`), SDL gamepad + keyboard input, log
  lines to `ux0:data/vitainvaders/log.txt`. Logical resolution is 480×272 drawn at
  `PIXEL_SCALE 2` into a 960×544 window; no image/audio/font assets on disk.
- **v2d APIs needed are present** (raylib 2D 100% ledger):
  `InitWindow` (fixed 960×544), `SetTargetFPS`, `BeginDrawing`/`EndDrawing`,
  `ClearBackground`, `DrawRectangle`, `DrawLine`, `DrawCircleV`, `DrawTriangle`,
  `DrawTextEx`/`DrawText`/`MeasureTextEx` with `GetFontDefault`, `GenImageColor`/
  `GenImageGradient*`/`LoadTextureFromImage` if textures are used, `Wave` +
  `LoadSoundFromWave` + `PlaySound`/`StopSound`/`SetSoundVolume`/`UnloadSound`,
  `InitAudioDevice`/`CloseAudioDevice`, `IsKeyDown`/`IsKeyPressed`,
  `IsGamepadButtonDown`, `GetGamepadAxisMovement`, `SetExitKey`,
  `LoadFileText`/`SaveFileText`/`FileExists`, `TraceLog`, `v2d_request_close`,
  `TakeScreenshot` (warm-up only), `v2d_audio_stats`/`v2d_memory_stats`/`v2d_stats`,
  `v2d_user_dir`/`v2d_build_id`, `v2d_prof_draw_hud`/`v2d_prof_log` when profiling.
- **Input map** (`src/core/v2d_input.c` / `docs/api.md`): CROSS=`KEY_SPACE`,
  CIRCLE=`KEY_BACKSPACE`, SQUARE=`KEY_Z`, TRIANGLE=`KEY_X`, D-pad=arrows,
  SELECT/START=`KEY_TAB`/`KEY_ESCAPE`, PS TV L2/R2/L3/R3; gamepad axes expose left stick
  via `GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_X)`. Default exit key is `KEY_ESCAPE`
  (Start), so a game that uses Start as pause must call `SetExitKey(KEY_NULL)` and
  provide its own quit control (`v2d_request_close` or loop break).
- **Audio**: `sceAudioOut` mixer is 48 kHz S16 stereo; `LoadSoundFromWave` supports
  generated WAV-style `Wave` data (S08/S15); event sounds can be pre-generated at load
  time and played as `Sound`s with no external assets. No music stream is needed for
  this game; a procedural square-wave `Wave` per event (fire, step, kill, player hit,
  game over) matches the original behaviour.
- **Native layout**: v2d's screen is fixed 960×544; `InitWindow(960, 544, ...)` is
  native. The original game's 480×272 coordinates can be authored directly in 960×544
  (scale positions/sizes ×2, keep integer 2×2 pixel blocks) or kept as logical units
  with a 2× draw helper; either way the full frame is used with no letterbox and the
  screenshot/probes confirm 960×544.
- **Template** (`templates/v2d_game`): CMake options `V2D_DIR`, `GAME_TITLE_ID`,
  `GAME_PROFILING`; links v2d + system stubs; builds a VPK via `v2d_add_vpk`; README
  documents build/install/`libshacccg.suprx`/`v2d_add_vpk`/profiling. There is no
  end-to-end `getting-started` page yet; docs are split between README, API and
  recipes.
- **Existing ports as precedent**: `/home/psvita/vita-work/galaga-vita` (`VLGA00001`,
  PlayOS shim, `SetExitKey(KEY_NULL)`, autoplay, save atomic rename, native 960×544)
  and `/home/psvita/vita-work/metracker-vita` (`VMTR00001`, native 960×544 re-layout,
  AudioStream, log/capture workflow). Both live outside the v2d repo; this sprint
  follows the same sibling-project pattern.
- **Hardware/tooling**: PCH-1000 fw 3.70 at 192.168.0.109; VitaCompanion FTP 1337 /
  command 1338; `scripts/deploy.sh` deploy/install; logs under
  `ux0:data/<TITLE>/log.txt`; 3.65-only psp2-tooling/vita-agent-use are unavailable;
  input is manual or autoplay-driven (no hardware input injection on fw 3.70).

## Pinned decisions (2026-12-26, D-065)

### S20-T0 — Port target, scaffold and platform shim

- Create `/home/psvita/vita-work/space-invaders-v2d` as a standalone sibling project
  (not part of the v2d repo) with:
  - `CMakeLists.txt` based on `templates/v2d_game` (v2d via `add_subdirectory`,
    `GAME_TITLE_ID=VINV00001`, app name "Vita Invaders", version `01.00`, own `sce_sys`
    assets generated/checked with `check_vpk.py`),
  - `src/main.c` (C11) + `res/` only if needed (no external assets by default),
  - `README.md` with build/deploy/controls/save layout.
- Platform shim: `InitWindow(960, 544, "Vita Invaders")`, `SetTargetFPS(60)`,
  `InitAudioDevice`, `SetExitKey(KEY_NULL)` (Start is pause; SELECT=`KEY_TAB` requests
  close via `v2d_request_close()`), log through `TraceLog` (platform log path
  `ux0:data/VINV00001/log.txt`), clean `CloseWindow()` exit. Remove all SDL includes,
  SDL window/renderer/audio/controller code and `vita_runtime_init`; v2d owns runtime
  init.
- Game logic is kept close to the original (invader grid, timers, scoring, waves,
  projectile collision, game states) so the port validates the API rather than a
  rewrite; use `GetFrameTime()`/`GetTime()` for timing instead of `SDL_GetTicks`.
- Acceptance: project configures/builds for Vita, `check_vpk.py` reports 0 errors,
  launches with `deploy.sh`, clean `shutdown: complete`, no SDL/GL/GXM symbols in the
  binary (`scripts/check_no_gl.sh` or equivalent symbol scan).

### S20-T1 — Native 960×544 rendering, text and generated assets

- Render the full game at native 960×544:
  - invader/player/bullet/bomb/stars are drawn as rectangles (2×2 or larger pixel
    blocks for the original 8×8 sprites; keep the original shapes/colors), using
    deterministic layout coordinates in the 960×544 space; no render-target scaling and
    no letterboxing;
  - score, wave, lives, PAUSED, GAME OVER, START TO PLAY and the controls hint use
    `DrawTextEx(GetFontDefault(), ...)` at native sizes (e.g. 20/40 px) with measured
    layout; remove or keep the 5×7 bitmap font only for non-text art if needed;
  - add a subtle top/bottom HUD bar and a high-score readout; all content fits within
    960×544 with no clipping at the edges.
- Optional texture path (only if it adds value without external files): generate one
  small invader/player sprite sheet at load with `GenImageColor` + `ImageDrawRectangle`
  + `LoadTextureFromImage`; if used, verify `UnloadTexture`/shutdown counters.
- Capture hardware screenshots (`TakeScreenshot` outside timed gameplay, e.g. from the
  autoplay warm-up or via a debug key) for title/gameplay/pause/game-over and verify
  960×544 dimensions and pixel probes (non-black content, HUD inside bounds).
- Acceptance: screenshots 960×544, visual layout reviewed, no clipping/overlap, text
  legible, star/invader animation intact.

### S20-T2 — Input, audio and persistence on v2d

- Input:
  - move with `IsKeyDown(KEY_LEFT/RIGHT)` (d-pad) and left stick
    `GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_X)` with a small deadzone (reuse
    `v2d_input` deadzone behavior; clamp `[-1,1]`), fire with `IsKeyPressed(KEY_SPACE)`
    (CROSS) and `IsGamepadButtonDown(0, GAMEPAD_BUTTON_RIGHT_FACE_DOWN)` if that maps
    consistently; pause/resume with START (`KEY_ESCAPE`) edge, restart on CROSS in
    game-over; SELECT (`KEY_TAB`) calls `v2d_request_close()`. Keep keyboard/desktop
    fallbacks where harmless.
  - Verify press/release edges (no multi-shot per hold; cooldown matches original
    260 ms; pause is edge-triggered).
- Audio:
  - replace the SDL audio callback with 48 kHz S16 square-wave `Wave` buffers generated
    at startup (`MemAlloc`/`Wave` fields: `frameCount`, `sampleRate=48000`, `sampleSize=16`,
    `channels=1` or stereo as `LoadSoundFromWave` accepts; confirm with host/API docs),
    loaded with `LoadSoundFromWave` and played with `PlaySound`/`SetSoundVolume` for
    fire, invader step, kill, player hit and game-over tones (use the original
    frequencies/durations/amplitudes);
  - optionally generate stereo if mono is unsupported; keep sound handles in a table
    and unload all before `CloseAudioDevice`. Verify `v2d_audio_stats`: `xruns=0`,
    `stream_underruns=0`, `clipped=0`; log cadence audio stats at exit.
- Persistence:
  - high score in `ux0:data/VINV00001/highscore.txt` via `LoadFileText`/`SaveFileText`
    (only when it improves); `FileExists`/`LoadFileText` failures fall back to 0 and
    log once; no writes in the frame path (save only on game over/exit).
- Acceptance: pad and stick movement/fire/pause/restart work on hardware (manual
  checklist plus autoplay log), sounds are audible (manual listen checklist recorded)
  with 0 audio errors, high score survives an app restart.

### S20-T3 — Deterministic autoplay, soak mode and hardware evidence

- Add a compile-time `AUTOPLAY` option (e.g. `-DSPACE_INVADERS_AUTOPLAY=1`) that seeds
  a fixed RNG and synthesizes input: track a target column, move toward it, fire on a
  deterministic cadence, handle pause/game-over/restart cycles; log one machine-readable
  line per second:
  `GAME t=%u state=%d wave=%d score=%d lives=%d alive=%d fps=%.1f frame_ms=%.2f audio_xruns=%u
  stream_underruns=%u clipped=%u cdram=%u/%u main=%u/%u tex_live=%u build=%s`.
  Normal builds keep player input only.
- Hardware validation on PCH-1000 fw 3.70 (default clocks):
  - normal VPK: launch, verify title/gameplay/pause/game-over screenshots 960×544,
    play manually with pad/stick/fire/pause/restart/high-score restart;
  - autoplay VPK: 60 s run (log all `GAME` lines, expect ~60 fps capped, score/wave
    progression, 0 audio errors, clean `shutdown: complete`, no new core dumps);
  - autoplay 300 s soak: memory pools and `tex_live`/`fonts` flat at start/end, 0 audio
    errors, no crashes/leaks; save/reload high score;
  - profiling/HUD build (`GAME_PROFILING=ON`): screenshot with HUD, `PROF` lines,
    verify HUD toggle key and clean log; report overhead only as Grade D.
- Record device/firmware/clocks/build id and raw log paths in the sprint notes.
- Acceptance: all evidence present, 0 audio errors on soak, flat memory, clean shutdown.

### S20-T4 — Developer getting-started, template polish and reusable recipe

- Add `docs/getting-started.md`: one end-to-end path from an empty machine to a
  running VPK on hardware using `templates/v2d_game`:
  - prerequisites (VitaSDK, `VITASDK` env, cmake/ninja, VitaCompanion or VitaShell
    deploy path, user-supplied `libshacccg.suprx` at the documented paths);
  - copy template, choose `GAME_TITLE_ID`, build host tests and Vita VPK, run
    `check_vpk.py`, deploy/install with `scripts/deploy.sh` or copy to Vita;
  - project layout and first-frame loop; assets via `v2d_add_vpk`/`app0:`; writable
    data via `v2d_user_dir()`/`ux0:data/<TITLE>`; audio (`InitAudioDevice`, `Sound`/
    `Music` and 48 kHz note); input overview; fixed 960×544 display; exit semantics
    (`SetExitKey`, `v2d_request_close`);
  - logging (`ux0:data/<TITLE>/log.txt`), debugging common failures (missing
    `libshacccg.suprx`, wrong title ID, first-run shader cache, black screen), profiling
    build/HUD and benchmark runner pointers.
- Polish `templates/v2d_game/README.md` and `src/main.c` if the port reveals friction:
  keep the template minimal, add comments only where they prevent common mistakes,
  ensure native 960×544, clean shutdown/log and `GAME_PROFILING` workflow still work;
  verify a fresh copy builds and runs via the getting-started commands.
- Add recipe `docs/recipes/sdl2-to-v2d-port.md` (SDL2 renderer/texture/window/input/
  audio-callback → raylib/v2d APIs, timing/tick replacement, 480×272→native 960×544
  layout, square-wave callback → `Wave`/`LoadSoundFromWave`, exit-key/start conflict,
  log/save layout, autoplay/soak verification) and link it from `docs/recipes/README.md`.
- Update `docs/lessons-learned.md` (LL-* with evidence from the port), skill refs
  (`audio-and-input.md`, `toolchain-and-deploy.md`, `raylib-compat-and-testing.md` or a
  new porting reference), re-run `install_skill.sh`, verify diff empty.
- Acceptance: `docs/getting-started.md` commands are copy-paste correct against the
  current tree; fresh template build produces a valid VPK; recipe and skill installed.

### S20-T5 — Library fixes (only if the port finds a gap) and v1.9.0 release

- If the port exposes a missing/incorrect raylib 2D behavior, close it in v2d with the
  exact raylib 6.5-dev signature if it exists (otherwise a documented native extension
  only if necessary), host tests, hardware evidence, api.md/ledger updates and D-065
  notes. No speculative API additions.
- Release v1.9.0: version bump in `include/v2d.h` and `CMakeLists.txt`; update
  `docs/release-notes-v1.9.md` with the port evidence (logs, screenshots, 60 s/300 s
  results, audio stats, memory, template/getting-started); design D-065 pinned /
  D-068 results; update plan/README/index/sprints README/recipe/skill; keep default VPK
  count 46 and host tests at 31 unless a library fix adds one (record the count);
  `scripts/check_release.sh` green; commit and annotated tag `v1.9`.

## Implementation readiness review (2026-12-26)

Checked against tree `ab3f04e` (v1.8.0 + S20–S21 plans) and the local SDL2 source:
- **APIs verified:** public 2D surface covers every call the port needs (`InitWindow`,
  `SetTargetFPS`, `BeginDrawing`/`EndDrawing`, `ClearBackground`, `DrawRectangle`,
  `DrawTextEx`/`MeasureTextEx`/`GetFontDefault`, `SetExitKey`, `IsKeyDown`/`IsKeyPressed`,
  `IsGamepadButtonDown`, `GetGamepadAxisMovement`, `LoadSoundFromWave`/`PlaySound`/
  `SetSoundVolume`/`UnloadSound`, `InitAudioDevice`/`CloseAudioDevice`, `Wave`,
  `FileExists`/`LoadFileText`/`SaveFileText`/`UnloadFileText`, `LoadTextureFromImage` if
  needed, `TraceLog`, `TakeScreenshot`, `v2d_request_close`, `v2d_user_dir`,
  `v2d_audio_stats`/`v2d_memory_stats`/`v2d_texture_get_stats`/`v2d_stats`,
  `v2d_prof_draw_hud`/`v2d_prof_log`). No library gap expected; none found during
  implementation.
- **Plan facts confirmed:** original `space-invaders` is 693 lines, one `src/main.c`,
  no external assets, 480×272 logical ×2 → 960×544; bitmap 5×7 font; single square-wave
  callback; SDL gamepad/keyboard; `ux0:data/vitainvaders/log.txt`; states playing/paused/
  game over (port adds a TITLE state: 0=title, 1=playing, 2=paused, 3=gameover);
  original `spawn_wave` leaves invaders at (0,0) until first grid step (port calls
  `set_grid_positions()` at spawn).
- **Port facts verified on hardware:** title `VINV00001`, `check_vpk.py` 0 errors/0
  warnings; no SDL/GL/EGL symbols; normal build 60 fps; 9 generated sounds loaded
  (`xruns=0/underruns=0/clipped=0`); high score at `ux0:data/VINV00001/highscore.txt`
  via absolute `v2d_user_dir()` path; synthetic VitaCompanion `press`/`release` drives
  start, fire edge (hold no auto-fire), left stick (screenshot pixel bbox), pause/resume,
  manual screenshot and SELECT quit; 60 s autoplay + screenshots, 110 s gameover-capture
  and 20 s profiling/HUD runs clean.
- **Tooling/documentation friction:** `deploy.sh` reads the title ID from
  `$BUILD_DIR/CMakeCache.txt`, so sibling projects must pass `BUILD_DIR=$PWD/build`;
  relative reads resolve to `app0:` so runtime saves need an absolute `v2d_user_dir()`
  path; these are documented in getting-started/template/recipe/lessons instead of
  changing the library API. Fresh template copy builds a valid VDK with the
  getting-started commands.
- **Console note:** one 300 s soak attempt stalled at t=160 s with no new core dump
  (same LL-055 display/GPU wait symptom as S19); quit worked, shorter runs completed,
  and the soak was retried. The retried 300 s soak completed cleanly (17,979 frames, 60.00 fps avg, 0 audio errors, flat 1 MiB CDRAM / 0 MAIN / tex_live=1, 2 gameover/restart cycles, wave 2, high score 910 saved).

## Tasks

| Id | Task | Acceptance | Status |
|---|---|---|---|
| S20-T0 | Sibling port scaffold (`~/vita-work/space-invaders-v2d`, `VINV00001`), SDL removal, v2d platform shim | builds VPK, `check_vpk` clean, launches/exits clean, no SDL/GL | done — `CMakeLists.txt` + `src/main.c` (903 lines) + own `sce_sys`; `VINV00001` VPK `check_vpk.py` 0 errors/0 warnings; `InitWindow(960,544)`, `SetExitKey(KEY_NULL)`, `TraceLog` log, `CloseWindow`; no SDL/GL/EGL symbols; clean `shutdown: complete` |
| S20-T1 | Native 960×544 layout, shapes/sprites, `DrawTextEx` HUD/menus, screenshots/pixel checks | 960×544 screenshots, layout reviewed, no clipping | done — 480×272 logical ×2 native `rect_px` (no RT/letterbox), run-length invader rectangles, `DrawTextEx` title/hint/high-score top bar, score/wave/lives bottom bar, TITLE/PAUSED/GAME OVER overlays; 960×544 `si_title/si_gameplay/si_paused/si_gameover.png` captured and pixel-probed (text/green player bbox/yellow paused/red gameover pixels); stored under `space-invaders-v2d/captures/` |
| S20-T2 | Pad/stick/touch-or-key input edges, generated `Wave` sounds, high-score persistence | manual checklist + autoplay input works; 0 audio errors; save survives restart | done — synthetic VitaCompanion input verified start, fire edge (one shot per press, hold >1 s no auto-fire, single-bullet/cooldown), left-stick bbox 464..495→203..234 native x (≈−130 logical px for 0.87 s), pause/resume, manual screenshot, SELECT quit; 9 generated 48 kHz mono S16 Wave sounds (`sounds_live=9`, `xruns=underruns=clipped=0`, mix 517/905 normal, 541/1009 60 s); high score `ux0:data/VINV00001/highscore.txt` via absolute `v2d_user_dir()` path, verified 0→70→loaded 70→510; unload before `CloseAudioDevice` |
| S20-T3 | Deterministic `AUTOPLAY` logs, 60 s run, 300 s soak, profiling/HUD check on hardware | logs recorded, ~60 fps, flat memory, 0 audio errors, clean shutdown, no core dumps | done — compile-time `SPACE_INVADERS_AUTOPLAY`/`_SECONDS`/`_SHOTS`; fixed seed, nearest-target movement, pause/resume, gameover restart, timed clean exit, per-second `GAME` lines; 60 s + shots clean (score 510, wave1, lives1, highscore saved, 0 audio errors, mix 541/1009); 110 s gameover-capture clean (gameover score500 at frame3222, restart, autoplay_done t=110.01, frames6172, 60.00 fps, 0 audio errors); 20 s profiling/HUD: `PROF frame=986 enabled=1 total 16,202/record 1,494/submit 14,430/wait 44 µs`, audio_mix 539/989, input 28, HUD screenshots; 300 s soak completed on retry cleanly: 299 GAME lines fps 59.0–60.0, frame_ms 16.59–16.76, 0 audio errors, CDRAM 1 MiB/32 MiB + MAIN 0/8 MiB + tex_live=1 constant, 2 gameover/restart, wave 2, high score 910, frames=17979 elapsed=300.04 fps=60.00, mix 546/1163, clean shutdown, no new core dumps |
| S20-T4 | `docs/getting-started.md`, template polish, SDL2→v2d recipe, LL/skill updates | fresh template build valid; docs accurate; skill diff empty | done — `docs/getting-started.md` (10 sections), `templates/v2d_game/README.md` polished (link, BUILD_DIR, paths, exit key, audio/input notes), recipe `docs/recipes/sdl2-to-v2d-port.md` + recipe index, LL-105..LL-110, skill refs updated and installed (repo/install diff empty); fresh template copy built valid `my_game.vpk` (`check_vpk` 0 errors) |
| S20-T5 | Any library gap fixes + v1.9.0 release | fixes tested/documented if needed; `check_release.sh` green; tag `v1.9` | done — no v2d library/API gap found; port uses only public APIs (ledger 515/630, 29 extensions, 568 docs, host tests 31, default VPKs 46 unchanged); version 1.9.0, release notes v1.9, D-068, plan/README/index/sprints updated, `check_release.sh` green, annotated tag `v1.9` |

## Implementation order

1. **S20-T0** scaffold + platform shim + first VPK.
2. **S20-T1** native rendering/text; **S20-T2** input/audio/persistence.
3. **S20-T3** autoplay + hardware 60 s/300 s/profiling evidence.
4. **S20-T4** getting-started/template/recipe/lessons/skill (capture friction found).
5. **S20-T5** library fixes if any, then v1.9.0 release.

## Exit criteria

- [x] `~/vita-work/space-invaders-v2d` builds a valid `VINV00001` VPK and uses only
      public raylib/v2d APIs (no SDL/GL/direct GXM); game runs natively at 960×544.
- [x] Gameplay, input, generated audio and high-score persistence work on hardware;
      screenshots and manual checks recorded with device/firmware/clocks/build id.
- [x] Deterministic autoplay 60 s and 300 s soak logs show ~60 fps, 0 audio
      xruns/underruns/clipped, flat texture/font/memory counters, clean
      `shutdown: complete`, no new core dumps. Retry completed: 299 GAME lines, 17,979 frames / 300.04 s (60.00 fps avg), 0 audio errors, flat pools, high score 910, clean shutdown; first attempt stalled at t=160 s with no core dump and was recovered/retried.
- [x] `docs/getting-started.md` works from a fresh template copy; template README and
      recipe updated; LL entries and skill refs installed with diff empty.
- [x] Any library gap fixed with tests and ledger/API updates, or explicitly recorded as
      none; v1.9.0 release notes, D-065/D-068, plan/README/index/sprints updated,
      `check_release.sh` green, annotated tag `v1.9`.

## Lessons and recipes

- LL entries for: SDL2→raylib/v2d port mapping; `SetExitKey(KEY_NULL)` when Start is a
  game button; replacing SDL audio callback tones with generated `Wave` sounds on the
  48 kHz mixer; native 960×544 re-layout of a 480×272 game; autoplay/soak log format for
  a game; template friction found while building a fresh project.
- Recipe `sdl2-to-v2d-port.md`; update `docs/recipes/README.md`.
- Skill: update `references/audio-and-input.md`, `references/toolchain-and-deploy.md`,
  `references/raylib-compat-and-testing.md`; re-run `scripts/install_skill.sh`, verify
  diff empty.

## Notes

- Created from the local `~/vita-work/space-invaders` SDL2 project (693-line
  `src/main.c`, no assets), v1.7/1.8 v2d API surface, `templates/v2d_game`, and the
  Galaga/METracker sibling-port precedent; no implementation started.
- Expected counts after implementation unless a gap fix adds tests/APIs: host tests 31,
  documented public functions 568, v2d extensions 29, raylib ledger 515/630 (115 absent),
  default VPKs 46 (+ the sibling game's VPK outside the v2d tree).
- Title ID `VINV00001` must be checked against currently installed apps before
  install; `sce_sys` placeholder assets can reuse the template/LiveArea generator
  pattern.
- 5×7 bitmap font in the source is replaced by `DrawTextEx` default font at native
  sizes (validates text API and readability); invader/player art remains rectangle
  pixel art, so no external assets are required.

- Implementation notes (2026-12-26): port `~/vita-work/space-invaders-v2d` uses only
  public raylib/v2d APIs (no v2d source changes; no API/ledger/docs-count change).
  States: 0=title, 1=playing, 2=paused, 3=gameover. `SetExitKey(KEY_NULL)`; SELECT
  (`KEY_TAB`) -> `v2d_request_close()`; high score path built from `v2d_user_dir()`.
  Normal hardware run: 60 fps, 0 audio errors, 9 sounds, synthetic input verified
  start/fire/stick/pause/resume/screenshot/quit and save/reload (0→70→loaded 70→510).
  60 s autoplay + shots: `autoplay_done t=60.01`, score 510, wave 1, lives 1,
  highscore saved, 0 errors, clean shutdown, title/gameplay/paused screenshots 960×544.
  110 s gameover-capture run: `si_gameover.png` 960×544, gameover score 500 at frame
  3222, restart, `autoplay_done t=110.01 frames=6172`, 60.00 fps avg, mix 542/1089,
  0 errors, clean shutdown. 20 s profiling/HUD: `PROF frame=986 enabled=1 total
  16202/record 1494/submit 14430/wait 44 µs`, audio_mix 539/989, input 28, HUD
  screenshots saved 960×544. Screenshots copied to `space-invaders-v2d/captures/`.
  300 s soak: completed on retry cleanly: build `v2d-ab3f04e-20261226T122402Z`, 299 GAME lines (t=1..299), `autoplay_done t=300.01 frames=17979 score=480`, `GAME_EXIT frames=17979 elapsed=300.04 fps=60.00 high_score=910 sounds_live=9 xruns/underruns/clipped=0 mix_us_avg=546 mix_us_max=1163`, per-second fps 59.0–60.0 / frame_ms 16.59–16.76, CDRAM 1,048,576/33,554,432 / MAIN 0/8,388,608 / tex_live=1 constant, 2 gameovers+2 restarts, wave 2, pause/resume, high score 910 saved, clean `shutdown: complete`, no new core dumps. The first soak attempt stalled at t=160 s (frame 9300) mid-frame with no core dump (same display/GPU wait symptom as S19); quit worked, shorter runs completed, and the retry finished cleanly.
- Five build dirs in the sibling project: `build` (normal), `build-autoplay` (60 s +
  shots), `build-soak` (300 s, shots off), `build-prof` (GAME_PROFILING, 20 s + shots),
  `build-shots-go` (110 s + shots for gameover). Build IDs recorded in logs; VPKs all
  `check_vpk.py` 0 errors/0 warnings.
- Tooling/docs friction fixed by documentation only: `deploy.sh` needs
  `BUILD_DIR=$PWD/build` for the sibling title ID; runtime save reads need the absolute
  `v2d_user_dir()` path (relative reads go to `app0:`); the original SDL `spawn_wave`
  left invaders at (0,0) until first grid step (port sets positions immediately).
  Fresh template copy built valid `my_game.vpk` with the getting-started commands.
