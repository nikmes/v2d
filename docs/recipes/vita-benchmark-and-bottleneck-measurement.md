# Recipe: PS Vita benchmark suite and bottleneck measurement without a GPU timer

**When** you need measured performance numbers and a defensible CPU-vs-fill attribution on
a real Vita, with no public GPU timing API.

This recipe is the v2d `bench_suite` implementation of the broader
[profiling and benchmarking methodology](../profiling-and-benchmarking.md), including the
PS Vita tool/plugin catalog (Vitacompanion, psp2shell, udcd_uvc, ViBeS, Framecounter,
PSVbench, vitagprof, psp2-tooling, vita-agent-use, Vita3K), measurement grades and
reporting template. Sprint 18 added the implemented workflow: in-library `v2d_prof_*`
spans + built-in HUD, `scripts/profile_build.sh`, `scripts/bench_run.sh`,
`tools/bench_report.py`, `scripts/vita_tools_check.sh`, and the new `audio_mix`,
`input_queries`, `core_load` (`BENCH load`) workloads — see
[vita-profiling-and-hud-workflow.md](vita-profiling-and-hud-workflow.md). Use the
methodology to choose Grade A/B/C/D and record conditions; use the steps below for the
concrete `BENCH` harness.

**Steps**

1. **Clock/pacing probe first.** Log default clocks with `scePowerGet*`; set the desired
   operating point with `scePowerSetArmClockFrequency(444)`,
   `scePowerSetBusClockFrequency(222)`, `scePowerSetGpuClockFrequency(222)`,
   `scePowerSetGpuXbarClockFrequency(166)` (all returned 0, readback matched on PCH-1000
   fw 3.70; GPU readback varied 0/111 across boots). Keep clock changes benchmark-only
   opt-in: `bench_suite` already builds `v2d_bench` (`BENCH_SET_CLOCKS=1`) and
   `v2d_bench333` (`BENCH_SET_CLOCKS=0`); never compare across clock variants. Probe
   `vblank_interval=1` vs `0` for a trivial frame: vblank 1 paces ~16.68 ms; vblank 0
   gives ~0.9–1.4 ms in short bursts — but do **not** run sustained uncapped loops
   (stalled around frames 1,000–1,200 on the test unit, LL-055).
2. **Benchmark app** (`examples/bench_suite`): routes bunnymark (1k/5k/10k/20k rotating,
   plus 5k rotation=0), shapes (900 mixed primitives) and its S19 primitive-split
   diagnostics (`shapes_circle` 500, `shapes_line` 200, `shapes_rrect` 100,
   `shapes_tri` 100, same geometry as the combined route), text (20 lines), blit
   (1024×1024 texture full-screen opaque + alpha), `audio_mix` (4 sounds + callback
   stream + stream/mixed processors; logs mix/underrun/clipped stats), `input_queries`
   (1000 input/mouse/gesture queries per frame), plus one-shot `core_load` `BENCH load`
   lines (hashes/DEFLATE/Base64/dir/file/export-code with roundtrip check). Warm up 60
   frames, measure 300 frames (5 s) per window under `SetTargetFPS(60)`; with the S19
   sub-routes a full suite takes ~100 s at 333 MHz on the optimized build (~120-125 s on
   the pre-S19 baseline). Use `scripts/bench_run.sh` (repeats, log polling, metadata) and
   `tools/bench_report.py` (median/min/max, compare) instead of manual runs. The runner's
   build targets are `examples/bench_suite/v2d_bench.vpk` and
   `examples/bench_suite/v2d_bench333.vpk` (Ninja target paths include the directory).
3. **Timing per frame:** record `sceKernelGetProcessTimeWide()` before `BeginDrawing`, after
   `BeginDrawing` (`d0`), after the route's draw calls (`d1`, before `EndDrawing`) and after
   `EndDrawing` (`b1`). Report `draw_avg_us = d1-d0` (CPU record time, pacing-independent),
   `cpu_avg/min/max = b1-b0`, wall interval between frame starts, fps. Snapshot
   `v2d_stats`/`v2d_memory_stats` before/after each window and log deltas plus device,
   firmware, clocks, build id in one machine-readable `BENCH ...` line.
4. **Attribution without a GPU timer:** compare `draw_avg_us` with wall ms/fps and route
   counters. Blit routes have ~8 µs draw time and hit the 60 fps cap → display/GPU bound;
   sprite/shape/text routes with `draw_avg_us` near or above 16.67 ms are CPU record bound.
   For per-phase timing build the profiling variant (`scripts/profile_build.sh`) and read
   `PROF` lines / the built-in HUD (`v2d_prof_draw_hud`) in a separate profiling build
   (never quote profiling-build or HUD timings as Grade A).
   Vary counts (1k→20k) and fill (opaque/alpha) to confirm. Optional `psp2-tooling` GPU
   Razor needs a 3.65 DevKit/retail-cp setup and user-supplied Sony DevKit modules; never
   claim a direct GPU timer from public GXM. On the fw 3.70 unit, use the count/fill
   comparisons and the methodology's tool table (ViBeS/Framecounter HUDs, udcd_uvc capture,
   vitagprof for separate `-pg` builds, PSVbench for hardware baselines).
5. **Measure before/after each optimisation** on the same console/config; keep a rejection
   list. Watch for uncached-ring write costs and per-vertex branches (LL-056), and keep
   per-run quads ≤ 8,192 (49,152 U16 indices) — a 16,000-quad run hung the GPU.

**Verify** — `BENCH` lines with `clocks`, `draw_avg_us`, `fps`, `draws/vertices/tex_sw/
prog_sw`, pools and build id in the sprint notes; e.g. 5k sprites draw 17.0→13.3 ms @333
(59.9 fps capped), 12.6→9.9 ms @444; shapes 60.8→36.5 ms.

**Pitfalls** — sustained vblank=0 stalls (LL-055); `vblank=1` makes `cpu_avg` ≈ wall
(≈16.68 ms) because EndDrawing/queue blocks, so use `draw_avg_us` for headroom; `BENCH`
wall fps at capped pacing hides headroom for fast routes; screenshot-based timing is
invalid (plus console overlay artifacts); don't confuse benchmark harness update cost with
library draw cost (keep `draw_avg` around the library calls).
