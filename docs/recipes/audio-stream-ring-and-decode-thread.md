# Recipe: Music stream ring, epoch seek handshake and decode thread

**When** streaming compressed music on a hardware audio thread without locks,
allocation or file I/O in the mixer.

**Steps**

1. **Compressed source:** `LoadMusicStream` reads the file once (`LoadFileData`) and
   adopts the buffer; `LoadMusicStreamFromMemory` copies it. Cap 32 MiB; no file I/O
   after load. Allocate from the 4 MiB audio block when possible, else heap; track
   bytes in `music_mem_used/peak` via the audio stats.
2. **Ring per stream:** 64 KiB from the 4 MiB audio block (`V2D_AUDIO_MAX_MUSIC 4`,
   ≤256 KiB), S16 frames, power-of-two capacity `65536/(channels*2)` (16384 stereo,
   32768 mono) so index = `frame_pos & (capacity-1)`. Shared state in
   `V2dMusicShared` (`src/core/v2d_music.h`): atomics `write_pos` (decode),
   `read_pos` (mixer), `epoch`/`epoch_ack`, `seek_pos`, `state` (0 stopped / 1
   playing / 2 paused), `looping`, `eof`, `primed`, `frames_played`, `underruns`,
   `decode_errors`.
3. **Decode command ring:** main→decode SPSC ring of 32 entries (`SEEK`, `REWIND`,
   `UNLOAD`); mixer command ring (S08) gains `MUSIC_PLAY/STOP/PAUSE/RESUME/SET_VOLUME/
   SET_PITCH/SET_PAN/FREE`. Main thread updates slot flags/generation; handles stay
   opaque in `Music.stream.buffer`.
4. **Seek/epoch handshake (lock-free):** decode thread runs `decoder.seek(target)`
   (QOA quantizes), sets `write_pos = seek_pos = actual`, clears `eof`, increments
   `epoch`, waits for `epoch_ack == epoch` (1 ms sleeps, ≤100 ms). The mixer at the
   start of `v2d__audio_render` (`music_sync_epochs`) sees a new epoch, sets
   `read_pos = seek_pos`, resets `frames_played` and the music voice resampler
   (`v2d__mixer_music_epoch`), writes `epoch_ack`, then reads only post-seek data.
   `SeekMusicStream` also stores `frames_played = target` immediately so
   `GetMusicTimePlayed` reflects the seek before the next buffer.
5. **Service loop:** `v2d__audio_music_service()` drains decode commands, then while a
   stream is playing and its epoch is acked fills the ring up to 4096 frames per step
   (`decoder.read`); at decoder EOF with `looping` it calls `decoder.seek(0)` and keeps
   writing seamlessly (gapless ring); with `!looping` it sets `eof`; on loop-rewind
   failure it sets `eof` and increments `decode_errors`. After the first fill it sets
   `primed`, so underrun accounting only starts once playback really began. Free
   space is `capacity - (write_pos - read_pos)`; stale `read_pos` only makes it
   conservative.
6. **Mixer music voice:** same 32-voice mixer; reads the ring with linear
   interpolation, mono→stereo, equal-power pan, 32-frame ramps, volume × master,
   round/saturate. If the mixer needs a frame beyond `write_pos` and `!eof`, output
   silence, hold position and count `music_underruns` once per render buffer. On
   non-loop EOF the voice sets state stopped and `frames_played = 0`. `frames_played`
   advances in whole source frames (accumulator), wraps modulo `frameCount` while
   looping.
7. **Vita threads:** `v2d_decode` created in `InitAudioDevice` (priority
   `0x10000100`, 64 KiB stack, pinned `SCE_KERNEL_CPU_MASK_USER_2` = 0x40000, logged)
   loops `service()` then `DelayThread(busy ? 2000 : 10000)`. Mixer thread stays on
   `USER_1` (0x20000). `CloseAudioDevice` joins decode first, then mixer, then frees
   music state; `UnloadMusicStream` kills the handle, enqueues mixer `MUSIC_FREE` and
   decode `UNLOAD`, waits for acks (bounded), then frees the ring/compressed
   buffer/decoder.
8. **Per-buffer hoisting in the mixer:** compute `cosf/sinf` pan gains, the resample
   `step`, and load music atomics (`write_pos`, `eof`, `looping`, `primed`, totals)
   once before the sample loop; publish `frames_played`/`read_pos` once after it.
   Keep the gain multiply order `((cos*vol)*fade)*master` so golden tests stay
   bit-identical. This cut one-voice mix time from ~1393 µs to ~1019 µs (LL-046).

**Verify** — host `test_music` (decode fixtures, Play/Seek/Pause/Resume/Stop/Loop/
non-loop/Unload/stale handle/4-stream limit/underrun/zero-alloc); hardware
`audio_music_spike` (decode thread mask 0x40000, RTF, checksums, 60 fps, 0 underruns);
`audio_music_stream` (seek 0.25→0.250, pause 0.242, loop wrap, non-loop end stopped
and time 0, 0 xruns/underruns/decode_errors).

**Pitfalls** — never call `vdpm`/file/decoder open on the audio threads; decoders
allocate at open/seek only (audited — never in mixer/render). Reading `write_pos`
once per buffer means a ring that empties mid-buffer underruns for the rest of that
buffer (>0.1 frame of audio) — harmless and simpler than per-sample atomics. Don't
publish `read_pos` before the data was actually consumed: stale is safe, ahead is a
race. `SetMusicLooping` does not exist in raylib 6.2: users set `Music.looping` and
`UpdateMusicStream` syncs it. `frames_played` is only written by the mixer (and the
synchronous seek store); decode never touches it. Threads: pass the affinity mask as
`sceKernelCreateThread`'s 6th argument — a `ChangeThreadCpuAffinityMask` on a dormant
thread is discarded at start (LL-047); read the mask back after start to confirm.
