# Sprint 24 — Transitions and colour grading in the real ports

> Status: done (2026-12-26) · Depends on: S23 (v2.1.0) · Deliverable:
> scene transitions and colour grading wired into `galaga-vita` and `space-invaders-v2d`
> using the S23 APIs, hardware-verified at 60 fps, with porting recipe/LL/skill updates
> and a v2.1.1 patch release

## Goal

Prove the S23 transition/grade APIs in the two real games instead of only in the
example:

- **Galaga (`~/vita-work/galaga-vita`, local sibling, `VLGA00001`)** — use
  `v2d_transition_draw` for scene changes (title→stage/endless dissolve, other
  title/attract changes fade) by snapshotting the previous 480×272 canvas only on a
  scene change, and use `v2d_grade_draw` for pause desaturation and a short hit flash;
  keep the S22 low-res CRT path, power-scale/shake, input/audio and options intact.
- **Space Invaders (`~/vita-work/space-invaders-v2d`, `VINV00001`)** — render the
  game to a 960×544 scene render target and transition between title/playing/paused/
  game-over states (FADE/DISSOLVE) with `v2d_transition_draw`, and grade the paused /
  hit states with `v2d_grade_draw`; keep the deterministic autoplay/screenshots,
  HUD, input/audio and native 960×544 layout intact.
- Hardware-verify both on the PCH-1000 (60 fps default clocks, clean shutdown, no new
  core dumps, audio 0 errors) and record the reusable porting pattern.

## Scope / non-goals

- In scope: port-side rendering changes in `galaga-vita` and `space-invaders-v2d`,
  compile-time escape hatches for A/B, hardware screenshots/logs, docs/recipes/LL/
  skill, v2.1.1 patch release.
- Non-goals: new v2d public APIs or shader changes (use existing
  `v2d_transition_draw`/`v2d_grade_draw`/`v2d_effect_draw`; v2.1.0 API frozen);
  changing gameplay/difficulty/options/save formats beyond visual transition/grade
  state; arbitrary user shaders; new VPKs in v2d (still 47) or bench routes (still 27);
  re-enabling full-screen 960×544 CRT (stay on the 480×272 CRT target); solving the
  console LL-055 stall state (use focused capture/autoplay runs).

## Baseline and verified survey (2026-12-26, v2.1 tag `a63c526`)

- **v2d state:** v2.1.0; 34 host tests, 571 documented public functions, raylib ledger
  515/630 + 32 v2d extensions, 47 default VPKs, bench 27 route windows. S23 APIs:
  `v2d_transition_draw(from,to,source,dest,V2dTransition,paramsp)` (NONE/FADE/DISSOLVE/
  WIPE_LEFT/RIGHT/UP/DOWN; progress 0..1; single pass; two texture units) and
  `v2d_grade_draw(texture,source,dest,&{brightness,contrast,saturation})` (NULL
  identity; clamp 0..2). S23 V21 hardware run 16/16; focused bench medians: low-res
  CRT 60.2 fps, grade 60.3 fps, transitions 60.2 fps.
- **Galaga port:** `Game.cpp` renders the 480×272 logical scene into `canvas` RT
  (`BeginTextureMode(canvas)` inside `BeginDrawing..EndDrawing`), then draws overlays
  (pause menu), selects CRT style (OFF plain `DrawTexturePro`; SOFT direct
  `V2D_EFFECT_SCANLINES`; ARCADE `V2D_EFFECT_CRT` into 480×272 `crtTarget` then 2×
  point blit) using `srcRect={0,0,480,272}` / `dstRect={dstX+shake, srcY+shake, dstW,
  srcH}` (power on/off + shake). `SceneManager` owns a `fade_` 1→0 black overlay
  (`fadeAlpha()`, `changeScene` resets to 1); scene ids include
  TITLE/STAGE/ENDLESS/OL_PRESENTS. `Game.cpp` currently draws the fade as a screen-space
  black rectangle over the RT; there is no previous-scene RT or transition state.
  Options: default `crtStyle=2`, `scanlineIntensity=35`, `fx=115`; device options may
  hold user values (back up/restore around tests). Existing hardware checks: capture
  build options `GALAGA_CAPTURE_FRAME`, `GALAGA_FRAMES`, `GALAGA_AUTOPLAY`, `GALAGA_CRT`;
  release VPK `build/galaga.vpk` (title `VLGA00001`) `check_vpk` 57 entries 0/0.
- **Space Invaders port:** `src/main.c` state machine `STATE_TITLE/PLAYING/PAUSED/
  GAMEOVER`, `set_state()` resets `state_frames`; draws directly to the 960×544 display
  inside `BeginDrawing..EndDrawing` (HUD bars at y=0/516, `draw_state_overlay()` dark
  rectangles + text for title/pause/gameover, gameplay sprites). Compile-time
  `SPACE_INVADERS_AUTOPLAY`, `_SECONDS`, `_SHOTS`: deterministic seed, per-second
  `GAME` line, state screenshots at `state_frames==30/60` (`si_title/gameplay/paused/
  gameover.png`), 60 s/300 s runs and profiling/HUD build; title 60 fps, audio 0
  xruns/underruns/clipped, high score `ux0:data/VINV00001/highscore.txt`. No render
  target/transition snapshot currently.
- **Console/tooling:** PCH-1000 fw 3.70 at `192.168.0.109`; VitaCompanion FTP 1337/
  cmd 1338; `deploy.sh`/`bench_run.sh`; the LL-055 mid-frame stall still affects long
  loops, so use focused capture/short autoplay runs and restore any device files touched;
  never send `destroy`/`reboot`.

## Pinned decisions (2026-12-26, D-074)

### S24-T0 — Galaga scene transitions and grading

- Add compile-time `GALAGA_TRANSITIONS` (default 1; 0 restores current behaviour) and
  `GALAGA_GRADE` (default 1):
  - Allocate two extra 480×272 point-filtered RTs (`prevCanvas`, `transCanvas`) when
    transitions/grading are enabled; validate and fall back to current path if RT
    creation fails; free at shutdown.
  - Detect scene changes in the main loop (`sceneManager.currentSceneId()` vs last id).
    On a change, before drawing the new scene, copy the previous `canvas` contents into
    `prevCanvas` (`BeginTextureMode(prevCanvas); ClearBackground(BLACK); DrawTexturePro(
    canvas.texture, src480, dst480, ..., WHITE); EndTextureMode()`) while inside the
    frame; reset a transition timer (~0.35 s).
  - Each frame with transition active: draw the new scene/overlays into `canvas` as
    today, then composite `prevCanvas` → `canvas` into `transCanvas` with
    `v2d_transition_draw(prevCanvas.texture, canvas.texture, {0,0,480,272},
    {0,0,480,272}, kind, &{progress,0})`, where kind is `V2D_TRANSITION_DISSOLVE` for
    TITLE→STAGE/ENDLESS and `V2D_TRANSITION_FADE` for other scene changes (progress
    0..1 over 0.35 s; after progress 1 use `canvas` directly). The CRT/SOFT/OFF blit
    consumes `transCanvas` while a transition is active and `canvas` otherwise, so
    ARCADE CRT still applies to the transition at the 480×272 resolution with the
    existing power/shake `dstRect`.
  - Keep `SceneManager::fadeAlpha()` black overlay disabled/zeroed while the
    transition composite is active (or leave it for initial boot fade only) so the
    dissolve/fade is visible and not hidden by a full-black rectangle; `sceneManager`
    still gates scene switches.
  - Grade (`GALAGA_GRADE=1`): when paused, render the scene (before pause overlay?) or
    the frame through `v2d_grade_draw` with desaturation `{brightness=0.95, contrast=1.0,
    saturation=0.35}`; trigger a short hit flash (brightness 1.35→1.0, ~0.15 s) when the
    fighter is hit/captured (hook existing events/screenshake or a timer near
    `onFighterHit`/capture). Grade runs on the 480×272 canvas/transCanvas before CRT
    so the CRT path is unchanged. Do not alter gameplay timing, input, audio or save
    options; boot log prints transition/grade enable state.
  - Keep pause menu/HUD/perf overlays screen-space after the CRT/upscale as today.
- Verification: capture build with `GALAGA_CAPTURE_FRAME`/`GALAGA_FRAMES` (or a
  dedicated `GALAGA_CAPTURE_TRANSITION` timing if needed) captures mid-transition
  frames and pause/grade frames; compare screenshot probes/histograms to prove
  transition blend (mid-frame is a mix of old/new), pause desaturation (channels equal/
  reduced saturation), hit flash brightness; normal/autoplay run at 60 fps with ARCADE
  CRT enabled (log `fps≈60`, `draw≈16.5 ms`, audio `xruns/underruns=0`), clean
  `shutdown: complete`, no new core dumps. Rebuild release `build/galaga.vpk` and
  `check_vpk.py` 0/0. For A/B also build `GALAGA_TRANSITIONS=0` once and confirm
  current 60 fps path unchanged.

### S24-T1 — Space Invaders state transitions and grading

- Add compile-time `SPACE_INVADERS_TRANSITIONS` (default 1) and
  `SPACE_INVADERS_GRADE` (default 1):
  - Create scene RT(s) 960×544 (`scene`, `prevScene`) with point filtering; render the
    gameplay + HUD + overlays into `scene` instead of directly to the display inside
    `BeginDrawing..EndDrawing`; then present `scene` (or the transition composite) to
    the 960×544 screen. Keep the existing logical 2× pixel helper, HUD bars, text
    positions and autoplay logic unchanged.
  - Detect state changes (`set_state`/old state vs new state): snapshot the previous
    `scene` into `prevScene` before drawing the new state; transition ~0.35 s with
    `v2d_transition_draw(prevScene.texture, scene.texture, {0,0,960,544},
    {0,0,960,544}, kind, &{progress,0})` into a composite RT (or directly to screen
    for OFF-grade path): TITLE→PLAYING FADE, PLAYING→GAMEOVER DISSOLVE, GAMEOVER→TITLE
    FADE, PAUSED resume/enter uses grade (below) rather than a long transition. Ensure
    state overlays/HUD are drawn into the appropriate state RT so the transition blends
    complete frames.
  - Grade (`SPACE_INVADERS_GRADE=1`): paused state applies `v2d_grade_draw` with
    `{0.95, 1.0, 0.35}` (or desaturate the scene before pause overlay) and a short
    hit/damage flash uses brightness/contrast pulse ~0.12 s; identity outside those
    states. Keep high-score save/reload, autoplay triggers, pause/exit and audio intact.
  - Ensure state screenshots (`si_title.png` at 30, `si_gameplay.png` at 60,
    `si_paused.png` at 30, `si_gameover.png` at 30) still capture settled states;
    add focused mid-transition screenshots via a compile-time
    `SPACE_INVADERS_TRANSITION_SHOTS` (or capture at the transition half-time) to prove
    FADE/DISSOLVE visually.
- Verification: normal/autoplay 60 s run + shots and a short profiling/shutdown run on
  PCH-1000: 60 fps default clocks, `xruns/underruns/clipped=0`, `tex_live`/memory flat,
  `GAME` lines intact, state screenshots + mid-transition shots 960×544, clean
  `shutdown: complete`, no new core dumps; release VPK `check_vpk.py` 0/0. Optional A/B
  `SPACE_INVADERS_TRANSITIONS=0` confirms original 60 fps path.

### S24-T2 — Docs, recipe, lessons, skill and v2.1.1

- Add recipe `docs/recipes/gxm-2d-transitions-in-ports.md` (snapshot-only-on-scene-
  change RT pattern, compositing before CRT, pause/hit grade, 480 vs 960 RT choice,
  probes/screenshots, A/B toggles) and link from recipes README + skill.
- LL entries for: snapshotting previous scene without per-frame copy cost; transition
  composite before CRT/upscale; pause/hit grade parameters and probes; Space Invaders
  state-scene RT migration/autoplay screenshot timing; focused hardware runs under
  LL-055.
- Update `docs/skill/psvitadeveloper/references/{gxm-renderer,raylib-compat-and-testing,
  profiling-and-benchmarking,release-and-publish}.md` + `SKILL.md`; run
  `scripts/install_skill.sh` (diff empty).
- Docs/release: `docs/release-notes-v2.1.1.md` (no v2d API change; port integration
  evidence), design D-074 pinned / D-075 results, `docs/hardware.md` port results
  section, README/plan/index/sprints README/sprint statuses; no API/ledger count changes
  (34 tests, 571 docs, 515/630 + 32 extensions, 47 VPKs, 27 bench routes), version
  `2.1.1` in `include/v2d.h`/`CMakeLists.txt` only as the patch release; tag `v2.1.1`.

## Tasks

| Id | Task | Acceptance | Status |
|---|---|---|---|
| S24-T0 | Galaga transitions + grade using S23 APIs, A/B compile toggles, capture/hardware verification | mid-transition + pause/grade screenshots/probes; 60 fps ARCADE; clean shutdown; VPK 0/0 | done |
| S24-T1 | Space Invaders scene RT + transitions + grade, autoplay/screenshots verification | 60 s autoplay + shots + mid-transition shots; 60 fps/0 audio errors; clean shutdown; VPK 0/0 | done |
| S24-T2 | Recipe/LL/skill, port docs, D-074/D-075, release notes v2.1.1 | docs/skill checks green; `check_release.sh` green; tag `v2.1.1` | done |

## Implementation order

1. **S24-T0** Galaga scene snapshot/transition/grade changes + hardware capture run.
2. **S24-T1** Space Invaders scene RT/transitions/grade + autoplay/screenshot run.
3. **S24-T2** docs/recipe/LL/skill, release v2.1.1 and tag `v2.1.1`.

## Exit criteria

- [x] Galaga scene changes use `v2d_transition_draw` (DISSOLVE title→stage, FADE
      elsewhere) from a snapshot taken only on change; pause desaturates and a hit
      flash grades the frame; ARCADE CRT stays 60 fps (log `fps≈60`, `draw≈16.5 ms`),
      audio clean, clean shutdown, no core dumps, release VPK 0/0.
- [x] Space Invaders renders to a 960×544 scene RT, transitions title/playing/gameover
      with FADE/DISSOLVE, grades pause/hit, keeps autoplay/GAME lines/state screenshots
      and achieves 60 fps / 0 audio errors / clean shutdown, release VPK 0/0.
- [x] Mid-transition/pause/grade screenshots and probe/log evidence recorded for both
      ports; A/B toggles exist and default on.
- [x] Recipe/LL/skill updated; release notes v2.1.1, D-074/D-075, version 2.1.1,
      `check_release.sh` green, annotated tag `v2.1.1`.

## Notes

- No v2d library/API change is planned; if either port reveals a gap in
  `v2d_transition_draw`/`v2d_grade_draw`, fix it with host tests and record it, otherwise
  v2.1.1 is a ports/docs/skill patch.
- Device options: Galaga `ux0:data/VLGA00001/options` holds user settings (currently
  `crt_style=2`, `scanline_intensity=40`, `fx=105`); back up/restore around option
  tests. Space Invaders writes `highscore.txt`; preserve it.
- Long loops can hit the console LL-055 stall; use focused capture builds and short
  autoplay runs (60 s with shots; soak optional if clean), never reboot/destroy.

## Results (2026-12-26)

- **S24-T0 Galaga** (`~/vita-work/galaga-vita`, `VLGA00001`): added
  `GALAGA_TRANSITIONS`/`GALAGA_GRADE` (default 1), `GALAGA_CAPTURE_TRANSITION`/
  `GALAGA_CAPTURE_FLASH` (default 0), `hitFlash`/`triggerHitFlash` (called from
  `onFighterHit`/`onFighterCaptured`), 480×272 point-filtered `prevCanvas`/
  `transCanvas`/`gradeTarget`, change-only snapshot, DISSOLVE title→stage/endless /
  FADE elsewhere (0.35 s) composited before the S22 CRT/SOFT/OFF blit, pause grade
  `{0.95,1.0,0.35}`, hit flash brightness up to 1.35 decaying 0.15 s, legacy fade only
  before the first transition. Hardware (PCH-1000 fw 3.70, default clocks):
  - Capture build `v2d-50165ff-20261226T160249Z` (1800 frames, autoplay, ARCADE CRT
    device options): `TRANSITIONS active`, `GRADE active`, `[galaga] transition 2->3
    kind=2 frame=61`, `TRANSITION_CAPTURE frame=69 kind=2 progress=0.52`,
    `transition done frame=71`; `FLASH_CAPTURE frame=1265 flash=0.89`;
    `FRAME frames=600/1200/1800 fps=50.8/…/53.7` with `draw=16.39–16.56 ms`
    (window averages lowered only by blocking screenshots at ~frame 69/1265);
    `DONE frames=1800`, `shutdown: complete`, no core dumps. Captures 960×544:
    `/tmp/s24-galaga-transition.png`, `/tmp/s24-galaga-flash.png`.
  - Clean release `build/galaga.vpk` rebuild (57 entries 0/0) paused via synthetic
    START in gameplay: `[galaga] paused`, `CAPTURE`, `FRAME frames=1800 fps=60.0
    draw=16.56ms post=0.06ms`, no stalls; `/tmp/s24-galaga-pause-clean.png` probes
    graded cyan `(110,195,195)` and yellow `(224,224,139)` (saturation 0.35 ×
    brightness 0.95) vs ungraded `(0,255,255)`/`(255,255,0)`. Temporary texture-ID
    log confirmed `present=0x10002(480x272) target=0x10006 sat=0.35 br=0.95`
    (`/tmp/s24-galaga-pause-debug.log`).
  - A/B `GALAGA_TRANSITIONS=0`/`GALAGA_GRADE=0` (`build-s24-ab`): boot logs
    `TRANSITIONS compiled out`, `GRADE compiled out`; 15 s run `FRAME
    fps=60.4/60.2/60.1 draw=16.34–16.55 ms`, audio `xruns=0 under=0`, no stalls
    (`/tmp/s24-galaga-ab-run.log`).
  - Device options backed up (`/tmp/s24-options-backup.txt`) and unchanged.
- **S24-T1 Space Invaders** (`~/vita-work/space-invaders-v2d`, `VINV00001`): added
  `SPACE_INVADERS_TRANSITIONS`/`GRADE` (default ON), `SPACE_INVADERS_TRANSITION_SHOTS`
  (default OFF), 960×544 `s_scene_rt`/`s_fx_rt`/`s_prev_rt`; state change snapshots
  the previous scene; TITLE→PLAYING FADE, PLAYING→GAMEOVER DISSOLVE, GAMEOVER→PLAYING
  FADE (the game restarts directly into play, so the pinned GAMEOVER→TITLE maps to
  the actual restart transition); pause cancels an active transition and grades
  `{0.95,1.0,0.35}`; player hit flashes brightness up to 1.35; autoplay/GAME lines/
  state screenshots/high-score preserved. Hardware (PCH-1000 fw 3.70, default clocks):
  - 30 s autoplay+shots `v2d-50165ff-20261226T161308Z` (`/tmp/s24-si-run.log`):
    `TRANSITIONS active`, `GRADE active`, `event=transition from=0 to=1 kind=1`,
    `si_transition_title_playing.png` frame 70, `si_title.png` 30, `si_gameplay.png`
    120, `si_paused.png` 990, `GAME_EXIT frames=1370 elapsed=30.03 fps=60.00 score=190
    xruns=0 stream_underruns=0 clipped=0 tex_live=4`, `shutdown: complete`.
    Mid-FADE mean RGB `(8.78,9.52,18.56)` ≈ average of title `(8.43,9.14,17.29)` and
    gameplay `(8.44,10.01,19.95)` = `(8.44,9.58,18.62)`; `si_paused.png` bright-pixel
    relative chroma `0.160` vs gameplay `0.441` (≈0.36× = saturation 0.35), mean max
    11.2 vs 20.8. Captures `/tmp/s24-si_*.png` (960×544).
  - 60 s autoplay+shots `…T161603Z` (`/tmp/s24-si-go-run.log`): `GAME_EXIT frames=3171
    elapsed=60.03 fps=60.00 score=550 xruns=0 … tex_live=4`, `shutdown: complete`.
  - 120 s autoplay+shots `…T161822Z` (`/tmp/s24-si-go120-run.log`): `event=gameover
    score=440 wave=1 reason=lives`, `event=transition from=1 to=3 kind=2` +
    `si_transition_playing_gameover.png` frame 2873 (349 KiB per-texel dissolve mix;
    frozen gameplay and gameover pixels both present), `si_gameover.png` 2895,
    `event=transition from=3 to=1 kind=1` + `si_transition_gameover_playing.png`
    frame 2955 mean `(8.49,8.50,17.65)` vs average of gameover `(7.82,6.97,15.36)`
    and gameplay `(8.44,10.01,19.95)` = `(8.13,8.49,17.66)`, `GAME_EXIT frames=6445
    elapsed=120.03 fps=60.00 score=610 xruns=0 … tex_live=4`, `shutdown: complete`.
  - Blocking screenshot stalls only dip the window fps line (`GAME t=24 … fps=13.0`,
    `frame_ms=16.74`); steady lines and `GAME_EXIT` are 60.00 fps. High score stayed
    910; no new core dumps.
- **S24-T2 docs/release**: recipe `docs/recipes/gxm-2d-transitions-in-ports.md` +
  recipes README row; LL-123..LL-125; skill `SKILL.md` + `gxm-renderer`/
  `raylib-compat-and-testing`/`profiling-and-benchmarking`/`release-and-publish`
  updated and installed (`scripts/install_skill.sh`: validation OK, copies match);
  `docs/hardware.md` S24 section; D-075; release notes v2.1.1; README/index/plan/
  sprints status; version 2.1.1 in `include/v2d.h` + `CMakeLists.txt`; counts
  unchanged (34 tests, 571 functions, 515/630 + 32 extensions, 47 VPKs, 27 bench
  routes); `check_release.sh` green; tag `v2.1.1`.
- **Not verified:** Space Invaders hit-flash brightness was not separately captured
  (same grade path as pause; Galaga flash captured); no Space Invaders
  `TRANSITIONS=0` A/B run (toggle exists; Galaga A/B confirmed the fallback path).
