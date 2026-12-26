#ifndef V2D_SHADER_H
#define V2D_SHADER_H

#include <stdint.h>

#include "raylib.h"

#define V2D_MAX_SHADERS 16
#define V2D_MAX_SHADER_UNIFORMS 16
#define V2D_SHADER_MAX_USER_FLOATS 16

typedef struct V2dShaderUniformInfo {
    int components;
    int array_size;
    int is_sampler;
    int sampler_unit;
    int stage_mask;
} V2dShaderUniformInfo;

/* Window/frame reset hook used by BeginDrawing/EndDrawing. */
void v2d__shader_reset_active(void);

/* Active custom shader slot (-1 = default path). */
int v2d__shader_active_slot(void);

/* Secondary sampler texture handle for a live slot (0 = none). */
uint32_t v2d__shader_secondary_texture(int slot);

/* Per-run uniform snapshot helpers (frame path, no allocation). */
int v2d__shader_uniform_pack_size(int slot);
int v2d__shader_pack_uniforms(int slot, float *dst, int max_floats);

/* Internal: invalidate the active slot if it matches (called on unload). */
void v2d__shader_slot_unloaded(int slot);

#endif /* V2D_SHADER_H */
