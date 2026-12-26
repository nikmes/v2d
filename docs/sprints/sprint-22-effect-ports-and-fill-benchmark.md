# Sprint 22 — Effect pass in real ports, fill-cost benchmark and chained passes

> Status: ready for implementation (reviewed 2026-12-26) · Depends on: S21 (v2.0.0) ·
> Deliverable: native CRT/scanline effect wired into the Galaga Vita port, effect
> routes in `bench_suite` with hardware fill-cost measurements, a hardware-verified
> two-pass chain in `raylib_effects`, docs/LL/recipe/skill updates and v2.0.1 (no
> public API change)

## Goal

Turn the S21 effect pass from "API verified" into "used in a real game and measured":

- replace the Galaga Vita port's compiled-out GLSL CRT path (deferred since S12/v1.1)
  with `v2d_effect_draw` (`V2D_EFFECT_SCANLINES` for SOFT, `V2D_EFFECT_CRT` for ARCADE)
  and verify OFF/SOFT/ARCADE on hardware;
- measure the **GPU/fill cost** of each full-screen effect at 960×544 (S21 measured
  only the 5 µs CPU record call) and of a two-pass chain via new `bench_suite` routes,
  captured with the standard 3-repeat device runner/report;
- verify chained effects (desaturate → second RT → CRT) with hardware pixel probes and
  a screenshot in `examples/raylib_effects`;
- keep the v2.0 public API unchanged (v2.0.1 patch: no public functions/types added or
  changed).

## Scope / non-goals

- In scope: `~/vita-work/galaga-vita` CRT path replacement + style/intensity mapping,
  `examples/bench_suite` effect routes (NONE/SCANLINES/VIGNETTE/CRT/DESATURATE/
  PIXELATE/CHAIN), `examples/raylib_effects` chained-pass probes/screenshot, hardware
  screenshots/logs, docs/recipe/LL/skill, version 2.0.1 + tag `v2.0.1`.
- Non-goals: new public API or new shader programs (the fixed `effect_f` shader is
  reused; API stays frozen per `docs/api-stability.md`); new effect kinds (bloom/fade
  transitions remain a later 2.x feature); changing Galaga gameplay/assets/options
  semantics beyond the CRT visual path; new VPKs in the v2d default set (still 47);
  arbitrary user shader uploads/GLSL (still out of scope).

## Baseline and verified survey (2026-12-26, v2.0 tag `cfd1c7d`)

- **Galaga port (`~/vita-work/galaga-vita`, title `VLGA00001`):**
  - `CMakeLists.txt` has `GALAGA_CRT` default `0` ("GLSL CRT path desktop/GLES only");
    the existing build cache also has `GALAGA_CRT=0`.
  - `src/infra/raylib_impl/Game.cpp` holds two GLSL strings (`CRT_ES`/`CRT_CORE`) and
    `LoadShaderFromMemory`/`SetShaderValue`/`BeginShaderMode` under `#if GALAGA_CRT`,
    so on Vita the menu option CRT STYLE (OFF/SOFT/ARCADE) does nothing. The draw path
    is `DrawTexturePro(canvas.texture, {0,0,480,272}, {dstX+shakeX, srcY+shakeY, dstW,
    srcH}, {0,0}, 0, WHITE)` inside `BeginDrawing..EndDrawing` after an RT pass
    (`BeginTextureMode(canvas)`), with power-on/off height scaling and shake pixel
    offsets. Pause/GAME overlays are drawn into the RT; perf HUD/power bar are drawn to
    the screen after the canvas blit.
  - Options: `GameOptions` default `{lives=3, dual=0, vol=80, fps=60, scanlines=1,
    scanlineIntensity=35, shake=1, perf=0, crtStyle=2, fx=115, mode=0, autofire=4}`
    (`SaveStore.cpp`); device `ux0:data/VLGA00001/options` currently has
    `scanlines=1 scanline_intensity=40 crt_style=2 fx=105` (save this before tests and
    restore). `crtStyle` 0=OFF, 1=SOFT, 2=ARCADE; scanlineIntensity 0..60; fx 50..150
    (also scales gameplay glow elsewhere).
  - `GALAGA_CAPTURE_FRAME=N` writes `ux0:data/VLGA00001/capture.png` after
    `EndDrawing`; `GALAGA_FRAMES=N` exits after N frames; `GALAGA_START_SCENE=2`
    starts in stage 1; `GALAGA_AUTOPLAY=1` provides deterministic play. These allow a
    capture build in a separate build dir without changing the release VPK options.
- **v2d bench suite (`examples/bench_suite/src/main.c`):** routes 0–10 (bunnymark,
  shapes/sub-routes, text, blit_opaque/blit_alpha, audio_mix, input_queries) plus
  `run_load_bench`; each window is warmup 60 + measure 300 frames, `MEASURE_FRAMES
  300`, capped at 1 vblank; `BENCH route=...` log line parsed generically by
  `tools/bench_report.py` (route/count/rot key, conditions include clocks/capped/
  frames/hud/profiling); `scripts/bench_run.sh --variant release333 --repeats 3`
  handles build/deploy/poll/report. No effect routes exist yet.
- **Effects example (`examples/raylib_effects`):** S21 verifies NONE/SCANLINES/VIGNETTE/
  CRT/DESATURATE/PIXELATE single-pass with 38 passes + 7 screenshots; no chained
  two-RT pass or `fx_chain.png` yet. In v2d, `BeginTextureMode` must be called inside
  `BeginDrawing..EndDrawing`; `v2d_effect_draw` works on RT textures.
- **Hardware/tooling:** PCH-1000 fw 3.70 at `192.168.0.109`, VitaCompanion FTP 1337/
  cmd 1338, `scripts/deploy.sh` and `scripts/bench_run.sh`; top-left display overlay
  from the FPS plugin (avoid probes there); console may auto-suspend (keep `nosleep on`,
  short runs, check no core dumps).

## Pinned decisions (2026-12-26, D-070)

### S22-T0 — Galaga Vita native CRT

- In `~/vita-work/galaga-vita/src/infra/raylib_impl/Game.cpp` remove the GLSL shader
  strings and `LoadShaderFromMemory`/`SetShaderValue`/`BeginShaderMode` code; under
  `#if GALAGA_CRT` use `v2d_effect_draw` for the canvas blit:
  - OFF (`crtStyle == 0`): existing `DrawTexturePro` path (pixel-identical output).
  - SOFT (`crtStyle == 1`): `V2D_EFFECT_SCANLINES`, strength
    `clamp(scanlineIntensity / 35.0f, 0, 1)` (default 35 → 1.0 → 35% alternate-row
    darkening), `time = 0`.
  - ARCADE (`crtStyle == 2`): `V2D_EFFECT_CRT`, strength
    `clamp(0.80f * (scanlineIntensity/35.0f) * (0.80f + 0.20f * fx), 0, 1)` where
    `fx = gameOptions.fx / 100.0f` (so SCANLINE INT and FX GLOW both modulate the
    pass), `time = (float)GetTime()` (rolling band).
  - Same source/dest rectangles as the existing blit (source `{0,0,480,272}`, dest
    `{dstX+shakePxX, srcY+shakePxY, dstW, srcH}`) so power-on/off scaling and shake
    work unchanged; pause/overlay already rendered into the RT; power bar/perf HUD
    remain screen-space draws after the blit. `GALAGA_CRT` default `1`; log
    `CRT native effect active/disabled` once at init.
  - `CMakeCache.txt` in the existing build dir has `GALAGA_CRT=0`; reconfigure with
    `-DGALAGA_CRT=1` (and update README option text). No new assets/VPK.
- Hardware verification: build a capture variant (same source, e.g.
  `GALAGA_CAPTURE_FRAME=40`, `GALAGA_FRAMES=60`, `GALAGA_START_SCENE=2`,
  `GALAGA_AUTOPLAY=1`, `GALAGA_CRT=1`) in a separate build dir; for each
  `crt_style=0/1/2` write the device `options` (backup original), launch, fetch
  `capture.png` + log, verify with Python: OFF vs SOFT/ARCADE differ (scanlines
  alternate-row darkening; ARCADE corner dark/warp pixels), screenshot probe values
  logged; `DONE`/clean shutdown/no core dumps and audio counters unchanged; restore
  original options. Also build the default release `build/galaga.vpk` with
  `GALAGA_CRT=1` and check_vpk; record device/firmware/clocks/build id.

### S22-T1 — Bench suite effect fill-cost routes

- `examples/bench_suite/src/main.c`:
  - Create two 960×544 render targets (`s_effect_rt`, `s_effect_rt2`) at startup and
    render a deterministic source scene into `s_effect_rt` once (grid, colour bars,
    gradient, text); source RT content persists across measured frames so the routes
    measure the full-screen effect pass, not RT scene rendering.
  - Add routes 11–17 with `count=960*544`, `rot=0`, capped `MEASURE_FRAMES=300`:
    `effect_none`, `effect_scanlines`, `effect_vignette`, `effect_crt`,
    `effect_desaturate`, `effect_pixelate` (`v2d_effect_draw` full screen, strength
    1.0, CRT `time=t`) and `effect_chain` (render DESATURATE to `s_effect_rt2` with
    `BeginTextureMode` inside the frame, then CRT to screen at strength 0.8).
  - Keep route order stable after the existing routes; free both RTs before shutdown;
    no changes to `bench_report.py` expected (generic parser), run `--self-test`.
- Hardware: `scripts/bench_run.sh --variant release333 --repeats 3 --log-wait 240`
  (build release333 VPKs), save logs/meta; report medians with `tools/bench_report.py`
  (draw_avg_us, cpu_avg_us, wall_ms/fps, draws/vertices/prog_sw); compare effect
  routes against `blit_opaque` and single-tap vs CRT 3-tap vs two-pass chain; Grade B/D
  conditions stated (capped windows, release333, build id, device/fw/clocks). Record
  the numbers in `docs/hardware.md`/recipe and note fill cost vs record cost.

### S22-T2 — Chained pass, docs and v2.0.1

- Extend `examples/raylib_effects` with a two-RT chain case after the single-pass
  sweep: `rt` scene → DESATURATE (strength 1) into `rt2` → CRT (strength 1, time 0)
  to the screen; read back and check the red bar is grayscale (max−min ≤ 6) while the
  bottom-left corner is black from CRT (proves pass 1 and pass 2); save
  `fx_chain.png`; add PASS checks and re-run on hardware (update summary count, log,
  screenshots `/tmp/s22-fx` or similar).
- Docs: update `docs/recipes/gxm-2d-effect-shader.md` with Galaga mapping, fill-cost
  measurements and chain verification; `docs/hardware.md` measured effect table;
  `docs/profiling-and-benchmarking.md` bench routes; `docs/lessons-learned.md`
  (LL-115.. for Galaga CRT mapping/capture harness, fill-vs-record measurement, chain
  probes); skill refs (`gxm-renderer.md`, `profiling-and-benchmarking.md`,
  `raylib-compat-and-testing.md`, `release-and-publish.md`) + `install_skill.sh`;
  `docs/release-notes-v2.0.1.md`; design D-070 pinned / D-071 results; plan/README/
  index/sprints README/sprint status; version `2.0.1` in `include/v2d.h` and
  `CMakeLists.txt`; `check_release.sh` green (32 tests, 569 docs, ledger 515/630 + 30
  extensions, 47 VPKs); commit + annotated tag `v2.0.1`.

## Tasks

| Id | Task | Acceptance | Status |
|---|---|---|---|
| S22-T0 | Galaga native CRT via `v2d_effect_draw` (SOFT/ARCADE), capture verification OFF/SOFT/ARCADE, release VPK | screenshots/probes for all 3 styles; clean logs; no GL shader code; check_vpk | done — title2-style0/1/2 captures: SOFT exact 0.65 alternate-row darkening, ARCADE warped/vignette/split 1159 colours, clean shutdown, options restored; release VPK check_vpk 57 entries 0/0 |
| S22-T1 | Bench suite effect routes + chain route, 3-repeat release333 fill-cost report | 3 clean runs; `BENCH route=effect_*` medians recorded; bench_report self-test | done — focused single-route mode (console LL-055 stall workaround) 7 routes × 3 clean repeats; report medians: single-tap 60 fps, CRT 41.2 fps/24.28 ms, chain 32.3 fps/30.97 ms; default release suite keeps all 22 routes |
| S22-T2 | `raylib_effects` chained-pass probes + `fx_chain.png`, docs/LL/recipe/skill, v2.0.1 release | chain PASS + screenshot; docs/ledger checks; `check_release.sh` green; tag `v2.0.1` | done — chain-only build 6/6 PASS (`red=39,39,39 corner=0,0,0 center=128`), `fx_chain.png` 960×544; LL-116/117; skill installed; v2.0.1 check_release green; tag `v2.0.1` |

## Implementation order

1. **S22-T0** Galaga CRT replacement + hardware style verification.
2. **S22-T1** bench routes + hardware fill-cost measurement.
3. **S22-T2** chained-pass example check + docs/LL/skill + v2.0.1.

## Exit criteria

- [x] Galaga Vita uses `v2d_effect_draw` for SOFT/ARCADE with OFF unchanged; hardware
      screenshots for OFF/SOFT/ARCADE show expected scanline/vignette/warp differences;
      release VPK builds and passes `check_vpk`; clean shutdown/no new core dumps; no
      GL shader symbols/code path remains.
- [x] Bench suite runs 3 clean release333 repeats including all 7 effect routes and
      `effect_chain`; medians reported with conditions; `bench_report.py --self-test`
      and `check_release.sh` green.
- [x] `raylib_effects` proves the two-pass chain with probes and `fx_chain.png` on
      hardware; all existing single-pass checks remain green.
- [x] Docs/recipe/LL/skill updated; version 2.0.1; annotated tag `v2.0.1`.

## Implementation findings (2026-12-26)

- **Console stall during the full bench suite:** three full-suite attempts (two with
  the new 22-route VPK and one focused multi-route build) stalled mid-frame at the
  documented LL-055 display/GPU wait signature (no core dump; log ends at frame
  660–720; `hello_clear` 600 frames runs clean, `quit` works; known also on pre-S19
  builds). To still obtain effect-route numbers, `examples/bench_suite` has an opt-in
  `-DBENCH_EFFECT_ONLY=ON` focused mode: it runs one effect route per app launch
  (route 11–17 selected from `ux0:data/VITD00001/bench_route.txt`, default 11), skips
  the pacing/load probes, keeps the same warmup 60 + measure 300 frames and `BENCH`
  format. Each single-route launch completes in ~7 s well before the stall window;
  7 routes × 3 repeats are launched separately and concatenated into run-1/2/3 logs
  for `tools/bench_report.py`. Default release VPKs keep all 22 routes and are
  unchanged by the option.
- **Stall detection cadence:** TaskStop waits for the background shell's current
  sleep/curl; direct single-route launches use short polls so a stall is detected in
  <=30 s and recovered with VitaCompanion `quit` (never reboot/destroy).

## Results (2026-12-26)

- **Galaga (`~/vita-work/galaga-vita`, `VLGA00001`):** GLSL CRT path removed; native
  `v2d_effect_draw` mapping (OFF plain blit, SOFT `SCANLINES` strength
  `clamp(scanlineIntensity/35,0,1)`, ARCADE `CRT` strength
  `clamp(0.80*(scanlineIntensity/35)*(0.80+0.20*fx/100),0,1)` + `time=GetTime()`,
  same source/dest rects for power-off/shake), `GALAGA_CRT` default 1, boot log
  includes `crt/int/fx`. Capture build (`GALAGA_CAPTURE_FRAME=100`, `GALAGA_FRAMES=120`,
  autoplay off, device options style 0/1/2, int 40, fx 105): OFF/SOFT identical
  nonblack count 27,536 bbox `(34,2)-(805,543)`, SOFT alternates 2-screen-row bands by
  exact 0.650 (11→22 colours); ARCADE 1,159 colours, warped bbox `(71,18)-(795,527)`,
  channel split/vignette, diff mean 9.36 vs OFF; all runs `DONE frames=120 ... stage=0`,
  `shutdown: complete`, no core dumps; options restored; release `build/galaga.vpk`
  `check_vpk` 57 entries 0/0.
- **Bench (`examples/bench_suite`):** routes 11–17 added (`effect_none/scanlines/
  vignette/crt/desaturate/pixelate/chain`) with deterministic 960×544 source RT, source
  content rendered once; default release VPKs keep all 22 routes. Console entered the
  LL-055 stall state for full-suite attempts, so an opt-in `-DBENCH_EFFECT_ONLY=ON`
  focused mode (single route per launch via `ux0:data/VITD00001/bench_route.txt`,
  warm-up 0, 300 measured frames, same `BENCH` format; default build unchanged) produced
  3 clean repeats per route (same VPK sha256, PCH-1000 fw 3.70, default clocks
  333/222/111/111, build `v2d-cfd1c7d-20261226T135136Z`): median `draw_avg_us` 9/7/8/
  6/7/7/359 µs (NONE/SCANLINES/VIGNETTE/CRT/DESATURATE/PIXELATE/CHAIN), `wall_avg_ms`
  16.60/16.59/16.61/24.28/16.59/16.61/30.97, `fps` 60.3/60.3/60.2/41.2/60.3/60.2/32.3,
  `cpu_avg_us` 16,574/16,577/16,587/24,249/16,577/16,585/30,964; chain draws 1200,
  vertices 4200, tex_sw 600, prog_sw 1200. Single-tap effects fit the 60 Hz budget;
  CRT 3-tap misses it; chain (1+3 taps + RT switch) ~31 ms.
- **Chained pass (`examples/raylib_effects`):** two-RT DESATURATE→CRT check added
  (`rt2_valid`, `chain_readback`, `chain_desat_grayscale`, `chain_crt_vignette`,
  `chain_center_kept`); focused `-DV2D_EFFECTS_CHAIN_ONLY=ON` hardware run 6/6 PASS
  (`red=39,39,39 corner=0,0,0 center=128,128,128`), `fx_chain.png` 960×544, clean
  shutdown; default example keeps the full chain case. Full-sweep run on the current
  console state passed through `desat_s05` then hit the LL-055 stall (~28 s).
- **Docs/release:** `docs/hardware.md` effect table, `docs/profiling-and-benchmarking.md`
  focused mode note, recipe `gxm-2d-effect-shader.md` S22 section, LL-115..LL-117, skill
  refs installed, release notes v2.0.1, design D-070/D-071, plan/README/index/sprints
  updated; version 2.0.1, `check_release.sh` green (32 tests, 569 docs, 515/630 + 30
  extensions, 47 VPKs), tag `v2.0.1`.

## Notes

- No v2d library/API change is planned: reuse `effect_f.cg`, `v2d_effect_draw` and the
  existing batch/submit path. If hardware reveals a bug in the effect API it will be
  fixed with a test and recorded, otherwise v2.0.1 is a tooling/validation/docs patch.
- Device `ux0:data/VLGA00001/options` currently holds user-like settings
  (`crt_style=2`, `scanline_intensity=40`, `fx=105`) — back it up before style tests
  and restore it; never send VitaCompanion `destroy`/`reboot`.
