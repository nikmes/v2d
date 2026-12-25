#ifndef V2D_GFX_RT_H
#define V2D_GFX_RT_H

#include <stdint.h>

#include <psp2/gxm.h>

#define V2D_GFX_RT_CAPACITY 16u

typedef struct V2dGfxRenderTarget {
    SceGxmRenderTarget *rt;
    SceGxmColorSurface color;
    SceGxmDepthStencilSurface depth;
    void *color_mem;
    void *depth_mem;
    int color_pool;
    int depth_pool;
    uint32_t color_bytes;
    uint32_t depth_bytes;
    int width;
    int height;
    uint32_t texture_handle;
    uint32_t texture_slot;
    uint32_t generation;
    uint32_t slot;
    int alive;
    int used;
} V2dGfxRenderTarget;

typedef void (*V2dGfxRtFreeFn)(void *ctx, void *mem, int pool);

void v2d__gfx_rt_init(V2dGfxRtFreeFn free_mem, void *free_ctx);
void v2d__gfx_rt_shutdown(void);
void v2d__gfx_rt_strides(int width, int height, uint32_t *color_stride_px,
                         uint32_t *color_bytes, uint32_t *depth_stride_px,
                         uint32_t *depth_bytes);
uint32_t v2d__gfx_rt_create(int width, int height, int scenes_per_frame,
                            void *color_mem, int color_pool, uint32_t color_bytes,
                            void *depth_mem, int depth_pool, uint32_t depth_bytes);
const V2dGfxRenderTarget *v2d__gfx_rt_lookup(uint32_t handle);
int v2d__gfx_rt_is_valid(uint32_t handle);
int v2d__gfx_rt_release(uint32_t handle, uint32_t *slot_out);
void v2d__gfx_rt_destroy_slot(uint32_t slot);
uint32_t v2d__gfx_rt_live_count(void);

#endif /* V2D_GFX_RT_H */
