# Audio and input on PS Vita

## Audio (`sceAudioOut`)

- Port: `sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_MAIN, 512, 48000,
  SCE_AUDIO_OUT_MODE_STEREO)` returns port 7 on test units; grain must be a multiple of 64
  (480 fails `0x80260006`); config reads len/freq 48000/mode 1; `GetAdopt(MAIN)` = 1.
  MAIN accepts **48000 Hz only** — 44100 fails `0x80260008` (INVALID_SAMPLE_FREQ, SDK
  header: "for main audio output, freq must be 48000 Hz"). `[measured: fw 3.70]`
- Pacing: the first `sceAudioOutOutput` returns immediately (~0.15 ms); later calls block
  ~10.4 ms per 512-frame buffer (48 kHz) / ~20.3 ms per 1024. Drain with
  `sceAudioOutOutput(port, NULL)` before `ReleasePort`; rest sample drops to 0.
- **Double-buffer every output grain (LL-072):** `sceAudioOutOutput` returns while the
  submitted buffer is still being played (it blocks only until the *previous* grain is
  done). Rendering the next grain into the same buffer overwrites ~90% of a playing
  grain, producing continuous high-frequency noise/crackle while xruns, underruns,
  clipped and cadence counters all read clean. Alternate two 64-byte-aligned static
  buffers (`render(buf[i]); sceAudioOutOutput(port, buf[i]); i ^= 1`). Same pattern as
  SDL's Vita backend and VitaKotor2's `AUDIO_DOUBLE_BUFFER`. `[measured: v2d S13]`
- Software mixer: 32 voices, 48 kHz stereo S16; linear resampling `rate*pitch/48000`,
  mono→stereo, equal-power pan, 32-frame attack/release ramps, float accumulate →
  round+saturate S16; loop (whole/range) and oldest-voice steal. Keep the mixer thread
  free of allocation, locks and logging; diagnostics through atomics; queue commands
  through an SPSC ring (`cmd_ring`, 16-byte entries; producer main only; full waits).
  Linear 44.1→48 kHz resampling measured 47.7 dB SNR vs polyphase on chiptune music
  (sounds ~43 dB) and was audible as roughness: for fidelity resample 44.1 kHz assets
  offline to 48 kHz with soxr (then step = 1.0, bit-exact) or implement a better
  resampler. `[measured: host vs scipy resample_poly; fw 3.70 listening]`
- Load-all patterns & limits: games often load every music track at init and many
  aliases per sound. Keep the music stream cap ≥ the game's track count (Galaga 6 →
  cap 8) and make `LoadSoundAlias` share the source PCM (own slot/voice, refcounted
  PCM group) rather than copying (17 sounds × 5 = 85 slots; copies would need ~3× the
  audio block). Watch both registry sizes and the audio-block chunk table (N
  allocations need N+1 chunks). `[measured: v2d S12]`
- Re-triggering a still-playing sound by resetting the voice at frame 0 cuts the
  waveform and clicks at the retrigger rate (common in shooters: dual ship spawns two
  sounds per shot; few aliases wrap faster than the clip). Use a short release-tail
  voice for the old waveform, clear tails on unload, and test that a constant tone
  restarted at steady state keeps its amplitude. `[measured: v2d S12]`
- Screenshot/readback stalls: `TakeScreenshot` blocks the calling thread ~1.6 s
  (display queue finish + VMD sync); a push stream fed from the main loop starves for
  the whole stall (`stream_underruns` climbs, frame log shows low fps). Keep capture
  behind debug switches and don't read capture-run underruns as playback faults.
  `[measured: fw 3.70]`
- Objective mix diagnostics: expose `clipped` (saturated samples) in audio stats and
  log `clipped/xruns/music_underruns/decode_errors/mix_us/mem` periodically; a 45 s
  autoplay soak with up to 9 voices showed clip=0, 0 drops. Audibility itself stays a
  manual listen item. `[measured: fw 3.70]`
- **Audio crackle with clean counters = scheduling.** Measure the gap between
  successive blocking `sceAudioOutOutput` submissions (nominal 512/48000 = 10.67 ms);
  count >12 ms gaps and log max. Main thread priority is `0xA0` with affinity
  `0x70000` (all cores); threads created at `0x10000100` read back `0xA0`, so main
  work (asset decode, frame work, a 1.6 s screenshot) can preempt mixer/decode on
  USER_1/USER_2: 34 late gaps, max 128 ms in 30 s → audible pops. Pin main to USER_0
  in init (`sceKernelChangeThreadCpuAffinityMask(tid, SCE_KERNEL_CPU_MASK_USER_0)`,
  returns the old mask); main=USER_0, mixer=USER_1, decode=USER_2 gives `late=0`,
  max gap ≈10.75 ms even across a blocking screenshot. `xrun` only measures render
  time, not scheduling delay. `[measured: fw 3.70]`
- Threads: pass the CPU affinity mask as `sceKernelCreateThread`'s 6th argument (a
  dormant-thread `sceKernelChangeThreadCpuAffinityMask` is discarded at start — see
  hardware notes); mixer on USER_1 (0x20000), decode on USER_2 (0x40000); priority
  0x10000100, 64 KiB stack; log mask readback after start.
- **AudioStream push API (raylib):** user supplies PCM chunks when
  `IsAudioStreamProcessed(stream)` is true (`free >= chunk` where chunk is
  `SetAudioStreamBufferSizeDefault`, default 1024 frames; ring
  `next_pow2(max(4*chunk, 4096))` frames from the audio block). `UpdateAudioStream`
  appends `min(frames, free)`; `StopAudioStream` kills the voice and resets positions so
  restart plays from frame 0; a starved playing stream outputs silence and counts
  underruns. Match generator rate to 48 kHz so the mixer step is 1.0. `[measured: v2d S13]`
- Streaming music: decoders memory-only (WAV/OGG/MP3/QOA; copy file once, 32 MiB cap);
  64 KiB ring per stream (max 4), 64-bit monotonic write/read positions, lock-free
  `epoch`/`epoch_ack` seek handshake; decode thread fills 4096-frame chunks and loops via
  `decoder.seek(0)`; mixer wraps `frames_played % frameCount`; underrun silence only after
  `primed`; `Music.looping` is a public field (raylib 6.2 has no `SetMusicLooping`).
  `GetMusicTimePlayed` = `frames_played/sampleRate`; seek stores `frames_played`
  synchronously. Unload waits for mixer+decode acks; close joins decode first.
- Decoder determinism: build `dr_mp3` with `DR_MP3_NO_SIMD` (SSE vs NEON round 1 LSB
  differently); QOA seek is frame-granular (5120 samples). 300 s soak: 0 xruns/underruns/
  decode errors, flat memory, ~59.9 avg fps.

## Input

- **Analog stick quirk (fw 3.70)**: `sceCtrlPeekBufferPositiveExt2` returned centered
  axes (`lx=ly=rx=ry=128`) on the internal pad even with `ANALOG_WIDE` active
  (`sceCtrlGetSamplingMode` readback 2); buttons/D-pad were fine.
  `PeekBufferPositive2`/`PeekBufferPositive` returned real values (`127,133` at rest).
  Read port-0 axes from `PeekBufferPositive2` (fallback `PeekBufferPositive`) and keep
  Ext2 for button mapping. `sceCtrlSetSamplingMode` returns the previous mode, not 0;
  verify with `GetSamplingMode` and fall back to `SCE_CTRL_MODE_ANALOG` if needed.
  Stick deflection can't be injected remotely — log raw + normalized axes and have the
  tester move it. `[measured: fw 3.70]`
- Snapshot model: poll once per frame in `BeginDrawing` (`PollInputEvents` re-polls against
  the same previous state so edges survive); all queries read the snapshot.
- Default exit key is `KEY_ESCAPE`, mapped to START on the pad; if a port's lifecycle or
  pause menu uses START, call `SetExitKey(KEY_NULL)` after init. `[measured: fw 3.70]`
- Pad: `sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG_WIDE)`; poll ports 0..3 with
  `sceCtrlPeekBufferPositiveExt2` falling back to `Positive2`/`Positive`; gamepad 0 =
  internal pad, ports 1..3 = PS TV paired controllers.
- Physical mapping to raylib keys/gamepad: CROSS=`KEY_SPACE`/RIGHT_FACE_DOWN,
  CIRCLE=`KEY_BACKSPACE`/RIGHT_FACE_RIGHT, SQUARE=`KEY_Z`/RIGHT_FACE_LEFT,
  TRIANGLE=`KEY_X`/RIGHT_FACE_UP, D-pad=arrows/LEFT_FACE_*, L/R=`KEY_Q`/`KEY_E`/TRIGGER_1,
  SELECT/START=`KEY_TAB`/`KEY_ESCAPE`/MIDDLE_LEFT/RIGHT; PS TV L2/R2/L3/R3 map to shift/
  control/TRIGGER_2/THUMB. PS button is system-intercepted.
- Sticks: normalize raw 0..255 around 128 (`raw<128 ? (raw-128)/128 : (raw-128)/127`),
  per-axis deadzone default 0.2 (zeroing, no rescale); Y down positive; triggers default -1.
- Touch: front panel sampled; rear opt-in; map active area from `sceTouchGetPanelInfo`
  to 960×544, cap 8 points, front first then rear (id + 16); inactive slots reset.
- No mouse/gestures on Vita; keep the 2D API surface free of them or stub explicitly.
