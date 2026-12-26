# 2D transitions and colour grading inside real game ports (S24)

**When** a port already renders its scene to a canvas/render target and you want scene
changes (fade/dissolve) and pause/hit colour grading using the S23
`v2d_transition_draw` / `v2d_grade_draw` APIs without changing the game loop or the
existing CRT/upscale path.

**Prerequisites**

- v2d 2.1.0+ (`V2dTransition`, `V2dTransitionParams`, `V2dGradeParams`).
- A scene render target the game already draws into (`canvas` 480×272 in Galaga;
  `scene_rt` 960×544 in Space Invaders) plus two spare point-filtered RTs for the
  previous-scene snapshot and composite, and one RT for the graded frame.
- Compile-time switches (`GALAGA_TRANSITIONS`/`GALAGA_GRADE`,
  `SPACE_INVADERS_TRANSITIONS`/`SPACE_INVADERS_GRADE`, default 1) so the old path can
  be built for A/B.

**Steps**

1. Allocate the extra RTs once after window init and validate them (`IsRenderTextureValid`);
   set `TEXTURE_FILTER_POINT`. If invalid, log and fall back to drawing the old path.
   Log `TRANSITIONS active` / `GRADE active` at boot.
2. Detect a scene/state change *before* drawing the new frame. Only then copy the
   previous canvas into `prevCanvas`/`prev_rt` with `DrawTexturePro` (a full-screen
   copy every frame costs fill and is unnecessary). Start a 0.35 s transition timer
   (`progress = elapsed / 0.35`); keep the first-boot fade overlay disabled once
   transitions have started.
3. Draw the new scene, HUD and overlays into the scene RT. While a transition is
   active, composite `prev → scene` into `transCanvas` with
   `v2d_transition_draw(prev.texture, scene.texture, src, dst, kind, &{progress,0})`
   and select that texture as `present`; otherwise select the scene RT.
4. Grade before the CRT/upscale: when `paused || hitFlash > 0.001`, draw `present`
   through `v2d_grade_draw(present, src, dst, &{brightness, contrast, saturation,})`
   into the grade RT and select it as `present`. Pause: `{0.95, 1.0, 0.35}`; hit flash:
   `brightness = 1.0 + 0.35*flash`, `saturation = 1.0`, flash decays over ~0.12–0.15 s.
   If a transition and grade are both active, grade the composite.
5. Feed the selected `present` to the existing output path: Galaga's CRT/SOFT/OFF
   blit at 480×272 (with power/shake `dstRect`), or Space Invaders' full-screen
   `DrawTexturePro` at 960×544. Do not add another CRT/upscale pass.
6. Take screenshots after `EndDrawing()` (settled state) and add compile-time capture
   hooks for mid-transition (`progress >= 0.5` or `time >= 0.175 s`) and hit flash;
   log kind/progress/flash with the capture.
7. A/B: build with transitions/grading off and confirm the old path still runs at
   60 fps and clean shutdown.

**Verify**

- Galaga clean release (`VLGA00001`, PCH-1000 fw 3.70, default clocks): boot log
  `TRANSITIONS active`, `GRADE active`; `[galaga] transition 2->3 kind=2 frame=61`,
  `TRANSITION_CAPTURE frame=69 kind=2 progress=0.52`, `FLASH_CAPTURE frame=1265
  flash=0.89`; `FRAME frames=1800 … draw=16.56ms`; paused capture text probes
  `(110,195,195)` (graded cyan) and `(224,224,139)` (graded yellow), matching
  `luma`/saturation 0.35 × brightness 0.95; 60.0 fps, 0 audio errors, `shutdown:
  complete`, no core dumps.
- Space Invaders (`VINV00001`): boot log `TRANSITIONS active` / `GRADE active`;
  `event=transition from=0 to=1 kind=1`, `si_transition_title_playing.png` at frame
  70; mid-FADE mean RGB `(8.78,9.52,18.56)` equals the average of title
  `(8.43,9.14,17.29)` and gameplay `(8.44,10.01,19.95)`; `si_paused.png` bright-pixel
  relative chroma `0.160` vs gameplay `0.441` (≈0.36×, matching saturation 0.35);
  `GAME_EXIT … fps=60.00 xruns=0 stream_underruns=0 clipped=0`, `shutdown: complete`,
  release VPK `check_vpk.py` 0/0.
- Blocking screenshot readback only lowers the *window* fps line printed right after
  the shot; steady `GAME`/`FRAME` lines before and after stay at 60 fps.

**Pitfalls**

- A screenshot showing ungraded pure menu colours despite `GRADE active` means the
  frame you inspected was not rendered by the new binary (rebuild/redeploy the VPK
  and verify pixel values against shader math); the configure-time build id does not
  change on incremental builds. See LL-125.
- Do not grade after CRT: the 3-tap CRT is the expensive pass and expects the small
  canvas; grade first, CRT last (LL-123).
- Disable the old full-black scene fade while the transition composite runs, or it
  hides the dissolve (LL-123).
- Space Invaders state screenshots time out from state entry (`state_frames == 30` /
  `60`); a transition shot at 0.175 s must not race the settled screenshot flags, and
  pause cancels an active transition (LL-124).
- Don't run long screenshot-heavy autoplay loops when the console is in the LL-055
  stall state; prefer focused short runs and poll the log (LL-124).
