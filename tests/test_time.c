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

    /* raylib 6.2 GetFPS(): 30-sample rolling average of frame times. */
    uint64_t t = 0;
    for (int i = 0; i < 60; i++) {
        t += 16667ull;
        v2d_fps_tick(&c, t, 0.016667f);
    }
    CHECK(v2d_fps_get(&c) == 60);

    for (int i = 0; i < 60; i++) {
        t += 33334ull;
        v2d_fps_tick(&c, t, 0.033334f);
    }
    CHECK(v2d_fps_get(&c) == 30);

    /* A zero frame time reports 0 fps (raylib behaviour). */
    v2d_fps_tick(&c, t + 16667ull, 0.0f);
    CHECK(v2d_fps_get(&c) == 0);

    /* One long frame dips the average instead of reporting a bogus peak. */
    t += 3000000ull;
    v2d_fps_tick(&c, t, 3.0f);
    CHECK(v2d_fps_get(&c) > 0 && v2d_fps_get(&c) < 20);

    /* Clock going backwards resets cleanly. */
    v2d_fps_tick(&c, 0ull, 0.02f);
    CHECK(v2d_fps_get(&c) == 0);

    if (s_failures) {
        fprintf(stderr, "test_time: %d failure(s)\n", s_failures);
        return 1;
    }
    printf("test_time: ok\n");
    return 0;
}
