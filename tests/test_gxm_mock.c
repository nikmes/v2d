#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "v2d_batch.h"
#include "v2d_gfx.h"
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
    };

    CHECK(v2d__gfx_programs_init(patcher, &shaders) == 0);
    CHECK(gxm_mock_error_count() == 0);
    CHECK(gxm_mock_vp_count() == 2);
    CHECK(gxm_mock_fragment_programs_without_blend() == 2);
    CHECK(gxm_mock_fragment_programs_with_blend() == 1);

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
    CHECK(solid && solid_none && clear);
    CHECK(solid->u_screen != NULL);
    CHECK(clear->u_clear_color != NULL);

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

    v2d__gfx_programs_shutdown(patcher);
    CHECK(gxm_mock_error_count() == 0);

    if (s_failures) {
        fprintf(stderr, "test_gxm_mock: %d failure(s)\n", s_failures);
        return 1;
    }
    printf("test_gxm_mock: ok\n");
    return 0;
}
