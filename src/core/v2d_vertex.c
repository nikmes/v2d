#include "v2d_vertex.h"

#include <string.h>

_Static_assert(sizeof(V2dVertex) == V2D_VERTEX_STRIDE, "V2dVertex must be 12 bytes");

uint16_t v2d_f16_from_float(float value)
{
    union {
        float f;
        uint32_t u;
    } v;
    v.f = value;

    uint16_t sign = (uint16_t)((v.u >> 16) & 0x8000u);
    uint32_t exp_bits = (v.u >> 23) & 0xFFu;
    uint32_t mant = v.u & 0x7FFFFFu;

    if (exp_bits == 0xFFu) {
        return (uint16_t)(sign | (mant ? 0x7E00u : 0x7C00u));
    }

    int exp = (int)exp_bits - 127 + 15;
    if (exp <= 0) {
        if (exp < -10) return sign;
        mant |= 0x800000u;
        uint32_t shift = (uint32_t)(14 - exp);
        uint32_t half_mant = mant >> shift;
        if ((mant >> (shift - 1)) & 1u) half_mant++;
        return (uint16_t)(sign | half_mant);
    }
    if (exp >= 31) {
        return (uint16_t)(sign | 0x7C00u);
    }

    uint32_t half = sign | ((uint32_t)exp << 10) | (mant >> 13);
    if (mant & 0x1000u) half++;
    return (uint16_t)half;
}

int16_t v2d_s16_subpixel(float pixels)
{
    float scaled = pixels * V2D_POS_SUBPIXEL;
    int32_t v = (int32_t)(scaled >= 0.0f ? scaled + 0.5f : scaled - 0.5f);
    if (v > 32767) v = 32767;
    if (v < -32768) v = -32768;
    return (int16_t)v;
}

uint8_t v2d_premultiply(uint8_t color, uint8_t alpha)
{
    unsigned int v = (unsigned int)color * (unsigned int)alpha;
    return (uint8_t)((v + 127u) / 255u);
}

void v2d_vertex_set(V2dVertex *v, float x, float y, float u, float vv,
                    uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    memset(v, 0, sizeof(*v));
    v->x = v2d_s16_subpixel(x);
    v->y = v2d_s16_subpixel(y);
    v->u = v2d_f16_from_float(u);
    v->v = v2d_f16_from_float(vv);
    v->r = v2d_premultiply(r, a);
    v->g = v2d_premultiply(g, a);
    v->b = v2d_premultiply(b, a);
    v->a = a;
}
