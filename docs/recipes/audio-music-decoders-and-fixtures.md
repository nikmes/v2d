# Recipe: Music decoders (WAV/OGG/MP3/QOA) and deterministic fixtures

**When** adding streaming music formats with uniform memory-only decoding and
host/device-verifiable PCM.

**Steps**

1. Vendor permissive decoders with pinned commits in `third_party/` (README + NOTICE):
   `stb_vorbis.c` v1.25 (stb `21866938…`), `dr_mp3.h` v0.7.5 (dr_libs `dfbebc36…`),
   `qoa.h` (phoboslab/qoa `e01e0657…`); WAV reuses `dr_wav` v0.14.7. Keep each
   implementation in its own wrapper TU with `*_NO_STDIO` (`src/core/v2d_stbvorbis.c`,
   `v2d_drmp3.c`; QOA's `QOA_IMPLEMENTATION` lives in `v2d_decoder.c`) so the library
   never touches the filesystem. Define `DR_MP3_NO_SIMD` (LL-044).
2. Wrap them behind one interface (`src/core/v2d_decoder.h/.c`):
   `v2d__decoder_open(&dec, ext, data, size)`, `.rate/.channels/.total_frames`,
   `v2d__decoder_read(&dec, out, frames)` (S16 interleaved, native rate/channels),
   `v2d__decoder_seek(&dec, frame, &actual)`, `v2d__decoder_close`. Reject unknown
   extensions, bad headers and channels > 2 with a warning.
   - WAV: `drwav_init_memory` + `drwav_read_pcm_frames_s16`; pre-check the RIFF data
     chunk against the file size (truncated files).
   - OGG: `stb_vorbis_open_memory` + `stb_vorbis_get_samples_short_interleaved`;
     `stb_vorbis_stream_length_in_samples` for frameCount; seek linearizes.
   - MP3: `drmp3_init_memory`, `drmp3_read_pcm_frames_s16`, `drmp3_seek_to_pcm_frame`;
     `drmp3_get_pcm_frame_count` scans once at open.
   - QOA: write a small frame reader using `qoa_decode_header`/`qoa_decode_frame`
     into S16 (`QOA_NO_STDIO`); frame length `QOA_FRAME_LEN = 5120`; seek quantizes
     down to a frame boundary and reports `actual`; last frame is short
     (`qoa_max_frame_size` bytes otherwise).
3. Fixtures (`tools/gen_music_fixtures.py`, `tools/qoa_encode.c`): generate 0.5 s
   deterministic tones (48 k mono 440 Hz amp 12000; 44.1 k stereo 330 Hz amp 10000;
   22.05 k mono 660 Hz amp 10000) plus `bad.{ogg,mp3,qoa}` and `six_channel.ogg`.
   ffmpeg: `-c:a libvorbis` / `-c:a libmp3lame` with `-fflags +bitexact -flags:a
   +bitexact` so files are reproducible; WAV written by Python; QOA encoded by the
   host helper compiled ad hoc against `third_party/qoa/qoa.h`.
4. Record FNV-1a checksums over the S16 bytes (byte-wise) computed from the committed
   decoders, and re-check them on the device (the `audio_music_spike` example decodes
   each format through the real interface and compares). Current values:
   mono 48 k WAV `0x8C07D125`, OGG `0xC2867A75`, MP3 `0x2BD0E548`, QOA `0x2716B2CA`;
   stereo 44.1 k WAV `0x289A4495`, OGG `0xDB4EE1A1`, MP3 `0xEA5FDC7D`; 22.05 k mono WAV
   `0x84D74086`, QOA `0x9D849F52`.
5. Host tests (`tests/test_music.c`): frame counts/rates/channels, full-decode
   checksum, EOF returns 0, seek to 50%/tail matches the full-decode tail, QOA seek
   `actual == (target/5120)*5120`, bad/six-channel rejected.

**Verify** — `ctest --preset host --run-test test_music`; on hardware
`audio_music_spike` logs `tone48k_s16_mono.mp3 ... checksum=0x2BD0E548 expect=0x2BD0E548
match=1` for all four formats.

**Pitfalls** — dr_mp3's SSE and NEON `f32→s16` paths round differently by 1 LSB
(`_mm_cvtps_epi32` vs add-0.5), so a host checksum will never match ARM unless you
define `DR_MP3_NO_SIMD` (LL-044); `-ffp-contract=off` alone did not fix it. QOA seek
is frame-granular (5120 samples), so tests must compare against the quantized offset.
`stb_vorbis_get_samples_short_interleaved` returns frames (samples per channel), not
samples; `qoa_decode_frame` returns consumed bytes, not frames. OGG `six_channel.ogg`
must be rejected at open, not at first read.
