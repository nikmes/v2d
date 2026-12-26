#ifndef V2D_CUBEMAP_H
#define V2D_CUBEMAP_H

#include "raylib.h"

/* Resolve a cubemap layout (including AUTO_DETECT) and face size. Returns 0 on success
 * (layout_out is one of the explicit CubemapLayout values, size_out > 0). */
int v2d__cubemap_resolve_layout(int width, int height, int layout, int *layout_out,
                                int *size_out);

/* Extract six square faces into a vertical column (size x size*6) RGBA8 image in face
 * order +X, -X, +Y, -Y, +Z, -Z. Returns an empty image on failure. */
Image v2d__cubemap_build_faces(Image image, int layout, int *size_out);

#endif /* V2D_CUBEMAP_H */
