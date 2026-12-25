#include "v2d_path.h"

#include <stdbool.h>
#include <string.h>

static int is_device_char(char c)
{
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_';
}

int v2d_path_is_device(const char *path)
{
    if (!path || path[0] == '\0') return 0;
    for (size_t i = 0; path[i] != '\0'; i++) {
        char c = path[i];
        if (c == ':') return i > 0;
        if (c == '/' || c == '\\') return 0;
        if (!is_device_char(c)) return 0;
    }
    return 0;
}

int v2d_path_is_relative(const char *path)
{
    if (!path || path[0] == '\0') return 0;
    if (path[0] == '/' || path[0] == '\\') return 0;
    return !v2d_path_is_device(path);
}

size_t v2d_path_join(char *out, size_t out_size, const char *dir, const char *name)
{
    if (!out || out_size == 0) return 0;
    out[0] = '\0';
    if (!dir) dir = "";
    if (!name) name = "";

    size_t dlen = strlen(dir);
    size_t nlen = strlen(name);
    size_t pos = 0;

    if (dlen > 0) {
        if (dlen >= out_size) return 0;
        memcpy(out, dir, dlen);
        pos = dlen;
    }

    if (nlen > 0) {
        int need_slash = 0;
        if (dlen > 0 && dir[dlen - 1] != '/' && name[0] != '/') need_slash = 1;
        if (pos + (size_t)need_slash + nlen >= out_size) {
            out[0] = '\0';
            return 0;
        }
        if (need_slash) out[pos++] = '/';
        memcpy(out + pos, name, nlen);
        pos += nlen;
    }

    out[pos] = '\0';
    return pos;
}

/* ---- raylib 6.2 path string helpers ---- */

static const char *last_sep(const char *path)
{
    const char *found = NULL;
    if (!path) return NULL;
    for (const char *p = path; *p; p++) {
        if (*p == '/' || *p == '\\') found = p;
    }
    return found;
}

const char *GetFileExtension(const char *fileName)
{
    if (!fileName) return NULL;
    const char *dot = strrchr(fileName, '.');
    if (dot == NULL || dot == fileName) return NULL;
    return dot;
}

const char *GetFileName(const char *filePath)
{
    if (!filePath) return NULL;
    const char *sep = last_sep(filePath);
    return sep ? sep + 1 : filePath;
}

const char *GetFileNameWithoutExt(const char *filePath)
{
    static char fileName[256];
    memset(fileName, 0, sizeof(fileName));
    if (filePath) {
        const char *base = GetFileName(filePath);
        if (base) {
            size_t n = strlen(base);
            if (n >= sizeof(fileName)) n = sizeof(fileName) - 1;
            memcpy(fileName, base, n);
            fileName[n] = '\0';
            for (int i = (int)n; i > 0; i--) {
                if (fileName[i] == '.') {
                    fileName[i] = '\0';
                    break;
                }
            }
        }
    }
    return fileName;
}

const char *GetDirectoryPath(const char *filePath)
{
    static char dirPath[1024];
    memset(dirPath, 0, sizeof(dirPath));
    if (!filePath) return dirPath;
    int relative = (filePath[0] != '/' && filePath[0] != '\\' && !v2d_path_is_device(filePath));
    if (relative) {
        dirPath[0] = '.';
        dirPath[1] = '/';
    }
    const char *sep = last_sep(filePath);
    if (sep != NULL) {
        if (sep == filePath) {
            dirPath[0] = filePath[0];
            dirPath[1] = '\0';
        } else {
            size_t prefix = relative ? 2u : 0u;
            size_t len = (size_t)(sep - filePath);
            if (prefix + len >= sizeof(dirPath)) len = sizeof(dirPath) - 1 - prefix;
            memcpy(dirPath + prefix, filePath, len);
            dirPath[prefix + len] = '\0';
        }
    }
    return dirPath;
}

bool IsFileExtension(const char *fileName, const char *ext)
{
    const char *fileExt = GetFileExtension(fileName);
    if (!fileExt || !ext) return false;
    char fileExtLower[16] = { 0 };
    size_t flen = strlen(fileExt);
    if (flen > 15) flen = 15;
    for (size_t i = 0; i < flen; i++) {
        char c = fileExt[i];
        fileExtLower[i] = (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c;
    }
    const char *p = ext;
    while (*p) {
        const char *end = strchr(p, ';');
        size_t len = end ? (size_t)(end - p) : strlen(p);
        if (len > 0) {
            char item[16] = { 0 };
            size_t copy = len > 15 ? 15 : len;
            for (size_t i = 0; i < copy; i++) {
                char c = p[i];
                item[i] = (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c;
            }
            const char *cmp = fileExtLower;
            if (item[0] != '.') cmp++;
            if (strcmp(cmp, item) == 0) return true;
        }
        if (!end) break;
        p = end + 1;
    }
    return false;
}

bool IsPathAbsolute(const char *path)
{
    if (!path || path[0] == '\0') return false;
    if (path[0] == '/' || path[0] == '\\') return true;
    return v2d_path_is_device(path) ? true : false;
}
