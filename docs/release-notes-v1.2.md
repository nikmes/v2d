# v2d 1.2.0 release notes

Additive compatibility release driven by a second raylib 2D port (the local METracker
module player, Sprint 13) plus a critical audio-output fix found while listening to
both ports.

## Highlights

- **raylib `AudioStream` push API** (`LoadAudioStream`, `IsAudioStreamValid`,
  `UnloadAudioStream`, `UpdateAudioStream`, `IsAudioStreamProcessed`, `PlayAudioStream`,
  `PauseAudioStream`, `ResumeAudioStream`, `IsAudioStreamPlaying`, `StopAudioStream`,
  `SetAudioStreamVolume`, `SetAudioStreamPitch`, `SetAudioStreamPan`,
  `SetAudioStreamBufferSizeDefault`). Up to 4 streams; S16 mono/stereo at any sample
  rate (linear resampled to 48 kHz in the mixer); each stream has a power-of-two ring
  from the 4 MiB audio block sized `next_pow2(max(4 * chunk, 4096))` frames with
  `chunk = SetAudioStreamBufferSizeDefault` (default 1024; 48 kHz stereo = 4096 frames
  = 16 KiB). `UpdateAudioStream` appends `min(frames, free)` frames;
  `IsAudioStreamProcessed` is true when the ring has room for one chunk;
  `StopAudioStream` waits for the mixer ack and resets ring/position so the next play
  starts at frame 0; a starved playing stream outputs silence and counts an underrun
  (`V2dAudioStats.streams_live`, `stream_underruns`; close log adds a `streams:` line).
- **Audio output double-buffer fix (LL-072)**: v2d rendered the next grain into the same
  static buffer that `sceAudioOutOutput` was still playing (`sceAudioOutOutput` returns
  while the submitted grain is being output). That corrupted ~90 % of every grain and
  made all v2d audio sound noisy/glitchy at high frequencies while xruns, underruns,
  clipped and cadence counters stayed at zero. The mixer thread now alternates two
  64-byte-aligned 512-frame grains; user-confirmed fix in METracker and Galaga.
- **METracker port validation**: the local port at `/home/psvita/vita-work/metracker-vita`
  (title `VMTR00001`) runs the bundled `demo.mod` at 60 fps on a physical Vita with a
  native **960×544** layout and the PlayOS Vita shim (`app0:` module root,
  `ux0:data/VMTR00001/mods` saves, `SetExitKey(KEY_NULL)`, Select quits). Newlib POSIX
  file APIs (`opendir`/`readdir`/`stat`/`access`/`open`/`read`/`fopen`) work on both
  `app0:` and `ux0:` (LL-073).

## Compatibility with raylib 6.2

- raylib 6.2 public functions: 619
- v2d `include/raylib.h` functions: **424** (400 shared + 24 superset helpers)
- Deliberately absent: **219** (categorised in `docs/api.md`; the 14 AudioStream
  functions moved out of "Audio streams / wave editing", which now lists 13 remaining:
  callbacks/processors, wave editing, `UpdateSound`, `ExportWave*`)
- Documented public functions: 447 (`tools/check_api_docs.py`)
- Unchanged: fixed SceGxm shader family (no GLSL/3D), no mouse/gestures, FLAC/XM/MOD
  decoders absent in v2d.

## Audio notes

- `sceAudioOutOutput` on Vita returns once the submitted grain is queued, not when it has
  finished playing: always alternate two output buffers (LL-072). Counters cannot detect
  that race.
- The MAIN port accepts **48 kHz only**; non-48 kHz stream/sound sources are linearly
  resampled (for best fidelity generate/convert assets at 48 kHz so the mixer step is
  1.0). METracker generates jar_mod/jar_xm PCM at 48 kHz.
- `TakeScreenshot` blocks the calling thread ~1.6 s (display queue finish + VMD sync); a
  push stream fed from the main loop drains and underruns during capture. Normal play is
  unaffected; keep capture behind debug switches (LL-074).

## Validation

- Host tests: 26/26 (`ctest --preset host`), including the new `test_audio` AudioStream
  block (invalid params, ring-full/processed threshold, ramp/pause/resume/volume,
  underrun + recovery, stop-reset/restart, unload while playing, 4-slot registry and
  stale handles, buffer-size default 512, 24 kHz mono resample, zero-alloc render).
- Release checks: `scripts/check_release.sh` — host tests, `check_no_gl.sh`, API docs
  (447 functions), example VPK checks, frame-path invariants.
- Hardware (PCH-1000, fw 3.70, default clocks 333/222/0/111, build `v2d-ccdfdb0`):
  METracker boots and auto-plays bundled `demo.mod` (MOD, 3 patterns, 4 channels) at
  60 fps; log `root bundled app0:/resources/mods: 3 entries`,
  `root saves ux0:data/VMTR00001/mods: 1 entries` (module copied over FTP); six 960×544
  captures (main, File Bundled with 3 rows, File Saves with 1 row, Song, Status, Help)
  verified full-screen with all text inside bounds (bright bbox x≤919, y≤523);
  module generation `max_us` 1.3–2.2 ms per 1024-frame chunk; mixer avg/max
  987/1168 µs; 30 s run 0 underruns/0 clipped/0 xruns, clean close; 300 s soak:
  17,940 frames / 299 windows at 60 fps, 13,846 generated chunks, `max_us=1906`,
  `clips=0`, `under=0`, `vclip=0`, `xr=0`, mixer avg/max 991/1170 µs, 28,139 audio
  buffers, cadence `late=0 max_gap_us=10810`, `streams: live=0 underruns=0`, clean
  `shutdown: complete`. Select quit verified with synthetic input (`press select`). Galaga rebuilt with the fixed library and deployed:
  60 fps, 17 sounds + 6 tracks, 0 clipped/xruns/underruns. Manual listen checklist:
  Select quit (same shutdown path as auto-exit), loop/restart, XM playback (no bundled
  `.xm`).

## Known limitations / backlog

- AudioStream callbacks/processors, `UpdateSound`, wave editing and FLAC/XM/MOD decoders
  remain absent in v2d; ports bring their own module decoders (METracker vendors
  `jar_xm`/`jar_mod`, WTFPL).
- `jar_mod` plays MOD samples with nearest-neighbour stepping and uses integer
  `sampleticksconst = 3546894 / 48000` (73), giving a ~1.2 % flat pitch at 48 kHz vs
  44.1 kHz; linear interpolation was considered and is deferred.
- Native CRT post-process for Galaga remains in the backlog.
- METracker port is local only: the bundled Mod Archive modules (`axelf.mod`,
  `the_cure_for_sanity.mod`) are not redistributed with v2d.
