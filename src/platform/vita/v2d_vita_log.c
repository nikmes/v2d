#include "v2d_vita_internal.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/clib.h>

static SceUID s_log_fd = -1;

void v2d__log_init(void)
{
    sceIoMkdir("ux0:data", 0777);
    sceIoMkdir(V2D_DATA_DIR, 0777);
    sceIoMkdir(V2D_SHADER_DIR, 0777);
    s_log_fd = sceIoOpen(V2D_LOG_PATH, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
}

void v2d__log_close(void)
{
    if (s_log_fd >= 0) {
        sceIoClose(s_log_fd);
        s_log_fd = -1;
    }
}

void v2d__log(const char *fmt, ...)
{
    char msg[960];
    char line[1024];
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);

    int len = snprintf(line, sizeof(line), "v2d: %s\n", msg);
    if (len <= 0) return;
    if (len > (int)sizeof(line) - 1) len = (int)sizeof(line) - 1;

    if (s_log_fd >= 0) {
        sceIoWrite(s_log_fd, line, (unsigned int)len);
    }
    sceClibPrintf("%s", line);
}
