# Recipe: PS Vita benchmark suite and bottleneck measurement without a GPU timer

**When** you need measured performance numbers and a defensible CPU-vs-fill attribution on
a real Vita, with no public GPU timing API.

**Steps**

1. **Clock/pacing probe first.** Log default clocks with `scePowerGet*`; set the desired
   operating point with `scePowerSetArmClockFrequency(444)`,
   `scePowerSetBusClockFrequency(222)`, `scePowerSetGpuClockFrequency(222)`,
   `scePowerSetGpuXbarClockFrequency(166)` (all returned 0, readback matched on PCH-1000
   fw 3.70; GPU readback varied 0/111 across boots). Keep clock changes benchmark-only
   opt-in (build two VPKs from one source with `-DBENCH_SET_CLOCKS=0/1`). Probe
   `vblank_interval=1` vs `0` for a trivial frame: vblank 1 paces ~16.68 ms; vblank 0
   gives ~0.9–1.4 ms in short bursts — but do **not** run sustained uncapped loops
   (stalled around frames 1,000–1,200 on the test unit, LL-055).
2. **Benchmark app** (`examples/bench_suite`): routes bunnymark (1k/5k/10k/20k rotating,
   plus 5k rotation=0), shapes (900 mixed primitives), text (20 lines), blit (1024×1024
   texture full-screen opaque + alpha). Warm up 60 frames, measure 300 frames (5 s) per
   window under `SetTargetFPS(60)`.
3. **Timing per frame:** record `sceKernelGetProcessTimeWide()` before `BeginDrawing`, after
   `BeginDrawing` (`d0`), after the route's draw calls (`d1`, before `EndDrawing`) and after
   `EndDrawing` (`b1`). Report `draw_avg_us = d1-d0` (CPU record time, pacing-independent),
   `cpu_avg/min/max = b1-b0`, wall interval between frame starts, fps. Snapshot
   `v2d_stats`/`v2d_memory_stats` before/after each window and log deltas plus device,
   firmware, clocks, build id in one machine-readable `BENCH ...` line.
4. **Attribution without a GPU timer:** compare `draw_avg_us` with wall ms/fps and route
   counters. Blit routes have ~5 µs draw time and hit the 60 fps cap → display/GPU bound;
   sprite/shape/text routes with `draw_avg_us` near or above 16.67 ms are CPU record bound.
   Vary counts (1k→20k) and fill (opaque/alpha) to confirm. Optional `psp2-tooling` GPU
   Razor needs user DevKit modules; never claim a direct GPU timer from public GXM.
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
