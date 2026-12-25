#include <math.h>
#include <stdint.h>
#include <stdio.h>

#include "v2d_time.h"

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
    CHECK(v2d_vblank_interval_for_fps(-1) == 0);
    CHECK(v2d_vblank_interval_for_fps(0) == 0);
    CHECK(v2d_vblank_interval_for_fps(1) == 60);
    CHECK(v2d_vblank_interval_for_fps(20) == 3);
    CHECK(v2d_vblank_interval_for_fps(30) == 2);
    CHECK(v2d_vblank_interval_for_fps(45) == 2);
    CHECK(v2d_vblank_interval_for_fps(59) == 2);
    CHECK(v2d_vblank_interval_for_fps(60) == 1);
    CHECK(v2d_vblank_interval_for_fps(120) == 1);

    CHECK(fabs(v2d_us_to_seconds(0) - 0.0) < 1e-12);
    CHECK(fabs(v2d_us_to_seconds(1000000ull) - 1.0) < 1e-12);
    CHECK(fabs(v2d_us_to_seconds(1500000ull) - 1.5) < 1e-12);

    V2dFpsCounter c;
    v2d_fps_init(&c, 0ull);
    CHECK(v2d_fps_get(&c) == 0);

    for (uint64_t i = 1; i <= 60; i++) {
        v2d_fps_tick(&c, i * 16667ull);
    }
    CHECK(v2d_fps_get(&c) == 60);

    uint64_t t = 60ull * 16667ull;
    for (int i = 0; i < 31; i++) {
        t += 33333ull;
        v2d_fps_tick(&c, t);
    }
    CHECK(v2d_fps_get(&c) == 30);

    /* A long clock gap resets the window instead of reporting a bogus rate. */
    v2d_fps_tick(&c, t + 3000000ull);
    CHECK(v2d_fps_get(&c) == 0);

    /* Clock going backwards resets cleanly. */
    v2d_fps_tick(&c, 0ull);
    CHECK(v2d_fps_get(&c) == 0);

    if (s_failures) {
        fprintf(stderr, "test_time: %d failure(s)\n", s_failures);
        return 1;
    }
    printf("test_time: ok\n");
    return 0;
}
