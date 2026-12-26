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
- **Stream formats & callbacks (LL-080):** support 8-bit unsigned, 16-bit signed and
  32-bit float stream rings in native format; `UpdateAudioStream` copies native bytes.
  `SetAudioStreamCallback` runs on the mixer thread and fills the ring in the stream's
  own format/channels (chunks ≤512 frames, needed =
  `ceil(frames*rate*pitch/48000)`), before the mixer renders; `NULL` returns to push mode
  (`UpdateAudioStream` is ignored while a callback is set). Switching callbacks while
  playing keeps ring/voice position; enabling while stopped resets it. Callbacks must not
  allocate, lock, block or log. `[measured: host tests + fw 3.70 example]`
- **Processor chains (LL-079):** raylib stream/mixed processors receive float32 stereo
  interleaved frames (`frames*2` floats, ≤512-frame chunks), in attach order; source
  processors run after format/rate conversion and before volume/pan, mixed processors on
  the final mixed float buffer before S16 clamp. Publish chains from the main thread via
  the SPSC audio command ring with bounded ack (`ctrl_ack`) so detach guarantees no later
  invocation; keep fixed static caps (8/source, 8 mixed) so the mixer never allocates or
  locks; clear a source's chain when its slot is freed (slot reuse would inherit stale
  callbacks). Resolve source ids from tagged handles: sound=slot, music=128+slot,
  stream=136+slot. Keep the direct int16 mixer path bit-exact when no processors exist
  and all streams are S16. `[measured: host + fw 3.70]`
- **Underrun counting (LL-081):** count a stream/music underrun only when the current
  read index is missing (`idx >= write_pos`), not when only the interpolation lookahead
  `idx+1` is absent. A callback stream filled with exactly `frames` samples per render
  hits the lookahead boundary every buffer; counting it reports one spurious underrun per
  render on clean audio (`stream_underruns=289` measured on hardware before the fix).
  Hold the last available sample for interpolation when `idx+1` is missing.
  `[measured: fw 3.70]`
- **`UpdateSound` ordering (LL-082):** stop the sound's mixer voice with a synced command
  (immediate voice clear + bounded ack) before copying new S16 frames into the shared
  PCM group; aliases see the update, frame count/format are fixed and oversized
  `frameCount` is clamped. `SetAudioPoolSize` is a documented no-op off PSP (fixed audio
  block). `[measured: host + fw 3.70]`
- **Wave conversions/export (LL-083):** 8u/16s/32f waves, 1–2 channels; `WaveFormat`
  mirrors raylib's PSP reference (linear resample, `ceil` frame count, u8 `v*127+128`,
  s16 `v*32767` truncation so 16→16 is not bit-identical, f32 clamp); `LoadWaveSamples`
  normalizes `(u-128)/128`, `s/32768`, f32 raw; `ExportWave` writes WAV via `dr_wav`
  memory write (PCM 8/16, IEEE float 32 tag 3) or raw via `SaveFileData`;
  `ExportWaveAsCode` writes `WaveAsCode exporter v1.1` via `SaveFileText`.
  `[measured: host golden + fw 3.70 export roundtrip]`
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

- **Touch gestures and virtual mouse (S17, LL-089/LL-090):** PS Vita has no mouse or OS
  cursor; map the front touch panel for raylib compatibility: touch index 0/1/2 →
  left/right/middle buttons, touch 0 → mouse position (960×544), positional formula
  `(current + offset) * scale`, delta `(current - previous) * scale`, wheel 0, cursor
  APIs state-only. Port raylib's `rgestures.h` state machine exactly (normalized
  coordinates, thresholds, default flags `0x3FF`, equality `IsGestureDetected`), keep the
  last touch positions on the touch-up frame, and supply monotonic timestamps from the
  input poll so host tests can drive synthetic time. `[measured: v2d S17]`
- **Key repeat / char queue / names (LL-091):** on a pad-only device, deterministic
  key-repeat timers (0.5 s delay, 0.1 s interval from input timestamps), a separate char
  queue mapped from key presses (space, lowercase A–Z, digits; no repeats/controls), and
  a static lowercase `GetKeyName` table cover raylib keyboard helpers without an OS
  keyboard; full text entry needs custom UI or `sceIme`. Key/char queues rebuild per
  poll, so consume them before the next poll. `[measured: v2d S17]`
- **Clipboard and vibration (LL-092/LL-093):** VitaSDK has no public system clipboard and
  the internal pad has no actuator. Implement an in-process clipboard with explicit caps
  (text 64 KiB, image 16 MiB) and deep copies (`ImageCopy`); route paired-controller
  vibration through a weak platform hook to `sceCtrlSetActuator(port 1..3)` with polling
  expiry (no timer thread). `[measured: v2d S17]`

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

## Real-game audio and synthetic input testing (S20, space-invaders port)

- Replacing an SDL audio callback that plays square-wave tones: generate 48 kHz S16
  `Wave` buffers at boot and call `LoadSoundFromWave` (the mixer copies the PCM into
  the audio heap; mono is upmixed to the stereo `sceAudioOut` port). Keep the original
  `±amp*7000` sample scale and frequencies/durations per event (9 sounds in the port:
  fire 880 Hz/40 ms/0.10, step 90 Hz/30 ms/0.05, hit 70 Hz/260 ms/0.14, game over
  120 Hz/350 ms/0.12, kill 300+row*60 Hz/70 ms/0.12). Reuse one static scratch buffer;
  call `UnloadSound` for every handle before `CloseAudioDevice()`. Hardware: all 9
  loaded, `xruns=0 stream_underruns=0 clipped=0`, mix 517–541 µs avg / 905–1009 µs max
  in normal/autoplay runs. Audibility stays a manual listen check. `[measured: v2d S20]`
- VitaCompanion 1.11 supports synthetic input on fw 3.70 for automated manual-path
  verification: `press cross` / `release cross`, button names `select/start/up/right/
  down/left/l/triangle/circle/x/square`, sticks `press left-stick 0 128` (0..255,
  128 centre) + `release left-stick`, touches `press front-touch 0 x y` (1920×1088) +
  `release front-touch 0`, and `release all`. Use short commands (`nc -q 0`) and short
  chains; a long semicolon chain returns `Error: Too many chained commands.` and does
  not execute. `nc -q 2` keeps the connection open ~2 s, so a press can last seconds
  longer than intended. `[measured: v2d S20]`
- Verify game input without human hands: poll `IsKeyDown` edges (hold fire >1 s to prove
  one shot per press), move the left stick for ~0.8 s then take a manual screenshot and
  locate the player's bright-green pixel bounding box (port: center 464..495 native x;
  after 0.8 s left stick 203..234 = −130 logical px, matching 150 logical px/s).
  `[measured: fw 3.70]`

## Digital fire edges vs hold autofire (Galaga follow-up)

- Keep edge-triggered digital fire (CROSS/buttons) and level-triggered analog hold
  autofire (R1/R2 pressure) separate. A fresh press edge must fire immediately and must
  not be consumed when a cooldown rejects it (`isKeyPressedOnce` consumes before the
  check, so quick taps get silently dropped if the interval test wraps both paths).
  Only the analog hold branch checks `0.20 - 0.14*triggerPressure`.
- Enable fire when the entity becomes controllable (READY/allowPlaying) and clear stale
  consumed key edges (`resetKeyConsumed(Key::FIRE)`) at that transition so a button
  held since the title/START prompt fires on the first playable frame. `[measured:
  Galaga Vita, 60 fps ARCADE after fix]`

## PollInputEvents timing and synthetic press holds (jungle cave port)

- v2d polls once per frame in `BeginDrawing`, but `PollInputEvents()` before the game's
  input read is the supported zero-latency pattern: `v2d__input_update()` opens the
  frame's poll slot (`prev<-cur`, edges computed, `polled=1`) when no frame is open,
  `v2d__input_frame_begin()` then returns 0 so `BeginDrawing` skips its poll, and
  `EndDrawing` closes the frame. A poll inside an open frame is ignored by the guard.
  `[measured: fw 3.70, LL-133]`
- `v2d_set_input_deadzone(0)` disables v2d's default 0.2 stick zeroing so a game's own
  deadzone/rescale runs unchanged; `SetExitKey(KEY_NULL)` is required when START is a
  game button (v2d default exit key `KEY_ESCAPE` maps from START). Compile out
  `SetTargetFPS(0)` — v2d maps fps 0 to uncapped vblank. `[measured: fw 3.70]`
- VitaCompanion synthetic input: hold action buttons >=0.3-0.6 s (a 0.12 s
  `press square`/`release square` pair was missed once; 0.6 s broke two pots) and verify
  through logged game events; `press left-stick 255 128` moved and collected. A guarded
  title-screen `backPressed` -> `v2d_request_close()` produced `close requested` ->
  `DONE` -> `shutdown: complete`; the companion then reports the app not running.
  `[measured: fw 3.70, LL-133]`
- XM/MOD tracker music has no decoder in v2d (OGG/MP3/WAV/QOA only): render the module
  to OGG and embed it with `embed_blob.py`; memory: compressed copy (~1.05 MB) + 16 KiB
  decode scratch are newlib-heap malloc, 64 KiB ring + sound PCM are in the 4 MiB audio
  block. `[measured: fw 3.70]`
