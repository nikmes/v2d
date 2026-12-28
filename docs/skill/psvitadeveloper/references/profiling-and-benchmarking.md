# Profiling and benchmarking on PS Vita

## Ground rules

- Vita3K verifies structure (pixels, draw counts, log order), never time. Every speed
  claim comes from a physical console with device, firmware, clocks (raw/readback), build
  id, workload, frame count and overlay state recorded.
- Grade the build before measuring: A = release timing build (no instrumentation/screenshot
  in the measured span; only grade allowed to back numbers), B = structural/pixel/log
  evidence, C = profiler build (`-pg`/scoped timers/psp2-tooling; never quote its timing),
  D = external HUD/capture (udcd_uvc, FPS/ViBeS plugin; pacing/visual only).
- Measure one variable at a time, ≥3 repeats, compare medians with range, rebuild both arms
  identically, re-run correctness tests and keep rejected experiments.

## Metrics

- CPU record time (`draw_avg_us`: BeginDrawing → after draw calls, before EndDrawing) is
  the pacing-independent CPU-headroom metric; `cpu_avg_us` includes submit/pacing wait;
  wall fps is capped at 60 and hides headroom.
- Read `v2d_stats` deltas (draws/vertices/texture+program switches), `v2d_memory_stats`
  and texture pools to explain changes; keep load-time work (shader compile, decode,
  upload, directory/hash/DEFLATE/file APIs) out of frame accounts and time it separately.
- Audio: `mix_us avg/max` vs the 10.67 ms 512-frame grain, `xruns`, stream/music
  `underruns`, `clipped`, and output cadence `late(>12ms)`/`max_gap_us`; a clean mixer with
  crackle points to scheduling/thread placement or output double-buffering.
- Never put blocking screenshots/readback in timed windows or soaks (~1.6 s stall), never
  run sustained `vblank_interval=0` on PCH-1000 (stalls ~1,000–1,200 frames; short probe
  only), and avoid probing the console FPS overlay region when reading pixels.

## PS Vita tools and plugins (checked 2026-12-26)

| Tool | Firmware / requirements | Use | Limits |
|---|---|---|---|
| Built-in app timers + stats/logs (`bench_suite`, soaks, `sceKernelGetProcessTimeWide`, `v2d_stats`/`v2d_audio_stats`) | Any HENkaku; primary on fw 3.70 | Repeatable BENCH routes (60 warm-up + 300 frames), pool/audio stats, clock readback | Only what you instrument; add routes/timers for new features |
| VitaCompanion / psp2shell | Installed on test unit | Deploy VPK/eboot, command server, logs, crash-dump count, shell/file checks | Not profilers |
| udcd_uvc (~xerpi, no licence declared) + ffmpeg capture | Installed plugin (`ur0:tai/udcd_uvc.skprx`), USB `/dev/video0` | 960×544@30/<60 screen stream, visual pacing/screenshots | USB/ffmpeg latency/drops — not microsecond timing |
| ViBeS (`Rinnegatamante/ViBeS`, GPL-3.0) | taiHEN plugin install/edit config/reboot; not installed on test console | Frametime/FPS charts + min/max, START+LEFT modes, START+RIGHT reset | Overlay adds draw load and blocks pixel probes; no CPU profile |
| Framecounter (`Rinnegatamante/Framecounter`, no licence file) | Installed on test console (`ur0:tai/Framecounter.suprx`) | Simple FPS counter (the console overlay) | Overlay region `(5..88,5..24)`; no frame-time breakdown |
| PSVbench (`Electry/PSVbench`, no licence file) | Homebrew app; not installed | Hardware microbenchmarks: Dhrystone/Linpack 1T/3T, memory throughput/latency, storage | Characterizes hardware, not app frames |
| vitagprof (`Aztorius/vita-gprof`, licence unspecified) + `arm-vita-eabi-gprof` | Separate `-pg` build, link `libvitagprof`, symlink `libc_p.a`→`libc.a`, non-ASLR fself (`vita-make-fself -na`), call `gprof_stop("ux0:/data/gmon.out",1)` | Function flat/call-graph profile from homebrew, no kernel plugin (fw 3.70 feasible) | Intrusive separate profiling build; exit cleanly; match ELF |
| psp2-tooling (`Grarak/psp2-tooling`, GPL-3.0) | **Linux; fw 3.65 only** (DevKit or `retail-cp`, tested PCH-2000 3.65); user-supplied decrypted Sony 3.65 `os0:kd` modules (never redistribute); USB/HDMI capture | DTrace/psp2prof all-core CPU profiles, per-process flat+call stacks, Razor GPU metrics/frame captures, breakpoints, `pdump` core dumps, PGO | Not usable on fw 3.70 console; one owner/session, small register snapshots, exact ELF, power off |
| vita-agent-use (`shoui520/vita-agent-use`, GPL-3.0) | **fw 3.65 only**, physical pairing, Python cryptography | Agent screenshots, timed button/stick/touch input, deploy, crash/log events, CPU/FPS/memory metrics JSON | Not usable on fw 3.70 |
| Sony DevKit/Razor/Performance Analyzer | Proprietary DevKit hardware/software | Deep traces | Not present; wrapped partly by psp2-tooling |
| Vita3K (`Vita3K/Vita3K`, GPL-2.0) | PC emulator | Boots, pixel assertions, draw counts, log order | Timing noise can span hundreds of ms; never cite emulator time |

- After a CPU profile, optionally feed it to a linker hot-order fragment generator to place
  hottest functions at the start of `.text` without source changes. `[measured: v2d S11]`
- Current test console is PCH-1000 fw 3.70: plan around Grade A/B instrumentation +
  udcd_uvc/FPS HUD + optional vitagprof/PSVbench; 3.65-only tools need a different unit and
  user-supplied Sony modules. `[measured: fw 3.70]`


## Implemented v2d profiling/bench workflow (S18)

- **In-library profiling**: CMake `-DV2D_PROFILING=ON` compiles internal spans
  (FRAME, RECORD, SUBMIT, WAIT, AUDIO_MIX, AUDIO_DECODE, INPUT) with lock-free atomics;
  OFF builds compile spans out (`enabled=0`). Public API in `v2d.h`:
  `v2d_prof_begin/end/reset/get_stats/log/draw_hud`, macros `V2D_PROF_BEGIN/END`. The
  compile option propagates `V2D_PROFILING=1` PUBLIC so app macros activate.
  `v2d_prof_log()` emits one `PROF frame=... enabled=... total/record/submit/wait/
  audio_mix/audio_decode/input_us_avg/max ... build=...` line; `v2d_prof_draw_hud(x,y)`
  draws an overlay with existing raylib calls (place at `(96,8)` on the test console to
  stay clear of the FPS plugin region `(5..88,5..24)`; Grade D/dev only, adds draw calls).
  `[measured: v2d S18]`
- **Profiling build**: `scripts/profile_build.sh` builds a separate `build/vita-prof`
  (`V2D_PROFILING=ON`, HUD bench VPKs `v2d_bench_prof333`/`v2d_bench_prof`; regular bench
  VPKs in that tree are spans-without-HUD). Optional `--gprof` builds `build/vita-gprof`
  with `V2D_VITAGPROF=ON` (`-pg`, non-ASLR SELF, links `vitagprof`, bench calls
  `gprof_stop("ux0:/data/<TITLE>/gmon.out",1)`), requires user-installed Aztorius/vita-gprof
  and `libc_p.a -> libc.a` (create only with `--link-libc-p`); `--gprof-report` fetches
  `gmon.out` and runs `arm-vita-eabi-gprof` on the matching ELF. `[measured: v2d S18]`
- **Bench suite workloads**: renderer routes plus `audio_mix` (4 sounds + callback stream +
  stream/mixed processors; logs `mix_avg_us/mix_max_us/xruns/stream_underruns/clipped`),
  `input_queries` (1000 query loop in draw span), and one-shot `BENCH load` lines
  (crc32/md5/sha1/sha256, deflate compress/decompress, base64 encode/decode, dir list,
  file save/load, export_code, `BENCH loadcheck ok=1`). Full suite ~95-105 s at 333 MHz;
  HUD variants capture `bench_hud.png` during warm-up only. `[measured: v2d S18]`
- **Runner/parser**: `scripts/bench_run.sh` (variants release/release333/prof/prof333 or
  `--vpk`, `--repeats`, `--log-wait` default 180, `--out`, `--install`; calls
  `deploy.sh --log-wait 0`, polls the device log until a changed log contains
  `shutdown: complete`, saves logs+meta, never `destroy`/`reboot`). `tools/bench_report.py`
  parses BENCH/PROF, reports median/min/max (table/json/csv), compares baseline/candidate
  and rejects mismatched route/count/rot/frames/clocks/hud/profiling conditions (build ids
  may differ); `--self-test` runs in the release gate. `[measured: v2d S18]`
- **Tool/HUD detection**: `scripts/vita_tools_check.sh [--host-only]` is read-only: checks
  VITASDK, python3/bench_report, arm-vita-eabi-gprof, vitagprof, ffmpeg//dev/video0,
  psp2-tooling/vita-agent-use presence (3.65-only note), console ports/config entries for
  Vitacompanion/psp2shell/udcd_uvc/net_logging_mgr and optional ViBeS/Framecounter/FPS
  HUD plugins, prints manual setup hints. It never edits tai config, downloads or reboots;
  external HUD plugins are user-managed, built-in HUD is the fw 3.70 default.
  `[measured: v2d S18]`
- **Template**: `-DGAME_PROFILING=ON` forwards `V2D_PROFILING=ON`, adds HUD toggled by
  SELECT (`KEY_TAB`) and `v2d_prof_log()` at exit. `[measured: v2d S18]`

## Primitive-split measurement and S19 results (PCH-1000 fw 3.70, default 333 MHz)

- Add deterministic per-primitive bench sub-routes sharing the combined route's
  geometry helpers (`shapes_circle` 500, `shapes_line` 200, `shapes_rrect` 100,
  `shapes_tri` 100 in v2d); capture 3-repeat Grade A `release333` baselines after adding
  them so `bench_report.py` compares identical route sets. Full suite ~120–125 s on the
  unoptimized build, ~95–100 s after optimization, under the runner's 180 s poll limit.
  `[measured: v2d S19]`
- S19 baseline vs candidate medians (same VPK sha256 across 3 clean runs each, all
  routes identical draws/vertices, `loadcheck ok=1`, audio 0 errors, clean shutdown):
  shapes 900 38,414→14,765 µs (25.7→59.9 capped fps), shapes_circle 30,889→10,095,
  shapes_rrect 6,995→4,358, shapes_line 415→331, shapes_tri 200→116; bunnymark 1k
  2,973→1,519, 5k 14,554→7,305, 10k 29,499→15,013, 20k 59,025→29,938, 5k rot0
  11,171→5,264; text 5,134→3,933; blit 9→8 µs; input 311→312 (noise). `[measured]`
- Report shipped frame rate separately from CPU record: 10k bunnymark draw is 15,013 µs
  but wall is 21.09 ms/47.4 fps (`cpu_avg` 19,048, `cpu_min` 15,147 ≈ draw+submit);
  20k draw 29,938, cpu_avg 36,844, wall 41.23 ms/24.3 fps. PROF on `v2d_bench_prof333`
  confirmed 10k record 15,392 / submit 3,611 avg (14,055 max) / wait 40 µs and 20k
  record 30,297 / submit 6,404 (14,211 max) / wait 45 µs (HUD adds ~0.4–0.5 ms to
  RECORD). After a CPU win, re-check whether GPU fill/display-queue backpressure is the
  new limit. `[measured: v2d S19]`
- Console hygiene: record VPK sha256 and build ids; check `ux0:/data/` for new
  `psp2core-*`; if apps stall mid-frame with no core dump, compare against a pre-change
  VPK and a trivial example (`hello_clear`) before attributing to code (S19 saw stalls
  on both candidate and pre-S19 baseline while `hello_clear` passed). Verify VitaCompanion
  `screen on`/`nosleep on` where useful but do not assume they fix display/GPU waits;
  never `destroy`/`reboot`. `[measured: v2d S19; LL-055 symptom]`

## Effect pass fill cost and focused runs on a stalled console (S22)

- A shader pass can record in microseconds and still dominate frame time. Full-screen
  960×544 `v2d_effect_draw` medians on PCH-1000 fw 3.70 at default 333/222/111/111
  clocks (3 repeats, 300 frames, capped 1 vblank): single-tap NONE/SCANLINES/VIGNETTE/
  DESATURATE/PIXELATE hold 60.2–60.3 fps (`wall` 16.59–16.61 ms, `draw` 7–9 µs);
  CRT (3 texture taps + warp) is `wall` 24.28 ms / 41.2 fps (`cpu_avg` 24,249 µs,
  `draw` 6 µs); two-pass DESATURATE→RT2→CRT chain is `wall` 30.97 ms / 32.3 fps
  (`cpu_avg` 30,964 µs, `draw` 359 µs, 1,200 draws/4,200 vertices). Report `cpu_avg`,
  `wall_avg_ms`, `fps` alongside `draw_avg_us`; fill cost depends on screen pixels, so
  scaling a 480×272 game canvas 2× to 960×544 pays the full-screen fill price.
  `[measured: v2d S22]`
- When long bench loops hit the mid-frame display/GPU stall state (no core dump, log
  stops around frame 660–720, short examples clean, `quit` works), keep the default
  multi-route VPK intact and add an opt-in focused single-route mode: one route per app
  launch selected from a small device file, no pacing/load probes, the same 300-frame
  measured window and `BENCH` log format. Launch each route separately (~7–10 s), then
  concatenate per-route logs into run-1/2/3 logs for the existing report tool; the
  report conditions (frames/capped/clocks/hud/profiling) remain identical.
  `[measured: v2d S22, 21 single-route launches clean]`

## S23 effect routes: low-res CRT, grade and transitions

- Default `bench_suite` now has 27 route windows; focused `-DBENCH_EFFECT_ONLY=ON`
  accepts routes 11–22 via `bench_route.txt` (300 frames, warm-up 0). PCH-1000 fw 3.70,
  default clocks, 3 repeats: `effect_crt_lowres` (480×272 CRT RT + 2× point blit)
  `60.2 fps`, `wall=16.61 ms`, `draw=366 µs` (includes RT switch), 1,200 draws/4,200
  vertices; `grade` `60.3 fps`, `draw=7 µs`; `transition_fade/dissolve/wipe` `60.2 fps`,
  `draw=8 µs`, `tex_sw=600` (2 binds/frame). The low-res target restores 60 fps vs the
  S22 full-screen CRT 24.28 ms/41.2 fps. `[measured: v2d S23]`

## S24 port runs: read steady lines, not screenshot windows

- With transitions and grading enabled, Galaga's release path reports
  `draw=16.51–16.58 ms`, 60.0–60.2 fps over 300-frame windows and `shutdown: complete`
  (capture build with two 1.7 s blocking screenshot stalls still shows steady draw
  16.39–16.56 ms and `DONE frames=1800`). Space Invaders 30 s and 60 s autoplay runs
  end with `GAME_EXIT … fps=60.00 xruns=0 stream_underruns=0 clipped=0 tex_live=4`;
  the single `GAME` line in the window containing a blocking `TakeScreenshot` reports
  ~13 fps (`frame_ms` unchanged) — do not cite it as a regression. `[measured: S24]`


## S25 custom shader route and readback budget

- Bench route 23 `custom_shader` (full-screen 960×544 single-tap user Cg + uTint;
  focused `-DBENCH_EFFECT_ONLY=ON` route file 23, 300 frames, default clocks
  333/222/111/111, 3 repeats): `draw_avg_us` 10/8/9, `cpu_avg_us`
  16602/16607/16574, `wall_ms` 16.625/16.630/16.606, `fps` 60.1/60.1/60.2, 600 draws /
  2,100 vertices / 300 tex_sw / 600 prog_sw. At 444/222/222/166 clocks draw 5/6/6 µs,
  60.2 fps. Default suite is 28 route windows, focused accepts 11–23. `[measured: v2d S25]`
- Probe runs are bounded by blocking readbacks: `LoadImageFromScreen` and
  `TakeScreenshot` each read back the display; ~18 blocking reads can hit the console
  LL-055 stall after ~16 s. Batch probes into a few frames and use `ExportImage` on an
  already captured image. `[measured: S25, LL-129]`

## Uncapped GPU attribution and boot timing (jungle cave sprint-004)

- A vsync-locked `STATS avg_ms≈16.65` only proves the frame fits; build with vblank
  disabled (`CAVE_VSYNC=0` -> `v2d_set_vblank_interval(0)`) and `CAVE_PROFILE=ON` to read
  v2d prof spans: `PROF frame_ms=18.476 wait_ms=0.038 record_ms=2.102 submit_ms=16.076`
  (`submit` ≈ GPU work, `record` = CPU batching). Pre-polish 11.335 ms vs polished
  14.337 ms uncapped; the 3-ring desktop glow arm measured 18.764 ms (53 fps). `[measured:
  fw 3.70, LL-135]`
- Boot-to-first-frame metric: `(STAT_avg - STATS_avg) * frames` (frame 0's `GetFrameTime`
  includes post-`InitWindow` init). Instrument phases with `GetTime()`: HD backdrop bake
  355 ms, NPOT linear upload 337 ms, lights RT/glow/falloff 75 ms; total 466 -> 1112 ms,
  HD-off 627 ms. NPOT textures (512x272) upload linear padded to 512x512 with CPU mips
  (1.4 MB / ~112 ms) vs 175 KB / ~39 ms swizzled 256x128. `[measured: fw 3.70, LL-136]`
