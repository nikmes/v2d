#ifndef V2D_PATH_H
#define V2D_PATH_H

#include <stddef.h>

#define V2D_PATH_MAX 1024
#define V2D_PATH_MAX_DEPTH 16

int v2d_path_is_device(const char *path);
int v2d_path_is_relative(const char *path);
size_t v2d_path_join(char *out, size_t out_size, const char *dir, const char *name);
const char *v2d_path_resolve_read(const char *path, char *buf, size_t buf_size);
const char *v2d_path_resolve_write(const char *path, char *buf, size_t buf_size);
const char *v2d_path_get_cwd(void);
int v2d_path_cwd_active(void);
int v2d_path_set_cwd(const char *path);

#endif /* V2D_PATH_H */
