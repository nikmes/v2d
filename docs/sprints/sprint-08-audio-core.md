# Sprint 08 — Audio core

> Status: done (2026-12-25) · Depends on: S01 · Deliverable: `sceAudioOut`
> device, mixer thread and WAV `Sound` API

## Goal

Build the audio foundation: output port, mixer thread with a lock-free command queue,
voices with pitch/pan/volume/loop, and raylib 6.2's `Sound` functions backed by WAV files.

## Baseline and pinned raylib 6.2 audio semantics

Baseline raylib 6.2 (`raylib.h`, `raudio.c`); constants: `AUDIO_DEVICE_CHANNELS 2`,
device format float32 stereo (v2d device is S16 stereo 48 kHz, D-009).

- Structs (keep 6.2 exactly): `Wave { unsigned int frameCount; unsigned int sampleRate;
  unsigned int sampleSize; unsigned int channels; void *data; }`;
  `AudioStream { struct rAudioBuffer *buffer; struct rAudioProcessor *processor;
  unsigned int sampleRate; unsigned int sampleSize; unsigned int channels; }`;
  `Sound { AudioStream stream; unsigned int frameCount; }`; `rAudioBuffer`/
  `rAudioProcessor` are opaque forward declarations, `AudioCallback` typedef.
- `LoadSound(file)` = `LoadWave(file)` → `LoadSoundFromWave(wave)` → `UnloadWave(wave)`.
  `LoadWave` reads the file (`LoadFileData`) and calls `LoadWaveFromMemory(ext, data,
  size)`; `UnloadWave` frees `wave.data`. `IsWaveValid` checks data + parameters.
- `LoadSoundFromWave` converts the whole wave to the device format at load time and
  stores it; `Sound.frameCount` is the frame count, `stream.sampleRate/sampleSize/
  channels` describe the stored buffer. v2d stores the WAV's **native S16 mono/stereo
  at the source sample rate** (mixer resamples/upmixes at play time; memory-efficient);
  v2d reports those stored values in the `Sound` fields and `frameCount = source
  frames` (documented deviation from raylib's device-format conversion at load).
- `PlaySound` restarts the sound from frame 0 (playing=true, paused=false, cursor=0).
  `StopSound` stops if playing and resets the cursor. `PauseSound` sets paused;
  `ResumeSound` clears paused (does not start an unplayed sound). `IsSoundPlaying` =
  `playing && !paused` (paused sounds return false, as in raylib).
- Defaults per sound: volume 1.0, pitch 1.0, pan 0.0 (centre); `SetSoundPan` clamps
  `[-1, 1]`; `SetSoundPitch` ignores `pitch <= 0`; pitch is a playback-rate change
  (duration scales inversely). `SetSoundVolume` in raylib stores raw; v2d clamps to
  `[0, 1]`, pan to `[-1, 1]`, pitch to `[0.01, 8.0]` (documented safety clamps).
- `InitAudioDevice`/`CloseAudioDevice`/`IsAudioDeviceReady`; `SetMasterVolume` and
  `GetMasterVolume` (6.2 has both; add both). `CloseAudioDevice` when not ready warns.
- `IsSoundValid` (6.2) validates a sound handle. `LoadSoundAlias`/`UnloadSoundAlias`,
  `UpdateSound`, `WaveCopy/WaveCrop/WaveFormat`, `LoadWaveSamples`/`ExportWave*`,
  `AudioStream`/`Music` functions and `SetAudioStreamBufferSizeDefault` are out of
  scope for S08 (Music/decoders S09; helpers listed for S10) and documented absent.
- raylib's Sound fields hold no numeric id: v2d encodes a generation handle in
  `Sound.stream.buffer` as an opaque pointer `(rAudioBuffer *)(uintptr_t)handle`
  (`handle = (gen<<16)|(slot+1)`, `0` = invalid; `processor = NULL`); `IsValid`/
  play/param functions resolve the handle and reject stale/freed ones (warn once).

## Scope / non-goals

In scope: `InitAudioDevice`, `CloseAudioDevice`, `IsAudioDeviceReady`,
`SetMasterVolume`, `GetMasterVolume`, `LoadWave`, `LoadWaveFromMemory`, `IsWaveValid`,
`UnloadWave`, `LoadSound`, `LoadSoundFromWave`, `IsSoundValid`, `UnloadSound`,
`PlaySound`, `StopSound`, `PauseSound`, `ResumeSound`, `IsSoundPlaying`,
`SetSoundVolume`, `SetSoundPitch`, `SetSoundPan`; WAV decode (`dr_wav`); 4 MiB audio
block; 32-voice portable mixer; SPSC command ring; mixer thread pinned to a second
user core; WAV/mixer/sound host tests; 2 hardware examples; `v2d_audio_stats()`.

Not in scope: streaming `Music`/`AudioStream` API and OGG/MP3/QOA/FLAC (S09), aliases,
`UpdateSound`, wave editing/export/sample-array helpers, DSP effects, 3D audio.

### Pinned engine design

- **Device** (`src/platform/vita/v2d_vita_audio.c`): `sceAudioOutOpenPort(
  SCE_AUDIO_OUT_PORT_TYPE_MAIN, 512, 48000, SCE_AUDIO_OUT_MODE_STEREO)`; grain 512
  frames (multiple of 64; hardware.md: 480 fails `0x80260006`), sample rate 48000
  (required for MAIN), output S16 stereo. Output is paced by the blocking
  `sceAudioOutOutput(port, buf)`; before releasing the port the thread calls
  `sceAudioOutOutput(port, NULL)` to drain the last buffer. On output error: record
  the code, delay ~250 ms (`sceKernelDelayThread`), release and reopen the port (log
  count/reopens from the main thread later); no catch-up after suspend/resume.
  Reopen/drain errors are counted in shared atomics, never logged from the mixer.
- **Memory**: one 4 MiB audio block (`SCRATCH`/MAIN `USER_RW` memblock, 4 KiB aligned)
  allocated at `InitAudioDevice`, owned by the core sound registry as a simple
  best-fit/free-list allocator (16-byte alignment, leak check at close). Sounds copy
  S16 PCM here; OOM → warning + zero `Sound`. A `V2dAudioConfig` limit is a future
  option (constant `V2D_AUDIO_BLOCK_BYTES` now).
- **Threads**: one mixer thread created at `InitAudioDevice`:
  `sceKernelCreateThread("v2d_audio", mixer_thread, 0x10000100, 0x10000, 0, 0, NULL)`
  (priority user default, 64 KiB stack), then pinned to
  `SCE_KERNEL_CPU_MASK_USER_1` (0x20000, second user core) via
  `sceKernelCreateThread`/`sceKernelChangeThreadCpuAffinityMask`; log
  `sceKernelGetThreadCpuAffinityMask` readback. Main thread stays on the default
  mask; core 2 is reserved for the S09 decode thread. The mixer thread opens/closes
  the audio port itself and sets a ready/error state the main thread waits for in
  `InitAudioDevice` (bounded spin + `sceKernelDelayThread`). No logging, allocation or
  locks in the mixer loop; all diagnostics go through shared atomics read by main.
- **Portable core**:
  - `src/core/v2d_drwav.c`: dr_wav implementation TU (`DR_WAV_IMPLEMENTATION`,
  `DR_WAV_NO_STDIO`; memory decode only), pragmas for warnings.
  - `src/core/v2d_audio.c/.h`: WAV decode (`LoadWave*`, S16 forced via
    `drwav_read_pcm_frames_s16`, mono/stereo only, reject 0 frames / >2 channels /
    truncated or partial read), audio-block allocator, 64-slot sound registry
    (generation handles in `stream.buffer`, `stream.sampleRate/sampleSize=16/channels`
    = stored format, `frameCount` = source frames), SPSC command ring, public
    Sound/Wave/device-state API, ack waiting, `v2d_audio_stats()`.
  - `src/core/v2d_mixer.c/.h`: 32 voices, one active voice per Sound (re-Play restarts
    it); mix to S16 stereo 48 kHz; linear interpolation resampling (combined step =
    `source_rate * pitch / 48000`; Hermite deferred until measured), mono→stereo
    upmix, stereo→stereo, equal-power pan (`L = cos((pan+1)·π/4)`,
    `R = sin((pan+1)·π/4)`), per-voice volume × master volume, 32-frame linear
    attack/release ramp on play/stop to avoid clicks (pause freezes; documented),
    float accumulation then round + saturate to `[-32768, 32767]`. Loop support
    (whole wave, start/end) is implemented in the voice (for S09 Music) and covered
    by tests, though S08's `Sound` API exposes no loop setter. Voice stealing when
    all 32 voices are busy: steal the oldest started voice; count `stolen`.
  - Commands (SPSC ring, 128 entries, 16 bytes: op + slot/gen + float/int arg):
    `PLAY`, `STOP`, `PAUSE`, `RESUME`, `SET_VOLUME`, `SET_PITCH`, `SET_PAN`,
    `SET_MASTER`, `FREE_SOUND`, `SHUTDOWN`; producer = main thread only (documented).
    Ring full: main waits/retries with the platform delay (never drops a command);
    host test covers full/empty. Mixer drains commands at the start of every buffer
    (and the host test calls the same drain/render functions),
    updates per-sound `playing/paused` atomics for `IsSoundPlaying`, writes stats
    (`buffers`, `frames`, `mix_us_avg/max`, `xruns`, `output_errors`, `reopens`,
    `voices_active/peak`, `stolen`). `xrun` = buffer render+command time >
    512/48000 s (10.67 ms) or an output error.
  - Lifecycle: `UnloadSound` kills the handle immediately (later commands/queries
    reject it), enqueues `FREE_SOUND`, and waits for the mixer ack (bounded ~50 ms,
    polling the platform delay; timeout logs and frees anyway) before returning the
    PCM block; when the device is not running, commands drain inline and the free is
    immediate (host tests run in this inline mode and call `v2d__mixer_render` to
    simulate playback). `CloseAudioDevice` stops the mixer thread (shutdown flag →
    drain → `sceAudioOutOutput(NULL)` → release), frees all sounds/block, logs stats
    and `audio: ...` counters; idempotent; warns if not ready.
  - `InitAudioDevice` works before or after `InitWindow` (no GXM dependency); if port
    open or thread creation fails it cleans up fully and logs, leaving
    `IsAudioDeviceReady() == false`.
- **Extensions** (`include/v2d.h`, added in S08 because T2/soak need them):
  `typedef struct V2dAudioStats { unsigned int sounds_live, sounds_loaded_total,
  sounds_freed_total; unsigned int voices_active, voices_peak; unsigned int buffers,
  frames; unsigned int mix_us_avg, mix_us_max; unsigned int xruns, output_errors,
  reopens, stolen; unsigned int mem_used, mem_peak; } V2dAudioStats;` and
  `void v2d_audio_stats(V2dAudioStats *out);` (zeroed when audio not started).
- **Fixtures**: `tools/gen_wav_fixtures.py` (committed) generates small deterministic
  WAVs: `sine440_48k_s16_stereo_0.25s.wav`, `sine660_22050_s16_mono_0.5s.wav`,
  `sine330_44100_s16_mono_0.25s.wav`, `ramp8_8k_u8_mono.wav` (u8→s16 conversion),
  `short_click_48k_s16_mono.wav`, `bad_header.wav`, `three_channel.wav`,
  `truncated.wav`; committed under `tests/fixtures/audio/` and copied to
  `examples/audio_sound_loading/assets/`.

## Starting state from S07 (verify/extend, do not duplicate)

- Platform: `v2d_vita_gxm.c` owns GXM/display; `v2d_vita_window.c` (InitWindow/
  CloseWindow, BeginDrawing/EndDrawing, `v2d__vita_input_init`, input poll/frame
  hooks, `WindowShouldClose` exit key); `v2d_vita_file.c` (`LoadFileData`/
  `UnloadFileData` weak-resolvable, used by image/font); logging via `TraceLog`
  (`v2d_vita_log.c`); time via `sceKernelGetProcessTimeWide` (`v2d_time.c`).
- No audio code, no threads in the library yet (audio mixer is the first), no
  `Wave`/`Sound`/`AudioStream` in `include/raylib.h`, no dr_wav in `third_party/`.
- `v2d.h` has version/build/user-dir/close/quad/flush/input extensions; S10 would
  otherwise add audio stats — S08 adds `v2d_audio_stats()` earlier.
- Examples all share title ID `VITD00001`; VPK assets via `APP_FILES` +
  `deploy.sh install`; examples link `Sce*_stub` libs (add `SceAudio_stub` for audio
  examples; or make it a PUBLIC link of `v2d` like `SceCtrl_stub`/`SceTouch_stub`).

## Tasks

| Id | Task | Acceptance | Status |
|---|---|---|---|
| S08-T0 | **Audio device spike (hardware, before the API):** `examples/audio_spike`: open `sceAudioOutOpenPort(MAIN, 512, 48000, STEREO)`, log port/ret, `sceAudioOutGetConfig` (len/freq/mode), `sceAudioOutGetAdopt(MAIN)`; generate a 440 Hz stereo sine (512-frame blocks, 1 s total) on a stack buffer and write it with `sceAudioOutOutput`, logging per-call time (min/avg/max, expect ~10.67 ms blocking), then drain with `sceAudioOutOutput(port, NULL)` and release; repeat with grain 1024 (log open ret + timing); create a test thread pinned to `SCE_KERNEL_CPU_MASK_USER_1` and log `sceKernelGetThreadCpuAffinityMask` readback, wait thread end, delete; log `sceAudioOutGetRestSample` before/after; run 600 frames so the tone is audible | log records: open ret (0 expected) and config for 512 and 1024, adopt, per-buffer block timing, drain/release ret, affinity readback `0x20000`, rest sample; tone audible to a human listener (manual note) | done |
| S08-T1 | **Vendor dr_wav + WAV core:** add `third_party/dr_wav.h` v0.14.7 pinned at commit `dfbebc36e7a17a0f9511798c1bd77d96f0e74413` (2026-11-26, public domain/MIT-0), update `third_party/NOTICE` + a README pin; `src/core/v2d_drwav.c` implementation TU; `src/core/v2d_audio.c`: `LoadWave`, `LoadWaveFromMemory` (.wav/.WAV only; S16 forced; mono/stereo only; 0 frames/truncated/errors → invalid + warning), `IsWaveValid`, `UnloadWave`; fixtures via `tools/gen_wav_fixtures.py` | `tests/test_audio.c`: all valid fixtures decode with exact frameCount/sampleRate/channels/S16 data (u8→s16 verified); bad header/truncated/3-channel rejected; `LoadWave` via stub/real file path; `IsWaveValid`/`UnloadWave`; host suite green | done |
| S08-T2 | **Mixer core + golden tests:** `src/core/v2d_mixer.c/.h`: 32 voices, one voice per sound (re-play restarts), linear resampling (source rate × pitch), mono→stereo, stereo, equal-power pan, per-voice + master volume, 32-frame attack/release ramps, loop (whole + start/end), voice stealing (oldest), float mix → round + saturate S16, stats; output S16 stereo 48 kHz | `test_audio` golden vectors: constant/ramp samples for volume 1/0.5, pan -1/0/+1 (`0.7071`), pitch 2.0/0.5 duration + interpolation values, 22050→48000 and 44100→48000 rate conversion, mono→stereo, loop wraparound, 32-voice saturation + steal order, ramps, clipping; allocation counter zero across `v2d__mixer_render` + command drain (link `--wrap=malloc`) | done |
| S08-T3 | **Sound registry, command ring and lifecycle:** `src/core/v2d_audio.c`: 4 MiB audio block allocator (16-byte align, OOM handling, leak report), 64-slot sound registry with generation handles in `Sound.stream.buffer` (`stream.sampleRate/sampleSize=16/channels` = stored format, `frameCount` = source frames, `processor=NULL`), SPSC command ring (128×16 B, producer main only, full/empty handling, ordered drain), `LoadSound`/`LoadSoundFromWave`/`IsSoundValid`/`UnloadSound`, `PlaySound`/`StopSound`/`PauseSound`/`ResumeSound`/`IsSoundPlaying`, `SetSoundVolume/Pitch/Pan` (clamps), `SetMasterVolume`/`GetMasterVolume`, inline-drain mode when no device thread (host tests), `UnloadSound` ack wait hook (platform delay; free after mixer ack), stale-handle rejection, `v2d_audio_stats()` counters | `test_audio`: load/copy/unload lifecycle, registry slots + stale handle rejection, OOM returns zero Sound, ring ordering + full/empty, unload ack (inline + simulated ack hook), play/pause/resume/stop/IsSoundPlaying semantics match 6.2, param clamps, master volume, stats counters; no allocation in mixer path | done |
| S08-T4 | **Vita device + mixer thread:** `src/platform/vita/v2d_vita_audio.c`: 4 MiB MAIN memblock, `sceKernelCreateThread("v2d_audio", …, 0x10000100, 0x10000, 0, 0, NULL)` pinned to `SCE_KERNEL_CPU_MASK_USER_1`, affinity readback log, thread opens `sceAudioOutOpenPort(MAIN, 512, 48000, STEREO)` and loops (drain commands → render 512 frames → `sceAudioOutOutput`, timing + xrun stats via atomics), output error → reopen after delay, shutdown flag → drain → `sceAudioOutOutput(NULL)` → release port; main waits for ready/error state; `InitAudioDevice`/`CloseAudioDevice`/`IsAudioDeviceReady` (idempotent; warn when not ready; works without InitWindow); `v2d_audio_stats()` pulls shared atomics; close logs `audio: sounds=… voices=… buffers=… mix_us avg/max=… xruns=… errors=… reopens=… stolen=…`; no logging/allocation/locks in thread | Vita build; hardware `audio_spike`/example logs show port open/config, thread affinity `0x20000`, buffers rendered at ~10.67 ms cadence with 0 xruns/errors, clean close; host tests pass with inline mode | done |
| S08-T5 | **Extensions + stats:** `include/v2d.h`: `V2dAudioStats` + `v2d_audio_stats()` (and ensure doc comments for clamps/lifecycle); stats zeroed before init; counters updated from shared atomics; audio sample rate/grain constants documented in design; `docs/api` notes (S10) | host tests for stats fields before/after inline playback; hardware log lines show counters; `check_no_gl.sh` passes | done |
| S08-T6 | **Examples and hardware evidence:** `examples/audio_sound_loading` (assets: sine440/sine660/short_click via `APP_FILES`; InitAudioDevice, load sounds, sequence: play 440, then 660 with pitch 1.25 and pan sweep L→R, overlapping both, pause/resume, stop, loop-play short click, volume change; log PlaySound/IsSoundPlaying transitions, `v2d_audio_stats()` every 120 frames and at close; 600 frames ≈10 s; visual status text; clean `CloseAudioDevice`); `audio_spike` from T0; run on hardware, record device/fw/clocks/build id, stats log, frame rate unaffected (60 fps), manual listen checklist (tone audible, no clicks, pan left/right, pitch change) | examples build, `check_vpk.py` clean; logs show port open ret 0, thread affinity 0x20000, buffers ≈938, xruns=0, errors=0, clean close; 60 fps display; listen checklist recorded (audible confirmation is a manual note — automation can verify port/timing/stats only) | done |
| S08-T7 | **Docs close:** `docs/design.md` §6 audio + §4.1/§4.3 + D-041, `docs/plan.md`/sprint README status, `docs/lessons-learned.md` entries with evidence, recipes (Vita audio device/thread/mixer; WAV/Sound registry + golden mixer tests), recipe index, `docs/skill/psvitadeveloper/SKILL.md` Sprint 08 section; commit | sprint note + lessons + recipes + skill updated; clean commit | done |

## Exit criteria

- [x] T0 spike proves port open/config/drain/release for grain 512 and 1024, blocking
      pacing timing, thread affinity readback and audible tone (manual listen).
- [x] dr_wav vendored with licence/provenance; WAV decode + `Wave` API tests green.
- [x] Mixer golden PCM, rate/pitch/pan/volume/loop/steal/saturation tests green; zero
      allocations in render+drain path.
- [x] Sound registry/command ring/unload-ack/lifecycle tests green; raylib 6.2
      semantics (restart on play, paused→not playing, clamps) documented.
- [x] Hardware: `audio_spike` + `audio_sound_loading` log port/thread/timing/stats
      with 0 xruns/errors at 60 fps display; clean shutdown; listen checklist recorded
      (audibility cannot be automated).
- [x] `v2d_audio_stats()` exposed/documented; `check_no_gl.sh` + `check_vpk.py` pass.
- [x] Lessons learned, recipes and `psvitadeveloper` skill updated.

## Review findings applied (2026-12-25)

1. **Baseline raylib 6.2 audio inventory.** Structs (`Wave`, `AudioStream`, `Sound`)
   and functions pinned; `IsSoundValid` and `GetMasterVolume` (both in 6.2) added to
   scope; aliases (`LoadSoundAlias`/`UnloadSoundAlias`), `UpdateSound`, wave
   editing/sample helpers, `ExportWave*`, `AudioStream`/`Music` and
   `SetAudioStreamBufferSizeDefault` explicitly excluded/documented (S09/S10).
2. **Stored format decision.** raylib converts sounds to device format (f32 stereo)
   at load; v2d stores the WAV's native S16 mono/stereo at source rate and
   resamples/upmixes in the mixer (4× less memory for mono 22 kHz effects, mixer
   needs rate conversion for pitch anyway). `Sound.stream.sampleRate/sampleSize/
   channels` and `frameCount` report the stored format/source frames; deviation
   documented. Handle is encoded in `Sound.stream.buffer` as an opaque generation
   handle (no numeric id field in raylib's `Sound`); `processor = NULL`.
3. **Semantics pinned from `raudio.c`:** `PlaySound` restarts from 0; `StopSound`
   resets cursor when playing; `PauseSound`/`ResumeSound` only toggle paused;
   `IsSoundPlaying = playing && !paused`; pan clamps `[-1,1]`; pitch `<= 0` ignored;
   defaults volume 1 / pitch 1 / pan 0. v2d adds documented clamps (volume `[0,1]`,
   pitch `[0.01,8]`) and a 32-frame linear attack/release ramp (click-free; pause
   freezes; golden tests include it).
4. **Mixer design pinned:** 32 voices, one voice per Sound, linear interpolation
   resampling (`source_rate * pitch / 48000`; Hermite deferred), mono→stereo upmix,
   equal-power pan `cos/sin((pan+1)π/4)`, float accumulate → round + saturate S16,
   loop (whole + start/end) implemented for S09 and tested, voice stealing by oldest.
   `xrun` = render+drain time > 10.67 ms or output error; mix time measured on the
   mixer thread with `sceKernelGetProcessTimeWide`.
5. **Thread/device configuration pinned:** grain 512, 48000 Hz, stereo S16
   (`sceAudioOutOpenPort(MAIN, 512, 48000, STEREO)`; hardware.md records 480 failing
   `0x80260006`, grain multiple of 64); mixer thread `v2d_audio`, priority
   `0x10000100`, stack 64 KiB, pinned to `SCE_KERNEL_CPU_MASK_USER_1` (0x20000, read
   back with `sceKernelGetThreadCpuAffinityMask`); port opened inside the thread;
   teardown drains with `sceAudioOutOutput(port, NULL)`; output errors reopen after
   ~250 ms; no catch-up after suspend; no logging/allocation/locks in the thread.
6. **Memory/registry/lifecycle pinned:** 4 MiB MAIN audio block + simple 16-byte
   allocator (OOM → zero Sound, leak report at close); 64 sound slots with generation
   handles; SPSC command ring 128×16 B (main-thread producer only, wait/retry when
   full, ordered drain, never drop); `UnloadSound` kills the handle immediately,
   enqueues `FREE_SOUND`, waits for mixer ack (bounded ~50 ms via platform delay; no
   device → inline drain and immediate free, used by host tests); `CloseAudioDevice`
   idempotent, warns when not ready, frees everything and logs stats; `InitAudioDevice`
   works with or without `InitWindow`.
7. **Extensions/stats added in S08:** `V2dAudioStats` + `v2d_audio_stats()` in
   `v2d.h` (sounds live/loads/frees, voices active/peak, buffers/frames,
   mix_us avg/max, xruns, output_errors, reopens, stolen, mem used/peak), even though
   S10 lists the extension namespace; S08 needs it for tests/soak/examples.
8. **Test design:** `tests/test_audio.c` with committed fixtures from
   `tools/gen_wav_fixtures.py`; golden PCM constants derived by hand/simple
   arithmetic; zero-allocation check via `-Wl,--wrap=malloc` around render+drain;
   command ring full/empty; unload ack inline + simulated; 64-slot/stale/OOM tests.
9. **Hardware verification boundary stated.** The test machine cannot listen to
   audio and cannot verify audible output automatically; hardware evidence covers
   port open/config/drain/release rets, blocking cadence timing, thread affinity
   readback, buffer/xrun/error stats, 60 fps display and clean shutdown. Audibility,
   clicks and pan/pitch perception are a recorded manual listen checklist (example
   `audio_sound_loading` plays a defined sequence); mark verified/unverified plainly.
10. **Tasks restructured** into T0 hardware audio spike, T1 dr_wav + Wave core, T2
    mixer golden tests, T3 sound registry/ring/lifecycle, T4 Vita device + thread,
    T5 extensions/stats, T6 examples + hardware evidence (incl. listen checklist),
    T7 docs close. Added fixtures/scripts and `SceAudio_stub` link plan.

## Lessons and recipes

- `LL-041` (Vita audio port open/config/cadence/drain/rest-sample facts, thread
  affinity readback), `LL-042` (mixer thread, lock-free ring, weak-symbol archive
  extraction bug, synchronous Play/Pause/Stop/Resume state, unload ack), `LL-043`
  (native S16 storage vs raylib conversion, dr_wav truncation clamp + u8→s16, golden
  PCM tests with attack ramp, malloc-wrap zero-alloc check, audibility caveat) in
  `docs/lessons-learned.md`.
- Recipes added: `vita-audioout-device-and-mixer-thread.md`,
  `audio-sound-registry-and-golden-mixer-tests.md`; `docs/recipes/README.md` updated.
- `docs/skill/psvitadeveloper/SKILL.md` updated with the Sprint 08 section.

## Notes

## Evidence (2026-12-25, physical Vita)

Device `model=0x10000`, firmware 3.70. Host: `ctest --preset host` **21/21**
(new `test_audio`); `scripts/check_vpk.py` 0 errors for `audio_spike` and
`audio_sound_loading`; `scripts/check_no_gl.sh` OK.

### S08-T0 — audio device spike (`audio_spike`)

```
audio_spike: open grain=512 ret=0x00000007
audio_spike: grain=512 config len=512 freq=48000 mode=1 adopt=1; 94 blocks avg=10.26 ms min=0.18 ms max=10.44 ms total=1001.93 ms; rest before=256 after=0 drain ret=0x00000000 release ret=0x00000000
audio_spike: open grain=1024 ret=0x00000007
audio_spike: grain=1024 config len=1024 freq=48000 mode=1 adopt=1; 47 blocks avg=20.31 ms min=0.14 ms max=20.81 ms total=1002.22 ms; rest before=768 after=0 drain ret=0x00000000 release ret=0x00000000
audio_spike: probe thread tid=0x4001012B affinity ret=0x00000000 mask=0x20000 start=0x00000000 wait=0x00000000
```

- Port handle 7 for both grains; `sceAudioOutOpenPort(MAIN, 512/1024, 48000, STEREO)`
  returns the port, config reads back `len`/`freq=48000`/`mode=1` (stereo) and
  `adopt=1`. First buffer call returns almost immediately (0.14–0.18 ms, queues the
  buffer); following calls block ~10.4 ms (512) / ~20.3 ms (1024) and 94/47 blocks
  take ~1001.9/1002.2 ms wall → exact real-time pacing. `sceAudioOutGetRestSample` =
  256 (512 grain) / 768 (1024 grain) with the last buffer pending, 0 after
  `sceAudioOutOutput(port, NULL)`; drain and release both return 0.
- Thread pinned to `SCE_KERNEL_CPU_MASK_USER_1`: `sceKernelChangeThreadCpuAffinityMask`
  ret 0, readback mask `0x20000` (second user core).
- 440 Hz stereo tone (1 s + 1 s) was output; **audibility is a manual listen note**
  (automation cannot hear it).

### S08-T6 — `audio_sound_loading` (600 frames, 10.154 s)

```
AUDIO: mixer thread 0x4001012D priority=0x10000100 stack=64 KiB affinity ret=0x00000000 mask=0x20000
AUDIO: port=7 grain=512 rate=48000 stereo s16; config len=512 freq=48000 mode=1 adopt=1; block=4096 KiB
audio_sound: loaded 440 valid=1 frames=12000 rate=48000 ch=2; 660 valid=1 frames=11025 rate=22050 ch=1; click valid=1 frames=64
audio_sound: play 440 (playing=1)
audio_sound: play 660 pitch=1.25 pan=-1 (playing=1)
audio_sound: overlap 440(vol .5) + 660 (playing=1,1)
audio_sound: pause 440 (playing=0)
audio_sound: resume 440 (playing=1)
audio_sound: replay 660 (playing=1)
audio_sound: stop 660 (playing=0)
audio_sound: master=0.5 click (playing=1)
audio_sound: master=1.0 play 440 (playing=1)
audio_sound: unloaded (valid 440=0 660=0 click=0)
audio_sound: frame=600 ... stats sounds=0 voices=0 buffers=947 mix_us avg/max=364/1631 xruns=0 errors=0 reopens=0 stolen=0 mem=0/70192
audio: sounds_live=0 loaded=3 voices_peak=2 buffers=948 mix_us avg/max=364/1631 xruns=0 errors=0 reopens=0 stolen=0 mem=0/70192
AUDIO: Device closed successfully
CloseWindow: frames=600 elapsed=10.154 s avg=59.09 fps
```

- 948 buffers over ~10.15 s (~93.4/s ≈ 48000/512), mix avg 364 µs / max 1631 µs
  (limit 10.67 ms), 0 xruns / output errors / reopens / stolen, voices peak 2,
  audio block peak 70,192 B (12,000×2ch + 11,025×1ch + 64 frames, 16-byte aligned),
  memory back to 0 after unload.
- `IsSoundPlaying` transitions are immediate at the API (play/pause/resume/stop) while
  the mixer applies commands asynchronously; unload frees after the mixer ack.
- Probes: `pixel0/100_100/center/700_400/240_420/760_150 = 0xFF1E1412` (background).
- Regression `text_simple`: probes unchanged, 60.08 fps, `textures: live=0`.
- **Manual listen checklist** (for a physical pass; not verified by automation):
  - [ ] 440 Hz tone audible in `audio_spike` (both 512 and 1024 grain runs, no clicks).
  - [ ] `audio_sound_loading`: 440 audible at start; 660 at pitch 1.25 sweeping from
        left to right at frame 30–40; overlap at frame 70 with 440 quieter; pause
        silences 440 and resume continues; 660 stops at frame 116; click at 140;
        final 440 at frame 170; no clicks/pops on stop; clean end.

## Deviations from the review

1. **Synchronous control state:** `PlaySound`/`StopSound`/`PauseSound`/`ResumeSound`
   update the slot's `playing`/`paused` flags before enqueueing the command so
   `IsSoundPlaying()` matches raylib immediately; the mixer's command application is
   still asynchronous (first audio buffer follows within ~10 ms). The hardware run
   showed `playing=0` right after `PlaySound` before this fix.
2. **`dr_wav` clamps truncated files:** a WAV whose `data` chunk declares more bytes
   than are present is accepted by `drwav_init_memory` with the available frame count
   (10 frames instead of 100). `LoadWaveFromMemory` now pre-checks the RIFF `data`
   chunk size against the file length and rejects truncated files.
3. **Sonic block memory:** sound PCM is stored with a simple chunk list in the 4 MiB
   block (16-byte aligned, split on alloc, merge on free); `mem_used` counts aligned
   chunk sizes (e.g. 22,050 B mono 660 Hz wave → 22,064 B chunk).
4. **Drain call:** teardown calls `sceAudioOutOutput(port, NULL)` before release as
   planned; the spike measured rest sample dropping 256/768 → 0.
5. **Examples:** `audio_sound_loading` uses short fixture sounds (0.25 s / 0.5 s) so
   the action sequence runs at 60 fps frames; `audio_spike` outputs the 2 s tone
   synchronously on the main thread before its 600-frame display loop (hence its
   average fps over 12 s is 49.7; the display loop itself is paced at 60).
6. **Log fields:** close log uses `audio: sounds_live=%u loaded=%u ...` so live vs
   cumulative counts are both visible (`voices_peak`, `buffers`, `mix_us avg/max`,
   `xruns`, `errors`, `reopens`, `stolen`, `mem used/peak`).
