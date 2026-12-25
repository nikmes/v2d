#ifndef V2D_TIME_H
#define V2D_TIME_H

#include <stdint.h>

typedef struct V2dFpsCounter {
    uint64_t window_start_us;
    uint32_t window_frames;
    int fps;
} V2dFpsCounter;

int v2d_vblank_interval_for_fps(int fps);
double v2d_us_to_seconds(uint64_t us);
void v2d_fps_init(V2dFpsCounter *c, uint64_t now_us);
void v2d_fps_tick(V2dFpsCounter *c, uint64_t now_us);
int v2d_fps_get(const V2dFpsCounter *c);

#endif /* V2D_TIME_H */
