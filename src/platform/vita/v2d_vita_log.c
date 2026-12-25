#include "v2d_vita_internal.h"
#include "v2d_log.h"
#include "v2d_gfx.h"

#include "raylib.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include <psp2/io/fcntl.h>
#include <psp2/kernel/clib.h>

static SceUID s_log_fd = -1;
static int s_log_level = LOG_INFO;
static TraceLogCallback s_log_callback;

void v2d__log_init(void)
{
    v2d__ensure_data_dir();
    s_log_fd = sceIoOpen(V2D_LOG_PATH, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
}

void v2d__log_close(void)
{
    if (s_log_fd >= 0) {
        sceIoClose(s_log_fd);
        s_log_fd = -1;
    }
}

static void log_emit(int level, const char *fmt, va_list args)
{
    if (!fmt) return;
    if (!v2d_log_level_enabled(level, s_log_level)) return;

    if (s_log_callback) {
        s_log_callback(level, fmt, args);
        return;
    }

    char msg[900];
    char line[1024];
    vsnprintf(msg, sizeof(msg), fmt, args);

    int len = snprintf(line, sizeof(line), "%s%s\n", v2d_log_level_prefix(level), msg);
    if (len <= 0) return;
    if (len > (int)sizeof(line) - 1) len = (int)sizeof(line) - 1;

    if (s_log_fd >= 0) {
        sceIoWrite(s_log_fd, line, (unsigned int)len);
    }
    sceClibPrintf("%s", line);
}

void TraceLog(int logLevel, const char *text, ...)
{
    va_list args;
    va_start(args, text);
    log_emit(logLevel, text, args);
    va_end(args);
}

void SetTraceLogLevel(int logLevel)
{
    s_log_level = logLevel;
}

void SetTraceLogCallback(TraceLogCallback callback)
{
    s_log_callback = callback;
}

void v2d__log(const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    log_emit(LOG_INFO, fmt, args);
    va_end(args);
}

void v2d__gfx_log(const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    log_emit(LOG_INFO, fmt, args);
    va_end(args);
}
