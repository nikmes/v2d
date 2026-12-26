# Native SceGxm 2D renderer notes

- Display: three 960×544 RGBA8 buffers (stride 1024) in CDRAM; `sceGxmDisplayQueueAddEntry`
  with sync objects and a display callback that calls `sceDisplaySetFrameBuf(NEXTFRAME)`
  and waits `sceDisplayWaitVblankStartMulti(vblank_interval)`. `maxPendingCount = 2`.
  `SetTargetFPS(60)` = 1 vblank; 30 = 2 vblanks; `vblank_interval=0` is uncapped (short
  probes only; sustained uncapped runs proved unreliable/hung on a test unit — use capped
  runs and CPU record time for headroom).
- Frame start: wait for frame `f-3` via a GXM notification (never `f`), poll fences and
  retire deferred frees, begin display scene with a **depth/stencil surface** (a NULL
  depth surface makes `sceGxmDraw` fail `0x805B001F`). Clear via a small clear program
  (GXM has no clear command).
- Frame end: end scene with a notification; queue the flip; no `sceGxmFinish` in the loop
  (`sceGxmFinish` only at shutdown).
- Shaders: fixed Cg programs compiled at runtime with `SceShaccCg`, cached as GXP blobs
  under `ux0:data/<TITLE>/shaders/`; provider interface allows offline `psp2cgc` blobs.
  Blends are baked into fragment programs (one program per kind × blend); state cache
  tracks program/texture/viewport/scissor/stencil; count actual switches for stats.
- Batcher: record draws into frame rings (vertex + command), do not reorder draws (painter's
  order); merge only consecutive draws with identical state (program, blend, texture).
  Packed vertices: `s16.4` subpixel x/y, `f16` u/v, premultiplied u8×4 colour (12 bytes).
  Cap quads per run so both vertices (`quads*4 < 64,000` for 16-bit indices) and index count
  are safe (8,192 quads = 49,152 indices was stable on hardware; 16,000-quad runs with
  96,000 indices were suspected in a benchmark hang — keep the lower cap).
- Ring memory is uncached MAIN (`USER_RW_UNCACHE`): CPU writes to vertex rings are the
  dominant record cost for heavy scenes; count bytes written per frame. Keep camera
  transforms off the per-vertex path when inactive and hoist colour/UV fast paths.
- Textures: upload RGBA8 from a staging buffer in a CDRAM pool (or MAIN fallback);
  premultiply alpha + generate mip levels at upload; POT textures use GXM Morton swizzle,
  NPOT use linear rows padded to 8 px; A8 glyph atlases use `U8_R111` (byte in alpha) with
  a mask program; linear POT 1024×1024 pages, POINT/CLAMP.
- Render targets: RGBA8 only in this library; multi-scene frames share the same per-frame
  ring segment and require `<scene>EndScene` + `<scene>BeginScene` between targets; the
  first display scene must be started before `BeginTextureMode` switches. RT textures are
  top-down (row 0 = top) — raylib/GL ports that flip with a negative source height come
  out upside down; use positive height. `[measured: fw 3.70]`
- Frame timing: `GetFrameTime`/`GetFPS` must be the wall interval between consecutive
  `EndDrawing` calls; measuring `BeginDrawing`→`EndDrawing` excludes post-draw game work
  and makes fixed-timestep games run slow (66 fps logged while wall 60). `[measured]`
- Blocking screenshot (`LoadImageFromScreen` + PNG export) costs ~1.6 s on hardware;
  keep it out of perf/soak windows and poll file-based capture requests sparsely.
  `[measured: fw 3.70]`
- Readback/screenshot: outside a frame, `sceGxmDisplayQueueFinish()` then
  `sceKernelSyncVMDomain(uid, front_data, size)` and copy rows from stride-1024 memory;
  encode PNG with `stb_image_write`. Blocking ≤2 frames; reject calls inside a frame.
  Note: console-side plugin overlays can be written into the display buffer; probe pixels
  away from fixed overlay regions when verifying.


## Cubemap textures on GXM (S14)

- `sceGxmTextureInitCube` needs square power-of-two faces; for faces ≥ 16 px each face's data
  must start on a 2 KiB boundary (OpenSK-Vita repacks faces for this; packed faces sampled the
  wrong face). v2d builds swizzled RGBA8 face data (1 mip) with 2048-aligned stride and
  validates the descriptor. `[measured: v2d S14; design reference: OpenSK-Vita]`
- Register cube textures in the same fence-deferred texture pool/registry; reject them in
  2D draw/readback paths rather than binding them to 2D samplers. `[practice]`
