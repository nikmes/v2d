# Recipe — GXM textures: decode, layout, pool, handles and sprites

**When:** adding image loading and textured 2D sprites on a native SceGxm renderer
(S04 onward).

## Steps

1. **Decode** (portable, `src/core/v2d_image.c`): vendor `stb_image.h` under
   `third_party/stb/` (pinned commit + licence), one TU with `STBI_ONLY_{PNG,JPEG,BMP,
   GIF,TGA,PSD}`, `STBI_NO_STDIO`, `STBI_NO_LINEAR`; `LoadImageFromMemory` uses
   `stbi_load_from_memory(..., 4)` → straight-alpha R8G8B8A8, `Image.mipmaps = 1`.
   `LoadImage` reads via `LoadFileData` (declared weak in core so host tests can stub
   it). Failures log `LOG_WARNING` and return `{0}`.
2. **Prepare** (`src/core/v2d_texload.c`): premultiply `(c*a+127)/255`; box-filter mip
   chain (levels = `floor(log2(min(w,h)))+1`); layout per level:
   - **POT**: swizzled Morton order, x in odd bits and y in even bits; non-square POT is
     a row/column of `min(w,h)²` Morton squares; levels packed tightly; 32 bpp 4×4 tile
     order `(0,0),(0,1),(1,0),(1,1),(0,2),(0,3),(1,2),(1,3),(2,0),(2,1),(3,0),(3,1),
     (2,2),(2,3),(3,2),(3,3)`.
   - **NPOT (linear)**: row stride `align(level_width, 8)` pixels; with mipmaps the
     level *offsets* use `next_pot(w) × next_pot(h)` layout dimensions halving per
     level (so 40×24 with 5 mips = 8192+2048+512+128+64 = 10,944 B); zero the buffer
     then write rows.
3. **GPU pool** (`src/core/v2d_pool.c` + `v2d_vita_gxm.c`): one CDRAM block (32 MiB,
   fallback 16/8) and one uncached-MAIN block (8 MiB), mapped once with `sceGxmMapMemory`;
   best-fit sub-allocator with alignment (textures 16 B); sync the pool block after
   upload (`sceKernelSyncVMDomain`) and return sub-blocks after the frame fence.
4. **Descriptor/registry** (`src/gfx/vita/v2d_gfx_texture.c`): `SceGxmTexture` via
   `sceGxmTextureInitSwizzled` (POT) or `InitLinear` (NPOT), format
   `SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ABGR`, `mipCount` = level count; default sampler:
   min/mag `LINEAR`, `sceGxmTextureSetMipFilter(ENABLED)` when mips>1, U/V `REPEAT`;
   `sceGxmTextureValidate` must return ≥ 0. Handles are `(generation<<16)|(slot+1)` in
   a 512-entry table; `UnloadTexture` kills the handle and defers pool-free + slot
   retire; stale handles are rejected/skipped.
5. **Program/batch** (`shaders/rgba_f.cg`, `V2D_PROG_RGBA`): fragment shader
   `uniform sampler2D uTex : TEXUNIT0; return (half4)tex2D(uTex, vUV) * vColor;`; the
   sampler resource index must be 0. `V2dDrawCmd`'s RUN union holds the texture handle;
   the batcher key is `(program, blend, texture)`; `v2d_batch_set_texture` closes the
   open run on change; solid runs record texture 0. `SetTextureFilter`/`SetTextureWrap`
   flush, edit the descriptor and bump the epoch; the state cache binds on `(pointer,
   epoch)` change.
6. **Sprites** (`src/core/v2d_sprites.c`): raylib 5.5 `DrawTexture*`/NPatch semantics
   (`DrawTextureEx` origin (0,0), `DrawTexturePro` negative source handling, NPatch
   borders in dest units with small-dest clamping, layouts 3×3/1×3/3×1); UVs =
   source/tex size; TL,TR,BL,BR quads through `v2d_batch_add_quad_verts` so camera and
   scissor apply.
7. **Examples/assets**: generate own PNGs with a committed script; pack them with
   `v2d_add_vpk(... APP_FILES src path …)`; deploy with `deploy.sh install` once so
   `app0:assets/` exists, then fast loop.

## Verify

- Host: `test_image` (fixtures PNG/TGA/PSD exact, BMP/GIF exact, JPG dims, corrupt/empty
  fail), `test_texture` (swizzle tile order, 8-pixel linear stride, POT-rounded mip
  offsets, premultiply, pool), `test_sprites` (rotation/UVs/negative source/NPatch),
  `test_gxm_mock` (5 programs, sampler param, bind-once, epoch rebind, stale skip).
- Hardware (`textures_basic`): POT `pixel0=0xFF0000FF`, `center=0xFFFF0000`; NPOT
  `probe_100_100=0xFFFF00FF`, `probe_700_400=0xFF0080FF`; mipdot minified
  `probe_240_420=0xFF323232`; `textures: live=0 bytes=0`.
- `textures_sprite_animation`: `center=0xFF00FFFF` (yellow frame), `probe_700_400=
  0xFF0080FF` (tint). `textures_npatch_drawing`: `probe_100_100=0xFF0000FF` (corner),
  `center=0xFFFFFFFF`, `probe_700_400=0xFF30E400` (bottom edge).

## Pitfalls

- Do **not** pack NPOT linear mips naively: rows are 8-pixel aligned and mip level
  offsets use power-of-two-rounded dimensions (LL-024).
- `sceGxmTextureInitSwizzled` rejects non-power-of-two dimensions; use linear for NPOT.
- `set_texture`/filter edits after binding need a re-bind; bump the epoch (the GPU copies
  the descriptor when `sceGxmSetFragmentTexture` is called) (LL-025).
- PSD alpha: stb_image un-mattes partially transparent PSD pixels assuming a white
  matte; test fixtures with alpha should use PNG/TGA.
- Fast deploy does not upload `assets/`; use install mode once (LL-028).
- One `sceKernelAllocMemBlock` per small texture wastes 256 KiB CDRAM granularity — use
  the pool.
