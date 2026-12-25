# v2d 1.0.0 release notes

Native **SceGxm** 2D game library for PS Vita homebrew — raylib 6.2 2D API subset plus
native extensions, no OpenGL/GLES/vitaGL/SDL graphics.

## Highlights

- **Renderer**: SceGxm display loop (3 buffers, 960×544 RGBA8 stride 1024, frame fences
  and deferred frees, runtime `SceShaccCg` compile with GXP cache), packed 12-byte vertex
  batcher with painter's-order merging, fixed program family (`clear`, `solid`, `rgba`,
  `mask` × 6 blends), shapes, Camera2D, stencil scissor, textures (stb_image decode,
  POT swizzled/NPOT linear upload with mips, GPU pools), sprites, 9-slice NPatch, render
  targets and blend modes.
- **Text**: stb_truetype TTF/OTF load, A8 glyph atlas pages, embedded DejaVu Sans subset
  default font, `DrawText*`, `MeasureText*`, `DrawTextPro` (rotated), `DrawTextCodepoints`,
  `MeasureTextCodepoints`, UTF-8/codepoint/glyph queries, raylib 6.2 string helpers.
- **Input**: portable snapshot, pad/sticks/PS TV pads, front + opt-in rear touch, key and
  gamepad mappings (no mouse/gestures on Vita).
- **Audio**: 48 kHz stereo S16 `sceAudioOut` software mixer (32 voices on USER_1), WAV
  `Sound` API, streaming `Music` (WAV/OGG/MP3/QOA decoders, 64 KiB rings, lock-free seek
  epoch handshake, decode thread on USER_2); 300 s music+SFX soak with 0 xruns/underruns.
- **raylib 6.2 compatibility**: 619 upstream public functions audited; v2d provides 408
  raylib functions (384 shared + 24 superset helpers) and 235 are deliberately absent
  (categorized in `docs/api.md`). 12 verbatim raylib 6.2 examples under `examples/raylib_*`.
- **Extensions (`v2d.h`)**: `v2d_stats`, `v2d_texture_get_stats`, `v2d_memory_stats`,
  `v2d_draw_sprites`, runtime atlas packer (`v2d_atlas_*`), `v2d_last_error`,
  `v2d_screenshot`/`TakeScreenshot`/`LoadImageFromScreen`, input tuning, `v2d_flush`,
  `v2d_set_vblank_interval`, `v2d_audio_stats`.
- **Template**: `templates/v2d_game` builds a VPK from a fresh copy with
  `-DV2D_DIR=<v2d>` (`GAME_TITLE_ID` also sets `ux0:data/<TITLE_ID>`).
- **Docs/tools**: `docs/api.md`, `tools/audit_raylib.py`, `tools/check_api_docs.py`,
  `scripts/check_release.sh`, `scripts/install_skill.sh`; lessons learned and recipes for
  every sprint; `psvitadeveloper` skill in `~/.kimi-code/skills/psvitadeveloper/`.

## Environment tested

- Console: PCH-1000 (`model=0x10000`), firmware 3.70; clocks arm 333 / bus 222 / xbar 111
  MHz by default (probe read GPU 111/111; `hardware.md` notes GPU may read 0), opt-in
  444/222/222/166 accepted (`scePowerSet*` return 0 and readback).
- Build: VitaSDK series 2026.08 (`$VITASDK`), CMake ≥ 3.20 + Ninja; build id logged by
  every app (`v2d 1.0.0 (v2d-<rev>-<utc>)`). Host tests: 26/26.
- The console needs the user's own `libshacccg.suprx` at
  `ur0:data/external/libshacccg.suprx` or `ur0:data/libshacccg.suprx` (first run compiles
  the shaders and caches GXP under `ux0:data/<TITLE>/shaders/`).

## Measured performance (S11 benchmark suite)

`examples/bench_suite` (300-frame windows after 60 warm-up frames, `SetTargetFPS(60)`
pacing; `draw` = CPU record time for the route's draw calls, excluding clear, measured with
`sceKernelGetProcessTimeWide`; `fps` = wall frame rate under 60 Hz pacing). 1000/5000/10000/
20000 rotating sprites, 900-shape stress scene, 20 text lines, full-screen 1024×1024 blit.

| Route | Clocks (MHz) | draw before → after (µs) | fps / notes (after) |
|---|---|---|---|
| bunnymark 1,000 | 333 | 3416 → 2740 | 59.9 (headroom) |
| bunnymark 5,000 | 333 | 17022 → 13312 | **59.9** (was 54.6 capped); draw 13.3 ms |
| bunnymark 10,000 | 333 | 34009 → 26807 | 34.5 |
| bunnymark 20,000 | 333 | 68232 → 53808 | 17.2 |
| bunnymark 5,000 rot=0 | 333 | 14756 → 9932 | 59.9 |
| shapes (900) | 333 | 60821 → 36519 | 27.1 |
| text (20 lines) | 333 | 5457 → 4734 | 59.9 |
| blit opaque / alpha | 333 | 6 → 6 / 7 → 6 | 59.9 |
| bunnymark 1,000 | 444 | 2527 → 2053 | 59.9 |
| bunnymark 5,000 | 444 | 12584 → 9937 | **59.9** (headroom 9.9 ms) |
| bunnymark 10,000 | 444 | 25168 → 19920 | 46.3 |
| bunnymark 20,000 | 444 | 50573 → 40054 | 23.0 |
| bunnymark 5,000 rot=0 | 444 | 10934 → 7400 | 59.9 |
| shapes (900) | 444 | 45062 → 27017 | 36.6 |
| text (20 lines) | 444 | 4039 → 3565 | 59.9 |
| blit opaque / alpha | 444 | 5 → 4 / 5 → 5 | 59.9 |

Before numbers were measured uncapped in the earlier baseline run (draw time is
pacing-independent); after numbers are capped windows. Display pacing probe: vblank 1
= 16.68 ms/frame (59.9 fps); vblank 0 trivial frame ≈ 0.9–1.4 ms (probe only — sustained
uncapped runs stalled on the test unit, so benchmarks run capped and use `draw` ms for
headroom). The full benchmark/serving optimisations are in the Sprint 11 notes:
- inlined vertex helpers with UV 0/1 and alpha 255/0 fast paths, per-quad colour
  premultiply once, identity-camera fast path, aligned local vertex staging + NEON stores
  to the uncached ring;
- `v2d_draw_sprites` skips `sinf/cosf` when rotation is 0;
- `DrawCircleSector` uses incremental rotation (2 trig calls per circle);
- batch cap reduced 16,000 → 8,192 quads (49,152 indices) — a 16,000-quad/96,000-index
  run hung the GPU during the 20k benchmark; 8,192 is stable and all tests use the macro.

## Soaks and release checks

- Host: `ctest --preset host` **26/26** (adds `test_frame_alloc`: zero allocator calls in
  a recorded frame path); `check_no_gl.sh` OK; `check_api_docs.py` OK (431 public
  functions); `check_vpk.py` 0 errors/warnings for all 42 example VPKs;
  `scripts/check_release.sh` OK (`sceGxmFinish` only in `v2d__gxm_shutdown`).
- Music+SFX soak (`audio_soak`, 300 s = 18,000 frames): 300.457 s, avg 59.91 fps, 31 samples all at `xruns=0 underruns=0 decode_errors=0`, flat memory (`65664` audio block + `20896` music heap, 0 after unload), mix 1024/1317 µs avg/max, clean close.
- Mixed stress soak (`stress_soak`, 300 s = 18,000 frames, 1500 sprites + 15 text lines +
  texture/RT/font create-unload every 600 frames): 301.919 s, avg 59.62 fps, 31 samples
  all at baseline counters (`tex_live=2`, `tex_bytes=1,054,036`, `fonts=1`, `pages=1`,
  `cdram=1,054,036/33,554,432`, `main=0`; peak 2,189,992 during churn), 0 warnings/errors,
  clean shutdown.
- Manual checklist still manual: audio audibility / loop seamlessness / suspend-resume,
  perceived animation smoothness, and real-device skill load (skill is installed and
  appears in the session skill catalog).

## Known limitations

- Fixed shader family (`clear`, `solid`, `rgba`, `mask`); no GLSL/shader API, no 3D,
  models, lighting, shaders, VR, compute/tessellation.
- 235 raylib 6.2 functions deliberately absent (`docs/api.md` has the full categorized
  list): 3D/shaders/VR, desktop/mouse/window-manager APIs (mouse, gestures, cursors,
  clipboard, dropped files, monitor/window resize), public `AudioStream` API/callbacks/
  processors, sound aliases/UpdateSound/wave editing, FLAC/XM/MOD, font-data/text-in-image
  helpers, image animations/raw/heavy filters, hashing/compression/base64.
- Window is fixed 960×544; `SetWindowState`/`ToggleFullscreen` track flags and log no-ops;
  `GetRenderWidth/Height` follow the active render texture inside `BeginTextureMode`.
- Text: `.ttf`/`.otf` only, A8 glyph pages (up to 8), missing glyphs render as `'?'`,
  glyph queries/atlas rects cover page 0 only, `GlyphInfo.image` zeroed; non-Alloc string
  helpers use static 1024-byte buffers (single-threaded main thread; overwritten on next
  call); `*Alloc` results are freed with `MemFree`.
- Images: loads PNG/JPEG/BMP/GIF/TGA/PSD to RGBA8; image ops support the 7 8-bit
  uncompressed pixel formats; 16/32-bit/compressed targets rejected; textures upload
  RGBA8 only; `LoadRenderTextureEx` accepts RGBA8 only; `ImageMipmaps`/`GenTextureMipmaps`
  are no-ops (mips generated at upload); PNG-only export (no JPG/BMP/TGA/QOI).
- Audio: `Sound`/`Music` store native S16 mono/stereo at source rate (resampled in the
  mixer); 4 music streams max (64 KiB ring each, 32 MiB compressed cap); mono/stereo
  decoders only; no catch-up logic after suspend/resume (output error → reopen path).
- Textures and screenshots: `TakeScreenshot`/`LoadImageFromScreen` block (display queue
  finish + VMD sync, ≤2 frames); call outside a frame; relative paths write to
  `ux0:data/<TITLE_ID>/`; a console-side FPS/plugin overlay can appear in display-buffer
  readback.
- Input: no mouse/gestures; touch front + opt-in rear; PS button system-intercepted.
- Clock settings are application opt-in (not changed by the library); benchmark results
  depend on device/firmware/thermal conditions.
- Static archive + template embedding: apps must set their own Vita compile flags;
  `GAME_TITLE_ID` must match `V2D_TITLE_ID` for data/log paths; title ID format is
  4 letters + 5 digits.

## Licence

v2d is distributed with third-party permissive components listed in `NOTICE`
(stb_image, stb_truetype, stb_vorbis, stb_image_write, dr_wav, dr_mp3, QOA, DejaVu Sans
subset, raylib 6.2 example sources under zlib/libpng with their headers retained). No Sony
modules or commercial assets are bundled.
