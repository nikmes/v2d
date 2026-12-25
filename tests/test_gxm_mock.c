#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "raylib.h"
#include "v2d_batch.h"
#include "v2d_gfx.h"
#include "v2d_gfx_texture.h"
#include "gxm_mock.h"

static int s_failures;

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            s_failures++;                                                    \
        }                                                                    \
    } while (0)

static const uint32_t g_quad_v[4] = { 1, 2, 3, 4 };
static const uint32_t g_solid_f[4] = { 5, 6, 7, 8 };
static const uint32_t g_clear_v[4] = { 9, 10, 11, 12 };
static const uint32_t g_clear_f[4] = { 13, 14, 15, 16 };
static const uint32_t g_rgba_f[4] = { 17, 18, 19, 20 };

static int s_free_hooks;
static void texture_free_hook(void *ctx, void *data, int pool, uint32_t slot)
{
    (void)data;
    (void)pool;
    (void)slot;
    (*(int *)ctx)++;
}

static uint8_t g_vmem[64 * 1024];
static uint8_t g_cmem[4096];
static uint8_t g_ib[4096];
static uint8_t g_clear_geom[4096];

int main(void)
{
    gxm_mock_reset();
    SceGxmShaderPatcher *patcher = (SceGxmShaderPatcher *)(uintptr_t)0x1;
    SceGxmContext *ctx = (SceGxmContext *)(uintptr_t)0x2;

    V2dGfxShaderSet shaders = {
        .quad_v = (const SceGxmProgram *)(const void *)g_quad_v,
        .solid_f = (const SceGxmProgram *)(const void *)g_solid_f,
        .clear_v = (const SceGxmProgram *)(const void *)g_clear_v,
        .clear_f = (const SceGxmProgram *)(const void *)g_clear_f,
        .rgba_f = (const SceGxmProgram *)(const void *)g_rgba_f,
    };

    CHECK(v2d__gfx_programs_init(patcher, &shaders) == 0);
    CHECK(gxm_mock_error_count() == 0);
    CHECK(gxm_mock_vp_count() == 2);
    CHECK(gxm_mock_fragment_programs_without_blend() == 3);
    CHECK(gxm_mock_fragment_programs_with_blend() == 2);

    /* clear VP: stride 8, one F32x2 attribute at offset 0. */
    CHECK(gxm_mock_vp_stride(0) == 8);
    CHECK(gxm_mock_vp_attr_count(0) == 1);
    uint16_t offset = 0;
    uint8_t format = 0, comps = 0;
    CHECK(gxm_mock_vp_attr(0, 0, &offset, &format, &comps));
    CHECK(offset == 0 && format == SCE_GXM_ATTRIBUTE_FORMAT_F32 && comps == 2);

    /* quad VP: stride 12, aPos S16x2@0, aUV F16x2@4, aColor U8Nx4@8. */
    CHECK(gxm_mock_vp_stride(1) == 12);
    CHECK(gxm_mock_vp_attr_count(1) == 3);
    CHECK(gxm_mock_vp_attr(1, 0, &offset, &format, &comps));
    CHECK(offset == 0 && format == SCE_GXM_ATTRIBUTE_FORMAT_S16 && comps == 2);
    CHECK(gxm_mock_vp_attr(1, 1, &offset, &format, &comps));
    CHECK(offset == 4 && format == SCE_GXM_ATTRIBUTE_FORMAT_F16 && comps == 2);
    CHECK(gxm_mock_vp_attr(1, 2, &offset, &format, &comps));
    CHECK(offset == 8 && format == SCE_GXM_ATTRIBUTE_FORMAT_U8N && comps == 4);

    const V2dGfxProgram *solid = v2d__gfx_program_get(V2D_PROG_SOLID, V2D_BLEND_NORMAL);
    const V2dGfxProgram *solid_none = v2d__gfx_program_get(V2D_PROG_SOLID, V2D_BLEND_NONE);
    const V2dGfxProgram *clear = v2d__gfx_program_get(V2D_PROG_CLEAR, V2D_BLEND_NONE);
    const V2dGfxProgram *rgba = v2d__gfx_program_get(V2D_PROG_RGBA, V2D_BLEND_NORMAL);
    const V2dGfxProgram *rgba_none = v2d__gfx_program_get(V2D_PROG_RGBA, V2D_BLEND_NONE);
    CHECK(solid && solid_none && clear && rgba && rgba_none);
    CHECK(solid->u_screen != NULL);
    CHECK(clear->u_clear_color != NULL);
    CHECK(rgba->u_screen != NULL && rgba->u_tex != NULL);

    /* State cache: identical program is not set twice. */
    V2dGfxState st;
    v2d__gfx_state_reset(&st);
    int before = gxm_mock_vp_set_calls();
    CHECK(v2d__gfx_state_set_program(&st, ctx, solid) == 1);
    CHECK(v2d__gfx_state_set_program(&st, ctx, solid) == 0);
    CHECK(gxm_mock_vp_set_calls() == before + 1);
    CHECK(gxm_mock_fp_set_calls() == before + 1);

    v2d__gfx_state_reset(&st);
    int vp_before = gxm_mock_viewport_calls();
    CHECK(v2d__gfx_state_set_viewport(&st, ctx, 960, 544) == 1);
    CHECK(v2d__gfx_state_set_viewport(&st, ctx, 960, 544) == 0);
    CHECK(gxm_mock_viewport_calls() == vp_before + 1);
    CHECK(v2d__gfx_state_set_scissor(&st, 0, 0, 100, 100) == 1);
    CHECK(v2d__gfx_state_set_scissor(&st, 0, 0, 100, 100) == 0);

    /* Clear + solid quad through the real batcher and submit path. */
    gxm_mock_reset();
    gxm_mock_register_buffer(g_vmem, sizeof(g_vmem));
    gxm_mock_register_buffer(g_ib, sizeof(g_ib));
    gxm_mock_register_buffer(g_clear_geom, sizeof(g_clear_geom));

    memset(g_clear_geom, 0, sizeof(g_clear_geom));
    V2dBatch batch;
    v2d_batch_init(&batch, g_vmem, sizeof(g_vmem), g_cmem, sizeof(g_cmem), 960, 544);
    v2d_batch_clear(&batch, 0.125f, 0.375f, 0.625f, 1.0f);
    CHECK(v2d_batch_add_quad(&batch, 380.0f, 200.0f, 200.0f, 150.0f, 0xFF0000FFu) == 0);
    v2d_batch_flush(&batch);
    CHECK(v2d_batch_command_count(&batch) == 2u);

    v2d__gfx_state_reset(&st);
    v2d__gfx_state_apply_scene(&st, ctx, 960, 544);
    V2dGfxStats stats;
    memset(&stats, 0, sizeof(stats));
    v2d__gfx_submit(ctx, &st, g_vmem, v2d_batch_commands(&batch),
                    v2d_batch_command_count(&batch), g_ib, g_clear_geom,
                    g_clear_geom + 64, 960, 544, &stats);

    CHECK(gxm_mock_error_count() == 0);
    CHECK(stats.commands == 2u);
    CHECK(stats.draw_calls == 2u);
    CHECK(stats.vertices == 7u);
    CHECK(stats.frames == 1u);
    CHECK(gxm_mock_draw_count() == 2);

    uint32_t index_count = 0;
    const void *index_data = NULL;
    const void *stream = NULL;
    CHECK(gxm_mock_draw_info(0, &index_count, &index_data, &stream));
    CHECK(index_count == 3u);
    CHECK(index_data == g_clear_geom + 64);
    CHECK(stream == g_clear_geom);
    CHECK(gxm_mock_draw_info(1, &index_count, &index_data, &stream));
    CHECK(index_count == 6u);
    CHECK(index_data == g_ib);
    CHECK(stream == g_vmem);

    float uni[4];
    CHECK(gxm_mock_last_clear_uniform(uni));
    CHECK(uni[0] == 0.125f && uni[1] == 0.375f && uni[2] == 0.625f && uni[3] == 1.0f);
    CHECK(gxm_mock_last_screen_uniform(uni));
    CHECK(fabs(uni[0] - 2.0f / 960.0f) < 1e-6f);
    CHECK(fabs(uni[1] + 2.0f / 544.0f) < 1e-6f);
    CHECK(uni[2] == -1.0f && uni[3] == 1.0f);

    /* Two consecutive RUN commands with the same program: one program set. */
    v2d__gfx_state_reset(&st);
    V2dDrawCmd two[2];
    memset(two, 0, sizeof(two));
    for (int i = 0; i < 2; i++) {
        two[i].kind = V2D_CMD_RUN;
        two[i].program = V2D_PROG_SOLID;
        two[i].blend = V2D_BLEND_NORMAL;
        two[i].first_vertex = (uint32_t)(i * 4);
        two[i].vertex_count = 4;
        two[i].quad_count = 1;
    }
    int vp0 = gxm_mock_vp_set_calls();
    int fp0 = gxm_mock_fp_set_calls();
    int draws0 = gxm_mock_draw_count();
    v2d__gfx_submit(ctx, &st, g_vmem, two, 2, g_ib, g_clear_geom, g_clear_geom + 64,
                    960, 544, &stats);
    CHECK(gxm_mock_vp_set_calls() == vp0 + 1);
    CHECK(gxm_mock_fp_set_calls() == fp0 + 1);
    CHECK(gxm_mock_draw_count() == draws0 + 2);

    /* Scissor command sequence through submit: two helper draws + stencil state. */
    gxm_mock_reset();
    gxm_mock_register_buffer(g_vmem, sizeof(g_vmem));
    gxm_mock_register_buffer(g_ib, sizeof(g_ib));
    gxm_mock_register_buffer(g_clear_geom, sizeof(g_clear_geom));

    V2dBatch sbatch;
    v2d_batch_init(&sbatch, g_vmem, sizeof(g_vmem), g_cmem, sizeof(g_cmem), 960, 544);
    CHECK(v2d_batch_add_quad(&sbatch, 0, 0, 10, 10, 0xFFFFFFFFu) == 0);
    v2d_batch_set_scissor(&sbatch, 200, 100, 300, 200);
    CHECK(v2d_batch_add_quad(&sbatch, 0, 0, 10, 10, 0xFFFFFFFFu) == 0);
    v2d_batch_clear_scissor(&sbatch);
    CHECK(v2d_batch_add_quad(&sbatch, 0, 0, 10, 10, 0xFFFFFFFFu) == 0);
    v2d_batch_flush(&sbatch);
    CHECK(v2d_batch_command_count(&sbatch) == 5u);
    const V2dDrawCmd *scmds = v2d_batch_commands(&sbatch);
    CHECK(scmds[0].kind == V2D_CMD_RUN);
    CHECK(scmds[1].kind == V2D_CMD_SCISSOR_SET);
    CHECK(scmds[1].u.scissor[0] == 200 && scmds[1].u.scissor[1] == 100);
    CHECK(scmds[1].u.scissor[2] == 300 && scmds[1].u.scissor[3] == 200);
    CHECK(scmds[1].first_vertex == 4u && scmds[1].vertex_count == 8u);
    CHECK(scmds[2].kind == V2D_CMD_RUN);
    CHECK(scmds[3].kind == V2D_CMD_SCISSOR_OFF);
    CHECK(scmds[4].kind == V2D_CMD_RUN);

    v2d__gfx_state_reset(&st);
    v2d__gfx_state_apply_scene(&st, ctx, 960, 544);
    V2dGfxStats sstats;
    memset(&sstats, 0, sizeof(sstats));
    v2d__gfx_submit(ctx, &st, g_vmem, scmds, 5, g_ib, g_clear_geom, g_clear_geom + 64,
                    960, 544, &sstats);
    CHECK(gxm_mock_error_count() == 0);
    CHECK(sstats.commands == 5u);
    CHECK(sstats.draw_calls == 5u);
    CHECK(sstats.vertices == 20u);
    CHECK(gxm_mock_draw_count() == 5);
    CHECK(gxm_mock_stencil_event_count() == 4);
    int efunc = 0, esf = 0, edf = 0, edp = 0;
    CHECK(gxm_mock_stencil_event(0, &efunc, &esf, &edf, &edp));
    CHECK(efunc == SCE_GXM_STENCIL_FUNC_ALWAYS && esf == SCE_GXM_STENCIL_OP_KEEP);
    CHECK(gxm_mock_stencil_event_ref(0) == 0);
    CHECK(gxm_mock_stencil_event(1, &efunc, &esf, &edf, &edp));
    CHECK(efunc == SCE_GXM_STENCIL_FUNC_ALWAYS && edp == SCE_GXM_STENCIL_OP_REPLACE);
    CHECK(gxm_mock_stencil_event_ref(1) == 0);
    CHECK(gxm_mock_stencil_event(2, &efunc, &esf, &edf, &edp));
    CHECK(efunc == SCE_GXM_STENCIL_FUNC_EQUAL && esf == SCE_GXM_STENCIL_OP_KEEP);
    CHECK(gxm_mock_stencil_event_ref(2) == 1);
    CHECK(gxm_mock_stencil_event(3, &efunc, &esf, &edf, &edp));
    CHECK(efunc == SCE_GXM_STENCIL_FUNC_ALWAYS && esf == SCE_GXM_STENCIL_OP_KEEP);
    CHECK(gxm_mock_stencil_event_ref(3) == 1);
    CHECK(gxm_mock_stencil_ref_calls() == 2);
    CHECK(gxm_mock_stencil_ref_value() == 1u);
    CHECK(gxm_mock_cull_calls() == 1);
    CHECK(gxm_mock_depth_write_calls() == 2);
    CHECK(gxm_mock_depth_func_calls() == 2);

    /* Textured run: rgba program, texture registry and sampler state cache. */
    v2d__gfx_textures_init();
    static uint8_t texmem[4096];
    gxm_mock_reset();
    gxm_mock_register_buffer(g_vmem, sizeof(g_vmem));
    gxm_mock_register_buffer(g_ib, sizeof(g_ib));
    gxm_mock_register_buffer(g_clear_geom, sizeof(g_clear_geom));

    uint32_t th = v2d__gfx_texture_create(texmem, 32, 32, 6, 1, 0, 0, sizeof(texmem));
    CHECK(th != 0u);
    CHECK(gxm_mock_texture_swizzled_count() == 1);
    CHECK(gxm_mock_texture_validate_calls() == 1);
    CHECK(gxm_mock_texture_min_filter() == SCE_GXM_TEXTURE_FILTER_LINEAR);
    CHECK(gxm_mock_texture_mag_filter() == SCE_GXM_TEXTURE_FILTER_LINEAR);
    CHECK(gxm_mock_texture_mip_filter() == SCE_GXM_TEXTURE_MIP_FILTER_ENABLED);
    CHECK(gxm_mock_texture_u_addr() == SCE_GXM_TEXTURE_ADDR_REPEAT);
    CHECK(gxm_mock_texture_v_addr() == SCE_GXM_TEXTURE_ADDR_REPEAT);
    const V2dGfxTexture *entry = v2d__gfx_texture_lookup(th);
    CHECK(entry && entry->width == 32 && entry->height == 32 && entry->mips == 6);
    CHECK(v2d__gfx_texture_is_valid(th));
    CHECK(!v2d__gfx_texture_is_valid(0u));
    CHECK(!v2d__gfx_texture_is_valid(th + 0x10000u));

    V2dBatch tbatch;
    v2d_batch_init(&tbatch, g_vmem, sizeof(g_vmem), g_cmem, sizeof(g_cmem), 960, 544);
    v2d_batch_set_state(&tbatch, V2D_PROG_RGBA, V2D_BLEND_NORMAL);
    v2d_batch_set_texture(&tbatch, th);
    CHECK(v2d_batch_add_quad(&tbatch, 0, 0, 10, 10, 0xFFFFFFFFu) == 0);
    CHECK(v2d_batch_add_quad(&tbatch, 20, 0, 10, 10, 0xFFFFFFFFu) == 0);
    v2d_batch_flush(&tbatch);
    CHECK(v2d_batch_command_count(&tbatch) == 1u);
    CHECK(v2d_batch_commands(&tbatch)[0].quad_count == 2u);
    CHECK(v2d_batch_commands(&tbatch)[0].u.run.texture == th);

    v2d__gfx_state_reset(&st);
    v2d__gfx_state_apply_scene(&st, ctx, 960, 544);
    V2dGfxStats tstats;
    memset(&tstats, 0, sizeof(tstats));
    v2d__gfx_submit(ctx, &st, g_vmem, v2d_batch_commands(&tbatch), 1, g_ib, g_clear_geom,
                    g_clear_geom + 64, 960, 544, &tstats);
    CHECK(gxm_mock_error_count() == 0);
    CHECK(tstats.draw_calls == 1u && tstats.vertices == 8u);
    CHECK(gxm_mock_texture_bind_calls() == 1);

    /* Same state/texture on a later submit: state cache does not re-bind. */
    v2d__gfx_submit(ctx, &st, g_vmem, v2d_batch_commands(&tbatch), 1, g_ib, g_clear_geom,
                    g_clear_geom + 64, 960, 544, &tstats);
    CHECK(gxm_mock_texture_bind_calls() == 1);

    /* Filter/wrap changes update the descriptor and bump the epoch: next draw rebinds. */
    CHECK(v2d__gfx_texture_set_filter(th, TEXTURE_FILTER_POINT) == 0);
    CHECK(gxm_mock_texture_min_filter() == SCE_GXM_TEXTURE_FILTER_POINT);
    CHECK(gxm_mock_texture_mag_filter() == SCE_GXM_TEXTURE_FILTER_POINT);
    CHECK(gxm_mock_texture_mip_filter() == SCE_GXM_TEXTURE_MIP_FILTER_DISABLED);
    v2d__gfx_submit(ctx, &st, g_vmem, v2d_batch_commands(&tbatch), 1, g_ib, g_clear_geom,
                    g_clear_geom + 64, 960, 544, &tstats);
    CHECK(gxm_mock_texture_bind_calls() == 2);
    CHECK(v2d__gfx_texture_set_filter(th, TEXTURE_FILTER_TRILINEAR) == 0);
    CHECK(gxm_mock_texture_mip_filter() == SCE_GXM_TEXTURE_MIP_FILTER_ENABLED);
    CHECK(v2d__gfx_texture_set_filter(th, TEXTURE_FILTER_BILINEAR) == 0);
    CHECK(gxm_mock_texture_mip_filter() == SCE_GXM_TEXTURE_MIP_FILTER_DISABLED);
    CHECK(v2d__gfx_texture_set_wrap(th, TEXTURE_WRAP_MIRROR_CLAMP) == 0);
    CHECK(gxm_mock_texture_u_addr() == SCE_GXM_TEXTURE_ADDR_MIRROR_CLAMP);
    CHECK(gxm_mock_texture_v_addr() == SCE_GXM_TEXTURE_ADDR_MIRROR_CLAMP);

    /* Linear NPOT texture. */
    uint32_t th2 = v2d__gfx_texture_create(texmem + 1024, 40, 24, 1, 0, 0, 0, 4096);
    CHECK(th2 != 0u);
    CHECK(gxm_mock_texture_linear_count() == 1);

    /* Release: handle is dead immediately; stale draws are skipped and logged once. */
    void *rdata = NULL;
    int rpool = -1;
    uint32_t rslot = 0;
    CHECK(v2d__gfx_texture_release(th, &rdata, &rpool, &rslot) == 0);
    CHECK(rdata == texmem && rpool == 0);
    CHECK(!v2d__gfx_texture_is_valid(th));
    int draws_before = gxm_mock_draw_count();
    int binds_before = gxm_mock_texture_bind_calls();
    tstats.stale_texture_logged = 0;
    v2d__gfx_submit(ctx, &st, g_vmem, v2d_batch_commands(&tbatch), 1, g_ib, g_clear_geom,
                    g_clear_geom + 64, 960, 544, &tstats);
    CHECK(gxm_mock_draw_count() == draws_before);
    CHECK(gxm_mock_texture_bind_calls() == binds_before);
    CHECK(tstats.stale_texture_logged == th);
    v2d__gfx_texture_retire(rslot);

    /* Reusing the slot produces a different generation handle. */
    uint32_t th3 = v2d__gfx_texture_create(texmem + 2048, 8, 8, 4, 1, 0, 0, 1024);
    CHECK(th3 != 0u && th3 != th);
    CHECK(!v2d__gfx_texture_is_valid(th));
    CHECK(v2d__gfx_texture_is_valid(th3));

    V2dGfxTextureStats tstx;
    v2d__gfx_texture_stats(&tstx);
    CHECK(tstx.live == 2u); /* th2 and th3 */

    s_free_hooks = 0;
    v2d__gfx_textures_shutdown(texture_free_hook, &s_free_hooks);
    CHECK(s_free_hooks == 2);
    v2d__gfx_texture_stats(&tstx);
    CHECK(tstx.live == 0u && tstx.bytes == 0u);
    CHECK(gxm_mock_error_count() == 0);

    v2d__gfx_programs_shutdown(patcher);
    CHECK(gxm_mock_error_count() == 0);

    if (s_failures) {
        fprintf(stderr, "test_gxm_mock: %d failure(s)\n", s_failures);
        return 1;
    }
    printf("test_gxm_mock: ok\n");
    return 0;
}
