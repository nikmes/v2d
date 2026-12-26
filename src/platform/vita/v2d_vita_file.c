#include "v2d_vita_internal.h"
#include "v2d.h"
#include "v2d_path.h"
#include "v2d_time.h"

#include "raylib.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>

const char *v2d_user_dir(void)
{
    return V2D_DATA_DIR;
}

static LoadFileDataCallback s_load_file_data_cb;
static SaveFileDataCallback s_save_file_data_cb;
static LoadFileTextCallback s_load_file_text_cb;
static SaveFileTextCallback s_save_file_text_cb;

void SetLoadFileDataCallback(LoadFileDataCallback callback)
{
    s_load_file_data_cb = callback;
}

void SetSaveFileDataCallback(SaveFileDataCallback callback)
{
    s_save_file_data_cb = callback;
}

void SetLoadFileTextCallback(LoadFileTextCallback callback)
{
    s_load_file_text_cb = callback;
}

void SetSaveFileTextCallback(SaveFileTextCallback callback)
{
    s_save_file_text_cb = callback;
}

/* Relative read paths resolve into the read-only VPK (app0:); relative write paths
 * resolve under ux0:data/<TITLE_ID>. A virtual working directory set by
 * ChangeDirectory() overrides both; explicit device paths pass verbatim. */
static const char *resolve_read_path(const char *path, char *buf, size_t buf_size)
{
    return v2d_path_resolve_read(path, buf, buf_size);
}

static const char *resolve_write_path(const char *path, char *buf, size_t buf_size)
{
    return v2d_path_resolve_write(path, buf, buf_size);
}

void v2d__ensure_data_dir(void)
{
    sceIoMkdir("ux0:data", 0777);
    sceIoMkdir(V2D_DATA_DIR, 0777);
    sceIoMkdir(V2D_SHADER_DIR, 0777);
}

static unsigned char *load_file_data_builtin(const char *fileName, int *dataSize)
{
    if (dataSize) *dataSize = 0;
    if (!fileName || !dataSize) return NULL;
    char pathbuf[1024];
    fileName = resolve_read_path(fileName, pathbuf, sizeof(pathbuf));
    if (!fileName) return NULL;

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

unsigned char *LoadFileData(const char *fileName, int *dataSize)
{
    if (dataSize) *dataSize = 0;
    if (!fileName) return NULL;
    if (s_load_file_data_cb) return s_load_file_data_cb(fileName, dataSize);
    return load_file_data_builtin(fileName, dataSize);
}

void UnloadFileData(unsigned char *data)
{
    free(data);
}

static bool save_file_data_builtin(const char *fileName, const void *data, int dataSize)
{
    if (!fileName || !data || dataSize < 0) return false;
    char pathbuf[1024];
    fileName = resolve_write_path(fileName, pathbuf, sizeof(pathbuf));
    if (!fileName) return false;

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

bool SaveFileData(const char *fileName, const void *data, int dataSize)
{
    if (!fileName) return false;
    if (s_save_file_data_cb) return s_save_file_data_cb(fileName, data, dataSize);
    return save_file_data_builtin(fileName, data, dataSize);
}

long GetFileModTime(const char *fileName)
{
    if (!fileName) return 0;
    char pathbuf[1024];
    fileName = resolve_read_path(fileName, pathbuf, sizeof(pathbuf));
    if (!fileName) return 0;
    SceIoStat st;
    memset(&st, 0, sizeof(st));
    if (sceIoGetstat(fileName, &st) < 0) return 0;
    return v2d_datetime_to_unix(st.st_mtime.year, st.st_mtime.month, st.st_mtime.day,
                                st.st_mtime.hour, st.st_mtime.minute, st.st_mtime.second);
}

bool FileExists(const char *fileName)
{
    if (!fileName) return false;
    char pathbuf[1024];
    fileName = resolve_read_path(fileName, pathbuf, sizeof(pathbuf));
    SceIoStat st;
    memset(&st, 0, sizeof(st));
    if (sceIoGetstat(fileName, &st) < 0) return false;
    return SCE_S_ISREG(st.st_mode) ? true : false;
}

bool DirectoryExists(const char *dirPath)
{
    if (!dirPath) return false;
    char pathbuf[1024];
    dirPath = resolve_read_path(dirPath, pathbuf, sizeof(pathbuf));
    SceIoStat st;
    memset(&st, 0, sizeof(st));
    if (sceIoGetstat(dirPath, &st) < 0) return false;
    return SCE_S_ISDIR(st.st_mode) ? true : false;
}

int GetFileLength(const char *fileName)
{
    if (!fileName) return 0;
    char pathbuf[1024];
    fileName = resolve_read_path(fileName, pathbuf, sizeof(pathbuf));
    SceIoStat st;
    memset(&st, 0, sizeof(st));
    if (sceIoGetstat(fileName, &st) < 0) return 0;
    if (!SCE_S_ISREG(st.st_mode)) return 0;
    if (st.st_size <= 0 || st.st_size > (SceOff)INT_MAX) return 0;
    return (int)st.st_size;
}

/* ---- S10 file/path helpers ---- */

char *LoadFileText(const char *fileName)
{
    if (!fileName) return NULL;
    if (s_load_file_text_cb) return s_load_file_text_cb(fileName);
    int size = 0;
    unsigned char *data = load_file_data_builtin(fileName, &size);
    if (!data) return NULL;
    char *text = (char *)MemAlloc((unsigned int)size + 1u);
    if (!text) {
        UnloadFileData(data);
        return NULL;
    }
    if (size > 0) memcpy(text, data, (size_t)size);
    text[size] = '\0';
    UnloadFileData(data);
    return text;
}

bool SaveFileText(const char *fileName, const char *text)
{
    if (!fileName || !text) return false;
    if (s_save_file_text_cb) return s_save_file_text_cb(fileName, text);
    return save_file_data_builtin(fileName, text, (int)strlen(text));
}

bool IsPathFile(const char *path)
{
    return FileExists(path);
}

bool IsPathDirectory(const char *path)
{
    return DirectoryExists(path);
}

int MakeDirectory(const char *dirPath)
{
    if (!dirPath || dirPath[0] == '\0') return -1;
    char rbuf[1024];
    dirPath = resolve_write_path(dirPath, rbuf, sizeof(rbuf));
    if (DirectoryExists(dirPath)) return 0;
    char buf[1024];
    size_t n = strlen(dirPath);
    if (n >= sizeof(buf)) return -1;
    memcpy(buf, dirPath, n + 1);
    for (size_t i = 0; i < n; i++) {
        if (buf[i] == ':') {
            i++;
            continue;
        }
        if (buf[i] == '/' || buf[i] == '\\') {
            if (i == 0) continue;
            char saved = buf[i];
            buf[i] = '\0';
            if (!DirectoryExists(buf)) sceIoMkdir(buf, 0777);
            buf[i] = saved;
        }
    }
    if (!DirectoryExists(buf) && sceIoMkdir(buf, 0777) < 0 && !DirectoryExists(buf)) return -1;
    return 0;
}

int FileRemove(const char *fileName)
{
    if (!fileName) return -1;
    char rbuf[1024];
    fileName = resolve_write_path(fileName, rbuf, sizeof(rbuf));
    if (!FileExists(fileName)) return -1;
    return sceIoRemove(fileName) < 0 ? -1 : 0;
}

int FileRename(const char *fileName, const char *fileRename)
{
    if (!fileName || !fileRename) return -1;
    char b1[1024], b2[1024];
    const char *src = resolve_write_path(fileName, b1, sizeof(b1));
    const char *dst = resolve_write_path(fileRename, b2, sizeof(b2));
    if (!FileExists(src)) return -1;
    return sceIoRename(src, dst) < 0 ? -1 : 0;
}

int FileCopy(const char *srcPath, const char *dstPath)
{
    if (!srcPath || !dstPath) return -1;
    char b1[1024], b2[1024];
    srcPath = resolve_read_path(srcPath, b1, sizeof(b1));
    dstPath = resolve_write_path(dstPath, b2, sizeof(b2));
    int dataSize = 0;
    unsigned char *data = LoadFileData(srcPath, &dataSize);
    if (!data) return -1;
    int result = -1;
    const char *dir = GetDirectoryPath(dstPath);
    if (DirectoryExists(dir) || MakeDirectory(dir) == 0) {
        if (SaveFileData(dstPath, data, dataSize)) result = 0;
    }
    UnloadFileData(data);
    return result;
}

int FileMove(const char *srcPath, const char *dstPath)
{
    if (!srcPath || !dstPath) return -1;
    char b1[1024], b2[1024];
    srcPath = resolve_read_path(srcPath, b1, sizeof(b1));
    dstPath = resolve_write_path(dstPath, b2, sizeof(b2));
    if (!FileExists(srcPath)) return -1;
    int result = FileCopy(srcPath, dstPath);
    if (result == 0 && FileExists(dstPath) && GetFileLength(srcPath) == GetFileLength(dstPath)) {
        result = FileRemove(srcPath);
    }
    return result;
}
