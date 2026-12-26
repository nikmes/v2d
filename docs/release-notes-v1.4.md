# v2d 1.4.0 release notes

Additive audio release (Sprint 15) closing the remaining raylib 6.5-dev audio functions.
No breaking API changes.

## Highlights (14 new raylib 6.5-dev functions)

- **Wave editing and export (7):** `WaveCopy`, `WaveCrop`, `WaveFormat`, `LoadWaveSamples`,
  `UnloadWaveSamples`, `ExportWave`, `ExportWaveAsCode`. `Wave` layouts follow raylib
  (8-bit unsigned, 16-bit signed, 32-bit float, 1–2 channels); `WaveCrop` enforces
  `0 <= initFrame < finalFrame <= frameCount`; `WaveFormat` converts sample rate (linear
  interpolation, `ceil(frameCount * newRate / oldRate)` frames), channels
  (mono→duplicate, stereo→left) and sample size with raylib's PSP reference clamp/truncation;
  `LoadWaveSamples` returns normalized floats (`(u-128)/128`, `s/32768`, f32 raw);
  `ExportWave` writes WAV via `dr_wav` memory write (PCM 8/16, IEEE float 32 tag 3) or raw
  bytes through `SaveFileData`; `ExportWaveAsCode` writes `WaveAsCode exporter v1.1` text via
  `SaveFileText`. `LoadSoundFromWave`/`IsWaveValid` remain S16-only.
- **Sound update and pool (2):** `UpdateSound` clamps `frameCount` to the sound's frame
  count, stops that sound synchronously (immediate mixer voice clear + bounded ack) and
  copies S16 frames into the shared PCM group so aliases hear the new data. `SetAudioPoolSize`
  is accepted and ignored with one INFO log (the 4 MiB audio block is fixed; raylib 6.5-dev
  treats it as a no-op off PSP).
- **Stream callbacks and processor chains (5):** `LoadAudioStream`/`UpdateAudioStream` now
  support 8-bit U8, 16-bit S16 and 32-bit F32 mono/stereo streams (native ring format,
  converted to float in the mixer). `SetAudioStreamCallback` calls the user callback on the
  audio mixer thread in the stream's native format/channels (≤512-frame chunks, filling the
  ring instead of pushes; `NULL` returns to push mode; switching while playing keeps ring
  and voice position). `Attach/DetachAudioStreamProcessor` manage up to 8 float32 stereo
  processors per source (`AudioStream`, `Music.stream`, `Sound.stream` handles resolved
  through their tagged handles), run in attach order after conversion and before
  volume/pan; `Attach/DetachAudioMixedProcessor` manage up to 8 processors on the final
  float32 stereo mix before S16 clamping. Attach/detach publish through the SPSC command
  ring with a bounded mixer ack (detach guarantees no later invocation); chains are cleared
  when a source slot unloads; the direct int16 mixer fast path stays bit-identical when no
  processors are active and all streams are S16.

## Fixes

- Stream/music underrun counting no longer counts the interpolation lookahead
  (`idx + 1` missing) as an underrun; only a missing current sample (`idx >= write_pos`)
  counts. Exact-buffer callback streams previously reported one spurious underrun per
  rendered buffer (`stream_underruns=289` measured on hardware with clean audio).

## Compatibility

- raylib 6.2: **460** `include/raylib.h` functions (435 shared with 6.2, `SetAudioPoolSize`
  6.5-dev only, 24 superset helpers); deliberately absent **184** (was 197); documented
  public functions **483**.
- Forward ledger vs raylib 6.5-dev: **436/630 (69.2%)**, 194 absent, 0 type mismatches
  (4 type-identical with parameter-name-only differences), 24 superset helpers, 23
  `v2d.h` extensions.
- Coverage by area: 2D drawing/shapes/camera **89/89 (100%)**, textures/images/color
  **125/125 (100%)**, text/fonts **59/59 (100%)**, audio **67/67 (100%)**; remaining
  absent: 3D/shaders/VR/automation 106, PSP platform 9, window/input/desktop 46,
  core/files/system 33.

## Validation

- Host tests: **27/27** (`ctest --preset host`), including the S15 `test_audio` cases:
  wave copy/crop/format/samples/WAV+code export, `UpdateSound` stop/alias/clamp,
  `SetAudioPoolSize`, 8/16/32-bit stream callbacks, playing-callback switch, processor
  order/gain/detach/duplicate/limit, mixed processor on sound+stream, `music.stream`
  processor, processor-chain clear on slot reuse, callback `stream_underruns == 0`, and
  zero-allocation render with a callback + processor active.
- Release gate: `scripts/check_release.sh` green — host tests, no-GL, API docs (483),
  compat ledger check (436/194), 44 VPKs, frame invariants.
- Hardware (PCH-1000 fw 3.70, clocks 333/222/0/111): new example
  `examples/raylib_audio_gaps` (`VITD00001`) — **23/23 PASS**: wave samples/format/crop,
  WAV round-trip + 32-bit float export + wave code export to `ux0:data/VITD00001/`,
  `UpdateSound`, 32-bit mono callback tone (`callback_ran`), stream LPF and mixed half
  processors (`stream_processor_ran`, `mixed_processor_ran`), callback detach,
  `stats_zero_xruns`, `stats_zero_underruns`, `stats_zero_clipped`, voices idle, live
  counts zero; audio close log `buffers=569 frames=291328 xruns=0 errors=0
  stream_underruns=0 music_underruns=0 clipped=0`, `mix_us avg/max=738/1663`, output
  cadence `late(>12ms)=0 max_gap_us=10725`, 960×544 screenshot `audio_gaps.png`, clean
  `shutdown: complete`.

## Known limitations

- `WaveFormat` follows raylib 6.5-dev's compact PSP reference (16-bit conversion truncates
  by up to 1 LSB); `LoadSoundFromWave`/`IsWaveValid` accept 16-bit waves only.
- `SetAudioPoolSize` is a no-op; the audio block is fixed at 4 MiB and the `Sound`/`Music`
  PCM format remains S16 at the source rate.
- Stream callbacks run on the audio mixer thread and must not allocate, lock, block or log;
  source/mixed processor chains are capped at 8 entries each (attach beyond the cap logs a
  warning and is ignored). `AttachAudioStreamProcessor` accepts `AudioStream`, `Music` and
  `Sound` stream handles; `SetAudioStreamCallback` applies to `AudioStream` slots only.
- FLAC/XM/MOD decoders remain absent; the hardware verification example shares the
  `VITD00001` title/data directory used by other v2d examples.
- The hardware example's 440 Hz callback tone and LPF music ran with clean counters;
  subjective audibility is a manual listen item (audio output was not captured).
