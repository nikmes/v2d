# v2d API reference

v2d is a native **SceGxm** 2D game library for PS Vita homebrew. It exposes the 2D subset
of the **raylib 6.2** API (`include/raylib.h`) plus native extensions (`include/v2d.h`).
No OpenGL, GLES, EGL, vitaGL or SDL graphics is used or linked. The v2.0 public surface
and compatibility policy are frozen in [`api-stability.md`](api-stability.md).

## Quick start

```sh
# host tests
cmake --preset host && cmake --build --preset host && ctest --preset host

# Vita library + examples (VitaSDK in $VITASDK)
cmake --preset vita && cmake --build --preset vita

# build a VPK
python3 scripts/check_vpk.py build/vita/examples/hello_clear/v2d_hello.vpk

# deploy to a Vita running VitaCompanion (see scripts/deploy.sh --help)
./scripts/deploy.sh install --vpk build/vita/examples/hello_clear/v2d_hello.vpk
./scripts/deploy.sh --no-build --vpk build/vita/examples/hello_clear/v2d_hello.vpk
```

Start a new project from `templates/v2d_game`:

```sh
cp -r templates/v2d_game ~/my_game && cd ~/my_game
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake \
      -DV2D_DIR=/path/to/v2d
cmake --build build
```

The template produces `build/my_game.vpk` (title ID `VDGA00001` — set `GAME_TITLE_ID`
in `CMakeLists.txt`; it also sets the `V2D_TITLE_ID` compile definition for
`ux0:data/<TITLE_ID>`). Pack extra files with `v2d_add_vpk(... APP_FILES src assets/name)`.

**On console:** the user must supply their own `libshacccg.suprx` at
`ur0:data/external/libshacccg.suprx` or `ur0:data/libshacccg.suprx` (never bundled).
The first run compiles the fixed shader set and caches GXP files in
`ux0:data/<TITLE_ID>/shaders/`. Logs go to `ux0:data/<TITLE_ID>/log.txt` and stdout.

## Conventions and limits

- Rendering is **SceGxm only**; the shader family is fixed (`clear`, `solid`, `rgba`,
  `mask`, `effect`, `transition`, `grade` with 6 blend variants where applicable).
  Arbitrary user GLSL/Cg shaders and raylib `Shader` APIs are absent; the built-in 2D
  effects/transitions/grading are exposed through `v2d_effect_draw`,
  `v2d_transition_draw` and `v2d_grade_draw`.
- Screen is fixed **960×544** RGBA8 (stride 1024); `SetConfigFlags`/window-state calls
  track flags but resizing/hiding/fullscreen are no-ops logged once. `GetRenderWidth/
  Height` return the active render texture size inside `BeginTextureMode`, else 960×544.
- **Painter's order** is preserved; consecutive draws with the same state merge. No
  z-buffer or 3D.
- **Handles** (`Texture2D.id`, `Font.texture.id`, `Sound.stream.buffer`,
  `Music.stream.buffer`, `RenderTexture2D.id`) are opaque generation handles; stale
  handles are rejected without dereferencing freed GPU memory.
- **No allocation, locks or file I/O in the frame path**; the audio mixer never allocates
  or locks. Loading functions may allocate.
- **Paths:** `app0:` is read-only (use `app0:assets/...`); write to `v2d_user_dir()`
  (`ux0:data/<TITLE_ID>`). Device/absolute paths pass verbatim; **relative read paths
  resolve to `app0:<path>`** (so `resources/foo.png` loads from the VPK) and **relative
  write paths resolve under `ux0:data/<TITLE_ID>/`**.
- **Text:** only `.ttf`/`.otf` via stb_truetype; A8 glyph atlas pages (1024×1024, up to
  8 pages, packed at load). Missing glyphs render as `'?'`. Glyph queries and
  `GetGlyphAtlasRec` cover page 0 only; `GlyphInfo.image` is populated as GRAY_ALPHA
  `{255, coverage}` owned by the font (freed by `UnloadFont`) and is used by
  `ImageTextEx`/`ImageDrawText*`. `LoadFontData`/`UnloadFontData` take TTF bytes and
  return/consume GRAYSCALE glyph images (`FONT_DEFAULT`/`FONT_BITMAP` threshold 80/
  `FONT_SDF` image-only, default 95 codepoints from 32); `GenImageFontAtlas` returns a
  GRAY_ALPHA atlas with a 3×3 white block bottom-right (packMethod 0 row / 1 skyline);
  `LoadFontFromImage` scans an XNA key-colour grid and converts it to an A8 mask page
  (coloured glyph pixels flattened, offsets/advance 0, `baseSize = glyph height`);
  `GenImageText` copies raw text bytes into a GRAYSCALE image (not rendered text);
  `ExportFontAsCode` writes an uncompressed GRAYSCALE `FontAsCode exporter v1.0` header
  (data exchange artifact; not a v2d DrawText round-trip). String helpers use
  raylib's static 1024-byte buffers (128 splits for `TextSplit`) and are overwritten on
  the next call; `*Alloc` variants allocate with `MemAlloc` and must be freed with
  `MemFree` (`MemAlloc` zero-initialises). `TextFormat` uses one static buffer.
  Font atlas pages are A8 mask textures; drawing `Font.texture` through
  `DrawTexturePro`/`DrawTexture*` selects the mask program automatically and applies
  the tint (raylib's font atlas is RGBA and drawable the same way).
- **Images:** loads PNG/JPEG/BMP/GIF/TGA/PSD into RGBA8. Image operations support the
  7 8-bit uncompressed pixel formats (`GRAYSCALE`, `GRAY_ALPHA`, `R5G6B5`, `R8G8B8`,
  `R5G5B5A1`, `R4G4B4A4`, `R8G8B8A8`); 16/32-bit float and compressed formats are
  rejected by `ImageFormat` with a warning. Textures always upload RGBA8 with a generated
  mip chain (`ImageMipmaps`/`GenTextureMipmaps` are no-ops). `LoadRenderTextureEx`
  accepts RGBA8 only (other formats warn and return an empty RT).
- **Image gaps (S14):** `LoadImageRaw` supports the 7 8-bit uncompressed formats
  (headerSize offset; unsupported 16/32-bit/compressed rejected with empty image);
  `LoadImageAnim`/`LoadImageAnimFromMemory` flatten GIF frames as RGBA8 via
  `stbi_load_gif_from_memory` (non-GIF -> 1 frame); `LoadTextureCubemap` accepts
  vertical/horizontal lines, 3×4 / 4×3 crosses and 2:1 panorama and uploads a GXM cube
  texture (square POT face required, 1 mip, face order +X,-X,+Y,-Y,+Z,-Z, 2 KiB face
  stride for faces >=16 px; cube handles are not drawable via `DrawTexture*` — cubemap
  sampling needs shaders); `ImageBlurGaussian` (premultiply + 3 box passes, blurSize
  clamped to the smaller dimension), `ImageKernelConvolution` (square kernel, edge
  repeat) and `ImageDither` (Floyd–Steinberg into R5G6B5/R5G5B5A1/R4G4B4A4; unsupported
  bpp combinations leave the image unchanged) follow raylib 6.5-dev; `ExportImageAsCode`
  writes `ImageAsCode exporter v1.0` text via `SaveFileText`.
- **Shapes texture:** `GetShapesTexture` defaults to a lazily created 1×1 white RGBA8
  texture with rec `{0,0,1,1}`; `SetShapesTexture` resets on id 0 / zero rec / stale
  handle; a custom shape texture routes shapes through the textured program (mask
  program when the handle is a font page) with the rec mapped across each primitive's
  bounding box; the default keeps the solid fast path.
- **PNG export / screenshots:** PNG only (`stb_image_write`). `TakeScreenshot(file)` and
  `v2d_screenshot(file)` read back the front display buffer (blocking: display queue
  finish + VMD sync; call between `EndDrawing` and the next `BeginDrawing`, max 2 frames
  wait). Relative names are written under `v2d_user_dir()`. `LoadImageFromScreen`
  returns the same readback as a 960×544 RGBA8 image.
- **Audio:** 48 kHz stereo S16 `sceAudioOut` output; software 32-voice mixer on a pinned
  USER_1 thread (`0x20000`); music decode thread on USER_2 (`0x40000`). `Sound` and
  `Music` store native S16 mono/stereo at the source rate (resampled in the mixer).
  Decoders: WAV (`dr_wav`), OGG (`stb_vorbis`), MP3 (`dr_mp3` with `DR_MP3_NO_SIMD` for
  deterministic PCM), QOA (own frame reader); 8 music streams max, 64 KiB ring each,
  32 MiB compressed cap, mono/stereo only. `Music.looping` is a field synced by
  `UpdateMusicStream` (no `SetMusicLooping` in raylib 6.2). Up to 128 sound slots
  (16-bit generation handles); `LoadSoundAlias` creates an independent sound instance
  (own playing/paused/volume/pitch/pan state, 1 slot, own mixer voice) that shares the
  source's decoded PCM — the PCM is freed when the last reference (`UnloadSound` /
  `UnloadSoundAlias`, either order) unloads. **AudioStream** (push model) supports up to
  4 streams, 8/16/32-bit (U8/S16/F32) mono/stereo at any sample rate (resampled linearly
  to 48 kHz in the mixer), each with a power-of-two ring from the 4 MiB audio block sized
  `next_pow2(max(4 * chunk, 4096))` frames where `chunk` is
  `SetAudioStreamBufferSizeDefault` (default 1024; 48 kHz stereo default = 4096 frames
  = 16 KiB): `UpdateAudioStream` appends `min(frames, free)` native-format frames,
  `IsAudioStreamProcessed` is true when the ring has room for one chunk,
  `StopAudioStream` resets the ring/position and `PlayAudioStream` starts from frame 0
  with a 32-frame ramp; a starved playing stream outputs silence and counts an
  underrun (`V2dAudioStats.stream_underruns`). Output is fixed at the Vita MAIN-port rate
  48 kHz (the device rejects 44.1 kHz on MAIN, `0x80260008`); sources at other rates are
  resampled linearly in the mixer, so 44.1 kHz assets should be resampled to 48 kHz
  offline for best fidelity. `v2d_audio_stats()` reports `clipped` (output samples that
  saturated at full scale; summed voices are clamped, not normalised).
- **Audio gaps (S15):** `Wave` data layouts follow raylib: 8-bit unsigned, 16-bit signed,
  32-bit float, 1–2 channels. `WaveCopy` deep-copies, `WaveCrop` requires
  `0 <= initFrame < finalFrame <= frameCount` and keeps `finalFrame - initFrame` frames,
  `WaveFormat` converts 8/16/32-bit, 1/2 channels and sample rate (linear interpolation,
  `outFrames = ceil(frameCount * newRate / oldRate)`, raylib clamp/truncation: u8
  `v*127+128`, s16 `v*32767`, f32 clamped) and replaces the wave; `LoadWaveSamples`
  returns float normalized samples (`(u-128)/128`, `s/32768`, f32 as-is), freed by
  `UnloadWaveSamples`; `ExportWave` writes `.wav` (dr_wav: PCM 8/16, IEEE float 32) or
  `.raw` via `SaveFileData`; `ExportWaveAsCode` writes `WaveAsCode exporter v1.1` text via
  `SaveFileText`. `LoadSoundFromWave`/`IsWaveValid` remain S16-only. `UpdateSound` clamps
  `frameCount` to the sound's frame count, stops that sound synchronously (mixer ack) and
  copies S16 frames into the shared PCM group (aliases see the new data); format and
  frame count are unchanged. `SetAudioPoolSize` is accepted and ignored: the 4 MiB audio
  block is fixed at init (raylib 6.5-dev documents it as a no-op off PSP). Stream
  `SetAudioStreamCallback` makes the mixer thread call `cb(buffer, frames)` in the stream's
  native format/channels (≤512 frames per call, filling the ring) instead of ring pushes;
  `cb == NULL` resumes ring playback. The callback runs on the audio mixer thread and must
  not allocate, lock, block or log. Source processor chains
  (`Attach/DetachAudioStreamProcessor`, up to 8 per source) accept `AudioStream`, `Music`
  and `Sound` stream handles (resolved through their tagged handles), run in attach order
  on a float32 stereo L/R buffer (≤512 frames) after format/rate conversion and before
  volume/pan, and are applied on the mixer thread; mixed processors
  (`Attach/DetachAudioMixedProcessor`, up to 8) run on the final float32 stereo mix before
  S16 clamping. Detach removes all matching entries and waits for a mixer ack before
  returning; processor chains are cleared when their slot is unloaded. With no processors
  and all-S16 streams the direct mixer fast path is retained unchanged. FLAC/XM/MOD remain
  absent.
- **Core/file/system gaps (S16):** `File`/`FilePathList` structures match raylib
  (`FilePathList { count; paths; }`); callback types `LoadFileDataCallback`,
  `SaveFileDataCallback`, `LoadFileTextCallback`, `SaveFileTextCallback`. Data utilities:
  `ComputeCRC32` (IEEE), `ComputeMD5`/`ComputeSHA1`/`ComputeSHA256` return static
  `unsigned int[4/5/8]` words matching raylib's layout (overwritten on each call; NULL
  input with size > 0 logs and returns zeroed words); `CompressData`/`DecompressData` use
  raw DEFLATE via vendored `sdefl`/`sinfl` (quality 8, `MemAlloc` output freed with
  `MemFree`, decompression cap 64 MiB, empty/null input rejected; raw DEFLATE has no
  checksum, so malformed input may decode to partial/zero output); `EncodeDataBase64` (`outputSize` includes the trailing
  NUL) and `DecodeDataBase64` follow raylib's padding/table rules; `ExportDataAsCode`
  writes `DataAsCode exporter v1.0` via `SaveFileText` (name uppercase, `. - ? ! +` → `_`,
  20 bytes/line, empty data rejected). File text/name helpers: `UnloadFileText` frees with
  `MemFree`; `FileTextFindIndex`/`FileTextReplace` operate through `FileExists`/
  `LoadFileText`/`SaveFileText`; `IsFileNameValid` matches raylib (NULL/empty → true
  quirk); `IsFileHidden` checks a leading dot on the basename; `GetPrevDirectoryPath`
  matches raylib with a 1024-byte static buffer; `GetApplicationDirectory()` returns
  `"app0:/"`; `GetFileModTime` converts `sceIoGetstat` `st_mtime` (`SceDateTime`, treated
  as UTC) to Unix seconds (0 on failure). **Virtual working directory:** Vita has no
  `chdir`; by default (no successful `ChangeDirectory`) relative reads resolve to
  `app0:<path>` and relative writes to `ux0:data/<TITLE>/<path>`. `GetWorkingDirectory()`
  returns the stored cwd or `"app0:/"`. `ChangeDirectory(path)` resolves relative paths
  against the current/default cwd, requires `DirectoryExists`, strips trailing separators
  (keeping `device:/` roots) and logs; failure returns -1 and leaves the cwd unchanged.
  Once set, all v2d file helpers resolve relative paths by joining the cwd and passing the
  result verbatim (explicit device paths are unaffected). **Callbacks:** the four
  `Set*Callback` setters (main-thread only) are consulted before built-in I/O when
  `fileName != NULL` (`NULL` restores built-in); `LoadFileData` zeroes `*dataSize` before
  calling; returned buffers are freed with `UnloadFileData`/`UnloadFileText`/`MemFree`
  (allocate with `MemAlloc`/malloc-compatible memory). **Directories:** `LoadDirectoryFiles`
  / `LoadDirectoryFilesEx` / `GetDirectoryFileCount` / `GetDirectoryFileCountEx` scan with
  newlib POSIX `opendir`/`readdir`; filters: `*.*` files+dirs, `FILES*` files only,
  `DIRS*` dirs only, custom `.ext;...` files matching `IsFileExtension`; NULL/empty filter
  behaves like raylib (all files, directories not listed but still recursed); recursion
  depth cap 16, path cap 1024; output paths use the caller's `basePath` prefix with
  normalized separator; allocations use `MemAlloc`/`MemFree`; missing directory warns and
  returns 0/`{0,NULL}`; `UnloadDirectoryFiles` frees entries and array. **Platform stubs:**
  `IsFileDropped` is always false, `LoadDroppedFiles` returns `{0,NULL}`,
  `UnloadDroppedFiles` is a no-op; `OpenURL` rejects a `'` with raylib's warning and logs
  that URL opening is unsupported on PS Vita; `SwapScreenBuffer` is a no-op (logged once)
  because `EndDrawing` performs the display submit/flip (manual frame control is not
  supported).
- **Window/input/desktop gaps (S17):** input helpers: `IsKeyPressedRepeat` is a
  deterministic core repeat flag (0.5 s delay, 0.1 s interval measured from input
  timestamps, frame-edge, released resets); `GetCharPressed` pops a 16-entry queue filled
  on key presses (`KEY_SPACE`→`' '`, `KEY_A..KEY_Z`→lowercase, digits; no repeats or
  control keys; returns 0 empty; no on-screen keyboard/IME); `GetKeyName` returns static
  lowercase names (`"space"`, `"a"`, `"left shift"`, `"kp 1"`, ...; `KEY_NULL`/unknown →
  `""`); `SetGamepadMappings` ignores mappings with one DEBUG log and returns 0;
  `SetGamepadVibration` clamps motors 0..1, ignores internal gamepad 0 (no actuator),
  maps paired gamepads 1..3 to `sceCtrlSetActuator` (left→large, right→small) and stops
  the motors after `duration` seconds checked in the input update (0 stops immediately).
  **Virtual mouse:** front touch index 0/1/2 maps to `MOUSE_BUTTON_LEFT`/`RIGHT`/`MIDDLE`
  (rear touch excluded); position follows front touch 0 in 960×544 screen coordinates and
  retains its last value when released (initial `{0,0}`; `SetMousePosition` resets
  current/previous); `GetMousePosition = (current + offset) * scale`, `GetMouseDelta =
  (current - previous) * scale`, mouse wheel is always 0; invalid button indices return
  false. Cursor state defaults visible/unlocked; `Show/HideCursor`, `Enable/DisableCursor`
  toggle hidden/locked state, `IsCursorOnScreen` is true when the reported position is
  inside `0..959 × 0..543`, `SetMouseCursor` stores the enum (no visual cursor is drawn).
  **Clipboard:** in-process only (VitaSDK exposes no system clipboard): `SetClipboardText`
  caps at 64 KiB (truncates with warning), NULL/empty clears, `GetClipboardText` returns a
  stable pointer or `""`; `SetClipboardImage` accepts valid RGBA8 images up to 16 MiB and
  stores a deep copy, `GetClipboardImage` returns a deep copy (zero image when empty) that
  the caller frees with `UnloadImage`; main-thread only. **Gestures:** raylib `rgestures`
  state machine over the first two front touch points (normalized to 0..1, time from input
  timestamps): default enabled flags `0x3FF` (all gestures); `IsGestureDetected(g)` uses
  raylib's equality check `(enabled & current) == g`; `GetGestureDetected` returns
  `enabled & current`; TAP/DOUBLETAP/SWIPE clear on the next frame, DRAG/HOLD/PINCH persist
  until touch up; `GetGestureHoldDuration` is non-zero only while HOLD, drag/pinch
  vector+angle getters report current touch geometry; thresholds match raylib 6.5-dev
  (tap 0.3 s, hold 0.6 s, drag 0.3 s/0.005, swipe 0.015 & 0.2 force, pinch 0.005). **Window
  stubs:** `SetWindowSize/Position/MinSize/MaxSize/Monitor/Opacity` and
  `Enable/DisableEventWaiting` are no-ops on the fixed 960×544 display (one INFO log);
  `SetWindowFocused` clears `FLAG_WINDOW_UNFOCUSED`. Physical vibration on paired PS TV
  controllers and touch gestures/virtual mouse are manual hardware checklist items.
- **Input:** keyboard-equivalent `KEY_*`, gamepad 0 (internal pad) and PS TV pads, front
  touch and opt-in rear touch (`v2d_set_rear_touch(1)`). Mouse, gestures, cursors and
  clipboard are absent; dropped-file APIs are empty stubs (no Vita window drag-and-drop).
  Physical mapping: CROSS=KEY_SPACE,
  CIRCLE=KEY_BACKSPACE, SQUARE=KEY_Z, TRIANGLE=KEY_X, D-pad=arrows, L/R=KEY_Q/KEY_E,
  SELECT/START=KEY_TAB/KEY_ESCAPE, PSTV L2/R2/L3/R3=KEY_LEFT/RIGHT_SHIFT/CONTROL.
- **Threads:** main thread renders; audio mixer on USER_1; audio decode on USER_2.
  Pass the CPU affinity mask to `sceKernelCreateThread` (a dormant-thread
  `sceKernelChangeThreadCpuAffinityMask` is discarded at start — see LL-047).
- **Errors:** functions log and return `0`/`NULL`/`false`; `v2d_last_error()` returns the
  last error message (`const char*`, never NULL, empty initially).

## Compatibility with raylib 6.2

Audit: `python3 tools/audit_raylib.py <path/to/raylib-6.2/src/raylib.h>`.

Forward-looking tracking against **raylib 6.5-dev** (630 RLAPI functions; 6.5-dev adds
11 functions over 6.2 — 9 `PSP_*`, `SetAudioPoolSize`, `SetClipboardImage` — with no
removals or signature changes) lives in the generated
[`raylib-compat-ledger.md`](raylib-compat-ledger.md): 527 shared (523 exact signatures,
4 type-identical with only parameter-name differences), 103 absent, 24 superset helpers,
32 `v2d.h` extensions. Regenerate with `python3 tools/gen_compat_ledger.py`;
`scripts/check_release.sh` fails if it is stale.

- raylib 6.2 public functions: **619**
- v2d `include/raylib.h` functions: **551** (527 shared with 6.5-dev + 24 superset
  helpers: `Clamp`, `Lerp`, `Vector2*`, `GetTextureWidth/Height`); 525 are also in
  raylib 6.2 (`SetAudioPoolSize` and `SetClipboardImage` are 6.5-dev only)
- Deliberately absent: **94** (raylib 6.2, 3D/VR/automation only, categorized below) /
  **103** against raylib 6.5-dev (94 + 9 `PSP_*`)
- Native extensions: see the `v2d.h` table below.
- S25 adds the raylib-compatible **2D shader subset** (12 functions and 4 types in
  `include/raylib.h`); shader source is **Cg** for `SceShaccCg`, not GLSL.

### Deliberately absent raylib 6.2 functions

The 12 raylib shader functions that operate on the 2D subset are implemented (see
[Shaders](#shaders-2d-cg-subset)); the remaining 3D/VR/automation functions, the 9
`PSP_*` calls and 3D/shader/VR types (`Material`, `Mesh`, `Model`, `Camera3D`, ...)
are not declared.

**3D / shaders / VR / automation** (94): `BeginMode3D`, `BeginVrStereoMode`, `CheckCollisionBoxSphere`, `CheckCollisionBoxes`, `CheckCollisionSpheres`, `DrawBillboard`, `DrawBillboardPro`, `DrawBillboardRec`, `DrawBoundingBox`, `DrawCapsule`, `DrawCapsuleWires`, `DrawCircle3D`, `DrawCube`, `DrawCubeV`, `DrawCubeWires`, `DrawCubeWiresV`, `DrawCylinder`, `DrawCylinderEx`, `DrawCylinderWires`, `DrawCylinderWiresEx`, `DrawGrid`, `DrawLine3D`, `DrawMesh`, `DrawMeshInstanced`, `DrawModel`, `DrawModelEx`, `DrawModelWires`, `DrawModelWiresEx`, `DrawPlane`, `DrawPoint3D`, `DrawRay`, `DrawSphere`, `DrawSphereEx`, `DrawSphereWires`, `DrawTriangle3D`, `DrawTriangleStrip3D`, `EndMode3D`, `EndVrStereoMode`, `ExportAutomationEventList`, `ExportMesh`, `ExportMeshAsCode`, `GenMeshCone`, `GenMeshCube`, `GenMeshCubicmap`, `GenMeshCylinder`, `GenMeshHeightmap`, `GenMeshHemiSphere`, `GenMeshKnot`, `GenMeshPlane`, `GenMeshPoly`, `GenMeshSphere`, `GenMeshTangents`, `GenMeshTorus`, `GetCameraMatrix`, `GetMeshBoundingBox`, `GetModelBoundingBox`, `GetRayCollisionBox`, `GetRayCollisionMesh`, `GetRayCollisionQuad`, `GetRayCollisionSphere`, `GetRayCollisionTriangle`, `GetScreenToWorldRay`, `GetScreenToWorldRayEx`, `GetWorldToScreen`, `GetWorldToScreenEx`, `IsMaterialValid`, `IsModelAnimationValid`, `IsModelValid`, `LoadAutomationEventList`, `LoadMaterialDefault`, `LoadMaterials`, `LoadModel`, `LoadModelAnimations`, `LoadModelFromMesh`, `LoadVrStereoConfig`, `PlayAutomationEvent`, `SetAutomationEventBaseFrame`, `SetAutomationEventList`, `SetMaterialTexture`, `SetModelMeshMaterial`, `StartAutomationEventRecording`, `StopAutomationEventRecording`, `UnloadAutomationEventList`, `UnloadMaterial`, `UnloadMesh`, `UnloadModel`, `UnloadModelAnimations`, `UnloadVrStereoConfig`, `UpdateCamera`, `UpdateCameraPro`, `UpdateMeshBuffer`, `UpdateModelAnimation`, `UpdateModelAnimationEx`, `UploadMesh`
**PSP platform / renderer** (9, raylib 6.5-dev only): `PSP_ClearDepthRegion`, `PSP_FramebufferHash`, `PSP_GetResidencyStats`, `PSP_GetTextureFormat`, `PSP_LoadTextureCooked`, `PSP_SetDepthBias`, `PSP_SetTextureFormat`, `PSP_SetVsync`, `PSP_SinCos`
## Function reference (implemented)

Signatures are copied from `include/raylib.h`; semantics follow raylib 6.2 unless noted
above. Sections follow the header order.

### Window and frame

| Function | Signature |
|---|---|
| `InitWindow` | `void InitWindow(int width, int height, const char *title);` |
| `CloseWindow` | `void CloseWindow(void);` |
| `WindowShouldClose` | `bool WindowShouldClose(void);` |
| `IsWindowReady` | `bool IsWindowReady(void);` |
| `SetConfigFlags` | `void SetConfigFlags(unsigned int flags);` |
| `BeginDrawing` | `void BeginDrawing(void);` |
| `EndDrawing` | `void EndDrawing(void);` |
| `SwapScreenBuffer` | `void SwapScreenBuffer(void);` |
| `OpenURL` | `void OpenURL(const char *url);` |
| `ClearBackground` | `void ClearBackground(Color color);` |
| `SetTargetFPS` | `void SetTargetFPS(int fps);` |
| `GetFPS` | `int GetFPS(void);` |
| `GetFrameTime` | `float GetFrameTime(void);` |
| `GetTime` | `double GetTime(void);` |
| `GetScreenWidth` | `int GetScreenWidth(void);` |
| `GetScreenHeight` | `int GetScreenHeight(void);` |
### Logging

| Function | Signature |
|---|---|
| `TraceLog` | `void TraceLog(int logLevel, const char *text, ...);` |
| `SetTraceLogLevel` | `void SetTraceLogLevel(int logLevel);` |
| `SetTraceLogCallback` | `void SetTraceLogCallback(TraceLogCallback callback);` |
### Files

| Function | Signature |
|---|---|
| `LoadFileData` | `unsigned char * LoadFileData(const char *fileName, int *dataSize);` |
| `UnloadFileData` | `void UnloadFileData(unsigned char *data);` |
| `SaveFileData` | `bool SaveFileData(const char *fileName, const void *data, int dataSize);` |
| `ExportDataAsCode` | `bool ExportDataAsCode(const unsigned char *data, int dataSize, const char *fileName);` |
| `GetFileModTime` | `long GetFileModTime(const char *fileName);` |
| `SetLoadFileDataCallback` | `void SetLoadFileDataCallback(LoadFileDataCallback callback);` |
| `SetSaveFileDataCallback` | `void SetSaveFileDataCallback(SaveFileDataCallback callback);` |
| `SetLoadFileTextCallback` | `void SetLoadFileTextCallback(LoadFileTextCallback callback);` |
| `SetSaveFileTextCallback` | `void SetSaveFileTextCallback(SaveFileTextCallback callback);` |
| `FileExists` | `bool FileExists(const char *fileName);` |
| `DirectoryExists` | `bool DirectoryExists(const char *dirPath);` |
| `GetFileLength` | `int GetFileLength(const char *fileName);` |
### Math and colour helpers

| Function | Signature |
|---|---|
| `Clamp` | `float Clamp(float value, float min, float max);` |
| `Lerp` | `float Lerp(float start, float end, float amount);` |
| `Vector2Add` | `Vector2 Vector2Add(Vector2 v1, Vector2 v2);` |
| `Vector2AddValue` | `Vector2 Vector2AddValue(Vector2 v, float add);` |
| `Vector2Subtract` | `Vector2 Vector2Subtract(Vector2 v1, Vector2 v2);` |
| `Vector2SubtractValue` | `Vector2 Vector2SubtractValue(Vector2 v, float sub);` |
| `Vector2Length` | `float Vector2Length(Vector2 v);` |
| `Vector2LengthSqr` | `float Vector2LengthSqr(Vector2 v);` |
| `Vector2DotProduct` | `float Vector2DotProduct(Vector2 v1, Vector2 v2);` |
| `Vector2Distance` | `float Vector2Distance(Vector2 v1, Vector2 v2);` |
| `Vector2DistanceSqr` | `float Vector2DistanceSqr(Vector2 v1, Vector2 v2);` |
| `Vector2Scale` | `Vector2 Vector2Scale(Vector2 v, float scale);` |
| `Vector2Multiply` | `Vector2 Vector2Multiply(Vector2 v1, Vector2 v2);` |
| `Vector2Negate` | `Vector2 Vector2Negate(Vector2 v);` |
| `Vector2Divide` | `Vector2 Vector2Divide(Vector2 v1, Vector2 v2);` |
| `Vector2Normalize` | `Vector2 Vector2Normalize(Vector2 v);` |
| `Vector2Rotate` | `Vector2 Vector2Rotate(Vector2 v, float angle);` |
| `Vector2Lerp` | `Vector2 Vector2Lerp(Vector2 v1, Vector2 v2, float amount);` |
| `Vector2Min` | `Vector2 Vector2Min(Vector2 v1, Vector2 v2);` |
| `Vector2Max` | `Vector2 Vector2Max(Vector2 v1, Vector2 v2);` |
| `Vector2Invert` | `Vector2 Vector2Invert(Vector2 v);` |
| `Vector2MoveTowards` | `Vector2 Vector2MoveTowards(Vector2 v, Vector2 target, float maxDistance);` |
| `Fade` | `Color Fade(Color color, float alpha);` |
| `ColorAlpha` | `Color ColorAlpha(Color color, float alpha);` |
| `ColorBrightness` | `Color ColorBrightness(Color color, float factor);` |
| `ColorFromHSV` | `Color ColorFromHSV(float hue, float saturation, float value);` |
| `ColorToHSV` | `Vector3 ColorToHSV(Color color);` |
### Images and textures

| Function | Signature |
|---|---|
| `LoadImage` | `Image LoadImage(const char *fileName);` |
| `LoadImageFromMemory` | `Image LoadImageFromMemory(const char *fileType, const unsigned char *fileData, int dataSize);` |
| `LoadImageRaw` | `Image LoadImageRaw(const char *fileName, int width, int height, int format, int headerSize);` |
| `LoadImageAnim` | `Image LoadImageAnim(const char *fileName, int *frames);` |
| `LoadImageAnimFromMemory` | `Image LoadImageAnimFromMemory(const char *fileType, const unsigned char *fileData, int dataSize, int *frames);` |
| `UnloadImage` | `void UnloadImage(Image image);` |
| `IsImageValid` | `bool IsImageValid(Image image);` |
| `LoadTexture` | `Texture2D LoadTexture(const char *fileName);` |
| `LoadTextureFromImage` | `Texture2D LoadTextureFromImage(Image image);` |
| `LoadTextureCubemap` | `TextureCubemap LoadTextureCubemap(Image image, int layout);` |
| `UnloadTexture` | `void UnloadTexture(Texture2D texture);` |
| `IsTextureValid` | `bool IsTextureValid(Texture2D texture);` |
| `SetTextureFilter` | `void SetTextureFilter(Texture2D texture, int filter);` |
| `SetTextureWrap` | `void SetTextureWrap(Texture2D texture, int wrap);` |
| `GetTextureWidth` | `int GetTextureWidth(Texture2D texture);` |
| `GetTextureHeight` | `int GetTextureHeight(Texture2D texture);` |
| `DrawTexture` | `void DrawTexture(Texture2D texture, int posX, int posY, Color tint);` |
| `DrawTextureV` | `void DrawTextureV(Texture2D texture, Vector2 position, Color tint);` |
| `DrawTextureEx` | `void DrawTextureEx(Texture2D texture, Vector2 position, float rotation, float scale, Color tint);` |
| `DrawTextureRec` | `void DrawTextureRec(Texture2D texture, Rectangle source, Vector2 position, Color tint);` |
| `DrawTexturePro` | `void DrawTexturePro(Texture2D texture, Rectangle source, Rectangle dest, Vector2 origin, float rotation, Color tint);` |
| `DrawTextureNPatch` | `void DrawTextureNPatch(Texture2D texture, NPatchInfo nPatchInfo, Rectangle dest, Vector2 origin, float rotation, Color tint);` |
| `LoadRenderTexture` | `RenderTexture2D LoadRenderTexture(int width, int height);` |
| `UnloadRenderTexture` | `void UnloadRenderTexture(RenderTexture2D target);` |
| `IsRenderTextureValid` | `bool IsRenderTextureValid(RenderTexture2D target);` |
| `BeginTextureMode` | `void BeginTextureMode(RenderTexture2D target);` |
| `EndTextureMode` | `void EndTextureMode(void);` |
| `BeginBlendMode` | `void BeginBlendMode(int mode);` |
| `EndBlendMode` | `void EndBlendMode(void);` |
### Text and fonts

| Function | Signature |
|---|---|
| `GetFontDefault` | `Font GetFontDefault(void);` |
| `LoadFontData` | `GlyphInfo * LoadFontData(const unsigned char *fileData, int dataSize, int fontSize, const int *codepoints, int codepointCount, int type, int *glyphCount);` |
| `UnloadFontData` | `void UnloadFontData(GlyphInfo *glyphs, int glyphCount);` |
| `LoadFontFromImage` | `Font LoadFontFromImage(Image image, Color key, int firstChar);` |
| `GenImageFontAtlas` | `Image GenImageFontAtlas(const GlyphInfo *glyphs, Rectangle **glyphRecs, int glyphCount, int fontSize, int padding, int packMethod);` |
| `ExportFontAsCode` | `bool ExportFontAsCode(Font font, const char *fileName);` |
| `LoadFont` | `Font LoadFont(const char *fileName);` |
| `LoadFontEx` | `Font LoadFontEx(const char *fileName, int fontSize, const int *codepoints, int codepointCount);` |
| `LoadFontFromMemory` | `Font LoadFontFromMemory(const char *fileType, const unsigned char *fileData, int dataSize, int fontSize, const int *codepoints, int codepointCount);` |
| `UnloadFont` | `void UnloadFont(Font font);` |
| `IsFontValid` | `bool IsFontValid(Font font);` |
| `DrawFPS` | `void DrawFPS(int posX, int posY);` |
| `DrawText` | `void DrawText(const char *text, int posX, int posY, int fontSize, Color color);` |
| `DrawTextEx` | `void DrawTextEx(Font font, const char *text, Vector2 position, float fontSize, float spacing, Color tint);` |
| `DrawTextCodepoint` | `void DrawTextCodepoint(Font font, int codepoint, Vector2 position, float fontSize, Color tint);` |
| `MeasureText` | `int MeasureText(const char *text, int fontSize);` |
| `MeasureTextEx` | `Vector2 MeasureTextEx(Font font, const char *text, float fontSize, float spacing);` |
| `SetTextLineSpacing` | `void SetTextLineSpacing(int spacing);` |
| `TextFormat` | `const char * TextFormat(const char *text, ...);` |
### Clipboard and cursor

| Function | Signature |
|---|---|
| `SetClipboardText` | `void SetClipboardText(const char *text);` |
| `GetClipboardText` | `const char * GetClipboardText(void);` |
| `SetClipboardImage` | `bool SetClipboardImage(Image image);` |
| `GetClipboardImage` | `Image GetClipboardImage(void);` |
| `ShowCursor` | `void ShowCursor(void);` |
| `HideCursor` | `void HideCursor(void);` |
| `IsCursorHidden` | `bool IsCursorHidden(void);` |
| `EnableCursor` | `void EnableCursor(void);` |
| `DisableCursor` | `void DisableCursor(void);` |
| `IsCursorOnScreen` | `bool IsCursorOnScreen(void);` |

### Input: keyboard-equivalent keys, gamepad and touch

| Function | Signature |
|---|---|
| `IsKeyPressed` | `bool IsKeyPressed(int key);` |
| `IsKeyPressedRepeat` | `bool IsKeyPressedRepeat(int key);` |
| `IsKeyDown` | `bool IsKeyDown(int key);` |
| `IsKeyReleased` | `bool IsKeyReleased(int key);` |
| `IsKeyUp` | `bool IsKeyUp(int key);` |
| `GetKeyPressed` | `int GetKeyPressed(void);` |
| `GetCharPressed` | `int GetCharPressed(void);` |
| `GetKeyName` | `const char *GetKeyName(int key);` |
| `SetExitKey` | `void SetExitKey(int key);` |
| `PollInputEvents` | `void PollInputEvents(void);` |
| `IsGamepadAvailable` | `bool IsGamepadAvailable(int gamepad);` |
| `GetGamepadName` | `const char * GetGamepadName(int gamepad);` |
| `IsGamepadButtonPressed` | `bool IsGamepadButtonPressed(int gamepad, int button);` |
| `IsGamepadButtonDown` | `bool IsGamepadButtonDown(int gamepad, int button);` |
| `IsGamepadButtonReleased` | `bool IsGamepadButtonReleased(int gamepad, int button);` |
| `IsGamepadButtonUp` | `bool IsGamepadButtonUp(int gamepad, int button);` |
| `GetGamepadButtonPressed` | `int GetGamepadButtonPressed(void);` |
| `GetGamepadAxisCount` | `int GetGamepadAxisCount(int gamepad);` |
| `GetGamepadAxisMovement` | `float GetGamepadAxisMovement(int gamepad, int axis);` |
| `SetGamepadMappings` | `int SetGamepadMappings(const char *mappings);` |
| `SetGamepadVibration` | `void SetGamepadVibration(int gamepad, float leftMotor, float rightMotor, float duration);` |
| `IsMouseButtonPressed` | `bool IsMouseButtonPressed(int button);` |
| `IsMouseButtonDown` | `bool IsMouseButtonDown(int button);` |
| `IsMouseButtonReleased` | `bool IsMouseButtonReleased(int button);` |
| `IsMouseButtonUp` | `bool IsMouseButtonUp(int button);` |
| `GetMouseX` | `int GetMouseX(void);` |
| `GetMouseY` | `int GetMouseY(void);` |
| `GetMousePosition` | `Vector2 GetMousePosition(void);` |
| `GetMouseDelta` | `Vector2 GetMouseDelta(void);` |
| `SetMousePosition` | `void SetMousePosition(int x, int y);` |
| `SetMouseOffset` | `void SetMouseOffset(int offsetX, int offsetY);` |
| `SetMouseScale` | `void SetMouseScale(float scaleX, float scaleY);` |
| `GetMouseWheelMove` | `float GetMouseWheelMove(void);` |
| `GetMouseWheelMoveV` | `Vector2 GetMouseWheelMoveV(void);` |
| `SetMouseCursor` | `void SetMouseCursor(int cursor);` |
| `GetTouchX` | `int GetTouchX(void);` |
| `GetTouchY` | `int GetTouchY(void);` |
| `GetTouchPosition` | `Vector2 GetTouchPosition(int index);` |
| `GetTouchPointId` | `int GetTouchPointId(int index);` |
| `GetTouchPointCount` | `int GetTouchPointCount(void);` |
| `SetGesturesEnabled` | `void SetGesturesEnabled(unsigned int flags);` |
| `IsGestureDetected` | `bool IsGestureDetected(unsigned int gesture);` |
| `GetGestureDetected` | `int GetGestureDetected(void);` |
| `GetGestureHoldDuration` | `float GetGestureHoldDuration(void);` |
| `GetGestureDragVector` | `Vector2 GetGestureDragVector(void);` |
| `GetGestureDragAngle` | `float GetGestureDragAngle(void);` |
| `GetGesturePinchVector` | `Vector2 GetGesturePinchVector(void);` |
| `GetGesturePinchAngle` | `float GetGesturePinchAngle(void);` |
### Audio: device, waves and sounds

| Function | Signature |
|---|---|
| `InitAudioDevice` | `void InitAudioDevice(void);` |
| `CloseAudioDevice` | `void CloseAudioDevice(void);` |
| `IsAudioDeviceReady` | `bool IsAudioDeviceReady(void);` |
| `SetMasterVolume` | `void SetMasterVolume(float volume);` |
| `GetMasterVolume` | `float GetMasterVolume(void);` |
| `SetAudioPoolSize` | `void SetAudioPoolSize(unsigned int bytes);` |
| `LoadWave` | `Wave LoadWave(const char *fileName);` |
| `LoadWaveFromMemory` | `Wave LoadWaveFromMemory(const char *fileType, const unsigned char *fileData, int dataSize);` |
| `IsWaveValid` | `bool IsWaveValid(Wave wave);` |
| `UnloadWave` | `void UnloadWave(Wave wave);` |
| `WaveCopy` | `Wave WaveCopy(Wave wave);` |
| `WaveCrop` | `void WaveCrop(Wave *wave, int initFrame, int finalFrame);` |
| `WaveFormat` | `void WaveFormat(Wave *wave, int sampleRate, int sampleSize, int channels);` |
| `LoadWaveSamples` | `float *LoadWaveSamples(Wave wave);` |
| `UnloadWaveSamples` | `void UnloadWaveSamples(float *samples);` |
| `ExportWave` | `bool ExportWave(Wave wave, const char *fileName);` |
| `ExportWaveAsCode` | `bool ExportWaveAsCode(Wave wave, const char *fileName);` |
| `LoadSound` | `Sound LoadSound(const char *fileName);` |
| `LoadSoundFromWave` | `Sound LoadSoundFromWave(Wave wave);` |
| `IsSoundValid` | `bool IsSoundValid(Sound sound);` |
| `UnloadSound` | `void UnloadSound(Sound sound);` |
| `LoadSoundAlias` | `Sound LoadSoundAlias(Sound source);` |
| `UnloadSoundAlias` | `void UnloadSoundAlias(Sound alias);` |
| `PlaySound` | `void PlaySound(Sound sound);` |
| `StopSound` | `void StopSound(Sound sound);` |
| `PauseSound` | `void PauseSound(Sound sound);` |
| `ResumeSound` | `void ResumeSound(Sound sound);` |
| `IsSoundPlaying` | `bool IsSoundPlaying(Sound sound);` |
| `SetSoundVolume` | `void SetSoundVolume(Sound sound, float volume);` |
| `SetSoundPitch` | `void SetSoundPitch(Sound sound, float pitch);` |
| `SetSoundPan` | `void SetSoundPan(Sound sound, float pan);` |
| `UpdateSound` | `void UpdateSound(Sound sound, const void *data, int frameCount);` |
| `LoadMusicStream` | `Music LoadMusicStream(const char *fileName);` |
| `LoadMusicStreamFromMemory` | `Music LoadMusicStreamFromMemory(const char *fileType, const unsigned char *data, int dataSize);` |
| `IsMusicValid` | `bool IsMusicValid(Music music);` |
| `UnloadMusicStream` | `void UnloadMusicStream(Music music);` |
| `PlayMusicStream` | `void PlayMusicStream(Music music);` |
| `IsMusicStreamPlaying` | `bool IsMusicStreamPlaying(Music music);` |
| `UpdateMusicStream` | `void UpdateMusicStream(Music music);` |
| `StopMusicStream` | `void StopMusicStream(Music music);` |
| `PauseMusicStream` | `void PauseMusicStream(Music music);` |
| `ResumeMusicStream` | `void ResumeMusicStream(Music music);` |
| `SeekMusicStream` | `void SeekMusicStream(Music music, float position);` |
| `SetMusicVolume` | `void SetMusicVolume(Music music, float volume);` |
| `SetMusicPitch` | `void SetMusicPitch(Music music, float pitch);` |
| `SetMusicPan` | `void SetMusicPan(Music music, float pan);` |
| `GetMusicTimeLength` | `float GetMusicTimeLength(Music music);` |
| `GetMusicTimePlayed` | `float GetMusicTimePlayed(Music music);` |
| `LoadAudioStream` | `AudioStream LoadAudioStream(unsigned int sampleRate, unsigned int sampleSize, unsigned int channels);` |
| `IsAudioStreamValid` | `bool IsAudioStreamValid(AudioStream stream);` |
| `UnloadAudioStream` | `void UnloadAudioStream(AudioStream stream);` |
| `UpdateAudioStream` | `void UpdateAudioStream(AudioStream stream, const void *data, int frameCount);` |
| `IsAudioStreamProcessed` | `bool IsAudioStreamProcessed(AudioStream stream);` |
| `PlayAudioStream` | `void PlayAudioStream(AudioStream stream);` |
| `PauseAudioStream` | `void PauseAudioStream(AudioStream stream);` |
| `ResumeAudioStream` | `void ResumeAudioStream(AudioStream stream);` |
| `IsAudioStreamPlaying` | `bool IsAudioStreamPlaying(AudioStream stream);` |
| `StopAudioStream` | `void StopAudioStream(AudioStream stream);` |
| `SetAudioStreamVolume` | `void SetAudioStreamVolume(AudioStream stream, float volume);` |
| `SetAudioStreamPitch` | `void SetAudioStreamPitch(AudioStream stream, float pitch);` |
| `SetAudioStreamPan` | `void SetAudioStreamPan(AudioStream stream, float pan);` |
| `SetAudioStreamBufferSizeDefault` | `void SetAudioStreamBufferSizeDefault(int size);` |
| `SetAudioStreamCallback` | `void SetAudioStreamCallback(AudioStream stream, AudioCallback callback);` |
| `AttachAudioStreamProcessor` | `void AttachAudioStreamProcessor(AudioStream stream, AudioCallback processor);` |
| `DetachAudioStreamProcessor` | `void DetachAudioStreamProcessor(AudioStream stream, AudioCallback processor);` |
| `AttachAudioMixedProcessor` | `void AttachAudioMixedProcessor(AudioCallback processor);` |
| `DetachAudioMixedProcessor` | `void DetachAudioMixedProcessor(AudioCallback processor);` |
### Shapes

| Function | Signature |
|---|---|
| `DrawPixel` | `void DrawPixel(int posX, int posY, Color color);` |
| `DrawPixelV` | `void DrawPixelV(Vector2 position, Color color);` |
| `DrawLine` | `void DrawLine(int startPosX, int startPosY, int endPosX, int endPosY, Color color);` |
| `DrawLineV` | `void DrawLineV(Vector2 startPos, Vector2 endPos, Color color);` |
| `DrawLineEx` | `void DrawLineEx(Vector2 startPos, Vector2 endPos, float thick, Color color);` |
| `DrawLineStrip` | `void DrawLineStrip(const Vector2 *points, int pointCount, Color color);` |
| `DrawRectangle` | `void DrawRectangle(int posX, int posY, int width, int height, Color color);` |
| `DrawRectangleV` | `void DrawRectangleV(Vector2 position, Vector2 size, Color color);` |
| `DrawRectangleRec` | `void DrawRectangleRec(Rectangle rec, Color color);` |
| `DrawRectanglePro` | `void DrawRectanglePro(Rectangle rec, Vector2 origin, float rotation, Color color);` |
| `DrawRectangleGradientV` | `void DrawRectangleGradientV(int posX, int posY, int width, int height, Color top, Color bottom);` |
| `DrawRectangleGradientH` | `void DrawRectangleGradientH(int posX, int posY, int width, int height, Color left, Color right);` |
| `DrawRectangleGradientEx` | `void DrawRectangleGradientEx(Rectangle rec, Color col1, Color col2, Color col3, Color col4);` |
| `DrawRectangleLines` | `void DrawRectangleLines(int posX, int posY, int width, int height, Color color);` |
| `DrawRectangleLinesEx` | `void DrawRectangleLinesEx(Rectangle rec, float thick, Color color);` |
| `GetShapesTexture` | `Texture2D GetShapesTexture(void);` |
| `GetShapesTextureRectangle` | `Rectangle GetShapesTextureRectangle(void);` |
| `SetShapesTexture` | `void SetShapesTexture(Texture2D texture, Rectangle source);` |
| `DrawTriangle` | `void DrawTriangle(Vector2 v1, Vector2 v2, Vector2 v3, Color color);` |
| `DrawTriangleGradient` | `void DrawTriangleGradient(Vector2 v1, Vector2 v2, Vector2 v3, Color c1, Color c2, Color c3);` |
| `DrawTriangleLines` | `void DrawTriangleLines(Vector2 v1, Vector2 v2, Vector2 v3, Color color);` |
| `DrawTriangleLinesEx` | `void DrawTriangleLinesEx(Vector2 v1, Vector2 v2, Vector2 v3, float thick, Color color);` |
| `DrawTriangleFan` | `void DrawTriangleFan(const Vector2 *points, int pointCount, Color color);` |
| `DrawTriangleStrip` | `void DrawTriangleStrip(const Vector2 *points, int pointCount, Color color);` |
| `DrawPoly` | `void DrawPoly(Vector2 center, int sides, float radius, float rotation, Color color);` |
| `DrawPolyLines` | `void DrawPolyLines(Vector2 center, int sides, float radius, float rotation, Color color);` |
| `DrawPolyLinesEx` | `void DrawPolyLinesEx(Vector2 center, int sides, float radius, float rotation, float thick, Color color);` |
| `DrawCircle` | `void DrawCircle(int centerX, int centerY, float radius, Color color);` |
| `DrawCircleV` | `void DrawCircleV(Vector2 center, float radius, Color color);` |
| `DrawCircleGradient` | `void DrawCircleGradient(Vector2 center, float radius, Color inner, Color outer);` |
| `DrawCircleSector` | `void DrawCircleSector(Vector2 center, float radius, float startAngle, float endAngle, int segments, Color color);` |
| `DrawCircleSectorLines` | `void DrawCircleSectorLines(Vector2 center, float radius, float startAngle, float endAngle, int segments, Color color);` |
| `DrawCircleSectorLinesEx` | `void DrawCircleSectorLinesEx(Vector2 center, float radius, float startAngle, float endAngle, int segments, float thick, Color color);` |
| `DrawCircleLines` | `void DrawCircleLines(int centerX, int centerY, float radius, Color color);` |
| `DrawCircleLinesV` | `void DrawCircleLinesV(Vector2 center, float radius, Color color);` |
| `DrawCircleLinesEx` | `void DrawCircleLinesEx(Vector2 center, float radius, float thick, Color color);` |
| `DrawEllipse` | `void DrawEllipse(int centerX, int centerY, float radiusH, float radiusV, Color color);` |
| `DrawEllipseV` | `void DrawEllipseV(Vector2 center, float radiusH, float radiusV, Color color);` |
| `DrawEllipseLines` | `void DrawEllipseLines(int centerX, int centerY, float radiusH, float radiusV, Color color);` |
| `DrawEllipseLinesV` | `void DrawEllipseLinesV(Vector2 center, float radiusH, float radiusV, Color color);` |
| `DrawEllipseLinesEx` | `void DrawEllipseLinesEx(Vector2 center, float radiusH, float radiusV, float thick, Color color);` |
| `DrawRing` | `void DrawRing(Vector2 center, float innerRadius, float outerRadius, float startAngle, float endAngle, int segments, Color color);` |
| `DrawRingLines` | `void DrawRingLines(Vector2 center, float innerRadius, float outerRadius, float startAngle, float endAngle, int segments, Color color);` |
| `DrawRingLinesEx` | `void DrawRingLinesEx(Vector2 center, float innerRadius, float outerRadius, float startAngle, float endAngle, int segments, float thick, Color color);` |
### Scissor and camera

| Function | Signature |
|---|---|
| `BeginScissorMode` | `void BeginScissorMode(int x, int y, int width, int height);` |
| `EndScissorMode` | `void EndScissorMode(void);` |
| `BeginMode2D` | `void BeginMode2D(Camera2D camera);` |
| `EndMode2D` | `void EndMode2D(void);` |
| `GetWorldToScreen2D` | `Vector2 GetWorldToScreen2D(Vector2 position, Camera2D camera);` |
| `GetScreenToWorld2D` | `Vector2 GetScreenToWorld2D(Vector2 position, Camera2D camera);` |
### Collision

| Function | Signature |
|---|---|
| `CheckCollisionRecs` | `bool CheckCollisionRecs(Rectangle rec1, Rectangle rec2);` |
| `CheckCollisionCircles` | `bool CheckCollisionCircles(Vector2 center1, float radius1, Vector2 center2, float radius2);` |
| `CheckCollisionCircleRec` | `bool CheckCollisionCircleRec(Vector2 center, float radius, Rectangle rec);` |
| `CheckCollisionCircleLine` | `bool CheckCollisionCircleLine(Vector2 center, float radius, Vector2 p1, Vector2 p2);` |
| `CheckCollisionPointRec` | `bool CheckCollisionPointRec(Vector2 point, Rectangle rec);` |
| `CheckCollisionPointCircle` | `bool CheckCollisionPointCircle(Vector2 point, Vector2 center, float radius);` |
| `CheckCollisionPointTriangle` | `bool CheckCollisionPointTriangle(Vector2 point, Vector2 p1, Vector2 p2, Vector2 p3);` |
| `CheckCollisionPointLine` | `bool CheckCollisionPointLine(Vector2 point, Vector2 p1, Vector2 p2, int threshold);` |
| `CheckCollisionPointPoly` | `bool CheckCollisionPointPoly(Vector2 point, const Vector2 *points, int pointCount);` |
| `CheckCollisionLines` | `bool CheckCollisionLines(Vector2 startPos1, Vector2 endPos1, Vector2 startPos2, Vector2 endPos2, Vector2 *collisionPoint);` |
| `GetCollisionRec` | `Rectangle GetCollisionRec(Rectangle rec1, Rectangle rec2);` |
### Shapes extras

| Function | Signature |
|---|---|
| `DrawLineBezier` | `void DrawLineBezier(Vector2 startPos, Vector2 endPos, float thick, Color color);` |
| `DrawLineDashed` | `void DrawLineDashed(Vector2 startPos, Vector2 endPos, int dashSize, int spaceSize, Color color);` |
| `DrawRectangleRounded` | `void DrawRectangleRounded(Rectangle rec, float roundness, int segments, Color color);` |
| `DrawRectangleRoundedLines` | `void DrawRectangleRoundedLines(Rectangle rec, float roundness, int segments, Color color);` |
| `DrawRectangleRoundedLinesEx` | `void DrawRectangleRoundedLinesEx(Rectangle rec, float roundness, int segments, float thick, Color color);` |
| `DrawSplineLinear` | `void DrawSplineLinear(const Vector2 *points, int pointCount, float thick, Color color);` |
| `DrawSplineBasis` | `void DrawSplineBasis(const Vector2 *points, int pointCount, float thick, Color color);` |
| `DrawSplineCatmullRom` | `void DrawSplineCatmullRom(const Vector2 *points, int pointCount, float thick, Color color);` |
| `DrawSplineBezierQuadratic` | `void DrawSplineBezierQuadratic(const Vector2 *points, int pointCount, float thick, Color color);` |
| `DrawSplineBezierCubic` | `void DrawSplineBezierCubic(const Vector2 *points, int pointCount, float thick, Color color);` |
| `DrawSplineSegmentLinear` | `void DrawSplineSegmentLinear(Vector2 p1, Vector2 p2, float thick, Color color);` |
| `DrawSplineSegmentBasis` | `void DrawSplineSegmentBasis(Vector2 p1, Vector2 p2, Vector2 p3, Vector2 p4, float thick, Color color);` |
| `DrawSplineSegmentCatmullRom` | `void DrawSplineSegmentCatmullRom(Vector2 p1, Vector2 p2, Vector2 p3, Vector2 p4, float thick, Color color);` |
| `DrawSplineSegmentBezierQuadratic` | `void DrawSplineSegmentBezierQuadratic(Vector2 p1, Vector2 c2, Vector2 p3, float thick, Color color);` |
| `DrawSplineSegmentBezierCubic` | `void DrawSplineSegmentBezierCubic(Vector2 p1, Vector2 c2, Vector2 c3, Vector2 p4, float thick, Color color);` |
| `GetSplinePointLinear` | `Vector2 GetSplinePointLinear(Vector2 startPos, Vector2 endPos, float t);` |
| `GetSplinePointBasis` | `Vector2 GetSplinePointBasis(Vector2 p1, Vector2 p2, Vector2 p3, Vector2 p4, float t);` |
| `GetSplinePointCatmullRom` | `Vector2 GetSplinePointCatmullRom(Vector2 p1, Vector2 p2, Vector2 p3, Vector2 p4, float t);` |
| `GetSplinePointBezierQuadratic` | `Vector2 GetSplinePointBezierQuadratic(Vector2 p1, Vector2 c2, Vector2 p3, float t);` |
| `GetSplinePointBezierCubic` | `Vector2 GetSplinePointBezierCubic(Vector2 p1, Vector2 c2, Vector2 c3, Vector2 p4, float t);` |
### Colour / camera / random / memory

| Function | Signature |
|---|---|
| `ColorNormalize` | `Vector4 ColorNormalize(Color color);` |
| `ColorContrast` | `Color ColorContrast(Color color, float contrast);` |
| `ColorTint` | `Color ColorTint(Color color, Color tint);` |
| `ColorIsEqual` | `bool ColorIsEqual(Color col1, Color col2);` |
| `ColorToInt` | `int ColorToInt(Color color);` |
| `ColorLerp` | `Color ColorLerp(Color color1, Color color2, float factor);` |
| `ColorAlphaBlend` | `Color ColorAlphaBlend(Color dst, Color src, Color tint);` |
| `ColorFromNormalized` | `Color ColorFromNormalized(Vector4 normalized);` |
| `GetColor` | `Color GetColor(unsigned int hexValue);` |
| `GetCameraMatrix2D` | `Matrix GetCameraMatrix2D(Camera2D camera);` |
| `SetRandomSeed` | `void SetRandomSeed(unsigned int seed);` |
| `GetRandomValue` | `int GetRandomValue(int min, int max);` |
| `LoadRandomSequence` | `int * LoadRandomSequence(unsigned int count, int min, int max);` |
| `UnloadRandomSequence` | `void UnloadRandomSequence(int *sequence);` |
| `MemAlloc` | `void * MemAlloc(unsigned int size);` |
| `MemRealloc` | `void * MemRealloc(void *ptr, unsigned int size);` |
| `MemFree` | `void MemFree(void *ptr);` |
### Text extras

| Function | Signature |
|---|---|
| `DrawTextPro` | `void DrawTextPro(Font font, const char *text, Vector2 position, Vector2 origin, float rotation, float fontSize, float spacing, Color tint);` |
| `DrawTextCodepoints` | `void DrawTextCodepoints(Font font, const int *codepoints, int codepointCount, Vector2 position, float fontSize, float spacing, Color tint);` |
| `MeasureTextCodepoints` | `Vector2 MeasureTextCodepoints(Font font, const int *codepoints, int length, float fontSize, float spacing);` |
| `TextLength` | `unsigned int TextLength(const char *text);` |
| `TextCopy` | `int TextCopy(char *dst, const char *src);` |
| `TextSubtext` | `const char * TextSubtext(const char *text, int position, int length);` |
| `TextFindIndex` | `int TextFindIndex(const char *text, const char *search);` |
| `TextIsEqual` | `bool TextIsEqual(const char *text1, const char *text2);` |
| `TextToUpper` | `char * TextToUpper(const char *text);` |
| `TextToLower` | `char * TextToLower(const char *text);` |
| `TextToPascal` | `char * TextToPascal(const char *text);` |
| `TextToCamel` | `char * TextToCamel(const char *text);` |
| `TextToSnake` | `char * TextToSnake(const char *text);` |
| `TextToInteger` | `int TextToInteger(const char *text);` |
| `TextToFloat` | `float TextToFloat(const char *text);` |
| `TextReplace` | `char * TextReplace(const char *text, const char *search, const char *replacement);` |
| `TextReplaceAlloc` | `char * TextReplaceAlloc(const char *text, const char *search, const char *replacement);` |
| `TextReplaceBetween` | `char * TextReplaceBetween(const char *text, const char *begin, const char *end, const char *replacement);` |
| `TextReplaceBetweenAlloc` | `char * TextReplaceBetweenAlloc(const char *text, const char *begin, const char *end, const char *replacement);` |
| `TextInsert` | `char * TextInsert(const char *text, const char *insert, int position);` |
| `TextInsertAlloc` | `char * TextInsertAlloc(const char *text, const char *insert, int position);` |
| `TextJoin` | `char * TextJoin(char **textList, int count, const char *delimiter);` |
| `TextSplit` | `char ** TextSplit(const char *text, char delimiter, int *count);` |
| `TextAppend` | `void TextAppend(char *text, const char *append, int *position);` |
| `TextRemoveSpaces` | `const char * TextRemoveSpaces(const char *text);` |
| `GetTextBetween` | `char * GetTextBetween(const char *text, const char *begin, const char *end);` |
| `GetCodepoint` | `int GetCodepoint(const char *text, int *codepointSize);` |
| `GetCodepointCount` | `int GetCodepointCount(const char *text);` |
| `GetCodepointNext` | `int GetCodepointNext(const char *text, int *codepointSize);` |
| `GetCodepointPrevious` | `int GetCodepointPrevious(const char *text, int *codepointSize);` |
| `CodepointToUTF8` | `const char * CodepointToUTF8(int codepoint, int *utf8Size);` |
| `LoadCodepoints` | `int * LoadCodepoints(const char *text, int *count);` |
| `UnloadCodepoints` | `void UnloadCodepoints(int *codepoints);` |
| `LoadUTF8` | `char * LoadUTF8(const int *codepoints, int length);` |
| `UnloadUTF8` | `void UnloadUTF8(char *text);` |
| `GetGlyphIndex` | `int GetGlyphIndex(Font font, int codepoint);` |
| `GetGlyphInfo` | `GlyphInfo GetGlyphInfo(Font font, int codepoint);` |
| `GetGlyphAtlasRec` | `Rectangle GetGlyphAtlasRec(Font font, int codepoint);` |
| `LoadTextLines` | `char ** LoadTextLines(const char *text, int *count);` |
| `UnloadTextLines` | `void UnloadTextLines(char **text, int lineCount);` |
### Image helpers

| Function | Signature |
|---|---|
| `ImageFormat` | `void ImageFormat(Image *image, int newFormat);` |
| `ImageCopy` | `Image ImageCopy(Image image);` |
| `ImageFromImage` | `Image ImageFromImage(Image image, Rectangle rec);` |
| `ImageFromChannel` | `Image ImageFromChannel(Image image, int selectedChannel);` |
| `ImageResize` | `void ImageResize(Image *image, int newWidth, int newHeight);` |
| `ImageResizeNN` | `void ImageResizeNN(Image *image, int newWidth, int newHeight);` |
| `ImageResizeCanvas` | `void ImageResizeCanvas(Image *image, int newWidth, int newHeight, int offsetX, int offsetY, Color fill);` |
| `ImageCrop` | `void ImageCrop(Image *image, Rectangle crop);` |
| `ImageToPOT` | `void ImageToPOT(Image *image, Color fill);` |
| `ImageFlipHorizontal` | `void ImageFlipHorizontal(Image *image);` |
| `ImageFlipVertical` | `void ImageFlipVertical(Image *image);` |
| `ImageRotate` | `void ImageRotate(Image *image, int degrees);` |
| `ImageRotateCW` | `void ImageRotateCW(Image *image);` |
| `ImageRotateCCW` | `void ImageRotateCCW(Image *image);` |
| `ImageColorTint` | `void ImageColorTint(Image *image, Color color);` |
| `ImageColorInvert` | `void ImageColorInvert(Image *image);` |
| `ImageColorGrayscale` | `void ImageColorGrayscale(Image *image);` |
| `ImageColorContrast` | `void ImageColorContrast(Image *image, int contrast);` |
| `ImageColorBrightness` | `void ImageColorBrightness(Image *image, int brightness);` |
| `ImageColorReplace` | `void ImageColorReplace(Image *image, Color color, Color replace);` |
| `ImageAlphaClear` | `void ImageAlphaClear(Image *image, Color color, float threshold);` |
| `ImageAlphaCrop` | `void ImageAlphaCrop(Image *image, float threshold);` |
| `ImageAlphaMask` | `void ImageAlphaMask(Image *image, Image alphaMask);` |
| `ImageAlphaPremultiply` | `void ImageAlphaPremultiply(Image *image);` |
| `ImageMipmaps` | `void ImageMipmaps(Image *image);` |
| `ImageClearBackground` | `void ImageClearBackground(Image *dst, Color color);` |
| `GenImageText` | `Image GenImageText(int width, int height, const char *text);` |
| `ImageBlurGaussian` | `void ImageBlurGaussian(Image *image, int blurSize);` |
| `ImageDither` | `void ImageDither(Image *image, int rBpp, int gBpp, int bBpp, int aBpp);` |
| `ImageKernelConvolution` | `void ImageKernelConvolution(Image *image, const float *kernel, int kernelSize);` |
| `ExportImageAsCode` | `bool ExportImageAsCode(Image image, const char *fileName);` |
| `LoadImageColors` | `Color * LoadImageColors(Image image);` |
| `UnloadImageColors` | `void UnloadImageColors(Color *colors);` |
| `LoadImagePalette` | `Color * LoadImagePalette(Image image, int maxPaletteSize, int *colorCount);` |
| `UnloadImagePalette` | `void UnloadImagePalette(Color *colors);` |
| `GetImageColor` | `Color GetImageColor(Image image, int x, int y);` |
| `GetImageAlphaBorder` | `Rectangle GetImageAlphaBorder(Image image, float threshold);` |
| `GetPixelColor` | `Color GetPixelColor(const void *srcPtr, int format);` |
| `SetPixelColor` | `void SetPixelColor(void *dstPtr, Color color, int format);` |
| `GetPixelDataSize` | `int GetPixelDataSize(int width, int height, int format);` |
| `GenImageColor` | `Image GenImageColor(int width, int height, Color color);` |
| `GenImageChecked` | `Image GenImageChecked(int width, int height, int checksX, int checksY, Color col1, Color col2);` |
| `GenImageGradientLinear` | `Image GenImageGradientLinear(int width, int height, int direction, Color start, Color end);` |
| `GenImageGradientRadial` | `Image GenImageGradientRadial(int width, int height, float density, Color inner, Color outer);` |
| `GenImageGradientSquare` | `Image GenImageGradientSquare(int width, int height, float density, Color inner, Color outer);` |
| `GenImageWhiteNoise` | `Image GenImageWhiteNoise(int width, int height, float factor);` |
| `GenImagePerlinNoise` | `Image GenImagePerlinNoise(int width, int height, int offsetX, int offsetY, float scale);` |
| `GenImageCellular` | `Image GenImageCellular(int width, int height, int tileSize);` |
| `UpdateTexture` | `void UpdateTexture(Texture2D texture, const void *pixels);` |
| `UpdateTextureRec` | `void UpdateTextureRec(Texture2D texture, Rectangle rec, const void *pixels);` |
| `LoadImageFromTexture` | `Image LoadImageFromTexture(Texture2D texture);` |
| `GenTextureMipmaps` | `void GenTextureMipmaps(Texture2D *texture);` |
| `ExportImage` | `bool ExportImage(Image image, const char *fileName);` |
| `ExportImageToMemory` | `unsigned char * ExportImageToMemory(Image image, const char *fileType, int *fileSize);` |
| `ImageDrawPixel` | `void ImageDrawPixel(Image *dst, int posX, int posY, Color color);` |
| `ImageDrawPixelV` | `void ImageDrawPixelV(Image *dst, Vector2 position, Color color);` |
| `ImageDrawLine` | `void ImageDrawLine(Image *dst, int startPosX, int startPosY, int endPosX, int endPosY, Color color);` |
| `ImageDrawLineV` | `void ImageDrawLineV(Image *dst, Vector2 start, Vector2 end, Color color);` |
| `ImageDrawLineEx` | `void ImageDrawLineEx(Image *dst, Vector2 start, Vector2 end, int thick, Color color);` |
| `ImageDrawLineStrip` | `void ImageDrawLineStrip(Image *dst, const Vector2 *points, int pointCount, Color color);` |
| `ImageDrawRectangle` | `void ImageDrawRectangle(Image *dst, int posX, int posY, int width, int height, Color color);` |
| `ImageDrawRectangleV` | `void ImageDrawRectangleV(Image *dst, Vector2 position, Vector2 size, Color color);` |
| `ImageDrawRectangleRec` | `void ImageDrawRectangleRec(Image *dst, Rectangle rec, Color color);` |
| `ImageDrawRectanglePro` | `void ImageDrawRectanglePro(Image *dst, Rectangle rec, Vector2 origin, float rotation, Color color);` |
| `ImageDrawRectangleLines` | `void ImageDrawRectangleLines(Image *dst, int posX, int posY, int width, int height, Color color);` |
| `ImageDrawRectangleLinesEx` | `void ImageDrawRectangleLinesEx(Image *dst, Rectangle rec, int thick, Color color);` |
| `ImageDrawRectangleGradientEx` | `void ImageDrawRectangleGradientEx(Image *dst, Rectangle rec, Color col1, Color col2, Color col3, Color col4);` |
| `ImageDrawCircle` | `void ImageDrawCircle(Image *dst, int centerX, int centerY, int radius, Color color);` |
| `ImageDrawCircleV` | `void ImageDrawCircleV(Image *dst, Vector2 center, int radius, Color color);` |
| `ImageDrawCircleLines` | `void ImageDrawCircleLines(Image *dst, int centerX, int centerY, int radius, Color color);` |
| `ImageDrawCircleLinesV` | `void ImageDrawCircleLinesV(Image *dst, Vector2 center, int radius, Color color);` |
| `ImageDrawCircleGradient` | `void ImageDrawCircleGradient(Image *dst, Vector2 center, float radius, Color inner, Color outer);` |
| `ImageDrawTriangle` | `void ImageDrawTriangle(Image *dst, Vector2 v1, Vector2 v2, Vector2 v3, Color color);` |
| `ImageDrawTriangleLines` | `void ImageDrawTriangleLines(Image *dst, Vector2 v1, Vector2 v2, Vector2 v3, Color color);` |
| `ImageDrawTriangleFan` | `void ImageDrawTriangleFan(Image *dst, const Vector2 *points, int pointCount, Color color);` |
| `ImageDrawTriangleStrip` | `void ImageDrawTriangleStrip(Image *dst, const Vector2 *points, int pointCount, Color color);` |
| `ImageDrawTriangleGradient` | `void ImageDrawTriangleGradient(Image *dst, Vector2 v1, Vector2 v2, Vector2 v3, Color c1, Color c2, Color c3);` |
| `ImageDrawImage` | `void ImageDrawImage(Image *dst, Image src, int posX, int posY, Color tint);` |
| `ImageDrawImageRec` | `void ImageDrawImageRec(Image *dst, Image src, Rectangle srcRec, Vector2 position, Color tint);` |
| `ImageDrawImagePro` | `void ImageDrawImagePro(Image *dst, Image src, Rectangle srcRec, Rectangle dstRec, Vector2 origin, float rotation, Color tint);` |
| `ImageDrawImageEx` | `void ImageDrawImageEx(Image *dst, Image src, Vector2 position, float rotation, float scale, Color tint);` |
| `ImageDrawText` | `void ImageDrawText(Image *dst, const char *text, int posX, int posY, int fontSize, Color color);` |
| `ImageDrawTextEx` | `void ImageDrawTextEx(Image *dst, Font font, const char *text, Vector2 position, float fontSize, float spacing, Color tint);` |
| `ImageDrawTextPro` | `void ImageDrawTextPro(Image *dst, Font font, const char *text, Vector2 position, Vector2 origin, float rotation, float fontSize, float spacing, Color tint);` |
| `ImageText` | `Image ImageText(const char *text, int fontSize, Color color);` |
| `ImageTextEx` | `Image ImageTextEx(Font font, const char *text, float fontSize, float spacing, Color tint);` |
### Shaders (2D Cg subset)

S25 raylib-compatible shader API. The functions match the raylib 6.5-dev signatures,
but shader source is **Cg** compiled at runtime by `SceShaccCg` (not GLSL); shaders
are limited to the fixed 2D quad contract. Types in `include/raylib.h`: `Shader`
(`unsigned int id; int *locs`), `ShaderLocationIndex` (32 entries), `ShaderUniformDataType`,
`ShaderAttributeDataType`, `RL_MAX_SHADER_LOCATIONS` (32).

Contract: fragment `half4 main(half4 vColor : COLOR0, float2 vUV : TEXCOORD0, ...) : COLOR`
with optional primary sampler named `uTex` or `texture0` on `TEXUNIT0` (bound to the
current draw texture; A8 text/glyphs sample coverage in `.a`), optional secondary sampler
`uTex2` or `texture1` on `TEXUNIT1` (set with `SetShaderValueTexture`). Optional vertex
`void main(float2 aPos, float2 aUV, float4 aColor, uniform float4 uScreen, ... out
float4 vPosition : POSITION, out float2 vUV : TEXCOORD0, out half4 vColor : COLOR0)`
must declare `aPos`, `aColor` (and optionally `aUV`) plus `uScreen`; omit/NULL uses the
built-in `quad_v`. Cg compiler keywords apply (`row` etc. are rejected by `SceShaccCg`).

Limits: 16 live shaders, 32-entry `locs`, 16 uniform locations per shader, up to 16
scalar components per uniform (mat4 = 4x4), 32 KiB source per stage, 64 KiB GXP cache
blob, 16 KiB per-frame custom uniform ring. GXP cache files are
`<user dir>/shaders/user_{v,f}_<hash>.gxp`; a missing `libshacccg.suprx` or compile
failure returns an invalid shader and `BeginShaderMode` falls back to the default path.

| Function | Signature |
|---|---|
| `LoadShader` | `Shader LoadShader(const char *vsFileName, const char *fsFileName);` |
| `LoadShaderFromMemory` | `Shader LoadShaderFromMemory(const char *vsCode, const char *fsCode);` |
| `IsShaderValid` | `bool IsShaderValid(Shader shader);` |
| `UnloadShader` | `void UnloadShader(Shader shader);` |
| `BeginShaderMode` | `void BeginShaderMode(Shader shader);` |
| `EndShaderMode` | `void EndShaderMode(void);` |
| `GetShaderLocation` | `int GetShaderLocation(Shader shader, const char *uniformName);` |
| `GetShaderLocationAttrib` | `int GetShaderLocationAttrib(Shader shader, const char *attribName);` |
| `SetShaderValue` | `void SetShaderValue(Shader shader, int locIndex, const void *value, int uniformType);` |
| `SetShaderValueV` | `void SetShaderValueV(Shader shader, int locIndex, const void *value, int uniformType, int count);` |
| `SetShaderValueMatrix` | `void SetShaderValueMatrix(Shader shader, int locIndex, Matrix mat);` |
| `SetShaderValueTexture` | `void SetShaderValueTexture(Shader shader, int locIndex, Texture2D texture);` |

- `LoadShader`/`LoadShaderFromMemory`: fragment source is required; NULL/empty vertex
  uses `quad_v`; failure logs and returns `{0,NULL}`. `Shader.locs` is a heap array of
  32 ints initialized to -1, freed by `UnloadShader`.
- `BeginShaderMode` applies the shader to subsequent standard 2D quad draws (shapes,
  textures, text, render targets); invalid handles warn once and leave the default
  path; `EndShaderMode` or frame end resets. `ClearBackground` and the explicit
  `v2d_effect_draw`/`v2d_transition_draw`/`v2d_grade_draw` helpers keep their own
  programs.
- `GetShaderLocation` returns a dense index 0..15 (17th returns -1) and stores it in
  `locs`; `GetShaderLocationAttrib` recognizes the fixed attributes `aPos`/`aUV`/
  `aColor` (returns `SHADER_LOC_VERTEX_*`) and returns -1 otherwise.
- `SetShaderValue`/`SetShaderValueV` accept `SHADER_UNIFORM_FLOAT/VEC2/VEC3/VEC4`,
  `INT/IVEC2/IVEC3/IVEC4`, `UINT/UIVEC2/UIVEC3/UIVEC4` (float/vector values or
  1..4-component integer/uint values; `SetShaderValueV` writes `count` elements of an
  array up to 16 total components; integers are converted to float internally because
  `sceGxmSetUniformDataF` converts float inputs to the parameter type — exact up to
  2^24). Type/count mismatches warn once and are ignored.
- `SetShaderValueMatrix` requires a `float4x4` uniform (`components=4`, `array_size=4`)
  and copies the 16 `Matrix` floats. `SetShaderValueTexture` applies to the secondary
  sampler (`texture1`/`uTex2`); id 0 clears it; setting the primary sampler warns once
  (the primary texture always comes from the draw call). Values are snapshotted per
  custom run into the fixed 16 KiB uniform ring; changing a value/matrix/texture/location
  while the shader is active closes the current run. `UnloadShader` flushes the batch,
  invalidates the handle and defers GPU program release via the frame fence.
- Verified on PCH-1000 fw 3.70 by `examples/raylib_shaders` (40/40 probes, see
  `docs/hardware.md`); bench route 23 `custom_shader`: 9 µs draw CPU, 60.1 fps at
  default clocks.

### Render / window extras

| Function | Signature |
|---|---|
| `LoadRenderTextureEx` | `RenderTexture2D LoadRenderTextureEx(int width, int height, int format);` |
| `GetRenderWidth` | `int GetRenderWidth(void);` |
| `GetRenderHeight` | `int GetRenderHeight(void);` |
| `ToggleFullscreen` | `void ToggleFullscreen(void);` |
| `IsWindowMinimized` | `bool IsWindowMinimized(void);` |
| `IsWindowMaximized` | `bool IsWindowMaximized(void);` |
| `IsWindowFocused` | `bool IsWindowFocused(void);` |
| `IsWindowHidden` | `bool IsWindowHidden(void);` |
| `IsWindowResized` | `bool IsWindowResized(void);` |
| `IsWindowFullscreen` | `bool IsWindowFullscreen(void);` |
| `IsWindowState` | `bool IsWindowState(unsigned int flag);` |
| `SetWindowState` | `void SetWindowState(unsigned int flags);` |
| `ClearWindowState` | `void ClearWindowState(unsigned int flags);` |
| `GetWindowScaleDPI` | `Vector2 GetWindowScaleDPI(void);` |
| `GetWindowPosition` | `Vector2 GetWindowPosition(void);` |
| `SetWindowTitle` | `void SetWindowTitle(const char *title);` |
| `SetWindowPosition` | `void SetWindowPosition(int x, int y);` |
| `SetWindowMonitor` | `void SetWindowMonitor(int monitor);` |
| `SetWindowMinSize` | `void SetWindowMinSize(int width, int height);` |
| `SetWindowMaxSize` | `void SetWindowMaxSize(int width, int height);` |
| `SetWindowSize` | `void SetWindowSize(int width, int height);` |
| `SetWindowOpacity` | `void SetWindowOpacity(float opacity);` |
| `SetWindowFocused` | `void SetWindowFocused(void);` |
| `EnableEventWaiting` | `void EnableEventWaiting(void);` |
| `DisableEventWaiting` | `void DisableEventWaiting(void);` |
| `SetWindowIcon` | `void SetWindowIcon(Image image);` |
| `SetWindowIcons` | `void SetWindowIcons(Image *images, int count);` |
| `MinimizeWindow` | `void MinimizeWindow(void);` |
| `MaximizeWindow` | `void MaximizeWindow(void);` |
| `RestoreWindow` | `void RestoreWindow(void);` |
| `ToggleBorderlessWindowed` | `void ToggleBorderlessWindowed(void);` |
| `GetMonitorCount` | `int GetMonitorCount(void);` |
| `GetCurrentMonitor` | `int GetCurrentMonitor(void);` |
| `GetMonitorPosition` | `Vector2 GetMonitorPosition(int monitor);` |
| `GetMonitorWidth` | `int GetMonitorWidth(int monitor);` |
| `GetMonitorHeight` | `int GetMonitorHeight(int monitor);` |
| `GetMonitorPhysicalWidth` | `int GetMonitorPhysicalWidth(int monitor);` |
| `GetMonitorPhysicalHeight` | `int GetMonitorPhysicalHeight(int monitor);` |
| `GetMonitorRefreshRate` | `int GetMonitorRefreshRate(int monitor);` |
| `GetMonitorName` | `const char * GetMonitorName(int monitor);` |
| `GetWindowHandle` | `void * GetWindowHandle(void);` |
| `WaitTime` | `void WaitTime(double seconds);` |
### File/path extras

| Function | Signature |
|---|---|
| `LoadFileText` | `char * LoadFileText(const char *fileName);` |
| `SaveFileText` | `bool SaveFileText(const char *fileName, const char *text);` |
| `UnloadFileText` | `void UnloadFileText(char *text);` |
| `FileTextReplace` | `int FileTextReplace(const char *fileName, const char *search, const char *replacement);` |
| `FileTextFindIndex` | `int FileTextFindIndex(const char *fileName, const char *search);` |
| `IsFileHidden` | `bool IsFileHidden(const char *filePath);` |
| `GetPrevDirectoryPath` | `const char *GetPrevDirectoryPath(const char *dirPath);` |
| `GetWorkingDirectory` | `const char *GetWorkingDirectory(void);` |
| `GetApplicationDirectory` | `const char *GetApplicationDirectory(void);` |
| `IsFileNameValid` | `bool IsFileNameValid(const char *fileName);` |
| `ChangeDirectory` | `int ChangeDirectory(const char *dirPath);` |
| `LoadDirectoryFiles` | `FilePathList LoadDirectoryFiles(const char *dirPath);` |
| `LoadDirectoryFilesEx` | `FilePathList LoadDirectoryFilesEx(const char *basePath, const char *filter, bool scanSubdirs);` |
| `UnloadDirectoryFiles` | `void UnloadDirectoryFiles(FilePathList files);` |
| `IsFileDropped` | `bool IsFileDropped(void);` |
| `LoadDroppedFiles` | `FilePathList LoadDroppedFiles(void);` |
| `UnloadDroppedFiles` | `void UnloadDroppedFiles(FilePathList files);` |
| `GetDirectoryFileCount` | `unsigned int GetDirectoryFileCount(const char *dirPath);` |
| `GetDirectoryFileCountEx` | `unsigned int GetDirectoryFileCountEx(const char *basePath, const char *filter, bool scanSubdirs);` |
| `IsFileExtension` | `bool IsFileExtension(const char *fileName, const char *ext);` |
| `GetFileExtension` | `const char * GetFileExtension(const char *fileName);` |
| `GetFileName` | `const char * GetFileName(const char *filePath);` |
| `GetFileNameWithoutExt` | `const char * GetFileNameWithoutExt(const char *filePath);` |
| `GetDirectoryPath` | `const char * GetDirectoryPath(const char *filePath);` |
| `IsPathAbsolute` | `bool IsPathAbsolute(const char *path);` |
| `IsPathFile` | `bool IsPathFile(const char *path);` |
| `IsPathDirectory` | `bool IsPathDirectory(const char *path);` |
| `MakeDirectory` | `int MakeDirectory(const char *dirPath);` |
| `FileCopy` | `int FileCopy(const char *srcPath, const char *dstPath);` |
| `FileMove` | `int FileMove(const char *srcPath, const char *dstPath);` |
| `FileRemove` | `int FileRemove(const char *fileName);` |
| `FileRename` | `int FileRename(const char *fileName, const char *fileRename);` |
### Compression, encoding and hashing

| Function | Signature |
|---|---|
| `CompressData` | `unsigned char *CompressData(const unsigned char *data, int dataSize, int *compDataSize);` |
| `DecompressData` | `unsigned char *DecompressData(const unsigned char *compData, int compDataSize, int *dataSize);` |
| `EncodeDataBase64` | `char *EncodeDataBase64(const unsigned char *data, int dataSize, int *outputSize);` |
| `DecodeDataBase64` | `unsigned char *DecodeDataBase64(const char *text, int *outputSize);` |
| `ComputeCRC32` | `unsigned int ComputeCRC32(const unsigned char *data, int dataSize);` |
| `ComputeMD5` | `unsigned int *ComputeMD5(const unsigned char *data, int dataSize);` |
| `ComputeSHA1` | `unsigned int *ComputeSHA1(const unsigned char *data, int dataSize);` |
| `ComputeSHA256` | `unsigned int *ComputeSHA256(const unsigned char *data, int dataSize);` |

### Screenshot / screen readback

| Function | Signature |
|---|---|
| `TakeScreenshot` | `void TakeScreenshot(const char *fileName);` |
| `LoadImageFromScreen` | `Image LoadImageFromScreen(void);` |
)
## Native extensions (`include/v2d.h`, 32 functions)

- `const char * v2d_version(void);`
- `const char * v2d_build_id(void);`
- `const char * v2d_user_dir(void);`
- `void v2d_request_close(void);`
- `void v2d_set_vblank_interval(int vblanks);`
- `void v2d_draw_quad(float x, float y, float w, float h, unsigned int rgba);`
- `void v2d_audio_stats(V2dAudioStats *out);`
- `const V2dInputState * v2d_input(void);`
- `void v2d_set_input_deadzone(float deadzone);`
- `void v2d_set_rear_touch(int enable);`
- `void v2d_flush(void);`
- `void v2d_stats(V2dStats *out);`
- `void v2d_texture_get_stats(V2dTextureStats *out);`
- `void v2d_memory_stats(V2dMemoryStats *out);`
- `void v2d_draw_sprites(Texture2D texture, const V2dSprite *sprites, int count);`
- `V2dAtlas * v2d_atlas_create(int width, int height, int padding, int max_entries);`
- `int v2d_atlas_add(V2dAtlas *atlas, int w, int h, V2dAtlasEntry *out);`
- `int v2d_atlas_finalize(V2dAtlas *atlas);`
- `int v2d_atlas_count(const V2dAtlas *atlas);`
- `const V2dAtlasEntry * v2d_atlas_entries(const V2dAtlas *atlas);`
- `void v2d_atlas_free(V2dAtlas *atlas);`
- `const char * v2d_last_error(void);`
- `void v2d_screenshot(const char *fileName);`
- `void v2d_prof_begin(int span);`
- `void v2d_prof_end(int span);`
- `void v2d_prof_reset(void);`
- `void v2d_prof_get_stats(V2dProfStats *out);`
- `void v2d_prof_log(void);`
- `void v2d_prof_draw_hud(int x, int y);`
- `void v2d_effect_draw(Texture2D texture, Rectangle source, Rectangle dest, V2dEffect effect, const V2dEffectParams *params);`
- `void v2d_transition_draw(Texture2D from, Texture2D to, Rectangle source, Rectangle dest, V2dTransition transition, const V2dTransitionParams *params);`
- `void v2d_grade_draw(Texture2D texture, Rectangle source, Rectangle dest, const V2dGradeParams *params);`
- Types: `V2dProfSpan` (FRAME, RECORD, SUBMIT, WAIT, AUDIO_MIX, AUDIO_DECODE, INPUT),
  `V2dProfSpanStats` (`samples`, `last_us`, `avg_us`, `min_us`, `max_us`), `V2dProfStats`
  (`frame`, `enabled`, `span[]`), `V2dEffect` (NONE, SCANLINES, VIGNETTE, CRT,
  DESATURATE, PIXELATE, COUNT), `V2dEffectParams` (`strength`, `time`), `V2dTransition`
  (NONE, FADE, DISSOLVE, WIPE_LEFT, WIPE_RIGHT, WIPE_UP, WIPE_DOWN, COUNT),
  `V2dTransitionParams` (`progress`, `time`), `V2dGradeParams` (`brightness`, `contrast`,
  `saturation`).

### Extension notes

- `v2d_stats(V2dStats*)` — cumulative counters since `InitWindow`: `frames`, `draws`,
  `vertices`, `commands`, actual `texture_switches`/`program_switches`, live/peak texture
  bytes, text fonts/glyphs/pages/bytes, audio buffers/voices/xruns. Zeroed before init.
- `v2d_texture_get_stats(V2dTextureStats*)` — live/bytes/peak/created/freed GPU textures.
- `v2d_memory_stats(V2dMemoryStats*)` — CDRAM/MAIN pool used/peak/total and the 4 MiB
  audio block; excludes the libc heap.
- `v2d_audio_stats(V2dAudioStats*)` — sound/music counters plus `clipped` (saturated
  output samples), `streams_live` and `stream_underruns` (starved playing streams).
- `v2d_draw_sprites(Texture2D, const V2dSprite*, int)` — records quads in painter's
  order under the current blend/camera/scissor; `position` is the sprite centre,
  `rotation` is in degrees around the centre, `scale` is uniform, negative source
  width/height flips; consecutive same-texture calls merge into one RGBA run.
- `v2d_atlas_create/add/finalize/count/entries/free` — pure CPU shelf packer with
  padding; `create` uses `MemAlloc` (load-time); `add` returns 1/0 and a rectangle;
  `finalize` returns the count and is idempotent; `add` after finalize returns 0.
- `v2d_last_error()` — last error message (never NULL, empty initially, main-thread).
- `v2d_screenshot(const char*)` — equivalent to `TakeScreenshot` (relative name under
  `v2d_user_dir()`; blocking readback, call outside a frame).
- Profiling (S18): build with `-DV2D_PROFILING=ON` (CMake option `V2D_PROFILING`) to
  compile the internal spans (`V2D_PROF_BEGIN/END` macros call `v2d_prof_begin/end` when
  the app also sees `V2D_PROFILING=1`; otherwise macros are `((void)0)`). Spans measure
  `FRAME` (BeginDrawing→EndDrawing), `RECORD` (BeginDrawing return→EndDrawing entry),
  `SUBMIT` (`v2d__gxm_end`), `WAIT` (`v2d__gxm_begin`), `AUDIO_MIX` (audio render
  thread), `AUDIO_DECODE` (music decode service) and `INPUT` (`v2d__input_update`) in
  microseconds with lock-free atomics; `v2d_prof_reset()` clears accumulators and frame
  count; `v2d_prof_get_stats()` returns samples/avg/min/max/last per span plus
  `enabled` and frame count (functions are always exported; a build without
  `V2D_PROFILING` reports `enabled=0` and its internal spans are compiled out).
  `v2d_prof_log()` writes one `PROF frame=... enabled=... samples=... total_us_avg/max=...
  record_... submit_... wait_... audio_mix_... audio_decode_... input_... build=...`
  line; `v2d_prof_draw_hud(x,y)` draws a compact overlay (`FPS`, frame/record/submit/wait
  avg ms, audio mix avg/max, input avg) using raylib draw calls between BeginDrawing and
  EndDrawing — a development/profiling aid that adds draw calls, not for timed Grade A
  windows. `V2D_VITAGPROF=ON` (Vita only) is an optional install-yourself vitagprof
  `-pg`/non-ASLR build path.
- `v2d_transition_draw(from, to, source, dest, transition, params)` (S23) — draws a
  two-texture transition between `from` (unit 0) and `to` (unit 1) using the same
  source/dest flip rules and WHITE tint/current blend/painter order as
  `v2d_effect_draw`. `params == NULL` → `{ progress = 1.0f, time = 0.0f }`; progress
  clamped `[0,1]` (NaN → 0), time NaN → 0. `V2D_TRANSITION_NONE` draws the plain `to`
  image; unknown kinds warn once and act as NONE. FADE cross-fades; DISSOLVE uses a
  deterministic per-source-texel hash threshold; WIPE_LEFT/RIGHT/UP/DOWN reveal `to`
  left/right/above/below the progress edge with a 0.01 UV soft edge (progress 0 = all
  `from`, 1 = all `to`). Both handles must be valid (invalid/zero-size/cubemap skips
  with one-time warning). Single pass; no frame-path alloc/lock/log.
- `v2d_grade_draw(texture, source, dest, params)` (S23) — single-tap colour grading:
  `params == NULL` → identity `{1,1,1}`; brightness/contrast/saturation each clamped
  `[0,2]` (NaN → 1); contrast pivots around 0.5, brightness multiplies, saturation
  mixes against luma `(0.299,0.587,0.114)`; alpha preserved, result multiplied by
  WHITE tint; current blend/painter order; invalid/cube skip with one-time warning; no
  frame-path alloc/lock/log. The low-resolution CRT pattern (render 3-tap effect to a
  480×272 RT then 2× point blit) remains a porting pattern using existing APIs; see
  `docs/recipes/gxm-2d-effect-shader.md` and the `effect_crt_lowres` bench route.
- `v2d_effect_draw(texture, source, dest, effect, params)` (S21) — draws `texture`
  (typically a `RenderTexture2D` scene) through one built-in SceGxm effect fragment
  pass, with source/dest rectangle semantics matching `DrawTexturePro` (negative
  source width flips U, negative heights follow `DrawTexturePro`), WHITE tint, current
  blend mode and painter's order. `params == NULL` uses `{ strength = 1.0f, time = 0.0f }`;
  `strength` is clamped to `[0,1]` (NaN → 0), `time` is seconds (NaN → 0). Effects at
  `strength == 0` pass through; `V2D_EFFECT_NONE` is exactly the plain textured quad
  (full-image identical to `DrawTexturePro` on the same source/dest). Built-ins default
  look: **SCANLINES** darkens every other source-texel row by `strength*0.35`;
  **VIGNETTE** radial darkening (`smoothstep(0.20,0.95,2*dot(uv-0.5,uv-0.5))`, up to
  `strength*0.80`); **CRT** barrel warp + scanlines (`strength*0.30`) + horizontal RGB
  split (`1.5*strength` source texels) + time-driven rolling brightness band
  (`sin((y + time*0.25)*2π)`, `strength*0.06`) + edge darkening (`strength*0.45`,
  outside warp black); **DESATURATE** luminance mix `(0.299,0.587,0.114)` by `strength`;
  **PIXELATE** quantizes UV in source-texel space with block `1 + floor(strength*15)`
  (1..16 texels, sampled at block texel centres). Invalid handles (`id == 0`, zero
  size, cubemap) skip the draw with a one-time warning; out-of-range effect kinds warn
  once and behave as `V2D_EFFECT_NONE`. No allocation, lock or logging on the valid
  frame path; one recorded full-screen quad at 960×544 measured min/avg 5 µs CPU record
  call (PCH-1000 fw 3.70, grade D). Single pass only — chain passes with your own
  render targets if needed. See `docs/api-stability.md` for the frozen extension list.

## Example suite

- 12 verbatim raylib 6.2 examples live under `examples/raylib_*` (licence headers kept;
  assets substituted with v2d fixtures/generated PNGs at `resources/...` via `APP_FILES`).
- Native examples: `native_bunnymark` (`v2d_draw_sprites`, `v2d_stats`),
  `native_atlas` (`v2d_atlas_*`), `native_text_layout` (`DrawTextPro`,
  `DrawTextCodepoints`, `MeasureTextCodepoints`, readback + screenshot).
- Gap verification examples: `raylib_2d_gaps` (S14: 22 surface functions, probes and
  exports), `raylib_audio_gaps` (S15: wave ops/exports, `UpdateSound`, callback tone,
  stream/mixed processors, stats log) `raylib_core_gaps` (S16: hashes/DEFLATE/Base64,
  data-as-code, file text/path helpers, virtual cwd, callbacks, app0/ux0 directory scans,
  modtime, stubs) and `raylib_input_gaps` (S17: input helpers, virtual mouse/cursor,
  clipboard, gestures, window stubs, live input HUD). `raylib_effects` (S21/S23) renders
  deterministic 960×544 RT scenes and verifies every built-in effect with hardware pixel
  probes, strength/time sweeps, NONE parity hash, chained passes, transitions
  (FADE/DISSOLVE/WIPE_*), colour grading and 960×544 screenshots; focused compile-time
  options (`V2D_EFFECTS_CHAIN_ONLY`, `V2D_EFFECTS_V21_ONLY`) isolate short hardware runs.
- `raylib_shaders` (S25) verifies the custom 2D shader API at 960×544: identity/tint/
  scalar/array/int/matrix uniforms, secondary sampler, custom vertex shader, A8 text,
  shapes, file-loaded shader, invalid-shader fallback, mid-frame switching (40 checks
  PASS on PCH-1000 fw 3.70), with screenshots `fx_shader_identity.png`,
  `fx_shader_tint.png`, `fx_shader_grid.png`, `fx_shader_text.png`. Focused option
  `V2D_SHADERS_ONLY` (default ON) keeps the run to a few probe frames.
- Earlier examples cover shapes, camera, scissor, textures/sprites, render targets,
  blend modes, text/fonts, input and audio (WAV sounds, OGG/MP3/QOA/WAV music, 300 s
  soak).
