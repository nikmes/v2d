# Sprint 08 — Audio core

> Status: planned · Depends on: S01 · Deliverable: `sceAudioOut` device, mixer thread
> and WAV `Sound` API

## Goal

Build the audio foundation: output port, mixer thread with a lock-free command queue,
voices with pitch/pan/volume/loop, and raylib's `Sound` functions backed by WAV files.

## Scope / non-goals

In scope: `InitAudioDevice`/`CloseAudioDevice`/`IsAudioDeviceReady`,
`SetMasterVolume`, `LoadSound`, `UnloadSound`, `PlaySound`, `StopSound`,
`PauseSound`, `ResumeSound`, `IsSoundPlaying`, `SetSoundVolume`, `SetSoundPitch`,
`SetSoundPan`; WAV decode (`dr_wav`); mixer thread; audio memory block; stats.
Not in scope: streaming music and other codecs (S09), DSP effects, 3D audio.

## Tasks

| Id | Task | Acceptance | Status |
|---|---|---|---|
| S08-T1 | Audio device: `sceAudioOutOpenPort(MAIN, 512, 48000, STEREO)`, volume 0 dB, blocking `sceAudioOutOutput`, close; grain 512 (multiple of 64); reopen on error after delay; suspend/resume handled by blocking writes only | hardware: steady tone plays without glitches; no catch-up burst after sleep | planned |
| S08-T2 | Mixer thread and command queue: mixer pinned to a second user core; SPSC lock-free ring main→mixer for commands (play/stop/volume/...); no allocation, locks or I/O in the mixer; `v2d_audio_stats()` counters (voices, underruns, mix µs, errors) | host test: command ring ordering and full/empty handling; allocation counter zero during mix | planned |
| S08-T3 | Voice mixer: 32 voices; S16 stereo; linear/Hermite resampling for pitch; equal-power pan; volume; fade in/out; loop (whole and start/end); voice stealing by priority/age; saturating master volume | host golden tests: known PCM inputs → expected output for volume/pan/pitch/loop; hand-checked vectors | planned |
| S08-T4 | WAV sounds: `dr_wav` decode into the audio memory block; `Sound` struct compatibility; generation handles; unload acknowledgement before freeing; `LoadSound`/`UnloadSound`/play API; 4 MiB default audio budget config | host tests: WAV parse and unload lifecycle; hardware: overlapping SFX play and stop correctly | planned |
| S08-T5 | Example `audio_sound_loading` / simple SFX pad; hardware listen test and evidence | SFX audible, no clicks on start/stop; note recorded | planned |

## Exit criteria

- [ ] Mixer golden PCM and command-queue tests green; zero allocations in mix.
- [ ] Hardware: multiple sounds, pan, pitch and loop verified by ear/log.
- [ ] Audio stats and error path work; `check_no_gl.sh` passes.

## Notes
