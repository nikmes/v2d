# Embedded default font provenance

- Source: `DejaVuSans.ttf` (DejaVu fonts, https://dejavu-fonts.github.io/), Debian
  package `fonts-dejavu-core` 2:2.37-6+deb12u1, source sha256
  `ae7b7855e115a5966d8b1b3f80f254ccc117ec86f9965e202ee2940453837280`.
- Subset tool: `tools/subset_font.py` (fontTools 4.46.0), `--no-hinting`, no layout
  features, `notdef` outline kept.
- Codepoints (197): ASCII 0x20–0x7E, Latin-1 0xA0–0xFF, U+2588 █, U+2192 →, U+2665 ♥,
  U+2022 •, U+2605 ★, U+2713 ✓. All were verified present in the source font.
- Output: `DejaVuSans-subset.ttf`, 26,892 bytes, sha256
  `1fef398c5d9202d0ba6859bc47f011f64638b814366be7f410b6dbcd921cfdc9`.
- Licence: Bitstream Vera licence (DejaVu changes public domain) — see `LICENSE`.
- Embedded as `v2d_default_font_ttf[]` by `tools/embed_blob.py` (build product).
