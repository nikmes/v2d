# Recipe: AudioStream push API + tracker port (METracker)

**When** a raylib 2D app pushes its own PCM through `AudioStream`
(`LoadAudioStream`/`IsAudioStreamProcessed`/`UpdateAudioStream`/`PlayAudioStream`) and
needs a native 960×544 layout and a PlayOS-style Vita shim (METracker, S13).

**Prerequisites** — v2d 1.2+ (AudioStream push API), VitaSDK, console for captures
and listen tests. Keep app assets local if their licence is unclear (Mod Archive
modules here are local-only).

**Steps**

1. **v2d AudioStream semantics** (`src/core/v2d_audio.c`): up to
   `V2D_AUDIO_MAX_STREAMS` (4) streams; ring = `next_pow2(max(4*chunk, 4096))` frames
   from the 4 MiB audio block where `chunk` is `SetAudioStreamBufferSizeDefault`
   (default 1024; 48 kHz stereo → 4096 frames = 16 KiB). `UpdateAudioStream` copies
   `min(frames, free)`; `IsAudioStreamProcessed` = `free >= chunk`; `Play`/`Resume`/
   `Pause`/`Stop` update state synchronously and queue `CMD_STREAM_*` to the mixer
   thread; `Stop` acks the mixer, then resets ring/read/write/primed so a restart begins
   at frame 0; starved streams output silence and count `stream_underruns`. Use the
   music-voice slots `V2D_AUDIO_MAX_MUSIC + stream_slot` in the mixer so music and
   streams do not collide.
2. **Producer pump** (app main loop, after input): if `IsAudioStreamProcessed`, generate
   a chunk and `UpdateAudioStream(stream, pcm, chunk)`; loop at most 2 chunks per frame;
   call `PlayAudioStream` right after the first push (METracker pre-fills 2 chunks then
   plays). Match the generator rate to the stream rate: set the port's `SAMPLE_RATE` to
   48000 so jar_xm/jar_mod generate at the MAIN output rate and mixer step is 1.0.
3. **PlayOS shim** (`platform/playos/playos.h` + `playos_vita.c`): lifecycle poll/wait
   → `WindowShouldClose()`/`TERMINATE`; install path `"app0:"`; saves path
   `v2d_user_dir()` with `sceIoMkdir` for `<saves>/mods`; `PLAYOS_LOG_*` → `TraceLog`.
   Call `SetExitKey(KEY_NULL)` because Start (`KEY_ESCAPE`) is playback; use Select
   (`KEY_TAB` / `GAMEPAD_BUTTON_MIDDLE_LEFT`) as the quit control.
4. **File IO** (LL-073): newlib `opendir`/`readdir`/`stat`/`access`/`open`/`read` and
   `fopen` work on `app0:/resources/mods/...` and `ux0:data/<TITLE>/mods/...`; keep the
   paths verbatim and pack modules with `v2d_add_vpk(... APP_FILES)` under
   `resources/mods/`.
5. **Native 960×544 re-layout**: halve a 1920×1080 design and spend the extra 4 rows on
   vertical spacing: fonts 20/40, `LINE_W 2`, tabs `y=2 h=34`, header rule `y=38`,
   pattern rows `y=40+r*36` (8 rows, x `48+c*224`), visualiser `VIS_Y=332`, `VIS_H=140`,
   `VIS_PANEL_W=320`, `GRAPH_Y=358`, `GRAPH_H=112`, waterfall `baseY 466`, step 9.2,
   half-width 132, meters `y=480`, status `y=506`; panel `16,44,928,484`, header
   `18,46,924,32`, rule `y=80`, file rows 12×32 from `y=88`, scrollbar `x=932`,
   panel status `y=496`; song/status text `x=32` at `y=100/148/196/244`; help lines
   `y=96..296`; error title `(340,200)` msg `(60,280)`. Use `InitWindow(960, 544, ...)`.
6. **Capture tour for validation**: add build switches `METRACKER_DEBUG_VIEW` (sets a
   panel before the loop) and `METRACKER_CAPTURE_FRAME`, or a tour that switches view at
   frames 120/240/… and calls `TakeScreenshot(name)` **after** the frame that was drawn
   with the new view (remember `frame_no++` happens after `EndDrawing`; comparing
   `frame_no == target` there captures the previous view, LL-074). Screenshots block
   ~1.6 s and starve the stream — debug builds only.
7. **Measure**: log `fps`, `blocks`, `max_us` (generation chunk), `clips`, `under`, and
   `v2d_audio_stats` `vclip/mixmax/xr` every 5 s; run a 300 s soak with an auto-exit
   switch and check clean `audio:`/`streams:` close lines.

**Verify** — host `test_audio` stream cases (pass-through ±1 LSB, processed threshold,
pause/resume, stop/restart, underrun+recovery, unload-while-playing, 4-slot limit,
24 kHz resample, zero-alloc); device: `app0:` 3 bundled mods and Saves 1 FTP-copied mod
listed, `demo.mod` auto-plays at 60 fps with `under=0 vclip=0 xr=0`, captures 960×544
with all six views inside bounds (bright bbox x≤919, y≤523), 300 s soak clean.

**Pitfalls** — `TakeScreenshot` stalls audio (LL-074); single-buffer audio output makes
all audio crackle (LL-072); `frame_no` capture off-by-one; `SetExitKey(KEY_ESCAPE)`
default would make Start quit; jar_mod MOD generation costs ~1.4–2.1 ms per 1024-frame
chunk (≤10.67 ms budget) with `sampleticksconst` integer rounding at 48 kHz
(3546894/48000 = 73, a ~1.2% flat pitch vs 44.1 kHz); `jar_mod_setcfg(m, 48000, 16, 1,
1, 1)` output is stereo S16.
