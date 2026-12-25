#include "raylib.h"
#include "v2d.h"
#include "v2d_vita_internal.h"
#include "v2d_gfx_texture.h"
#include "v2d_texload.h"

#include <string.h>

Texture2D LoadTextureFromImage(Image image)
{
    Texture2D out;
    memset(&out, 0, sizeof(out));

    if (!image.data || image.width <= 0 || image.height <= 0) {
        TraceLog(LOG_WARNING, "TEXTURES: LoadTextureFromImage: invalid image");
        return out;
    }
    if (image.format != PIXELFORMAT_UNCOMPRESSED_R8G8B8A8) {
        TraceLog(LOG_WARNING, "TEXTURES: LoadTextureFromImage: unsupported format %d",
                 image.format);
        return out;
    }
    if (!v2d__gxm_is_initialized()) {
        TraceLog(LOG_WARNING, "TEXTURES: LoadTextureFromImage called before InitWindow");
        return out;
    }

    int w = image.width;
    int h = image.height;
    int swizzled = v2d_tex_is_pot(w) && v2d_tex_is_pot(h);
    int mips = v2d_tex_max_mips(w, h);
    if (mips < 1) mips = 1;

    uint32_t size = v2d_tex_chain_size(w, h, mips, V2D_TEX_RGBA8, swizzled);
    if (size == 0u) {
        TraceLog(LOG_WARNING, "TEXTURES: invalid texture size %dx%d", w, h);
        return out;
    }

    int pool = 0;
    uint8_t *mem = (uint8_t *)v2d__gpu_pool_alloc(size, 16u, &pool);
    if (!mem) {
        TraceLog(LOG_WARNING, "TEXTURES: out of GPU pool memory for %dx%d (%u bytes)",
                 w, h, (unsigned int)size);
        return out;
    }

    if (v2d_tex_build_rgba8((const uint8_t *)image.data, w, h, mips, swizzled, mem, size) != 0) {
        v2d__gpu_pool_free(pool, mem);
        TraceLog(LOG_WARNING, "TEXTURES: upload build failed for %dx%d", w, h);
        return out;
    }
    v2d__gpu_pool_sync(pool, mem, size);

    uint32_t handle = v2d__gfx_texture_create(mem, w, h, mips, swizzled, V2D_TEX_RGBA8,
                                              pool, size);
    if (handle == 0u) {
        v2d__gpu_pool_free(pool, mem);
        TraceLog(LOG_WARNING, "TEXTURES: descriptor creation failed for %dx%d", w, h);
        return out;
    }

    out.id = handle;
    out.width = w;
    out.height = h;
    out.mipmaps = mips;
    out.format = image.format;
    TraceLog(LOG_INFO, "TEXTURES: uploaded %dx%d (%s, %d mips, %u bytes)",
             w, h, swizzled ? "swizzled" : "linear", mips, (unsigned int)size);
    return out;
}

Texture2D LoadTexture(const char *fileName)
{
    Texture2D out;
    memset(&out, 0, sizeof(out));
    Image image = LoadImage(fileName);
    if (!IsImageValid(image)) return out;
    out = LoadTextureFromImage(image);
    UnloadImage(image);
    return out;
}

void UnloadTexture(Texture2D texture)
{
    if (texture.id == 0u) return;
    void *data = NULL;
    int pool = 0;
    uint32_t slot = 0;
    int r = v2d__gfx_texture_release(texture.id, &data, &pool, &slot);
    if (r == -2) {
        TraceLog(LOG_WARNING, "TEXTURES: UnloadTexture: texture is owned by a render texture");
        return;
    }
    if (r < 0) {
        TraceLog(LOG_WARNING, "TEXTURES: UnloadTexture: invalid handle 0x%08X",
                 (unsigned int)texture.id);
        return;
    }
    v2d__gpu_pool_free_deferred(pool, data, slot);
}

uint32_t v2d__vita_texture_create_a8(const uint8_t *pixels, int w, int h, int point_filter,
                                     int format_variant)
{
    if (!pixels || w <= 0 || h <= 0) return 0u;
    if (!v2d__gxm_is_initialized()) {
        TraceLog(LOG_WARNING, "TEXTURES: A8 texture create called before InitWindow");
        return 0u;
    }
    uint32_t size = v2d_tex_chain_size(w, h, 1, V2D_TEX_A8, 0);
    if (size == 0u) return 0u;
    int pool = 0;
    uint8_t *mem = (uint8_t *)v2d__gpu_pool_alloc(size, 16u, &pool);
    if (!mem) {
        TraceLog(LOG_WARNING, "TEXTURES: out of GPU pool memory for A8 %dx%d (%u bytes)", w, h,
                 (unsigned int)size);
        return 0u;
    }
    if (v2d_tex_build_a8(pixels, w, h, mem, size) != 0) {
        v2d__gpu_pool_free(pool, mem);
        return 0u;
    }
    v2d__gpu_pool_sync(pool, mem, size);
    uint32_t handle = v2d__gfx_texture_create(mem, w, h, 1, 0, format_variant, pool, size);
    if (handle == 0u) {
        v2d__gpu_pool_free(pool, mem);
        return 0u;
    }
    if (point_filter) v2d__gfx_texture_set_filter(handle, TEXTURE_FILTER_POINT);
    v2d__gfx_texture_set_wrap(handle, TEXTURE_WRAP_CLAMP);
    return handle;
}

void v2d__vita_texture_unload(uint32_t handle)
{
    if (handle == 0u) return;
    void *data = NULL;
    int pool = 0;
    uint32_t slot = 0;
    int r = v2d__gfx_texture_release(handle, &data, &pool, &slot);
    if (r == -2) {
        TraceLog(LOG_WARNING, "TEXTURES: unload: texture is owned by a render texture");
        return;
    }
    if (r < 0) {
        TraceLog(LOG_WARNING, "TEXTURES: unload: invalid handle 0x%08X", (unsigned int)handle);
        return;
    }
    v2d__gpu_pool_free_deferred(pool, data, slot);
}

bool IsTextureValid(Texture2D texture)
{
    return v2d__gfx_texture_is_valid(texture.id) != 0;
}

void SetTextureFilter(Texture2D texture, int filter)
{
    if (!v2d__gfx_texture_is_valid(texture.id)) {
        TraceLog(LOG_WARNING, "TEXTURES: SetTextureFilter: invalid handle 0x%08X",
                 (unsigned int)texture.id);
        return;
    }
    v2d_flush();
    if (v2d__gfx_texture_set_filter(texture.id, filter) < 0) {
        TraceLog(LOG_WARNING, "TEXTURES: SetTextureFilter failed for handle 0x%08X",
                 (unsigned int)texture.id);
    }
}

void SetTextureWrap(Texture2D texture, int wrap)
{
    if (!v2d__gfx_texture_is_valid(texture.id)) {
        TraceLog(LOG_WARNING, "TEXTURES: SetTextureWrap: invalid handle 0x%08X",
                 (unsigned int)texture.id);
        return;
    }
    v2d_flush();
    if (v2d__gfx_texture_set_wrap(texture.id, wrap) < 0) {
        TraceLog(LOG_WARNING, "TEXTURES: SetTextureWrap failed for handle 0x%08X",
                 (unsigned int)texture.id);
    }
}
