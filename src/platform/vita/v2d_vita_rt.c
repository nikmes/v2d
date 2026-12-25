#include "raylib.h"
#include "v2d.h"
#include "v2d_vita_internal.h"
#include "v2d_gfx_rt.h"

#include <string.h>

RenderTexture2D LoadRenderTextureEx(int width, int height, int format)
{
    RenderTexture2D out;
    memset(&out, 0, sizeof(out));
    if (format != PIXELFORMAT_UNCOMPRESSED_R8G8B8A8) {
        TraceLog(LOG_WARNING, "RT: LoadRenderTextureEx: unsupported format %d (RGBA8 only)",
                 format);
        return out;
    }
    return LoadRenderTexture(width, height);
}

RenderTexture2D LoadRenderTexture(int width, int height)
{
    RenderTexture2D out;
    memset(&out, 0, sizeof(out));

    if (!v2d__gxm_is_initialized()) {
        TraceLog(LOG_WARNING, "RT: LoadRenderTexture called before InitWindow");
        return out;
    }
    if (width < 1 || height < 1 || width > 4096 || height > 4096) {
        TraceLog(LOG_WARNING, "RT: LoadRenderTexture invalid size %dx%d", width, height);
        return out;
    }

    uint32_t color_stride = 0, color_bytes = 0, depth_stride = 0, depth_bytes = 0;
    v2d__gfx_rt_strides(width, height, &color_stride, &color_bytes,
                        &depth_stride, &depth_bytes);

    int color_pool = 0;
    int depth_pool = 0;
    void *color_mem = v2d__gpu_pool_alloc(color_bytes, 16u, &color_pool);
    if (!color_mem) {
        TraceLog(LOG_WARNING, "RT: color allocation failed (%u bytes)", (unsigned int)color_bytes);
        return out;
    }
    void *depth_mem = v2d__gpu_pool_alloc(depth_bytes, 16u, &depth_pool);
    if (!depth_mem) {
        TraceLog(LOG_WARNING, "RT: depth allocation failed (%u bytes)", (unsigned int)depth_bytes);
        v2d__gpu_pool_free(color_pool, color_mem);
        return out;
    }

    uint32_t handle = v2d__gfx_rt_create(width, height, (int)V2D_RT_SCENES_PER_FRAME,
                                         color_mem, color_pool, color_bytes,
                                         depth_mem, depth_pool, depth_bytes);
    if (handle == 0u) {
        TraceLog(LOG_WARNING, "RT: render target creation failed %dx%d", width, height);
        v2d__gpu_pool_free(color_pool, color_mem);
        v2d__gpu_pool_free(depth_pool, depth_mem);
        return out;
    }

    const V2dGfxRenderTarget *rt = v2d__gfx_rt_lookup(handle);
    out.id = handle;
    out.texture.id = rt ? rt->texture_handle : 0u;
    out.texture.width = width;
    out.texture.height = height;
    out.texture.mipmaps = 1;
    out.texture.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
    out.depth.id = 0u;
    out.depth.width = width;
    out.depth.height = height;
    out.depth.mipmaps = 1;
    out.depth.format = 0;
    TraceLog(LOG_INFO, "RT: created %dx%d (handle 0x%08X, texture 0x%08X, color %u + depth %u bytes)",
             width, height, (unsigned int)handle, (unsigned int)out.texture.id,
             (unsigned int)color_bytes, (unsigned int)depth_bytes);
    return out;
}

void UnloadRenderTexture(RenderTexture2D target)
{
    if (target.id == 0u) return;
    uint32_t slot = 0;
    if (v2d__gfx_rt_release(target.id, &slot) < 0) {
        TraceLog(LOG_WARNING, "RT: UnloadRenderTexture: invalid handle 0x%08X",
                 (unsigned int)target.id);
        return;
    }
    v2d__gxm_rt_destroy_deferred(slot);
    TraceLog(LOG_INFO, "RT: unloaded handle 0x%08X", (unsigned int)target.id);
}

bool IsRenderTextureValid(RenderTexture2D target)
{
    return v2d__gfx_rt_is_valid(target.id) != 0;
}

void BeginTextureMode(RenderTexture2D target)
{
    if (!v2d__gxm_is_initialized()) return;
    if (!v2d__gxm_in_frame()) {
        TraceLog(LOG_WARNING, "RT: BeginTextureMode outside BeginDrawing/EndDrawing ignored");
        return;
    }
    if (v2d__gxm_in_texture_mode()) {
        TraceLog(LOG_WARNING, "RT: nested BeginTextureMode ignored");
        return;
    }
    if (!v2d__gfx_rt_is_valid(target.id)) {
        TraceLog(LOG_WARNING, "RT: BeginTextureMode: invalid handle 0x%08X",
                 (unsigned int)target.id);
        return;
    }
    int e = v2d__gxm_begin_texture_mode(target.id);
    if (e < 0) {
        TraceLog(LOG_WARNING, "RT: BeginTextureMode failed (%d)", e);
    }
}

void EndTextureMode(void)
{
    if (!v2d__gxm_is_initialized()) return;
    int e = v2d__gxm_end_texture_mode();
    if (e < 0) {
        TraceLog(LOG_WARNING, "RT: EndTextureMode without BeginTextureMode ignored");
    }
}
