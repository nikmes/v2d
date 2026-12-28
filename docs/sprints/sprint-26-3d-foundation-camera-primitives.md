# Sprint 26 — 3D foundation: GXM 3D pipeline, camera, primitives and billboards

> Status: planned (2026-12-28; readiness-reviewed 2026-12-28) · Depends on: S25
> (v2.2.0) · Deliverable: native SceGxm 3D rendering foundation with raylib
> 6.5-dev-compatible `Camera3D` types/math, `BeginMode3D`/`EndMode3D`,
> depth-tested immediate-mode 3D primitives, billboards and world/screen/ray
> conversions, verified on hardware, released as additive minor **v2.3.0**

## Goal

Open the 3D surface of raylib 6.5-dev on native SceGxm without touching the 2D hot
path. After this sprint a program can include `raylib.h`, define a `Camera3D`
(perspective or orthographic), draw the raylib immediate-mode 3D primitives
(lines, triangles, cubes, spheres, cylinders, capsules, grid, rays, bounding boxes,
billboards) with depth testing, and convert between world, screen and rays — all
without OpenGL.

Deliver exactly these baseline signatures with matching behaviour (34 functions):

- **Mode/camera:** `BeginMode3D`, `EndMode3D`, `GetCameraMatrix`, `UpdateCamera`,
  `UpdateCameraPro`.
- **Projection/ray:** `GetWorldToScreen`, `GetWorldToScreenEx`,
  `GetScreenToWorldRay`, `GetScreenToWorldRayEx`.
- **Primitives:** `DrawLine3D`, `DrawPoint3D`, `DrawTriangle3D`,
  `DrawTriangleStrip3D`, `DrawCube`, `DrawCubeV`, `DrawCubeWires`,
  `DrawCubeWiresV`, `DrawSphere`, `DrawSphereEx`, `DrawSphereWires`,
  `DrawCylinder`, `DrawCylinderEx`, `DrawCylinderWires`, `DrawCylinderWiresEx`,
  `DrawCapsule`, `DrawCapsuleWires`, `DrawCircle3D`, `DrawPlane`, `DrawGrid`,
  `DrawRay`, `DrawBoundingBox`.
- **Billboards:** `DrawBillboard`, `DrawBillboardPro`, `DrawBillboardRec`.

Types added with baseline layout: `Camera3D` (and `typedef Camera3D Camera`),
`CameraMode`, `CameraProjection`, `Ray`, `RayCollision`, `BoundingBox`; plus the
`Quaternion` alias and the 3D `raymath.h` vector/matrix/quaternion helpers needed by
camera, primitives and raylib 3D examples (not counted in the RLAPI ledger).

## Scope / non-goals

- **In scope:** the 34 functions and 6 types above; 3D GXM pipeline (depth test/write,
  depth clear, 3D vertex format, 3D Cg programs, 3D frame ring/batch, flush ordering
  with the 2D batcher); 2D/3D interop inside the same frame and inside
  `BeginTextureMode`; raymath 3D helpers; camera controller modes; `DrawGrid` colours
  and defaults; billboards (camera-facing textured quads); host tests, GXM mock
  extensions, `examples/raylib_shapes_3d`, bench route **24**, docs/API/ledger,
  recipe, LL, skill, release v2.3.0.
- **Non-goals:** meshes, models, materials, model loaders, skeletal animation and
  3D collision/raycast functions (S27–S28); automation, VR stereo and `PSP_*`
  platform functions (S29); GLSL/OpenGL shader compatibility; user 3D Cg shaders;
  shadows, skybox, PBR lighting, post-processing; compute/geometry/tessellation;
  instanced 3D draws; changing any existing 2D signature, pixel output or the
  32-byte `V2dDrawCmd`; adding `v2d.h` extensions; solving the LL-055 stall state.
- **Scope guard:** additive minor **2.3.0**; host tests 35→37 (`test_3d_camera`,
  `test_3d_primitives`); documented public functions 583→617; raylib ledger
  implemented 527/630→561/630, absent 103→69 (3D/shaders/VR/automation category
  94→60; PSP platform stays 9); absent types 19→13; v2d extensions stay 32; default
  VPKs 48→49; bench route windows 28→29; 2D fixed shader blobs stay 9 and 2D fixed
  fragment programs stay 37; 3D gets its own program/blob table (do not inflate the
  2D program counts); `V2dDrawCmd` stays 32 bytes.

## Baseline and verified survey (2026-12-28, tag v2.2 + working tree LL-134..137)

- **Counts verified:** 35 host test registrations in `tests/CMakeLists.txt`; 583
  documented public functions; ledger 527/630 implemented + 24 v2d superset helpers
  + 32 `v2d.h` extensions, 103 absent, 19 baseline types absent; 48 default VPKs
  (47 example directories; `examples/bench_suite` builds two VPKs: `v2d_bench.vpk`
  and `v2d_bench333.vpk`); 28 full-suite bench windows over route IDs 0–23 in
  `examples/bench_suite/src/main.c`; effect-only bench mode accepts routes 11–23 via
  `ux0:data/.../bench_route.txt`; 9 fixed shader blobs / 7 fixed 2D program kinds /
  37 fixed fragment programs, asserted by `tests/test_gxm_mock.c` (vp_count=2,
  without_blend=7, with_blend=30, fp_count=37). Working tree has uncommitted
  jungle-cave docs (LL-134..137) plus recipe; do not disturb those while
  implementing.
- **Header (`include/raylib.h`):** has `Vector2`, `Vector3`, `Vector4`, `Matrix`,
  `Camera2D`, `Shader` and the S25 2D shader types; `Matrix` already matches the
  baseline field order. No `Camera3D`, `CameraMode`, `CameraProjection`, `Ray`,
  `RayCollision`, `BoundingBox` or `Quaternion` alias; no 3D draw/camera/projection
  functions. `include/raymath.h` is a stub that only includes `raylib.h`; v2d
  already defines some 2D math helpers (`Clamp`, `Lerp`, `Vector2*`) inside
  `raylib.h`.
- **raylib 6.5-dev reference behaviour (pinned source `ea2b90d`, local reference
  checkout `/tmp/nikmes-check/raylib`):**
  - `ClearBackground` calls `rlClearScreenBuffers()` and clears both **colour and
    depth** (`rlClearScreenBuffers` uses `GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT`);
    in v2d `ClearBackground` is currently a recorded `V2D_CMD_CLEAR` draw using
    `clear_v`/`clear_f`, with no depth interaction.
  - `BeginMode3D` saves the 2D projection, sets a perspective frustum or
    orthographic projection (near/far are `CAMERA_CULL_DISTANCE_NEAR 0.05`,
    `FAR 4000.0`), loads the view matrix via `MatrixLookAt(camera.position,
    camera.target, camera.up)`, and enables depth test; `EndMode3D` pops the
    projection, restores 2D ortho and disables depth test. Default depth func is
    `LEQUAL`; rlgl initializes back-face culling with CCW front faces
    (`glCullFace(GL_BACK); glFrontFace(GL_CCW)`).
  - `GetCameraMatrix` returns `MatrixLookAt(position, target, up)`;
    `GetWorldToScreenEx`/`GetScreenToWorldRayEx` use `MatrixPerspective` or
    `MatrixOrtho(-right, right, -top, top, near, far)` with the same near/far;
    perspective uses `top = near*tan(fovy*0.5)`, ortho uses `top = fovy/2`,
    `right = top*aspect`.
  - `UpdateCamera` follows `rcamera.h` constants: move 5.4, rotation 0.03, pan 2.0,
    mouse sensitivity 0.003, orbital 0.5, keys WASD/QE/arrows, gamepad axes
    0..3/right stick, mouse delta/wheel; `UpdateCameraPro` maps
    movement/rotation/zoom to the same camera move helpers.
  - `DrawGrid` draws two XZ-plane line sets at `±(slices/2)*spacing`: centre lines
    are `(0.5,0.5,0.5)` grey, all others `(0.75,0.75,0.75)`.
  - Billboards: `DrawBillboard` uses a texture-sized rect with size
    `(scale*aspect, scale)`; `DrawBillboardRec` locks up to `(0,1,0)` with origin
    `size/2` and rotation 0; `DrawBillboardPro` computes camera-facing axes and
    applies the supplied up/origin/rotation.
  - Primitives are emitted CCW triangles/lines; culling of back faces is enabled by
    default in rlgl. `Matrix` memory layout is row-major but raymath math treats it
    as column-major OpenGL-style (see `raymath.h` convention note) — match raymath
    formulas exactly.
- **GXM state and depth today:** `src/platform/vita/v2d_vita_gxm.c` allocates a
  full 960×544 S8D24 tiled depth surface (background depth 1.0, stencil 0, uncached
  MAIN) and binds it to the display scene; `v2d_gfx_rt.c` creates S8D24 depth
  surfaces for render targets and `v2d__gxm_begin_texture_mode()` binds
  `&rt->depth`. `v2d_gfx_state.c` currently sets `CULL_NONE`, two-sided enabled,
  depth writes disabled and depth func `ALWAYS`; there is no depth clear, depth
  write/test, cull-back state or 3D path yet.
- **VitaSDK/GXM available for the design (checked `psp2/gxm.h`):**
  `SCE_GXM_DEPTH_FUNC_*` (incl. `LEQUAL`), `SCE_GXM_DEPTH_WRITE_ENABLED/DISABLED`,
  `sceGxmSetFront/BackDepthWriteEnable`, `sceGxmSetFront/BackDepthFunc`,
  `sceGxmSetCullMode` (`CULL_NONE/CW/CCW`), `sceGxmSetTwoSidedEnable`,
  `sceGxmSetFront/BackDepthBias(ctx, factor, units)`,
  `sceGxmSetRegionClip`, `sceGxmSetViewport`, `sceGxmSetVertexStream`,
  `sceGxmSetFragmentTexture`, `SCE_GXM_INDEX_FORMAT_U16/U32`, and
  `sceGxmDepthStencilSurfaceSetBackgroundDepth/SetForceLoadMode/SetForceStoreMode`.
  There is **no** mid-scene clear API in `gxm.h`; depth clear must be proven in T0
  (scene background/force-load vs a dedicated depth-only draw pass with colour
  write masked).
- **2D pipeline and rings:** `src/core/v2d_batch.{h,c}` has 8 program kinds, 6
  blends, 32-byte `V2dDrawCmd`, 12-byte 2D vertices (`S16×2 pos, F16×2 uv, U8N×4
  colour`), static quad index buffer; `v2d_vita_gxm.c` uses per-frame segments of
  1 MiB vertex + 64 KiB command + 16 KiB uniform (`V2D_FRAMES_IN_FLIGHT` segments
  in uncached MAIN) and flushes 2D through `v2d_gfx_submit.c`. New 3D rings/tables
  must be budgeted and allocated during init (no per-frame allocation/locks/log/
  file I/O).
- **Shader provider and mock wiring:** `V2D_SHADER_COUNT 9` in
  `src/platform/vita/v2d_vita_shader.c`; Cg sources live in `shaders/` and are
  embedded through `src/CMakeLists.txt` (`V2D_CG_FILES` + `tools/embed_shaders.py`)
  into `v2d_builtin_shaders.c`; `v2d_gfx.h` defines `V2dGfxShaderSet` (9 pointers),
  `v2d_gfx_program.c` creates 2D VPs/FPs, `v2d_vita_gxm.c` passes the set to
  `v2d__gfx_programs_init()`; `tests/CMakeLists.txt` lists the gfx/vita files
  compiled into `test_gxm_mock`, and `tests/gxm_mock` implements the shadow GXM API
  and counts. Adding 3D shaders/programs requires updating these lists, the mock
  and its expectations (keep the 2D fixed-count assertions unchanged and add
  separate 3D counts).
- **Tests/examples tooling:** tests are explicit `v2d_add_test(name source)` entries
  in `tests/CMakeLists.txt`; examples are explicit `add_subdirectory(...)` entries
  in root `CMakeLists.txt`, each example has `src/main.c`, `CMakeLists.txt` and
  `sce_sys/{icon0.png,pic0.png,livearea/contents/{bg.png,startup.png,template.xml}}`.
  `scripts/check_release.sh` runs host ctest, no-GL guard, `check_api_docs.py`,
  bench self-test, and globs `build/vita/examples/*/*.vpk` (currently expects 48).

## Tasks

| Id | Task | Acceptance | Status |
|---|---|---|---|
| S26-T0 | **3D GXM spike (go/no-go first):** on hardware prove: (a) depth clear strategy given no `sceGxmMidSceneClear` — test `sceGxmDepthStencilSurfaceSetBackgroundDepth(1.0)` + force-load/force-store across frames, vs a dedicated depth-only clear pass (full-screen triangle with depth write enabled and colour masked/disabled), including RT depth surfaces used by `BeginTextureMode`; (b) depth func `LEQUAL`, depth write enable and cull mapping — raylib uses CCW front faces + cull back, determine the matching `SceGxmCullMode` under the y-flipped GXM viewport with a known triangle/winding probe; (c) a minimal 3D Cg vertex/fragment pair with F32 position, F32 normal, F32 UV, U8N colour + MVP uniform, compiled through the `SceShaccCg` provider/GXP cache; verify perspective and orthographic projections, `Matrix` conventions, billboard quads and depth occlusion; (d) memory cost of 1 MiB/64 KiB/16 KiB-style 3D rings and depth-tested primitive fill. Audit all S26 raylib functions from the pinned 6.5-dev source and record exact constants/defaults. If depth or 3D attributes cannot work as required, stop and revise the pipeline before public headers change. | Focused hardware run clean (`shutdown: complete`, no new core dumps); probe pixels match expected projection/depth/culling/clear; chosen depth-clear design, cull enum, vertex layout and ring budget recorded in the recipe draft; go/no-go recorded | planned |
| S26-T1 | **Public 3D types, raymath, camera and projection math:** add baseline `Camera3D`/`Camera`, `CameraMode`, `CameraProjection`, `Ray`, `RayCollision`, `BoundingBox`, `Quaternion` and camera enums/constants to `include/raylib.h`; provide 3D `raymath.h` helpers matching raylib's raymath v2.1 (zlib) formulas — Vector3/Quaternion/Matrix add/sub/scale/dot/cross/normalize/length/lerp/transform, MatrixTranslate/Rotate/Scale/RotateX/Y/Z/LookAt/Perspective/Ortho/Invert/Transpose/Decompose, Quaternion* — without duplicating the 2D helpers already in `raylib.h` and preserving the row-major-memory / column-major-math conventions; implement `GetCameraMatrix`, `UpdateCamera`, `UpdateCameraPro`, `GetWorldToScreen`, `GetWorldToScreenEx`, `GetScreenToWorldRay`, `GetScreenToWorldRayEx` with the reference formulas, near/far 0.05/4000, perspective/orthographic branches, active viewport (960×544 or RT size) and the reference `rcamera.h` constants/input mapping. | Header diff/compile tests show exact signatures; `test_3d_camera` covers matrix/view/projection round-trips, perspective/orthographic screen↔world wraparound, `GetCameraMatrix` = `MatrixLookAt`, all five `UpdateCamera` modes against golden inputs (keys/gamepad/mouse/wheel), `UpdateCameraPro`, zero/edge FOV and viewport-sized RT conversions; host tests green and no duplicate 2D symbol conflicts | planned |
| S26-T2 | **3D GXM pipeline and batching:** add a dedicated 3D vertex/command/uniform ring and 3D batch/state (new files under `src/core/` + `src/gfx/vita/`; keep `V2dDrawCmd` and `V2D_PROG_COUNT` 2D paths untouched), a dedicated 3D program table for Cg shaders (solid vertex-colour, textured, and the T0 depth-clear/helpers) wired through `v2d_vita_shader.c`/`v2d_builtin_shaders`/`v2d_gfx.h`/`v2d_gfx_program.c`/`v2d_vita_gxm.c`; one shared 3D vertex layout for S26–S28 (T0 chooses exact stride/attributes; baseline F32×3 position, F32×3 normal, F32×2 UV, U8N×4 colour, with optional tangent/UV2 streams documented for S27/S28); enable depth test/write (`LEQUAL`), cull back matching raylib winding, clear depth lazily once after `ClearBackground`/scene switch per T0 design while leaving 2D-only frames' command counts/pixels/perf unchanged; handle mid-frame `ClearBackground` ordering and RT depth clear; `BeginMode3D`/`EndMode3D` push/restore 2D/3D state, flush 2D before 3D and 3D before returning to 2D, work inside `BeginTextureMode`, restore `CULL_NONE`/two-sided/depth-disabled 2D state and 2D program/texture cache. | GXM mock updated with 3D programs/attributes/uniforms/depth state/cull/ring commands and separate 3D counts; `test_gxm_mock` keeps its fixed 2D counts (2 VPs/37 FPs/etc.) and checks 3D; `test_frame_alloc` remains 0 allocator calls with interleaved 2D/3D and RTs; hardware probes confirm depth occlusion, clear semantics, RT rendering, balanced/unbalanced Begin/End safety, clean shutdown | planned |
| S26-T3 | **3D immediate primitives and billboards:** implement `DrawLine3D`, `DrawPoint3D`, `DrawTriangle3D`, `DrawTriangleStrip3D`, `DrawCube*`, `DrawSphere*`, `DrawCylinder*`, `DrawCapsule*`, `DrawCircle3D`, `DrawPlane`, `DrawGrid`, `DrawRay`, `DrawBoundingBox`, `DrawBillboard*` with raylib-matching tessellation, CCW winding, line/point sizing, `DrawGrid` centre/other colours and extents, `DrawBoundingBox`/`DrawRay` rules, and billboard orientation/UV rect/up/origin/rotation handling; primitives record into the 3D batch without per-call GPU submits. | Host primitive tests check vertex/index counts, bounds, winding, colours and defaults for every primitive (including degenerate/invalid inputs); focused hardware example probes verify expected pixel colours/depth order for solid, wireframe, grid and textured billboards; `test_frame_alloc` remains 0 | planned |
| S26-T4 | **Example, bench, hardware validation and release:** add `examples/raylib_shapes_3d` (directory + `src/main.c` + `CMakeLists.txt` + `sce_sys` assets, registered in root `CMakeLists.txt`; deterministic camera scene using every S26 primitive + billboard, fixed-frame probes/screenshots, optional interactive camera) and bench route **24** `3d_primitives` (add `s_route==24` in `examples/bench_suite/src/main.c`, full-suite `run_window(...)` entry and focused-mode selection in `bench_route.txt`/equivalent; depth-tested cube/grid fill + vertex work, focused mode supported); run clean hardware validation at default clocks with device/fw/build id, 3-repeat bench medians, no new core dumps, clean shutdown; update `docs/api.md` (617 functions, new types/enums/constants and 3D contract), `docs/api-stability.md` (v2.3 additive 3D surface), regenerate ledger (561/630, 69 absent, 13 types absent), recipe `gxm-3d-depth-camera-pipeline.md`, LL entries, skill draft + install, release notes v2.3.0, bump version/tag `v2.3`. | Host 37/37, docs/ledger checks green, 49 default VPKs (0/0; includes bench_suite's two VPKs), 29 bench route windows, hardware example probes all PASS + 960×544 screenshots, bench route 24 measured 3 repeats at 60 fps or reported honestly, clean shutdown, `check_release.sh` green, release tag `v2.3` | planned |

## Exit criteria

- All 34 S26 functions declared with exact raylib 6.5-dev signatures and 6 missing
  types present; ledger 561/630 implemented, 69 absent, 13 types absent; documented
  public functions 617; v2d extensions 32.
- Depth-tested 3D primitives and billboards render correctly on hardware from both
  perspective and orthographic cameras, inside the default framebuffer and an RT,
  interleaved with 2D draws; `ClearBackground` depth semantics match raylib for 3D;
  2D pixel output, command counts and performance unchanged in 2D-only frames.
- Host tests 37/37 including `test_3d_camera`, `test_3d_primitives`, extended GXM
  mock (2D fixed counts preserved + 3D checks) and zero frame allocations; no
  per-frame allocation/locks/log/file I/O; no `sceGxmFinish` in the frame loop.
- Hardware validation recorded (PCH-1000 fw 3.70, clocks, build id): probes PASS,
  960×544 screenshots, bench route 24 results, clean shutdown, no new core dumps.
- Docs, ledger, stability policy, recipe, lessons, skill and release notes updated;
  version 2.3.0 and tag `v2.3`.

## Lessons and recipes

- New recipe: `docs/recipes/gxm-3d-depth-camera-pipeline.md` (depth clear without
  `sceGxmMidSceneClear`, depth/cull mapping vs raylib CCW, 3D vertex layout/Cg
  programs/provider wiring, MVP/raymath conventions, 2D/3D interop and probes).
- Lessons `LL-NNN` in `docs/lessons-learned.md` for any measured GXM depth/attribute/
  clear/cull/performance behaviour that changes how we build 3D.
- Update `docs/skill/psvitadeveloper/` with the generalizable 3D pipeline findings
  and re-sync the installed user skill.

## Notes

- T0 is a hard go/no-go: the current depth surface is S8D24 tiled in MAIN and the
  2D path disables depth writes; there is no mid-scene clear API, so prove the
  lazily-inserted depth clear and culling mapping before writing the public 3D
  surface. The shared 3D vertex layout chosen here must carry into S27/S28 meshes
  and materials.
- Do not grow the 2D `V2dDrawCmd` or fixed 2D program table; 3D uses its own
  program/batch/state path and flushes at mode boundaries so existing 2D benchmarks
  and tests keep their exact counts. New files must be added to `tests/CMakeLists.txt`
  (`test_gxm_mock` sources), root `CMakeLists.txt` (`add_subdirectory`), and
  `src/CMakeLists.txt` (shader embedding) as appropriate.
- Cg only for 3D shaders (compiled by `SceShaccCg` with the existing GXP cache);
  GLSL/OpenGL shaders remain out of scope. `raymath.h` helpers are needed for
  raylib 3D examples to compile but are outside the RLAPI ledger; keep them
  compatible with raylib's `raymath.h` and existing `raylib.h` 2D helpers.
- Never send VitaCompanion `reboot`/`destroy`; keep the console reachable. Record
  the current build id/device/firmware/clocks with every measurement.
