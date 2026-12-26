#ifndef V2D_DRAW_H
#define V2D_DRAW_H

#include <stdint.h>

#include "raylib.h"
#include "v2d_batch.h"

extern uint8_t v2d__blend_state;
void v2d__draw_set_batch(V2dBatch *batch);
V2dBatch *v2d__draw_batch(void);
void v2d__draw_set_blend(uint8_t blend);
uint8_t v2d__draw_blend(void);
void v2d__draw_mask_quad(uint32_t texture, float x, float y, float w, float h, Color tint);
/* Applies the active custom shader to a quad run using primary texture; returns 1 if active. */
int v2d__draw_custom_begin(V2dBatch *b, uint32_t texture);

#endif /* V2D_DRAW_H */
