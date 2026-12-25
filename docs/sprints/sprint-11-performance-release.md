# Sprint 11 — Performance and release gate

> Status: planned · Depends on: S10 · Deliverable: measured benchmark suite,
> performance fixes justified by measurement, and the v1.0 release gate

## Goal

Measure the library on hardware, optimise only what the measurements justify, run the
release checks, and tag v1.0.

## Scope / non-goals

In scope: benchmark suite (bunnymark, shapes, text, blit, audio soak), per-frame stats
and GPU timing, targeted optimisations (NEON quad transform, state/batch tuning, glyph
cache), release checklist, known limitations, tag. Not in scope: new features.

## Tasks

| Id | Task | Acceptance | Status |
|---|---|---|---|
| S11-T1 | Benchmark program: bunnymark at 1k/5k/10k sprites, shape stress, text page, full-screen blit; prints frame ms, fps, draws, vertices, texture/program switches, pool usage; CLI/route options; records device/firmware/clocks/build id | runs on hardware; results table added to sprint notes | planned |
| S11-T2 | Measurement: baseline numbers for each benchmark at 444/222/222/166 MHz; identify the bottleneck (CPU record vs GPU fill vs switches) from stats and GPU timing | baseline recorded with raw data path | planned |
| S11-T3 | Optimisations driven by data: NEON corner transform/vertex write, glyph cache hit path, batch cap and ring sizing, state-cache gaps, atlas size; each change measured before/after | every accepted change has before/after numbers; rejected ideas recorded | planned |
| S11-T4 | Soaks and invariants: 300 s music+SFX soak (0 underruns), 5 min sprite/text stress (flat heap/VRAM), allocation counter zero in frame path, `sceGxmFinish` absent from loop, `check_no_gl.sh` pass, `check_vpk.py` pass | all checks pass with logs | planned |
| S11-T5 | Release: version v1.0, release notes, README final build/run, known limitations (shader set fixed, no 3D, `libshacccg.suprx` requirement, undocumented behaviours), tag `v1.0` | tag exists; docs match the build | planned |
| S11-T6 | Skill promotion: finalize `docs/skill/psvitadeveloper/` (self-contained `references/`, no repo-relative links), install to `~/.kimi-code/skills/psvitadeveloper/`, verify it loads and update `docs/skill/README.md` | installed skill directory exists; `SKILL.md` valid; repo draft and installed copy match | planned |

## Acceptance targets

- 60 fps empty and typical 2D frames under `SetTargetFPS(60)`.
- Bunnymark: 5,000 animated sprites at ≥ 60 fps target; report measured numbers for
  1k/5k/10k regardless of outcome.
- 0 audio underruns over 300 s; flat memory over the stress soak.
- No `sceGxmFinish` in-loop; no malloc in frame path; no GL symbols.

## Exit criteria

- [ ] Benchmark data recorded on a physical Vita with environment details.
- [ ] Every optimisation has before/after evidence.
- [ ] All release checks pass; v1.0 tagged; known limitations documented.

## Notes
