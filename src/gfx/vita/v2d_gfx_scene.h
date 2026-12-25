#ifndef V2D_GFX_SCENE_H
#define V2D_GFX_SCENE_H

#include <psp2/gxm.h>

int v2d__gfx_scene_begin(SceGxmContext *ctx, const SceGxmRenderTarget *rt,
                         SceGxmSyncObject *fragment_sync,
                         const SceGxmColorSurface *color,
                         const SceGxmDepthStencilSurface *depth);
int v2d__gfx_scene_end(SceGxmContext *ctx, const SceGxmNotification *note);

#endif /* V2D_GFX_SCENE_H */
