#include "v2d_gfx_scene.h"

#include <stddef.h>

int v2d__gfx_scene_begin(SceGxmContext *ctx, const SceGxmRenderTarget *rt,
                         SceGxmSyncObject *fragment_sync,
                         const SceGxmColorSurface *color,
                         const SceGxmDepthStencilSurface *depth)
{
    if (!ctx || !rt) return -1;
    return sceGxmBeginScene(ctx, 0, rt, NULL, NULL, fragment_sync, color, depth);
}

int v2d__gfx_scene_end(SceGxmContext *ctx, const SceGxmNotification *note)
{
    if (!ctx) return -1;
    return sceGxmEndScene(ctx, NULL, note);
}
