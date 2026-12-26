#include "v2d_gfx_texture.h"
#include "v2d_gfx.h"
#include "raylib.h"

#include <string.h>

static V2dGfxTexture s_tex[V2D_GFX_TEXTURE_CAPACITY];
static V2dGfxTextureStats s_stats;
static int s_aniso_logged;

static SceGxmTextureFormat gxm_format_for(int format)
{
    switch (format) {
    case 1:
        return SCE_GXM_TEXTURE_FORMAT_U8_R111; /* A8 glyph coverage in .a, rgb = 1 */
    case 2:
        return SCE_GXM_TEXTURE_FORMAT_U8_R000; /* alternate A8 (byte in .a, rgb = 0) */
    default:
        return SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ABGR;
    }
}

static V2dGfxTexture *find_alive(uint32_t handle)
{
    if (handle == 0u) return NULL;
    uint32_t slot = (handle & 0xFFFFu) - 1u;
    uint32_t gen = handle >> 16;
    if (slot >= V2D_GFX_TEXTURE_CAPACITY || gen == 0u) return NULL;
    V2dGfxTexture *e = &s_tex[slot];
    if (!e->used || !e->alive || e->generation != gen) return NULL;
    return e;
}

void v2d__gfx_textures_init(void)
{
    memset(s_tex, 0, sizeof(s_tex));
    memset(&s_stats, 0, sizeof(s_stats));
    s_aniso_logged = 0;
}

void v2d__gfx_textures_shutdown(V2dGfxTextureFreeFn free_fn, void *ctx)
{
    for (uint32_t i = 0; i < V2D_GFX_TEXTURE_CAPACITY; i++) {
        V2dGfxTexture *e = &s_tex[i];
        if (!e->used) continue;
        if (e->alive && e->data && !e->external && free_fn) {
            free_fn(ctx, e->data, e->pool, i);
            s_stats.freed++;
        }
        uint32_t gen = e->generation;
        memset(e, 0, sizeof(*e));
        e->generation = gen;
    }
    s_stats.live = 0u;
    s_stats.bytes = 0u;
}

uint32_t v2d__gfx_texture_create(void *data, int width, int height, int mips, int swizzled,
                                 int format, int pool, uint32_t bytes)
{
    if (!data || width <= 0 || height <= 0 || mips <= 0) {
        v2d__gfx_log("gfx texture: invalid create args %dx%d mips=%d", width, height, mips);
        return 0u;
    }

    uint32_t slot = V2D_GFX_TEXTURE_CAPACITY;
    for (uint32_t i = 0; i < V2D_GFX_TEXTURE_CAPACITY; i++) {
        if (!s_tex[i].used) {
            slot = i;
            break;
        }
    }
    if (slot == V2D_GFX_TEXTURE_CAPACITY) {
        v2d__gfx_log("gfx texture: registry full (%u entries)", (unsigned int)V2D_GFX_TEXTURE_CAPACITY);
        return 0u;
    }

    V2dGfxTexture *e = &s_tex[slot];
    uint32_t generation = e->generation + 1u;
    if (generation == 0u || generation > 0xFFFFu) generation = 1u;
    memset(e, 0, sizeof(*e));
    e->generation = generation;

    SceGxmTextureFormat gxm_format = gxm_format_for(format);
    int ret;
    if (swizzled) {
        ret = sceGxmTextureInitSwizzled(&e->tex, data, gxm_format, (unsigned int)width,
                                        (unsigned int)height, (unsigned int)mips);
    } else {
        ret = sceGxmTextureInitLinear(&e->tex, data, gxm_format, (unsigned int)width,
                                      (unsigned int)height, (unsigned int)mips);
    }
    if (ret < 0) {
        v2d__gfx_log("gfx texture: descriptor init (%s %dx%d mips=%d) failed 0x%08X",
                     swizzled ? "swizzled" : "linear", width, height, mips, (unsigned int)ret);
        return 0u;
    }

    sceGxmTextureSetMinFilter(&e->tex, SCE_GXM_TEXTURE_FILTER_LINEAR);
    sceGxmTextureSetMagFilter(&e->tex, SCE_GXM_TEXTURE_FILTER_LINEAR);
    sceGxmTextureSetMipFilter(&e->tex, mips > 1 ? SCE_GXM_TEXTURE_MIP_FILTER_ENABLED
                                                : SCE_GXM_TEXTURE_MIP_FILTER_DISABLED);
    sceGxmTextureSetUAddrMode(&e->tex, SCE_GXM_TEXTURE_ADDR_REPEAT);
    sceGxmTextureSetVAddrMode(&e->tex, SCE_GXM_TEXTURE_ADDR_REPEAT);

    int ve = sceGxmTextureValidate(&e->tex);
    if (ve < 0) {
        v2d__gfx_log("gfx texture: descriptor validate failed 0x%08X (%dx%d mips=%d %s)",
                     (unsigned int)ve, width, height, mips, swizzled ? "swizzled" : "linear");
        memset(e, 0, sizeof(*e));
        e->generation = generation;
        return 0u;
    }

    e->width = width;
    e->height = height;
    e->mips = mips;
    e->format = format;
    e->pool = pool;
    e->swizzled = swizzled;
    e->bytes = bytes;
    e->epoch = 1u;
    e->slot = slot;
    e->data = data;
    e->alive = 1;
    e->used = 1;

    s_stats.live++;
    s_stats.bytes += bytes;
    if (s_stats.bytes > s_stats.peak_bytes) s_stats.peak_bytes = s_stats.bytes;
    s_stats.created++;

    return (generation << 16) | (slot + 1u);
}

uint32_t v2d__gfx_texture_create_cube(void *data, int width, int height, int mips, int format,
                                      int pool, uint32_t bytes)
{
    if (!data || width <= 0 || height <= 0 || width != height || mips <= 0) {
        v2d__gfx_log("gfx texture: invalid cube create args %dx%d mips=%d", width, height, mips);
        return 0u;
    }
    uint32_t slot = V2D_GFX_TEXTURE_CAPACITY;
    for (uint32_t i = 0; i < V2D_GFX_TEXTURE_CAPACITY; i++) {
        if (!s_tex[i].used) {
            slot = i;
            break;
        }
    }
    if (slot == V2D_GFX_TEXTURE_CAPACITY) {
        v2d__gfx_log("gfx texture: registry full (%u entries)", (unsigned int)V2D_GFX_TEXTURE_CAPACITY);
        return 0u;
    }
    V2dGfxTexture *e = &s_tex[slot];
    uint32_t generation = e->generation + 1u;
    if (generation == 0u || generation > 0xFFFFu) generation = 1u;
    memset(e, 0, sizeof(*e));
    e->generation = generation;

    SceGxmTextureFormat gxm_format = gxm_format_for(format);
    int ret = sceGxmTextureInitCube(&e->tex, data, gxm_format, (unsigned int)width,
                                    (unsigned int)height, (unsigned int)mips);
    if (ret < 0) {
        v2d__gfx_log("gfx texture: cube descriptor init (%dx%d mips=%d) failed 0x%08X",
                     width, height, mips, (unsigned int)ret);
        memset(e, 0, sizeof(*e));
        e->generation = generation;
        return 0u;
    }
    sceGxmTextureSetMinFilter(&e->tex, SCE_GXM_TEXTURE_FILTER_LINEAR);
    sceGxmTextureSetMagFilter(&e->tex, SCE_GXM_TEXTURE_FILTER_LINEAR);
    sceGxmTextureSetMipFilter(&e->tex, mips > 1 ? SCE_GXM_TEXTURE_MIP_FILTER_ENABLED
                                                : SCE_GXM_TEXTURE_MIP_FILTER_DISABLED);
    sceGxmTextureSetUAddrMode(&e->tex, SCE_GXM_TEXTURE_ADDR_CLAMP);
    sceGxmTextureSetVAddrMode(&e->tex, SCE_GXM_TEXTURE_ADDR_CLAMP);
    int ve = sceGxmTextureValidate(&e->tex);
    if (ve < 0) {
        v2d__gfx_log("gfx texture: cube descriptor validate failed 0x%08X (%dx%d)",
                     (unsigned int)ve, width, height);
        memset(e, 0, sizeof(*e));
        e->generation = generation;
        return 0u;
    }
    e->width = width;
    e->height = height;
    e->mips = mips;
    e->format = format;
    e->pool = pool;
    e->swizzled = 1;
    e->cube = 1;
    e->bytes = bytes;
    e->epoch = 1u;
    e->slot = slot;
    e->data = data;
    e->alive = 1;
    e->used = 1;
    s_stats.live++;
    s_stats.bytes += bytes;
    if (s_stats.bytes > s_stats.peak_bytes) s_stats.peak_bytes = s_stats.bytes;
    s_stats.created++;
    return (generation << 16) | (slot + 1u);
}

uint32_t v2d__gfx_texture_create_external(void *data, int width, int height, int format)
{
    if (!data || width <= 0 || height <= 0) {
        v2d__gfx_log("gfx texture: invalid external create %dx%d", width, height);
        return 0u;
    }
    uint32_t slot = V2D_GFX_TEXTURE_CAPACITY;
    for (uint32_t i = 0; i < V2D_GFX_TEXTURE_CAPACITY; i++) {
        if (!s_tex[i].used) {
            slot = i;
            break;
        }
    }
    if (slot == V2D_GFX_TEXTURE_CAPACITY) {
        v2d__gfx_log("gfx texture: registry full (%u entries)", (unsigned int)V2D_GFX_TEXTURE_CAPACITY);
        return 0u;
    }
    V2dGfxTexture *e = &s_tex[slot];
    uint32_t generation = e->generation + 1u;
    if (generation == 0u || generation > 0xFFFFu) generation = 1u;
    memset(e, 0, sizeof(*e));
    e->generation = generation;

    SceGxmTextureFormat gxm_format = gxm_format_for(format);
    int ret = sceGxmTextureInitLinear(&e->tex, data, gxm_format, (unsigned int)width,
                                      (unsigned int)height, 1u);
    if (ret < 0) {
        v2d__gfx_log("gfx texture: external descriptor init failed 0x%08X", (unsigned int)ret);
        memset(e, 0, sizeof(*e));
        e->generation = generation;
        return 0u;
    }
    sceGxmTextureSetMinFilter(&e->tex, SCE_GXM_TEXTURE_FILTER_LINEAR);
    sceGxmTextureSetMagFilter(&e->tex, SCE_GXM_TEXTURE_FILTER_LINEAR);
    sceGxmTextureSetMipFilter(&e->tex, SCE_GXM_TEXTURE_MIP_FILTER_DISABLED);
    sceGxmTextureSetUAddrMode(&e->tex, SCE_GXM_TEXTURE_ADDR_CLAMP);
    sceGxmTextureSetVAddrMode(&e->tex, SCE_GXM_TEXTURE_ADDR_CLAMP);
    int ve = sceGxmTextureValidate(&e->tex);
    if (ve < 0) {
        v2d__gfx_log("gfx texture: external descriptor validate failed 0x%08X", (unsigned int)ve);
        memset(e, 0, sizeof(*e));
        e->generation = generation;
        return 0u;
    }
    e->width = width;
    e->height = height;
    e->mips = 1;
    e->format = format;
    e->pool = -1;
    e->swizzled = 0;
    e->bytes = 0u;
    e->epoch = 1u;
    e->slot = slot;
    e->data = data;
    e->alive = 1;
    e->used = 1;
    e->external = 1;
    s_stats.live++;
    s_stats.created++;
    return (generation << 16) | (slot + 1u);
}

int v2d__gfx_texture_release_external(uint32_t handle, uint32_t *slot_out)
{
    V2dGfxTexture *e = find_alive(handle);
    if (!e || !e->external) return -1;
    e->alive = 0;
    if (slot_out) *slot_out = e->slot;
    if (s_stats.live > 0u) s_stats.live--;
    s_stats.freed++;
    return 0;
}

const V2dGfxTexture *v2d__gfx_texture_lookup(uint32_t handle)
{
    return find_alive(handle);
}

int v2d__gfx_texture_is_valid(uint32_t handle)
{
    return find_alive(handle) != NULL;
}

int v2d__gfx_texture_is_cube(uint32_t handle)
{
    V2dGfxTexture *e = find_alive(handle);
    return e ? e->cube : 0;
}

int v2d__gfx_texture_set_filter(uint32_t handle, int filter)
{
    V2dGfxTexture *e = find_alive(handle);
    if (!e) return -1;

    SceGxmTextureFilter min_filter = SCE_GXM_TEXTURE_FILTER_LINEAR;
    SceGxmTextureFilter mag_filter = SCE_GXM_TEXTURE_FILTER_LINEAR;
    SceGxmTextureMipFilter mip_filter = SCE_GXM_TEXTURE_MIP_FILTER_DISABLED;
    switch (filter) {
    case TEXTURE_FILTER_POINT:
        min_filter = SCE_GXM_TEXTURE_FILTER_POINT;
        mag_filter = SCE_GXM_TEXTURE_FILTER_POINT;
        break;
    case TEXTURE_FILTER_BILINEAR:
        break;
    case TEXTURE_FILTER_TRILINEAR:
        if (e->mips > 1) mip_filter = SCE_GXM_TEXTURE_MIP_FILTER_ENABLED;
        break;
    default:
        if (!s_aniso_logged) {
            s_aniso_logged = 1;
            v2d__gfx_log("gfx texture: anisotropic filter %d unsupported, using trilinear", filter);
        }
        if (e->mips > 1) mip_filter = SCE_GXM_TEXTURE_MIP_FILTER_ENABLED;
        break;
    }

    sceGxmTextureSetMinFilter(&e->tex, min_filter);
    sceGxmTextureSetMagFilter(&e->tex, mag_filter);
    sceGxmTextureSetMipFilter(&e->tex, mip_filter);
    e->epoch++;
    if (e->epoch == 0u) e->epoch = 1u;
    return 0;
}

int v2d__gfx_texture_set_wrap(uint32_t handle, int wrap)
{
    V2dGfxTexture *e = find_alive(handle);
    if (!e) return -1;

    SceGxmTextureAddrMode mode;
    switch (wrap) {
    case TEXTURE_WRAP_REPEAT: mode = SCE_GXM_TEXTURE_ADDR_REPEAT; break;
    case TEXTURE_WRAP_CLAMP: mode = SCE_GXM_TEXTURE_ADDR_CLAMP; break;
    case TEXTURE_WRAP_MIRROR_REPEAT: mode = SCE_GXM_TEXTURE_ADDR_MIRROR; break;
    case TEXTURE_WRAP_MIRROR_CLAMP: mode = SCE_GXM_TEXTURE_ADDR_MIRROR_CLAMP; break;
    default: mode = SCE_GXM_TEXTURE_ADDR_REPEAT; break;
    }
    sceGxmTextureSetUAddrMode(&e->tex, mode);
    sceGxmTextureSetVAddrMode(&e->tex, mode);
    e->epoch++;
    if (e->epoch == 0u) e->epoch = 1u;
    return 0;
}

int v2d__gfx_texture_release(uint32_t handle, void **data, int *pool, uint32_t *slot)
{
    V2dGfxTexture *e = find_alive(handle);
    if (!e) return -1;
    if (e->external) return -2;
    e->alive = 0;
    if (data) *data = e->data;
    if (pool) *pool = e->pool;
    if (slot) *slot = e->slot;
    if (s_stats.live > 0u) s_stats.live--;
    if (s_stats.bytes >= e->bytes) s_stats.bytes -= e->bytes;
    else s_stats.bytes = 0u;
    s_stats.freed++;
    return 0;
}

void v2d__gfx_texture_retire(uint32_t slot)
{
    if (slot >= V2D_GFX_TEXTURE_CAPACITY) return;
    V2dGfxTexture *e = &s_tex[slot];
    if (!e->used) return;
    uint32_t gen = e->generation;
    memset(e, 0, sizeof(*e));
    e->generation = gen;
}

void v2d__gfx_texture_stats(V2dGfxTextureStats *out)
{
    if (out) *out = s_stats;
}
