# Profiling and benchmarking methodology (PS Vita / v2d)

Purpose: produce performance claims we can defend on a physical PS Vita, choose the right
tool for each question, and avoid the measurement traps that already cost time in this
project (see `lessons-learned.md`, `hardware.md`, `release-notes-*.md` and the `vita-port`
measurement notes).

Rules that never change:

- **Emulator answers structure, hardware gives the numbers.** Vita3K is useful for pixel
  assertions, draw counts and boot/regression structure, never for timing.
- **Record the full condition next to every number:** device model, firmware, clocks
  (`scePowerGet*` raw/readback), build id, route/workload, frame count, clock-change mode
  and whether an FPS/plugin overlay was active.
- **Measure before changing.** Write down the question, mechanism and acceptance threshold
  before touching code; keep rejected experiments.
- **Correctness first.** A faster wrong frame is not a result; run host tests, hardware PASS
  checks and new core-dump check for every candidate change.

## 1. Metric definitions

| Metric | Definition / where it comes from | Use |
|---|---|---|
| `draw_avg_us` (CPU record time) | `BeginDrawing` → after route draw calls, before `EndDrawing` (`bench_suite` `d1-d0`) | Primary CPU-headroom metric; independent of 60 Hz pacing |
| `cpu_avg_us` | `BeginDrawing` start → `EndDrawing` end, includes submit/queue | CPU+submit cost; under capped pacing it includes the pacing wait |
| `wall_avg_ms`, `fps` | frame start to next frame start at `SetTargetFPS(60)`/vblank 1 | Shipped frame rate; capped 60 hides headroom |
| `draws`, `vertices`, `tex_sw`, `prog_sw`, `tex_live`, `tex_bytes` | `v2d_stats` deltas / `BENCH` line | Explain CPU/fill changes; a win with more switches is suspicious |
| Pool counters | `v2d_memory_stats`: CDRAM/MAIN used/total; `v2d_texture_get_stats` | Leaks, peak pressure, fragmentation |
| Audio `mix_us_avg/max` | per 512-frame buffer render time vs 10.67 ms grain budget (`V2dAudioStats`) | Mixer CPU cost |
| Audio `xruns`, `underruns`, `clipped`, `output_errors` | stats + close log | Correctness under load; zero is the target |
| Audio cadence `late(>12ms)`, `max_gap_us` | `v2d_vita_audio.c` submission cadence log | Scheduling/crackle diagnosis, not render time |
| Load-time metrics | scoped `sceKernelGetProcessTimeWide()` around shader compile, decode, upload, directory/hash/DEFLATE | Keep out of frame accounts; report separately |

## 2. PS Vita tool and plugin catalog

Checked 2026-12-26. Firmware compatibility is the main filter: the test console is a
**PCH-1000 on firmware 3.70**, so 3.65-only tools are not usable on it.

| Tool / source | Kind & licence | Requirements / firmware | What it gives | Limits / status on our console |
|---|---|---|---|---|
| **v2d built-in instrumentation** (`examples/bench_suite`, `audio_soak`, `stress_soak`, `v2d_stats`, `v2d_audio_stats`, `v2d_memory_stats`, `frame N ms` logs, clock probe) | In-app logs/timers (v2d) | None beyond a working VPK; any HENkaku firmware | Repeatable `BENCH` routes (warm-up 60 + 300 frames), route deltas, pool/memory stats, audio/soak counters, clock readback | Primary tool on fw 3.70; covers renderer/audio paths, not every new feature yet (no dedicated gesture/mouse/file routes) |
| **VitaCompanion** | FTP 1337 + command 1338 plugin | Installed on test console (ur0:tai) | Install/launch/quit apps, upload VPK/eboot, fetch logs, crash-dump count | Deploy/evidence loop only; no profiling |
| **psp2shell** | Shell/file/log plugin | Installed on test console (psp2shell_k/m) | Console shell, file inspection/log access | Debug/ops helper; no timing |
| **udcd_uvc** (`xerpi/vita-udcd-uvc`) + local `devtools/capture.sh` / `ffmpeg` | USB UVC kernel plugin (no licence declared in repo; check before redistribution) | Installed (`ur0:tai/udcd_uvc.skprx`); USB cable to PC `/dev/video0` | 960×544@30/<60 fps screen stream; `capture.sh` grabs a PNG and reports colour sanity | Visual/frame-pacing verification and screenshots; USB/ffmpeg latency/drops make it **unusable for microsecond timing** |
| **ViBeS** (`Rinnegatamante/ViBeS`, GPL-3.0) | taiHEN plugin, frametime/FPS charts | Firmware-independent plugin install (needs tai config edit/reboot; not installed on the test console); homebrew needs no extra modules, commercial titles need ioplus/rePatch | Real-time frametime/FPS graph, min/max, modes via START+LEFT, reset via START+RIGHT | Great quick HUD for pacing regressions; overlay adds draw load and blocks pixel probes; no CPU profile or call stacks |
| **Framecounter** (`Rinnegatamante/Framecounter`) | Simple taiHEN FPS plugin (no licence file declared; verify before redistributing) | Installed on the test console (`ur0:/tai/config.txt` lists `ur0:tai/Framecounter.suprx`); it is the console FPS overlay | Compact FPS counter | Same overlay caveats; no frame-time breakdown; overlay region `(5..88,5..24)` |
| **PSVbench** (`Electry/PSVbench`) | Benchmark homebrew (no licence declared; verify before redistributing) | Homebrew VPK; not installed here | CPU Dhrystone/Linpack (1T/3T), memory throughput/latency (LPDDR2/PHYCONT/CDRAM), storage 4K/sequential | Characterizes hardware, not your app's frame; useful for validating memory/storage assumptions |
| **vitagprof** (`Aztorius/vita-gprof`) + `arm-vita-eabi-gprof` | In-app gprof sampling library (license file unspecified — check before redistribution) | Separate `-pg` build; symlink `$VITASDK/arm-vita-eabi/lib/libc_p.a` → `libc.a`; link `libvitagprof`; non-ASLR fself (`vita-make-fself -na`); call `gprof_stop("ux0:/data/gmon.out", 1)` at exit; analyze matching ELF with `arm-vita-eabi-gprof` | Function-level flat profile/call graph from a real console; no kernel plugin required (fw 3.70 homebrew compatible in principle) | Intrusive: must be a **separate profiling build** (never quote timing from `-pg` binaries as release performance); app must exit cleanly and write `gmon.out` |
| **psp2-tooling** (`Grarak/psp2-tooling`, GPL-3.0) | Host suite from Linux (DevKit/retail-cp) | **Firmware 3.65 only** (tested PCH-2000 3.65 Ensō/taiHEN); requires user-supplied decrypted Sony 3.65 `os0:kd/` modules (never redistribute), USB/HDMI hardware for capture, Target Manager closed, Python/pyusb/libdw | DTrace/psp2prof CPU profiles (all cores, kernel, syscalls), per-process flat profiles + call stacks, Razor GPU live metrics/frame captures (`.sgx`), hardware breakpoints, `pdump` core dumps, PGO | **Unavailable on our PCH-1000 fw 3.70**; highest-value tool if the user has a 3.65 DevKit/retail-cp setup; follow its operating rules (one owner, small register snapshots, exact ELF, power off) |
| **vita-agent-use** (`shoui520/vita-agent-use`, GPL-3.0) | Agent console automation plugin + Python CLI | **Firmware 3.65 only**; pair physically; Python `cryptography` | Agent screenshots, timed button/stick/multi-touch input, deploy, crash/log events, CPU/FPS/memory metrics JSON | **Unavailable on our fw 3.70**; best for automated drive-to-screen tests when a 3.65 unit is available |
| **Sony DevKit / Performance Analyzer / Razor / Target Manager** | Proprietary tooling | DevKit hardware + Sony software; never redistribute modules | Deep CPU/GPU traces | Not present here; psp2-tooling wraps the useful parts for Linux on 3.65 |
| **Vita3K** (`Vita3K/Vita3K`, GPL-2.0) | Emulator | PC | Boots/renders, pixel assertions, draw-count deltas, log order | **Never quote timings**; hides memory/permission/thermal behaviour; timing spread can be hundreds of ms (measured 171–504 ms/frame on a port) |

Related helper: the `vita-port` skill's `scripts/vita_hot_order.py` turns a PC-sample CPU
profile into a linker fragment that puts the hottest functions at the start of `.text`
(no source change; see `docs/recipes/vita-benchmark-and-bottleneck-measurement.md` and
the `psvitadeveloper` skill's `profiling-and-benchmarking` reference).

## 3. Measurement grades

Choose and record the grade before running:

1. **Grade A — release timing build** (`-O2` Release, assertions/debug overlays/instrumented
   counters compiled out of the measured span; no screenshot in timed windows). Only this
   grade can back a quoted performance number.
2. **Grade B — structural/verification build** (pixel probes, PASS checks, extra logs). Use
   for correctness and evidence screenshots; do not quote its timing if probes/logging are
   in the frame.
3. **Grade C — profiler build** (`-pg`/vitagprof, or scoped timer blocks, or psp2-tooling
   session). Use to find hotspots/call paths; never quote its wall/draw numbers as final.
4. **Grade D — external capture/HUD** (udcd_uvc screen stream, ViBeS/FPS plugin). Use for
   visible pacing/glitches and quick sanity checks; overlay/capture overhead makes it
   non-authoritative for microseconds.

## 4. Standard workflow

### Step 0 — State the question

Write one sentence with a metric and threshold, e.g. "Reduce bunnymark 5000 `draw_avg_us`
by ≥10% at 444 MHz with identical BENCH route and no regressions in shapes/text/audio
stats" or "Verify v1.6 input update adds <0.2 ms to a 60 fps frame". Also write the
mechanism you expect (why would this change the metric?).

### Step 1 — Freeze the environment

- Device/firmware: `PCH-1000, fw 3.70` (record on every report).
- Console state: awake, screen on, `nosleep` on, same power/battery state, no other app
  suspended; note whether the console FPS/plugin overlay is active (it occupies
  `(5..88,5..24)` on screenshots and adds workload).
- Clocks: log raw/readback with `scePowerGet*`. The library never changes clocks.
  `bench_suite` builds two VPKs: `v2d_bench` (`BENCH_SET_CLOCKS=1`, sets 444/222/222/166)
  and `v2d_bench333` (`BENCH_SET_CLOCKS=0`, default). Compare only within the same clock
  variant; never mix clock modes in an A/B claim.
- First-run effects: first launch compiles shaders to GXP; warm-up 60 frames and/or a
  second launch after cache warm-up; record cache state if relevant.
- Same VPK/source tree and build id (`v2d_build_id()` appears in logs/BENCH lines).

### Step 2 — Correctness gate

```sh
cmake --preset host && cmake --build --preset host -j8 && ctest --preset host
cmake --preset vita && cmake --build --preset vita -j8
python3 scripts/check_vpk.py build/vita/examples/<app>/<app>.vpk
./scripts/deploy.sh --no-build --vpk build/vita/examples/<app>/<app>.vpk --log-wait=20
```

Confirm PASS lines, zero unexpected warnings/errors, clean `shutdown: complete`, and no
new `psp2core-*` count. For pixels use `LoadImageFromScreen`/`TakeScreenshot` outside the
timed loop and probe outside the FPS overlay. For audio confirm `xruns=0`, underruns=0,
`clipped=0` and cadence `late=0` at close (and listen manually for audibility).

### Step 3 — Collect baseline (Grade A)

`examples/bench_suite` runs clock/pacing probes and 28 route windows: bunnymark
1k/5k/10k/20k, bunnymark 5k rot=0, shapes 900, primitive-split `shapes_circle` 500 /
`shapes_line` 200 / `shapes_rrect` 100 / `shapes_tri` 100 (same geometry as `shapes`),
text 20 lines, blit opaque, blit alpha, full-screen 960×544 effect routes
`effect_none` / `effect_scanlines` / `effect_vignette` / `effect_crt` /
`effect_desaturate` / `effect_pixelate`, `effect_chain` (DESATURATE into a second RT,
then CRT), `effect_crt_lowres` (480×272 CRT target + 2× point blit), `grade`,
`transition_fade`, `transition_dissolve`, `transition_wipe`, `custom_shader`, `audio_mix`
and `input_queries`. Each window is 60 warm-up + 300 measured frames under
`SetTargetFPS(60)` and logs one `BENCH route=...` line; one-shot `core_load` `BENCH
load` lines run outside the windows. Suite run time is longer with the effect routes
(see the S22/S23 sprint logs); `bench_run.sh` defaults to a 180 s log poll, so pass
`--log-wait 240` (or higher) for the full route set. The runner's Ninja targets are
`examples/bench_suite/v2d_bench.vpk` and `examples/bench_suite/v2d_bench333.vpk`.
For focused diagnostics or when the console enters the documented mid-frame
display/GPU stall state (LL-055), configure a separate build with
`-DBENCH_EFFECT_ONLY=ON`: the focused binary runs exactly one route per launch
(selected by an optional integer 11–23 in `ux0:data/<TITLE>/bench_route.txt`,
defaulting to 11/effect_none), skips the pacing/load probes, and still uses the same
300 measured frames (warm-up 0 in focused mode) and `BENCH` log format, so the
resulting logs can be concatenated into 3-run summaries and parsed by
`tools/bench_report.py`. The default build keeps all 28 route windows.

1. Install `v2d_bench333.vpk` (default clocks) or `v2d_bench.vpk` (opt-in 444/222/222/166)
   once (`deploy.sh install`, or reuse the already-installed title prefix if the app list
   does not conflict — for v2d examples the title is `VITD00001`; prefer a dedicated
   bench title/data dir when running long suites).
2. Run the same VPK **at least 3 times**; fetch `ux0:/data/<TITLE>/log.txt` each time.
3. Record `BENCH probe` clocks, `BENCH pacing` lines, every `BENCH route` line, and
   `BENCH final` pools. Compute median and min/max per metric across repeats; ignore runs
   with clock readback changes, new core dumps or obvious startup stalls.
4. Keep results as raw `BENCH` lines plus a summary table in the sprint/release note.

For audio, run `audio_soak`/`audio_music_spike` (300 s soak) and read the close stats
(`mix_us avg/max`, `xruns`, `streams: underruns`, `music: underruns/decode_errors`,
`cadence late/max_gap_us`, `mem`). For mixed rendering stress use `stress_soak`.

### Step 4 — Localize the bottleneck

| Observation | Likely bottleneck | Next step |
|---|---|---|
| `draw_avg_us` scales with sprite/shape count and approaches/exceeds 16.67 ms; fps drops | CPU record/transform/vertex path (or fill when count means overdraw) | Check `v2d_stats` vertex/draw deltas; run bunnymark count sweep and shapes/text routes; profile with Grade C (vitagprof) or psp2-tooling on 3.65; check per-vertex branches/uncached ring writes (LL-056); apply hot-order linker script if profile shows |
| `draw_avg_us` stays tiny (<1 ms) but fps <60 on fill/blit routes | GPU/fill/bandwidth/display | Compare opaque vs alpha full-screen blit, reduce overdraw/blend state; Razor metrics via psp2-tooling only if 3.65 DevKit; verify display pacing/clock; don't blame CPU |
| `cpu_avg_us` high but `draw_avg_us` small | Submit/queue/EndDrawing pacing, or instrumentation in the span | Move probes outside; check if `vblank=1` makes `cpu_avg`≈wall (normal); measure draw span separately |
| `fps` capped 60 everywhere | Headroom hidden | Use `draw_avg_us` and CPU-max to judge headroom; test a heavier route (e.g. 10k bunnies) |
| `mix_us avg/max` close to 10.67 ms, `xruns>0` | Audio mixer CPU | Check voice count/processor chains; hoist per-buffer work; decode on USER_2, mixer USER_1; confirm main pinned USER_0 (LL-047/049) |
| Audio crackle with clean audio counters/cadence? | Thread scheduling / output double-buffer bug | Check cadence `late(>12ms)`/`max_gap_us`; never render into the playing `sceAudioOut` grain (double-buffer fix LL-072); check main pinning |
| `stream_underruns` rises only during screenshots | Blocking readback starves streams | Keep capture out of timing/soak windows (LL-074) |
| Memory grows over time / pools near limit | Leaks or deferred free backlog | `v2d_memory_stats` deltas over soak, texture/font/audio live counts, host alloc wrappers; fix before optimizing |
| New feature (gestures/mouse/clipboard/file) suspected | Measure per-frame function cost separately | Host tests for logic/edges; scoped `sceKernelGetProcessTimeWide()` around update in a Grade C build; keep file/hash/directory work out of frame accounts; add a dedicated bench route if it will be optimized |

Profile discipline when using Grade C:

- Time **individual calls/phases**, not `whole - inner` enclosing spans; split phases before
  attributing cost (an enclosing span books blocking time from anything inside it).
- Keep the **exact matching ELF** for vitagprof/gprof or psp2-tooling unwinding (hash it).
- Never quote timing from the `-pg` profiler build; use it to rank candidates, then
  measure the change in Grade A.
- On 3.65 + psp2-tooling, use `vita_prof.py` flat/call-stack profiles and `psp2prof.py`
  whole-system profiles for CPU; Razor live/frame captures for GPU; hardware breakpoints
  and `pdump` for bugs. State explicitly that results come from a 3.65 setup, not fw 3.70.

### Step 5 — Change one variable, re-measure

- Make one change; rebuild both baseline and candidate with identical flags (including
  debug/instrumentation settings) and the same clock variant.
- Run the same routes ≥3 times each; compare medians with spread and report the ratio.
- Check the mechanism against the metric (e.g. if the change removes a per-quad branch,
  `draw_avg` should drop on bunnymark/shapes and not on text/blit).
- Re-run correctness tests and the relevant hardware PASS example; reject changes that
  move the metric less than run-to-run spread or regress another route.
- Keep a rejection list in the sprint notes (what was tried, measured result, why rejected).

### Step 6 — Report

Every performance claim in a sprint/release note includes:

```
Device: PCH-1000 fw 3.70 | Clocks: raw 333/222/111/111 -> set/readback 444/222/222/166
Build: <v2d version> (<build id>), Release -O2 | Grade: A (no screenshot/instrumentation in span)
Overlay: console FPS plugin active? yes/no
Workload: bench_suite route=bunnymark count=5000 rot=1, warm-up 60 + measure 300 frames
Runs: 3; draw_avg_us median X (range A..B); cpu_avg_us median; fps; draws/vertices/switches
Change: <one sentence>; mechanism: <why>; correctness: host ctest N/N + hardware PASS
Caveats/unverified: ...
```

## 5. Anti-patterns and traps (do not repeat)

- Never quote Vita3K timing; never use screenshot/HUD/udcd capture as a microsecond timer.
- Never run sustained `vblank_interval=0` on this unit (stalled ~1,000–1,200 frames,
  LL-055); use a short trivial probe only.
- Never put a blocking `TakeScreenshot`/`LoadImageFromScreen` inside a timed window or a
  300 s soak (it blocks ~1.6 s and starves streams, LL-074); avoid probing the console FPS
  overlay region `(5..88,5..24)`.
- Never compare two builds where only one has assertions/debug draw/profiling in the frame.
- Never quote a single run or mix clock modes/console state; report median + range.
- Never trust an A/B flag whose presence enables a feature; parse values (`0/off/false`).
- Never assume capped 60 fps means headroom; use `draw_avg_us`/`cpu_max_us` and heavier
  routes.
- Audio stutter is not always mixer CPU: check scheduling gaps (`late>12ms`, main thread
  pinning) and the double-buffered grain rule before optimizing the mixer.
- Directory/hash/DEFLATE/clipboard/file APIs are load-time code; benchmark them separately
  with scoped timers, not inside frame budgets.
- Firmware mismatch: `psp2-tooling` and `vita-agent-use` are 3.65-only; do not plan them
  for a fw 3.70 console unless the user has a 3.65 DevKit/retail-cp setup and supplies the
  decrypted Sony `os0:kd` modules themselves. Never redistribute Sony modules or plugins.

## 6. Quick command reference (fw 3.70 / VitaCompanion loop)

```sh
# Host correctness + release gate
cmake --preset host && cmake --build --preset host -j8 && ctest --preset host
cmake --preset vita && cmake --build --preset vita -j8
bash scripts/check_release.sh

# Deploy bench suite (choose one clock variant)
./scripts/deploy.sh --no-build \
  --vpk build/vita/examples/bench_suite/v2d_bench333.vpk --log-wait=80
./scripts/deploy.sh --no-build \
  --vpk build/vita/examples/bench_suite/v2d_bench.vpk --log-wait=80

# Or fetch log manually after a run
curl -sS --interface wlo1 \
  ftp://192.168.0.109:1337/ux0:/data/VITD00001/log.txt > /tmp/bench.log
grep -E 'BENCH (probe|pacing|route|final)' /tmp/bench.log

# Visual capture (not timing): udcd_uvc stream on /dev/video0
bash /home/psvita/vita-work/devtools/capture.sh /tmp/vita-frame.png  # workspace helper
```

Tool/method record: see also `docs/recipes/vita-benchmark-and-bottleneck-measurement.md`
(v2d bench_suite specifics), `docs/recipes/vitacompanion-deploy-log.md`,
`docs/hardware.md`, and `docs/lessons-learned.md`.

## 7. Implemented v2d tooling (Sprint 18)

These pieces are in the repository and work on the PCH-1000 fw 3.70 test unit without
3.65-only tools or taiHEN config edits:

- **In-library profiling API** (`include/v2d.h`): `V2D_PROFILING=ON` (CMake) compiles
  internal spans `FRAME`, `RECORD`, `SUBMIT`, `WAIT`, `AUDIO_MIX`, `AUDIO_DECODE`,
  `INPUT`; `v2d_prof_get_stats/reset/log/draw_hud` and `V2D_PROF_BEGIN/END` macros.
  OFF builds compile the internal spans out (`enabled=0`). `v2d_prof_log()` emits
  `PROF frame=... enabled=... samples=... *_us_avg/max ... build=...`. `WAIT` is
  `v2d__gxm_begin` (frame-sync/GPU wait + scene begin, ~40 µs); main-thread pacing
  backpressure (display-queue enqueue blocking in `v2d__gxm_end`) appears in `SUBMIT`,
  so fast routes show large submit/total averages with small record times.
- **Bench suite variants/routes** (`examples/bench_suite`): release `v2d_bench` (444
  opt-in clocks) and `v2d_bench333` (default); with `V2D_PROFILING=ON` also builds
  `v2d_bench_prof`/`v2d_bench_prof333` (HUD at `(96,8)`). Routes: existing renderer
  routes + `audio_mix` (4 sounds + callback stream + stream/mixed processors, logs
  `mix_avg_us/mix_max_us/xruns/stream_underruns/clipped`), `input_queries` (1000 query
  loop), and one-shot `BENCH load` lines (`crc32`, `md5`, `sha1`, `sha256`,
  `deflate_compress/decompress`, `base64_encode/decode`, `dir_list`, `file_save/load`,
  `export_code`, `BENCH loadcheck ok=1`). Full suite ~95-105 s at 333 MHz.
- **Profiling build** (`scripts/profile_build.sh`): builds `build/vita-prof` with
  `V2D_PROFILING=ON` (HUD + spans bench VPKs; also build `v2d_bench333.vpk`/`v2d_bench.vpk`
  there for spans-without-HUD). Optional `--gprof` / `--gprof-report` wraps
  vitagprof (`V2D_VITAGPROF=ON`, `-pg`, `NOASLR` SELF, `libc_p.a` symlink only with
  `--link-libc-p`, `gprof_stop("ux0:/data/<TITLE>/gmon.out",1)` in bench main) when the
  user installs Aztorius/vita-gprof into VitaSDK.
- **Device runner** (`scripts/bench_run.sh`): `--variant release|release333|prof|prof333`
  or `--vpk`, `--repeats N`, `--log-wait` (default 180 s), `--out`, `--install`,
  `--no-build`; uses `deploy.sh --log-wait 0` then polls the device log until a new log
  contains `shutdown: complete` (hash compare against the pre-run log), saves
  `run-N.log` + `meta.txt`; never sends `destroy`/`reboot`.
- **Report/compare** (`tools/bench_report.py`): parses `BENCH route/load/probe/pacing/
  final`, `BENCH loadcheck`, `PROF`; median/min/max per route/load op; table/json/csv;
  `--baseline/--candidate` validates matching route/count/rot/frames/capped/clocks/hud/
  profiling (build ids may differ intentionally) and fails on mismatch unless
  `--allow-condition-differences`; `--self-test` also runs in `check_release.sh`.
- **Tool/plugin check** (`scripts/vita_tools_check.sh`): read-only host/console inventory
  (VITASDK, python3/bench_report self-test, arm-vita-eabi-gprof, vitagprof, ffmpeg/
  `/dev/video0`, psp2-tooling/vita-agent-use presence/3.65 note; console ports and tai
  config entries for vitacompanion, psp2shell, udcd_uvc, net_logging_mgr and optional
  ViBeS/Framecounter/FPS HUD) with setup hints; no config edits/downloads/reboots.
- **Template**: `-DGAME_PROFILING=ON` forwards `V2D_PROFILING=ON`, draws
  `v2d_prof_draw_hud(96,8)` toggled by SELECT (`KEY_TAB`), and logs `v2d_prof_log()` at
  exit.
- **External HUD plugins**: built-in HUD is the default supported path. ViBeS (GPL-3.0)
  and Framecounter are optional user-managed taiHEN plugins (manual install, config edit
  and reboot; never bundled/auto-installed); `vita_tools_check.sh` only detects them and
  reminds that, as a Grade D overlay, they add draw cost and occupy `(5..88,5..24)` in
  pixel probes. See recipe `docs/recipes/vita-profiling-and-hud-workflow.md`.

### Measured S18 baseline (PCH-1000 fw 3.70, default clocks 333/222/111/111)

Measured 2026-12-26 on PCH-1000 fw 3.70, default clocks 333/222/111/111, 3 repeats
each (`scripts/bench_run.sh`, logs under `/tmp/v2d-bench/`; binaries built from tree
`8911e93`):

| Item | Result |
|---|---|
| Release `v2d_bench333` | bunnymark 1k/5k/10k/20k/5k-rot0 draw medians 2970/14540/29469/58928/11152 µs; shapes 38403 µs (25.7 fps); text 5088 µs; blits 8 µs (59.9 fps); audio_mix draw 7 µs, mix avg/max 1329/1599 µs, xruns=underruns=clipped=0; input_queries draw 307 µs; `BENCH loadcheck ok=1`; clean shutdown |
| Spans ON (no HUD) vs release | CPU avg ≤~2.5% higher on CPU-bound routes (5k +0.6%, 10k +2.4%, 20k +2.5%, shapes +0.2%, text/audio/input 0); draw-span deltas +0.1-4.8% include layout/run variation; Grade C/build-difference only |
| Profiling + HUD vs spans-only | HUD adds ~0.48-0.55 ms RECORD CPU per frame; 5k bunnymark capped fps 59.7→59.0, shapes 25.7→25.3; Grade D only; `bench_hud.png` 960×544 with 340×78 box at `(96,8)` (26,520 non-bg pixels), clear of overlay `(5..88,5..24)` |
| PROF spans | e.g. bunnymark 5k total 15846 / record 15194 / submit 387 / wait 41 / input 28 µs; text total 16682 / record 12 / submit 16376 (display-queue pacing backpressure); audio_mix `audio_mix_us_avg=1342` max 1568 µs, decode ~1 µs |
| Optional tools | `vita_tools_check.sh` read-only: ports OK; Vitacompanion, psp2shell, udcd_uvc, net_logging_mgr and Framecounter listed in `ur0:/tai/config.txt`; ViBeS not listed; vitagprof not installed (setup hint printed); udcd `/dev/video0` absent; psp2-tooling/vita-agent-use unavailable on fw 3.70 |

### Measured S19 optimisation (PCH-1000 fw 3.70, default clocks 333/222/111/111)

Sprint 19 measured the pre-optimisation baseline after adding the four primitive-split
routes (build `v2d-3b22589-20261226T104928Z`) and a fast-path candidate (same VPK sha256
`4ea70c88…`, build `v2d-3b22589-20261226T104959Z`), 3 clean repeats each on PCH-1000
fw 3.70 at default clocks, Grade A `v2d_bench333`, `bench_report.py` condition check
passed, all routes identical draws/vertices, `audio_mix` 0 xruns/underruns/clipped,
`loadcheck ok=1`, clean shutdown, no new core dumps:

- **Shapes 900:** 38,414 → 14,765 µs (-61.6%), 25.7 → 59.9 capped fps;
  `shapes_circle` 30,889 → 10,095 µs (-67.3%), `shapes_line` 415 → 331 µs,
  `shapes_rrect` 6,995 → 4,358 µs, `shapes_tri` 200 → 116 µs.
- **Bunnymark draw medians:** 1k 2,973→1,519 µs; 5k 14,554→7,305 µs (-49.8%, stays
  59.9 capped fps); 10k 29,499→15,013 µs (-49.1%; wall 21.09 ms/47.4 fps); 20k
  59,025→29,938 µs (-49.3%; wall 41.23 ms/24.3 fps); 5k rot0 11,171→5,264 µs (-52.9%).
- **Text / blit / input / load:** text 5,134→3,933 µs (-23.4%); blit 9→8 µs; input
  311→312 µs (noise); `BENCH load` medians within ~6% spread.
- **Why 10k is not 60 fps:** `draw_avg_us` 15,013 µs is under 16.67 ms, but
  `cpu_avg_us` 19,048 µs with `cpu_min_us` 15,179 µs and wall 21.09 ms → the remaining
  time is submit/display-queue/GPU backpressure, not CPU record. Report `draw_avg`,
  `cpu_avg`, `cpu_min`, wall and fps together after a record-path win.
- **Console note:** later stability retries (candidate and a pre-S19 baseline VPK) stalled
  mid-frame at frame 720 with no core dump while `hello_clear` passed; matches LL-055's
  display/GPU wait symptom rather than an S19 code regression. The three clean repeats
  per build are the measurement; keep VPK sha256/build-id evidence and verify stalls
  against a pre-change binary. See `docs/release-notes-v1.8.md`, LL-099..LL-104 and
  recipe `gxm-fast-2d-record-path.md`.

### Measured S22 effect fill cost (PCH-1000 fw 3.70, default clocks)

Focused `-DBENCH_EFFECT_ONLY=ON` single-route launches were used because the full
22-route suite hit the documented LL-055 display/GPU stall on this console state;
each route ran 300 measured frames (warm-up 0), capped 1 vblank, 3 clean repeats,
same VPK sha256/build `v2d-cfd1c7d-20261226T135136Z` (details in `docs/hardware.md`
and LL-116). Medians: single-tap effects `effect_none/scanlines/vignette/desaturate/
pixelate` hold 60.2–60.3 fps (`wall` 16.59–16.61 ms, `draw_avg` 7–9 µs); `effect_crt`
(3 taps + warp) is **24.28 ms / 41.2 fps** (`cpu_avg` 24,249 µs, record 6 µs);
`effect_chain` (DESATURATE→RT2→CRT + RT switch) is **30.97 ms / 32.3 fps**
(`cpu_avg` 30,964 µs, `draw_avg` 359 µs, 1,200 draws/4,200 vertices). Report fill
with `cpu_avg_us`/`wall_avg_ms`/`fps` alongside `draw_avg_us`; a shader pass that
records in microseconds can still consume several milliseconds of GPU time.

### Measured S23 transition/grade/low-res fill cost (PCH-1000 fw 3.70, default clocks)

Focused single-route route-file runs (18–22, 300 frames, 3 clean repeats, same VPK sha,
build `v2d-824309a-20261226T151304Z`; details in `docs/hardware.md`, LL-122):
`effect_crt_lowres` **60.2 fps** (`wall` 16.61 ms, `draw_avg` 366 µs including RT
switch, draws 1,200/vertices 4,200/tex_sw 600); `grade` **60.3 fps** (`draw` 7 µs,
draws 600/vertices 2,100/tex_sw 300); `transition_fade/dissolve/wipe`
**60.2 fps** (`draw` 8 µs, `tex_sw` 600 = two texture-unit binds/frame, draws
600/vertices 2,100). Low-res CRT restores 60 fps vs S22 full-screen CRT 24.28 ms/41.2
fps; transitions and grade stay single-tap and fit the 16.67 ms budget.


### Measured S25 custom-shader fill cost (PCH-1000 fw 3.70, default clocks)

Focused route-file run 23 (`-DBENCH_EFFECT_ONLY=ON`, 960×544 single-tap user Cg shader
with a `uTint` uniform over the deterministic source RT, 300 frames, 3 clean repeats,
build `v2d-fe23a10-20261226T175838Z`; `docs/hardware.md` LL-129): `draw_avg_us`
10/8/9 (median 9), `cpu_avg_us` 16602/16607/16574, `wall_avg_ms`
16.625/16.630/16.606, `fps` 60.1/60.1/60.2, draws 600 / vertices 2,100 / `tex_sw` 300
/ `prog_sw` 600. At 444/222/222/166 clocks the same route records 5/6/6 µs draw and
60.2 fps. A single-tap custom shader has the same fill-cost class as `grade`.
