# Audio and input on PS Vita

## Audio (`sceAudioOut`)

- Port: `sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_MAIN, 512, 48000,
  SCE_AUDIO_OUT_MODE_STEREO)` returns port 7 on test units; grain must be a multiple of 64
  (480 fails `0x80260006`); config reads len/freq 48000/mode 1; `GetAdopt(MAIN)` = 1.
- Pacing: the first `sceAudioOutOutput` returns immediately (~0.15 ms); later calls block
  ~10.4 ms per 512-frame buffer (48 kHz) / ~20.3 ms per 1024. Drain with
  `sceAudioOutOutput(port, NULL)` before `ReleasePort`; rest sample drops to 0.
- Software mixer: 32 voices, 48 kHz stereo S16; linear resampling `rate*pitch/48000`,
  mono→stereo, equal-power pan, 32-frame attack/release ramps, float accumulate →
  round+saturate S16; loop (whole/range) and oldest-voice steal. Keep the mixer thread
  free of allocation, locks and logging; diagnostics through atomics; queue commands
  through an SPSC ring (`cmd_ring`, 16-byte entries; producer main only; full waits).
- Threads: pass the CPU affinity mask as `sceKernelCreateThread`'s 6th argument (a
  dormant-thread `sceKernelChangeThreadCpuAffinityMask` is discarded at start — see
  hardware notes); mixer on USER_1 (0x20000), decode on USER_2 (0x40000); priority
  0x10000100, 64 KiB stack; log mask readback after start.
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

- Snapshot model: poll once per frame in `BeginDrawing` (`PollInputEvents` re-polls against
  the same previous state so edges survive); all queries read the snapshot.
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
