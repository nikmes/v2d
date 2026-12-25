# dr_wav

Vendored single-header WAV decoder used by `src/core/v2d_audio.c`.

- Upstream: https://github.com/mackron/dr_libs
- File: `dr_wav.h`, version 0.14.7
- Pinned commit: `dfbebc36e7a17a0f9511798c1bd77d96f0e74413` (2026-11-26)
- Licence: public domain or MIT-0, at your option — see the header of `dr_wav.h`.
- Compiled in one TU (`src/core/v2d_drwav.c`) with `DR_WAV_IMPLEMENTATION` and
  `DR_WAV_NO_STDIO` (memory decode via `drwav_init_memory` only). The header is not
  modified; update by replacing the file and this pin.
