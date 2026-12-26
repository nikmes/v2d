# v2d 1.7.0 release notes

Profiling and benchmarking infrastructure release (Sprint 18). Adds an opt-in in-library
profiling API and HUD, extended benchmark workloads and variants, repeatable device-run
and report/compare tooling, profiling/vitagprof build helpers and read-only tool/plugin
detection. No raylib API coverage changes: the ledger stays **515/630 implemented, 115
absent**, six areas at 100%; v2d native extensions grow from 23 to 29 (documented public
functions **568**).

## Highlights

- **In-library profiling API (`include/v2d.h`):** `v2d_prof_begin`, `v2d_prof_end`,
  `v2d_prof_reset`, `v2d_prof_get_stats`, `v2d_prof_log`, `v2d_prof_draw_hud`, types
  `V2dProfSpan` / `V2dProfSpanStats` / `V2dProfStats`, and `V2D_PROF_BEGIN/END` macros.
  CMake option `V2D_PROFILING` (default OFF) compiles internal spans for `FRAME`,
  `RECORD`, `SUBMIT`, `WAIT`, `AUDIO_MIX`, `AUDIO_DECODE` and `INPUT` using lock-free
  atomics (no allocation/locks/logging in spans); release builds compile the spans out
  (`enabled=0`). `v2d_prof_log()` emits one machine-readable `PROF ...` line; the built-in
  HUD draws FPS and frame/audio/input span averages with existing raylib draw calls.
- **Extended `bench_suite`:** release variants unchanged (`v2d_bench` 444 MHz opt-in,
  `v2d_bench333` default); building with `V2D_PROFILING=ON` adds
  `v2d_bench_prof`/`v2d_bench_prof333` HUD variants (HUD at `(96,8)`, clear of the console
  FPS overlay). New workloads: `audio_mix` (4 sounds + callback stream + stream/mixed
  processors; logs `mix_avg_us/mix_max_us/xruns/stream_underruns/clipped`),
  `input_queries` (1000 input/mouse/gesture queries per frame) and one-shot `BENCH load`
  lines for hashes, raw DEFLATE, Base64, directory listing, file I/O and
  `ExportDataAsCode` with `BENCH loadcheck ok=1`.
- **Device runner and report/compare:** `scripts/bench_run.sh` runs N repeats through
  VitaCompanion (saves raw logs + `meta.txt`, polls the device log until a changed log
  contains `shutdown: complete`, never sends destroy/reboot); `tools/bench_report.py`
  parses `BENCH`/`PROF` lines, reports median/min/max (table/JSON/CSV), compares
  baseline/candidate and rejects mismatched routes/counts/rot/clocks/frames/hud/profiling
  conditions; `--self-test` runs in `check_release.sh`.
- **Profiling build and optional tools:** `scripts/profile_build.sh` builds
  `build/vita-prof` (`V2D_PROFILING=ON`), with optional `--gprof`/`--gprof-report` for
  vitagprof (`-pg`, non-ASLR SELF, opt-in `libc_p.a` symlink, matching-ELF gprof report)
  and `--link-libc-p`. `scripts/vita_tools_check.sh` performs read-only host/console checks
  (VitaCompanion, psp2shell, udcd_uvc, net_logging_mgr, optional ViBeS/Framecounter/FPS
  HUD entries, vitagprof, gprof, ffmpeg, 3.65-only psp2-tooling/vita-agent-use notes) and
  prints manual setup hints without editing tai config, downloading binaries or rebooting.
- **Template integration:** `templates/v2d_game` supports `-DGAME_PROFILING=ON` (forwards
  `V2D_PROFILING=ON`, toggles `v2d_prof_draw_hud(96,8)` with SELECT/`KEY_TAB`, logs
  `v2d_prof_log()` at exit).

## Validation

- Host tests: **30/30** (`ctest --preset host`), including new `test_profiling` (span
  accumulation/reset, overlap, invalid spans, macro gating, `PROF` log keys). A separate
  host build with `-DV2D_PROFILING=ON` also passes 30/30 with macro spans active.
- Release gate: `scripts/check_release.sh` green — host tests, no-GL, API docs (568),
  ledger check (515/115, 29 extensions), `bench_report.py --self-test`, 46 default VPKs,
  frame invariants. The template profiling build (`-DGAME_PROFILING=ON`) produces a valid
  VPK (`check_vpk.py` 0 errors).
- Hardware (PCH-1000 fw 3.70, default clocks 333/222/111/111 unless noted), 3-repeat
  release baseline (`scripts/bench_run.sh --variant release333 --repeats 3`,
  `ux0:data/VITD00001`):

| Route | Draw avg µs (range) | CPU avg µs | FPS | Notes |
|---|---:|---:|---:|---|
| bunnymark 1k | 2970 (2960..2977) | 16486 | 59.90 | |
| bunnymark 5k | 14540 (14510..14563) | 15670 | 59.90 | |
| bunnymark 10k | 29469 (29422..29470) | 29964 | 31.30 | |
| bunnymark 20k | 58928 (58866..58936) | 59482 | 15.60 | |
| bunnymark 5k rot=0 | 11152 (11135..11179) | 15768 | 59.90 | |
| shapes 900 | 38403 (38362..38451) | 38912 | 25.70 | |
| text 20 lines | 5088 (5079..5103) | 16682 | 59.90 | |
| blit opaque/alpha | 8 (8..9) | 16682 | 59.90 | GPU/display bound |
| audio_mix (4 sounds + stream + processors) | 7 (6..8) | 16681 | 59.90 | `mix_avg 1329 / max 1599 µs`, 0 xruns/underruns/clipped |
| input_queries (1000 iterations) | 307 (306..308) | 16682 | 59.90 | query microbenchmark |

One-shot `BENCH load` medians (10 iterations, 64 KiB unless noted): crc32 10,677 µs,
md5 4,663, sha1 7,092, sha256 7,725, deflate_compress 14,758, deflate_decompress 6,775,
base64_encode 2,099, base64_decode 2,707, dir_list (19 entries) 28,986, file_save 12,747,
file_load 7,574, export_code (4 KiB) 28,290; `BENCH loadcheck ok=1`; clean
`shutdown: complete`.

Profiling build / HUD measurements (PCH-1000 fw 3.70, default clocks, 3 repeats):

- **Spans ON, HUD off** vs release (`v2d-8911e93` builds, default clocks):
  bunnymark 5000 draw medians 14540 → 15233 µs (+4.8%), cpu 15670 → 15758 µs (+0.6%),
  59.9 → 59.7 fps; bunnymark 10000 draw 29469 → 30185 µs (+2.4%), cpu 29964 → 30694 µs
  (+2.4%), 31.3 → 30.6 fps; bunnymark 20000 draw 58928 → 60382 µs (+2.5%), cpu 59482 →
  60947 µs (+2.5%), 15.6 → 15.3 fps; shapes 900 draw 38403 → 38452 µs (+0.1%), cpu
  38912 → 38981 µs (+0.2%), 25.7 fps both; text 20 draw 5088 → 5142 µs, cpu unchanged;
  audio_mix mix avg 1329 → 1331 µs, cpu unchanged; input_queries draw 307 → 310 µs, cpu
  unchanged. Instrumentation overhead is therefore ≤~2.5% CPU on the CPU-bound renderer
  routes (draw-span deltas also include code-layout/run variation; span calls sit outside
  the measured `d0..d1` draw span), and 0 on audio/input microroutes.
- **HUD on (profiling + HUD)** vs spans-only: the HUD adds ~0.48-0.55 ms record CPU per
  frame (RECORD span avg: audio_mix 12 → 550 µs, input_queries 309 → 842 µs, bunnymark
  1000 3015 → 3497 µs, shapes 38395 → 38930 µs); bunnymark 5000 cpu 15758 → 15936 µs
  (+1.1%) and capped fps 59.7 → 59.0, shapes cpu 38981 → 39475 µs (+1.3%) / 25.7 → 25.3
  fps, bunnymark 10000/20000 within run noise (30.7/15.5 fps). HUD is Grade D:
  `bench_hud.png` 960×544 verified with the 340×78 overlay at `(96,8)` (26,520 non-bg
  pixels in the box), clear of the console Framecounter overlay `(5..88,5..24)`.
- **PROF spans (profiling build, per window, 300 samples):** e.g. bunnymark 5000:
  total avg 15,846 µs, record 15,194 µs, submit 387 µs, wait 41 µs, input 28 µs;
  text 20: total 16,682, record 12, submit 16,376 (display-queue pacing backpressure),
  wait 39, input 27 µs; shapes 900: total 38,913, record 38,395, submit 262, wait 38,
  input 29 µs; audio_mix: total 16,678, record 8, submit 16,394, wait 39, input 27,
  `audio_mix_us_avg=1342` / max 1568, audio_decode ~1 µs. `WAIT` is
  `v2d__gxm_begin` (~40 µs); main-thread pacing/display-queue backpressure appears in
  `SUBMIT` (`v2d__gxm_end`) when CPU work is shorter than the 60 Hz frame budget.
- **Tool check:** `scripts/vita_tools_check.sh` run read-only against the console:
  ports 1337/1338 reachable; Vitacompanion, psp2shell, udcd_uvc, net_logging_mgr and
  **Framecounter** are listed in `ur0:/tai/config.txt` (Framecounter is the console FPS
  overlay); ViBeS not listed; vitagprof not installed (setup hint printed); udcd_uvc
  `/dev/video0` not attached; psp2-tooling/vita-agent-use absent (fw 3.65-only).
  Validation details: 30 host tests default + `V2D_PROFILING=ON` host build 30/30; template
  `-DGAME_PROFILING=ON` VPK valid.

## Known limitations

- Profiling spans are compiled in only when the library is built with
  `-DV2D_PROFILING=ON`; release builds report `enabled=0` and `PROF` lines contain zeros.
  `v2d_prof_draw_hud` is a development overlay that adds raylib draw calls and must be
  excluded from Grade A timing windows.
- The full bench suite takes about 95-105 s at 333 MHz (20k bunnymark and shapes routes
  dominate); `bench_run.sh` therefore polls for log completion with a 180 s safety limit.
  `audio_mix` is a sustained feature microbenchmark, not a replacement for the 300 s audio
  soaks; `input_queries` measures CPU query cost, not touch/pad latency.
- `bench_report.py` compares route/clock/hud/profiling conditions, not build ids (build
  ids change with source/time); use `--allow-condition-differences` only when comparing
  configurations that intentionally differ (e.g. HUD or profiling overhead). A single run
  is an anecdote: use ≥3 repeats for claims.
- `scripts/profile_build.sh --gprof` requires the user to install Aztorius/vita-gprof into
  VitaSDK and optionally create the `libc_p.a -> libc.a` symlink with `--link-libc-p`;
  vitagprof was not installed on the test workstation, so the gprof path reports setup
  instructions and remains **build-unverified** (the script/CMake wiring and missing-lib
  handling were exercised). The `-pg`/NOASLR build path is Grade C only.
- External HUD plugins (ViBeS GPL-3.0, Framecounter with no licence file) are optional
  user-managed taiHEN plugins; scripts only detect them read-only, never install,
  download, edit tai config or reboot. Built-in HUD is the fw 3.70 default. On the test
  console Framecounter is installed (`ur0:tai/Framecounter.suprx`, the FPS overlay);
  its overlay region `(5..88,5..24)` remains reserved for pixel probes.
- psp2-tooling and vita-agent-use require firmware 3.65 (plus user-supplied Sony DevKit
  modules for psp2-tooling) and are unavailable on the fw 3.70 test unit; udcd_uvc
  `/dev/video0` was not attached on the workspace, so HUD evidence came from the in-app
  warm-up screenshot `bench_hud.png` rather than USB capture.
