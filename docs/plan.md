# v2d plan

> Status: v2.2.0 released — S00–S25 done (tags `v1.0`, `v1.1`, `v1.1.1`, `v1.2`,
> `v1.3`, `v1.4`, `v1.5`, `v1.6`, `v1.7`, `v1.8`, `v1.9`, `v2.0`, `v2.0.1`, `v2.1`,
> `v2.1.1`, `v2.2`); S26–S29 planned (raylib 6.5-dev full surface: 3D pipeline,
> meshes/materials, models/animation, automation/VR/PSP; target v2.6.0); v2.x API frozen
> Target: v1.0 — native SceGxm 2D library (shapes, sprites, text, audio, input); v1.1
> adds the compat gaps found by the Galaga port; v1.2 adds AudioStream and the
> METracker port; v1.8 targets measured 2D renderer CPU performance; v1.9 validates a
> complete game port (space-invaders-v2d) + getting-started; v2.0 adds native 2D effects and freezes the API;
> v2.0.1 wires the effects into the Galaga port, measures effect fill cost and verifies chained passes;
> v2.1 adds additive transition/colour-grade APIs and a benchmarked low-res CRT path;
> v2.1.1 wires them into the real ports with hardware verification.
> v2.2 adds native custom 2D shaders (raylib-compatible Cg subset, runtime compile/cache);
> v2.3–v2.6 (S26–S29, planned) close the remaining 103 raylib 6.5-dev functions and 19
> types: GXM 3D pipeline/camera/primitives, meshes/materials/3D collision, models and
> skeletal animation, then automation/VR/PSP compatibility for 630/630 parity.

## 1. Goal and success criteria

v1.0 is done when a developer can:

1. `#include <raylib.h>` and build a 2D game/example against `libv2d.a` for PS Vita
   using the template CMake project, producing a VPK.
2. Draw shapes, textures/sprites, TrueType text and render targets at 60 fps on a
   physical Vita with no OpenGL dependency.
3. Play sounds and stream music through `InitAudioDevice`/`LoadSound`/`PlaySound`/
   `LoadMusicStream` with no dropouts on the 5-minute soak.
4. Read input from pad, sticks and touch with press/release edges.
5. Depend only on Vita system libraries (Gxm, Ctrl, Touch, AudioOut, Display, Kernel,
   Iofilemgr) plus user-supplied `libshacccg.suprx` for the runtime shader path.

Acceptance measurements (on hardware, recorded in the sprint notes):

- Empty frame and a typical 2D frame stay at 60 fps under `SetTargetFPS(60)`.
- Bunnymark benchmark: record 1,000 / 5,000 / 10,000 animated sprites; target
  5,000 sprites ≥ 60 fps (to be confirmed by measurement; numbers are reported as
  measured, not assumed).
- No `sceGxmFinish` in the frame loop; no malloc in the frame path (instrumented check).
- Audio: 0 underruns in a 300 s music+SFX soak.
- `scripts/check_no_gl.sh` passes on the Vita build.

## 2. Milestones

| Milestone | Sprints | Outcome |
|---|---|---|
| M0 Bring-up | S00–S01 | VPK builds; GXM display loop, clear, frame pacing, platform services |
| M1 2D core | S02–S03 | Batcher + programs; shapes, camera, scissor |
| M2 Assets | S04–S05 | Images/textures/sprites, render targets, blend modes |
| M3 Text | S06 | TrueType fonts, glyph atlas, measure, default font |
| M4 Input + audio | S07–S09 | Input snapshot; sounds; streaming music |
| M5 Release | S10–S11 | Extensions, 6.2 2D helper completion, examples, docs, template, benchmark, v1.0 gate |
| M6 Port validation | S12 | Galaga PSP port on v2d, raylib compat gaps closed, v1.1 |
| M7 Audio streams + tracker port | S13 | AudioStream push API, double-buffered output fix, METracker port at native 960×544, v1.2 |
| M8 2D/audio ledger completion | S14–S15 | Shapes texture, image/font gaps (22), wave/stream/processor audio gaps (14), v1.3 + v1.4 |
| M9 Core/files/system completion | S16 | Data utilities, directory APIs, file callbacks, virtual cwd, modtime, stubs (33), v1.5 |
| M10 Window/input/desktop completion | S17 | Touch gestures, virtual mouse/cursor, clipboard, input helpers, paired vibration, window stubs (46), v1.6 |
| M11 Profiling/benchmarking infrastructure | S18 | Profiling spans/HUD, bench variants/routes, runner/report tools, tool detection, hardware baseline, v1.7 |
| M12 2D renderer CPU performance | S19 | Primitive-split shape routes, fast vertex/shape/sprite/text record path, hardware A/B (shapes 38.4→14.8 ms, bunnymark 5k 14.6→7.3 ms), v1.8 |
| M13 Real-world game validation | S20 | `space-invaders` ported to v2d (native 960×544, generated audio, saves, autoplay/soak, state screenshots), getting-started guide, template polish, SDL2→v2d recipe, v1.9 |
| M14 Native 2D effects + v2.0 API freeze | S21 | Effect shader/pass (scanlines/vignette/CRT/desaturate/pixelate), pixel verification, API stability policy, v2.0 |
| M15 Effect ports, fill benchmark + chained passes | S22 | Galaga native CRT wiring, bench effect/chain routes, focused-mode hardware runs, v2.0.1 |
| M16 Effects 2.1: transitions, grading, low-res path | S23 | Additive transition/grade APIs, low-res CRT benchmark, hardware verification, v2.1.0 |
| M17 Transitions/grading in real ports | S24 | Galaga + Space Invaders scene transitions and grade, hardware validation, v2.1.1 |
| M18 Native custom 2D shaders | S25 | raylib shader API subset, SceShaccCg compile/cache, GXM custom programs, example/bench, Space Invaders integration, v2.2.0 |
| M19 3D foundation | S26 | Depth-tested GXM 3D pipeline, Camera3D/raymath, primitives/billboards, world/screen/ray, example + bench route 24, v2.3.0 |
| M20 Meshes, materials and 3D collisions | S27 | Mesh/Material types, 12 GenMesh*, upload/update/export/draw/instancing, default lit shader, 3D collision/raycasts, v2.4.0 |
| M21 Models, loaders and skeletal animation | S28 | Model/ModelAnimation types, OBJ/MTL + glTF/GLB + IQM + VOX + M3D loaders, CPU skinning/blending, example + bench route 26, v2.5.0 |
| M22 Automation, VR and raylib parity | S29 | Automation events, VR stereo config/mode, 9 PSP_* Vita mappings, full 630/630 functions + 56/56 types, v2.6.0 |

## 3. Sprint map

| Sprint | Title | Depends on | Deliverable |
|---|---|---|---|
| [S00](sprints/sprint-00-kickoff.md) | Kickoff and hello GXM | — | Repo, CMake presets, GXM init/clear/flip VPK |
| [S01](sprints/sprint-01-platform-frame.md) | Platform services and frame loop | S00 | Display queue, fencing, timing, pacing, files, logging |
| [S02](sprints/sprint-02-gxm-pipeline-batcher.md) | GXM pipeline and batcher | S01 | Programs, vertex/index layout, frame rings, batcher, clear |
| [S03](sprints/sprint-03-shapes-camera.md) | Shapes and camera | S02 | Shapes, gradients, scissor, Camera2D |
| [S04](sprints/sprint-04-textures-images-sprites.md) | Textures, images and sprites | S03 | Decode, upload/swizzle/mips, DrawTexture family |
| [S05](sprints/sprint-05-render-targets-blend.md) | Render targets and blend modes | S04 | RenderTexture, blend modes, blit |
| [S06](sprints/sprint-06-text-fonts.md) | Text and fonts | S04, S05 | TTF load, A8 glyph atlas + mask program, DrawText/Measure, embedded default font |
| [S07](sprints/sprint-07-input.md) | Input | S01 | Snapshot, keys/gamepad/touch mapping, edges |
| [S08](sprints/sprint-08-audio-core.md) | Audio core | S01 | `sceAudioOut` device, mixer thread, WAV sounds |
| [S09](sprints/sprint-09-music-streaming.md) | Music streaming and decoders | S08 | Stream ring, OGG/MP3/QOA, Music API, soak |
| [S10](sprints/sprint-10-extensions-examples-docs.md) | Extensions, examples and docs | S03–S09 | `v2d.h` extras, 6.2 2D helper completion, examples, template, API docs |
| [S11](sprints/sprint-11-performance-release.md) | Performance and release gate | S10 | Bunnymark, optimisations, v1.0 checks |
| [S12](sprints/sprint-12-galaga-port-compat.md) | Galaga port and raylib compatibility closeout | S11 | Font-page `DrawTexturePro`, sound aliases, 8 music streams, port on Vita, v1.1 |
| [S13](sprints/sprint-13-metracker-port.md) | METracker port, AudioStream API and native 960×544 layout | S12 | AudioStream push-ring API, METracker on Vita, native 960×544 layout, v1.2 |
| [S14](sprints/sprint-14-2d-surface-gaps.md) | 2D surface gaps: shapes texture, image operations and font data | S13 | 22 raylib 6.5-dev functions (shapes 3, images 14, fonts 5), ledger 422/630, v1.3 |
| [S15](sprints/sprint-15-audio-gaps.md) | Audio gaps: wave editing, stream callbacks/processors, sound update | S13 | 14 audio functions, ledger 436/630, v1.4 |
| [S16](sprints/sprint-16-core-file-system.md) | Core/files/system gaps | S15 | 33 data/file/directory/system functions, ledger 469/630, v1.5 |
| [S17](sprints/sprint-17-window-input-desktop-gaps.md) | Window/input/desktop gaps | S16 | 46 input/mouse/gesture/clipboard/window functions, ledger 515/630, v1.6 |
| [S18](sprints/sprint-18-profiling-benchmarking-infrastructure.md) | Profiling and benchmarking infrastructure for raylib builds | S17 | Profiling spans/HUD, bench variants/routes, runner/report tools, tool detection, v1.7 |
| [S19](sprints/sprint-19-performance-2d-hotpaths.md) | Performance pass: 2D renderer CPU hot paths (shapes, batcher, sprites) | S18 | Primitive-split shape routes, fast vertex/shape/sprite/text record path, hardware A/B, v1.8 |
| [S20](sprints/sprint-20-real-world-validation-space-invaders.md) | Real-world validation: `space-invaders` on v2d, showcase and getting-started | S19 | Sibling game port at native 960×544 (generated audio, saves, autoplay/soak, screenshots), getting-started guide, template polish, SDL2→v2d recipe, v1.9 |
| [S21](sprints/sprint-21-native-2d-effects-and-v2-api-freeze.md) | Native 2D post-processing effects and v2.0 API freeze | S20 | Built-in effect pass + shader, pixel verification, API stability policy, v2.0 |
| [S22](sprints/sprint-22-effect-ports-and-fill-benchmark.md) | Effect pass in real ports, fill-cost benchmark and chained passes | S21 | Galaga native CRT, bench effect/chain routes, chained-pass probes, v2.0.1 |
| [S23](sprints/sprint-23-effects-2-transitions-and-grading.md) | Effects 2.1: transitions, colour grading and low-res effect path | S22 | Transition/grade APIs, low-res CRT benchmark, hardware verification, v2.1.0 |
| [S24](sprints/sprint-24-transitions-and-grading-in-ports.md) | Transitions and colour grading in the real ports | S23 | Galaga/Space Invaders scene transitions + grade, hardware validation, v2.1.1 |
| [S25](sprints/sprint-25-custom-2d-shaders.md) | Native custom 2D shaders (raylib-compatible subset) | S24 | raylib shader API subset, Cg compile/cache, GXM custom programs, example/bench, Space Invaders integration, v2.2.0 |
| [S26](sprints/sprint-26-3d-foundation-camera-primitives.md) | 3D foundation: GXM 3D pipeline, camera, primitives and billboards | S25 | Depth-tested 3D pipeline, 6 types + 34 functions, raymath 3D, `raylib_shapes_3d`, bench route 24, v2.3.0 |
| [S27](sprints/sprint-27-meshes-materials-collision.md) | Meshes, procedural geometry, materials and 3D collisions | S26 | `Mesh`/`Material` + 4 types, 32 functions (GenMesh*, upload/export/draw/instancing, collision/raycast), `raylib_meshes`, bench route 25, v2.4.0 |
| [S28](sprints/sprint-28-models-loaders-animation.md) | Models, model loaders and skeletal animation | S27 | `Model`/`ModelAnimation` + 5 types, 16 functions, OBJ/MTL + glTF/GLB + IQM + VOX + M3D loaders, CPU skinning, `raylib_models_loading`, bench route 26, v2.5.0 |
| [S29](sprints/sprint-29-automation-vr-psp-parity.md) | Automation, VR stereo, `PSP_*` and raylib 6.5-dev parity | S28 | 4 types + 21 functions, automation record/replay, VR split stereo, 9 `PSP_*` Vita mappings, 630/630 ledger, `raylib_automation`, v2.6.0 |

Sprint cadence: one sprint per coherent deliverable (typically 3–6 working days for one
developer). Sprints marked parallel may be reordered; S02 precedes S03/S04, S07/S08
depend only on S01 and can run in parallel with the graphics work. Every sprint closes
by updating `docs/lessons-learned.md` and `docs/recipes/` (or recording that there were
no new lessons or recipes).

## 4. Verification per sprint

Every sprint ends with:

1. **Host tests** green (`ctest --preset host`) where portable code exists.
2. **GXM mock** checks where renderer code changed.
3. **Vita build** green (`cmake --preset vita`), `scripts/check_no_gl.sh` pass.
4. **Hardware check** for visible/audible features: VPK installed and run, screen or
   log evidence noted in the sprint file with device, firmware, clocks and build id.
5. **Sprint file updated**: task rows have status + evidence; deviations recorded.
6. **Lessons and recipes updated**: new `LL-NNN` entries in `docs/lessons-learned.md`
   and recipes in `docs/recipes/` (or an explicit "no new lessons or recipes").

Vita3K may be used for structure only; it never substitutes for a hardware check for
speed or visual acceptance. If hardware is unavailable, the sprint's hardware item stays
open and the reason is written down.

## 5. Risks and open questions

| Risk | Impact | Mitigation |
|---|---|---|
| `SceShaccCg` runtime compile behaviour or `libshacccg.suprx` availability | no shaders → no drawing | S02 spike first; fallback path is offline `psp2cgc`→embedded GXP (provider abstraction in place); document user requirement |
| GXM render-target sampling / scene transitions | render textures break | S05 spike early; fallback is copy of RT colour surface to texture; verify on hardware |
| Unknown GXM quirks (attribute formats, blend factors, depth) | visual faults | GXM mock + minimal repro apps; keep hardware logs per sprint |
| Batcher CPU cost at 10k sprites | benchmark misses target | NEON corner transform, packed writes, tuning batch cap; measure per-sprite cost |
| Fill-rate cost of alpha blending | large sprites slow | premultiplied alpha, avoid full-screen blends, measure; document guidance |
| Text atlas quality/size | blurry or memory-heavy text | rasterize once per font at load size, 1 MiB A8 pages from the CDRAM pool, cap 8 pages, 60 s soak checks stable counters |
| Audio underruns on slower card/IO | dropouts in music | ring sizing, decode thread, soak test; reopen port on error |
| Scope creep (3D, shaders, effects) | v1 slips | non-goals in design; extensions only after S11; 3D is a planned four-sprint track (S26–S29) with explicit scope guards |
| GXM depth/3D pipeline or 3D vertex formats behave unexpectedly | 3D surface blocked or slow | S26-T0 go/no-go spike first; separate 3D program/ring path; measure depth/fill before changing public headers |
| 3D fill-rate/depth and mesh streaming cost on SGX543 | 60 fps targets missed | T0/T27 spikes measure ring vs cached buffers; bench routes 24–26; report measured numbers and document guidance |
| Model loader formats/dependencies and licence compatibility | incomplete format parity or licence issue | S28-T0 audit; permissive MIT/zlib/public-domain libs only with NOTICE updates, own parsers where needed; tiny original fixtures |
| Model/skeleton memory on 256 MiB MAIN | OOM or slow load | caps/validation, load-time allocations only, measure fixture memory; reject oversized models with a warning |
| `PSP_*` functions are PSP-only by design | callers expect PSP hardware behaviour | S29-T0 Vita mapping table; implement meaningful equivalents where possible and document safe stubs with one warning |
| 103-function 3D expansion vs v2.x API freeze policy | API-stability drift | additive minor releases v2.3–v2.6 with ledger/doc gates; update `docs/api-stability.md` per sprint; GLSL/compute/geometry stay out of scope |
| No hardware on the build machine | unverified claims | keep hardware items open; only host/mock-verified claims in docs |

## 6. Decisions still open (resolved in the named sprint)

- ~~Default embedded font choice and licence~~ — resolved in S06 review: DejaVu Sans subset (Bitstream Vera licence).
- Exact `KEY_*` mapping table for pad buttons (S07).
- Whether the GXP cache is mandatory or optional at first run (S02).
- Screenshot readback path/cost (S10, may drop to v1.1).

## 7. Status

| Sprint | Status |
|---|---|
| S00 | Done |
| S01 | Done |
| S02 | Done |
| S03 | Done |
| S04 | Done |
| S05 | Done |
| S06 | Done |
| S07 | Done |
| S08 | Done |
| S09 | Done |
| S10 | Done |
| S11 | Done |
| S12 | Done |
| S13 | Done |
| S14 | Done |
| S15 | Done |
| S16 | Done |
| S17 | Done |
| S18 | Done |
| S19 | Done |
| S20 | Done |
| S21 | Done |
| S22 | Done |
| S23 | Done |
| S24 | Done |
| S25 | Done |
| S26 | Planned |
| S27 | Planned |
| S28 | Planned |
| S29 | Planned |
