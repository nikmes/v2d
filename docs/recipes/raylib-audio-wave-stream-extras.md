# Raylib audio wave, callback and processor extras

**When** — you are closing the raylib 6.5-dev audio gaps in a console 2D library: wave
editing/export, `UpdateSound`, 8/16/32-bit streams, stream callbacks, stream/mixed
processor chains. Companion to
[audio-stream-ring-and-decode-thread.md](audio-stream-ring-and-decode-thread.md) and
[audio-sound-registry-and-golden-mixer-tests.md](audio-sound-registry-and-golden-mixer-tests.md).

**Prerequisites** — working `v2d_audio.c` audio block/command ring, 32-voice mixer,
`dr_wav` memory write enabled (`DR_WAV_NO_STDIO` works), `SaveFileData`/`SaveFileText`.

## Steps

1. **Wave utilities (`src/core/v2d_audio_wave.c`)**
   - Treat `Wave.data` as 8-bit unsigned, 16-bit signed or 32-bit float, 1–2 channels.
   - `WaveCopy`: `calloc(frameCount*channels*sampleSize/8)` + copy; invalid → zero wave.
   - `WaveCrop`: require `0 <= init < final <= frameCount`; keep `final-init` frames; free old
     data, assign new.
   - `WaveFormat`: follow raylib 6.5-dev's PSP-host reference: `outFrames =
     ceil(frameCount * newRate / oldRate)`, linear interpolation, mono→stereo duplicates /
     stereo→mono keeps channel 0, store clamped/converted (`u8 v*127+128`, `s16 v*32767`,
     `f32` raw). Note 16→16 truncates by 1 LSB (LL-083).
   - `LoadWaveSamples`/`UnloadWaveSamples`: float array normalized `(u-128)/128`, `s/32768`,
     f32 as-is; free with `free`.
   - `ExportWave`: `.wav` via `drwav_init_memory_write` + `drwav_write_pcm_frames` (PCM 8/16,
     IEEE_FLOAT 32) then `SaveFileData`; `.raw` raw bytes; unknown ext → false.
   - `ExportWaveAsCode`: `WaveAsCode exporter v1.1` text via `SaveFileText` (ASCII-uppercase
     basename from `GetFileNameWithoutExt`, macros, byte array for 8/16 or float array for 32,
     20 values/line).

2. **`UpdateSound` + `SetAudioPoolSize`**
   - `UpdateSound`: clamp `frameCount` to `sound.frameCount` (warn), clear playing/paused,
     queue a stop-sync command that kills the mixer voice immediately (`memset` voice) and
     acks via `ctrl_ack`; wait boundedly, then copy S16 frames into the shared PCM group so
     aliases see the new data (LL-082).
   - `SetAudioPoolSize`: log once and ignore; the audio block is fixed at init (same as
     raylib's non-PSP-ME no-op).

3. **Stream formats 8/16/32 (`v2d_audio.c`, `v2d_music.h`, `v2d_mixer.c`)**
   - Add a `format` field (`V2D_SAMPLE_S16/U8/F32`) to `V2dMusicShared`; stream slots store
     `bytes_per_sample` and size the ring by bytes (`capacity*channels*bps`).
   - `UpdateAudioStream` copies native bytes; mixer reads rings through a format-aware
     `ring_read_sample` (U8 `(u-128)*256`, F32 clamp `*32767`). Route to the extended float
     mixer whenever any active music/stream voice is non-S16 or any processor is active; keep
     the direct int16 fast path bit-identical otherwise (LL-079).

4. **Callbacks (`SetAudioStreamCallback`)**
   - Store callback in the stream slot via a command with a `uintptr_t` payload; fill the ring
     in `v2d__audio_render` before the mixer: needed frames
     `ceil(frames*rate*pitch/48000)`, chunks ≤512, zero scratch, call
     `cb(scratch, n)` in **native format/channels**, write wrap, advance `write_pos` release
     (LL-080). NULL resumes push-ring; no-op `UpdateAudioStream` while callback set.

5. **Processors (`Attach/DetachAudioStreamProcessor`, `Attach/DetachAudioMixedProcessor`)**
   - Static chains `procs[140][8]`, `mixed_procs[8]`, `processors_active` count refreshed on
     attach/detach. Commands carry source id + callback pointer; handler attaches/detaches and
     increments `ctrl_ack`; main waits boundedly (LL-079).
   - Resolve source from tagged handles: sound→slot, music→128+slot, stream→136+slot.
     Clear the chain on `CMD_FREE_SOUND`/`CMD_MUSIC_FREE`/`CMD_STREAM_FREE`.
   - Extended mixer: per voice float32 stereo scratch ≤512 frames, run chain in order, apply
     pan/volume/master/gain, accumulate; run mixed chain on final float stereo mix; clamp to
     S16 and count `clipped`.

## Verify

- Host: `ctest --preset host` (`test_audio` S15 block: wave copy/crop/format/samples/export,
  UpdateSound alias/clamp, 32f/16s/8u callbacks, playing callback switch, processor order/
  gain/detach/limits, mixed on sound+stream, music.stream, slot-reuse chain clear, zero-alloc
  render with callback+processor, callback `stream_underruns == 0`).
- Hardware example `examples/raylib_audio_gaps` (VITD00001): check PASS lines
  `export_wav`, `export_wav_roundtrip`, `export_wav_f32`, `export_wave_code`, `update_sound`,
  `stream_callback_32f_valid`, `callback_ran`, `stream_processor_ran`, `mixed_processor_ran`,
  `stats_zero_xruns`, `stats_zero_underruns`, `stats_zero_clipped`, `stats_live_zero`, clean
  `shutdown: complete`; exports under `ux0:data/VITD00001/`.

## Pitfalls

- Ring-boundary interpolation lookahead caused false underruns with exact-buffer callback
  streams; count underruns only when `idx >= write_pos` (LL-081).
- Forgetting to clear processor chains on slot free leaks callbacks into reused slots
  (LL-079).
- `V2dAudioCmd` needs a pointer-sized field; a 32-bit-only pointer breaks the 64-bit host test
  builds.
- Callback memory: static scratch shared across streams, zeroed before each call; callbacks
  must not retain the buffer or allocate/lock/log.
- Processor callbacks get float32 stereo interleaved frames (`frames*2` floats), even for
  mono streams; callbacks get native stream channels (mono = `frames` samples).
