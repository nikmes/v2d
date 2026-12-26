#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "raylib.h"
#include "v2d.h"
#include "v2d_batch.h"
#include "v2d_gfx.h"
#include "v2d_gfx_rt.h"
#include "v2d_gfx_scene.h"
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

static const uint32_t g_quad_v[4] = { 0x56u, 2, 3, 4 };
static const uint32_t g_solid_f[4] = { 5, 6, 7, 8 };
static const uint32_t g_clear_v[4] = { 9, 10, 11, 12 };
static const uint32_t g_clear_f[4] = { 13, 14, 15, 16 };
static const uint32_t g_rgba_f[4] = { 17, 18, 19, 20 };
static const uint32_t g_mask_f[4] = { 21, 22, 23, 24 };
static const uint32_t g_effect_f[4] = { 25, 26, 27, 28 };
static const uint32_t g_transition_f[4] = { 29, 30, 31, 32 };
static const uint32_t g_grade_f[4] = { 33, 34, 35, 36 };

static int s_free_hooks;
static void texture_free_hook(void *ctx, void *data, int pool, uint32_t slot)
{
    (void)data;
    (void)pool;
    (void)slot;
    (*(int *)ctx)++;
}

static int s_rt_frees;
static int s_rt_free_pools[8];
static void rt_free_hook(void *ctx, void *mem, int pool)
{
    (void)ctx;
    if (s_rt_frees < 8) s_rt_free_pools[s_rt_frees] = pool;
    s_rt_frees++;
    (void)mem;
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
        .mask_f = (const SceGxmProgram *)(const void *)g_mask_f,
        .effect_f = (const SceGxmProgram *)(const void *)g_effect_f,
        .transition_f = (const SceGxmProgram *)(const void *)g_transition_f,
        .grade_f = (const SceGxmProgram *)(const void *)g_grade_f,
    };

    CHECK(v2d__gfx_programs_init(patcher, &shaders) == 0);
    CHECK(gxm_mock_error_count() == 0);
    CHECK(gxm_mock_vp_count() == 2);
    CHECK(gxm_mock_fragment_programs_without_blend() == 7);
    CHECK(gxm_mock_fragment_programs_with_blend() == 30);
    CHECK(gxm_mock_fp_count() == 37);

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
    const V2dGfxProgram *mask = v2d__gfx_program_get(V2D_PROG_MASK, V2D_BLEND_NORMAL);
    const V2dGfxProgram *mask_none = v2d__gfx_program_get(V2D_PROG_MASK, V2D_BLEND_NONE);
    const V2dGfxProgram *effect = v2d__gfx_program_get(V2D_PROG_EFFECT, V2D_BLEND_NORMAL);
    const V2dGfxProgram *effect_none = v2d__gfx_program_get(V2D_PROG_EFFECT, V2D_BLEND_NONE);
    const V2dGfxProgram *trans = v2d__gfx_program_get(V2D_PROG_TRANSITION, V2D_BLEND_NORMAL);
    const V2dGfxProgram *trans_none = v2d__gfx_program_get(V2D_PROG_TRANSITION, V2D_BLEND_NONE);
    const V2dGfxProgram *grade = v2d__gfx_program_get(V2D_PROG_GRADE, V2D_BLEND_NORMAL);
    const V2dGfxProgram *grade_none = v2d__gfx_program_get(V2D_PROG_GRADE, V2D_BLEND_NONE);
    CHECK(solid && solid_none && clear && rgba && rgba_none && mask && mask_none &&
          effect && effect_none && trans && trans_none && grade && grade_none);
    CHECK(solid->u_screen != NULL);
    CHECK(clear->u_clear_color != NULL);
    CHECK(rgba->u_screen != NULL && rgba->u_tex != NULL);
    CHECK(mask->u_screen != NULL && mask->u_tex != NULL);
    CHECK(effect->u_screen != NULL && effect->u_tex != NULL && effect->u_effect != NULL &&
          effect->u_tex_size != NULL);
    CHECK(mask->fp != rgba->fp && mask->fp != solid->fp);
    CHECK(effect->fp != rgba->fp && effect->fp != mask->fp && effect->fp != solid->fp);
    CHECK(effect->u_effect->container == 14 && effect->u_tex_size->container == 14);
    CHECK(trans->u_screen != NULL && trans->u_tex != NULL && trans->u_tex2 != NULL &&
          trans->u_transition != NULL && trans->u_tex_size != NULL);
    CHECK(trans->u_tex->resource == 0 && trans->u_tex2->resource == 1);
    CHECK(trans->u_transition->container == 14 && trans->u_tex_size->container == 14);
    CHECK(grade->u_screen != NULL && grade->u_tex != NULL && grade->u_grade != NULL);
    CHECK(grade->u_grade->container == 14);
    CHECK(trans->fp != effect->fp && grade->fp != effect->fp && grade->fp != trans->fp);

    /* Blend-info mapping per fragment program. */
    {
        struct { int blend; int csrc; int cdst; int asrc; int adst; int cfunc; int afunc; } expect[5] = {
            { V2D_BLEND_ALPHA, SCE_GXM_BLEND_FACTOR_ONE, SCE_GXM_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
              SCE_GXM_BLEND_FACTOR_ONE, SCE_GXM_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
              SCE_GXM_BLEND_FUNC_ADD, SCE_GXM_BLEND_FUNC_ADD },
            { V2D_BLEND_ADDITIVE, SCE_GXM_BLEND_FACTOR_ONE, SCE_GXM_BLEND_FACTOR_ONE,
              SCE_GXM_BLEND_FACTOR_ONE, SCE_GXM_BLEND_FACTOR_ONE,
              SCE_GXM_BLEND_FUNC_ADD, SCE_GXM_BLEND_FUNC_ADD },
            { V2D_BLEND_MULTIPLIED, SCE_GXM_BLEND_FACTOR_DST_COLOR, SCE_GXM_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
              SCE_GXM_BLEND_FACTOR_DST_ALPHA, SCE_GXM_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
              SCE_GXM_BLEND_FUNC_ADD, SCE_GXM_BLEND_FUNC_ADD },
            { V2D_BLEND_ADD_COLORS, SCE_GXM_BLEND_FACTOR_ONE, SCE_GXM_BLEND_FACTOR_ONE,
              SCE_GXM_BLEND_FACTOR_ONE, SCE_GXM_BLEND_FACTOR_ONE,
              SCE_GXM_BLEND_FUNC_ADD, SCE_GXM_BLEND_FUNC_ADD },
            { V2D_BLEND_SUBTRACT_COLORS, SCE_GXM_BLEND_FACTOR_ONE, SCE_GXM_BLEND_FACTOR_ONE,
              SCE_GXM_BLEND_FACTOR_ONE, SCE_GXM_BLEND_FACTOR_ONE,
              SCE_GXM_BLEND_FUNC_SUBTRACT, SCE_GXM_BLEND_FUNC_ADD },
        };
        const void *fps[V2D_BLEND_COUNT];
        CHECK(gxm_mock_fp_blend(v2d__gfx_program_get(V2D_PROG_SOLID, V2D_BLEND_NONE)->fp,
                                NULL, NULL, NULL, NULL, NULL, NULL, NULL) == 0);
        for (int i = 0; i < 5; i++) {
            const V2dGfxProgram *ps = v2d__gfx_program_get(V2D_PROG_SOLID, (uint8_t)expect[i].blend);
            const V2dGfxProgram *pr = v2d__gfx_program_get(V2D_PROG_RGBA, (uint8_t)expect[i].blend);
            const V2dGfxProgram *pm = v2d__gfx_program_get(V2D_PROG_MASK, (uint8_t)expect[i].blend);
            const V2dGfxProgram *pe = v2d__gfx_program_get(V2D_PROG_EFFECT, (uint8_t)expect[i].blend);
            const V2dGfxProgram *pt = v2d__gfx_program_get(V2D_PROG_TRANSITION, (uint8_t)expect[i].blend);
            const V2dGfxProgram *pg = v2d__gfx_program_get(V2D_PROG_GRADE, (uint8_t)expect[i].blend);
            CHECK(ps && pr && pm && pe && pt && pg);
            CHECK(ps->fp != pr->fp);
            for (int j = 0; j < i; j++) CHECK(ps->fp != fps[j]);
            fps[i] = ps->fp;
            for (int which = 0; which < 6; which++) {
                const void *fp = which == 0 ? (const void *)ps->fp
                                            : (which == 1 ? (const void *)pr->fp
                                                          : (which == 2 ? (const void *)pm->fp
                                                                        : (which == 3 ? (const void *)pe->fp
                                                                                      : (which == 4 ? (const void *)pt->fp
                                                                                                    : (const void *)pg->fp))));
                int mask = 0, cfunc = 0, afunc = 0, csrc = 0, cdst = 0, asrc = 0, adst = 0;
                CHECK(gxm_mock_fp_blend(fp, &mask, &cfunc, &afunc, &csrc, &cdst, &asrc, &adst) == 1);
                CHECK(mask == SCE_GXM_COLOR_MASK_ALL);
                CHECK(cfunc == expect[i].cfunc && afunc == expect[i].afunc);
                CHECK(csrc == expect[i].csrc && cdst == expect[i].cdst);
                CHECK(asrc == expect[i].asrc && adst == expect[i].adst);
            }
        }
    }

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
                    g_clear_geom + 64, 960, 544, NULL, &stats);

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
                    960, 544, NULL, &stats);
    CHECK(gxm_mock_vp_set_calls() == vp0 + 1);
    CHECK(gxm_mock_fp_set_calls() == fp0 + 1);
    CHECK(gxm_mock_draw_count() == draws0 + 2);

    /* Each blend selects its own fragment program on submit. */
    for (int b = V2D_BLEND_NONE; b < V2D_BLEND_COUNT; b++) {
        v2d__gfx_state_reset(&st);
        V2dDrawCmd one;
        memset(&one, 0, sizeof(one));
        one.kind = V2D_CMD_RUN;
        one.program = V2D_PROG_SOLID;
        one.blend = (uint8_t)b;
        one.first_vertex = 0;
        one.vertex_count = 4;
        one.quad_count = 1;
        v2d__gfx_submit(ctx, &st, g_vmem, &one, 1, g_ib, g_clear_geom, g_clear_geom + 64,
                        960, 544, NULL, &stats);
        const V2dGfxProgram *want = v2d__gfx_program_get(V2D_PROG_SOLID, (uint8_t)b);
        CHECK(want != NULL);
        CHECK(gxm_mock_current_fp() == (const void *)want->fp);
    }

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
                    960, 544, NULL, &sstats);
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
                    g_clear_geom + 64, 960, 544, NULL, &tstats);
    CHECK(gxm_mock_error_count() == 0);
    CHECK(tstats.draw_calls == 1u && tstats.vertices == 8u);
    CHECK(gxm_mock_texture_bind_calls() == 1);

    /* Same state/texture on a later submit: state cache does not re-bind. */
    v2d__gfx_submit(ctx, &st, g_vmem, v2d_batch_commands(&tbatch), 1, g_ib, g_clear_geom,
                    g_clear_geom + 64, 960, 544, NULL, &tstats);
    CHECK(gxm_mock_texture_bind_calls() == 1);

    /* Filter/wrap changes update the descriptor and bump the epoch: next draw rebinds. */
    CHECK(v2d__gfx_texture_set_filter(th, TEXTURE_FILTER_POINT) == 0);
    CHECK(gxm_mock_texture_min_filter() == SCE_GXM_TEXTURE_FILTER_POINT);
    CHECK(gxm_mock_texture_mag_filter() == SCE_GXM_TEXTURE_FILTER_POINT);
    CHECK(gxm_mock_texture_mip_filter() == SCE_GXM_TEXTURE_MIP_FILTER_DISABLED);
    v2d__gfx_submit(ctx, &st, g_vmem, v2d_batch_commands(&tbatch), 1, g_ib, g_clear_geom,
                    g_clear_geom + 64, 960, 544, NULL, &tstats);
    CHECK(gxm_mock_texture_bind_calls() == 2);
    CHECK(v2d__gfx_texture_set_filter(th, TEXTURE_FILTER_TRILINEAR) == 0);
    CHECK(gxm_mock_texture_mip_filter() == SCE_GXM_TEXTURE_MIP_FILTER_ENABLED);
    CHECK(v2d__gfx_texture_set_filter(th, TEXTURE_FILTER_BILINEAR) == 0);
    CHECK(gxm_mock_texture_mip_filter() == SCE_GXM_TEXTURE_MIP_FILTER_DISABLED);
    CHECK(v2d__gfx_texture_set_wrap(th, TEXTURE_WRAP_MIRROR_CLAMP) == 0);
    CHECK(gxm_mock_texture_u_addr() == SCE_GXM_TEXTURE_ADDR_MIRROR_CLAMP);
    CHECK(gxm_mock_texture_v_addr() == SCE_GXM_TEXTURE_ADDR_MIRROR_CLAMP);

    /* A8 glyph atlas texture: U8_R111, linear, POINT/CLAMP, then a mask run. */
    static uint8_t a8mem[64 * 64];
    uint32_t a8 = v2d__gfx_texture_create(a8mem, 64, 64, 1, 0, 1, 0, sizeof(a8mem));
    CHECK(a8 != 0u);
    CHECK(gxm_mock_last_texture_format() == SCE_GXM_TEXTURE_FORMAT_U8_R111);
    CHECK(v2d__gfx_texture_set_filter(a8, TEXTURE_FILTER_POINT) == 0);
    CHECK(v2d__gfx_texture_set_wrap(a8, TEXTURE_WRAP_CLAMP) == 0);
    CHECK(gxm_mock_texture_min_filter() == SCE_GXM_TEXTURE_FILTER_POINT);
    CHECK(gxm_mock_texture_mag_filter() == SCE_GXM_TEXTURE_FILTER_POINT);
    CHECK(gxm_mock_texture_u_addr() == SCE_GXM_TEXTURE_ADDR_CLAMP);
    static uint8_t m_vmem[4096];
    static uint8_t m_cmem[1024];
    gxm_mock_register_buffer(m_vmem, sizeof(m_vmem));
    V2dBatch mbatch;
    v2d_batch_init(&mbatch, m_vmem, sizeof(m_vmem), m_cmem, sizeof(m_cmem), 960, 544);
    v2d_batch_set_state(&mbatch, V2D_PROG_MASK, V2D_BLEND_NORMAL);
    v2d_batch_set_texture(&mbatch, a8);
    CHECK(v2d_batch_add_quad(&mbatch, 0, 0, 10, 10, 0xFFFFFFFFu) == 0);
    v2d_batch_flush(&mbatch);
    CHECK(v2d_batch_command_count(&mbatch) == 1u);
    CHECK(v2d_batch_commands(&mbatch)[0].program == V2D_PROG_MASK);
    CHECK(v2d_batch_commands(&mbatch)[0].u.run.texture == a8);
    int binds = gxm_mock_texture_bind_calls();
    v2d__gfx_state_reset(&st);
    v2d__gfx_state_apply_scene(&st, ctx, 960, 544);
    V2dGfxStats mstats;
    memset(&mstats, 0, sizeof(mstats));
    v2d__gfx_submit(ctx, &st, m_vmem, v2d_batch_commands(&mbatch), 1, g_ib, g_clear_geom,
                    g_clear_geom + 64, 960, 544, NULL, &mstats);
    CHECK(gxm_mock_error_count() == 0);
    CHECK(mstats.draw_calls == 1u && mstats.vertices == 4u);
    CHECK(gxm_mock_texture_bind_calls() == binds + 1);
    CHECK(gxm_mock_current_fp() == (const void *)mask->fp);

    /* Effect run: fragment uniforms (uEffect, uTexSize), texture bind and draw. */
    {
        V2dBatch ebatch;
        v2d_batch_init(&ebatch, m_vmem, sizeof(m_vmem), m_cmem, sizeof(m_cmem), 960, 544);
        v2d_batch_set_effect(&ebatch, V2D_EFFECT_SCANLINES, 0.5f, 1.25f);
        v2d_batch_set_state(&ebatch, V2D_PROG_EFFECT, V2D_BLEND_NORMAL);
        v2d_batch_set_texture(&ebatch, th);
        CHECK(v2d_batch_add_quad(&ebatch, 10, 20, 40, 30, 0xFFFFFFFFu) == 0);
        v2d_batch_flush(&ebatch);
        CHECK(v2d_batch_command_count(&ebatch) == 1u);
        const V2dDrawCmd *ecmd = v2d_batch_commands(&ebatch);
        CHECK(ecmd[0].kind == V2D_CMD_RUN && ecmd[0].program == V2D_PROG_EFFECT);
        CHECK(ecmd[0].u.run.texture == th);
        CHECK(ecmd[0].u.run.effect == V2D_EFFECT_SCANLINES);
        CHECK(ecmd[0].u.run.strength == 0.5f && ecmd[0].u.run.time == 1.25f);
        int ebinds = gxm_mock_texture_bind_calls();
        int edraws = gxm_mock_draw_count();
        v2d__gfx_state_reset(&st);
        v2d__gfx_state_apply_scene(&st, ctx, 960, 544);
        V2dGfxStats estats;
        memset(&estats, 0, sizeof(estats));
        v2d__gfx_submit(ctx, &st, m_vmem, ecmd, 1, g_ib, g_clear_geom, g_clear_geom + 64,
                        960, 544, NULL, &estats);
        CHECK(gxm_mock_error_count() == 0);
        CHECK(estats.draw_calls == 1u && estats.vertices == 4u);
        CHECK(gxm_mock_draw_count() == edraws + 1);
        CHECK(gxm_mock_texture_bind_calls() == ebinds + 1);
        CHECK(gxm_mock_current_fp() == (const void *)effect->fp);
        float eu[4];
        CHECK(gxm_mock_last_effect_uniform(eu));
        CHECK(eu[0] == 1.0f && eu[1] == 0.5f && eu[2] == 1.25f && eu[3] == 0.0f);
        float es[4];
        CHECK(gxm_mock_last_tex_size_uniform(es));
        CHECK(es[0] == 32.0f && es[1] == 32.0f && es[2] == 0.0f && es[3] == 0.0f);
    }
    /* Transition run: two texture units, uTransition/uTexSize, kind in reserved. */
    {
        V2dBatch xbatch;
        v2d_batch_init(&xbatch, m_vmem, sizeof(m_vmem), m_cmem, sizeof(m_cmem), 960, 544);
        v2d_batch_set_transition(&xbatch, V2D_TRANSITION_FADE, 0.5f, 1.25f);
        v2d_batch_set_state(&xbatch, V2D_PROG_TRANSITION, V2D_BLEND_NORMAL);
        v2d_batch_set_texture(&xbatch, th);
        v2d_batch_set_texture2(&xbatch, a8);
        CHECK(v2d_batch_add_quad(&xbatch, 10, 20, 40, 30, 0xFFFFFFFFu) == 0);
        v2d_batch_flush(&xbatch);
        CHECK(v2d_batch_command_count(&xbatch) == 1u);
        const V2dDrawCmd *xcmd = v2d_batch_commands(&xbatch);
        CHECK(xcmd[0].kind == V2D_CMD_RUN && xcmd[0].program == V2D_PROG_TRANSITION);
        CHECK(xcmd[0].reserved == V2D_TRANSITION_FADE);
        CHECK(xcmd[0].u.trans.texture == th && xcmd[0].u.trans.texture2 == a8);
        CHECK(xcmd[0].u.trans.progress == 0.5f && xcmd[0].u.trans.time == 1.25f);
        int xbinds = gxm_mock_texture_bind_calls();
        int xbinds2 = gxm_mock_texture2_bind_calls();
        int xdraws = gxm_mock_draw_count();
        v2d__gfx_state_reset(&st);
        v2d__gfx_state_apply_scene(&st, ctx, 960, 544);
        V2dGfxStats xstats;
        memset(&xstats, 0, sizeof(xstats));
        v2d__gfx_submit(ctx, &st, m_vmem, xcmd, 1, g_ib, g_clear_geom, g_clear_geom + 64,
                        960, 544, NULL, &xstats);
        CHECK(gxm_mock_error_count() == 0);
        CHECK(xstats.draw_calls == 1u && xstats.vertices == 4u);
        CHECK(gxm_mock_draw_count() == xdraws + 1);
        CHECK(gxm_mock_texture_bind_calls() == xbinds + 1);
        CHECK(gxm_mock_texture2_bind_calls() == xbinds2 + 1);
        CHECK(gxm_mock_current_fp() == (const void *)trans->fp);
        float xu[4];
        CHECK(gxm_mock_last_transition_uniform(xu));
        CHECK(xu[0] == 1.0f && xu[1] == 0.5f && xu[2] == 1.25f && xu[3] == 0.0f);
        float xs[4];
        CHECK(gxm_mock_last_tex_size_uniform(xs));
        CHECK(xs[0] == 32.0f && xs[1] == 32.0f && xs[2] == 0.0f && xs[3] == 0.0f);
        /* Same state re-submit: both texture units stay cached. */
        v2d__gfx_submit(ctx, &st, m_vmem, xcmd, 1, g_ib, g_clear_geom, g_clear_geom + 64,
                        960, 544, NULL, &xstats);
        CHECK(gxm_mock_texture_bind_calls() == xbinds + 1);
        CHECK(gxm_mock_texture2_bind_calls() == xbinds2 + 1);
    }
    /* Grade run: single texture, uGrade uniform and draw. */
    {
        V2dBatch gbatch;
        v2d_batch_init(&gbatch, m_vmem, sizeof(m_vmem), m_cmem, sizeof(m_cmem), 960, 544);
        v2d_batch_set_grade(&gbatch, 1.5f, 0.8f, 0.5f);
        v2d_batch_set_state(&gbatch, V2D_PROG_GRADE, V2D_BLEND_NORMAL);
        v2d_batch_set_texture(&gbatch, th);
        CHECK(v2d_batch_add_quad(&gbatch, 10, 20, 40, 30, 0xFFFFFFFFu) == 0);
        v2d_batch_flush(&gbatch);
        CHECK(v2d_batch_command_count(&gbatch) == 1u);
        const V2dDrawCmd *gcmd = v2d_batch_commands(&gbatch);
        CHECK(gcmd[0].kind == V2D_CMD_RUN && gcmd[0].program == V2D_PROG_GRADE);
        CHECK(gcmd[0].u.grade.texture == th);
        CHECK(gcmd[0].u.grade.brightness == 1.5f && gcmd[0].u.grade.contrast == 0.8f &&
              gcmd[0].u.grade.saturation == 0.5f);
        int gbinds = gxm_mock_texture_bind_calls();
        int gdraws = gxm_mock_draw_count();
        v2d__gfx_state_reset(&st);
        v2d__gfx_state_apply_scene(&st, ctx, 960, 544);
        V2dGfxStats gstats;
        memset(&gstats, 0, sizeof(gstats));
        v2d__gfx_submit(ctx, &st, m_vmem, gcmd, 1, g_ib, g_clear_geom, g_clear_geom + 64,
                        960, 544, NULL, &gstats);
        CHECK(gxm_mock_error_count() == 0);
        CHECK(gstats.draw_calls == 1u && gstats.vertices == 4u);
        CHECK(gxm_mock_draw_count() == gdraws + 1);
        CHECK(gxm_mock_texture_bind_calls() == gbinds + 1);
        CHECK(gxm_mock_current_fp() == (const void *)grade->fp);
        float gu[4];
        CHECK(gxm_mock_last_grade_uniform(gu));
        CHECK(gu[0] == 1.5f && gu[1] == 0.8f && gu[2] == 0.5f && gu[3] == 0.0f);
    }
    /* S25 custom shader: program create, uniform metadata/upload, second sampler,
     * lazy blend program, stale-slot fallback and deferred retire. */
    {
        static uint8_t custom_fs[64] = { 0x46, 0 };
        static uint8_t custom_vs[64] = { 0x56, 0 };
        static float ubuf[24];
        memset(ubuf, 0, sizeof(ubuf));
        CHECK(v2d__gfx_custom_create(0, NULL, 0, custom_fs, sizeof(custom_fs)) == 0);
        int comps = 0, arr = 0, samp = 0, unit = 0, stage = 0;
        CHECK(v2d__gfx_custom_uniform_info(0, "uTint", &comps, &arr, &samp, &unit, &stage) == 0);
        CHECK(comps == 4 && arr == 1 && samp == 0 && stage == 2);
        CHECK(v2d__gfx_custom_uniform_info(0, "uMat", &comps, &arr, &samp, &unit, &stage) == 0);
        CHECK(comps == 4 && arr == 4);
        CHECK(v2d__gfx_custom_uniform_info(0, "texture1", &comps, &arr, &samp, &unit, &stage) == 0);
        CHECK(samp == 1 && unit == 1);
        CHECK(v2d__gfx_custom_uniform_info(0, "missing", &comps, &arr, &samp, &unit, &stage) < 0);
        CHECK(v2d__gfx_custom_uniform_info(0, "uOffset", &comps, &arr, &samp, &unit, &stage) == 0);
        CHECK(comps == 4 && stage == 1);
        int p0 = 0, s0 = 0;
        v2d__gfx_custom_sampler_flags(0, &p0, &s0);
        CHECK(p0 == 1 && s0 == 1);
        CHECK(v2d__gfx_custom_bind_uniform(0, 0, "uTint") == 0);
        CHECK(v2d__gfx_custom_bind_uniform(0, 1, "uTime") == 0);
        CHECK(v2d__gfx_custom_bind_uniform(0, 2, "uMat") == 0);
        CHECK(v2d__gfx_custom_bind_uniform(0, 3, "texture1") == 0);
        ubuf[0] = 0.25f; ubuf[1] = 0.5f; ubuf[2] = 0.75f; ubuf[3] = 1.0f;
        ubuf[4] = 2.5f;
        for (int i = 0; i < 16; i++) ubuf[8 + i] = (float)(i + 1);
        V2dDrawCmd ccmd;
        memset(&ccmd, 0, sizeof(ccmd));
        ccmd.kind = V2D_CMD_RUN;
        ccmd.program = V2D_PROG_CUSTOM;
        ccmd.blend = V2D_BLEND_NORMAL;
        ccmd.reserved = 0;
        ccmd.first_vertex = 0;
        ccmd.vertex_count = 4;
        ccmd.quad_count = 1;
        ccmd.u.custom.texture = th;
        ccmd.u.custom.texture2 = a8;
        ccmd.u.custom.uniform_offset = 0;
        ccmd.u.custom.uniform_count = 24;
        v2d__gfx_state_reset(&st);
        v2d__gfx_state_apply_scene(&st, ctx, 960, 544);
        V2dGfxStats cstats;
        memset(&cstats, 0, sizeof(cstats));
        int cbinds = gxm_mock_texture_bind_calls();
        int cbinds2 = gxm_mock_texture2_bind_calls();
        int cdraws = gxm_mock_draw_count();
        v2d__gfx_submit(ctx, &st, m_vmem, &ccmd, 1, g_ib, g_clear_geom, g_clear_geom + 64,
                        960, 544, ubuf, &cstats);
        CHECK(gxm_mock_error_count() == 0);
        CHECK(cstats.draw_calls == 1u && cstats.vertices == 4u);
        CHECK(gxm_mock_draw_count() == cdraws + 1);
        CHECK(gxm_mock_texture_bind_calls() == cbinds + 1);
        CHECK(gxm_mock_texture2_bind_calls() == cbinds2 + 1);
        const V2dGfxProgram *cp = v2d__gfx_custom_program_get(0, V2D_BLEND_NORMAL);
        CHECK(cp && cp->fp != NULL && gxm_mock_current_fp() == (const void *)cp->fp);
        float cu[16];
        unsigned int cc = 0;
        CHECK(gxm_mock_custom_uniform("uTint", cu, &cc));
        CHECK(cc == 4 && cu[0] == 0.25f && cu[1] == 0.5f && cu[2] == 0.75f && cu[3] == 1.0f);
        CHECK(gxm_mock_custom_uniform("uTime", cu, &cc));
        CHECK(cc == 1 && cu[0] == 2.5f);
        CHECK(gxm_mock_custom_uniform("uMat", cu, &cc));
        CHECK(cc == 16 && cu[0] == 1.0f && cu[15] == 16.0f);
        /* Same state re-submit: program and both texture units stay cached. */
        v2d__gfx_submit(ctx, &st, m_vmem, &ccmd, 1, g_ib, g_clear_geom, g_clear_geom + 64,
                        960, 544, ubuf, &cstats);
        CHECK(gxm_mock_texture_bind_calls() == cbinds + 1);
        CHECK(gxm_mock_texture2_bind_calls() == cbinds2 + 1);
        /* Stale slot after destroy skips the draw cleanly. */
        v2d__gfx_custom_destroy(0, 50);
        int after_dstroy_draws = gxm_mock_draw_count();
        v2d__gfx_submit(ctx, &st, m_vmem, &ccmd, 1, g_ib, g_clear_geom, g_clear_geom + 64,
                        960, 544, ubuf, &cstats);
        CHECK(gxm_mock_draw_count() == after_dstroy_draws);
        CHECK(gxm_mock_error_count() == 0);
        int fpr = gxm_mock_fp_release_count();
        int unr = gxm_mock_unregister_count();
        v2d__gfx_custom_retire(49);
        CHECK(gxm_mock_fp_release_count() == fpr);
        v2d__gfx_custom_retire(50);
        CHECK(gxm_mock_fp_release_count() == fpr + 1);
        CHECK(gxm_mock_unregister_count() == unr + 1);
        /* Custom vertex program path: registers VP + FS, releases both. */
        CHECK(v2d__gfx_custom_create(1, custom_vs, sizeof(custom_vs), custom_fs,
                                     sizeof(custom_fs)) == 0);
        const V2dGfxProgram *cpv = v2d__gfx_custom_program_get(1, V2D_BLEND_ADDITIVE);
        CHECK(cpv != NULL && cpv->fp != NULL);
        v2d__gfx_custom_destroy(1, 60);
        int vpr = gxm_mock_vp_release_count();
        v2d__gfx_custom_retire(60);
        CHECK(gxm_mock_vp_release_count() == vpr + 1);
        CHECK(gxm_mock_error_count() == 0);
    }

    /* Alternate A8 variant maps to U8_R000. */
    uint32_t a8b = v2d__gfx_texture_create(a8mem, 64, 64, 1, 0, 2, 0, sizeof(a8mem));
    CHECK(a8b != 0u);
    CHECK(gxm_mock_last_texture_format() == SCE_GXM_TEXTURE_FORMAT_U8_R000);

    /* Linear NPOT texture. */
    uint32_t th2 = v2d__gfx_texture_create(texmem + 1024, 40, 24, 1, 0, 0, 0, 4096);
    CHECK(th2 != 0u);
    CHECK(gxm_mock_texture_linear_count() == 3); /* a8, a8b, th2 */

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
    v2d__gfx_state_reset(&st);
    v2d__gfx_state_apply_scene(&st, ctx, 960, 544);
    v2d__gfx_submit(ctx, &st, g_vmem, v2d_batch_commands(&tbatch), 1, g_ib, g_clear_geom,
                    g_clear_geom + 64, 960, 544, NULL, &tstats);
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
    CHECK(tstx.live == 4u); /* th2, th3, a8, a8b */

    s_free_hooks = 0;
    v2d__gfx_textures_shutdown(texture_free_hook, &s_free_hooks);
    CHECK(s_free_hooks == 4);
    v2d__gfx_texture_stats(&tstx);
    CHECK(tstx.live == 0u && tstx.bytes == 0u);
    CHECK(gxm_mock_error_count() == 0);

    /* Render-target registry, surfaces, ownership and deferred destroy. */
    v2d__gfx_textures_init();
    v2d__gfx_rt_init(rt_free_hook, NULL);
    s_rt_frees = 0;
    gxm_mock_reset();

    uint32_t cstride = 0, cbytes = 0, dstride = 0, dbytes = 0;
    v2d__gfx_rt_strides(200, 120, &cstride, &cbytes, &dstride, &dbytes);
    CHECK(cstride == 200 && cbytes == 200u * 120u * 4u);
    CHECK(dstride == 224 && dbytes == 4u * 224u * 128u);
    v2d__gfx_rt_strides(101, 63, &cstride, &cbytes, &dstride, &dbytes);
    CHECK(cstride == 104 && cbytes == 104u * 63u * 4u);
    CHECK(dstride == 128 && dbytes == 4u * 128u * 64u);

    static uint8_t rt_color[128 * 1024];
    static uint8_t rt_depth[128 * 1024];
    uint32_t rth = v2d__gfx_rt_create(200, 120, 2, rt_color, 0, sizeof(rt_color),
                                      rt_depth, 1, sizeof(rt_depth));
    CHECK(rth != 0u);
    CHECK(gxm_mock_rt_create_calls() == 1);
    CHECK(gxm_mock_rt_width() == 200 && gxm_mock_rt_height() == 120);
    CHECK(gxm_mock_rt_scenes() == 2);
    CHECK(gxm_mock_color_width() == 200 && gxm_mock_color_height() == 120);
    CHECK(gxm_mock_color_stride() == 200);
    CHECK(gxm_mock_depth_stride() == 224);
    CHECK(gxm_mock_depth_bg_depth() == 1.0f && gxm_mock_depth_bg_stencil() == 0);
    CHECK(gxm_mock_texture_linear_count() >= 1);
    const V2dGfxRenderTarget *rte = v2d__gfx_rt_lookup(rth);
    CHECK(rte && rte->width == 200 && rte->height == 120 && rte->texture_handle != 0u);
    CHECK(v2d__gfx_rt_is_valid(rth));
    CHECK(v2d__gfx_rt_live_count() == 1u);
    uint32_t rte_tex = rte->texture_handle;
    const V2dGfxTexture *rtex = v2d__gfx_texture_lookup(rte_tex);
    CHECK(rtex && rtex->external && rtex->width == 200 && rtex->height == 120);
    CHECK(rtex->tex.words[0] == 0x54584554u);
    /* Non-owned texture: generic unload is rejected and the slot is not freed. */
    void *dptr = NULL; int dpool = -1; uint32_t dslot = 0;
    CHECK(v2d__gfx_texture_release(rte_tex, &dptr, &dpool, &dslot) == -2);
    CHECK(v2d__gfx_texture_is_valid(rte_tex));

    uint32_t slot = 0;
    CHECK(v2d__gfx_rt_release(rth, &slot) == 0);
    CHECK(!v2d__gfx_rt_is_valid(rth));
    CHECK(!v2d__gfx_texture_is_valid(rte_tex)); /* texture dead immediately with the RT */
    CHECK(v2d__gfx_rt_lookup(rth) == NULL);
    CHECK(v2d__gfx_rt_live_count() == 0u);
    v2d__gfx_rt_destroy_slot(slot);
    CHECK(gxm_mock_rt_destroy_calls() == 1);
    CHECK(s_rt_frees == 2);
    CHECK(s_rt_free_pools[0] == 0 && s_rt_free_pools[1] == 1);

    /* Reusing the slot yields a different generation handle. */
    uint32_t rth2 = v2d__gfx_rt_create(101, 63, 2, rt_color, 0, sizeof(rt_color),
                                       rt_depth, 1, sizeof(rt_depth));
    CHECK(rth2 != 0u && rth2 != rth);
    CHECK(gxm_mock_color_stride() == 104);
    CHECK(gxm_mock_depth_stride() == 128);
    CHECK(!v2d__gfx_rt_is_valid(rth));
    CHECK(v2d__gfx_rt_is_valid(rth2));
    CHECK(v2d__gfx_rt_live_count() == 1u);
    v2d__gfx_rt_shutdown();
    CHECK(gxm_mock_rt_destroy_calls() == 2);
    CHECK(s_rt_frees == 4);
    CHECK(v2d__gfx_rt_live_count() == 0u);
    {
        V2dGfxTextureStats ts;
        v2d__gfx_texture_stats(&ts);
        CHECK(ts.live == 0u);
    }

    /* Scene begin/end wrapper ordering (display -> RT -> display -> RT -> display). */
    gxm_mock_reset();
    SceGxmRenderTarget *disp_fake = (SceGxmRenderTarget *)(uintptr_t)0x701;
    SceGxmRenderTarget *rt_fake = (SceGxmRenderTarget *)(uintptr_t)0x702;
    SceGxmColorSurface cs_d, cs_r;
    SceGxmDepthStencilSurface ds_d, ds_r;
    memset(&cs_d, 0, sizeof(cs_d)); memset(&cs_r, 0, sizeof(cs_r));
    memset(&ds_d, 0, sizeof(ds_d)); memset(&ds_r, 0, sizeof(ds_r));
    CHECK(v2d__gfx_scene_begin(ctx, disp_fake, NULL, &cs_d, &ds_d) == 0);
    CHECK(v2d__gfx_scene_end(ctx, NULL) == 0);
    CHECK(v2d__gfx_scene_begin(ctx, rt_fake, NULL, &cs_r, &ds_r) == 0);
    CHECK(v2d__gfx_scene_end(ctx, NULL) == 0);
    CHECK(v2d__gfx_scene_begin(ctx, disp_fake, NULL, &cs_d, &ds_d) == 0);
    SceGxmNotification note = { NULL, 1u };
    CHECK(v2d__gfx_scene_end(ctx, &note) == 0);
    CHECK(gxm_mock_scene_begins() == 3 && gxm_mock_scene_ends() == 3);
    CHECK(gxm_mock_scene_target(0) == disp_fake);
    CHECK(gxm_mock_scene_target(1) == rt_fake);
    CHECK(gxm_mock_scene_target(2) == disp_fake);
    CHECK(gxm_mock_scene_has_depth(0) && gxm_mock_scene_has_depth(1) && gxm_mock_scene_has_depth(2));
    CHECK(v2d__gfx_scene_begin(ctx, NULL, NULL, &cs_d, &ds_d) < 0);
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
