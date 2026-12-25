#include "v2d_vita_internal.h"
#include "v2d_log.h"
#include "v2d_gfx.h"

#include "raylib.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include <psp2/io/fcntl.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/processmgr.h>

static SceUID s_log_fd = -1;
static int s_log_level = LOG_INFO;
static TraceLogCallback s_log_callback;
static uint32_t s_slow_io, s_slow_print, s_max_io_us, s_max_print_us, s_io_calls;

void v2d__log_init(void)
{
    v2d__ensure_data_dir();
    s_log_fd = sceIoOpen(V2D_LOG_PATH, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
}

void v2d__log_close(void)
{
    if (s_log_fd >= 0) {
        char buf[256];
        int n = snprintf(buf, sizeof(buf),
                         "INFO: log: calls=%u slow(>10ms) io=%u max_io_us=%u print=%u "
                         "max_print_us=%u\n",
                         (unsigned)s_io_calls, (unsigned)s_slow_io, (unsigned)s_max_io_us,
                         (unsigned)s_slow_print, (unsigned)s_max_print_us);
        if (n > 0) sceIoWrite(s_log_fd, buf, (unsigned int)n);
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

    SceUInt64 t0 = (SceUInt64)sceKernelGetProcessTimeWide();
    if (s_log_fd >= 0) {
        sceIoWrite(s_log_fd, line, (unsigned int)len);
    }
    SceUInt64 t1 = (SceUInt64)sceKernelGetProcessTimeWide();
    sceClibPrintf("%s", line);
    SceUInt64 t2 = (SceUInt64)sceKernelGetProcessTimeWide();
    uint32_t io_us = (uint32_t)(t1 - t0);
    uint32_t pr_us = (uint32_t)(t2 - t1);
    s_io_calls++;
    if (io_us > 10000u) { s_slow_io++; if (io_us > s_max_io_us) s_max_io_us = io_us; }
    if (pr_us > 10000u) { s_slow_print++; if (pr_us > s_max_print_us) s_max_print_us = pr_us; }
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
