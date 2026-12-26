#ifndef V2D_GFX_TEXTURE_H
#define V2D_GFX_TEXTURE_H

#include <stdint.h>

#include <psp2/gxm.h>

#define V2D_GFX_TEXTURE_CAPACITY 512u

typedef struct V2dGfxTexture {
    SceGxmTexture tex;
    int width;
    int height;
    int mips;
    int format;
    int pool;
    int swizzled;
    uint32_t bytes;
    uint32_t epoch;
    uint32_t generation;
    uint32_t slot;
    void *data;
    int alive;
    int used;
    int external;
    int cube;
} V2dGfxTexture;

typedef struct V2dGfxTextureStats {
    uint32_t live;
    uint32_t bytes;
    uint32_t peak_bytes;
    uint32_t created;
    uint32_t freed;
} V2dGfxTextureStats;

typedef void (*V2dGfxTextureFreeFn)(void *ctx, void *data, int pool, uint32_t slot);

void v2d__gfx_textures_init(void);
void v2d__gfx_textures_shutdown(V2dGfxTextureFreeFn free_fn, void *ctx);
uint32_t v2d__gfx_texture_create(void *data, int width, int height, int mips, int swizzled,
                                 int format, int pool, uint32_t bytes);
uint32_t v2d__gfx_texture_create_cube(void *data, int width, int height, int mips, int format,
                                      int pool, uint32_t bytes);
uint32_t v2d__gfx_texture_create_external(void *data, int width, int height, int format);
int v2d__gfx_texture_release_external(uint32_t handle, uint32_t *slot_out);
const V2dGfxTexture *v2d__gfx_texture_lookup(uint32_t handle);
int v2d__gfx_texture_is_valid(uint32_t handle);
int v2d__gfx_texture_is_cube(uint32_t handle);
int v2d__gfx_texture_set_filter(uint32_t handle, int filter);
int v2d__gfx_texture_set_wrap(uint32_t handle, int wrap);
int v2d__gfx_texture_release(uint32_t handle, void **data, int *pool, uint32_t *slot);
void v2d__gfx_texture_retire(uint32_t slot);
void v2d__gfx_texture_stats(V2dGfxTextureStats *out);

#endif /* V2D_GFX_TEXTURE_H */
