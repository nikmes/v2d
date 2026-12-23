# Sprint 06 — Text and fonts

> Status: planned · Depends on: S04 · Deliverable: TrueType fonts, glyph atlas, text
> drawing and measuring, embedded default font

## Goal

Make text a first-class batched primitive: load TTF fonts, rasterize glyphs into A8
atlas pages, draw UTF-8 strings with raylib's `DrawText`/`DrawTextEx` and measure them.

## Scope / non-goals

In scope: `Font` struct compatibility, `GetFontDefault`, `LoadFont`, `LoadFontEx`,
`UnloadFont`, `DrawText`, `DrawTextEx`, `MeasureText`, `MeasureTextEx`, `DrawFPS`,
`SetTextLineSpacing`; stb_truetype; glyph cache keyed by `(font, size, codepoint)`;
A8 atlas pages; UTF-8 decoding; embedded default TTF. Not in scope: SDF fonts, shaping,
ligatures, RTL (documented as unsupported).

## Tasks

| Id | Task | Acceptance | Status |
|---|---|---|---|
| S06-T1 | Font loading: choose and embed a small TTF with a redistributable licence (SIL OFL or public domain); record licence in `NOTICE`/README; `LoadFont`, `LoadFontEx` (codepoint subset), `UnloadFont`; default font via `GetFontDefault` | default font works with no files; licence text included; load failure logs cleanly | planned |
| S06-T2 | Glyph rasterization and atlas: stb_truetype per `(font, pixel size, codepoint)`; A8 atlas pages (1024x1024, shelf packing); upload via texture path; `mask` program (A8 → premultiplied white × vertex colour); glyph metrics (advance, bearing, size) | host tests: metric values for known glyphs, atlas page overflow allocates a second page, eviction policy documented | planned |
| S06-T3 | Text drawing: UTF-8 decode, line breaks, spacing, `DrawText` (default font, size scaling), `DrawTextEx` (font, position, size, spacing, tint); glyph quads go through the batcher in order; `DrawFPS` | host test: quads for a string are emitted in codepoint order and share the atlas texture key; visual check matches reference | planned |
| S06-T4 | Measuring: `MeasureText`, `MeasureTextEx` using the same advance/kerning-free metrics as drawing; `SetTextLineSpacing`; consistent with `DrawTextEx` | host tests assert measure(w,h) equals the drawn quad extents for ASCII and UTF-8 samples | planned |
| S06-T5 | Caching and lifetime: glyph cache hit path without re-rasterizing; font unload retires atlas textures via fence; memory reported in stats | 60 s text-heavy example shows no heap/atlas growth; mock checks deferred unload | planned |
| S06-T6 | Examples `text_font_loading`, `text_simple`, `text_unicode`; hardware run and evidence | examples render correctly on hardware; note recorded | planned |

## Exit criteria

- [ ] Text renders through the batcher in one run per atlas page.
- [ ] UTF-8, measure and line spacing tests green.
- [ ] Default font embedded with licence notice; no external file required.
- [ ] Hardware note recorded; host tests and `check_no_gl.sh` pass.

## Notes
