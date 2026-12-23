# Sprint 09 — Music streaming and decoders

> Status: planned · Depends on: S08 · Deliverable: streaming `Music` API with
> OGG/MP3/QOA/HDR decoders and a 5-minute soak

## Goal

Add streaming music: a decode/IO thread fills a ring per stream while the mixer
consumes it, with raylib's `Music` API including seek, loop and time queries.

## Scope / non-goals

In scope: `LoadMusicStream`, `LoadMusicStreamFromMemory` (optional), `UnloadMusicStream`,
`PlayMusicStream`, `UpdateMusicStream`, `StopMusicStream`, `PauseMusicStream`,
`ResumeMusicStream`, `IsMusicStreamPlaying`, `SetMusicVolume`, `SetMusicPitch`,
`SetMusicLooping`, `SeekMusicStream`, `GetMusicTimeLength`, `GetMusicTimePlayed`;
decoders `stb_vorbis` (OGG), `dr_mp3`, `qoa`; WAV streaming; stream ring; decode thread.
Not in scope: video, tracker formats (XM/MOD), crossfading.

## Tasks

| Id | Task | Acceptance | Status |
|---|---|---|---|
| S09-T1 | Stream ring and decode thread: ring buffer per stream (default 4 chunks of 16 KiB), decode thread on the third core (or shared worker) fills on demand; mixer consumes; seek/loop start/end handling; backpressure | host tests: ring wrap, underflow flag, seek resets ring; no allocation in mixer | planned |
| S09-T2 | Decoders: `stb_vorbis` OGG, `dr_mp3`, `qoa`; WAV via `dr_wav`; uniform decoder interface (open/read frames/seek/close); error paths return zero handle; licence notices | host tests decode short fixtures to PCM (checksums recorded) | planned |
| S09-T3 | Music API: raylib signatures and semantics; `UpdateMusicStream` pumps commands (decode happens on the thread); loop modes; time length/played from byte position; volume/pitch; generation handles; unload waits for mixer ack | host tests: time math, loop wrap, unload lifecycle; no use-after-free in mock | planned |
| S09-T4 | Device robustness: port error reopen; suspend/resume behaviour; stats for underruns/decoder errors; memory accounting in the audio budget | 300 s soak on hardware with music + SFX; 0 underruns, 0 decode errors recorded | planned |
| S09-T5 | Example `audio_music_stream` (play/pause/seek/loop controls) and hardware evidence | example plays, seeks and loops correctly; note + soak data recorded | planned |

## Exit criteria

- [ ] OGG, MP3 and QOA fixtures decode correctly on host.
- [ ] 5-minute hardware soak: 0 underruns; suspend/resume does not glitch or spin.
- [ ] Music API matches raylib signatures for the listed functions.
- [ ] Memory stays within the audio budget; tests green.

## Notes
