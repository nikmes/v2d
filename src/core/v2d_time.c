#include "v2d_time.h"

int v2d_vblank_interval_for_fps(int fps)
{
    if (fps <= 0) return 0;
    if (fps >= 60) return 1;
    int n = (60 + fps - 1) / fps;
    return n < 1 ? 1 : n;
}

double v2d_us_to_seconds(uint64_t us)
{
    return (double)us * 1e-6;
}

void v2d_fps_init(V2dFpsCounter *c, uint64_t now_us)
{
    c->window_start_us = now_us;
    c->window_frames = 0u;
    c->fps = 0;
}

void v2d_fps_tick(V2dFpsCounter *c, uint64_t now_us)
{
    if (now_us < c->window_start_us) {
        c->window_start_us = now_us;
        c->window_frames = 0u;
        c->fps = 0;
        return;
    }

    c->window_frames++;
    uint64_t elapsed = now_us - c->window_start_us;
    if (elapsed >= 1000000ull) {
        if (elapsed > 2000000ull) {
            c->fps = 0;
        } else {
            uint64_t fps = ((uint64_t)c->window_frames * 1000000ull + elapsed / 2ull) / elapsed;
            c->fps = (int)fps;
        }
        c->window_start_us = now_us;
        c->window_frames = 0u;
    }
}

int v2d_fps_get(const V2dFpsCounter *c)
{
    return c->fps;
}
