# Sprint 10 — Extensions, examples and docs

> Status: done (2026-12-25) · Depends on: S03–S09 · Deliverable: complete
> raylib 6.2 2D helper surface, `v2d.h` extensions, screenshots, template project,
> example suite and API documentation

## Goal

Complete the public surface with the raylib 6.2 2D helpers left out of S01–S09, add
native extensions (`v2d.h`), prove raylib 2D source compatibility with verbatim 6.2
examples, and ship the developer-facing API reference, template and example suite.

## Baseline and verified state (2026-12-25)

Verified against the raylib **6.2** tag header (`src/raylib.h`, 618 public functions) and
the current v2d header (194 public raylib functions + 25 superset functions: `Clamp`,
`Lerp`, `Vector2*`, `GetTextureWidth/Height`).

- **Implemented today**: window/frame, logging/files, math/colour basics, 2D shapes +
  camera + scissor, textures/images (load RGBA8, upload, sprites, NPatch), render
  targets + blend modes, text/fonts (S06), input (S07), audio (S08–S09), music (S09).
- **Extensions already shipped (do not redo)**: `v2d_flush` (S02; closes the open batch
  run, submission happens at scene end), `v2d_draw_quad`, `v2d_set_vblank_interval`
  (S01), `v2d_audio_stats` (S08/S09), `v2d_user_dir`, `v2d_request_close`, `v2d_input`,
  `v2d_set_input_deadzone`, `v2d_set_rear_touch`, and raylib's
  `SetTraceLogCallback`/`SetTraceLogLevel` (S01 log sink, level filter in `v2d_log.c`).
- **Counters available for `v2d_stats`**: `V2dGfxStats` (`draw_calls`, `vertices`,
  `commands`, `frames`), `V2dGfxTextureStats` (`live`, `bytes`, `peak_bytes`, `created`,
  `freed`), `v2d__font_stats` (`fonts`, `glyphs`, `pages`, `bytes`), `V2dPool`
  (`used`, `peak`, `size`) and the audio stats. Program/texture switch counters do not
  exist yet (add in the gfx state cache).
- **Audio helpers present**: `Music` API complete (S09); `AudioStream`/`SoundAlias`/
  `UpdateSound`/wave editing remain absent.
- **Example audit**: 14 raylib 6.2 examples already use only implemented symbols
  (`core_basic_window`, `core_input_keys`, `core_input_multitouch`,
  `core_render_texture`, `shapes_basic_shapes`, `shapes_bouncing_ball`,
  `shapes_circle_sector_drawing`, `textures_logo_raylib`, `textures_blend_modes`,
  `text_format_text`, `text_simple`, `audio_sound_loading`, `audio_music_stream`,
  `core_window_should_close`). Others need the helper groups below or mouse/gestures
  (deliberately absent).
- **Repo facts**: 23 example directories; `cmake/v2d_vita.cmake` provides
  `v2d_add_vpk(APP_FILES src dst ...)`; relative paths resolve to cwd `app0:` (D-018);
  `third_party/stb` pinned at stb commit `21866938dc8288aec83f31bb02e655a0d3847cd7`
  (stb_image, stb_truetype, stb_vorbis; no `stb_image_write` yet).

## Pinned decisions (2026-12-25 review)

### T0 — raylib 6.2 2D helper surface

Verified corrections made to the draft list:

- **Remove**: `ColorReplace`, `ColorFromInt` — they do not exist in raylib 6.2
  (`ColorToInt` exists; `ImageColorReplace` exists; hex parsing is `GetColor`).
- **Add (were omitted, verified in 6.2)**: `GetCollisionRec`;
  `GetSplinePointLinear/Basis/CatmullRom/BezierQuadratic/BezierCubic`;
  `GetCameraMatrix2D`; `GetColor`;
  `SetRandomSeed/GetRandomValue/LoadRandomSequence/UnloadRandomSequence`;
  `MemAlloc/MemRealloc/MemFree`; `GetCodepoint`, `GetCodepointCount`,
  `GetCodepointNext`, `GetCodepointPrevious`, `CodepointToUTF8`, `LoadCodepoints`,
  `UnloadCodepoints`, `LoadUTF8`, `UnloadUTF8`, `MeasureTextCodepoints`,
  `GetGlyphIndex`, `GetGlyphInfo`, `GetGlyphAtlasRec`, `GetTextBetween`,
  `LoadTextLines`, `UnloadTextLines`; `ImageDrawImage`, `ImageDrawImageRec`,
  `ImageDrawImagePro`, `ImageDrawImageEx`, `ImageDrawLineStrip`, `ImageDrawLineEx`,
  `ImageDrawLineV`, `ImageDrawRectangleV/Rec/Pro/LinesEx/GradientEx`,
  `ImageDrawCircleV/LinesV/Gradient`, `ImageDrawTriangleFan/Gradient/Lines/Strip`,
  `ImageDrawPixelV`; `GenImageColor`, `GenImageChecked`,
  `GenImageGradientLinear/Radial/Square`, `GenImageWhiteNoise`, `GenImagePerlinNoise`,
  `GenImageCellular`; `UpdateTexture`, `UpdateTextureRec`, `LoadImageFromTexture`,
  `GenTextureMipmaps`, `GetPixelColor`, `GetPixelDataSize`, `SetPixelColor`,
  `ExportImage`, `ExportImageToMemory`; `GetWindowScaleDPI`, `GetWindowPosition`,
  `SetWindowTitle`, `SetWindowIcon`, `SetWindowIcons`, `MinimizeWindow`,
  `MaximizeWindow`, `RestoreWindow`, `ToggleBorderlessWindowed`, `GetMonitorCount`,
  `GetCurrentMonitor`, `GetMonitorPosition/Width/Height/PhysicalWidth/PhysicalHeight/
  RefreshRate/Name`, `GetWindowHandle`, `WaitTime`; `LoadFileText`, `SaveFileText`,
  `IsFileExtension`, `GetFileExtension`, `GetFileName`, `GetFileNameWithoutExt`,
  `GetDirectoryPath`, `IsPathAbsolute`, `IsPathFile`, `IsPathDirectory`,
  `MakeDirectory`, `FileCopy`, `FileMove`, `FileRemove`, `FileRename`.
- **Signature pinned**: `DrawRectangleRoundedLines(Rectangle rec, float roundness, int
  segments, Color color)` (4 args in 6.2); the `thick` variant is
  `DrawRectangleRoundedLinesEx` (5 args). `TextReplaceBetweenAlloc` exists in 6.2.
- **Deliberately absent/deferred, documented in `docs/api.md`**:
  - 3D (models, meshes, materials, cameras, rays, billboards, `UpdateCamera*`, `DrawGrid`,
    `GetCameraMatrix`, `DrawBoundingBox`, 3D collision), shaders/GLSL/VR.
  - Mouse (`GetMouse*`, `IsMouseButton*`, `SetMouse*`), gestures
    (`IsGestureDetected`, `GetGesture*`), cursors (`ShowCursor`/`HideCursor`/...),
    clipboard, dropped files, `OpenURL`, `GetApplicationDirectory`, gamepad mappings/
    vibration, `IsKeyPressedRepeat`, `GetCharPressed`, `GetKeyName`.
  - Audio: public `AudioStream` API + callbacks/processors, `Attach/Detach*Processor`,
    `UpdateSound`, `SoundAlias`, `WaveCopy/Crop/Format`, `LoadWaveSamples/UnloadWaveSamples`,
    `ExportWave*`, FLAC/XM/MOD.
  - Text/fonts: `LoadFontData`, `UnloadFontData`, `LoadFontFromImage`,
    `ExportFontAsCode`, `GenImageFontAtlas`, `ImageText`, `ImageTextEx`,
    `ImageDrawText`, `ImageDrawTextEx`, `ImageDrawTextPro`, `GenImageText` (need CPU
    glyph bitmaps; S06 frees CPU pages after upload — documented limitation).
  - Images: `LoadImageRaw`, `LoadImageAnim`, `LoadImageAnimFromMemory`,
    `ExportImageAsCode`, `ImageBlurGaussian`, `ImageKernelConvolution`, `ImageDither`;
    16/32-bit float pixel formats (`PIXELFORMAT_UNCOMPRESSED_R16*`/`R32*`) and
    compressed formats are rejected by `ImageFormat` with a warning.
  - Misc: `CompressData`/`DecompressData`, `Encode/DecodeDataBase64`,
    `ComputeCRC32/MD5/SHA1/SHA256`, `LoadDirectoryFiles*`/`GetDirectoryFileCount*`,
    `LoadDroppedFiles`, `LoadAutomationEvent*`, `LoadTextLines` is included above,
    `LoadRandomSequence` included above, `FileTextFindIndex/Replace` absent (can be
    composed from `LoadFileText` + text helpers), `SetLoadFile*Callbacks`/
    `SetSaveFile*Callbacks`, `GetPixelDataSize` included above, `LoadImageFromScreen`
    in T2, `SetShapesTexture*`/`GetShapesTexture*` absent.

Pinned semantics (port raylib 6.2 reference bodies/formulas, not approximations):

- **Collision** (`rshapes.c`): `CheckCollisionPointRec` includes left/top, excludes
  right/bottom (`>=`, `<`); `CheckCollisionRecs` uses strict inequalities (touching
  edges = false); `CheckCollisionCircles` uses `<=`; `CheckCollisionCircleRec` has the
  corner-distance branch; `CheckCollisionPointLine` uses
  `fabs(cross) < threshold * max(|dx|, |dy|)` and inclusive projection; circle-line
  degenerate `p1 == p2` falls back to point-circle; `GetCollisionRec` returns a zero
  rect when touching/not overlapping. Host tests cover each boundary case.
- **Rounded rect / splines / bezier / dashed**: port 6.2 segment counts, roundness
  clamp and `GetSplinePoint*` formulas; `DrawLineBezier` uses the 6.2 quadratic
  interpolation; no new GXM programs (all built from `DrawLineEx`/triangles).
- **Colour / random / memory**: port `ColorToInt`/`GetColor` packing (0xRRGGBBAA),
  `ColorAlphaBlend`, `ColorNormalize/FromNormalized`; `MemAlloc(size)` is calloc-like
  (zero-initialized, as raylib 6.2 `RL_CALLOC(size, 1)`), `MemRealloc`, `MemFree`;
  `GetRandomValue(min,max)` inclusive, `SetRandomSeed` deterministic (algorithm is ours;
  sequence need not match raylib), `LoadRandomSequence` returns `count` unique values
  (MemAlloc), `UnloadRandomSequence` frees.
- **Image pixel formats**: v2d stores and uploads RGBA8 (`LoadImage` produces RGBA8;
  `LoadTextureFromImage` requires RGBA8). Image ops work through normalized `Color`
  via `GetPixelColor`/`SetPixelColor`/`GetPixelDataSize` for the **7 8-bit uncompressed
  formats** (`GRAYSCALE`, `GRAY_ALPHA`, `R5G6B5`, `R8G8B8`, `R5G5B5A1`, `R4G4B4A4`,
  `R8G8B8A8`); `ImageFormat` converts among those (no-op if same format), logs and
  leaves the image unchanged for unsupported formats. `ImageFromChannel` returns
  `GRAYSCALE` (6.2 behavior). `LoadImageColors` returns `Color*` (MemAlloc),
  `UnloadImageColors`/`UnloadImagePalette` free with `MemFree`. `ImageMipmaps` and
  `GenTextureMipmaps` are documented no-ops (v2d generates the mip chain at upload,
  `Image.mipmaps` stays 1; debug log once). `UpdateTexture`/`UpdateTextureRec`
  re-upload RGBA8 pixels into the existing GPU texture (`UpdateTextureRec` partial
  rect); `LoadImageFromTexture` copies the base level back to an RGBA8 Image
  (staging/readback path, host/mock test + hardware check). `GenImage*` produce RGBA8
  images with 6.2 formulas (Perlin/Cellular deterministic for a fixed seed-free
  formula); `ImageDraw*` primitives operate on the image's format through the pixel
  table. `ExportImage`/`ExportImageToMemory` write PNG via vendored `stb_image_write`
  (other extensions warn + return false/NULL). `Image*Text*` absent (see above).
- **Text helpers and memory contract**: port raylib 6.2 `rtext.c` semantics exactly:
  static 1024-byte buffers (`MAX_TEXT_BUFFER_LENGTH`) for `TextSubtext`,
  `TextRemoveSpaces`, `GetTextBetween`, `TextReplace`, `TextReplaceBetween`,
  `TextInsert`, `TextJoin`, `TextToUpper/Lower/Pascal/Camel/Snake`, `TextFormat`
  (existing), and `TextSplit` (`MAX_TEXTSPLIT_COUNT = 128`, static buffer); the `*Alloc`
  variants (`TextReplaceAlloc`, `TextReplaceBetweenAlloc`, `TextInsertAlloc`) allocate
  with `MemAlloc` and are freed with `MemFree`; `TextCopy` returns bytes written,
  `TextLength` returns `unsigned int`, `TextFindIndex` returns -1 when missing,
  `TextAppend` advances `*position`, `TextToInteger/Float` match raylib. Limitations
  documented: static buffers are overwritten on the next call (single-threaded main
  thread only); strings longer than 1023 bytes are truncated.
- **Codepoints/glyphs**: `GetCodepoint*`/`CodepointToUTF8`/`LoadUTF8`/`LoadCodepoints`/
  `UnloadUTF8`/`UnloadCodepoints` follow 6.2 UTF-8 rules; `MeasureTextCodepoints`
  mirrors `MeasureTextEx` for a codepoint array; `DrawTextCodepoints` draws a codepoint
  array with the existing text path (missing glyph → `'?'`, whitespace advance only).
  `GetGlyphIndex` returns the index in `font.glyphs` (`0` if missing, 6.2 behavior);
  `GetGlyphInfo` fills `GlyphInfo` (`image` zeroed — no CPU glyph bitmap, D-032);
  `GetGlyphAtlasRec` returns the glyph rect only for glyphs on atlas page 0, zero rect
  otherwise (multi-page limitation, same as `Font.recs`).
- **`DrawTextPro`**: rotation around `origin` per 6.2 `rtext.c` (glyphs rotated in
  screen space, `fontSize`/`spacing`/tint as `DrawTextEx`). Implemented with rotated
  quads through `v2d_batch_add_quad_verts` on the existing `mask` program (no new
  shader); host/mock test checks vertex positions for 0/90° and origin offsets;
  hardware probe in `native_text_layout`.
- **Render/window/file**:
  - `LoadRenderTextureEx(w,h,format)`: RGBA8 (`PIXELFORMAT_UNCOMPRESSED_R8G8B8A8`) is
    the only supported render-target format; other formats log a warning and return an
    empty RT (same policy as `LoadTextureFromImage`; documented). RT texture reports
    `format = R8G8B8A8`.
  - `GetRenderWidth/Height`: return the active render target size inside
    `BeginTextureMode`, otherwise 960×544 (new gfx getter for the current target size;
    mock-tested).
  - Window state: track `CORE`-style flags (`FLAG_FULLSCREEN`, `FLAG_WINDOW_HIDDEN`,
    `FLAG_WINDOW_MINIMIZED`, `FLAG_WINDOW_MAXIMIZED`, `FLAG_WINDOW_RESIZABLE`,
    `FLAG_WINDOW_FOCUSED`, ...) in a `unsigned int`; `IsWindowState`/`SetWindowState`/
    `ClearWindowState` update the mask; `IsWindowFullscreen/Hidden/Minimized/Maximized/
    Focused` read it (Focused starts true, others false; `IsWindowResized` always
    false); `ToggleFullscreen` toggles `FLAG_FULLSCREEN` and logs the no-op (fixed
    960×544); `GetWindowScaleDPI` returns `{1,1}`; `GetWindowPosition` returns `{0,0}`;
    `GetWindowHandle` returns NULL; `SetWindowTitle` updates a stored/logged title;
    `SetWindowIcon(s)`, `MinimizeWindow`, `MaximizeWindow`, `RestoreWindow`,
    `ToggleBorderlessWindowed` log once + no-op. Monitors: one monitor (index 0),
    position `{0,0}`, 960×544, physical 960×544 (or logged panel values), refresh 60 Hz,
    name `"Vita"`. `WaitTime` sleeps via platform time (`sceKernelDelayThread`, host:
    no-op/sleep).
  - Files/paths: extend `v2d_vita_file.c` (`LoadFileText`, `SaveFileText`,
    `MakeDirectory`, `FileCopy`, `FileMove`, `FileRename`, `FileRemove` using `sceIo*`),
    pure string path helpers in `src/core/v2d_path.c` (`IsFileExtension`,
    `GetFileExtension`, `GetFileName`, `GetFileNameWithoutExt`, `GetDirectoryPath`,
    `IsPathAbsolute`, `IsPathFile`, `IsPathDirectory`); host tests for pure helpers +
    path table; relative paths keep D-018 behavior (`app0:` cwd for reads; writes to
    `ux0:data/<TITLE>/`).

Task split and deferral policy: T0 is split into T0a–T0e by group so each part is
implementable and testable on its own. T0d (image drawing primitives) is the largest
low-risk block: implement after the core groups; if the sprint runs long it may be
deferred to S11 with the functions listed in the absent table instead of blocking
T5/T6/T7. Every deferred function must appear in `docs/api.md` as deliberately absent
with a one-line reason.

### T1 — Native extensions (`v2d.h`)

Drop the stale items: `v2d_flush`, `v2d_set_vblank_interval`, `v2d_audio_stats` already
exist; `v2d_log_set_callback` is dropped in favour of raylib's
`SetTraceLogCallback`/`SetTraceLogLevel` (S01). New APIs pinned:

```c
typedef struct V2dStats {
    unsigned int frames;              /* submitted frames since InitWindow */
    unsigned int draws;               /* submitted draw calls */
    unsigned int vertices;            /* submitted vertices */
    unsigned int commands;            /* recorded batch commands */
    unsigned int texture_switches;    /* actual sampler rebinds (new counter) */
    unsigned int program_switches;    /* actual program rebinds (new counter) */
    unsigned int textures_live;       /* live GPU textures */
    unsigned int texture_bytes;       /* GPU texture bytes in use */
    unsigned int texture_peak_bytes;  /* peak GPU texture bytes */
    unsigned int text_fonts;          /* live fonts */
    unsigned int text_glyphs;         /* glyphs across live fonts */
    unsigned int text_pages;          /* A8 atlas pages */
    unsigned int text_bytes;          /* A8 atlas bytes */
    unsigned int audio_buffers;       /* mixer buffers rendered */
    unsigned int audio_voices;        /* active voices */
    unsigned int audio_xruns;         /* mixer xruns */
} V2dStats;
void v2d_stats(V2dStats *out);        /* zeroed before InitWindow; cumulative */

typedef struct V2dTextureStats {
    unsigned int live, bytes, peak_bytes, created, freed;
} V2dTextureStats;
void v2d_texture_get_stats(V2dTextureStats *out);

typedef struct V2dMemoryStats {
    unsigned int cdram_used, cdram_peak, cdram_total;
    unsigned int main_used, main_peak, main_total;
    unsigned int audio_used, audio_peak, audio_total;
} V2dMemoryStats;
void v2d_memory_stats(V2dMemoryStats *out); /* pools + audio block; excludes libc heap */

typedef struct V2dSprite {
    Rectangle source;   /* texture rect; negative width/height flips like DrawTexturePro */
    Vector2 position;   /* sprite centre in world/screen space */
    float rotation;     /* degrees, around the centre */
    float scale;        /* uniform scale */
    Color tint;
} V2dSprite;
void v2d_draw_sprites(Texture2D texture, const V2dSprite *sprites, int count);

typedef struct V2dAtlasEntry { int x, y, w, h; } V2dAtlasEntry;
typedef struct V2dAtlas V2dAtlas;
V2dAtlas *v2d_atlas_create(int width, int height, int padding, int max_entries);
int  v2d_atlas_add(V2dAtlas *atlas, int w, int h, V2dAtlasEntry *out); /* 1 ok, 0 no fit */
int  v2d_atlas_finalize(V2dAtlas *atlas);          /* returns entry count or -1; idempotent */
int  v2d_atlas_count(const V2dAtlas *atlas);
const V2dAtlasEntry *v2d_atlas_entries(const V2dAtlas *atlas);
void v2d_atlas_free(V2dAtlas *atlas);

const char *v2d_last_error(void);  /* never NULL; "" before any error; main-thread only */
```

- `v2d_stats`: cumulative counters since `InitWindow`/`v2d_lifecycle_reset`, filled
  from the existing gfx/text/pool/audio counters; add `texture_switches` and
  `program_switches` to the gfx state cache (count only actual binds, not suppressed
  duplicates; mock test). No allocation/lock; safe to call between frames.
  `v2d_audio_stats()` remains the detailed audio/music view.
- `v2d_draw_sprites`: records `count` quads in order with the current blend/camera/
  scissor into the active batch; consecutive calls with the same texture merge into one
  RGBA run; respects the 16,000-quad cap/flush/error behavior; invalid texture or
  count <= 0 is a no-op. Host test checks vertex output for identity/rotated/scaled/
  tinted sprites and run merging.
- `v2d_atlas_*`: pure CPU shelf/MaxRects packer (no GPU calls); `create` allocates
  with `MemAlloc` (load-time use documented), entries returned by `add` include
  padding; no fit or add after finalize returns 0; `finalize` returns the packed count
  and is idempotent; host tests cover packing, padding, overflow and finalize.
- `v2d_last_error`: set on key failures (InitWindow/GXM init, LoadImage/LoadFont/
  LoadSound/LoadMusic, OOM, unsupported format, deferred/unimplemented calls); static
  buffer, no allocation; host test via a failing loader.

### T2 — Screenshot and screen readback

- Vendor `third_party/stb/stb_image_write.h` at the pinned stb commit (public domain/
  MIT; add `third_party/NOTICE` row and README pin). PNG only; other extensions log
  and fail.
- Implement raylib 6.2 `TakeScreenshot(const char *fileName)` (relative path resolves
  under `v2d_user_dir()`; absolute `ux0:` path used verbatim) and
  `LoadImageFromScreen()` (960×544 RGBA8 `Image`, freed with `UnloadImage`); expose
  `v2d_screenshot(const char *fileName)` as the native alias if both names are kept
  (one implementation).
- Readback: new gfx helper `v2d__gxm_read_screen_rgba(dst, stride)` — call
  `sceGxmDisplayQueueFinish()` to drain pending flips, `sceKernelSyncVMDomain` the
  front display buffer (same sequence already proven by the shutdown probe), copy
  960×544 RGBA8 from the stride-1024 CDRAM buffer. Must be called between `EndDrawing`
  and `BeginDrawing`; inside a frame log a warning and fail. Cost is blocking (<= 2
  frames + ~2 MB copy): log measured µs on hardware.
- Verification: hardware example takes a screenshot after known clears/probes, logs
  saved path/size, and the PNG is fetched and checked (960×544, known pixel values);
  `LoadImageFromScreen` FNV/log matches the same frame; if the display-queue readback
  proves unreliable, drop this task to v1.1 and record it as absent (optional task).

### T3 — Template project and CMake embedding

- **Blocker fix first**: v2d's CMake uses `${CMAKE_SOURCE_DIR}` in `CMakeLists.txt`,
  `src/CMakeLists.txt`, example CMake files and `v2d_add_vpk` references; when embedded
  via `add_subdirectory()` from a template project that variable points at the template,
  breaking include paths, generated font, git rev and example asset paths. Introduce
  `set(V2D_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}" CACHE PATH "v2d source tree")` in
  the root `CMakeLists.txt` (when not already set) and replace all internal
  `${CMAKE_SOURCE_DIR}` uses with `${V2D_SOURCE_DIR}`; verify the normal root
  `cmake --preset host`/`vita` builds and all existing examples still build.
- `templates/v2d_game/`: `CMakeLists.txt` (`project(my_game C)`,
  `V2D_DIR` cache path default `${CMAKE_CURRENT_LIST_DIR}/../v2d`, sets
  `V2D_BUILD_EXAMPLES OFF`/`V2D_BUILD_TESTS OFF` before `add_subdirectory(${V2D_DIR}
  v2d-build)`, sets the Vita compile flags itself: `-mcpu=cortex-a9 -mfpu=neon
  -mfloat-abi=hard -mthumb -O2 -g -ffunction-sections -fdata-sections`, links `v2d` +
  `SceDisplay_stub SceGxm_stub SceShaccCg_stub SceLibKernel_stub SceSysmem_stub
  SceIofilemgr_stub ScePower_stub SceAudio_stub SceCtrl_stub SceTouch_stub`, includes
  `${V2D_DIR}/cmake/v2d_vita.cmake` and creates the VPK), `src/main.c` (hello clear +
  text + a shape, clean close), `sce_sys/` (our placeholder icon0/pic0/livearea),
  `README.md` with build/deploy/asset instructions, default title ID `V2DT00001`
  (9 chars; placeholder to change).
- Verify: copy `templates/v2d_game` to `/tmp/` (or build in place with
  `-DV2D_DIR=<v2d>`) → configure/build with the VitaSDK toolchain → VPK exists →
  `scripts/check_vpk.py` passes (0 errors) → optionally launch on hardware in T7.
  No edits to the v2d tree are needed by the template user.

### T4 — Example suite

Verbatim raylib 6.2 examples (source copied from the 6.2 tag with its zlib/libpng
licence header; asset paths resolve to cwd `app0:`, so pack via `APP_FILES ... 
resources/<name>`; never copy raylib binary resources — substitute our own
fixtures/generated assets and record the mapping):

| Example (raylib 6.2 tag) | Needs from S10 | Assets (ours) |
|---|---|---|
| `core/core_basic_window.c` | none | — |
| `core/core_input_keys.c` | none | — |
| `core/core_input_multitouch.c` | none | — |
| `core/core_render_texture.c` | none | — |
| `core/core_2d_camera_split_screen.c` | T0e `GetWindowScaleDPI` | — |
| `shapes/shapes_basic_shapes.c` | none | — |
| `shapes/shapes_rounded_rectangle_drawing.c` | T0a rounded rect | — |
| `textures/textures_logo_raylib.c` | none | `resources/raylib_logo.png` (generated) |
| `text/text_format_text.c` | none | — |
| `text/text_words_alignment.c` | T0d `TextSplit` | — (default font) |
| `audio/audio_sound_loading.c` | none | `resources/sound.wav`, `resources/target.ogg` (fixtures) |
| `audio/audio_music_stream.c` | none | `resources/country.mp3` (our stereo tone MP3) |

Add `tools/gen_example_assets.py` (Python stdlib PNG writer) to generate
`resources/raylib_logo.png` and a small bunny sprite; recorded sha256 of each copied
raylib source; build each as its own VPK (`examples/raylib_*/`), and log source
changes needed (expected: none for the table above).

New native examples (reuse existing coverage instead of duplicating:
`textures_sprite_animation` is the spritesheet example, `audio_music_stream` the music
player baseline):

- `native_bunnymark`: 1k/5k/10k/20k sprites toggle (keys/touch), `GetRandomValue`/
  `SetRandomSeed` (T0a), `v2d_draw_sprites` (T1) and `DrawTexture` mode, logs fps +
  `v2d_stats()` every second; feeds S11 benchmarking.
- `native_atlas`: builds an atlas with `v2d_atlas_*` (T1), composes an `Image`,
  uploads it, draws entries with `v2d_draw_sprites`; logs packing stats.
- `native_text_layout`: alignment/wrapping, `MeasureTextEx`/`MeasureTextCodepoints`,
  `DrawTextPro` rotation, `DrawTextCodepoints`, string helpers; hardware probes for
  rotated text.

### T5/T6 — Documentation and compatibility audit

- `docs/api.md`: quickstart (template + build + deploy + `libshacccg.suprx`), project
  layout, API reference by group with signatures/semantics/limits, key/gamepad/touch
  mapping table, blend modes, file paths (`app0:` read-only, `ux0:data/<TITLE>/`
  writable), audio formats/thread model, extensions (`v2d.h`), memory/limits, and the
  compatibility matrix. Add `tools/check_api_docs.py` that parses `include/raylib.h`
  + `include/v2d.h` and fails unless every public function appears in `docs/api.md`
  (implemented section or absent table).
- Compatibility audit (`tools/audit_raylib.py` taking the raylib 6.2 header, or a
  recorded result): list implemented vs deliberately absent vs superset vs behaviour
  deviations (fixed 960×544, RGBA8 uploads / 8-bit image formats, S16 native audio,
  text static-buffer limits, multi-page glyph limitations, RenderTextureEx RGBA8-only,
  no mouse/gestures/3D/shader/AudioStream/FLAC/XM/MOD, template/title-ID notes).
- Update root `README.md` quickstart/status/example list, `docs/design.md` (§4,
  §4.3, D-034/D-043), `docs/recipes/README.md` and `NOTICE` (stb_image_write, raylib
  example sources attribution).

## Tasks

| Id | Task | Acceptance | Status |
|---|---|---|---|
| S10-T0a | Core helpers: collision (11), rounded rect/bezier/dashed/splines (20), colour+`GetColor`+`GetCameraMatrix2D`, random (`SetRandomSeed`/`GetRandomValue`/`LoadRandomSequence`/`UnloadRandomSequence`), `MemAlloc`/`MemRealloc`/`MemFree` | all listed functions in `include/raylib.h` with 6.2 signatures; host tests for each group including boundary cases from 6.2 formulas; no new GXM code | done |
| S10-T0b | Image core: 8-bit pixel-format table, `ImageFormat/Copy/FromImage/FromChannel/Crop/Resize*/Flip*/Rotate*/Color*/Alpha*/ToPOT/ClearBackground`, `LoadImageColors/UnloadImageColors/LoadImagePalette/UnloadImagePalette/GetImageColor/GetImageAlphaBorder`, `GenImageColor/Checked/Gradient*/WhiteNoise/PerlinNoise/Cellular`, `UpdateTexture/Rec`, `LoadImageFromTexture`, `GenTextureMipmaps`/`ImageMipmaps` no-ops, `ExportImage`/`ExportImageToMemory` + `stb_image_write` | host tests compare pixel buffers/formats against 6.2 reference cases; `ImageFormat` policy + warnings; PNG export round-trips through `LoadImageFromMemory`; `check_no_gl` green | done |
| S10-T0c | Image drawing primitives: `ImageDrawPixel*/Line*/Rectangle*/Circle*/Triangle*/ImageDrawImage*` (all 6.2 2D primitives listed in Pinned decisions) | host tests for each family on RGBA8 + one non-RGBA format; bounds/negative-size behavior matches 6.2; may slip to S11 with absent-list note | done |
| S10-T0d | Text extras: `DrawTextPro` (rotated mask quads), `DrawTextCodepoints`, `MeasureTextCodepoints`, UTF-8/codepoint helpers (`GetCodepoint*`, `CodepointToUTF8`, `Load/UnloadUTF8`, `Load/UnloadCodepoints`), glyph queries (`GetGlyphIndex/Info/AtlasRec`), string helpers (`TextLength/Copy/Subtext/FindIndex/IsEqual/To*/ToInteger/Float/Replace*/Between*/Insert*/Join/Split/Append/RemoveSpaces/GetTextBetween/LoadTextLines/UnloadTextLines`) with 6.2 static/Alloc contract | host tests: string values/edge cases (empty, 1023/1024 truncation, split 128), memory ownership (`MemFree` for `*Alloc`), UTF-8 decoding, codepoint measure/draw; mock test for rotated mask vertex positions; `DrawTextPro` hardware probe in `native_text_layout` | done |
| S10-T0e | Render/window/file helpers: `LoadRenderTextureEx` (RGBA8 policy), `GetRenderWidth/Height` (RT vs screen), window flags/stubs (`IsWindow*`, `Set/ClearWindowState`, `ToggleFullscreen`, `GetWindowScaleDPI/Position`, `GetWindowHandle`, `SetWindowTitle/Icon(s)`, `Minimize/Maximize/Restore/ToggleBorderless`, monitor stubs, `WaitTime`), file/path helpers (`Load/SaveFileText`, `IsFileExtension`, `GetFile*`, `GetDirectoryPath`, `IsPath*`, `MakeDirectory`, `FileCopy/Move/Rename/Remove`) | host tests: pure path helpers, path table, RT size mock (`GetRenderWidth/Height` inside/outside texture mode), window flag transitions, `LoadRenderTextureEx` accepted/rejected format; hardware file ops roundtrip in example/template; `check_no_gl`/mock green | done |
| S10-T1 | Native extensions: `v2d_stats` (+ program/texture switch counters), `v2d_texture_get_stats`, `v2d_memory_stats`, `v2d_draw_sprites`, `v2d_atlas_create/add/finalize/count/entries/free`, `v2d_last_error`; drop duplicates (`v2d_flush`/`v2d_set_vblank_interval`/`v2d_audio_stats` exist; `v2d_log_set_callback` dropped for `SetTraceLogCallback`) | host tests: atlas packing/padding/overflow/finalize, `v2d_draw_sprites` vertex output + merge + order, stats field mapping + `last_error`; mock test: switch counters + stats after mock submit; no allocation in frame path | done |
| S10-T2 | Screenshot: `stb_image_write` vendored, `TakeScreenshot`/`v2d_screenshot`, `LoadImageFromScreen`, `v2d__gxm_read_screen_rgba` (display queue finish + VMD sync of front buffer, outside-frame contract, blocking cost logged) | hardware screenshot PNG is 960×544 and pixel probes match (fetched and checked); `LoadImageFromScreen` pixels match; blocking µs logged; drop to v1.1 with absent note if readback proves unreliable | done |
| S10-T3 | Template project `templates/v2d_game` + CMake embedding fix (`V2D_SOURCE_DIR` replacing `CMAKE_SOURCE_DIR` inside v2d) | fresh copy builds a VPK with `-DV2D_DIR=<v2d>`; `check_vpk.py` 0 errors; root host/vita builds unaffected; template README/`sce_sys`/title ID `V2DT00001` present | done |
| S10-T4 | Example suite: 12 verbatim raylib 6.2 examples (table above) + `native_bunnymark`, `native_atlas`, `native_text_layout`; asset generator; sha256/source-change record | all examples build; verbatim sources (recorded hashes); no raylib binary assets; `check_vpk` clean; deviations recorded in `docs/api.md` | done |
| S10-T5 | Documentation: `docs/api.md` + `tools/check_api_docs.py`, README quickstart, `NOTICE`, `docs/design.md` updates | `check_api_docs.py` passes (every public function listed); links/commands valid; build/run instructions verified | done |
| S10-T6 | Compatibility audit: script/table comparing raylib 6.2 header with v2d after S10; implemented/absent/superset/deviations; counts recorded | audit table in `docs/api.md`; every remaining 6.2 function categorized; examples pass | done |
| S10-T7 | Verification: host tests for all new groups, GXM mock additions, `check_no_gl`, `check_vpk`, `check_api_docs`, hardware run of new/ported examples + template (logs, pixel probes, screenshot, bunnymark fps), regressions | all green; evidence noted in this file with device/fw/clocks/build id | done |

## Implementation order

1. **S10-T0a** (core helpers: collision/shapes/colour/random/mem) — unblocks rounded
   rect example, bunnymark randomness and most host tests.
2. **S10-T0e** (render/window/file helpers) — unblocks camera split-screen, screenshot
   path, file ops and `ExportImage` prerequisites.
3. **S10-T0d** (text extras) — unblocks text examples and docs.
4. **S10-T1** (extensions) — unblocks atlas/bunnymark native examples and stats docs.
5. **S10-T3** (CMake embedding fix + template) — do before packaging new examples;
   the `V2D_SOURCE_DIR` refactor is a prerequisite for the template.
6. **S10-T0b** (image core/generators/export) then **S10-T0c** (image drawing,
   deferrable).
7. **S10-T2** (screenshot/readback; optional).
8. **S10-T4** (verbatim + native examples).
9. **S10-T5** + **S10-T6** (api.md and audit; the check script makes completeness
   mechanical).
10. **S10-T7** (host/mock/hardware evidence and regressions).

## Exit criteria

- [x] T0 groups implemented and host-tested; exact 6.2 signatures; corrections
      applied (no `ColorReplace`/`ColorFromInt`; 6.2 omitted helpers added); absent
      list documented.
- [x] T1 extensions implemented/documented; stale duplicates removed; `v2d_stats`,
      `v2d_texture_get_stats`, `v2d_memory_stats`, `v2d_draw_sprites`, atlas,
      `v2d_last_error` tested on host (+ switch counters in the mock).
- [x] Screenshot (T2) verified on hardware or explicitly deferred to v1.1 with note.
- [x] Template project builds an installable VPK from a fresh copy without editing
      v2d; root CMake builds unaffected by the embedding refactor.
- [x] 12 verbatim raylib 6.2 examples + 3 native examples build; hardware run
      evidence recorded (or unverified items listed).
- [x] `docs/api.md` complete (`check_api_docs.py` passes), quickstart/NOTICE/design
      updated, compatibility audit table present with counts and deviations.
- [x] Full host test + GXM mock suites green; `check_no_gl.sh`, `check_vpk.py` pass.

## Review findings applied (2026-12-25)

1. **raylib 6.2 header/source audit.** T0 listed two functions that do not exist in
   6.2 (`ColorReplace`, `ColorFromInt`) and missed verified 2D helpers:
   `GetCollisionRec`, five `GetSplinePoint*`, `GetCameraMatrix2D`, `GetColor`,
   `SetRandomSeed`/`GetRandomValue`/`LoadRandomSequence`/`UnloadRandomSequence`,
   `MemAlloc`/`MemRealloc`/`MemFree`, codepoint/UTF-8/glyph queries
   (`GetCodepoint*`, `CodepointToUTF8`, `LoadUTF8`/`UnloadUTF8`,
   `LoadCodepoints`/`UnloadCodepoints`, `MeasureTextCodepoints`, `GetGlyphIndex/Info/
   AtlasRec`), `GetTextBetween`, `LoadTextLines`/`UnloadTextLines`, image
   `ImageDrawImage*`/`GenImage*`/`UpdateTexture*`/`LoadImageFromTexture`/
   `GetPixelColor`/`SetPixelColor`/`GetPixelDataSize`/`ExportImage*`, window/monitor
   stubs (`GetWindowScaleDPI` is required by `core_2d_camera_split_screen`), and
   file/path helpers. `DrawRectangleRoundedLines` is the 4-arg 6.2 signature (no
   `thick`); `TextReplaceBetweenAlloc` exists in 6.2. All corrections are in the
   T0 lists above; deferred items are explicitly listed with reasons.
2. **T1 de-duplicated and pinned.** `v2d_flush`, `v2d_set_vblank_interval` and
   `v2d_audio_stats` already exist (S01/S02/S08) and were verified in `v2d.h`/sources;
   `SetTraceLogCallback`/`SetTraceLogLevel` are already implemented, so
   `v2d_log_set_callback` is dropped. Added `v2d_texture_get_stats` (design §4.3
   referenced it). Pinned exact structs/signatures for `V2dStats`, `V2dTextureStats`,
   `V2dMemoryStats`, `V2dSprite`, `V2dAtlas*`, `v2d_last_error`, with counter sources
   verified (`V2dGfxStats`, `V2dGfxTextureStats`, font/pool/audio stats; switch
   counters must be added in the gfx state cache).
3. **Image format and mip policy pinned.** Only the 7 8-bit uncompressed pixel formats
   are supported by image ops/`ImageFormat`; uploads remain RGBA8; 16/32-bit and
   compressed formats warn and are left unchanged; `ImageFromChannel` returns
   GRAYSCALE; `ImageMipmaps`/`GenTextureMipmaps` are documented no-ops because v2d
   generates mips at texture upload; `ImageDrawText*`/`ImageText*`/`GenImageText`/
   `GenImageFontAtlas`/`LoadFontData`/`LoadFontFromImage`/`LoadImageRaw`/
   `LoadImageAnim*` are deferred/absent (S06 frees CPU glyph pages).
4. **Text memory contract pinned from 6.2 `rtext.c`.** Static 1024-byte buffers /
   128 splits for the non-Alloc helpers; `*Alloc` variants allocate with `MemAlloc`
   (calloc-style) and are freed with `MemFree`; added `MemAlloc`/`MemRealloc`/
   `MemFree` to raylib.h. `GetGlyphInfo`/`GetGlyphAtlasRec` document the page-0 /
   no-CPU-bitmap limitation. `DrawTextPro` uses rotated mask quads on the existing
   `mask` program (no new shader) with mock + hardware probes.
5. **Screenshot made concrete (T2).** Use raylib 6.2 `TakeScreenshot(const char
   *fileName)` plus `v2d_screenshot` alias and `LoadImageFromScreen`; vendor
   `stb_image_write.h` at the pinned stb commit; readback via
   `sceGxmDisplayQueueFinish()` + `sceKernelSyncVMDomain` on the front display buffer
   (the same sync already used in the shutdown probe), called outside a frame;
   relative paths under `v2d_user_dir()`; blocking cost logged; escape hatch to v1.1
   if readback is unreliable.
6. **Template blocker identified (T3).** v2d CMake uses `${CMAKE_SOURCE_DIR}`
   throughout (`src/CMakeLists.txt`, examples, generated font, git rev), which breaks
   `add_subdirectory()` from `templates/v2d_game`. Add `V2D_SOURCE_DIR` (default
   `${CMAKE_CURRENT_SOURCE_DIR}`) and replace internal uses; template sets its own
   Vita compile flags because directory-scoped options do not propagate upward;
   pin `V2D_DIR` default, `sce_sys`, title ID `V2DT00001`, and a fresh-copy VPK check.
7. **Example suite audited and pinned (T4).** Verified against raylib 6.2 sources:
   14 examples already use only implemented symbols; pinned 12 verbatim examples with
   per-example required APIs (`GetWindowScaleDPI`, rounded rect, `TextSplit`) and
   asset substitution (`resources/...` via `APP_FILES`, our fixtures/generated PNGs,
   never raylib binary assets); added `GetRandomValue`/`SetRandomSeed` to T0a for
   bunnymark. Native examples reduced to `native_bunnymark`, `native_atlas`,
   `native_text_layout`; spritesheet/music-player coverage reuses existing
   `textures_sprite_animation` and `audio_music_stream`.
8. **Scope split.** T0 is ~150–200 functions; split into T0a–T0e with a fixed
   implementation order. T0c (image drawing primitives) is the largest low-risk block
   and may slip to S11 with the absent table updated instead of blocking T5–T7.
   Deferred list is explicit so `docs/api.md` and the audit stay consistent.
9. **Verification made checkable.** `tools/check_api_docs.py` (header → api.md
   completeness) and `tools/audit_raylib.py` (6.2 header comparison) make T5/T6
   objective; `docs/design.md` §4.3/§12/D-043 updated to match the pinned APIs
   (dropped `v2d_log_set_callback`, clarified `v2d_flush`, added texture stats and
   error-string contract).

## Lessons and recipes

- LL-NNN entries (raylib 6.2 helper audit corrections, image pixel-format policy,
  text static/Alloc contract, CMake embedding/template pattern, screenshot readback
  sequence, example compatibility audit) in `docs/lessons-learned.md`.
- Recipes: `raylib-62-helper-surface-and-image-formats.md`,
  `vita-template-and-cmake-embedding.md`, `vita-screenshot-readback.md`;
  update `docs/recipes/README.md`.
- `docs/skill/psvitadeveloper/SKILL.md` Sprint 10 section (CMake embedding, display
  readback, raylib-compat auditing).

## Notes

- S10-T0 was added after the 2026-12-25 raylib 6.2 compatibility audit (LL-034,
  D-034). The review above verified the draft against the 6.2 tag header/sources.
  If an item needs design work (rounded-rect tessellation quality, spline segment
  counts, image formula edge cases), pin it with host tests against 6.2 formulas
  rather than approximating.
- Manual/unverified items: audio audibility unchanged (manual checklist from S09);
  screenshot pixel check is automated through PNG inspection; template hardware
  launch is optional evidence (build/VPK check is the acceptance).

## Notes

### Deviations and implementation decisions

1. **Image drawing primitives (T0c) were completed** in `src/core/v2d_image_draw.c`
   (all listed `ImageDraw*` functions except the deferred text-in-image APIs), so no
   T0 block slipped to S11.
2. **`raylib_shapes_rounded_rectangle_drawing` was replaced by `shapes_logo_raylib`**
   in the verbatim example set: that example uses `raygui.h` and `rlgl`/`GetShapesTexture`
   (raylib-internal immediate-mode calls), which cannot compile unchanged against
   v2d's fixed pipeline. Rounded rectangles are covered by host tests and v2d's own
   examples (`templates/v2d_game`, `native_text_layout` draws with `DrawRectangleRounded`
   in the template).
3. **Relative path policy (new, D-044):** read APIs resolve relative paths to
   `app0:<path>` (so verbatim raylib examples using `resources/...` load from the VPK),
   write APIs resolve relative paths under `ux0:data/<TITLE_ID>/`; device paths
   (`app0:`, `ux0:`, ...) pass verbatim. `v2d_path_is_relative()` in the VITA file layer:
   `LoadFileData`/`FileExists`/`DirectoryExists`/`GetFileLength` resolve reads;
   `SaveFileData`/`MakeDirectory`/`FileRemove`/`FileRename`/`FileCopy`/`FileMove` resolve
   writes. `TakeScreenshot` follows the same write rule.
4. **`GetShapesTexture*`/`SetShapesTexture` stay absent** (fixed solid pipeline, no
   shape texture); `raygui`/`rlgl` calls are out of scope.
5. **Examples licence/assets:** sources copied verbatim from the raylib 6.2 tag (zlib/
   libpng headers kept); no raylib binary resources are redistributed. `resources/...`
   names in the examples are satisfied with v2d fixtures and `tools/gen_example_assets.py`
   generated PNGs via `APP_FILES` (`sound.wav`, `target.ogg`, `country.mp3`,
   `raylib_logo.png`). `include/raymath.h` is a tiny v2d header that includes
   `raylib.h` so examples including `"raymath.h"` do not pick up the VitaSDK raymath
   header (duplicate `Vector2`/`Vector3`/`Matrix` definitions).
6. **Template title/data directory:** `GAME_TITLE_ID` in `templates/v2d_game/CMakeLists.txt`
   feeds both `v2d_add_vpk(TITLEID ...)` and the `V2D_TITLE_ID` compile definition
   (`V2D_TITLE_ID` is now `#ifndef`-guarded in `v2d_vita_internal.h`), so the VPK title
   ID, `ux0:data/<TITLE_ID>` writable directory and deploy log path agree. Default
   `VDGA00001` (4 letters + 5 digits; `V2DT00001` failed `check_vpk.py`'s title-ID
   format warning).
7. **Console FPS-counter overlay:** pixel `(10,10)` on the test console is covered by a
   user-enabled PS Vita plugin overlay (identical `(5..88,5..24)` black box in
   untouched `hello_clear`); it is written into the display buffer and therefore appears
   in screenshots/readback. Verification probes `(0,0)`, `(480,272)`, `(700,400)` etc.
   outside the overlay. No v2d rendering issue.
8. **Screenshot readback probes:** `native_text_layout` readback logged
   `center=(0,128,255,255)` (drawn blue quad) and `bg=(18,20,30,255)` at `(0,0)`,
   matching the PNG fetched over FTP (960×544, RGBA8); framing around the display queue
   finish + VMD sync works outside a frame.
9. **Host link stubs:** new host tests provide `TraceLog`/`UnloadFileData`/`SaveFileData`/
   `GetFontDefault` stubs (same pattern as `test_image`/`test_text`); `test_helpers`
   covers collision-independent helper groups, `test_collision` and `test_image_ops`
   cover the rest (25 tests total, up from 22).

### Evidence

Device: PCH-1000 (`model=0x10000`), firmware 3.70, clocks arm=333 / bus=222 / gpu=0 /
xbar=111 MHz; build `v2d 0.1.0 (v2d-9b8ff60-20261225T203150Z)` (template build
`v2d-9b8ff60-20261225T204517Z`).

**Host / static checks**
- `ctest --preset host`: **25/25 passed** — added `test_collision` (11 collision
  functions + boundary cases), `test_helpers` (spline points, rounded rect/bezier/
  dashed batches, colour ops, PRNG determinism/sequence, `Mem*`, path/text/UTF-8/
  codepoint helpers, glyph queries, atlas packing/overflow/finalize, `v2d_draw_sprites`
  vertex output/order/merge, `v2d_last_error`), `test_image_ops` (pixel-format table
  round-trips, format conversion policy, crop/resize/flip/rotate/colour/alpha/mask/
  premultiply, generators, PNG export/import roundtrip, all `ImageDraw*` primitives).
- `tools/check_api_docs.py`: `ok (431 public functions documented)`.
- `tools/audit_raylib.py <raylib 6.2 header>`: raylib 619 functions; v2d 408 raylib
  functions (384 shared + 24 superset); absent 235 (3D/shaders/VR 101, desktop/mouse/
  window-manager 51, audio streams/wave editing 29, font-data/text-in-image 17, image
  animations/filters/hashing 14, other 2D/file extras 23).
- `scripts/check_no_gl.sh` OK; `scripts/check_vpk.py` 0 errors / 0 warnings for all 15
  new VPKs and the template VPK.
- All 430 declared public functions have definitions in `libv2d.a` (host + Vita).

**Template (T3)** — fresh copy `cp -r templates/v2d_game /tmp/v2dtpl2`, configured with
`-DV2D_DIR=<v2d> -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake`, built
without edits (exit 0), `check_vpk.py`: `TITLE_ID=VDGA00001 … 6 entries; 0 error(s),
0 warning(s)`; hardware run: `InitWindow(960, 544, "my v2d game")`, `CloseWindow:
frames=600 elapsed=9.989 s avg=60.07 fps`, `shutdown: complete`.

**Hardware examples**
- `native_text_layout` (300 frames): 60 fps steady (`frame=60…240 fps=60`), 900 draws/
  172512 vertices, text `1/197/1`; `measure text=52.0x32.0 codepoints=52.0x32.0 len=3`;
  readback `960x544 center=(0,128,255,255) bg=(18,20,30,255)`; `SCREENSHOT: saved
  [ux0:data/VITD00001/screenshot.png] (960x544)` (PNG fetched via FTP, decoded:
  `p(0,0)=(18,20,30,255)`, `p(480,272)=(0,128,255,255)`, `p(700,400)=(18,20,30,255)`);
  framebuffer `center=0xFFFF8000` (matches 0,128,255).
- `native_bunnymark` (600 frames, 5000 sprites): `frame=60..540 fps=57`, draws=3/frame,
  vertices ≈ 20k/frame, `textures=2 bytes=1054036`, `texture_switches=120 →
  program_switches=180` per 60 frames (clear+sprites+text); close `frames=600 elapsed=
  11.206 s avg=53.54 fps`; 5000 sprites at 57 fps on this unit.
- `native_atlas` (300 frames): `packed=16 finalized=16 count=16 entries=ok`, 60 fps
  (`CloseWindow: 300 frames 5.056 s avg=59.34 fps`), 16 sprites drawn via
  `v2d_draw_sprites` + `v2d_stats`.
- `raylib_core_basic_window` (verbatim): 800×450 request noted, 60.2 fps frames,
  clean visual/log; `raylib_text_words_alignment` (verbatim, uses `TextSplit` +
  `Lerp`/raymath.h): 60.3 fps; `raylib_audio_music_stream` (verbatim): relative
  `resources/country.mp3` loaded as `MUSIC: loaded type=4 rate=44100 ch=2 frames=22050
  compressed=9214 bytes`, mixer/decode threads `create_mask=0x20000/0x40000
  mask=0x20000/0x40000`, 30 fps target met (example sets 30 fps).
- `raylib_audio_music_stream` first run exposed the missing relative-path policy
  (`WARNING: MUSIC: [resources/country.mp3] failed to read file`) when the asset was
  packed in the VPK at `resources/country.mp3`; fixed by read→`app0:` resolution and
  re-run successfully.
- Source hashes of the 12 verbatim raylib examples (sha256):

```
e2a2f4b36906c43e83041f807c5e3774833c6b851ee5877d1592c08c9b7e0a0d raylib_audio_music_stream
2c3ef7c5fc4395f46b1332ac0d6dc829def704bc9c9dc9ddc4e5a464d350ae10 raylib_audio_sound_loading
44704baebfd7388f47efad0f4d0172cded7a9582d76d54a381ad20241268444f raylib_core_2d_camera_split_screen
1b5e1a73690ae073ca3edc162c510e031221b359016cbd2872a289a650cf3cf1 raylib_core_basic_window
7957d0b29798b9d0a6c47ea0ff5d34407bd6ec303b76723a92153939c34f8fdf raylib_core_input_keys
d970bb1b76f8f16866d14c860e928024e1543cc72b65014ea0cd0afb404a56c8 raylib_core_input_multitouch
687e2bf058ecd770eac026bed850736b42cddc9f334548ad9b20970f477b2645 raylib_core_render_texture
5b94802088a26a1c97fa8f6ac699a348dc885b16d5680968876f4f9c83eb6fc5 raylib_shapes_basic_shapes
5819a97fb300b74d3207f7039f5e3b7b83675c3d7177bb6a35f9440c362a88ee raylib_shapes_logo_raylib
67ddaca08912cf4a24e30dcbf7f925738d446a53a4a3b54cdef02a7ce39c2fff raylib_text_format_text
a7248c99991541f8c283e97a955cc1fbe41fd89c3b6d4245679804bee2e4868b raylib_textures_logo_raylib
f9a72a3599b3dcde22bb03d4a68446b3b23e218b317c451f7160b46cac944680 raylib_text_words_alignment
```
