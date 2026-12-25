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

static inline uint16_t v2d_f16_from_float(float value)
{
    if (value == 0.0f) return 0u;
    if (value == 1.0f) return 0x3C00u;
    union {
        float f;
        uint32_t u;
    } v;
    v.f = value;
    uint16_t sign = (uint16_t)((v.u >> 16) & 0x8000u);
    uint32_t exp_bits = (v.u >> 23) & 0xFFu;
    uint32_t mant = v.u & 0x7FFFFFu;
    if (exp_bits == 0xFFu) return (uint16_t)(sign | (mant ? 0x7E00u : 0x7C00u));
    int exp = (int)exp_bits - 127 + 15;
    if (exp <= 0) {
        if (exp < -10) return sign;
        mant |= 0x800000u;
        uint32_t shift = (uint32_t)(14 - exp);
        uint32_t half_mant = mant >> shift;
        if ((mant >> (shift - 1)) & 1u) half_mant++;
        return (uint16_t)(sign | half_mant);
    }
    if (exp >= 31) return (uint16_t)(sign | 0x7C00u);
    uint32_t half = sign | ((uint32_t)exp << 10) | (mant >> 13);
    if (mant & 0x1000u) half++;
    return (uint16_t)half;
}

static inline int16_t v2d_s16_subpixel(float pixels)
{
    float scaled = pixels * V2D_POS_SUBPIXEL;
    int32_t v = (int32_t)(scaled >= 0.0f ? scaled + 0.5f : scaled - 0.5f);
    if (v > 32767) v = 32767;
    if (v < -32768) v = -32768;
    return (int16_t)v;
}

static inline uint8_t v2d_premultiply(uint8_t color, uint8_t alpha)
{
    unsigned int v = (unsigned int)color * (unsigned int)alpha;
    return (uint8_t)((v + 127u) / 255u);
}

static inline void v2d_vertex_set(V2dVertex *v, float x, float y, float u, float vv,
                                  uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    v->x = v2d_s16_subpixel(x);
    v->y = v2d_s16_subpixel(y);
    v->u = v2d_f16_from_float(u);
    v->v = v2d_f16_from_float(vv);
    if (a == 255u) {
        v->r = r;
        v->g = g;
        v->b = b;
    } else if (a == 0u) {
        v->r = 0;
        v->g = 0;
        v->b = 0;
    } else {
        v->r = v2d_premultiply(r, a);
        v->g = v2d_premultiply(g, a);
        v->b = v2d_premultiply(b, a);
    }
    v->a = a;
}

#endif /* V2D_VERTEX_H */
