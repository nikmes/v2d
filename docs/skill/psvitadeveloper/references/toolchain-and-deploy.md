# Toolchain, build and deploy (PS Vita)

## Environment

- VitaSDK (`VITASDK`, e.g. `/home/psvita/vitasdk`) with `arm-vita-eabi-gcc`,
  `vita-elf-create`, `vita-make-fself`, `vita-pack-vpk`, `$VITASDK/share/vita.cmake` and
  `vita.toolchain.cmake`; `cmake` >= 3.20 and `ninja` (or Make); `python3`.
- Confirm a console deploy path: VitaCompanion FTP (1337) + command (1338), console awake
  on the same network segment; interface/source IP may need explicit settings.
- The app needs the user's own `libshacccg.suprx` at
  `ur0:data/external/libshacccg.suprx` or `ur0:data/libshacccg.suprx` (never bundle it).

## CMake for native SceGxm apps

- Toolchain: `-DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake`.
- Compile: `-mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard -mthumb -O2 -g
  -ffunction-sections -fdata-sections -fsigned-char`; link `-Wl,--gc-sections`.
- Reserve SCE metadata headroom with `-Wl,--defsym=__sce_headroom=0x1000` once text grows
  past the first 64 KiB page (otherwise `vita-elf-create` reports segment overlap).
- Include `$VITASDK/share/vita.cmake` for `vita_create_self`/`vita_create_vpk`; call
  `vita_create_self(target.self target)` then `vita_create_vpk(target.vpk TITLEID target.self
  VERSION ... NAME ... FILE icon0.png sce_sys/icon0.png FILE ...)`. LiveArea needs
  `sce_sys/icon0.png`, `sce_sys/livearea/contents/{bg.png,startup.png,template.xml}`
  (indexed-colour PNG for the icon; `check_vpk.py`-style validation catches mistakes).
- Title ID: 4 uppercase letters + 5 digits (e.g. `VDGA00001`). Keep the app's data/log
  directory (`ux0:data/<TITLE_ID>`) in sync with the VPK title ID (compile definition).
- Embedding a library with `add_subdirectory`: never use `${CMAKE_SOURCE_DIR}` inside the
  library (it points at the embedding project); expose a library source-dir variable, and
  set compile/link flags in the parent because directory-scoped options do not propagate
  upward.

## Deploy and log loop

- `install` (first time / assets): stage files under `ux0:/data/stage_<TID>/`, then
  `promote` to the app directory; fast loop: quit app, upload `eboot.bin` via FTP, verify
  sha256, launch, wait, fetch `ux0:/data/<TID>/log.txt`.
- `--log-wait=N` must cover the app run; an app still running means a partial log (fetch
  again later or use a longer wait for slow/uncapped runs).
- Keep the console reachable: never send VitaCompanion `destroy`/`reboot`. If the console
  sleeps (preflight fails), wake it and retry.
- Verify exit: log ends with a shutdown-complete line and there is no new `psp2core` dump
  on `ux0:/data/`.
- A device-side fatal error leaves `psp2core-*.psp2dmp`; check before/after deploys.

## Profiling/benchmark build helpers (S18)

- Use a separate build tree for profiling so release timing builds stay clean:
  `scripts/profile_build.sh` configures `build/vita-prof` with `-DV2D_PROFILING=ON` and
  builds only the profiling bench VPKs (`v2d_bench_prof333.vpk`, `v2d_bench_prof.vpk`);
  Ninja target names are the bench suite example VPK paths like `v2d_bench_prof333.vpk` under the bench suite build directory (pass the full relative target path to `cmake --build --target`).
- `scripts/bench_run.sh --variant release333|release|prof333|prof --repeats 3` calls
  `deploy.sh --log-wait 0` and then polls the device log (hash differs from pre-run +
  `shutdown: complete`) instead of sleeping a fixed long wait; logs + `meta.txt` (VPK
  sha256) land under `/tmp/v2d-bench/<timestamp>` (or `--out`). Never `destroy`/`reboot`.
- `tools/bench_report.py` summarizes repeats (median/min/max) and compares baseline vs
  candidate, validating route/count/rot/frames/clocks/hud/profiling conditions;
  `--self-test` is part of the release gate. `scripts/vita_tools_check.sh` is a read-only
  host/console tool and plugin inventory (no tai config edits/downloads/reboots).
- Template option `-DGAME_PROFILING=ON` forwards `V2D_PROFILING=ON`, shows the built-in
  HUD toggled by SELECT (`KEY_TAB`) and logs `v2d_prof_log()` at exit.
  `[measured: v2d S18]`

## Sibling-game project and template workflow (S20)

- For a game project outside the library tree, copy the game template and pass
  `-DV2D_DIR=/path/to/v2d`. `v2d_add_vpk` sets `VITA_TITLEID` in the project cache, and
  `scripts/deploy.sh` reads the title from `$BUILD_DIR/CMakeCache.txt`: pass
  `BUILD_DIR=$PWD/build` when deploying a sibling project, otherwise it uses the
  library's `VITD00001` and uploads/launches the wrong app. `[measured: v2d S20]`
- Template deployment: first run `deploy.sh --no-build --vpk ... --log-wait=10 install`
  (promotes app dir/assets); later edits only need the fast loop (uploads `eboot.bin`),
  unless `APP_FILES` changed. `[measured: v2d S20]`
- A fresh template copy built with the getting-started commands
  (`cmake -S . -B build -G Ninja -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake
  -DV2D_DIR=... && cmake --build build && check_vpk.py`) produced a valid VPK with 0
  errors; use this as the smoke check for template/README edits. `[measured: v2d S20]`
- For repeatable autoplay/soak validation, model the run as separate build trees:
  `build-autoplay` (`SPACE_INVADERS_AUTOPLAY=ON`, `..._SECONDS=60`, `..._SHOTS=ON`),
  `build-soak` (300 s, shots OFF), `build-prof` (`GAME_PROFILING=ON`, autoplay 20 s,
  shots ON). Compile-time duration + deterministic seed makes the app exit cleanly and
  emit `GAME` lines without a human. Disable automatic screenshots for timing/soak
  runs: v2d `TakeScreenshot` blocks ~1.6 s and distorts fps averages (a 60 s run with
  four screenshots logged `fps=13.0` at t=2). `[measured: v2d S20]`
- For a sibling game's autoplay soak, poll `ux0:/data/<TITLE>/log.txt` over FTP until it
  contains `event=autoplay_done` and `shutdown: complete` (or use `deploy.sh
  --log-wait=<duration+5>`); keep the console awake (`screen on`, `nosleep on` commands
  to 1338) during long runs. `[measured: v2d S20]`

## Dual PSP/Vita build from one checkout (jungle cave port)

- Keep the PSP `Makefile` in the sample directory; add `vita/CMakeLists.txt` +
  `vita/CMakePresets.json` building the same `main.c` against v2d via `V2D_DIR` (cache or
  env, fatal error if unset). `V2D_BUILD_EXAMPLES OFF`, `V2D_BUILD_TESTS OFF`,
  `add_compile_definitions(V2D_VITA=1 V2D_TITLE_ID="${GAME_TITLE_ID}")` before
  `add_subdirectory`, target-scoped `CAVE_VITA=1`/`FRAMES`/`VSYNC`/options, link v2d plus
  the Sce stubs, `v2d_add_vpk`. Build dir `build-vita/` is covered by the repo's
  `build-*/` ignore. `[measured: psp_2d_jungle_cave]`
- Include paths: `-I <sample_dir>` (shared `vita_compat.h`), `-I <sample>/vita/include`
  (shadow platform headers such as `platforms/rlpsp_light2d.h`), the profile helper
  directory, and the generated audio header directory. Quoted includes resolve first in
  the including file's directory, so a shared header next to `main.c` cannot be shadowed
  by `-I` — guard its platform includes instead. `[measured: LL-130]`
- `deploy.sh` reads `VITA_TITLEID` from `$BUILD_DIR/CMakeCache.txt`: pass `BUILD_DIR`
  for a project outside the v2d tree; `install` first, fast loop after; separate build
  dirs per variant (e.g. title-shot and capture builds). `v2d_screenshot` (via
  `TakeScreenshot`) must run after `EndDrawing()`, blocks for readback and writes relative
  names to `v2d_user_dir()`. `[measured: fw 3.70]`
