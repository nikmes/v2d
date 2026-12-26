# PS Vita hardware constraints

Facts that drive v2d's design. Labels: **measured** = on a physical Vita (source named);
**documented** = SDK header or public documentation; **unverified** = to confirm on our
own console. The measured rows come from the OpenSK-Vita project's published
`HARDWARE_CONSTRAINTS.md` (firmware 3.73/3.65 units); treat them as planning figures and
re-measure on our target before depending on a number.

## CPU, memory, clocks

| Item | Value | Label |
|---|---|---|
| CPU | quad-core ARM Cortex-A9, 3 cores usable by an app (`USER_0..2`) | documented |
| Clocks accepted via `scePower*` | ARM 444 / bus 222 / GPU 222 / crossbar 166 MHz | measured |
| 500 MHz ARM | needs a plugin; not assumed | measured |
| MAIN budget (default) | 256 MiB (365 MiB with `ATTRIBUTE2=12`, closes other apps) | documented |
| CDRAM | ~110 MiB usable for GPU assets/display | measured/documented |
| PHYCONT | ~24 MiB | measured |
| newlib heap | one MAIN block at startup, default 128 MiB; size with `_newlib_heap_size_user` | measured |
| Allocation granularity | CDRAM 256 KiB, PHYCONT 1 MiB, main 4 KiB | documented |

## GPU (SceGxm / PowerVR SGX543MP4+)

| Item | Value | Label |
|---|---|---|
| Display | 960x544, RGBA8 linear surfaces, ~60 Hz vblank | documented |
| Tile | 32x32 pixels, tile-based deferred renderer (HSR) | documented |
| Vertex attributes / streams | 16 / 16 | documented |
| Texture units / uniform buffers | 16 / 14 | documented |
| Max texture dimension | 4096 | documented |
| U16 index cap per draw | 64000 (v2d uses 16,383 quads/run) | documented |
| Default rings | VDM 128 KiB, vertex 2 MiB, fragment 512 KiB, fragment USSE 16 KiB | documented |
| Texture formats | RGBA8, A8/U8 masks, UBC1–5, PVRT, ETC1, palette formats | documented |
| Swizzled texture layout | Morton order; levels packed back-to-back; mip tail shareable | documented |
| Display queue | 3 display buffers, `maxPendingCount = 2`, sync objects, fragment notifications | measured |

## Measured costs (planning figures, OpenSK-Vita 2026-12)

| Operation | Cost |
|---|---|
| CPU submit, draw only | ~0.45 µs |
| CPU submit + uniform setdata | ~1.71 µs |
| CPU submit + uniform memcpy | ~1.04 µs |
| CPU texture switch (incl. draw) | ~2.49 µs |
| CPU fragment-program switch (incl. draw) | ~2.46 µs |
| GPU tiny draws (100 / 1000 / 4000 per scene) | 0.61 / 1.81 / 6.91 ms |
| Opaque full-screen layer | ~30 µs (HSR removes overdraw) |
| Alpha-blend full-screen layer | ~485 µs |
| Alpha-test (discard) full-screen layer | ~446 µs |
| Textured opaque full-screen layer | ~29 µs |
| Minify 4x, no mips vs full mips (RGBA8) | 12.6 ms vs 1.61 ms |

Implications: batch aggressively (few draws, few texture/program switches), mipmap
downscaled textures, avoid unnecessary full-screen alpha blending, and do not rely on
draw count alone — fill rate and switches matter.

## Audio, input, storage

| Item | Value | Label |
|---|---|---|
| Audio output | `sceAudioOut`, 48 kHz stereo S16; grain must be a multiple of 64 (480 fails `0x80260006`) | measured |
| Output pacing | blocking write paces the mixer; no catch-up after suspend/resume | measured |
| Input | `sceCtrlPeekBufferPositiveExt2` for PSTV/DS3/DS4; rear touch is opt-in | measured |
| Storage | scattered ~64 KiB reads are slow (2.5–8.6 MiB/s); prefer large sequential reads | measured |
| Suspend/resume | timers/sleep can jump clocks; audio and display survive one sleep/wake | measured |

## Measured on the v2d test unit (PCH-1000, fw 3.70)

Clocks logged by `scePowerGet*` on this unit: default arm 333 / bus 222 / GPU 111 / xbar
111 MHz (GPU read 0 in earlier boots and 111/111 in the S11 probe — record raw values);
setting `scePowerSetArmClockFrequency(444)`, Bus 222, GPU 222, Xbar 166 returns 0 and reads
back `444/222/222/166`. The library never changes clocks; benchmarks set them opt-in.
`vblank_interval=0` gives ~0.9–1.4 ms/frame for a trivial frame in a short probe, but
sustained uncapped runs stalled on this unit around 1,000–1,200 frames; run benchmarks
capped at 60 Hz and use CPU record time for headroom.

S11 benchmark (`examples/bench_suite`, 300-frame windows after 60 warm-up, capped
`SetTargetFPS(60)`; draw = CPU record time; 5,000 rotating sprites target):

| Route | 333 MHz draw (after opt) | 444 MHz draw (after opt) | fps (capped) |
|---|---|---|---|
| bunnymark 1,000 | 2.74 ms (was 3.42) | 2.05 ms (was 2.53) | 59.9 |
| bunnymark 5,000 | 13.31 ms (was 17.02) | 9.94 ms (was 12.58) | 59.9 (was 54.6 @333) |
| bunnymark 10,000 | 26.81 ms (was 34.01) | 19.92 ms (was 25.17) | 34.5 @333 / 46.3 @444 |
| bunnymark 20,000 | 53.81 ms (was 68.23) | 40.05 ms (was 50.57) | 17.2 @333 / 23.0 @444 |
| bunnymark 5,000 rot=0 | 9.93 ms (was 14.76) | 7.40 ms (was 10.93) | 59.9 |
| shapes (900) | 36.52 ms (was 60.82) | 27.02 ms (was 45.06) | 27.1 @333 / 36.6 @444 |
| text (20 lines) | 4.73 ms (was 5.46) | 3.57 ms (was 4.04) | 59.9 |
| blit 1024→960×544 opaque/alpha | 6 µs | 4–5 µs | 59.9 (GPU/display bound) |

Batch cap: 8,192 quads/run (49,152 U16 indices, 32,768 vertices) — a 16,000-quad
(96,000-index) run hung the test unit during the 20k benchmark; `V2D_BATCH_MAX_QUADS` was
reduced accordingly. Music+SFX soak (S09/S11): 300.4 s at 59.91 avg fps, 0 xruns/underruns/
decode errors, flat memory. Mixed sprite/text/churn soak (S11): see
`docs/sprints/sprint-11-performance-release.md`.

## Audio and frame timing (S12 port validation, PCH-1000 fw 3.70)

- `SCE_AUDIO_OUT_PORT_TYPE_MAIN` is 48 kHz only: `sceAudioOutOpenPort(MAIN, 512, 44100,
  STEREO)` fails `0x80260008` (`INVALID_SAMPLE_FREQ`). Sound/music at 44.1 kHz are
  resampled linearly by the v2d mixer; measured against `scipy.signal.resample_poly` the
  44.1→48 kHz output of the Galaga chiptune music was 47.7 dB SNR (sounds ~43 dB) —
  audible as roughness. Resampling assets offline to 48 kHz (soxr) makes the mixer step
  1.0 (bit-exact); 23 WAVs, PCM 7.47 MiB including music, 3.2 MiB sound PCM + 0.375 MiB
  six rings = 3.58 MiB of the 4 MiB block.
- `GetFrameTime`/`GetFPS` measured `BeginDrawing`→`EndDrawing` excluded post-draw work:
  Galaga's 1.4 ms/frame post work made v2d report 15.2 ms (66 fps) while wall frames were
  16.6 ms (60.2 fps) and the fixed-step game ran ~9% slow. Measuring EndDrawing→EndDrawing
  gives 16.68 ms / 60 fps and wall-matching simulation time.
- Galaga port (local, `VLGA00001`): 960×544 captures (upright, full width, point-filtered
  2×2 blocks), 45 s autoplay 60.0 fps wall, 9 voices peak, `clipped=0`, `xruns=0`,
  `music_underruns=0`, `decode_errors=0`, `mix_us` avg/max 764/2034 µs, audio memory flat;
  blocking screenshot readback + PNG export ~1.6 s (keep out of perf windows).

- Thread placement: main thread logs `priority=0xA0 affinity=0x70000`; audio threads
  created at `0x10000100` read back `0xA0`, so main work preempts them on cores 1/2.
  Pinning main to USER_0 gives output cadence `late=0 max_gap_us≈10.75 ms` (pre-fix
  34 gaps >12 ms / 127,883 µs max in 30 s, audible crackle). Cadence is measured as
  the gap between successive blocking `sceAudioOutOutput` submission starts (nominal
  10.67 ms for 512 frames at 48 kHz).

- Input quirk (fw 3.70): `sceCtrlPeekBufferPositiveExt2` returns centered analog axes
  (`lx=ly=rx=ry=128`) on the internal pad even with `SCE_CTRL_MODE_ANALOG_WIDE` active
  (`sceCtrlGetSamplingMode` readback 2); `PeekBufferPositive2` and `PeekBufferPositive`
  return the real stick values (`127,133` at rest). Use Ext2 for buttons + Positive2 for
  axes on port 0 (v2d v1.1.1). `sceCtrlSetSamplingMode` returns the previous mode, not 0.

## Native 2D effect pass fill cost (S22, PCH-1000 fw 3.70)

Full-screen 960×544 `v2d_effect_draw` over a persistent 960×544 render target
(strength 1.0; CRT `time=t`; chain = DESATURATE into RT2 then CRT at 0.8), focused
`-DBENCH_EFFECT_ONLY=ON` single-route launches (`ux0:data/VITD00001/bench_route.txt`,
warm-up 0, 300 measured frames, capped 1 vblank), default clocks 333/222/111/111,
build `v2d-cfd1c7d-20261226T135136Z`, 3 repeats per route, same VPK sha256, clean
shutdown, no new core dumps. Medians from `tools/bench_report.py`:

| Route | draw_avg_us (CPU record) | cpu_avg_us | wall_avg_ms | fps | draws / vertices |
|---|---:|---:|---:|---:|---|
| effect_none | 9 | 16,574 | 16.60 | 60.3 | 600 / 2,100 |
| effect_scanlines | 7 | 16,577 | 16.59 | 60.3 | 600 / 2,100 |
| effect_vignette | 8 | 16,587 | 16.61 | 60.2 | 600 / 2,100 |
| effect_crt (3 taps + warp) | 6 | 24,249 | 24.28 | 41.2 | 600 / 2,100 |
| effect_desaturate | 7 | 16,577 | 16.59 | 60.3 | 600 / 2,100 |
| effect_pixelate | 7 | 16,585 | 16.61 | 60.2 | 600 / 2,100 |
| effect_chain (1 tap + 3 taps + RT switch) | 359 | 30,964 | 30.97 | 32.3 | 1,200 / 4,200 |

Single-tap effects fit the 60 Hz budget at 333 MHz while the full-screen CRT 3-tap
pass misses vblank (41.2 fps; ~7.6 ms over the 16.67 ms budget). Record cost is
6–9 µs for one pass and 359 µs for the two-pass chain+RT switch; fill dominates the
CRT/chain routes. The same screen-pixel fill cost applies when a 480×272 game RT is
scaled 2× to 960×544. Full-suite attempts hit the LL-055 display/GPU stall on the test
console, hence the focused single-route mode (default bench VPK keeps all 22 routes).

## S23 transition/grade/low-res CRT fill cost (PCH-1000 fw 3.70)

Focused `-DBENCH_EFFECT_ONLY=ON` single-route launches (route file 18–22, warm-up 0,
300 measured frames, capped 1 vblank), default clocks 333/222/111/111, build
`v2d-824309a-20261226T151304Z`, 3 clean repeats, same VPK sha, clean shutdown:

| Route | draw_avg_us | cpu_avg_us | wall_avg_ms | fps | draws / vertices / tex_sw |
|---|---:|---:|---:|---:|---|
| effect_crt_lowres (480×272 RT + 2× blit) | 366 | 16,584 | 16.61 | 60.2 | 1,200 / 4,200 / 600 |
| grade | 7 | 16,577 | 16.59 | 60.3 | 600 / 2,100 / 300 |
| transition_fade | 8 | 16,577 | 16.60 | 60.2 | 600 / 2,100 / 600 |
| transition_dissolve | 8 | 16,593 | 16.61 | 60.2 | 600 / 2,100 / 600 |
| transition_wipe | 8 | 16,597 | 16.61 | 60.2 | 600 / 2,100 / 600 |

The 480×272 CRT target restores 60 fps vs the S22 full-screen `effect_crt`
(24.28 ms/41.2 fps). Transitions bind two texture units per frame (tex_sw 600 = 2 per
frame) but remain single-tap; grade is single-tap. Bench 18 `effect_crt_lowres` records
366 µs because it includes the RT switch overhead in the record window.

## S24 transitions and grading in the ports (PCH-1000 fw 3.70)

Default clocks 333/222/111/111; capture/autoplay builds used regardless of the
LL-055 long-loop stall state; no new core dumps (46 pre-existing dumps on device).

| Port / run | Build | Result |
|---|---|---|
| Galaga capture, 1800 frames, autoplay, ARCADE CRT via device options | `v2d-50165ff-20261226T160249Z` | `TRANSITIONS active`, `GRADE active`, transition 2→3 kind=2 (DISSOLVE) frame 61, `TRANSITION_CAPTURE` frame 69 progress 0.52, `FLASH_CAPTURE` frame 1265 flash 0.89; `draw=16.39–16.56 ms` steady (mean fps 50.8–53.7 only because two 1.7 s blocking screenshot stalls), `DONE frames=1800`, `shutdown: complete` |
| Galaga clean release pause (synthetic START in gameplay) | `v2d-50165ff-20261226T155811Z` | `[galaga] paused`, `CAPTURE`, `FRAME frames=1800 fps=60.0 draw=16.56 ms post=0.06 ms`, no stall; paused capture cyan `(110,195,195)` / yellow `(224,224,139)` = graded (saturation 0.35 × brightness 0.95), ungraded `(0,255,255)`/`(255,255,0)` |
| Galaga A/B `GALAGA_TRANSITIONS=0` `GALAGA_GRADE=0` | `build-s24-ab` | `TRANSITIONS compiled out`, `GRADE compiled out`; 15 s `FRAME fps=60.4/60.2/60.1`, `draw=16.34–16.55 ms`, audio `xruns=0 under=0`, no stall |
| Space Invaders 30 s autoplay+shots+transition shots | `v2d-50165ff-20261226T161308Z` | `TRANSITIONS active`, `GRADE active`; title→playing FADE frame 70; mid-FADE mean RGB `(8.78,9.52,18.56)` vs title/gameplay average `(8.44,9.58,18.62)`; `si_paused.png` relative chroma `0.160` vs gameplay `0.441` (≈0.36×); `GAME_EXIT frames=1370 elapsed=30.03 fps=60.00 score=190 xruns=0`; `tex_live=4`; `shutdown: complete` |
| Space Invaders 60 s autoplay+shots+transition shots | `v2d-50165ff-20261226T161603Z` | `GAME_EXIT frames=3171 elapsed=60.03 fps=60.00 score=550 xruns=0 stream_underruns=0 clipped=0 tex_live=4`; `shutdown: complete` |
| Space Invaders 120 s autoplay+shots+transition shots | `v2d-50165ff-20261226T161822Z` | `event=gameover score=440 wave=1 reason=lives`; PLAYING→GAMEOVER DISSOLVE kind=2 shot frame 2873 (349 KiB per-texel dissolve mix); `si_gameover.png` frame 2895; GAMEOVER→PLAYING FADE kind=1 shot frame 2955, mean `(8.49,8.50,17.65)` vs average `(8.13,8.49,17.66)`; `GAME_EXIT frames=6445 elapsed=120.03 fps=60.00 score=610 xruns=0 tex_live=4`; `shutdown: complete` |

Blocking screenshot readback depresses only the one `GAME` window containing the shot
(`GAME t=24 … fps=13.0`, `frame_ms=16.74`); steady windows and `GAME_EXIT` are 60.00
fps. Space Invaders hit-flash brightness was not separately captured. Evidence logs
and captures: `/tmp/s24-galaga-{cap2-run,pause-clean,ab-run}.log`,
`/tmp/s24-galaga-{transition,flash,pause-clean}.png`, `/tmp/s24-si-run.log`,
`/tmp/s24-si-go-run.log`, `/tmp/s24-si-go120-run.log`, `/tmp/s24-si_*.png`.

## S25 custom 2D shaders and probe/bench runs (PCH-1000 fw 3.70)

| Run | Build | Result |
|---|---|---|
| T0 `SceShaccCg` custom Cg spike | `build` | `fs_uniforms` 488 B, `fs_matrix` 396 B, `vs_custom` 400 B, all `sceGxmProgramCheck=0`; metadata: `uTint` res2 comp4, `uTime` res6 comp1, `uWeights` res0 comp1 arr2, `uMode` res7 comp1 int, `texture0` sampler res0, `uMat` res0 comp4 arr4; VS `aPos/aUV/aColor` res0/4/8, `uScreen` res0, `uOffset` res4. First attempt called SceShaccCg without the module loaded (hang/core dump; removed); loading `libshacccg.suprx` first worked. |
| `examples/raylib_shaders` focused probes | `v2d-fe23a10-20261226T175059Z` | 40/40 PASS (`SHADERS DONE pass=40 fail=0`), 8 frames / 10.06 s due to blocking screen readbacks, 4 screenshots 960×544, user GXP `user_f_*.gxp`/`user_v_*.gxp` cache hits on repeat boots, `shutdown: complete`, no new core dumps |
| Bench route 23 `custom_shader` (960×544 single-tap Cg + uTint; `BENCH_EFFECT_ONLY`, 300 frames, default clocks 333/222/111/111, 3 repeats) | `v2d-fe23a10-20261226T175838Z` | `draw_avg_us` 10/8/9 (median 9), `cpu_avg_us` 16602/16607/16574, `wall_avg_ms` 16.625/16.630/16.606, `fps` 60.1/60.1/60.2, draws 600/vertices 2100/tex_sw 300/prog_sw 600; at 444/222/222/166 clocks 5/6/6 µs draw, 60.2 fps |
| Space Invaders `SPACE_INVADERS_CUSTOM_SHADER=ON` 30 s autoplay+shots | `v2d-fe23a10-20261226T180204Z` | `CUSTOM_SHADER active (Cg pause/flash)`, `GAME_EXIT frames=1367 elapsed=30.02 fps=60.00 score=190 xruns=0 stream_underruns=0 clipped=0 tex_live=4`; `si_paused.png` relative chroma 0.160 vs gameplay 0.441, bright max 113.1 vs 175.3; `shutdown: complete` |
| Space Invaders A/B `SPACE_INVADERS_CUSTOM_SHADER=OFF` 30 s autoplay+shots | `v2d-fe23a10-20261226T180348Z` | `GRADE active` (no CUSTOM_SHADER line), `GAME_EXIT frames=1476 elapsed=30.03 fps=60.00`, `shutdown: complete` |

The shader probe session also confirmed the readback budget lesson: ~18 blocking
`LoadImageFromScreen` reads plus `TakeScreenshot` hit the console's LL-055 stall after
~16 s; 8 batched probe frames + `ExportImage` from captured images completed in 10 s.
