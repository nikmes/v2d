/*
 * v2d Sprint 00 GXM bring-up: device init, display buffers, context, render
 * target, shader patcher, frame begin/end and shutdown.
 */
#include "v2d_vita_internal.h"
#include "v2d_batch.h"
#include "v2d_defer.h"
#include "v2d_draw.h"
#include "v2d_frame_sync.h"
#include "v2d_gfx.h"
#include "v2d_gfx_rt.h"
#include "v2d_gfx_scene.h"
#include "v2d_gfx_texture.h"
#include "v2d_pool.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <psp2/display.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/dmac.h>

#define V2D_DISPLAY_COUNT 3
#define V2D_MAX_PENDING_SWAPS 2
#define V2D_RING_VERTEX_BYTES (1024u * 1024u)
#define V2D_RING_CMD_BYTES (64u * 1024u)
#define V2D_RING_UNIFORM_BYTES (16u * 1024u)
#define V2D_RING_SEG_BYTES (V2D_RING_VERTEX_BYTES + V2D_RING_CMD_BYTES + V2D_RING_UNIFORM_BYTES)
#define V2D_QUAD_IB_BYTES (V2D_BATCH_MAX_QUADS * 6u * 2u)
#define V2D_CDRAM_POOL_BYTES (32u * 1024u * 1024u)
#define V2D_MAIN_POOL_BYTES (8u * 1024u * 1024u)
#define V2D_DISPLAY_SCENES_PER_FRAME 8u
#define V2D_MAX_TEX_MODE_SWITCHES (V2D_DISPLAY_SCENES_PER_FRAME - 1u)

typedef struct V2dDisplayData {
    void *address;
} V2dDisplayData;

typedef struct V2dDisplayBuffer {
    SceUID uid;
    void *data;
    unsigned int size;
    SceGxmColorSurface surface;
    SceGxmSyncObject *sync;
    V2dDisplayData callback_data;
} V2dDisplayBuffer;

static volatile int s_vblank_interval = 1;

static struct {
    int gxm_started;
    int initialized;
    int in_scene;
    SceGxmContext *context;
    SceGxmRenderTarget *render_target;
    SceGxmShaderPatcher *patcher;
    V2dDisplayBuffer display[V2D_DISPLAY_COUNT];
    int front;
    int back;
    void *host_mem;
    void *rings;
    SceUID rings_uid;
    void *frag_usse_ring;
    SceUID frag_usse_ring_uid;
    unsigned int frag_usse_ring_offset;
    void *patcher_buffer;
    SceUID patcher_buffer_uid;
    void *patcher_vusse;
    SceUID patcher_vusse_uid;
    unsigned int patcher_vusse_offset;
    void *patcher_fusse;
    SceUID patcher_fusse_uid;
    unsigned int patcher_fusse_offset;
    void *depth_mem;
    SceUID depth_uid;
    SceGxmDepthStencilSurface depth_surface;
    V2dFrameSync frame_sync;
    V2dDeferQueue defer;
    V2dDeferQueue tex_defer;
    V2dDeferQueue rt_defer;
    int in_texture_mode;
    uint32_t current_rt_handle;
    uint32_t scene_cmd_start;
    int target_w;
    int target_h;
    unsigned int rt_switches;
    void *cdram_pool_mem;
    SceUID cdram_pool_uid;
    unsigned int cdram_pool_size;
    V2dPool cdram_pool;
    void *main_pool_mem;
    SceUID main_pool_uid;
    unsigned int main_pool_size;
    V2dPool main_pool;
    volatile unsigned int *notify;
    uint32_t submitted_frame;
    unsigned int frame_count;
    void *clear_geom;
    SceUID clear_geom_uid;
    void *quad_ib;
    SceUID quad_ib_uid;
    void *frame_rings;
    SceUID frame_rings_uid;
    void *submit_vertex_base;
    void *submit_uniform_base;
    V2dBatch batch;
    V2dGfxState gfx_state;
    V2dGfxStats gfx_stats;
    int batch_error_logged;
} g;

static unsigned int v2d__align_up(unsigned int x, unsigned int a)
{
    return (x + a - 1u) & ~(a - 1u);
}

void *v2d__gpu_alloc(const char *name, SceKernelMemBlockType type, unsigned int size,
                     SceUID *uid, int map_rw)
{
    unsigned int align = (type == SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW) ? (256u * 1024u) : 4096u;
    unsigned int alloc_size = v2d__align_up(size, align);

    SceUID id = sceKernelAllocMemBlock(name, type, alloc_size, NULL);
    if (id < 0) {
        v2d__log("alloc %s: sceKernelAllocMemBlock(%u) failed 0x%08X", name, alloc_size, (unsigned int)id);
        return NULL;
    }

    void *base = NULL;
    int e = sceKernelGetMemBlockBase(id, &base);
    if (e < 0 || !base) {
        v2d__log("alloc %s: sceKernelGetMemBlockBase failed 0x%08X", name, (unsigned int)e);
        sceKernelFreeMemBlock(id);
        return NULL;
    }

    unsigned int attr = SCE_GXM_MEMORY_ATTRIB_READ | (map_rw ? SCE_GXM_MEMORY_ATTRIB_WRITE : 0);
    e = sceGxmMapMemory(base, alloc_size, attr);
    if (e < 0) {
        v2d__log("alloc %s: sceGxmMapMemory failed 0x%08X", name, (unsigned int)e);
        sceKernelFreeMemBlock(id);
        return NULL;
    }

    *uid = id;
    return base;
}

void v2d__gpu_free(SceUID uid, void *base)
{
    if (base) sceGxmUnmapMemory(base);
    if (uid >= 0) sceKernelFreeMemBlock(uid);
}

void *v2d__usse_alloc(const char *name, unsigned int size, int fragment, SceUID *uid,
                      unsigned int *offset)
{
    unsigned int alloc_size = v2d__align_up(size, 4096u);
    SceUID id = sceKernelAllocMemBlock(name, SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE, alloc_size, NULL);
    if (id < 0) {
        v2d__log("allocusse %s: sceKernelAllocMemBlock(%u) failed 0x%08X", name, alloc_size, (unsigned int)id);
        return NULL;
    }

    void *base = NULL;
    int e = sceKernelGetMemBlockBase(id, &base);
    if (e < 0 || !base) {
        v2d__log("allocusse %s: sceKernelGetMemBlockBase failed 0x%08X", name, (unsigned int)e);
        sceKernelFreeMemBlock(id);
        return NULL;
    }

    e = fragment ? sceGxmMapFragmentUsseMemory(base, alloc_size, offset)
                 : sceGxmMapVertexUsseMemory(base, alloc_size, offset);
    if (e < 0) {
        v2d__log("allocusse %s: USSE map failed 0x%08X", name, (unsigned int)e);
        sceKernelFreeMemBlock(id);
        return NULL;
    }

    *uid = id;
    return base;
}

void v2d__usse_free(SceUID uid, void *base, int fragment)
{
    if (base) {
        if (fragment) sceGxmUnmapFragmentUsseMemory(base);
        else sceGxmUnmapVertexUsseMemory(base);
    }
    if (uid >= 0) sceKernelFreeMemBlock(uid);
}

static void *patcher_host_alloc(void *user_data, SceSize size)
{
    (void)user_data;
    return malloc(size);
}

static void patcher_host_free(void *user_data, void *mem)
{
    (void)user_data;
    free(mem);
}

static void display_callback(const void *callback_data)
{
    const V2dDisplayData *data = (const V2dDisplayData *)callback_data;
    SceDisplayFrameBuf fb;

    memset(&fb, 0, sizeof(fb));
    fb.size = sizeof(fb);
    fb.base = data->address;
    fb.pitch = V2D_SCREEN_STRIDE;
    fb.pixelformat = SCE_DISPLAY_PIXELFORMAT_A8B8G8R8;
    fb.width = V2D_SCREEN_WIDTH;
    fb.height = V2D_SCREEN_HEIGHT;

    int e = sceDisplaySetFrameBuf(&fb, SCE_DISPLAY_SETBUF_NEXTFRAME);
    if (e < 0) {
        sceClibPrintf("v2d: display callback: sceDisplaySetFrameBuf failed 0x%08X\n", (unsigned int)e);
    }

    int wait = s_vblank_interval;
    if (wait > 0) sceDisplayWaitVblankStartMulti((unsigned int)wait);
}

static void rt_free_mem(void *ctx, void *mem, int pool)
{
    (void)ctx;
    v2d__gpu_pool_free(pool, mem);
}

static void log_render_target_mem(void)
{
    static const unsigned int scenes[] = { 1u, 2u, 4u, 8u };
    char buf[160];
    int n = 0;
    for (unsigned int i = 0; i < sizeof(scenes) / sizeof(scenes[0]); i++) {
        SceGxmRenderTargetParams rp;
        memset(&rp, 0, sizeof(rp));
        rp.width = V2D_SCREEN_WIDTH;
        rp.height = V2D_SCREEN_HEIGHT;
        rp.scenesPerFrame = (uint16_t)scenes[i];
        rp.multisampleMode = SCE_GXM_MULTISAMPLE_NONE;
        rp.driverMemBlock = -1;
        unsigned int size = 0;
        if (sceGxmGetRenderTargetMemSize(&rp, &size) >= 0) {
            n += snprintf(buf + n, sizeof(buf) - (size_t)n, " %u:%uK", scenes[i], size >> 10);
        }
    }
    buf[n] = 0;
    v2d__log("GXM: display render target driver mem (scenes=size):%s", buf);
}

static void defer_rt_cb(void *ptr, uint32_t aux)
{
    (void)ptr;
    v2d__gfx_rt_destroy_slot(aux);
}

void v2d__gxm_rt_destroy_deferred(uint32_t slot)
{
    if (!g.initialized) {
        v2d__gfx_rt_destroy_slot(slot);
        return;
    }
    v2d_defer_retire(&g.rt_defer, v2d_frame_sync_completed(&g.frame_sync), defer_rt_cb);
    uint32_t tag = v2d_frame_sync_current(&g.frame_sync);
    if (tag == 0u) tag = v2d_frame_sync_peek_next(&g.frame_sync);
    if (v2d_defer_push(&g.rt_defer, tag, NULL, slot) < 0) {
        v2d__log("GXM: render target defer queue full, destroying immediately");
        v2d__gfx_rt_destroy_slot(slot);
    }
}

static void v2d__gpu_pools_init(void)
{
    static const unsigned int cdram_try[] = {
        V2D_CDRAM_POOL_BYTES, V2D_CDRAM_POOL_BYTES / 2u, V2D_CDRAM_POOL_BYTES / 4u,
    };
    for (unsigned int i = 0; i < sizeof(cdram_try) / sizeof(cdram_try[0]); i++) {
        unsigned int sz = v2d__align_up(cdram_try[i], 256u * 1024u);
        void *mem = v2d__gpu_alloc("v2d_tex_cdram", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW,
                                   sz, &g.cdram_pool_uid, 1);
        if (mem) {
            g.cdram_pool_mem = mem;
            g.cdram_pool_size = sz;
            v2d_pool_init(&g.cdram_pool, mem, sz);
            break;
        }
    }
    if (!g.cdram_pool_mem) {
        v2d__log("GXM: CDRAM texture pool unavailable, using MAIN only");
    }

    unsigned int msz = v2d__align_up(V2D_MAIN_POOL_BYTES, 4096u);
    void *mmem = v2d__gpu_alloc("v2d_tex_main", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE,
                                msz, &g.main_pool_uid, 1);
    if (mmem) {
        g.main_pool_mem = mmem;
        g.main_pool_size = msz;
        v2d_pool_init(&g.main_pool, mmem, msz);
    } else {
        v2d__log("GXM: MAIN GPU texture pool allocation failed");
    }
    v2d__log("GXM: texture pools cdram=%u KiB main=%u KiB",
             g.cdram_pool_size >> 10, g.main_pool_size >> 10);
}

void *v2d__gpu_pool_alloc(uint32_t size, uint32_t align, int *pool_out)
{
    if (g.cdram_pool.base) {
        void *p = v2d_pool_alloc(&g.cdram_pool, size, align);
        if (p) {
            if (pool_out) *pool_out = 0;
            return p;
        }
    }
    if (g.main_pool.base) {
        void *p = v2d_pool_alloc(&g.main_pool, size, align);
        if (p) {
            if (pool_out) *pool_out = 1;
            return p;
        }
    }
    return NULL;
}

void v2d__gpu_pool_free(int pool, void *ptr)
{
    if (!ptr) return;
    if (pool == 0) v2d_pool_free(&g.cdram_pool, ptr);
    else v2d_pool_free(&g.main_pool, ptr);
}

int v2d__gpu_pool_sync(int pool, void *ptr, uint32_t size)
{
    SceUID uid = pool == 0 ? g.cdram_pool_uid : g.main_pool_uid;
    if (uid < 0 || !ptr || size == 0u) return -1;
    return sceKernelSyncVMDomain(uid, ptr, (SceSize)size);
}

static void defer_texture_cb(void *ptr, uint32_t aux)
{
    int pool = (int)(aux & 0xFFu);
    uint32_t slot = aux >> 8;
    v2d__gpu_pool_free(pool, ptr);
    v2d__gfx_texture_retire(slot);
}

void v2d__gpu_pool_free_deferred(int pool, void *ptr, uint32_t slot)
{
    if (!g.initialized) {
        v2d__gpu_pool_free(pool, ptr);
        v2d__gfx_texture_retire(slot);
        return;
    }
    v2d_defer_retire(&g.tex_defer, v2d_frame_sync_completed(&g.frame_sync), defer_texture_cb);
    uint32_t tag = v2d_frame_sync_current(&g.frame_sync);
    if (tag == 0u) tag = v2d_frame_sync_peek_next(&g.frame_sync);
    uint32_t aux = ((slot & 0xFFFFFFu) << 8) | ((uint32_t)pool & 0xFFu);
    if (v2d_defer_push(&g.tex_defer, tag, ptr, aux) < 0) {
        v2d__log("GXM: texture defer queue full, freeing immediately");
        v2d__gpu_pool_free(pool, ptr);
        v2d__gfx_texture_retire(slot);
    }
}

static void texture_shutdown_free_cb(void *ctx, void *data, int pool, uint32_t slot)
{
    (void)ctx;
    (void)slot;
    v2d__gpu_pool_free(pool, data);
}

int v2d__gxm_init(void)
{
    if (g.initialized) return 0;

    memset(&g, 0, sizeof(g));
    g.front = 0;
    g.back = 1;
    g.rings_uid = -1;
    g.frag_usse_ring_uid = -1;
    g.patcher_buffer_uid = -1;
    g.patcher_vusse_uid = -1;
    g.patcher_fusse_uid = -1;
    g.depth_uid = -1;
    g.clear_geom_uid = -1;
    g.quad_ib_uid = -1;
    g.frame_rings_uid = -1;
    g.cdram_pool_uid = -1;
    g.main_pool_uid = -1;
    for (int i = 0; i < V2D_DISPLAY_COUNT; i++) g.display[i].uid = -1;
    v2d_defer_init(&g.defer);
    v2d_defer_init(&g.tex_defer);
    v2d_defer_init(&g.rt_defer);
    v2d__gfx_textures_init();
    v2d__gfx_rt_init(rt_free_mem, NULL);
    s_vblank_interval = 1;

    SceGxmInitializeParams ip;
    memset(&ip, 0, sizeof(ip));
    ip.flags = 0;
    ip.displayQueueMaxPendingCount = V2D_MAX_PENDING_SWAPS;
    ip.displayQueueCallback = display_callback;
    ip.displayQueueCallbackDataSize = sizeof(V2dDisplayData);
    ip.parameterBufferSize = SCE_GXM_DEFAULT_PARAMETER_BUFFER_SIZE;

    int e = sceGxmInitialize(&ip);
    if (e < 0) {
        v2d__log("GXM: sceGxmInitialize failed 0x%08X", (unsigned int)e);
        return -1;
    }
    g.gxm_started = 1;
    v2d__log("GXM: initialized (parameter buffer %u MiB, pending swaps %u)",
             ip.parameterBufferSize >> 20, ip.displayQueueMaxPendingCount);
    log_render_target_mem();

    g.notify = sceGxmGetNotificationRegion();
    if (!g.notify) {
        v2d__log("GXM: sceGxmGetNotificationRegion returned NULL");
        goto fail;
    }
    v2d_frame_sync_init(&g.frame_sync, g.notify);

    const unsigned int fb_size = 4u * V2D_SCREEN_STRIDE * V2D_SCREEN_HEIGHT;
    for (int i = 0; i < V2D_DISPLAY_COUNT; i++) {
        V2dDisplayBuffer *b = &g.display[i];
        b->size = fb_size;
        b->data = v2d__gpu_alloc("v2d_display", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, fb_size,
                                 &b->uid, 1);
        if (!b->data) goto fail;
        memset(b->data, 0, fb_size);

        e = sceGxmColorSurfaceInit(&b->surface, SCE_GXM_COLOR_FORMAT_A8B8G8R8,
                                   SCE_GXM_COLOR_SURFACE_LINEAR, SCE_GXM_COLOR_SURFACE_SCALE_NONE,
                                   SCE_GXM_OUTPUT_REGISTER_SIZE_32BIT, V2D_SCREEN_WIDTH,
                                   V2D_SCREEN_HEIGHT, V2D_SCREEN_STRIDE, b->data);
        if (e < 0) {
            v2d__log("GXM: display surface %d init failed 0x%08X", i, (unsigned int)e);
            goto fail;
        }
        e = sceGxmSyncObjectCreate(&b->sync);
        if (e < 0) {
            v2d__log("GXM: display sync %d create failed 0x%08X", i, (unsigned int)e);
            goto fail;
        }
        b->callback_data.address = b->data;
    }

    const unsigned int depth_w = (V2D_SCREEN_WIDTH + 31u) & ~31u;
    const unsigned int depth_h = (V2D_SCREEN_HEIGHT + 31u) & ~31u;
    g.depth_mem = v2d__gpu_alloc("v2d_depth", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE,
                                 4u * depth_w * depth_h, &g.depth_uid, 1);
    if (!g.depth_mem) goto fail;
    memset(g.depth_mem, 0, 4u * depth_w * depth_h);
    e = sceGxmDepthStencilSurfaceInit(&g.depth_surface, SCE_GXM_DEPTH_STENCIL_FORMAT_S8D24,
                                      SCE_GXM_DEPTH_STENCIL_SURFACE_TILED, depth_w, g.depth_mem, NULL);
    if (e < 0) {
        v2d__log("GXM: depth/stencil surface init failed 0x%08X", (unsigned int)e);
        goto fail;
    }
    sceGxmDepthStencilSurfaceSetBackgroundDepth(&g.depth_surface, 1.0f);
    sceGxmDepthStencilSurfaceSetBackgroundStencil(&g.depth_surface, 0);

    g.clear_geom = v2d__gpu_alloc("v2d_clear_geom", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE,
                                  4096, &g.clear_geom_uid, 1);
    if (!g.clear_geom) goto fail;
    memset(g.clear_geom, 0, 4096);
    {
        float *cv = (float *)g.clear_geom;
        cv[0] = -1.0f; cv[1] = -1.0f;
        cv[2] = 3.0f;  cv[3] = -1.0f;
        cv[4] = -1.0f; cv[5] = 3.0f;
        uint16_t *ci = (uint16_t *)((unsigned char *)g.clear_geom + 64);
        ci[0] = 0; ci[1] = 1; ci[2] = 2;
    }

    g.quad_ib = v2d__gpu_alloc("v2d_quad_ib", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE,
                               V2D_QUAD_IB_BYTES, &g.quad_ib_uid, 1);
    if (!g.quad_ib) goto fail;
    v2d_batch_build_quad_ib((uint16_t *)g.quad_ib, V2D_BATCH_MAX_QUADS);

    g.frame_rings = v2d__gpu_alloc("v2d_frame_rings", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE,
                                   V2D_RING_SEG_BYTES * V2D_FRAMES_IN_FLIGHT, &g.frame_rings_uid, 1);
    if (!g.frame_rings) goto fail;

    const unsigned int vdm_size = SCE_GXM_DEFAULT_VDM_RING_BUFFER_SIZE;
    const unsigned int vertex_size = SCE_GXM_DEFAULT_VERTEX_RING_BUFFER_SIZE;
    const unsigned int fragment_size = SCE_GXM_DEFAULT_FRAGMENT_RING_BUFFER_SIZE;
    g.rings = v2d__gpu_alloc("v2d_rings", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE,
                             vdm_size + vertex_size + fragment_size, &g.rings_uid, 1);
    if (!g.rings) goto fail;

    g.frag_usse_ring = v2d__usse_alloc("v2d_fusse_ring", SCE_GXM_DEFAULT_FRAGMENT_USSE_RING_BUFFER_SIZE,
                                       1, &g.frag_usse_ring_uid, &g.frag_usse_ring_offset);
    if (!g.frag_usse_ring) goto fail;

    g.host_mem = malloc(SCE_GXM_MINIMUM_CONTEXT_HOST_MEM_SIZE);
    if (!g.host_mem) {
        v2d__log("GXM: context host memory allocation failed");
        goto fail;
    }

    unsigned char *ring_bytes = (unsigned char *)g.rings;
    SceGxmContextParams cp;
    memset(&cp, 0, sizeof(cp));
    cp.hostMem = g.host_mem;
    cp.hostMemSize = SCE_GXM_MINIMUM_CONTEXT_HOST_MEM_SIZE;
    cp.vdmRingBufferMem = ring_bytes;
    cp.vdmRingBufferMemSize = vdm_size;
    cp.vertexRingBufferMem = ring_bytes + vdm_size;
    cp.vertexRingBufferMemSize = vertex_size;
    cp.fragmentRingBufferMem = ring_bytes + vdm_size + vertex_size;
    cp.fragmentRingBufferMemSize = fragment_size;
    cp.fragmentUsseRingBufferMem = g.frag_usse_ring;
    cp.fragmentUsseRingBufferMemSize = SCE_GXM_DEFAULT_FRAGMENT_USSE_RING_BUFFER_SIZE;
    cp.fragmentUsseRingBufferOffset = g.frag_usse_ring_offset;

    e = sceGxmCreateContext(&cp, &g.context);
    if (e < 0) {
        v2d__log("GXM: sceGxmCreateContext failed 0x%08X", (unsigned int)e);
        goto fail;
    }

    SceGxmRenderTargetParams rp;
    memset(&rp, 0, sizeof(rp));
    rp.flags = 0;
    rp.width = V2D_SCREEN_WIDTH;
    rp.height = V2D_SCREEN_HEIGHT;
    rp.scenesPerFrame = V2D_DISPLAY_SCENES_PER_FRAME;
    rp.multisampleMode = SCE_GXM_MULTISAMPLE_NONE;
    rp.multisampleLocations = 0;
    rp.driverMemBlock = -1;
    e = sceGxmCreateRenderTarget(&rp, &g.render_target);
    if (e < 0) {
        v2d__log("GXM: sceGxmCreateRenderTarget failed 0x%08X", (unsigned int)e);
        goto fail;
    }

    const unsigned int patcher_buffer_size = 256u * 1024u;
    const unsigned int patcher_usse_size = 64u * 1024u;
    g.patcher_buffer = v2d__gpu_alloc("v2d_patcher_buf", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE,
                                      patcher_buffer_size, &g.patcher_buffer_uid, 1);
    if (!g.patcher_buffer) goto fail;
    g.patcher_vusse = v2d__usse_alloc("v2d_patcher_vusse", patcher_usse_size, 0,
                                      &g.patcher_vusse_uid, &g.patcher_vusse_offset);
    if (!g.patcher_vusse) goto fail;
    g.patcher_fusse = v2d__usse_alloc("v2d_patcher_fusse", patcher_usse_size, 1,
                                      &g.patcher_fusse_uid, &g.patcher_fusse_offset);
    if (!g.patcher_fusse) goto fail;

    SceGxmShaderPatcherParams pp;
    memset(&pp, 0, sizeof(pp));
    pp.userData = NULL;
    pp.hostAllocCallback = patcher_host_alloc;
    pp.hostFreeCallback = patcher_host_free;
    pp.bufferMem = g.patcher_buffer;
    pp.bufferMemSize = patcher_buffer_size;
    pp.vertexUsseMem = g.patcher_vusse;
    pp.vertexUsseMemSize = patcher_usse_size;
    pp.vertexUsseOffset = g.patcher_vusse_offset;
    pp.fragmentUsseMem = g.patcher_fusse;
    pp.fragmentUsseMemSize = patcher_usse_size;
    pp.fragmentUsseOffset = g.patcher_fusse_offset;
    e = sceGxmShaderPatcherCreate(&pp, &g.patcher);
    if (e < 0) {
        v2d__log("GXM: sceGxmShaderPatcherCreate failed 0x%08X", (unsigned int)e);
        goto fail;
    }

    v2d__gpu_pools_init();

    if (v2d__shaders_init() < 0) {
        v2d__log("GXM: shader provider init failed");
        goto fail;
    }
    {
        unsigned int blob_size = 0;
        V2dGfxShaderSet shaders;
        shaders.quad_v = (const SceGxmProgram *)v2d__shader_blob("quad_v", &blob_size);
        shaders.solid_f = (const SceGxmProgram *)v2d__shader_blob("solid_f", &blob_size);
        shaders.clear_v = (const SceGxmProgram *)v2d__shader_blob("clear_v", &blob_size);
        shaders.clear_f = (const SceGxmProgram *)v2d__shader_blob("clear_f", &blob_size);
        shaders.rgba_f = (const SceGxmProgram *)v2d__shader_blob("rgba_f", &blob_size);
        shaders.mask_f = (const SceGxmProgram *)v2d__shader_blob("mask_f", &blob_size);
        shaders.effect_f = (const SceGxmProgram *)v2d__shader_blob("effect_f", &blob_size);
        shaders.transition_f = (const SceGxmProgram *)v2d__shader_blob("transition_f", &blob_size);
        shaders.grade_f = (const SceGxmProgram *)v2d__shader_blob("grade_f", &blob_size);
        if (!shaders.quad_v || !shaders.solid_f || !shaders.clear_v || !shaders.clear_f ||
            !shaders.rgba_f || !shaders.mask_f || !shaders.effect_f ||
            !shaders.transition_f || !shaders.grade_f) {
            v2d__log("GXM: missing shader blob");
            goto fail;
        }
        if (v2d__gfx_programs_init(g.patcher, &shaders) < 0) {
            v2d__log("GXM: shader program init failed");
            goto fail;
        }
    }

    g.initialized = 1;
    if (v2d__text_init() < 0) {
        v2d__log("GXM: text init failed");
        goto fail;
    }
    v2d__log("GXM: ready (%dx%d stride %d, %d display buffers)", V2D_SCREEN_WIDTH, V2D_SCREEN_HEIGHT,
             V2D_SCREEN_STRIDE, V2D_DISPLAY_COUNT);
    return 0;

fail:
    v2d__gxm_shutdown();
    return -1;
}

void v2d__gxm_set_vblank_interval(int vblanks)
{
    if (vblanks < 0) vblanks = 0;
    s_vblank_interval = vblanks;
}

int v2d__gxm_is_initialized(void)
{
    return g.initialized;
}

SceGxmContext *v2d__gxm_context(void)
{
    return g.context;
}

SceGxmShaderPatcher *v2d__gxm_patcher(void)
{
    return g.patcher;
}

unsigned int v2d__gxm_frame_count(void)
{
    return g.frame_count;
}

void v2d__gxm_stats_snapshot(struct V2dGfxStats *out)
{
    if (out) *out = g.gfx_stats;
}

void v2d__gxm_pool_usage(uint32_t *cdram_used, uint32_t *cdram_peak, uint32_t *cdram_total,
                         uint32_t *main_used, uint32_t *main_peak, uint32_t *main_total)
{
    if (cdram_used) *cdram_used = g.cdram_pool.used;
    if (cdram_peak) *cdram_peak = g.cdram_pool.peak;
    if (cdram_total) *cdram_total = g.cdram_pool.size;
    if (main_used) *main_used = g.main_pool.used;
    if (main_peak) *main_peak = g.main_pool.peak;
    if (main_total) *main_total = g.main_pool.size;
}

void v2d__gxm_render_size(int *w, int *h)
{
    if (g.in_scene && g.in_texture_mode) {
        if (w) *w = g.target_w;
        if (h) *h = g.target_h;
    } else {
        if (w) *w = V2D_SCREEN_WIDTH;
        if (h) *h = V2D_SCREEN_HEIGHT;
    }
}

int v2d__gxm_read_screen_rgba(unsigned char *dst, int dst_stride, int *out_w, int *out_h)
{
    if (!g.initialized || !dst || g.in_scene) return -1;
    if (g.display[g.front].data == NULL) return -1;
    sceGxmDisplayQueueFinish();
    V2dDisplayBuffer *b = &g.display[g.front];
    int se = sceKernelSyncVMDomain(b->uid, b->data, (SceSize)b->size);
    if (se < 0) return -2;
    const unsigned char *src = (const unsigned char *)b->data;
    for (int y = 0; y < V2D_SCREEN_HEIGHT; y++) {
        const unsigned char *row = src + (size_t)y * V2D_SCREEN_STRIDE * 4u;
        unsigned char *out = dst + (size_t)y * (size_t)dst_stride * 4u;
        for (int x = 0; x < V2D_SCREEN_WIDTH; x++) {
            out[x * 4 + 0] = row[x * 4 + 0];
            out[x * 4 + 1] = row[x * 4 + 1];
            out[x * 4 + 2] = row[x * 4 + 2];
            out[x * 4 + 3] = row[x * 4 + 3];
        }
    }
    if (out_w) *out_w = V2D_SCREEN_WIDTH;
    if (out_h) *out_h = V2D_SCREEN_HEIGHT;
    return 0;
}

int v2d__gxm_record_clear(float red, float green, float blue, float alpha)
{
    if (!g.initialized || !g.in_scene) return -1;
    v2d_batch_clear(&g.batch, red, green, blue, alpha);
    return v2d_batch_error(&g.batch) ? -1 : 0;
}

void v2d__gxm_flush(void)
{
    if (g.initialized && g.in_scene) v2d_batch_flush(&g.batch);
}

static void defer_free_cb(void *ptr, uint32_t aux)
{
    v2d__gpu_free((SceUID)aux, ptr);
}

void v2d__gpu_free_deferred(SceUID uid, void *base)
{
    if (!g.initialized) {
        v2d__gpu_free(uid, base);
        return;
    }
    uint32_t tag = v2d_frame_sync_current(&g.frame_sync);
    if (tag == 0u) tag = v2d_frame_sync_peek_next(&g.frame_sync);
    if (v2d_defer_push(&g.defer, tag, base, (uint32_t)uid) < 0) {
        v2d__log("GXM: deferred queue full, freeing immediately");
        v2d__gpu_free(uid, base);
    }
}

static void gxm_wait_frame(uint32_t frame)
{
    if (!g.notify || frame == 0u) return;
    SceGxmNotification note;
    note.address = &g.notify[v2d_frame_sync_slot(frame)];
    note.value = frame;
    int e = sceGxmNotificationWait(&note);
    if (e < 0) {
        v2d__log("GXM: wait for frame %u failed 0x%08X", frame, (unsigned int)e);
    }
}

uint32_t v2d__gxm_prog_tag(void)
{
    uint32_t tag = v2d_frame_sync_current(&g.frame_sync);
    if (tag == 0u) tag = v2d_frame_sync_peek_next(&g.frame_sync);
    return tag;
}

static int gxm_scene_submit(const SceGxmNotification *note)
{
    if (!g.in_scene) return -1;
    v2d_batch_flush(&g.batch);
    if (v2d_batch_error(&g.batch) && !g.batch_error_logged) {
        g.batch_error_logged = 1;
        v2d__log("GXM: frame ring overflow, some draws dropped");
    }
    uint32_t cmd_count = v2d_batch_command_count(&g.batch);
    if (cmd_count > g.scene_cmd_start) {
        const V2dDrawCmd *cmds = v2d_batch_commands(&g.batch) + g.scene_cmd_start;
        v2d__gfx_submit(g.context, &g.gfx_state, g.submit_vertex_base, cmds,
                        cmd_count - g.scene_cmd_start, g.quad_ib, g.clear_geom,
                        (unsigned char *)g.clear_geom + 64, g.target_w, g.target_h,
                        (const float *)g.submit_uniform_base, &g.gfx_stats);
        g.scene_cmd_start = cmd_count;
    }
    int e = v2d__gfx_scene_end(g.context, note);
    g.in_scene = 0;
    if (e < 0) {
        v2d__log("GXM: sceGxmEndScene failed 0x%08X", (unsigned int)e);
        return e;
    }
    return 0;
}

static int gxm_begin_display_scene(void)
{
    V2dDisplayBuffer *b = &g.display[g.back];
    int e = v2d__gfx_scene_begin(g.context, g.render_target, b->sync, &b->surface,
                                 &g.depth_surface);
    if (e < 0) {
        v2d__log("GXM: sceGxmBeginScene failed 0x%08X", (unsigned int)e);
        return e;
    }
    g.in_scene = 1;
    g.in_texture_mode = 0;
    g.current_rt_handle = 0;
    g.target_w = V2D_SCREEN_WIDTH;
    g.target_h = V2D_SCREEN_HEIGHT;
    return 0;
}

static void gxm_apply_scene_state(void)
{
    v2d_batch_new_scene(&g.batch, g.target_w, g.target_h);
    v2d__gfx_state_reset(&g.gfx_state);
    v2d__gfx_state_apply_scene(&g.gfx_state, g.context, g.target_w, g.target_h);
}

int v2d__gxm_begin(void)
{
    if (!g.initialized || g.in_scene) return -1;

    uint32_t frame = v2d_frame_sync_peek_next(&g.frame_sync);
    uint32_t target = v2d_frame_sync_wait_target(&g.frame_sync, frame);
    if (target) gxm_wait_frame(target);
    v2d_frame_sync_poll(&g.frame_sync);
    uint32_t completed = v2d_frame_sync_completed(&g.frame_sync);
    v2d_defer_retire(&g.defer, completed, defer_free_cb);
    v2d_defer_retire(&g.tex_defer, completed, defer_texture_cb);
    v2d_defer_retire(&g.rt_defer, completed, defer_rt_cb);
    v2d__gfx_custom_retire(completed);

    int e = gxm_begin_display_scene();
    if (e < 0) return e;
    v2d_frame_sync_begin(&g.frame_sync);

    uint32_t frame_id = v2d_frame_sync_current(&g.frame_sync);
    uint32_t seg = (frame_id - 1u) % V2D_FRAMES_IN_FLIGHT;
    unsigned char *seg_base = (unsigned char *)g.frame_rings + (size_t)seg * V2D_RING_SEG_BYTES;
    g.submit_vertex_base = seg_base;
    g.submit_uniform_base = seg_base + V2D_RING_VERTEX_BYTES + V2D_RING_CMD_BYTES;
    v2d_batch_init(&g.batch, seg_base, V2D_RING_VERTEX_BYTES,
                   seg_base + V2D_RING_VERTEX_BYTES, V2D_RING_CMD_BYTES,
                   V2D_SCREEN_WIDTH, V2D_SCREEN_HEIGHT);
    v2d_batch_set_uniform_ring(&g.batch, g.submit_uniform_base, V2D_RING_UNIFORM_BYTES);
    g.batch_error_logged = 0;
    v2d__draw_set_batch(&g.batch);
    g.scene_cmd_start = 0;
    g.rt_switches = 0;

    v2d__gfx_state_reset(&g.gfx_state);
    v2d__gfx_state_apply_scene(&g.gfx_state, g.context, V2D_SCREEN_WIDTH, V2D_SCREEN_HEIGHT);
    return 0;
}

int v2d__gxm_begin_texture_mode(uint32_t handle)
{
    if (!g.initialized || !g.in_scene || g.in_texture_mode) return -1;
    const V2dGfxRenderTarget *rt = v2d__gfx_rt_lookup(handle);
    if (!rt) return -2;
    if (g.rt_switches >= V2D_MAX_TEX_MODE_SWITCHES) {
        v2d__log("GXM: texture mode switch limit (%u) reached this frame",
                 (unsigned int)V2D_MAX_TEX_MODE_SWITCHES);
        return -3;
    }
    if (gxm_scene_submit(NULL) < 0) return -4;

    int e = v2d__gfx_scene_begin(g.context, rt->rt, NULL, &rt->color, &rt->depth);
    if (e < 0) {
        v2d__log("GXM: RT sceGxmBeginScene failed 0x%08X", (unsigned int)e);
        if (gxm_begin_display_scene() == 0) gxm_apply_scene_state();
        return e;
    }
    g.in_scene = 1;
    g.in_texture_mode = 1;
    g.current_rt_handle = handle;
    g.target_w = rt->width;
    g.target_h = rt->height;
    g.rt_switches++;
    gxm_apply_scene_state();
    return 0;
}

int v2d__gxm_end_texture_mode(void)
{
    if (!g.initialized || !g.in_scene || !g.in_texture_mode) return -1;
    if (gxm_scene_submit(NULL) < 0) return -2;
    int e = gxm_begin_display_scene();
    if (e < 0) return e;
    gxm_apply_scene_state();
    return 0;
}

int v2d__gxm_in_texture_mode(void)
{
    return g.in_texture_mode;
}

int v2d__gxm_in_frame(void)
{
    return g.in_scene;
}

int v2d__gxm_end(void)
{
    if (!g.initialized || !g.in_scene) return -1;

    uint32_t frame = v2d_frame_sync_current(&g.frame_sync);
    if (g.in_texture_mode) {
        static int s_warned;
        if (!s_warned) {
            s_warned = 1;
            v2d__log("GXM: EndDrawing inside texture mode, closing it");
        }
        if (v2d__gxm_end_texture_mode() < 0) {
            v2d__draw_set_batch(NULL);
            v2d_frame_sync_end(&g.frame_sync);
            return -1;
        }
    }

    SceGxmNotification note;
    note.address = g.notify ? &g.notify[v2d_frame_sync_slot(frame)] : NULL;
    note.value = frame;

    int e = gxm_scene_submit(g.notify ? &note : NULL);
    v2d__draw_set_batch(NULL);
    v2d_frame_sync_end(&g.frame_sync);
    if (e < 0) return e;
    g.submitted_frame = frame;

    V2dDisplayBuffer *b = &g.display[g.back];
    sceGxmPadHeartbeat(&b->surface, b->sync);

    e = sceGxmDisplayQueueAddEntry(g.display[g.front].sync, b->sync, &b->callback_data);
    if (e < 0) {
        v2d__log("GXM: sceGxmDisplayQueueAddEntry failed 0x%08X", (unsigned int)e);
        return e;
    }

    g.front = g.back;
    g.back = (g.back + 1) % V2D_DISPLAY_COUNT;
    g.frame_count++;
    return 0;
}

void v2d__gxm_shutdown(void)
{
    v2d__draw_set_batch(NULL);
    if (g.in_scene && g.context) {
        v2d__gfx_scene_end(g.context, NULL);
        g.in_scene = 0;
    }

    v2d__log("shutdown: begin");
    if (g.gxm_started) {
        sceGxmDisplayQueueFinish();
        v2d__log("shutdown: display queue drained");
        if (g.context) sceGxmFinish(g.context);
        v2d__log("shutdown: gpu finished");
        if (g.initialized && g.display[g.front].data) {
            V2dDisplayBuffer *b = &g.display[g.front];
            int se = sceKernelSyncVMDomain(b->uid, b->data, (SceSize)b->size);
            unsigned int *px = (unsigned int *)b->data;
            unsigned int *p100 = px + (100u * V2D_SCREEN_STRIDE + 100u);
            unsigned int *pc = px + (272u * V2D_SCREEN_STRIDE + 480u);
            unsigned int *p700 = px + (400u * V2D_SCREEN_STRIDE + 700u);
            unsigned int *p240 = px + (420u * V2D_SCREEN_STRIDE + 240u);
            unsigned int *p760 = px + (150u * V2D_SCREEN_STRIDE + 760u);
            v2d__log("framebuffer check: front=%d sync=0x%08X pixel0=0x%08X probe_100_100=0x%08X center=0x%08X probe_700_400=0x%08X",
                     g.front, (unsigned int)se, px[0], *p100, *pc, *p700);
            v2d__log("framebuffer extra: probe_240_420=0x%08X probe_760_150=0x%08X", *p240, *p760);
        }
        v2d_frame_sync_poll(&g.frame_sync);
        uint32_t pending = v2d_defer_pending(&g.defer);
        if (pending) {
            v2d__log("shutdown: draining %u deferred block(s)", pending);
            v2d_defer_drain(&g.defer, defer_free_cb);
        }
        v2d__log("stats: draws=%u vertices=%u commands=%u frames=%u",
                 g.gfx_stats.draw_calls, g.gfx_stats.vertices, g.gfx_stats.commands,
                 g.frame_count);
    }

    if (v2d_defer_pending(&g.rt_defer)) {
        v2d_defer_drain(&g.rt_defer, defer_rt_cb);
    }
    v2d__log("render targets: live=%u", v2d__gfx_rt_live_count());
    v2d__gfx_rt_shutdown();

    v2d__text_shutdown();

    if (v2d_defer_pending(&g.tex_defer)) {
        v2d_defer_drain(&g.tex_defer, defer_texture_cb);
    }
    {
        V2dGfxTextureStats ts;
        v2d__gfx_texture_stats(&ts);
        v2d__log("textures: live=%u bytes=%u peak=%u created=%u freed=%u",
                 ts.live, ts.bytes, ts.peak_bytes, ts.created, ts.freed);
    }
    v2d__gfx_textures_shutdown(texture_shutdown_free_cb, NULL);

    v2d__gfx_programs_shutdown(g.patcher);
    v2d__shaders_shutdown();
    v2d__log("shutdown: shaders released");

    if (g.patcher) {
        sceGxmShaderPatcherDestroy(g.patcher);
        g.patcher = NULL;
    }
    v2d__log("shutdown: patcher destroyed");
    v2d__usse_free(g.patcher_fusse_uid, g.patcher_fusse, 1);
    g.patcher_fusse_uid = -1;
    g.patcher_fusse = NULL;
    v2d__usse_free(g.patcher_vusse_uid, g.patcher_vusse, 0);
    g.patcher_vusse_uid = -1;
    g.patcher_vusse = NULL;
    v2d__gpu_free(g.patcher_buffer_uid, g.patcher_buffer);
    g.patcher_buffer_uid = -1;
    g.patcher_buffer = NULL;

    if (g.render_target) {
        sceGxmDestroyRenderTarget(g.render_target);
        g.render_target = NULL;
    }
    v2d__log("shutdown: render target destroyed");
    if (g.context) {
        sceGxmDestroyContext(g.context);
        g.context = NULL;
    }
    v2d__log("shutdown: context destroyed");
    if (g.host_mem) {
        free(g.host_mem);
        g.host_mem = NULL;
    }

    v2d__usse_free(g.frag_usse_ring_uid, g.frag_usse_ring, 1);
    g.frag_usse_ring_uid = -1;
    g.frag_usse_ring = NULL;
    v2d__gpu_free(g.clear_geom_uid, g.clear_geom);
    g.clear_geom_uid = -1;
    g.clear_geom = NULL;
    v2d__gpu_free(g.quad_ib_uid, g.quad_ib);
    g.quad_ib_uid = -1;
    g.quad_ib = NULL;
    v2d__gpu_free(g.frame_rings_uid, g.frame_rings);
    g.frame_rings_uid = -1;
    g.frame_rings = NULL;
    g.submit_vertex_base = NULL;
    v2d__gpu_free(g.depth_uid, g.depth_mem);
    g.depth_uid = -1;
    g.depth_mem = NULL;
    v2d__gpu_free(g.rings_uid, g.rings);
    g.rings_uid = -1;
    g.rings = NULL;
    v2d__gpu_free(g.cdram_pool_uid, g.cdram_pool_mem);
    g.cdram_pool_uid = -1;
    g.cdram_pool_mem = NULL;
    g.cdram_pool_size = 0;
    memset(&g.cdram_pool, 0, sizeof(g.cdram_pool));
    v2d__gpu_free(g.main_pool_uid, g.main_pool_mem);
    g.main_pool_uid = -1;
    g.main_pool_mem = NULL;
    g.main_pool_size = 0;
    memset(&g.main_pool, 0, sizeof(g.main_pool));
    v2d__log("shutdown: gpu memory freed");

    for (int i = 0; i < V2D_DISPLAY_COUNT; i++) {
        if (g.display[i].sync) {
            sceGxmSyncObjectDestroy(g.display[i].sync);
            g.display[i].sync = NULL;
        }
        v2d__gpu_free(g.display[i].uid, g.display[i].data);
        g.display[i].uid = -1;
        g.display[i].data = NULL;
    }
    v2d__log("shutdown: display freed");

    if (g.gxm_started) {
        sceGxmTerminate();
        g.gxm_started = 0;
    }
    g.notify = NULL;
    g.submitted_frame = 0;
    v2d__log("shutdown: gxm terminated");
    g.initialized = 0;
}
