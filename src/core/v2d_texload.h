#ifndef V2D_TEXLOAD_H
#define V2D_TEXLOAD_H

#include <stdint.h>

typedef enum V2dTexFormat {
    V2D_TEX_RGBA8 = 0,
    V2D_TEX_A8 = 1
} V2dTexFormat;

int v2d_tex_is_pot(int v);
int v2d_tex_max_mips(int w, int h);
uint32_t v2d_tex_level_size(int w, int h, int level, int mips, V2dTexFormat fmt, int swizzled);
uint32_t v2d_tex_level_offset(int w, int h, int level, int mips, V2dTexFormat fmt, int swizzled);
uint32_t v2d_tex_chain_size(int w, int h, int mips, V2dTexFormat fmt, int swizzled);
uint32_t v2d_tex_swizzle_index(int x, int y, int w, int h);

/* Build a complete upload buffer from straight-alpha RGBA8 pixels: premultiply, generate
 * the mip chain (mips levels) and lay every level out for GXM: POT dimensions use the
 * swizzled Morton layout, other dimensions use linear rows padded to 8 pixels. With
 * mipmaps, linear level offsets follow power-of-two-rounded layout dimensions (GXM
 * quirk); swizzled levels are packed tightly. Returns 0 on success. */
int v2d_tex_build_rgba8(const uint8_t *rgba, int w, int h, int mips, int swizzled,
                        uint8_t *dst, uint32_t dst_size);

/* Build a linear A8 upload buffer (1 mip, no swizzle): rows padded to an 8-pixel stride.
 * Used for glyph atlas pages. Returns 0 on success. */
int v2d_tex_build_a8(const uint8_t *a8, int w, int h, uint8_t *dst, uint32_t dst_size);

#endif /* V2D_TEXLOAD_H */
