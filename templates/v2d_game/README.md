# v2d game template

Minimal PS Vita project using [v2d](../../README.md).

## Build

Requires VitaSDK (`VITASDK` environment variable) and a v2d checkout at `../v2d`
(or pass `-DV2D_DIR=/path/to/v2d`).

```sh
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake -DV2D_DIR=../v2d
cmake --build build
python3 ../v2d/scripts/check_vpk.py build/my_game.vpk
```

The VPK is `build/my_game.vpk` (title ID `VDGA00001` — change `TITLEID` in
`CMakeLists.txt` before publishing). Copy it to the Vita and install with VitaShell,
or deploy with `../v2d/scripts/deploy.sh --vpk build/my_game.vpk`.

The Vita needs the user's own `libshacccg.suprx` at
`ur0:data/external/libshacccg.suprx` or `ur0:data/libshacccg.suprx`.

## Add files

Use `v2d_add_vpk(... APP_FILES path/to/file assets/file)` to pack assets into the VPK;
they are read at runtime as `app0:assets/file`. Writable data goes under
`v2d_user_dir()` (`ux0:data/VDGA00001`).

## Profiling (optional)

Configure with `-DGAME_PROFILING=ON` to rebuild v2d with `V2D_PROFILING=ON` and enable
the built-in overlay/log in this template:

```sh
cmake -S . -B build-prof -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake \
      -DV2D_DIR=../v2d -DGAME_PROFILING=ON
cmake --build build-prof
```

The HUD shows FPS plus per-frame frame/record/submit/wait, audio-mix and input spans; press
SELECT (`KEY_TAB`) to toggle it. `v2d_prof_log()` writes a `PROF ...` line at exit; the
overlay is a development/profiling tool and adds draw calls, so use the release build for
timed benchmarks (`examples/bench_suite` + `scripts/bench_run.sh`).
