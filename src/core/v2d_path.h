#ifndef V2D_PATH_H
#define V2D_PATH_H

#include <stddef.h>

int v2d_path_is_device(const char *path);
int v2d_path_is_relative(const char *path);
size_t v2d_path_join(char *out, size_t out_size, const char *dir, const char *name);

#endif /* V2D_PATH_H */
