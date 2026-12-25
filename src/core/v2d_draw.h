#ifndef V2D_DRAW_H
#define V2D_DRAW_H

#include <stdint.h>

#include "v2d_batch.h"

void v2d__draw_set_batch(V2dBatch *batch);
V2dBatch *v2d__draw_batch(void);
void v2d__draw_set_blend(uint8_t blend);
uint8_t v2d__draw_blend(void);

#endif /* V2D_DRAW_H */
