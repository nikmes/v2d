#include "raylib.h"
#include "v2d_log.h"
#include "v2d_error.h"

#include <stdlib.h>
#include <string.h>

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wtype-limits"
#endif

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_BMP
#define STBI_ONLY_GIF
#define STBI_ONLY_TGA
#define STBI_ONLY_PSD
#define STBI_NO_STDIO
#define STBI_NO_LINEAR
#include "stb_image.h"

#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

/* Platform file provider; weak so host tests can supply their own without the Vita I/O layer. */
extern unsigned char *LoadFileData(const char *fileName, int *dataSize) __attribute__((weak));

bool IsImageValid(Image image)
{
    return image.data != NULL && image.width > 0 && image.height > 0 &&
           image.format == PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
}

Image LoadImageFromMemory(const char *fileType, const unsigned char *fileData, int dataSize)
{
    Image image;
    memset(&image, 0, sizeof(image));

    if (!fileData || dataSize <= 0) {
        TraceLog(LOG_WARNING, "IMAGE: LoadImageFromMemory(%s): empty data",
                 fileType ? fileType : "?");
        v2d__set_last_error("LoadImageFromMemory: empty data");
        return image;
    }

    int width = 0;
    int height = 0;
    int channels = 0;
    unsigned char *pixels = stbi_load_from_memory(fileData, dataSize, &width, &height,
                                                 &channels, 4);
    if (!pixels || width <= 0 || height <= 0) {
        TraceLog(LOG_WARNING, "IMAGE: Failed to decode %s image: %s",
                 fileType ? fileType : "unknown", stbi_failure_reason());
        v2d__set_last_error("LoadImageFromMemory: image decode failed");
        if (pixels) stbi_image_free(pixels);
        return image;
    }

    image.data = pixels;
    image.width = width;
    image.height = height;
    image.mipmaps = 1;
    image.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
    TraceLog(LOG_INFO, "IMAGE: Loaded %s image: %dx%d", fileType ? fileType : "unknown",
             width, height);
    return image;
}

Image LoadImage(const char *fileName)
{
    Image image;
    memset(&image, 0, sizeof(image));

    if (!fileName || !LoadFileData) {
        TraceLog(LOG_WARNING, "IMAGE: LoadImage(%s): file I/O unavailable",
                 fileName ? fileName : "(null)");
        return image;
    }

    int size = 0;
    unsigned char *data = LoadFileData(fileName, &size);
    if (!data || size <= 0) {
        TraceLog(LOG_WARNING, "IMAGE: Failed to read file: %s", fileName);
        if (data) UnloadFileData(data);
        return image;
    }

    const char *ext = strrchr(fileName, '.');
    image = LoadImageFromMemory(ext ? ext : "", data, size);
    UnloadFileData(data);
    return image;
}

void UnloadImage(Image image)
{
    if (image.data) free(image.data);
}
