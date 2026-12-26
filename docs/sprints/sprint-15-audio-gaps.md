# Sprint 15 — Audio gaps: wave editing, stream callbacks/processors, sound update

> Status: done (2026-12-26) · Depends on: S13 (v1.2.0 audio core/streams); released after
> S14 (v1.3) · Deliverable: the remaining 14 raylib 6.5-dev audio functions, host tests +
> hardware evidence, ledger regenerated (436/630 implemented, 194 absent; Audio 67/67),
> v1.4.0 release

## Goal

Close the **Audio** ledger area (53/67 → 67/67): the 14 absent functions are

- **Wave editing/conversion/code export (7):** `WaveCopy`, `WaveCrop`, `WaveFormat`,
  `LoadWaveSamples`, `UnloadWaveSamples`, `ExportWave`, `ExportWaveAsCode`.
- **Sound/pool (2):** `UpdateSound`, `SetAudioPoolSize`.
- **Stream callbacks/processors (5):** `SetAudioStreamCallback`,
  `AttachAudioStreamProcessor`, `DetachAudioStreamProcessor`,
  `AttachAudioMixedProcessor`, `DetachAudioMixedProcessor`.

Signatures come from `third_party/raylib_ref/raylib-6.5-dev.h`; behaviour follows
raylib 6.5-dev `raudio.c` (zlib/libpng) within v2d's fixed 48 kHz stereo/4 MiB audio
block architecture.

## Scope / non-goals

- In scope: the 14 functions, supporting 8/16/32-bit `Wave` layouts for the wave
  utilities and 8/16/32-bit stream formats (needed by the raylib stream-callback
  example's 32-bit float mono stream), fixed-cap processor chains with lock-free
  synchronization, host tests, hardware verification example, ledger, docs, v1.4.0
  release, lessons/recipes/skill.
- Non-goals: FLAC/XM/MOD decoders and `UpdateMusicStream` changes, `UpdateSound`
  format conversion, changing the 4 MiB audio block at runtime, resampling quality
  beyond the existing linear resampler, 3D/file/window ledger areas.

## Baseline and verified survey (2026-12-26)

- Ledger: Audio 53/67 (14 absent above). `docs/api.md` lists `AudioStream` push API
  (S13, 4 slots, S16 only), `Sound` (up to 128 slots, S16 native-rate PCM in a
  refcounted PCM group shared by aliases), `Music` (8 streams, WAV/OGG/MP3/QOA
  decoders, 512-frame output grains double-buffered).
- `Wave` struct matches raylib (`frameCount`, `sampleRate`, `sampleSize`, `channels`,
  `data`), but v2d's `LoadWaveFromMemory` accepts S16 mono/stereo WAVs only;
  `IsWaveValid` requires 16-bit. `dr_wav` is vendored with `DR_WAV_NO_STDIO`;
  `drwav_init_memory_write`/`drwav_write_pcm_frames` are available. `SaveFileData`/
  `SaveFileText` exist and follow the relative-path policy (`ux0:data/<TITLE>/`).
- Mixer: `v2d__mixer_render` accumulates 32 voices directly into an int16 buffer in a
  per-sample loop; music/stream voices read their ring/direct state; output grains are
  double-buffered in `v2d_vita_audio.c` (LL-072). Mixer thread is lock-free and never
  allocates/logs; commands arrive through an SPSC ring (128×16 B) with bounded acks
  for stop/free. Stream slots live in `s.streams[]` (4), music slots in `s.music[]`
  (8); both expose `AudioStream.buffer` handles with different namespaces.
- **Raylib reference semantics checked in `/tmp/nikmes-check/raylib/src/raudio.c`**:
  - `Wave` data formats: 8-bit unsigned (`u8`), 16-bit signed (`s16`), 32-bit float
    (`f32`); `WaveFormat` converts sample rate (linear interpolation), channels
    (mono→both / stereo→left) and sample size with clamp/round (the 6.5-dev
    PSP-host path is a compact reference algorithm); `WaveCrop(wave, initFrame,
    finalFrame)` requires `0 <= init < final <= frameCount`, keeps `final-init` frames;
    `WaveCopy` deep-copies; `LoadWaveSamples` returns float `[-1..1]` (8: `(u-128)/128`,
    16: `s/32768`, 32: as-is); `ExportWave` writes `.wav` via `dr_wav`
    (`DR_WAVE_FORMAT_PCM` for 8/16, `IEEE_FLOAT` for 32) and `.raw` raw bytes, then
    `SaveFileData`; `ExportWaveAsCode` writes `WaveAsCode exporter v1.1` text
    (`#define <NAME>_FRAME_COUNT/_SAMPLE_RATE/_SAMPLE_SIZE/_CHANNELS`, byte array for
    8/16, float array for 32, 20 values per line) via `SaveFileText`.
  - `UpdateSound(sound, data, frameCount)`: `frameCount` must not exceed
    `sound.frameCount`; stops the buffer then copies `frameCount` frames of the
    sound's buffer format into the buffer data.
  - `SetAudioPoolSize(bytes)`: raylib 6.5-dev documents and implements it as a no-op
    on non-PSP-ME backends ("Call before InitAudioDevice()").
  - `SetAudioStreamCallback(stream, cb)`: when set, the audio thread calls
    `cb(buffer, frameCount)` to fill PCM in the **stream's own format/channels**
    (`f32` for 32-bit, `s16` for 16-bit, `u8` for 8-bit; see raylib's
    `audio_stream_callback.c` using 32-bit float mono and writing `frameCount` floats)
    instead of reading pushed buffers.
  - Stream processors (`Attach/DetachAudioStreamProcessor(stream, cb)`) run on the
    **mixing-format float32 stereo buffer** after format/rate conversion and before
    volume/pan mixing, in attach order, per sub-buffer up to 512 frames; the callback
    receives `(float *frames, frames)` and treats `frames*2` floats (L/R interleaved;
    see `audio_stream_effects.c` LPF/delay). They apply to any `rAudioBuffer`
    (`stream`, `music.stream`, `sound.stream`).
  - Mixed processors (`Attach/DetachAudioMixedProcessor(cb)`) run on the final mixed
    float32 stereo buffer before device output, in attach order; detach removes all
    entries matching the callback pointer.
  - raylib allocates processor nodes in a mutex-protected linked list; v2d must do
    the same semantics without allocating or locking in the mixer thread.
- Host tests: `tests/test_audio.c` (stream/sound/mixer golden tests, zero-alloc render),
  `tests/test_music.c`. Audio callback typedef already exists in `include/raylib.h`.

## Pinned decisions (2026-12-26)

### S15-T0 — Wave utilities and code export (7 functions)

- Treat `Wave.data` layouts as raylib: 8-bit unsigned, 16-bit signed, 32-bit float;
  1–2 channels. `WaveCopy` deep-copies all bytes (empty wave for invalid input).
  `WaveCrop` follows raylib bounds exactly (`0 <= init < final <= frameCount`, keep
  `final-init` frames, `calloc` + copy, free old data; invalid → warning, unchanged).
  `WaveFormat(wave, sampleRate, sampleSize, channels)` supports `sampleSize` 8/16/32
  and channels 1/2, linear resampling with `outFrames = ceil(frameCount * newRate /
  oldRate)`, channel duplicate/downmix (right channel dropped for stereo→mono per
  raylib), clamp/round matching the reference (u8: `v*127+128`, s16: `v*32767`, f32:
  clamp) and replaces `wave->data/fields` (on invalid args warn, unchanged).
  `LoadWaveSamples` returns `calloc(frameCount*channels*sizeof(float))` scaled per
  raylib; `UnloadWaveSamples` frees. `ExportWave`: `.wav` via
  `drwav_init_memory_write` + `drwav_write_pcm_frames` (PCM 8/16, IEEE float 32) then
  `SaveFileData`; `.raw` raw bytes; other extensions warn and return false.
  `ExportWaveAsCode`: raylib `WaveAsCode exporter v1.1` text via `SaveFileText`
  (ASCII-uppercase basename from `GetFileNameWithoutExt`, macros, data array 20 values
  per line; 32-bit float array, 8/16 byte array).
- Note: v2d `LoadSoundFromWave`/`IsWaveValid` remain S16-only (documented); wave
  utilities work on any valid 8/16/32 Wave provided by the user or produced by
  `WaveFormat`.
- Tests: golden WaveFormat (16↔8/32, 48k↔24k, mono↔stereo), crop bounds/equality,
  copy independence, LoadWaveSamples values, ExportWave parse-back for 8/16 and header
  checks for 32 (`fmt` tag 3, float data, SaveFileData stub), ExportWaveAsCode text
  checks (macros, array length/values, float branch).

### S15-T1 — `UpdateSound` and `SetAudioPoolSize` (2 functions)

- `UpdateSound(sound, data, frameCount)`: validate sound handle/data; warn and clamp
  if `frameCount > sound.frameCount` (or >0? raylib expects ≤); stop the sound
  synchronously (set playing/paused false in the slot, send a new sound stop command
  with a bounded mixer ack like stream stop, so the mixer no longer reads the PCM),
  then copy `frameCount * channels * sampleSize/8` bytes (S16 in v2d) into the shared
  PCM group pointer so aliases see the new data; leaves `frameCount`/format unchanged.
  Do not free/allocate PCM.
- `SetAudioPoolSize(bytes)`: declared and callable; v2d's audio block is a fixed 4 MiB
  allocation (and raylib 6.5-dev treats this function as a no-op on non-PSP-ME
  backends), so it logs once at INFO that the pool is fixed and does not resize; the
  value is not used by `InitAudioDevice`. Document in `docs/api.md`.
- Tests: UpdateSound changes PCM heard on next PlaySound, aliases observe update,
  stops playback, clamps oversized frameCount, invalid handle safe, mixer ack bounded;
  SetAudioPoolSize callable before/after init without changing stats/memory.

### S15-T2 — Stream callbacks and processor chains (5 functions)

- **Stream formats:** extend `LoadAudioStream` to accept `sampleSize` 8 (u8), 16 (s16)
  and 32 (f32) in addition to 1/2 channels; ring stores native stream frames, mixer
  converts each stream format to float stereo (linear resample to 48 kHz, existing
  path stays bit-exact for 16-bit 48 kHz). `UpdateAudioStream` copies native bytes for
  the stream format; existing 16-bit tests/semantics unchanged.
- **Callbacks:** `SetAudioStreamCallback(stream, cb)` stores `cb` in the stream slot
  (and via handle resolution also accepts `Music.stream`? No — pin: AudioStream slots
  only; other handles warn). When `cb` is non-NULL the mixer thread calls
  `cb(scratch, frames)` in the stream's native format/channels for each needed chunk
  (≤512 frames) into a per-stream static scratch buffer, bypassing the push ring;
  `cb == NULL` returns to ring playback. Callback runs on the mixer thread and must
  not allocate, block, lock or log (documented); errors/underruns unchanged.
- **Processors:** fixed-capacity chains (e.g. `V2D_AUDIO_MAX_PROCESSORS 8` per source
  and 8 mixed; warn when full; allow duplicate attachment like raylib), attached from
  the main thread and published to the mixer thread via the SPSC command ring with a
  quiesce/ack (no malloc/lock in mixer thread; detach removes all matching pointers
  in order and waits for mixer ack before returning so the callback cannot run after
  decode/detach returns). `Attach/DetachAudioStreamProcessor(stream, cb)` resolves
  both AudioStream slots and Music stream handles (`music.stream.buffer` namespace)
  and applies the chain to that source's float32 stereo buffer (512-frame working
  buffer, L/R interleaved) after conversion/resample and before pan/volume mixing;
  `sound.stream` handles: support too if feasible via the same per-source path; if
  not, warn and document (see fallback below). `Attach/DetachAudioMixedProcessor(cb)`
  applies to the final mixed float32 stereo buffer (512 frames, L/R) before S16
  rounding/clamping, in attach order, for all audio.
- **Mixer refactor:** keep the existing direct fast path bit-identical when no
  processors/callbacks are attached (all current golden tests must stay exact). When
  any processor/callback is active, render each active source into a float stereo
  scratch (per source, apply its processor chain), accumulate with pan/volume into a
  float stereo mix buffer, then apply mixed processors, then round/clamp to S16.
  Scratch buffers are static BSS in the audio core (no allocation in render); buffers:
  2 × 512 frames × 2 float per active source processing (render one source at a time
  into one 4 KiB scratch + 4 KiB mix; voice state reads/writes unchanged). This adds
  no allocation/locks/logging to the mixer thread.
- Fallback if per-sound processor support is too invasive: apply source processors to
  AudioStream and Music streams (the raylib examples' paths) and warn/ignore for
  `Sound.stream`; document the limit in api.md and the ledger note. Prefer full
  support; the sprint can close with the documented limit if hardware verification
  shows a problem.
- Tests (host): callback fills 32-bit float mono stream (sine) → expected mixed output;
  callback with 16-bit stereo stream; toggling callback NULL resumes ring data;
  stream processor 0.5× gain on stream output; two processors order; detach stops
  effect; detach waits ack; mixed processor 0.5× gain + exponent test on mixed output
  with a sound and a stream simultaneously; processor limits/warnings;
  `music.stream` processor applies to music playback (using fixture WAV); attach/detach
  while playing; zero-alloc render with callbacks/processors active; existing 26 tests
  still exact.

### S15-T3–T5 — Tests, hardware verification, v1.4 release

- Host tests in `tests/test_audio.c` (+ `test_music.c` for music.stream processor),
  `scripts/check_no_gl.sh`, `ctest --preset host`.
- Hardware verification example `examples/audio_gaps` (or `v2d_audio_gaps`): runs wave
  ops + UpdateSound + ExportWave/AsCode to `ux0:data/<TITLE>/` (log PASS), plays a
  32-bit float mono callback-generated tone (audible), attaches LPF/delay/delay-gain
  stream processor to a bundled music fixture and a mixed processor, logs
  `v2d_audio_stats` (0 xruns/underruns/clipped), clean close; manual listen checklist;
  optionally reuse raylib's `audio_stream_callback`, `audio_stream_effects`,
  `audio_mixed_processor` example code adapted to the fixed 960×544 screen (add to
  `examples/` if assets permit — use generated tones/no external assets).
- Regenerate ledger: expected **436** implemented / **194** absent / 0 mismatches;
  Audio **67/67 (100%)**; update `docs/api.md` (remove 14 from absent, add reference
  rows/handler notes, V2dAudioStats unchanged), release notes, design D-055 results,
  plan/README/index, LL/recipe/skill + `install_skill.sh`, `check_release.sh` green,
  annotated tag `v1.4` after S14's v1.3.

## Implementation readiness review (2026-12-26)

Checked against tree `68f6e63` (v1.3.0 + 6.5-dev ledger):
- **Header/protocol:** the 14 signatures were copied verbatim from
  `third_party/raylib_ref/raylib-6.5-dev.h`; `AudioCallback` already exists in
  `include/raylib.h`; `Wave`/`V2dMusicShared` layouts support a format field; the
  ledger listed Audio 53/67 with exactly these 14 absent.
- **Wave path:** `dr_wav` is vendored with memory write (`drwav_init_memory_write`/
  `drwav_write_pcm_frames`), `SaveFileData`/`SaveFileText`/`GetFileNameWithoutExt` exist
  and follow the relative-path policy; `LoadSoundFromWave`/`IsWaveValid` are S16-only and
  stay that way; `v2d_audio_wave.c` can be a separate compilation unit so sprite-only host
  tests don't pull it in.
- **Audio core:** `v2d_audio.c` has the 4 MiB block heap allocator, 128 sounds (shared PCM
  groups), 8 music and 4 stream slots; the SPSC command ring entry is 4×4 bytes and needs a
  `uintptr_t` payload for callback pointers (host is 64-bit); the platform mixer thread calls
  `v2d__audio_process_commands()` then `v2d__audio_render()` so command handlers can mutate
  mixer-owned processor chains safely; stop/free already use bounded sleeps on main.
- **Mixer:** `v2d__mixer_render` is a direct int16 per-sample loop with voice state in
  `V2dMixerVoice`; ring reads for music/streams already interpolate. For processors/callbacks
  the S15 plan adds a second float32 stereo scratch path (static BSS, 512-frame chunks) that
  keeps the direct path bit-exact when unused. Found during implementation: the direct
  interpolation lookahead counted an underrun when only `idx+1` was missing, producing
  spurious per-buffer underruns for exact-buffer callback streams (fixed; LL-081), and
  processor chains indexed by source slot must be cleared when slots are freed (LL-079).
- **Handles/sources:** sound/music/stream handles already have distinct namespaces
  (`type<<24 | gen<<8 | slot+1`), giving source ids sound=slot, music=128+slot,
  stream=136+slot for `AudioStream`/`Music.stream`/`Sound.stream` processor lookup.
- **Hardware loop:** console reachable (PCH-1000 fw 3.70, 192.168.0.109), `VITD00001`
  data dir and `deploy.sh` loop verified in S14; the example uses generated tones plus the
  existing `tests/fixtures/music/tone48k_s16_mono.wav` APP_FILES bundle.

## Tasks

| Id | Task | Acceptance | Status |
|---|---|---|---|
| S15-T0 | Wave utilities: `WaveCopy`, `WaveCrop`, `WaveFormat`, `LoadWaveSamples`, `UnloadWaveSamples`, `ExportWave`, `ExportWaveAsCode` | 8/16/32 formats, crop bounds, samples scaling, WAV/RAW export, code header checks; golden tests green | done — `src/core/v2d_audio_wave.c` (8u/16s/32f layouts, raylib PSP-reference `WaveFormat`, normalization in `LoadWaveSamples`, dr_wav memory-write WAV PCM 8/16 + IEEE float 32 / raw via `SaveFileData`, `WaveAsCode exporter v1.1` via `SaveFileText`); `IsWaveValid`/`LoadSoundFromWave` remain S16-only; host golden tests + hardware `wave_samples_u8`, `wave_format`, `wave_crop`, `export_wav`, `export_wav_roundtrip`, `export_wav_f32`, `export_wave_code` PASS |
| S15-T1 | `UpdateSound` (sync stop+ack, shared PCM copy) and `SetAudioPoolSize` (documented fixed-pool no-op) | updated sound/alias audio verified; stops playback; clamps; callable; tests green | done — `CMD_SOUND_STOP_SYNC` kills the voice immediately (`v2d__mixer_stop_slot_immediate`) with bounded `ctrl_ack`; `UpdateSound` clamps to `sound.frameCount`, clears playing/paused, copies S16 frames into the shared PCM group (aliases see it); `SetAudioPoolSize` logs once and no-ops (fixed 4 MiB block); host tests + hardware `update_sound` PASS |
| S15-T2 | `SetAudioStreamCallback` + 4 processor attach/detach functions: stream formats 8/16/32, mixer float path with fast-path preservation, fixed caps, command-ring sync | callback generation, processor order/gain/detach, mixed processors, music.stream processors, zero-alloc render, existing golden tests exact | done — streams accept sampleSize 8/16/32 (`V2dMusicShared.format`, byte-sized rings); callback fills rings on mixer thread in native format/channels (≤512-frame chunks, `ceil(frames*rate*pitch/48000)`, NULL resumes push, playing switch preserves ring/position); processor chains 8/source + 8 mixed via command ring (`uintptr_t ptr`, bounded `ctrl_ack`), float32 stereo 512-frame extended path, chains cleared on slot free, handles resolve AudioStream/Music.stream/Sound.stream; fixed lookahead false underrun counting (count only `idx >= write_pos`); host tests + hardware `callback_ran`, `stream_processor_ran`, `mixed_processor_ran`, `callback_detached`, `stats_zero_underruns` PASS |
| S15-T3 | Host tests + docs/ledger update (api.md reference/absent counts, design notes, ledger `--check` 436/194, Audio 100%) | `ctest --preset host` green; ledger check green; `check_no_gl` green | done — host 27/27 (`test_audio` S15 block: wave, UpdateSound, callbacks 8/16/32, processor order/gain/detach/duplicates/limits, mixed, music.stream, slot reuse, zero-alloc, callback underruns==0); API docs 483; ledger 436/630 (194 absent; Audio 67/67, 0 mismatches); `check_no_gl.sh` green |
| S15-T4 | Hardware verification example on PCH-1000 fw 3.70: wave ops/exports, UpdateSound, callback tone, stream/mixed processors, stats/logs, listen checklist | log PASS lines, 0 xruns/underruns/clipped, clean close, manual listen recorded | done — `examples/raylib_audio_gaps` (`VITD00001`, PCH-1000 fw 3.70): 23/23 PASS, stats buffers=569 frames=291328 xruns=0 stream/music underruns=0 clipped=0, mix_us avg/max 738/1663, cadence late=0 max_gap_us=10725, screenshot `audio_gaps.png` 960×544, exports under `ux0:data/VITD00001/`, clean `shutdown: complete`; manual listen checklist: 440 Hz 32-bit callback tone + LPF music + mixed half gain ran 0.5 s each with clean counters (subjective audibility is a listener item, audio was not captured) |
| S15-T5 | Release v1.4.0: version bump, release notes, D-055 results, LL/recipe/skill, `check_release.sh`, tag `v1.4` | `check_release.sh` green; tag on verified tree; skill diff empty; docs current | done — v1.4.0, `docs/release-notes-v1.4.md`, D-057 results, LL-079..LL-083, recipe `raylib-audio-wave-stream-extras.md`, skill refs updated+installed (diff empty), `check_release.sh` green, annotated tag `v1.4` |

## Implementation order

1. **S15-T0** (pure wave utilities, no mixer risk) → host tests.
2. **S15-T1** `UpdateSound` stop-ack + PCM copy; `SetAudioPoolSize` no-op → host tests.
3. **S15-T2** stream formats 8/16/32 + mixer float path, callbacks, stream and mixed
   processor chains with command-ring quiesce (largest task; do after T0/T1 green).
4. **S15-T3** tests/docs/ledger; **S15-T4** hardware verification; **S15-T5** v1.4.0.

## Exit criteria

- [x] All 14 audio functions declared with exact raylib 6.5-dev signatures and
      implemented; Audio ledger 67/67 (100%), total 436/630, 194 absent, 0 mismatches.
- [x] Host tests green including callback/stream-processor/mixed-processor paths,
      zero-alloc render and all previous golden audio/music tests exact.
- [x] Hardware verification example passes on PCH-1000 fw 3.70: PASS logs, 0
      xruns/underruns/clipped, clean close, listen checklist recorded; export files
      under `ux0:data/<TITLE>/`.
- [x] v1.4.0 release: release notes, api.md, design D-055, plan/README/index, LL,
      recipe, skill updated + installed (diff empty), annotated tag `v1.4`.

## Lessons and recipes

- LL entries for mixer per-source float path vs fast path, processor quiesce/ack
  without locks, raylib stream callback format semantics (stream native format), fixed
  processor limits, `UpdateSound` stop-copy ordering, wave format conversion rounding,
  `SetAudioPoolSize` no-op semantics.
- Recipe `raylib-audio-wave-stream-extras.md` (wave conversions/export, UpdateSound
  stop-ack, callback/processor chains, 8/16/32 stream formats, limits); update
  `docs/recipes/README.md`.
- Skill: update `docs/skill/psvitadeveloper/references/audio-and-input.md` and
  `raylib-compat-and-testing.md`; re-run `scripts/install_skill.sh`, verify diff empty.

## Notes

- Created from the 6.5-dev ledger and a survey of `src/core/v2d_audio.c`,
  `src/core/v2d_mixer.c`, `src/platform/vita/v2d_vita_audio.c` and raylib 6.5-dev
  `raudio.c`/audio examples; no implementation started.
- Combined with S14, the four requested areas (2D drawing/shapes/camera, textures/
  images/color, text/fonts, audio) reach 100% ledger coverage; remaining absent areas
  are 3D/shaders/VR (106), PSP platform (9), window/input/desktop (46) and core/files/
  system (33).
- Hardware verification caught and fixed a mixer lookahead underrun false positive
  (LL-081) and an example assertion bug (`IsAudioStreamProcessed` after one 512-frame
  push with the default 1024-frame chunk); final run 23/23 PASS with 0 stream underruns.
