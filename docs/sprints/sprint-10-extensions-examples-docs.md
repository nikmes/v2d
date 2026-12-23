# Sprint 10 — Extensions, examples and docs

> Status: planned · Depends on: S03–S09 · Deliverable: `v2d.h` extensions, example
> suite, template project and API documentation

## Goal

Complete the public surface with native extensions, prove raylib 2D source
compatibility with a set of ported examples, and ship the developer-facing docs and
project template.

## Scope / non-goals

In scope: `v2d.h` extensions (stats, flush, draw_sprites, atlas, log callback, vblank
interval, audio stats, screenshot if cheap), example ports and native examples, VPK
template, `docs/api.md`, compatibility notes, `NOTICE` for third-party licences.
Not in scope: new rendering features, 3D, shader language.

## Tasks

| Id | Task | Acceptance | Status |
|---|---|---|---|
| S10-T1 | Extensions: `v2d_stats`, `v2d_memory_stats`, `v2d_audio_stats`, `v2d_flush`, `v2d_draw_sprites`, `v2d_atlas_create/add/finalize/free`, `v2d_log_set_callback`, `v2d_set_vblank_interval`, `v2d_last_error`; each documented | host tests for atlas packing and sprite batch vertex output; mock checks flush path | planned |
| S10-T2 | Screenshot (optional): front-buffer readback to PNG via `stb_image_write`; drop to v1.1 if readback is slow/awkward | hardware screenshot matches screen; cost noted | planned |
| S10-T3 | Template project `templates/v2d_game`: CMake, `sce_sys` assets, title id placeholder, `vita_create_vpk`; builds with one command | fresh copy builds a VPK without edits to the library | planned |
| S10-T4 | Example suite: port at least 8 raylib 2D examples unchanged (shapes, textures, text, camera, input, audio) plus native examples (bunnymark, spritesheet, atlas, text layout, music player); record any source changes needed | all examples build; compatibility deviations listed in `docs/api.md` | planned |
| S10-T5 | Documentation: `docs/api.md` (function reference, key/gamepad mapping table, blend modes, file paths, audio formats, limitations), README quickstart, `NOTICE` third-party licences, design doc updated with final API | docs build/lint clean; every public function listed | planned |
| S10-T6 | Compatibility audit: list raylib 2D functions deliberately absent and behaviour differences; test a real raylib 2D example set | audit table in `docs/api.md`; examples pass | planned |
| S10-T7 | Host + mock suites complete; hardware run of every example; evidence recorded | all green; notes in this file | planned |

## Exit criteria

- [ ] Template project produces an installable VPK from a clean checkout.
- [ ] Every example builds and runs on hardware; deviations documented.
- [ ] API reference and third-party notices present.
- [ ] Full host test and GXM mock suites green; `check_no_gl.sh` passes.

## Notes
