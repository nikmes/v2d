# Recipe: Vita `sceAudioOut` device + pinned mixer thread

**When** building a low-latency software mixer on PS Vita that paces itself with a
blocking audio port and runs off the main thread.

**Prerequisites** — `psp2/audioout.h`, `psp2/kernel/threadmgr.h`, `psp2/kernel/cpu.h`;
a physical Vita to confirm port/timing (audibility needs a human listener).

**Steps**

1. Allocate the 4 MiB audio block from MAIN (`sceKernelAllocMemBlock("v2d_audio_buf",
   USER_RW, 4 MiB, NULL)` + `sceKernelGetMemBlockBase`) before starting the thread;
   attach it to the portable audio core (registry/mixer/ring).
2. Create the mixer thread with the affinity mask in the 6th argument:
   `sceKernelCreateThread("v2d_audio", entry, 0x10000100, 0x10000, 0,
   SCE_KERNEL_CPU_MASK_USER_1, NULL)` (mask `0x20000`, second user core), start it,
   then log `sceKernelGetThreadCpuAffinityMask(tid)` readback. A pre-start
   `sceKernelChangeThreadCpuAffinityMask` is discarded at start (LL-047).
3. Inside the thread: `sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_MAIN, 512, 48000,
   SCE_AUDIO_OUT_MODE_STEREO)` (returns the port; config reads back len/freq/mode);
   loop: drain command ring → render 512 stereo S16 frames into one of **two**
   static buffers (alternate each grain) → measure render time →
   `sceAudioOutOutput(port, buf)` (blocks ~10.4 ms per block after the first immediate
   call) → handle errors by recording a counter, waiting
   ~250 ms, releasing and reopening the port. Keep logging/allocation/locks out of the
   thread; publish diagnostics via atomics.
4. Shutdown: set a quit flag/command; on loop exit call
   `sceAudioOutOutput(port, NULL)` to drain the last buffer (rest sample 256 → 0),
   then `sceAudioOutReleasePort`, exit; main joins with `sceKernelWaitThreadEnd` and
   deletes the thread.
5. Platform ops lookup: reference the platform getter **strongly** from the core (a
   weak undefined reference does not extract the platform object from a static
   archive). Host tests supply a stub returning NULL.
6. Runtime stats: per-buffer mix time (avg/max), `xrun` = mix > 10.67 ms (512/48000)
   or output error, buffers/frames, errors/reopens; log at `CloseAudioDevice`.

**Verify** — `audio_spike`: open ret 7, config len/freq/mode 512/48000/1, 94 blocks in
1001.9 ms (~10.4 ms cadence, first 0.2 ms), rest 256 → 0 after drain, release 0,
thread mask `0x20000`; `audio_sound_loading`: 948 buffers in 10.15 s, mix avg 364 µs
/ max 1631 µs, 0 xruns/errors, clean close.

**Pitfalls** — grain must be a multiple of 64 (512 is safe; 480 fails `0x80260006`);
the first `sceAudioOutOutput` returns immediately, so don't average it as a period;
**double-buffer the grain (LL-072)**: `sceAudioOutOutput` returns while the submitted
buffer is still playing, so rendering the next grain into the same buffer corrupts
~90% of every grain (harsh high-frequency noise with 0 xruns/underruns/clipped);
a weak platform-ops reference silently disables audio on device (LL-042); no
`InitWindow` dependency is needed for `InitAudioDevice`.

**Pitfall (LL-047)** — pass `SCE_KERNEL_CPU_MASK_USER_1` (or USER_2) in
`sceKernelCreateThread`'s 6th argument and read the mask back **after** start.
Calling `sceKernelChangeThreadCpuAffinityMask` on a dormant thread looks successful
(before-start readback returns the mask) but `sceKernelStartThread` resets it to the
create-time affinity, so a pre-start change silently leaves the thread unpinned.
