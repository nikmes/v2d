#include "v2d_gfx.h"

#include <stddef.h>

#include "v2d_vertex.h"

void v2d__gfx_submit(SceGxmContext *ctx, V2dGfxState *st, const void *vertex_base,
                     const V2dDrawCmd *cmds, uint32_t cmd_count, const void *static_ib,
                     const void *clear_verts, const void *clear_indices,
                     int screen_w, int screen_h, V2dGfxStats *stats)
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
                sceGxmSetUniformDataF(ub, p->u_clear_color, 0, 4, c->clear_color);
            }
            if (v2d__gfx_state_set_stream(st, ctx, clear_verts) < 0) continue;
            int e = sceGxmDraw(ctx, SCE_GXM_PRIMITIVE_TRIANGLES, SCE_GXM_INDEX_FORMAT_U16,
                               clear_indices, 3u);
            if (e >= 0 && stats) {
                stats->draw_calls++;
                stats->vertices += 3u;
            }
        } else if (c->kind == V2D_CMD_RUN) {
            const V2dGfxProgram *p = v2d__gfx_program_get(c->program, c->blend);
            if (!p) continue;
            if (v2d__gfx_state_set_program(st, ctx, p) < 0) continue;

            if (c->program == V2D_PROG_SOLID) {
                void *ub = NULL;
                if (sceGxmReserveVertexDefaultUniformBuffer(ctx, &ub) >= 0 && ub && p->u_screen) {
                    sceGxmSetUniformDataF(ub, p->u_screen, 0, 4, u_screen);
                }
            }

            const V2dVertex *v = (const V2dVertex *)vertex_base + c->first_vertex;
            if (v2d__gfx_state_set_stream(st, ctx, v) < 0) continue;

            uint32_t index_count = c->quad_count * 6u;
            int e = sceGxmDraw(ctx, SCE_GXM_PRIMITIVE_TRIANGLES, SCE_GXM_INDEX_FORMAT_U16,
                               static_ib, index_count);
            if (e >= 0 && stats) {
                stats->draw_calls++;
                stats->vertices += c->vertex_count;
            }
        }
    }
}
