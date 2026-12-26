# Getting started with v2d (PS Vita)

This guide goes from an empty machine to a running PS Vita homebrew VPK using
`templates/v2d_game`, then explains the parts every v2d game needs: assets, writable
paths, audio, input, exit behaviour, logging, profiling and common failures. The
commands were checked against the v1.9 tree and a fresh template copy (the API is
frozen for v2.x in [`api-stability.md`](api-stability.md)).

## 1. Prerequisites

- **VitaSDK** installed (this workspace uses `/home/psvita/vitasdk`), with
  `arm-vita-eabi-gcc`, `vita-elf-create`, `vita-make-fself`, `vita-pack-vpk`,
  `$VITASDK/share/vita.toolchain.cmake` and `$VITASDK/share/vita.cmake`. Export it:

  ```sh
  export VITASDK=/path/to/vitasdk
  export PATH="$VITASDK/bin:$PATH"
  ```

- CMake ≥ 3.20 and Ninja (or another CMake generator).
- Python 3 for `scripts/check_vpk.py` and the optional benchmark/report tools.
- A PS Vita / PSTV with HENkaku/Ensō (the test unit is PCH-1000 fw 3.70) and the
  **user's own** `libshacccg.suprx` at `ur0:data/external/libshacccg.suprx` or
  `ur0:data/libshacccg.suprx`. v2d never bundles or redistributes Sony modules; copy
  the file from your own console/SDK.
- A deploy path: VitaCompanion (FTP 1337 + command 1338, used by `scripts/deploy.sh`),
  psp2shell, or plain VitaShell/USB. The console and PC must be on the same network
  for `deploy.sh`.

## 2. Create a project from the template

```sh
cp -r /path/to/v2d/templates/v2d_game ~/my_game
cd ~/my_game
```

Open `CMakeLists.txt` and set your 9-character title ID (4 uppercase letters + 5
digits, e.g. `MYGA00001`); it also determines the writable data directory
`ux0:data/<TITLE_ID>/`:

```cmake
set(GAME_TITLE_ID "MYGA00001" CACHE STRING "9-character title ID (4 letters + 5 digits)")
```

Build the VPK (pass `-DV2D_DIR=/path/to/v2d` if the project is not next to the v2d
checkout):

```sh
cmake -S . -B build -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake \
  -DV2D_DIR=/path/to/v2d
cmake --build build
python3 /path/to/v2d/scripts/check_vpk.py build/my_game.vpk
```

`check_vpk.py` should report `0 error(s), 0 warning(s)`. The VPK is
`build/my_game.vpk`; title ID, app name and version are in the VPK `param.sfo` and
LiveArea assets come from `sce_sys/`.

## 3. Install and run on the console

With VitaCompanion active (FTP 1337/cmd 1338), the default target is
`192.168.0.109`; override `VITA_IP`, `VITA_IFACE`, `VITA_SRC_IP` if needed. The first
time, promote the app directory (VPK contents) to `ux0:/app/<TITLE_ID>`:

```sh
BUILD_DIR=$PWD/build /path/to/v2d/scripts/deploy.sh --no-build \
  --vpk build/my_game.vpk --log-wait=10 install
```

Later builds only change `eboot.bin`; use the fast loop:

```sh
BUILD_DIR=$PWD/build /path/to/v2d/scripts/deploy.sh --no-build \
  --vpk build/my_game.vpk --log-wait=10
```

`deploy.sh` reads the title ID from `$BUILD_DIR/CMakeCache.txt`, so **always pass
`BUILD_DIR=$PWD/build`** for a project outside the v2d tree (otherwise it uses v2d's
default `VITD00001`). The script uploads, launches, waits, fetches
`ux0:data/<TITLE>/log.txt` and checks for new `psp2core-*` dumps; it never sends
`destroy`/`reboot`.

You can also copy the VPK to the Vita and install/launch it with VitaShell. The first
run compiles the fixed shader family with `SceShaccCg` and caches GXP files under
`ux0:data/<TITLE>/shaders/`; later runs load the cache without the compiler module.

### Wake / sleep during automated runs

VitaCompanion can keep the console awake while you run long tests (`echo 'nosleep on'`
to port 1338; `help` lists the commands). The console can otherwise auto-suspend after
idle time, which freezes the app mid-frame.

## 4. Project layout and the first frame loop

The template `src/main.c` is the minimal loop:

```c
#include <raylib.h>
#include <v2d.h>

int main(void)
{
    InitWindow(960, 544, "my v2d game");   /* fixed native display */
    if (!IsWindowReady()) return 1;
    SetTargetFPS(60);

    while (!WindowShouldClose()) {
        BeginDrawing();
        ClearBackground((Color){ 18, 20, 30, 255 });
        DrawText("Hello from v2d!", 40, 40, 32, RAYWHITE);
        DrawRectangleRounded((Rectangle){ 40, 120, 320, 160 }, 0.3f, 8, BLUE);
        DrawCircleV((Vector2){ 600, 260 }, 80.0f, RED);
        EndDrawing();
    }
    CloseWindow();  /* shuts down GXM/audio/files, logs "shutdown: complete" */
    return 0;
}
```

- The PS Vita display is **fixed at 960×544**; `InitWindow(1280, 720, ...)` logs a note
  and still uses 960×544. Render in 960×544 coordinates (or draw logical coordinates
  through a 2× helper as the Space Invaders port does).
- Draw calls between `BeginDrawing`/`EndDrawing` are recorded into the per-frame
  buffer and submitted once in `EndDrawing`; painter's order is preserved.
- `CloseWindow()` performs the complete shutdown and exits the process. Return from
  `main` after calling it.
- `SetExitKey(KEY_NULL)` disables the default START=exit-key behaviour when START is a
  game button; then drive `WindowShouldClose()` yourself with `v2d_request_close()`
  (for example on SELECT). `WindowShouldClose()` also reacts to lifecycle close
  requests.

### 2D post-processing effects (`v2d_effect_draw`)

For CRT/scanlines/vignette/desaturate/pixelate, render the scene to a
`RenderTexture2D` (inside `BeginDrawing`/`EndDrawing`) and draw it through the built-in
effect pass:

```c
RenderTexture2D rt = LoadRenderTexture(960, 544);
/* inside the frame loop, after BeginDrawing(): */
BeginTextureMode(rt);
/* ... draw the game scene ... */
EndTextureMode();

V2dEffectParams p = { .strength = 0.8f, .time = GetTime() };
v2d_effect_draw(rt.texture,
                (Rectangle){ 0, 0, (float)rt.texture.width, (float)rt.texture.height },
                (Rectangle){ 0, 0, 960, 544 }, V2D_EFFECT_CRT, &p);
/* EndDrawing(); */
```

- Effects: `V2D_EFFECT_NONE` (plain quad, identical to `DrawTexturePro`),
  `SCANLINES`, `VIGNETTE`, `CRT`, `DESATURATE`, `PIXELATE`.
- `params == NULL` uses `{1.0f, 0.0f}`; `strength` clamps to `0..1` (0 = passthrough);
  `time` animates CRT's rolling band. Uses the current blend mode and painter's order.
- Keep `BeginTextureMode` inside the frame; do not chain more than one effect per draw
  (draw to another RT if you need multiple passes). See `docs/api.md`,
  `docs/recipes/gxm-2d-effect-shader.md` and `examples/raylib_effects` for hardware
  pixel probes/screenshots.

## 5. Assets, writable data and paths

- **Read-only assets** go in the VPK and are read from `app0:`. Add them with
  `v2d_add_vpk`:

  ```cmake
  v2d_add_vpk(my_game TITLEID ${GAME_TITLE_ID} APP_NAME "my v2d game" VERSION 01.00
      SCE_SYS ${CMAKE_CURRENT_LIST_DIR}/sce_sys
      APP_FILES ${CMAKE_CURRENT_LIST_DIR}/assets/player.png assets/player.png)
  ```

  At runtime `LoadTexture("assets/player.png")` (relative) reads
  `app0:assets/player.png`. The fast deploy loop only uploads `eboot.bin`: after
  changing `APP_FILES`, run `deploy.sh ... install` once to promote the new assets.
- **Writable data** goes under `ux0:data/<TITLE_ID>/`. Use `v2d_user_dir()` for an
  absolute path (after `InitWindow` creates the directory) and pass that path to
  `LoadFileText`/`SaveFileText`/`LoadFileData`/`SaveFileData`:

  ```c
  char path[256];
  snprintf(path, sizeof(path), "%s/highscore.txt", v2d_user_dir());
  char *text = LoadFileText(path);          /* absolute device path: read verbatim */
  SaveFileText(path, "1234\n");
  ```

  **Path rule:** an *unset* working directory resolves relative reads to `app0:` and
  relative writes to `ux0:data/<TITLE_ID>/`. Reading a file you previously wrote with a
  relative name would therefore look in `app0:` and fail; build an absolute
  `v2d_user_dir()` path for save/load round trips (or call `ChangeDirectory`). Device
  paths (`ux0:...`, `app0:...`) always pass through verbatim.

## 6. Audio

```c
InitAudioDevice();
if (IsAudioDeviceReady()) {
    Sound snd = LoadSoundFromWave(wave);   /* wave: 48 kHz S16, mono or stereo */
    PlaySound(snd);
}
/* at exit: UnloadSound(...) for every sound, then CloseAudioDevice() */
```

- The device/mixer is **48 kHz S16 stereo** (`sceAudioOut`, 512-frame grains); the
  hardware audio port rejects 44.1 kHz. Resample 44.1 kHz music/samples offline (or
  generate at 48 kHz) to avoid coarse resampling.
- `LoadSoundFromWave` copies the PCM into the audio block (mono is upmixed by the
  mixer); free/reuse your `Wave.data` afterwards and call `UnloadWave` only on waves
  you own/allocated with v2d.
- `Music` streams OGG/MP3/QOA/WAV from `app0:`/`ux0:`; `AudioStream` supports push
  buffers or callbacks (see `docs/api.md`).
- Check `V2dAudioStats` at runtime/exit: `xruns`, `stream_underruns`, `clipped`, `mix_us`.
  Audio audibility is a manual check; the counters catch scheduling/overload problems.
- For test hooks: generate a `Wave` buffer at boot (e.g. square-wave SFX), call
  `UnloadSound` for all handles, then `CloseAudioDevice()`.

## 7. Input overview

| PS Vita control | raylib key | raylib gamepad button/axis |
|---|---|---|
| Cross | `KEY_SPACE` | `GAMEPAD_BUTTON_RIGHT_FACE_DOWN` |
| Circle | `KEY_BACKSPACE` | `GAMEPAD_BUTTON_RIGHT_FACE_RIGHT` |
| Square | `KEY_Z` | `GAMEPAD_BUTTON_RIGHT_FACE_LEFT` |
| Triangle | `KEY_X` | `GAMEPAD_BUTTON_RIGHT_FACE_UP` |
| D-pad | `KEY_UP/DOWN/LEFT/RIGHT` | `GAMEPAD_BUTTON_LEFT_FACE_*` |
| Select / Start | `KEY_TAB` / `KEY_ESCAPE` | `GAMEPAD_BUTTON_MIDDLE_LEFT/RIGHT` |
| L1/R1 | `KEY_Q` / `KEY_E` | `GAMEPAD_BUTTON_LEFT/RIGHT_TRIGGER_1` |
| Left/right stick | — | `GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_X/Y/RIGHT_X/Y)` |
| Front/rear touch | — | `GetTouchPointCount()`, `GetTouchPosition(i)` |

`GetGamepadAxisMovement` is normalized to −1..1 (Y down positive) and applies the
built-in deadzone (default 0.2; `v2d_set_input_deadzone`). `IsKeyPressed`/`IsKeyDown`
and `IsGamepadButtonPressed/Down` give edges/held state; `GetKeyPressed()` pops the
key queue. Touch is also exposed as a virtual mouse (`GetMousePosition`, etc.) and
touch gestures. Ask `IsGamepadAvailable(0)` before reading pad state.

Testing without a human: on fw 3.70 with VitaCompanion you can inject synthetic input
from the host (button names, sticks and touches):

```sh
printf 'press cross\n' | nc -s <PC_IP> -q 0 -w 2 <VITA_IP> 1338
printf 'release cross\n' | nc -s <PC_IP> -q 0 -w 2 <VITA_IP> 1338
printf 'press left-stick 0 128\n' | nc -s <PC_IP> -q 0 -w 2 <VITA_IP> 1338
printf 'release left-stick\n' | nc -s <PC_IP> -q 0 -w 2 <VITA_IP> 1338
```

Stick coordinates are 0..255 with 128 at centre; `press front-touch 0 x y` uses the
1920×1088 raw touch space; `release all` clears every synthetic input. Keep command
chains short (the server rejects overly long semicolon chains) and use `press`/`release`
edges rather than assuming a hold injects key-repeat.

## 8. Logging and debugging

- `TraceLog(LOG_INFO, ...)` writes to `ux0:data/<TITLE_ID>/log.txt` and `stdout`
  (visible over VitaCompanion/psp2shell), with the level prefix. Default level is
  `LOG_INFO`; use `LOG_WARNING`/`LOG_ERROR` for problems and keep per-frame I/O out of
  hot loops. `SetTraceLogLevel` filters; `SetTraceLogCallback` replaces/tees the sink.
- `InitWindow` logs device/firmware, clocks, build id, GXM/audio/input init and
  `InitWindow: ready`; `CloseWindow` logs `CloseWindow: frames=...`, framebuffer probes
  and `shutdown: complete`. A clean run ends with `shutdown: complete` and no new
  `psp2core-*` file in `ux0:/data/`.
- Runtime counters: `v2d_stats` (draws/vertices/switches), `v2d_texture_get_stats`
  (live/bytes/created/freed), `v2d_memory_stats` (CDRAM/MAIN/audio pools),
  `v2d_audio_stats`.

### Common failures

| Symptom | Check |
|---|---|
| Install/launch fails, title not found | Title ID must be exactly 9 chars `XXXXYYYYY`; run `check_vpk.py`; VPK `param.sfo` title matches the build. |
| App exits/black screen at init | `libshacccg.suprx` missing at both user paths; check log for shader/GXM init errors; first run compiles shaders (needs the compiler module). |
| Black screen after init | Read `ux0:data/<TITLE>/log.txt`; ensure drawing is between `BeginDrawing`/`EndDrawing`, `IsWindowReady()` checked, and `EndDrawing()` called every frame. |
| New `psp2core-*` dump | `deploy.sh` reports it; read the log tail before the crash and use `scripts/check_no_gl.sh` if GL symbols slipped in. |
| No sound | `InitAudioDevice`/`IsAudioDeviceReady` log; 48 kHz requirement; `V2dAudioStats` `xruns`/`clipped`; unload sounds only before `CloseAudioDevice`. |
| Save not read back | Relative reads resolve to `app0:`; use the absolute `v2d_user_dir()` path for files written at runtime. |
| Assets missing after rebuild | Fast deploy uploads only `eboot.bin`; run `deploy.sh ... install` after changing `APP_FILES`. |
| Console stops responding during long tests | It may auto-suspend; `echo 'nosleep on' | nc ... 1338`; do not reboot/destroy from scripts. |

## 9. Profiling and benchmarking

- Configure the project with `-DGAME_PROFILING=ON` to rebuild v2d with
  `V2D_PROFILING=ON`; the template shows the built-in HUD (SELECT toggles; in the Space
  Invaders port SQUARE toggles) and calls `v2d_prof_log()` at exit. HUD spans/overlay add
  ~0.4–0.5 ms record CPU per frame and are Grade D/dev only.
- For library benchmarks use `examples/bench_suite` and
  `scripts/bench_run.sh` (`--variant release333`, `--repeats 3`) plus
  `tools/bench_report.py` for medians and baseline/candidate comparison. See
  `docs/profiling-and-benchmarking.md` and
  `docs/recipes/vita-benchmark-and-bottleneck-measurement.md`.
- `scripts/profile_build.sh` builds `build/vita-prof` with profiling spans and optional
  vitagprof; `scripts/vita_tools_check.sh` reports host/console tools read-only.
- Vita3K can verify structure/first frames, but never speed or memory limits; quote
  timing only from a physical Vita with device/firmware/clocks/build id recorded.

## 10. Working on v2d itself

```sh
# portable core tests on the host
cmake --preset host && cmake --build --preset host && ctest --preset host

# Vita library + all examples (47 VPKs)
cmake --preset vita && cmake --build --preset vita

# release gate: host tests, no-GL, API docs, ledger, bench self-test, 47 VPKs, invariants
bash scripts/check_release.sh
```

The template's `README.md` documents the same minimal build/deploy flow; the complete
worked game example is the sibling `space-invaders-v2d` project (v1.9 validation) and
the porting mapping is in `docs/recipes/sdl2-to-v2d-port.md`.
