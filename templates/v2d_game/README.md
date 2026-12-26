# v2d game template

Minimal PS Vita project using [v2d](../../README.md). See
[`docs/getting-started.md`](../../docs/getting-started.md) for the complete end-to-end
walkthrough (prerequisites, build, deploy, assets, audio, input, logging, debugging,
profiling and common failure checks).

## Build

Requires VitaSDK (`VITASDK` environment variable), CMake ≥ 3.20 and Ninja, and a v2d
checkout (default `../v2d`; pass `-DV2D_DIR=/path/to/v2d` otherwise).

```sh
export VITASDK=/path/to/vitasdk
cmake -S . -B build -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake \
  -DV2D_DIR=../v2d
cmake --build build
python3 ../v2d/scripts/check_vpk.py build/my_game.vpk
```

The VPK is `build/my_game.vpk` (title ID `VDGA00001` — set `GAME_TITLE_ID` in
`CMakeLists.txt` to your own 9-character `XXXXYYYYY` ID before publishing). Copy it to
the Vita and install/launch it with VitaShell, or deploy with `scripts/deploy.sh`:

```sh
# first install: promote app directory/assets to ux0:/app/<TITLE_ID>
BUILD_DIR=$PWD/build ../v2d/scripts/deploy.sh --no-build --vpk build/my_game.vpk \
  --log-wait=10 install
# later rebuilds: fast eboot-only loop
BUILD_DIR=$PWD/build ../v2d/scripts/deploy.sh --no-build --vpk build/my_game.vpk \
  --log-wait=10
```

Pass `BUILD_DIR=$PWD/build` when using `deploy.sh` from a project outside the v2d tree:
the script reads the title ID from `$BUILD_DIR/CMakeCache.txt`. The Vita needs the
user's own `libshacccg.suprx` at `ur0:data/external/libshacccg.suprx` or
`ur0:data/libshacccg.suprx`; the first run caches compiled shaders under
`ux0:data/<TITLE_ID>/shaders/`.

## What the template does

- `InitWindow(960, 544, ...)` — the display is fixed at native 960×544; check
  `IsWindowReady()`.
- `SetTargetFPS(60)` — 60 Hz vblank pacing.
- Draw loop with `BeginDrawing`/`ClearBackground`/`DrawText`/`DrawRectangleRounded`/
  `DrawCircleV`/`DrawFPS`/`EndDrawing`.
- `CloseWindow()` — clean GXM/audio/file shutdown and exit (logs `shutdown: complete`).
- Default exit key is START (`KEY_ESCAPE`); `WindowShouldClose()` ends the loop. If your
  game uses START for pause/menu, call `SetExitKey(KEY_NULL)` after `InitWindow` and
  request close yourself with `v2d_request_close()` (for example on SELECT/`KEY_TAB`).

## Assets and writable data

Use `v2d_add_vpk(... APP_FILES path/to/file assets/file)` to pack assets into the VPK;
they are read at runtime as `app0:assets/file` (relative reads resolve to `app0:`).
Re-run `deploy.sh ... install` after changing `APP_FILES` because the fast loop only
uploads `eboot.bin`.

Writes go under `v2d_user_dir()` (`ux0:data/<TITLE_ID>`). For files you write at
runtime, use an absolute path from `v2d_user_dir()` when reading them back too
(relative reads resolve to `app0:`, not the write directory):

```c
char path[256];
snprintf(path, sizeof(path), "%s/save.txt", v2d_user_dir());
SaveFileText(path, "data\n");
char *text = LoadFileText(path);   /* absolute device path: read verbatim */
```

## Audio and input reminders

- `InitAudioDevice()` / `IsAudioDeviceReady()`; the mixer is **48 kHz S16 stereo**.
  `Wave` + `LoadSoundFromWave` copies PCM (generate at 48 kHz; mono is upmixed); unload
  sounds before `CloseAudioDevice()`.
- Input map: CROSS=`KEY_SPACE`, CIRCLE=`KEY_BACKSPACE`, SQUARE=`KEY_Z`,
  TRIANGLE=`KEY_X`, D-pad=arrows, SELECT/START=`KEY_TAB`/`KEY_ESCAPE`, left stick via
  `GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_X)` (deadzone 0.2), touch via
  `GetTouchPointCount`/`GetTouchPosition`. See `docs/api.md` for the full table.

## 2D effects (optional)

For a CRT/scanline/vignette/desaturate/pixelate post-process over a
`RenderTexture2D` scene, call `v2d_effect_draw(rt.texture, src, dst, V2D_EFFECT_CRT,
&params)` between `BeginDrawing` and `EndDrawing` (the RT pass itself must also run
inside the frame). `params` is optional (`{strength=1, time=0}`); strength 0 passes
through and `V2D_EFFECT_NONE` equals `DrawTexturePro`. The v2.0 public API stability
policy is in `docs/api-stability.md`; a worked hardware-verified example is
`examples/raylib_effects`.

## Logging and profiling (optional)

`TraceLog` writes to `ux0:data/<TITLE_ID>/log.txt` (visible via VitaCompanion or
psp2shell); `CloseWindow` logs `shutdown: complete`.

Configure with `-DGAME_PROFILING=ON` to rebuild v2d with `V2D_PROFILING=ON` and enable
the built-in overlay/log in this template:

```sh
cmake -S . -B build-prof -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake \
  -DV2D_DIR=../v2d -DGAME_PROFILING=ON
cmake --build build-prof
```

The HUD shows FPS plus per-frame frame/record/submit/wait, audio-mix and input spans; press
SELECT (`KEY_TAB`) to toggle it. `v2d_prof_log()` writes a `PROF ...` line at exit; the
overlay is a development/profiling tool and adds draw calls, so use the release build for
timed benchmarks (`examples/bench_suite` + `scripts/bench_run.sh`).
