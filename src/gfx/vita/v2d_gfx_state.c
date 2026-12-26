#include "v2d_gfx.h"

static uint32_t s_texture_switches;
static uint32_t s_program_switches;

void v2d__gfx_state_switch_stats(uint32_t *texture_switches, uint32_t *program_switches)
{
    if (texture_switches) *texture_switches = s_texture_switches;
    if (program_switches) *program_switches = s_program_switches;
}

#include <string.h>

void v2d__gfx_state_reset(V2dGfxState *st)
{
    memset(st, 0, sizeof(*st));
}

void v2d__gfx_state_apply_scene(V2dGfxState *st, SceGxmContext *ctx, int width, int height)
{
    if (!st || !ctx || st->scene_set) return;
    v2d__gfx_state_set_viewport(st, ctx, width, height);
    sceGxmSetCullMode(ctx, SCE_GXM_CULL_NONE);
    sceGxmSetTwoSidedEnable(ctx, SCE_GXM_TWO_SIDED_ENABLED);
    sceGxmSetFrontDepthWriteEnable(ctx, SCE_GXM_DEPTH_WRITE_DISABLED);
    sceGxmSetBackDepthWriteEnable(ctx, SCE_GXM_DEPTH_WRITE_DISABLED);
    sceGxmSetFrontDepthFunc(ctx, SCE_GXM_DEPTH_FUNC_ALWAYS);
    sceGxmSetBackDepthFunc(ctx, SCE_GXM_DEPTH_FUNC_ALWAYS);
    v2d__gfx_state_set_stencil_ref(st, ctx, 0u);
    st->stencil_set = 1;
    st->stencil_func = SCE_GXM_STENCIL_FUNC_ALWAYS;
    st->stencil_sfail = SCE_GXM_STENCIL_OP_KEEP;
    st->stencil_dfail = SCE_GXM_STENCIL_OP_KEEP;
    st->stencil_dpass = SCE_GXM_STENCIL_OP_KEEP;
    st->stencil_compare_mask = 0xFFu;
    st->stencil_write_mask = 0xFFu;
    sceGxmSetFrontStencilFunc(ctx, st->stencil_func, st->stencil_sfail, st->stencil_dfail,
                              st->stencil_dpass, st->stencil_compare_mask,
                              st->stencil_write_mask);
    sceGxmSetBackStencilFunc(ctx, st->stencil_func, st->stencil_sfail, st->stencil_dfail,
                             st->stencil_dpass, st->stencil_compare_mask,
                             st->stencil_write_mask);
    st->scene_set = 1;
}

int v2d__gfx_state_set_stencil_ref(V2dGfxState *st, SceGxmContext *ctx, unsigned int ref)
{
    if (st->stencil_set && st->stencil_ref == ref) return 0;
    sceGxmSetFrontStencilRef(ctx, ref);
    sceGxmSetBackStencilRef(ctx, ref);
    st->stencil_set = 1;
    st->stencil_ref = ref;
    return 1;
}

int v2d__gfx_state_set_stencil(V2dGfxState *st, SceGxmContext *ctx,
                               SceGxmStencilFunc func, SceGxmStencilOp sfail,
                               SceGxmStencilOp dfail, SceGxmStencilOp dpass,
                               unsigned char compare_mask, unsigned char write_mask)
{
    if (st->stencil_set && st->stencil_func == func && st->stencil_sfail == sfail &&
        st->stencil_dfail == dfail && st->stencil_dpass == dpass &&
        st->stencil_compare_mask == compare_mask && st->stencil_write_mask == write_mask) {
        return 0;
    }
    sceGxmSetFrontStencilFunc(ctx, func, sfail, dfail, dpass, compare_mask, write_mask);
    sceGxmSetBackStencilFunc(ctx, func, sfail, dfail, dpass, compare_mask, write_mask);
    st->stencil_set = 1;
    st->stencil_func = func;
    st->stencil_sfail = sfail;
    st->stencil_dfail = dfail;
    st->stencil_dpass = dpass;
    st->stencil_compare_mask = compare_mask;
    st->stencil_write_mask = write_mask;
    return 1;
}

int v2d__gfx_state_set_program(V2dGfxState *st, SceGxmContext *ctx, const V2dGfxProgram *program)
{
    if (!program || !program->vp || !program->fp) return -1;
    if (st->program == program) return 0;
    sceGxmSetVertexProgram(ctx, program->vp);
    sceGxmSetFragmentProgram(ctx, program->fp);
    st->program = program;
    s_program_switches++;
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

int v2d__gfx_state_set_texture(V2dGfxState *st, SceGxmContext *ctx, const SceGxmTexture *texture,
                               uint32_t epoch)
{
    if (st->texture == texture && st->texture_epoch == epoch) return 0;
    if (texture) {
        int e = sceGxmSetFragmentTexture(ctx, 0, texture);
        if (e < 0) return e;
        s_texture_switches++;
    }
    st->texture = texture;
    st->texture_epoch = epoch;
    return 1;
}

int v2d__gfx_state_set_texture2(V2dGfxState *st, SceGxmContext *ctx, const SceGxmTexture *texture,
                                uint32_t epoch)
{
    if (st->texture2 == texture && st->texture2_epoch == epoch) return 0;
    if (texture) {
        int e = sceGxmSetFragmentTexture(ctx, 1, texture);
        if (e < 0) return e;
        s_texture_switches++;
    }
    st->texture2 = texture;
    st->texture2_epoch = epoch;
    return 1;
}
