# v2d 1.1.0 release notes

## v1.1.1 patch — analog stick axes on firmware 3.70

`sceCtrlPeekBufferPositiveExt2` returns centered analog axes (`lx=ly=rx=ry=128`) on the
internal pad on the test unit even with `SCE_CTRL_MODE_ANALOG_WIDE` active (buttons and
D-pad are fine); `sceCtrlPeekBufferPositive2` / `PeekBufferPositive` carry the real
stick values. v2d now keeps Ext2 for port-0 button mapping and reads only `lx/ly/rx/ry`
from `PeekBufferPositive2` (fallback `PeekBufferPositive`). Sampling mode is verified
with `sceCtrlGetSamplingMode` (fallback `ANALOG` if `ANALOG_WIDE` is not active) and the
startup log prints both `ext2=` and `positive2=` stick samples plus `axes_api=`. This
fixes analog stick movement in the Galaga port (LL-068); `v1.1` remains the previous
tag, `v1.1.1` is this patch.

---

Additive compatibility release driven by a real raylib 2D game port (the local CppGalaga
v3 PSP port, "Galaga", ported to PS Vita on v2d in Sprint 12). No breaking API changes.

## Highlights

- **Font pages drawable through `DrawTexturePro`**: v2d's A8 glyph pages are detected via
  the font registry (`v2d__font_is_page_handle`) and `DrawTexturePro`/`DrawTexture*` select
  the mask program automatically with the tint, matching raylib's RGBA font atlas usage
  (LL-060).
- **Sound aliases**: `LoadSoundAlias(Sound)` / `UnloadSoundAlias(Sound)` — independent
  sound slots (own playing/paused/volume/pitch/pan, own mixer voice) sharing the source
  PCM through a refcounted PCM group; either unload order is safe and aliases add no PCM
  memory. Sound registry raised 64 → 128 slots and the audio-block chunk table 128 → 256
  (LL-061).
- **Music streams**: cap raised 4 → 8 (games often load every track at init; Galaga loads
  6) (LL-062).
- **`GetFrameTime`/`GetFPS` measure the wall frame interval** (`EndDrawing` →
  `EndDrawing`), matching raylib. The previous `BeginDrawing` → `EndDrawing` window
  excluded post-draw game work; a fixed-timestep port ran ~9% slow while the log reported
  66 fps (LL-065).
- **`V2dAudioStats.clipped`**: count of output samples that saturated at full scale
  (summed voices are clamped, not normalised).
- **Main thread pinned to USER_0 in `InitWindow`**: placement is now deliberate (main
  USER_0, mixer USER_1, decode USER_2). Previously the equal-priority main thread could
  preempt the audio threads on cores 1/2 and cause audible crackle with clean audio
  counters (30 s probe: 34 late output submissions, 128 ms max gap → 0 late, 10.75 ms
  max gap after the pin). The audio platform thread logs output cadence (`late>12ms`,
  `max_gap_us`) and mixer/decode priority/mask at close (LL-067).
- **Docs**: `docs/api.md` audio/text/font notes updated (48 kHz MAIN port requirement and
  linear resampling note; alias/shared-PCM and 128-slot/8-stream limits); new recipe
  `docs/recipes/raylib-compat-port-gaps-and-playos-shim.md`; lessons LL-060…LL-066; the
  `psvitadeveloper` skill updated and reinstalled.

## Compatibility with raylib 6.2

- raylib 6.2 public functions: 619
- v2d `include/raylib.h` functions: **410** (386 shared + 24 superset helpers)
- Deliberately absent: **233** (categorised in `docs/api.md`; `LoadSoundAlias` and
  `UnloadSoundAlias` moved out of the absent list)
- Unchanged: fixed SceGxm shader family (no GLSL/3D), no mouse/gestures, no AudioStream
  API/FLAC/XM/MOD.

## Audio notes

- The Vita `SCE_AUDIO_OUT_PORT_TYPE_MAIN` port accepts **48 kHz only**; 44100 fails with
  `0x80260008` (`INVALID_SAMPLE_FREQ`). v2d resamples other source rates linearly
  (measured 47.7 dB SNR vs polyphase for 44.1→48 kHz chiptune music); for best fidelity
  resample 44.1 kHz assets offline to 48 kHz (e.g. soxr) so the mixer step is 1.0 —
  the Galaga port does this and plays bit-exact.

## Validation

- Host tests: 26/26 (`ctest --preset host`), including new font-page `DrawTexturePro`
  mask-routing checks (`test_text`), alias/128-slot/refcount tests (`test_audio`), music
  cap 8 (`test_music`), clip counter (`test_audio`).
- Release checks: `scripts/check_release.sh` — host tests, `check_no_gl.sh`,
  `check_api_docs.py` (433 public functions: 431 from v1.0 + `LoadSoundAlias`/`UnloadSoundAlias`),
  VPK checks, frame-path invariants.
- Hardware (PCH-1000, fw 3.70, default clocks 333/222/0/111): Galaga port built as
  `VLGA00001` VPK: title and gameplay captures 960×544 (upright, full width, 0
  mismatched 2×2 blocks outside native overlays); 60 s and 300 s autoplay runs at
  60.0 fps wall (300 s: 18,093 frames, 305.9 s, 0 warnings); audio 17 sounds + 6
  tracks, 9 voices peak, `clipped=0`, `xruns=0`, `music_underruns=0`,
  `decode_errors=0`, flat audio memory; post-pin output cadence `late=0`,
  `max_gap_us≈10.75 ms` (including a mid-run blocking screenshot); saves persisted
  under `ux0:data/VLGA00001/`; clean `shutdown: complete`. The Galaga port itself is
  local only (Namco art/audio, not distributed).

## Known limitations / backlog

- Native CRT scanline post-process for the Galaga port was deferred to the v1.2 backlog
  (fixed GLSL shader absent; the port compiles it out with `GALAGA_CRT=0` and documents
  CRT-off). A fixed native GXM post-process program remains future work.
- Audio audibility/loop/suspend-resume checks remain a manual listen checklist.
- Mixer resampling stays linear for non-48 kHz sources (see Audio notes).
