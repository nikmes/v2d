# Raylib 2D game port gaps and a PlayOS-style shim (from the Galaga port)

Context: porting the local CppGalaga v3 PSP port (`/tmp/galaga-psp`, raylib + PlayOS
backend) to PS Vita on v2d (Sprint 12). The survey counted 69 distinct raylib calls,
61 already implemented. Every gap below was closed in the library or in a thin shim
so the game core stayed unchanged. See LL-060..LL-071.

## 1. Survey before writing code

- Extract every called raylib symbol from the sources and diff against
  `include/raylib.h`; list the missing names and group them (shader paths, audio
  aliases, input quirks, platform API).
- Read the platform bridge files first (`raylib_impl/Game.cpp`, `Renderer.cpp`,
  `AudioPlayer.cpp`, save store). The game core is usually free of platform calls.
- Check numeric limits against the game's load-all patterns before running:
  - sound slots: 17 sounds x (1 base + 4 aliases) = 85 vs v2d's old 64-slot cap;
  - music streams: game loads 6 at init vs v2d's old 4-stream cap;
  - decoded PCM vs the 4 MiB audio block (Galaga: 2.94 MiB sounds + 6 rings 0.375 MiB
    = 3.32 MiB fits; 4 independent PCM copies ~12 MiB would not).

## 2. DrawTexturePro on a font atlas (A8 vs raylib's RGBA)

- raylib's `Font.texture` is RGBA and code can draw glyphs with `DrawTexturePro`;
  v2d's font pages are A8 mask textures drawn only by `DrawText*`.
- Fix: core query `v2d__font_is_page_handle(id)` scans live font entries'
  `page_handles`; `sprite_begin` selects `V2D_PROG_MASK` for those handles (RGBA
  otherwise). Colour packing is shared (straight tint premultiplied once in
  `v2d_batch_add_quad_verts`), so no extra colour work was needed.
- Host test: after registering a font with the fake page provider, `DrawTexturePro`
  with `font.texture` records one `V2D_PROG_MASK` run; a fake RGBA texture stays
  `V2D_PROG_RGBA`.

## 3. Sound aliases without copying PCM

- `LoadSoundAlias`/`UnloadSoundAlias`: each alias is its own sound slot (own
  playing/paused/volume/pitch/pan, own mixer voice keyed by slot) sharing the source
  PCM. Keep a small `V2dAudioPcmGroup {used, pcm, refs}` table in the audio state;
  free PCM + group only when the last reference unloads. No dynamic allocation in the
  group table and no PCM copy.
- Raise `V2D_AUDIO_MAX_SOUNDS` 64→128 (handles `(gen<<16)|(slot+1)` still fit) and
  `V2D_AUDIO_MAX_CHUNKS` 128→256 so 128 distinct PCM allocations still fit the
  heap chunk table (N allocations need N+1 chunks).
- `UnloadSound` and `UnloadSoundAlias` share one internal unload path; aliases and
  source can be unloaded in either order.

## 4. Music stream cap

- The game loads 6 `Music` streams at init; v2d's 4-stream cap silently returns empty
  handles for streams 5 and 6. Raise `V2D_AUDIO_MAX_MUSIC` to 8 (8 x 64 KiB rings =
  512 KiB; worst case 3.44 MiB with Galaga's sounds < 4 MiB block) and update the
  registry-limit test to fill 8 then assert the 9th fails.

## 4b. Frame time must be the wall interval

- `GetFrameTime`/`GetFPS` must measure `EndDrawing`→`EndDrawing` wall time (raylib
  semantics). Measuring BeginDrawing→EndDrawing excludes post-draw game work; a port
  with a fixed-timestep accumulator then runs slow (Galaga was ~9% slow; v2d logged
  66 fps while wall was 60.2). After fixing v2d to update `s_frame_prev_us` in
  `EndDrawing`, the port logs `16.68 ms (60 fps)` and sim time tracks wall time.
- Profile the split: log `pre`/`draw`/`post` averages per window. On the port a
  per-frame `access()` + `saveDir()` mkdir for a capture request cost ~1.4 ms/frame
  (cache the path, poll every 15 frames → 0.08 ms). A blocking screenshot
  (`LoadImageFromScreen` + `ExportImage`) costs ~1.6 s on the test unit: never run it
  inside a perf/soak window.

## 5. PlayOS / platform shim on Vita

- Implement only the used subset in a local `<playos/playos.h>` + `playos_vita.c`:
  `playos_lifecycle_poll/wait` (poll `WindowShouldClose()`), saves path
  (`v2d_user_dir()` + `sceIoMkdir`), `playos_storage_atomic_write` (`.tmp` +
  `sceIoRemove(target)` + `sceIoRename` — `sceIoRename` does **not** overwrite an
  existing target; without the remove, updates silently fail with a 550-style error and
  stale saves remain), `PLAYOS_LOG_I` → `TraceLog`.
- `playos_storage_get_saves_path()` is called by `loadSaveData()` **before**
  `InitWindow`, so the shim must create `ux0:data` and the title dir itself with
  `sceIoMkdir` and the game's `fopen`/`mkdir`/`access`/`unlink` calls must work on
  `ux0:` paths (newlib handles them; verified on hardware).
- **Exit-key trap:** v2d's default exit key is `KEY_ESCAPE`, which the pad map assigns
  to Start — also the game's pause button. Call `SetExitKey(KEY_NULL)` right after
  `InitWindow`; quit only through the game's own QUIT menu item / `CloseWindow`.

## 6. Render ordering, RT orientation, frame cap and native resolution

- v2d requires `BeginTextureMode` inside `BeginDrawing`..`EndDrawing`; move the
  game's canvas pass inside the frame.
- **No V flip on v2d render targets**: v2d RT row 0 is the top row (unlike GL render
  targets). A raylib game that draws its RT with a negative source height
  (`{0,0,w,-h}`) comes out **upside down**; use `{0,0,w,h}`.
- **Check legacy stretch flags**: if the game already widens its world to 480 px
  (`SCREEN_WIDTH=480`, paths converting 224→480), any leftover `GALAGA_STRETCH=1`
  (Renderer X × 480/224 = 2.14) pushes half the frame off-screen ("needs two screens").
  Keep the stretch off for a 480-px world; verify by screenshot framing and HUD edges.
- Never pass `SetTargetFPS(0)` from a ported options menu (uncapped mode has the
  documented sustained-loop stall, LL-055); map a "120" option to `SetTargetFPS(60)`.
- Native 960x544 output: keep the 480x272 logical canvas, compute integer
  `scale = min(screenW/480, screenH/272)` (= 2), destination `960x544` at `(0,0)`,
  point-filter every texture, snap screen-shake offsets to whole physical pixels,
  and draw screen-space overlays in native 960x544 coordinates (font sizes and rects
  x2). Log `screen=... logical=... scale=... dst=... offset=...` at startup.
- Screenshots: `LoadImageFromScreen` + `ExportImage` after `EndDrawing` works and
  writes a 960x544 PNG; the blocking readback + PNG encode costs ~1.6 s on the test
  unit (about 100 frames), so do not auto-capture in a perf run.

## 6a. Audio crackle with clean counters: check output cadence and core placement

- If `xruns/underruns/clipped` are all zero but the port crackles, measure the gap
  between successive `sceAudioOutOutput` submissions: nominal 512 frames/48 kHz =
  10.67 ms; count gaps > 12 ms and track the max. Pre-fix Galaga showed 34 late
  submissions and a 128 ms gap in 30 s.
- Cause: main thread priority `0xA0` with affinity `0x70000` (all cores) equals the
  audio threads' effective priority (`0x10000100` reads back `0xA0`); main work (WAV
  decode at load, frames, a 1.6 s screenshot) preempted mixer/decode on USER_1/USER_2.
- Fix: pin the main thread to USER_0 in `InitWindow`
  (`sceKernelChangeThreadCpuAffinityMask(tid, SCE_KERNEL_CPU_MASK_USER_0)`; it returns
  the previous mask, not an error). Placement becomes main=USER_0, mixer=USER_1,
  decode=USER_2. Log priority/affinity readbacks and cadence at close; after the fix
  `late=0`, `max_gap_us≈10.75 ms` even with a mid-run screenshot.

## 6a2. Crackle from re-triggered sounds

- A common "crackling" source is re-triggering a sound that is still playing: a mixer
  that restarts the voice at frame 0 with an attack ramp cuts the old waveform and
  clicks at the retrigger rate. This happens easily in shooters (dual ship fires two
  bullets/sounds per shot; 4 aliases can wrap faster than the clip length; long diving
  sounds overlap). Make restarts click-free by moving the old voice to a free slot as
  a 32-frame release tail (`owner_playing=NULL`, `slot=-1`) and starting the new voice
  in the original slot; clear tails when a sound unloads. Host test: a constant tone
  restarted at steady state should keep ~707 amplitude on the next sample, not drop to
  the new attack's first sample. Log `clipped/voices/underruns/mix_us` in the app's
  frame log to separate this from real clipping.

## 6b. Audio: 48 kHz MAIN port and 44.1 kHz assets

- `sceAudioOutOpenPort(MAIN, …, 44100, …)` fails with `0x80260008` (INVALID_SAMPLE_FREQ);
  MAIN is 48 kHz only. Don't add an output-rate switch expecting 44.1 kHz to work.
- v2d's mixer resamples non-48 kHz sources linearly: 44.1→48 kHz measured 47.7 dB SNR
  vs polyphase on Galaga's chiptune music (sounds 43 dB) — audible roughness. For
  best fidelity resample assets offline to 48 kHz once (soxr) and load those; the
  mixer step becomes 1.0 (bit-exact). Keep the originals if another build uses them.
- Check the mix objectively in the app log: `v2d_audio_stats` `clipped`, `xruns`,
  `music_underruns`, `decode_errors`, `mix_us`, `mem`/`music_mem` (flat), and loaded
  counts (`17 sounds + 6 tracks`). Audibility remains a manual listen item.

## 6c. Analog sticks on fw 3.70: Ext2 axes are centered, Positive2 has them

- If D-pad/buttons work but the left stick does nothing, log raw `SceCtrlData` from
  `PeekBufferPositiveExt2`, `PeekBufferPositive2` and `PeekBufferPositive` side by side:
  on the test unit Ext2 returned `lx=ly=rx=ry=128` (centered) even with
  `ANALOG_WIDE` active (readback 2), while Positive2/Positive returned real values
  (`127,133` at rest). Read port-0 axes from `PeekBufferPositive2` (fallback
  `PeekBufferPositive`) and keep Ext2 for button mapping; verify the mode with
  `sceCtrlGetSamplingMode` (`SetSamplingMode` returns the previous mode, not 0).
- Stick movement cannot be injected by VitaCompanion: build a diagnostic that logs raw
  + normalized axes on change/1 Hz, have the tester move the stick, then read the log.

## 6d. Ported-game logic checks (ghost sprites, shoulder auto-fire)

- One-frame sprites at random positions usually come from uninitialised entity fields
  (`Vec2() {}` empty ctor) plus a spawn path that only sets position inside a loop
  (`advance = 0` skips it). Set position to `path.getPoint(0)` before advancing and
  value-initialise vector defaults.
- Spawn-then-destroy dummy entities (path models) must not be inserted into the draw
  list: skip `isDestroyed()` entries when flushing spawn queues, or they draw for one
  frame.
- Handhelds have no analog trigger: map the right shoulder button (R1/R2) to the game's
  full analog auto-fire pressure when porting trigger-driven fire controls.

## 7. Verification checklist

- `ctest --preset host`, `cmake --build --preset vita`, `check_no_gl.sh`,
  `check_api_docs.py`, `check_vpk.py` (0 errors/warnings).
- Hardware: boot log (`screen=..., 17 sounds + 6 tracks`, `FONT ... 8 pixel size`,
  `CRT shader unavailable`), title + gameplay captures 960x544 with 0 mismatched 2x2
  blocks outside native overlays and upright framing, `frame 60: 16.68 ms (60 fps)`,
  `STATS ... clip=0 xruns=0 underruns=0 dec_err=0`, 60 s/300 s autoplay soak,
  save files in `ux0:data/<TITLE>/`, clean `shutdown: complete`, no warnings.
