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
