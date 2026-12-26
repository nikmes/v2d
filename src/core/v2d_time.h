#ifndef V2D_TIME_H
#define V2D_TIME_H

#include <stdint.h>

/* raylib 6.2 GetFPS(): rolling average of the last 30 frame-time samples,
 * one sample per 1/60 s of elapsed time. */
#define V2D_FPS_SAMPLES 30

typedef struct V2dFpsCounter {
    int index;
    int captured;
    float history[V2D_FPS_SAMPLES];
    float average;
    uint64_t last_us;
    int fps;
} V2dFpsCounter;

int v2d_vblank_interval_for_fps(int fps);
double v2d_us_to_seconds(uint64_t us);
void v2d_fps_init(V2dFpsCounter *c, uint64_t now_us);
void v2d_fps_tick(V2dFpsCounter *c, uint64_t now_us, float frame_time);
int v2d_fps_get(const V2dFpsCounter *c);
long v2d_datetime_to_unix(int year, int month, int day, int hour, int minute, int second);

#endif /* V2D_TIME_H */
