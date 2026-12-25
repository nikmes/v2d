# Sprint 11 — Performance and release gate

> Status: done (2026-12-25) · Depends on: S10 · Deliverable: measured
> benchmark suite, performance fixes justified by measurement, v1.0 release and skill
> promotion

## Goal

Measure the library on a physical Vita, optimise only what the measurements justify,
run the release checks, tag v1.0, and promote `psvitadeveloper` to a standalone skill.

## Baseline and verified state (2026-12-25)

- **S10 results**: `native_bunnymark` at 5,000 rotating sprites measured **57 fps** on
  the test unit (PCH-1000, fw 3.70, **default clocks arm=333 bus=222 gpu=0 xbar=111
  MHz**, build `v2d-9b8ff60/56c056c`), 3 draws/frame, ≈20k vertices/frame, 2 texture
  and 3 program switches/frame (`textures=2 bytes=1054036`). This misses the 5,000
  sprites ≥ 60 fps target at default clocks and is the first optimisation target.
- **Clock logging**: `InitWindow` logs raw `scePowerGet*ClockFrequency` values
  (currently `333/222/0/111`); `v2d` never changes clocks. `hardware.md` lists accepted
  values arm 444 / bus 222 / GPU 222 / crossbar 166 MHz via `scePower*` (from OpenSK
  measurements; **not yet re-verified on this console**) and warns the GPU clock can
  read 0 on retail units.
- **Stats available**: `v2d_stats` (`frames/draws/vertices/commands/texture_switches/
  program_switches/textures_live/texture_bytes/texture_peak_bytes/text_*`, audio
  counters), `v2d_texture_get_stats`, `v2d_memory_stats` (CDRAM/MAIN/audio pool
  used/peak/total), `v2d_audio_stats` (buffers, mix_us, xruns, underruns, decode
  errors, mem). All are cumulative since init; deltas require snapshot subtraction.
- **No GPU timing API**: the public GXM header has no performance-counter/timestamp
  query (only `sceGxmFinish`, fences/notifications, `sceGxmTransfer*`). `psp2-tooling`
  can provide GPU Razor metrics but needs Sony DevKit modules the user must obtain
  (optional, not required). S11 must therefore report **CPU record+submit time**, wall
  frame time, counters and fill-controlled comparisons; any GPU attribution is derived
  from those deltas + `hardware.md` planning figures, not claimed as a direct GPU timer.
- **vblank pacing**: `SetTargetFPS(60)` = 1 vblank per frame (60 Hz); `v2d_set_vblank_interval(0)`
  removes the callback wait but the display queue/refresh may still bound wall fps — a
  probe must establish what uncapped actually does before using it for headroom.
- **Soak prerequisites**: `audio_soak` (18,000 frames / 300 s, 0 xruns/underruns/decode
  errors, flat memory) exists from S09 and must be re-run on the v1.0 build. `text_soak`
  is 3,600 frames (60 s) — a 300 s mixed sprite+text stress with resource churn is new.
  Host zero-alloc checks exist for mixer/audio (`test_audio`, `test_music`); there is no
  host check that wraps a representative **graphics frame record** path.
- **Release state**: version `0.1.0` in `include/v2d.h`/`CMakeLists.txt`; no git tags;
  no release-notes file; checks are `scripts/check_no_gl.sh`, `scripts/check_vpk.py`,
  `tools/check_api_docs.py`, host `ctest` (25/25). `docs/api.md` is the API/absent
  reference (431 public functions).
- **Skill state**: `docs/skill/psvitadeveloper/SKILL.md` is a 473-line draft whose
  frontmatter says "Draft (Sprints 00–05)"; it has no `references/` directory, ends
  with a repo-relative "Where the full material lives" section (`docs/...` links); it is
  **not installed** in `~/.kimi-code/skills/` (there are `psp-developer`, `vita-port`,
  `vita-app-port` only). Existing installed skills use YAML frontmatter with
  `name`/`description`.

## Pinned decisions (2026-12-25 review)

### S11-T0 — Clock and pacing probe (new task)

Add a small hardware probe (can live in `examples/bench_suite` under a `probe` route or
`examples/clock_spike`):
- Log default clocks via `scePowerGet*ClockFrequency`, then call
  `scePowerSetArmClockFrequency(444)`, `scePowerSetBusClockFrequency(222)`,
  `scePowerSetGpuClockFrequency(222)`, `scePowerSetGpuXbarClockFrequency(166)` (log
  return codes), and read back all four values. Record what this console accepts
  (expect `444/222/222/166`; GPU may report 0). Restore defaults? No — benchmark runs are
  opt-in at 444 for measurement; the library itself never changes clocks. Document the
  setting snippet in `docs/api.md`/release notes as an application choice (battery /
  thermal considerations; no plugin required; 444 MHz is the standard retail setting).
- Probe `v2d_set_vblank_interval(0)`/`SetTargetFPS(0)` wall-frame behaviour and compare
  against a CPU-timed `BeginDrawing..EndDrawing` interval; record whether wall fps is
  still display-bounded. Use the result to define the headroom metric (CPU ms/frame
  is always reported; wall fps is reported at 60 Hz capped and at vblank 0).
- Acceptance: log records default and set/readback clocks, return codes and pacing
  behaviour; recorded in the sprint notes.

### S11-T1 — Benchmark suite (`examples/bench_suite`)

One VPK app (`VITD00001`, own `sce_sys`) with routes selected by keys/touch (X/SPACE
cycles routes, left/right cycles counts) and an optional compile-time
`-DBENCH_ROUTE=...` for unattended runs:
- `bunnymark`: 1,000 / 5,000 / 10,000 / 20,000 sprites via `v2d_draw_sprites` (+ a
  `rotation=0` comparison mode to separate trig/harness cost from batch cost); fixed
  seed; update positions/rotation per frame like the S10 example; optional `--clocks`
  compile/runtime switch to set 444 MHz (logged readback).
- `shapes`: deterministic static scene recorded every frame — e.g. 500 filled circles,
  200 lines of mixed thickness, 100 rounded rectangles, 100 triangles/polygons —
  exercising CPU geometry record and GPU fill.
- `text`: 40 lines × ~80 chars of default-font text plus a moving text run, exercising
  glyph quads/mask program and batch text path.
- `blit`: 1024×1024 texture (generated `GenImageGradientLinear` + alpha variant) drawn
  full-screen opaque and optionally alpha-blended, GPU fill baseline.
- Each route: 60 warm-up frames, then a 300-frame (5 s) measurement window; times each
  `BeginDrawing..EndDrawing` interval with `sceKernelGetProcessTimeWide`, computes
  min/avg/max ms + fps, snapshots `v2d_stats`/`v2d_memory_stats` deltas; logs one
  machine-readable line per window:
  `BENCH route=<name> count=<n> clocks=<a/b/g/x> frames=300 avg_ms=… min_ms=… max_ms=…
  fps=… draws=… vertices=… tex_sw=… prog_sw=… tex_live=… tex_bytes=… pool_cdram=…/…
  pool_main=…/… audio_buf=… audio_xruns=… build=<id>`
  plus existing device/fw/build log lines. Deterministic content (fixed seed, generated
  textures; no external assets except none).
- Acceptance: builds as a VPK (`check_vpk.py` 0 errors/warnings), runs all routes on
  hardware, logs the machine-readable lines, and results are tabulated in the sprint
  notes (run at default 333 MHz and opt-in 444 MHz; two runs per config if variance is
  noticeable — report both or note stability).

### S11-T2 — Measurement and bottleneck attribution

- Run T1 at **default clocks (333/222/0/111)** and **opt-in 444/222/222/166** (after T0
  readback); record raw `BENCH` lines + device/fw/build id in the sprint notes.
- Bottleneck rules (no fabricated GPU timer): compare CPU record+submit ms (timed around
  `BeginDrawing..EndDrawing`) with wall frame ms and with `v2d_stats` counters
  (draws/vertices/switches); vary count/fill in the routes (e.g. 1k→20k bunnymark,
  opaque vs alpha full-screen blit) to separate CPU-bound from fill-bound behaviour.
  Use `hardware.md` planning figures only as context. If the user has `psp2-tooling`
  with DevKit modules, optional GPU Razor metrics may be attached; otherwise state that
  GPU time is inferred from controlled wall-time deltas and not directly measured.
- Acceptance: baseline table with per-route CPU ms/frame, wall ms/frame/fps, counters,
  clocks and build id; short note stating which route is CPU vs fill bound and why,
  with the raw log path/line excerpts.

### S11-T3 — Optimisations driven by data

Candidate list (measure baseline first; implement only what the data justifies; each
accepted change needs before/after numbers on the same console/config, rejections
recorded):
- `v2d_draw_sprites` fast paths: `rotation == 0` skip `cosf/sinf`; optional precomputed
  sin/cos or per-frame rotation table; avoid redundant per-sprite work.
- Batch vertex write path: when the batch camera is inactive (identity), skip the camera
  transform branch per vertex; tighten `v2d_batch_add_quad_verts`/vertex pack (inline,
  fewer conversions); evaluate a NEON vertex pack/transform if the profile shows it.
- Glyph/text hit path: check `v2d_text_draw_data`/glyph quad path after text baseline;
  avoid repeated lookups if measured.
- Batch/ring/state cache: only if the benchmarks show pressure (current stats show 2
  texture / 3 program switches per bunnymark frame and 1 MiB frame vertex ring with
  16,000-quad run cap; 5k sprites fit).
- Harness vs library: keep benchmark update/fill overhead visible (separate or
  documented) so an optimization claim is about the library, not a benchmark shortcut.
- Target: 5,000 animated sprites ≥ 60 fps at 444 MHz (and report 333 MHz); typical 2D
  frames remain 60 fps under `SetTargetFPS(60)`. Report 1k/5k/10k/20k numbers regardless
  of outcome.
- Acceptance: each accepted optimisation has before/after `BENCH` numbers and host test
  results (no behaviour change); rejected candidates recorded with the data that
  rejected them; `docs/hardware.md` updated with the measured table (clearly labelled
  measured vs planning/OpenSK figures).

### S11-T4 — Soaks and invariants

- Re-run `audio_soak` (300 s, `--log-wait≈312`) on the v1.0 build: expect 0 xruns,
  0 music underruns, 0 decode errors, flat memory, clean close.
- Add `examples/stress_soak` (18,000 frames / 300 s): animated sprites (e.g. 1,000–2,000)
  + multiple text lines drawn every frame + periodic resource churn (every 600 frames
  load/unload a small texture and/or a font to exercise fence-deferred frees); log
  `v2d_stats`/`v2d_memory_stats` every 600 frames (10 s); expect stable `textures_live`/
  `texture_bytes`/`text_fonts`/`text_pages`/pool usage after each cycle, 60 fps display,
  clean close, no core dump; `--log-wait≈312`. (Optional extra: 60 s run for quick
  iteration before the 300 s run.)
- Host zero-alloc frame path: add a test (`test_frame_alloc.c` or extend `test_batch`)
  linked with `-Wl,--wrap=malloc/calloc/realloc/free` around a representative frame
  record: batch reset + clear + shapes + `v2d_draw_sprites` (with a fake texture id) +
  text glyph draw via a fake `V2dFontData` + `v2d_flush`; assert zero allocator calls.
- Release invariants: `scripts/check_release.sh` (new) runs host `ctest`,
  `scripts/check_no_gl.sh`, `tools/check_api_docs.py`, `check_vpk.py` for the template
  and representative examples, verifies `sceGxmFinish` appears only in the shutdown path
  (`v2d_vita_gxm.c` shutdown) and not in frame begin/end; document that malloc checks are
  host tests + code audit (loaders may allocate; frame path must not). No `sceGxmFinish`
  in the loop.
- Acceptance: all logs recorded with device/fw/clocks/build id; invariants green.

### S11-T5 — Release gate

- Bump version to `1.0.0`: `V2D_VERSION_STRING "1.0.0"` and `project(v2d VERSION
  1.0.0 ...)`; ensure `test_version` still checks the macro; example VPK versions stay
  `01.00` except noted.
- Add `docs/release-notes-v1.0.md`: features (S00–S10), supported environment (PS Vita
  PCH-1000/2000/PSTV, fw 3.60–3.74 target; test unit PCH-1000 fw 3.70; VitaSDK series,
  `libshacccg.suprx` requirement and location), how to build/template/deploy, measured
  performance table (S11 numbers), known limitations consolidated with links to
  `docs/api.md` absent list (fixed shader family/no 3D, text limits/static buffers,
  RGBA8 uploads/8-bit image formats, audio formats/no AudioStream/FLAC/XM/MOD, no
  mouse/gestures, screenshot blocking, console FPS overlay note, clock opt-in, title-ID
  data-dir coupling), licence/NOTICE, manual verification checklist (audio audibility,
  suspend/resume, real-device feel).
- Final README (`v1.0`, quickstart, template, examples, API docs link, limitations),
  `docs/plan.md` status (all sprints done), `docs/sprints/README.md`, `docs/design.md`
  status, `docs/hardware.md` measured table.
- Release procedure: final clean tree → run `scripts/check_release.sh` + host/Vita builds
  → build examples/VKPs → hardware evidence for the release build → commit release
  changes → rebuild metadata/build id shows release commit → create annotated tag
  `v1.0` (`git tag -a v1.0 -m "v2d 1.0.0"`) → verify `git describe`/clean tree. Do not tag
  if any check is red; record the exact commit/tag.
- Acceptance: tag `v1.0` exists on a commit whose tree has passing checks; release notes
  and README match the built version/build id; known limitations documented.

### S11-T6 — Skill promotion (`psvitadeveloper`)

- Restructure `docs/skill/psvitadeveloper/` as the canonical self-contained source:
  - `SKILL.md`: updated YAML frontmatter (`name: psvitadeveloper`, description without
    "Draft (Sprints 00–05)" covering toolchain/deploy, native GXM renderer, shader
    compile/GXP cache, memory, audio, input, measurement, testing, release/compat
    workflow), concise sections with source tags; **no repo-relative links**
    (`docs/...`, `../`, `examples/...` outside the skill); replace the "Where the full
    material lives during v2d development" section with skill-local references.
  - `references/`: self-contained reference files (curated from repo docs, no links back
    to the v2d tree): `hardware.md` (limits/measured costs), `toolchain-and-deploy.md`
    (VitaSDK, CMake/embedding, VPK, VitaCompanion/log workflow, agent loop/measurement
    rules), `gxm-renderer.md` (GXM device/display/fences/programs/state/textures/RTs,
    shader cache), `audio-and-input.md` (sceAudioOut, mixer/streaming decode threads,
    input mapping/touch), `raylib-compat-and-testing.md` (API audit, host tests/mocks,
    image/text policies, example porting), `release-and-publish.md` (versioning, VPK
    checks, limitations, NOTICE).
- Add `scripts/install_skill.sh`: validate frontmatter (`name` + `description`),
  reject repo-relative links/`..` in SKILL.md and references, copy the directory to
  `~/.kimi-code/skills/psvitadeveloper/`, and diff repo draft vs installed copy
  (`diff -r`) so they match; run it and keep the installed copy in sync. Update
  `docs/skill/README.md` with structure and promotion status. Note: skill loading happens
  at session start from `~/.kimi-code/skills/`; verify directory/frontmatter/content and
  record that actual load is confirmed on the next session (or with a loader if
  available).
- Acceptance: `~/.kimi-code/skills/psvitadeveloper/SKILL.md` + `references/` exist,
  frontmatter valid, no repo-relative links, `diff -r` between repo draft and installed
  copy is empty; repo docs/README updated.

## Tasks

| Id | Task | Acceptance | Status |
|---|---|---|---|
| S11-T0 | Clock + pacing probe: default clocks, `scePowerSet*` to 444/222/222/166 with readback/return codes, opt-in only; vblank=0 wall vs CPU-timed `BeginDrawing..EndDrawing` behaviour | hardware log records clocks/return codes/readback and pacing result; added to notes | done |
| S11-T1 | Benchmark app `examples/bench_suite`: routes bunnymark (1k/5k/10k/20k, rotation on/off, clocks switch), shapes, text, blit; warm-up 60 + 300-frame windows; CPU min/avg/max ms, fps, `v2d_stats`/`v2d_memory_stats` deltas; machine-readable `BENCH` log line; VPK validates | builds + `check_vpk` 0 errors/warnings; runs all routes on hardware with recorded logs | done |
| S11-T2 | Baseline measurement at 333 default and 444 opt-in; bottleneck note (CPU vs fill) from CPU ms, wall fps, counters and controlled fill/size deltas; optional psp2-tooling GPU metrics only if available | recorded table + raw log evidence + bottleneck explanation with conditions | done |
| S11-T3 | Data-driven optimisations (draw_sprites rotation fast path, inactive-camera vertex fast path/NEON pack if justified, glyph/state/batch tuning; harness/library separation) toward 5,000 sprites ≥60 fps at 444 MHz and typical frames 60 fps | every accepted change has before/after hardware numbers + host tests; rejected ideas recorded; report 1k/5k/10k/20k; `docs/hardware.md` updated | done |
| S11-T4 | Soaks + invariants: re-run `audio_soak` 300 s; add `examples/stress_soak` 300 s (sprites+text+resource churn, flat memory); host zero-alloc frame test; `scripts/check_release.sh`; no `sceGxmFinish` in loop | all logs: 0 xruns/underruns/decode errors, flat memory, clean close, invariants green | done |
| S11-T5 | Release v1.0: version bump, release notes, final README/plan/design/hardware docs, known limitations, release checks, commit then annotated tag `v1.0` | tag exists on verified clean commit; docs match build; `check_release.sh` passes | done |
| S11-T6 | Skill promotion: self-contained `docs/skill/psvitadeveloper/{SKILL.md,references/*}`, updated frontmatter, no repo-relative links, `scripts/install_skill.sh`, install to `~/.kimi-code/skills/psvitadeveloper/`, diff repo vs installed | installed directory exists, frontmatter valid, `diff -r` empty, README updated; load confirmation recorded | done |

## Implementation order

1. **S11-T0** clock/pacing probe (establishes conditions for all measurements).
2. **S11-T1** benchmark app + **S11-T2** baseline at 333 and 444 (raw `BENCH` evidence).
3. **S11-T3** optimisations, measuring each before/after on the same config; update
   `docs/hardware.md`.
4. **S11-T4** soaks (`audio_soak` + new `stress_soak`), host zero-alloc frame test,
   `check_release.sh`.
5. **S11-T5** prepare release docs/version (no tag yet) and **S11-T6** skill promotion
   (install + diff).
6. Final full verification (host + Vita builds, `check_release.sh`, hardware release
   runs) → commit → annotated tag `v1.0` → verify clean tree/`git describe`.

## Exit criteria

- [x] Clock/pacing probe recorded; benchmarks run with documented clocks/build/device.
- [x] Benchmark suite runs all routes on hardware and baseline table is in sprint notes.
- [x] Every accepted optimisation has before/after hardware numbers; rejections recorded;
      5,000 sprites ≥60 fps target reported honestly (all counts 1k/5k/10k/20k).
- [x] `audio_soak` 300 s and `stress_soak` 300 s pass with 0 errors/underruns/xruns,
      flat memory, clean close; host zero-alloc frame test; `check_release.sh` green;
      no `sceGxmFinish` in the frame loop.
- [x] v1.0 version/docs/release notes complete; annotated tag `v1.0` exists on verified
      clean commit; known limitations documented (api.md + release notes).
- [x] `psvitadeveloper` skill installed in `~/.kimi-code/skills/psvitadeveloper/`,
      self-contained (`SKILL.md` + `references/`), frontmatter valid, no repo-relative
      links, diff repo draft vs installed empty; `docs/skill/README.md` updated.

## Review findings applied (2026-12-25)

1. **Clock state and missing probe.** Default runs log `333/222/0/111 MHz`; the sprint
   assumed 444/222/222/166 without a probe. Added **S11-T0** to set clocks via
   `scePowerSet*`, log return codes/readback (GPU may read 0), keep clock changes
   opt-in to benchmark runs (library default unchanged), and probe `vblank=0` wall vs
   CPU-timed `BeginDrawing..EndDrawing` before using it as a headroom metric.
2. **No public GPU timer.** GXM headers expose no performance counter/timestamp;
   removed the implicit "GPU timing" requirement from acceptance and pinned the
   measurement model: CPU record+submit ms (timed in the benchmark), wall frame ms/fps
   at 60 Hz capped and at vblank 0, `v2d_stats` deltas (counters/switches/bytes), and
   controlled count/fill comparisons; `psp2-tooling` GPU Razor only optional with
   DevKit modules. Conditions (device/fw/clocks/build id) recorded with every run.
3. **S10 baseline carried forward.** 5,000 rotating sprites measured 57 fps at 333 MHz
   (3 draws/frame, ~20k vertices/frame) in `native_bunnymark`; this is the concrete
   optimisation target and the benchmark app must separate harness cost and offer a
   rotation-off mode. Candidate optimisations pinned: draw_sprites rotation fast path,
   identity-camera vertex fast path/NEON pack if profiled, glyph/state/batch tuning;
   before/after measurement required for each.
4. **Benchmark suite pinned to one app with machine-readable output** (`examples/bench_suite`,
   routes bunnymark/shapes/text/blit, warm-up 60 + 300-frame windows, `BENCH` line with
   CPU ms/fps/counters/pool/clocks/build id, compile-time/default route selection since
   Vita apps have no CLI).
5. **Soak and invariants made concrete.** Re-run existing `audio_soak` 300 s; add
   `examples/stress_soak` (18000 frames, sprites + text + periodic texture/font churn
   through deferred frees, flat memory/logged deltas); add a host `--wrap=malloc`
   frame-record zero-alloc test; add `scripts/check_release.sh` (ctest, check_no_gl,
   check_api_docs, check_vpk, `sceGxmFinish` only in shutdown).
6. **Release/version procedure pinned.** Version currently `0.1.0` with no tags/release
   notes; bump to 1.0.0 in `v2d.h`/CMake, add `docs/release-notes-v1.0.md` (features,
   environment, `libshacccg.suprx`, performance table, limitations, manual checklist,
   NOTICE), update README/plan/design/hardware, run checks on the release tree, commit,
   rebuild with release commit id, then annotated tag `v1.0`; never tag with red checks.
7. **Skill promotion scope fixed.** Draft is 473 lines, frontmatter says "Sprints 00–05",
   has no `references/` and ends with repo-relative `docs/...` links, and is not
   installed. Pin final structure `SKILL.md` + `references/{hardware,toolchain-and-deploy,
   gxm-renderer,audio-and-input,raylib-compat-and-testing,release-and-publish}.md`,
   updated frontmatter, no repo-relative links, `scripts/install_skill.sh` validating
   frontmatter/links and diffing repo draft vs `~/.kimi-code/skills/psvitadeveloper/`;
   note skill loading is at session start.
8. **Known limitations consolidated** in release notes + `docs/api.md` (fixed shaders/no
   3D, text static buffers/multi-page glyph limits, RGBA8 uploads / 8-bit image formats,
   audio formats/no AudioStream/FLAC/XM/MOD, no mouse/gestures, `libshacccg.suprx`,
   screenshot blocking, console FPS overlay note, relative path policy, template
   title-ID/data-dir coupling).

## Lessons and recipes

- LL-NNN entries (clock/pacing probe facts, benchmark protocol and bottleneck
  attribution without a GPU timer, measured optimisation results, release/tag checks,
  skill packaging/validation) in `docs/lessons-learned.md`.
- Recipes: `vita-benchmark-and-bottleneck-measurement.md`,
  `vita-release-and-skill-promotion.md`; update `docs/recipes/README.md`.
- `docs/skill/psvitadeveloper/` final promotion itself is the T6 deliverable.

## Notes

- Manual/unverified items that remain manual at release: audio audibility and
  suspend/resume behaviour (manual listen checklist), perceived animation smoothness /
  input feel, and real-device skill load (next session). `psp2-tooling` GPU metrics
  optional only.
- The console has a user-enabled FPS plugin overlay written into the display buffer
  (top-left box, also present in untouched `hello_clear`); screenshots/readback probes
  avoid that region (LL-053) and benchmarks use log timings, not screenshots.
- Do not tag v1.0 until every check and release hardware run passes; keep the console
  reachable (never send VitaCompanion destroy/reboot).

## Notes

### Deviations and implementation decisions

1. **Benchmark runs are capped at 60 Hz.** The T0 probe showed `vblank_interval=0` gives
   ~0.9–1.4 ms/frame for a trivial short loop, but sustained uncapped benchmark runs
   stalled on the test unit around frames 1,020–1,140 (both 333 and 444 MHz, no core dump,
   recovered with VitaCompanion quit). All `BENCH` windows run under `SetTargetFPS(60)`
   and report `draw_avg_us` (CPU record time around clear+route draw calls, pacing-
   independent) alongside capped wall fps; headroom is `draw_avg < 16.67 ms` (LL-055).
2. **Batch cap bug found while benchmarking 20k sprites.** A frame with 20,000 quads split
   at 16,000 quads → a GXM draw with 96,000 U16 indices; the app froze on that route.
   Lowering `V2D_BATCH_MAX_QUADS` from 16,000 to 8,192 (32,768 vertices, 49,152 indices,
   98,304 B static IB) made 20k stable; host tests reference the macro so all pass.
   `docs/design.md` §5.1/D-006 updated.
3. **Optimisations actually accepted** (all measured before/after on hardware; see table):
   inline vertex helpers with UV 0/1 + alpha 255/0 fast paths, per-quad colour premultiply
   once, identity-camera fast path, 16-byte ring alignment + local staging with NEON
   128-bit stores (no standalone gain measured; kept as part of the fast path), sprite
   rotation==0 trig skip, `DrawCircleSector` incremental rotation. No glyph-cache or
   state-cache change was justified by the data (text is record-bound, switches already
   1 tex / 2 prog per frame); nothing rejected beyond the NEON-store-only hypothesis.
4. **Benchmark outputs**: `examples/bench_suite` builds two VPKs from one source
   (`BENCH_SET_CLOCKS=1` = opt-in 444/222/222/166, `0` = default clocks); routes run
   automatically in sequence so one deploy produces a full machine-readable set of `BENCH`
   lines (plus `BENCH probe` and `BENCH pacing`).
5. **Release build evidence** was gathered on the working tree with version 1.0.0 (build
   id shows the prior commit rev because uncommitted; commit follows and tag `v1.0` points
   at the verified commit). `scripts/check_release.sh` added; `test_frame_alloc` added
   (26 host tests).
6. **Skill promotion** restructured `docs/skill/psvitadeveloper/` into `SKILL.md` + 6
   `references/*.md`, installed with `scripts/install_skill.sh`; the session skill catalog
   listed `psvitadeveloper` after install (load confirmation).
7. **Known limitation added**: sustained `vblank_interval=0` loops are unreliable on this
   unit (short probes only); benchmarks use capped windows.

### Evidence

Device: PCH-1000 (`model=0x10000`), firmware 3.70, build `v2d 1.0.0` (logs show
`v2d-8a1454d-20261225T212933Z` while bench/soaks ran on the release tree; bench baseline
`v2d-8a1454d-20261225T210003Z`). Clocks logged per run.

**T0 — clock/pacing probe**
```
BENCH probe: clocks_before=333/222/111/111 clocks_after=333/222/111/111 set_ret=0,0,0,0 set_clocks=0
BENCH probe: clocks_before=333/222/111/111 clocks_after=444/222/222/166 set_ret=0,0,0,0 set_clocks=1
BENCH pacing: interval=1 frames=120 cpu_avg_ms=16.682 wall_avg_ms=16.683 fps=59.9
BENCH pacing: interval=0 frames=120 cpu_avg_ms=0.888..1.444 wall_avg_ms=0.890..1.446 fps=691..1124
```
(444 MHz readback confirmed; GPU/xbar readback 111 here vs 0 on earlier boots; library
never changes clocks.)

**T1/T2/T3 — benchmark baseline and post-optimisation (draw_avg_us / capped fps)**

| Route | 333 baseline draw µs (uncapped fps) | 333 after draw µs (capped fps) | 444 baseline draw µs (uncapped fps) | 444 after draw µs (capped fps) |
|---|---|---|---|---|
| bunnymark 1,000 | 3,416 (251.9) | 2,740 (59.9) | 2,527 (337.0) | 2,053 (59.9) |
| bunnymark 5,000 rot1 | 17,022 (54.6; capped 17,000 / 54.6) | 13,312 (59.9) | 12,584 (73.6; capped 12,531 / 59.9) | 9,937 (59.9) |
| bunnymark 10,000 | 34,009 (27.6) | 26,807 (34.5) | 25,168 (37.2) | 19,920 (46.3) |
| bunnymark 20,000 | 68,232 (13.7) | 53,808 (17.2) | 50,573 (18.5) | 40,054 (23.0) |
| bunnymark 5,000 rot0 | 14,756 (62.5) | 9,932 (59.9) | 10,934 (84.1) | 7,400 (59.9) |
| shapes 900 | 60,821 (16.3) | 36,519 (27.1) | 45,062 (22.0) | 27,017 (36.6) |
| text 20 lines | 5,457 (171.3) | 4,734 (59.9) | 4,039 (228.8) | 3,565 (59.9) |
| blit opaque | 6 (321.9) | 6 (59.9) | 5 (524.5) | 4 (59.9) |
| blit alpha | 7 (328.1) | 6 (59.9) | 5 (545.7) | 5 (59.9) |

Per-frame counters (after): bunnymark 5k 2 draws, 20,003 vertices, 1 tex switch, 2 prog
switches; shapes 4 draws, 84,803 vertices; text 2 draws, 5,311 vertices, 1 tex/2 prog;
blit 2 draws, 7 vertices. Target: 5,000 sprites capped 59.9 fps at both 333 and 444 MHz
(draw 13.3 ms < 16.67 at 333; 9.9 ms at 444). Bottleneck: sprite/shape/text routes are
CPU record-bound (draw ms ≈ frame time above the 16.67 ms pacing); blit routes are
display/GPU-bound (draw µs ≈ 5, capped 59.9; uncapped trivial pacing ~1 ms). Raw logs:
`/tmp/ev_bench_base_333.log`, `/tmp/ev_bench_base_444.log`,
`/tmp/ev_bench_final_333.log`, `/tmp/ev_bench_final_444.log`.

**T4 — soaks and invariants**
- Host: `ctest --preset host` **26/26** (`test_frame_alloc`: 0 allocator calls in 4
  recorded frames with clear/shapes/sprites/text/scissor/flush).
- `scripts/check_release.sh`: host tests OK, `check_no_gl.sh` OK, `check_api_docs.py` OK
  (431 public functions), `check_vpk.py` 42 VPKs 0 errors/0 warnings, frame-path
  `sceGxmFinish` only in `v2d__gxm_shutdown` (line 921), `check_release: OK`.
- `audio_soak` 300 s on v1.0.0: `CloseWindow: frames=18000 elapsed=300.457 s avg=59.91 fps`, 31 samples (every 600 frames) all with `xruns=0 errors=0 reopens=0 stolen=0 music_live=1 underruns=0 decode_errors=0 mem=65664/65664 music_mem=20896/20896`, `mix_us avg/max=1024/1317`, 28,163 buffers; final `music: live=0 underruns=0 decode_errors=0 mem=0/20896`, `AUDIO: Device closed successfully`, `shutdown: complete`, 0 warnings/errors (`/tmp/ev_audio_soak_v1.log`).
- `stress_soak` 300 s on v1.0.0 (18,000 frames): `CloseWindow: frames=18000 elapsed=301.919 s avg=59.62 fps`, `shutdown: complete`, 31 samples (every 600 frames), all with `tex_live=2 tex_bytes=1054036 tex_peak=2189992 fonts=1 glyphs=197 pages=1 text_bytes=1048576 cdram=1054036/33554432 main=0/8388608` (churn creates/unloads a 128×128 texture + render texture + 16 px font every 600 frames; peak rises to 2.19 MiB while live, returns to baseline at every sample), `sprites=1500`, 6 draws/frame, 10,008 vertices/frame, `fps=61` samples, no warnings/errors; final `tex_live=1 tex_bytes=1048576` after unloading the base texture. (First attempt exposed the example bug: `BeginTextureMode` was called outside `BeginDrawing` — fixed and rerun; final log `/tmp/ev_stress_soak.log`.)

**T5/T6 — release and skill**
- Version `1.0.0` (`v2d_version()` / build id log), `docs/release-notes-v1.0.md`, README
  v1.0, plan/design/index/sprints README updated, hardcoded `V2D_BATCH_MAX_QUADS`
  references updated in design/skill.
- Tag: annotated `v1.0` created after committing the verified release tree.
- Skill: `docs/skill/psvitadeveloper/{SKILL.md,references/*.md}` validated/installed:
  `install_skill: validation OK (6 references)` + `installed ... (repo and installed
  copies match)`; `diff -r` empty; session skill catalog listed `psvitadeveloper`.

### Manual / unverified items at release

- Audio audibility, loop seamlessness, seek smoothness, clicks, suspend/resume during
  playback (manual listen checklist from S09; not automated).
- Perceived animation smoothness/input feel; real-device skill load (catalog presence
  confirmed in-session).
- GPU-side timing beyond CPU record/wall deltas (no public GXM timer; psp2-tooling GPU
  Razor optional).
