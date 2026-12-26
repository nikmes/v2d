# v2d 2.1.1 release notes

**Patch release: transitions and colour grading wired into the Galaga and Space
Invaders ports** (Sprint 24, 2026-12-26). No public API or ABI change: the library
surface is identical to v2.1.0 — 34 host tests, 571 documented public functions,
raylib ledger 515/630 + 32 v2d extensions, 47 default VPKs, 27 bench route windows,
9 shader blobs / 7 program kinds / 37 fragment programs.

## Highlights

### Galaga (`~/vita-work/galaga-vita`, `VLGA00001`)

- New compile toggles `GALAGA_TRANSITIONS` (default 1), `GALAGA_GRADE` (default 1)
  and capture hooks `GALAGA_CAPTURE_TRANSITION`/`GALAGA_CAPTURE_FLASH` (default 0).
- 480×272 `prevCanvas`/`transCanvas`/`gradeTarget` render targets. The previous canvas
  is snapshotted only when `SceneManager` changes id; transitions composite
  `prevCanvas → canvas` with `v2d_transition_draw` (DISSOLVE title→stage/endless, FADE
  elsewhere, 0.35 s) before the S22 CRT/SOFT/OFF blit, so the ARCADE 480×272 CRT path
  still applies and keeps 60 fps. The legacy full-black scene fade runs only before
  the first transition.
- Pause grades the frame with `{brightness 0.95, contrast 1.0, saturation 0.35}`; fighter
  hit/capture triggers `hitFlash` (brightness up to 1.35, decays over 0.15 s), triggered
  from `onFighterHit`/`onFighterCaptured`. All grade passes run on the 480×272 frame
  before CRT/upscale; power scale/shake, input, audio and options are unchanged.
- Hardware (PCH-1000 fw 3.70, default clocks): capture build logged
  `[galaga] transition 2->3 kind=2 frame=61`, `TRANSITION_CAPTURE frame=69 kind=2
  progress=0.52`, `transition done frame=71`, `FLASH_CAPTURE frame=1265 flash=0.89`,
  steady `draw=16.39–16.56 ms` (average-only drop from blocking screenshot stalls),
  `DONE frames=1800`, `shutdown: complete`, no core dumps. Clean release pause capture
  probes graded cyan `(110,195,195)` and yellow `(224,224,139)` = luma blend at
  saturation 0.35 × brightness 0.95 (ungraded `(0,255,255)`/`(255,255,0)`), with
  `FRAME frames=1800 fps=60.0 draw=16.56 ms post=0.06 ms` and no stalls.
- A/B build `GALAGA_TRANSITIONS=0`/`GALAGA_GRADE=0`: `TRANSITIONS compiled out`,
  `GRADE compiled out`, 15 s run at 60.1–60.4 fps, `draw=16.34–16.55 ms`, audio
  `xruns/underruns=0`.

### Space Invaders (`~/vita-work/space-invaders-v2d`, `VINV00001`)

- New compile toggles `SPACE_INVADERS_TRANSITIONS`/`SPACE_INVADERS_GRADE` (default ON)
  and `SPACE_INVADERS_TRANSITION_SHOTS` (default OFF). The game renders gameplay, HUD
  and overlays into a 960×544 `s_scene_rt`; state changes snapshot the previous scene
  into `s_prev_rt` and composite TITLE→PLAYING FADE, PLAYING→GAMEOVER DISSOLVE and
  GAMEOVER→PLAYING FADE (the game restarts directly into play; there is no
  game-over→title transition). Pause cancels an active transition and grades the frame
  `{0.95,1.0,0.35}`; a player hit pulses brightness up to 1.35. Autoplay, per-second
  `GAME` lines, state screenshots and the high-score file are intact.
- Hardware (PCH-1000 fw 3.70, default clocks), builds `v2d-50165ff-20261226T161308Z`
  (30 s), `…T161603Z` (60 s) and `…T161822Z` (120 s), all with autoplay + shots +
  transition shots:
  - `TRANSITIONS active`, `GRADE active`; `event=transition from=0 to=1 kind=1` +
    `si_transition_title_playing.png` frame 70; mid-FADE mean RGB `(8.78,9.52,18.56)`
    equals the mean of title `(8.43,9.14,17.29)` and gameplay `(8.44,10.01,19.95)`
    (`(8.44,9.58,18.62)`); `si_paused.png` bright-pixel relative chroma `0.160` vs
    gameplay `0.441` (≈0.36× = saturation 0.35), mean max 11.2 vs 20.8.
  - 120 s run: `event=gameover score=440 wave=1 reason=lives`,
    `event=transition from=1 to=3 kind=2` + `si_transition_playing_gameover.png`
    frame 2873 (349 KiB per-texel dissolve mix of frozen gameplay and gameover
    overlay), `si_gameover.png` frame 2895, `event=transition from=3 to=1 kind=1` +
    `si_transition_gameover_playing.png` frame 2955 (mean `(8.49,8.50,17.65)` vs
    average of gameover `(7.82,6.97,15.36)` and gameplay `(8.44,10.01,19.95)` =
    `(8.13,8.49,17.66)`).
  - All three runs ended `GAME_EXIT … fps=60.00 xruns=0 stream_underruns=0 clipped=0
    tex_live=4` (frames 1370/3171/6445, elapsed 30.03/60.03/120.03 s) and
    `shutdown: complete`; captures are 960×544; high score stayed 910; no core dumps.
    Blocking screenshot readbacks only dip the fps value in the one window containing
    the shot (`GAME t=24 … fps=13.0`, `frame_ms=16.74`).

### Docs, recipe, lessons and skill

- New recipe `docs/recipes/gxm-2d-transitions-in-ports.md` (change-only snapshot RT,
  composite/grade before CRT/upscale, screenshot probes, A/B toggles, pitfalls).
- `docs/lessons-learned.md` LL-123 (snapshot-only + composite before CRT, pause-grade
  colour probes), LL-124 (Space Invaders scene RT, state transition/screenshot timing,
  blocking-readback fps window), LL-125 (verify the deployed binary and probe pixels;
  configure-time build id can repeat across incremental rebuilds).
- `psvitadeveloper` skill (`SKILL.md` + `gxm-renderer`, `raylib-compat-and-testing`,
  `profiling-and-benchmarking`, `release-and-publish`) updated and installed
  (`scripts/install_skill.sh`, repo and installed copies match).
- `docs/hardware.md` S24 port results section; `docs/design.md` D-075; README,
  docs index, plan and sprint status updated; version `2.1.1` in `include/v2d.h` and
  `CMakeLists.txt`; `check_release.sh` green; tag `v2.1.1`.

## Known limitations / not verified

- Space Invaders hit-flash brightness was not separately captured; it shares the
  `v2d_grade_draw` path verified by the pause capture and the Galaga flash capture.
- Hardware runs used focused short autoplay/capture loops because the test console's
  LL-055 long-loop stall state remains; no Space Invaders `TRANSITIONS=0` A/B run was
  made (the toggle exists and the Galaga A/B exercised the fallback path).
- Ports are sibling local checkouts; their evidence logs/screenshots are recorded in
  `docs/hardware.md` and the sprint results, not committed as assets.
