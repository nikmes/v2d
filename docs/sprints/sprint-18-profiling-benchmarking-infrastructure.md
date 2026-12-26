# Sprint 18 — Profiling and benchmarking infrastructure for raylib builds

> Status: done (2026-12-26) · Depends on: S17 (v1.6.0) · Deliverable: opt-in in-library
> profiling spans + built-in HUD, extended raylib `bench_suite` variants/routes, device
> runner + report/compare tools, profiler/plugin detection and optional HUD workflows,
> template integration, hardware baseline, v1.7.0 release

## Goal

Turn the methodology in `docs/profiling-and-benchmarking.md` into ready-to-use
infrastructure for v2d/raylib builds on the PS Vita, working on the current **PCH-1000 fw
3.70** console without requiring 3.65-only tools or manual taiHEN edits:

- an opt-in, compile-out-able **in-library profiling API** with per-frame spans, a
  machine-readable `PROF` log line and a built-in `v2d_prof_draw_hud` overlay;
- **`bench_suite` variants** for release vs profiling/HUD builds and new feature routes
  (audio mixer/processors, input/gesture queries, load-time hashing/DEFLATE/Base64/files);
- **automation and analysis**: `scripts/bench_run.sh` (repeatable device runs via
  VitaCompanion), `tools/bench_report.py` (median/min/max + baseline/candidate compare),
  `scripts/profile_build.sh` (profiling and optional vitagprof builds),
  `scripts/vita_tools_check.sh` (read-only detection of VitaCompanion/psp2shell/udcd_uvc,
  optional ViBeS/Framecounter HUD plugins, psp2-tooling/vita-agent-use, vitagprof);
- optional **external HUD plugin support** (ViBeS / Framecounter) documented and detected
  read-only alongside the built-in HUD, with no automatic config edits, downloads or
  reboots;
- template/app usage (`V2D_PROFILING` option + HUD call), updated methodology/recipes/skill,
  hardware baseline and **v1.7.0** release.

## Scope / non-goals

- In scope: the profiling API and internal spans, profiling/HUD bench variants, three new
  bench workloads, runner/parser scripts, profiling build scripts (including optional
  vitagprof integration), read-only tool/plugin detection, optional ViBeS/Framecounter
  usage instructions, template integration, docs/lessons/recipes/skill, hardware
  validation and release v1.7.0.
- Non-goals: bundling or auto-downloading third-party plugin binaries (ViBeS is GPL-3.0,
  Framecounter has no licence file; users install their own), editing `ur0:tai/config.txt`
  or rebooting the console from scripts, 3.65-only psp2-tooling/vita-agent-use
  installation or Sony module distribution, GPU hardware counters not exposed by public
  GXM (Razor remains via psp2-tooling on 3.65), changing raylib API coverage (stays
  515/630, 115 absent; new functions are v2d native extensions), optimizing features in
  this sprint (this sprint builds the means to measure; optimizations follow).

## Baseline and verified survey (2026-12-26)

- Methodology doc exists (`docs/profiling-and-benchmarking.md`, commit `36eb6ba`) and
  recipe `vita-benchmark-and-bottleneck-measurement.md` documents `examples/bench_suite`
  (`v2d_bench` 444 MHz and `v2d_bench333` default), `BENCH` line format, clock/pacing
  probes, soaks and pitfalls.
- `examples/bench_suite` covers renderer routes only (bunnymark 1k/5k/10k/20k, rot0,
  shapes, text, blit opaque/alpha); no audio/input/load routes, no profiling build/HUD
  variant, no log parser or automated multi-run runner (only `scripts/deploy.sh` and
  manual FTP fetch).
- Library has `v2d_stats`/`v2d_audio_stats`/`v2d_memory_stats` counts, `frame N ms` log
  lines, but no span-timing API, no per-phase breakdown, no in-app HUD, and no CMake
  `V2D_PROFILING` option. `include/v2d.h` has 23 native extensions (documented public
  functions 562; raylib ledger 515/630, 115 absent).
- In-app time source available: `sceKernelGetProcessTimeWide()` (used by benchmark/audio
  cadence); platform code in `src/platform/vita/v2d_vita_window.c` owns
  `BeginDrawing`/`EndDrawing`; audio render/decode in `v2d_audio.c`; input update in
  `v2d_input.c` (now including S17 mouse/gestures/key repeat).
- Console/tooling state: PCH-1000 fw 3.70 at 192.168.0.109; VitaCompanion (FTP 1337/cmd
  1338), psp2shell, udcd_uvc kernel plugin, net_logging_mgr installed; `devtools/capture.sh`
  + ffmpeg available; `arm-vita-eabi-gprof` in VitaSDK; no psp2-tooling/vita-agent-use
  locally (3.65-only anyway); console FPS overlay occupies `(5..88,5..24)` in readbacks.
- Optional external tools (checked 2026-12-26): ViBeS
  (`Rinnegatamante/ViBeS`, GPL-3.0, taiHEN plugin, frametime/FPS charts, START+LEFT
  modes, START+RIGHT reset, homebrew needs no ioplus), Framecounter
  (`Rinnegatamante/Framecounter`, no licence file declared), PSVbench
  (`Electry/PSVbench`), vitagprof (`Aztorius/vita-gprof`, `-pg` + `libc_p.a` symlink +
  non-ASLR fself + `gprof_stop`), psp2-tooling (`Grarak/psp2-tooling`, GPL-3.0, fw 3.65
  DevKit/retail-cp + user-supplied Sony modules), vita-agent-use
  (`shoui520/vita-agent-use`, GPL-3.0, fw 3.65), Vita3K (structure only).
- Template `templates/v2d_game` has CMake options `V2D_DIR`, `GAME_TITLE_ID`, and embeds
  v2d via `add_subdirectory`; no profiling option/HUD example yet.
- Release gate (`scripts/check_release.sh`) runs host ctest (29), no-GL, API docs, ledger
  check, VPK checks (46) and frame invariants; `.gitignore` ignores `*.vpk`, `*.self`,
  `*.log`, `build/` (bench result dirs should be outside the tree or ignored).

## Pinned decisions (2026-12-26, D-062)

### S18-T0 — In-library profiling API, spans and built-in HUD

- Public API in `include/v2d.h` (native extensions; 6 new functions):
  ```c
  typedef enum V2dProfSpan {
      V2D_PROF_SPAN_FRAME = 0,
      V2D_PROF_SPAN_RECORD,
      V2D_PROF_SPAN_SUBMIT,
      V2D_PROF_SPAN_WAIT,
      V2D_PROF_SPAN_AUDIO_MIX,
      V2D_PROF_SPAN_AUDIO_DECODE,
      V2D_PROF_SPAN_INPUT,
      V2D_PROF_SPAN_COUNT
  } V2dProfSpan;
  typedef struct V2dProfSpanStats {
      unsigned int samples;
      unsigned int last_us;
      unsigned int avg_us;
      unsigned int min_us;
      unsigned int max_us;
  } V2dProfSpanStats;
  typedef struct V2dProfStats {
      unsigned int frame;
      int enabled;
      V2dProfSpanStats span[V2D_PROF_SPAN_COUNT];
  } V2dProfStats;
  void v2d_prof_begin(int span);
  void v2d_prof_end(int span);
  void v2d_prof_reset(void);
  void v2d_prof_get_stats(V2dProfStats *out);
  void v2d_prof_log(void);
  void v2d_prof_draw_hud(int x, int y);
  ```
  Macros for internal/app compile-out: `V2D_PROF_BEGIN(span)`/`V2D_PROF_END(span)` call
  `v2d_prof_begin/end` when the build defines `V2D_PROFILING=1`, otherwise expand to
  `((void)0)` (zero cost in release builds).
- CMake option `option(V2D_PROFILING "Enable built-in v2d profiling spans" OFF)`: when ON,
  compile v2d with `-DV2D_PROFILING=1` and propagate it `PUBLIC` so app macros are active;
  default off keeps release code identical to v1.6.0 except the always-exported no-op/API
  functions. New core `v2d_profiling.c` (always linked) implements thread-safe span
  accumulators:
  - one active interval per span (no nesting; `begin` stores start timestamp, `end` adds
    elapsed µs into atomic counters `samples`, `sum`, `min`, `max`, `last`); no
    allocation, locks or logging in `begin/end`; atomic updates allow audio/decode threads
    (`AUDIO_MIX`, `AUDIO_DECODE`) to be read safely by main (HUD/log).
  - time source: platform-neutral `v2d__prof_now_us()` (Vita
    `sceKernelGetProcessTimeWide`; host `clock_gettime(CLOCK_MONOTONIC)` in tests).
  - `v2d_prof_reset` zeroes accumulators and frame count; `v2d_prof_get_stats` copies
    `samples/avg(=sum/samples)/min/max/last` plus `frame` and `enabled` (build option);
    `v2d_prof_statistics` overflow-safe (64-bit sum, clamp to uint32 at output).
  - `v2d_prof_log()` emits one machine-readable line:
    `PROF frame=%u enabled=%d samples=%u total_us_avg=%u total_us_max=%u
    record_us_avg=%u record_us_max=%u submit_us_avg=%u submit_us_max=%u
    wait_us_avg=%u wait_us_max=%u audio_mix_us_avg=%u audio_mix_us_max=%u
    audio_decode_us_avg=%u audio_decode_us_max=%u input_us_avg=%u input_us_max=%u
    build=%s` (all values available even when `enabled=0`; samples=FRAME samples).
  - `v2d_prof_draw_hud(x,y)` draws a compact overlay inside the current frame using only
    existing raylib draw calls: background rectangle, `FPS`, frame/record/submit/wait ms
    (avg/max), audio mix avg/max, input avg, `PROF ON/OFF`; no allocation/logging; must
    be called between `BeginDrawing`/`EndDrawing`; documented as a dev/profiling tool
    (overlay adds draw calls, excluded from Grade A timed spans). No visual test on host;
    hardware screenshot verifies.
- Instrumentation points (compiled only with `V2D_PROFILING=1`):
  - `FRAME`: `BeginDrawing` entry → `EndDrawing` return (increments frame count on end).
  - `RECORD`: `BeginDrawing` entry → start of submit/flush in `EndDrawing`.
  - `SUBMIT`: submit/flush scene + display queue enqueue in `EndDrawing` (excludes pacing
    wait).
  - `WAIT`: pacing/vblank wait portion in `EndDrawing`.
  - `AUDIO_MIX`: `v2d__audio_render` (stream callback fill + sync + mixer render).
  - `AUDIO_DECODE`: `v2d__audio_music_service` decode service.
  - `INPUT`: `v2d__input_update` (snapshot, key repeat/char, mouse, gestures).
  - Spans are placed around existing statements without changing draw/pacing behavior;
    release build (OFF) must keep all existing golden tests and frame invariants
    bit-identical.
- Host tests: new `tests/test_profiling.c` covering begin/end accumulation, samples/avg/
min/max/last, reset, multi-span overlap, disabled-build behavior (`enabled=0` / macro
no-op), log line parsing regex, stats copy/null safety; `V2D_PROFILING=ON` host preset
build tested too (e.g. optional `build/host-prof` verification or test compiled with
instrumentation? pin: host config option ON builds `test_profiling` with spans active and
existing tests pass). Expected host tests 30 (one new test).

### S18-T1 — `examples/bench_suite`: variants, HUD, feature routes

- Preserve existing release targets `v2d_bench` (BENCH_SET_CLOCKS=1 444/222/222/166) and
  `v2d_bench333` (BENCH_SET_CLOCKS=0 default) and all existing routes/BENCH keys. Default
  build still produces 46 VPKs.
- Add `BENCH_HUD` compile define (default 0); when `V2D_PROFILING=ON` also build two HUD
  variants `v2d_bench_prof` (444) and `v2d_bench_prof333` (default) with `BENCH_HUD=1`.
  HUD drawn at origin `(96, 8)` (clear of the console FPS overlay `(5..88,5..24)`) after
  the route draw span (`d1`) and before `EndDrawing`, so `draw_avg_us` excludes HUD cost
  while `cpu_avg_us`/wall include it; `BENCH route` line adds `hud=%d profiling=%d`.
  At start of each window call `v2d_prof_reset()` (if profiling) and at window end call
  `v2d_prof_log()` so logs carry one `PROF` line per route/window (when OFF,
  `enabled=0`).
- New workloads (all log machine-readable lines; exact routes):
  - **`audio_mix` route:** initializes audio device if needed; creates a set of loaded
    sounds (aliases/short loops) plus a 16-bit/48 kHz push `AudioStream` and a float mono
    callback stream, attaches a stream processor and a mixed processor, plays them for
    the 60+300-frame window, then logs `BENCH route=audio_mix count=<voices> ...` with
    audio stat deltas over the window: `mix_avg_us`, `mix_max_us`, `xruns`,
    `stream_underruns`, `clipped` (plus existing draw/cpu/fps fields; audio loaded before
    warm-up, stopped/unloaded and device closed after the route). Must sustain 0
    xruns/underruns/clipped on hardware with a lightly loaded mixer; records this route as
    a feature benchmark, not a replacement for the audio soaks.
  - **`input_queries` route:** inside `route_draw`, performs a fixed loop (e.g. 1000
    iterations) of input/gesture/mouse/key-name queries (`GetMousePosition`,
    `IsMouseButtonDown`, `GetGestureDetected`, `IsKeyDown`, `GetKeyName(KEY_SPACE)`) to
    exercise the S17 per-frame API path; logs `BENCH route=input_queries count=1000 ...`
    (draw_avg/cpu/wall/fps). Label as a query microbenchmark, not hardware input latency.
  - **`core_load` one-shot (outside frame windows):** timed with
    `sceKernelGetProcessTimeWide` (10 iterations each, warm-up first): CRC32/MD5/SHA1/
    SHA256 over 64 KiB, `CompressData`/`DecompressData` 64 KiB, Base64 encode/decode
    64 KiB, `LoadDirectoryFiles`/`UnloadDirectoryFiles` on an app0 directory, load/save
    64 KiB file on ux0, `ExportDataAsCode`; logs
    `BENCH load op=<name> bytes=<n> iter=10 avg_us=<u> min_us=<u> max_us=<u>` and checks
    data roundtrip equality (logs `BENCH loadcheck ok=1`).
- Log wait for a full suite becomes longer (~renderer 8 windows ≈ 54 s + audio/input
  ≈ 12 s + probes/load ≈ few s); scripts default `--log-wait` updated to 180 s (full suite ~2.5 min at 333 MHz).

### S18-T2 — Device runner and report/compare tools

- **`scripts/bench_run.sh`**:
  - Options: `--variant release|release333|prof|prof333` (maps to the bench VPK; default
    `release333`) or `--vpk PATH`; `--repeats N` (default 3); `--log-wait S` (default
    110); `--out DIR` (default `/tmp/v2d-bench/<UTC timestamp>`); `--install` (use
    `deploy.sh install` for the first run); `--no-build` (do not configure/build); uses
    existing `scripts/deploy.sh` to quit/upload/launch/fetch logs (same console target
    defaults, preflight, core-dump check); saves per-run raw logs + `meta.txt` (variant,
    VPK path/sha256, date, repeat, deploy output) under `--out`; exits non-zero if any
    run fails/deploy crashes; never sends VitaCompanion `destroy`/`reboot`; `--help`.
  - It may run `cmake --preset vita`/build unless `--no-build`; for prof variants it
    expects a profiling build (`build/vita-prof` from `profile_build.sh`) and errors with
    guidance if the VPK is missing.
- **`tools/bench_report.py`** (Python 3 stdlib only, `--self-test` fixture):
  - Parses `BENCH probe`, `BENCH pacing`, `BENCH route=...`, `BENCH load ...`, `BENCH
    final` and `PROF ...` lines from one or more log files; groups runs (multiple logs
    from repeats) and computes median/min/max per route metric (`draw_avg_us`,
    `cpu_avg_us`, `cpu_max_us`, `wall_avg_ms`, `fps`, counters) and per load op; prints
    markdown/table or JSON/CSV (`--format`, `--out`).
  - Comparison mode `--baseline FILE... --candidate FILE...` (or `--compare-dirs`
    baseline_dir candidate_dir): verifies identical route sets/counts/rot and compatible
    clock/profiling/hud conditions; exits with error on mismatches; reports per-route
    deltas and ratios with median + range; flags build/clocks differences; never
    silently compares mismatched conditions.
  - `--self-test` runs a built-in fixture covering medians, comparison, mismatch
    detection and parse errors; also add a small fixture `tests/fixtures/bench_sample.log`
    or inline strings; update `scripts/check_release.sh` to run `bench_report.py
    --self-test` so parser regressions fail the gate.
- Keep raw results outside version control (`/tmp/v2d-bench/...` default; `bench-results/`
  added to `.gitignore` if used).

### S18-T3 — Profiling builds, profiler hooks and optional tool/HUD detection

- **`scripts/profile_build.sh`**:
  - Configures/builds a separate profiling tree `build/vita-prof` with
    `-DV2D_PROFILING=ON` (same Release flags/toolchain as `vita` preset), producing
    `v2d_bench_prof`/`v2d_bench_prof333` and profiling variants of the template/example
    targets as needed; does not modify `build/vita` or default release artifacts.
  - Optional `--gprof`: best-effort vitagprof build in `build/vita-gprof` with CMake
    `V2D_VITAGPROF=ON` (adds `-pg` compile/link, links `libvitagprof`, calls
    `gprof_stop("ux0:/data/VITD00001/gmon.out", 1)` at clean exit in bench main, and
    creates a non-ASLR SELF via `vita-make-fself -na`/equivalent); checks
    `$VITASDK/arm-vita-eabi/include/vitagprof.h` and `libvitagprof.a`; prints build
    instructions if missing; `--link-libc-p` explicitly creates the `libc_p.a`→`libc.a`
    symlink only when requested (never silently modifies the SDK); output VPK/ELF paths
    printed.
  - Optional `--gprof-report`: fetch `ux0:/data/VITD00001/gmon.out` via FTP and run
    `arm-vita-eabi-gprof` with the matching unstripped ELF (hash/size printed); document
    using the `vita-port` skill's `vita_hot_order.py` with PC-sample profiles when using
    psp2-tooling/Vita3K.
- **`scripts/vita_tools_check.sh`** (read-only; never edits `config.txt`, downloads or
  reboots):
  - Host checks: `VITASDK`, `arm-vita-eabi-gprof`, `ffmpeg`, python3, `/dev/video0` UVC
    capture availability, `psp2-tooling`/`vita-agent-use` commands or directories (and
    notes they require fw 3.65 + user-supplied Sony modules), `vitagprof` headers/libs,
    `bench_report.py --self-test`.
  - Console checks (over the existing VitaCompanion FTP/command ports, preflight like
    deploy script): read `ur0:/tai/config.txt` if reachable and report whether
    VitaCompanion, psp2shell, udcd_uvc, net_logging_mgr and optional HUD plugins
    (case-insensitive `vibes`, `framecounter`, `fps` entries) are listed; report
    firmware/tool compatibility note (3.65-only psp2-tooling/vita-agent-use); print a
    concise status table and next-step instructions for missing optional items; exit
    non-zero only if the console preflight fails (or `--host-only`).
  - Optional external HUD support: document manual ViBeS and Framecounter setup (download
    official release, copy `.suprx` to `ux0:tai`/`ur0:tai`, add `*ALL` or title section,
    reboot manually, ViBeS hotkeys START+LEFT / START+RIGHT; homebrew needs no ioplus;
    licence caveat for Framecounter) in the methodology/recipe. Scripts do not install or
    redistribute plugin binaries; built-in `v2d_prof_draw_hud` is the default HUD for
    fw 3.70 and profiling builds.
- **Template integration** (`templates/v2d_game`): add `GAME_PROFILING` CMake option
  (default OFF; forwards `V2D_PROFILING=ON` before `add_subdirectory` and defines
  `GAME_PROFILING=1`); `src/main.c` example draws `v2d_prof_draw_hud` and logs
  `v2d_prof_log()` at close when built with `GAME_PROFILING=1`, toggled with a mapped key
  (e.g. SELECT/TAB or F1? pin: `KEY_TAB` since SELECT maps there; no impact when OFF);
  README documents enabling profiling in any raylib/v2d build.

### S18-T4–T6 — Docs, hardware baseline, release v1.7.0

- Docs: update `docs/profiling-and-benchmarking.md` with implemented commands/variants/
  scripts/HUD/tool-check output and hardware baseline results; update recipe
  `vita-benchmark-and-bottleneck-measurement.md`; add recipe
  `vita-profiling-and-hud-workflow.md` (profiling API/HUD/bench runner/gprof/tool check);
  update `docs/api.md` native extension rows (6 new functions + 3 types; documented public
  functions 562 → 568; ledger v2d extensions 23 → 29, raylib counts unchanged), ledger
  regenerated, README/index/sprints README; template README; lessons LL-094+ and skill
  refs (`profiling-and-benchmarking`, `toolchain-and-deploy`, `release-and-publish`),
  `install_skill.sh` diff empty.
- Hardware verification (PCH-1000 fw 3.70):
  - Build release and profiling variants; `scripts/vita_tools_check.sh` output recorded.
  - Run `scripts/bench_run.sh --variant release333 --repeats 3` (and optionally release
    444) on the console; `tools/bench_report.py` produces median/range; verify audio_mix
    route has 0 xruns/underruns/clipped; verify core_load roundtrip checks pass; verify
    input_queries route logs.
  - Run profiling/HUD variant (e.g. `prof333`): verify `PROF` lines per window, HUD
    screenshot via in-app TakeScreenshot/udcd capture showing it clear of the FPS overlay
    at `(96,8)`, clean shutdown.
  - Measure instrumentation/HUD overhead: same route release vs profiling build
    (draw_avg/cpu/wall deltas) and HUD on vs HUD off (prof variant vs release build) with
    ≥3 repeats; record in release notes/methodology as measured, with Grade labels.
  - Optional vitagprof run if `--gprof` can be built on the console/workstation; if not
    verified, record the exact blocker (missing libvitagprof etc.) as unverified/manual.
  - Confirm no new core dumps and `shutdown: complete`.
- Release v1.7.0: version bump `include/v2d.h` and `CMakeLists.txt`; `docs/release-notes-v1.7.md`;
  design D-062 pinned / D-063 results; plan/README/index; lessons/recipes/skill;
  `scripts/check_release.sh` green (host tests 30, bench_report self-test, VPK 46,
  no-GL, API docs 568, ledger 515/630 unchanged except extension count 29); commit and
  annotated tag `v1.7`.

## Implementation readiness review (2026-12-26)

Checked against tree `8911e93` (v1.6.0 + S18 plan + methodology `36eb6ba`):
- **API/header:** profiling API adds 6 native extensions to `include/v2d.h` (29 total);
  `check_api_docs` requires rows/notes in `docs/api.md` (documented public functions
  568), raylib ledger stays 515/630 and 115 absent. `V2D_PROFILING` CMake option is OFF
  by default and propagates `-DV2D_PROFILING=1` to consumers; internal macros compile to
  `((void)0)` when OFF. Host time source `clock_gettime(CLOCK_MONOTONIC)` vs Vita
  `sceKernelGetProcessTimeWide`; atomics used for cross-thread audio/decode spans.
- **Host test link isolation:** `v2d_prof_draw_hud` pulls raylib draw/font/format symbols;
  splitting it into `v2d_profiling_hud.c` keeps `test_profiling` linking only the core
  profiling/timer objects (no window/font stubs needed).
- **Instrumentation placement:** `src/platform/vita/v2d_vita_window.c` BeginDrawing/
  EndDrawing is the only frame-loop owner, so FRAME/RECORD/SUBMIT/WAIT spans live there
  (`WAIT` = `v2d__gxm_begin`, `SUBMIT` = `v2d__gxm_end`, `RECORD` = between BeginDrawing
  return and EndDrawing entry). Audio spans wrap `v2d__audio_render` and
  `v2d__audio_music_service`; input wraps `v2d__input_update` (all S17 key repeat/mouse/
  gesture work included). Release build without `V2D_PROFILING` keeps no span calls.
- **Bench suite:** existing target names build both clock variants; profiling targets are
  added only under `V2D_PROFILING` in a separate `build/vita-prof` tree (default gate
  VPK count stays 46). Audio route must init/close audio device around the route and log
  stats before `CloseAudioDevice`; load-time `core_load` runs outside frame windows;
  HUD drawing is placed outside the `d0..d1` draw span and HUD screenshot only during
  warm-up (blocking readback would otherwise distort timing). Full suite measured ~95-105 s
  at 333 MHz, so runner waits are polling-based (no fixed unnecessary 180 s sleep).
- **Tooling environment:** host has Python3/ffmpeg/VitaSDK/arm-vita-eabi-gprof; `udcd_uvc`
  installed on console but `/dev/video0` absent (HUD evidence uses in-app warm-up
  `bench_hud.png`), `vitagprof` not installed (missing-lib path prints setup
  instructions), psp2-tooling/vita-agent-use are 3.65-only and unavailable on fw 3.70;
  ViBeS/Framecounter are optional user-managed plugins, so `vita_tools_check.sh` is
  read-only and built-in HUD is the default.

## Tasks

| Id | Task | Acceptance | Status |
|---|---|---|---|
| S18-T0 | In-library profiling API + spans (`v2d_prof_*`, `V2D_PROF_*` macros, `V2D_PROFILING` CMake option, built-in HUD) | host `test_profiling` + existing tests green (30/30); OFF build zero internal span calls; spans record FRAME/RECORD/SUBMIT/WAIT/AUDIO_MIX/AUDIO_DECODE/INPUT; `PROF` log line; HUD hardware-verified | done — `v2d_profiling.c`/`v2d_profiling_hud.c` + 6 functions/3 types in `v2d.h`; atomic accumulators, no alloc/lock/log in spans; CMake option propagates PUBLIC define; HUD split object for host linking; host 30/30 default and `V2D_PROFILING=ON` 30/30; hardware `PROF enabled=1` lines with all spans, `bench_hud.png` 960×544 verified |
| S18-T1 | `bench_suite` variants/HUD + new routes (`audio_mix`, `input_queries`, `core_load` BENCH load lines) | release variants unchanged (46 VPKs default); profiling build adds HUD variants; all routes log valid BENCH/PROF lines and roundtrip checks | done — release `v2d_bench`/`v2d_bench333` unchanged (46 default VPKs); profiling build adds `v2d_bench_prof`/`v2d_bench_prof333` (HUD at 96,8) and spans-only bench VPKs; `audio_mix` logs mix 1329/1599 µs with 0 xruns/underruns/clipped; `input_queries` draw 307 µs; 12 `BENCH load` ops + `loadcheck ok=1`; `PROF` per window; HUD screenshot during warm-up |
| S18-T2 | `scripts/bench_run.sh` device runner + `tools/bench_report.py` summary/compare/self-test + check_release hook | runner saves repeated logs/meta, handles console loop safely; report computes medians/ranges, compares conditions and rejects mismatches; self-test passes | done — runner uses deploy.sh --log-wait 0 + changed-log/shutdown polling, `.deploy.txt`, `run-N.log`+meta, variants/VPK/repeats/out/install; report parses BENCH/PROF, median/min/max table/JSON/CSV, condition-validated compare, ignores empty logs; `--self-test` green in check_release; 3-repeat release333 + prof runs completed |
| S18-T3 | `scripts/profile_build.sh` (profiling/vitagprof builds), `scripts/vita_tools_check.sh`, template `GAME_PROFILING` + HUD integration, optional ViBeS/Framecounter docs/detection | profiling build in `build/vita-prof`; tools check read-only output lists installed/optional tools; template profiling build compiles and HUD works; no config edits/reboots | done — profile_build builds `build/vita-prof` VPKs (`examples/bench_suite/<name>.vpk` target paths) + optional `--gprof`/`--gprof-report`/`--link-libc-p` (missing vitagprof prints setup instructions; path build-unverified); tool check read-only output recorded (Framecounter listed in tai config, ViBeS absent, vitagprof missing, udcd `/dev/video0` absent, 3.65-only notes); template `-DGAME_PROFILING=ON` VPK valid |
| S18-T4 | Docs/API/ledger/skill updates (methodology, recipes, api extensions 568, ledger v2d extensions 29, README/index, template README, LL/recipe/skill) | `check_api_docs`/ledger check green; docs consistent; skill installed diff empty | done — methodology S18 section + baseline table, recipe `vita-profiling-and-hud-workflow.md`, benchmark recipe updated, api native extensions 29 / documented 568, ledger extensions 29 (raylib 515/630 unchanged), plan/README/index/sprints README, LL-094..LL-098, skill refs updated+installed (diff empty) |
| S18-T5 | Hardware validation on PCH-1000 fw 3.70: repeated bench runs + report, profiling/HUD run + screenshot, overhead measurement, tools check, optional gprof check | recorded logs/report/medians, 0 audio errors, clean shutdown, HUD screenshot 960×544, overhead numbers with Grade labels, blockers for unverified optional tools | done — release333 ×3 + spans-only ×3 + spans+HUD ×3 completed with clean shutdown, 0 xruns/underruns/clipped, `loadcheck ok=1`; PROF spans recorded; spans CPU overhead ≤~2.5%, HUD ~0.48-0.55 ms/frame (Grade D, 5k fps 59.7→59.0); `bench_hud.png` 960×544; `vita_tools_check.sh` full output; vitagprof missing (setup hint; gprof path unverified), 3.65 tools unavailable on fw 3.70 |
| S18-T6 | Release v1.7.0: version bump, release notes, D-063 results, `check_release.sh`, tag `v1.7` | `check_release.sh` green; tag on verified tree; skill diff empty; docs current | done — v1.7.0, `docs/release-notes-v1.7.md`, D-063, LL-094..LL-098, recipe, skill refs installed, `check_release.sh` green (30 tests, bench self-test, 46 default VPKs), annotated tag `v1.7` |

## Implementation order

1. **S18-T0** profiling API + spans + host tests (small, isolated, enables everything).
2. **S18-T1** bench suite routes/variants/HUD and `PROF` logs.
3. **S18-T2** runner + report/compare tooling (`check_release` self-test).
4. **S18-T3** profiling build/gprof hooks + read-only tools check + template/optional HUD docs.
5. **S18-T4** docs update; **S18-T5** hardware validation/baseline; **S18-T6** v1.7.0 release.

## Exit criteria

- [x] `V2D_PROFILING=ON` builds record all seven spans with zero release cost when OFF;
      `v2d_prof_log()` and `v2d_prof_draw_hud()` work in a raylib/v2d build on hardware.
- [x] `bench_suite` covers renderer + audio_mix + input_queries + core_load workloads;
      release build remains default 46 VPKs; profiling build adds HUD variants.
- [x] `scripts/bench_run.sh` + `tools/bench_report.py` produce repeatable 3-run
      median/range reports and baseline-vs-candidate comparisons with mismatch
      validation; self-test runs in `check_release.sh`.
- [x] `scripts/vita_tools_check.sh` reports host/console tools and optional ViBeS/
      Framecounter/psp2-tooling/vita-agent-use status read-only; no config edits/reboots.
- [x] Hardware validation on PCH-1000 fw 3.70 with recorded logs/HUD screenshot/overhead
      numbers; optional gprof/vitagprof status recorded honestly (verified or blocked).
- [x] v1.7.0 release: release notes, api 568 / ledger extensions 29, D-062/D-063,
      plan/README/index/template, LL/recipe/skill installed, `check_release.sh` green,
      annotated tag `v1.7`.

## Lessons and recipes

- LL entries for compile-out profiling spans and thread-safe atomics, HUD placement vs
  console FPS overlay and its cost grade, bench suite workload isolation (audio device
  lifecycle, load-time vs frame-time), runner/parser condition validation (never compare
  mismatched clocks/routes/builds), optional third-party plugin/3.65 tool boundaries
  (no config edits/reboots, licence caveats), vitagprof `-pg`/no-ASLR constraints.
- Recipe `vita-profiling-and-hud-workflow.md` (enable profiling in a raylib/v2d build,
  built-in HUD, run bench + report/compare, profiling/gprof builds, external HUD/tool
  detection); update `docs/recipes/vita-benchmark-and-bottleneck-measurement.md` and
  `docs/recipes/README.md`.
- Skill: update `references/profiling-and-benchmarking.md`,
  `references/toolchain-and-deploy.md`, `references/release-and-publish.md`; re-run
  `scripts/install_skill.sh`, verify diff empty.

## Notes

- Created from the methodology commit `36eb6ba`, current `examples/bench_suite`, v2d
  window/audio/input layers, `templates/v2d_game`, and the checked tool/plugin catalog;
  no implementation started.
- External HUD plugins (ViBeS GPL-3.0, Framecounter no licence file) and 3.65-only tools
  (psp2-tooling, vita-agent-use) are optional user-managed; the built-in HUD and in-app
  profiling spans are the supported path on the current fw 3.70 console.
- Expected docs counts after implementation: host tests 30, documented public functions
  568 (562 + 6 `v2d_prof_*`), v2d extensions ledger 29, raylib ledger unchanged
  (515/630, 115 absent), default VPK 46 (profiling build adds bench HUD variants).
- Implementation notes/deviation: `WAIT` wraps `v2d__gxm_begin` (~40 µs measured) while
  display-queue pacing backpressure lands in `SUBMIT` (`v2d__gxm_end`); documented in
  api/methodology/LL-098 rather than splitting gxm_end. Host `bench_run.sh` deploy logs use
  `.deploy.txt` and `bench_report.py` ignores BENCH/PROF-free logs (initially `.deploy.log`
  matched the `run-*.log` glob). Framecounter is actually installed on the test console
  (`ur0:tai/Framecounter.suprx`), detected read-only by `vita_tools_check.sh`; ViBeS not
  installed; vitagprof gprof path unverified (not installed); udcd `/dev/video0` absent on
  workspace so HUD evidence came from in-app warm-up screenshot `bench_hud.png`.
