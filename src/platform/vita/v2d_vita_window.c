/*
 * v2d Sprint 00 raylib-compatible window/frame subset.
 */
#include "raylib.h"
#include "v2d.h"
#include "v2d_vita_internal.h"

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
static int s_fps;
static int s_target_fps = 60;
static unsigned int s_frames_logged;
static int s_clear_error_logged;

static void log_platform_info(void)
{
    SceKernelSystemSwVersion sw;
    memset(&sw, 0, sizeof(sw));
    sw.size = sizeof(sw);
    int sw_ret = sceKernelGetSystemSwVersion(&sw);
    int model = sceKernelGetModel();

    v2d__log("device: model=0x%04X firmware=%s (sw ret=0x%08X)", (unsigned int)model,
             sw_ret >= 0 ? sw.versionString : "?", (unsigned int)sw_ret);
    v2d__log("clocks: arm=%d bus=%d gpu=%d xbar=%d MHz", scePowerGetArmClockFrequency(),
             scePowerGetBusClockFrequency(), scePowerGetGpuClockFrequency(),
             scePowerGetGpuXbarClockFrequency());
    v2d__log("build: v2d %s (%s)", v2d_version(), v2d_build_id());
}

void InitWindow(int width, int height, const char *title)
{
    if (s_ready) return;

    v2d__log_init();
    v2d__log("InitWindow(%d, %d, \"%s\")", width, height, title ? title : "");
    if (width != V2D_SCREEN_WIDTH || height != V2D_SCREEN_HEIGHT) {
        v2d__log("InitWindow: requested %dx%d, screen is fixed at %dx%d", width, height,
                 V2D_SCREEN_WIDTH, V2D_SCREEN_HEIGHT);
    }
    log_platform_info();

    if (v2d__gxm_init() < 0) {
        v2d__log("InitWindow: GXM init failed");
        return;
    }

    s_start_us = sceKernelGetProcessTimeWide();
    s_frame_start_us = s_start_us;
    s_width = V2D_SCREEN_WIDTH;
    s_height = V2D_SCREEN_HEIGHT;
    s_frame_time = 0.0f;
    s_fps = 0;
    s_frames_logged = 0;
    s_clear_error_logged = 0;
    s_ready = 1;

    v2d__gxm_set_vblank_interval(1);
    v2d__log("InitWindow: ready");
}

void CloseWindow(void)
{
    if (!s_ready && !v2d__gxm_is_initialized()) {
        v2d__log("CloseWindow: not initialized");
        v2d__log_close();
        return;
    }

    unsigned int frames = v2d__gxm_frame_count();
    double elapsed = (double)(sceKernelGetProcessTimeWide() - s_start_us) * 1e-6;
    double avg_fps = elapsed > 0.0 ? (double)frames / elapsed : 0.0;
    s_ready = 0;
    v2d__log("CloseWindow: frames=%u elapsed=%.3f s avg=%.2f fps", frames, elapsed, avg_fps);

    v2d__gxm_shutdown();
    v2d__log("shutdown: complete");
    v2d__log_close();
}

bool WindowShouldClose(void)
{
    /* Sprint 00 has no input/exit handling yet; a failed init ends the loop. */
    return !s_ready;
}

bool IsWindowReady(void)
{
    return s_ready != 0;
}

void BeginDrawing(void)
{
    if (!s_ready) return;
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
    float dt = (float)((double)(now - s_frame_start_us) * 1e-6);
    if (dt > 0.0f) {
        s_frame_time = dt;
        s_fps = (int)(1.0f / dt + 0.5f);
    }

    s_frames_logged++;
    if ((s_frames_logged % 60u) == 0u) {
        v2d__log("frame %u: %.3f ms (%.1f fps)", s_frames_logged, dt * 1000.0f,
                 dt > 0.0f ? 1.0f / dt : 0.0f);
    }
}

void ClearBackground(Color color)
{
    if (!s_ready) return;
    int e = v2d__shaders_draw_clear(color.r / 255.0f, color.g / 255.0f, color.b / 255.0f,
                                    color.a / 255.0f);
    if (e < 0 && !s_clear_error_logged) {
        s_clear_error_logged = 1;
        v2d__log("ClearBackground: draw failed 0x%08X", (unsigned int)e);
    }
}

void SetTargetFPS(int fps)
{
    s_target_fps = fps;
    if (fps <= 0) {
        v2d__gxm_set_vblank_interval(0);
        v2d__log("SetTargetFPS(0): uncapped vblank pacing");
    } else if (fps >= 60) {
        v2d__gxm_set_vblank_interval(1);
        v2d__log("SetTargetFPS(%d): 1 vblank per frame", fps);
    } else if (fps >= 30) {
        v2d__gxm_set_vblank_interval(2);
        v2d__log("SetTargetFPS(%d): 2 vblanks per frame", fps);
    } else {
        int n = (60 + fps - 1) / fps;
        v2d__gxm_set_vblank_interval(n);
        v2d__log("SetTargetFPS(%d): %d vblanks per frame", fps, n);
    }
}

int GetFPS(void)
{
    return s_fps;
}

float GetFrameTime(void)
{
    return s_frame_time;
}

double GetTime(void)
{
    return (double)(sceKernelGetProcessTimeWide() - s_start_us) * 1e-6;
}

int GetScreenWidth(void)
{
    return s_width;
}

int GetScreenHeight(void)
{
    return s_height;
}
