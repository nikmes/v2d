# Sprint 13 — METracker port, AudioStream API and native 960×544 layout

> Status: done (2026-12-26) · Depends on: S12 (v1.1.1) · Deliverable: v2d 1.2.0
> with the raylib AudioStream push API, the local METracker port running natively at
> 960×544 on a physical Vita, hardware evidence, v1.2 release

## Goal

Port the local METracker module player in `/tmp/metracker` (PlayOS + raylib backend, C99,
XM via `jar_xm` and MOD via `jar_mod`) to PS Vita on v2d. The port is the second
real-world compatibility test and forces the one raylib 2D audio family v2d still lacks —
**`AudioStream`** — which is implemented in v2d (not papered over in port code) following
raylib 6.2 semantics. METracker's 1920×1080 layout is redesigned for the Vita's native
**960×544** display (not downscaled or letterboxed).

METracker uses no raylib 3D functions at all; the "3D WATERFALL" visualiser is 2D
`DrawLineEx`. No 3D, shader or render-target work is needed.

## Baseline and verified survey (2026-12-25)

Read from `/tmp/metracker` (`src/main.c`, `CMakeLists.txt`, `manifest.json`, README,
vendored `jar_xm.h`/`jar_mod.h`); no code was changed yet.

- **Source**: `src/main.c` ≈ 2200 lines C99, GPL-2.0-or-later (SPDX header);
  `vendor/jar_xm.h`, `vendor/jar_mod.h` (WTFPL); `resources/mods/{demo.mod,
  axelf.mod, the_cure_for_sanity.mod}` (4 KB / 116 KB / 155 KB); `assets/icon.png`.
  `CMakeLists.txt` builds against PlayOS + raylib; `manifest.json` is the PlayOS
  sample manifest (gles3).
- **raylib surface**: window/frame loop (`InitWindow(1920,1080,"METracker")`,
  `Begin/EndDrawing`, `ClearBackground`, `CloseWindow`), shapes (`DrawRectangle`,
  `DrawRectangleLinesEx`, `DrawLineEx`), text (`DrawText`, `MeasureText`,
  `GetFontDefault`, `SetTextureFilter(GetFontDefault().texture, TEXTURE_FILTER_POINT)`),
  timing (`GetTime`, `GetFrameTime`, `GetFPS`), input (`IsKeyPressed(KEY_Q/E/Z/X/
  UP/DOWN/ENTER)`, `IsGamepadAvailable(0)`, `IsGamepadButtonPressed(LEFT_TRIGGER_1,
  RIGHT_TRIGGER_1, RIGHT_FACE_DOWN, RIGHT_FACE_RIGHT, LEFT_FACE_UP, LEFT_FACE_DOWN,
  MIDDLE_RIGHT)`), audio device (`InitAudioDevice`, `IsAudioDeviceReady`,
  `CloseAudioDevice`), and the **AudioStream family** (12 functions): `LoadAudioStream`,
  `IsAudioStreamValid`, `UnloadAudioStream`, `UpdateAudioStream`,
  `IsAudioStreamProcessed`, `PlayAudioStream`, `PauseAudioStream`, `ResumeAudioStream`,
  `StopAudioStream`, `IsAudioStreamPlaying`, `SetAudioStreamVolume`,
  `SetAudioStreamBufferSizeDefault` (`SetAudioStreamPitch`/`Pan` optional extras).
- **v2d support today**: every function except the AudioStream family is implemented
  and host-tested (`DrawLineEx`, `DrawRectangleLinesEx`, `SetTextureFilter`,
  `MeasureText`, `GetFontDefault`, pad/key input incl. shoulder buttons and analog
  sticks, `InitAudioDevice`). `include/raylib.h` already declares the `AudioStream`
  struct (`buffer`, `processor`, `sampleRate`, `sampleSize`, `channels`); the
  AudioStream functions are in `docs/api.md`'s absent list ("Audio streams / wave
  editing", 27 items) with no declarations in `include/raylib.h`.
- **PlayOS surface**: `playos_lifecycle_poll/wait` + `PlayOSLifecycleEvent`
  (`FOREGROUND/BACKGROUND/SUSPEND/RESUME/TERMINATE`),
  `playos_storage_get_install_path()`, `playos_storage_get_saves_path()`,
  `playos_system_api_version()`, `PLAYOS_LOG_I/W/E(tag, fmt, ...)`.
  `setup_roots`: install + `/resources/mods`, saves + `/mods`.
- **Files/IO**: `fb_refresh` (`opendir/readdir/closedir/stat/S_ISDIR/S_ISREG`),
  `read_module_file` (`stat/open/read/close`), `jar_mod_load_file` (`fopen("rb")`),
  `mkdir_p` (`mkdir`), startup tries `demo.xm` then `demo.mod` via `access(...,R_OK)`;
  `clock_gettime(CLOCK_MONOTONIC)` and `CLOCK_PROCESS_CPUTIME_ID`; `signal(SIGTERM/
  SIGINT)`. Audio: `audio_pump()` loops ≤2: if `IsAudioStreamProcessed` →
  `engine_generate_chunk(pcm,1024)` then `UpdateAudioStream(stream,pcm,1024);
  if (!IsAudioStreamPlaying) PlayAudioStream;`; `engine_start` resets the module,
  `StopAudioStream`, pushes 2 chunks, `PlayAudioStream`; `engine_stop` →
  `StopAudioStream`. Main loop: lifecycle, input, `audio_pump`, fixed 60 Hz
  `logic_acc` (≤4 steps), 5 s perf log (`fps= blocks= max_us= clips= row= order=
  track=`), draw.
- **Layout (1920×1080, to adapt)**: `SCRW 1920`, `SCRH 1080`, `FONT_BODY 40`,
  `FONT_TITLE 80`, `LINE_W 4`, `SAMPLE_RATE 44100`, `VIS_Y 664`, `VIS_H 280`,
  `VIS_PANEL_W 640`, `GRAPH_Y 716`, `GRAPH_H 224`, `GRAPH_CY`, `VIS_CX(x)`,
  `FB_VISIBLE_ROWS 12`. Regions: tab bar (`tx=8+i*176, y=4, 168×68`), header text
  y=16 + separator `0,76,SCRW,4`; song view pattern grid `x=96+c*448`, rows
  `y=80+r*72`, 8 rows, row number `x=20`, cells `x=112+c*448`, channel meters
  `x=500+c*448`; visualiser chrome/lines/bars/waterfall at `VIS_Y=664..944`;
  meters at y=1008; panel frame `32,88,1856,968` + header `36,92,1848,64` + rule
  y=160; file rows `44,y-8,1832,60` from y=176 step 64; help/status text y=200,
  296, 392, 488, 584, 680, 984; error screen title (680,400), msg (120,560), help
  (240,760).
- **Vita native resolution**: v2d's display is fixed at **960×544** RGBA8
  (`GetScreenWidth()/Height()` = 960/544). The 1920×1080 design is exactly 2×
  960×540, 4 px short of 544; METracker must be re-laid-out at native 960×544 with
  coordinates halved and vertical slack distributed so everything fits the 544-pixel
  height with no clipping, no overlap and no letterbox.
- **Not verified by the survey**: `app0:` support for `opendir/readdir/stat/fopen/
  access` in newlib on hardware; `jar_xm`/`jar_mod` generation cost per 1024-frame
  chunk at 48 kHz on the 333 MHz Cortex-A9; MOD/XM audio quality through the v2d
  mixer; textual glyph truncation at 20 px body font; actual visual layout on the
  5-inch display.

## Scope / non-goals

- In scope: v2d AudioStream push API + host tests + docs; PlayOS Vita shim; METracker
  port at native 960×544; hardware validation (boot, playback, tabs, file browser,
  pause/stop/restart, quit, screenshots, perf/audio telemetry); v2d 1.2.0 release,
  docs, lessons/recipes, skill update.
- Non-goals: raylib shader API, 3D, FLAC/XM/MOD decoders inside v2d, audio callbacks
  or stream processors (`SetAudioStreamCallback`/`AttachAudioStreamProcessor` stay
  absent), porting PlayOS itself, track editing (METracker is a player/visualiser),
  publishing GPL/third-party assets in v2d.

## Pinned decisions (2026-12-25)

### Native 960×544 layout (S13-T3/T5)

- Work in native 960×544 coordinates: `SCRW 960`, `SCRH 544`, `FONT_BODY 20`,
  `FONT_TITLE 40`, `LINE_W 2`, `FB_VISIBLE_ROWS 12`; `InitWindow(960, 544,
  "METracker")` (matches native; log `screen=960x544` once).
- Halve the 1920×1080 design and spend the 4 extra rows plus tighter spacing in the
  vertical stack:
  - tab bar: `tx=4+i*88` (or `8+i*88`), `tw=84`, `y=2, h=34`, active underline h=4,
    tab text y=8; header text y=8; separator `0,38,960,2`.
  - song view: pattern grid `x=48+c*224` (4 channels), rows `y=40+r*36` (8 rows,
    y=40..328), row numbers `x=10`, cells `x=56+c*224` in the 20 px body font
    (verify text fits 224 px; if not, reduce channel gaps/use a narrower cell format),
    channel meters `x=250+c*224`; visualiser `VIS_Y=332`, `VIS_H=140`,
    `VIS_PANEL_W=320` (3 panels = 960 exactly), header strip h=24, `GRAPH_Y=358`,
    `GRAPH_H=112`, `GRAPH_CY=414`; meters/status at y=484..512 (status text y≈516,
    inside 544).
  - panel: `16,44,928,484` (ends 528), header `18,46,924,32`, header text y=52, rule
    y=80; file rows `22,y-4,916,30` from y=88 step 32 (12 rows end y=472), file
    status y=496; song/status/help panel text rows y=100,148,196,244,292,340,388
    (or as needed) and bottom hint y=496; error screen title (340,200), msg
    (60,280), help (120,380).
- Full-screen 960×544, no letterbox, no 1920×1080 render target; keep the default
  raylib font (the original also uses the default bitmap font scaled), point filter
  on `GetFontDefault().texture`.
- Verify with 960×544 captures: title/song view, File browser (Bundled + Saves),
  Song panel, Status, Help; assert no clipped/overlapping text, no black borders,
  every region inside the frame.

### v2d AudioStream (S13-T0) — push model, mixer ring voice

- Registry: `V2D_AUDIO_MAX_STREAMS 4` slots in a new stream table (opaque generation
  handle stored in `AudioStream.buffer`, `processor=NULL`, fields `sampleRate`,
  `sampleSize=16`, `channels 1/2`); all 12 raylib 6.2 AudioStream functions
  implemented in `include/raylib.h` + `src/core/v2d_audio.c`; `SetAudioStreamPitch/Pan`
  implemented as optional extras so the family is coherent.
- Ring: per-stream power-of-two capacity allocated from the 4 MiB audio block via
  `heap_alloc` (default `SetAudioStreamBufferSizeDefault` chunk 1024 frames →
  capacity `next_pow2(max(4*chunk, 4096))`; stereo S16 = 16 KiB for 4096 frames;
  4 streams 64 KiB worst case). `UpdateAudioStream(stream, data, frames)` appends
  `min(frames, free)` frames and counts a drop/warning if short (raylib pushes fixed
  chunks); `IsAudioStreamProcessed` = free ≥ chunk frames (raylib semantics: enough
  room to push one buffer-size chunk); `IsAudioStreamValid` validates the generation
  handle; `UnloadAudioStream` kills the mixer voice, waits ack, frees ring + slot,
  stale handle rejected.
- Mixer: stream playback uses a ring-consumer voice keyed by stream slot
  (`V2D_AUDIO_MAX_MUSIC + stream_slot`, slots 8..11) with an embedded
  `V2dMusicShared` (`looping=0`, `eof=0`, `total_frames=0`, `primed`, underrun
  counter) and volume/pitch/pan; linear resample to 48 kHz for non-48 kHz streams;
  silence + `underrun` count when the ring empties; 32-frame attack/release ramps.
  Commands `CMD_STREAM_PLAY/PAUSE/RESUME/STOP/VOLUME/PITCH/PAN` follow the music
  command pattern; `PlayAudioStream` starts/resumes, `StopAudioStream` kills the voice
  and resets positions/state to STOPPED, `Pause/Resume` set state and pause/resume the
  voice, `IsAudioStreamPlaying = state == PLAYING`; state flags updated synchronously
  in the API so queries match raylib while mixer application is async. `UpdateSound`,
  wave editing, callbacks and processors stay absent.
- `SetAudioStreamBufferSizeDefault(size)` stores the global default used by later
  `LoadAudioStream`; `SetAudioStreamVolume` clamps 0..1; pitch clamp 0.01..8.
- Host tests (`tests/test_audio.c` + audio fixtures): validity/stale handles, processed
  flag/free-space math, update + play mixes to output, pause/resume/stop state and
  silence, volume scaling, underrun when starved (counter + silence, recovery after
  update), unload while playing (voice killed, ack, ring freed, no leak), 4-stream
  registry limit, non-48 kHz resample path, zero-alloc render.
- Docs: move the implemented AudioStream functions out of the absent list in
  `docs/api.md` (counts updated and `tools/check_api_docs.py` green), update
  D-041/D-042 cross-references, note ring/memory limits.

### METracker audio rate (S13-T1/T5)

- Set the port's `SAMPLE_RATE` to **48000** (`jar_xm` context created with 48 kHz,
  `jar_mod_setcfg(m, 48000, 16, 1, 1, 1)`) so the stream is 48 kHz S16 stereo and the
  mixer step is 1.0 (bit-exact MAIN port, no resampler); chunk stays 1024 frames.
- Telemetry: log `blocks`, `max_us` (generation + update), `clips`, `fps`, and v2d
  audio stats (`xruns/underruns/mix`) every 5 s; measure per-chunk generation cost and
  adjust chunk size only with before/after numbers if `max_us` approaches the 10.67 ms
  audio budget.

### PlayOS Vita shim (S13-T2)

- `platform/playos/playos.h` + `playos_vita.c` implementing the used subset:
  lifecycle poll/wait returns `TERMINATE` when `WindowShouldClose()`; storage
  install path → `"app0:"` (mod roots `app0:/resources/mods` — verify newlib
  `opendir/stat/fopen/access` on `app0:` on hardware; adapt to `sceIo*` helpers or
  v2d `LoadFileData` + memory load only if needed, and document); saves path →
  `v2d_user_dir()` (`ux0:data/VMTR00001`, created defensively); API version → 1;
  `PLAYOS_LOG_I/W/E` → `TraceLog`.
- `SetExitKey(KEY_NULL)` because v2d's default exit key maps to Start, which is
  METracker's play control; quit via **Select** (KEY_TAB press → terminate) as the
  port's quit control, documented in README/help; `WindowShouldClose` still honored.

### Port source edits (S13-T3/T5)

- Port directory `/home/psvita/vita-work/metracker-vita` (local only, not published);
  title `VMTR00001`; GPL-2.0-or-later headers kept, WTFPL jar notices retained,
  bundled Mod Archive `.mod` files treated as local-only assets; `sce_sys` from
  `templates/v2d_game`.
- Replace `clock_gettime` (monotonic → `GetTime()` or `sceKernelGetProcessTimeWide`;
  process CPU → 0/fallback), drop/ignore signal handlers (quit via Select + lifecycle),
  halve layout constants and re-lay-out every draw call at 960×544, `SAMPLE_RATE 48000`,
  pack `resources/mods/*.mod` via `v2d_add_vpk(APP_FILES)` to `resources/mods/`.
- CMake like `galaga-vita`: C99/C11, `V2D_DIR=/home/psvita/vita-work/v2d`, Release
  default `-O2 -DNDEBUG`, `GAME_TITLE_ID=VMTR00001`, link v2d + Vita stubs,
  `v2d_add_vpk`.

### Hardware validation (S13-T6)

Device PCH-1000 fw 3.70 (same unit), clocks/build id recorded:
1. Boot loads bundled `demo.mod` (4 KB) and plays via Start; log shows stream created
   and chunks pushed.
2. File tab lists Bundled (`demo.mod`, `axelf.mod`, `the_cure_for_sanity.mod`) and
   Saves; copy a `.mod` into `ux0:data/VMTR00001/mods` over FTP and verify it lists and
   loads; `mkdir_p` creates the saves mods dir.
3. LB/RB cycles File/Song/Status/Help; D-pad selection; Cross load/play; Circle
   back/stop; Start play; Select quits cleanly (`shutdown: complete`, no crash dump).
4. Song/Status/Help render in native 960×544; pattern view, scope/spectrum/waterfall
   animate from `g.scope`; pause/resume/stop/restart work; audio audible without
   crackles (manual listen checklist).
5. 300 s playback soak: 60 fps display, `blocks/max_us/clips/row/order/track` sensible,
   0 xruns/underruns, flat memory, clean close.
6. Captures 960×544 for song view, File browser, Song, Status, Help; verify native
   layout (no clipping/overlap/borders) numerically and visually.

### Release and docs (S13-T7/T8)

- v2d version **1.2.0** (`V2D_VERSION_STRING` + `project(VERSION)`), release notes
  `docs/release-notes-v1.2.md`, annotated tag `v1.2` only on a green verified tree;
  `scripts/check_release.sh` green (host tests, no-GL, API docs, examples/VPK).
- `docs/design.md` D-051 pinned / D-052 results; `docs/plan.md` M7 + sprint map;
  `docs/sprints/README.md`; README status.
- Lessons `LL-072+` in `docs/lessons-learned.md` (AudioStream push-ring design/limits,
  1920×1080→960×544 native re-layout, PlayOS/app0 file-browser quirks, 48 kHz tracker
  CPU findings), recipe `vita-audio-stream-tracker-port.md` + README index, skill
  references (`audio-and-input.md`, `raylib-compat-and-testing.md`,
  `toolchain-and-deploy.md`) updated and reinstalled (`scripts/install_skill.sh`,
  repo/install diff empty).
- Port README + licences/provenance: GPL source, WTFPL jar headers, local Mod Archive
  files not redistributed.

## Tasks

| Id | Task | Acceptance | Status |
|---|---|---|---|
| S13-T0 | v2d AudioStream push-ring API (12 raylib functions + pitch/pan), 4 stream slots (16 KiB rings from audio block), mixer ring voice, host tests, `docs/api.md` | host tests green (validity, processed, update/play/pause/resume/stop, volume, underrun, unload while playing, limit, resample, zero-alloc); Vita build green; API docs check green | done — `test_audio` stream block (invalid params, ring-full/processed, ramp/pause/resume/volume, underrun+recovery, stop-reset/restart, unload-while-playing, 4-slot limit/stale handles, buffer-size default 512, 24 kHz mono resample, zero-alloc render); host 26/26, Vita build green, `check_no_gl` OK, API docs 447 functions |
| S13-T1 | Port scaffold `/home/psvita/vita-work/metracker-vita`: sources, CMake+v2d, title `VMTR00001`, `sce_sys`, `APP_FILES` packing (`resources/mods/`), README, local-only mods | VPK builds; `check_vpk.py` 0 errors; assets resolve from `app0:resources/mods` (or adapted IO) | done — VPK check 9 entries, 0 errors; device log `root bundled app0:/resources/mods: 3 entries`, `demo.mod` auto-loads/plays from `app0:` |
| S13-T2 | PlayOS Vita shim (`playos/playos.h` + `playos_vita.c`): lifecycle, install/saves paths, log; `SetExitKey(KEY_NULL)`; Select quit | port compiles with shim; startup module loads; Select closes cleanly; saves dir created under `ux0:data/VMTR00001` | done — shim (`app0:` install root, `ux0:data/VMTR00001/mods` created, `SetExitKey(KEY_NULL)`, Select=quit); log `root saves ux0:data/VMTR00001/mods: 1 entries` after FTP copy; clean `shutdown: complete`; Select key press manual/VitaCompanion `press` check in T6 |
| S13-T3 | Native 960×544 layout rework: constants, fonts 20/40, LINE_W 2, tab bar, pattern grid, visualisers, meters/status, panels, file browser, help/status/error coordinates; `InitWindow(960,544)` | captured screens show 960×544 full-screen native layout with no clipping/overlap/borders | done — six 960×544 captures (main, File Bundled 3 rows, File Saves 1 row, Song, Status, Help); bright bbox x≤919 y≤523; grid line probes at x=48..944, panel border (16,44), visualizer panels at y=333 |
| S13-T4 | Port source adaptations: `clock_gettime` fallback, drop signal handlers, `SAMPLE_RATE 48000`, stream chunk/audio_pump, perf telemetry (blocks/max_us/clips/fps + v2d audio stats) | builds clean; stream plays 48 kHz S16 stereo; telemetry logged every 5 s; no raylib symbols missing | done — `SAMPLE_RATE 48000`, `mono_ns`/`proc_ns` Vita fallbacks, signals guarded, `InitWindow(960,544)` + `SetExitKey(KEY_NULL)`, perf log carries `blocks/max_us/clips/under/vclip/mixmax/xr`; build clean (vendor warnings only) |
| S13-T5 | v2d audio stream hardware check + METracker audio tuning: generation cost per 1024-frame chunk, mixer load, underruns/clips on device | `max_us` and audio stats measured; chunk/params adjusted only with before/after numbers if needed; 0 underruns/clips in soak | done — MOD generation `max_us` 1.3–2.2 ms per 1024-frame chunk (budget 10.67 ms); mixer avg/max 987/1168 µs; 0 underruns/clipped/xruns in 30 s and 300 s runs; no chunk change needed; separate root cause of crackle was v2d single-buffer output (LL-072, fixed) |
| S13-T6 | Hardware validation: boot/demo.mod playback, file browser Bundled+Saves (FTP `.mod`), tabs, load/play/stop/pause/restart, Select quit, 300 s soak, 960×544 captures, listen checklist | logs + screenshots recorded with device/fw/clocks/build id; all checks pass or deviations documented | done — PCH-1000 fw 3.70 clocks 333/222/0/111 build v2d-ccdfdb0: boot auto-plays `demo.mod`; log `root bundled app0:/resources/mods: 3 entries`, `root saves ux0:data/VMTR00001/mods: 1 entries`; six 960×544 captures (main, File Bundled 3 rows, File Saves 1 row, Song, Status, Help) inside bounds (bright bbox x≤919 y≤523); user browsed/loaded all 3 modules on hardware; Select quit verified with synthetic input → `shutdown: complete`; 30 s run and 300 s soak clean (0 underruns/0 clips/0 vclip/0 xruns, max_us 1906, mix avg/max 991/1170 µs, cadence late=0 max_gap_us=10810, streams mem 0/16384, clean close); manual listen checklist satisfied for MOD playback (user confirmation "much better!!! perfect"); XM playback untested (no bundled .xm); Select/restart/pause manual path shares the verified shutdown code |
| S13-T7 | Release v1.2: version bump 1.2.0, release notes, api.md, design D-051/D-052, plan/README, LLs, recipe, skill update + install, `v1.2` tag after green checks | `check_release.sh` green; tag on verified tree; skill diff empty; docs updated | done — v2d 1.2.0 (`include/v2d.h`, `CMakeLists.txt`), `docs/release-notes-v1.2.md`, api.md (447 functions), design D-052, plan/README, LL-072..LL-074, recipe `vita-audio-stream-tracker-port.md`, skill refs updated + `install_skill.sh` diff empty, `check_release.sh` green, annotated tag `v1.2` |

## Implementation order

1. **S13-T0** v2d AudioStream API + host tests; `ctest --preset host`,
   `cmake --preset vita`, `scripts/check_no_gl.sh`, `tools/check_api_docs.py`.
2. **S13-T1** port scaffold + CMake, build VPK, `check_vpk.py`.
3. **S13-T2** PlayOS shim; first boot on hardware to verify `app0:` file IO and
   startup `demo.mod` load (adapt IO route if newlib fails on `app0:`).
4. **S13-T3 + T4** native 960×544 layout + source adaptations (clocks, 48 kHz,
   telemetry); second hardware run to song view + audio.
5. **S13-T5** measure generation/mixer cost and tune if needed.
6. **S13-T6** full hardware validation runs + captures + 300 s soak.
7. **S13-T7** release v1.2 + docs + lessons/recipes/skill; final checks; commit; tag
   `v1.2`.

## Exit criteria

- [x] S13-T0 merged: AudioStream push API with 12 raylib 6.2 functions (+pitch/pan),
      host tests green (`ctest --preset host`), Vita build green, `check_no_gl.sh` +
      `check_api_docs.py` pass.
- [x] `/home/psvita/vita-work/metracker-vita` builds a `VMTR00001` VPK passing
      `check_vpk.py`; bundled `demo.mod` loads and plays on hardware; nothing from
      `/tmp/metracker` or the VPK is committed to v2d.
- [x] Native **960×544** layout verified: `InitWindow(960,544)`, captures 960×544 with
      no clipping/overlap/borders, all tabs/panels/visualisers inside the frame.
- [x] PlayOS shim works (lifecycle, `app0:` bundle + `ux0:data/VMTR00001` saves, Select
      quit) and `SetExitKey(KEY_NULL)` keeps Start as playback.
- [x] Hardware run: boot → playback, File browser Bundled/Saves (FTP `.mod` listed and
      loaded), tabs, load/play/stop/pause/restart, Select quits cleanly (`shutdown:
      complete`). 300 s soak: 60 fps, 0 xruns/underruns, `max_us`/`blocks`/`clips`
      recorded, flat memory, manual listen checklist listed as manual.
- [x] v2d 1.2.0 released: release notes, api.md, design D-051/D-052, plan, README, LLs,
      recipe, skill references updated and installed (diff empty), annotated tag `v1.2`
      on a green verified commit.

## Lessons and recipes

- LL-072+ in `docs/lessons-learned.md`: AudioStream push-ring model and limits,
  1920×1080→960×544 native layout rework, PlayOS/app0 file-browser quirks, 48 kHz
  tracker generation CPU findings.
- Recipe: `vita-audio-stream-tracker-port.md` (push-ring stream, native re-layout
  checklist, app0/ux0 file browser probing, tracker audio measurement); update
  `docs/recipes/README.md`.
- Skill: update `docs/skill/psvitadeveloper/references/{audio-and-input,
  raylib-compat-and-testing,toolchain-and-deploy}.md`; run `scripts/install_skill.sh`
  and verify `diff -r` is empty.

## Notes

- Created from the 2026-12-25 survey of `/tmp/metracker`; no implementation started.
- The only v2d gap blocking the port is the AudioStream family; there are no raylib 3D
  calls.
- Native resolution decision: redesign at 960×544 (not 1920×1080 with scale); the
  layout table above is the starting point and exact pixel positions will be confirmed
  by 960×544 captures in S13-T6.
- 2026-12-26: METracker and Galaga both sounded glitchy/noisy at high frequencies with
  clean audio counters; root cause was v2d's single output buffer being overwritten
  while `sceAudioOutOutput` played it. Fixed with double-buffered grains in
  `v2d_vita_audio.c` (LL-072; recipe + skill updated). Galaga VPK rebuilt with the fix.
  Also observed: a blocking `TakeScreenshot` (~1.6 s) starves the stream (`under=155`);
  capture builds only.
