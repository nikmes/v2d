# Recipe: GXM A8 glyph atlases and the mask shader

**When** you need single-channel coverage textures (text, masks, stencils) sampled on
SceGxm without converting to RGBA8.

**Prerequisites** — GXM context; `v2d_gfx_texture`, `v2d_gfx_program`, `v2d_texload`.

**Steps**

1. Choose the format from the `gxm.h` aliases (suffix order A,B,G,R):
   `A8 = U8_R000` (byte in `.a`, rgb 0), `R8 = U8_000R` (byte in `.r`),
   `U8_R111` (rgb 1, byte in `.a`). v2d uses `U8_R111` (LL-035).
2. Lay pages out linearly as POT (1024×1024 for glyph atlases, row-major, 1 mip):
   `v2d_tex_build_a8(pixels, w, h, dst, dst_size)` pads rows to an 8-pixel stride.
   Allocate from the CDRAM pool (`v2d__gpu_pool_alloc`), sync, then
   `v2d__gfx_texture_create(mem, w, h, 1, 0, V2D_TEX_A8, pool, size)`; set the
   descriptor to POINT/CLAMP for text (`v2d__gfx_texture_set_filter/wrap`).
3. Fragment shader `mask_f.cg`:
   `half4 t = tex2D(uTex, vUV); return half4(vColor.rgb * t.a, vColor.a * t.a);`
   (vertex tints are premultiplied; coverage multiplies colour and alpha). Sampler on
   TEXUNIT0, resource index 0 validated at program init.
4. Treat `V2D_PROG_MASK` as texture-keyed in the batcher and submit path, like RGBA
   (texture handle in the RUN cmd, state cache binds it per epoch).
5. Free pages through the texture release + fence-deferred pool free (`ll` lifecycle:
   `v2d__gfx_texture_release` + `v2d__gpu_pool_free_deferred`).

**Verify** — `text_spike` on hardware: coverage 255/128/64 under red alpha-128 and
white tints gives `0xFF000080 / 0xFF000020 / 0xFF404040 / 0xFF808080`,
`textures: live=0`; mock test checks `U8_R111`/`U8_R000` formats and the mask FP.

**Pitfalls** — `U8_000R` is R8 (red), not A8; `U8_R000`/`U8_R111` both put the byte in
alpha; keep the sampler on unit 0; atlas pages are POINT/CLAMP (not the default
LINEAR/REPEAT); sprite/texture stats count owned atlas pages (1 MiB each) — unload
fonts before expecting `textures: live=0`.
