#include "v2d_gfx.h"
#include "v2d_gfx_texture.h"

#include <stddef.h>

#include "v2d_vertex.h"

static void submit_solid_draw(SceGxmContext *ctx, V2dGfxState *st, const V2dGfxProgram *p,
                              const float u_screen[4], const void *stream, const void *index_data,
                              uint32_t index_count, uint32_t vertices, V2dGfxStats *stats)
{
    if (!p) return;
    if (v2d__gfx_state_set_program(st, ctx, p) < 0) return;

    void *ub = NULL;
    if (sceGxmReserveVertexDefaultUniformBuffer(ctx, &ub) >= 0 && ub && p->u_screen) {
        sceGxmSetUniformDataF(ub, p->u_screen, 0, 4, u_screen);
    }
    if (v2d__gfx_state_set_stream(st, ctx, stream) < 0) return;

    int e = sceGxmDraw(ctx, SCE_GXM_PRIMITIVE_TRIANGLES, SCE_GXM_INDEX_FORMAT_U16,
                       index_data, index_count);
    if (e >= 0 && stats) {
        stats->draw_calls++;
        stats->vertices += vertices;
    }
}

static void submit_effect_draw(SceGxmContext *ctx, V2dGfxState *st, const V2dGfxProgram *p,
                               const float u_screen[4], const void *stream, const void *index_data,
                               uint32_t index_count, uint32_t vertices, const V2dDrawCmd *c,
                               const V2dGfxTexture *t, V2dGfxStats *stats)
{
    if (!p || !t) return;
    if (v2d__gfx_state_set_program(st, ctx, p) < 0) return;

    void *vub = NULL;
    if (sceGxmReserveVertexDefaultUniformBuffer(ctx, &vub) >= 0 && vub && p->u_screen) {
        sceGxmSetUniformDataF(vub, p->u_screen, 0, 4, u_screen);
    }
    void *fub = NULL;
    if (sceGxmReserveFragmentDefaultUniformBuffer(ctx, &fub) >= 0 && fub) {
        if (p->u_effect) {
            const float u_effect[4] = {
                (float)c->u.run.effect,
                c->u.run.strength,
                c->u.run.time,
                0.0f,
            };
            sceGxmSetUniformDataF(fub, p->u_effect, 0, 4, u_effect);
        }
        if (p->u_tex_size) {
            const float u_tex_size[4] = {
                (float)t->width,
                (float)t->height,
                0.0f,
                0.0f,
            };
            sceGxmSetUniformDataF(fub, p->u_tex_size, 0, 4, u_tex_size);
        }
    }
    if (v2d__gfx_state_set_stream(st, ctx, stream) < 0) return;

    int e = sceGxmDraw(ctx, SCE_GXM_PRIMITIVE_TRIANGLES, SCE_GXM_INDEX_FORMAT_U16,
                       index_data, index_count);
    if (e >= 0 && stats) {
        stats->draw_calls++;
        stats->vertices += vertices;
    }
}

static void submit_transition_draw(SceGxmContext *ctx, V2dGfxState *st, const V2dGfxProgram *p,
                                   const float u_screen[4], const void *stream,
                                   const void *index_data, uint32_t index_count, uint32_t vertices,
                                   const V2dDrawCmd *c, const V2dGfxTexture *t,
                                   const V2dGfxTexture *t2, V2dGfxStats *stats)
{
    if (!p || !t || !t2) return;
    if (v2d__gfx_state_set_program(st, ctx, p) < 0) return;

    void *vub = NULL;
    if (sceGxmReserveVertexDefaultUniformBuffer(ctx, &vub) >= 0 && vub && p->u_screen) {
        sceGxmSetUniformDataF(vub, p->u_screen, 0, 4, u_screen);
    }
    void *fub = NULL;
    if (sceGxmReserveFragmentDefaultUniformBuffer(ctx, &fub) >= 0 && fub) {
        if (p->u_transition) {
            const float u_transition[4] = {
                (float)c->reserved,
                c->u.trans.progress,
                c->u.trans.time,
                0.0f,
            };
            sceGxmSetUniformDataF(fub, p->u_transition, 0, 4, u_transition);
        }
        if (p->u_tex_size) {
            const float u_tex_size[4] = {
                (float)t->width,
                (float)t->height,
                0.0f,
                0.0f,
            };
            sceGxmSetUniformDataF(fub, p->u_tex_size, 0, 4, u_tex_size);
        }
    }
    if (v2d__gfx_state_set_stream(st, ctx, stream) < 0) return;

    int e = sceGxmDraw(ctx, SCE_GXM_PRIMITIVE_TRIANGLES, SCE_GXM_INDEX_FORMAT_U16,
                       index_data, index_count);
    if (e >= 0 && stats) {
        stats->draw_calls++;
        stats->vertices += vertices;
    }
}

static void submit_grade_draw(SceGxmContext *ctx, V2dGfxState *st, const V2dGfxProgram *p,
                              const float u_screen[4], const void *stream, const void *index_data,
                              uint32_t index_count, uint32_t vertices, const V2dDrawCmd *c,
                              V2dGfxStats *stats)
{
    if (!p) return;
    if (v2d__gfx_state_set_program(st, ctx, p) < 0) return;

    void *vub = NULL;
    if (sceGxmReserveVertexDefaultUniformBuffer(ctx, &vub) >= 0 && vub && p->u_screen) {
        sceGxmSetUniformDataF(vub, p->u_screen, 0, 4, u_screen);
    }
    void *fub = NULL;
    if (sceGxmReserveFragmentDefaultUniformBuffer(ctx, &fub) >= 0 && fub && p->u_grade) {
        const float u_grade[4] = {
            c->u.grade.brightness,
            c->u.grade.contrast,
            c->u.grade.saturation,
            0.0f,
        };
        sceGxmSetUniformDataF(fub, p->u_grade, 0, 4, u_grade);
    }
    if (v2d__gfx_state_set_stream(st, ctx, stream) < 0) return;

    int e = sceGxmDraw(ctx, SCE_GXM_PRIMITIVE_TRIANGLES, SCE_GXM_INDEX_FORMAT_U16,
                       index_data, index_count);
    if (e >= 0 && stats) {
        stats->draw_calls++;
        stats->vertices += vertices;
    }
}

void v2d__gfx_submit(SceGxmContext *ctx, V2dGfxState *st, const void *vertex_base,
                     const V2dDrawCmd *cmds, uint32_t cmd_count, const void *static_ib,
                     const void *clear_verts, const void *clear_indices,
                     int screen_w, int screen_h, const float *uniform_base, V2dGfxStats *stats)
{
    if (!ctx || !st || !cmds) return;
    if (screen_w <= 0 || screen_h <= 0) return;

    const float u_screen[4] = {
        2.0f / (float)screen_w,
        -2.0f / (float)screen_h,
        -1.0f,
        1.0f,
    };

    if (stats) stats->frames++;

    for (uint32_t i = 0; i < cmd_count; i++) {
        const V2dDrawCmd *c = &cmds[i];
        if (stats) stats->commands++;

        if (c->kind == V2D_CMD_CLEAR) {
            const V2dGfxProgram *p = v2d__gfx_program_get(V2D_PROG_CLEAR, V2D_BLEND_NONE);
            if (!p) continue;
            if (v2d__gfx_state_set_program(st, ctx, p) < 0) continue;

            void *ub = NULL;
            if (sceGxmReserveFragmentDefaultUniformBuffer(ctx, &ub) >= 0 && ub && p->u_clear_color) {
                sceGxmSetUniformDataF(ub, p->u_clear_color, 0, 4, c->u.clear_color);
            }
            if (v2d__gfx_state_set_stream(st, ctx, clear_verts) < 0) continue;
            int e = sceGxmDraw(ctx, SCE_GXM_PRIMITIVE_TRIANGLES, SCE_GXM_INDEX_FORMAT_U16,
                               clear_indices, 3u);
            if (e >= 0 && stats) {
                stats->draw_calls++;
                stats->vertices += 3u;
            }
        } else if (c->kind == V2D_CMD_RUN) {
            const V2dGfxTexture *t = NULL;
            const V2dGfxTexture *t2 = NULL;
            uint32_t primary = 0u;
            if (c->program == V2D_PROG_RGBA || c->program == V2D_PROG_MASK ||
                c->program == V2D_PROG_EFFECT || c->program == V2D_PROG_GRADE ||
                c->program == V2D_PROG_TRANSITION) {
                if (c->program == V2D_PROG_TRANSITION) primary = c->u.trans.texture;
                else if (c->program == V2D_PROG_GRADE) primary = c->u.grade.texture;
                else primary = c->u.run.texture;
                t = v2d__gfx_texture_lookup(primary);
                if (!t) {
                    if (stats && stats->stale_texture_logged != primary) {
                        stats->stale_texture_logged = primary;
                        v2d__gfx_log("gfx: draw with stale texture handle 0x%08X skipped",
                                     (unsigned int)primary);
                    }
                    continue;
                }
                if (c->program == V2D_PROG_TRANSITION) {
                    t2 = v2d__gfx_texture_lookup(c->u.trans.texture2);
                    if (!t2) {
                        if (stats && stats->stale_texture_logged != c->u.trans.texture2) {
                            stats->stale_texture_logged = c->u.trans.texture2;
                            v2d__gfx_log("gfx: draw with stale texture handle 0x%08X skipped",
                                         (unsigned int)c->u.trans.texture2);
                        }
                        continue;
                    }
                }
                int te = v2d__gfx_state_set_texture(st, ctx, &t->tex, t->epoch);
                if (te < 0) continue;
                if (t2) {
                    int te2 = v2d__gfx_state_set_texture2(st, ctx, &t2->tex, t2->epoch);
                    if (te2 < 0) continue;
                }
            } else if (c->program == V2D_PROG_CUSTOM) {
                int need_primary = 0, need_secondary = 0;
                v2d__gfx_custom_sampler_flags(c->reserved, &need_primary, &need_secondary);
                uint32_t hp = c->u.custom.texture;
                uint32_t hs = c->u.custom.texture2;
                if (hp != 0u) {
                    t = v2d__gfx_texture_lookup(hp);
                    if (!t && need_primary) {
                        if (stats && stats->stale_texture_logged != hp) {
                            stats->stale_texture_logged = hp;
                            v2d__gfx_log("gfx: draw with stale texture handle 0x%08X skipped",
                                         (unsigned int)hp);
                        }
                        continue;
                    }
                }
                if (hs != 0u) {
                    t2 = v2d__gfx_texture_lookup(hs);
                    if (!t2 && need_secondary) {
                        if (stats && stats->stale_texture_logged != hs) {
                            stats->stale_texture_logged = hs;
                            v2d__gfx_log("gfx: draw with stale texture handle 0x%08X skipped",
                                         (unsigned int)hs);
                        }
                        continue;
                    }
                }
                if (need_secondary && !t2) t2 = t;
                if (t) {
                    int te = v2d__gfx_state_set_texture(st, ctx, &t->tex, t->epoch);
                    if (te < 0) continue;
                }
                if (t2) {
                    int te2 = v2d__gfx_state_set_texture2(st, ctx, &t2->tex, t2->epoch);
                    if (te2 < 0) continue;
                }
            }
            const V2dVertex *v = (const V2dVertex *)vertex_base + c->first_vertex;
            if (c->program == V2D_PROG_CUSTOM) {
                const float *ub = uniform_base ? uniform_base + c->u.custom.uniform_offset : NULL;
                v2d__gfx_custom_submit(ctx, st, c, u_screen, v, static_ib, c->quad_count * 6u,
                                       c->vertex_count, ub, t, t2, stats);
                continue;
            }
            const V2dGfxProgram *p = v2d__gfx_program_get(c->program, c->blend);
            if (c->program == V2D_PROG_EFFECT) {
                submit_effect_draw(ctx, st, p, u_screen, v, static_ib, c->quad_count * 6u,
                                   c->vertex_count, c, t, stats);
            } else if (c->program == V2D_PROG_TRANSITION) {
                submit_transition_draw(ctx, st, p, u_screen, v, static_ib, c->quad_count * 6u,
                                       c->vertex_count, c, t, t2, stats);
            } else if (c->program == V2D_PROG_GRADE) {
                submit_grade_draw(ctx, st, p, u_screen, v, static_ib, c->quad_count * 6u,
                                  c->vertex_count, c, stats);
            } else {
                submit_solid_draw(ctx, st, p, u_screen, v, static_ib, c->quad_count * 6u,
                                  c->vertex_count, stats);
            }
        } else if (c->kind == V2D_CMD_SCISSOR_SET) {
            const V2dGfxProgram *solid = v2d__gfx_program_get(V2D_PROG_SOLID, V2D_BLEND_NORMAL);
            if (!solid) continue;
            const V2dVertex *v = (const V2dVertex *)vertex_base + c->first_vertex;

            v2d__gfx_state_set_stencil_ref(st, ctx, 0u);
            v2d__gfx_state_set_stencil(st, ctx, SCE_GXM_STENCIL_FUNC_ALWAYS,
                                       SCE_GXM_STENCIL_OP_KEEP, SCE_GXM_STENCIL_OP_KEEP,
                                       SCE_GXM_STENCIL_OP_REPLACE, 0xFF, 0xFF);
            submit_solid_draw(ctx, st, solid, u_screen, v, static_ib, 6u, 4u, stats);

            v2d__gfx_state_set_stencil_ref(st, ctx, 1u);
            submit_solid_draw(ctx, st, solid, u_screen, v + 4, static_ib, 6u, 4u, stats);

            v2d__gfx_state_set_stencil(st, ctx, SCE_GXM_STENCIL_FUNC_EQUAL,
                                       SCE_GXM_STENCIL_OP_KEEP, SCE_GXM_STENCIL_OP_KEEP,
                                       SCE_GXM_STENCIL_OP_KEEP, 0xFF, 0x00);
        } else if (c->kind == V2D_CMD_SCISSOR_OFF) {
            v2d__gfx_state_set_stencil(st, ctx, SCE_GXM_STENCIL_FUNC_ALWAYS,
                                       SCE_GXM_STENCIL_OP_KEEP, SCE_GXM_STENCIL_OP_KEEP,
                                       SCE_GXM_STENCIL_OP_KEEP, 0xFF, 0xFF);
        }
    }
}
