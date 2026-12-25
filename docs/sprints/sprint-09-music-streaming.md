# Sprint 09 — Music streaming and decoders

> Status: done (2026-12-25) · Depends on: S08 · Deliverable: streaming
> `Music` API with WAV/OGG/MP3/QOA decoders, decode thread and a 5-minute soak

## Goal

Add streaming music: a decode thread fills a ring per playing stream from decoders
(`stb_vorbis` OGG, `dr_mp3`, `qoa`, `dr_wav` WAV) while the mixer consumes it, with
raylib 6.2's `Music` API including seek, loop and time queries.

## Baseline and pinned raylib 6.2 music semantics

Baseline raylib 6.2 (`raylib.h`, `raudio.c`).

- `Music { AudioStream stream; unsigned int frameCount; bool looping; int ctxType;
  void *ctxData; }` (all five fields kept). Default `looping = true` at load.
- Functions in 6.2: `LoadMusicStream`, `LoadMusicStreamFromMemory`, `IsMusicValid`,
  `UnloadMusicStream`, `PlayMusicStream`, `IsMusicStreamPlaying`,
  `UpdateMusicStream`, `StopMusicStream`, `PauseMusicStream`, `ResumeMusicStream`,
  `SeekMusicStream`, `SetMusicVolume`, `SetMusicPitch`, `SetMusicPan`,
  `GetMusicTimeLength`, `GetMusicTimePlayed`.
  **There is no `SetMusicLooping` in raylib 6.2** (the old sprint text listed it):
  looping is the public `Music.looping` field the user sets directly
  (`music.looping = false;`). It is removed from scope.
- `GetMusicTimeLength = frameCount / stream.sampleRate`.
- `IsMusicValid` checks loaded context + `frameCount > 0` + stream sampleRate/
  sampleSize/channels > 0. `UnloadMusicStream` stops playback first, frees stream
  buffers and decoder context.
- `UpdateMusicStream` is the raylib pump (called every frame); when not playing it
  returns; for non-looping music it stops at the end; looping wraps to the start.
- `v2d` stores **S16 native channels (1–2) at the source sample rate** for each
  decoded chunk (same convention as S08 `Sound`), reports that stored format in
  `Music.stream.sampleRate/sampleSize=16/channels`, and `Music.frameCount` = total
  source frames (OGG `stb_vorbis_stream_length_in_samples`, MP3
  `drmp3_get_pcm_frame_count`, WAV `totalPCMFrameCount`, QOA header `samples`).
- `Music.stream.buffer` holds an opaque generation handle
  `(rAudioBuffer *)(uintptr_t)((gen<<16)|(slot+1))`, `stream.processor = NULL`;
  `ctxType` = internal decoder enum (WAV/OGG/MP3/QOA), `ctxData` = opaque handle
  value (never dereferenced by callers; documented opaque, like `id` fields).
- Out of scope (documented absent, S10 list): public `AudioStream` API
  (`LoadAudioStream`, `UpdateAudioStream`, `IsAudioStreamProcessed`,
  `PlayAudioStream`/`Pause`/`Resume`/`Stop`/`IsPlaying`, `SetAudioStreamVolume/
  Pitch/Pan`, `SetAudioStreamBufferSizeDefault`, callbacks/processors,
  `AttachAudioMixedProcessor`), FLAC (`dr_flac` not vendored), XM/MOD trackers,
  `LoadMusicStream` from `.raw`, crossfading. Decoders implemented: WAV, OGG, MP3,
  QOA only (the sprint deliverable's "HDR" was a typo — no HDR audio, fix to WAV).

### Pinned engine design

- **Decoder interface** (`src/core/v2d_decoder.c/.h`): uniform in-memory decoder
  (`open(type, data, size)`, `info(&rate,&channels,&frames)`, `read(int16_t*, frames)`
  → frames or negative error, `seek(frame)`, `close`). Decoders: WAV (`dr_wav`,
  existing memory TU), OGG (`stb_vorbis_open_memory`,
  `stb_vorbis_get_samples_short_interleaved`, `stb_vorbis_seek`), MP3
  (`drmp3_init_memory`, `drmp3_read_pcm_frames_s16`, `drmp3_seek_to_pcm_frame`),
  QOA (own reader over `qoa_decode_header` / `qoa_decode_frame` into S16; seek to
  QOA frame boundary `QOA_FRAME_LEN = 5120` samples, matching raylib's frame-granular
  QOA seek). Mono/stereo only (>2 channels rejected at load with warning). All
  decoders output S16 interleaved at the source rate.
- **Compression source model:** `LoadMusicStream` reads the whole file sequentially
  once (weak `LoadFileData`, aligning with hardware.md: scattered reads are slow) and
  `LoadMusicStreamFromMemory` copies the caller's buffer; the compressed bytes live
  in a heap buffer owned by the stream (freed at unload; reported as
  `music_mem_used/peak`). Decode thread and decoders are memory-only: **no file I/O
  during playback**. Cap: reject compressed inputs > 32 MiB.
- **Threads:** `InitAudioDevice` now creates **two** threads: the S08 mixer thread
  (`v2d_audio`, USER_1 0x20000) and the decode thread `v2d_decode` (priority
  `0x10000100`, 64 KiB stack, pinned `SCE_KERNEL_CPU_MASK_USER_2` 0x40000, mask read
  back and logged). Decode loop: process decode commands, top up rings of active
  streams in chunks (up to 4096 frames per step), sleep ~2 ms while work is pending
  and ~10 ms when idle (no busy spin, no logging/locks); diagnostics via atomics.
  Main thread → decode thread SPSC command ring (32 entries: `SEEK`, `REWIND/STOP`,
  `UNLOAD`); mixer command ring (S08) gains music opcodes (`MUSIC_PLAY`, `MUSIC_STOP`,
  `MUSIC_PAUSE`, `MUSIC_RESUME`, `MUSIC_SET_VOLUME/PITCH/PAN`, `MUSIC_FREE`).
  `CloseAudioDevice` stops decode thread (join) before the mixer and frees music
  state before the audio block. Decoder libraries may allocate internally at
  open/seek on the decode thread (never in the mixer/render path; audited for
  per-frame allocation).
- **Stream ring + shared state** (`V2dMusicShared`, portable):
  - Ring: 64 KiB per stream allocated from the 4 MiB audio block (max 4 music
    streams `V2D_AUDIO_MAX_MUSIC 4` → ≤256 KiB), S16 frames, capacity in frames =
    `65536 / (channels*2)` (16384 stereo / 32768 mono, power of two) so ring index =
    `frame_pos & (capacity-1)`.
  - Atomic positions: `write_pos` (decode thread, source frames, monotonic per
    epoch), `read_pos` (mixer), `epoch` (decode publishes on seek/rewind), `epoch_ack`
    (mixer writes after switching), `seek_pos`, `state` (0 stopped/1 playing/
    2 paused), `looping`, `eof`, `frames_played` (mixer-updated source position),
    `underruns`. `decode` computes free space from `write_pos - read_pos` (stale
    `read_pos` only makes it conservative).
  - **Seek/reset handshake (lock-free):** decode thread does `decoder.seek(target)`,
    sets `write_pos = seek_pos = target`, `eof = 0`, publishes `epoch++`; waits
    (with 1 ms sleeps, bounded ~100 ms) for `epoch_ack == epoch`; mixer at the start
    of every buffer sees `epoch != local_epoch`, sets `read_pos = seek_pos`, resets
    the music voice resampler position, sets `frames_played = target`, writes
    `epoch_ack`, then reads only data written after the seek. No locks in the mixer.
  - **Loop:** decode thread handles looping itself: at decoder EOF with `looping` it
    calls `decoder.seek(0)` and keeps writing seamlessly (gapless ring); mixer's
    `frames_played` wraps modulo `frameCount`. With `looping == false` decoder sets
    `eof = 1`; mixer finishes when `read_pos >= write_pos && eof`, sets state stopped
    and resets `frames_played` to 0 (raylib stops at the end).
  - **Underrun:** when the mixer needs a frame beyond `write_pos` and `eof == 0`, it
    outputs silence for that voice for the buffer (holds position), increments
    `music_underruns`, and resumes when data arrives.
- **Mixer music voice** (same mixer core): reads source frames from the ring with
  linear interpolation via `pos` (double, ring-absolute frames; step =
  `rate * pitch / 48000`), mono→stereo, equal-power pan, volume × master, 32-frame
  attack/release ramp, round+saturate S16; paused freezes `pos` and `frames_played`;
  stop fades 32 frames and kills the voice; voice slot is per music stream (one
  voice each; no stealing needed).
- **Music API** (`src/core/v2d_audio.c`, portable): 4-stream registry keyed by the
  generation handle in `Music.stream.buffer`; `LoadMusicStream`/`FromMemory` validate
  extension, cap size, decode header, build `Music` (frameCount, looping=true,
  stream fields, ctxType/ctxData opaque; failure → zero `Music` + log);
  `IsMusicValid` registry lookup + field checks; `PlayMusicStream` sets state playing
  (stopped → decode rewinds/seeks to 0 then plays; paused → resumes; already playing
  → no-op); `PauseMusicStream`/`ResumeMusicStream` toggle state/voice paused;
  `StopMusicStream` stops voice, sets state stopped, resets `frames_played = 0`,
  enqueues decode rewind to 0; `SeekMusicStream(seconds)` clamps target to
  `[0, frameCount]`, converts to frames (`position * sampleRate`), enqueues decode
  seek + mixer epoch handling, sets `frames_played = target` (QOA quantized to
  5120-sample frame boundary; log if clamped); `IsMusicStreamPlaying` = state==1;
  `SetMusicVolume/Pitch/Pan` same clamps as Sound (volume 0..1, pan -1..1, pitch
  0.01..8, pitch<=0 ignored) and update the voice; `UpdateMusicStream` validates,
  syncs `music.looping` into the shared state, wakes the decode thread if needed and
  returns (decode thread keeps rings topped up while playing; documented deviation:
  playback continues even if `UpdateMusicStream` is skipped, still expected by raylib
  code); `GetMusicTimeLength = frameCount / sampleRate`;
  `GetMusicTimePlayed = frames_played / sampleRate` (for looping, `frames_played` is
  kept modulo frameCount; paused holds; stopped/natural end = 0).
  `UnloadMusicStream` kills the handle immediately, enqueues mixer `MUSIC_FREE` and
  decode `UNLOAD`, waits for both acks (bounded, platform sleep hook), frees the
  ring block, compressed buffer, decoder context and slot; stale handles rejected.
- **Stats** (`include/v2d.h`, append to `V2dAudioStats`): `music_live`,
  `music_underruns`, `decode_errors`, `music_mem_used`, `music_mem_peak`; close log
  adds `music: live=%u underruns=%u decode_errors=%u mem=%u/%u`.
- **Fixtures** (`tools/gen_music_fixtures.py` committed): `ffmpeg` (libvorbis /
  libmp3lame, `-fflags +bitexact` deterministic) generates OGG/MP3; `tools/qoa_encode.c`
  (host helper compiled ad hoc against `qoa.h`) encodes QOA; Python writes WAV.
  Fixtures (`tests/fixtures/music/`): a short deterministic ramp/tone stereo and
  mono set at 48 k/44.1 k (e.g. `ramp48k_s16_mono.{wav,ogg,mp3,qoa}`,
  `tone44k_s16_stereo.{wav,ogg,mp3}`, `tone22k_mono.qoa`), plus `bad.ogg`,
  `bad.mp3`, `bad.qoa`, `six_channel.ogg` (rejected). Expected decoded PCM FNV-1a
  checksums and frame counts are recorded in `test_audio` (computed once from the
  committed decoder and verified against a reference decode; seek/resume returns the
  same tail checksum as a full decode from that offset).

## Starting state from S08 (verify/extend, do not duplicate)

- `src/core/v2d_mixer.c/.h`: 32 voices (static S16 PCM, linear resample, pan, ramps,
  loop, steal), `v2d__mixer_render`; `src/core/v2d_audio.c/.h`: 4 MiB block
  allocator, 64-slot Sound registry, 128-entry SPSC command ring, public Sound API,
  device API via strong `v2d__platform_audio_ops()`, stats, 4 MiB block attach.
- `src/platform/vita/v2d_vita_audio.c`: MAIN port 512/48000/stereo, mixer thread
  `v2d_audio` on USER_1 (mask 0x20000), blocking output pacing, error reopen, NULL
  drain; `CloseAudioDevice` stops the thread and logs `audio:`.
- `third_party/dr_wav/` (v0.14.7 pinned, `DR_WAV_NO_STDIO`), `tools/gen_wav_fixtures.py`;
  `include/raylib.h` has `Wave`/`AudioStream`/`Sound` types and Sound/Wave API; no
  `Music` type/functions yet, no `stb_vorbis`/`dr_mp3`/`qoa` in `third_party/`.
- Host `test_audio` (21 tests) uses inline mode (no threads) via
  `v2d__audio_core_attach` + `v2d__audio_process_commands` + `v2d__audio_render`.
- Examples `audio_spike`, `audio_sound_loading`.

## Tasks

| Id | Task | Acceptance | Status |
|---|---|---|---|
| S09-T0 | **Music/decode-thread hardware spike:** `examples/audio_music_spike` (uses the S09-T1 decoders and a pinned thread): create a thread on `SCE_KERNEL_CPU_MASK_USER_2` (mask readback `0x40000`), decode each committed fixture (WAV/OGG/MP3/QOA) through the real decoder interface into a 64 KiB ring loop for ~1 s each, logging decode µs per 1024 frames, real-time factor and a PCM checksum; run the S08 mixer thread on USER_1 simultaneously and log main-loop fps while decoding (three threads); verify `sceKernelGetThreadCpuAffinityMask` and clean exit; optionally `InitAudioDevice` + a short looped OGG to confirm device+decode together | log records affinity `0x40000`, per-format decode speed/RTF and checksums, main loop ~60 fps during decode, no errors; tone/music audible (manual listen) | done |
| S09-T1 | **Vendor decoders + fixture generator + decoder interface:** add `third_party/stb/stb_vorbis.c` (v1.25, stb commit `21866938dc8288aec83f31bb02e655a0d3847cd7`, public domain; `STB_VORBIS_NO_STDIO`), `third_party/dr_mp3/dr_mp3.h` (v0.7.5, dr_libs commit `dfbebc36e7a17a0f9511798c1bd77d96f0e74413`, public domain/MIT-0), `third_party/qoa/qoa.h` (phoboslab/qoa commit `e01e0657aa2759c920c13515b98aec67c712168a`, MIT); update `third_party/NOTICE` + README pins; `tools/gen_music_fixtures.py` + `tools/qoa_encode.c` and committed fixtures/checksums; `src/core/v2d_decoder.c/.h` (+ implementation TUs `v2d_stbvorbis.c`, `v2d_drmp3.c`, `v2d_qoa.c`) with uniform open/info/read/seek/close; WAV via existing dr_wav; mono/stereo only; reject >32 MiB/unknown extension | `tests/test_music.c` (or `test_audio` extension): every good fixture opens with expected rate/channels/frameCount; full decode S16 matches recorded FNV-1a; seek to 50%/tail and read matches the tail of a full decode (QOA within its 5120-frame boundary + logged quantization); EOF returns 0; bad/ext/six-channel rejected; OGG stereo/mono, MP3 mono/stereo, QOA mono/stereo covered | done |
| S09-T2 | **Stream ring, epoch handshake and decode service:** `src/core/v2d_music.h/.c` (portable, uses audio block allocator + ring helpers): `V2dMusicShared`, ring write/read/free/underrun helpers, epoch publish/ack protocol, per-stream frames_played/time math, decode command ring (32 entries SEEK/REWIND/UNLOAD), `v2d__audio_music_service()` (drains decode commands, tops up active rings up to 4096 frames/step, loops via decoder seek(0), sets eof, counts decode_errors; no logging/allocation), sleep/idle policy; decode thread host-simulatable (tests call service + `v2d__audio_render`) | `test_music` ring tests: write/read/wrap, free-space backpressure, underrun counter when render outruns service; epoch handshake: seek resets read/write and service waits for mixer ack; loop wraps seamlessly across ring boundary and `frames_played` modulo frameCount; non-loop eof stops voice and resets time; no allocator calls during service/render (malloc wrap) | done |
| S09-T3 | **Mixer music voice + Music API + lifecycle:** extend `v2d_mixer.c` with a music voice type reading `V2dMusicShared` (linear interpolation, mono→stereo, pan, ramps, pause, stop fade, underrun silence, epoch reset sync at buffer start), extend mixer command ops with `MUSIC_*`; `src/core/v2d_audio.c`: 4-slot music registry with generation handles in `Music.stream.buffer` (ctxType/ctxData opaque, stream fields = stored format, frameCount = total frames, looping default true), `LoadMusicStream`/`LoadMusicStreamFromMemory` (compressed buffer copy, 32 MiB cap), `IsMusicValid`, `Play/Pause/Resume/Stop/Seek/Unload`, `IsMusicStreamPlaying`, `SetMusicVolume/Pitch/Pan`, `UpdateMusicStream` (syncs looping), `GetMusicTimeLength/Played`, music stats; strong platform ops unchanged (decode thread part of platform start/stop) | `test_music`: load/info/valid/stale handle, 4-stream limit, compressed cap; play → service → render matches decoded PCM with attack ramp; pause freezes output/time; resume continues; stop resets; seek mid-play and while stopped; loop wrap time/position; non-loop natural end (stopped, time 0); pitch changes duration; volume/pan/master; unload during playback frees ring/decoder/mem (acks) and rejects stale handle; disabled/uninitialized device path safe | done |
| S09-T4 | **Vita decode thread + stats/robustness:** `src/platform/vita/v2d_vita_audio.c`: create `v2d_decode` thread in `platform_start` (priority `0x10000100`, 64 KiB stack, pinned `SCE_KERNEL_CPU_MASK_USER_2` 0x40000, log create/affinity readback), loop `v2d__audio_music_service()` with 2 ms/10 ms sleeps (no busy spin, no logging/locks), stop/join in `platform_stop_thread`, wake on commands; `CloseAudioDevice` log adds `music: live=… underruns=… decode_errors=… mem=…`; stats extended (`music_live`, `music_underruns`, `decode_errors`, `music_mem_used`, `music_mem_peak`); output-reopen path unchanged; core shutdown frees music | Vita build; hardware logs show both thread identities/masks (`0x20000` mixer, `0x40000` decode), 0 decode errors/underruns in examples/soak; `v2d_audio_stats` fields populated; `check_no_gl`/`check_vpk` pass | done |
| S09-T5 | **Examples + hardware evidence (incl. 5-minute soak):** `examples/audio_music_stream` (VPK assets from fixtures: WAV/OGG/MP3/QOA short loops; load each, log format/frames, play OGG, seek to 50% after 2 s, pause/resume, toggle `looping=false` near end for one track and `looping=true` loop for another, pitch/pan, play a WAV music + SFX together; 900 frames ≈15 s; calls `UpdateMusicStream` each frame; logs `v2d_audio_stats()` + `GetMusicTimePlayed/Length` every 60 frames; clean unload/close); `examples/audio_soak` (18000 frames = 300 s: looped OGG music + periodic click SFX + `UpdateMusicStream` each frame; logs music/audio stats every 600 frames (10 s): buffers, mix_us avg/max, xruns=0, music_underruns=0, decode_errors=0, live/mem stable; run with `--log-wait≈310`); `audio_music_spike` from T0; hardware run + manual listen checklist (music audibility, loop seamless, seek, pan/pitch, no clicks) and suspend/resume manual note | examples build, `check_vpk` clean; music stream log shows seek/pause/loop transitions and time played; 300 s soak log: 0 xruns, 0 music underruns, 0 decode errors, 0 output errors, stable memory, 60 fps display; listen + suspend checklist recorded as manual/unverified where not exercised | done |
| S09-T6 | **Docs close:** `docs/design.md` §6/§4.1/§4.3 + D-042, `docs/plan.md`/sprint README status, `docs/lessons-learned.md` entries with evidence, recipes (streaming ring/epoch seek/decode thread; decoder fixtures/checksums; 5-minute soak), recipe index, `docs/skill/psvitadeveloper/SKILL.md` Sprint 09 section; commit | sprint note + lessons + recipes + skill updated; clean commit | done |

## Exit criteria

- [x] T0 spike confirms decode thread on USER_2 (`0x40000`), decode speed/RTF for
      WAV/OGG/MP3/QOA and 60 fps main loop with 3 threads active.
- [x] OGG, MP3, QOA and WAV fixtures decode correctly on host (checksums +
      frame counts), with seek/resume and error paths tested.
- [x] Ring/epoch/mixer-music tests green: loop wrap, underrun, seek reset, unload
      acks; zero allocator calls in service/render path; Music API semantics match
      raylib 6.2 (`SetMusicLooping` absent, `Music.looping` field synced).
- [x] 5-minute (300 s) hardware soak: 0 underruns/xruns/decode errors, stable memory,
      60 fps; manual listen checklist and suspend/resume note recorded (not automated).
- [x] Memory accounting stays within the 4 MiB audio block (rings 256 KiB max) plus
      tracked compressed/decoder memory; `check_no_gl.sh` + `check_vpk.py` pass.
- [x] Lessons learned, recipes and `psvitadeveloper` skill updated.

## Review findings applied (2026-12-25)

1. **raylib 6.2 baseline corrected.** `SetMusicLooping` does not exist in raylib 6.2
   (looping is the public `Music.looping` bool, default true); removed from scope and
   `UpdateMusicStream` syncs the field into the stream state. Added 6.2 functions
   missing from the old scope: `LoadMusicStreamFromMemory`, `IsMusicValid`,
   `SetMusicPan`. `AudioStream` public API, FLAC/XM/MOD and `.raw` are explicitly
   absent/documented; the deliverable's "HDR" was a typo — formats are WAV/OGG/MP3/
   QOA.
2. **Compressed-source memory model pinned.** raylib streams from files; on Vita
   scattered small reads are slow (hardware.md), so `LoadMusicStream` reads the file
   sequentially once into a heap buffer (memory copy for `FromMemory`, 32 MiB cap)
   and decoders are memory-only; the decode thread does CPU work only (no file I/O
   during playback), tracked as music memory. This is a documented deviation.
3. **Decoder stack pinned:** stb_vorbis v1.25 (stb commit `21866938…`, public domain,
   `STB_VORBIS_NO_STDIO`), dr_mp3 v0.7.5 (dr_libs commit `dfbebc36…`, public
   domain/MIT-0), qoa.h (phoboslab/qoa commit `e01e0657…`, MIT) with our own S16
   memory stream reader (no `qoaplay` float path; seek is QOA-frame granular like
   raylib), WAV via existing dr_wav. Mono/stereo only; uniform decoder interface
   (open/info/read/seek/close) outputs S16 native rate/channels; frameCount from
   OGG `stream_length_in_samples`, MP3 `get_pcm_frame_count` (one-time scan cost),
   WAV total, QOA header.
4. **Ring + lock-free seek epoch protocol pinned.** 64 KiB ring per stream (power-of-
   two capacity in frames) from the 4 MiB audio block, max 4 streams (≤256 KiB);
   monotonic `write_pos`/`read_pos` and an `epoch`/`epoch_ack` handshake: decode
   publishes `seek_pos` + `epoch` after `decoder.seek`, waits for the mixer ack
   (≤100 ms, 1 ms sleeps), then writes; mixer at buffer start switches epoch, resets
   `read_pos`/resampler/`frames_played`, and reads only post-seek data — no locks in
   the mixer. Looping is done by the decoder (seek(0) at EOF, seamless ring); mixer
   wraps `frames_played` modulo frameCount. Underruns (consumer ahead of producer,
   not eof) output silence, hold position and count `music_underruns`.
5. **Play/Stop/Seek/Time semantics pinned.** `PlayMusicStream`: stopped → rewind to 0
   and play, paused → resume, playing → no-op (does not restart a stream). `Stop`
   stops voice, sets state stopped, rewinds to 0, time 0. `Seek` clamps to
   `[0, frameCount]`, works while playing or stopped, sets `frames_played` to target
   (QOA quantized to 5120). Non-looping natural end sets stopped and time 0.
   `GetMusicTimeLength = frameCount/sampleRate`; `GetMusicTimePlayed =
   frames_played/sampleRate` (mixer-updated, modulo for looping) — simpler and more
   precise than raylib's frameCursorPos formula; documented deviation.
   `UpdateMusicStream` syncs looping and wakes decode; decode thread keeps rings full
   while playing (works even if Update is skipped; deviation documented).
6. **Threads pinned:** second thread `v2d_decode` created at `InitAudioDevice`,
   priority `0x10000100`, 64 KiB stack, pinned `SCE_KERNEL_CPU_MASK_USER_2` (0x40000,
   read back/logged); sleep 2 ms busy / 10 ms idle; no logging/locks/allocation in the
   decode loop (decoder internals may allocate on open/seek; audited not per-frame and
   never in the mixer); two SPSC rings (decode 32 cmds, mixer extended with MUSIC_*).
   Unload waits for both mixer and decode acks; close joins decode then mixer.
7. **Stats/extensions:** append `music_live`, `music_underruns`, `decode_errors`,
   `music_mem_used`, `music_mem_peak` to `V2dAudioStats`; close log adds a `music:`
   line. Music handles hidden in `Music.stream.buffer`; `ctxType`/`ctxData` opaque.
8. **Verification plan:** decoder fixtures generated deterministically
   (`tools/gen_music_fixtures.py` with ffmpeg libvorbis/libmp3lame `+bitexact`,
   `tools/qoa_encode.c` + qoa.h, Python WAV) with recorded FNV-1a PCM checksums and
   seek-tail checks; host ring/epoch/service/mixer-music tests with malloc-wrap
   zero-alloc check; T0 `audio_music_spike` for thread mask + per-format decode speed
   + 3-thread 60 fps; `audio_music_stream` functional evidence; `audio_soak` 300 s
   (18000 frames, ~310 s log wait) expecting 0 xruns/underruns/decode errors, stable
   memory. Audibility, loop seamlessness, seek smoothness and suspend/resume are a
   manual checklist (not automatable); suspend/resume is a manual note.
9. **Tasks restructured** into T0 spike, T1 decoders+fixtures, T2 ring/epoch/service,
   T3 mixer music voice + Music API/lifecycle, T4 platform decode thread + stats,
   T5 examples + 300 s soak + manual checklist, T6 docs close.

## Lessons and recipes

- LL-NNN entries (decoder pins/checksums, 64 KiB ring + epoch seek protocol, decode
  thread sleep/pinning, time-played math, 300 s soak results, QOA frame-granular seek)
  in `docs/lessons-learned.md`.
- Recipes: `audio-stream-ring-and-decode-thread.md`,
  `audio-music-decoders-and-fixtures.md`, `audio-five-minute-soak.md`; update
  `docs/recipes/README.md`.
- `docs/skill/psvitadeveloper/SKILL.md` Sprint 09 section.

## Notes

## Notes

### Deviations and implementation decisions

1. **Decoders** — QOA uses your own frame reader (`qoa_decode_header` +
   `qoa_decode_frame`) over the vendored `qoa.h`, with seek quantized to `QOA_FRAME_LEN`
   (5120 samples). MP3 is compiled with `DR_MP3_NO_SIMD`: dr_mp3's SSE and NEON
   `f32→s16` conversions round differently by 1 LSB, so host checksums never matched
   the device until the scalar path was forced. Recorded MP3 checksums changed to
   `0x2BD0E548` (48k mono) and `0xEA5FDC7D` (44.1k stereo); all four formats now
   match host and device (LL-044).
2. **File layout** — the shared ring/state struct and helpers are header-only in
   `src/core/v2d_music.h` (no separate `v2d_music.c`); the decode service and Music
   API live in `src/core/v2d_audio.c`, `src/core/v2d_decoder.c` (QOA reader included
   there instead of a separate `v2d_qoa.c`), `v2d_mixer.c` carries the music voice.
   **Decode service loop** — `v2d__audio_music_service()` drains decode commands, then
   fills each playing stream's ring up to 4096 frames per step across the loop
   boundary (`decoder.seek(0)` on short read when `looping`), sets `primed` after the
   first fill, and counts underruns only once primed. Loop filling is synchronous in
   the service rather than a second decode pass; a ring that empties mid-buffer
   underruns for that buffer only (ring ≥ 16384 stereo frames vs 512-frame buffers).
3. **Music semantics** — `Music.looping` field synced by `UpdateMusicStream` (no
   `SetMusicLooping` in raylib 6.2); `SeekMusicStream` stores `frames_played`
   synchronously so a time query right after seek returns the target (QOA then snaps
   to the 5120-frame boundary on the next mixer epoch sync); `UpdateMusicStream` is
   not required for playback continuity (decode thread keeps rings full).
4. **Mixer hoisting** — pan `cosf/sinf`, resample `step` and the per-sample 64-bit
   atomics were moved to per-buffer pre/post loops in `v2d__mixer_render`; gain
   operation order is unchanged (golden tests bit-identical). One-voice mix time fell
   from 1393 µs to ~1019 µs avg per 512-frame buffer (LL-046). Further inner-loop
   restructuring is left for S10/S11.
5. **Thread pinning bug found by T0 spike** — the original S08 pattern (create thread
   with affinity 0, then `sceKernelChangeThreadCpuAffinityMask` before start) does
   not persist: `sceKernelStartThread` resets the mask to the create-time affinity.
   A probe in `audio_music_spike` proved it; the fix passes `USER_1` in
   `sceKernelCreateThread` for the mixer and `USER_2` for the decode thread and logs
   the mask read back after start (`create_mask=0x20000 mask=0x20000`,
   `create_mask=0x40000 mask=0x40000`). Soak/spike/stream were re-run on the fixed
   build (LL-047).
6. **Tests** — two `test_music` expectations were test bugs: the Stop/restart pan
   test still had pan clamped at -1 from the clamp check (reset `SetMusicPan(m, 0)`),
   and the non-loop end count expected source frames instead of 48 kHz output frames
   for a 0.5 s track (47 renders of 512, not ~22). Fixed in `tests/test_music.c`.
7. **Manual-only items** — music audibility, loop seamlessness, seek smoothness,
   clicks and suspend/resume are not verified by automation; see the checklist below.

### Evidence

Device: PCH-1000 (`model=0x10000`), firmware 3.70, clocks arm=333 / bus=222 / gpu=0 /
xbar=111 MHz; build `v2d 0.1.0 (v2d-ba4ff04-20261225T194704Z)` (latest sources built
with the same build-id base `ba4ff04`).

**Host checks** — `ctest --preset host`: 22/22 passed (`test_music` added: fixture
frame counts/rates/channels, FNV checksums, EOF, seek tails, QOA quantization, error
paths, full Music API lifecycle, loop/non-loop, 4-stream limit, underrun, stale
handles, zero allocator calls in service/render). `scripts/check_no_gl.sh` OK;
`scripts/check_vpk.py`: 0 errors/0 warnings for `v2d_musicspike`, `v2d_musicstream`,
`v2d_audiosoak` (10/11/8 entries).

**T0 — `audio_music_spike`** (300 frames, 5.517 s, threads: mixer `create_mask=0x20000
mask=0x20000`, audio decode `create_mask=0x40000 mask=0x40000`, spike decode
`self_mask=0x40000 main_read_mask=0x40000`; main loop `fps=60` in every 60-frame
sample):

```
audio_music_spike: affprobe create_mask=0x00000 change_ret=0x00000000 before=0x40000 start=0x00000000 after=0x00000 running=0x00000 change2=0x00000000 changed=0x20000 wait=0x00000000 ended=0x20000
audio_music_spike: affprobe create_mask=0x40000 change_ret=0x00000000 before=0x40000 start=0x00000000 after=0x40000 running=0x40000 change2=0x00040000 changed=0x20000 wait=0x00000000 ended=0x20000
audio_music_spike: tone48k_s16_mono.wav ... chunk_us avg/max=8/20 rtf=0.0004 checksum=0x8C07D125 expect=0x8C07D125 match=1
audio_music_spike: tone48k_s16_mono.ogg ... chunk_us avg/max=601/1125 rtf=0.0289 checksum=0xC2867A75 expect=0xC2867A75 match=1
audio_music_spike: tone48k_s16_mono.mp3 ... chunk_us avg/max=934/2049 rtf=0.0449 checksum=0x2BD0E548 expect=0x2BD0E548 match=1
audio_music_spike: tone48k_s16_mono.qoa ... chunk_us avg/max=287/1357 rtf=0.0138 checksum=0x2716B2CA expect=0x2716B2CA match=1
audio_music_spike: decode thread done us=248585 errors=0
audio_music_spike: final voices=0 buffers=476 mix_us avg/max=1017/1195 xruns=0 errors=0 music_live=0 underruns=0 decode_errors=0 mem=0/65536 music_mem=0/20896
music: live=0 underruns=0 decode_errors=0 mem=0/20896
```
(each format 3 passes = 72 chunks of 1024 frames; seek-to-half + rewind verified;
`CloseWindow: frames=300 elapsed=5.517 s avg=54.38 fps` includes window/audio init
and the probe; the 60 fps steady samples above are the loop rate.)

**T5 — `audio_music_stream`** (900 frames, 15.262 s): 4 streams loaded
(`ogg valid=1 frames=24000 rate=48000 ch=1 ... ctxType=2`, `wav ... ctxType=1`,
`mp3 frames=22050 rate=44100 ch=2 ... ctxType=4`, `qoa frames=11025 rate=22050 ch=1
... ctxType=5`, all `size=16 looping=1 length=0.500`; click valid=1 frames=64).
Logged transitions: `seek ogg 0.25s -> played=0.250` (immediate) and `frame=120 ogg
play=1 0.250/0.500`; `pause ogg (playing=0 played=0.242)`, `resume ogg (playing=1)`;
`stop wav (played=0.000); play qoa seek 0.25 -> played=0.250` (frame 600
`qoa play=1 0.230/0.500`, 5120/22050 quantization); `mp3 after 1.5s playing=0
played=0.000`; `seek ogg 0.49s (loop wrap test) played=0.490`; `mp3 non-loop end
playing=0 played=0.000`; `unloaded (valid ogg=0 wav=0 mp3=0 qoa=0)`. Stats:
`buffers=1427 mix_us avg/max=1206/2006 xruns=0 errors=0 reopens=0 stolen=0
music_live=4 -> 0 underruns=0 decode_errors=0 mem=0/262272 music_mem=0/131802`;
`CloseWindow: frames=900 elapsed=15.262 s avg=58.97 fps`; clean close.

**T5 — `audio_soak`** (18000 frames, 300.439 s, final pinned build): 31 samples at
600-frame intervals all identical in counters:
```
audio_soak: frame=600 fps=60 playing=1 played=0.463/0.500 stats sounds=1 voices=1 buffers=943 mix_us avg/max=1032/1175 xruns=0 errors=0 reopens=0 stolen=0 music_live=1 underruns=0 decode_errors=0 mem=65664/65664 music_mem=20896/20896
audio_soak: frame=18000 fps=60 playing=1 played=0.256/0.500 stats ... buffers=28158 mix_us avg/max=1025/1264 xruns=0 errors=0 reopens=0 stolen=0 music_live=1 underruns=0 decode_errors=0 mem=65664/65664 music_mem=20896/20896
audio_soak: final buffers=28162 mix_us avg/max=1025/1264 xruns=0 errors=0 reopens=0 stolen=0 music_live=0 underruns=0 decode_errors=0 mem=0/65664 music_mem=0/20896
audio: sounds_live=0 loaded=1 voices_peak=2 buffers=28162 mix_us avg/max=1025/1264 xruns=0 errors=0 reopens=0 stolen=0 mem=0/65664
music: live=0 underruns=0 decode_errors=0 mem=0/20896
CloseWindow: frames=18000 elapsed=300.439 s avg=59.91 fps
```
`AUDIO: Device closed successfully`, `shutdown: complete`, exit 0, no core dump;
memory constant across all 31 samples; `GetMusicTimePlayed` wrapped continuously.

**Regression** — `text_simple` after the audio changes: 600 frames, 9.995 s,
`avg=60.03 fps`, clean shutdown.

### Manual checklist (not automated — record when a human listens)

- [ ] Music audible for OGG/WAV/MP3/QOA (pitch correct, 440/330/660 Hz tones).
- [ ] Loop wrap at 0.5 s is seamless (no click/gap) in `audio_music_stream` and soak.
- [ ] Seek mid-play is smooth (no glitch/loop splice); pause freezes, resume continues.
- [ ] Pitch 1.25 and pan L/R are perceptible; music + click SFX balance is clean.
- [ ] Non-looping track ends silently (no click) and time resets.
- [ ] Suspend/resume while music plays: on resume audio either continues or the port
      reopens cleanly (documented: no catch-up logic; mixer records errors/reopens).
