# Sprint 28 — Models, model loaders and skeletal animation

> Status: planned (2026-12-28; readiness-reviewed 2026-12-28) · Depends on: S27
> (v2.4.0) · Deliverable: raylib-compatible `Model`/`ModelAnimation` types and
> functions, model and material file loaders matching raylib 6.5-dev's supported
> formats, CPU skeletal animation and bone blending, verified on hardware, released
> as additive minor **v2.5.0**

## Goal

Load and draw real 3D models with materials and skeletal animation on the S27
mesh/material/3D pipeline. Cover the complete raylib 6.5-dev model API signature
set and its format support: OBJ + MTL, glTF 2.0/GLB, IQM, VOX and M3D, with static
meshes, materials, skeletons and keyframe animation.

Deliver exactly these baseline signatures with matching behaviour (16 functions):

- **Models (10):** `LoadModel`, `LoadModelFromMesh`, `IsModelValid`,
  `UnloadModel`, `GetModelBoundingBox`, `SetModelMeshMaterial`, `DrawModel`,
  `DrawModelEx`, `DrawModelWires`, `DrawModelWiresEx`.
- **Materials (1):** `LoadMaterials`.
- **Animation (5):** `LoadModelAnimations`, `UnloadModelAnimations`,
  `IsModelAnimationValid`, `UpdateModelAnimation`, `UpdateModelAnimationEx`.

Types added with baseline layout: `Model`, `ModelSkeleton`, `BoneInfo`,
`ModelAnimation`, `Transform` (and `ModelAnimPose` alias).

## Scope / non-goals

- **In scope:** the 16 functions and 5 types above; model/model-animation loaders
  for the raylib 6.5-dev formats (OBJ/MTL, glTF/GLB, IQM, VOX, M3D — permissive
  third-party single-file loaders where appropriate and/or own parsers; licence
  audit and `third_party/NOTICE` updates); material loading for `.mtl` (OBJ
  materials) and glTF-embedded materials built inside the model loaders; model draw
  paths (`DrawModel*` incl. wireframe and `DrawModelEx` axis/angle/scale transforms,
  tint); CPU skeletal skinning into `animVertices`/`animNormals` and bone
  matrices/current pose, keyframe sampling and two-animation blending
  (`UpdateModelAnimationEx`); model bounds; host tests and fixtures;
  `examples/raylib_models_loading`; bench route **26**; docs/API/ledger, recipe, LL,
  skill, release v2.5.0.
- **Non-goals:** automation, VR stereo and `PSP_*` (S29); downstream 3D collision
  (S27) and primitive/mesh APIs (S26/S27); user GLSL/3D custom shader source;
  GPU skinning (raylib's public API still updates CPU `animVertices`/`animNormals`
  and `boneMatrices`; we implement CPU skinning and keep `boneIndices`/
  `boneWeights` fields compatible); animation retargeting/IK/blend trees beyond
  `UpdateModelAnimationEx`; mesh/model export (mesh export is S27); physics/LOD/
  occlusion; changing 2D or S26/S27 APIs.
- **Scope guard:** additive minor **2.5.0**; host tests 39→41 (`test_model`,
  `test_model_anim`); documented public functions 649→665; raylib ledger
  implemented 593/630→609/630, absent 37→21 (3D/shaders/VR/automation 28→12: only
  the 8 automation + 4 VR remain; PSP platform stays 9); absent types 9→4 (only
  `AutomationEvent*` + `Vr*` remain); v2d extensions stay 32; default VPKs 50→51;
  bench route windows 30→31; `V2dDrawCmd` and 2D counts unchanged. Third-party
  additions (MIT/zlib/public-domain only) recorded in `third_party/NOTICE`.

## Baseline and verified survey (2026-12-28)

- **S27 output (dependency):** `Mesh`/`Material` types, all `GenMesh*`, mesh
  upload/update/free/export/bounds, `DrawMesh`/`DrawMeshInstanced`, default lit
  material shader and 3D collision/raycasts; 39 host tests; ledger 593/630, absent
  37, types absent 9; 50 VPKs, 30 bench windows; 3D batch/rings/shaders from S26;
  3D vertex layout and index chunking fixed in S26/S27.
- **Missing in header:** `Model`, `ModelSkeleton`, `BoneInfo`, `ModelAnimation`,
  `Transform`, `ModelAnimPose`; all 16 functions above. `Mesh` already has
  `boneIndices`/`boneWeights`/`animVertices`/`animNormals`/`boneCount` fields.
- **raylib 6.5-dev reference facts (pinned source `ea2b90d`):**
  - `LoadModel` dispatches by extension: `.obj` (OBJ), `.iqm`, `.gltf`/`.glb`,
    `.vox`, `.m3d`; sets `model.transform = MatrixIdentity()`, calls
    `UploadMesh(&mesh, false)` on every mesh, and if `materialCount == 0` creates
    one default material (`LoadMaterialDefault`) and an identity `meshMaterial`
    array. Supported formats in the header comment: animated IQM/M3D/GLTF, static
    OBJ/MTL, glTF, VOX, M3D.
  - `LoadModelFromMesh(Mesh mesh)`: **shallow copy** of mesh data into a 1-mesh
    model; 1 default material; `meshMaterial[0] = 0`; `transform = identity`.
  - `IsModelValid`: requires non-null `meshes`/`materials`/`meshMaterial`,
    `meshCount > 0`, `materialCount > 0`, and each mesh's present arrays have
    nonzero `vboId` slots (same S27 contract).
  - `UnloadModel`: calls `UnloadMesh` on every mesh; frees each material's `maps`
    (does **not** unload shaders/textures); frees `meshes`, `materials`,
    `meshMaterial`, `skeleton.bones`, `skeleton.bindPose`, `currentPose`,
    `boneMatrices`. Shaders/textures remain caller-owned.
  - `LoadMaterials(fileName, materialCount)` handles **`.mtl` only** (tinyobj
    parser); returns a `Material*` array of `count` default materials and fills
    diffuse/specular/normal/emission/height maps and colours from MTL fields
    (`map_Kd`, `map_Ks`, `map_Bump`, emission, displacement/height map); sets `*materialCount =
    count`. glTF/IQM/VOX/M3D materials are built inside their model loaders, not by
    `LoadMaterials`.
  - `DrawModelEx`: builds `matScale * matRotation(axis, angle*DEG2RAD) *
    matTranslation`, then uses `model.transform * matTransform` (scale → rotate →
    translate); tint multiplies each mesh material's diffuse map colour
    (`colour*tint/255`) and restores it after the draw; `DrawModelWires*` enables
    wireframe mode; `DrawModel` calls `DrawModelEx(position, upY, 0, scale)`;
    `SetModelMeshMaterial` bounds-checks mesh/material ids with warnings;
    `GetModelBoundingBox` iterates meshes (reference behaviour to audit).
  - `LoadModelAnimations` handles `.iqm`, `.m3d`, `.gltf;.glb`; returns array +
    `*animCount`; `UnloadModelAnimations` frees each `keyframePoses[i]` and the
    array.
  - `UpdateModelAnimation`: requires `anim.keyframeCount > 0`, skeleton bones and
    `keyframePoses`; interpolates translation/scale linearly and rotation with
    `QuaternionSlerp` between `currentFrame` and `nextFrame` (wrap modulo keyframe
    count), stores `model.currentPose`, computes `boneMatrices[bone] =
    inverse(bindPoseMatrix) * currentPoseMatrix`, then CPU-skins vertices/normals
    using `boneWeights`/`boneIndices` (up to 4 bones; normals use
    transpose(inverse(boneMatrix))). Raylib lazily allocates `animVertices`/
    `animNormals` on first update; v2d should preallocate them at load/upload to
    keep the frame path allocation-free (document this intentional difference,
    same fields/values).
  - `UpdateModelAnimationEx(animA, frameA, animB, frameB, blend)` requires
    `blend in [0,1]`, interpolates each animation frame, blends the two poses
    (`Vector3Lerp`/`QuaternionSlerp`), computes bone matrices and skinning;
    otherwise safe no-op. `boneMatrices`/`currentPose` must be allocated when
    skeleton/animation data is loaded.
  - `SUPPORT_GPU_SKINNING` is 1 by default in raylib (9 `vboId` slots); v2d keeps
    CPU skinning plus `boneMatrices`/`currentPose` semantics and supports
    `boneIndices`/`boneWeights` data/token slots without requiring a GPU skinning
    shader.
- **Format libraries/licences (all permissive):** raylib 6.5-dev vendors
  `cgltf` 1.15 (MIT), `tinyobj_loader_c` (MIT), `m3d.h` (MIT) and `vox_loader.h`
  (MIT) under `src/external/`; the pinned local reference tree has the exact
  copies. v2d may vendor these single-file parsers into `third_party/` with their
  licence text added to `third_party/NOTICE`, and implement IQM parsing/glue
  itself (simplified format) or adapt a permissive implementation; do not copy
  OpenSK-Vita code. `third_party/` currently holds only stb, dr_wav/dr_mp3,
  stb_vorbis, qoa, sdefl.
- **Files/paths:** model loaders must use the existing `v2d_file_utils`/path
  helpers so `app0:` assets work; textures referenced by models use existing image
  loaders (relative to the model path); missing textures warn once and leave the
  default white texture rather than crashing.
- **Fixtures/tests:** `tests/fixtures/` has `make_fixtures.py` and small
  image/audio fixtures; add a model fixture generator (original/procedural tiny
  OBJ/MTL, glTF/GLB static + skinned/animated, IQM, VOX, M3D) with
  `V2D_FIXTURE_DIR` used by tests as existing.
- **Examples/CMake:** new example requires directory + `src/main.c` +
  `CMakeLists.txt` + `sce_sys` assets and an `add_subdirectory` line in root
  `CMakeLists.txt`; bench route 26 needs `s_route` draw/update cases and full-suite
  `run_window` registration in `examples/bench_suite/src/main.c` plus focused mode.

## Tasks

| Id | Task | Acceptance | Status |
|---|---|---|---|
| S28-T0 | **Loader/format/skinning audit + fixtures + licensing:** audit raylib 6.5-dev rmodels behaviour for every S28 function and format (OBJ/MTL, glTF/GLB, IQM, VOX, M3D; mesh/material/skeleton/keyframe layouts, default transforms, material maps, `LoadModelFromMesh`/`UnloadModel` ownership, `DrawModelEx` transform order/tint, `UpdateModelAnimation*` skinning/blend math, `GetModelBoundingBox`); decide vendored permissive parsers (`cgltf` 1.15, `tinyobj_loader_c`, `m3d.h`, `vox_loader.h` from pinned raylib 6.5-dev `src/external/`, MIT) and own IQM/loader glue; update `third_party/NOTICE` and `src/CMakeLists.txt` include paths/sources; build minimal deterministic original fixtures under `tests/fixtures/` for every supported format including skinned animated models (static OBJ/MTL, glTF/GLB, IQM, VOX, M3D). | Support matrix + ownership/skinning semantics documented in recipe draft; licences verified and NOTICE updated; fixtures generated/checked in and load round-trip in host harness; go/no-go on loader choices before public API work | planned |
| S28-T1 | **Model/material types and lifecycle/draw:** add `Transform`, `ModelSkeleton`, `BoneInfo`, `Model`, `ModelAnimation`, `ModelAnimPose` with baseline layouts; implement `LoadMaterials` (`.mtl` only via tinyobj semantics) and `LoadModelFromMesh`, `IsModelValid`, `UnloadModel`, `GetModelBoundingBox`, `SetModelMeshMaterial`, `DrawModel`, `DrawModelEx`, `DrawModelWires`, `DrawModelWiresEx` on S27 mesh/material/S26 wire primitives. Match reference ownership (shallow mesh copy in `LoadModelFromMesh`; `UnloadModel` frees meshes/material maps/arrays/skeleton/poses/boneMatrices but not shaders/textures), default material fallback when `materialCount==0`, identity `Model.transform`, transform composition (`scale*rotation*translation`, then `model.transform * matTransform`), diffuse tint multiply/restore, bounds and id warnings. | `test_model` verifies struct sizes/field layout, `LoadModelFromMesh` shallow-copy ownership/default material, validity (incl. `vboId` checks), local/transformed bounds, material map parsing from a fixture `.mtl`, material assignment bounds/warnings, `DrawModelEx` transform composition + tint and wireframe path; GXM mock checks 3D draw calls/transforms; no leaks/double frees; invalid calls warn and return safely | planned |
| S28-T2 | **Static model loaders (`LoadModel`):** implement extension dispatch and parsers for OBJ + MTL, glTF 2.0/GLB static meshes/materials, VOX and M3D static models using the T0 vendor choices; load referenced textures through existing image loaders relative to the model directory (missing texture warns once + default); build meshes/materials/meshMaterial arrays, set `transform = identity`, call `UploadMesh(&mesh, false)` on each mesh and create default material if none; handle missing/corrupt/unsupported/unknown extensions with one clear warning and zeroed `Model`. | Fixture tests verify mesh counts, vertex/triangle counts, bounds, normals/UVs, material counts/maps/textures and mesh-material mapping for every format; OBJ/MTL fixture covers diffuse map/color/emission; corrupt/unknown/missing-file cases handled safely; host tests green; load time/memory recorded on host | planned |
| S28-T3 | **Skeletal animation loaders + CPU skinning:** implement `LoadModelAnimations` (`.iqm`, `.m3d`, `.gltf`/`.glb`), `UnloadModelAnimations`, `IsModelAnimationValid`, `UpdateModelAnimation`, `UpdateModelAnimationEx`; populate `ModelSkeleton` (bone names/parents/bind pose), per-animation keyframe poses, and pose/bone-matrix buffers; sample keyframes (translation/scale lerp, rotation slerp, wrap), propagate `boneMatrices = inverse(bindPose) * currentPose`, skin `animVertices`/`animNormals` with up to 4 bone influences and normal matrices, and blend two animations in `UpdateModelAnimationEx`; preallocate `animVertices`/`animNormals` at load/upload (no lazy per-frame allocation on Vita; keep field semantics); invalid/model/missing data safe no-op; skinned meshes draw via S27 pipeline. | `test_model_anim` verifies skeleton hierarchy, animation counts/keyframe counts, pose matrices/vertices against golden fixture values at several frames, two-animation blend at 0/0.5/1, `IsModelAnimationValid`, load/unload safety and zero frame allocations during updates/draws; hardware demo shows animated fixture without memory growth or frame allocation; no new core dumps | planned |
| S28-T4 | **Example, bench, hardware validation and release:** add `examples/raylib_models_loading` (new directory + `src/main.c` + `CMakeLists.txt` + `sce_sys`, registered in root `CMakeLists.txt`; loads static OBJ/glTF and an animated fixture from `app0:` assets, deterministic camera/animation frames with probes/screenshots) and bench route **26** `3d_model` (route switch + `run_window` + focused mode in `examples/bench_suite/src/main.c`; skinned/lit model at fixed vertex count); hardware validation (device/fw/clocks/build id), 3-repeat bench medians, clean shutdown/no new core dumps; update `docs/api.md` (665 functions, model/animation types/contracts/format matrix), `docs/api-stability.md`, regenerate ledger (609/630, 21 absent, 4 types absent), recipe `raylib-model-loading-and-animation-vita.md`, LL entries, skill draft + install, release notes v2.5.0, tag `v2.5`. | Host 41/41, docs/ledger green, 51 default VPKs (0/0), 31 bench route windows, hardware model/animation probes PASS + 960×544 screenshots, bench route 26 measured, clean shutdown, `check_release.sh` green, release tag `v2.5` | planned |

## Exit criteria

- All 16 functions and 5 types declared with exact baseline signatures; ledger
  609/630 implemented, 21 absent, 4 types absent; documented public functions 665;
  v2d extensions stay 32.
- Supported format matrix (OBJ/MTL, glTF/GLB, IQM, VOX, M3D; animations IQM/glTF/
  M3D) documented and verified with fixtures; static models, `.mtl` materials,
  skeletal animation, bone matrices and two-animation blending work on hardware;
  2D/S26/S27 behavior and performance unchanged.
- Host 41/41 including `test_model`, `test_model_anim`, GXM mock and zero frame
  allocations; CPU skinning works without per-frame malloc/locks/file I/O;
  animation buffers preallocated.
- Hardware validation recorded: `raylib_models_loading` probes PASS + screenshots,
  bench route 26 results, clean shutdown, no new core dumps.
- Docs, ledger, stability, recipe, lessons, skill, release notes, licences/NOTICE
  updated; v2.5.0 and tag `v2.5`.

## Lessons and recipes

- New recipe: `docs/recipes/raylib-model-loading-and-animation-vita.md` (format
  matrix, MIT loader vendoring, ownership rules, material/texture paths,
  skeleton/keyframe conversion, bone matrices/skinning/blending, fixtures and
  bounds/probes).
- Add `LL-NNN` lessons for measured loader memory/cost, skinning CPU cost, format
  edge cases (missing textures, corrupt files, vertex/index limits) and ownership.
- Update `docs/skill/psvitadeveloper/` with generalizable model/animation/loader
  findings and re-sync the installed skill.

## Notes

- Keep all model loading on `app0:`/`ux0:data` through existing path helpers; never
  write temp files into app directories. Fixtures are tiny original/procedurally
  generated test-only data to avoid shipping third-party assets.
- `LoadMaterials` matches raylib's `.mtl` scope; glTF and other model-file
  materials are produced by their loaders. `UnloadModel`/`UnloadMaterial` do not
  free caller-owned shaders/textures except the reference's documented
  `UnloadMaterial` map-texture behaviour (audit before coding).
- `UpdateModelAnimation` lazily allocates `animVertices`/`animNormals` in raylib;
  v2d preallocates them at load/upload so frame updates never allocate (document the
  behavioural equivalence).
- Model sizes on Vita are memory-constrained: enforce sane limits and reject huge
  models with a clear warning rather than exhausting MAIN/CDRAM; record budgets in
  the recipe.
- Never send VitaCompanion `reboot`/`destroy`; record device/firmware/clocks/build
  id with every measurement.
