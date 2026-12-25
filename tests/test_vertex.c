#include <stdint.h>
#include <stdio.h>

#include "v2d_vertex.h"

static int s_failures;

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            s_failures++;                                                    \
        }                                                                    \
    } while (0)

int main(void)
{
    CHECK(V2D_VERTEX_STRIDE == 12u);
    CHECK(sizeof(V2dVertex) == 12u);

    CHECK(v2d_f16_from_float(0.0f) == 0x0000u);
    CHECK(v2d_f16_from_float(1.0f) == 0x3C00u);
    CHECK(v2d_f16_from_float(0.5f) == 0x3800u);
    CHECK(v2d_f16_from_float(0.25f) == 0x3400u);
    CHECK(v2d_f16_from_float(2.0f) == 0x4000u);
    CHECK(v2d_f16_from_float(-1.0f) == 0xBC00u);
    CHECK(v2d_f16_from_float(-2.0f) == 0xC000u);
    CHECK(v2d_f16_from_float(0.1f) == 0x2E66u);

    CHECK(v2d_s16_subpixel(0.0f) == 0);
    CHECK(v2d_s16_subpixel(1.0f) == 16);
    CHECK(v2d_s16_subpixel(0.5f) == 8);
    CHECK(v2d_s16_subpixel(1.0625f) == 17);
    CHECK(v2d_s16_subpixel(-1.0f) == -16);
    CHECK(v2d_s16_subpixel(0.03125f) == 1);
    CHECK(v2d_s16_subpixel(-0.03125f) == -1);
    CHECK(v2d_s16_subpixel(3000.0f) == 32767);
    CHECK(v2d_s16_subpixel(-3000.0f) == -32768);

    CHECK(v2d_premultiply(255, 255) == 255);
    CHECK(v2d_premultiply(128, 128) == 64);
    CHECK(v2d_premultiply(200, 128) == 100);
    CHECK(v2d_premultiply(10, 0) == 0);
    CHECK(v2d_premultiply(255, 128) == 128);

    V2dVertex v;
    v2d_vertex_set(&v, 380.0f, 200.0f, 0.5f, 1.0f, 255, 0, 0, 255);
    CHECK(v.x == 6080);
    CHECK(v.y == 3200);
    CHECK(v.u == 0x3800u);
    CHECK(v.v == 0x3C00u);
    CHECK(v.r == 255 && v.g == 0 && v.b == 0 && v.a == 255);

    v2d_vertex_set(&v, 10.0f, 20.0f, 0.0f, 0.0f, 0x80, 0x40, 0x20, 0x80);
    CHECK(v.r == v2d_premultiply(0x80, 0x80));
    CHECK(v.g == v2d_premultiply(0x40, 0x80));
    CHECK(v.b == v2d_premultiply(0x20, 0x80));
    CHECK(v.a == 0x80);

    if (s_failures) {
        fprintf(stderr, "test_vertex: %d failure(s)\n", s_failures);
        return 1;
    }
    printf("test_vertex: ok\n");
    return 0;
}
