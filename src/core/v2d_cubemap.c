#include "v2d_cubemap.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern void TraceLog(int logLevel, const char *text, ...) __attribute__((weak));

static void cube_log(int level, const char *fmt, ...)
{
    if (!TraceLog) return;
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    TraceLog(level, "%s", buf);
}

int v2d__cubemap_resolve_layout(int width, int height, int layout, int *layout_out,
                                int *size_out)
{
    int size = 0;
    int resolved = layout;
    if (width <= 0 || height <= 0) return -1;
    if (layout == CUBEMAP_LAYOUT_AUTO_DETECT) {
        resolved = CUBEMAP_LAYOUT_AUTO_DETECT;
        if (width > height) {
            if (width / 6 == height) {
                resolved = CUBEMAP_LAYOUT_LINE_HORIZONTAL;
                size = width / 6;
            } else if (width / 4 == height / 3) {
                resolved = CUBEMAP_LAYOUT_CROSS_FOUR_BY_THREE;
                size = width / 4;
            } else if (width == height * 2) {
                resolved = CUBEMAP_LAYOUT_PANORAMA;
                size = width / 4;
            }
        } else if (height > width) {
            if (height / 6 == width) {
                resolved = CUBEMAP_LAYOUT_LINE_VERTICAL;
                size = height / 6;
            } else if (width / 3 == height / 4) {
                resolved = CUBEMAP_LAYOUT_CROSS_THREE_BY_FOUR;
                size = width / 3;
            }
        }
    } else {
        switch (layout) {
        case CUBEMAP_LAYOUT_LINE_VERTICAL: size = height / 6; break;
        case CUBEMAP_LAYOUT_LINE_HORIZONTAL: size = width / 6; break;
        case CUBEMAP_LAYOUT_CROSS_THREE_BY_FOUR: size = width / 3; break;
        case CUBEMAP_LAYOUT_CROSS_FOUR_BY_THREE: size = width / 4; break;
        case CUBEMAP_LAYOUT_PANORAMA: size = width / 4; break;
        default: return -1;
        }
    }
    if (resolved == CUBEMAP_LAYOUT_AUTO_DETECT || size <= 0) return -1;
    if (layout_out) *layout_out = resolved;
    if (size_out) *size_out = size;
    return 0;
}

Image v2d__cubemap_build_faces(Image image, int layout, int *size_out)
{
    Image empty;
    memset(&empty, 0, sizeof(empty));
    if (!image.data || image.width <= 0 || image.height <= 0) return empty;
    int resolved = 0, size = 0;
    if (v2d__cubemap_resolve_layout(image.width, image.height, layout, &resolved, &size) != 0) {
        cube_log(LOG_WARNING, "CUBEMAP: failed to detect layout for %dx%d", image.width, image.height);
        return empty;
    }
    Image imFaces = GenImageColor(size, size * 6, MAGENTA);
    if (!imFaces.data) return empty;
    if (resolved == CUBEMAP_LAYOUT_PANORAMA) {
        Image copy = ImageCopy(image);
        ImageFormat(&copy, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
        if (!copy.data) {
            UnloadImage(imFaces);
            return empty;
        }
        const float pi = 3.14159265358979323846f;
        for (int face = 0; face < 6; face++) {
            for (int y = 0; y < size; y++) {
                for (int x = 0; x < size; x++) {
                    float u = 2.0f * ((float)x + 0.5f) / (float)size - 1.0f;
                    float v = 2.0f * ((float)y + 0.5f) / (float)size - 1.0f;
                    float dx = 0.0f, dy = 0.0f, dz = 0.0f;
                    if (face == 0) { dx = 1.0f; dy = -v; dz = -u; }
                    else if (face == 1) { dx = -1.0f; dy = -v; dz = u; }
                    else if (face == 2) { dx = u; dy = 1.0f; dz = v; }
                    else if (face == 3) { dx = u; dy = -1.0f; dz = -v; }
                    else if (face == 4) { dx = u; dy = -v; dz = 1.0f; }
                    else { dx = -u; dy = -v; dz = -1.0f; }
                    float len = sqrtf(dx * dx + dy * dy + dz * dz);
                    dx /= len; dy /= len; dz /= len;
                    float lon = atan2f(dx, dz);
                    float lat = asinf(dy);
                    float sx = (lon / (2.0f * pi) + 0.5f) * (float)image.width;
                    float sy = (0.5f - lat / pi) * (float)image.height;
                    int ix = (int)sx;
                    int iy = (int)sy;
                    ix = (ix % image.width + image.width) % image.width;
                    if (iy < 0) iy = 0;
                    if (iy >= image.height) iy = image.height - 1;
                    const unsigned char *src = (const unsigned char *)copy.data +
                        ((size_t)iy * (size_t)copy.width + (size_t)ix) * 4u;
                    unsigned char *dst = (unsigned char *)imFaces.data +
                        ((size_t)(face * size + y) * (size_t)size + (size_t)x) * 4u;
                    dst[0] = src[0]; dst[1] = src[1]; dst[2] = src[2]; dst[3] = src[3];
                }
            }
        }
        UnloadImage(copy);
    } else if (resolved == CUBEMAP_LAYOUT_LINE_VERTICAL) {
        Image copy = ImageCopy(image);
        if (!copy.data) {
            UnloadImage(imFaces);
            return empty;
        }
        if (copy.format != PIXELFORMAT_UNCOMPRESSED_R8G8B8A8) {
            ImageFormat(&copy, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
        }
        if (copy.data && copy.format == PIXELFORMAT_UNCOMPRESSED_R8G8B8A8) {
            memcpy(imFaces.data, copy.data, (size_t)size * (size_t)size * 6u * 4u);
        }
        UnloadImage(copy);
    } else {
        Rectangle faceRecs[6];
        for (int i = 0; i < 6; i++) faceRecs[i] = (Rectangle){ 0, 0, (float)size, (float)size };
        if (resolved == CUBEMAP_LAYOUT_LINE_HORIZONTAL) {
            for (int i = 0; i < 6; i++) faceRecs[i].x = (float)size * (float)i;
        } else if (resolved == CUBEMAP_LAYOUT_CROSS_THREE_BY_FOUR) {
            faceRecs[0] = (Rectangle){ (float)size, (float)size, (float)size, (float)size };
            faceRecs[1] = (Rectangle){ (float)size, (float)size * 3, (float)size, (float)size };
            faceRecs[2] = (Rectangle){ (float)size, 0, (float)size, (float)size };
            faceRecs[3] = (Rectangle){ (float)size, (float)size * 2, (float)size, (float)size };
            faceRecs[4] = (Rectangle){ 0, (float)size, (float)size, (float)size };
            faceRecs[5] = (Rectangle){ (float)size * 2, (float)size, (float)size, (float)size };
        } else {
            faceRecs[0] = (Rectangle){ (float)size * 2, (float)size, (float)size, (float)size };
            faceRecs[1] = (Rectangle){ 0, (float)size, (float)size, (float)size };
            faceRecs[2] = (Rectangle){ (float)size, 0, (float)size, (float)size };
            faceRecs[3] = (Rectangle){ (float)size, (float)size * 2, (float)size, (float)size };
            faceRecs[4] = (Rectangle){ (float)size, (float)size, (float)size, (float)size };
            faceRecs[5] = (Rectangle){ (float)size * 3, (float)size, (float)size, (float)size };
        }
        Image copy = ImageCopy(image);
        if (!copy.data) {
            UnloadImage(imFaces);
            return empty;
        }
        ImageFormat(&copy, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
        for (int i = 0; i < 6; i++) {
            ImageDrawImagePro(&imFaces, copy, faceRecs[i],
                              (Rectangle){ 0, (float)size * (float)i, (float)size, (float)size },
                              (Vector2){ 0, 0 }, 0.0f, WHITE);
        }
        UnloadImage(copy);
    }
    if (size_out) *size_out = size;
    return imFaces;
}
