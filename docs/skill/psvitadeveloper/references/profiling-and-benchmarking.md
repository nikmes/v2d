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
