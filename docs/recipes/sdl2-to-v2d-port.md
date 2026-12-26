# Recipe — Porting an SDL2 2D game to v2d (PS Vita)

**When** — you have a small C/C++ SDL2 game (SDL_Renderer shapes/textures, SDL audio
callback, SDL gamepad/keyboard) and want a native SceGxm PS Vita build using only the
public raylib 2D / v2d API. Validated by the S20 `space-invaders` port
(`../space-invaders` → `../space-invaders-v2d`, `VINV00001`): 693-line SDL2 game, no
external assets, 480×272 logical frame scaled 2× on 960×544.

**Prerequisites** — VitaSDK, v2d checkout, `templates/v2d_game`, a deploy path
(`scripts/deploy.sh` or VitaShell) and the user's own `libshacccg.suprx`. Read
`docs/getting-started.md` first.

## 1. Map the APIs

| SDL2 | v2d / raylib 2D |
|---|---|
| `SDL_Init` + `SDL_CreateWindow` + `SDL_CreateRenderer` | `InitWindow(960, 544, title)` + `IsWindowReady()` (v2d owns GXM/audio/input runtime; remove `vita_runtime_init`) |
| `SDL_RenderClear` / `SDL_SetRenderDrawColor` | `ClearBackground(color)` |
| `SDL_RenderFillRect` / `SDL_Rect` | `DrawRectangle(x, y, w, h, color)` (or a `rect_px` helper scaling logical coords by 2) |
| `SDL_RenderPresent` | `EndDrawing()` (submit + display-queue flip); wrap draws in `BeginDrawing`/`EndDrawing` |
| `SDL_CreateTextureFromSurface` / `SDL_RenderCopy` | `LoadTexture`/`LoadTextureFromImage` + `DrawTexturePro`/`DrawTextureEx` (premultiplied alpha, top-down) |
| `SDL_GetTicks()` / `SDL_Delay` frame pacing | `GetTime()`/`GetFrameTime()` and `SetTargetFPS(60)` (vblank pacing in the display callback) |
| `SDL_GetKeyboardState` / `SDL_GameController*` | `IsKeyDown`/`IsKeyPressed`, `IsGamepadButtonDown`, `GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_X)`, `IsGamepadAvailable(0)` |
| `SDL_CONTROLLER_BUTTON_A` / `START` | CROSS → `KEY_SPACE`/`GAMEPAD_BUTTON_RIGHT_FACE_DOWN`; START → `KEY_ESCAPE`/`GAMEPAD_BUTTON_MIDDLE_RIGHT` |
| `SDL_PollEvent` `SDL_QUIT` / `SDLK_ESCAPE` | `while (!WindowShouldClose())`; `SetExitKey(KEY_NULL)` if START is a game button, then `v2d_request_close()` for your quit control |
| SDL audio callback playing square waves | Generate `Wave` buffers at boot (48 kHz S16 mono/stereo) + `LoadSoundFromWave`/`PlaySound`/`SetSoundVolume` (or `AudioStream` callback if it must be continuous) |
| `fopen`/`fprintf` log file | `TraceLog(LOG_INFO, ...)` → `ux0:data/<TITLE_ID>/log.txt` + stdout |
| `Mix_OpenAudio`, `SDL_OpenAudioDevice` | `InitAudioDevice()` / `IsAudioDeviceReady()` / `CloseAudioDevice()` |

Add v2d in CMake via `add_subdirectory(${V2D_DIR} ...)` and `v2d_add_vpk(...)` (copy
`templates/v2d_game/CMakeLists.txt`); link `v2d` plus the system stubs
(`SceDisplay_stub SceGxm_stub SceShaccCg_stub SceLibKernel_stub SceSysmem_stub
SceIofilemgr_stub ScePower_stub SceAudio_stub SceCtrl_stub SceTouch_stub`). Remove all
SDL includes and link libraries; the Vita build needs no SDL.

## 2. Native 960×544 layout

- Keep the game's logical coordinate math if it already uses an integer 2× scale
  (Space Invaders: 480×272 with `PIXEL_SCALE 2`), and draw through a helper that
  multiplies by 2 into the native framebuffer. That is full native 960×544 output with
  crisp 2×2 pixel blocks and no render target/letterbox; every rectangle is authored in
  native pixels on screen.
- Replace bitmap-font drawing with `DrawTextEx(GetFontDefault(), text, (Vector2){x,y},
  size, spacing, color)` at native sizes (20/24/28/40/64 px used in the port). Use
  `MeasureTextEx` for centering/right alignment. Keep a top bar (0..40) and bottom HUD
  bar (516..544) for score/wave/lives/high score; verify the full 960×544 screenshot
  has no clipped text.
- Draw pixel-art sprites as rectangles; merge horizontal runs per row (`0x18` →
  `rect_px(x+3, y, 2, 1, color)`) to reduce draw calls while keeping identical pixels.
- Draw overlays (title/pause/game-over) as a translucent native `DrawRectangle(0, 40,
  960, 476, (Color){0,0,8,170})` over the playfield, then text. Capture screenshots
  outside timed/soak windows; v2d `TakeScreenshot` blocks ~1.6 s.

## 3. Input and exit-key trap

- `SetExitKey(KEY_NULL)` right after `InitWindow` when START (`KEY_ESCAPE`) is pause;
  otherwise pressing Start quits the app instead of pausing. Use SELECT (`KEY_TAB`)
  edge to call `v2d_request_close()` for quitting.
- Use edge state (`input_fire && !prev_fire`) plus the original cooldown for
  fire/restart/start; do not turn a held button into auto-fire unless the design wants
  it. `IsKeyPressed` is edge-based; `IsKeyDown` is held.
- Combine d-pad (`KEY_LEFT/RIGHT`) with the left stick
  (`GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_X)`): v2d already normalizes and applies
  a 0.2 deadzone, so thresholding `< -0.2f`/`> 0.2f` is safe (clamped −1..1). Guard
  with `IsGamepadAvailable(0)` if pad presence matters.
- Input polling happens in `BeginDrawing`; querying in the update section before
  `BeginDrawing` is the standard raylib loop pattern (one frame edge latency, edges are
  not lost).
- On hardware, test with VitaCompanion synthetic input (`press`/`release` button names,
  `press left-stick 0 128` etc.; `release all`); take a manual screenshot and inspect
  the player pixel bounding box to prove stick movement, and hold fire for >1 s to prove
  one shot per press. Keep each command connection short (`nc -q 0`) and avoid
  overly-long chained command lists.

## 4. Audio callback → generated `Wave` sounds

- Replace the SDL callback with startup-generated PCM. A square wave can be generated
  exactly like the callback:

  ```c
  int frames = 48000 * ms / 1000;
  double phase = 0;
  for (int i = 0; i < frames; i++) {
      phase += freq / 48000.0; if (phase >= 1.0) phase -= 1.0;
      v = (phase < 0.5 ? 1.0f : -1.0f) * amp * 7000.0f;
      buf[i] = (int16_t)v;
  }
  Wave w = {0}; w.frameCount = frames; w.sampleRate = 48000; w.sampleSize = 16;
  w.channels = 1; w.data = buf;
  Sound snd = LoadSoundFromWave(w);   /* copies PCM into the audio heap */
  ```

  Reuse one static scratch buffer for all sounds (LoadSoundFromWave copies). In the
  port: fire 880 Hz/40 ms/0.10, step 90 Hz/30 ms/0.05, hit 70 Hz/260 ms/0.14, game over
  120 Hz/350 ms/0.12, kill 300+row*60 Hz/70 ms/0.12 for rows 0..4 — 9 sounds, ~100 KiB
  of PCM, loaded and valid on hardware. Keep amplitude/scale consistent (`±amp*7000`
  matched the original callback); clip-safe.
- Call `InitAudioDevice()` after `InitWindow`, check `IsAudioDeviceReady()`, run silent
  if unavailable. Unload every sound (`UnloadSound`) before `CloseAudioDevice()`.
- 48 kHz only on the Vita audio port; never 44.1 kHz. Log `V2dAudioStats` at exit
  (`xruns`, `stream_underruns`, `clipped`, `mix_us_avg/max`); S20 measured 0/0/0 and
  mix 517–541 µs avg / 905–1009 µs max.
- Audibility remains a manual listen check; counters only prove scheduling/overload.

## 5. Save data and logging

- High score path: build an absolute path from `v2d_user_dir()`:
  `snprintf(path, ..., "%s/highscore.txt", v2d_user_dir())`. **Relative `LoadFileText`
  resolves to `app0:`**, so a relative read of a file written to the user directory
  fails. `FileExists(path)` / `LoadFileText(path)` at boot, parse with `strtol`, fall
  back to 0 and log once; `SaveFileText(path, buf)` only on game over or exit when the
  score improved; log `event=highscore score=... saved=...`.
- In the port the score was saved on game over / SELECT quit and verified to reload on
  the next launch; `highscore.txt` is 3–4 bytes under `ux0:data/VINV00001/`.
- Log via `TraceLog`; write event lines (`event=start`, `fire`, `kill`, `hit`,
  `pause`, `resume`, `gameover`, `restart`, `quit_request`, `exit`, `highscore`, `shot`)
  and one `GAME` line per second with state/wave/score/lives/alive/fps/frame_ms/audio
  counters/memory/texture count/build id. Avoid per-frame file writes; `TraceLog` is
  synchronous.

## 6. Deterministic autoplay and soak mode

- Add compile-time `SPACE_INVADERS_AUTOPLAY` and `SPACE_INVADERS_AUTOPLAY_SECONDS`:
  fixed seed, synthesize one-frame `fire`/`start` pulses (not held), move toward the
  nearest alive invader, fire every 18 frames, trigger one pause/resume cycle, restart
  after game over; exit cleanly via `v2d_request_close()` when elapsed ≥ seconds.
- Keep a separate `SPACE_INVADERS_SHOTS` option for automatic state screenshots
  (`si_title.png`, `si_gameplay.png`, `si_paused.png`, `si_gameover.png`); screenshots
  block ~1.6 s and distort fps averages (S20 60 s shots run: `GAME t=2 fps=13.0`
  because of the title screenshot) so the 300 s soak build disables shots.
- Hardware validation: 60 s autoplay + shots; 300 s soak with shots off; inspect
  `GAME` lines for ~60 fps (frames/time), flat `cdram/main/tex_live`, and `GAME_EXIT`
  for 0 audio errors, `sounds_live=9`, `shutdown: complete`, no new `psp2core-*`.

## 7. Verification checklist

- `check_vpk.py build/space_invaders.vpk` → 0 errors/0 warnings, title `VINV00001`.
- `arm-vita-eabi-nm`/strings: no SDL/GL/EGL/vitaGL symbols; only public raylib/v2d
  calls in game source.
- Normal build: launch; 60 fps title; synthetic input tests (start, fire edge, hold
  no multi-shot, stick movement, pause/resume, manual screenshot, SELECT quit,
  high-score save/reload), clean shutdown, no core dumps.
- Autoplay: 60 s with shots (score/wave progress, screenshots 960×544), 300 s soak
  (flat memory, 0 audio errors, ~60 fps, clean shutdown), profiling/HUD run with
  `PROF` lines and HUD screenshot.
- Fresh template copy build still produces a valid VPK; getting-started commands work.

**Pitfalls**

- Forgetting `BUILD_DIR=$PWD/build` when calling v2d `scripts/deploy.sh` from the
  sibling project uses v2d's `VITD00001` title ID instead of the game's ID.
- `SetExitKey(KEY_NULL)` is required when START pauses; otherwise Start quits.
- Relative reads resolve to `app0:`, not the writable directory; use
  `v2d_user_dir()` absolute paths for saves.
- `GetFrameTime()` during a blocking screenshot is huge (~1.6 s) but `dt_ms` is clamped
  to 50 ms in the game update; `GAME` fps average is still distorted by the block.
- Re-run `deploy.sh ... install` after changing `APP_FILES`; the fast loop only uploads
  `eboot.bin`.
- Scripts must not edit `bench_run.sh`/`deploy.sh` while a background run uses them;
  finish the run first.

## 8. Fire responsiveness: digital edge vs R1 hold autofire

- Separate the two fire sources in the game update: a fresh **digital press** edge
  (`isKeyPressedOnce(FIRE)`) must call `fire()` immediately with **no cooldown** and
  must not be consumed when rejected; **analog hold** (R1/R2 trigger pressure) is the
  only path that checks the repeat interval (`0.20 - 0.14*pressure`, tied to the
  AUTOFIRE option). The old Galaga code checked the interval for every press, so quick
  taps within 0.2 s were silently dropped.
- Make the ship's fire available when it becomes controllable (`allowPlaying()`), not
  3 s later after READY, and clear `keysDownConsumed[FIRE]` at that transition so a
  button held through the title/START prompt fires on the first playable frame.
- Verify: rebuild/deploy log shows ARCADE CRT still 60 fps; manual/synthetic cross taps
  each produce one immediate shot, R1 hold repeats at the configured rate.
  See LL-119.
