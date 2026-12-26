/*
 * v2d Sprint 01 raylib-compatible window/frame subset.
 */
#include "raylib.h"
#include "v2d.h"
#include "v2d_vita_internal.h"
#include "v2d_draw.h"
#include "v2d_shader.h"
#include "v2d_lifecycle.h"
#include "v2d_error.h"
#include "v2d_time.h"
#include "v2d_input.h"

#include <stdio.h>
#include <string.h>

#include <psp2/kernel/modulemgr.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/cpu.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/power.h>

static int s_ready;
static int s_width = V2D_SCREEN_WIDTH;
static int s_height = V2D_SCREEN_HEIGHT;
static SceUInt64 s_start_us;
static SceUInt64 s_frame_prev_us;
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
    SceUID tid = sceKernelGetThreadId();
    int old_mask = sceKernelGetThreadCpuAffinityMask(tid);
    int pin_rc = sceKernelChangeThreadCpuAffinityMask(tid, SCE_KERNEL_CPU_MASK_USER_0);
    TraceLog(LOG_INFO,
             "main thread: tid=0x%08X priority=0x%08X affinity=0x%05X->0x%05X (pin rc=0x%08X)",
             (unsigned)tid, (unsigned)sceKernelGetThreadCurrentPriority(),
             (unsigned)old_mask, (unsigned)sceKernelGetThreadCpuAffinityMask(tid),
             (unsigned)pin_rc);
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
        v2d__set_last_error("InitWindow: GXM init failed");
        return;
    }
    v2d__vita_input_init();

    s_start_us = sceKernelGetProcessTimeWide();
    s_frame_prev_us = s_start_us;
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
    V2D_PROF_BEGIN(V2D_PROF_SPAN_FRAME);
    if (v2d__input_frame_begin()) v2d__vita_input_poll();
    v2d__draw_set_blend(V2D_BLEND_ALPHA);
    v2d__shader_reset_active();
    V2D_PROF_BEGIN(V2D_PROF_SPAN_WAIT);
    if (v2d__gxm_begin() < 0) {
        V2D_PROF_END(V2D_PROF_SPAN_WAIT);
        V2D_PROF_END(V2D_PROF_SPAN_FRAME);
        s_ready = 0;
        return;
    }
    V2D_PROF_END(V2D_PROF_SPAN_WAIT);
    V2D_PROF_BEGIN(V2D_PROF_SPAN_RECORD);
}

void EndDrawing(void)
{
    if (!s_ready) return;

    V2D_PROF_END(V2D_PROF_SPAN_RECORD);
    V2D_PROF_BEGIN(V2D_PROF_SPAN_SUBMIT);
    v2d__gxm_end();
    V2D_PROF_END(V2D_PROF_SPAN_SUBMIT);

    /* Wall frame interval (EndDrawing to EndDrawing), matching raylib: time spent
     * outside BeginDrawing..EndDrawing counts toward GetFrameTime/GetFPS. */
    SceUInt64 now = sceKernelGetProcessTimeWide();
    float dt = (float)v2d_us_to_seconds(now - s_frame_prev_us);
    s_frame_prev_us = now;
    if (dt > 0.0f) s_frame_time = dt;
    v2d_fps_tick(&s_fps, now, dt);

    s_frames_logged++;
    if ((s_frames_logged % 60u) == 0u) {
        TraceLog(LOG_INFO, "frame %u: %.3f ms (%.1f fps, window %d fps)", s_frames_logged,
                 dt * 1000.0f, dt > 0.0f ? 1.0f / dt : 0.0f, v2d_fps_get(&s_fps));
    }
    v2d__input_frame_end();
    v2d__shader_reset_active();
    V2D_PROF_END(V2D_PROF_SPAN_FRAME);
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

/* ---- S10 window/render/monitor helpers (fixed 960x544 screen) ---- */

static unsigned int s_window_flags;
static char s_window_title[128];

static void window_noop_log(const char *name)
{
    static unsigned int logged;
    if (!logged) {
        logged = 1;
        TraceLog(LOG_INFO, "WINDOW: %s is a no-op on the fixed %dx%d PS Vita screen", name,
                 V2D_SCREEN_WIDTH, V2D_SCREEN_HEIGHT);
    }
}

int GetRenderWidth(void)
{
    int w = V2D_SCREEN_WIDTH;
    int h = V2D_SCREEN_HEIGHT;
    if (s_ready) v2d__gxm_render_size(&w, &h);
    return w;
}

int GetRenderHeight(void)
{
    int w = V2D_SCREEN_WIDTH;
    int h = V2D_SCREEN_HEIGHT;
    if (s_ready) v2d__gxm_render_size(&w, &h);
    return h;
}

void ToggleFullscreen(void)
{
    s_window_flags ^= FLAG_FULLSCREEN_MODE;
    TraceLog(LOG_INFO, "WINDOW: ToggleFullscreen ignored (fixed %dx%d screen)",
             V2D_SCREEN_WIDTH, V2D_SCREEN_HEIGHT);
}

bool IsWindowState(unsigned int flag)
{
    return (((s_window_flags | s_config_flags) & flag) != 0u);
}

void SetWindowState(unsigned int flags)
{
    s_window_flags |= flags;
}

void ClearWindowState(unsigned int flags)
{
    s_window_flags &= ~flags;
}

bool IsWindowMinimized(void) { return IsWindowState(FLAG_WINDOW_MINIMIZED); }
bool IsWindowMaximized(void) { return IsWindowState(FLAG_WINDOW_MAXIMIZED); }
bool IsWindowFocused(void) { return !IsWindowState(FLAG_WINDOW_UNFOCUSED); }
bool IsWindowHidden(void) { return IsWindowState(FLAG_WINDOW_HIDDEN); }
bool IsWindowResized(void) { return false; }
bool IsWindowFullscreen(void) { return IsWindowState(FLAG_FULLSCREEN_MODE); }

Vector2 GetWindowScaleDPI(void)
{
    return (Vector2){ 1.0f, 1.0f };
}

Vector2 GetWindowPosition(void)
{
    return (Vector2){ 0.0f, 0.0f };
}

void SetWindowTitle(const char *title)
{
    if (!title) title = "";
    strncpy(s_window_title, title, sizeof(s_window_title) - 1);
    s_window_title[sizeof(s_window_title) - 1] = '\0';
}

void SetWindowPosition(int x, int y)
{
    (void)x;
    (void)y;
    window_noop_log("SetWindowPosition");
}

void SetWindowMonitor(int monitor)
{
    (void)monitor;
    window_noop_log("SetWindowMonitor");
}

void SetWindowMinSize(int width, int height)
{
    (void)width;
    (void)height;
    window_noop_log("SetWindowMinSize");
}

void SetWindowMaxSize(int width, int height)
{
    (void)width;
    (void)height;
    window_noop_log("SetWindowMaxSize");
}

void SetWindowSize(int width, int height)
{
    (void)width;
    (void)height;
    window_noop_log("SetWindowSize");
}

void SetWindowOpacity(float opacity)
{
    (void)opacity;
    window_noop_log("SetWindowOpacity");
}

void SetWindowFocused(void)
{
    s_window_flags &= ~FLAG_WINDOW_UNFOCUSED;
}

void EnableEventWaiting(void)
{
    window_noop_log("EnableEventWaiting");
}

void DisableEventWaiting(void)
{
    window_noop_log("DisableEventWaiting");
}

void SetWindowIcon(Image image)
{
    (void)image;
    window_noop_log("SetWindowIcon");
}

void SetWindowIcons(Image *images, int count)
{
    (void)images;
    (void)count;
    window_noop_log("SetWindowIcons");
}

void MinimizeWindow(void)
{
    s_window_flags |= FLAG_WINDOW_MINIMIZED;
    window_noop_log("MinimizeWindow");
}

void MaximizeWindow(void)
{
    s_window_flags |= FLAG_WINDOW_MAXIMIZED;
    window_noop_log("MaximizeWindow");
}

void RestoreWindow(void)
{
    s_window_flags &= ~(FLAG_WINDOW_MINIMIZED | FLAG_WINDOW_MAXIMIZED);
}

void ToggleBorderlessWindowed(void)
{
    s_window_flags ^= FLAG_BORDERLESS_WINDOWED_MODE;
    window_noop_log("ToggleBorderlessWindowed");
}

int GetMonitorCount(void) { return 1; }
int GetCurrentMonitor(void) { return 0; }
Vector2 GetMonitorPosition(int monitor) { (void)monitor; return (Vector2){ 0.0f, 0.0f }; }
int GetMonitorWidth(int monitor) { (void)monitor; return V2D_SCREEN_WIDTH; }
int GetMonitorHeight(int monitor) { (void)monitor; return V2D_SCREEN_HEIGHT; }
int GetMonitorPhysicalWidth(int monitor) { (void)monitor; return V2D_SCREEN_WIDTH; }
int GetMonitorPhysicalHeight(int monitor) { (void)monitor; return V2D_SCREEN_HEIGHT; }
int GetMonitorRefreshRate(int monitor) { (void)monitor; return 60; }
const char *GetMonitorName(int monitor) { (void)monitor; return "Vita"; }
void *GetWindowHandle(void) { return NULL; }

void WaitTime(double seconds)
{
    if (seconds <= 0.0) return;
    if (seconds > 60.0) seconds = 60.0;
    sceKernelDelayThread((SceUInt)(seconds * 1000000.0));
}

/* ---- S10 screenshot / screen readback ---- */

Image LoadImageFromScreen(void)
{
    Image out;
    memset(&out, 0, sizeof(out));
    int w = 0, h = 0;
    unsigned char *pixels = (unsigned char *)MemAlloc((unsigned int)(V2D_SCREEN_WIDTH * V2D_SCREEN_HEIGHT * 4));
    if (!pixels) return out;
    if (v2d__gxm_read_screen_rgba(pixels, V2D_SCREEN_WIDTH, &w, &h) < 0) {
        MemFree(pixels);
        return out;
    }
    out.data = pixels;
    out.width = w;
    out.height = h;
    out.mipmaps = 1;
    out.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
    return out;
}

void TakeScreenshot(const char *fileName)
{
    if (!fileName || fileName[0] == '\0') return;
    Image shot = LoadImageFromScreen();
    if (!shot.data) {
        TraceLog(LOG_WARNING, "SCREENSHOT: readback failed (call outside BeginDrawing/EndDrawing)");
        return;
    }
    char path[1024];
    if (IsPathAbsolute(fileName)) {
        snprintf(path, sizeof(path), "%s", fileName);
    } else {
        const char *dir = v2d_user_dir();
        if (dir && dir[0]) {
            snprintf(path, sizeof(path), "%s/%s", dir, fileName);
        } else {
            snprintf(path, sizeof(path), "%s", fileName);
        }
    }
    bool ok = ExportImage(shot, path);
    TraceLog(LOG_INFO, "SCREENSHOT: %s [%s] (%dx%d)", ok ? "saved" : "failed", path, shot.width,
             shot.height);
    UnloadImage(shot);
}

void v2d_screenshot(const char *fileName)
{
    TakeScreenshot(fileName);
}
