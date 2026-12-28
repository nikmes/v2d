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
| [S01](sprint-01-platform-frame.md) | Platform services and frame loop | S00 | done |
| [S02](sprint-02-gxm-pipeline-batcher.md) | GXM pipeline and batcher | S01 | done |
| [S03](sprint-03-shapes-camera.md) | Shapes and camera | S02 | done |
| [S04](sprint-04-textures-images-sprites.md) | Textures, images and sprites | S03 | done |
| [S05](sprint-05-render-targets-blend.md) | Render targets and blend modes | S04 | done |
| [S06](sprint-06-text-fonts.md) | Text and fonts | S04, S05 | done |
| [S07](sprint-07-input.md) | Input | S01 | done |
| [S08](sprint-08-audio-core.md) | Audio core | S01 | done |
| [S09](sprint-09-music-streaming.md) | Music streaming and decoders | S08 | done |
| [S10](sprint-10-extensions-examples-docs.md) | Extensions, examples and docs | S03–S09 | done |
| [S11](sprint-11-performance-release.md) | Performance and release gate | S10 | done |
| [S12](sprint-12-galaga-port-compat.md) | Galaga port and raylib compatibility closeout | S11 | done |
| [S13](sprint-13-metracker-port.md) | METracker port, AudioStream API and native 960×544 layout | S12 | done |
| [S14](sprint-14-2d-surface-gaps.md) | 2D surface gaps: shapes texture, image operations and font data | S13 | done |
| [S15](sprint-15-audio-gaps.md) | Audio gaps: wave editing, stream callbacks/processors, sound update | S13 (release after S14) | done |
| [S16](sprint-16-core-file-system.md) | Core/files/system gaps: data utilities, directory APIs, callbacks, virtual cwd, modtime, stubs | S15 | done |
| [S17](sprint-17-window-input-desktop-gaps.md) | Window/input/desktop gaps: touch gestures, virtual mouse, clipboard, input helpers, paired vibration, window stubs | S16 | done |
| [S18](sprint-18-profiling-benchmarking-infrastructure.md) | Profiling/benchmarking infrastructure for raylib builds: profiling spans/HUD, bench variants/routes, runner/report tools, tool/plugin detection | S17 | done |
| [S19](sprint-19-performance-2d-hotpaths.md) | Performance pass: 2D renderer CPU hot paths (shapes, batcher, sprites) | S18 | done |
| [S20](sprint-20-real-world-validation-space-invaders.md) | Real-world validation: `space-invaders` on v2d, showcase and getting-started | S19 | done |
| [S21](sprint-21-native-2d-effects-and-v2-api-freeze.md) | Native 2D post-processing effects and v2.0 API freeze | S20 | done |
| [S22](sprint-22-effect-ports-and-fill-benchmark.md) | Effect pass in real ports, fill-cost benchmark and chained passes | S21 | done |
| [S23](sprint-23-effects-2-transitions-and-grading.md) | Effects 2.1: transitions, colour grading and low-res effect path | S22 | done |
| [S24](sprint-24-transitions-and-grading-in-ports.md) | Transitions and colour grading in the real ports | S23 | done |
| [S25](sprint-25-custom-2d-shaders.md) | Native custom 2D shaders (raylib-compatible subset) | S24 | done |
| [S26](sprint-26-3d-foundation-camera-primitives.md) | 3D foundation: GXM 3D pipeline, camera, primitives and billboards | S25 | planned |
| [S27](sprint-27-meshes-materials-collision.md) | Meshes, procedural geometry, materials and 3D collisions | S26 | planned |
| [S28](sprint-28-models-loaders-animation.md) | Models, model loaders and skeletal animation | S27 | planned |
| [S29](sprint-29-automation-vr-psp-parity.md) | Automation, VR stereo, `PSP_*` and raylib 6.5-dev parity | S28 | planned |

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
