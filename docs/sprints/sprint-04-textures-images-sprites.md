# Sprint 04 — Textures, images and sprites

> Status: done (2026-12-25) · Depends on: S03 · Deliverable: image decoding,
> texture upload with premultiplied alpha and mips, texture registry/pool, and the
> raylib `DrawTexture*` family (including 9-slice) verified on hardware

## Goal

Load images, upload them as GXM textures with premultiplied alpha, mip chains and the
right memory layout, manage GPU texture memory and handles, and draw them as sprites
with source rectangles, rotation, origin, scale, tint and 9-slice. Decode/mip/swizzle
live in portable core code with host tests; the GXM descriptor/state/binding path is
covered by the host mock; three examples verify pixels on a physical Vita.

## Scope / non-goals

In scope: `Image` struct and minimal image API (`LoadImage`, `LoadImageFromMemory`,
`UnloadImage`), `PixelFormat`/`TextureFilter`/`TextureWrap`/`NPatchInfo`/`NPatchLayout`
enums/structs, `Texture2D`/`Texture` raylib fields, `LoadTexture`,
`LoadTextureFromImage`, `UnloadTexture`, `IsTextureValid`, `SetTextureFilter`,
`SetTextureWrap`, `GetTextureWidth`/`GetTextureHeight` accessors, `DrawTexture`,
`DrawTextureV`, `DrawTextureEx`, `DrawTextureRec`, `DrawTexturePro`,
`DrawTextureNPatch`, texture handles/validation, deferred unload, GPU pool allocation,
decode via `stb_image`, three examples with committed test assets. Not in scope: render
targets (S05), fonts/A8 glyph atlas (S06; uploader is structured for A8), blend modes
beyond NONE/NORMAL (S05), `ImageDraw*`/`ImageResize`/`ImageFormat`/`GenTextureMipmaps`/
`UpdateTexture`/`LoadImageAnim`, compressed texture formats (UBC/PVRTC/ETC), atlas tools
(S10), public `v2d_stats()` (S10).

## Starting state from S03 (verify/extend, do not duplicate)

- `include/raylib.h` has `Vector2`, `Rectangle`, `Color`, `Camera2D`, shapes, scissor,
  math/colour; no `Image`/`Texture2D`/texture or NPatch declarations yet.
- `src/core/v2d_batch.c`: 12-byte vertices with f16 UVs, 16,000-quad runs, 32-byte
  `V2dDrawCmd` (`kind, program, blend, reserved, first_vertex, vertex_count,
  quad_count`, 16-byte union used by `clear_color`/`scissor`; RUN leaves the union free),
  run key `(program, blend)`, camera transform in `v2d_batch_add_quad_verts`, helper
  quads for scissor.
- `src/gfx/vita/`: programs `SOLID`/`CLEAR` × blends NONE/NORMAL, `quad_v` (has `aUV`),
  `solid_f`, `clear_v`/`clear_f`; state cache has `texture` pointer and
  `v2d__gfx_state_set_texture` (hardcoded texture unit 0, no sampler version); submit
  walks CLEAR/RUN/SCISSOR; stats in `V2dGfxStats`.
- Platform: `v2d__gpu_alloc` = one `sceKernelAllocMemBlock` per resource (CDRAM align
  256 KiB!), `v2d__gpu_free`, `v2d__gpu_free_deferred` via the frame-tagged defer queue
  (capacity 64, `(frame-1)%3` rings); shader provider embeds 4 `.cg` files and caches
  GXP; `CloseWindow` shuts GXM down.
- Host mock: shadow `psp2/gxm.h` + `gxm_mock.c`; `SceGxmTexture` is `{ int mock; }` (4 B
  vs 16 B real), `sceGxmSetFragmentTexture` exists but does not count/validate; no
  texture init/filter/wrap/mip functions; no sampler parameter in
  `sceGxmProgramFindParameterByName`.
- Examples: `v2d_add_vpk` packs only `eboot.bin` + `sce_sys/*`; no app asset files yet.
  Framebuffer check logs 4 fixed probes (`pixel0`, `probe_100_100`, `center`,
  `probe_700_400`).
- No `stb_image.h` in the repo or SDK; no third-party directory yet.

## Tasks

| Id | Task | Acceptance | Status |
|---|---|---|---|
| S04-T0 | **Layout spike (hardware, before the full pipeline):** upload a tiny 32×32 and non-POT 40×24 RGBA8 test pattern with distinct corner/row colours; try `sceGxmTextureInitSwizzled` (POT), `sceGxmTextureInitSwizzledArbitrary` (NPOT), `sceGxmTextureInitLinear` (NPOT, with and without mips), format `SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ABGR`; verify channel order (R/G/B/A not swapped), V orientation (texture top row = screen top row with `v=0`), mip selection with `MIPMAP_LINEAR` at 4× minification, and `sceGxmTextureValidate` return codes; record the exact accepted descriptors and chosen NPOT/mip policy in this file | hardware log + 4 probes prove orientation/channels; a written policy: POT → swizzled Morton, NPOT → linear (or padded) with mip rule; no full pipeline built yet | done |
| S04-T1 | **Image decode:** vendor `stb_image.h` under `third_party/stb/` with a pinned upstream version/commit and its public-domain/MIT licence text; one TU `src/core/v2d_image.c` defines `STB_IMAGE_IMPLEMENTATION` with `STBI_ONLY_{PNG,JPEG,BMP,GIF,TGA,PSD}` and warning suppression; add raylib 5.5 exact `Image { void *data; int width, height, mipmaps, format; }`, `PixelFormat` values (`GRAYSCALE=1 … R8G8B8A8=7`), `LoadImage`, `LoadImageFromMemory(fileType, data, size)`, `UnloadImage`, `IsImageValid`; `LoadImage*` always returns `PIXELFORMAT_UNCOMPRESSED_R8G8B8A8`, `mipmaps=1`, straight alpha; missing/corrupt/unsupported logs (`LOG_WARNING`) and returns `{0}`; commit small fixtures under `tests/fixtures/` (PNG/BMP/TGA/GIF/JPG/PSD + corrupt + empty) | host `test_image`: known pixel values per fixture, dimensions, format, straight alpha preserved; failure paths return empty image and log; no leak on repeated load/unload; `check_no_gl.sh` still passes (header is portable) | done |
| S04-T2 | **Upload pipeline + GPU pool:** portable `src/core/v2d_texload.c` (or split `v2d_tex_upload.c`): RGBA8 → premultiply alpha `(c*a+127)/255`; mip chain via box filter (level k = half size, floor 1×1); POT swizzle to GXM Morton/tile layout (32 bpp tile 4×4, levels packed, our own implementation from the public Morton description — no GPL/OpenSK code), NPOT policy per S04-T0; `V2dTexFormat { RGBA8, A8 }` hook so S06 can add A8 without rewriting the uploader; texture chain-size helper; add a GPU pool in `v2d_vita_gxm.c` (CDRAM pool block default 32 MiB, sub-allocated best-fit, 16-byte texture alignment; MAIN GPU pool fallback 8 MiB; return to pool on free, deferred via fence) and route texture blocks through it; `V2dGfxTexture` descriptor init in `src/gfx/vita/v2d_gfx_texture.c` (or `v2d_gfx_state`): `sceGxmTextureInitSwizzled`/`Linear`, `sceGxmTextureSetMipmapCount`, default sampler (see T5), `sceGxmTextureValidate` logged; expose an upload function taking a destination buffer so host tests cover premultiply/mip/swizzle/chain-size without a GPU | host `test_texture`: reference-vector swizzle for 32×32/8×8/4×4 RGBA8, mip values/sizes, premultiply, chain size, NPOT policy; pool alloc/free/alignment/exhaustion unit test (portable pool logic); mock validates descriptor init/filter/mip calls and formats; hardware T0 spike already proved the layout | done |
| S04-T3 | **Texture registry and lifetime:** fixed handle table (e.g. 512 entries) with generation handles `index | generation<<16`; `Texture2D`/`Texture` raylib fields `{id, width, height, mipmaps, format}` where `id` is the handle; `LoadTexture(fileName)` = `LoadImage` + `LoadTextureFromImage` + `UnloadImage`; `LoadTextureFromImage` validates image (non-empty, R8G8B8A8) and returns `{0}` + log on failure; `UnloadTexture` marks the handle stale immediately and queues the GPU block/entry release through the fence (current frame tag if in a frame, next frame otherwise); `IsTextureValid`; `GetTextureWidth/Height` accessors (not in raylib 5.5 headers; convenience); `vertex/bytes` counters (live count, allocated bytes, peak) in a small stats struct logged at shutdown (`textures: live=0 bytes=0`); shutdown frees any still-live texture (and logs); batcher/submit handle stale handles by skipping with one log | host/mock tests: allocate/lookup/unload/stale-handle rejection, generation reuse, deferred retire ordering; no double free; hardware examples log `textures: live=0`; mock validates deferred unload tag | done |
| S04-T4 | **Sprite draws and 9-slice:** add `NPatchInfo { Rectangle source; int left, top, right, bottom; int layout; }`, `NPatchLayout` (`NINE_PATCH=0`, `THREE_PATCH_VERTICAL`, `THREE_PATCH_HORIZONTAL`), `TextureFilter`, `TextureWrap` enums with raylib 5.5 values; implement raylib semantics in `src/core/v2d_shapes.c` (or `v2d_sprites.c`): `DrawTexture`/`V` (top-left at position, full source), `DrawTextureEx` (dest = size×scale, origin (0,0), rotation degrees), `DrawTextureRec` (dest = pos + abs(source size)), `DrawTexturePro` (negative source width flips U/x, negative source height shifts `source.y`; negative dest width/height made positive; rotation around `origin` relative to dest; UVs = source/texWidth, source/texHeight), `DrawTextureNPatch` (raylib 5.5 border logic: borders in dest units, UVs proportional to source, layout 3×3/1×3/3×1, `drawCenter`/`drawMiddle` disabled and borders scaled when dest is smaller than border sum; rotation/origin via dest transform; max 9 quads, all same texture key); all sprites go through `v2d_batch_add_quad_verts` with TL,TR,BL,BR order so Camera2D applies; tint premultiplied by vertex packing | host `test_sprites`: vertex positions/UVs for identity, scale, rotation (incl. 90°), origin offset, negative source width/height, tint; NPatch quad count/positions/UVs incl. small-dest clamping; camera-transformed bounds; no invalid texture draws | done |
| S04-T5 | **Textured program, batch key and sampler state:** add `shaders/rgba_f.cg` (`uniform sampler2D uTex : TEXUNIT0; return (half4)tex2D(uTex, vUV) * vColor;`), add it to `src/CMakeLists.txt` embed list/sources, `v2d_vita_shader.c` (`V2D_SHADER_COUNT` 5) and `V2dGfxShaderSet`; `V2D_PROG_RGBA` in the program cache (quad_v + rgba_f, blends NONE/NORMAL in S04; validate sampler parameter category/resource index 0 at init and log otherwise); extend `V2dDrawCmd` union (still 32 B) with `uint32_t texture` handle for RUN; batcher key becomes `(program, blend, texture)`; add `v2d_batch_set_texture` and make solid/clear draw paths clear the texture key; `v2d__gfx_submit` resolves the handle to `V2dGfxTexture*`, binds via `v2d__gfx_state_set_texture` (unit 0) only when the pointer + sampler epoch changes; `SetTextureFilter`/`SetTextureWrap` update the descriptor, flush the open run and bump the sampler epoch so the next draw re-binds; default sampler = magnify LINEAR, minify `MIPMAP_LINEAR` when mips > 1 else LINEAR, wrap REPEAT; map filter/wrap enums to GXM (POINT→POINT, BILINEAR→LINEAR + `MIPMAP_POINT` min when mips>1, TRILINEAR→`MIPMAP_LINEAR`; REPEAT/CLAMP/MIRROR/MIRROR_CLAMP; anisotropic → TRILINEAR + log once); mock gets 16-byte `SceGxmTexture`, texture init/filter/wrap/mip functions, sampler parameter `uTex` (category SAMPLER, resource 0), `SetFragmentTexture` call counting/validation, no-duplicate-bind and sampler-epoch rebind tests | host `test_gxm_mock`: 5 programs created (rgba fragment programs for valid blends), sampler param found, binding calls only on change, filter/wrap bump forces re-bind, stale handle skipped; `test_batch`: texture change closes run, consecutive same-texture sprites merge into one run, solid after sprite starts a new run; hardware example proves textured colour/tint | done |
| S04-T6 | **Examples, assets and probes:** extend `v2d_add_vpk` (cmake/v2d_vita.cmake) with optional app files (e.g. `APP_FILES path1 dest1 ...`, packed under `app0:assets/...`), commit our own small assets generated by a committed script under `examples/.../assets/` (no raylib logo/licensed art): `textures_logo_raylib`-style (`textures_basic`): 64×64 RGBA PNG with distinct colour blocks/quadrants (e.g. at texels (0,0) red, (6,11) green, (32,32) blue, (46,47) white) drawn full-screen with `DrawTexturePro` so the four shutdown probes hit four different texture colours and prove channel order + V orientation: expected `pixel0=0xFF0000FF` (red), `probe_100_100=0xFF30E400` (green 0,228,48), `center=0xFFFF0000` (blue), `probe_700_400=0xFFFFFFFF` (white) — adjust exact probe values to the committed asset and record them; `textures_sprite_animation`: 4-frame 32×32 sprite sheet (128×32 PNG), `DrawTextureRec` animation + a rotated/tinted `DrawTexturePro` sprite, probes verify the visible frame/tint; `textures_npatch_drawing`: 48×48 9-slice panel (16 px borders, distinct border vs centre colours) stretched to a large dest, probes verify border thickness/colour and stretched centre; 600 frames each, 60 fps, clean shutdown; examples unload textures (log `textures: live=0`); run S03 regressions (`hello_pipeline`, `hello_scissor`, `shapes_camera_2d`) | examples build, `check_vpk.py` clean (assets present in VPK), hardware probes match, no core dump, no texture leak log | done |
| S04-T7 | **Hardware evidence + docs close:** record device/firmware/clocks/build id, probes/stats/60 fps for the three examples and regressions; add `LL-NNN` entries (texture layout/NPOT/mip/UV orientation, pool/handle/unload, sampler/state key), recipes (e.g. `gxm-texture-upload-and-sprites.md`), update `docs/skill/psvitadeveloper/SKILL.md`, design/plan/README; commit | sprint note added; lessons/recipes/skill updated per AGENTS.md | done |

## Exit criteria

- [x] `test_image`, `test_texture`, `test_sprites`, `test_batch`, `test_gxm_mock` green;
      `stb_image` vendored with licence; decode failure paths log cleanly.
- [x] Host tests cover premultiply/mip/swizzle reference vectors and NPOT policy; a
      hardware spike (S04-T0) proved layout/channels/orientation before the pipeline.
- [x] Textured program (`rgba`), texture-keyed batching and sampler state validated by
      mock (no duplicate binds, filter/wrap rebind, stale handles skipped).
- [x] Texture registry/pool: no leaks, deferred free after fence, shutdown reports
      `textures: live=0`.
- [x] Three texture examples run at 60 fps on hardware with matching probes; S02/S03
      regression examples still match; `check_no_gl.sh` and `check_vpk.py` pass.
- [x] Lessons learned, recipes and the `psvitadeveloper` skill updated with S04 findings.

## Review findings applied (2026-12-25)

1. **Assets/code missing from the plan.** `stb_image.h` is not in the repo or SDK and
   `v2d_add_vpk` cannot pack app files; hardware examples need committed assets and
   fixtures. Added: vendor `third_party/stb/stb_image.h` with pinned version + licence,
   single implementation TU with `STBI_ONLY_*`, `tests/fixtures/`, a committed asset
   generator, and an `APP_FILES` option on `v2d_add_vpk`.
2. **Texture layout constraints were unspecified.** `sceGxmTextureInitSwizzled` needs
   power-of-two dimensions; raylib images are arbitrary NPOT; mip chain packing and
   swizzle tile size (32 bpp → 4×4 tiles) must be defined, and V orientation/channel
   order (`U8U8U8U8_ABGR`) must be checked on hardware. Added **S04-T0** hardware spike
   and a written POT-swizzled / NPOT policy, plus reference-vector host tests.
3. **No GPU pool.** One `sceKernelAllocMemBlock` per texture wastes 256 KiB CDRAM per
   small sprite and exhausts the ~110 MiB CDRAM quickly. Added a CDRAM pool (default
   32 MiB) + MAIN fallback with alignment and deferred return in S04-T2; texture bytes
   are counted and logged.
4. **Handles and unload lifetime were vague.** Pinned the handle format (`index |
   gen<<16`), registry capacity, `id` in `Texture2D`, stale-handle rejection, deferred
   release (current frame tag if in a frame), shutdown freeing live textures, and
   `textures: live=0` evidence. Added `IsTextureValid`; `GetTextureWidth/Height` are
   convenience accessors (not in raylib 5.5 headers).
5. **Batch/command/program split was missing.** Added `V2D_PROG_RGBA` + `rgba_f.cg`
   (sampler `: TEXUNIT0`, `tex2D * vColor`), the texture handle in `V2dDrawCmd`'s free
   union slot (still 32 B), batcher key `(program, blend, texture)`, solid/clear
   clearing the texture key, and mock support (16-byte `SceGxmTexture`, texture
   functions, sampler parameter, bind counting).
6. **Sampler semantics contradicted GXM.** Filter/wrap are stored in the `SceGxmTexture`
   descriptor, not global state; `SetTextureFilter`/`SetTextureWrap` mutate the
   descriptor, bump a sampler epoch and flush the open run so the next draw re-binds.
   Default sampler pinned (LINEAR mag, `MIPMAP_LINEAR` min when mips > 1, REPEAT wrap)
   and filter/wrap enum mapping pinned. Mips are generated on upload by default
   (deviation from raylib, which keeps `Image.mipmaps=1`; `Image.mipmaps` stays 1,
   `Texture2D.mipmaps` reflects generated levels).
7. **Image/NPatch API surface was too thin.** Pinned raylib 5.5 `Image`, `PixelFormat`,
   `Texture2D`/`Texture`, `NPatchInfo`, `NPatchLayout`, `TextureFilter`, `TextureWrap`;
   `LoadImage*` always yields R8G8B8A8 straight alpha, `mipmaps=1`; `LoadTextureFromImage`
   keeps raylib fields; `DrawTexturePro` negative source handling, `DrawTextureEx` origin,
   and NPatch border/small-dest behaviour follow raylib 5.5 (`rtextures.c`).
8. **Examples could not prove UV orientation or NPatch.** Pinned probe-driven layouts:
   the basic texture example maps four known texels to the four shutdown probes (red,
   green, blue, white) to prove channels/orientation; sprite example proves frame
   selection + rotation/tint; NPatch example proves border vs stretched centre. Added
   `textures: live=0` leak check and S02/S03 regression runs.
9. **Sprint close task was missing.** Added S04-T7 (hardware evidence + lessons/recipes/
   skill/design/plan updates + commit), required by `AGENTS.md`.
10. **S06 dependency.** Uploader takes a `V2dTexFormat` (RGBA8 now, A8 hook) so the A8
    glyph atlas in S06 reuses the same mip/swizzle/descriptor path.

## Notes

- Real hardware constraints to respect: CDRAM ~110 MiB, max texture 4096, texture
  alignment 16 B, CDRAM memblock granularity 256 KiB, 32 bpp Morton tile 4×4 pixels,
  minify 4× without mips ~8× slower (see `docs/hardware.md`).
- Do not copy swizzler code from vitaGL (GPL) or OpenSK-Vita (no licence); implement the
  Morton/tile layout from the public format description and verify with reference vectors
  and the S04-T0 probe.

## Evidence (2026-12-25)

Device model `0x10000`, firmware 3.70, clocks `arm=333 bus=222 gpu=0 xbar=111 MHz`, build
`v2d 0.1.0 (v2d-c6d5f35-20261225T164102Z)` (texture examples ran on the S04 build; log
`ux0:/data/VITD00001/log.txt`).

Host: `ctest --preset host` **16/16 passed** (new `test_image`, `test_texture`,
`test_sprites`; updated `test_batch`, `test_gxm_mock`). `scripts/check_no_gl.sh` OK;
`check_vpk.py` 0 errors / 0 warnings on `v2d_textures.vpk`, `v2d_spritesheet.vpk`,
`v2d_npatch.vpk` (assets packed under `assets/`).

Init log: `GXM: texture pools cdram=32768 KiB main=8192 KiB`; `shader rgba_f: compiled
268 bytes` (first run, then cache hit `rgba_f_269BAC1F.gxp`); `shaders: ready (5 blobs)`.

Hardware (600 frames each, `--log-wait=13`):

| Example | Upload log | Probes (`framebuffer check:` line) | Extra probes | Stats / result |
|---|---|---|---|---|
| `textures_basic` | `64x64 (swizzled, 7 mips, 21844 bytes)`; `40x24 (linear, 5 mips, 10944 bytes)`; `64x64 (swizzled, 7 mips, 21844 bytes)` | `pixel0=0xFF0000FF` (red, POT TL), `probe_100_100=0xFFFF00FF` (magenta, NPOT TL), `center=0xFFFF0000` (blue, POT BL), `probe_700_400=0xFF0080FF` (orange, NPOT BR) | `probe_240_420=0xFF323232` (mipdot minified: averaged mip ~50 grey, not level-0 white), `probe_760_150=0xFF2090DF` (NPOT minified mip blend near quadrant edge) | `draws=4200 vertices=16200 commands=4200 frames=600`; 59.76 fps; `textures: live=0 bytes=0 peak=54632 created=3 freed=3`; clean shutdown |
| `textures_sprite_animation` | `160x32 (linear, 6 mips, 43680 bytes)` | `pixel0=0xFF1E1414`, `probe_100_100=0xFF1E1414` (bg), `center=0xFF00FFFF` (yellow frame 3), `probe_700_400=0xFF0080FF` (white frame × orange tint) | bg | `draws=1200 vertices=9000 commands=1200 frames=600`; 59.87 fps; `textures: live=0 bytes=0 peak=43680 created=1 freed=1`; clean shutdown |
| `textures_npatch_drawing` | `96x96 (linear, 7 mips, 87488 bytes)` | `pixel0=0xFF1E1414` (bg), `probe_100_100=0xFF0000FF` (corner red), `center=0xFFFFFFFF` (stretched centre white), `probe_700_400=0xFF30E400` (bottom edge green) | `probe_240_420=0xFF30E400`, `probe_760_150=0xFFFFFFFF` (from the drawn panel) | `draws=1200 vertices=45000 commands=1200 frames=600`; 59.90 fps; `textures: live=0 bytes=0 peak=87488 created=1 freed=1`; clean shutdown |
| `hello_pipeline` (S02 regression) | — | `pixel0=0xFFA06020 probe_100_100=0xFFA06020 center=0xFF0000FF probe_700_400=0xFFA06020` | clear colour | `draws=1200 vertices=4200 commands=1200 frames=600`; 60.08 fps |
| `hello_scissor` (S03 regression) | — | `pixel0=0xFF0000FF probe_100_100=0xFF0000FF center=0xFFFF0000 probe_700_400=0xFF0000FF` | red | `draws=3000 vertices=11400 commands=3000 frames=600`; 60.01 fps |
| `shapes_camera_2d` (S03 regression) | — | `center=0xFF0000FF` (background/grid probes `0xFF2D2323`) | — | `draws=1200 vertices=196200 commands=1200 frames=600`; 60.08 fps |

All runs: no draw/shader errors, no core dumps, `shutdown: complete`, `textures: live=0`.

## Deviations from the plan / review

1. **Linear NPOT mip layout discovered on hardware (LL-024).** GXM pads linear rows to
   an 8-pixel stride, and when mipmaps are present the *level offsets* follow
   power-of-two-rounded layout dimensions (`next_pot(w) × next_pot(h)`) while each mip
   level's content still uses `align(level_width, 8)` row stride. The naive packed NPOT
   layout sampled transparent/garbage data and made the minified probe fall back to the
   background; after the fix the 40×24 chain is 10,944 B and mip sampling matches the
   expected blend. Swizzled POT levels are packed tightly as planned.
2. **Sampler mapping uses GXM's separate mip filter (LL-025).** GXM expresses filtering
   as min filter (`POINT`/`LINEAR`) + mag filter + `sceGxmTextureSetMipFilter`
   (`ENABLED` = trilinear, `DISABLED` = nearest mip); `sceGxmTextureSetMinFilter`
   `MIPMAP_*` enum values were not used. Default: LINEAR/LINEAR, mip filter ENABLED when
   mips > 1, REPEAT wrap. `TEXTURE_FILTER_POINT` → POINT + mip disabled;
   `BILINEAR` → LINEAR + mip disabled; `TRILINEAR`/anisotropic → LINEAR + mip enabled
   (anisotropic logs once). `SetTextureFilter`/`SetTextureWrap` flush the open run, edit
   the descriptor and bump the texture epoch so the state cache re-binds.
3. **Extra framebuffer probes added for mip verification.** Shutdown now also logs
   `framebuffer extra: probe_240_420=… probe_760_150=…` (the original 4-probe line is
   unchanged). `textures_basic` uses a new committed `mipdot64.png` (black with a 2×2
   white block at (33,33)) drawn 4× minified at a fractional dest so level-0 sampling is
   white (255) while averaged mips are ~50 grey — measured `0xFF323232`.
4. **S04-T0 spike was folded into the real texture pipeline + examples** instead of a
   throwaway example: `textures_basic` exercises POT swizzled, NPOT linear, channel
   order, V orientation and mips in one hardware run; its probes are the recorded spike
   evidence.
5. **Texture example assets are generated** by `examples/texture_assets/make_assets.py`
   (own art, no raylib logo): `quadrants64.png`, `mipdot64.png`, `npot40x24.png`,
   `sheet160x32.png`, `panel96x96.png`. `v2d_add_vpk` gained `APP_FILES` pairs to pack
   them under `assets/`.
6. **Test fixtures** for `test_image` are generated by `tests/fixtures/make_fixtures.py`
   (PNG/TGA/PSD RGBA or opaque, BMP/GIF opaque, JPG dims-only because of lossy/tiny
   decoding; corrupt/empty files). stb_image's PSD loader un-mattes partially transparent
   PSD pixels, so the PSD fixture is opaque.
7. **Texture stats:** `textures: live=%u bytes=%u peak=%u created=%u freed=%u` is logged
   at shutdown from the registry; the public `v2d_stats()` API stays in S10 as planned.
8. **Texture assets on device:** the fast deploy loop uploads only `eboot.bin`, so
   examples with `assets/` need `./scripts/deploy.sh install` once to stage the VPK files;
   later builds can use the fast loop.
9. `DrawTextureNPatch` implements raylib 5.5 border/dest logic (`layout` 3×3/1×3/3×1,
   scaled borders when the dest is smaller, rotation/origin via the dest transform);
   `DrawTexturePro` implements negative source width/height flipping; `DrawTextureEx`
   anchors at (0,0). `GetTextureWidth/Height` are convenience accessors (not in raylib
   5.5's header).

## Lessons and recipes

- `LL-023` (swizzled POT Morton layout, 4×4 tile order, NPOT rejection & validation),
  `LL-024` (linear 8-pixel row stride + POT-rounded mip level offsets),
  `LL-025` (GXM sampler model: min/mag + mip filter, descriptor copy at bind, epoch),
  `LL-026` (textured program + texture-keyed batching), `LL-027` (GPU pool, generation
  handles, deferred unload, `textures: live=0`), `LL-028` (mip-probe design, extra
  probes, install mode for VPK assets) in `docs/lessons-learned.md`.
- Recipe added: `docs/recipes/gxm-texture-upload-and-sprites.md`; updated
  `docs/recipes/README.md`, `gxm-2d-quad-pipeline.md`, `vitacompanion-deploy-log.md`.
- `docs/skill/psvitadeveloper/SKILL.md` updated to Sprints 00–04.
