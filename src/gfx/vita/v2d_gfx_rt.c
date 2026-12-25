#include "v2d_gfx_rt.h"
#include "v2d_gfx.h"
#include "v2d_gfx_texture.h"

#include <string.h>

static V2dGfxRenderTarget s_rt[V2D_GFX_RT_CAPACITY];
static V2dGfxRtFreeFn s_free_mem;
static void *s_free_ctx;

static int align_int(int v, int a)
{
    return (v + a - 1) / a * a;
}

static V2dGfxRenderTarget *find_alive(uint32_t handle)
{
    if (handle == 0u) return NULL;
    uint32_t slot = (handle & 0xFFFFu) - 1u;
    uint32_t gen = handle >> 16;
    if (slot >= V2D_GFX_RT_CAPACITY || gen == 0u) return NULL;
    V2dGfxRenderTarget *e = &s_rt[slot];
    if (!e->used || !e->alive || e->generation != gen) return NULL;
    return e;
}

void v2d__gfx_rt_strides(int width, int height, uint32_t *color_stride_px,
                         uint32_t *color_bytes, uint32_t *depth_stride_px,
                         uint32_t *depth_bytes)
{
    int cs = align_int(width, 8);
    int ds = align_int(width, 32);
    int dh = align_int(height, 32);
    if (color_stride_px) *color_stride_px = (uint32_t)cs;
    if (color_bytes) *color_bytes = (uint32_t)cs * (uint32_t)height * 4u;
    if (depth_stride_px) *depth_stride_px = (uint32_t)ds;
    if (depth_bytes) *depth_bytes = 4u * (uint32_t)ds * (uint32_t)dh;
}

void v2d__gfx_rt_init(V2dGfxRtFreeFn free_mem, void *free_ctx)
{
    memset(s_rt, 0, sizeof(s_rt));
    s_free_mem = free_mem;
    s_free_ctx = free_ctx;
}

uint32_t v2d__gfx_rt_live_count(void)
{
    uint32_t n = 0;
    for (uint32_t i = 0; i < V2D_GFX_RT_CAPACITY; i++) {
        if (s_rt[i].used && s_rt[i].alive) n++;
    }
    return n;
}

uint32_t v2d__gfx_rt_create(int width, int height, int scenes_per_frame,
                            void *color_mem, int color_pool, uint32_t color_bytes,
                            void *depth_mem, int depth_pool, uint32_t depth_bytes)
{
    if (width < 1 || height < 1 || width > 4096 || height > 4096 ||
        scenes_per_frame < 1 || scenes_per_frame > 8 || !color_mem || !depth_mem) {
        v2d__gfx_log("gfx rt: invalid create %dx%d scenes=%d", width, height, scenes_per_frame);
        return 0u;
    }

    uint32_t slot = V2D_GFX_RT_CAPACITY;
    for (uint32_t i = 0; i < V2D_GFX_RT_CAPACITY; i++) {
        if (!s_rt[i].used) {
            slot = i;
            break;
        }
    }
    if (slot == V2D_GFX_RT_CAPACITY) {
        v2d__gfx_log("gfx rt: registry full (%u entries)", (unsigned int)V2D_GFX_RT_CAPACITY);
        return 0u;
    }

    V2dGfxRenderTarget *e = &s_rt[slot];
    uint32_t generation = e->generation + 1u;
    if (generation == 0u || generation > 0xFFFFu) generation = 1u;
    memset(e, 0, sizeof(*e));
    e->generation = generation;

    uint32_t color_stride_px = 0, need_color = 0, depth_stride_px = 0, need_depth = 0;
    v2d__gfx_rt_strides(width, height, &color_stride_px, &need_color,
                        &depth_stride_px, &need_depth);
    if (color_bytes < need_color || depth_bytes < need_depth) {
        v2d__gfx_log("gfx rt: buffers too small (%u/%u, %u/%u)",
                     (unsigned int)color_bytes, (unsigned int)need_color,
                     (unsigned int)depth_bytes, (unsigned int)need_depth);
        return 0u;
    }

    SceGxmRenderTargetParams rp;
    memset(&rp, 0, sizeof(rp));
    rp.flags = 0;
    rp.width = (uint16_t)width;
    rp.height = (uint16_t)height;
    rp.scenesPerFrame = (uint16_t)scenes_per_frame;
    rp.multisampleMode = SCE_GXM_MULTISAMPLE_NONE;
    rp.multisampleLocations = 0;
    rp.driverMemBlock = -1;
    int ret = sceGxmCreateRenderTarget(&rp, &e->rt);
    if (ret < 0) {
        v2d__gfx_log("gfx rt: sceGxmCreateRenderTarget failed 0x%08X", (unsigned int)ret);
        memset(e, 0, sizeof(*e));
        e->generation = generation;
        return 0u;
    }

    ret = sceGxmColorSurfaceInit(&e->color, SCE_GXM_COLOR_FORMAT_A8B8G8R8,
                                 SCE_GXM_COLOR_SURFACE_LINEAR,
                                 SCE_GXM_COLOR_SURFACE_SCALE_NONE,
                                 SCE_GXM_OUTPUT_REGISTER_SIZE_32BIT,
                                 (unsigned int)width, (unsigned int)height,
                                 color_stride_px, color_mem);
    if (ret < 0) {
        v2d__gfx_log("gfx rt: color surface init failed 0x%08X", (unsigned int)ret);
        sceGxmDestroyRenderTarget(e->rt);
        memset(e, 0, sizeof(*e));
        e->generation = generation;
        return 0u;
    }

    ret = sceGxmDepthStencilSurfaceInit(&e->depth, SCE_GXM_DEPTH_STENCIL_FORMAT_S8D24,
                                        SCE_GXM_DEPTH_STENCIL_SURFACE_TILED,
                                        depth_stride_px, depth_mem, NULL);
    if (ret < 0) {
        v2d__gfx_log("gfx rt: depth surface init failed 0x%08X", (unsigned int)ret);
        sceGxmDestroyRenderTarget(e->rt);
        memset(e, 0, sizeof(*e));
        e->generation = generation;
        return 0u;
    }
    sceGxmDepthStencilSurfaceSetBackgroundDepth(&e->depth, 1.0f);
    sceGxmDepthStencilSurfaceSetBackgroundStencil(&e->depth, 0);

    uint32_t tex_handle = v2d__gfx_texture_create_external(color_mem, width, height, 0);
    if (tex_handle == 0u) {
        v2d__gfx_log("gfx rt: backing texture descriptor failed");
        sceGxmDestroyRenderTarget(e->rt);
        memset(e, 0, sizeof(*e));
        e->generation = generation;
        return 0u;
    }

    e->color_mem = color_mem;
    e->color_pool = color_pool;
    e->color_bytes = color_bytes;
    e->depth_mem = depth_mem;
    e->depth_pool = depth_pool;
    e->depth_bytes = depth_bytes;
    e->width = width;
    e->height = height;
    e->texture_handle = tex_handle;
    e->texture_slot = (tex_handle & 0xFFFFu) - 1u;
    e->slot = slot;
    e->alive = 1;
    e->used = 1;
    return (generation << 16) | (slot + 1u);
}

const V2dGfxRenderTarget *v2d__gfx_rt_lookup(uint32_t handle)
{
    return find_alive(handle);
}

int v2d__gfx_rt_is_valid(uint32_t handle)
{
    return find_alive(handle) != NULL;
}

int v2d__gfx_rt_release(uint32_t handle, uint32_t *slot_out)
{
    V2dGfxRenderTarget *e = find_alive(handle);
    if (!e) return -1;
    e->alive = 0;
    if (e->texture_handle) {
        v2d__gfx_texture_release_external(e->texture_handle, NULL);
    }
    if (slot_out) *slot_out = e->slot;
    return 0;
}

void v2d__gfx_rt_destroy_slot(uint32_t slot)
{
    if (slot >= V2D_GFX_RT_CAPACITY) return;
    V2dGfxRenderTarget *e = &s_rt[slot];
    if (!e->used) return;
    uint32_t generation = e->generation;
    if (e->rt) {
        sceGxmDestroyRenderTarget(e->rt);
        e->rt = NULL;
    }
    if (e->texture_handle) {
        v2d__gfx_texture_release_external(e->texture_handle, NULL);
        v2d__gfx_texture_retire(e->texture_slot);
    }
    if (e->color_mem && s_free_mem) {
        s_free_mem(s_free_ctx, e->color_mem, e->color_pool);
    }
    if (e->depth_mem && s_free_mem) {
        s_free_mem(s_free_ctx, e->depth_mem, e->depth_pool);
    }
    memset(e, 0, sizeof(*e));
    e->generation = generation;
}

void v2d__gfx_rt_shutdown(void)
{
    for (uint32_t i = 0; i < V2D_GFX_RT_CAPACITY; i++) {
        if (s_rt[i].used) v2d__gfx_rt_destroy_slot(i);
    }
}
