#include "v2d_time.h"

#include <math.h>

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
    c->index = 0;
    c->captured = 0;
    c->average = 0.0f;
    c->last_us = now_us;
    c->fps = 0;
    for (int i = 0; i < V2D_FPS_SAMPLES; i++) c->history[i] = 0.0f;
}

void v2d_fps_tick(V2dFpsCounter *c, uint64_t now_us, float frame_time)
{
    if (now_us < c->last_us) {
        v2d_fps_init(c, now_us);
        return;
    }
    if (frame_time <= 0.0f) {
        c->fps = 0;
        return;
    }

    /* 0.5 s window over 30 samples: one sample per 0.5/30 s of elapsed time. */
    if ((now_us - c->last_us) * (uint64_t)V2D_FPS_SAMPLES > 500000ull) {
        c->last_us = now_us;
        c->index = (c->index + 1) % V2D_FPS_SAMPLES;
        c->average -= c->history[c->index];
        c->history[c->index] = frame_time / (float)V2D_FPS_SAMPLES;
        c->average += c->history[c->index];
        if (c->captured < V2D_FPS_SAMPLES) c->captured++;
    }

    if (c->captured > 0 && c->average > 0.0f) {
        c->fps = (int)roundf((float)c->captured / (c->average * (float)V2D_FPS_SAMPLES));
    } else {
        c->fps = 0;
    }
}

int v2d_fps_get(const V2dFpsCounter *c)
{
    return c->fps;
}

long v2d_datetime_to_unix(int year, int month, int day, int hour, int minute, int second)
{
    if (year < 1970 || month < 1 || month > 12 || day < 1 || day > 31 || hour < 0 ||
        hour > 23 || minute < 0 || minute > 59 || second < 0 || second > 60) {
        return 0;
    }
    long long y = year;
    long long m = month;
    long long d = day;
    y -= (m <= 2) ? 1 : 0;
    long long era = (y >= 0 ? y : y - 399) / 400;
    long long yoe = y - era * 400;
    long long doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    long long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    long long days = era * 146097 + doe - 719468;
    long long secs = days * 86400LL + (long long)hour * 3600LL + (long long)minute * 60LL + second;
    return (long)secs;
}
