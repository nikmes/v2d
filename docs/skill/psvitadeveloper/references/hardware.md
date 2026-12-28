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

S11 benchmark suite (300-frame windows after 60 warm-up, capped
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
the Sprint 11 notes in the contributing repository.

## Thread priorities and core placement (S12 measured)

- Main thread logs `priority=0xA0` and `affinity=0x70000` (all three user cores) on
  fw 3.70; threads created with priority `0x10000100` read back `0xA0`. Equal
  effective priority across all cores lets main work preempt audio threads; pin the
  main thread to USER_0 (`0x10000`) and keep mixer on USER_1 (`0x20000`), decode on
  USER_2 (`0x40000`). `sceKernelChangeThreadCpuAffinityMask` returns the previous
  mask (positive), not an error. `[measured: fw 3.70]`

## File system on VitaSDK newlib (S13/S16)

- Newlib POSIX `opendir`/`readdir`/`closedir`, `stat`, `fopen`, `access` work on `app0:`
  and `ux0:` device paths; `struct dirent` exposes `d_name`. Use them for portable
  directory scans; skip `.`/`..` and classify entries with the existing `FileExists`/
  `stat` helpers. Directory order is filesystem order (not sorted). `[measured: fw 3.70]`
- `sceIoGetstat` fills `SceIoStat.st_mtime` as `SceDateTime` (`year..second`), not an
  epoch counter; convert with a civil-date algorithm (UTC) for raylib's
  `GetFileModTime` `long` seconds. `[measured: fw 3.70]`
- Host tests for the portable file core can supply weak `v2d_user_dir()` and local
  stdio-backed `FileExists`/`DirectoryExists`/`LoadFileText`/`SaveFileText` symbols while
  using absolute `/tmp/...` paths (which pass path resolution verbatim). `[measured: v2d S16]`

## Additive overlay fill budget (jungle cave sprint-004)

- Large additive `DrawTexturePro` glow quads drawn at 2x physical scale cost roughly 1-2 ms
  per full-screen pass on SGX543 (PCH-1000 fw 3.70, default clocks). Desktop-class 3-ring
  glow (1.15r outer) added ~6.5 ms and missed 60 fps (18.8 ms uncapped); two rings with a
  modest outer ring held 14.3 ms uncapped / 60 fps. Budget additive glow overlays at
  2x resolution explicitly and verify uncapped. `[measured: fw 3.70, LL-135]`
