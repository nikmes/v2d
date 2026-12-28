# Sprint 27 — Meshes, procedural geometry, materials and 3D collisions

> Status: planned (2026-12-28; readiness-reviewed 2026-12-28) · Depends on: S26
> (v2.3.0) · Deliverable: raylib-compatible `Mesh`/`Material` types, all
> `GenMesh*` builders, mesh upload/update/export/rendering, default lit material
> and all 3D collision/raycast functions, verified on hardware, released as
> additive minor **v2.4.0**

## Goal

Extend the S26 3D foundation from immediate primitives to indexed meshes and
materials: generate all raylib procedural meshes, upload/update/free/export meshes,
draw meshes and instances with a default lit material, and answer 3D box/sphere/ray
and ray-mesh collision queries with raylib 6.5-dev semantics.

Deliver exactly these baseline signatures with matching behaviour (32 functions):

- **Mesh generation (12):** `GenMeshPoly`, `GenMeshPlane`, `GenMeshCube`,
  `GenMeshSphere`, `GenMeshHemiSphere`, `GenMeshCylinder`, `GenMeshCone`,
  `GenMeshTorus`, `GenMeshKnot`, `GenMeshHeightmap`, `GenMeshCubicmap`,
  `GenMeshTangents`.
- **Mesh lifecycle/IO (6):** `UploadMesh`, `UpdateMeshBuffer`, `UnloadMesh`,
  `ExportMesh`, `ExportMeshAsCode`, `GetMeshBoundingBox`.
- **Mesh drawing (2):** `DrawMesh`, `DrawMeshInstanced`.
- **Materials (4):** `LoadMaterialDefault`, `IsMaterialValid`, `SetMaterialTexture`,
  `UnloadMaterial`.
- **3D collisions (8):** `CheckCollisionSpheres`, `CheckCollisionBoxes`,
  `CheckCollisionBoxSphere`, `GetRayCollisionSphere`, `GetRayCollisionBox`,
  `GetRayCollisionTriangle`, `GetRayCollisionQuad`, `GetRayCollisionMesh`.

Types added with baseline layout: `Mesh`, `Material`, `MaterialMap`,
`MaterialMapIndex`.

## Scope / non-goals

- **In scope:** the 32 functions and 4 types above; GXM mesh/material rendering using
  the S26 3D pipeline; a built-in lit 3D Cg material shader (albedo texture/color,
  vertex colors, normals, simple raylib-compatible default lighting and material
  maps); `Mesh` CPU arrays as authoritative data with a defined GXM upload/stream
  strategy; 16-bit/32-bit index and chunking validation; mesh export formats
  matching raylib 6.5-dev; host tests, GXM mock, `examples/raylib_meshes`, bench
  route **25**, docs/API/ledger, recipe, LL, skill, release v2.4.0.
- **Non-goals:** `Model`, `ModelAnimation`, `BoneInfo`, `ModelSkeleton`,
  `Transform`, `LoadModel*`, `DrawModel*`, `LoadMaterials`, model file loaders and
  skeletal animation (S28); automation, VR and `PSP_*` (S29); GLSL/OpenGL custom
  shaders and user-replaceable 3D shader source; PBR/IBL/cubemap material maps;
  GPU skinning; spatial acceleration for ray-mesh collision (raylib uses brute-force
  triangle tests); physics; mesh boolean/CSG; changing 2D APIs or `V2dDrawCmd`.
- **Scope guard:** additive minor **2.4.0**; host tests 37→39 (`test_mesh`,
  `test_collision3d`); documented public functions 617→649; raylib ledger
  implemented 561/630→593/630, absent 69→37 (3D/shaders/VR/automation 60→28;
  PSP platform stays 9); absent types 13→9; v2d extensions stay 32; default VPKs
  49→50; bench route windows 29→30; 2D fixed counts unchanged; 3D adds the lit
  material shader to its own 3D program table.

## Baseline and verified survey (2026-12-28)

- **S26 output (dependency):** 3D vertex/command/uniform rings, depth state/clear,
  cull/winding, shared 3D vertex layout, solid/textured 3D Cg programs,
  `BeginMode3D`/`EndMode3D`, immediate primitives/billboards; 37 host tests; ledger
  561/630, 69 absent, types absent 13; 49 VPKs, 29 bench windows; `include/raylib.h`
  has camera/ray/box types and raymath 3D helpers.
- **Missing in header:** `Mesh`, `Material`, `MaterialMap`, `MaterialMapIndex`;
  all 32 functions listed above.
- **raylib 6.5-dev reference facts (pinned source `ea2b90d`):**
  - `MAX_MATERIAL_MAPS` is **12** (internal default; `MaterialMapIndex` has 11 named
    maps 0..10: ALBEDO/DIFFUSE, METALNESS/SPECULAR, NORMAL, ROUGHNESS, OCCLUSION,
    EMISSION, HEIGHT, CUBEMAP, IRRADIANCE, PREFILTER, BRDF); `Material.maps` is a
    12-element allocation.
  - `MAX_MESH_VERTEX_BUFFERS` is **9** with default `SUPPORT_GPU_SKINNING 1`
    (7 otherwise): `vboId` slots follow raylib's default attribute indices
    0=position, 1=texcoord, 2=normal, 3=colour, 4=tangent, 5=texcoord2, 6=indices,
    7=boneIndices, 8=boneWeights (note this differs from the ordering of the
    public `ShaderLocationIndex` enum; use the reference's
    `RL_DEFAULT_SHADER_ATTRIB_LOCATION_*` values).
  - `UploadMesh` no-ops with a warning if `vaoId > 0`; allocates a 9-entry `vboId`
    array and fills a nonzero token for every present attribute/indices; uploads
    `animVertices`/`animNormals` instead of base vertices/normals when present.
  - `IsModelValid` requires non-null `meshes`/`materials`/`meshMaterial` and
    `meshCount>0`/`materialCount>0`, and for each mesh checks that every present
    array has a nonzero `vboId` slot (positions 0, texcoords 1, normals 2, colours
    3, tangents 4, texcoords2 5, indices 6; bone slots 7/8 with GPU skinning);
    our `UploadMesh` tokens must satisfy the same validity contract.
  - `UnloadMesh` frees `vaoId`/all `vboId` slots and `vboId`, then vertices,
    texcoords, normals, colours, tangents, texcoords2, indices, boneWeights,
    boneIndices, animVertices, animNormals.
  - `ExportMesh` supports **`.obj` only** (writes the raylib OBJ header comments,
    `v`/`vt`/`vn`/`f` lines with 6/4 decimal formats; `.gltf`/`.raw` are TODO and
    return false); `ExportMeshAsCode` writes a C header with `#define *_VERTEX_COUNT`,
    `*_TRIANGLE_COUNT`, and static arrays for vertices/texcoords/texcoords2/normals/
    colours/tangents/indices/bone data. Raylib allocates a fixed 64 MiB buffer for
    `ExportMeshAsCode` — v2d must write with bounded/chunked memory (never 64 MiB)
    while producing the same text layout.
  - `LoadMaterialDefault` allocates 12 maps, sets `shader.id`/`locs` to the default
    shader, diffuse map to the default 1×1 white RGBA texture, diffuse colour WHITE,
    specular colour WHITE; other maps zero. `IsMaterialValid` = `maps != NULL &&
    shader.id > 0`. `UnloadMaterial` unloads a non-default shader and non-default
    map textures, then frees maps (callers must not expect shared map textures to
    survive; match reference or document carefully). `SetMaterialTexture` assigns
    `material->maps[mapType].texture`.
  - `DrawMeshInstanced` loops `DrawMesh` per instance (no GPU instancing path);
    `GenMeshCube` is 24 verts/12 tris with fixed face winding; `DrawGrid`/primitive
    defaults audited in S26.
  - Texture wrap/filter APIs already exist in v2d (`SetTextureWrap`/`SetTextureFilter`
    map to `TEXTURE_WRAP_REPEAT/CLAMP/MIRROR_*` and GXM texture addrs/filters), so
    3D material maps can request repeat/clamp/mipmap filtering without new texture
    machinery.
- **Current reusable pieces:** `src/core/v2d_image*.c` supplies `Image` formats/pixel
  access for `GenMeshHeightmap`/`GenMeshCubicmap`; `src/core/v2d_collision.c`
  implements 2D collision only; `src/core/v2d_data_utils.c` has hash/file helpers;
  `src/core/v2d_file_utils.c`/`v2d_path.c` handle paths; S25 custom shader registry
  stays 2D-only; no model loaders/third-party model libs yet (S28).
- **GXM:** `sceGxmDraw` supports `SCE_GXM_INDEX_FORMAT_U16` and
  `SCE_GXM_INDEX_FORMAT_U32`; `sceGxmSetCullMode` and depth state are available;
  3D output uses the S26 ring pipeline. A mesh vertex/index stream must respect the S26 shared vertex layout;
  index-cap/32-bit index behaviour is validated in T0.

## Tasks

| Id | Task | Acceptance | Status |
|---|---|---|---|
| S27-T0 | **Mesh/material/render design spike (go/no-go):** audit raylib 6.5-dev mesh generation/export/default-material/lit conventions and collision/ray algorithms from the pinned source; on hardware measure the two GPU strategies — stream mesh vertices/indices through the S26 3D frame ring per draw vs cached GXM vertex/index buffers — for representative meshes (1k–20k triangles) with the shared S26 vertex layout; verify GXM U16 vs U32 index limits/chunking and material texture-unit binding (albedo + optional second map) with wrap/filter setting; confirm a mesh drawn via streaming satisfies `IsModelValid`-style `vboId` token semantics without GL objects. | Spike run clean (no new core dumps, clean shutdown); chosen strategy documented with measured `draw`/`cpu`/memory numbers and frame-alloc 0; vertex stride/attribute slots and index chunking rules recorded in the recipe draft; go/no-go for 3D mesh pipeline before public headers change | planned |
| S27-T1 | **`Mesh` type + procedural generators + lifecycle/export:** add `Mesh` struct with baseline fields/order; implement `GenMeshPoly`, `GenMeshPlane`, `GenMeshCube`, `GenMeshSphere`, `GenMeshHemiSphere`, `GenMeshCylinder`, `GenMeshCone`, `GenMeshTorus`, `GenMeshKnot`, `GenMeshHeightmap`, `GenMeshCubicmap`, `GenMeshTangents`; implement `UploadMesh`, `UpdateMeshBuffer`, `UnloadMesh`, `ExportMesh`, `ExportMeshAsCode`, `GetMeshBoundingBox`. Keep CPU arrays authoritative per T0; `UploadMesh` allocates 9 `vboId` token slots/`vaoId` generation token, validates dimensions/attribute arrays and is idempotent (`vaoId > 0` warning); `UpdateMeshBuffer` indexes the reference `vboId` slots, updates visible CPU data with bounds checks and invalidates caches; `UnloadMesh` frees all arrays/tokens per reference; `GetMeshBoundingBox` handles null/empty meshes; export `.obj` and C header with bounded memory and exact text layout. | `test_mesh` validates every generator's vertex/triangle counts, bounds, normals/UVs/tangents, face winding and index ranges against golden values; heightmap/cubicmap use Image formats; export golden files + rejected unsupported extensions; `UpdateMeshBuffer`/`UploadMesh`/`UnloadMesh` ownership/bounds/idempotence; no leaks/allocator calls in frame path | planned |
| S27-T2 | **Mesh drawing and materials:** add `MaterialMapIndex` (11 named maps 0..10; 12-entry map allocation), `MaterialMap`, `Material`; implement `LoadMaterialDefault`, `IsMaterialValid`, `SetMaterialTexture`, `UnloadMaterial`; add the 3D default lit Cg shader (MVP/model/view/projection, normal matrix, albedo map/color, vertex color, simple raylib-compatible default directional/ambient lighting; map slots albedo/normal/emission/roughness/metalness/occlusion as supported, default 1×1 white texture handle); wire `DrawMesh`, `DrawMeshInstanced` to the S26/S27 3D pipeline with transform matrices, diffuse tint, depth/culling, texture unit binding (primary + secondary map if used), and deferred free; `DrawMeshInstanced` follows raylib's per-instance `DrawMesh` semantics (null/zero-instance safe; efficient streaming/batching). | `test_mesh`/GXM mock verify material defaults/12-map lifecycle/validity/texture binding/transform uniforms/instancing; hardware probe scene shows textured/lit meshes with correct depth, tint, winding and transforms; >64k index / large mesh chunking verified on hardware; `test_frame_alloc` remains 0; invalid mesh/material calls warn once and skip | planned |
| S27-T3 | **3D collision and raycasts:** implement `CheckCollisionSpheres`, `CheckCollisionBoxes`, `CheckCollisionBoxSphere`, `GetRayCollisionSphere`, `GetRayCollisionBox`, `GetRayCollisionTriangle`, `GetRayCollisionQuad`, `GetRayCollisionMesh` with raylib 6.5-dev formulas and edge semantics (inclusive boundary hits, normal direction, distance/point, ray normalization/transform, mesh brute-force triangle tests in local space, closest-hit rules); audit exact reference code and handle degenerate/negative-radius/null-mesh inputs safely. | `test_collision3d` covers hits/misses/tangent/inside/degenerate cases and golden numeric outputs for every function; mesh collision tested against generated cube/plane/sphere meshes and transformed matrices; no allocations/leaks; host tests green | planned |
| S27-T4 | **Example, bench, hardware validation and release:** add `examples/raylib_meshes` (new directory with `src/main.c`, `CMakeLists.txt`, `sce_sys`, registered in root `CMakeLists.txt`; procedural mesh showcase + instance transforms + collision/ray visualization deterministic probes/screenshots; default VPK) and bench route **25** `3d_mesh` (add route switch/`run_window`/focused-mode selection in `examples/bench_suite/src/main.c`; textured/lit indexed mesh + instanced cubes); hardware validation with device/fw/clocks/build id, 3-repeat bench medians, clean shutdown/no new core dumps; update `docs/api.md` (649 functions, mesh/material/collision types/contracts), `docs/api-stability.md`, regenerate ledger (593/630, 37 absent, 9 types absent), recipe `raylib-mesh-material-collision-vita.md`, LL entries, skill draft + install, release notes v2.4.0, tag `v2.4`. | Host 39/39, docs/ledger green, 50 default VPKs (0/0), 30 bench windows, hardware mesh probes/screenshots 960×544, bench route 25 measured, clean shutdown, `check_release.sh` green, release tag `v2.4` | planned |

## Exit criteria

- All 32 functions and 4 types declared with exact baseline signatures; ledger
  593/630 implemented, 37 absent, 9 types absent; documented public functions 649;
  v2d extensions stay 32.
- All procedural meshes, export formats, default material/lit rendering, mesh
  instancing and 3D collision/raycast functions behave per raylib 6.5-dev on host
  and hardware; 2D behavior/perf unchanged; 2D fixed GXM mock counts preserved.
- Host 39/39 including `test_mesh`, `test_collision3d`, extended GXM mock and zero
  frame allocations; large-mesh/index chunking safe on hardware.
- Hardware validation recorded: `raylib_meshes` probes PASS + screenshots, bench
  route 25 results, clean shutdown, no new core dumps.
- Docs, ledger, stability, recipe, lessons, skill, release notes updated; v2.4.0
  and tag `v2.4`.

## Lessons and recipes

- New recipe: `docs/recipes/raylib-mesh-material-collision-vita.md` (mesh storage
  strategy, 9-slot `vboId` token/IsModelValid contract, vertex/index limits and
  chunking, lit default material shader, draw/instancing, export formats with bounded
  memory, collision golden tests).
- Add `LL-NNN` lessons for measured mesh streaming/caching, GXM index limits,
  material/texture binding and lit shader performance.
- Update `docs/skill/psvitadeveloper/` with generalizable mesh/material/3D collision
  findings and re-sync the installed skill.

## Notes

- Preserve the S26/S25 2D paths and 32-byte `V2dDrawCmd`; 3D mesh/material draws
  stay in the separate 3D program/batch/ring system and keep the GXM mock's 2D
  fixed counts intact.
- If T0 shows streaming vertices per draw is too slow for the target, implement a
  validated cached GXM buffer path for uploaded meshes while preserving raylib
  `UploadMesh`/`UpdateMeshBuffer` semantics and the `vboId` validity contract;
  measure and record both arms.
- `ExportMeshAsCode` must not use raylib's fixed 64 MiB buffer on Vita; stream or
  write exact-sized chunks and keep golden output identical. `ExportMesh` supports
  `.obj` only (matching raylib 6.5-dev); unsupported extensions return false.
- Material shader is the built-in 3D lit Cg program; GLSL/custom 3D material shader
  source is out of scope. All 3D shaders remain Cg compiled with `SceShaccCg`.
- Texture wrap/filter already supported by `SetTextureWrap`/`SetTextureFilter`; use
  them for material maps rather than adding new texture state.
- Never send VitaCompanion `reboot`/`destroy`; record device/firmware/clocks/build
  id with every measurement.
