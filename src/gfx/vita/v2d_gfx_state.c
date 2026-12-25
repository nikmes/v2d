#include "v2d_gfx.h"

#include <string.h>

void v2d__gfx_state_reset(V2dGfxState *st)
{
    memset(st, 0, sizeof(*st));
}

int v2d__gfx_state_set_program(V2dGfxState *st, SceGxmContext *ctx, const V2dGfxProgram *program)
{
    if (!program || !program->vp || !program->fp) return -1;
    if (st->program == program) return 0;
    sceGxmSetVertexProgram(ctx, program->vp);
    sceGxmSetFragmentProgram(ctx, program->fp);
    st->program = program;
    return 1;
}

int v2d__gfx_state_set_stream(V2dGfxState *st, SceGxmContext *ctx, const void *stream)
{
    if (!stream) return -1;
    if (st->vertex_stream == stream) return 0;
    int e = sceGxmSetVertexStream(ctx, 0, stream);
    if (e < 0) return e;
    st->vertex_stream = stream;
    return 1;
}

int v2d__gfx_state_set_viewport(V2dGfxState *st, SceGxmContext *ctx, int width, int height)
{
    if (width <= 0 || height <= 0) return -1;
    if (st->viewport_set && st->viewport_w == width && st->viewport_h == height) return 0;
    sceGxmSetViewportEnable(ctx, SCE_GXM_VIEWPORT_ENABLED);
    sceGxmSetViewport(ctx, (float)width * 0.5f, (float)width * 0.5f,
                      (float)height * 0.5f, -(float)height * 0.5f, 0.5f, 0.5f);
    st->viewport_set = 1;
    st->viewport_w = width;
    st->viewport_h = height;
    return 1;
}

int v2d__gfx_state_set_scissor(V2dGfxState *st, int x, int y, int w, int h)
{
    if (st->scissor_set && st->scissor_x == x && st->scissor_y == y &&
        st->scissor_w == w && st->scissor_h == h) {
        return 0;
    }
    st->scissor_set = 1;
    st->scissor_x = x;
    st->scissor_y = y;
    st->scissor_w = w;
    st->scissor_h = h;
    return 1;
}

int v2d__gfx_state_set_texture(V2dGfxState *st, SceGxmContext *ctx, const SceGxmTexture *texture)
{
    if (st->texture == texture) return 0;
    if (texture) {
        int e = sceGxmSetFragmentTexture(ctx, 0, texture);
        if (e < 0) return e;
    }
    st->texture = texture;
    return 1;
}
