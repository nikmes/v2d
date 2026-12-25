#include "v2d_path.h"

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
