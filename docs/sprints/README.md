# v2d sprints

One sprint per coherent deliverable, typically 3–6 working days. Each sprint file has:
goal, scope/non-goals, a task table (`Id | Task | Acceptance | Status`), exit criteria,
and notes (deviations, evidence).

Status values: `planned` · `doing` · `done` · `dropped` · `blocked`.
Sprint close requires the sprint file, `docs/lessons-learned.md` and `docs/recipes/` to
be updated (or explicitly state "no new lessons or recipes").

| Sprint | Title | Depends on | Status |
|---|---|---|---|
| [S00](sprint-00-kickoff.md) | Kickoff and hello GXM | — | ready |
| [S01](sprint-01-platform-frame.md) | Platform services and frame loop | S00 | planned |
| [S02](sprint-02-gxm-pipeline-batcher.md) | GXM pipeline and batcher | S01 | planned |
| [S03](sprint-03-shapes-camera.md) | Shapes and camera | S02 | planned |
| [S04](sprint-04-textures-images-sprites.md) | Textures, images and sprites | S02 | planned |
| [S05](sprint-05-render-targets-blend.md) | Render targets and blend modes | S04 | planned |
| [S06](sprint-06-text-fonts.md) | Text and fonts | S04 | planned |
| [S07](sprint-07-input.md) | Input | S01 | planned |
| [S08](sprint-08-audio-core.md) | Audio core | S01 | planned |
| [S09](sprint-09-music-streaming.md) | Music streaming and decoders | S08 | planned |
| [S10](sprint-10-extensions-examples-docs.md) | Extensions, examples and docs | S03–S09 | planned |
| [S11](sprint-11-performance-release.md) | Performance and release gate | S10 | planned |

## Sprint template

```md
# Sprint NN — Title

> Status: planned · Depends on: … · Deliverable: …

## Goal
## Scope / non-goals
## Tasks
| Id | Task | Acceptance | Status |
## Exit criteria
## Lessons and recipes
- LL-NNN added to docs/lessons-learned.md; recipes/<name>.md added
## Notes
```
