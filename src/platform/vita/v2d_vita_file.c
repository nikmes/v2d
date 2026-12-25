#include "v2d_vita_internal.h"
#include "v2d.h"

#include "raylib.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>

#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>

const char *v2d_user_dir(void)
{
    return V2D_DATA_DIR;
}

void v2d__ensure_data_dir(void)
{
    sceIoMkdir("ux0:data", 0777);
    sceIoMkdir(V2D_DATA_DIR, 0777);
    sceIoMkdir(V2D_SHADER_DIR, 0777);
}

unsigned char *LoadFileData(const char *fileName, int *dataSize)
{
    if (dataSize) *dataSize = 0;
    if (!fileName || !dataSize) return NULL;

    SceIoStat st;
    memset(&st, 0, sizeof(st));
    if (sceIoGetstat(fileName, &st) < 0) return NULL;
    if (!SCE_S_ISREG(st.st_mode)) return NULL;
    if (st.st_size <= 0 || st.st_size > (SceOff)INT_MAX) return NULL;

    int size = (int)st.st_size;
    unsigned char *data = (unsigned char *)malloc((size_t)size);
    if (!data) return NULL;

    SceUID fd = sceIoOpen(fileName, SCE_O_RDONLY, 0);
    if (fd < 0) {
        free(data);
        return NULL;
    }

    int total = 0;
    while (total < size) {
        int n = sceIoRead(fd, data + total, (unsigned int)(size - total));
        if (n <= 0) break;
        total += n;
    }
    sceIoClose(fd);

    if (total != size) {
        free(data);
        return NULL;
    }

    *dataSize = size;
    return data;
}

void UnloadFileData(unsigned char *data)
{
    free(data);
}

bool SaveFileData(const char *fileName, const void *data, int dataSize)
{
    if (!fileName || !data || dataSize < 0) return false;

    SceUID fd = sceIoOpen(fileName, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
    if (fd < 0) return false;

    int total = 0;
    while (total < dataSize) {
        int n = sceIoWrite(fd, (const unsigned char *)data + total,
                           (unsigned int)(dataSize - total));
        if (n <= 0) break;
        total += n;
    }
    sceIoClose(fd);
    return total == dataSize;
}

bool FileExists(const char *fileName)
{
    if (!fileName) return false;
    SceIoStat st;
    memset(&st, 0, sizeof(st));
    if (sceIoGetstat(fileName, &st) < 0) return false;
    return SCE_S_ISREG(st.st_mode) ? true : false;
}

bool DirectoryExists(const char *dirPath)
{
    if (!dirPath) return false;
    SceIoStat st;
    memset(&st, 0, sizeof(st));
    if (sceIoGetstat(dirPath, &st) < 0) return false;
    return SCE_S_ISDIR(st.st_mode) ? true : false;
}

int GetFileLength(const char *fileName)
{
    if (!fileName) return 0;
    SceIoStat st;
    memset(&st, 0, sizeof(st));
    if (sceIoGetstat(fileName, &st) < 0) return 0;
    if (!SCE_S_ISREG(st.st_mode)) return 0;
    if (st.st_size <= 0 || st.st_size > (SceOff)INT_MAX) return 0;
    return (int)st.st_size;
}
