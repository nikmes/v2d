#ifndef V2D_GFX_H
#define V2D_GFX_H

#include <stdint.h>

#include <psp2/gxm.h>

#include "v2d_batch.h"

/* Logging hook: platform implements this (Vita log sink; host mock prints). */
void v2d__gfx_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

typedef struct V2dGfxShaderSet {
    const SceGxmProgram *quad_v;
    const SceGxmProgram *solid_f;
    const SceGxmProgram *clear_v;
    const SceGxmProgram *clear_f;
    const SceGxmProgram *rgba_f;
    const SceGxmProgram *mask_f;
    const SceGxmProgram *effect_f;
    const SceGxmProgram *transition_f;
    const SceGxmProgram *grade_f;
} V2dGfxShaderSet;

typedef struct V2dGfxTexture V2dGfxTexture;

typedef struct V2dGfxProgram {
    SceGxmVertexProgram *vp;
    SceGxmFragmentProgram *fp;
    const SceGxmProgramParameter *u_screen;
    const SceGxmProgramParameter *u_clear_color;
    const SceGxmProgramParameter *u_tex;
    const SceGxmProgramParameter *u_tex2;
    const SceGxmProgramParameter *u_effect;
    const SceGxmProgramParameter *u_transition;
    const SceGxmProgramParameter *u_grade;
    const SceGxmProgramParameter *u_tex_size;
} V2dGfxProgram;

typedef struct V2dGfxStats {
    uint32_t draw_calls;
    uint32_t vertices;
    uint32_t commands;
    uint32_t frames;
    uint32_t stale_texture_logged;
} V2dGfxStats;

typedef struct V2dGfxState {
    const V2dGfxProgram *program;
    const void *vertex_stream;
    const SceGxmTexture *texture;
    uint32_t texture_epoch;
    const SceGxmTexture *texture2;
    uint32_t texture2_epoch;
    int viewport_set;
    int viewport_w;
    int viewport_h;
    int scissor_set;
    int scissor_x;
    int scissor_y;
    int scissor_w;
    int scissor_h;
    int scene_set;
    int stencil_set;
    unsigned int stencil_ref;
    SceGxmStencilFunc stencil_func;
    SceGxmStencilOp stencil_sfail;
    SceGxmStencilOp stencil_dfail;
    SceGxmStencilOp stencil_dpass;
    unsigned char stencil_compare_mask;
    unsigned char stencil_write_mask;
} V2dGfxState;

/* Program cache (v2d_gfx_program.c) */
int v2d__gfx_programs_init(SceGxmShaderPatcher *patcher, const V2dGfxShaderSet *shaders);
void v2d__gfx_programs_shutdown(SceGxmShaderPatcher *patcher);
const V2dGfxProgram *v2d__gfx_program_get(uint8_t program, uint8_t blend);

/* S25 custom shader programs */
int v2d__gfx_custom_create(uint32_t slot, const unsigned char *vs, unsigned int vs_size,
                           const unsigned char *fs, unsigned int fs_size);
void v2d__gfx_custom_destroy(uint32_t slot, uint32_t retire_tag);
void v2d__gfx_custom_retire(uint32_t completed_tag);
void v2d__gfx_custom_shutdown(void);
int v2d__gfx_custom_uniform_info(uint32_t slot, const char *name, int *components,
                                 int *array_size, int *is_sampler, int *sampler_unit,
                                 int *stage_mask);
int v2d__gfx_custom_bind_uniform(uint32_t slot, uint32_t loc, const char *name);
const V2dGfxProgram *v2d__gfx_custom_program_get(uint32_t slot, uint8_t blend);
void v2d__gfx_custom_sampler_flags(uint32_t slot, int *primary, int *secondary);
int v2d__gfx_custom_submit(SceGxmContext *ctx, V2dGfxState *st, const V2dDrawCmd *c,
                           const float u_screen[4], const void *stream, const void *index_data,
                           uint32_t index_count, uint32_t vertices, const float *uniform_base,
                           const V2dGfxTexture *t, const V2dGfxTexture *t2, V2dGfxStats *stats);

/* State cache (v2d_gfx_state.c) */
void v2d__gfx_state_reset(V2dGfxState *st);
void v2d__gfx_state_switch_stats(uint32_t *texture_switches, uint32_t *program_switches);
void v2d__gfx_state_apply_scene(V2dGfxState *st, SceGxmContext *ctx, int width, int height);
int v2d__gfx_state_set_stencil_ref(V2dGfxState *st, SceGxmContext *ctx, unsigned int ref);
int v2d__gfx_state_set_stencil(V2dGfxState *st, SceGxmContext *ctx,
                               SceGxmStencilFunc func, SceGxmStencilOp sfail,
                               SceGxmStencilOp dfail, SceGxmStencilOp dpass,
                               unsigned char compare_mask, unsigned char write_mask);
int v2d__gfx_state_set_program(V2dGfxState *st, SceGxmContext *ctx, const V2dGfxProgram *program);
int v2d__gfx_state_set_stream(V2dGfxState *st, SceGxmContext *ctx, const void *stream);
int v2d__gfx_state_set_viewport(V2dGfxState *st, SceGxmContext *ctx, int width, int height);
int v2d__gfx_state_set_scissor(V2dGfxState *st, int x, int y, int w, int h);
int v2d__gfx_state_set_texture(V2dGfxState *st, SceGxmContext *ctx, const SceGxmTexture *texture,
                               uint32_t epoch);
int v2d__gfx_state_set_texture2(V2dGfxState *st, SceGxmContext *ctx, const SceGxmTexture *texture,
                                uint32_t epoch);

/* Submit (v2d_gfx_submit.c) */
void v2d__gfx_submit(SceGxmContext *ctx, V2dGfxState *st, const void *vertex_base,
                     const V2dDrawCmd *cmds, uint32_t cmd_count, const void *static_ib,
                     const void *clear_verts, const void *clear_indices,
                     int screen_w, int screen_h, const float *uniform_base, V2dGfxStats *stats);

#endif /* V2D_GFX_H */
