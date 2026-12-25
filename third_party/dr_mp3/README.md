# dr_mp3

Vendored single-header MP3 decoder used by `src/core/v2d_decoder.c`.

- Upstream: https://github.com/mackron/dr_libs
- File: `dr_mp3.h`, version 0.7.5
- Pinned commit: `dfbebc36e7a17a0f9511798c1bd77d96f0e74413` (2026-11-26)
- Licence: public domain or MIT-0, at your option — see the header of `dr_mp3.h`.
- Compiled in one TU (`src/core/v2d_drmp3.c`) with `DR_MP3_IMPLEMENTATION` and
  `DR_MP3_NO_STDIO` (memory decode via `drmp3_init_memory` only). Do not edit it.
