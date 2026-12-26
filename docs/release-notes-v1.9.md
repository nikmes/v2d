# v2d 1.9.0 release notes

Real-world validation release (Sprint 20). A complete existing 2D game
(`~/vita-work/space-invaders`, SDL2) was ported to the sibling project
`~/vita-work/space-invaders-v2d` (`VINV00001`) using only the public raylib 2D / v2d
API on the native SceGxm path, and the developer workflow was documented in
`docs/getting-started.md`, the game template README and a SDL2→v2d port recipe. No
raylib API coverage changes (ledger stays **515/630 implemented, 115 absent**, 29 v2d
native extensions, 568 documented public functions); host tests remain **31** and
default VPK count remains **46**.

## Highlights

- **Complete game port (outside the v2d tree):** `~/vita-work/space-invaders-v2d`
  (`VINV00001`, app "Vita Invaders", own `sce_sys`) replaces SDL window/renderer/audio/
  controller code with `InitWindow(960,544)`, `SetTargetFPS(60)`, `BeginDrawing`/
  `EndDrawing`, shapes/text/input/audio/file APIs and `CloseWindow`. No SDL, GL or
  direct GXM calls; no external assets.
- **Native 960×544 presentation:** logical 480×272 gameplay coordinates are drawn at
  integer 2× into the fixed native framebuffer (no render target, no letterbox);
  invader pixel art uses run-length rectangles; `DrawTextEx(GetFontDefault(), ...)` at
  native 14–64 px draws a top bar (title, controls, `HI 000000`), bottom HUD (score,
  wave, lives), title screen (`CROSS / SPACE TO START` + controls), `PAUSED`, and
  `GAME OVER` screens with high-score readout.
- **Input and lifecycle:** d-pad/left stick (`GetGamepadAxisMovement`, 0.2 deadzone),
  CROSS fire with original edge + 260 ms cooldown, START pause (edge), SELECT quit via
  `v2d_request_close()`, `SetExitKey(KEY_NULL)`. TRIANGLE takes a manual screenshot in
  the normal build; SQUARE toggles the HUD in profiling builds.
- **Generated audio:** nine 48 kHz mono S16 square-wave `Wave` buffers generated at
  boot and loaded with `LoadSoundFromWave` (fire, step, hit, game over, five kill-row
  tones), mixed by `sceAudioOut`; unloaded before `CloseAudioDevice()`. Measured
  `xruns=0`, `stream_underruns=0`, `clipped=0`, mix avg/max 517/905 µs (normal) and
  541/1009 µs (60 s run).
- **High score:** `ux0:data/VINV00001/highscore.txt` via an absolute `v2d_user_dir()`
  path (relative reads resolve to `app0:`), loaded at boot, saved on game over/exit
  only when improved; verified save/reload across runs (0 → 70 → loaded 70 → 510).
- **Deterministic autoplay/soak:** compile-time `SPACE_INVADERS_AUTOPLAY`,
  `SPACE_INVADERS_AUTOPLAY_SECONDS`, `SPACE_INVADERS_SHOTS`; fixed seed, nearest-target
  movement, one-frame fire/start pulses, one pause/resume cycle, game-over restart,
  timed clean exit, per-second `GAME` lines, and optional blocking state screenshots
  (`si_title.png`, `si_gameplay.png`, `si_paused.png`, `si_gameover.png`).
- **Developer docs:** new `docs/getting-started.md` (prerequisites, template copy/build/
  deploy, first frame loop, assets/`app0:`, writable `v2d_user_dir()` paths, audio,
  input map, logging, common failures, profiling, library checks), updated
  `templates/v2d_game/README.md`, new recipe
  `docs/recipes/sdl2-to-v2d-port.md`, lessons/recipes/skill updates.

## Validation

- **v2d gate:** host tests **31/31** (`ctest --preset host`), no-GL guard, API docs
  568, ledger 515/630 (29 extensions), `bench_report.py --self-test`, 46 VPKs, frame
  invariants — `scripts/check_release.sh` green. A fresh template copy built with the
  getting-started commands produced `my_game.vpk` with `check_vpk.py` 0 errors/0
  warnings.
- **Port build:** Port binaries were compiled against v2d 1.8.0 source (`ab3f04e`, build ids `v2d-ab3f04e-…`); v1.9.0 changes only v2d's version string, docs and template — no library code.
- **Port build:** `build/space_invaders.vpk` (normal), `build-autoplay` (60 s + shots),
  `build-soak` (300 s, no shots), `build-prof` (`GAME_PROFILING=ON`, 20 s + shots),
  `build-shots-go` (110 s + shots) all `check_vpk.py` 0 errors/0 warnings; no SDL/GL
  symbols in the binary.
- **Hardware, PCH-1000 fw 3.70, default clocks (build `v2d-ab3f04e-…`, title `VINV00001`):**
  - normal build: title/gameplay at 60 fps; `GAME` lines show
    `audio_xruns=0 stream_underruns=0 clipped=0`, `tex_live=1`, CDRAM 1 MiB /32 MiB,
    MAIN 0/8 MiB; synthetic VitaCompanion inputs verified start, fire (edge; held fire
    does not repeat), left-stick movement (green player pixel bbox shifted from
    464..495 to 203..234 native x for 0.8 s left stick = −130 logical px at
    150 logical px/s), pause/resume, manual screenshot `si_manual_0.png` 960×544,
    SELECT quit, high-score save (`event=highscore score=70 saved=1`), clean shutdown.
  - 60 s autoplay + screenshots: clean `event=autoplay_done t=60.01`, score 510,
    wave 1, lives 1, high score saved, 0 audio errors, clean shutdown;
    `si_title.png`/`si_gameplay.png`/`si_paused.png` 960×544 verified (non-background
    pixels, HUD text pixels, 234 yellow paused-text pixels, player bbox 474..505).
  - screenshots block ~1.6 s; the run logs `fps=13.0` at the screenshot second, so the
    300 s soak build disables shots for clean timing.
  - 300 s autoplay soak: 300 s autoplay soak (`build-soak`, shots off, build `v2d-ab3f04e-20261226T122402Z`) completed cleanly: 299 per-second `GAME` lines (t=1..299), `event=autoplay_done t=300.01 frames=17979 score=480 wave=1`, `GAME_EXIT frames=17979 elapsed=300.04 fps=60.00 high_score=910 sounds_live=9 xruns/underruns/clipped=0 mix 546/1163 µs`, per-second `fps` 59.0–60.0 and `frame_ms` 16.59–16.76, Audio errors 0 throughout, CDRAM constant 1,048,576/33,554,432 and MAIN 0/8,388,608 and `tex_live=1` for every line, 2 gameovers + 2 restarts, wave 2 reached, 1 pause/resume cycle, high score 910 saved on game over, clean `shutdown: complete`, no new core dumps.
  - 20 s profiling/HUD build (`build-prof`, autoplay, shots on, build `v2d-ab3f04e-20261226T122430Z`):
    `PROF frame=986 enabled=1 samples=986 total_us_avg=16202 total_us_max=23297
    record_us_avg=1494 record_us_max=2174 submit_us_avg=14430 submit_us_max=15561
    wait_us_avg=44 wait_us_max=155 audio_mix_us_avg=539 audio_mix_us_max=989
    audio_decode_us_avg=1 input_us_avg=28`; `GAME_EXIT` frames=986 elapsed=20.02
    fps=60.00 score=170 high_score=510 sounds_live=9 xruns/underruns/clipped=0
    mix 542/992 µs; `hud_si_title.png` and `hud_si_gameplay.png` saved 960×544 with the
    built-in HUD overlay; clean `shutdown: complete`. Most of the capped frame is
    display pacing in SUBMIT; RECORD is 1.49 ms including HUD (~0.4–0.5 ms; Grade C/D).
  - gameover capture run (`build-shots-go`, 110 s + shots, build
    `v2d-ab3f04e-20261226T122704Z`): `si_title.png`, `si_gameplay.png`, `si_paused.png`
    and `si_gameover.png` all saved 960×544; `event=gameover score=500 wave=1
    reason=lives` at frame 3222; restart `event=start`; `event=autoplay_done t=110.01
    frames=6172 score=440 wave=1`; `GAME_EXIT` elapsed=110.03 fps=60.00 high_score=510
    sounds_live=9 xruns/underruns/clipped=0 mix 542/1089 µs; clean shutdown, no new core
    dumps. Screenshots saved under `space-invaders-v2d/captures/`.

## Known limitations / notes

- Gameplay states logged in `GAME`: `0=title, 1=playing, 2=paused, 3=gameover`.
- The port is a sibling project (like Galaga and METracker) and not part of the v2d
  repository; its VPK adds one external title, while v2d's default 46 VPKs are
  unchanged.
- No v2d library/API gap was found that required engine changes; the port uses only
  public APIs. Frictions found were tooling/documentation: `deploy.sh` needs
  `BUILD_DIR=$PWD/build` for a sibling project's title ID, and relative `LoadFileText`
  resolves to `app0:` (use `v2d_user_dir()` absolute paths for runtime saves) — both
  are documented in getting-started/README/recipe/lessons.
- The original SDL2 `spawn_wave` left invaders at (0,0) until the first grid step; the
  port sets grid positions immediately at wave spawn.
- Audibility of the generated tones was not automatically verified; counters/cadence
  and manual listening remain the checks.
- The original game's 5×7 bitmap font was replaced by the default v2d font at native
  sizes; gameplay coordinates and colours are otherwise preserved at 2×.
