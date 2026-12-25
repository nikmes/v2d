/*
 * v2d Sprint 01 raylib-compatible window/frame subset.
 */
#include "raylib.h"
#include "v2d.h"
#include "v2d_vita_internal.h"
#include "v2d_draw.h"
#include "v2d_lifecycle.h"
#include "v2d_time.h"
#include "v2d_input.h"

#include <string.h>

#include <psp2/kernel/modulemgr.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/power.h>

static int s_ready;
static int s_width = V2D_SCREEN_WIDTH;
static int s_height = V2D_SCREEN_HEIGHT;
static SceUInt64 s_start_us;
static SceUInt64 s_frame_start_us;
static float s_frame_time;
static V2dFpsCounter s_fps;
static unsigned int s_frames_logged;
static int s_clear_error_logged;
static unsigned int s_config_flags;

static void log_platform_info(void)
{
    SceKernelSystemSwVersion sw;
    memset(&sw, 0, sizeof(sw));
    sw.size = sizeof(sw);
    int sw_ret = sceKernelGetSystemSwVersion(&sw);
    int model = sceKernelGetModel();

    TraceLog(LOG_INFO, "device: model=0x%04X firmware=%s (sw ret=0x%08X)", (unsigned int)model,
             sw_ret >= 0 ? sw.versionString : "?", (unsigned int)sw_ret);
    TraceLog(LOG_INFO, "clocks: arm=%d bus=%d gpu=%d xbar=%d MHz",
             scePowerGetArmClockFrequency(), scePowerGetBusClockFrequency(),
             scePowerGetGpuClockFrequency(), scePowerGetGpuXbarClockFrequency());
    TraceLog(LOG_INFO, "build: v2d %s (%s)", v2d_version(), v2d_build_id());
}

void InitWindow(int width, int height, const char *title)
{
    if (s_ready) return;

    v2d_lifecycle_reset();
    v2d__log_init();
    TraceLog(LOG_INFO, "InitWindow(%d, %d, \"%s\")", width, height, title ? title : "");
    if (width != V2D_SCREEN_WIDTH || height != V2D_SCREEN_HEIGHT) {
        TraceLog(LOG_INFO, "InitWindow: requested %dx%d, screen is fixed at %dx%d", width, height,
                 V2D_SCREEN_WIDTH, V2D_SCREEN_HEIGHT);
    }
    if (s_config_flags != 0u) {
        TraceLog(LOG_INFO, "InitWindow: config flags 0x%08X", s_config_flags);
    }
    log_platform_info();

    if (v2d__gxm_init() < 0) {
        TraceLog(LOG_INFO, "InitWindow: GXM init failed");
        return;
    }
    v2d__vita_input_init();

    s_start_us = sceKernelGetProcessTimeWide();
    s_frame_start_us = s_start_us;
    s_width = V2D_SCREEN_WIDTH;
    s_height = V2D_SCREEN_HEIGHT;
    s_frame_time = 0.0f;
    s_frames_logged = 0;
    s_clear_error_logged = 0;
    v2d_fps_init(&s_fps, s_start_us);
    s_ready = 1;

    v2d__gxm_set_vblank_interval(1);
    TraceLog(LOG_INFO, "InitWindow: ready");
}

void CloseWindow(void)
{
    if (!s_ready && !v2d__gxm_is_initialized()) {
        TraceLog(LOG_INFO, "CloseWindow: not initialized");
        v2d__log_close();
        sceKernelExitProcess(0);
        return;
    }

    unsigned int frames = v2d__gxm_frame_count();
    double elapsed = v2d_us_to_seconds(sceKernelGetProcessTimeWide() - s_start_us);
    double avg_fps = elapsed > 0.0 ? (double)frames / elapsed : 0.0;
    s_ready = 0;
    TraceLog(LOG_INFO, "CloseWindow: frames=%u elapsed=%.3f s avg=%.2f fps", frames, elapsed,
             avg_fps);

    v2d__vita_input_shutdown();
    v2d__gxm_shutdown();
    TraceLog(LOG_INFO, "shutdown: complete");
    v2d__log_close();
    sceKernelExitProcess(0);
}

bool WindowShouldClose(void)
{
    return (!s_ready) || v2d_lifecycle_close_requested() || v2d__input_exit_requested();
}

void v2d_request_close(void)
{
    v2d_lifecycle_request_close();
    TraceLog(LOG_INFO, "close requested");
}

bool IsWindowReady(void)
{
    return s_ready != 0;
}

void SetConfigFlags(unsigned int flags)
{
    if (s_ready) {
        TraceLog(LOG_WARNING, "WINDOW: SetConfigFlags called after window initialization, Use "
                              "\"SetWindowState\" to set flags instead");
    }
    s_config_flags |= flags;
}

void BeginDrawing(void)
{
    if (!s_ready) return;
    if (v2d__input_frame_begin()) v2d__vita_input_poll();
    v2d__draw_set_blend(V2D_BLEND_ALPHA);
    s_frame_start_us = sceKernelGetProcessTimeWide();
    if (v2d__gxm_begin() < 0) {
        s_ready = 0;
    }
}

void EndDrawing(void)
{
    if (!s_ready) return;

    v2d__gxm_end();

    SceUInt64 now = sceKernelGetProcessTimeWide();
    float dt = (float)v2d_us_to_seconds(now - s_frame_start_us);
    if (dt > 0.0f) s_frame_time = dt;
    v2d_fps_tick(&s_fps, now, dt);

    s_frames_logged++;
    if ((s_frames_logged % 60u) == 0u) {
        TraceLog(LOG_INFO, "frame %u: %.3f ms (%.1f fps, window %d fps)", s_frames_logged,
                 dt * 1000.0f, dt > 0.0f ? 1.0f / dt : 0.0f, v2d_fps_get(&s_fps));
    }
    v2d__input_frame_end();
}

void ClearBackground(Color color)
{
    if (!s_ready) return;
    if (v2d__gxm_record_clear(color.r / 255.0f, color.g / 255.0f, color.b / 255.0f,
                              color.a / 255.0f) < 0 && !s_clear_error_logged) {
        s_clear_error_logged = 1;
        TraceLog(LOG_ERROR, "ClearBackground: record failed");
    }
}


void v2d_set_vblank_interval(int vblanks)
{
    if (vblanks < 0) vblanks = 0;
    v2d__gxm_set_vblank_interval(vblanks);
    TraceLog(LOG_INFO, "vblank interval = %d", vblanks);
}

void SetTargetFPS(int fps)
{
    int vblanks = v2d_vblank_interval_for_fps(fps);
    v2d__gxm_set_vblank_interval(vblanks);
    if (fps <= 0) {
        TraceLog(LOG_INFO, "SetTargetFPS(0): uncapped vblank pacing");
    } else {
        TraceLog(LOG_INFO, "SetTargetFPS(%d): %d vblank(s) per frame", fps, vblanks);
    }
}

int GetFPS(void)
{
    return v2d_fps_get(&s_fps);
}

float GetFrameTime(void)
{
    return s_frame_time;
}

double GetTime(void)
{
    return v2d_us_to_seconds(sceKernelGetProcessTimeWide() - s_start_us);
}

int GetScreenWidth(void)
{
    return s_width;
}

int GetScreenHeight(void)
{
    return s_height;
}
