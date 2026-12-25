# Recipe: Sound registry, lock-free commands and golden mixer tests

**When** exposing raylib-style `Sound` playback on a threaded mixer and testing it
deterministically on the host.

**Steps**

1. Keep the portable core free of platform headers: block allocator (16-byte aligned
   chunk list in the 4 MiB block, split/merge), 64-slot sound registry, SPSC command
   ring (128×16 B: op/slot_gen/arg; producer main only, ordered drain, full retries,
   never drops), mixer state (32 voices).
2. Encode the generation handle in `Sound.stream.buffer` as
   `(rAudioBuffer*)(uintptr_t)((gen<<16)|(slot+1))`; `Sound.stream` mirrors the stored
   format (`sampleRate`, `sampleSize=16`, `channels`) and `frameCount` = source
   frames. Stale/freed handles are rejected by `sound_from_handle`.
3. Store WAV PCM native S16 mono/stereo at source rate (WAV via dr_wav v0.14.7;
   `LoadWaveFromMemory` pre-checks the RIFF `data` size to reject truncation, converts
   with `drwav_read_pcm_frames_s16`, rejects >2 channels). Mixer: linear resampling
   with step `rate*pitch/48000`, mono→stereo, equal-power pan `cos/sin((pan+1)π/4)`,
   32-frame attack/release ramps, loop whole/range, oldest-voice steal, float mix →
   round + saturate S16.
4. Run commands inline when no device thread is attached (`!threaded`): public calls
   enqueue + drain; host tests call `process_commands` + `render` directly. With a
   device thread, Play/Stop/Pause/Resume also update the slot's volatile flags
   synchronously so `IsSoundPlaying` matches raylib immediately; `UnloadSound` kills
   the handle, enqueues `FREE_SOUND` and waits for the mixer ack before freeing.
5. Golden tests: build `Wave` views over stack arrays (constant 1000, ramps, stereo
   pairs, 4-frame loop, clipping pairs) and compare rendered frames after the 32-frame
   attack (frame 31 = full gain, frame 0 = 1/32). Hand-check values: pan 0 → 0.7071,
   pan ±1 → 1/0, pitch 2 halves duration, 22050→48000 step 0.459375 → 18375 at frame
   40, clipping ±40000 → ±32767/-32768. Use `-Wl,--wrap=malloc/calloc/realloc/free`
   around `process_commands + render` to assert zero allocator calls.
6. Ring tests use raw push/pop helpers: fill all 128 entries, 129th returns full, pop
   in order, empty pop returns 0.

**Verify** — `ctest --preset host --run-test test_audio` (all 21 pass); hardware
`audio_sound_loading` stats: 948 buffers, mix 364/1631 µs, 0 xruns/errors, mem
0/70192, `sounds_live=0 loaded=3`.

**Pitfalls** — dr_wav clamps truncated `data` chunks silently (check the header
yourself); u8→s16 is `(v-128)*256`; keep `playing` flag updates synchronous at the
API or `IsSoundPlaying` reads false right after `PlaySound` (async mixer); release
fades keep voices active for 32 frames, so stop them and render before mixing new
golden tests; the 4 MiB block counts aligned chunk sizes.
