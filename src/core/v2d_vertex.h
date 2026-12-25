#ifndef V2D_VERTEX_H
#define V2D_VERTEX_H

#include <stdint.h>

#define V2D_VERTEX_STRIDE 12u
#define V2D_POS_SUBPIXEL 16.0f

/* 12-byte packed vertex: s16.4 pixel position, f16 uv, premultiplied u8x4 colour. */
typedef struct V2dVertex {
    int16_t x;
    int16_t y;
    uint16_t u;
    uint16_t v;
    uint8_t r;
    uint8_t g;
    uint8_t b;
    uint8_t a;
} V2dVertex;

uint16_t v2d_f16_from_float(float value);
int16_t v2d_s16_subpixel(float pixels);
uint8_t v2d_premultiply(uint8_t color, uint8_t alpha);
void v2d_vertex_set(V2dVertex *v, float x, float y, float u, float vv,
                    uint8_t r, uint8_t g, uint8_t b, uint8_t a);

#endif /* V2D_VERTEX_H */
