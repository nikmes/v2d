# Profiling and HUD workflow for v2d / raylib builds

**When** you want frame spans, a built-in HUD, repeatable benchmark runs and
baseline/candidate comparison for a v2d or raylib-style build on a physical PS Vita
(including the current PCH-1000 fw 3.70 console). Companion to
[profiling-and-benchmarking.md](../profiling-and-benchmarking.md).

**Prerequisites** — VitaSDK, VitaCompanion FTP 1337/cmd 1338, `python3`, optional
`arm-vita-eabi-gprof`/`vitagprof`, optional udcd_uvc/ffmpeg for visual capture. No 3.65-only
tool or taiHEN config edit is required for the default workflow.

## Steps

1. **Enable profiling in your app/build**
   - CMake: `-DV2D_PROFILING=ON` (template: `-DGAME_PROFILING=ON`, which forwards
     `V2D_PROFILING=ON` and defines `GAME_PROFILING=1`). The option propagates
     `-DV2D_PROFILING=1` publicly so `V2D_PROF_BEGIN/END` macros are active; OFF builds
     compile internal spans out (`enabled=0` in stats/log).
   - Code: `#include <v2d.h>`; call `v2d_prof_draw_hud(96, 8)` inside
     `BeginDrawing..EndDrawing` (toggle with `IsKeyPressed(KEY_TAB)`, e.g. template);
     call `v2d_prof_log()` at exit/end of a measurement window. Custom app spans:
     `V2D_PROF_BEGIN(V2D_PROF_SPAN_*)` / `V2D_PROF_END(...)` (available spans:
     FRAME, RECORD, SUBMIT, WAIT, AUDIO_MIX, AUDIO_DECODE, INPUT; direct
     `v2d_prof_begin/end` work even in OFF builds for testing).
   - `v2d_prof_reset()` clears accumulators; `v2d_prof_get_stats(&st)` returns
     `samples/avg/min/max/last` per span, `frame`, `enabled`.
2. **Build profiling bench variants**
   ```sh
   export VITASDK=/home/psvita/vitasdk
   ./scripts/profile_build.sh          # separate build/vita-prof (V2D_PROFILING=ON)
   ```
   Produces `build/vita-prof/examples/bench_suite/v2d_bench_prof333.vpk` and
   `v2d_bench_prof.vpk` (HUD + spans, default clocks / 444 MHz), plus regular
   `v2d_bench333.vpk`/`v2d_bench.vpk` in the same tree (spans, no HUD) for isolating
   overhead. The release tree `build/vita` is untouched.
3. **Run repeatable device runs**
   ```sh
   ./scripts/bench_run.sh --no-build --variant release333 --repeats 3 \
       --out /tmp/v2d-bench/release333
   # first install on a fresh console: add --install
   ```
   Uses `deploy.sh` for quit/upload/launch, polls the device log until
   `shutdown: complete`, saves `run-N.log` + `meta.txt` (variant, VPK sha256, title ID),
   and never sends `destroy`/`reboot`. Default `--log-wait` is 180 s (full suite takes
   ~104 s at 333 MHz). Variants: `release`, `release333`, `prof`, `prof333`, or `--vpk`.
4. **Summarize / compare**
   ```sh
   python3 tools/bench_report.py /tmp/v2d-bench/release333/run-*.log
   python3 tools/bench_report.py --baseline /tmp/v2d-bench/release333/run-*.log \
       --candidate /tmp/v2d-bench/prof333/run-*.log --allow-condition-differences
   python3 tools/bench_report.py --self-test   # also run by scripts/check_release.sh
   ```
   Reports median/min/max per route/load op (table/json/csv); comparison mode verifies
   matching route set/count/rot/frames/capped/clocks/hud/profiling and exits non-zero on
   mismatch unless `--allow-condition-differences` (use the flag only when the difference
   is the thing being measured, e.g. HUD overhead).
5. **HUD and external plugins**
   - Built-in HUD is drawn at `(96, 8)` to stay clear of the console FPS plugin overlay
     `(5..88,5..24)`; it adds raylib draw calls, so treat it as Grade D/dev and exclude it
     from Grade A timing. HUD bench variants capture `bench_hud.png` during warm-up.
   - Optional external HUDs (ViBeS GPL-3.0, Framecounter; user-managed, manual install +
     tai config edit + reboot, never redistributed/auto-installed) are detected read-only:
     `./scripts/vita_tools_check.sh` (also checks VitaCompanion, psp2shell, udcd_uvc,
     psp2-tooling/vita-agent-use 3.65 notes, vitagprof, ffmpeg/`/dev/video0`).
6. **Optional vitagprof function profile** (in-app gprof, no kernel plugin)
   ```sh
   # install Aztorius/vita-gprof into $VITASDK first; --link-libc-p creates libc_p.a -> libc.a
   ./scripts/profile_build.sh --gprof --link-libc-p   # build/vita-gprof, -pg + NOASLR
   ./scripts/bench_run.sh --no-build --variant prof333 \
       --vpk build/vita-gprof/examples/bench_suite/v2d_bench_prof333.vpk --repeats 1
   ./scripts/profile_build.sh --gprof-report           # ux0:/data/VITD00001/gmon.out + gprof
   ```
   Profiling build is Grade C only (never quote its timing); ELF must match the run;
   clean exit writes `gmon.out` via `gprof_stop`.
7. **3.65-only tools**: `psp2-tooling` (DevKit/retail-cp CPU/GPU Razor, breakpoints, core
   dumps) and `vita-agent-use` are detected/explained by `vita_tools_check.sh` but not
   usable on the fw 3.70 test unit; they need a 3.65 DevKit/retail-cp setup and the user's
   own decrypted Sony modules.

## Verify

- `ctest --preset host` 30/30 incl. `test_profiling`; `python3 tools/bench_report.py
  --self-test`; `scripts/check_release.sh` green (46 default VPKs; profiling variants live
  in `build/vita-prof`).
- Hardware: `bench_run.sh --variant release333 --repeats 3` logs 10 `BENCH route` lines +
  `BENCH load` ops + `BENCH loadcheck ok=1` + `BENCH final` + `shutdown: complete`;
  audio_mix route logs 0 xruns/underruns/clipped.
- Profiling/HUD build: `PROF frame=... enabled=1 samples=300 ...` lines per window with
  non-zero record/submit/wait/input/audio spans; `ux0:data/<TITLE>/bench_hud.png` 960×544
  showing the HUD; HUD clear of `(5..88,5..24)`.

## Pitfalls

- HUD/overlay draw calls alter `cpu_avg`/wall; only `draw_avg_us` (measured before HUD)
  excludes it. Never compare HUD vs non-HUD as a library optimization.
- Profiling build (`V2D_PROFILING=ON`) has span overhead; measure release vs profiling
  intentionally and label grades; never mix clock variants.
- `TakeScreenshot`/readback blocks ~1.6 s; bench HUD screenshot happens only in warm-up
  before the measured window, never inside timed frames.
- `--install` launches once before the measured loop; on a fresh console it is only for
  registering the app directory.
- `arm-vita-eabi-gprof` needs the matching unstripped ELF; vitagprof requires `-pg`,
  `libc_p.a`, non-ASLR SELF and an explicit `gprof_stop` (the bench example does this).
- External plugins and 3.65 tools are optional; do not edit tai config or reboot the
  console from scripts, and never redistribute Sony modules or unlicensed plugin binaries.
