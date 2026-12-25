# Recipe: Five-minute (300 s) music + SFX soak on hardware

**When** proving streaming music stays realtime and allocation-free over a long run on
a physical Vita.

**Steps**

1. Write an example (`examples/audio_soak`) that runs **18000 frames** at
   `SetTargetFPS(60)` (= 300 s). Load a short looped OGG (`LoadMusicStream`, default
   `looping = true`), `PlayMusicStream`, and call `UpdateMusicStream` every frame;
   play a short click `Sound` every 240 frames (4 s) to exercise SFX + music mixing.
2. Log `v2d_audio_stats()` + `GetMusicTimePlayed/Length` + `GetFPS` every 600 frames
   (10 s): `sounds`, `voices`, `buffers`, `mix_us avg/max`, `xruns`, `errors`,
   `reopens`, `stolen`, `music_live`, `underruns`, `decode_errors`, `mem/mem_peak`,
   `music_mem/music_mem_peak`. At the end stop/unload, log the final stats, and
   `CloseAudioDevice` so the close log lines (`audio:`, `music:`) are captured.
3. Deploy with assets installed once (`./scripts/deploy.sh install --vpk ...`); for the
   soak run with a log wait slightly longer than the app duration:
   `./scripts/deploy.sh --no-build --vpk build/vita/examples/audio_soak/v2d_audiosoak.vpk --log-wait=312`.
   The upload + promote takes ~10–20 s; if the console sleeps, wake it and rerun.
4. Grep the fetched log for the periodic lines and the close lines:
   - `xruns=0`, `errors=0`, `reopens=0`, `stolen=0` in every 600-frame line;
   - `underruns=0`, `decode_errors=0`, `music_live=1` while playing, 0 after unload;
   - `mem` and `music_mem` constant across all 31 samples (no drift/leak), and
     `memory` returns to 0 after unload;
   - `mix_us avg/max` well below the 10.67 ms buffer period (with one music voice
     ~1.0 ms avg / ~1.2–2.0 ms max);
   - `GetMusicTimePlayed` wraps 0.0–0.5 s continuously; `fps` ~60 (or 59–60 with the
     vblank-paced display);
   - final lines include `music: live=0 underruns=0 decode_errors=0 mem=0/...` and
     `AUDIO: Device closed successfully`, no new core dump (`deploy.sh` fails on one).
5. Record device, firmware, clocks, build id, and the line samples in the sprint
   file. Audibility, loop seamlessness, clicks, and suspend/resume remain a manual
   listen checklist (tooling cannot hear).

**Verify** — the soak log has ~31 samples over 300 s with zero xruns/underruns/decode
errors, stable memory, 60 fps display, and a clean close.

**Pitfalls** — 300 s is wall-clock time in the frame loop; if you give a shorter
`--log-wait` you only capture the partial log (the app is still running). The
VitaCompanion `quit` during fast-loop deploys kills a running soak; don't deploy
another VPK until the previous run finished. Sleep on the console looks like an
unreachable console at preflight (retry after waking). Do not derive fps from the
total elapsed time including startup (`CloseWindow: avg` shows ~58 fps because of
startup/shader load; per-frame `frame=... fps=60` lines are the steady-state number).
