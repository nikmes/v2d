#include "raylib.h"
#include "v2d.h"
#include "v2d_vita_internal.h"
#include "v2d_gfx_texture.h"
#include "v2d_texload.h"
#include "v2d_cubemap.h"
#include "v2d_error.h"

#include <stdlib.h>

#include <string.h>

Texture2D LoadTextureFromImage(Image image)
{
    Texture2D out;
    memset(&out, 0, sizeof(out));

    if (!image.data || image.width <= 0 || image.height <= 0) {
        TraceLog(LOG_WARNING, "TEXTURES: LoadTextureFromImage: invalid image");
        v2d__set_last_error("LoadTextureFromImage: invalid image");
        return out;
    }
    if (image.format != PIXELFORMAT_UNCOMPRESSED_R8G8B8A8) {
        TraceLog(LOG_WARNING, "TEXTURES: LoadTextureFromImage: unsupported format %d",
                 image.format);
        v2d__set_last_error("LoadTextureFromImage: unsupported format");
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

TextureCubemap LoadTextureCubemap(Image image, int layout)
{
    TextureCubemap out;
    memset(&out, 0, sizeof(out));
    if (!image.data || image.width <= 0 || image.height <= 0) {
        TraceLog(LOG_WARNING, "TEXTURES: LoadTextureCubemap: invalid image");
        return out;
    }
    if (!v2d__gxm_is_initialized()) {
        TraceLog(LOG_WARNING, "TEXTURES: LoadTextureCubemap called before InitWindow");
        return out;
    }
    int resolved = 0, size = 0;
    if (v2d__cubemap_resolve_layout(image.width, image.height, layout, &resolved, &size) != 0) {
        TraceLog(LOG_WARNING, "TEXTURES: LoadTextureCubemap: failed to detect layout for %dx%d",
                 image.width, image.height);
        return out;
    }
    if (!v2d_tex_is_pot(size)) {
        TraceLog(LOG_WARNING, "TEXTURES: LoadTextureCubemap: GXM cube requires a power-of-two face (%d)",
                 size);
        return out;
    }
    Image faces = v2d__cubemap_build_faces(image, resolved, NULL);
    if (!faces.data || faces.width != size || faces.height != size * 6) {
        if (faces.data) UnloadImage(faces);
        TraceLog(LOG_WARNING, "TEXTURES: LoadTextureCubemap: face extraction failed");
        return out;
    }
    uint32_t face_bytes = v2d_tex_chain_size(size, size, 1, V2D_TEX_RGBA8, 1);
    if (face_bytes == 0u) {
        UnloadImage(faces);
        return out;
    }
    uint32_t face_stride = face_bytes;
    /* GXM cube faces must start at 2 KiB boundaries for non-tiny faces (OpenSK reference). */
    if (size >= 16 && (face_stride & 2047u) != 0u) face_stride = (face_stride + 2047u) & ~2047u;
    uint32_t total = face_stride * 6u;
    int pool = 0;
    uint8_t *mem = (uint8_t *)v2d__gpu_pool_alloc(total, 128u, &pool);
    if (!mem) {
        TraceLog(LOG_WARNING, "TEXTURES: out of GPU pool memory for cube %d (%u bytes)",
                 size, (unsigned int)total);
        UnloadImage(faces);
        return out;
    }
    memset(mem, 0, total);
    for (int f = 0; f < 6; f++) {
        const uint8_t *src = (const uint8_t *)faces.data +
                             (size_t)f * (size_t)size * (size_t)size * 4u;
        if (v2d_tex_build_rgba8(src, size, size, 1, 1, mem + (size_t)f * face_stride,
                                face_bytes) != 0) {
            v2d__gpu_pool_free(pool, mem);
            UnloadImage(faces);
            return out;
        }
    }
    uint32_t handle = v2d__gfx_texture_create_cube(mem, size, size, 1, V2D_TEX_RGBA8, pool, total);
    UnloadImage(faces);
    if (handle == 0u) {
        v2d__gpu_pool_free(pool, mem);
        TraceLog(LOG_WARNING, "TEXTURES: LoadTextureCubemap: descriptor creation failed for %d", size);
        return out;
    }
    v2d__gpu_pool_sync(pool, mem, total);
    out.id = handle;
    out.width = size;
    out.height = size;
    out.mipmaps = 1;
    out.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
    TraceLog(LOG_INFO, "TEXTURES: uploaded cube %d (%u bytes, swizzled, 1 mip)", size,
             (unsigned int)total);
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

/* ---- S10 texture update / readback ---- */

void UpdateTexture(Texture2D texture, const void *pixels)
{
    if (!pixels) return;
    const V2dGfxTexture *t = v2d__gfx_texture_lookup(texture.id);
    if (!t || t->format != V2D_TEX_RGBA8 || t->external) {
        TraceLog(LOG_WARNING, "TEXTURES: UpdateTexture: invalid or unsupported texture 0x%08X",
                 (unsigned int)texture.id);
        return;
    }
    int w = t->width, h = t->height, mips = t->mips, swizzled = t->swizzled;
    uint32_t size = v2d_tex_chain_size(w, h, mips, V2D_TEX_RGBA8, swizzled);
    if (size == 0u || size != t->bytes) return;
    uint8_t *tmp = (uint8_t *)malloc(size);
    if (!tmp) return;
    if (v2d_tex_build_rgba8((const uint8_t *)pixels, w, h, mips, swizzled, tmp, size) != 0) {
        free(tmp);
        return;
    }
    v2d_flush();
    memcpy((void *)t->data, tmp, size);
    free(tmp);
    if (t->pool >= 0) v2d__gpu_pool_sync(t->pool, t->data, size);
}

void UpdateTextureRec(Texture2D texture, Rectangle rec, const void *pixels)
{
    if (!pixels) return;
    const V2dGfxTexture *t = v2d__gfx_texture_lookup(texture.id);
    if (!t) {
        TraceLog(LOG_WARNING, "TEXTURES: UpdateTextureRec: invalid texture 0x%08X",
                 (unsigned int)texture.id);
        return;
    }
    Image img = LoadImageFromTexture(texture);
    if (!img.data) return;
    int x0 = (int)rec.x, y0 = (int)rec.y;
    int rw = (int)rec.width, rh = (int)rec.height;
    if (x0 < 0) {
        rw += x0;
        x0 = 0;
    }
    if (y0 < 0) {
        rh += y0;
        y0 = 0;
    }
    if (x0 + rw > img.width) rw = img.width - x0;
    if (y0 + rh > img.height) rh = img.height - y0;
    if (rw <= 0 || rh <= 0) {
        UnloadImage(img);
        return;
    }
    const unsigned char *src = (const unsigned char *)pixels;
    unsigned char *dst = (unsigned char *)img.data;
    for (int y = 0; y < rh; y++) {
        memcpy(dst + ((size_t)(y0 + y) * (size_t)img.width + (size_t)x0) * 4u,
               src + (size_t)y * (size_t)rw * 4u, (size_t)rw * 4u);
    }
    UpdateTexture(texture, img.data);
    UnloadImage(img);
}

Image LoadImageFromTexture(Texture2D texture)
{
    Image out;
    memset(&out, 0, sizeof(out));
    const V2dGfxTexture *t = v2d__gfx_texture_lookup(texture.id);
    if (!t || t->format != V2D_TEX_RGBA8 || t->cube) {
        TraceLog(LOG_WARNING, "TEXTURES: LoadImageFromTexture: invalid texture 0x%08X",
                 (unsigned int)texture.id);
        return out;
    }
    int w = t->width, h = t->height;
    int pool_bytes = GetPixelDataSize(w, h, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    out = (Image){ 0 };
    out.data = MemAlloc((unsigned int)pool_bytes);
    if (!out.data) return out;
    out.width = w;
    out.height = h;
    out.mipmaps = 1;
    out.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
    const unsigned char *src = (const unsigned char *)t->data;
    unsigned char *dst = (unsigned char *)out.data;
    if (src) {
        int stride_px = (w + 7) & ~7;
        for (int y = 0; y < h; y++) {
            for (int x = 0; x < w; x++) {
                const unsigned char *p;
                if (t->swizzled) {
                    uint32_t idx = v2d_tex_swizzle_index(x, y, w, h);
                    p = src + (size_t)idx * 4u;
                } else {
                    p = src + ((size_t)y * (size_t)stride_px + (size_t)x) * 4u;
                }
                unsigned char *d = dst + ((size_t)y * (size_t)w + (size_t)x) * 4u;
                unsigned int a = p[3];
                if (a == 0u) {
                    d[0] = d[1] = d[2] = 0;
                    d[3] = 0;
                } else if (a == 255u) {
                    d[0] = p[0];
                    d[1] = p[1];
                    d[2] = p[2];
                    d[3] = 255;
                } else {
                    unsigned int r = ((unsigned int)p[0] * 255u + a / 2u) / a;
                    unsigned int g = ((unsigned int)p[1] * 255u + a / 2u) / a;
                    unsigned int b = ((unsigned int)p[2] * 255u + a / 2u) / a;
                    d[0] = (unsigned char)(r > 255u ? 255u : r);
                    d[1] = (unsigned char)(g > 255u ? 255u : g);
                    d[2] = (unsigned char)(b > 255u ? 255u : b);
                    d[3] = (unsigned char)a;
                }
            }
        }
    }
    return out;
}

void GenTextureMipmaps(Texture2D *texture)
{
    (void)texture;
    static int logged;
    if (!logged) {
        logged = 1;
        TraceLog(LOG_INFO, "TEXTURES: GenTextureMipmaps is a no-op (mips are generated at upload)");
    }
}
