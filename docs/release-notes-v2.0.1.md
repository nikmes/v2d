# v2d 2.0.1 release notes

**Effect pass in real ports, fill-cost benchmark and chained-pass verification**
(Sprint 22, 2026-12-26). Patch release: **no public API change** (the v2.0 API freeze
in [`api-stability.md`](api-stability.md) stands; 32 host tests, 569 documented public
functions, raylib ledger 515/630 + 30 v2d extensions, 47 default example VPKs).

## Highlights

### Native CRT in the Galaga Vita port (`~/vita-work/galaga-vita`, local)

- Replaced the compiled-out GLSL CRT path (`GALAGA_CRT=0`, `LoadShaderFromMemory`/
  `SetShaderValue`/`BeginShaderMode`) with `v2d_effect_draw`; `GALAGA_CRT` now defaults
  to `1` and the boot log prints `crt=int=fx=`.
- Mapping: OFF (`crtStyle 0`) = existing `DrawTexturePro` blit; SOFT (`1`) =
  `V2D_EFFECT_SCANLINES` with strength `clamp(scanlineIntensity/35, 0, 1)`; ARCADE
  (`2`) = `V2D_EFFECT_CRT` with strength
  `clamp(0.80*(scanlineIntensity/35)*(0.80+0.20*fx/100), 0, 1)` and `time=GetTime()`
  (rolling band). Source/dest rects stay identical so power on/off vertical scaling and
  screen shake still work.
- Hardware verification (PCH-1000 fw 3.70, default clocks 333/222/111/111, capture
  build `GALAGA_CAPTURE_FRAME=100`, `GALAGA_FRAMES=120`, autoplay off, device options
  `crt_style=0/1/2`, `scanline_intensity=40`, `fx=105`, original options backed up and
  restored):
  - OFF and SOFT have identical nonblack count/bbox `(34,2)-(805,543)`; SOFT darkens
    alternate 2-screen-row source-texel bands by exactly 0.650 (11→22 colours);
  - ARCADE has 1,159 colours, warped bbox `(71,18)-(795,527)`, channel split/vignette,
    mean abs diff vs OFF 9.36 (SOFT 1.45);
  - all runs: `DONE frames=120 ... stage=0`, `shutdown: complete`, no new core dumps.
- Release `build/galaga.vpk` rebuilt with `GALAGA_CRT=1`; `check_vpk.py` reports 57
  entries, 0 errors/0 warnings. The port itself remains a local sibling project outside
  this repository.

### Bench suite effect fill-cost routes (`examples/bench_suite`)

- Added routes 11–17 over a deterministic 960×544 render target (rendered once):
  `effect_none`, `effect_scanlines`, `effect_vignette`, `effect_crt`,
  `effect_desaturate`, `effect_pixelate` and `effect_chain` (DESATURATE into RT2 then
  CRT at strength 0.8). Default release VPKs keep all 22 routes (still 47 VPKs).
- Because the console entered the documented LL-055 mid-frame display/GPU stall state
  (full-suite attempts stalled at frame ~660–720 with no core dump; `hello_clear` clean),
  an opt-in focused mode was added: `-DBENCH_EFFECT_ONLY=ON` runs one route per launch
  selected by `ux0:data/<TITLE>/bench_route.txt` (11–17), skips pacing/load probes,
  keeps the same 300-frame measured window and `BENCH` format. The default build is
  unchanged.
- Focused hardware medians (PCH-1000 fw 3.70, default clocks 333/222/111/111, build
  `v2d-cfd1c7d-20261226T135136Z`, 3 clean repeats per route, same VPK sha256, 300
  frames, capped 1 vblank):

| Route | draw_avg_us | cpu_avg_us | wall_avg_ms | fps | draws / vertices |
|---|---:|---:|---:|---:|---|
| effect_none | 9 | 16,574 | 16.60 | 60.3 | 600 / 2,100 |
| effect_scanlines | 7 | 16,577 | 16.59 | 60.3 | 600 / 2,100 |
| effect_vignette | 8 | 16,587 | 16.61 | 60.2 | 600 / 2,100 |
| effect_crt | 6 | 24,249 | 24.28 | 41.2 | 600 / 2,100 |
| effect_desaturate | 7 | 16,577 | 16.59 | 60.3 | 600 / 2,100 |
| effect_pixelate | 7 | 16,585 | 16.61 | 60.2 | 600 / 2,100 |
| effect_chain | 359 | 30,964 | 30.97 | 32.3 | 1,200 / 4,200 |

- **Result:** single-tap effects fit the 60 Hz frame budget at 333 MHz; the full-screen
  CRT pass (3 texture taps + warp) misses vblank at 41.2 fps (24.28 ms, ~7.6 ms over
  16.67 ms) and the two-pass chain runs at 32.3 fps (30.97 ms). Record cost is 6–9 µs
  for one pass (359 µs for chain+RT switch), so fill dominates. The fill cost is
  per screen pixel (960×544) even when a 480×272 game canvas is scaled 2×.

### Chained pass verification (`examples/raylib_effects`)

- Added a two-render-target chain case: `rt` scene → DESATURATE (strength 1) into
  `rt2` → CRT (strength 1, time 0) to the screen, with `rt2_valid`, `chain_readback`,
  `chain_desat_grayscale`, `chain_crt_vignette`, `chain_center_kept` checks and
  `fx_chain.png` 960×544.
- Focused `-DV2D_EFFECTS_CHAIN_ONLY=ON` hardware run (build
  `v2d-cfd1c7d-20261226T140444Z`): **6/6 PASS** — red bar `(80,60)` → `(39,39,39)`
  (grayscale from pass 1), bottom-left corner `(8,536)` → `(0,0,0)` (CRT warp/vignette
  from pass 2), centre gray patch `(128,128,128)` unchanged; `fx_chain.png` saved;
  `shutdown: complete`, no new core dumps. A full sweep on the current console state
  passed all existing cases through `desat_s05` with no failures before the LL-055
  stall (~28 s); the default example keeps the chain case after the full sweep.

## Validation

- Host tests **32/32**, no-GL guard, API docs 569, ledger 515/630 (0 type mismatch) +
  30 extensions, `bench_report.py --self-test`, **47** example VPKs, frame invariants —
  `scripts/check_release.sh` green.
- Hardware: PCH-1000 fw 3.70, default clocks 333/222/111/111; logs/screenshots in
  `/tmp/s22-galaga/` (title2-style0/1/2.png + logs, options backup) and `/tmp/s22-fx/`
  (`fx_chain.png`, `log-chain-only.txt`, `focused-report.txt`, `focused-meta.txt`),
  plus `/tmp/v2d-bench/s22-effects-focused/`.
- Final 2.0.1 rebuild smoke (version string `2.0.1`, build
  `v2d-cfd1c7d-20261226T140835Z`): chain-only `v2d_effects.vpk` passed 6/6 on the
  PCH-1000 (`red=39,39,39 corner=0,0,0 center=128,128,128`, `fx_chain.png` saved,
  `shutdown: complete`); Galaga release `build/galaga.vpk` rebuilt against v2d 2.0.1
  and `check_vpk.py` remained 57 entries 0 errors/0 warnings.
- Console stall note: three full-suite bench attempts and one full effects sweep hit
  the documented LL-055 display/GPU wait stall (log stops ~10–12 s into the app, no
  core dump, `hello_clear` runs clean, `quit` works; also seen on pre-S19 builds).
  Focused single-route launches complete in ~7–10 s and are the S22 measurement
  evidence; the default VPKs and routes remain intact.

## Known limitations / notes

- No public API changes in 2.0.1; `v2d_effect_draw` is still a single fixed pass
  (chain by managing your own render targets as in `effect_chain`/`fx_chain`).
- Full-screen CRT at 960×544 costs ~24 ms/frame at default 333 MHz clocks; single-tap
  effects and NONE stay at 60 fps. For a 60 fps CRT look, use a smaller render target
  or accept it on faster clocks/frames.
- The focused build options (`BENCH_EFFECT_ONLY`, `V2D_EFFECTS_CHAIN_ONLY`) are
  diagnostic only and off by default; they do not change release VPK count (47).
- The Galaga port remains local-only (unlicensed Namco assets) outside this repository.
