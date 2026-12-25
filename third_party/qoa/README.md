# QOA

Vendored single-header QOA (Quite OK Audio) codec used by `src/core/v2d_decoder.c`.

- Upstream: https://github.com/phoboslab/qoa
- File: `qoa.h`
- Pinned commit: `e01e0657aa2759c920c13515b98aec67c712168a` (2026-12-06)
- Licence: MIT — see the header of `qoa.h`.
- Only the decoder API (`qoa_decode_header`/`qoa_decode_frame`) is used by the library;
  `tools/qoa_encode.c` compiles the same header on the host to generate fixtures.
