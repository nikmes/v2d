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
| **ViBeS** (`Rinnegatamante/ViBeS`, GPL-3.0) | taiHEN plugin, frametime/FPS charts | Firmware-independent plugin install (needs tai config edit/reboot; not installed here); homebrew needs no extra modules, commercial titles need ioplus/rePatch | Real-time frametime/FPS graph, min/max, modes via START+LEFT, reset via START+RIGHT | Great quick HUD for pacing regressions; overlay adds draw load and blocks pixel probes; no CPU profile or call stacks |
| **Framecounter** (`Rinnegatamante/Framecounter`) | Simple taiHEN FPS plugin (no licence file declared; verify before redistributing) | Plugin install/reboot; not installed here | Compact FPS counter | Same overlay caveats; no frame-time breakdown |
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

`examples/bench_suite` runs clock/pacing probes and nine routes: bunnymark 1k/5k/10k/20k,
bunnymark 5k rot=0, shapes 900, text 20 lines, blit opaque, blit alpha. Each window is 60
warm-up + 300 measured frames under `SetTargetFPS(60)` and logs one `BENCH route=...` line.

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
