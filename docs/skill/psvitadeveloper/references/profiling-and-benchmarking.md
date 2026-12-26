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
| ViBeS (`Rinnegatamante/ViBeS`, GPL-3.0) | taiHEN plugin install/edit config/reboot; not installed here | Frametime/FPS charts + min/max, START+LEFT modes, START+RIGHT reset | Overlay adds draw load and blocks pixel probes; no CPU profile |
| Framecounter (`Rinnegatamante/Framecounter`, no licence file) | Plugin install; not installed here | Simple FPS counter | Same overlay caveats |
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
